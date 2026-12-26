//! El centro del chat sin navegador: lee Kick y Twitch, y lleva el bot, las encuestas, los sorteos y los comandos.
//! Es el mismo JavaScript de siempre (src/hoja/centro.js), en un motor que gasta unos pocos MB en vez de los cientos de una
//! ventana web. TikTok y YouTube todavía necesitan abrir su página; lo que leen llega aquí como aviso.
use crate::estudio::Estudio;
use crate::{chat, voz};
use rquickjs::{CatchResultExt, Context, Function, Module, Runtime};
use serde_json::{json, Value};
use std::collections::HashMap;
use std::net::TcpStream;
use std::sync::mpsc::{channel, Receiver, RecvTimeoutError, Sender, TryRecvError};
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tauri::{AppHandle, Emitter, Listener, Manager};

const CODIGO: &str = include_str!("../cerebro/cerebro.js");
/// Memoria máxima: un error en el chat no puede comerse la del equipo.
const TOPE: usize = 96 << 20;

struct Vivo {
    entra: Sender<Entra>,
    oidos: Vec<tauri::EventId>,
}
enum Entra {
    Texto(String),
    Fin,
}
static VIVO: Mutex<Option<Vivo>> = Mutex::new(None);

/// Lo abre, le pasa el documento nuevo o lo cierra, según haya chats o adornos.
pub fn atender(app: &AppHandle, doc: &Value) {
    let hace_falta = crate::hoja::hace_falta(doc) || doc["chat"]["canales"].as_array().into_iter().flatten().any(|c| c["on"] == true);
    let mut vivo = VIVO.lock().unwrap();
    if !hace_falta {
        if let Some(v) = vivo.take() {
            v.oidos.into_iter().for_each(|i| app.unlisten(i));
            let _ = v.entra.send(Entra::Fin);
            chat::cerrar_todos(app);
        }
        return;
    }
    if vivo.is_none() {
        let (entra, sale) = channel();
        let oidos = ["crudo", "simular", "centro", "voces"].map(|ev| {
            let e = entra.clone();
            // El contenido ya es JSON.
            app.listen_any(ev, move |x| drop(e.send(Entra::Texto(format!("{{\"t\":\"aviso\",\"ev\":\"{ev}\",\"datos\":{}}}", x.payload())))))
        });
        *vivo = Some(Vivo { entra: entra.clone(), oidos: oidos.into() });
        let app = app.clone();
        std::thread::spawn(move || {
            // Casi no gasta, y con un juego a tope los mensajes no pueden quedarse esperando.
            #[cfg(windows)]
            unsafe {
                use windows::Win32::System::Threading::{GetCurrentThread, SetThreadPriority, THREAD_PRIORITY_ABOVE_NORMAL};
                let _ = SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
            }
            // Si se cae, vuelve a empezar solo: antes el bot quedaba mudo hasta cerrar la app.
            loop {
                let r = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| correr(app.clone(), entra.clone(), &sale)));
                let e = match r {
                    Ok(Ok(())) => return,
                    Ok(Err(e)) => e,
                    Err(_) => "falla interna".into(),
                };
                anotar(&format!("El lector del chat se detuvo y vuelve a empezar: {e}"));
                app.state::<Arc<Estudio>>().error(format!("El lector del chat se detuvo: {e}"));
                std::thread::sleep(Duration::from_secs(3));
            }
        });
    }
    let d = json!({ "t": "aviso", "ev": "hoja", "datos": crate::hoja::datos(doc) });
    let _ = vivo.as_ref().unwrap().entra.send(Entra::Texto(d.to_string()));
}
pub fn abierto() -> bool {
    VIVO.lock().unwrap().is_some()
}

