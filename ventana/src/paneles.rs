//! Pasa el estado a la ventana y devuelve lo que se toca. Solo se cambia lo que de verdad cambió: es lo único que se vuelve a dibujar.
use crate::documento::*;
use crate::estado::{ahora_ms, con, App};
use crate::formas::{self, *};
use crate::idioma::{t, tf};
use crate::{ajustes, menus, ventana};
use crate::{AvisoUi, BotonUi, CanalUi, CeldaUi, DatoUi, DestinoUi, HojaUi, LineaUi, MensajeUi, PanelUi, UnoUi, Ventana, C, D};
use serde_json::{json, Value};
use slint::{Color, ComponentHandle, Global, Model, ModelRc, SharedString, VecModel};
use std::cell::RefCell;
use std::collections::HashMap;
use std::rc::Rc;

/// Una lista que recuerda lo que muestra.
struct Lista<T>(Rc<VecModel<T>>);
impl<T: Clone + PartialEq + 'static> Default for Lista<T> {
    fn default() -> Self {
        Lista(Rc::new(VecModel::default()))
    }
}
impl<T: Clone + PartialEq + 'static> Lista<T> {
    fn rc(&self) -> ModelRc<T> {
        self.0.clone().into()
    }
    fn poner(&self, l: Vec<T>) {
        let hay = self.0.row_count();
        // Lo más común en el chat: se fueron los primeros y llegaron otros al final.
        if hay > 8 && !l.is_empty() {
            if let Some(k) = (1..hay.min(9)).find(|k| self.0.row_data(*k).as_ref() == l.first()).filter(|_| self.0.row_data(0).as_ref() != l.first()) {
                (0..k).for_each(|_| drop(self.0.remove(0)));
            }
        }
        for (i, x) in l.iter().enumerate() {
            match self.0.row_data(i) {
                None => self.0.push(x.clone()),
                Some(y) if y != *x => self.0.set_row_data(i, x.clone()),
                _ => {}
            }
        }
        while self.0.row_count() > l.len() {
            self.0.remove(self.0.row_count() - 1);
        }
    }
}
#[derive(Default)]
struct Hoja {
    lineas: Lista<LineaUi>,
    celdas: Vec<Rc<VecModel<CeldaUi>>>,
}
impl Hoja {
    fn poner(&mut self, l: &[Linea]) {
        self.celdas.truncate(l.len());
        let mut v = vec![];
        for (i, x) in l.iter().enumerate() {
            let cs: Vec<CeldaUi> = x.celdas.iter().map(celda).collect();
            let igual = self.celdas.get(i).is_some_and(|m| m.row_count() == cs.len() && m.iter().zip(&cs).all(|(a, b)| a.clase == b.clase));
            if igual {
                let m = &self.celdas[i];
                for (j, c) in cs.into_iter().enumerate() {
                    if m.row_data(j).as_ref() != Some(&c) {
                        m.set_row_data(j, c);
                    }
                }
            } else {
                let m = Rc::new(VecModel::from(cs));
                if i < self.celdas.len() { self.celdas[i] = m } else { self.celdas.push(m) }
            }
            v.push(LineaUi { celdas: self.celdas[i].clone().into(), sangria: x.sangria, junto: x.junto });
        }
        self.lineas.poner(v);
    }
}
fn celda(c: &Celda) -> CeldaUi {
    CeldaUi { clase: c.clase.into(), texto: s(&c.texto), valor: s(&c.valor), ayuda: s(&c.ayuda), num: c.num as f32, min: c.min as f32, max: c.max as f32, paso: c.paso as f32, si: c.si, no: c.no, ancho: c.ancho, color: c.color.map_or(Color::from_argb_u8(0, 0, 0, 0), rgb) }
}
fn s(x: &str) -> SharedString {
    x.into()
}
fn rgb(n: u32) -> Color {
    Color::from_argb_encoded(0xff000000 | n)
}

#[derive(Default)]
struct Todo {
    izquierda: Lista<PanelUi>,
    derecha: Lista<PanelUi>,
    abajo: Lista<PanelUi>,
    escenas: Lista<UnoUi>,
    fuentes: Lista<UnoUi>,
    canales: Lista<CanalUi>,
    niveles: Lista<f32>,
    destinos: Lista<DestinoUi>,
    consumo: Lista<DatoUi>,
    pestanas: Lista<BotonUi>,
    mensajes: Lista<MensajeUi>,
    sitios: Lista<BotonUi>,
    menus: Lista<SharedString>,
    lienzos: Lista<BotonUi>,
    hojas: Lista<HojaUi>,
    avisos: Lista<AvisoUi>,
    paginas: Lista<BotonUi>,
    formas: HashMap<&'static str, Hoja>,
    /// Los canales del mezclador, en el orden en que se ven.
    orden: Vec<String>,
    idioma: String,
    pregunta: bool,
    borde: (f32, f64, f64),
    encuesta: (String, String, f64),
    sorteo: (String, String),
    solo: String,
}
thread_local!(static T: RefCell<Todo> = RefCell::default());
const ZONAS: [&str; 9] = ["controles", "edicion", "actividad", "botones", "detalle", "notas", "nota-chat", "pagina", "opciones"];

