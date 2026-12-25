//! Voces Supertonic 3: nueve voces, 31 idiomas, una sola descarga. Aquí el texto pasa a los números que entiende el modelo;
//! el sonido lo hace `nora-voz` (voz/nora-voz.cpp), que queda abierto mientras se transmite o el chat habla.
//! La licencia (OpenRAIL-M) permite usarlas gratis, también con ingresos, y pide avisar que la voz la genera una computadora.
use serde_json::{json, Value};
use std::path::Path;
use unicode_normalization::UnicodeNormalization;

pub const BASE: &str = "https://huggingface.co/Supertone/supertonic-3/resolve/3cadd1ee6394adea1bd021217a0e650ede09a323/";
pub const MB: f64 = 400.0;
pub const NVOZ: &str = if cfg!(windows) { "nora-voz.exe" } else { "nora-voz" };
pub const PASOS: &str = "8";
/// Archivo, huella y MB.
pub const ARCHIVOS: [(&str, &str, f64); 5] = [
    ("unicode_indexer.json", "9bf7346e43883a81f8645c81224f786d43c5b57f3641f6e7671a7d6c493cb24f", 0.3),
    ("duration_predictor.onnx", "c3eb91414d5ff8a7a239b7fe9e34e7e2bf8a8140d8375ffb14718b1c639325db", 3.7),
    ("text_encoder.onnx", "c7befd5ea8c3119769e8a6c1486c4edc6a3bc8365c67621c881bbb774b9902ff", 36.4),
    ("vocoder.onnx", "085de76dd8e8d5836d6ca66826601f615939218f90e519f70ee8a36ed2a4c4ba", 101.4),
    ("vector_estimator.onnx", "883ac868ea0275ef0e991524dc64f16b3c0376efd7c320af6b53f5b780d7c61c", 256.5),
];
/// Voz, nombre y huella. La primera es la que se usa si nadie eligió otra: la más grave y pareja.
pub const VOCES: [(&str, &str, &str); 9] = [
    ("M2", "Hombre, voz seria", "b76cbf62bac707c710cf0ae5aba5e31eea1a6339a9734bfae33ab98499534a50"),
    ("M5", "Hombre, voz grave", "dd22b92740314321f8ae11c5e87f8dd60d060f15dd3a632b5adf77f471f77af2"),
    ("M4", "Hombre, voz tranquila", "ca8eefad4fcd989c9379032ff3e50738adc547eeb5e221b82593a6d7b3bac303"),
    ("M3", "Hombre, voz rápida", "ea1ac35ccb91b0d7ecad533a2fbd0eec10c91513d8951e3b25fbba99954e159b"),
    ("M1", "Hombre, voz animada", "e35604687f5d23694b8e91593a93eec0e4eca6c0b02bb8ed69139ab2ea6b0a5b"),
    ("F1", "Mujer uno", "bbdec6ee00231c2c742ad05483df5334cab3b52fda3ba38e6a07059c4563dbc2"),
    ("F2", "Mujer dos", "7c722c6a72707b1a77f035d67f0d1351ba187738e06f7683e8c72b1df3477fc6"),
    ("F4", "Mujer tres", "c2fa764c1225a76dfc3e2c73e8aa4f70d9ee48793860eb34c295fff01c2e032b"),
    ("F5", "Mujer cuatro", "45966e73316415626cf41a7d1c6f3b4c70dbc1ba2bee5c1978ef0ce33244fc8d"),
];
pub const IDIOMAS: [&str; 31] = ["en", "ko", "ja", "ar", "bg", "cs", "da", "de", "el", "es", "et", "fi", "fr", "hi", "hr", "hu", "id", "it", "lt", "lv", "nl", "pl", "pt", "ro", "ru", "sk", "sl", "sv", "tr", "uk", "vi"];

