#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]
mod atajos;
mod cerebro;
mod chat;
mod codificar;
mod consumo;
mod estudio;
mod grafica;
mod hoja;
mod idioma;
mod macros;
mod motor;
mod reloj;
mod remoto;
mod store;
mod ventana;
mod natural;
#[cfg(windows)]
mod sapi;
mod voz;

use estudio::Estudio;
use serde_json::{json, Value};
use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, Ordering::Relaxed};
use std::sync::Arc;
use tauri::menu::{Menu, MenuItem};
use tauri::tray::{MouseButton, TrayIconBuilder, TrayIconEvent};
use tauri::{AppHandle, Emitter, Manager, State, WebviewUrl, WebviewWindow, WebviewWindowBuilder};
use tauri_plugin_updater::UpdaterExt;

/// Todas las ventanas deben usar los mismos argumentos porque comparten el mismo navegador.
/// Sin CalculateNativeWinOcclusion, Windows dejaría de dibujar la ventana oculta de los overlays.
pub const BROWSER: &str = "--disable-features=msWebOOUI,msPdfOOUI,CalculateNativeWinOcclusion --autoplay-policy=no-user-gesture-required";
/// Opciones de la ventana web. NORA_WEB agrega otras al hacer pruebas.
pub fn navegador() -> String {
    match std::env::var("NORA_WEB") {
        Ok(x) => format!("{BROWSER} {x}"),
        _ => BROWSER.into(),
    }
}
/// La app sigue junto al reloj aunque no tenga ventana.
static LIGHT: AtomicBool = AtomicBool::new(false);

type E<'a> = State<'a, Arc<Estudio>>;