pub fn preparar(v: &Ventana) {
    let d = D::get(v);
    T.with(|x| {
        let mut x = x.borrow_mut();
        x.encuesta = (String::new(), format!("{}\nNo", t("Sí")), 2.0);
        x.sorteo.0 = "!participar".into();
        for z in ZONAS {
            x.formas.insert(z, Hoja::default());
        }
        d.set_izquierda(x.izquierda.rc());
        d.set_derecha(x.derecha.rc());
        d.set_abajo(x.abajo.rc());
        d.set_escenas(x.escenas.rc());
        d.set_fuentes(x.fuentes.rc());
        d.set_canales(x.canales.rc());
        d.set_niveles(x.niveles.rc());
        d.set_destinos(x.destinos.rc());
        d.set_consumo(x.consumo.rc());
        d.set_pestanas(x.pestanas.rc());
        d.set_mensajes(x.mensajes.rc());
        d.set_sitios(x.sitios.rc());
        d.set_controles(x.formas["controles"].lineas.rc());
        d.set_edicion(x.formas["edicion"].lineas.rc());
        d.set_actividad(x.formas["actividad"].lineas.rc());
        d.set_botones(x.formas["botones"].lineas.rc());
        d.set_detalle(x.formas["detalle"].lineas.rc());
        d.set_notas_destinos(x.formas["notas"].lineas.rc());
        d.set_nota_chat(x.formas["nota-chat"].lineas.rc());
        v.set_forma(x.formas["pagina"].lineas.rc());
        v.set_menus(x.menus.rc());
        v.set_lienzos(x.lienzos.rc());
        v.set_hojas(x.hojas.rc());
        v.set_avisos(x.avisos.rc());
        v.set_paginas(x.paginas.rc());
    });
    d.on_tr(|x| t(&x).into());
    d.on_tocar(|zona, cual, valor, x, y| {
        let k = ventana::escala();
        let en = ((x * k) as i32, (y * k) as i32);
        let (zona, cual, valor) = (zona.to_string(), cual.to_string(), valor.to_string());
        con(move |a| tocar(a, &zona, &cual, &valor, en));
    });
    d.on_borde(|lado, n, x, empieza, largo| {
        let lado = lado.to_string();
        con(move |a| borde(a, &lado, n, x, empieza, largo));
    });
    d.on_zona(|id, x, y, w, h| {
        let k = ventana::escala();
        let z = [x, y, w, h].map(|v| (v * k).round() as i32);
        let id = id.to_string();
        crate::estado::solo(move |a| {
            a.vista.zonas.insert(id, z);
            a.pedir_vistas();
        });
    });
    d.on_tecla(tecla);
}
/// Los medidores van directo a la ventana.
pub fn niveles(db: &Value) {
    if ventana::minimizada() {
        return;
    }
    T.with(|x| if let Ok(x) = x.try_borrow() {
        let l = x.orden.iter().map(|id| (1.0 + db[id].as_f64().unwrap_or(-60.0) / 60.0).clamp(0.0, 1.0) as f32);
        // Un paso por píxel, más o menos: mover menos que eso gasta y no se ve.
        x.niveles.poner(l.map(|v| (v * 200.0).round() / 200.0).collect());
    });
}
fn tecla(k: SharedString, ctrl: bool, shift: bool, _alt: bool, _: bool) -> bool {
    use slint::platform::Key;
    let es = |x: Key| k == SharedString::from(x);
    let paso = if shift { 10.0 } else { 1.0 };
    let baja = k.to_lowercase();
    let c = |x: &str| ctrl && (baja == x || x.len() == 1 && ventana::ultima_tecla() == format!("Key{}", x.to_uppercase()));
    let f: fn(&mut App) = if c("z") && !shift { |a| a.volver(false) } else if c("y") || c("z") { |a| a.volver(true) } else if c("c") { App::copiar } else if c("v") { |a| a.pegar(false) } else if c("d") { App::duplicar } else if es(Key::F11) { App::ver_completa } else if es(Key::Delete) { App::quitar } else if es(Key::Escape) {
        |a| {
            a.eligiendo = false;
            a.elegidos.clear();
            a.panel = None;
            a.pagina.clear();
        }
    } else {
        let Some((x, y)) = [(Key::LeftArrow, (-1.0, 0.0)), (Key::RightArrow, (1.0, 0.0)), (Key::UpArrow, (0.0, -1.0)), (Key::DownArrow, (0.0, 1.0))].into_iter().find(|q| es(q.0)).map(|q| q.1) else { return false };
        con(move |a| if !a.elegidos.is_empty() { a.empujar(x * paso, y * paso) });
        return true;
    };
    con(f);
    true
}
/// Bordes que se arrastran: el tamaño de un lado, o el reparto entre dos paneles vecinos.
fn borde(a: &mut App, lado: &str, n: i32, x: f32, empieza: bool, largo: f32) {
    let ui = &a.doc["interfaz"];
    let ids: Vec<String> = ui["paneles"].l(lado).iter().filter_map(|x| x.as_str().map(String::from)).collect();
    let par = (n > 0).then(|| (ids.get(n as usize - 1).cloned(), ids.get(n as usize).cloned()));
    if empieza {
        let b = match &par {
            Some((Some(p), Some(q))) => (x, peso(a, p), peso(a, q)),
            _ => (x, ui["medidas"].n(lado), 0.0),
        };
        return T.with(|t| t.borrow_mut().borde = b);
    }
    let (x0, p0, q0) = T.with(|t| t.borrow().borde);
    let d = (x - x0) as f64;
    match par {
        Some((Some(p), Some(q))) => {
            let suma: f64 = ids.iter().map(|i| peso(a, i)).sum();
            let corre = d / largo.max(1.0) as f64 * suma;
            let v = (p0 + corre).clamp(0.15 * (p0 + q0), 0.85 * (p0 + q0));
            a.ajuste(|d| {
                d["interfaz"]["anchos"][p] = json!(v);
                d["interfaz"]["anchos"][q] = json!(p0 + q0 - v);
            });
        }
        _ => {
            let (w, h) = ventana::con_ventana(|v| { let s = v.window().size().to_logical(v.window().scale_factor()); (s.width as f64, s.height as f64) }).unwrap_or((1240.0, 780.0));
            let v = if lado == "izquierda" { p0 + d } else { p0 - d }.clamp(if lado == "abajo" { 130.0 } else { 190.0 }, if lado == "abajo" { h } else { w } * 0.6);
            a.ajuste(|x| x["interfaz"]["medidas"][lado] = json!(v.round()));
        }
    }
}
fn peso(a: &App, id: &str) -> f64 {
    a.doc["interfaz"]["anchos"][id].as_f64().filter(|x| *x > 0.0).unwrap_or(match id {
        "chat" => 2.0,
        "propiedades" => 3.0,
        "actividad" if !a.creando.is_empty() => 3.0,
        "actividad" if a.social["encuesta"].is_object() || a.social["sorteo"].is_object() => 2.0,
        _ => 1.0,
    })
}

