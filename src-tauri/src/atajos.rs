//! Atajos de teclado globales y órdenes por línea de comandos. Funcionan aunque la ventana esté cerrada.
use crate::estudio::Estudio;
use serde_json::{json, Value};
use std::sync::Arc;
use tauri::{AppHandle, Manager};
use tauri_plugin_global_shortcut::{GlobalShortcutExt, ShortcutState};

pub fn correr(app: &AppHandle, nombre: &str, datos: Value) {
    let (e, nombre) = (app.state::<Arc<Estudio>>().inner().clone(), nombre.to_string());
    std::thread::spawn(move || {
        if let Err(t) = e.accion(&nombre, &datos) {
            e.error(t);
        }
    });
}
/// Registra la lista de (teclas, acción, datos). Devuelve las que otro programa ya tiene ocupadas.
pub fn poner(app: &AppHandle, lista: Vec<(String, String, Value)>) -> Vec<String> {
    let g = app.global_shortcut();
    let _ = g.unregister_all();
    let mut malas = vec![];
    #[cfg(windows)]
    let lista = raton::poner(app, lista);
    for (teclas, nombre, datos) in lista {
        let r = g.on_shortcut(teclas.as_str(), move |app, _, e| {
            if e.state == ShortcutState::Pressed {
                correr(app, &nombre, datos.clone());
            }
        });
        if r.is_err() {
            malas.push(teclas);
        }
    }
    malas
}
/// `noras-broadcaster --escena Pausa`, `--grabar`, `--silencio`… Devuelve si había una orden.
pub fn orden(app: &AppHandle, args: &[String]) -> bool {
    let Some((i, a)) = args.iter().enumerate().skip(1).find(|(_, a)| a.starts_with("--")) else { return false };
    let (nombre, datos) = match a.as_str() {
        "--directo" => ("todo", json!({})),
        "--transmitir" => ("transmitir", json!({})),
        "--grabar" => ("grabar", json!({})),
        "--pausar" => ("pausar", json!({})),
        "--silencio" => ("mudo", json!({})),
        "--repeticion" => ("guardar_repeticion", json!({})),
        "--foto" => ("foto", json!({})),
        "--pausa" => ("escena", json!({ "nombre": "Pausa" })),
        "--escena" => ("escena", json!({ "nombre": args.get(i + 1) })),
        "--macro" => ("macro", json!({ "nombre": args.get(i + 1) })),
        "--detener" => ("detener", json!({})),
        _ => return false,
    };
    correr(app, nombre, datos);
    true
}

/// Botones del mouse como atajo. Windows no los registra como atajos globales: se mira su estado 40 veces por segundo,
/// igual que OBS, sin ganchos ni nada dentro del juego. El hilo solo existe si hay algún botón puesto.
#[cfg(windows)]
mod raton {
    use super::*;
    use std::sync::atomic::{AtomicU64, Ordering::Relaxed};
    use windows::Win32::UI::Input::KeyboardAndMouse::GetAsyncKeyState;
    static VUELTA: AtomicU64 = AtomicU64::new(0);
    const MODOS: [(&str, i32); 3] = [("Control", 0x11), ("Alt", 0x12), ("Shift", 0x10)];

    fn boton(teclas: &str) -> Option<i32> {
        match teclas.rsplit('+').next()? {
            "Mouse3" => Some(0x04),
            "Mouse4" => Some(0x05),
            "Mouse5" => Some(0x06),
            _ => None,
        }
    }
    fn abajo(vk: i32) -> bool {
        unsafe { GetAsyncKeyState(vk) < 0 }
    }
    /// Se queda con los del mouse y devuelve los demás.
    pub fn poner(app: &AppHandle, lista: Vec<(String, String, Value)>) -> Vec<(String, String, Value)> {
        let (mios, otros): (Vec<_>, Vec<_>) = lista.into_iter().partition(|x| boton(&x.0).is_some());
        let mia = VUELTA.fetch_add(1, Relaxed) + 1;
        if !mios.is_empty() {
            let app = app.clone();
            std::thread::spawn(move || {
                // Un botón que ya estaba apretado al poner el atajo no cuenta.
                let mut antes = vec![true; mios.len()];
                while VUELTA.load(Relaxed) == mia {
                    for ((teclas, nombre, datos), antes) in mios.iter().zip(&mut antes) {
                        let ahora = abajo(boton(teclas).unwrap());
                        if ahora && !*antes && MODOS.iter().all(|(n, vk)| teclas.split('+').any(|t| t == *n) == abajo(*vk)) {
                            correr(&app, nombre, datos.clone());
                        }
                        *antes = ahora;
                    }
                    std::thread::sleep(std::time::Duration::from_millis(25));
                }
            });
        }
        otros
    }
}