/// Corre algo que espera al motor sin trabar la ventana.
async fn aparte<T: Send + 'static>(f: impl FnOnce() -> Result<T, String> + Send + 'static) -> Result<T, String> {
    tauri::async_runtime::spawn_blocking(f).await.map_err(|e| e.to_string())?
}
#[tauri::command]
fn cargar(app: AppHandle, estudio: E) -> Value {
    let mut v = store::cargar();
    v["resumen"] = estudio.resumen();
    let video = app.path().video_dir().or_else(|_| app.path().home_dir());
    v["carpeta"] = video.map(|d| d.join("Nora's Broadcaster").to_string_lossy().into_owned()).unwrap_or_default().into();
    v["version"] = app.package_info().version.to_string().into();
    v["sistema"] = std::env::consts::OS.into();
    v["idioma"] = idioma::del_sistema().into();
    v["claves"] = v["estudio"]["destinos"].as_array().into_iter().flatten().filter_map(|d| d["id"].as_str()).filter(|id| store::has_key(id)).collect::<Vec<_>>().into();
    v
}
#[tauri::command]
async fn cambiar(estudio: E<'_>, doc: Value) -> Result<(), String> {
    let e = estudio.inner().clone();
    aparte(move || e.cambiar(doc)).await
}
#[tauri::command]
async fn accion(estudio: E<'_>, nombre: String, datos: Value) -> Result<Value, String> {
    let e = estudio.inner().clone();
    aparte(move || e.accion(&nombre, &datos)).await
}
/// Consultas directas al motor. Las órdenes que cambian algo van por `cambiar` o `accion`.
#[tauri::command]
async fn motor(window: WebviewWindow, estudio: E<'_>, orden: Value) -> Result<Value, String> {
    let mut orden = orden;
    match orden["orden"].as_str() {
        Some("vista") => orden["ventana"] = handle(&window).into(),
        Some("opciones" | "boton" | "tipos" | "monitor") => {}
        _ => return Err("Orden desconocida.".into()),
    }
    let e = estudio.inner().clone();
    aparte(move || e.motor()?.ask(orden)).await
}
pub fn handle(w: &WebviewWindow) -> u64 {
    use raw_window_handle::{HasWindowHandle, RawWindowHandle};
    match w.window_handle().map(|h| h.as_raw()) {
        Ok(RawWindowHandle::Win32(h)) => h.hwnd.get() as u64,
        Ok(RawWindowHandle::Xlib(h)) => h.window as u64,
        Ok(RawWindowHandle::Xcb(h)) => h.window.get() as u64,
        _ => 0,
    }
}
/// Lo que la ventana de widgets necesita al abrirse.
#[tauri::command]
fn datos_hoja(estudio: E) -> Value {
    hoja::datos(&estudio.doc())
}
/// Dirección y código QR del control remoto. `nueva` cambia la clave y deja afuera a los que tenían la anterior.
#[tauri::command]
fn datos_remoto(estudio: E, nueva: bool) -> Result<Value, String> {
    remoto::datos(&estudio.doc(), nueva)
}
/// Guarda el chat del día en un archivo de texto, solo si la persona lo pidió.
#[tauri::command]
fn anotar_chat(lineas: String) -> Result<(), String> {
    use std::io::Write;
    let f = store::dir().join("chats").join(format!("{}.txt", chrono::Local::now().format("%Y-%m-%d")));
    std::fs::create_dir_all(f.parent().unwrap()).and_then(|_| std::fs::OpenOptions::new().create(true).append(true).open(f)).and_then(|mut f| f.write_all(lineas.as_bytes())).map_err(|e| e.to_string())
}
#[tauri::command]
async fn poner_clave(id: String, clave: String) -> Result<&'static str, String> {
    aparte(move || store::set_key(&id, &clave).map(|_| store::donde(&id))).await
}
#[tauri::command]
fn atajos(app: AppHandle, lista: Vec<(String, String, Value)>) -> Vec<String> {
    atajos::poner(&app, lista)
}
#[tauri::command]
fn medir_imagen(ruta: String) -> Result<(usize, usize), String> {
    imagesize::size(ruta).map(|s| (s.width, s.height)).map_err(|_| "No pude abrir esa imagen.".into())
}
#[tauri::command]
fn leer_archivo(ruta: String) -> Result<String, String> {
    std::fs::read_to_string(ruta).map_err(|e| format!("No pude abrir ese archivo: {e}"))
}
#[tauri::command]
fn escribir_archivo(ruta: String, texto: String) -> Result<(), String> {
    std::fs::write(ruta, texto).map_err(|e| format!("No pude guardar ese archivo: {e}"))
}
#[tauri::command]
fn guardar_guardados(datos: Value) -> Result<(), String> {
    store::guardar_guardados(&datos)
}
#[tauri::command]
fn convertir(estudio: E, archivo: String, formato: String) {
    estudio.inner().convertir(archivo, formato);
}
/// Pantalla completa y siempre visible.
#[tauri::command]
fn modo_ventana(window: WebviewWindow, completa: bool, encima: bool) -> Result<(), String> {
    window.set_fullscreen(completa).and_then(|_| window.set_always_on_top(encima)).map_err(|e| e.to_string())
}
/// Escenas de OBS que se pueden traer. Solo se leen: nunca se cambia nada de OBS.
#[tauri::command]
fn escenas_obs(app: AppHandle) -> Vec<Value> {
    let Ok(base) = app.path().config_dir() else { return vec![] };
    let mut v: Vec<_> = std::fs::read_dir(base.join("obs-studio/basic/scenes")).into_iter().flatten().flatten().map(|e| e.path()).filter(|p| p.extension().is_some_and(|x| x == "json")).collect();
    v.sort();
    v.into_iter().map(|p| json!({ "nombre": p.file_stem().unwrap_or_default().to_string_lossy(), "ruta": p.to_string_lossy() })).collect()
}
#[tauri::command]
fn abrir_datos(que: String) -> Result<(), String> {
    let dir = if que == "registros" { store::dir().join("registros") } else { store::dir().to_path_buf() };
    abrir_carpeta(dir.to_string_lossy().into_owned())
}
#[tauri::command]
fn abrir_manual(app: AppHandle) -> Result<(), String> {
    let l = idioma::actual(&app.state::<Arc<Estudio>>().doc());
    let f = app.path().resource_dir().map_err(|e| e.to_string())?.join(format!("licencias/MANUAL-{l}.html"));
    if !f.exists() {
        return Err("No encuentro el manual.".into());
    }
    abrir(&f.to_string_lossy()).ok_or("No pude abrir el manual.".into())
}
/// Datos del equipo que el motor no conoce: el uso de esta ventana y el espacio libre.
#[tauri::command]
async fn equipo(estudio: E<'_>) -> Result<Value, String> {
    let dir = estudio.doc()["grabar"]["carpeta"].as_str().unwrap_or("").to_string();
    aparte(move || Ok(consumo::equipo(&dir)))
    .await
}
#[tauri::command]
fn abrir_carpeta(ruta: String) -> Result<(), String> {
    const MAL: &str = "No puedo abrir esa carpeta.";
    // Con una barra «/» en la ruta, el Explorador de Windows abre Documentos sin avisar.
    let ruta = if cfg!(windows) { ruta.replace('/', "\\") } else { ruta };
    let p = std::path::Path::new(&ruta);
    if p.is_file() {
        #[cfg(windows)]
        {
            use std::os::windows::process::CommandExt;
            // El Explorador quiere las comillas solo en la ruta, no en todo el argumento.
            return std::process::Command::new("explorer").raw_arg(format!("/select,\"{ruta}\"")).spawn().map(|_| ()).map_err(|_| MAL.into());
        }
        #[cfg(not(windows))]
        return p.parent().and_then(|d| abrir(&d.to_string_lossy())).ok_or(MAL.into());
    }
    // Un video que ya no está (se borró, o era el temporal de una conversión): se abre su carpeta.
    if let Some(d) = p.parent().filter(|d| !p.exists() && d.is_dir() && p.extension().is_some_and(|x| estudio::VIVOS.iter().any(|v| x == *v))) {
        return abrir(&d.to_string_lossy()).ok_or(MAL.into());
    }
    std::fs::create_dir_all(p).map_err(|_| MAL.to_string())?;
    abrir(&ruta).ok_or(MAL.into())
}
fn abrir(que: &str) -> Option<()> {
    std::process::Command::new(if cfg!(windows) { "explorer" } else { "xdg-open" }).arg(que).spawn().ok().map(|_| ())
}
/// Abre en el navegador de siempre la página donde cada sitio deja cambiar el título o copiar la clave.
#[tauri::command]
fn abrir_panel(sitio: String) -> Result<(), String> {
    let url = match sitio.as_str() {
        "Twitch" => "https://dashboard.twitch.tv/settings/stream",
        "YouTube" => "https://studio.youtube.com/channel/UC/livestreaming",
        "Kick" => "https://kick.com/settings/stream",
        "TikTok" => "https://www.tiktok.com/live/creators",
        "Facebook" => "https://www.facebook.com/live/producer",
        _ => return Err("Esa plataforma no tiene panel conocido.".into()),
    };
    abrir(url).ok_or("No pude abrir el navegador.".into())
}
#[tauri::command]
fn gpu_programada() -> bool {
    grafica::programada()
}
/// Abre la página de Windows donde se cambia. La app no la toca: exige reiniciar.
#[tauri::command]
fn abrir_graficos() -> Result<(), String> {
    abrir("ms-settings:display-advancedgraphics").ok_or("No pude abrir la configuración de Windows.".into())
}
#[tauri::command]
fn registro() -> String {
    let fin = |archivo: &str, largo: usize| {
        let t = std::fs::read_to_string(store::dir().join("registros").join(archivo)).unwrap_or_default();
        let from = t.char_indices().rev().nth(largo).map_or(0, |x| x.0);
        t[from..].to_string()
    };
    // El del bot va al final, que es lo que se ve al abrir.
    format!("{}\n--- Bot ---\n{}", fin("motor.txt", 50_000), fin("bot.txt", 10_000))
}
/// Cierra la interfaz y libera su memoria. El motor sigue y queda el icono junto al reloj.
#[tauri::command]
fn aligerar(app: AppHandle) {
    LIGHT.store(true, Relaxed);
    ventana::cerrar();
    if let Some(w) = app.get_webview_window("main") {
        let _ = w.destroy();
    }
}
/// Esconde o muestra las ventanas de la app en cualquier captura de pantalla.
#[tauri::command]
fn esconder(app: AppHandle, on: bool) {
    for w in app.webview_windows().values().filter(|w| w.label() != hoja::LABEL) {
        let _ = w.set_content_protected(on);
    }
}
#[tauri::command]
async fn buscar_version(app: AppHandle) -> Result<Option<Value>, String> {
    let u = app.updater().map_err(|e| e.to_string())?.check().await.map_err(|e| e.to_string())?;
    Ok(u.map(|u| json!({ "version": u.version, "notas": u.body })))
}
#[tauri::command]
async fn actualizar(app: AppHandle, estudio: E<'_>) -> Result<(), String> {
    if estudio.activa() {
        return Err("Detén la transmisión o la grabación antes de actualizar.".into());
    }
    // El instalador no puede reemplazar el motor mientras está abierto. Se cierra justo antes de abrir el instalador,
    // para que la app siga entera si algo falla en el camino.
    let (a, e) = (app.clone(), estudio.inner().clone());
    let u = app.updater_builder().on_before_exit(move || {
        e.cerrar();
        a.cleanup_before_exit();
    });
    let u = u.build().map_err(|e| e.to_string())?.check().await.map_err(|e| e.to_string())?;
    let u = u.ok_or("Ya tienes la última versión.")?;
    // La firma se comprueba aquí: un archivo alterado no se instala.
    let mut done = 0;
    let a = app.clone();
    let bytes = u
        .download(
            move |n, total| {
                done += n;
                let _ = a.emit("actualizando", total.map(|t| done as f64 / t as f64));
            },
            || {},
        )
        .await
        .map_err(|e| format!("No se pudo descargar: {e}"))?;
    // La descarga tarda: mientras tanto se pudo empezar una transmisión o una grabación.
    if estudio.activa() {
        return Err("Detén la transmisión o la grabación antes de actualizar.".into());
    }
    aparte(move || u.install(bytes).map_err(|e| format!("No se pudo actualizar: {e}"))).await?;
    // En Windows no llega aquí: el instalador cierra la app y la vuelve a abrir.
    let e = estudio.inner().clone();
    aparte(move || Ok(e.cerrar())).await?;
    app.restart();
}

