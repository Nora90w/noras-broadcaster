//! La ventana de Nora's Broadcaster. Es un programa aparte que habla con la app por su entrada y su salida, una línea JSON por mensaje.
//! Se dibuja con el procesador y solo cuando algo cambia: así no le quita nada a la tarjeta gráfica ni al juego.
#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]
mod acciones;
mod ajustes;
mod documento;
mod estado;
mod formas;
mod geometria;
mod idioma;
mod lenguas;
mod menus;
mod obs;
mod paneles;
mod ventana;
mod vista;
mod widgets;
slint::include_modules!();

use documento::Lee;
use estado::{con, solo};
use serde_json::{json, Value};
use slint::ComponentHandle;
use std::io::BufRead;

fn llega(v: Value) {
    if let Some(id) = v["id"].as_u64() {
        let r = match v["error"].as_str() {
            Some(e) => Err(e.to_string()),
            None => Ok(v["ok"].clone()),
        };
        return con(move |a| a.respuesta(id, r));
    }
    let (ev, d) = (v.s("ev").to_string(), v["datos"].clone());
    match (ev.as_str(), d.s("ev")) {
        // Lo que llega muchas veces por segundo no vuelve a armar los paneles.
        ("motor", "medidores") => paneles::niveles(&d["db"]),
        ("motor", "raton") => solo(move |a| if a.raton(&d) { paneles::pintar(a) }),
        ("mostrar", _) => ventana::mostrar(),
        ("cerrar", _) => drop(slint::quit_event_loop()),
        _ => con(move |a| a.evento(&ev, d)),
    }
}
fn main() -> Result<(), slint::PlatformError> {
    slint::BackendSelector::new().backend_name("winit".into()).renderer_name("software".into()).with_winit_window_attributes_hook(ventana::atributos).select()?;
    let v = Ventana::new()?;
    ventana::guardar(&v);
    paneles::preparar(&v);
    v.show()?;
    ventana::seguir(&v, |si| solo(move |a| {
        a.emitir("mirar", json!(si));
        if si {
            a.pedir_vistas();
        }
    }));
    // Sin la app no hay nada que mostrar: si se cierra, esta ventana también.
    std::thread::spawn(|| {
        for l in std::io::stdin().lock().lines().map_while(Result::ok) {
            if let Ok(v) = serde_json::from_str::<Value>(&l) {
                let _ = slint::invoke_from_event_loop(move || llega(v));
            }
        }
        let _ = slint::invoke_from_event_loop(|| drop(slint::quit_event_loop()));
    });
    con(|a| a.pedir("cargar", json!({}), |a, r| match r {
        Ok(d) => {
            a.abrir(d);
            a.emitir("mirar", json!(true));
        }
        Err(e) => a.avisar(e, true),
    }));
    // Hace falta contar los segundos solo si algo está en marcha, y medir el equipo solo si se ve.
    let reloj = slint::Timer::default();
    let (mut n, mut busca) = (0u32, menus::CADA);
    reloj.start(slint::TimerMode::Repeated, std::time::Duration::from_secs(1), move || {
        n += 1;
        let mide = n % 3 == 1;
        if ventana::minimizada() {
            return;
        }
        let buscar = n >= busca;
        if buscar {
            busca = n + menus::CADA;
        }
        solo(move |a| {
            if buscar {
                menus::buscar_sola(a);
            }
            if a.en_marcha("") {
                paneles::reloj(a);
            }
            if mide && !a.doc.is_null() && !a.oculto("estadisticas") {
                a.pedir("equipo", json!({}), |a, r| if let Ok(e) = r { a.equipo = e });
            }
        });
    });
    slint::run_event_loop()?;
    Ok(())
}
