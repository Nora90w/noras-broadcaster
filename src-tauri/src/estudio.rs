//! El estudio: guarda el documento (lienzos, escenas, fuentes, destinos) y traduce acciones a órdenes del motor.
//! La ventana, los atajos, el icono junto al reloj y el control remoto pasan todos por `accion`.
use crate::codificar::{self, Calidad};
use crate::macros;
use crate::motor::Motor;
use crate::reloj;
use crate::store;
use serde_json::{json, Map, Value};
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering::Relaxed};
use std::sync::{Arc, Mutex, OnceLock};
use std::time::Duration;

type Atender = Box<dyn Fn(&Value) -> Result<(), String> + Send + Sync>;
type Emit = Box<dyn Fn(&str, &Value) + Send + Sync>;

#[derive(Default)]
pub struct Estudio {
    motor: OnceLock<Arc<Motor>>,
    emit: OnceLock<Emit>,
    /// Abre, acomoda o cierra la ventana de widgets.
    atender: OnceLock<Atender>,
    doc: Mutex<Value>,
    /// Lo que declara el motor: tipos de fuente, filtros, transiciones y codificadores.
    pub tipos: Mutex<Value>,
    /// Salidas en marcha: su último aviso y la orden que las abrió, por si hay que reponerlas.
    salidas: Mutex<BTreeMap<String, (Value, Value)>>,
    /// Grabaciones terminadas que hay que convertir: archivo → formatos.
    convertir: Mutex<BTreeMap<String, Vec<String>>>,
    pub ffmpeg: OnceLock<PathBuf>,
    version: AtomicU64,
    listo: AtomicBool,
    pub mirando: AtomicBool,
    /// Últimas estadísticas del motor.
    pub datos: Mutex<Value>,
    /// Cada temporizador nuevo deja sin efecto al anterior.
    reloj: AtomicU64,
    /// Si había directo y grabación la última vez que se miró.
    marcha: Mutex<[bool; 2]>,
}

fn s<'a>(v: &'a Value, k: &str) -> &'a str {
    v[k].as_str().unwrap_or("")
}
fn yes(v: &Value, k: &str) -> bool {
    v[k].as_bool().unwrap_or(false)
}
fn n(v: &Value, k: &str, d: f64) -> f64 {
    v[k].as_f64().unwrap_or(d)
}
fn list<'a>(v: &'a Value, k: &str) -> impl Iterator<Item = &'a Value> {
    v[k].as_array().into_iter().flatten()
}
fn find<'a>(doc: &'a mut Value, kind: &str, id: &str) -> Option<&'a mut Value> {
    doc[kind].as_array_mut()?.iter_mut().find(|x| x["id"] == id)
}
/// Formatos que el motor escribe en vivo. Los demás se convierten al terminar.
pub const VIVOS: [&str; 5] = ["mkv", "mp4", "mov", "ts", "flv"];
/// Un clip se escribe una vez y los demás formatos salen de ese archivo. Devuelve el que escribe el motor y los que se crean después.
fn formatos_clip(r: &Value) -> (String, Vec<String>) {
    let mut l: Vec<String> = list(r, "formatos").filter_map(|f| f.as_str().map(String::from)).collect();
    if l.is_empty() {
        l.push("mp4".into());
    }
    match l.iter().position(|f| f == "mkv").or(l.iter().position(|f| VIVOS.contains(&f.as_str()))) {
        Some(i) => (l.remove(i), l),
        // Solo formatos que se crean al terminar: el MKV es temporal.
        None => ("mkv".into(), l.into_iter().chain(["borrar".into()]).collect()),
    }
}

/// Solo lo que el motor necesita saber.
pub fn para_motor(doc: &Value) -> Value {
    let mut d = json!({ "fps": doc["fps"], "fps_den": doc["fps_den"].as_u64().unwrap_or(1), "lienzos": doc["lienzos"], "fuentes": doc["fuentes"], "escenas": doc["escenas"], "transicion": doc["transicion"], "juego": doc["salida"]["juego"] == true, "suave": doc["suave"] == true });
    crate::hoja::traducir(&mut d);
    d
}

/// «directo:» son todos los directos; «directo:pa1» es solo ese, no también «directo:pa10».
fn toca(salida: &str, cual: &str) -> bool {
    if cual.is_empty() || cual.ends_with(':') { salida.starts_with(cual) } else { salida == cual }
}

/// Códec con el que sale un destino. Fuera de YouTube y de los servidores propios, siempre H.264. Igual que `codecPara` en documento.js.
fn codec_para<'a>(d: &Value, codec: &'a str) -> &'a str {
    let libre = ["YouTube", "Otro"].contains(&s(d, "sitio")) && !s(d, "url").to_ascii_lowercase().contains(".live-video.net");
    if libre { codec } else { "h264" }
}
/// Kick muestra su servidor sin el final, y así no sirve: le agrega el puerto y «app».
fn servidor(url: &str) -> String {
    let url = url.trim();
    match url.strip_prefix("rtmps://").map(|x| x.trim_end_matches('/')) {
        Some(h) if h.ends_with(".live-video.net") => format!("rtmps://{h}:443/app"),
        Some(h) if h.ends_with(".live-video.net:443") => format!("rtmps://{h}/app"),
        _ => url.into(),
    }
}

