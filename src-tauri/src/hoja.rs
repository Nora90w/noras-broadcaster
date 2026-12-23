//! La hoja: una sola ventana web escondida con todos los enlaces y widgets. Los chats los lee cerebro.rs, sin navegador.
//! Cada fuente web ocupa un rectángulo de la hoja y el motor lo recorta.
use crate::estudio::Estudio;
use serde_json::{json, Value};
use std::sync::{Arc, Mutex};
use tauri::{AppHandle, Emitter, Manager, PhysicalSize, WebviewUrl, WebviewWindow, WebviewWindowBuilder};

pub const LABEL: &str = "hoja";
const ANCHO: u32 = 1920;
const AIRE: u32 = 4;
/// Evita que dos cambios seguidos abran la ventana dos veces.
static ABRIENDO: Mutex<()> = Mutex::new(());

fn usadas(doc: &Value) -> Vec<&Value> {
    let en_escena = |id: &Value| doc["escenas"].as_array().into_iter().flatten().any(|e| e["elementos"].as_array().into_iter().flatten().any(|i| i["fuente"] == *id));
    doc["fuentes"].as_array().into_iter().flatten().filter(|f| f["tipo"] == "web" && en_escena(&f["id"])).collect()
}
/// Reparte las fuentes web en filas. Devuelve cada pieza y el tamaño total.
/// Los widgets propios van dos veces, sobre negro y sobre blanco, para tener transparencia real.
pub fn repartir(doc: &Value) -> (Vec<Value>, u32, u32) {
    let mut l: Vec<_> = usadas(doc)
        .into_iter()
        .map(|f| {
            let a = &f["ajustes"];
            let lado = |k: &str, d: f64| (a[k].as_f64().unwrap_or(d).clamp(16.0, 1920.0) as u32).div_ceil(2) * 2;
            let doble = !matches!(a["clase"].as_str(), Some("enlace"));
            (f, lado("w", 800.0), lado("h", 600.0), doble)
        })
        .collect();
    // Las más altas primero. A igual alto, el orden no debe depender de los cambios.
    l.sort_by_key(|(f, _, h, d)| (std::cmp::Reverse(if *d { h * 2 } else { *h }), f["id"].as_str().unwrap_or("").to_string()));
    let (mut x, mut y, mut alto, mut ancho) = (0, 0, 0, 0);
    let piezas = l
        .into_iter()
        .map(|(f, w, h, doble)| {
            let salto = if doble { h + AIRE } else { 0 };
            if x > 0 && x + w > ANCHO {
                (x, y, alto) = (0, y + alto + AIRE, 0);
            }
            let p = json!({ "id": f["id"], "x": x, "y": y, "w": w, "h": h, "salto": salto, "ajustes": f["ajustes"] });
            x += w + AIRE;
            alto = alto.max(h + salto);
            ancho = ancho.max(x);
            p
        })
        .collect();
    (piezas, ancho.max(64), (y + alto).max(64))
}
/// Cambia las fuentes web por su versión del motor.
pub fn traducir(doc: &mut Value) {
    let (piezas, _, _) = repartir(doc);
    for f in doc["fuentes"].as_array_mut().into_iter().flatten().filter(|f| f["tipo"] == "web") {
        let p = piezas.iter().find(|p| p["id"] == f["id"]).cloned().unwrap_or(Value::Null);
        f["tipo"] = "nora_web".into();
        f["ajustes"] = json!({ "x": p["x"].as_u64().unwrap_or(0), "y": p["y"].as_u64().unwrap_or(0), "w": p["w"].as_u64().unwrap_or(16), "h": p["h"].as_u64().unwrap_or(16), "salto": p["salto"].as_u64().unwrap_or(0) });
    }
}
pub fn hace_falta(doc: &Value) -> bool {
    !usadas(doc).is_empty()
}
pub fn datos(doc: &Value) -> Value {
    let (piezas, w, h) = repartir(doc);
    json!({ "piezas": piezas, "w": w, "h": h, "chat": doc["chat"], "idioma": doc["interfaz"]["idioma"] })
}
/// Abre, acomoda o cierra la hoja según el documento. No se puede llamar desde el hilo principal.
pub fn atender(app: &AppHandle, doc: &Value) -> Result<(), String> {
    let _uno = ABRIENDO.lock().unwrap();
    let e = app.state::<Arc<Estudio>>().inner().clone();
    let old = app.get_webview_window(LABEL);
    if !hace_falta(doc) {
        if let Some(w) = old {
            decir(&e, 0);
            let _ = w.destroy();
        }
        return Ok(());
    }
    let d = datos(doc);
    let size = PhysicalSize::new(d["w"].as_u64().unwrap_or(64) as u32, d["h"].as_u64().unwrap_or(64) as u32);
    let w = match old {
        Some(w) => {
            let _ = app.emit_to(LABEL, "hoja", &d);
            if w.inner_size().is_ok_and(|s| s == size) {
                decir(&e, crate::handle(&w));
                return Ok(());
            }
            w
        }
        None => {
            WebviewWindowBuilder::new(app, LABEL, WebviewUrl::App("index.html#hoja".into()))
                .title("Widgets - Nora's Broadcaster")
                .additional_browser_args(&crate::navegador())
                .decorations(false)
                .shadow(false)
                .skip_taskbar(true)
                .focused(false)
                .resizable(true)
                .visible(false)
                .build()
                .map_err(|e| format!("No pude abrir la ventana de widgets: {e}"))?
        }
    };
    colocar(app, &w, size);
    // En Linux la ventana tiene que existir de verdad antes de esto.
    let _ = w.set_ignore_cursor_events(true);
    decir(&e, crate::handle(&w));
    Ok(())
}
/// Si el motor todavía no abre no importa: al estar listo se vuelve a llamar.
fn decir(e: &Estudio, ventana: u64) {
    if let Ok(m) = e.motor() {
        let _ = m.ask(json!({ "orden": "hoja", "ventana": ventana }));
    }
}
/// Queda fuera de la pantalla: nadie la ve, pero se sigue dibujando.
fn colocar(app: &AppHandle, w: &WebviewWindow, size: PhysicalSize<u32>) {
    let top = app.available_monitors().unwrap_or_default().iter().map(|m| m.position().y).min().unwrap_or(0);
    #[cfg(windows)]
    {
        use windows::Win32::Foundation::HWND;
        use windows::Win32::UI::WindowsAndMessaging::*;
        let _ = w.show();
        // Sin SWP_NOSENDCHANGING, Windows no deja una ventana más grande que la pantalla.
        unsafe {
            let _ = SetWindowPos(HWND(crate::handle(w) as *mut _), HWND_BOTTOM, 0, top - size.height as i32 - 200, size.width as i32, size.height as i32, SWP_NOACTIVATE | SWP_NOSENDCHANGING);
        }
    }
    #[cfg(not(windows))]
    {
        // Sin pasar por el gestor de ventanas: si no, la traería de vuelta a la pantalla.
        let (win, y) = (w.clone(), top - size.height as i32 - 200);
        let _ = w.run_on_main_thread(move || {
            use gtk::prelude::*;
            let Ok(g) = win.gtk_window() else { return };
            let k = g.scale_factor().max(1);
            let (ancho, alto) = (size.width as i32 / k, size.height as i32 / k);
            g.realize();
            if let Some(d) = g.window() {
                d.set_override_redirect(true);
            }
            g.resize(ancho, alto);
            g.move_(0, y / k);
            g.show_all();
            if let Some(d) = g.window() {
                d.move_resize(0, y / k, ancho, alto);
                d.lower();
            }
        });
        // La ventana recién existe para X11 un momento después de mostrarse.
        std::thread::sleep(std::time::Duration::from_millis(400));
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn las_piezas_no_se_pisan() {
        let web = |id: &str, w: u32, h: u32, clase: &str| json!({ "id": id, "tipo": "web", "ajustes": { "w": w, "h": h, "clase": clase } });
        let mut doc = json!({
            "fuentes": [web("a", 800, 300, "reloj"), web("b", 401, 600, "chat"), web("c", 1920, 1080, "enlace"), web("d", 900, 100, "html"), web("sin", 10, 10, "html"), { "id": "x", "tipo": "image_source" }],
            "escenas": [{ "elementos": [{ "fuente": "a" }, { "fuente": "b" }, { "fuente": "c" }, { "fuente": "d" }, { "fuente": "x" }] }]
        });
        let (p, w, h) = repartir(&doc);
        assert_eq!(p.len(), 4);
        let r: Vec<_> = p.iter().map(|p| ["x", "y", "w", "h", "salto"].map(|k| p[k].as_u64().unwrap() as u32)).map(|[x, y, w, h, s]| (x, y, x + w, y + h + s)).collect();
        for (i, a) in r.iter().enumerate() {
            assert!(a.2 <= w && a.3 <= h && w <= ANCHO + AIRE);
            assert!(r[i + 1..].iter().all(|b| a.2 <= b.0 || b.2 <= a.0 || a.3 <= b.1 || b.3 <= a.1), "{r:?}");
        }
        traducir(&mut doc);
        assert_eq!(doc["fuentes"][0]["tipo"], "nora_web");
        assert_eq!(doc["fuentes"][2]["ajustes"]["salto"], 0);
        assert_eq!(doc["fuentes"][1]["ajustes"]["w"], 402);
    }
}