// ---- Lo que se toca
fn tocar(a: &mut App, zona: &str, cual: &str, valor: &str, en: (i32, i32)) {
    if !matches!(zona, "pregunta" | "opciones") && !escribe(a, zona, cual) {
        ventana::con_ventana(|v| v.invoke_soltar_teclado());
    }
    // Al terminar de cambiar un nombre, los atajos vuelven a ser de la ventana.
    if matches!(zona, "escenas" | "fuentes") && (valor == "listo" || valor.starts_with("nombre:")) {
        ventana::con_ventana(|v| v.invoke_soltar_teclado());
    }
    if let Some(z) = ZONAS.iter().find(|z| **z == zona && zona != "opciones") {
        let valor = if a.formas.zonas.get(z).is_some_and(|_| clase_de(a, z, cual) == "tecla") { match atajo(valor) { Some(v) => v, None => return } } else { valor.into() };
        return formas::tocar(a, z, cual, &valor, en);
    }
    match zona {
        "menus" => menus::de_barra(a, cual.parse().unwrap_or(0), en),
        "lienzo" => a.alternar_lienzo(cual),
        "barra" => match cual {
            "deshacer" => a.volver(false),
            "rehacer" => a.volver(true),
            "parte" => a.eligiendo = !a.eligiendo,
            "ver" => menus::ver(a, en),
            "ajustes" => a.pagina = "general".into(),
            "aire" => a.pasar_al_aire(),
            "actualizar" => {
                a.bajando = Some(0.0);
                a.pedir("actualizar", json!({}), |a, r| {
                    a.bajando = None;
                    if let Err(e) = r { a.avisar(e, true) }
                });
            }
            _ => {}
        },
        "pestana" => if let Some(p) = &mut a.panel { p.clase = cual.into() } else { a.panel = Some(crate::estado::Panel { clase: cual.into(), id: a.elegido().map_or("", |e| e.s("fuente")).into() }) },
        "panel" if valor == "lleva" => soltar_panel(a, cual, en),
        "panel" => menus::panel(a, cual, en),
        "aviso" => {
            let f = a.avisos.iter().find(|x| x.id == cual && valor == "hacer").and_then(|x| x.accion.as_ref().map(|x| x.1.clone()));
            a.avisos.retain(|x| x.id != cual);
            if let Some(f) = f { f(a) }
        }
        "pregunta" => {
            let Some(p) = a.pregunta.clone() else { return };
            if valor == "no" {
                return a.pregunta = None;
            }
            let v = if p.opciones.is_empty() { cual.to_string() } else { p.valor.clone().unwrap_or_default() };
            let e = (p.f)(a, &v);
            if let Some(q) = a.pregunta.as_mut().filter(|q| Rc::ptr_eq(&q.f, &p.f)) {
                match e {
                    Some(e) => q.error = e,
                    None => a.pregunta = None,
                }
            }
        }
        "opciones" => if let Some(p) = &a.pregunta {
            menus::abrir(p.opciones.iter().map(|o| { let q = o.clone(); menus::i(o.to_uppercase(), move |a| if let Some(p) = &mut a.pregunta { p.valor = Some(q.clone()) }).marca(p.valor.as_ref() == Some(o)) }).collect(), en)
        },
        "escenas" => escenas(a, cual, valor, en),
        "fuentes" => fuentes(a, cual, valor, en),
        "mezclador" => match valor.split_once(':').unwrap_or((valor, "")) {
            ("mas", _) => menus::agregar_sonido(a, en),
            ("menu", _) => menus::sonido(a, cual, en),
            ("mudo", _) => a.a_fuente("", cual, |f| f["audio"]["mudo"] = (!f["audio"].si("mudo")).into()),
            ("vol", v) => {
                let b: f64 = v.parse().unwrap_or(1.0);
                let v = if b <= 0.0 { 0.0 } else { (10f64.powf((b - 1.0) * 3.0) * 1e4).round() / 1e4 };
                a.a_fuente(&format!("vol{cual}"), cual, |f| f["audio"]["volumen"] = num(v));
            }
            _ => {}
        },
        "destinos" => match valor {
            "mas" => menus::agregar_destino(en),
            "menu" => menus::destino(a, cual, en),
            "on" => a.ajuste(|d| drop(por_id_mut(lista(d, "destinos"), cual).map(|x| x["on"] = (!x.si("on")).into()))),
            "ya" => a.accion("destino", json!({ "id": cual })),
            _ => a.abrir_panel("destino", cual),
        },
        "sitio" => T.with(|t| { let mut t = t.borrow_mut(); t.solo = if t.solo == cual { String::new() } else { cual.into() } }),
        "mensaje" => mensaje(a, cual, en),
        "chat" => match valor {
            "bot" => {
                if a.doc["chat"]["bot"].si("leer") {
                    a.centro("callar", json!({}));
                }
                a.ajuste(|d| d["chat"]["bot"]["leer"] = (!d["chat"]["bot"].si("leer")).into());
            }
            "limpiar" => a.centro("limpiar", json!({})),
            "ajustes" => a.pagina = "chat".into(),
            "responder" => {
                let l = canales(a);
                let manda = |c: &Value| { let d = json!({ "site": c["sitio"], "name": c["nombre"] }); move |a: &mut App| a.mandar("responder_chat", d.clone()) };
                if l.len() == 1 { manda(&l[0])(a) } else { menus::abrir(l.iter().map(|c| menus::i(sitio_chat(c.s("sitio")).0, manda(c))).collect(), en) }
            }
            _ => {}
        },
        "ir-pagina" => a.pagina = cual.into(),
        _ => {}
    }
}
fn clase_de(a: &App, zona: &str, donde: &str) -> &'static str {
    let n = |x: &str| x.parse::<usize>().unwrap_or(usize::MAX);
    donde.split_once('|').and_then(|(i, j)| a.formas.zonas.get(zona)?.get(n(i))?.celdas.get(n(j))).map_or("", |c| c.clase)
}
/// Si lo tocado es un lugar donde se escribe, que conserva el teclado.
fn escribe(a: &App, zona: &str, donde: &str) -> bool {
    matches!(clase_de(a, zona, donde), "entrada" | "largo" | "clave" | "tecla" | "color") || matches!(zona, "escenas" | "fuentes") && !a.nombrando.is_empty()
}
/// «ca|x» (Ctrl, Alt y la tecla) como lo guarda la app: «Control+Alt+KeyX». Vacío es borrar; nada, que falta la tecla.
fn atajo(v: &str) -> Option<String> {
    let (m, k) = v.split_once('|')?;
    let mods: Vec<&str> = [('c', "Control"), ('a', "Alt"), ('s', "Shift"), ('m', "Super")].iter().filter(|x| m.contains(x.0)).map(|x| x.1).collect();
    let k = match k {
        "raton3" => "Mouse3".into(),
        "raton4" => "Mouse4".into(),
        "raton5" => "Mouse5".into(),
        _ => ventana::ultima_tecla(),
    };
    if matches!(k.as_str(), "Delete" | "Backspace") {
        return Some(String::new());
    }
    if k.is_empty() || ["Control", "Shift", "Alt", "Super", "Meta"].iter().any(|x| k.starts_with(x)) || k.starts_with("Mouse") && !cfg!(windows) {
        return None;
    }
    Some(mods.into_iter().map(String::from).chain([k]).collect::<Vec<_>>().join("+"))
}
/// Un panel tomado del título queda donde se suelta: antes o después del que está ahí.
fn soltar_panel(a: &mut App, id: &str, (x, y): (i32, i32)) {
    if a.ui("fijos") {
        return;
    }
    let p = a.doc["interfaz"]["paneles"].clone();
    for lado in ["izquierda", "derecha", "abajo"] {
        let l: Vec<&str> = p.l(lado).iter().filter_map(Value::as_str).collect();
        for (i, q) in l.iter().enumerate() {
            let Some([zx, zy, w, h]) = a.vista.zonas.get(&format!("panel:{q}")).copied() else { continue };
            if x < zx || y < zy || x > zx + w || y > zy + h {
                continue;
            }
            let despues = if lado == "abajo" { x > zx + w / 2 } else { y > zy + h / 2 };
            let antes = if despues { l.get(i + 1).copied().unwrap_or("") } else { q };
            if *q != id && antes != id {
                a.mover_panel(id, lado, antes);
            }
            return;
        }
    }
    // Un lado sin paneles también recibe: se suelta contra el borde.
    let (w, h) = ventana::con_ventana(|v| (v.window().size().width as i32, v.window().size().height as i32)).unwrap_or_default();
    let orilla = (70.0 * ventana::escala()) as i32;
    for (lado, si) in [("izquierda", x < orilla), ("derecha", x > w - orilla), ("abajo", y > h - orilla)] {
        if si && p.l(lado).is_empty() {
            return a.mover_panel(id, lado, "");
        }
    }
}
/// Cambia de lugar una fila arrastrada: `n` filas hacia abajo, o hacia arriba si es negativo.
fn llevar(ids: &[String], id: &str, n: &str) -> Option<String> {
    let i = ids.iter().position(|x| x == id)? as i64;
    let j = (i + n.parse::<f64>().ok()? as i64).clamp(0, ids.len() as i64 - 1);
    (i != j).then(|| ids[j as usize].clone())
}
fn mover_en(l: &mut Vec<Value>, id: &str, otro: &str) {
    if let (Some(i), Some(j)) = (l.iter().position(|x| x["id"] == id), l.iter().position(|x| x["id"] == otro)) {
        let x = l.remove(i);
        l.insert(j, x);
    }
}
fn escenas(a: &mut App, id: &str, valor: &str, en: (i32, i32)) {
    let vista = a.escena_vista().s("id").to_string();
    match valor.split_once(':').unwrap_or((valor, "")) {
        ("mas", _) => a.agregar_escena(),
        ("menos", _) => a.quitar_escena(&vista),
        ("menu", _) => menus::escena(a, if id.is_empty() { &vista } else { id }, en),
        ("doble", _) => a.nombrando = id.into(),
        ("nombre", n) => if !n.trim().is_empty() { a.cambio(|d| drop(por_id_mut(lista(d, "escenas"), id).map(|e| e["nombre"] = n.trim().into()))) },
        ("listo", _) => a.nombrando.clear(),
        ("lleva", n) => {
            let l: Vec<String> = a.escenas_de(&a.lienzo).iter().filter(|e| !e.si("esGrupo")).map(|e| e.s("id").into()).collect();
            if let Some(otro) = llevar(&l, id, n) {
                a.cambio(|d| mover_en(lista(d, "escenas"), id, &otro));
            }
        }
        // El doble clic empieza con dos clics: el primero ya cambió de escena.
        _ => if a.nombrando != id && vista != id { a.nombrando.clear(); a.ir_a(id) },
    }
}
fn fuentes(a: &mut App, id: &str, valor: &str, en: (i32, i32)) {
    let l: Vec<Value> = a.escena_vista().l("elementos").iter().rev().cloned().collect();
    let uno = por_id(&l, id).cloned().unwrap_or(Value::Null);
    let cambia = |a: &mut App, k: &'static str, v: Value| {
        let (esc, id) = (a.escena_vista().s("id").to_string(), id.to_string());
        a.cambio(|d| if let Some(x) = por_id_mut(lista(d, "escenas"), &esc).and_then(|e| por_id_mut(lista(e, "elementos"), &id)) { x[k] = v });
    };
    match valor.split_once(':').unwrap_or((valor, "")) {
        ("mas", _) => menus::agregar(a, en),
        ("menos", _) => a.quitar(),
        ("sube", _) => a.subir(1),
        ("baja", _) => a.subir(-1),
        ("nombrar", _) => a.nombrando = a.elegidos.first().cloned().unwrap_or_default(),
        ("menu", _) => {
            if !id.is_empty() && !a.elegidos.iter().any(|x| x == id) {
                a.elegidos = vec![id.into()];
            }
            menus::elemento(a, en);
        }
        ("lleva", n) => {
            let ids: Vec<String> = l.iter().map(|x| x.s("id").into()).collect();
            if let Some(otro) = llevar(&ids, id, n) {
                a.en_escena("", |l, _| mover_en(l, id, &otro));
            }
        }
        ("i1", _) => cambia(a, "on", (!uno.on()).into()),
        ("i2", _) => cambia(a, "fijo", (!uno.si("fijo")).into()),
        ("doble", _) => {
            let f = uno.s("fuente");
            if a.fuente(f).is_some() { a.abrir_panel("propiedades", f) } else { a.abrir_panel("posicion", "") }
        }
        ("listo", _) => a.nombrando.clear(),
        ("nombre", n) => {
            // Las partes de una misma pantalla tienen nombre propio; el resto comparte el de la fuente.
            let (n, f) = (n.trim(), uno.s("fuente").to_string());
            if n.is_empty() {
                return;
            }
            let propio = !uno.s("nombre").is_empty() || a.fuente(&f).is_none() || a.doc.l("escenas").iter().any(|e| e.l("elementos").iter().filter(|x| x["fuente"] == f.as_str()).count() > 1);
            if propio { cambia(a, "nombre", n.into()) } else { a.a_fuente("", &f, |x| x["nombre"] = n.into()) }
        }
        ("ctrl", _) => if a.elegidos.iter().any(|x| x == id) { a.elegidos.retain(|x| x != id) } else { a.elegidos.push(id.into()) },
        (q, _) => {
            a.nombrando.clear();
            let donde = |id: &str| l.iter().position(|x| x["id"] == id);
            a.elegidos = match (q, a.elegidos.first().and_then(|x| donde(x)), donde(id)) {
                ("shift", Some(i), Some(j)) => l[i.min(j)..=i.max(j)].iter().map(|x| x.s("id").to_string()).collect(),
                _ => vec![id.into()],
            };
            let f = uno.s("fuente");
            if a.fuente(f).is_some() {
                if let Some(p) = a.panel.as_mut().filter(|p| p.clase != "posicion") {
                    if p.clase == "destino" { p.clase = "propiedades".into() }
                    p.id = f.into();
                }
            }
        }
    }
}
fn mensaje(a: &mut App, id: &str, en: (i32, i32)) {
    let Some(m) = a.mensajes.iter().find(|m| m["id"] == id || m["id"].to_string() == id).cloned() else { return };
    let (u, linea) = (m.s("user").to_string(), format!("{}: {}", m.s("user"), m.s("text")));
    let (mid, l2, u2) = (m["id"].clone(), linea.clone(), u.clone());
    menus::abrir(vec![
        menus::it("Quitar este mensaje", move |a| a.centro("quitar", json!({ "id": mid }))),
        menus::i(tf("Que el bot no lea a {0}", &[&u]), move |a| a.ajuste(|d| {
            let b = &mut d["chat"]["bot"]["ignorar"];
            *b = [b.as_str().unwrap_or(""), &u2].iter().filter(|x| !x.is_empty()).copied().collect::<Vec<_>>().join(", ").into();
        })),
        menus::it("Leer en voz alta", move |a| a.centro("voz", json!({ "texto": linea }))),
        menus::it("Copiar", move |_| ventana::al_portapapeles(&l2)),
    ], en);
}
/// Nombre y color de cada chat.
fn sitio_chat(k: &str) -> (&'static str, u32) {
    match k.to_lowercase().as_str() {
        "twitch" => ("Twitch", 0xa970ff),
        "kick" => ("Kick", 0x3fc411),
        "youtube" => ("YouTube", 0xff4e45),
        "tiktok" => ("TikTok", 0x12b8b2),
        "facebook" => ("Facebook", 0x4a90ff),
        _ => ("", 0x93a599),
    }
}
fn canales(a: &App) -> Vec<Value> {
    a.doc["chat"].l("canales").iter().filter(|c| c.si("on") && !c.s("nombre").is_empty()).cloned().collect()
}
pub fn abrir_pregunta(_: &App) {
    T.with(|x| x.borrow_mut().pregunta = true);
}