/// Millones de puntos por segundo de esos lienzos.
fn puntos(doc: &Value, cuales: impl Fn(&Value) -> bool) -> f64 {
    let fps = n(doc, "fps", 60.0) / n(doc, "fps_den", 1.0).max(1.0);
    list(doc, "lienzos").filter(|c| cuales(c)).map(|c| n(c, "w", 1920.0) * n(c, "h", 1080.0)).sum::<f64>() * fps / 1e6
}
/// Calidad propia de la grabación o de la repetición.
fn calidad(g: &Value) -> Calidad {
    match s(g, "calidad") {
        "alta" => Calidad::Qp(n(g, "qp", 20.0).round().clamp(1.0, 51.0) as i64),
        "kbps" => Calidad::Kbps(n(g, "bitrate", 20_000.0).clamp(500.0, 300_000.0)),
        _ => Calidad::Directo,
    }
}
impl Estudio {
    pub fn abrir(&self, motor: Arc<Motor>, emit: Emit, atender: Atender) {
        let _ = self.atender.set(atender);
        let _ = self.emit.set(emit);
        let _ = self.motor.set(motor);
    }
    pub fn motor(&self) -> Result<&Arc<Motor>, String> {
        self.motor.get().ok_or("El motor todavía no está listo.".into())
    }
    fn aviso(&self, v: Value) {
        if let Some(e) = self.emit.get() {
            e("motor", &v);
        }
    }
    pub fn emitir(&self, nombre: &str, v: &Value) {
        if let Some(e) = self.emit.get() {
            e(nombre, v);
        }
    }
    /// Lo que ve el control remoto. No incluye direcciones, claves ni archivos.
    pub fn remoto(&self) -> Value {
        let d = self.doc.lock().unwrap();
        let l = &d["lienzos"][0];
        let escenas: Vec<_> = list(&d, "escenas").filter(|e| e["lienzo"] == l["id"] && e["esGrupo"] != true).map(|e| json!({ "id": e["id"], "nombre": e["nombre"], "activa": e["id"] == l["escena"] })).collect();
        let sonidos: Vec<_> = list(&d, "fuentes").filter(|f| yes(f, "global")).map(|f| json!({ "id": f["id"], "nombre": f["nombre"], "mudo": yes(&f["audio"], "mudo"), "volumen": n(&f["audio"], "volumen", 1.0) })).collect();
        let macros: Vec<_> = list(&d, "macros").map(|m| json!({ "id": m["id"], "nombre": m["nombre"] })).collect();
        json!({ "escenas": escenas, "sonidos": sonidos, "macros": macros, "directo": self.en_marcha("directo:"), "graba": self.en_marcha("grabar:"), "repite": self.en_marcha("repeticion:") })
    }
    pub fn error(&self, texto: impl Into<String>) {
        self.aviso(json!({ "ev": "error", "texto": texto.into() }));
    }
    pub fn doc(&self) -> Value {
        self.doc.lock().unwrap().clone()
    }
    pub fn activa(&self) -> bool {
        !self.salidas.lock().unwrap().is_empty()
    }
    /// Estado de las salidas para una ventana que se acaba de abrir.
    pub fn resumen(&self) -> Value {
        let salidas: Vec<_> = self.salidas.lock().unwrap().values().map(|x| x.0.clone()).collect();
        json!({ "listo": self.listo.load(Relaxed), "salidas": salidas, "tipos": *self.tipos.lock().unwrap() })
    }
    /// Recibe el documento de la interfaz. Se manda al motor enseguida y al disco un momento después.
    pub fn cambiar(self: &Arc<Self>, mut doc: Value) -> Result<(), String> {
        {
            let mut d = self.doc.lock().unwrap();
            reloj::conservar(&d, &mut doc);
            *d = doc;
        }
        self.publicar()
    }
    /// Lleva el documento al disco, al motor y a la hoja.
    fn publicar(self: &Arc<Self>) -> Result<(), String> {
        let v = self.version.fetch_add(1, Relaxed) + 1;
        let me = self.clone();
        std::thread::spawn(move || {
            std::thread::sleep(Duration::from_millis(600));
            if me.version.load(Relaxed) == v {
                if let Err(e) = store::guardar(&me.doc()) {
                    me.error(e);
                }
            }
        });
        // Un problema con el video no puede dejar sin chat ni sin bot.
        let video = if self.listo.load(Relaxed) {
            let d = para_motor(&self.doc.lock().unwrap());
            self.motor().and_then(|m| m.ask(json!({ "orden": "estado", "estado": d }))).map(drop)
        } else {
            Ok(())
        };
        self.hoja().and(video)
    }
    /// Cambia el documento desde fuera de la ventana, y se lo cuenta.
    fn editar(self: &Arc<Self>, f: impl FnOnce(&mut Value) -> Result<(), String>) -> Result<(), String> {
        let mut d = self.doc();
        f(&mut d)?;
        self.cambiar(d.clone())?;
        if let Some(e) = self.emit.get() {
            e("doc", &d);
        }
        Ok(())
    }

