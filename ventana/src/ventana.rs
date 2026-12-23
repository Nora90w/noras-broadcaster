//! Lo que Slint no sabe de la ventana: su lugar en la pantalla, su número para el motor, y esconderla de las capturas.
use crate::{menus, Ventana, VentanaMenu, C};
use raw_window_handle::{HasWindowHandle, RawWindowHandle};
use slint::winit_030::{winit, EventResult, WinitWindowAccessor};
use slint::{ComponentHandle, Global};
use std::cell::{Cell, RefCell};

thread_local! {
    static V: RefCell<Option<Ventana>> = const { RefCell::new(None) };
    static MENU: Cell<bool> = const { Cell::new(false) };
    static AUMENTO: Cell<f32> = const { Cell::new(1.0) };
    static TECLA: RefCell<String> = const { RefCell::new(String::new()) };
}
pub fn guardar(v: &Ventana) {
    V.with(|x| *x.borrow_mut() = Some(v.clone_strong()));
}
pub fn con_ventana<T>(f: impl FnOnce(&Ventana) -> T) -> Option<T> {
    let v = V.with(|x| x.borrow().as_ref().map(|v| v.clone_strong()));
    v.map(|v| f(&v))
}
fn con_winit<T>(f: impl FnOnce(&winit::window::Window) -> T) -> Option<T> {
    con_ventana(|v| v.window().with_winit_window(f)).flatten()
}
fn numero(w: &winit::window::Window) -> u64 {
    match w.window_handle().map(|h| h.as_raw()) {
        Ok(RawWindowHandle::Win32(h)) => h.hwnd.get() as u64,
        Ok(RawWindowHandle::Xlib(h)) => h.window as u64,
        Ok(RawWindowHandle::Xcb(h)) => h.window.get() as u64,
        _ => 0,
    }
}
/// El número de la ventana, para que el motor ponga ahí la vista previa.
pub fn manija() -> u64 {
    con_winit(numero).unwrap_or(0)
}
/// Dónde empieza el contenido de la ventana en la pantalla.
pub fn origen() -> (i32, i32) {
    con_winit(|w| w.inner_position().map_or((0, 0), |p| (p.x, p.y))).unwrap_or((0, 0))
}
pub fn escala() -> f32 {
    con_ventana(|v| v.window().scale_factor()).unwrap_or(1.0)
}
/// La pantalla donde está la ventana: x, y, ancho y alto.
pub fn pantalla() -> (i32, i32, i32, i32) {
    con_winit(|w| w.current_monitor().map(|m| (m.position().x, m.position().y, m.size().width as i32, m.size().height as i32))).flatten().unwrap_or((0, 0, 1920, 1080))
}

// ---- Tamaño de la interfaz
fn agrandar(w: &slint::Window) {
    let Some((k, t)) = w.with_winit_window(|x| (x.scale_factor() as f32, x.inner_size())) else { return };
    let k = k * AUMENTO.get();
    if (w.scale_factor() - k).abs() < 0.001 || t.width == 0 {
        return;
    }
    w.dispatch_event(slint::platform::WindowEvent::ScaleFactorChanged { scale_factor: k });
    w.dispatch_event(slint::platform::WindowEvent::Resized { size: slint::LogicalSize::new(t.width as f32 / k, t.height as f32 / k) });
    w.request_redraw();
}
pub fn aumentar(k: f32) {
    AUMENTO.set(if k > 0.3 { k } else { 1.0 });
    con_ventana(|v| agrandar(v.window()));
}

