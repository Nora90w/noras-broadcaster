//! Forma del documento: valores de fábrica, arreglos al abrir uno viejo y preguntas que se le hacen.
use serde_json::{json, Map, Value};
use std::collections::{HashMap, HashSet};

/// Lecturas cortas de un valor JSON, con un valor de respaldo cuando falta.
pub trait Lee {
    fn s(&self, k: &str) -> &str;
    fn n(&self, k: &str) -> f64;
    fn si(&self, k: &str) -> bool;
    fn l(&self, k: &str) -> &[Value];
    /// Encendido, salvo que diga `on: false`.
    fn on(&self) -> bool;
}
impl Lee for Value {
    fn s(&self, k: &str) -> &str {
        self[k].as_str().unwrap_or("")
    }
    fn n(&self, k: &str) -> f64 {
        self[k].as_f64().unwrap_or(0.0)
    }
    fn si(&self, k: &str) -> bool {
        self[k].as_bool().unwrap_or(false)
    }
    fn l(&self, k: &str) -> &[Value] {
        self[k].as_array().map_or(&[], |a| a)
    }
    fn on(&self) -> bool {
        self["on"] != false
    }
}
/// Un número, entero si no tiene decimales.
pub fn num(x: f64) -> Value {
    if x.fract() == 0.0 && x.abs() < 9e15 {
        json!(x as i64)
    } else {
        json!(x)
    }
}
pub fn uid() -> String {
    let mut b = [0u8; 7];
    let _ = getrandom::fill(&mut b);
    b.iter().map(|x| b"0123456789abcdefghijklmnopqrstuvwxyz"[*x as usize % 36] as char).collect()
}
pub fn lista<'a>(v: &'a mut Value, k: &str) -> &'a mut Vec<Value> {
    if !v[k].is_array() {
        v[k] = json!([]);
    }
    v[k].as_array_mut().unwrap()
}
pub fn por_id<'a>(l: &'a [Value], id: &str) -> Option<&'a Value> {
    l.iter().find(|x| x["id"] == id)
}
pub fn por_id_mut<'a>(l: &'a mut [Value], id: &str) -> Option<&'a mut Value> {
    l.iter_mut().find(|x| x["id"] == id)
}
/// Copia encima solo lo que trae `otro`.
pub fn encima(v: &mut Value, otro: Value) {
    if let (Some(a), Value::Object(b)) = (v.as_object_mut(), otro) {
        a.extend(b);
    }
}

/// Lo que cambia mientras corre un reloj. Igual que en reloj.rs: solo lo mueve la app.
pub const MARCHA: [&str; 4] = ["hasta", "quedan", "desde", "van"];
/// Lo que puede cambiar la cuenta atrás: clave, nombre y segundos de fábrica. Los mismos que en reloj.rs.
pub const VALEN: [(&str, &str, f64); 5] = [("s_moneda", "Cada moneda de TikTok", 1.), ("s_kick", "Cada Kick", 1.), ("s_sub", "Cada suscripción o miembro", 60.), ("s_bits", "Cada 100 bits", 60.), ("s_super", "Cada Super Chat", 60.)];
/// Donaciones para probar la cuenta atrás: plataforma, nombre, clase y cantidad.
pub const DONACIONES: [(&str, &str, &str, f64); 13] = [
    ("TikTok", "Rosa (1 moneda)", "moneda", 1.), ("TikTok", "TikTok (1 moneda)", "moneda", 1.), ("TikTok", "Perfume (20 monedas)", "moneda", 20.), ("TikTok", "Dona (30 monedas)", "moneda", 30.), ("TikTok", "Galaxia (1000 monedas)", "moneda", 1000.),
    ("Kick", "10 Kicks", "kicks", 10.), ("Kick", "100 Kicks", "kicks", 100.), ("Kick", "Suscripción", "sub", 1.), ("Kick", "5 suscripciones regaladas", "regalo", 5.),
    ("Twitch", "Suscripción", "sub", 1.), ("Twitch", "100 bits", "bits", 100.), ("YouTube", "Miembro", "miembro", 1.), ("YouTube", "Super Chat", "superchat", 1.),
];