// ---- Lo que se ve
pub fn reloj(a: &App) {
    let desde = a.salidas.values().filter_map(|x| x["desde"].as_i64()).min();
    let r = desde.map_or(String::new(), |d| { let s = (ahora_ms() - d).max(0) / 1000; format!("{:02}:{:02}:{:02}", s / 3600, s / 60 % 60, s % 60) });
    ventana::con_ventana(|v| v.set_reloj(r.into()));
}
pub fn pintar(a: &mut App) {
    if a.doc.is_null() {
        return;
    }
    let mut hojas: Vec<(&'static str, Forma)> = vec![];
    let ve = |a: &App, id: &str| a.pagina.is_empty() && !a.oculto(id);
    if a.pagina.is_empty() {
        if ve(a, "controles") { hojas.push(("controles", controles(a))) }
        if ve(a, "propiedades") { hojas.push(("edicion", edicion(a))) }
        if ve(a, "actividad") { hojas.push(("actividad", actividad(a))) }
        if ve(a, "botones") { hojas.push(("botones", botones(a))) }
        if ve(a, "estadisticas") { hojas.push(("detalle", detalle(a))) }
        if ve(a, "destinos") { hojas.push(("notas", notas(a))) }
        if ve(a, "chat") { hojas.push(("nota-chat", nota_chat(a))) }
        hojas.push(("pagina", Forma::default()));
    } else {
        hojas.push(("pagina", ajustes::pagina(a)));
    }
    if a.nombrando.is_empty() == false && !a.doc.l("escenas").iter().any(|e| e["id"] == a.nombrando || e.l("elementos").iter().any(|x| x["id"] == a.nombrando)) {
        a.nombrando.clear();
    }
    T.with(|x| {
        let mut x = x.borrow_mut();
        for (z, f) in hojas {
            x.formas.get_mut(z).unwrap().poner(&f.lineas);
            a.formas.zonas.insert(z, f.lineas);
        }
        ventana::con_ventana(|v| mostrar(a, &mut x, v));
    });
    reloj(a);
    a.pedir_vistas();
}
fn mostrar(a: &App, x: &mut Todo, v: &Ventana) {
    let (d, ui) = (D::get(v), &a.doc["interfaz"]);
    C::get(v).set_dia(ui["tema"] == "claro");
    ventana::aumentar(ui.n("escala") as f32);
    if x.idioma != ui.s("idioma") {
        x.idioma = ui.s("idioma").into();
        d.set_idioma(d.get_idioma() + 1);
    }
    let paneles = |lado: &str| ui["paneles"].l(lado).iter().filter_map(Value::as_str).filter_map(|id| {
        let n = menus::PANELES.iter().find(|p| p.0 == id)?.1;
        // Sin nada elegido, la edición deja su lugar al chat.
        let corto = id == "propiedades" && lado != "abajo" && a.panel.is_none();
        Some(PanelUi { id: id.into(), nombre: t(n).into(), peso: peso(a, id) as f32, corto })
    }).collect::<Vec<_>>();
    x.izquierda.poner(paneles("izquierda"));
    x.derecha.poner(paneles("derecha"));
    x.abajo.poner(paneles("abajo"));
    d.set_ancho_izquierda(ui["medidas"].n("izquierda") as f32);
    d.set_ancho_derecha(ui["medidas"].n("derecha") as f32);
    d.set_alto_abajo(ui["medidas"].n("abajo") as f32);
    d.set_listo(a.listo);

    // La barra de arriba
    x.menus.poner(menus::BARRA.iter().map(|m| t(m).into()).collect());
    v.set_perfil(format!("{} · {}", a.doc.s("perfil"), a.doc.s("coleccion")).into());
    x.lienzos.poner(a.doc.l("lienzos").iter().map(|l| {
        let (w, h) = (como_num(l.n("w")), como_num(l.n("h")));
        BotonUi { id: s(l.s("id")), texto: s(l.s("nombre")), ayuda: if l.on() { format!("{w}×{h}") } else { tf("Encender {0} ({1}×{2})", &[l.s("nombre"), &w, &h]) }.into(), si: l.on(), no: false }
    }).collect());
    let estudio = a.ui("estudio");
    let hojas = a.hojas();
    let varias = hojas.len() > 1;
    x.hojas.poner(hojas.iter().map(|h| HojaUi {
        id: s(&h.id),
        nombre: match h.modo { "previa" => t("Previa"), "programa" => t("En el aire"), _ if varias => h.lienzo.s("nombre").into(), _ => String::new() }.into(),
        si: h.lienzo["id"] == a.lienzo.as_str(),
        vivo: h.modo == "programa",
        peso: (h.lienzo.n("w") / h.lienzo.n("h").max(1.0)) as f32,
    }).collect());
    v.set_estudio(estudio);
    v.set_deshace(!a.atras.is_empty());
    v.set_rehace(!a.adelante.is_empty());
    v.set_eligiendo(a.eligiendo);
    v.set_caido(if a.caido.is_empty() && !a.listo { t("Abriendo el motor de video…").into() } else { s(&a.caido) });
    v.set_version_nueva(a.nueva.as_ref().map_or(String::new(), |n| a.bajando.map_or_else(|| tf("Actualizar a la {0}", &[n.s("version")]), |p| tf("Descargando {0} %", &[&format!("{:.0}", p * 100.0)]))).into());
    v.set_puede_actualizar(a.bajando.is_none() && !a.en_marcha(""));
    v.set_estado(if a.convirtiendo.is_empty() { String::new() } else { tf("Creando {0}…", &[&a.convirtiendo.join(", ")]) }.into());
    let directos: Vec<&Value> = a.datos.l("salidas").iter().filter(|x| x.s("salida").starts_with("directo:") && a.salidas.contains_key(x.s("salida"))).collect();
    // Con retraso, el público todavía no ve nada: no se dice que está en vivo.
    let espera = !directos.is_empty() && directos.iter().all(|x| x.n("faltan") > 0.0 && a.salidas[x.s("salida")]["estado"] == "conectando");
    let sale = directos.iter().map(|x| x.n("faltan")).fold(f64::MAX, f64::min);
    v.set_en_vivo(if espera { tf("SALE EN {0}", &[&minutos(sale)]) } else if a.en_marcha("directo:") { t("EN VIVO") } else { String::new() }.into());
    v.set_rojo(!espera);
    v.set_rec(a.en_marcha("grabar:"));
    v.set_motor(format!("{} {:.1} % CPU · {:.0} fps", t("motor"), a.datos.n("cpu"), a.datos.n("fps")).into());

    // Paneles
    let l = a.lienzo_actual();
    let vista = a.escena_vista().s("id").to_string();
    let esc: Vec<_> = a.escenas_de(l.s("id")).into_iter().filter(|e| !e.si("esGrupo")).collect();
    d.set_varias_escenas(esc.len() > 1);
    x.escenas.poner(esc.iter().map(|e| {
        let junta = !e.s("grupo").is_empty() && a.doc.l("escenas").iter().any(|o| o["id"] != e["id"] && o["grupo"] == e["grupo"]);
        UnoUi { id: s(e.s("id")), texto: s(e.s("nombre")), si: e["id"] == vista.as_str(), vivo: estudio && e["id"] == l["escena"], edita: a.nombrando == e.s("id"), i1: if junta { "vinculo" } else { "" }.into(), ..Default::default() }
    }).collect());
    let els = a.escena_vista().l("elementos");
    x.fuentes.poner(els.iter().rev().map(|i| UnoUi {
        id: s(i.s("id")),
        texto: if i.s("nombre").is_empty() { a.nombre_de(i.s("fuente")) } else { i.s("nombre").into() }.into(),
        si: a.elegidos.iter().any(|x| i["id"] == x.as_str()),
        apagado: !i.on(),
        edita: a.nombrando == i.s("id"),
        i1: if i.on() { "ojo" } else { "ciego" }.into(),
        i2: if i.si("fijo") { "llave" } else { "abierto" }.into(),
        ..Default::default()
    }).collect());
    d.set_elegidas(!a.elegidos.is_empty());
    d.set_una(a.elegidos.len() == 1);
    d.set_nota_fuentes(if els.is_empty() { t("Esta escena está vacía. Agrega tu pantalla, un juego, la cámara o una imagen.") } else { String::new() }.into());
    let mut aire = al_aire(&a.doc);
    aire.push(&vista);
    let doble: Vec<_> = captura_doble(&a.doc, aire).iter().map(|f| f.s("nombre").to_string()).collect();
    d.set_aviso_fuentes(if doble.is_empty() { String::new() } else { tf("Estás capturando la pantalla y el juego a la vez. Eso puede dar tirones en el juego. Si no la necesitas, oculta: {0}.", &[&doble.join(", ")]) }.into());

    // El mezclador: lo general y lo que está puesto en alguna escena que se transmite.
    let mut vivas = std::collections::HashSet::new();
    recorrer(&a.doc, al_aire(&a.doc), &mut |f| drop(vivas.insert(f.to_string())));
    let suenan: Vec<_> = a.doc.l("fuentes").iter().filter(|f| suena(a, f) && (f.si("global") || vivas.contains(f.s("id")))).collect();
    x.canales.poner(suenan.iter().map(|f| {
        let v = f["audio"]["volumen"].as_f64().unwrap_or(1.0);
        let db = 20.0 * v.max(1e-9).log10();
        CanalUi { id: s(f.s("id")), texto: s(f.s("nombre")), db: if v <= 0.0 { "−∞ dB".into() } else { format!("{db:.1} dB").replace('-', "−").into() }, v: if v <= 0.0 { 0.0 } else { (1.0 + db / 60.0).max(0.0) as f32 }, mudo: f["audio"].si("mudo"), oye: f["audio"].n("escuchar") > 0.0 }
    }).collect());
    let orden: Vec<String> = suenan.iter().map(|f| f.s("id").into()).collect();
    if x.orden != orden {
        x.niveles.poner(vec![0.0; orden.len()]);
        x.orden = orden;
    }

    x.destinos.poner(a.doc.l("destinos").iter().map(|q| destino(a, q)).collect());
    x.consumo.poner(consumo(a));
    x.pestanas.poner(pestanas(a).into_iter().map(|(k, n)| BotonUi { id: k.into(), texto: t(n).into(), si: a.panel.as_ref().map_or("posicion", |p| &p.clase) == k, ..Default::default() }).collect());

    // Chat
    let activos = canales(a);
    let con = &a.social["conexiones"];
    if !activos.iter().any(|c| c["sitio"] == x.solo.as_str()) {
        x.solo.clear();
    }
    x.sitios.poner(activos.iter().map(|c| { let k = c.s("sitio"); BotonUi { id: k.into(), texto: format!("{} {}", if con[k] == "Conectado" { "●" } else { "○" }, sitio_chat(k).0).into(), ayuda: t(con[k].as_str().unwrap_or("Conectando")).into(), si: x.solo == k, no: false } }).collect());
    d.set_letra(a.doc["chat"].n("letra").max(9.0) as f32);
    d.set_bot(a.doc["chat"]["bot"].si("leer"));
    d.set_responde(!activos.is_empty());
    let solo = sitio_chat(&x.solo).0;
    let vistos: Vec<_> = a.mensajes.iter().filter(|m| x.solo.is_empty() || m["from"] == solo).collect();
    x.mensajes.poner(vistos[vistos.len().saturating_sub(100)..].iter().map(|m| MensajeUi {
        id: m["id"].as_str().map_or_else(|| m["id"].to_string(), String::from).into(),
        quien: s(m.s("user")),
        texto: if m.si("oculto") { t("mensaje ocultado por el filtro") } else { m.s("text").into() }.into(),
        sitio: s(m.s("from")),
        color: rgb(sitio_chat(m.s("from")).1),
        oculto: m.si("oculto"),
    }).collect());

    // Encima de todo
    x.avisos.poner(a.avisos.iter().map(|x| AvisoUi { id: s(&x.id), texto: s(&x.texto), mal: x.mal, accion: x.accion.as_ref().map_or("", |x| x.0.as_str()).into() }).collect());
    x.paginas.poner(ajustes::PAGINAS.iter().map(|(k, n)| BotonUi { id: (*k).into(), texto: t(n).into(), si: a.pagina == *k, ..Default::default() }).collect());
    v.set_pagina(s(&a.pagina));
    let p = a.pregunta.as_ref();
    v.set_pide(p.is_some_and(|p| p.valor.is_some()));
    v.set_valor(p.and_then(|p| p.valor.as_deref()).unwrap_or("").into());
    v.set_opcion(p.filter(|p| !p.opciones.is_empty()).and_then(|p| p.valor.as_ref()).map_or(String::new(), |v| v.to_uppercase()).into());
    v.set_si(p.map_or("", |p| p.si.as_str()).into());
    v.set_error(p.map_or("", |p| p.error.as_str()).into());
    v.set_pregunta(p.map_or("", |p| p.titulo.as_str()).into());
    if std::mem::take(&mut x.pregunta) && p.is_some() {
        v.invoke_a_la_pregunta();
    }
}
fn suena(a: &App, f: &Value) -> bool {
    a.info(f.s("tipo")).si("sonido")
}
fn destino(a: &App, q: &Value) -> DestinoUi {
    let id = format!("directo:{}", q.s("id"));
    let (sale, x) = (a.salidas.get(&id), a.dato(&id));
    let falta = !a.claves.iter().any(|c| q["id"] == c.as_str());
    let sub = match sale {
        Some(e) => {
            let est = e.s("estado");
            let f = x.n("faltan");
            if f > 0.0 && est == "conectando" {
                tf("Sale en {0}", &[&minutos(f)])
            } else if f > 0.0 && est == "deteniendo" {
                tf("Termina de salir en {0}", &[&minutos(f)])
            } else {
                let mut s = t(match est { "conectando" => "Conectando", "activa" => "En vivo", "reconectando" => "Reconectando", "deteniendo" => "Cerrando", o => o });
                if est == "activa" && !x.is_null() {
                    if x.n("retraso") > 0.0 { s += &format!(" · {}", tf("retraso {0}", &[&minutos(x.n("retraso"))])) }
                    s += &format!(" · {:.1} Mbps", x.n("kbps") / 1000.0);
                    if x.n("perdidos") > 0.0 { s += &format!(" · {}", tf("{0} perdidos", &[&como_num(x.n("perdidos"))])) }
                }
                s
            }
        }
        None => match a.fallos.get(q.s("id")) {
            Some(e) => e.clone(),
            None if q.s("url").is_empty() => t("Falta el servidor"),
            None if falta => t("Falta la clave"),
            None => por_id(a.doc.l("lienzos"), q.s("lienzo")).map_or("", |l| l.s("nombre")).into(),
        },
    };
    let mal = sale.is_none() && (a.fallos.contains_key(q.s("id")) || falta && q.s("url").starts_with("rtmp"));
    DestinoUi { id: s(q.s("id")), texto: s(q.s("nombre")), sub: sub.into(), marca: rgb(sitio_chat(q.s("sitio")).1), on: q.si("on"), sale: sale.is_some(), mal, luz: sale.map_or(0, |e| if e["estado"] == "activa" { 2 } else { 1 }) }
}
fn consumo(a: &App) -> Vec<DatoUi> {
    let (d, e) = (&a.datos, &a.equipo);
    let g = &e["grafica"];
    let cpu = d.n("cpu") + e.n("cpu_app");
    let ram = d.n("ram") + e.n("ram_app");
    let subida: f64 = d.l("salidas").iter().filter(|x| x.s("salida").starts_with("directo:")).map(|x| x.n("kbps")).sum::<f64>() / 1000.0 + 0.0;
    let fps = d.n("fps");
    let meta = a.doc.n("fps") / a.doc.n("fps_den").max(1.0);
    let dato = |n: &str, v: String, p: f64| DatoUi { n: t(n).into(), v: v.into(), p: p as f32 };
    vec![
        dato("Procesador", format!("{cpu:.1} %"), cpu / 100.0),
        dato("RAM", format!("{ram:.0} MB"), ram / e.n("ram_total").max(1.0)),
        dato("Gráfica", if g["app"].is_number() { format!("{:.0} %", g.n("app")) } else { "–".into() }, g.n("app") / 100.0),
        dato("Imágenes", format!("{fps:.0} fps"), fps / meta.max(1.0)),
        dato("Perdidas", como_num(d.n("atrasados") + d.n("saltados")), (d.n("atrasados") + d.n("saltados")) / d.n("cuadros").max(1.0) * 20.0),
        dato("Subida", format!("{subida:.1} Mbps"), subida / 50.0),
    ]
}
fn detalle(a: &App) -> Forma {
    let (d, e, mut f) = (&a.datos, &a.equipo, Forma::default());
    let g = &e["grafica"];
    let mut l = |n: String, x: String, y: String| {
        let mut v = vec![tenue(n).ancho(0.0), c("cifra").t(x).ancho(62.0)];
        v.push(c("cifra").t(y).ancho(66.0));
        f.junto(v);
    };
    let atrasa = if d.n("cuadros") > 0.0 { d.n("atrasados") / d.n("cuadros") * 100.0 } else { 0.0 };
    l(t("Motor de video"), format!("{:.1} %", d.n("cpu")), format!("{:.0} MB", d.n("ram")));
    l(t("Ventana y chats"), format!("{:.1} %", e.n("cpu_app")), format!("{:.0} MB", e.n("ram_app")));
    l(t("Todo el equipo"), format!("{:.0} %", e.n("cpu")), format!("{:.1} GB", e.n("ram") / 1024.0));
    if g.is_object() {
        l(t("Tarjeta gráfica"), format!("{:.0} %", g.n("total")), format!("{:.0} MB", g.n("vram")));
        if g["app"].is_number() { l(t("Lo que usa esta app"), format!("{:.1} %", g.n("app")), format!("{:.0} MB", g.n("vram_app"))) }
        if g["video"].is_number() { l(t("Codificador de la tarjeta"), String::new(), format!("{:.0} %", g.n("video"))) }
        if g["temp"].is_number() { l(t("Temperatura de la gráfica"), String::new(), format!("{:.0} °C", g.n("temp"))) }
    }
    l(t("Imagen"), format!("{:.0} fps", d.n("fps")), format!("{:.1} ms", d.n("ms")));
    l(t("Cuadros atrasados"), como_num(d.n("atrasados")), format!("{atrasa:.1} %"));
    l(t("Saltados al codificar"), String::new(), como_num(d.n("saltados")));
    l(t("Vista previa"), String::new(), format!("{:.0} fps", d.n("previa")));
    l(t("Disco libre"), String::new(), e["libre_gb"].as_f64().map_or(String::new(), |x| format!("{x:.0} GB")));
    for x in d.l("salidas") {
        l(a.nombre_salida(x.s("salida")), format!("{:.1} Mbps", x.n("kbps") / 1000.0), tf("{0} perdidos", &[&como_num(x.n("perdidos"))]));
    }
    let u = &e["ultimo"];
    if u.is_object() {
        l(t("Último video o directo"), format!("{:.1} %", u.n("cpu")), format!("{:.0} MB", u.n("ram")));
        if u["temp_max"].is_number() { l(t("Gráfica: uso y máxima"), format!("{:.0} %", u.n("grafica")), format!("{:.0} °C", u.n("temp_max"))) }
    }
    let s = d.l("salidas");
    if s.iter().any(|x| x.n("perdidos") > 0.0 && x.n("congestion") > 0.3) {
        f.aviso("Tu internet no alcanza a subir todo. Baja el bitrate o quita un destino.");
    } else if atrasa > 2.0 {
        f.aviso("A la tarjeta gráfica le falta tiempo para armar la imagen. Limita los fps del juego o quita fuentes.");
    } else if d.n("saltados") > 30.0 {
        f.aviso("El codificador va atrasado. Elige «Gastar lo mínimo» en Ajustes, Salida.");
    } else if let Some(x) = e["libre_gb"].as_f64().filter(|x| *x < 10.0) {
        f.aviso(tf("Quedan solo {0} GB en el disco de grabaciones.", &[&format!("{x:.1}")]));
    }
    f
}
fn controles(a: &App) -> Forma {
    let mut f = Forma::default();
    let (vivo, graba, repite) = (a.en_marcha("directo:"), a.en_marcha("grabar:"), a.en_marcha("repeticion:"));
    let pausada = a.salidas.iter().any(|(k, x)| k.starts_with("grabar:") && x["estado"] == "pausada");
    let retraso = a.datos.l("salidas").iter().any(|x| x.s("salida").starts_with("directo:") && a.salidas.contains_key(x.s("salida")) && x.n("retraso") > 0.0);
    // Ya se pidió terminar y el retraso sigue enviando lo que falta.
    let cerrando = vivo && a.salidas.iter().all(|(k, x)| !k.starts_with("directo:") || x["estado"] == "deteniendo");
    let grande = |clase, texto: &str, alto: f64, f: fn(&mut App)| Celda { max: alto, ..c(clase).t(t(texto)).al(f) }.no(!a.listo);
    let ancha = |x: Celda| Celda { min: 1.0, ..x };
    let n = if a.seguro == "directo" { if vivo { "Pulsa otra vez para detener" } else { "Pulsa otra vez para salir en vivo" } } else if cerrando && retraso { "Enviando lo que falta" } else if vivo { "Detener transmisión" } else { "Transmitir" };
    f.fila(vec![ancha(grande(if vivo { "rojo" } else { "principal" }, n, 42.0, |a| {
        let vivo = a.en_marcha("directo:");
        let pide = a.ui(if vivo { "confirmar" } else { "confirmar_inicio" });
        a.pedir_dos("directo", pide, move |a| a.accion("transmitir", json!({ "on": !vivo })));
    })).no(cerrando)]);
    if vivo && retraso {
        f.fila(vec![ancha(grande("boton", if a.seguro == "cortar" { "Pulsa otra vez para cortar" } else { "Cortar ya, sin enviar lo que falta" }, 34.0, |a| a.pedir_dos("cortar", true, |a| a.accion("transmitir", json!({ "on": false, "ya": true }))))).ayuda(t("Corta en el momento y descarta lo que el público todavía no vio."))]);
    }
    let mut l = vec![ancha(grande(if graba { "rojo" } else { "boton" }, if a.seguro == "grabar" { "Pulsa otra vez para detener" } else if graba { "Detener grabación" } else { "Grabar" }, 38.0, |a| {
        let g = a.en_marcha("grabar:");
        let pide = g && a.ui("confirmar_grabar");
        a.pedir_dos("grabar", pide, move |a| a.accion("grabar", json!({ "on": !g })));
    })).v(if graba { "" } else { "grabar" })];
    if graba {
        l.push(Celda { max: 38.0, ..c("boton").v(if pausada { "grabar" } else { "pausa" }).ayuda(t(if pausada { "Seguir grabando" } else { "Pausar grabación" })).ancho(42.0).al(move |a| a.accion("pausar", json!({ "on": !pausada }))) });
    }
    f.fila(l);
    let mut l = vec![ancha(grande("boton", if repite { "Apagar repetición" } else { "Repetición instantánea" }, 38.0, |a| { let r = a.en_marcha("repeticion:"); a.accion("repeticion", json!({ "on": !r })) })).v(if repite { "" } else { "repetir" }).si(repite)];
    if repite {
        l.push(grande("principal", "Guardar", 38.0, |a| a.accion("guardar_repeticion", json!({}))));
    }
    f.fila(l);
    let estudio = a.ui("estudio");
    f.fila(vec![
        ancha(Celda { max: 38.0, ..boton(if estudio { "Salir del modo estudio" } else { "Modo estudio" }, move |a| a.ajuste(|d| d["interfaz"]["estudio"] = (!estudio).into())) }).si(estudio),
        Celda { max: 38.0, ..c("boton").v("foto").ayuda(t("Tomar una foto")).ancho(42.0).al(|a| {
            let l = a.lienzo.clone();
            a.pedir("accion", json!({ "nombre": "foto", "datos": { "lienzo": l } }), |a, r| match r {
                Ok(f) => if let Some(f) = f.as_str() { a.avisar(tf("Foto guardada en {0}", &[f]), false) },
                Err(e) => a.avisar(e, true),
            });
        }) }.no(!a.listo),
    ]);
    let tr = &a.doc["transicion"];
    f.fila(vec![desplegable(tr.s("tipo"), a.tipos.l("transiciones").iter().map(|x| (x.s("tipo").into(), x.s("nombre").into())).collect(), |a, v| a.ajuste(|d| d["transicion"]["tipo"] = v.into())), numero(tr.n("ms"), 50.0, 10000.0, 300.0, |a, x| a.ajuste(|d| d["transicion"]["ms"] = num(x.round()))).ancho(58.0), tenue("ms").ancho(22.0)]);
    f
}
fn notas(a: &App) -> Forma {
    let (mut f, d) = (Forma::default(), &a.doc);
    let l = d.l("destinos");
    let on: Vec<_> = l.iter().filter(|x| x.si("on")).collect();
    if l.is_empty() {
        f.nota("Agrega Twitch, YouTube, Kick, TikTok o cualquier servidor. Puedes transmitir a todos a la vez.");
    }
    for x in on.iter().filter(|x| a.cortes.get(x.s("id")).is_some_and(|n| *n >= 3)) {
        f.aviso(tf("{0} acepta la conexión y la corta enseguida. Revisa que la clave sea la actual y que no estés transmitiendo con otro programa.", &[x.s("nombre")]));
    }
    let codec = d["salida"].s("codec");
    let otro: Vec<_> = on.iter().filter(|x| codec_para(x, codec) != codec).map(|x| x.s("nombre")).collect();
    if !otro.is_empty() && !a.en_marcha("") {
        f.aviso(tf("Salen en H.264, el recomendado, y no en {1}: {0}.", &[&otro.join(", "), &codec.to_uppercase()])).fila(vec![boton("Usar H.264 en todo", App::usar_h264)]);
    }
    if on.len() > 1 {
        let subida = on.iter().map(|x| kbps_de(d, x) + d["salida"].n("audio")).sum::<f64>() * 1.1 / 1000.0;
        // Iguales lienzo, códec y bitrate = la misma compresión.
        let n = on.iter().map(|x| format!("{}{}{}", x.s("lienzo"), kbps_de(d, x), codec_para(x, codec))).collect::<std::collections::HashSet<_>>().len();
        f.nota(format!("{} {}", tf("Necesitas unos {0} Mbps de subida.", &[&format!("{subida:.0}")]), if n == 1 { t("El video se comprime una sola vez para todos.") } else { tf("El video se comprime {0} veces.", &[&n.to_string()]) }));
    }
    let ram = espacio_retraso(d).0;
    if ram > 500.0 {
        f.aviso(tf("El retraso usará cerca de {0} MB de RAM. Si tu equipo tiene poca, baja el retraso o usa menos destinos.", &[&format!("{ram:.0}")]));
    }
    if on.len() > PROBADOS {
        f.aviso(tf("La app está probada con {0} destinos a la vez. Con más, revisa que tu internet alcance.", &[&PROBADOS.to_string()]));
    }
    let ajeno: Vec<_> = chat_ajeno(d).iter().map(|x| x.s("nombre").to_string()).collect();
    if !ajeno.is_empty() {
        f.aviso(tf("Twitch no permite mostrar en su directo el chat de otras plataformas. Revisa: {0}.", &[&ajeno.join(", ")]));
    }
    let hay = |l: &[&str]| on.iter().any(|x| l.contains(&x.s("sitio")));
    if hay(&["Kick"]) && hay(&["Twitch", "YouTube", "Facebook"]) {
        f.nota("Si estás en el programa de socios de Kick (KPP), activa «Multistreaming» en tu panel de Kick al empezar. Solo aparece cuando ya estás en vivo.");
    }
    f
}
fn nota_chat(a: &App) -> Forma {
    let (mut f, l, con) = (Forma::default(), canales(a), &a.social["conexiones"]);
    for c in &l {
        let e = con[c.s("sitio")].as_str().unwrap_or("Conectando");
        if matches!(e, "Conectado" | "Conectando") {
            continue;
        }
        let s = format!("{}: {}", sitio_chat(c.s("sitio")).0, t(e));
        if e.contains("no está en vivo") { f.nota(s); } else { f.aviso(s); }
        if e.contains("Pulsa Abrir") {
            let d = json!({ "site": c["sitio"], "name": c["nombre"], "ver": true });
            f.fila(vec![boton("Abrir", move |a| a.mandar("open_chat", d.clone()))]);
        }
    }
    if a.mensajes.is_empty() {
        let listos: Vec<_> = l.iter().filter(|c| con[c.s("sitio")] == "Conectado").map(|c| sitio_chat(c.s("sitio")).0).collect();
        if !listos.is_empty() {
            f.nota(tf("Conectado a {0}. Los mensajes nuevos aparecen aquí.", &[&listos.join(", ")]));
        } else if !l.is_empty() {
            f.nota("Los mensajes nuevos aparecen aquí.");
        } else {
            f.nota("Escribe el nombre de tu canal y el chat aparece aquí. No hace falta iniciar sesión.").fila(vec![principal("Agregar mis canales", |a| a.pagina = "chat".into())]);
        }
    }
    f
}
fn botones(a: &App) -> Forma {
    let mut f = Forma::default();
    let l = a.doc.l("macros");
    if l.is_empty() {
        f.nota("Crea botones que hacen varias cosas de una vez: cambiar de escena, silenciar, esperar, avisar.");
    }
    for par in l.chunks(2) {
        f.fila(par.iter().map(|m| {
            let id = m.s("id").to_string();
            let color = u32::from_str_radix(m.s("color").trim_start_matches('#'), 16).ok();
            Celda { min: 1.0, max: 44.0, color, ..c("boton").t(m.s("nombre")).al(move |a| a.accion("macro", json!({ "id": id }))) }
        }).collect());
    }
    f.fila(vec![boton("Editar botones", |a| a.pagina = "macros".into())]);
    f
}
/// Eventos recientes, encuestas y sorteos.
fn actividad(a: &App) -> Forma {
    let (mut f, x) = (Forma::default(), &a.social);
    let guarda = |g: fn(&mut Todo, &str)| move |_: &mut App, v: &str| T.with(|t| g(&mut t.borrow_mut(), v));
    let fin = || vec![boton("Cancelar", |a| a.creando.clear())];
    match a.creando.as_str() {
        "encuesta" => {
            let e = T.with(|t| t.borrow().encuesta.clone());
            f.campo("Pregunta", viva(e.0, guarda(|t, v| t.encuesta.0 = v.into())));
            f.campo("Opciones, una por línea", c("largo").v(e.1).h(guarda(|t, v| t.encuesta.1 = v.into())));
            f.campo("Minutos", numero(e.2, 0.0, 60.0, 0.0, |_, v| T.with(|t| t.borrow_mut().encuesta.2 = v)));
            f.fila([vec![principal("Empezar", |a| {
                let e = T.with(|t| t.borrow().encuesta.clone());
                let l: Vec<_> = e.1.lines().map(str::trim).filter(|x| !x.is_empty()).take(10).collect();
                if l.len() > 1 && !e.0.trim().is_empty() {
                    a.centro("encuesta", json!({ "pregunta": e.0.trim(), "opciones": l, "segundos": e.2 * 60.0 }));
                    a.creando.clear();
                }
            })], fin()].concat());
        }
        "sorteo" => {
            let e = T.with(|t| t.borrow().sorteo.clone());
            f.campo("Premio", viva(e.1, guarda(|t, v| t.sorteo.1 = v.into())));
            f.campo("Palabra para participar", viva(e.0, guarda(|t, v| t.sorteo.0 = v.into())));
            f.fila([vec![principal("Empezar", |a| {
                let e = T.with(|t| t.borrow().sorteo.clone());
                if !e.0.trim().is_empty() {
                    a.centro("sorteo", json!({ "palabra": e.0.trim(), "premio": e.1.trim() }));
                    a.creando.clear();
                }
            })], fin()].concat());
        }
        _ => {
            let on = !canales(a).is_empty() || a.doc.l("fuentes").iter().any(|f| f["tipo"] == "web");
            let falta = if on { String::new() } else { t("Primero conecta un chat o agrega un widget.") };
            f.fila(vec![boton("Encuesta", |a| a.creando = "encuesta".into()).no(!on).ayuda(falta.clone()), boton("Sorteo", |a| a.creando = "sorteo".into()).no(!on).ayuda(falta), c("lista").t(t("Probar evento")).no(!on).h(|a, v| simular(a, v)).de(eventos())]);
        }
    }
    let quita = |que: &'static str| boton("Quitar", move |a| a.centro(que, json!({})));
    if let Some(e) = Some(&x["encuesta"]).filter(|e| e.is_object()) {
        f.grupo(e.s("pregunta"));
        let total = e.l("opciones").iter().map(|o| o.n("votos")).sum::<f64>().max(1.0);
        for (i, o) in e.l("opciones").iter().enumerate() {
            f.fila(vec![txt(format!("{}. {}", i + 1, o.s("texto"))), c("cifra").t(como_num(o.n("votos"))).ancho(50.0)]).junto(vec![Celda { num: o.n("votos") / total, ..c("progreso") }]);
        }
        let mut l = vec![quita("quitarEncuesta")];
        if e.si("abierta") {
            l.insert(0, boton("Terminar", |a| a.centro("cerrarEncuesta", json!({}))));
        }
        f.fila(l);
    }
    if let Some(e) = Some(&x["sorteo"]).filter(|e| e.is_object()) {
        f.grupo(if e.s("premio").is_empty() { "Sorteo" } else { e.s("premio") });
        let gano = e["ganador"].is_object();
        f.fila(vec![txt(if gano { format!("{} · {}", tf("Ganó {0}", &[e["ganador"].s("user")]), e["ganador"].s("from")) } else { tf("Escriben {0}. Participan {1}.", &[e.s("palabra"), &como_num(e.n("gente"))]) })]);
        f.fila(vec![principal(if gano { "Sortear otra vez" } else { "Sortear" }, |a| a.centro("sortear", json!({}))).no(e.n("gente") < 1.0), quita("quitarSorteo")]);
    }
    for e in a.sucesos.iter().take(40) {
        f.junto(vec![txt(format!("{}{} {}{}", if e.s("from").is_empty() { String::new() } else { format!("{} · ", e.s("from")) }, e.s("user"), e.s("texto"), if e.si("prueba") { format!(" ({})", t("prueba")) } else { String::new() }))]);
    }
    if a.sucesos.is_empty() && a.creando.is_empty() && !x["encuesta"].is_object() && !x["sorteo"].is_object() {
        f.nota("Aquí ves suscripciones, bits, raids y Super Chat apenas llegan.");
    }
    f
}
const EVENTOS: [(&str, &str, &str, f64); 9] = [("Twitch", "sub", "Suscripción", 100.), ("Twitch", "regalo", "Suscripciones regaladas", 5.), ("Twitch", "bits", "Bits", 100.), ("Twitch", "raid", "Raid", 100.), ("Kick", "sub", "Suscripción", 100.), ("Kick", "regalo", "Suscripciones regaladas", 5.), ("Kick", "raid", "Raid", 100.), ("YouTube", "miembro", "Miembro", 100.), ("YouTube", "superchat", "Super Chat", 5.)];
fn eventos() -> Vec<(String, String)> {
    EVENTOS.iter().enumerate().map(|(i, e)| (i.to_string(), format!("{} · {}", e.0, t(e.2)))).chain([("chat".into(), t("Mensaje de chat"))]).collect()
}
fn simular(a: &mut App, v: &str) {
    let texto = |k| match k { "sub" => "se suscribió", "regalo" => "regaló 5 suscripciones", "bits" => "envió 100 bits", "raid" => "llegó con 20 personas", "miembro" => "es miembro del canal", _ => "envió $5" };
    match v.parse::<usize>().ok().and_then(|i| EVENTOS.get(i)) {
        Some(e) => a.emitir("simular", json!({ "clase": e.1, "user": "Nora", "texto": texto(e.1), "monto": e.3, "from": e.0 })),
        None => a.emitir("simular", json!({ "user": "Nora", "text": t("Hola, esto es una prueba"), "from": "Twitch", "role": "" })),
    }
}
