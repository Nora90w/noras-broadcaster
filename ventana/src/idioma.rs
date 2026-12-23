//! El español es el texto original. Los demás idiomas salen de un diccionario que solo se lee si se usa.
use serde_json::Value;
use std::cell::RefCell;
use std::collections::HashMap;

include!(concat!(env!("OUT_DIR"), "/textos.rs"));
pub const IDIOMAS: [(&str, &str); 10] = [("es", "Español"), ("en", "English"), ("pt", "Português"), ("fr", "Français"), ("de", "Deutsch"), ("it", "Italiano"), ("pl", "Polski"), ("tr", "Türkçe"), ("ru", "Русский"), ("id", "Bahasa Indonesia")];

#[derive(Default)]
struct Otro {
    cual: String,
    textos: HashMap<&'static str, &'static str>,
}
thread_local!(static OTRO: RefCell<Otro> = RefCell::default());

/// Devuelve si cambió.
pub fn poner(cual: &str) -> bool {
    OTRO.with(|o| {
        let mut o = o.borrow_mut();
        if o.cual == cual {
            return false;
        }
        let textos = TEXTOS.iter().find(|x| x.0 == cual).map(|x| CLAVES.lines().zip(x.1.lines()).collect()).unwrap_or_default();
        *o = Otro { cual: cual.into(), textos };
        true
    })
}
pub fn t(s: &str) -> String {
    OTRO.with(|o| o.borrow().textos.get(s).copied().unwrap_or(s).to_string())
}
/// Con partes que se reemplazan: {0}, {1}…
pub fn tf(s: &str, x: &[&str]) -> String {
    x.iter().enumerate().fold(t(s), |r, (i, v)| r.replacen(&format!("{{{i}}}"), v, 1))
}
/// Un texto que ya viene armado desde el motor o la app, con un nombre adentro: «No pude abrir la cámara «Logitech»…».
pub fn de_fuera(s: &str) -> String {
    OTRO.with(|o| {
        let o = o.borrow();
        if let Some(x) = o.textos.get(s) {
            return x.to_string();
        }
        o.textos.iter().filter(|(k, _)| k.len() > 18 && !k.contains("{1}")).find_map(|(k, v)| {
            let (a, b) = k.split_once("{0}")?;
            let medio = s.strip_prefix(a)?.strip_suffix(b)?;
            Some(v.replacen("{0}", medio, 1))
        }).unwrap_or_else(|| s.to_string())
    })
}
/// Los nombres de fuentes, filtros y opciones que manda el motor.
pub fn nombres(x: &mut Value) {
    match x {
        Value::Array(l) => l.iter_mut().for_each(nombres),
        Value::Object(m) => m.iter_mut().for_each(|(k, v)| match v {
            Value::String(s) if matches!(k.as_str(), "nombre" | "ayuda" | "filtro") => *s = t(s),
            _ if matches!(k.as_str(), "v" | "clave") => {}
            _ => nombres(v),
        }),
        _ => {}
    }
}
