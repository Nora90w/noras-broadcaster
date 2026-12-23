//! Los pocos textos que se ven fuera de las ventanas. El resto vive en `src/nucleo/textos`.
use serde_json::Value;

/// Idiomas de la app y cómo los llama libobs.
const IDIOMAS: [(&str, &str); 10] = [("es", "es-ES"), ("en", "en-US"), ("pt", "pt-BR"), ("fr", "fr-FR"), ("de", "de-DE"), ("it", "it-IT"), ("pl", "pl-PL"), ("tr", "tr-TR"), ("ru", "ru-RU"), ("id", "id-ID")];

fn textos() -> Value {
    serde_json::from_str(include_str!(concat!(env!("OUT_DIR"), "/cortos.json"))).unwrap_or_default()
}
/// El de Windows o Linux, si la app lo habla; si no, inglés.
pub fn del_sistema() -> &'static str {
    let l = sys_locale::get_locale().unwrap_or_default().to_lowercase();
    IDIOMAS.iter().find(|x| l.split(['-', '_', '.']).next() == Some(x.0)).map_or("en", |x| x.0)
}
/// El elegido, o el del sistema la primera vez.
pub fn actual(doc: &Value) -> &'static str {
    if !doc.is_object() {
        return del_sistema();
    }
    IDIOMAS.iter().find(|x| doc["interfaz"]["idioma"] == x.0).map_or("es", |x| x.0)
}
pub fn de_obs(idioma: &str) -> &'static str {
    IDIOMAS.iter().find(|x| x.0 == idioma).map_or("es-ES", |x| x.1)
}
pub fn t(idioma: &str, s: &str) -> String {
    textos()[idioma][s].as_str().unwrap_or(s).into()
}
/// La página del celular con sus textos en el idioma elegido.
pub fn pagina(html: &str, idioma: &str) -> String {
    let d = textos()[idioma].take();
    let d = if d.is_object() { d.to_string().replace('<', "\\u003c") } else { "{}".into() };
    html.replace("lang=\"es\"", &format!("lang=\"{idioma}\"")).replace("/*TEXTOS*/{}", &d)
}
#[cfg(test)]
mod pruebas {
    #[test]
    fn traduce_la_pagina_del_celular() {
        let p = super::pagina("<html lang=\"es\">const T=/*TEXTOS*/{};", "de");
        assert!(p.contains("lang=\"de\"") && p.contains("\"Grabar\":\"Aufnehmen\""));
        assert_eq!(super::t("es", "Salir"), "Salir");
        assert_eq!(super::de_obs("pt"), "pt-BR");
    }
}
