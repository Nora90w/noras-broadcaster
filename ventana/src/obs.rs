//! Lee una colección de escenas de OBS y la pasa a la forma de este documento.
use crate::documento::{encima, lista, num, por_id, uid, Lee};
use serde_json::{json, Value};
use std::collections::HashMap;

/// Esquina de arriba a la izquierda a partir del punto de anclaje de OBS: 1 izquierda, 2 derecha, 4 arriba, 8 abajo.
fn esquina(x: f64, y: f64, w: f64, h: f64, ancla: i64) -> (f64, f64) {
    let lado = |a, b, p: f64, t: f64| if ancla & b != 0 { p - t } else if ancla & a != 0 { p } else { p - t / 2.0 };
    (lado(1, 2, x, w), lado(4, 8, y, h))
}
/// Acomoda un elemento traído de OBS cuando se conoce el tamaño real de su imagen.
pub fn colocar(o: &Value, e: &Value, w: f64, h: f64) -> Value {
    let (sx, sy) = (o.n("sx"), o.n("sy"));
    let (w, h) = (((w - e.n("izq") - e.n("der")) * sx).max(8.0), ((h - e.n("arr") - e.n("aba")) * sy).max(8.0));
    let (x, y) = esquina(o.n("px"), o.n("py"), w, h, o["ancla"].as_i64().unwrap_or(5));
    json!({ "x": num(x.round()), "y": num(y.round()), "w": num(w.round()), "h": num(h.round()), "encaje": if (sx - sy).abs() < 0.001 { "dentro" } else { "estirar" } })
}
fn o_uno(v: &Value, k: &str) -> f64 {
    v[k].as_f64().unwrap_or(1.0)
}
/// Devuelve el documento y los nombres de lo que no se pudo traer.
pub fn desde_obs(o: &Value, tipos: &[&str], filtros: &[&str], lienzos: &[Value], transicion: &Value) -> Result<(Value, Vec<String>), &'static str> {
    if !o["sources"].is_array() {
        return Err("Ese archivo no es de OBS.");
    }
    let mayor = |v: &Value, d: f64| v.as_f64().filter(|x| *x > 0.0).unwrap_or(d);
    let (base, ow, oh) = (&lienzos[0], mayor(&o["resolution"]["x"], 1920.0), mayor(&o["resolution"]["y"], 1080.0));
    let (kx, ky) = (base.n("w") / ow, base.n("h") / oh);
    let (mut faltan, mut ids, mut fuentes, mut escenas) = (vec![], HashMap::new(), vec![], vec![]);
    let clave = |s: &Value| s["uuid"].as_str().unwrap_or(s.s("name")).to_string();
    let mut todas: Vec<(Value, bool)> = o.l("sources").iter().chain(o.l("groups")).map(|s| (s.clone(), false)).collect();
    for (k, v) in o.as_object().unwrap() {
        if (k.starts_with("DesktopAudioDevice") || k.starts_with("AuxAudioDevice")) && v["id"].is_string() {
            todas.push((v.clone(), true));
        }
    }
    let es_escena = |s: &Value| matches!(s.s("id"), "scene" | "group");
    for (s, global) in &todas {
        if es_escena(s) {
            ids.insert(clave(s), uid());
            continue;
        }
        let mut t = s["versioned_id"].as_str().unwrap_or(s.s("id")).to_string();
        let mut a = if s["settings"].is_object() { s["settings"].clone() } else { json!({}) };
        if s["id"] == "browser_source" {
            t = "web".into();
            a = json!({ "clase": "enlace", "url": if a.si("is_local_file") { "" } else { a.s("url") }, "w": mayor(&a["width"], 800.0), "h": mayor(&a["height"], 600.0) });
        } else if !tipos.contains(&t.as_str()) {
            t = if tipos.contains(&s.s("id")) { s.s("id").into() } else { String::new() };
        }
        if t.is_empty() || (t == "web" && a.s("url").is_empty()) {
            faltan.push(s.s("name").to_string());
            continue;
        }
        let mut fl = vec![];
        for f in s.l("filters") {
            let ft = f["versioned_id"].as_str().unwrap_or(f.s("id"));
            if filtros.contains(&ft) {
                fl.push(json!({ "id": uid(), "tipo": ft, "nombre": f["name"], "on": f["enabled"] != false, "ajustes": if f["settings"].is_object() { f["settings"].clone() } else { json!({}) } }));
            } else {
                faltan.push(f.s("name").to_string());
            }
        }
        let id = uid();
        ids.insert(clave(s), id.clone());
        let mut f = json!({ "id": id, "tipo": t, "nombre": s["name"], "ajustes": a, "filtros": fl, "audio": { "volumen": o_uno(s, "volume"), "mudo": s.si("muted"), "pistas": s["mixers"].as_i64().filter(|m| *m > 0).unwrap_or(1) } });
        if s.n("monitoring_type") > 0.0 {
            f["audio"]["escuchar"] = s["monitoring_type"].clone();
        }
        if *global {
            f["global"] = true.into();
        }
        fuentes.push(f);
    }
    for (s, _) in todas.iter().filter(|(s, _)| es_escena(s)) {
        let mut el = vec![];
        for i in s["settings"].l("items") {
            let Some(fuente) = ids.get(i.s("source_uuid")).or(ids.get(i.s("name"))) else { continue };
            let f = fuentes.iter_mut().find(|x| x["id"] == **fuente);
            // Un sonido puesto en una escena suena siempre aquí.
            let mut medida = Some((ow, oh));
            if let Some(f) = f {
                if ["wasapi_", "pulse_", "alsa_"].iter().any(|p| f.s("tipo").starts_with(p)) {
                    f["global"] = true.into();
                    continue;
                }
                medida = (f["ajustes"]["clase"] == "enlace").then(|| (f["ajustes"].n("w"), f["ajustes"].n("h")));
            }
            let mut e = json!({ "id": uid(), "fuente": fuente, "giro": i.n("rot"), "izq": i.n("crop_left"), "arr": i.n("crop_top"), "der": i.n("crop_right"), "aba": i.n("crop_bottom"), "on": i["visible"] != false, "fijo": i.si("locked"), "encaje": "dentro", "x": 0, "y": 0, "w": base["w"], "h": base["h"] });
            let (px, py, ancla) = (i["pos"].n("x") * kx, i["pos"].n("y") * ky, i["align"].as_i64().unwrap_or(5));
            let (ex, ey) = (o_uno(&i["scale"], "x"), o_uno(&i["scale"], "y"));
            if ex < 0.0 {
                e["espejo"] = true.into();
            }
            if ey < 0.0 {
                e["volteo"] = true.into();
            }
            if i.n("bounds_type") > 0.0 {
                let (w, h) = (i["bounds"].n("x") * kx, i["bounds"].n("y") * ky);
                let (x, y) = esquina(px, py, w, h, ancla);
                let encaje = match i["bounds_type"].as_i64() {
                    Some(1) => "estirar",
                    Some(3) => "llenar",
                    Some(6) => "original",
                    _ => "dentro",
                };
                encima(&mut e, json!({ "x": num(x.round()), "y": num(y.round()), "w": num(w.round()), "h": num(h.round()), "encaje": encaje }));
            } else {
                let q = json!({ "px": px, "py": py, "sx": ex.abs() * kx, "sy": ey.abs() * ky, "ancla": ancla });
                // El tamaño real de una captura se sabe recién cuando llega la imagen.
                match medida {
                    Some((w, h)) => {
                        let c = colocar(&q, &e, w, h);
                        encima(&mut e, c);
                    }
                    None => e["_obs"] = q,
                }
            }
            el.push(e);
        }
        let mut e = json!({ "id": ids[&clave(s)], "nombre": s["name"], "lienzo": base["id"], "elementos": el });
        if s["id"] == "group" {
            e["esGrupo"] = true.into();
        }
        escenas.push(e);
    }
    let orden: Vec<_> = o.l("scene_order").iter().map(|x| x.s("name")).collect();
    escenas.sort_by_key(|e| orden.iter().position(|n| *n == e.s("nombre")).unwrap_or(999));
    let actual = o["current_program_scene"].as_str().unwrap_or(o.s("current_scene"));
    let Some(activa) = escenas.iter().find(|e| e["nombre"] == actual).or(escenas.iter().find(|e| !e.si("esGrupo"))).filter(|_| escenas.iter().any(|e| !e.si("esGrupo"))).cloned() else { return Err("Ese archivo no tiene escenas.") };
    let mut l = lienzos.to_vec();
    l[0]["escena"] = activa["id"].clone();
    // Los otros lienzos nacen con la misma escena adentro, para acomodarla a gusto.
    for c in &mut l[1..] {
        let id = uid();
        escenas.push(json!({ "id": id, "nombre": activa["nombre"], "lienzo": c["id"], "elementos": [crate::documento::elemento(activa.s("id"), 0.0, 0.0, c.n("w"), c.n("h"))] }));
        c["escena"] = id.into();
    }
    let mut vistos = std::collections::HashSet::new();
    faltan.retain(|x: &String| vistos.insert(x.clone()));
    let mut d = json!({ "lienzos": l, "fuentes": fuentes, "escenas": escenas, "transicion": transicion });
    debug_assert!(por_id(d.l("escenas"), activa.s("id")).is_some());
    lista(&mut d, "fuentes");
    Ok((d, faltan))
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn trae_una_coleccion() {
        let o = json!({ "resolution": { "x": 1920, "y": 1080 }, "current_scene": "B", "scene_order": [{ "name": "B" }, { "name": "A" }], "sources": [
            { "id": "scene", "name": "A", "settings": { "items": [{ "name": "Web", "pos": { "x": 100, "y": 50 }, "scale": { "x": 0.5, "y": 0.5 } }, { "name": "Raro" }] } },
            { "id": "scene", "name": "B", "settings": { "items": [{ "name": "Mic" }, { "name": "Cam", "pos": { "x": 0, "y": 0 }, "bounds_type": 2, "bounds": { "x": 300, "y": 200 } }] } },
            { "id": "browser_source", "name": "Web", "settings": { "url": "https://a", "width": 400, "height": 300 } },
            { "id": "dshow_input", "name": "Cam" }, { "id": "wasapi_input_capture", "name": "Mic" }, { "id": "raro", "name": "Raro" }] });
        let l = [json!({ "id": "h", "w": 1280, "h": 720 }), json!({ "id": "v", "w": 720, "h": 1280 })];
        let (d, faltan) = desde_obs(&o, &["dshow_input", "wasapi_input_capture"], &[], &l, &json!({})).unwrap();
        assert_eq!(faltan, ["Raro"]);
        assert_eq!(d["escenas"][0]["nombre"], "B");
        assert_eq!(d["lienzos"][0]["escena"], d["escenas"][0]["id"]);
        let w = &d["escenas"][1]["elementos"][0];
        assert_eq!((w["x"].as_i64(), w["w"].as_i64()), (Some(67), Some(133)));
        assert!(d["fuentes"].as_array().unwrap().iter().any(|f| f["nombre"] == "Mic" && f["global"] == true));
        assert_eq!(d["escenas"].as_array().unwrap().len(), 3);
        assert!(desde_obs(&json!({}), &[], &[], &l, &json!({})).is_err());
    }
}
