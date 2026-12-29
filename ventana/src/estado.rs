//! Estado de la ventana. El documento (escenas, fuentes, destinos…) vive aquí y se copia al motor a través de la app.
use crate::documento::*;
use crate::idioma::{de_fuera, nombres, poner as poner_idioma, t, tf};
use serde_json::{json, Map, Value};
use std::cell::RefCell;
use std::collections::{BTreeMap, HashMap, VecDeque};
use std::io::Write;
use std::rc::Rc;
use std::time::{Duration, Instant};

pub type F = Rc<dyn Fn(&mut App)>;
pub type R = Result<Value, String>;
type Vuelta = Box<dyn FnOnce(&mut App, R)>;

#[derive(Clone, PartialEq, Default)]
pub struct Panel {
    /// propiedades, filtros, audio, posicion o destino.
    pub clase: String,
    /// La fuente o el destino que se edita.
    pub id: String,
}
pub struct Aviso {
    pub id: String,
    pub texto: String,
    pub mal: bool,
    pub accion: Option<(String, F)>,
}
/// Una pregunta corta: un nombre, una opción o un sí o no. `f` devuelve qué está mal, si algo lo está.
#[derive(Clone)]
pub struct Pregunta {
    pub titulo: String,
    pub valor: Option<String>,
    pub opciones: Vec<String>,
    pub si: String,
    pub error: String,
    pub f: Rc<dyn Fn(&mut App, &str) -> Option<String>>,
}
#[derive(Default)]
pub struct App {
    pub doc: Value,
    pub sistema: String,
    pub version: String,
    pub carpeta: String,
    pub tipos: Value,
    /// Como los mandó el motor, sin traducir.
    crudos: Value,
    pub listo: bool,
    pub caido: String,
    pub salidas: BTreeMap<String, Value>,
    pub fallos: HashMap<String, String>,
    pub cortes: HashMap<String, u32>,
    pub datos: Value,
    pub equipo: Value,
    pub tamanos: HashMap<String, (f64, f64)>,
    pub claves: Vec<String>,
    pub convirtiendo: Vec<String>,
    pub avisos: Vec<Aviso>,
    pub mensajes: VecDeque<Value>,
    pub sucesos: VecDeque<Value>,
    pub social: Value,
    pub guardados: Value,
    pub por_guardar: bool,
    pub pregunta: Option<Pregunta>,
    pub nueva: Option<Value>,
    pub bajando: Option<f64>,
    pub temporizador: f64,
    pub completa: bool,
    pub lienzo: String,
    pub previa: HashMap<String, String>,
    pub elegidos: Vec<String>,
    pub panel: Option<Panel>,
    pub creando: String,
    pub pagina: String,
    pub eligiendo: bool,
    pub nombrando: String,
    pub solo: String,
    pub seguro: String,
    pub atajo: String,
    pub vista: crate::vista::Vista,
    pub formas: crate::formas::Formas,
    pub ajustes: crate::ajustes::Estado,
    pub portapapeles: Vec<Value>,
    pub filtros: Vec<Value>,
    pub atras: Vec<Value>,
    pub adelante: Vec<Value>,
    junto: String,
    junto_at: Option<Instant>,
    desde: HashMap<String, Instant>,
    archivos: Vec<String>,
    vueltas: HashMap<u64, Vuelta>,
    n: u64,
    sucio: bool,
    enviando: bool,
    cola: Vec<Value>,
    puesto: Value,
    preparado: bool,
}