/// Registro del bot, para saber por qué no lee en el equipo de otra persona. Nunca lleva lo que escribe la gente ni sus nombres.
fn anotar(t: &str) {
    use std::io::Write;
    static ULTIMO: Mutex<(String, u32)> = Mutex::new((String::new(), 0));
    let mut u = ULTIMO.lock().unwrap_or_else(|e| e.into_inner());
    // Una falla que se repite con cada mensaje no llena el disco.
    if u.0 == t || u.1 > 3000 {
        return;
    }
    let nuevo = u.1 == 0;
    *u = (t.into(), u.1 + 1);
    let f = crate::store::dir().join("registros/bot.txt");
    if nuevo {
        let _ = std::fs::create_dir_all(f.with_file_name(""));
        let _ = std::fs::rename(&f, f.with_file_name("bot.anterior.txt"));
    }
    if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(f) {
        let _ = writeln!(f, "{} {t}", chrono::Local::now().format("%H:%M:%S"));
    }
}
/// Anota el primero y después cada cien.
fn contar(n: &mut u32, que: &str) {
    *n += 1;
    if *n == 1 || *n % 100 == 0 {
        anotar(&format!("{n} {que}"));
    }
}

fn correr(app: AppHandle, entra: Sender<Entra>, sale: &Receiver<Entra>) -> Result<(), String> {
    anotar(concat!("Empieza a leer. Versión ", env!("CARGO_PKG_VERSION")));
    let (mut estado, mut contados) = (Value::Null, [0u32; 2]);
    let mut redes: HashMap<u64, Sender<Option<String>>> = HashMap::new();
    let (pide, pedidos) = channel::<String>();
    con_motor(move |s| drop(pide.send(s)), |toca| loop {
        let falta = toca(None)?;
        for p in pedidos.try_iter() {
            let Ok(mut v) = serde_json::from_str::<Value>(&p) else { continue };
            if let Some(id) = v["red"].as_u64() {
                if let Some(url) = v["url"].as_str() {
                    let (a, b) = channel();
                    redes.insert(id, a);
                    let (url, e) = (url.to_string(), entra.clone());
                    std::thread::spawn(move || red(id, &url, b, &e));
                } else if let Some(t) = v["texto"].as_str() {
                    redes.get(&id).map(|r| r.send(Some(t.into())));
                } else {
                    redes.remove(&id).map(|r| r.send(None));
                }
            } else if let Some(ev) = v["emitir"].as_str().map(String::from) {
                match ev.as_str() {
                    "estado-chat" if v["datos"]["conexiones"] != estado => {
                        estado = v["datos"]["conexiones"].clone();
                        anotar(&format!("Chats: {estado}"));
                    }
                    "motor" => anotar(v["datos"]["texto"].as_str().unwrap_or("")),
                    "mensaje" if v["datos"]["viejo"] != true => contar(&mut contados[0], "mensajes recibidos"),
                    _ => {}
                }
                let _ = app.emit(&ev, v["datos"].take());
            } else if let (Some(id), true) = (v["id"].as_u64(), v["que"] == "callar") {
                // Aquí mismo y en orden: si se cruza con el mensaje que llega después, lo dejaría sin sonar.
                chat::callar();
                voz::parar();
                let _ = entra.send(Entra::Texto(json!({ "t": "respuesta", "id": id, "ok": null }).to_string()));
            } else if let (Some(id), Some(que)) = (v["id"].as_u64(), v["que"].as_str().map(String::from)) {
                if matches!(que.as_str(), "tocar" | "speak") {
                    contar(&mut contados[1], "mensajes leídos en voz alta");
                }
                let (app, e, d) = (app.clone(), entra.clone(), v["datos"].take());
                tauri::async_runtime::spawn(async move {
                    let r = match orden(&app, &que, d).await {
                        Ok(x) => json!({ "t": "respuesta", "id": id, "ok": x }),
                        Err(x) => {
                            anotar(&format!("{que}: {x}"));
                            json!({ "t": "respuesta", "id": id, "error": x })
                        }
                    };
                    let _ = e.send(Entra::Texto(r.to_string()));
                });
            }
        }
        match sale.recv_timeout(falta) {
            Ok(Entra::Texto(s)) => drop(toca(Some(&s))?),
            Err(RecvTimeoutError::Timeout) => {}
            Ok(Entra::Fin) | Err(RecvTimeoutError::Disconnected) => return Ok(()),
        }
    })
}
/// Prepara el motor y entrega a `usar` una función que le pasa un mensaje, corre lo pendiente y dice cuánto falta para lo próximo.
fn con_motor<R>(pedir: impl Fn(String) + 'static, usar: impl FnOnce(&dyn Fn(Option<&str>) -> Result<Duration, String>) -> Result<R, String>) -> Result<R, String> {
    let rt = Runtime::new().map_err(|e| e.to_string())?;
    rt.set_memory_limit(TOPE);
    rt.set_max_stack_size(1 << 20);
    let cx = Context::full(&rt).map_err(|e| e.to_string())?;
    // Las promesas siguen aparte: hay que correrlas a mano.
    let pendientes = || cx.with(|c| while c.drain_jobs().is_err() {});
    cx.with(|c| -> Result<(), String> {
        let g = c.globals();
        let azar = |n: usize| {
            let mut b = vec![0u8; n.min(65536)];
            let _ = getrandom::fill(&mut b);
            b
        };
        (|| {
            g.set("__pedir", Function::new(c.clone(), pedir)?)?;
            g.set("__azar", Function::new(c.clone(), azar)?)?;
            Module::evaluate(c.clone(), "cerebro", CODIGO)
        })()
        .catch(&c)
        .map(drop)
        .map_err(|e| e.to_string())
    })?;
    pendientes();
    usar(&|s| {
        let r = cx.with(|c| {
            (|| {
                if let Some(s) = s {
                    c.globals().get::<_, Function>("__llega")?.call::<_, ()>((s,))?;
                }
                c.globals().get::<_, Function>("__relojes")?.call::<_, f64>(())
            })()
            .catch(&c)
            .map_err(|e| e.to_string())
        });
        pendientes();
        match r {
            Ok(ms) => Ok(Duration::from_millis(ms as u64)),
            // Un mensaje raro no apaga el chat.
            Err(e) => {
                eprintln!("Lector del chat: {e}");
                Ok(Duration::from_millis(50))
            }
        }
    })
}