/// Un modelo ya bajado. `nora-voz` lo guarda una vez como .ort, que se lee del disco sin ocupar memoria, y borra el .onnx.
pub fn esta(dir: &Path, archivo: &str) -> bool {
    let f = dir.join(archivo);
    f.is_file() || (archivo.ends_with(".onnx") && f.with_extension("ort").is_file())
}
/// Quedan modelos sin convertir.
pub fn por_preparar(dir: &Path) -> bool {
    puestas(dir) && ARCHIVOS.iter().any(|a| a.0.ends_with(".onnx") && dir.join(a.0).is_file())
}
pub fn puestas(dir: &Path) -> bool {
    ARCHIVOS.iter().all(|a| esta(dir, a.0)) && VOCES.iter().all(|v| dir.join(format!("{}.bin", v.0)).is_file())
}
pub fn lista(dir: &Path) -> Value {
    json!({ "puestas": puestas(dir), "mb": MB, "idiomas": IDIOMAS, "voces": VOCES.map(|v| json!({ "id": v.0, "nombre": v.1 })) })
}
/// Una voz viene como texto con 12.928 números: se guarda como los lee `nora-voz`.
pub fn compactar(b: &[u8]) -> Option<Vec<u8>> {
    fn juntar(v: &Value, s: &mut Vec<u8>) {
        match v {
            Value::Array(l) => l.iter().for_each(|x| juntar(x, s)),
            _ => s.extend((v.as_f64().unwrap_or(0.0) as f32).to_le_bytes()),
        }
    }
    let v: Value = serde_json::from_slice(b).ok()?;
    let mut s = Vec::new();
    juntar(&v["style_ttl"]["data"], &mut s);
    juntar(&v["style_dp"]["data"], &mut s);
    (s.len() == (50 * 256 + 8 * 16) * 4).then_some(s)
}
fn limpiar(texto: &str) -> String {
    let mut s = String::new();
    for c in texto.nfkd() {
        match c {
            '–' | '—' | '‑' => s.push('-'),
            '“' | '”' => s.push('"'),
            '‘' | '’' | '´' | '`' => s.push('\''),
            '_' | '[' | ']' | '|' | '/' | '#' | '→' | '←' | '\\' | '*' | '~' | '<' | '>' | '@' => s.push(' '),
            _ => s.push(c),
        }
    }
    let mut s = s.split_whitespace().collect::<Vec<_>>().join(" ");
    for p in [",", ".", "!", "?", ";", ":"] {
        s = s.replace(&format!(" {p}"), p);
    }
    if !s.ends_with(|c: char| ".!?;:,)…。".contains(c)) {
        s.push('.');
    }
    s
}
/// Parte un texto largo entre frases o, si hace falta, entre palabras: el modelo se enreda con más de unas 300 letras.
fn trozos(t: &str, max: usize) -> Vec<String> {
    let (mut l, mut s, mut n) = (vec![], String::new(), 0);
    for p in t.split(' ') {
        let (largo, fin) = (p.chars().count(), s.ends_with(['.', '!', '?']));
        if n > 0 && (n + largo + 1 > max || (fin && n > max * 2 / 3)) {
            l.push(std::mem::take(&mut s));
            n = 0;
        }
        if n > 0 {
            s.push(' ');
        }
        s += p;
        n += largo + 1;
    }
    if !s.is_empty() {
        l.push(s);
    }
    l
}
/// Los números de cada trozo, uno por línea. `indice` es unicode_indexer.json.
pub fn numeros(texto: &str, idioma: &str, indice: &[i32]) -> String {
    let ids = |s: &str| s.chars().filter_map(|c| indice.get(c as usize).filter(|x| **x >= 0)).map(|x| x.to_string()).collect::<Vec<_>>();
    trozos(&limpiar(texto), if matches!(idioma, "ko" | "ja") { 120 } else { 280 })
        .iter()
        .map(|t| [ids(&format!("<{idioma}>")), ids(t), ids(&format!("</{idioma}>"))].concat().join(" ") + "\n")
        .collect()
}

#[cfg(test)]
mod pruebas {
    use super::*;
    #[test]
    fn prepara_el_texto() {
        assert_eq!(limpiar("hola  mundo — ¿qué tal ?"), "hola mundo - ¿que\u{301} tal?");
        assert_eq!(limpiar("nora_90w"), "nora 90w.");
        let largo = "Una frase de prueba. ".repeat(60);
        let l = trozos(largo.trim(), 280);
        assert!(l.len() > 3 && l.iter().all(|x| x.chars().count() <= 281));
        assert_eq!(l.join(" "), largo.trim());
        let indice: Vec<i32> = (0..200).map(|x| if x == 'z' as i32 { -1 } else { x }).collect();
        assert_eq!(numeros("az", "es", &indice), "60 101 115 62 97 46 60 47 101 115 62\n");
    }
    #[test]
    fn el_catalogo_es_correcto() {
        assert!(ARCHIVOS.iter().map(|a| a.1).chain(VOCES.iter().map(|v| v.2)).all(|h| h.len() == 64));
        assert!((ARCHIVOS.iter().map(|a| a.2).sum::<f64>() - MB).abs() < 3.0);
    }
}