thread_local!(static APP: RefCell<App> = RefCell::new(App::default()));
/// Corre algo con el estado y vuelve a pintar. Si ya hay alguien usándolo, queda para la próxima vuelta.
pub fn con(f: impl FnOnce(&mut App) + 'static) {
    solo(move |a| {
        f(a);
        crate::paneles::pintar(a);
    });
}
/// Igual que `con`, sin volver a pintar. Para lo que llega muchas veces por segundo.
pub fn solo(f: impl FnOnce(&mut App) + 'static) {
    APP.with(|a| match a.try_borrow_mut() {
        Ok(mut a) => f(&mut a),
        Err(_) => slint::Timer::single_shot(Duration::ZERO, move || solo(f)),
    })
}
pub fn luego(ms: u64, f: impl FnOnce(&mut App) + 'static) {
    slint::Timer::single_shot(Duration::from_millis(ms), move || con(f));
}
fn escribir(v: &Value) {
    let mut o = std::io::stdout().lock();
    let _ = writeln!(o, "{v}").and_then(|_| o.flush());
}

impl App {
    pub fn windows(&self) -> bool {
        self.sistema == "windows"
    }
    // ---- Hablar con la app
    fn orden(&mut self, que: &str, datos: Value, f: Vuelta, espera: bool) {
        self.n += 1;
        self.vueltas.insert(self.n, f);
        let v = json!({ "id": self.n, "que": que, "datos": datos });
        // Lo que se pide justo después de un cambio espera a que el cambio llegue: si no, la escena recién creada todavía no existe.
        if espera && (self.sucio || self.enviando) {
            self.cola.push(v);
        } else {
            escribir(&v);
        }
    }
    pub fn pedir(&mut self, que: &str, datos: Value, f: impl FnOnce(&mut App, R) + 'static) {
        self.orden(que, datos, Box::new(f), true);
    }
    /// Lo que no depende del motor, como abrir un archivo o guardar los perfiles: no espera a que el motor termine con un cambio.
    pub fn pedir_ya(&mut self, que: &str, datos: Value, f: impl FnOnce(&mut App, R) + 'static) {
        self.orden(que, datos, Box::new(f), false);
    }
    /// Pide algo y solo avisa si falla.
    pub fn mandar(&mut self, que: &str, datos: Value) {
        self.pedir(que, datos, |a, r| {
            if let Err(e) = r {
                a.avisar(e, true);
            }
        });
    }
    pub fn accion(&mut self, nombre: &str, datos: Value) {
        self.mandar("accion", json!({ "nombre": nombre, "datos": datos }));
    }
    pub fn motor(&mut self, orden: &str, mut datos: Value, f: impl FnOnce(&mut App, R) + 'static) {
        datos["orden"] = orden.into();
        self.pedir("motor", datos, f);
    }
    /// Órdenes para la ventana de widgets, que lee los chats y lleva encuestas y sorteos.
    pub fn centro(&mut self, que: &str, mut datos: Value) {
        datos["que"] = que.into();
        self.emitir("centro", datos);
    }
    pub fn emitir(&mut self, ev: &str, datos: Value) {
        escribir(&json!({ "emitir": ev, "datos": datos }));
    }
    pub fn respuesta(&mut self, id: u64, r: R) {
        if let Some(f) = self.vueltas.remove(&id) {
            f(self, r);
        }
    }

    // ---- Avisos
    pub fn avisar(&mut self, texto: impl AsRef<str>, mal: bool) {
        self.avisar_con(texto, mal, None);
    }
    pub fn avisar_con(&mut self, texto: impl AsRef<str>, mal: bool, accion: Option<(String, F)>) {
        let texto = de_fuera(texto.as_ref());
        if self.avisos.iter().any(|x| x.texto == texto) {
            return;
        }
        let id = uid();
        self.avisos.push(Aviso { id: id.clone(), texto, mal, accion });
        // La vista previa tapa lo que suba más: se quedan los tres últimos.
        if self.avisos.len() > 3 {
            self.avisos.remove(0);
        }
        luego(if mal { 12000 } else { 6000 }, move |a| a.avisos.retain(|x| x.id != id));
    }