async fn orden(app: &AppHandle, que: &str, d: Value) -> Result<Value, String> {
    use crate as m;
    let e = || app.state::<Arc<Estudio>>();
    let s = |k: &str| d[k].as_str().unwrap_or("").to_string();
    let n = |k: &str| d[k].as_f64().unwrap_or(1.0) as f32;
    let nada = |_: ()| Value::Null;
    match que {
        "datos_hoja" => Ok(m::datos_hoja(e())),
        "kick_datos" => chat::kick_datos(s("name"), d["otra"] == true).await,
        "tiktok_vivo" => chat::tiktok_vivo(s("name")).await.map(Value::from),
        "youtube_directo" => chat::youtube_directo(s("name")).await.map(Value::from),
        "open_chat" => chat::open_chat(app.clone(), s("site"), s("name"), d["ver"] == true).await.map(nada),
        "close_chat" => Ok(nada(chat::close_chat(app.clone(), s("site"), d["oculta"].as_bool()))),
        "anotar_chat" => m::anotar_chat(s("lineas")).map(nada),
        "accion" => m::accion(e(), s("nombre"), d["datos"].clone()).await,
        "voces" => Ok(voz::voces(app.clone())),
        "voces_sistema" => m::aparte(|| Ok(chat::voces_sistema())).await,
        "preparar" => voz::preparar(app, s("voz"), s("texto"), n("vel"), n("vol")).await.map(Value::from),
        // Ocupa memoria: sin un directo en marcha, la voz se abre con el primer mensaje.
        "calentar" if e().en_marcha("directo:") => {
            let app = app.clone();
            m::aparte(move || voz::calentar(&app)).await.map(nada)
        }
        "calentar" => Ok(Value::Null),
        "tocar" => voz::tocar(d["n"].as_u64().unwrap_or(0)).await.map(nada),
        "speak" => chat::speak(s("text"), n("rate"), n("volume"), d["voz"].as_str().map(String::from)).await.map(nada),
        _ => Err("Orden desconocida.".into()),
    }
}

