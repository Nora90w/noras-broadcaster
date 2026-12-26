//! La ventana ligera: un programa aparte, sin navegador, que se dibuja con el procesador y solo cuando algo cambia.
//! Se le habla por su entrada y su salida, una línea JSON por mensaje. Si no puede abrir, la app usa la ventana web de siempre.
use crate::{chat, estudio::Estudio, voz, LIGHT};
use serde_json::{json, Value};
use std::io::{BufRead, BufReader, Write};
use std::path::PathBuf;
use std::process::{Child, ChildStdin, Command, Stdio};
use std::sync::atomic::{AtomicBool, Ordering::Relaxed};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};
use tauri::{AppHandle, Emitter, Listener, Manager};
use tauri_plugin_dialog::DialogExt;

static ENTRA: Mutex<Option<ChildStdin>> = Mutex::new(None);
/// Ya falló una vez: hasta cerrar la app se usa la ventana web.
static ROTA: AtomicBool = AtomicBool::new(false);
const EVENTOS: [&str; 11] = ["doc", "reloj", "motor", "mensaje", "mensajes", "quitado", "suceso", "estado-chat", "actualizando", "voces", "bajando-voz"];

fn programa(app: &AppHandle) -> PathBuf {
    std::env::var_os("NORA_VENTANA").map(PathBuf::from).unwrap_or_else(|| app.path().resource_dir().unwrap_or_default().join(if cfg!(windows) { "nora-ventana.exe" } else { "nora-ventana" }))
}
fn enviar(v: &Value) {
    let mut l = ENTRA.lock().unwrap();
    if let Some(p) = l.as_mut() {
        if writeln!(p, "{v}").and_then(|_| p.flush()).is_err() {
            *l = None;
        }
    }
}
pub fn abierta() -> bool {
    ENTRA.lock().unwrap().is_some()
}
/// Lo que la app cuenta a sus ventanas le llega también a esta.
pub fn preparar(app: &AppHandle) {
    for ev in EVENTOS {
        app.listen_any(ev, move |e| {
            let mut l = ENTRA.lock().unwrap();
            if let Some(p) = l.as_mut() {
                // El contenido ya es JSON: va tal cual, sin volver a armarlo.
                if writeln!(p, "{{\"ev\":\"{ev}\",\"datos\":{}}}", e.payload()).and_then(|_| p.flush()).is_err() {
                    *l = None;
                }
            }
        });
    }
}
/// Abre la ventana, o la trae al frente. Devuelve si se pudo.
pub fn mostrar(app: &AppHandle) -> bool {
    if abierta() {
        enviar(&json!({ "ev": "mostrar" }));
        return true;
    }
    let ligera = std::env::var_os("NORA_VENTANA").is_some() || app.state::<Arc<Estudio>>().doc()["interfaz"]["ventana"] != "web";
    if !ligera || ROTA.load(Relaxed) {
        return false;
    }
    let Ok(mut p) = Command::new(programa(app)).stdin(Stdio::piped()).stdout(Stdio::piped()).spawn() else { return false };
    let sale = BufReader::new(p.stdout.take().unwrap());
    *ENTRA.lock().unwrap() = p.stdin.take();
    let a = app.clone();
    std::thread::spawn(move || seguir(a, p, sale));
    true
}
pub fn cerrar() {
    enviar(&json!({ "ev": "cerrar" }));
}
fn seguir(app: AppHandle, mut p: Child, sale: impl BufRead) {
    let desde = Instant::now();
    let mut cargo = false;
    for l in sale.lines().map_while(Result::ok) {
        let Ok(mut v) = serde_json::from_str::<Value>(&l) else { continue };
        if let Some(ev) = v["emitir"].as_str() {
            match ev {
                "mirar" => crate::mirar(&app, v["datos"] == true),
                // Solo los avisos que la ventana puede dar.
                "centro" | "simular" => drop(app.emit(ev, &v["datos"])),
                _ => {}
            }
            continue;
        }
        let (Some(id), Some(que)) = (v["id"].as_u64(), v["que"].as_str().map(String::from)) else { continue };
        cargo |= que == "cargar";
        let (a, d) = (app.clone(), v["datos"].take());
        // `cambiar` va en orden: cada cambio lleva el documento entero.
        tauri::async_runtime::spawn(async move {
            let r = atender(&a, &que, d).await;
            enviar(&match r {
                Ok(x) => json!({ "id": id, "ok": x }),
                Err(e) => json!({ "id": id, "error": e }),
            });
        });
    }
    let bien = p.wait().is_ok_and(|s| s.success());
    *ENTRA.lock().unwrap() = None;
    crate::mirar(&app, false);
    // Si se cayó sola, la persona no se queda sin ventana.
    if !bien && !LIGHT.load(Relaxed) {
        if !cargo || desde.elapsed() < Duration::from_secs(20) {
            ROTA.store(true, Relaxed);
        }
        return crate::mostrar(&app);
    }
    crate::sin_ventana(&app);
}
#[cfg(windows)]
struct Duena(raw_window_handle::RawWindowHandle);
#[cfg(windows)]
impl raw_window_handle::HasWindowHandle for Duena {
    fn window_handle(&self) -> Result<raw_window_handle::WindowHandle<'_>, raw_window_handle::HandleError> {
        Ok(unsafe { raw_window_handle::WindowHandle::borrow_raw(self.0) })
    }
}
#[cfg(windows)]
impl raw_window_handle::HasDisplayHandle for Duena {
    fn display_handle(&self) -> Result<raw_window_handle::DisplayHandle<'_>, raw_window_handle::HandleError> {
        #[cfg(windows)]
        return Ok(raw_window_handle::DisplayHandle::windows());
        #[cfg(not(windows))]
        Err(raw_window_handle::HandleError::Unavailable)
    }
}
/// El diálogo de archivos del sistema. `modo`: abrir, varios, guardar o carpeta.
fn elegir(app: &AppHandle, d: &Value) -> Value {
    let s = |k: &str| d[k].as_str().unwrap_or("").to_string();
    let mut f = app.dialog().file();
    #[cfg(windows)]
    if let Some(h) = std::num::NonZeroIsize::new(d["ventana"].as_i64().unwrap_or(0) as isize) {
        f = f.set_parent(&Duena(raw_window_handle::RawWindowHandle::Win32(raw_window_handle::Win32WindowHandle::new(h))));
    }
    for x in d["filtros"].as_array().into_iter().flatten() {
        let ext: Vec<&str> = x[1].as_array().into_iter().flatten().filter_map(Value::as_str).collect();
        f = f.add_filter(x[0].as_str().unwrap_or(""), &ext);
    }
    if !s("carpeta").is_empty() {
        f = f.set_directory(s("carpeta"));
    }
    if !s("nombre").is_empty() {
        f = f.set_file_name(s("nombre"));
    }
    let l = match s("modo").as_str() {
        "carpeta" => f.blocking_pick_folder().into_iter().collect(),
        "varios" => f.blocking_pick_files().unwrap_or_default(),
        "guardar" => f.blocking_save_file().into_iter().collect(),
        _ => f.blocking_pick_file().into_iter().collect::<Vec<_>>(),
    };
    l.into_iter().filter_map(|p| p.into_path().ok()).map(|p| Value::from(p.to_string_lossy())).collect()
}
/// Las mismas órdenes que usa la ventana web.
async fn atender(app: &AppHandle, que: &str, d: Value) -> Result<Value, String> {
    use crate as m;
    let e = || app.state::<Arc<Estudio>>();
    let s = |k: &str| d[k].as_str().unwrap_or("").to_string();
    fn v<T: serde::Serialize>(x: T) -> Result<Value, String> {
        serde_json::to_value(x).map_err(|e| e.to_string())
    }
    match que {
        "cargar" => Ok(m::cargar(app.clone(), e())),
        "cambiar" => m::cambiar(e(), d).await.and_then(v),
        "accion" => m::accion(e(), s("nombre"), d["datos"].clone()).await,
        "motor" => {
            if !matches!(d["orden"].as_str(), Some("vista" | "opciones" | "boton" | "tipos" | "monitor")) {
                return Err("Orden desconocida.".into());
            }
            let e = e().inner().clone();
            m::aparte(move || e.motor()?.ask(d)).await
        }
        "poner_clave" => m::poner_clave(s("id"), s("clave")).await.and_then(v),
        "atajos" => v(m::atajos(app.clone(), serde_json::from_value(d["lista"].clone()).unwrap_or_default())),
        "elegir" => {
            let a = app.clone();
            m::aparte(move || Ok(elegir(&a, &d))).await
        }
        "leer_archivo" => m::leer_archivo(s("ruta")).and_then(v),
        "escribir_archivo" => m::escribir_archivo(s("ruta"), s("texto")).and_then(v),
        "guardar_guardados" => m::guardar_guardados(d["datos"].clone()).and_then(v),
        "convertir" => v(m::convertir(e(), s("archivo"), s("formato"))),
        "escenas_obs" => v(m::escenas_obs(app.clone())),
        "salir_app" => v(m::salir(app)),
        "abrir_datos" => m::abrir_datos(s("que")).and_then(v),
        "abrir_manual" => m::abrir_manual(app.clone()).and_then(v),
        "equipo" => m::equipo(e()).await,
        "abrir_carpeta" => m::abrir_carpeta(s("ruta")).and_then(v),
        "abrir_panel" => m::abrir_panel(s("sitio")).and_then(v),
        "gpu_programada" => v(m::gpu_programada()),
        "abrir_graficos" => m::abrir_graficos().and_then(v),
        "registro" => v(m::registro()),
        "aligerar" => v(m::aligerar(app.clone())),
        "esconder" => v(m::esconder(app.clone(), d["on"] == true)),
        "buscar_version" => m::buscar_version(app.clone()).await.and_then(v),
        "actualizar" => m::actualizar(app.clone(), e()).await.and_then(v),
        "open_chat" => chat::open_chat(app.clone(), s("site"), s("name"), d["ver"] == true).await.and_then(v),
        "responder_chat" => chat::responder_chat(s("site"), s("name")).await.and_then(v),
        "datos_remoto" => m::datos_remoto(e(), d["nueva"] == true),
        "voces" => Ok(voz::voces(app.clone())),
        "voz_bajar" => voz::voz_bajar(app.clone(), s("id")).await.and_then(v),
        "voz_quitar" => voz::voz_quitar(app.clone(), s("id")).and_then(v),
        "probar_voz" => {
            // Con el lector del chat abierto habla él, igual que con los mensajes. Sin chats suena desde aquí.
            if crate::cerebro::abierto() {
                return app.emit("centro", json!({ "que": "voz", "texto": s("texto") })).map(|_| Value::Null).map_err(|e| e.to_string());
            }
            let doc = e().doc();
            voz::probar(app, &doc["chat"]["bot"], doc["interfaz"]["idioma"].as_str().unwrap_or("es"), &s("texto")).await.and_then(v)
        }
        _ => Err("Orden desconocida.".into()),
    }
}