    /// Los relojes se mueven dentro del candado: una donación no puede perderse por un cambio de la ventana.
    fn relojes(self: &Arc<Self>, d: &Value) -> Result<Value, String> {
        let ahora = chrono::Utc::now().timestamp_millis() as f64;
        let marcha = {
            let mut doc = self.doc.lock().unwrap();
            if let Some(l) = d["sucesos"].as_array() {
                if !reloj::donaciones(&mut doc, l, ahora) {
                    return Ok(Value::Null);
                }
            } else {
                let f = find(&mut doc, "fuentes", s(d, "id")).filter(|f| reloj::es(f)).ok_or("Esa fuente no es un reloj.")?;
                // La prueba solo dice cuánto cambiaría: el reloj de verdad no se toca. Sin transmitir ni grabar, también se ve un momento en la escena.
                if s(d, "hace") == "probar" {
                    let mut a = f["ajustes"].clone();
                    // La ventana puede acabar de elegir sumar o restar y no haberlo mandado todavía.
                    if d["donar"].is_string() {
                        a["donar"] = d["donar"].clone();
                    }
                    let ms = reloj::cambia(&a, s(d, "clase"), n(d, "monto", 0.0));
                    drop(doc);
                    if ms != 0.0 && !self.en_marcha("directo:") && !self.en_marcha("grabar:") {
                        self.emitir("reloj-prueba", &json!({ "id": d["id"], "ms": ms, "en": ahora }));
                    }
                    return Ok(ms.into());
                }
                reloj::ordenar(&mut f["ajustes"], s(d, "hace"), d, ahora)?;
            }
            reloj::marcha(&doc)
        };
        self.publicar()?;
        self.emitir("reloj", &marcha);
        Ok(Value::Null)
    }

    /// Avisos del motor. Corre en el hilo que lee sus respuestas: aquí no se le puede preguntar nada.
    pub fn oir(self: &Arc<Self>, v: &Value) {
        match s(v, "ev") {
            "listo" => {
                let me = self.clone();
                std::thread::spawn(move || {
                    if let Err(e) = me.reponer() {
                        me.error(e);
                    }
                });
                return;
            }
            "caido" => self.listo.store(false, Relaxed),
            "datos" => *self.datos.lock().unwrap() = v.clone(),
            "salida" => {
                let (id, estado) = (s(v, "salida").to_string(), s(v, "estado"));
                let mut all = self.salidas.lock().unwrap();
                if estado == "detenida" {
                    all.remove(&id);
                    drop(all);
                    self.terminar(s(v, "archivo").to_string(), !s(v, "error").is_empty());
                } else if let Some(x) = all.get_mut(&id) {
                    x.0 = v.clone();
                    drop(all);
                }
                self.cambio_marcha();
            }
            "repeticion" => {
                let (archivo, doc) = (s(v, "archivo").to_string(), self.doc());
                let (_, despues) = formatos_clip(&doc["repeticion"]);
                if !archivo.is_empty() && !despues.is_empty() {
                    self.convertir.lock().unwrap().insert(archivo.clone(), despues);
                    self.terminar(archivo, false);
                }
            }
            _ => {}
        }
        self.aviso(v.clone());
    }
    /// Corre las macros que esperan el comienzo o el final de un directo o una grabación.
    fn cambio_marcha(self: &Arc<Self>) {
        let ahora = [("directo:", "directo"), ("grabar:", "graba")].map(|(p, n)| (n, self.salidas.lock().unwrap().iter().any(|(k, v)| k.starts_with(p) && s(&v.0, "estado") != "conectando")));
        let antes = std::mem::replace(&mut *self.marcha.lock().unwrap(), ahora.map(|x| x.1));
        if ahora.iter().any(|x| x.1) {
            crate::consumo::anotar(self.clone());
        }
        for ((n, si), era) in ahora.into_iter().zip(antes) {
            if si != era {
                let (me, que) = (self.clone(), format!("{n}_{}", if si { "inicia" } else { "termina" }));
                std::thread::spawn(move || macros::avisar(&me, &que, ""));
            }
        }
    }
    /// El motor acaba de abrir: le entrega el documento y vuelve a poner lo que estaba en marcha.
    fn reponer(self: &Arc<Self>) -> Result<(), String> {
        let m = self.motor()?;
        *self.tipos.lock().unwrap() = m.ask(json!({ "orden": "tipos" }))?;
        self.listo.store(true, Relaxed);
        let doc = self.doc();
        if doc.is_object() {
            m.ask(json!({ "orden": "estado", "estado": para_motor(&doc) }))?;
        }
        m.ask(json!({ "orden": "medidores", "si": self.mirando.load(Relaxed) }))?;
        self.escuchar(&doc);
        if let Err(e) = self.hoja() {
            self.error(e);
        }
        self.aviso(json!({ "ev": "listo", "tipos": *self.tipos.lock().unwrap() }));
        let old: Vec<Value> = std::mem::take(&mut *self.salidas.lock().unwrap()).into_values().map(|x| x.1).collect();
        for mut o in old {
            if let Some(f) = o["archivo"].as_str() {
                let p = Path::new(f);
                let (stem, ext) = (p.file_stem().unwrap_or_default().to_string_lossy(), p.extension().unwrap_or_default().to_string_lossy());
                let hora = chrono::Local::now().format("%H-%M-%S");
                o["archivo"] = p.with_file_name(format!("{stem} sigue {hora}.{ext}")).to_string_lossy().replace('\\', "/").into();
            }
            if let Err(e) = self.iniciar(o) {
                self.error(e);
            }
        }
        Ok(())
    }
    fn hoja(&self) -> Result<(), String> {
        self.atender.get().map_or(Ok(()), |f| f(&self.doc()))
    }
    fn escuchar(&self, doc: &Value) {
        if let (Ok(m), Some(d)) = (self.motor(), doc["monitor"].as_object()) {
            let v = |k: &str| d.get(k).and_then(Value::as_str).unwrap_or("default").to_string();
            let _ = m.ask(json!({ "orden": "monitor", "nombre": v("nombre"), "dispositivo": v("dispositivo") }));
        }
    }