/// Una conexión con el chat. Avisa al abrir, con cada mensaje y al cerrar.
fn red(id: u64, url: &str, sale: Receiver<Option<String>>, entra: &Sender<Entra>) {
    let avisar = |v: Value| drop(entra.send(Entra::Texto(v.to_string())));
    if let Err(e) = hablar(id, url, &sale, &avisar) {
        eprintln!("Chat: {e}");
    }
    avisar(json!({ "t": "red", "id": id, "cierra": true }));
}
fn hablar(id: u64, url: &str, sale: &Receiver<Option<String>>, avisar: &dyn Fn(Value)) -> Result<(), String> {
    use tungstenite::{stream::MaybeTlsStream, Error, Message};
    let pedido: tungstenite::http::Uri = url.parse().map_err(|_| "La dirección no es válida.")?;
    let (sitio, segura) = (pedido.host().unwrap_or("").to_string(), pedido.scheme_str() == Some("wss"));
    let tcp = conectar(&sitio, pedido.port_u16().unwrap_or(if segura { 443 } else { 80 }))?;
    let espera = tcp.try_clone().map_err(|e| e.to_string())?;
    let _ = espera.set_read_timeout(Some(Duration::from_secs(15)));
    let _ = espera.set_write_timeout(Some(Duration::from_secs(15)));
    let (mut ws, _) = tungstenite::client_tls(url, tcp).map_err(|e| e.to_string())?;
    let _: &MaybeTlsStream<TcpStream> = ws.get_ref();
    let _ = espera.set_read_timeout(Some(Duration::from_millis(200)));
    avisar(json!({ "t": "red", "id": id, "abre": true }));
    let mut callado = Duration::ZERO;
    loop {
        loop {
            match sale.try_recv() {
                Ok(Some(t)) => ws.send(Message::text(t)).map_err(|e| e.to_string())?,
                Ok(None) | Err(TryRecvError::Disconnected) => {
                    let _ = ws.close(None);
                    let _ = ws.flush();
                    return Ok(());
                }
                Err(TryRecvError::Empty) => break,
            }
        }
        match ws.read() {
            Ok(m) => {
                callado = Duration::ZERO;
                if let Message::Text(t) = m {
                    avisar(json!({ "t": "red", "id": id, "texto": t.as_str() }));
                }
            }
            Err(Error::Io(e)) if matches!(e.kind(), std::io::ErrorKind::WouldBlock | std::io::ErrorKind::TimedOut) => {
                callado += Duration::from_millis(200);
                // Twitch y Kick mandan algo al menos cada cinco minutos: tanto silencio es una conexión cortada.
                if callado > Duration::from_secs(400) {
                    return Err("La conexión dejó de responder.".into());
                }
            }
            Err(Error::ConnectionClosed | Error::AlreadyClosed) => return Ok(()),
            Err(e) => return Err(e.to_string()),
        }
    }
}
/// Conecta directo o, si el equipo usa un proxy (HTTPS_PROXY), a través de él.
fn conectar(sitio: &str, puerto: u16) -> Result<TcpStream, String> {
    use std::io::{Read, Write};
    use std::net::ToSocketAddrs;
    let abrir = |a: (&str, u16)| -> Result<TcpStream, String> {
        let mut error = "No encontré el servidor del chat.".to_string();
        for d in a.to_socket_addrs().map_err(|e| e.to_string())? {
            match TcpStream::connect_timeout(&d, Duration::from_secs(8)) {
                Ok(s) => return Ok(s),
                Err(e) => error = e.to_string(),
            }
        }
        Err(error)
    };
    let local = matches!(sitio, "127.0.0.1" | "localhost");
    let proxy = std::env::var("HTTPS_PROXY").ok().filter(|_| !local);
    let Some(p) = proxy.as_deref().and_then(|p| p.strip_prefix("http://")).filter(|p| !p.contains('@')) else { return abrir((sitio, puerto)) };
    let (h, n) = p.trim_end_matches('/').rsplit_once(':').ok_or("El proxy no es válido.")?;
    let mut s = abrir((h, n.parse().map_err(|_| "El proxy no es válido.")?))?;
    let _ = s.set_read_timeout(Some(Duration::from_secs(10)));
    write!(s, "CONNECT {sitio}:{puerto} HTTP/1.1\r\nHost: {sitio}:{puerto}\r\n\r\n").map_err(|e| e.to_string())?;
    // De a un byte: lo que sigue a la respuesta ya es de la conexión segura.
    let (mut r, mut b) = (Vec::new(), [0u8]);
    while !r.ends_with(b"\r\n\r\n") && r.len() < 8192 {
        s.read_exact(&mut b).map_err(|e| e.to_string())?;
        r.push(b[0]);
    }
    if r.windows(5).take(12).any(|x| x == b" 200 ") { Ok(s) } else { Err("El proxy no dejó pasar el chat.".into()) }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::cell::RefCell;
    use std::rc::Rc;

    /// Un chat entero sin internet: Twitch abre, llega un mensaje y sale el aviso.
    #[test]
    fn lee_un_mensaje_y_filtra() {
        let l = Rc::new(RefCell::new(Vec::<Value>::new()));
        let m = l.clone();
        con_motor(move |s| m.borrow_mut().push(serde_json::from_str(&s).unwrap()), |toca| {
            let tomar = |f: &dyn Fn(&Value) -> bool| l.borrow().iter().find(|v| f(v)).cloned();
            let pide = tomar(&|v| v["que"] == "datos_hoja").expect("pide el documento");
            let doc = json!({ "chat": { "canales": [{ "sitio": "twitch", "nombre": "Prueba", "on": true }], "bot": {}, "guardar": true }, "idioma": "es", "piezas": [] });
            toca(Some(&json!({ "t": "respuesta", "id": pide["id"], "ok": doc }).to_string()))?;
            let red = tomar(&|v| v["url"].is_string()).expect("se conecta")["red"].clone();
            toca(Some(&json!({ "t": "red", "id": red, "abre": true }).to_string()))?;
            assert!(tomar(&|v| v["texto"] == "JOIN #prueba").is_some());
            let linea = |t: &str| format!("@display-name=Ñandú;badges=moderator/1;id=a1 :x!x@x PRIVMSG #prueba :{t}\r\n");
            toca(Some(&json!({ "t": "red", "id": red, "texto": linea("¡Hola, qué tal! 😀") }).to_string()))?;
            toca(Some(&json!({ "t": "red", "id": red, "texto": linea("m i e r d a") }).to_string()))?;
            let todos: Vec<_> = l.borrow().iter().filter(|v| v["emitir"] == "mensaje").map(|v| v["datos"].clone()).collect();
            assert_eq!(todos.len(), 2);
            assert_eq!((&todos[0]["user"], &todos[0]["text"], &todos[0]["role"], &todos[0]["oculto"]), (&json!("Ñandú"), &json!("¡Hola, qué tal! 😀"), &json!("mod"), &json!(false)));
            assert_eq!(todos[1]["oculto"], true);
            // Un sorteo usa el azar del sistema.
            for d in [json!({ "que": "sorteo", "palabra": "yo", "premio": "x" }), json!({ "que": "voz" })] {
                toca(Some(&json!({ "t": "aviso", "ev": "centro", "datos": d }).to_string()))?;
            }
            toca(Some(&json!({ "t": "red", "id": red, "texto": linea("yo") }).to_string()))?;
            toca(Some(&json!({ "t": "aviso", "ev": "centro", "datos": { "que": "sortear" } }).to_string()))?;
            std::thread::sleep(Duration::from_millis(140));
            toca(None)?;
            let e = l.borrow().iter().rev().find(|v| v["emitir"] == "estado-chat").cloned().expect("cuenta el estado");
            assert_eq!(e["datos"]["sorteo"]["ganador"]["user"], "Ñandú");
            // Se corta: vuelve a conectar.
            toca(Some(&json!({ "t": "red", "id": red, "cierra": true }).to_string()))?;
            std::thread::sleep(Duration::from_millis(1050));
            toca(None)?;
            assert_eq!(l.borrow().iter().filter(|v| v["url"].is_string()).count(), 2);
            Ok(())
        })
        .unwrap();
    }
    /// Un mensaje en francés se lee con la voz nueva en francés, y uno en español sigue en español.
    #[test]
    fn lee_cada_mensaje_en_su_idioma() {
        let l = Rc::new(RefCell::new(Vec::<Value>::new()));
        let m = l.clone();
        con_motor(move |s| m.borrow_mut().push(serde_json::from_str(&s).unwrap()), |toca| {
            let contestar = |toca: &dyn Fn(Option<&str>) -> Result<Duration, String>, que: &str, ok: Value| -> Result<bool, String> {
                let v = { let mut l = l.borrow_mut(); let i = l.iter().position(|v| v["que"] == que); i.map(|i| l.remove(i)) };
                let Some(v) = v else { return Ok(false) };
                toca(Some(&json!({ "t": "respuesta", "id": v["id"], "ok": ok }).to_string())).map(|_| true)
            };
            let doc = json!({ "chat": { "canales": [{ "sitio": "twitch", "nombre": "Prueba", "on": true }], "bot": { "leer": true, "decir": true, "voz": "" } }, "idioma": "es", "piezas": [] });
            contestar(toca, "datos_hoja", doc)?;
            contestar(toca, "voces_sistema", json!([]))?;
            contestar(toca, "voces", json!({ "compacta": true, "naturales": [], "nuevas": { "puestas": true, "voces": [{ "id": "M2" }], "idiomas": ["es", "fr"] } }))?;
            let red = l.borrow().iter().find(|v| v["url"].is_string()).expect("se conecta")["red"].clone();
            toca(Some(&json!({ "t": "red", "id": red, "abre": true }).to_string()))?;
            for (id, texto, voz, dice) in [("b1", "tu joues trop bien", "nueva:M2@fr", "Ana dit: tu joues trop bien"), ("b2", "qué juego es ese", "nueva:M2@es", "Ana dice: qué juego es ese")] {
                toca(Some(&json!({ "t": "red", "id": red, "texto": format!("@display-name=Ana;id={id} :x!x@x PRIVMSG #prueba :{texto}\r\n") }).to_string()))?;
                let v = l.borrow().iter().find(|v| v["que"] == "preparar").cloned().expect("habla");
                assert_eq!((&v["datos"]["voz"], &v["datos"]["texto"]), (&json!(voz), &json!(dice)));
                contestar(toca, "preparar", json!(7))?;
                assert_eq!(l.borrow().iter().find(|v| v["que"] == "tocar").expect("suena")["datos"]["n"], 7);
                contestar(toca, "tocar", Value::Null)?;
            }
            // Mientras suena uno se prepara el próximo, y uno que falla no deja mudo al bot.
            let manda = |id: &str, texto: &str| toca(Some(&json!({ "t": "red", "id": red, "texto": format!("@display-name=Ana;id={id} :x!x@x PRIVMSG #prueba :{texto}\r\n") }).to_string())).map(drop);
            let cuantos = |que: &str| l.borrow().iter().filter(|v| v["que"] == que).count();
            manda("c1", "qué juego es ese")?;
            manda("c2", "de dónde eres amigo")?;
            manda("c3", "juega otra partida")?;
            assert_eq!((cuantos("preparar"), cuantos("tocar")), (1, 0));
            contestar(toca, "preparar", json!(8))?;
            assert_eq!((cuantos("preparar"), cuantos("tocar")), (1, 1), "prepara el segundo mientras suena el primero");
            contestar(toca, "preparar", json!(9))?;
            assert_eq!((cuantos("preparar"), cuantos("tocar")), (0, 1), "no suenan dos a la vez");
            let v = { let mut l = l.borrow_mut(); let i = l.iter().position(|v| v["que"] == "tocar").unwrap(); l.remove(i) };
            toca(Some(&json!({ "t": "respuesta", "id": v["id"], "error": "se desconectó el sonido" }).to_string()))?;
            assert_eq!(l.borrow().iter().find(|v| v["que"] == "tocar").expect("sigue")["datos"]["n"], 9);
            assert_eq!(cuantos("preparar"), 1);
            contestar(toca, "preparar", json!(10))?;
            contestar(toca, "tocar", Value::Null)?;
            contestar(toca, "tocar", Value::Null)?;
            assert_eq!((cuantos("preparar"), cuantos("tocar")), (0, 0));
            // Silenciar mientras habla y volver a activar: lee el próximo aunque la voz de antes nunca haya contestado.
            let leer = |si: bool| toca(Some(&json!({ "t": "aviso", "ev": "hoja", "datos": { "chat": { "canales": [{ "sitio": "twitch", "nombre": "Prueba", "on": true }], "bot": { "leer": si, "decir": true, "voz": "" } }, "idioma": "es", "piezas": [] } }).to_string())).map(drop);
            for n in 0..3 {
                l.borrow_mut().clear();
                manda(&format!("d{n}"), "qué juego es ese")?;
                if n > 0 {
                    contestar(toca, "preparar", json!(20 + n))?;
                    assert_eq!(cuantos("tocar"), 1);
                }
                manda(&format!("e{n}"), "de dónde eres amigo")?;
                leer(false)?;
                assert_eq!(cuantos("callar"), 1);
                l.borrow_mut().clear();
                manda(&format!("f{n}"), "esto no se lee")?;
                assert_eq!(cuantos("preparar"), 0);
                leer(true)?;
                manda(&format!("g{n}"), "juega otra partida")?;
                contestar(toca, "preparar", json!(30 + n))?;
                assert_eq!(l.borrow().iter().find(|v| v["que"] == "tocar").expect("vuelve a leer")["datos"]["n"], 30 + n);
                contestar(toca, "tocar", Value::Null)?;
            }
            Ok(())
        })
        .unwrap();
    }
    /// En un equipo donde la voz nueva no contesta nunca, el mensaje se lee con otra, y el siguiente ya no la espera.
    #[test]
    fn una_voz_pegada_no_deja_mudo_al_bot() {
        let l = Rc::new(RefCell::new(Vec::<Value>::new()));
        let m = l.clone();
        con_motor(move |s| m.borrow_mut().push(serde_json::from_str(&s).unwrap()), |toca| {
            let sacar = |que: &str| { let mut l = l.borrow_mut(); let i = l.iter().position(|v| v["que"] == que); i.map(|i| l.remove(i)) };
            let contestar = |que: &str, ok: Value| toca(Some(&json!({ "t": "respuesta", "id": sacar(que).expect(que)["id"], "ok": ok }).to_string())).map(drop);
            contestar("datos_hoja", json!({ "chat": { "canales": [{ "sitio": "twitch", "nombre": "Prueba", "on": true }], "bot": { "leer": true, "decir": true, "voz": "" } }, "idioma": "es", "piezas": [] }))?;
            contestar("voces_sistema", json!([]))?;
            contestar("voces", json!({ "compacta": true, "naturales": [], "nuevas": { "puestas": true, "voces": [{ "id": "M2" }], "idiomas": ["es"] } }))?;
            let red = l.borrow().iter().find(|v| v["url"].is_string()).expect("se conecta")["red"].clone();
            toca(Some(&json!({ "t": "red", "id": red, "abre": true }).to_string()))?;
            let manda = |id: &str| toca(Some(&json!({ "t": "red", "id": red, "texto": format!("@display-name=Ana;id={id} :x!x@x PRIVMSG #prueba :qué juego es ese\r\n") }).to_string())).map(drop);
            manda("a")?;
            assert_eq!(sacar("preparar").expect("prueba la nueva")["datos"]["voz"], "nueva:M2@es");
            std::thread::sleep(Duration::from_millis(12100));
            toca(None)?;
            assert_eq!(l.borrow().iter().find(|v| v["que"] == "preparar").expect("sigue con otra")["datos"]["voz"], "compacta:es-419");
            contestar("preparar", json!(1))?;
            contestar("tocar", Value::Null)?;
            manda("b")?;
            assert_eq!(l.borrow().iter().find(|v| v["que"] == "preparar").expect("no espera otra vez")["datos"]["voz"], "compacta:es-419");
            Ok(())
        })
        .unwrap();
    }
}
