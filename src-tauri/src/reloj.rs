//! La cuenta atrás y el cronómetro que se ven en pantalla. Aquí está la única regla de cuánto suma o resta cada donación.
//! La marcha del reloj vive en los ajustes de su fuente: `hasta` y `desde` son horas en milisegundos cuando corre;
//! `quedan` y `van` son lo que falta o lo que lleva cuando está quieto.
use serde_json::{json, Map, Value};

/// Lo que cambia mientras corre. Solo lo mueve la app: la ventana puede mandar un documento un poco viejo.
pub const MARCHA: [&str; 4] = ["hasta", "quedan", "desde", "van"];
/// La última donación que lo movió: `ms` con signo, `en` (cuándo), `user`, `texto` y `from`. La copia la ventana y la muestra el reloj un momento.
const ULTIMA: &str = "ultima";
/// 99:59:59.
const TOPE: f64 = 359_999_000.0;

fn n(a: &Value, k: &str, d: f64) -> f64 {
    a[k].as_f64().filter(|x| x.is_finite()).unwrap_or(d)
}
pub fn es(f: &Value) -> bool {
    f["tipo"] == "web" && f["ajustes"]["clase"] == "reloj"
}
fn dura(a: &Value) -> f64 {
    (n(a, "dura", 300.0) * 1000.0).clamp(0.0, TOPE)
}
/// Milisegundos que le faltan a una cuenta atrás.
pub fn quedan(a: &Value, ahora: f64) -> f64 {
    match a["hasta"].as_f64() {
        Some(h) => (h - ahora).max(0.0),
        None => n(a, "quedan", dura(a)).clamp(0.0, TOPE),
    }
}
/// Milisegundos que una donación suma, o resta si es negativo, según lo que eligió la persona.
pub fn cambia(a: &Value, clase: &str, monto: f64) -> f64 {
    let signo = match a["donar"].as_str() {
        Some("sumar") => 1.0,
        Some("restar") => -1.0,
        _ => return 0.0,
    };
    let monto = monto.max(0.0);
    let s = match clase {
        "moneda" => n(a, "s_moneda", 1.0) * monto,
        "kicks" => n(a, "s_kick", 1.0) * monto,
        "bits" => n(a, "s_bits", 60.0) * monto / 100.0,
        "superchat" => n(a, "s_super", 60.0),
        // El monto de una suscripción son los meses que lleva: vale por una.
        "sub" | "miembro" => n(a, "s_sub", 60.0),
        "regalo" => n(a, "s_sub", 60.0) * monto.max(1.0),
        _ => 0.0,
    };
    signo * (s * 1000.0).clamp(0.0, TOPE)
}
fn poner(a: &mut Value, k: &str, v: f64) {
    a[k] = json!(v.round() as i64);
}
fn quitar(a: &mut Value, l: &[&str]) {
    if let Some(m) = a.as_object_mut() {
        l.iter().for_each(|k| drop(m.remove(*k)));
    }
}
/// Mueve la cuenta sin cambiar si corre o está quieta. Sumar a una que ya terminó la revive.
pub fn mover(a: &mut Value, ms: f64, ahora: f64) {
    let q = (quedan(a, ahora) + ms).clamp(0.0, TOPE);
    if a["hasta"].is_number() { poner(a, "hasta", ahora + q) } else { poner(a, "quedan", q) }
}
/// Una orden de los botones: empezar, pausar, reiniciar o mover (`seg`, con signo).
pub fn ordenar(a: &mut Value, que: &str, d: &Value, ahora: f64) -> Result<(), String> {
    if !a.is_object() {
        return Err("Esa fuente no es un reloj.".into());
    }
    let atras = a["modo"] == "atras";
    match (que, atras) {
        ("empezar", true) => {
            let q = quedan(a, ahora);
            let q = if q > 0.0 { q } else { dura(a) };
            quitar(a, &MARCHA);
            poner(a, "hasta", ahora + q);
        }
        ("pausar", true) => {
            let q = quedan(a, ahora);
            quitar(a, &MARCHA);
            poner(a, "quedan", q);
        }
        ("reiniciar", true) => {
            let corre = quedan(a, ahora) > 0.0 && a["hasta"].is_number();
            quitar(a, &MARCHA);
            if corre {
                let q = dura(a);
                poner(a, "hasta", ahora + q);
            }
        }
        ("mover", true) => mover(a, (n(d, "seg", 0.0) * 1000.0).clamp(-TOPE, TOPE), ahora),
        ("empezar", _) => {
            if !a["desde"].is_number() {
                let van = n(a, "van", 0.0);
                quitar(a, &MARCHA);
                poner(a, "desde", ahora - van);
            }
        }
        ("pausar", _) => {
            if let Some(d) = a["desde"].as_f64() {
                quitar(a, &MARCHA);
                poner(a, "van", (ahora - d).max(0.0));
            }
        }
        ("reiniciar", _) => {
            let corre = a["desde"].is_number();
            quitar(a, &MARCHA);
            if corre {
                poner(a, "desde", ahora);
            }
        }
        _ => return Err("Acción desconocida.".into()),
    }
    Ok(())
}
/// Aplica unas donaciones a todas las cuentas atrás del documento. Dice si alguna cambió.
pub fn donaciones(doc: &mut Value, l: &[Value], ahora: f64) -> bool {
    let mut hubo = false;
    for f in doc["fuentes"].as_array_mut().into_iter().flatten().filter(|f| es(f) && f["ajustes"]["modo"] == "atras") {
        let a = &mut f["ajustes"];
        // Varias juntas se cuentan una por una y se muestran como un solo cambio, con quien donó al final.
        let mut total = 0.0;
        for e in l {
            let ms = cambia(a, e["clase"].as_str().unwrap_or(""), n(e, "monto", 0.0));
            if ms != 0.0 {
                mover(a, ms, ahora);
                total += ms;
                a[ULTIMA] = json!({ "ms": total as i64, "en": ahora as i64, "user": e["user"], "texto": e["texto"], "from": e["from"] });
                hubo = true;
            }
        }
    }
    hubo
}
/// Conserva la marcha de los relojes al recibir un documento de la ventana, que puede ser de antes de la última donación o de un «deshacer».
pub fn conservar(viejo: &Value, nuevo: &mut Value) {
    for f in nuevo["fuentes"].as_array_mut().into_iter().flatten().filter(|f| es(f)) {
        let Some(v) = viejo["fuentes"].as_array().into_iter().flatten().find(|v| v["id"] == f["id"] && es(v)).map(|v| &v["ajustes"]) else { continue };
        let a = &mut f["ajustes"];
        // Con otro modo, o con otro tiempo antes de empezar, lo guardado ya no vale.
        let otro = a["modo"] != v["modo"] || dura(a) != dura(v) && !v["hasta"].is_number();
        quitar(a, &MARCHA);
        quitar(a, &[ULTIMA]);
        if !v[ULTIMA].is_null() {
            a[ULTIMA] = v[ULTIMA].clone();
        }
        if !otro {
            for k in MARCHA.iter().filter(|k| !v[**k].is_null()) {
                a[*k] = v[*k].clone();
            }
        }
    }
}
/// La marcha de cada reloj, para que la ventana la copie sin perder lo que se está editando.
pub fn marcha(doc: &Value) -> Value {
    let de = |a: &Value| MARCHA.iter().chain([&ULTIMA]).filter(|k| !a[**k].is_null()).map(|k| (k.to_string(), a[*k].clone())).collect::<Map<_, _>>();
    doc["fuentes"].as_array().into_iter().flatten().filter(|f| es(f)).map(|f| (f["id"].as_str().unwrap_or("").to_string(), Value::Object(de(&f["ajustes"])))).collect::<Map<_, _>>().into()
}