    /// Abre una salida. `video.tipo` puede traer varios codificadores separados por comas: usa el primero que funcione.
    fn iniciar(&self, orden: Value) -> Result<(), String> {
        let id = s(&orden, "salida").to_string();
        let tipos: Vec<String> = s(&orden["video"], "tipo").split(',').map(String::from).collect();
        let mut last = "No encontré un codificador de video que funcione.".to_string();
        for (n, t) in tipos.iter().enumerate() {
            let mut o = orden.clone();
            o["orden"] = "iniciar".into();
            o["video"]["ajustes"] = o["video"]["por_tipo"][t].clone();
            o["video"]["tipo"] = t.as_str().into();
            o["video"].as_object_mut().unwrap().remove("por_tipo");
            self.salidas.lock().unwrap().insert(id.clone(), (json!({ "ev": "salida", "salida": id, "estado": "conectando" }), orden.clone()));
            match self.motor()?.ask(o) {
                Ok(_) => {
                    if n > 0 && t == "obs_x264" {
                        self.aviso(json!({ "ev": "aviso", "texto": "La tarjeta gráfica no pudo comprimir el video. Uso el procesador (x264), que gasta más." }));
                    }
                    return Ok(());
                }
                Err(e) => last = e,
            }
            self.salidas.lock().unwrap().remove(&id);
        }
        self.aviso(json!({ "ev": "salida", "salida": id, "estado": "detenida", "error": last }));
        Err(last)
    }
    fn orden_video(&self, doc: &Value, lienzo: &str, aparte: Calidad, kbps: Option<f64>) -> Value {
        let mut salida = doc["salida"].clone();
        let c = list(doc, "lienzos").find(|c| c["id"] == lienzo).cloned().unwrap_or_default();
        if let Some(k) = kbps.or(c["bitrate"].as_f64()).filter(|k| *k > 0.0) {
            salida["bitrate"] = k.into();
        }
        let mut v = codificar::video(&salida, &self.tipos.lock().unwrap(), aparte, puntos(doc, |c| c["on"] != false));
        for k in ["w", "h"] {
            if let Some(x) = c["salida"][k].as_f64().filter(|x| *x > 0.0) {
                v[k] = x.into();
            }
        }
        v
    }
    fn iniciar_destino(&self, doc: &Value, d: &Value) -> Result<(), String> {
        let id = s(d, "id");
        let clave = store::get_key(id);
        let nombre = s(d, "nombre");
        if s(d, "url").trim().is_empty() {
            return Err(format!("{nombre}: falta la dirección del servidor."));
        }
        if clave.is_empty() && store::has_key(id) {
            return Err(format!("{nombre}: No pude abrir el llavero de tu sistema. Desbloquéalo o escribe la clave otra vez."));
        }
        if clave.is_empty() && s(d, "url").starts_with("rtmp") {
            return Err(format!("{nombre}: falta la clave de transmisión."));
        }
        let kbps = d["bitrate"].as_f64().filter(|b| *b > 0.0);
        let mut con = doc.clone();
        let elegido = s(&doc["salida"], "codec");
        if !elegido.is_empty() && codec_para(d, elegido) != elegido {
            con["salida"]["codec"] = "h264".into();
            con["salida"]["codificador"] = "auto".into();
        }
        self.iniciar(json!({
            "salida": format!("directo:{id}"), "lienzo": d["lienzo"], "clase": "directo", "url": servidor(s(d, "url")), "clave": clave,
            "retraso": n(&doc["salida"], "retraso", 0.0).clamp(0.0, 300.0), "video": self.orden_video(&con, s(d, "lienzo"), Calidad::Directo, kbps), "sonido": codificar::sonido(&doc["salida"], &Value::Null, "", n(d, "pista", 1.0) as u32),
        }))
        .map_err(|e| format!("{nombre}: {e}"))
    }
    fn carpeta(&self, doc: &Value) -> Result<String, String> {
        let dir = s(&doc["grabar"], "carpeta").to_string();
        std::fs::create_dir_all(&dir).map_err(|_| format!("No puedo escribir en la carpeta «{dir}». Elige otra en Ajustes."))?;
        Ok(dir.replace('\\', "/"))
    }
    fn grabar(&self, doc: &Value) -> Result<(), String> {
        let g = &doc["grabar"];
        let dir = self.carpeta(doc)?;
        let pedidos: Vec<String> = list(g, "formatos").filter_map(|f| f.as_str().map(String::from)).collect();
        let (mut vivos, despues): (Vec<_>, Vec<_>) = pedidos.into_iter().partition(|f| VIVOS.contains(&f.as_str()));
        // Sin formato en vivo se graba en MKV y se borra después de convertir.
        let temporal = vivos.is_empty();
        if temporal {
            vivos.push("mkv".into());
        }
        let ahora = chrono::Local::now().format("%Y-%m-%d %H-%M-%S");
        let principal = s(&doc["lienzos"][0], "id").to_string();
        let mut lienzos: Vec<String> = list(g, "lienzos").filter_map(|x| x.as_str().map(String::from)).filter(|l| list(doc, "lienzos").any(|c| c["id"] == **l && c["on"] != false)).collect();
        if lienzos.is_empty() {
            lienzos.push(principal.clone());
        }
        let pistas = (n(g, "pistas", 1.0) as u32).max(1);
        for l in &lienzos {
            let c = list(doc, "lienzos").find(|c| c["id"] == **l).unwrap();
            let nombre = if *l == principal { String::new() } else { format!(" {}", limpio(s(c, "nombre"))) };
            for (i, f) in vivos.iter().enumerate() {
                let archivo = format!("{dir}/Nora {ahora}{nombre}.{f}");
                if i == 0 && !despues.is_empty() {
                    let mut x = despues.clone();
                    if temporal {
                        x.push("borrar".into());
                    }
                    self.convertir.lock().unwrap().insert(archivo.clone(), x);
                }
                self.iniciar(json!({
                    "salida": format!("grabar:{l}:{f}"), "lienzo": l, "clase": "archivo", "archivo": archivo, "cortar_min": n(g, "cortar_min", 0.0),
                    // FLV solo admite una pista de sonido.
                    "video": self.orden_video(doc, l, calidad(g), None), "sonido": codificar::sonido(&doc["salida"], g, f, if f == "flv" { 1 } else { pistas }),
                }))?;
            }
        }
        Ok(())
    }
    fn repeticion(&self, doc: &Value) -> Result<(), String> {
        let g = &doc["grabar"];
        let seg = n(&doc["repeticion"], "segundos", 30.0).clamp(5.0, 1200.0);
        let r = &doc["repeticion"];
        // De fábrica usa la calidad de la grabación; también puede tener la suya.
        let como_grabar = ["", "grabar"].contains(&s(r, "calidad"));
        let modo = if como_grabar { calidad(g) } else { calidad(r) };
        // Se guarda en la RAM: el tope evita que crezca más de lo previsto. Si se llena antes, el clip sale más corto.
        let mb = n(r, "mb", 512.0).clamp(32.0, 16_384.0);
        let l = s(&doc["lienzos"][0], "id");
        // Si ya se graba, comparte ese video y la tarjeta no trabaja de más. Si no hay grabación, el QP llenaría la RAM: va más ligera.
        let grabando = self.salidas.lock().unwrap().iter().find(|(k, _)| k.starts_with(&format!("grabar:{l}:"))).map(|(_, v)| v.1["video"].clone()).filter(|_| como_grabar);
        let video = grabando.unwrap_or_else(|| self.orden_video(doc, l, if let (true, Calidad::Qp(_)) = (como_grabar, modo) { Calidad::ligera(puntos(doc, |c| c["id"] == l)) } else { modo }, None));
        let (formato, despues) = formatos_clip(r);
        // El sonido tiene que servir en todos los envoltorios pedidos.
        let sonido = despues.iter().map(String::as_str).find(|f| ["mov", "ts", "flv"].contains(f)).unwrap_or(&formato);
        self.iniciar(json!({
            "salida": format!("repeticion:{l}"), "lienzo": l, "clase": "repeticion", "carpeta": self.carpeta(doc)?, "segundos": seg, "mb": mb, "formato": formato,
            "video": video, "sonido": codificar::sonido(&doc["salida"], g, sonido, 1),
        }))
    }
    /// Con retraso, detener deja salir lo que falta. `ya` lo descarta y corta en el momento.
    fn detener(&self, prefijo: &str, ya: bool) -> Result<(), String> {
        let ids: Vec<_> = self.salidas.lock().unwrap().keys().filter(|k| toca(k, prefijo)).cloned().collect();
        for id in ids {
            self.motor()?.ask(json!({ "orden": "detener", "salida": id, "ya": ya }))?;
        }
        Ok(())
    }
    pub fn en_marcha(&self, prefijo: &str) -> bool {
        self.salidas.lock().unwrap().keys().any(|k| toca(k, prefijo))
    }
    /// Una grabación se cerró: hace las conversiones pedidas, una por una y con prioridad baja.
    fn terminar(self: &Arc<Self>, archivo: String, _fallo: bool) {
        let Some(formatos) = self.convertir.lock().unwrap().remove(&archivo) else { return };
        let Some(ff) = self.ffmpeg.get().cloned() else { return };
        let me = self.clone();
        std::thread::spawn(move || {
            let mut bien = true;
            for f in formatos.iter().filter(|f| *f != "borrar") {
                me.aviso(json!({ "ev": "convertir", "archivo": archivo, "formato": f, "estado": "activa" }));
                let r = codificar::convertir(&ff, Path::new(&archivo), f);
                bien &= r.is_ok();
                me.aviso(json!({ "ev": "convertir", "archivo": archivo, "formato": f, "estado": "lista", "error": r.err().unwrap_or_default() }));
            }
            if bien && formatos.iter().any(|f| f == "borrar") {
                let _ = std::fs::remove_file(&archivo);
            }
        });
    }
    /// Convierte una grabación que ya estaba en el disco.
    pub fn convertir(self: &Arc<Self>, archivo: String, formato: String) {
        self.convertir.lock().unwrap().insert(archivo.clone(), vec![formato]);
        self.terminar(archivo, false);
    }
    pub fn foto(&self, lienzo: &str) -> Result<String, String> {
        let doc = self.doc();
        let dir = self.carpeta(&doc)?;
        let c = list(&doc, "lienzos").find(|c| c["id"] == lienzo).unwrap_or(&doc["lienzos"][0]);
        let (w, h) = (n(c, "w", 0.0) as u32, n(c, "h", 0.0) as u32);
        let raw = std::env::temp_dir().join(format!("nora-{}.bgra", std::process::id()));
        self.motor()?.ask(json!({ "orden": "foto", "lienzo": c["id"], "archivo": raw.to_string_lossy().replace('\\', "/") }))?;
        let bytes = std::fs::read(&raw).map_err(|e| e.to_string());
        let _ = std::fs::remove_file(&raw);
        let file = format!("{dir}/Nora {}.png", chrono::Local::now().format("%Y-%m-%d %H-%M-%S%.3f"));
        codificar::png(&file, w, h, bytes?)?;
        Ok(file)
    }

