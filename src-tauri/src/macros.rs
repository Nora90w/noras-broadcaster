//! Macros: una lista de pasos que se corre con un botón, un atajo, el celular, el chat o cuando pasa algo.
use crate::estudio::Estudio;
use serde_json::{json, Value};
use std::collections::HashMap;
use std::sync::atomic::{AtomicBool, Ordering::Relaxed};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

static CORRIENDO: Mutex<Option<HashMap<String, Arc<AtomicBool>>>> = Mutex::new(None);

/// Empieza una macro. Si ya está corriendo, la detiene.
pub fn correr(e: &Arc<Estudio>, id: &str) -> Result<(), String> {
    let doc = e.doc();
    let m = doc["macros"].as_array().into_iter().flatten().find(|m| m["id"] == id).cloned().ok_or("Esa macro no existe.")?;
    let mut g = CORRIENDO.lock().unwrap();
    let todas = g.get_or_insert_with(HashMap::new);
    if let Some(fin) = todas.get(id) {
        fin.store(true, Relaxed);
        return Ok(());
    }
    let fin = Arc::new(AtomicBool::new(false));
    todas.insert(id.into(), fin.clone());
    let (e, id) = (e.clone(), id.to_string());
    std::thread::spawn(move || {
        for p in m["pasos"].as_array().into_iter().flatten() {
            if fin.load(Relaxed) {
                break;
            }
            if let Err(t) = paso(&e, p, &fin) {
                e.error(format!("{}: {t}", m["nombre"].as_str().unwrap_or("Macro")));
                break;
            }
        }
        if let Some(t) = CORRIENDO.lock().unwrap().as_mut() {
            t.remove(&id);
        }
    });
    Ok(())
}
fn paso(e: &Arc<Estudio>, p: &Value, fin: &AtomicBool) -> Result<(), String> {
    let dato = p["dato"].as_str().unwrap_or("");
    match p["hace"].as_str().unwrap_or("") {
        "esperar" => {
            let hasta = Instant::now() + Duration::from_secs_f64(p["segundos"].as_f64().unwrap_or(1.0).clamp(0.0, 3600.0));
            while Instant::now() < hasta && !fin.load(Relaxed) {
                std::thread::sleep((hasta - Instant::now()).min(Duration::from_millis(100)));
            }
            Ok(())
        }
        // Sin el lector del chat habla el sistema.
        "voz" if !crate::cerebro::abierto() => {
            let b = &e.doc()["chat"]["bot"];
            crate::chat::voz(dato, b["vel"].as_f64().unwrap_or(1.0) as f32, b["vol"].as_f64().unwrap_or(1.0) as f32, &|| fin.load(Relaxed))
        }
        "voz" => Ok(e.emitir("centro", &json!({ "que": "voz", "texto": dato }))),
        "web" => llamar(dato, p["cuerpo"].as_str().unwrap_or("")),
        // Una macro no llama a otra: así nunca queda dando vueltas.
        "macro" | "" => Err("Ese paso no se puede usar aquí.".into()),
        hace => {
            let mut d = json!({});
            if !dato.is_empty() {
                d[if hace == "escena" { "escena" } else if hace == "destino" { "id" } else { "fuente" }] = dato.into();
            }
            for k in ["on", "valor"] {
                if !p[k].is_null() {
                    d[k] = p[k].clone();
                }
            }
            e.accion(hace, &d).map(|_| ())
        }
    }
}
/// Aviso web a una dirección que puso la persona.
fn llamar(url: &str, cuerpo: &str) -> Result<(), String> {
    if !url.starts_with("https://") && !url.starts_with("http://") {
        return Err("La dirección del aviso web tiene que empezar con https://".into());
    }
    let (url, cuerpo) = (url.to_string(), if cuerpo.is_empty() { "{}".to_string() } else { cuerpo.to_string() });
    tauri::async_runtime::block_on(async move {
        let c = reqwest::Client::builder().timeout(Duration::from_secs(10)).build().map_err(|e| e.to_string())?;
        let r = c.post(url).header("content-type", "application/json").body(cuerpo).send().await.map_err(|_| "No pude llegar a esa dirección web.".to_string())?;
        if r.status().is_success() { Ok(()) } else { Err(format!("La dirección web respondió {}.", r.status().as_u16())) }
    })
}
/// Algo pasó: corre las macros que lo esperaban.
pub fn avisar(e: &Arc<Estudio>, que: &str, escena: &str) {
    let ids: Vec<String> = e.doc()["macros"].as_array().into_iter().flatten()
        .filter(|m| m["cuando"]["tipo"] == que && (que != "escena" || m["cuando"]["escena"] == escena))
        .filter_map(|m| m["id"].as_str().map(String::from)).collect();
    for id in ids {
        // Aquí «correr» no debe frenar a la que ya está en marcha.
        if !CORRIENDO.lock().unwrap().as_ref().is_some_and(|t| t.contains_key(&id)) {
            let _ = correr(e, &id);
        }
    }
}