#[cfg(test)]
mod tests {
    use super::*;
    fn atras(mas: Value) -> Value {
        let mut a = json!({ "clase": "reloj", "modo": "atras", "dura": 300, "donar": "sumar" });
        a.as_object_mut().unwrap().extend(mas.as_object().unwrap().clone());
        a
    }
    #[test]
    fn empieza_pausa_y_sigue() {
        let mut a = atras(json!({}));
        assert_eq!(quedan(&a, 0.0), 300_000.0);
        ordenar(&mut a, "empezar", &json!({}), 1000.0).unwrap();
        assert_eq!(quedan(&a, 61_000.0), 240_000.0);
        ordenar(&mut a, "pausar", &json!({}), 61_000.0).unwrap();
        assert_eq!(quedan(&a, 900_000.0), 240_000.0);
        ordenar(&mut a, "empezar", &json!({}), 900_000.0).unwrap();
        assert_eq!(quedan(&a, 901_000.0), 239_000.0);
        ordenar(&mut a, "reiniciar", &json!({}), 901_000.0).unwrap();
        assert_eq!(quedan(&a, 901_000.0), 300_000.0);
        assert!(a["hasta"].is_number());
        // Terminada: Empezar vuelve a poner el tiempo entero.
        ordenar(&mut a, "empezar", &json!({}), 9_000_000.0).unwrap();
        assert_eq!(quedan(&a, 9_000_000.0), 300_000.0);
    }
    #[test]
    fn cronometro() {
        let mut a = json!({ "clase": "reloj", "modo": "adelante" });
        ordenar(&mut a, "empezar", &json!({}), 1000.0).unwrap();
        ordenar(&mut a, "pausar", &json!({}), 6000.0).unwrap();
        assert_eq!(a["van"], 5000);
        ordenar(&mut a, "empezar", &json!({}), 10_000.0).unwrap();
        assert_eq!(a["desde"], 5000);
        assert!(ordenar(&mut a, "mover", &json!({ "seg": 5 }), 0.0).is_err());
    }
    #[test]
    fn cuanto_vale_cada_donacion() {
        let a = atras(json!({ "s_moneda": 2, "s_kick": 0.5, "s_sub": 90, "s_bits": 30, "s_super": 45 }));
        for (c, m, s) in [("moneda", 5., 10.), ("kicks", 10., 5.), ("sub", 14., 90.), ("miembro", 0., 90.), ("regalo", 5., 450.), ("bits", 200., 60.), ("superchat", 20., 45.), ("raid", 100., 0.)] {
            assert_eq!(cambia(&a, c, m), s * 1000., "{c}");
        }
        assert_eq!(cambia(&atras(json!({ "donar": "restar" })), "moneda", 5.), -5000.);
        assert_eq!(cambia(&atras(json!({ "donar": "no" })), "moneda", 5.), 0.);
        assert_eq!(cambia(&json!({}), "moneda", 5.), 0.);
    }
    #[test]
    fn las_donaciones_mueven_la_cuenta() {
        let f = |a: Value| json!({ "id": "r", "tipo": "web", "ajustes": a });
        let l = [json!({ "clase": "moneda", "monto": 10 }), json!({ "clase": "sub", "monto": 1 })];
        let con = |a: Value, ahora: f64| { let mut d = json!({ "fuentes": [f(a)] }); let si = donaciones(&mut d, &l, ahora); (si, d["fuentes"][0]["ajustes"].clone()) };
        let a = con(atras(json!({ "hasta": 100_000 })), 40_000.0).1;
        assert_eq!((&a["hasta"], &a["ultima"]["ms"], &a["ultima"]["en"]), (&json!(170_000), &json!(70_000), &json!(40_000)));
        assert!(con(atras(json!({ "donar": "no" })), 0.0).1["ultima"].is_null());
        // Sin empezar cambia el tiempo con el que va a empezar.
        assert_eq!(con(atras(json!({})), 0.0).1["quedan"], 370_000);
        // Terminada: sumar la revive y restar no baja de cero.
        assert_eq!(con(atras(json!({ "hasta": 1000 })), 50_000.0).1["hasta"], 120_000);
        assert_eq!(con(atras(json!({ "hasta": 60_000, "donar": "restar" })), 50_000.0).1["hasta"], 50_000);
        assert!(!con(atras(json!({ "donar": "no" })), 0.0).0);
        assert!(!con(json!({ "clase": "reloj", "modo": "hora", "donar": "sumar" }), 0.0).0);
    }
    #[test]
    fn un_documento_viejo_no_mueve_el_reloj() {
        let d = |a: Value| json!({ "fuentes": [{ "id": "r", "tipo": "web", "ajustes": a }] });
        let viejo = d(atras(json!({ "hasta": 500_000 })));
        let mut nuevo = d(atras(json!({ "hasta": 400_000, "tam": 90 })));
        conservar(&viejo, &mut nuevo);
        assert_eq!((&nuevo["fuentes"][0]["ajustes"]["hasta"], &nuevo["fuentes"][0]["ajustes"]["tam"]), (&json!(500_000), &json!(90)));
        // Al elegir otro tiempo antes de empezar, manda el nuevo.
        let mut nuevo = d(atras(json!({ "dura": 600, "quedan": 310_000 })));
        conservar(&d(atras(json!({ "quedan": 310_000 }))), &mut nuevo);
        assert_eq!(quedan(&nuevo["fuentes"][0]["ajustes"], 0.0), 600_000.0);
        assert_eq!(marcha(&viejo), json!({ "r": { "hasta": 500_000 } }));
    }
}