    /// Todo lo que se puede hacer desde un botón, un atajo o el control remoto.
    pub fn accion(self: &Arc<Self>, nombre: &str, d: &Value) -> Result<Value, String> {
        let doc = self.doc();
        let quiere = |ahora: bool| d["on"].as_bool().unwrap_or(!ahora);
        match nombre {
            "escena" => {
                self.editar(|x| cambiar_escena(x, d))?;
                let nueva = self.doc()["lienzos"][0]["escena"].clone();
                if nueva != doc["lienzos"][0]["escena"] {
                    macros::avisar(self, "escena", nueva.as_str().unwrap_or(""));
                }
            }
            "macro" => {
                let id = list(&doc, "macros").find(|m| m["id"] == d["id"] || (d["nombre"].is_string() && m["nombre"] == d["nombre"])).map(|m| s(m, "id")).ok_or("Esa macro no existe.")?;
                macros::correr(self, id)?
            }
            "reloj" => return self.relojes(d),
            "mudo" => {
                let id = d["fuente"].as_str().map(String::from).or_else(|| microfono(&doc)).ok_or("No hay ningún micrófono en tus fuentes.")?;
                self.editar(|x| {
                    let f = find(x, "fuentes", &id).ok_or("Esa fuente no existe.")?;
                    let on = d["on"].as_bool().unwrap_or(!yes(&f["audio"], "mudo"));
                    entra(f, "audio")["mudo"] = on.into();
                    Ok(())
                })?
            }
            "volumen" => self.editar(|x| {
                let f = find(x, "fuentes", s(d, "fuente")).ok_or("Esa fuente no existe.")?;
                entra(f, "audio")["volumen"] = n(d, "valor", 1.0).clamp(0.0, 20.0).into();
                Ok(())
            })?,
            "ver" => self.editar(|x| {
                let e = find(x, "escenas", s(d, "escena")).and_then(|e| find(e, "elementos", s(d, "elemento"))).ok_or("Ese elemento no existe.")?;
                e["on"] = d["on"].as_bool().unwrap_or(e["on"] == false).into();
                Ok(())
            })?,
            "transmitir" => {
                let juntos = [("grabar", "grabar:"), ("repeticion", "repeticion:")];
                if !quiere(self.en_marcha("directo:")) {
                    self.detener("directo:", yes(d, "ya"))?;
                    for (k, p) in juntos {
                        if yes(&doc[k], "al_transmitir") && !yes(&doc[k], "mantener") {
                            self.detener(p, false)?;
                        }
                    }
                } else {
                    let on: Vec<_> = list(&doc, "destinos").filter(|x| yes(x, "on")).collect();
                    if on.is_empty() {
                        return Err("Activa al menos un destino para transmitir.".into());
                    }
                    // Un destino que falla no frena a los demás.
                    let mut mal: Vec<_> = on.iter().filter(|x| !self.en_marcha(&format!("directo:{}", s(x, "id")))).filter_map(|x| self.iniciar_destino(&doc, x).err()).collect();
                    for (k, p) in juntos {
                        if mal.len() < on.len() && yes(&doc[k], "al_transmitir") && !self.en_marcha(p) {
                            if let Err(e) = self.accion(k, &json!({ "on": true })) {
                                mal.push(e);
                            }
                        }
                    }
                    if !mal.is_empty() {
                        return Err(mal.join("\n"));
                    }
                }
            }
            "destino" => {
                let x = list(&doc, "destinos").find(|x| x["id"] == d["id"]).ok_or("Ese destino no existe.")?;
                let id = format!("directo:{}", s(d, "id"));
                if !quiere(self.en_marcha(&id)) {
                    self.detener(&id, yes(d, "ya"))?;
                } else {
                    self.iniciar_destino(&doc, x)?;
                }
            }
            "grabar" => {
                if quiere(self.en_marcha("grabar:")) { self.grabar(&doc)? } else { self.detener("grabar:", false)? }
            }
            "pausar" | "cortar" => {
                let ids: Vec<_> = self.salidas.lock().unwrap().iter().filter(|(k, _)| k.starts_with("grabar:")).map(|(k, v)| (k.clone(), s(&v.0, "estado") == "pausada")).collect();
                if ids.is_empty() {
                    return Err("No hay ninguna grabación en marcha.".into());
                }
                for (id, pausada) in ids {
                    self.motor()?.ask(json!({ "orden": nombre, "salida": id, "si": quiere(pausada) }))?;
                }
            }
            "repeticion" => {
                if quiere(self.en_marcha("repeticion:")) { self.repeticion(&doc)? } else { self.detener("repeticion:", false)? }
            }
            "guardar_repeticion" => {
                self.motor()?.ask(json!({ "orden": "repeticion" }))?;
            }
            "todo" => {
                let marcha = self.activa();
                if marcha {
                    self.detener("", false)?;
                } else {
                    self.accion("transmitir", &json!({ "on": true }))?;
                }
            }
            "detener" => self.detener("", false)?,
            // Detiene todo dentro de unos minutos. Con cero se cancela.
            "temporizador" => {
                let v = self.reloj.fetch_add(1, Relaxed) + 1;
                let min = n(d, "minutos", 0.0).clamp(0.0, 1440.0);
                if min > 0.0 {
                    let me = self.clone();
                    std::thread::spawn(move || {
                        std::thread::sleep(Duration::from_secs_f64(min * 60.0));
                        if me.reloj.load(Relaxed) == v {
                            if let Err(e) = me.detener("", false) {
                                me.error(e);
                            }
                            me.aviso(json!({ "ev": "temporizador" }));
                        }
                    });
                }
            }
            "foto" => return self.foto(s(d, "lienzo")).map(Value::from),
            _ => return Err(format!("No conozco la acción «{nombre}».")),
        }
        Ok(Value::Null)
    }
    /// Con la ventana escondida no hay medidores, y sin nada en marcha el motor casi se duerme.
    pub fn mirar(&self, si: bool) {
        self.mirando.store(si, Relaxed);
        if let Ok(m) = self.motor() {
            let _ = m.ask(json!({ "orden": "medidores", "si": si }));
            let _ = m.ask(json!({ "orden": "reposo", "si": !si }));
        }
    }
    pub fn cerrar(&self) {
        let d = self.doc();
        if d.is_object() {
            let _ = store::guardar(&d);
        }
        if let Some(m) = self.motor.get() {
            m.close();
        }
    }
}

