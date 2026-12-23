//! Control remoto: una página para el celular y una API local (HTTP y WebSocket).
//! Apagado de fábrica. Todo pide una clave larga; sin permiso expreso solo atiende a este mismo equipo.
use crate::estudio::Estudio;
use crate::store;
use serde_json::{json, Value};
use std::io::{ErrorKind, Read, Write};
use std::net::{IpAddr, Ipv4Addr, TcpListener, TcpStream, UdpSocket};
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering::Relaxed};
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tungstenite::{Error, Message};

pub const PUERTO: u16 = 4747;
type Config = (bool, u16);
static ABIERTO: Mutex<Option<(Config, Arc<AtomicBool>)>> = Mutex::new(None);
static CLIENTES: AtomicUsize = AtomicUsize::new(0);
const PAGINA: &str = include_str!("remoto.html");

pub fn clave(nueva: bool) -> Result<String, String> {
    let k = store::get_key("control-remoto");
    if !nueva && k.len() >= 32 {
        return Ok(k);
    }
    let mut b = [0u8; 20];
    getrandom::fill(&mut b).map_err(|e| e.to_string())?;
    let k: String = b.iter().map(|x| format!("{x:02x}")).collect();
    store::set_key("control-remoto", &k)?;
    Ok(k)
}
/// Compara sin delatar en qué letra falló.
fn igual(a: &str, b: &str) -> bool {
    a.len() == b.len() && a.bytes().zip(b.bytes()).fold(0, |x, (p, q)| x | (p ^ q)) == 0
}
/// Abre, cambia o cierra el servidor según el documento.
pub fn atender(e: &Arc<Estudio>, doc: &Value) -> Result<(), String> {
    let r = &doc["remoto"];
    let quiere = (r["on"] == true).then(|| (r["celular"] == true, r["puerto"].as_u64().unwrap_or(PUERTO as u64) as u16));
    let mut a = ABIERTO.lock().unwrap();
    if a.as_ref().map(|x| x.0) == quiere {
        return Ok(());
    }
    if let Some((_, fin)) = a.take() {
        fin.store(true, Relaxed);
        std::thread::sleep(Duration::from_millis(250));
    }
    let Some((celular, puerto)) = quiere else { return Ok(()) };
    clave(false)?;
    let ip = if celular { Ipv4Addr::UNSPECIFIED } else { Ipv4Addr::LOCALHOST };
    let l = TcpListener::bind((ip, puerto)).map_err(|_| format!("El puerto {puerto} del control remoto está ocupado. Elige otro en Ajustes."))?;
    l.set_nonblocking(true).map_err(|e| e.to_string())?;
    let fin = Arc::new(AtomicBool::new(false));
    *a = Some(((celular, puerto), fin.clone()));
    let e = e.clone();
    std::thread::spawn(move || {
        while !fin.load(Relaxed) {
            match l.accept() {
                Ok((s, _)) if CLIENTES.load(Relaxed) < 24 => {
                    let (e, fin) = (e.clone(), fin.clone());
                    CLIENTES.fetch_add(1, Relaxed);
                    std::thread::spawn(move || {
                        let _ = s.set_nonblocking(false);
                        let _ = s.set_read_timeout(Some(Duration::from_secs(5)));
                        let _ = s.set_write_timeout(Some(Duration::from_secs(5)));
                        let _ = responder(s, &e, &fin);
                        CLIENTES.fetch_sub(1, Relaxed);
                    });
                }
                Ok(_) => {}
                Err(_) => std::thread::sleep(Duration::from_millis(150)),
            }
        }
    });
    Ok(())
}
fn enviar(mut s: TcpStream, estado: &str, tipo: &str, cuerpo: &str) -> std::io::Result<()> {
    write!(s, "HTTP/1.1 {estado}\r\nContent-Type: {tipo}; charset=utf-8\r\nContent-Length: {}\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self' ws:; frame-ancestors 'none'\r\n\r\n{cuerpo}", cuerpo.len())
}
fn responder(mut s: TcpStream, e: &Arc<Estudio>, fin: &AtomicBool) -> Result<(), String> {
    let err = |e: std::io::Error| e.to_string();
    // Mira la primera parte sin sacarla: un WebSocket la necesita entera.
    let mut b = [0u8; 8192];
    let mut n = 0;
    for _ in 0..50 {
        n = s.peek(&mut b).map_err(err)?;
        if n == 0 || b[..n].windows(4).any(|w| w == b"\r\n\r\n") {
            break;
        }
        std::thread::sleep(Duration::from_millis(20));
    }
    let Some(fin_cabeza) = b[..n].windows(4).position(|w| w == b"\r\n\r\n") else { return Ok(()) };
    let cabeza = String::from_utf8_lossy(&b[..fin_cabeza]).to_string();
    let mut lineas = cabeza.lines();
    let mut primera = lineas.next().unwrap_or("").split(' ');
    let (metodo, ruta) = (primera.next().unwrap_or(""), primera.next().unwrap_or("").split('?').next().unwrap_or(""));
    let campos: Vec<(String, &str)> = lineas.filter_map(|l| l.split_once(':')).map(|(k, v)| (k.to_ascii_lowercase(), v.trim())).collect();
    let campo = |k: &str| campos.iter().find(|c| c.0 == k).map_or("", |c| c.1);
    if ruta == "/ws" {
        return hablar(s, e, fin);
    }
    let largo = campo("content-length").parse::<usize>().unwrap_or(0);
    if largo > 65536 {
        return enviar(s, "413 Payload Too Large", "text/plain", "").map_err(err);
    }
    let mut todo = vec![0; fin_cabeza + 4 + largo];
    s.read_exact(&mut todo).map_err(err)?;
    if metodo == "GET" && ruta == "/" {
        return enviar(s, "200 OK", "text/html", &crate::idioma::pagina(PAGINA, crate::idioma::actual(&e.doc()))).map_err(err);
    }
    let dada = campo("authorization").strip_prefix("Bearer ").unwrap_or("");
    if !igual(dada, &clave(false)?) {
        std::thread::sleep(Duration::from_millis(600));
        return enviar(s, "401 Unauthorized", "application/json", r#"{"error":"Falta la clave o no es correcta."}"#).map_err(err);
    }
    let json = |s: TcpStream, estado: &str, v: Value| enviar(s, estado, "application/json", &v.to_string()).map_err(err);
    match (metodo, ruta) {
        ("GET", "/api/estado") => {
            let mut v = e.remoto();
            v["motor"] = e.datos.lock().unwrap().clone();
            json(s, "200 OK", v)
        },
        ("POST", "/api/accion") => match hacer(e, &todo[fin_cabeza + 4..]) {
            Ok(v) => json(s, "200 OK", json!({ "ok": true, "resultado": v })),
            Err(x) => json(s, "400 Bad Request", json!({ "error": x })),
        },
        _ => json(s, "404 Not Found", json!({ "error": "No existe." })),
    }
}
fn hacer(e: &Arc<Estudio>, cuerpo: &[u8]) -> Result<Value, String> {
    let v: Value = serde_json::from_slice(cuerpo).map_err(|_| "El mensaje no es JSON.")?;
    e.accion(v["accion"].as_str().unwrap_or(""), &v["datos"])
}
/// Una conexión viva: primero la clave, después órdenes; el estado se manda solo cuando cambia.
fn hablar(s: TcpStream, e: &Arc<Estudio>, fin: &AtomicBool) -> Result<(), String> {
    let t = s.try_clone().map_err(|e| e.to_string())?;
    let mut ws = tungstenite::accept(s).map_err(|e| e.to_string())?;
    let ok = matches!(ws.read(), Ok(Message::Text(m)) if serde_json::from_str::<Value>(&m).is_ok_and(|v| igual(v["clave"].as_str().unwrap_or(""), &clave(false).unwrap_or_default())));
    if !ok {
        std::thread::sleep(Duration::from_millis(600));
        let _ = ws.send(Message::text(r#"{"error":"clave"}"#));
        let _ = ws.close(None);
        let _ = ws.flush();
        return Ok(());
    }
    let _ = t.set_read_timeout(Some(Duration::from_millis(250)));
    let (mut antes, mut callado) = (String::new(), 0);
    while !fin.load(Relaxed) {
        let ahora = e.remoto().to_string();
        callado += 1;
        if ahora != antes {
            ws.send(Message::text(ahora.clone())).map_err(|e| e.to_string())?;
            (antes, callado) = (ahora, 0);
        } else if callado > 60 {
            // Un teléfono que se fue no avisa: así se nota.
            ws.send(Message::Ping(Default::default())).map_err(|e| e.to_string())?;
            callado = 0;
        }
        match ws.read() {
            Ok(Message::Text(m)) => {
                if let Err(x) = hacer(e, m.as_bytes()) {
                    let _ = ws.send(Message::text(json!({ "error": x }).to_string()));
                }
            }
            Ok(Message::Close(_)) => break,
            Ok(_) => {}
            Err(Error::Io(x)) if matches!(x.kind(), ErrorKind::WouldBlock | ErrorKind::TimedOut) => {}
            Err(_) => break,
        }
    }
    Ok(())
}
/// La dirección para abrir en el celular y su código QR. La clave va detrás del #, que el navegador no manda por la red.
pub fn datos(doc: &Value, nueva: bool) -> Result<Value, String> {
    let k = clave(nueva)?;
    let r = &doc["remoto"];
    let puerto = r["puerto"].as_u64().unwrap_or(PUERTO as u64);
    // Preguntar por la ruta no envía nada: solo dice con qué dirección saldría este equipo.
    let ip = if r["celular"] == true {
        UdpSocket::bind("0.0.0.0:0").and_then(|s| { s.connect("192.0.2.1:9")?; s.local_addr() }).map_or(IpAddr::V4(Ipv4Addr::LOCALHOST), |a| a.ip())
    } else {
        IpAddr::V4(Ipv4Addr::LOCALHOST)
    };
    let url = format!("http://{ip}:{puerto}/#{k}");
    let qr = qrcode::QrCode::new(&url).map_err(|e| e.to_string())?;
    let (w, c) = (qr.width(), qr.to_colors());
    let puntos: String = c.iter().enumerate().filter(|(_, c)| **c == qrcode::Color::Dark).map(|(i, _)| format!("M{} {}h1v1h-1z", i % w + 2, i / w + 2)).collect();
    Ok(json!({ "url": url, "clave": k, "qr": { "lado": w + 4, "d": puntos } }))
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn compara_claves() {
        assert!(igual("abc", "abc") && !igual("abc", "abd") && !igual("abc", "ab") && igual("", ""));
    }
}