// ---- Menús
/// Las ventanas que se crean mientras tanto son menús: sin lugar en la barra de tareas.
pub fn creando_menu(si: bool) {
    MENU.set(si);
}
pub fn atributos(a: winit::window::WindowAttributes) -> winit::window::WindowAttributes {
    if !MENU.get() {
        return a;
    }
    #[cfg(windows)]
    {
        use winit::platform::windows::WindowAttributesExtWindows;
        a.with_skip_taskbar(true)
    }
    #[cfg(target_os = "linux")]
    {
        use winit::platform::x11::{WindowAttributesExtX11, WindowType};
        a.with_x11_window_type(vec![WindowType::Utility])
    }
    #[cfg(not(any(windows, target_os = "linux")))]
    a
}
pub fn copiar_tema(m: &VentanaMenu) {
    if let Some(dia) = con_ventana(|v| C::get(v).get_dia()) {
        C::get(m).set_dia(dia);
    }
}
pub fn seguir_menu(m: &VentanaMenu) {
    m.window().on_winit_window_event(|w, e| {
        match e {
            winit::event::WindowEvent::Focused(false) => menus::revisar_foco(),
            winit::event::WindowEvent::ScaleFactorChanged { .. } | winit::event::WindowEvent::Resized(_) => despues(w),
            _ => {}
        }
        EventResult::Propagate
    });
}
fn despues(_: &slint::Window) {
    slint::Timer::single_shot(std::time::Duration::ZERO, || drop(con_ventana(|v| agrandar(v.window()))));
}
pub fn traer(w: &slint::Window) {
    w.with_winit_window(|w| w.focus_window());
}
pub fn con_foco(w: &slint::Window) -> bool {
    w.with_winit_window(|w| w.has_focus()).unwrap_or(false)
}

// ---- La ventana principal
/// La última tecla, con el nombre que usan los atajos: KeyA, F5, Numpad3…
pub fn ultima_tecla() -> String {
    TECLA.with(|t| t.borrow().clone())
}
pub fn minimizada() -> bool {
    con_winit(|w| w.is_minimized().unwrap_or(false)).unwrap_or(false)
}
pub fn seguir(v: &Ventana, mira: impl Fn(bool) + 'static) {
    let antes = Cell::new(false);
    v.window().on_winit_window_event(move |w, e| {
        use winit::event::WindowEvent as E;
        match e {
            E::KeyboardInput { event, .. } if event.state.is_pressed() => {
                if let winit::keyboard::PhysicalKey::Code(c) = event.physical_key {
                    TECLA.with(|t| *t.borrow_mut() = format!("{c:?}"));
                }
            }
            E::ScaleFactorChanged { .. } => despues(w),
            E::Moved(_) => menus::cerrar(),
            E::Resized(_) | E::Focused(_) | E::Occluded(_) => {
                let si = !w.with_winit_window(|w| w.is_minimized().unwrap_or(false)).unwrap_or(false);
                if antes.replace(si) != si {
                    mira(si);
                }
            }
            _ => {}
        }
        EventResult::Propagate
    });
}
/// Donde estaba la vista previa queda lo último que dibujó el motor. Se repasa dos veces: el sistema tarda en quitar esa ventana.
pub fn repintar() {
    for ms in [30, 250] {
        slint::Timer::single_shot(std::time::Duration::from_millis(ms), || drop(con_ventana(|v| v.set_latido(!v.get_latido()))));
    }
}
pub fn mostrar() {
    con_winit(|w| {
        w.set_minimized(false);
        w.set_visible(true);
        w.focus_window();
    });
}
pub fn modo(completa: bool, encima: bool) {
    con_winit(|w| {
        w.set_fullscreen(completa.then_some(winit::window::Fullscreen::Borderless(None)));
        w.set_window_level(if encima { winit::window::WindowLevel::AlwaysOnTop } else { winit::window::WindowLevel::Normal });
    });
}
/// Esconde la ventana en cualquier captura de pantalla. Solo Windows y Mac pueden.
pub fn esconder(si: bool) {
    con_winit(|w| w.set_content_protected(si));
}
pub fn al_portapapeles(s: &str) {
    thread_local!(static P: RefCell<Option<arboard::Clipboard>> = const { RefCell::new(None) });
    P.with(|p| {
        let mut p = p.borrow_mut();
        if p.is_none() {
            *p = arboard::Clipboard::new().ok();
        }
        if let Some(c) = p.as_mut() {
            let _ = c.set_text(s);
        }
    });
}