    // ---- Historial: cada paso guarda lo que se puede deshacer, que pesa unos pocos KB.
    fn foto(&self) -> Value {
        // La interfaz y los destinos no se deshacen: serían sorpresas en medio de un directo.
        json!({ "lienzos": self.doc["lienzos"], "fuentes": self.doc["fuentes"], "escenas": self.doc["escenas"], "transicion": self.doc["transicion"] })
    }
    /// Deshace, o rehace con `otra`.
    pub fn volver(&mut self, otra: bool) {
        let Some(v) = (if otra { self.adelante.pop() } else { self.atras.pop() }) else { return };
        let f = self.foto();
        if otra { self.atras.push(f) } else { self.adelante.push(f) }
        encima(&mut self.doc, v);
        self.junto.clear();
        let hay: Vec<String> = self.escena_vista().l("elementos").iter().map(|e| e.s("id").into()).collect();
        self.elegidos.retain(|x| hay.contains(x));
        self.enviar();
    }
    pub fn olvidar(&mut self) {
        self.atras.clear();
        self.adelante.clear();
    }
    /// Cambia el documento. Los cambios seguidos con la misma `clave` son un solo paso al deshacer.
    pub fn cambio_en<T>(&mut self, clave: &str, f: impl FnOnce(&mut Value) -> T) -> T {
        if clave.is_empty() || clave != self.junto || self.junto_at.is_none_or(|x| x.elapsed() > Duration::from_millis(1500)) {
            self.atras.push(self.foto());
            if self.atras.len() > 100 {
                self.atras.remove(0);
            }
            self.adelante.clear();
        }
        self.junto = clave.into();
        self.junto_at = Some(Instant::now());
        self.ajuste(f)
    }
    pub fn cambio<T>(&mut self, f: impl FnOnce(&mut Value) -> T) -> T {
        self.cambio_en("", f)
    }
    /// Cambia algo que no se deshace: ajustes, destinos, paneles.
    pub fn ajuste<T>(&mut self, f: impl FnOnce(&mut Value) -> T) -> T {
        let r = f(&mut self.doc);
        self.enviar();
        r
    }
    pub fn enviar(&mut self) {
        if !self.sucio {
            self.sucio = true;
            slint::Timer::single_shot(Duration::from_millis(16), || solo(App::mandar_doc));
        }
    }
    fn mandar_doc(&mut self) {
        // Uno a la vez: si el motor va atrasado, solo le llega el último estado.
        if self.enviando || !self.sucio {
            return;
        }
        (self.sucio, self.enviando) = (false, true);
        let doc = self.doc.clone();
        self.orden("cambiar", doc, Box::new(|a, r| {
            a.enviando = false;
            if let Err(e) = r {
                a.avisar(e, true);
            }
            if a.sucio {
                return a.mandar_doc();
            }
            std::mem::take(&mut a.cola).iter().for_each(escribir);
        }), false);
        self.al_cambiar();
    }
    /// Lo que depende de los ajustes y vive fuera del documento.
    fn al_cambiar(&mut self) {
        if poner_idioma(self.doc["interfaz"].s("idioma")) {
            // Los nombres que mandó el motor se vuelven a traducir.
            let x = std::mem::take(&mut self.crudos);
            self.recibir_tipos(&x);
            self.formas.olvidar_formularios();
        }
        let ui = &self.doc["interfaz"];
        let v = json!({ "esconder": ui["esconder"], "encima": ui["encima"], "atajos": self.doc["atajos"], "completa": self.completa });
        if v == self.puesto {
            return;
        }
        if v["esconder"] != self.puesto["esconder"] {
            self.mandar("esconder", json!({ "on": v["esconder"] }));
            crate::ventana::esconder(v.si("esconder"));
        }
        if v["encima"] != self.puesto["encima"] || v["completa"] != self.puesto["completa"] {
            crate::ventana::modo(self.completa, v.si("encima"));
        }
        if v["atajos"] != self.puesto["atajos"] {
            let l: Vec<_> = v["atajos"].as_object().into_iter().flatten().filter(|(_, k)| k.as_str().is_some_and(|k| !k.is_empty())).map(|(a, k)| {
                let (n, x) = a.split_once(':').unwrap_or((a, ""));
                let clave = match n { "escena" => "escena", "macro" => "id", _ => "fuente" };
                json!([k, n, if x.is_empty() { json!({}) } else { json!({ clave: x }) }])
            }).collect();
            self.pedir("atajos", json!({ "lista": l }), |a, r| {
                let m: Vec<_> = r.unwrap_or_default().as_array().into_iter().flatten().filter_map(|x| x.as_str().map(String::from)).collect();
                if !m.is_empty() {
                    a.avisar(tf("Otro programa ya usa estos atajos: {0}", &[&m.join(", ")]), true);
                }
            });
        }
        self.puesto = v;
    }
    pub fn ver_completa(&mut self) {
        self.completa = !self.completa;
        self.al_cambiar();
    }