fn mostrar(app: &AppHandle) {
    LIGHT.store(false, Relaxed);
    if let Some(w) = app.get_webview_window("main") {
        let _ = w.unminimize();
        let _ = w.show();
        let _ = w.set_focus();
        return;
    }
    if ventana::mostrar(app) {
        return;
    }
    let app = app.clone();
    std::thread::spawn(move || {
        let _ = WebviewWindowBuilder::new(&app, "main", WebviewUrl::default())
            .title("Nora's Broadcaster")
            .additional_browser_args(&navegador())
            .inner_size(1240.0, 780.0)
            .min_inner_size(760.0, 520.0)
            .build();
    });
}
fn doc_interfaz(app: &AppHandle, k: &str) -> bool {
    app.state::<Arc<Estudio>>().doc()["interfaz"][k] == true
}
/// Se cerró la ventana. Sin nada en marcha se cierra todo, salvo que la persona quiera dejarla junto al reloj.
fn sin_ventana(app: &AppHandle) {
    if !app.state::<Arc<Estudio>>().activa() && !LIGHT.load(Relaxed) && !doc_interfaz(app, "seguir_oculto") {
        salir(app);
    }
}
fn mirar(app: &AppHandle, si: bool) {
    let e = app.state::<Arc<Estudio>>().inner().clone();
    if e.mirando.load(Relaxed) != si {
        std::thread::spawn(move || e.mirar(si));
    }
}
#[tauri::command]
fn salir_app(app: AppHandle) {
    salir(&app);
}
fn salir(app: &AppHandle) {
    let (e, app) = (app.state::<Arc<Estudio>>().inner().clone(), app.clone());
    std::thread::spawn(move || {
        e.cerrar(); // deja bien cerrados los archivos
        app.exit(0);
    });
}