pub struct Sitio {
    pub nombre: &'static str,
    pub url: &'static str,
    pub max: u32,
}
pub const SITIOS: [Sitio; 6] = [
    Sitio { nombre: "Twitch", url: "rtmps://ingest.global-contribute.live-video.net:443/app", max: 6000 },
    Sitio { nombre: "YouTube", url: "rtmps://a.rtmps.youtube.com/live2", max: 51000 },
    Sitio { nombre: "Kick", url: "", max: 8000 },
    Sitio { nombre: "TikTok", url: "", max: 6000 },
    Sitio { nombre: "Facebook", url: "rtmps://live-api-s.facebook.com:443/rtmp/", max: 8000 },
    Sitio { nombre: "Otro", url: "", max: 0 },
];
pub fn sitio(n: &str) -> &'static Sitio {
    SITIOS.iter().find(|s| s.nombre == n).unwrap_or(&SITIOS[5])
}
pub const CHATS: [(&str, &str, &str); 4] = [("twitch", "Twitch", "#a970ff"), ("kick", "Kick", "#3fc411"), ("youtube", "YouTube", "#ff4e45"), ("tiktok", "TikTok", "#12b8b2")];
/// Tipos de fuente que cambian de nombre según el sistema.
pub fn tipo(que: &str, windows: bool) -> &'static str {
    match (que, windows) {
        ("pantalla", true) => "monitor_capture",
        ("pantalla", _) => "xshm_input",
        ("pc", true) => "wasapi_output_capture",
        ("pc", _) => "pulse_output_capture",
        ("mic", true) => "wasapi_input_capture",
        ("mic", _) => "pulse_input_capture",
        (_, true) => "text_gdiplus",
        _ => "text_ft2_source",
    }
}
/// Códec con el que sale un destino. Fuera de YouTube y de los servidores propios, siempre H.264. Igual que `codec_para` en estudio.rs.
pub fn codec_para<'a>(x: &Value, codec: &'a str) -> &'a str {
    if codec != "h264" && (!matches!(x.s("sitio"), "YouTube" | "Otro") || x.s("url").to_lowercase().contains(".live-video.net")) {
        "h264"
    } else {
        codec
    }
}
/// Tope del retraso de la transmisión, en segundos. Igual que `MAX_DELAY` en salidas.cpp.
pub const RETRASO_MAX: f64 = 300.0;
pub fn kbps_de(d: &Value, x: &Value) -> f64 {
    [x.n("bitrate"), por_id(d.l("lienzos"), x.s("lienzo")).map_or(0.0, |l| l.n("bitrate")), d["salida"].n("bitrate")].into_iter().find(|k| *k > 0.0).unwrap_or(0.0)
}
/// MB que ocupa el retraso, en RAM y en disco. Hay una copia por compresión y lo que pasa de 64 MB va a un archivo temporal.
pub fn espacio_retraso(d: &Value) -> (f64, f64) {
    let s = &d["salida"];
    let mb = |k: f64| s.n("retraso") * (k + s.n("audio")) / 8000.0;
    let (mut colas, mut ram, mut disco) = (HashMap::new(), 0.0, 0.0);
    for x in d.l("destinos").iter().filter(|x| x.si("on")) {
        let k = kbps_de(d, x);
        if x.s("url").starts_with("rtmp") {
            colas.insert((x.s("lienzo"), k as i64, codec_para(x, s.s("codec")), x["pista"].as_i64().unwrap_or(1)), mb(k));
        } else {
            ram += mb(k);
        }
    }
    for m in colas.values() {
        ram += m.min(64.0);
        disco += (m - 64.0).max(0.0);
    }
    (ram, disco)
}
/// Milisegundos como 05:00 o 01:05:00.
pub fn reloj(ms: f64) -> String {
    let s = (ms.max(0.0) / 1000.0).ceil() as i64;
    let corto = format!("{:02}:{:02}", s / 60 % 60, s % 60);
    if s >= 3600 { format!("{:02}:{corto}", s / 3600) } else { corto }
}
/// Segundos como 4:05.
pub fn minutos(s: f64) -> String {
    format!("{}:{:02}", (s / 60.0) as i64, s as i64 % 60)
}
/// Destinos a la vez con los que se ha probado la app.
pub const PROBADOS: usize = 4;
pub fn canales_activos(d: &Value) -> Vec<&'static str> {
    d["chat"].l("canales").iter().filter(|c| c.si("on") && !c.s("nombre").is_empty()).filter_map(|c| CHATS.iter().find(|x| x.0 == c.s("sitio")).map(|x| x.1)).collect()
}
/// Con qué plataforma nace un chat en pantalla: la primera que todavía no tenga el suyo.
pub fn chat_libre(d: &Value) -> &'static str {
    let hay = canales_activos(d);
    hay.iter().find(|x| !d.l("fuentes").iter().any(|f| f["ajustes"]["clase"] == "chat" && f["ajustes"]["de"] == **x)).or(hay.first()).copied().unwrap_or("")
}
/// Recorre lo que se ve en unas escenas, también dentro de las escenas puestas en otras. `f` recibe el id de cada fuente o escena.
pub fn recorrer<'a>(d: &'a Value, escenas: impl IntoIterator<Item = &'a str>, f: &mut dyn FnMut(&'a str)) {
    let (mut vistas, mut cola) = (HashSet::new(), escenas.into_iter().collect::<Vec<_>>());
    while let Some(id) = cola.pop() {
        if !vistas.insert(id) {
            continue;
        }
        for i in por_id(d.l("escenas"), id).map_or(&[][..], |e| e.l("elementos")).iter().filter(|i| i.on()) {
            f(i.s("fuente"));
            cola.push(i.s("fuente"));
        }
    }
}
/// Los chats en pantalla que mostrarían mensajes de otra plataforma en un directo de Twitch. Sus condiciones no lo permiten.
pub fn chat_ajeno(d: &Value) -> Vec<&Value> {
    let l: HashSet<_> = d.l("destinos").iter().filter(|x| x.si("on") && x["sitio"] == "Twitch").map(|x| x.s("lienzo")).collect();
    let otros = canales_activos(d).iter().any(|x| *x != "Twitch");
    let mut ids = HashSet::new();
    recorrer(d, d.l("escenas").iter().filter(|e| l.contains(e.s("lienzo"))).map(|e| e.s("id")), &mut |id| drop(ids.insert(id)));
    d.l("fuentes")
        .iter()
        .filter(|f| ids.contains(f.s("id")) && f["ajustes"]["clase"] == "chat" && if f["ajustes"].s("de").is_empty() { otros } else { f["ajustes"]["de"] != "Twitch" })
        .collect()
}
/// Pantalla y juego capturándose a la vez en estas escenas: es el doble de trabajo y puede dar tirones. Devuelve las pantallas, o nada.
pub fn captura_doble<'a>(d: &'a Value, escenas: Vec<&'a str>) -> Vec<&'a Value> {
    let (mut juego, mut l): (bool, Vec<&Value>) = (false, vec![]);
    recorrer(d, escenas, &mut |id| {
        if let Some(f) = por_id(d.l("fuentes"), id) {
            juego |= f["tipo"] == "game_capture";
            if f["tipo"] == "monitor_capture" && !l.iter().any(|x| x["id"] == id) {
                l.push(f);
            }
        }
    });
    if juego { l } else { vec![] }
}
/// Las escenas que se están dibujando para la transmisión.
pub fn al_aire(d: &Value) -> Vec<&str> {
    d.l("lienzos").iter().filter(|l| l.on()).map(|l| l.s("escena")).collect()
}
/// ¿Esa fuente se ve ahora? Cuenta también si está en una escena puesta dentro de otra.
pub fn se_ve(d: &Value, id: &str) -> bool {
    let mut si = false;
    recorrer(d, al_aire(d), &mut |x| si |= x == id);
    si
}
/// Quita una escena. Sus vinculadas en los otros lienzos se van con ella si están vacías. Ningún lienzo queda en una escena vacía.
pub fn sin_escena(d: &mut Value, id: &str) -> bool {
    let esc = d.l("escenas").to_vec();
    let Some(e) = por_id(&esc, id) else { return false };
    let Some(otra) = esc.iter().find(|x| x["lienzo"] == e["lienzo"] && x["id"] != id) else { return false };
    let mut fuera = HashSet::from([id.to_string()]);
    for x in &esc {
        if !e.s("grupo").is_empty() && x["grupo"] == e["grupo"] && x.l("elementos").is_empty() && esc.iter().any(|y| y["lienzo"] == x["lienzo"] && y["id"] != x["id"]) {
            fuera.insert(x.s("id").into());
        }
    }
    for l in lista(d, "lienzos") {
        if fuera.contains(l.s("escena")) {
            let quedan: Vec<_> = esc.iter().filter(|x| x["lienzo"] == l["id"] && !fuera.contains(x.s("id"))).collect();
            if let Some(x) = quedan.iter().find(|x| !otra.s("grupo").is_empty() && x["grupo"] == otra["grupo"]).or(quedan.first()) {
                l["escena"] = x["id"].clone();
            }
        }
    }
    lista(d, "escenas").retain(|x| !fuera.contains(x.s("id")));
    for x in lista(d, "escenas") {
        lista(x, "elementos").retain(|i| !fuera.contains(i.s("fuente")));
    }
    true
}
/// Quita las fuentes que ya no usa ninguna escena.
pub fn limpiar(d: &mut Value) {
    let usadas: HashSet<String> = d.l("escenas").iter().flat_map(|e| e.l("elementos")).map(|i| i.s("fuente").to_string()).collect();
    lista(d, "fuentes").retain(|f| f.si("global") || usadas.contains(f.s("id")));
}
pub fn elemento(fuente: &str, x: f64, y: f64, w: f64, h: f64) -> Value {
    json!({ "id": uid(), "fuente": fuente, "x": num(x.round()), "y": num(y.round()), "w": num(w.round()), "h": num(h.round()), "giro": 0, "izq": 0, "arr": 0, "der": 0, "aba": 0, "encaje": "dentro", "on": true })
}
/// Quita las alertas, metas y últimos eventos que la app traía antes. Devuelve si había algo.
pub fn sin_alertas(d: &mut Value) -> bool {
    let fuera: HashSet<String> = d.l("fuentes").iter().filter(|f| f["tipo"] == "web" && matches!(f["ajustes"].s("clase"), "alertas" | "meta" | "evento")).map(|f| f.s("id").into()).collect();
    let mut hubo = !fuera.is_empty();
    if hubo {
        lista(d, "fuentes").retain(|f| !fuera.contains(f.s("id")));
        lista(d, "escenas").iter_mut().for_each(|e| lista(e, "elementos").retain(|i| !fuera.contains(i.s("fuente"))));
    }
    let mut quitar = |l: &mut Vec<Value>| {
        let n = l.len();
        l.retain(|p| p["hace"] != "alerta");
        hubo |= l.len() != n;
    };
    d["macros"].as_array_mut().into_iter().flatten().for_each(|m| quitar(lista(m, "pasos")));
    if let Some(l) = d["chat"]["comandos"].as_array_mut() {
        quitar(l);
    }
    hubo
}
/// Antes los relojes nacían con un fondo verde. Una sola vez, a los que siguen como vinieron se les quita; los elegidos a mano no cambian.
pub fn sin_verde(d: &mut Value) -> bool {
    if d["interfaz"]["sin_verde"] == true {
        return false;
    }
    let mut hubo = false;
    for f in d["fuentes"].as_array_mut().into_iter().flatten() {
        let a = &mut f["ajustes"];
        if a["clase"].is_string() && a["fondo"] == "#0e2316" && a["opacidad"] == 0.9 {
            a["fondo"] = "#111111".into();
            if a["clase"] == "reloj" {
                a["opacidad"] = 0.into();
            }
            hubo = true;
        }
    }
    encima(&mut d["interfaz"], json!({ "sin_verde": true }));
    hubo
}
/// Pone los valores de fábrica que falten, sin tocar los que ya están.
fn debajo(v: &mut Value, base: Value) {
    if !v.is_object() {
        *v = json!({});
    }
    let a = v.as_object_mut().unwrap();
    for (k, x) in base.as_object().cloned().unwrap_or(Map::new()) {
        a.entry(k).or_insert(x);
    }
}
pub fn interfaz() -> Value {
    json!({
        "idioma": "es", "tema": "oscuro", "escala": 1, "estudio": false, "intercambiar": true, "iman": true, "guias": false, "confirmar": true, "confirmar_inicio": false, "confirmar_grabar": false, "esconder": false, "buscar_version": true, "ver_estadisticas": false, "inicio_oculto": false, "seguir_oculto": false, "encima": false, "bloqueo": false, "fijos": false,
        "iman_fuerza": 9, "iman_bordes": true, "iman_centro": true, "iman_fuentes": true,
        "paneles": { "izquierda": [], "abajo": ["escenas", "fuentes", "mezclador", "destinos", "controles"], "derecha": ["propiedades", "chat"], "ocultos": ["actividad", "botones", "estadisticas"] },
        "medidas": { "abajo": 250, "izquierda": 270, "derecha": 310 }, "anchos": {}, "consumo": true
    })
}
pub fn completar(d: &mut Value, carpeta: &str) {
    sin_alertas(d);
    d["v"] = json!(1);
    let fps = d["fps"].as_f64().unwrap_or(60.0);
    let comun = [10., 20., 24., 25., 30., 48., 50., 60., 120., 144., 165., 240., 360.].contains(&fps);
    debajo(d, json!({ "fps": 60, "suave": false, "fps_den": 1, "fps_tipo": if comun { "comun" } else { "entero" }, "transicion": { "tipo": "fade_transition", "ms": 300, "ajustes": {} }, "destinos": [], "perfil": "Principal", "coleccion": "Principal", "atajos": {}, "macros": [], "monitor": { "nombre": "Default", "dispositivo": "default" }, "fuentes": [], "escenas": [], "lienzos": [] }));
    debajo(&mut d["salida"], json!({ "codec": "h264", "codificador": "auto", "bitrate": 6000, "calidad": "minimo", "clave_seg": 2, "audio": 160, "retraso": 0, "juego": false, "avanzado": {} }));
    debajo(&mut d["grabar"], json!({ "formatos": ["mkv"], "calidad": "igual", "qp": 20, "bitrate": 20000, "audio_tipo": "aac", "audio": 0, "pistas": 1, "cortar_min": 0, "lienzos": [], "al_transmitir": false, "mantener": false }));
    if d["grabar"].s("carpeta").is_empty() {
        d["grabar"]["carpeta"] = carpeta.into();
    }
    debajo(&mut d["repeticion"], json!({ "formatos": ["mp4"], "segundos": 30, "mb": 512, "calidad": "grabar", "qp": 20, "bitrate": 20000, "al_transmitir": false, "mantener": false }));
    debajo(&mut d["chat"], json!({ "canales": CHATS.iter().map(|c| json!({ "sitio": c.0, "nombre": "", "on": false })).collect::<Vec<_>>(), "comandos": [], "guardar": false, "letra": 14 }));
    // Datos públicos del registro de la app en cada plataforma. Las claves no van aquí.
    d["chat"].as_object_mut().unwrap().retain(|k, _| k != "apps" && k != "tikfinity");
    debajo(&mut d["chat"]["bot"], json!({ "leer": true, "vel": 1, "vol": 1, "max": 180, "decir": true, "quien": "todos", "eventos": true, "insultos": "quitar", "emojis": true, "ordenes": false, "espera": 6, "bloquear": "", "permitir": "", "ignorar": "Nightbot, StreamElements, Streamlabs", "voz": "" }));
    debajo(&mut d["remoto"], json!({ "on": false, "celular": false, "puerto": 4747 }));
    debajo(&mut d["interfaz"], interfaz());
    for f in lista(d, "fuentes") {
        debajo(f, json!({ "filtros": [], "ajustes": {}, "audio": { "volumen": 1, "pistas": 1 } }));
        if f["ajustes"]["clase"] == "chat" {
            debajo(&mut f["ajustes"], json!({ "de": "" }));
        }
    }
    let esc = d.l("escenas").to_vec();
    for l in lista(d, "lienzos") {
        if !esc.iter().any(|e| e["id"] == l["escena"] && e["lienzo"] == l["id"]) {
            l["escena"] = esc.iter().find(|e| e["lienzo"] == l["id"]).map_or(Value::Null, |e| e["id"].clone());
        }
    }
}
pub fn texto(windows: bool, t: &str, tam: u32) -> Value {
    let mut v = json!({ "text": t, "font": { "face": if windows { "Segoe UI" } else { "Sans" }, "size": tam, "style": "Bold", "flags": 1 }, "outline": true });
    if windows {
        encima(&mut v, json!({ "color": 0xffffff, "outline_size": 4, "outline_color": 0x0c0f0b }));
    }
    v
}
/// Los estilos de texto que se pueden agregar. Los comparte con la ventana web.
pub fn estilos(win: bool) -> impl Iterator<Item = &'static Value> {
    static L: std::sync::OnceLock<Value> = std::sync::OnceLock::new();
    let l = L.get_or_init(|| serde_json::from_str(include_str!("../../src/nucleo/estilos.json")).expect("estilos.json"));
    l.as_array().unwrap().iter().filter(move |e| win || e["solo"] != "windows")
}
/// Lo que cambia un estilo. Lo demás (lo que dice, la letra, el archivo) es de la persona.
const LOOK: [&str; 20] = ["gap", "color", "opacity", "gradient", "gradient_color", "gradient_opacity", "color1", "color2", "bk_color", "bk_opacity", "bk_margin", "bk_round", "outline", "outline_size", "outline_color", "outline_opacity", "glow", "glow_color", "drop_shadow", "vertical"];
pub fn con_estilo(win: bool, a: &mut Value, e: &Value) {
    // El motor guarda el color al revés: azul, verde, rojo.
    let tono = |s: &str| { let n = u32::from_str_radix(s.trim_start_matches('#'), 16).unwrap_or(0xffffff); (n & 0xff) << 16 | n & 0xff00 | n >> 16 };
    if let Some(m) = a.as_object_mut() {
        LOOK.iter().for_each(|k| drop(m.remove(*k)));
    }
    let arriba = tono(e.s("arriba"));
    let abajo = e["abajo"].as_str().map(tono);
    encima(a, if win { json!({ "color": arriba, "gradient": abajo.is_some(), "gradient_color": abajo.unwrap_or(arriba) }) } else { json!({ "color1": arriba | 0xff000000, "color2": abajo.unwrap_or(arriba) | 0xff000000 }) });
    for (k, v) in e["ajustes"].as_object().into_iter().flatten() {
        a[k] = v.as_str().map_or_else(|| v.clone(), |s| json!(tono(s)));
    }
}
/// Pone o quita el movimiento de un texto: es un filtro como los demás.
pub fn con_movimiento(f: &mut Value, e: &Value, ancho: f64, nombre: String) {
    let id = format!("mov-{}", f.s("id"));
    let l = lista(f, "filtros");
    l.retain(|x| x["id"] != id);
    if e.n("corre") != 0.0 {
        l.push(json!({ "id": id, "tipo": "scroll_filter", "nombre": nombre, "on": true, "ajustes": { "speed_x": e["corre"], "speed_y": 0, "loop": true, "limit_cx": true, "cx": num(ancho) } }));
    }
}
pub fn nuevo(win: bool) -> Value {
    let sonido = |id: &str, t: &str, n: &str| json!({ "id": id, "tipo": t, "nombre": n, "ajustes": { "device_id": "default" }, "global": true, "filtros": [], "audio": { "volumen": 1, "pistas": 1 } });
    let mut llena = elemento("pantalla", 0., 0., 1080., 1920.);
    llena["encaje"] = "llenar".into();
    json!({
        "lienzos": [{ "id": "h", "nombre": "Horizontal", "w": 1920, "h": 1080, "on": true, "escena": "e1" }, { "id": "v", "nombre": "Vertical", "w": 1080, "h": 1920, "on": false, "escena": "v1" }],
        "fuentes": [
            { "id": "pantalla", "tipo": tipo("pantalla", win), "nombre": "Pantalla", "ajustes": if win { json!({ "method": 0 }) } else { json!({}) } },
            sonido("pc", tipo("pc", win), "Sonido del PC"), sonido("mic", tipo("mic", win), "Micrófono"),
            { "id": "pausa", "tipo": tipo("texto", win), "nombre": "Ya vuelvo", "ajustes": texto(win, "Ya vuelvo", 160) },
        ],
        "escenas": [
            { "id": "e1", "nombre": "Principal", "lienzo": "h", "grupo": "g1", "elementos": [elemento("pantalla", 0., 0., 1920., 1080.)] },
            { "id": "v1", "nombre": "Principal", "lienzo": "v", "grupo": "g1", "elementos": [llena] },
            { "id": "h2", "nombre": "Pausa", "lienzo": "h", "grupo": "g2", "elementos": [elemento("pausa", 288., 432., 1344., 216.)] },
            { "id": "v2", "nombre": "Pausa", "lienzo": "v", "grupo": "g2", "elementos": [elemento("pausa", 162., 768., 756., 384.)] },
        ],
    })
}
/// La misma forma con otro alto (el lado corto).
pub fn con_alto(w: f64, h: f64, alto: f64) -> (f64, f64) {
    let k = alto / w.min(h).max(1.0);
    ((w * k / 4.0).round() * 4.0, (h * k / 2.0).round() * 2.0)
}
/// Cambia el tamaño de un lienzo y lleva todo lo que tiene a la nueva escala. Con `alto` se conserva la forma.
pub fn medir_lienzo(d: &mut Value, id: &str, alto: f64, w: f64, h: f64) {
    let Some(l) = por_id_mut(lista(d, "lienzos"), id) else { return };
    let (w0, h0) = (l.n("w"), l.n("h"));
    let (mut w, mut h) = (w, h);
    if alto > 0.0 {
        (w, h) = con_alto(w0, h0, alto);
    }
    let (w, h) = (w.round().clamp(64.0, 8192.0), h.round().clamp(64.0, 8192.0));
    l["w"] = num(w);
    l["h"] = num(h);
    for e in lista(d, "escenas").iter_mut().filter(|e| e["lienzo"] == id) {
        for i in lista(e, "elementos") {
            for (k, z) in [("x", w / w0), ("y", h / h0), ("w", w / w0), ("h", h / h0)] {
                i[k] = num((i.n(k) * z).round());
            }
        }
    }
}
