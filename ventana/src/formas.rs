//! Formularios. Una forma es una lista de líneas con celdas; la ventana las dibuja y devuelve qué se tocó.
use crate::documento::*;
use crate::estado::App;
use crate::idioma::{t, tf};
use crate::menus::{self, i as opcion, Item};
use crate::widgets;
use serde_json::{json, Value};
use std::collections::{HashMap, HashSet};
use std::rc::Rc;

/// Qué hacer con el valor nuevo de una celda.
pub type H = Rc<dyn Fn(&mut App, &str)>;
#[derive(Clone, Default)]
pub struct Celda {
    pub clase: &'static str,
    pub texto: String,
    pub valor: String,
    pub ayuda: String,
    pub num: f64,
    pub min: f64,
    pub max: f64,
    pub paso: f64,
    pub si: bool,
    pub no: bool,
    /// Ancho fijo en píxeles; 0 es lo que quede.
    pub ancho: f32,
    pub color: Option<u32>,
    pub h: Option<H>,
    /// Lista desplegable: valor y nombre.
    pub de: Vec<(String, String)>,
    /// Una lista con las letras instaladas. Son cientos: se arma al abrirla.
    pub letras: bool,
}
#[derive(Default, Clone)]
pub struct Linea {
    pub celdas: Vec<Celda>,
    pub sangria: f32,
    /// Va pegada a la de arriba, como un título con su campo.
    pub junto: bool,
}
#[derive(Default)]
pub struct Forma {
    pub lineas: Vec<Linea>,
    pub no: bool,
    pub sangria: f32,
}
pub fn c(clase: &'static str) -> Celda {
    Celda { clase, ..Default::default() }
}
impl Celda {
    pub fn t(self, x: impl Into<String>) -> Self {
        Celda { texto: x.into(), ..self }
    }
    pub fn v(self, x: impl Into<String>) -> Self {
        Celda { valor: x.into(), ..self }
    }
    pub fn ayuda(self, x: impl Into<String>) -> Self {
        Celda { ayuda: x.into(), ..self }
    }
    pub fn si(self, si: bool) -> Self {
        Celda { si, ..self }
    }
    pub fn no(self, no: bool) -> Self {
        Celda { no: no || self.no, ..self }
    }
    pub fn ancho(self, ancho: f32) -> Self {
        Celda { ancho, ..self }
    }
    pub fn h(self, h: impl Fn(&mut App, &str) + 'static) -> Self {
        Celda { h: Some(Rc::new(h)), ..self }
    }
    pub fn de(self, de: Vec<(String, String)>) -> Self {
        Celda { de, ..self }
    }
    pub fn al(self, h: impl Fn(&mut App) + 'static) -> Self {
        self.h(move |a, _| h(a))
    }
}
pub fn boton(texto: &str, f: impl Fn(&mut App) + 'static) -> Celda {
    c("boton").t(t(texto)).al(f)
}
pub fn principal(texto: &str, f: impl Fn(&mut App) + 'static) -> Celda {
    Celda { clase: "principal", ..boton(texto, f) }
}
pub fn icono(n: &str, ayuda: &str, f: impl Fn(&mut App) + 'static) -> Celda {
    c("icono").v(n).ayuda(t(ayuda)).ancho(26.0).al(f)
}
pub fn casilla(texto: impl Into<String>, si: bool, f: impl Fn(&mut App, bool) + 'static) -> Celda {
    c("casilla").t(texto).si(si).h(move |a, v| f(a, v == "1"))
}
/// Texto que se guarda al terminar de escribir.
pub fn entrada(v: impl Into<String>, f: impl Fn(&mut App, &str) + 'static) -> Celda {
    c("entrada").v(v).h(f)
}
/// Texto que se guarda mientras se escribe.
pub fn viva(v: impl Into<String>, f: impl Fn(&mut App, &str) + 'static) -> Celda {
    Celda { paso: 1.0, ..entrada(v, f) }
}
pub fn como_num(x: f64) -> String {
    let s = format!("{x:.3}");
    s.trim_end_matches('0').trim_end_matches('.').to_string()
}
pub fn de_num(s: &str) -> Option<f64> {
    s.trim().replace(',', ".").parse().ok().filter(|x: &f64| x.is_finite())
}
/// Un número. Fuera de los límites se acerca al más cercano; vacío o mal escrito vale `base`.
pub fn numero(v: f64, min: f64, max: f64, base: f64, f: impl Fn(&mut App, f64) + 'static) -> Celda {
    let s = if v == 0.0 && base == 0.0 && min == 0.0 { String::new() } else { como_num(v) };
    c("entrada").v(s).ancho(92.0).h(move |a, s| f(a, de_num(s).unwrap_or(base).clamp(min, max)))
}
/// Un número que se toma mientras se escribe: así, el botón que se pulsa justo después ya lo tiene en cuenta. Los límites se aplican al usarlo.
pub fn cifra(v: f64, f: impl Fn(&mut App, f64) + 'static) -> Celda {
    viva(if v == 0.0 { String::new() } else { como_num(v) }, move |a, s| if let Some(x) = de_num(if s.trim().is_empty() { "0" } else { s }).filter(|x| *x >= 0.0) { f(a, x) }).ancho(76.0)
}
pub fn barra(v: f64, min: f64, max: f64, paso: f64, f: impl Fn(&mut App, f64) + 'static) -> Celda {
    Celda { num: v, min, max, paso, ..c("barra") }.h(move |a, s| if let Some(x) = de_num(s) { f(a, x) })
}
pub fn desplegable(actual: &str, de: Vec<(String, String)>, f: impl Fn(&mut App, &str) + 'static) -> Celda {
    let n = de.iter().find(|(v, _)| v == actual).map_or_else(|| if actual.is_empty() { t("Elige una opción") } else { t("No disponible ahora") }, |x| x.1.clone());
    Celda { de, ..c("lista").t(n).v(actual).h(f) }
}
pub fn letras(actual: &str, f: impl Fn(&mut App, &str) + 'static) -> Celda {
    Celda { letras: true, ..c("lista").t(actual).v(actual).h(f) }
}
/// Opciones fijas, con el nombre en español.
pub fn fijas(l: &[(&str, &str)]) -> Vec<(String, String)> {
    l.iter().map(|(v, n)| (v.to_string(), t(n))).collect()
}
pub fn numeros(l: &[f64]) -> Vec<(String, String)> {
    l.iter().map(|x| (como_num(*x), como_num(*x))).collect()
}
pub fn color(n: u32, f: impl Fn(&mut App, u32) + 'static) -> Celda {
    Celda { color: Some(n), ..c("color").v(format!("#{n:06x}")).ancho(118.0).h(move |a, s| if let Some(x) = u32::from_str_radix(s.trim().trim_start_matches('#'), 16).ok().filter(|_| s.trim().trim_start_matches('#').len() == 6) { f(a, x) }) }
}
pub fn hueco() -> Celda {
    c("hueco")
}
pub fn txt(s: impl Into<String>) -> Celda {
    c("texto").t(s)
}
pub fn tenue(s: impl Into<String>) -> Celda {
    c("tenue").t(s)
}
impl Forma {
    pub fn fila(&mut self, celdas: Vec<Celda>) -> &mut Self {
        let no = self.no;
        self.lineas.push(Linea { celdas: celdas.into_iter().map(|x| x.no(no)).collect(), sangria: self.sangria, junto: false });
        self
    }
    fn una(&mut self, clase: &'static str, s: impl Into<String>) -> &mut Self {
        self.fila(vec![c(clase).t(s)])
    }
    pub fn titulo(&mut self, s: &str) -> &mut Self {
        self.una("titulo", t(s))
    }
    pub fn grupo(&mut self, s: &str) -> &mut Self {
        self.una("grupo", t(s))
    }
    pub fn nota(&mut self, s: impl AsRef<str>) -> &mut Self {
        self.una("nota", t(s.as_ref()))
    }
    pub fn aviso(&mut self, s: impl AsRef<str>) -> &mut Self {
        self.una("aviso", t(s.as_ref()))
    }
    pub fn junto(&mut self, celdas: Vec<Celda>) -> &mut Self {
        self.fila(celdas);
        self.lineas.last_mut().unwrap().junto = true;
        self
    }
    /// Un nombre y, debajo, su campo.
    pub fn campo(&mut self, nombre: &str, x: Celda) -> &mut Self {
        self.campos(nombre, vec![x])
    }
    pub fn campos(&mut self, nombre: &str, l: Vec<Celda>) -> &mut Self {
        self.una("rotulo", t(nombre)).junto(l)
    }
    pub fn check(&mut self, texto: &str, si: bool, f: impl Fn(&mut App, bool) + 'static) -> &mut Self {
        self.fila(vec![casilla(t(texto), si, f)])
    }
    /// Botones grandes con un detalle debajo; uno está elegido.
    pub fn tres(&mut self, nombre: &str, actual: &str, l: Vec<(&'static str, String, String)>, f: impl Fn(&mut App, &str) + 'static) -> &mut Self {
        let f = Rc::new(f);
        self.campos(nombre, l.into_iter().map(|(k, n, s)| {
            let f = f.clone();
            c("opcion").t(n).ayuda(s).si(k == actual).al(move |a| f(a, k))
        }).collect())
    }
}

/// Las formas que están a la vista y los formularios que declara el motor.
#[derive(Default)]
pub struct Formas {
    pub zonas: HashMap<&'static str, Vec<Linea>>,
    motor: HashMap<String, (Value, Value)>,
    pedidos: HashSet<String>,
    vuelta: u64,
    pub abierto: String,
    pub paleta: String,
}
impl Formas {
    pub fn olvidar_formularios(&mut self) {
        self.motor.clear();
        self.pedidos.clear();
    }
}
/// Llegó un valor nuevo de una celda: «línea|celda».
pub fn tocar(a: &mut App, zona: &str, donde: &str, valor: &str, en: (i32, i32)) {
    let Some((i, j)) = donde.split_once('|').and_then(|(i, j)| Some((i.parse::<usize>().ok()?, j.parse::<usize>().ok()?))) else { return };
    let Some(x) = a.formas.zonas.get(zona).and_then(|l| l.get(i)).and_then(|l| l.celdas.get(j)).cloned() else { return };
    let Some(h) = x.h.filter(|_| !x.no) else { return };
    match x.clase {
        "lista" if x.letras => menus::abrir(a.tipos.l("letras").iter().filter_map(Value::as_str).map(|n| {
            let (h, v) = (h.clone(), n.to_string());
            opcion(n, move |a| h(a, &v)).marca(n == x.valor)
        }).collect::<Vec<Item>>(), en),
        "lista" => menus::abrir(x.de.into_iter().map(|(v, n)| {
            let (h, es) = (h.clone(), v == x.valor);
            opcion(n, move |a| h(a, &v)).marca(es)
        }).collect::<Vec<Item>>(), en),
        // Una muestra de colores para no tener que saber el número.
        "color" if valor == "?" => menus::abrir([("Blanco", 0xffffffu32), ("Negro", 0), ("Gris", 0x808080), ("Verde", 0x16e05a), ("Verde claro", 0x7dffa8), ("Rojo", 0xff4d4d), ("Naranja", 0xff9f1c), ("Amarillo", 0xffd60a), ("Celeste", 0x4cc9f0), ("Azul", 0x3a86ff), ("Morado", 0xa970ff), ("Rosado", 0xff5fa2)].map(|(n, k)| {
            let h = h.clone();
            opcion(t(n), move |a| h(a, &format!("{k:06x}"))).marca(x.color == Some(k))
        }).to_vec(), en),
        _ => h(a, valor),
    }
}

// ---- Formularios que declara el motor
type Guarda = Rc<dyn Fn(&mut App, &str, Value)>;
/// Dibuja el formulario de una fuente, filtro o codificador. Si todavía no llegó, lo pide.
pub fn formulario(a: &mut App, f: &mut Forma, pedir: Value, guardar: Guarda) {
    let k = format!("{}{}{}", pedir["fuente"], pedir["filtro"], pedir["tipo"]);
    if !a.formas.motor.contains_key(&k) && a.listo && a.formas.pedidos.insert(k.clone()) {
        leer(a, k.clone(), pedir.clone());
    }
    let Some((campos, valores)) = a.formas.motor.get(&k).cloned() else { return };
    let (k2, p2) = (k.clone(), pedir.clone());
    let poner: Guarda = Rc::new(move |a, c, v| {
        if let Some(x) = a.formas.motor.get_mut(&k2) {
            x.1[c] = v.clone();
        }
        guardar(a, c, v);
        // Algunas opciones muestran u ocultan otras: se vuelve a pedir el formulario al dejar de tocar.
        a.formas.vuelta += 1;
        let (n, k, p) = (a.formas.vuelta, k2.clone(), p2.clone());
        crate::estado::luego(350, move |a| if a.formas.vuelta == n { leer(a, k, p) });
    });
    let pulsar: Rc<dyn Fn(&mut App, &str)> = Rc::new(move |a, c| {
        let mut p = pedir.clone();
        p["clave"] = c.into();
        let k = k.clone();
        a.motor("boton", p, move |a, r| recibir(a, k, r));
    });
    // Lo que dice un texto va primero, para verlo sin bajar.
    let (texto, resto): (Vec<_>, Vec<_>) = campos.as_array().into_iter().flatten().partition(|x| x["clave"] == "text");
    for x in texto.into_iter().chain(resto) {
        campo(f, x, &valores, &poner, Some(&pulsar));
    }
}
fn leer(a: &mut App, k: String, pedir: Value) {
    a.motor("opciones", pedir, move |a, r| recibir(a, k, r));
}
fn recibir(a: &mut App, k: String, r: Result<Value, String>) {
    match r {
        Ok(mut r) => {
            crate::idioma::nombres(&mut r["campos"]);
            drop(a.formas.motor.insert(k, (r["campos"].clone(), r["valores"].clone())))
        }
        Err(e) => {
            a.formas.motor.insert(k, (json!([]), json!({})));
            a.avisar(e, true);
        }
    }
}
/// «Imágenes (*.png *.jpg);;Todos (*.*)» como lo quiere el diálogo de archivos.
fn filtros(s: &str) -> Vec<Value> {
    s.split(";;").filter_map(|x| {
        let (n, r) = x.split_once('(')?;
        let e: Vec<_> = r.trim_end().trim_end_matches(')').split_whitespace().map(|e| e.trim_start_matches('*').trim_start_matches('.')).filter(|e| !e.is_empty() && *e != "*").collect();
        (!e.is_empty()).then(|| json!([if n.trim().is_empty() { t("Archivos") } else { n.trim().to_string() }, e]))
    }).collect()
}
fn sin_marcas(s: &str) -> String {
    let mut dentro = false;
    s.chars().filter(|c| { if *c == '<' { dentro = true } let si = !dentro; if *c == '>' { dentro = false } si }).collect()
}
/// El motor guarda el color al revés: azul, verde, rojo.
fn al_reves(n: u32) -> u32 {
    (n & 0xff) << 16 | n & 0xff00 | n >> 16 & 0xff
}
/// Un campo del formulario. Sirve también para los widgets.
pub fn campo(f: &mut Forma, x: &Value, valores: &Value, poner: &Guarda, pulsar: Option<&Rc<dyn Fn(&mut App, &str)>>) {
    let k = x.s("clave").to_string();
    let (v, nombre, fijo) = (valores[&k].clone(), x.s("nombre").to_string(), x.si("fijo"));
    let p = poner.clone();
    let k1 = k.clone();
    let pon = move |a: &mut App, v: Value| p(a, &k1, v);
    let antes = f.no;
    f.no |= fijo;
    match x.s("clase") {
        "grupo" => {
            if x.si("marca") {
                f.fila(vec![casilla(nombre, v == true, move |a, s| pon(a, s.into()))]);
            } else {
                f.una("grupo", nombre);
            }
            if !x.si("marca") || v == true {
                f.sangria += 10.0;
                x.l("de").iter().for_each(|y| campo(f, y, valores, poner, pulsar));
                f.sangria -= 10.0;
            }
        }
        "si" => drop(f.fila(vec![casilla(nombre, v == true, move |a, s| pon(a, s.into())).ayuda(x.s("ayuda"))])),
        "boton" => {
            let g = pulsar.cloned();
            f.fila(vec![c("boton").t(nombre).ayuda(x.s("ayuda")).al(move |a| if let Some(g) = &g { g(a, &k) })]);
        }
        "texto" if x["modo"] == "nota" => drop(f.una("nota", sin_marcas(if nombre.is_empty() { v.as_str().unwrap_or("") } else { &nombre }))),
        clase => {
            if !nombre.is_empty() {
                f.una("rotulo", nombre);
            }
            let crudo = |v: &Value| v.as_str().map_or_else(|| v.to_string(), String::from);
            let l = match clase {
                "lista" if x.si("libre") => {
                    let de: Vec<_> = x.l("de").iter().map(|o| (crudo(&o["v"]), o.s("nombre").to_string())).collect();
                    let otra = pon.clone();
                    let mut l = vec![entrada(v.as_str().unwrap_or(""), move |a, s| pon(a, s.into()))];
                    if !de.is_empty() {
                        l.push(Celda { ancho: 40.0, ..desplegable("…", de, move |a, s| otra(a, s.into())).t("") });
                    }
                    l
                }
                "lista" => {
                    let de = x.l("de").to_vec();
                    vec![desplegable(&if v.is_null() { String::new() } else { crudo(&v) }, de.iter().filter(|o| !o.si("fijo")).map(|o| (crudo(&o["v"]), o.s("nombre").to_string())).collect(), move |a, s| {
                        if let Some(o) = de.iter().find(|o| crudo(&o["v"]) == s) {
                            pon(a, o["v"].clone());
                        }
                    })]
                }
                "entero" | "decimal" => {
                    let (min, max) = (x.n("min"), x["max"].as_f64().unwrap_or(1e9));
                    // Sin valor guardado el motor usa cero, no el mínimo.
                    let (n, entero) = (v.as_f64().unwrap_or(0f64.clamp(min, max.max(min))), clase == "entero");
                    let paso = if x.n("paso") > 0.0 { x.n("paso") } else if entero { 1.0 } else { 0.01 };
                    let otra = pon.clone();
                    let val = move |x: f64| if entero { json!(x.round() as i64) } else { json!(x) };
                    let mut l = vec![];
                    if x.si("barra") {
                        l.push(barra(n, min, max, paso, move |a, x| otra(a, val(x))));
                    }
                    l.push(c("entrada").v(como_num(n)).ancho(if x.si("barra") { 76.0 } else { 0.0 }).h(move |a, s| pon(a, val(de_num(s).unwrap_or(0.0).clamp(min, max)))));
                    if !x.s("unidad").is_empty() {
                        l.push(tenue(x.s("unidad")).ancho(40.0));
                    }
                    l
                }
                "color" | "color_alfa" => {
                    let n = v.as_u64().unwrap_or(0xff000000) as u32;
                    let otra = pon.clone();
                    let mut l = vec![color(al_reves(n & 0xffffff), move |a, x| pon(a, json!(al_reves(x) | n & 0xff000000)))];
                    if clase == "color_alfa" {
                        l.push(barra((n >> 24) as f64, 0.0, 255.0, 1.0, move |a, x| otra(a, json!(n & 0xffffff | (x as u32) << 24))).ayuda(t("Opacidad")));
                    }
                    l
                }
                "tono" => vec![color(u32::from_str_radix(v.as_str().unwrap_or("").trim_start_matches('#'), 16).unwrap_or(0), move |a, x| pon(a, format!("#{x:06x}").into()))],
                "archivo" => {
                    let otra = pon.clone();
                    let q = json!({ "ventana": crate::ventana::manija(), "modo": if x["modo"] == "carpeta" { "carpeta" } else if x["modo"] == "guardar" { "guardar" } else { "abrir" }, "filtros": filtros(x.s("filtro")) });
                    vec![entrada(v.as_str().unwrap_or(""), move |a, s| pon(a, s.into())), elegir_archivo("Buscar", q, move |a, l| otra(a, l[0].as_str().unwrap_or("").replace('\\', "/").into())).ancho(76.0)]
                }
                "varios" => {
                    let l = v.as_array().cloned().unwrap_or_default();
                    for (i, y) in l.iter().enumerate() {
                        let (ruta, pon, l) = (y["value"].as_str().or(y.as_str()).unwrap_or("").to_string(), pon.clone(), l.clone());
                        f.fila(vec![txt(ruta.rsplit(['/', '\\']).next().unwrap_or("")).ayuda(ruta.clone()), icono("cerrar", "Quitar", move |a| { let mut l = l.clone(); l.remove(i); pon(a, l.into()) })]);
                    }
                    vec![elegir_archivo("Agregar archivos", json!({ "ventana": crate::ventana::manija(), "modo": "varios", "filtros": filtros(x.s("filtro")) }), move |a, r| {
                        let mut l = l.clone();
                        l.extend(r.iter().map(|r| json!({ "value": r.as_str().unwrap_or("").replace('\\', "/"), "hidden": false, "selected": false })));
                        pon(a, l.into());
                    })]
                }
                "letra" => {
                    let v = if v.is_object() { v } else { json!({}) };
                    let flags = v["flags"].as_u64().unwrap_or(0);
                    let con_ = move |k: &'static str, pon: Rc<dyn Fn(&mut App, Value)>, v: Value| move |a: &mut App, x: Value| { let mut n = v.clone(); n[k] = x; if k == "flags" { n["style"] = if n["flags"].as_u64().unwrap_or(0) & 1 == 1 { "Bold" } else { "Regular" }.into(); } pon(a, n) };
                    let pon: Rc<dyn Fn(&mut App, Value)> = Rc::new(pon);
                    let (cara, tam, neg) = (con_("face", pon.clone(), v.clone()), con_("size", pon.clone(), v.clone()), con_("flags", pon, v.clone()));
                    vec![letras(v.s("face"), move |a, s| cara(a, s.into())), numero(v["size"].as_f64().unwrap_or(64.0), 6.0, 600.0, 64.0, move |a, x| tam(a, num(x.round()))).ancho(60.0), c("boton").t(t("Negrita")).si(flags & 1 == 1).ancho(78.0).al(move |a| neg(a, json!(flags ^ 1)))]
                }
                _ if x["clave"] == "letra" => vec![letras(v.as_str().unwrap_or(""), move |a, s| pon(a, s.into()))],
                _ if x["modo"] == "largo" => vec![Celda { clase: "largo", ..viva(v.as_str().unwrap_or(""), move |a, s| pon(a, s.into())) }],
                _ => vec![viva(v.as_str().unwrap_or(""), move |a, s| pon(a, s.into())).si(x["modo"] == "secreto")],
            };
            f.junto(l.into_iter().map(|y| if y.ayuda.is_empty() { y.ayuda(x.s("ayuda")) } else { y }).collect());
        }
    }
    f.no = antes;
}
/// Un botón que abre el diálogo de archivos del sistema.
pub fn elegir_archivo(texto: &str, que: Value, f: impl Fn(&mut App, &[Value]) + 'static) -> Celda {
    let f = Rc::new(f);
    boton(texto, move |a| {
        let f = f.clone();
        a.pedir("elegir", que.clone(), move |a, r| if let Some(l) = r.ok().and_then(|r| r.as_array().cloned()).filter(|l| !l.is_empty()) { f(a, &l) });
    })
}

// ---- El panel de edición: fuente, filtros, sonido, posición o destino
pub fn edicion(a: &mut App) -> Forma {
    let mut f = Forma::default();
    let Some(p) = a.panel.clone() else {
        f.nota("Haz doble clic en una fuente para ver sus propiedades, filtros y posición.");
        return f;
    };
    if p.clase == "destino" {
        if let Some(d) = por_id(a.doc.l("destinos"), &p.id).cloned() {
            destino(a, &mut f, &d);
        }
        return f;
    }
    let (s, e) = (a.fuente(&p.id).cloned(), a.elegido().cloned());
    if let Some(s) = s.as_ref().filter(|_| p.clase != "propiedades") {
        f.una("titulo", s.s("nombre"));
    }
    if let (Some(s), "propiedades") = (&s, p.clase.as_str()) {
        // El de lo elegido: las partes de una misma pantalla tienen nombre propio.
        let uno = e.as_ref().filter(|e| e["fuente"] == s["id"]);
        let nombre = uno.map(|e| e.s("nombre")).filter(|n| !n.is_empty()).unwrap_or(s.s("nombre"));
        let id = uno.unwrap_or(s).s("id").to_string();
        f.campo("Nombre", viva(nombre, move |a, v| a.renombrar(&id, v)));
    }
    match (p.clase.as_str(), &s, &e) {
        ("propiedades", Some(s), _) if s["tipo"] == "web" => web(a, &mut f, s),
        ("propiedades", Some(s), _) => {
            let id = p.id.clone();
            if s.s("tipo").starts_with("text_") {
                estilo(a, &mut f, s);
            }
            formulario(a, &mut f, json!({ "fuente": s["id"] }), Rc::new(move |a, k, v| a.a_fuente(&format!("{k}{id}"), &id, |f| f["ajustes"][k] = v)));
            if a.info(s.s("tipo")).si("imagen") && !s.s("tipo").starts_with("text_") {
                viveza(&mut f, s);
            }
        }
        ("filtros", Some(s), _) => filtros_de(a, &mut f, s),
        ("audio", Some(s), _) => audio(&mut f, s),
        ("posicion", _, Some(e)) => posicion(a, &mut f, e),
        _ => {}
    }
    f
}
/// Las pestañas del panel de edición.
pub fn pestanas(a: &App) -> Vec<(&'static str, &'static str)> {
    let Some(p) = a.panel.as_ref().filter(|p| p.clase != "destino") else { return vec![] };
    let mut l = vec![];
    if let Some(f) = a.fuente(&p.id) {
        l.extend([("propiedades", "Propiedades"), ("filtros", "Filtros")]);
        if a.info(f.s("tipo")).si("sonido") {
            l.push(("audio", "Sonido"));
        }
        if a.elegido().is_some() && !f.si("global") {
            l.push(("posicion", "Posición"));
        }
    } else if a.elegido().is_some() {
        l.push(("posicion", "Posición"));
    }
    l
}
fn web(a: &mut App, f: &mut Forma, s: &Value) {
    let (aj, id) = (&s["ajustes"], s.s("id").to_string());
    let Some(m) = widgets::de(aj.s("clase")) else { return };
    let q = id.clone();
    let poner: Guarda = Rc::new(move |a, k, v| a.cambio_en(&format!("{k}{q}"), |d| {
        // Al cambiar el tamaño de la página, la fuente conserva su escala en la escena.
        if k == "w" || k == "h" {
            let antes = por_id(d.l("fuentes"), &q).map_or(1.0, |f| f["ajustes"].n(k)).max(1.0);
            for i in lista(d, "escenas").iter_mut().flat_map(|e| lista(e, "elementos")).filter(|i| i["fuente"] == q) {
                i[k] = num((i.n(k) * v.as_f64().unwrap_or(antes) / antes).round());
            }
        }
        if let Some(f) = por_id_mut(lista(d, "fuentes"), &q) {
            f["ajustes"][k] = v;
        }
    }));
    for x in &m.campos {
        if x["clave"] == "url" {
            let p = poner.clone();
            f.campo("Dirección", entrada(aj.s("url"), move |a, s| {
                let s = s.trim();
                let baja = s.to_lowercase();
                p(a, "url", if s.is_empty() || baja.starts_with("http://") || baja.starts_with("https://") { s.into() } else { format!("https://{s}").into() })
            }).ayuda("https://…"));
            continue;
        }
        let mut x = x.clone();
        x["nombre"] = t(x.s("nombre")).into();
        for o in x["de"].as_array_mut().into_iter().flatten() {
            o["nombre"] = t(o.s("nombre")).into();
        }
        // Sin fondo, su color y su opacidad no hacen nada.
        if x["clave"] == "fondo" {
            let p = poner.clone();
            f.check("Con fondo", aj.n("opacidad") > 0.0, move |a, v| p(a, "opacidad", json!(if v { 0.9 } else { 0.0 })));
        }
        if matches!(x.s("clave"), "fondo" | "opacidad") && aj.n("opacidad") <= 0.0 {
            continue;
        }
        // El texto del final solo existe en la cuenta atrás.
        let reloj = aj["clase"] == "reloj";
        if !(reloj && x["clave"] == "fin" && aj["modo"] != "atras") {
            campo(f, &x, aj, &poner, None);
        }
        if reloj && aj["modo"] != "hora" && x["clave"] == "modo" {
            marcha(f, aj, &id, &poner);
            // Arriba, para que la vista previa se vea sin bajar al elegir sumar o restar.
            if aj["modo"] == "atras" {
                donaciones(a, f, aj, &id, &poner);
                f.grupo("Aspecto");
            }
        }
    }
    match aj.s("clase") {
        "chat" => {
            let de = if aj.s("de").is_empty() { "Twitch" } else { aj.s("de") }.to_string();
            f.fila(vec![boton("Probar", move |a| a.emitir("simular", json!({ "user": "Nora", "text": t("Así se ve un mensaje"), "from": de, "role": "" })))]);
            f.nota("Para ver cada chat por separado, agrega un chat en pantalla por plataforma.");
            if chat_ajeno(&a.doc).iter().any(|x| x["id"] == id) {
                f.aviso("Este chat sale en tu directo de Twitch con mensajes de otra plataforma, y Twitch no lo permite. Elige «Twitch» o ponlo en otro lienzo.");
            }
        }
        _ => {}
    }
    if !m.nota.is_empty() {
        f.nota(m.nota);
    }
}
/// Cuánto dura la cuenta atrás y los botones para moverla. El cronómetro usa los mismos, sin el tiempo.
fn marcha(f: &mut Forma, aj: &Value, id: &str, poner: &Guarda) {
    let atras = aj["modo"] == "atras";
    let dura = aj["dura"].as_f64().unwrap_or(300.0);
    let faltan = aj["hasta"].as_f64().map(|h| h - crate::estado::ahora_ms() as f64);
    let corre = if atras { faltan.is_some_and(|x| x > 0.0) } else { aj["desde"].is_number() };
    if atras {
        let (m, s) = ((dura / 60.0).floor(), dura % 60.0);
        let (p, q) = (poner.clone(), poner.clone());
        f.campos("Tiempo de la cuenta", vec![cifra(m, move |a, v| p(a, "dura", num(v.floor().min(5999.0) * 60.0 + s))).ayuda("0"), tenue("min").ancho(26.0), cifra(s, move |a, v| q(a, "dura", num(m * 60.0 + v.floor().min(59.0)))).ayuda("0"), tenue("s").ancho(12.0)]);
        f.fila([5., 10., 30., 60.].iter().map(|m| { let (p, m) = (poner.clone(), *m); c("boton").t(if m < 60. { format!("{m} min") } else { "1 h".into() }).si(dura == m * 60.).al(move |a| p(a, "dura", num(m * 60.))) }).collect());
    }
    let hace = |que: &'static str, seg: f64| { let id = id.to_string(); move |a: &mut App| a.accion("reloj", json!({ "id": id, "hace": que, "seg": seg })) };
    let quieto = if atras { aj["quedan"].is_null() && aj["hasta"].is_null() } else { aj["van"].is_null() && aj["desde"].is_null() };
    f.fila(vec![if corre { boton("Pausar", hace("pausar", 0.0)) } else { principal(if quieto || faltan.is_some() { "Empezar" } else { "Seguir" }, hace("empezar", 0.0)) }, boton("Reiniciar", hace("reiniciar", 0.0)).no(quieto)]);
    if atras {
        f.fila([(-300., "− 5 min"), (-60., "− 1 min"), (60., "+ 1 min"), (300., "+ 5 min")].map(|(s, n)| c("boton").t(n).al(hace("mover", s))).to_vec());
        if corre {
            f.nota("Está corriendo. Si cambias el tiempo, pulsa Reiniciar para usarlo.");
        } else if quieto {
            f.nota("Se ve quieta con su tiempo hasta que pulses Empezar.");
        }
    }
}
/// La donación de la prueba. Hasta que elijan otra, una de su propio canal que se note al sumar.
fn de_prueba(a: &App) -> usize {
    let puestos = canales_activos(&a.doc);
    a.ajustes.donacion.unwrap_or_else(|| {
        let mio = |n: &str| DONACIONES.iter().position(|x| x.1 == n && puestos.contains(&x.0));
        mio("Dona (30 monedas)").or(mio("100 Kicks")).or(mio("Suscripción")).or(mio("Miembro")).unwrap_or(3)
    }).min(DONACIONES.len() - 1)
}
/// Suma o resta una donación de mentira en la vista previa. La cuenta de verdad no se mueve.
fn probar(a: &mut App, id: &str, donar: Value, dura: f64) {
    let x = DONACIONES[de_prueba(a)];
    a.pedir("accion", json!({ "nombre": "reloj", "datos": { "id": id, "hace": "probar", "donar": donar, "clase": x.2, "monto": x.3 } }), move |a, r| match r {
        Ok(ms) => {
            let ms = ms.as_f64().unwrap_or(0.0);
            a.ajustes.probado = Some((a.ajustes.probado.unwrap_or(dura) + ms).clamp(0.0, 359_999_000.0));
            a.ajustes.sube = ms > 0.0;
            a.ajustes.paso = if ms == 0.0 { t("No cambia nada: vale 0 segundos.") } else { format!("{} · {}: {}", x.0, t(x.1), con_signo(ms)) };
        }
        Err(e) => a.avisar(e, true),
    });
}
fn con_signo(ms: f64) -> String {
    format!("{} {}", if ms < 0.0 { "−" } else { "+" }, reloj(ms.abs()))
}
/// Qué hacen las donaciones con la cuenta atrás, una prueba que no toca la de verdad y si los canales están conectados.
fn donaciones(a: &mut App, f: &mut Forma, aj: &Value, id: &str, poner: &Guarda) {
    let (p, donar, quien) = (poner.clone(), aj["donar"].as_str().unwrap_or("no"), id.to_string());
    // La prueba parte del tiempo que eligió la persona.
    let dura = aj["dura"].as_f64().unwrap_or(300.0) * 1000.0;
    f.grupo("Donaciones");
    f.tres("Cuando te donan, la cuenta", donar, vec![("no", t("No cambia"), String::new()), ("sumar", t("Suma tiempo"), String::new()), ("restar", t("Resta tiempo"), String::new())], move |a, k| {
        p(a, "donar", k.into());
        (a.ajustes.probado, a.ajustes.paso) = (None, String::new());
        // Al elegir se ve de inmediato lo que hace.
        if k != "no" {
            probar(a, &quien, k.into(), dura);
        }
    });
    if donar == "no" {
        return;
    }
    let marca = a.ajustes.probado.unwrap_or(dura);
    let paso = if a.ajustes.paso.is_empty() { t("Elige una donación y pruébala.") } else { a.ajustes.paso.clone() };
    f.campo("Vista previa de prueba", c("marca").t(if marca > 0.0 { reloj(marca) } else { t(aj.s("fin")) }).v(paso).si(a.ajustes.sube && !a.ajustes.paso.is_empty()).no(a.ajustes.paso.is_empty()));
    let nombre = |x: &(&str, &str, &str, f64)| format!("{} · {}", x.0, t(x.1));
    f.fila(vec![desplegable(&de_prueba(a).to_string(), DONACIONES.iter().enumerate().map(|(i, x)| (i.to_string(), nombre(x))).collect(), |a, v| a.ajustes.donacion = v.parse().ok())]);
    let (id, d) = (id.to_string(), aj["donar"].clone());
    f.fila(vec![principal("Probar donación", move |a| probar(a, &id, d.clone(), dura)), boton(&tf("Volver a {0}", &[&reloj(dura)]), |a| {
        a.ajustes.probado = None;
        a.ajustes.paso.clear();
    })]);
    f.nota("Tu cuenta de verdad no se mueve. Si no estás transmitiendo ni grabando, la prueba también se ve un momento en tu escena.");

    f.grupo("Conexión con tus canales");
    let puestos = canales_activos(&a.doc);
    for (s, n) in CHATS.iter().map(|x| (x.0, x.1)) {
        let e = a.social["conexiones"].s(s);
        if puestos.contains(&n) {
            f.fila(vec![c("estado").t(format!("{} {n} · {}", if e == "Conectado" { "●" } else { "○" }, t(if e.is_empty() { "Conectando" } else { e }))).si(e == "Conectado")]);
        } else if matches!(n, "TikTok" | "Kick") {
            f.fila(vec![c("tenue").t(format!("○ {n} · {}", t("Sin canal puesto")))]);
        }
    }
    if ["TikTok", "Kick"].iter().any(|n| !puestos.contains(n)) {
        f.fila(vec![boton("Poner mi canal", |a| a.pagina = "chat".into())]);
    }
    let u = &aj["ultima"];
    f.nota(if u["ms"].is_number() { format!("{} {} · {} {}: {}", t("Última donación:"), u.s("from"), u.s("user"), u.s("texto"), con_signo(u.n("ms"))) } else { t("Todavía no llega ninguna donación de verdad.") });

    f.grupo("Cuánto vale cada una").nota("Segundos que vale cada una. Con 0 no cambia nada.");
    for (k, n, base) in VALEN {
        let p = poner.clone();
        f.fila(vec![txt(t(n)), cifra(aj[k].as_f64().unwrap_or(base), move |a, v| p(a, k, num(v.min(86400.0)))).ayuda("0"), tenue("s").ancho(12.0)]);
    }
}
/// Cambiar el estilo de un texto y, si se mueve, a qué velocidad.
fn estilo(a: &App, f: &mut Forma, s: &Value) {
    let id = s.s("id").to_string();
    let l = estilos(a.windows()).filter(|e| !e.si("nuevo")).map(|e| (e.s("id").into(), t(e.s("nombre")))).collect();
    let q = id.clone();
    f.campo("Estilo", desplegable("", l, move |a, k| a.estilo_de_texto(&q, k)).t(t("Cambiar el estilo")));
    let mid = format!("mov-{id}");
    if let Some(x) = por_id(s.l("filtros"), &mid).filter(|x| x.on()) {
        f.campo("Velocidad del movimiento", barra(x["ajustes"].n("speed_x"), -400.0, 400.0, 10.0, move |a, v| a.a_fuente(&mid, &id, |f| if let Some(x) = por_id_mut(lista(f, "filtros"), &mid) { x["ajustes"]["speed_x"] = num(v) })));
    }
}
/// La viveza es un filtro de color como los demás, con un mando a la vista. En cero se quita y no gasta nada.
fn viveza(f: &mut Forma, s: &Value) {
    let (id, xid) = (s.s("id").to_string(), format!("color-{}", s.s("id")));
    let v = por_id(s.l("filtros"), &xid).filter(|x| x.si("on")).map_or(0.0, |x| x["ajustes"].n("saturation") * 100.0).round();
    f.campo(&format!("{} {v} %", t("Viveza de los colores")), barra(v, 0.0, 100.0, 5.0, move |a, v| {
        let xid = &xid;
        a.a_fuente(xid, &id, |f| {
            let l = lista(f, "filtros");
            if v <= 0.0 {
                l.retain(|x| x["id"] != *xid);
            } else if let Some(x) = por_id_mut(l, xid) {
                x["ajustes"]["saturation"] = json!(v / 100.0);
                x["on"] = true.into();
            } else {
                l.push(json!({ "id": xid, "tipo": "color_filter_v2", "nombre": t("Viveza de los colores"), "on": true, "ajustes": { "saturation": v / 100.0 } }));
            }
        });
    }));
    if ["game", "window", "monitor"].iter().any(|k| s.s("tipo").contains(k)) {
        f.nota("Con el Motor de Nora, el color que pusiste en NVIDIA se copia solo. Con AMD o Intel, súbelo aquí hasta que la vista previa se parezca a tu juego.");
    }
}
fn filtros_de(a: &mut App, f: &mut Forma, s: &Value) {
    let id = s.s("id").to_string();
    let l = s.l("filtros");
    for (i, x) in l.iter().enumerate() {
        let xid = x.s("id").to_string();
        let abierto = a.formas.abierto == xid;
        let en = |id: &str, g: fn(&mut Vec<Value>, usize)| { let id = id.to_string(); move |a: &mut App| a.a_fuente("", &id, |f| g(lista(f, "filtros"), i)) };
        let (q, z) = (id.clone(), xid.clone());
        f.fila(vec![
            casilla("", x.si("on"), move |a, si| a.a_fuente("", &q, |f| f["filtros"][i]["on"] = si.into())).ancho(24.0),
            c("nombre").t(x.s("nombre")).si(abierto).al(move |a| a.formas.abierto = if abierto { String::new() } else { z.clone() }),
            icono("arriba", "Subir", en(&id, |l, i| l.swap(i, i - 1))).no(i == 0),
            icono("abajo", "Bajar", en(&id, |l, i| l.swap(i, i + 1))).no(i + 1 == l.len()),
            icono("cerrar", "Quitar", en(&id, |l, i| drop(l.remove(i)))),
        ]);
        if abierto {
            f.sangria = 14.0;
            let (q, z) = (id.clone(), xid.clone());
            formulario(a, f, json!({ "fuente": id, "filtro": xid }), Rc::new(move |a, k, v| a.a_fuente(&format!("{k}{z}"), &q, |f| if let Some(x) = por_id_mut(lista(f, "filtros"), &z) { x["ajustes"][k] = v })));
            f.sangria = 0.0;
        }
    }
    if l.is_empty() {
        f.nota("Sin filtros. Se aplican en orden, de arriba hacia abajo.");
    }
    let camara = ["dshow", "v4l2", "ffmpeg_source"].iter().any(|k| s.s("tipo").contains(k));
    let (imagen, sonido) = (a.info(s.s("tipo")).si("imagen"), a.info(s.s("tipo")).si("sonido"));
    let hay: Vec<(String, String)> = a.tipos.l("filtros").iter().filter(|x| x.si("imagen") && imagen && !(x.si("camara") && !x.si("sonido") && !camara) || x.si("sonido") && !x.si("imagen") && sonido).map(|x| (x.s("tipo").into(), x.s("nombre").into())).collect();
    let nombres = hay.clone();
    f.fila(vec![desplegable("", hay, move |a, k| {
        let (xid, n) = (uid(), nombres.iter().find(|x| x.0 == k).map_or(k, |x| &x.1).to_string());
        a.formas.abierto = xid.clone();
        a.a_fuente("", &id, |f| lista(f, "filtros").push(json!({ "id": xid, "tipo": k, "nombre": n, "on": true, "ajustes": {} })));
    }).t(t("Agregar filtro"))]);
}
fn audio(f: &mut Forma, s: &Value) {
    let (x, id) = (&s["audio"], s.s("id").to_string());
    let pon = move |k: &'static str| { let id = id.clone(); move |a: &mut App, v: Value| a.a_fuente(&format!("{k}{id}"), &id, |f| f["audio"][k] = v) };
    let (b, r, m, e) = (pon("balance"), pon("retraso"), pon("mono"), pon("escuchar"));
    f.campo("Balance", barra(x["balance"].as_f64().unwrap_or(0.5), 0.0, 1.0, 0.01, move |a, v| b(a, json!(v))).v("0.5"));
    f.campo("Retraso (ms)", c("entrada").v(como_num(x.n("retraso"))).h(move |a, v| r(a, num(de_num(v).unwrap_or(0.0).round().clamp(-950.0, 20000.0)))));
    f.check("Mezclar a un solo canal", x.si("mono"), move |a, v| m(a, v.into()));
    let pistas = x["pistas"].as_i64().unwrap_or(1);
    f.campos("Pistas de grabación", (0..6).map(|n| { let p = pon("pistas"); casilla((n + 1).to_string(), pistas & 1 << n != 0, move |a, _| p(a, json!(pistas ^ 1 << n))).ancho(40.0) }).collect());
    f.nota("La pista 1 es la que se transmite. Las demás sirven para editar cada sonido por separado en la grabación.");
    f.campo("Escucharlo en tus audífonos", desplegable(&como_num(x.n("escuchar")), fijas(&[("0", "No"), ("1", "Solo yo"), ("2", "Yo y la transmisión")]), move |a, v| e(a, json!(v.parse::<i64>().unwrap_or(0)))));
}
fn posicion(a: &App, f: &mut Forma, e: &Value) {
    let id = e.s("id").to_string();
    let pon = move |k: &'static str| { let id = id.clone(); move |a: &mut App, v: Value| a.en_escena(&format!("{k}{id}"), |l, _| if let Some(e) = por_id_mut(l, &id) { e[k] = v }) };
    let caja = |k: &'static str, n: &str, min: f64| { let p = pon(k); (tenue(t(n)).ancho(56.0), c("entrada").v(como_num(e.n(k).round())).h(move |a, v| p(a, num(de_num(v).unwrap_or(0.0).round().max(min))))) };
    let mut par = |x: (Celda, Celda), y: (Celda, Celda)| drop(f.fila(vec![x.0, x.1, y.0, y.1]));
    par(caja("x", "X", -1e6), caja("y", "Y", -1e6));
    par(caja("w", "Ancho", 1.0), caja("h", "Alto", 1.0));
    let g = pon("giro");
    f.campo("Giro (grados)", c("entrada").v(como_num(e.n("giro"))).h(move |a, v| g(a, num(de_num(v).unwrap_or(0.0).round().rem_euclid(360.0)))));
    let lista_de = |k: &'static str, base: &str, l: &[(&str, &str)]| { let p = pon(k); desplegable(e[k].as_str().unwrap_or(base), fijas(l), move |a, v| p(a, v.into())) };
    f.campo("Encaje", lista_de("encaje", "dentro", &[("dentro", "Entera, sin deformar"), ("llenar", "Llenar y recortar lo que sobra"), ("estirar", "Estirar"), ("original", "Tamaño original como máximo")]));
    f.grupo("Recorte");
    let mut par = |x: (Celda, Celda), y: (Celda, Celda)| drop(f.fila(vec![x.0, x.1, y.0, y.1]));
    par(caja("izq", "Izquierda", 0.0), caja("arr", "Arriba", 0.0));
    par(caja("der", "Derecha", 0.0), caja("aba", "Abajo", 0.0));
    f.fila(vec![boton(if a.eligiendo { "Arrastra sobre la vista previa…" } else { "Elegir una parte" }, |a| a.eligiendo = true)]);
    f.campo("Mezcla", lista_de("mezcla", "normal", &[("normal", "Normal"), ("sumar", "Sumar"), ("restar", "Restar"), ("trama", "Trama"), ("multiplicar", "Multiplicar"), ("aclarar", "Aclarar"), ("oscurecer", "Oscurecer")]));
    f.campo("Suavizado al cambiar de tamaño", lista_de("escala", "auto", &[("auto", "Automático"), ("punto", "Ninguno (píxeles)"), ("bilineal", "Bilineal"), ("bicubico", "Bicúbico"), ("lanczos", "Lanczos"), ("area", "Área")]));
    f.fila(vec![boton("Quitar recorte y giro", |a| a.colocar("reiniciar"))]);
}
fn destino(a: &mut App, f: &mut Forma, d: &Value) {
    let (id, sit) = (d.s("id").to_string(), d.s("sitio").to_string());
    let pon = |k: &'static str| { let id = id.clone(); move |a: &mut App, v: Value| drop(a.ajuste(|x| por_id_mut(lista(x, "destinos"), &id).map(|d| d[k] = v))) };
    f.una("titulo", d.s("nombre"));
    let ayuda = match sit.as_str() {
        "Kick" => "En Kick: Ajustes del canal, Stream key. Copia la dirección y la clave.",
        "TikTok" => "TikTok solo da dirección y clave a cuentas con acceso a LIVE desde programas. Cambian en cada directo.",
        "Twitch" => "En Twitch: Panel del creador, Ajustes, Transmisión.",
        "YouTube" => "En YouTube Studio: Crear, Emitir en directo.",
        "Facebook" => "En Facebook: Live Producer, Software de streaming.",
        _ => "",
    };
    if !ayuda.is_empty() {
        let s = sit.clone();
        f.nota(ayuda).fila(vec![boton("Abrir esa página", move |a| a.mandar("abrir_panel", json!({ "sitio": s })))]);
    }
    if sit == "Kick" {
        f.nota(format!("{} {}", t("Kick funciona solo en H.264."), t("La app ya lo envía así, aunque elijas otro códec.")));
    }
    let (n, u) = (pon("nombre"), pon("url"));
    f.campo("Nombre", viva(d.s("nombre"), move |a, v| n(a, v.into())));
    f.campo("Servidor", viva(d.s("url"), move |a, v| u(a, v.trim().into())).ayuda("rtmps://…"));
    if sit == "Twitch" && d.s("url").trim_end_matches('/') == "rtmp://live.twitch.tv/app" {
        let u = pon("url");
        f.aviso("Esta dirección envía tu clave sin cifrar.").fila(vec![boton("Usar la conexión cifrada", move |a| u(a, sitio("Twitch").url.into())).no(a.salidas.contains_key(&format!("directo:{id}")))]);
    }
    let q = id.clone();
    let guardada = a.claves.contains(&id);
    f.campos("Clave de transmisión", vec![viva(a.ajustes.clave.clone(), |a, v| a.ajustes.clave = v.into()).si(true).ayuda(if guardada { t("Guardada. Escribe otra para cambiarla") } else { String::new() }), principal("Guardar", move |a| {
        let (clave, id) = (std::mem::take(&mut a.ajustes.clave), q.clone());
        a.pedir("poner_clave", json!({ "id": id, "clave": clave }), move |a, r| match r {
            Ok(r) => {
                a.claves.retain(|x| *x != id);
                if !clave.trim().is_empty() {
                    a.claves.push(id.clone());
                }
                a.fallos.remove(&id);
                a.avisar(if r == "archivo" { "Clave guardada en un archivo que solo puede leer tu usuario. Tu sistema no tiene un llavero abierto." } else { "Clave guardada en el almacén seguro de tu sistema." }, false);
            }
            Err(e) => a.avisar(e, true),
        });
    }).ancho(80.0)]);
    let q = id.clone();
    f.campo("Lienzo", desplegable(d.s("lienzo"), a.doc.l("lienzos").iter().map(|l| (l.s("id").into(), format!("{} ({}×{})", l.s("nombre"), l.n("w"), l.n("h")))).collect(), move |a, v| a.ajuste(|x| {
        if let Some(d) = por_id_mut(lista(x, "destinos"), &q) { d["lienzo"] = v.into() }
        if let Some(l) = por_id_mut(lista(x, "lienzos"), v) { l["on"] = true.into() }
    })));
    let b = pon("bitrate");
    f.campo("Calidad propia (kbps)", numero(d.n("bitrate"), 0.0, 51000.0, 0.0, move |a, v| b(a, num(v.round()))).ancho(0.0).ayuda(t("La misma que los demás")));
    if d.n("bitrate") > 0.0 {
        f.nota("Una calidad distinta obliga a comprimir el video otra vez y gasta más.");
    }
    let (max, sal) = (sitio(&sit).max, &a.doc["salida"]);
    if max > 0 && (if d.n("bitrate") > 0.0 { d.n("bitrate") } else { sal.n("bitrate") }) > max as f64 {
        f.aviso(tf("{0} recomienda no pasar de {1} kbps.", &[&sit, &max.to_string()]));
    }
    if sit != "Kick" && codec_para(d, sal.s("codec")) != sal.s("codec") {
        f.nota("Este destino sale en H.264 aunque en Ajustes haya otro códec.");
    }
}