/// Dónde está el motor: junto a la app instalada o, al programar, en la carpeta que diga NORA_MOTOR.
fn lugares(app: &AppHandle) -> motor::Places {
    let root = std::env::var_os("NORA_MOTOR").map(PathBuf::from).unwrap_or_else(|| {
        let base = app.path().resource_dir().unwrap_or_default();
        base.join("motor")
    });
    let exe = root.join(if cfg!(windows) { "bin/64bit/nora-nucleo.exe" } else { "bin/nora-nucleo" });
    motor::Places { exe, root, config: store::dir().join("motor"), log: store::dir().join("registros/motor.txt") }
}

fn main() {
    // El juego va primero: la ventana y las páginas web heredan esta prioridad. El motor de video no.
    #[cfg(windows)]
    unsafe {
        use windows::Win32::System::Threading::*;
        let _ = SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    }
    // En Wayland la app corre sobre XWayland: la vista previa necesita una ventana hija.
    #[cfg(not(windows))]
    if std::env::var_os("WAYLAND_DISPLAY").is_some() && std::env::var_os("DISPLAY").is_some() && std::env::var_os("GDK_BACKEND").is_none() {
        std::env::set_var("GDK_BACKEND", "x11");
    }
    let estudio = Arc::new(Estudio::default());
    tauri::Builder::default()
        .plugin(tauri_plugin_single_instance::init(|app, args, _| {
            // Sirve para botoneras como Stream Deck: «noras-broadcaster --silencio».
            if !atajos::orden(app, &args) {
                mostrar(app);
            }
        }))
        .plugin(tauri_plugin_dialog::init())
        .plugin(tauri_plugin_global_shortcut::Builder::new().build())
        .plugin(tauri_plugin_updater::Builder::new().build())
        .manage(estudio)
        .on_window_event(|w, e| {
            if w.label() != "main" {
                if w.label().starts_with("web-") {
                    chat::al_cerrar(w, e);
                }
                return;
            }
            match e {
                // Minimizada no hace falta dibujar nada.
                tauri::WindowEvent::Resized(_) | tauri::WindowEvent::Focused(true) => mirar(w.app_handle(), !w.is_minimized().unwrap_or(false)),
                tauri::WindowEvent::Destroyed => mirar(w.app_handle(), false),
                _ => {}
            }
        })
        .invoke_handler(tauri::generate_handler![
            cargar, cambiar, accion, motor, poner_clave, datos_remoto, datos_hoja, anotar_chat, atajos, medir_imagen, leer_archivo, escribir_archivo, guardar_guardados, convertir, modo_ventana, escenas_obs, salir_app, abrir_datos, abrir_manual, equipo, abrir_carpeta, abrir_panel, gpu_programada, abrir_graficos, registro, aligerar, esconder, buscar_version, actualizar,
            chat::open_chat, chat::responder_chat, chat::close_chat, chat::speak, chat::callar, chat::kick_datos, chat::youtube_directo, chat::tiktok_vivo,
            voz::voces, voz::voz_bajar, voz::voz_quitar, voz::voz_wav
        ])
        .setup(|app| {
            let h = app.handle();
            store::abrir(app.path().app_config_dir()?);
            let e = app.state::<Arc<Estudio>>().inner().clone();
            let places = lugares(h);
            let _ = e.ffmpeg.set(places.exe.with_file_name(if cfg!(windows) { "ffmpeg.exe" } else { "ffmpeg" }));
            let (a, me) = (h.clone(), e.clone());
            // Primero el documento guardado: así el motor abre con las escenas aunque la ventana tarde.
            let doc = store::cargar()["estudio"].clone();
            if doc.is_object() {
                let _ = e.cambiar(doc);
            }
            let m = motor::Motor::open(places, Box::new(move |v| me.oir(v)));
            let b = h.clone();
            e.abrir(m, Box::new(move |name, v| drop(a.emit(name, v))), Box::new(move |doc| {
                // El chat va primero: si el control remoto o los adornos fallan, el bot lee igual.
                cerebro::atender(&b, doc);
                let remoto = remoto::atender(b.state::<Arc<Estudio>>().inner(), doc);
                hoja::atender(&b, doc).and(remoto)
            }));
            // El chat tampoco espera al motor de video: si tarda o no abre en este equipo, el bot lee igual.
            cerebro::atender(h, &e.doc());
            let i = idioma::actual(&e.doc());
            let menu = Menu::with_items(h, &[
                &MenuItem::with_id(h, "abrir", idioma::t(i, "Abrir Nora's Broadcaster"), true, None::<&str>)?,
                &MenuItem::with_id(h, "detener", idioma::t(i, "Detener transmisión y grabación"), true, None::<&str>)?,
                &MenuItem::with_id(h, "salir", idioma::t(i, "Salir"), true, None::<&str>)?,
            ])?;
            TrayIconBuilder::new()
                .icon(app.default_window_icon().unwrap().clone())
                .tooltip("Nora's Broadcaster")
                .menu(&menu)
                .show_menu_on_left_click(false)
                .on_tray_icon_event(|t, e| {
                    if let TrayIconEvent::DoubleClick { button: MouseButton::Left, .. } = e {
                        mostrar(t.app_handle());
                    }
                })
                .on_menu_event(|app, e| match e.id.as_ref() {
                    "abrir" => mostrar(app),
                    "detener" => atajos::correr(app, "detener", json!({})),
                    "salir" => salir(app),
                    _ => {}
                })
                .build(app)?;
            ventana::preparar(h);
            // Puede empezar escondida junto al reloj, sin gastar memoria en la ventana.
            if doc_interfaz(h, "inicio_oculto") {
                LIGHT.store(true, Relaxed);
            } else {
                mostrar(h);
            }
            Ok(())
        })
        .build(tauri::generate_context!())
        .expect("no se pudo iniciar la app")
        .run(|app, e| {
            // Sin ventana, la app sigue viva solo mientras transmite o graba.
            match e {
                tauri::RunEvent::ExitRequested { api, code: None, .. } => api.prevent_exit(),
                // La ventana de widgets no cuenta: sin la principal y sin nada en marcha, se cierra todo.
                tauri::RunEvent::WindowEvent { label, event: tauri::WindowEvent::Destroyed, .. } if label == "main" => sin_ventana(app),
                _ => {}
            }
        });
}
