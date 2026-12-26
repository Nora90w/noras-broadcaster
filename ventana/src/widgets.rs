//! Catálogo de widgets: tamaño inicial y formulario. Usa los mismos campos que declara el motor.
use crate::documento::encima;
use serde_json::{json, Value};

pub struct Widget {
    pub nombre: &'static str,
    pub w: f64,
    pub h: f64,
    pub valores: Value,
    pub campos: Vec<Value>,
    pub nota: &'static str,
}
pub const TODOS: [&str; 5] = ["enlace", "chat", "reloj", "encuesta", "html"];
pub fn de(clase: &str) -> Option<Widget> {
    let n = |c: &str, nombre: &str, min: f64, max: f64| json!({ "clase": "entero", "clave": c, "nombre": nombre, "min": min, "max": max, "paso": 1 });
    let l = |c: &str, nombre: &str, de: &[(&str, &str)]| json!({ "clase": "lista", "clave": c, "nombre": nombre, "de": de.iter().map(|(v, n)| json!({ "v": v, "nombre": n })).collect::<Vec<_>>() });
    let x = |c: &str, nombre: &str| json!({ "clase": "texto", "clave": c, "nombre": nombre });
    let si = |c: &str, nombre: &str| json!({ "clase": "si", "clave": c, "nombre": nombre });
    let tono = |c: &str, nombre: &str| json!({ "clase": "tono", "clave": c, "nombre": nombre });
    let medida = [n("w", "Ancho", 16., 1920.), n("h", "Alto", 16., 1920.)];
    let cuerpo = [x("letra", "Tipo de letra"), n("tam", "Tamaño de letra", 8., 200.), tono("color", "Color de la letra")];
    let estilo = [&cuerpo[..], &[tono("acento", "Color de acento"), tono("fondo", "Color de fondo"), json!({ "clase": "decimal", "clave": "opacidad", "nombre": "Opacidad del fondo", "min": 0.05, "max": 1, "paso": 0.05, "barra": true })]].concat();
    let base = |mas: Value| {
        let mut b = json!({ "letra": "Segoe UI", "tam": 28, "color": "#ffffff", "acento": "#16e05a", "fondo": "#111111", "opacidad": 0.9 });
        encima(&mut b, mas);
        b
    };
    let w = |nombre, w, h, valores, campos: Vec<Value>, nota| Some(Widget { nombre, w, h, valores, campos: [campos, medida.to_vec()].concat(), nota });
    match clase {
        "enlace" => w("Enlace del navegador", 800., 600., json!({ "url": "" }), vec![x("url", "Dirección")], "Sirve para enlaces de Social Stream Ninja, StreamElements, Streamlabs y cualquier página. Su sonido sale por tus parlantes y se transmite con el sonido del PC."),
        "chat" => w("Chat en pantalla", 480., 640., base(json!({ "tam": 24, "lineas": 10, "segundos": 0, "de": "", "sitios": true, "colores": true })), [vec![l("de", "Qué chat muestra", &[("Kick", "Kick"), ("Twitch", "Twitch"), ("YouTube", "YouTube"), ("TikTok", "TikTok"), ("", "Todos juntos")]), n("lineas", "Mensajes a la vez", 1., 40.), n("segundos", "Ocultar después de (segundos, 0 nunca)", 0., 600.), si("sitios", "Marcar de qué sitio viene"), si("colores", "Nombres con color")], cuerpo.to_vec()].concat(), ""),
        "reloj" => w("Reloj y cuenta atrás", 420., 130., base(json!({ "tam": 48, "opacidad": 0, "titulo": "", "modo": "atras", "fin": "¡Ya empezamos!", "dura": 300, "donar": "no" })), [vec![l("modo", "Modo", &[("atras", "Cuenta atrás"), ("adelante", "Cronómetro"), ("hora", "Hora actual")]), x("titulo", "Título"), x("fin", "Al terminar")], estilo].concat(), ""),
        "encuesta" => w("Encuesta y sorteo", 560., 360., base(json!({})), estilo, "Se ve solo mientras hay una encuesta o un sorteo. Se crean en el panel Actividad."),
        "html" => {
            let largo = |c: &str| json!({ "clase": "texto", "modo": "largo", "clave": c, "nombre": c.to_uppercase() });
            w("HTML y CSS propio", 800., 400., json!({ "html": "<h1>Hola</h1>", "css": "h1 { color: #16e05a; font: 700 80px sans-serif }" }), vec![largo("html"), largo("css")], "Por seguridad no ejecuta programas. Si tu diseño usa JavaScript, ponlo como enlace del navegador.")
        }
        _ => None,
    }
}