    // ---- Atajos de lectura
    pub fn lienzo_actual(&self) -> &Value {
        por_id(self.doc.l("lienzos"), &self.lienzo).unwrap_or(&self.doc["lienzos"][0])
    }
    pub fn escenas_de(&self, l: &str) -> Vec<&Value> {
        self.doc.l("escenas").iter().filter(|e| e["lienzo"] == l).collect()
    }
    /// La escena que se edita: en modo estudio es la previa; si no, la que está en vivo.
    pub fn escena_de(&self, l: &Value) -> &Value {
        let id = self.previa.get(l.s("id")).map(String::as_str).filter(|_| self.ui("estudio")).unwrap_or(l.s("escena"));
        por_id(self.doc.l("escenas"), id).or(self.escenas_de(l.s("id")).first().copied()).unwrap_or(&Value::Null)
    }
    pub fn escena_vista(&self) -> &Value {
        self.escena_de(self.lienzo_actual())
    }
    pub fn fuente(&self, id: &str) -> Option<&Value> {
        por_id(self.doc.l("fuentes"), id)
    }
    pub fn nombre_de(&self, id: &str) -> String {
        self.fuente(id).or(por_id(self.doc.l("escenas"), id)).map_or("?", |f| f.s("nombre")).into()
    }
    pub fn info(&self, tipo: &str) -> &Value {
        self.tipos.l("fuentes").iter().find(|x| x["tipo"] == tipo).unwrap_or(&Value::Null)
    }
    pub fn en_marcha(&self, prefijo: &str) -> bool {
        self.salidas.keys().any(|k| k.starts_with(prefijo))
    }
    pub fn ui(&self, k: &str) -> bool {
        self.doc["interfaz"].si(k)
    }
    pub fn elegido(&self) -> Option<&Value> {
        self.elegidos.first().and_then(|id| por_id(self.escena_vista().l("elementos"), id))
    }
    pub fn dato(&self, salida: &str) -> &Value {
        self.datos.l("salidas").iter().find(|s| s["salida"] == salida).unwrap_or(&Value::Null)
    }
    pub fn abrir_panel(&mut self, clase: &str, id: &str) {
        self.panel = Some(Panel { clase: clase.into(), id: id.into() });
        // Abrir propiedades muestra su panel aunque estuviera escondido.
        if self.oculto("propiedades") {
            self.ver_panel("propiedades", true);
        }
    }
    pub fn oculto(&self, id: &str) -> bool {
        let p = &self.doc["interfaz"]["paneles"];
        !["izquierda", "abajo", "derecha"].iter().any(|k| p.l(k).iter().any(|x| x == id))
    }
    pub fn ver_panel(&mut self, id: &str, si: bool) {
        let lado = if !si { "ocultos" } else if matches!(id, "propiedades" | "chat" | "estadisticas") { "derecha" } else { "abajo" };
        self.mover_panel(id, lado, "");
    }
    /// Pone un panel en un lado, delante de otro o al final.
    pub fn mover_panel(&mut self, id: &str, lado: &str, antes: &str) {
        if id == antes {
            return;
        }
        self.ajuste(|d| {
            let p = &mut d["interfaz"]["paneles"];
            p.as_object_mut().into_iter().flatten().for_each(|(_, l)| l.as_array_mut().into_iter().for_each(|l| l.retain(|x| x != id)));
            let l = lista(p, lado);
            let i = l.iter().position(|x| x == antes).unwrap_or(l.len());
            l.insert(i, id.into());
        });
    }