fn entra<'a>(v: &'a mut Value, k: &str) -> &'a mut Value {
    if !v[k].is_object() {
        v[k] = Value::Object(Map::new());
    }
    &mut v[k]
}
fn limpio(t: &str) -> String {
    t.chars().map(|c| if c.is_alphanumeric() || " -_".contains(c) { c } else { '-' }).collect()
}
fn microfono(doc: &Value) -> Option<String> {
    list(doc, "fuentes").find(|f| ["wasapi_input_capture", "pulse_input_capture", "alsa_input_capture"].contains(&s(f, "tipo"))).map(|f| s(f, "id").to_string())
}
/// Cambia de escena. Las escenas del mismo grupo cambian juntas en todos los lienzos.
fn cambiar_escena(doc: &mut Value, d: &Value) -> Result<(), String> {
    let todas = doc["escenas"].as_array().cloned().unwrap_or_default();
    let lienzo = d["lienzo"].as_str().map(String::from).unwrap_or_else(|| s(&doc["lienzos"][0], "id").to_string());
    let de: Vec<_> = todas.iter().filter(|e| e["lienzo"] == lienzo).collect();
    let actual = list(doc, "lienzos").find(|c| c["id"] == lienzo).map(|c| s(c, "escena").to_string()).unwrap_or_default();
    let elegida = if let Some(p) = d["paso"].as_i64() {
        let i = de.iter().position(|e| e["id"] == actual).unwrap_or(0) as i64;
        de.get((i + p).rem_euclid(de.len().max(1) as i64) as usize).copied()
    } else {
        todas.iter().find(|e| e["id"] == d["escena"] || (d["nombre"].is_string() && e["nombre"] == d["nombre"] && e["lienzo"] == lienzo))
    }
    .ok_or("Esa escena no existe.")?;
    let grupo = s(elegida, "grupo");
    for c in doc["lienzos"].as_array_mut().into_iter().flatten() {
        if c["id"] == elegida["lienzo"] {
            c["escena"] = elegida["id"].clone();
        } else if let Some(e) = todas.iter().find(|e| !grupo.is_empty() && s(e, "grupo") == grupo && e["lienzo"] == c["id"]) {
            c["escena"] = e["id"].clone();
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    fn doc() -> Value {
        json!({
            "lienzos": [{ "id": "h", "escena": "a" }, { "id": "v", "escena": "va" }],
            "escenas": [
                { "id": "a", "nombre": "Juego", "lienzo": "h", "grupo": "juego" }, { "id": "b", "nombre": "Pausa", "lienzo": "h", "grupo": "pausa" }, { "id": "c", "nombre": "Sola", "lienzo": "h" },
                { "id": "va", "nombre": "Juego", "lienzo": "v", "grupo": "juego" }, { "id": "vb", "nombre": "Pausa", "lienzo": "v", "grupo": "pausa" }
            ],
            "fuentes": [{ "id": "pc", "tipo": "wasapi_output_capture" }, { "id": "mic", "tipo": "wasapi_input_capture" }]
        })
    }
    #[test]
    fn formatos_de_un_clip() {
        let f = |l: Value| { let (a, b) = formatos_clip(&json!({ "formatos": l })); (a, b.join(",")) };
        assert_eq!(f(Value::Null), ("mp4".into(), "".into()));
        assert_eq!(f(json!(["mkv"])), ("mkv".into(), "".into()));
        assert_eq!(f(json!(["flv", "gif", "mkv"])), ("mkv".into(), "flv,gif".into()));
        assert_eq!(f(json!(["gif"])), ("mkv".into(), "gif,borrar".into()));
    }
    #[test]
    fn cada_destino_sale_con_un_codec_que_acepta() {
        let d = |sitio: &str, url: &str| json!({ "sitio": sitio, "url": url });
        for x in ["Kick", "Twitch", "TikTok", "Facebook"] {
            assert_eq!(codec_para(&d(x, ""), "hevc"), "h264");
        }
        assert_eq!(codec_para(&d("YouTube", "rtmps://a.rtmps.youtube.com/live2"), "hevc"), "hevc");
        assert_eq!(codec_para(&d("Otro", "rtmps://fa7.global-contribute.live-video.net:443/app"), "av1"), "h264");
        assert_eq!(codec_para(&d("Otro", "rtmp://mi.servidor/live"), "av1"), "av1");
    }
    #[test]
    fn completa_el_servidor_de_kick() {
        let bien = "rtmps://fa7.global-contribute.live-video.net:443/app";
        for x in ["rtmps://fa7.global-contribute.live-video.net", " rtmps://fa7.global-contribute.live-video.net/ ", "rtmps://fa7.global-contribute.live-video.net:443/", bien] {
            assert_eq!(servidor(x), bien);
        }
        assert_eq!(servidor("rtmp://127.0.0.1:3500/live"), "rtmp://127.0.0.1:3500/live");
        assert_eq!(servidor("rtmps://a.rtmps.youtube.com/live2"), "rtmps://a.rtmps.youtube.com/live2");
    }
    #[test]
    fn escenas_vinculadas_cambian_juntas() {
        let mut d = doc();
        cambiar_escena(&mut d, &json!({ "escena": "b" })).unwrap();
        assert_eq!((s(&d["lienzos"][0], "escena"), s(&d["lienzos"][1], "escena")), ("b", "vb"));
        cambiar_escena(&mut d, &json!({ "nombre": "Sola" })).unwrap();
        assert_eq!((s(&d["lienzos"][0], "escena"), s(&d["lienzos"][1], "escena")), ("c", "vb"));
        cambiar_escena(&mut d, &json!({ "paso": 1 })).unwrap();
        assert_eq!(s(&d["lienzos"][0], "escena"), "a");
        cambiar_escena(&mut d, &json!({ "paso": -1 })).unwrap();
        assert_eq!(s(&d["lienzos"][0], "escena"), "c");
        assert!(cambiar_escena(&mut d, &json!({ "escena": "x" })).is_err());
        assert_eq!(microfono(&d).as_deref(), Some("mic"));
    }
}