    // ---- Escenas
    pub fn ir_a(&mut self, id: &str) {
        self.elegidos.clear();
        if !self.ui("estudio") {
            return self.accion("escena", json!({ "escena": id }));
        }
        let Some(e) = por_id(self.doc.l("escenas"), id) else { return };
        // Las vinculadas cambian juntas también en la previa.
        let g = e.s("grupo");
        let l: Vec<_> = self.doc.l("escenas").iter().filter(|x| x["id"] == id || !g.is_empty() && x["grupo"] == g).map(|x| (x.s("lienzo").to_string(), x.s("id").to_string())).collect();
        self.previa.extend(l);
        self.previa.insert(e_lienzo(self, id), id.into());
    }
    pub fn pasar_al_aire(&mut self) {
        let (l, antes) = (self.lienzo_actual().s("id").to_string(), self.lienzo_actual().s("escena").to_string());
        let Some(id) = self.previa.get(&l).cloned().filter(|x| *x != antes) else { return };
        self.accion("escena", json!({ "escena": id }));
        if self.ui("intercambiar") {
            self.previa.insert(l, antes);
        }
    }

    // ---- Lo que llega
    pub fn abrir(&mut self, d: Value) {
        self.sistema = d.s("sistema").into();
        self.version = d.s("version").into();
        self.carpeta = d.s("carpeta").into();
        self.claves = d.l("claves").iter().filter_map(|x| x.as_str().map(String::from)).collect();
        self.guardados = json!({ "perfil": {}, "coleccion": {} });
        encima(&mut self.guardados, d["guardados"].clone());
        self.recibir_tipos(&d["resumen"]["tipos"]);
        for x in d["resumen"].l("salidas") {
            self.salidas.insert(x.s("salida").into(), x.clone());
        }
        let primera = !d["estudio"].is_object();
        let mut doc = if primera {
            let mut x = nuevo(self.windows());
            let i = d["idioma"].as_str().unwrap_or("es");
            poner_idioma(i);
            x["interfaz"] = json!({ "idioma": i });
            for k in ["fuentes", "escenas", "lienzos"] {
                lista(&mut x, k).iter_mut().for_each(|e| e["nombre"] = t(e.s("nombre")).into());
            }
            x
        } else {
            d["estudio"].clone()
        };
        let (antiguas, verdes) = (sin_alertas(&mut doc), sin_verde(&mut doc));
        completar(&mut doc, &self.carpeta);
        // La primera vez en esta ventana, el consumo queda a la vista bajo el chat.
        let estrena = doc["interfaz"]["pulida"] != true;
        doc["interfaz"]["pulida"] = true.into();
        self.lienzo = por_id(doc.l("lienzos"), doc["interfaz"].s("lienzo")).filter(|l| l.on()).unwrap_or(&doc["lienzos"][0]).s("id").into();
        self.doc = doc;
        if estrena && self.oculto("estadisticas") {
            self.ver_panel("estadisticas", true);
        }
        self.listo = d["resumen"].si("listo");
        if primera || antiguas || verdes {
            self.enviar();
        }
        if antiguas {
            self.avisar("Se quitaron las alertas y metas de la app. Ahora se ponen con el enlace de tu servicio: en Fuentes, +, Enlace del navegador.", false);
        }
        self.al_cambiar();
        self.centro("estado", json!({}));
        crate::menus::buscar_sola(self);
        crate::ajustes::ofrecer_voces(self);
        if self.ui("ver_estadisticas") && self.oculto("estadisticas") {
            self.ver_panel("estadisticas", true);
        }
        if self.listo {
            self.empezar();
        }
    }
    fn empezar(&mut self) {
        if !std::mem::replace(&mut self.preparado, true) {
            self.preparar();
        }
    }
    fn recibir_tipos(&mut self, x: &Value) {
        if x["fuentes"].is_array() {
            self.crudos = x.clone();
            self.tipos = x.clone();
            nombres(&mut self.tipos);
            // Las fuentes web las arma la app; la del motor es solo la pieza que las dibuja.
            let l = lista(&mut self.tipos, "fuentes");
            l.retain(|f| f["tipo"] != "nora_web");
            l.push(json!({ "tipo": "web", "nombre": "Web", "imagen": true }));
        }
    }
    pub fn evento(&mut self, ev: &str, v: Value) {
        match ev {
            "doc" => self.doc = v,
            // Solo la marcha de los relojes: así una donación no borra lo que se está editando.
            "reloj" => {
                for f in lista(&mut self.doc, "fuentes") {
                    if let (Some(m), Some(a)) = (v[f["id"].as_str().unwrap_or("")].as_object(), f["ajustes"].as_object_mut()) {
                        MARCHA.iter().for_each(|k| drop(a.remove(*k)));
                        a.extend(m.clone());
                    }
                }
            }
            "motor" => self.del_motor(v),
            "mensaje" => {
                self.mensajes.push_back(v);
                while self.mensajes.len() > 200 {
                    self.mensajes.pop_front();
                }
            }
            "mensajes" => self.mensajes = v.as_array().cloned().unwrap_or_default().into(),
            "quitado" => self.mensajes.retain(|m| m["id"] != v),
            "suceso" => {
                self.sucesos.push_front(v);
                self.sucesos.truncate(100);
            }
            "estado-chat" => self.social = v,
            "actualizando" => self.bajando = Some(v.as_f64().unwrap_or(0.0)),
            "voces" => self.ajustes.pedir_voces(),
            "bajando-voz" => self.ajustes.bajando = Some((v.s("id").into(), v.n("parte"))),
            "color" => {}
            _ => {}
        }
    }
    fn del_motor(&mut self, v: Value) {
        match v.s("ev") {
            "listo" => {
                self.recibir_tipos(&v["tipos"]);
                self.listo = true;
                self.caido.clear();
                self.formas.olvidar_formularios();
                self.enviar();
                self.empezar();
            }
            "caido" => {
                self.listo = false;
                self.tamanos.clear();
                self.vista.olvidar();
                self.caido = t(if v.si("final") { "El motor de video no pudo abrir. Revisa el registro en Ajustes." } else { "El motor de video se cerró. Lo estoy abriendo otra vez." });
            }
            "fallo" => self.caido = t(v.s("texto")),
            "tamanos" => {
                for (k, s) in v["de"].as_object().into_iter().flatten() {
                    if s.n("w") > 0.0 {
                        self.tamanos.insert(k.clone(), (s.n("w"), s.n("h")));
                    } else {
                        self.tamanos.remove(k);
                    }
                }
                self.acomodar();
            }
            "datos" => self.datos = v,
            "salida" => self.de_salida(v),
            "repeticion" => self.guardado(v.s("archivo")),
            "temporizador" => {
                self.temporizador = 0.0;
                self.avisar("Se cumplió el tiempo: todo quedó detenido.", false);
            }
            "convertir" => {
                self.convirtiendo.retain(|x| x != v.s("formato"));
                if v["estado"] == "activa" {
                    self.convirtiendo.push(v.s("formato").into());
                } else if !v.s("error").is_empty() {
                    self.avisar(v.s("error"), true);
                }
            }
            "aviso" | "error" => self.avisar(v.s("texto"), true),
            _ => {}
        }
    }
    fn de_salida(&mut self, mut v: Value) {
        let (id, estado, error) = (v.s("salida").to_string(), v.s("estado").to_string(), v.s("error").to_string());
        if let Some(d) = id.strip_prefix("directo:") {
            // El último error de cada destino queda a la vista hasta que se vuelva a intentar.
            if !error.is_empty() {
                self.fallos.insert(d.into(), t(&error));
            } else if estado != "detenida" {
                self.fallos.remove(d);
            }
            self.contar_cortes(d, &estado);
            if estado == "conectando" {
                let l: Vec<_> = captura_doble(&self.doc, al_aire(&self.doc)).iter().map(|f| f.s("nombre").to_string()).collect();
                if !l.is_empty() {
                    self.avisar(tf("Estás capturando la pantalla y el juego a la vez. Eso puede dar tirones en el juego. Si no la necesitas, oculta: {0}.", &[&l.join(", ")]), false);
                }
            }
        }
        if estado == "detenida" {
            self.salidas.remove(&id);
            if !error.is_empty() {
                let det = if v.s("detalle").is_empty() { String::new() } else { format!(" ({})", v.s("detalle")) };
                self.avisar(format!("{}: {}{det}", self.nombre_salida(&id), t(&error)), true);
            } else if !v.s("archivo").is_empty() {
                self.guardado(v.s("archivo"));
            }
            return;
        }
        let vieja = self.salidas.remove(&id).unwrap_or(json!({}));
        if estado == "activa" && vieja["desde"].is_null() && v["desde"].is_null() {
            v["desde"] = json!(ahora_ms());
        }
        let mut n = vieja;
        encima(&mut n, v);
        self.salidas.insert(id, n);
    }
    /// Cuenta los cortes que llegan a los pocos segundos de conectar: un servidor que rechaza el directo hace justo eso.
    fn contar_cortes(&mut self, d: &str, estado: &str) {
        if estado == "activa" {
            let (yo, d) = (Instant::now(), d.to_string());
            self.desde.insert(d.clone(), yo);
            return luego(30000, move |a| {
                if a.desde.get(&d) == Some(&yo) {
                    a.cortes.remove(&d);
                }
            });
        }
        let antes = self.desde.remove(d);
        if let (Some(x), "reconectando") = (antes, estado) {
            let n = if x.elapsed() < Duration::from_secs(15) { self.cortes.get(d).unwrap_or(&0) + 1 } else { 0 };
            self.cortes.insert(d.into(), n);
        } else if estado == "conectando" {
            self.cortes.remove(d);
        }
    }
    /// Varias grabaciones que terminan juntas dan un solo aviso.
    fn guardado(&mut self, f: &str) {
        let f = if self.windows() { f.replace('/', "\\") } else { f.to_string() };
        self.archivos.push(f);
        if self.archivos.len() > 1 {
            return;
        }
        luego(400, |a| {
            let l = std::mem::take(&mut a.archivos);
            let uno = l[0].clone();
            let carpeta = uno.rsplit_once(['/', '\\']).map_or("", |x| x.0);
            let s = if l.len() > 1 { tf("{0} archivos guardados en {1}", &[&l.len().to_string(), carpeta]) } else { tf("Guardado en {0}", &[&uno]) };
            a.avisar_con(s, false, Some((t("Abrir carpeta"), Rc::new(move |a| a.mandar("abrir_carpeta", json!({ "ruta": uno }))))));
        });
    }
    pub fn nombre_salida(&self, id: &str) -> String {
        let (clase, x) = id.split_once(':').unwrap_or((id, ""));
        match clase {
            "directo" => por_id(self.doc.l("destinos"), x).map_or(x, |d| d.s("nombre")).into(),
            "grabar" => t("Grabación"),
            _ => t("Repetición"),
        }
    }
    pub fn objeto(v: &Value) -> Map<String, Value> {
        v.as_object().cloned().unwrap_or_default()
    }
}
fn e_lienzo(a: &App, id: &str) -> String {
    por_id(a.doc.l("escenas"), id).map_or("", |e| e.s("lienzo")).into()
}
pub fn ahora_ms() -> i64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_millis() as i64)
}
