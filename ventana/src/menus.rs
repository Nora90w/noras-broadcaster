//! Los menús. Se dibujan en ventanas propias, porque la vista previa taparía cualquier cosa puesta sobre ella.
use crate::documento::*;
use crate::estado::{con, App, F};
use crate::idioma::{t, tf};
use crate::{ventana, widgets, ItemMenu, VentanaMenu};
use serde_json::{json, Value};
use slint::{ComponentHandle, Model, PhysicalPosition, VecModel};
use std::cell::RefCell;
use std::rc::Rc;

#[derive(Clone, Default)]
pub struct Item {
    pub texto: String,
    pub marca: bool,
    pub no: bool,
    pub raya: bool,
    pub f: Option<F>,
    pub items: Vec<Item>,
}
pub fn i(texto: impl Into<String>, f: impl Fn(&mut App) + 'static) -> Item {
    Item { texto: texto.into(), f: Some(Rc::new(f)), ..Default::default() }
}
/// Uno con el texto ya traducido.
pub fn it(texto: &str, f: impl Fn(&mut App) + 'static) -> Item {
    i(t(texto), f)
}
pub fn sub(texto: impl Into<String>, items: Vec<Item>) -> Item {
    Item { texto: texto.into(), no: items.is_empty(), items, ..Default::default() }
}
pub fn raya() -> Item {
    Item { raya: true, ..Default::default() }
}
impl Item {
    pub fn marca(self, marca: bool) -> Self {
        Item { marca, ..self }
    }
    pub fn si(self, si: bool) -> Self {
        Item { no: !si, ..self }
    }
}

struct Abierto {
    v: VentanaMenu,
    items: Vec<Item>,
    hijo: Option<usize>,
}
thread_local!(static PILA: RefCell<Vec<Abierto>> = const { RefCell::new(vec![]) });

pub fn cerrar() {
    desde(0);
}
pub fn abierto() -> bool {
    PILA.with(|p| !p.borrow().is_empty())
}
fn desde(n: usize) {
    let fuera = PILA.with(|p| p.borrow_mut().split_off_si(n));
    for m in fuera {
        let _ = m.v.hide();
        // Se suelta en la próxima vuelta: puede estar respondiendo a un clic.
        slint::Timer::single_shot(std::time::Duration::from_millis(50), move || drop(m));
    }
}
trait Corta<T> {
    fn split_off_si(&mut self, n: usize) -> Vec<T>;
}
impl<T> Corta<T> for Vec<T> {
    fn split_off_si(&mut self, n: usize) -> Vec<T> {
        if n < self.len() { self.split_off(n) } else { vec![] }
    }
}
/// Abre un menú en un punto de la ventana, en píxeles.
pub fn abrir(items: Vec<Item>, (x, y): (i32, i32)) {
    cerrar();
    let p = ventana::origen();
    poner(items, (p.0 + x, p.1 + y), 0);
}
fn poner(mut items: Vec<Item>, (x, y): (i32, i32), ancho_padre: i32) {
    // Sin rayas dobles ni en las puntas.
    items.dedup_by(|a, b| a.raya && b.raya);
    while items.first().is_some_and(|x| x.raya) {
        items.remove(0);
    }
    while items.last().is_some_and(|x| x.raya) {
        items.pop();
    }
    if items.is_empty() {
        return;
    }
    ventana::creando_menu(true);
    let v = VentanaMenu::new();
    let Ok(v) = v else { return ventana::creando_menu(false) };
    ventana::copiar_tema(&v);
    let marcas = items.iter().any(|x| x.marca);
    v.set_marcas(marcas);
    let filas: Vec<ItemMenu> = items.iter().map(|x| ItemMenu { texto: x.texto.as_str().into(), marca: x.marca, no: x.no, raya: x.raya, sub: !x.items.is_empty() }).collect();
    let primera = items.iter().position(|x| x.marca).unwrap_or(usize::MAX);
    v.set_items(Rc::new(VecModel::from(filas)).into());
    let nivel = PILA.with(|p| p.borrow().len());
    v.on_elegir(move |n| elegir(nivel, n as usize));
    v.on_entrar(move |n| entrar(nivel, n as usize));
    v.on_salir(move || if nivel == 0 { cerrar() } else { desde(nivel) });
    let k = ventana::escala();
    let ph = ventana::pantalla();
    let alto = items.iter().map(|x| if x.raya { 9.0 } else { 28.0 }).sum::<f32>() + 10.0;
    let max = ph.3 as f32 / k - 24.0;
    v.set_alto(alto.min(max));
    if primera != usize::MAX {
        v.set_ver(-(items[..primera].iter().map(|x| if x.raya { 9.0 } else { 28.0 }).sum::<f32>() - 60.0).clamp(0.0, (alto - max).max(0.0)));
    }
    let ancho = (v.get_ancho() * k) as i32;
    let alto = (alto.min(max) * k) as i32;
    let (mx, my, mw, mh) = ph;
    // Si no cabe a la derecha, se abre hacia la izquierda.
    let x = if x + ancho > mx + mw { if ancho_padre > 0 { x - ancho - ancho_padre + 8 } else { mx + mw - ancho } } else { x }.max(mx);
    let y = y.min(my + mh - alto - 4).max(my);
    v.window().set_position(PhysicalPosition::new(x, y));
    ventana::seguir_menu(&v);
    let _ = v.show();
    v.window().set_position(PhysicalPosition::new(x, y));
    ventana::traer(v.window());
    v.invoke_enfocar();
    ventana::creando_menu(false);
    PILA.with(|p| p.borrow_mut().push(Abierto { v, items, hijo: None }));
}
fn item(nivel: usize, n: usize) -> Option<Item> {
    PILA.with(|p| p.borrow().get(nivel).and_then(|m| m.items.get(n).cloned()))
}
fn elegir(nivel: usize, n: usize) {
    let Some(x) = item(nivel, n).filter(|x| !x.no) else { return };
    if !x.items.is_empty() {
        return entrar(nivel, n);
    }
    cerrar();
    if let Some(f) = x.f {
        con(move |a| f(a));
    }
}
/// El ratón pasó por una opción: si tiene otras adentro se abren al lado.
fn entrar(nivel: usize, n: usize) {
    if PILA.with(|p| p.borrow().get(nivel).is_none_or(|m| m.hijo == Some(n))) {
        return;
    }
    desde(nivel + 1);
    let Some(x) = item(nivel, n).filter(|x| !x.no) else { return };
    let con_hijo = !x.items.is_empty();
    let lugar = PILA.with(|p| {
        let mut p = p.borrow_mut();
        let m = &mut p[nivel];
        m.hijo = con_hijo.then_some(n);
        let (k, o) = (m.v.window().scale_factor(), m.v.window().position());
        let alto: f32 = m.items[..n].iter().map(|x| if x.raya { 9.0 } else { 28.0 }).sum();
        let ancho = (m.v.get_ancho() * k) as i32;
        (o.x + ancho - 4, o.y + ((alto + m.v.get_ver()) * k) as i32, ancho)
    });
    if con_hijo {
        poner(x.items, (lugar.0, lugar.1), lugar.2);
    }
}
/// Se cierra todo cuando ninguna ventana de menú tiene el teclado.
pub fn revisar_foco() {
    slint::Timer::single_shot(std::time::Duration::from_millis(120), || {
        if abierto() && !PILA.with(|p| p.borrow().iter().any(|m| ventana::con_foco(m.v.window()))) {
            cerrar();
        }
    });
}
pub fn cuantos() -> usize {
    PILA.with(|p| p.borrow().iter().map(|m| m.v.get_items().row_count()).sum())
}

// ---- Los menús de la app
fn paso(a: &App, n: &str, f: impl Fn(&mut App) + 'static) -> Item {
    it(n, f).si(!a.elegidos.is_empty())
}
fn colocar(a: &App) -> Item {
    let c = |n, k: &'static str| paso(a, n, move |a| a.colocar(k));
    sub(t("Colocar"), vec![c("Ajustar a la pantalla", "ajustar"), c("Llenar la pantalla", "llenar"), c("Estirar a la pantalla", "estirar"), c("Centrar", "centro"), c("Tamaño original", "original"), raya(), c("Girar 90 grados", "girar"), c("Espejo horizontal", "espejo"), c("Espejo vertical", "volteo"), raya(), c("Quitar recorte y giro", "reiniciar")])
}
fn orden(a: &App) -> Item {
    sub(t("Orden"), vec![paso(a, "Traer al frente", |a| a.al_frente(true)), paso(a, "Subir", |a| a.subir(1)), paso(a, "Bajar", |a| a.subir(-1)), paso(a, "Enviar al fondo", |a| a.al_frente(false))])
}
pub fn elemento(a: &mut App, en: (i32, i32)) {
    let Some(e) = a.elegido().cloned() else { return agregar(a, en) };
    let f = e.s("fuente").to_string();
    let (es, on, fijo) = (a.fuente(&f).is_some(), e.on(), e.si("fijo"));
    let mut l = vec![];
    if es {
        for (n, k) in [("Propiedades", "propiedades"), ("Filtros", "filtros")] {
            let f = f.clone();
            l.push(it(n, move |a| a.abrir_panel(k, &f)));
        }
    }
    if a.fuente(&f).is_some_and(|x| x.s("tipo").starts_with("text_")) {
        let f = f.clone();
        l.push(it("Cambiar texto", move |a| a.abrir_panel("propiedades", &f)));
    }
    let n = e.s("id").to_string();
    l.push(it("Cambiar nombre", move |a| a.nombrando = n.clone()).si(a.elegidos.len() == 1));
    let g = f.clone();
    l.extend([it("Posición y recorte", move |a| a.abrir_panel("posicion", &g)), raya(), colocar(a), orden(a), raya(), it("Elegir una parte", |a| a.eligiendo = true), it("Duplicar", App::duplicar), it("Copiar", App::copiar), it("Pegar", |a| a.pegar(false)).si(!a.portapapeles.is_empty())]);
    if a.elegidos.len() > 1 {
        l.push(it("Agrupar", App::agrupar));
    }
    if !es {
        l.push(it("Desagrupar", App::desagrupar));
    }
    l.extend([raya(), it(if on { "Ocultar" } else { "Mostrar" }, move |a| a.a_elegidos("", |x| x["on"] = (!on).into())), it(if fijo { "Desbloquear" } else { "Bloquear" }, move |a| a.a_elegidos("", |x| x["fijo"] = (!fijo).into())), it("Quitar", App::quitar)]);
    abrir(l, en);
}
const GRUPOS: [&[&str]; 4] = [
    &["monitor_capture", "window_capture", "game_capture", "xshm_input", "xcomposite_input", "pipewire"],
    &["dshow_input", "v4l2_input", "image_source", "slideshow", "ffmpeg_source"],
    &["text_", "color_source"],
    &["wasapi", "pulse", "alsa"],
];
pub fn agregar(a: &mut App, en: (i32, i32)) {
    let quedan: Vec<_> = a.tipos.l("fuentes").iter().filter(|x| x["tipo"] != "web").collect();
    let uno = |x: &Value| {
        let k = x.s("tipo").to_string();
        i(x.s("nombre"), move |a| a.agregar_fuente(&k, json!({}), ""))
    };
    let en_grupo = |g: &[&str], x: &Value| g.iter().any(|p| x.s("tipo").starts_with(p));
    let mut l = vec![];
    for g in GRUPOS {
        l.push(raya());
        if g[0] == "text_" {
            let w = a.windows();
            l.push(sub(t("Texto"), estilos(w).map(|e| it(e.s("nombre"), move |a| a.agregar_texto(e))).collect()));
        }
        l.extend(quedan.iter().filter(|x| en_grupo(g, x) && !x.s("tipo").starts_with("text_")).map(|x| uno(x)));
    }
    l.extend([raya(), it("Enlace del navegador", |a| a.agregar_web("enlace"))]);
    l.push(sub(t("Widgets"), widgets::TODOS[1..].iter().map(|k| it(widgets::de(k).unwrap().nombre, move |a| a.agregar_web(k))).collect()));
    let otros: Vec<_> = quedan.iter().filter(|x| !GRUPOS.iter().any(|g| en_grupo(g, x))).map(|x| uno(x)).collect();
    if !otros.is_empty() {
        l.push(sub(t("Más"), otros));
    }
    l.push(raya());
    let usar = |x: &Value| {
        let id = x.s("id").to_string();
        i(x.s("nombre"), move |a| a.usar_fuente(&id))
    };
    let ya: Vec<_> = a.doc.l("fuentes").iter().filter(|f| !f.si("global")).map(usar).collect();
    if !ya.is_empty() {
        l.push(sub(t("Usar otra vez una fuente"), ya));
    }
    let esc: Vec<_> = a.escenas_de(&a.lienzo).into_iter().filter(|e| e["id"] != a.escena_vista()["id"]).map(usar).collect();
    if !esc.is_empty() {
        l.push(sub(t("Una escena dentro de esta"), esc));
    }
    abrir(l, en);
}
pub fn agregar_sonido(a: &mut App, en: (i32, i32)) {
    let w = a.windows();
    let (pc, mic) = (tipo("pc", w), tipo("mic", w));
    let mut l = vec![it("Sonido del PC", move |a| a.agregar_fuente(pc, json!({ "device_id": "default" }), &t("Sonido del PC"))), it("Micrófono", move |a| a.agregar_fuente(mic, json!({ "device_id": "default" }), &t("Micrófono")))];
    for x in a.tipos.l("fuentes").iter().filter(|x| x.si("sonido") && !x.si("imagen") && ![pc, mic].contains(&x.s("tipo"))) {
        let k = x.s("tipo").to_string();
        l.push(i(x.s("nombre"), move |a| a.agregar_fuente(&k, json!({}), "")));
    }
    abrir(l, en);
}
pub fn escena(a: &mut App, id: &str, en: (i32, i32)) {
    let Some(e) = por_id(a.doc.l("escenas"), id).cloned() else { return };
    let (n, d, q) = (id.to_string(), id.to_string(), id.to_string());
    let mut l = vec![it("Cambiar nombre", move |a| a.nombrando = n.clone()), it("Duplicar", move |a| a.duplicar_escena(&d))];
    for o in a.doc.l("lienzos").iter().filter(|o| o["id"] != e["lienzo"]) {
        let (oid, g) = (o.s("id").to_string(), e.s("grupo").to_string());
        let suyas = a.escenas_de(&oid);
        let junta = |x: &Value| !g.is_empty() && x["grupo"] == g;
        let soltar = {
            let (oid, g) = (oid.clone(), g.clone());
            move |d: &mut Value| lista(d, "escenas").iter_mut().filter(|x| x["lienzo"] == oid && !g.is_empty() && x["grupo"] == g).for_each(|x| x["grupo"] = "".into())
        };
        let s = soltar.clone();
        let mut v = vec![it("Ninguna", move |a| a.cambio(&s)).marca(!suyas.iter().any(|x| junta(x)))];
        for x in suyas {
            let (yo, otra, g, s) = (id.to_string(), x.s("id").to_string(), if g.is_empty() { id.to_string() } else { g.clone() }, soltar.clone());
            v.push(i(x.s("nombre"), move |a| {
                a.cambio(|d| {
                    s(d);
                    lista(d, "escenas").iter_mut().filter(|y| y["id"] == yo || y["id"] == otra).for_each(|y| y["grupo"] = g.clone().into());
                })
            })
            .marca(junta(x)));
        }
        l.push(sub(tf("Vincular en {0}", &[o.s("nombre")]), v));
    }
    l.extend([raya(), it("Quitar", move |a| a.quitar_escena(&q)).si(a.escenas_de(e.s("lienzo")).iter().filter(|x| !x.si("esGrupo")).count() > 1)]);
    abrir(l, en);
}
pub fn sonido(a: &mut App, id: &str, en: (i32, i32)) {
    let Some(f) = a.fuente(id).cloned() else { return };
    let mut l = vec![];
    for (n, k) in [("Propiedades", "propiedades"), ("Filtros", "filtros"), ("Balance, retraso y pistas", "audio")] {
        let id = id.to_string();
        l.push(it(n, move |a| a.abrir_panel(k, &id)));
    }
    let n = id.to_string();
    l.extend([it("Cambiar nombre", move |a| a.nombrando = n.clone()), raya()]);
    for (v, n) in [(0, "No escucharlo"), (1, "Escucharlo solo yo"), (2, "Escucharlo y transmitirlo")] {
        let id = id.to_string();
        l.push(it(n, move |a| a.a_fuente("", &id, |f| f["audio"]["escuchar"] = json!(v))).marca(f["audio"].n("escuchar") == v as f64));
    }
    let (x, q) = (id.to_string(), id.to_string());
    l.extend([raya(), it("Volumen original (0 dB)", move |a| a.a_fuente("", &x, |f| f["audio"]["volumen"] = json!(1))), it("Quitar", move |a| {
        a.cambio(|d| {
            lista(d, "fuentes").retain(|f| f["id"] != q);
            lista(d, "escenas").iter_mut().for_each(|e| lista(e, "elementos").retain(|i| i["fuente"] != q));
        })
    })]);
    abrir(l, en);
}
pub fn destino(a: &mut App, id: &str, en: (i32, i32)) {
    let s = format!("directo:{id}");
    let (e, c, q) = (id.to_string(), id.to_string(), id.to_string());
    let mut l = vec![it("Editar", move |a| a.abrir_panel("destino", &e)), it(if a.salidas.contains_key(&s) { "Detener este directo" } else { "Empezar solo este" }, move |a| a.accion("destino", json!({ "id": c })))];
    if a.salidas.contains_key(&s) && a.dato(&s).n("retraso") > 0.0 {
        let id = id.to_string();
        l.push(it("Cortar ya, sin enviar lo que falta", move |a| a.accion("destino", json!({ "id": id, "on": false, "ya": true }))));
    }
    l.extend([raya(), it("Quitar", move |a| a.quitar_destino(&q))]);
    abrir(l, en);
}
pub fn agregar_destino(en: (i32, i32)) {
    abrir(SITIOS.iter().map(|s| i(if s.nombre == "Otro" { t("Otro servidor (RTMP, SRT o RIST)") } else { s.nombre.into() }, move |a| a.agregar_destino(s.nombre))).collect(), en);
}
pub const PANELES: [(&str, &str); 10] = [("escenas", "Escenas"), ("fuentes", "Fuentes"), ("mezclador", "Mezclador"), ("destinos", "Destinos"), ("controles", "Controles"), ("propiedades", "Edición"), ("estadisticas", "Consumo"), ("chat", "Chat"), ("actividad", "Actividad"), ("botones", "Botones")];
fn si(a: &App, k: &'static str, n: &str) -> Item {
    it(n, move |a| a.ajuste(|d| d["interfaz"][k] = (!d["interfaz"].si(k)).into())).marca(a.ui(k))
}
fn paneles(a: &App) -> Vec<Item> {
    PANELES.iter().map(|(id, n)| it(n, move |a| { let si = a.oculto(id); a.ver_panel(id, si) }).marca(!a.oculto(id))).collect()
}
pub fn ver(a: &App, en: (i32, i32)) {
    let mut l = paneles(a);
    l.extend([raya(), si(a, "iman", "Imán al mover"), si(a, "guias", "Zonas seguras")]);
    abrir(l, en);
}
/// Lo que se puede hacer con un panel: moverlo de lado o de lugar, o esconderlo.
pub fn panel(a: &App, id: &str, en: (i32, i32)) {
    let p = &a.doc["interfaz"]["paneles"];
    let mut l = vec![];
    let mut mover = |n: &str, lado: &'static str, antes: String, si: bool| {
        let id = id.to_string();
        l.push(it(n, move |a| a.mover_panel(&id, lado, &antes)).si(si && !a.ui("fijos")));
    };
    let Some(lado) = ["izquierda", "abajo", "derecha"].into_iter().find(|k| p.l(k).iter().any(|x| x == id)) else { return };
    let v: Vec<_> = p.l(lado).iter().filter_map(Value::as_str).collect();
    let i0 = v.iter().position(|x| *x == id).unwrap_or(0);
    mover("Mover hacia atrás", lado, if i0 > 0 { v[i0 - 1].into() } else { String::new() }, i0 > 0);
    mover("Mover hacia adelante", lado, v.get(i0 + 2).map_or(String::new(), |x| x.to_string()), i0 + 1 < v.len());
    for (k, n) in [("izquierda", "Pasar a la izquierda"), ("abajo", "Pasar abajo"), ("derecha", "Pasar a la derecha")] {
        mover(n, k, String::new(), k != lado);
    }
    let q = id.to_string();
    l.extend([raya(), it("Esconder panel", move |a| a.ver_panel(&q, false))]);
    abrir(l, en);
}
fn juego(a: &App, clase: &'static str) -> Vec<Item> {
    let nombres = a.nombres_juego(clase);
    let mut l = vec![it(if clase == "perfil" { "Nuevo perfil" } else { "Nueva colección" }, move |a| a.crear_juego(clase, false)), it("Duplicar", move |a| a.crear_juego(clase, true)), it("Cambiar el nombre", move |a| a.renombrar_juego(clase)), it("Borrar", move |a| a.borrar_juego(clase)).si(nombres.len() > 1), raya(), it("Importar", App::importar_juego), it("Exportar a un archivo", move |a| a.exportar_juego(clase)), raya()];
    l.extend(nombres.into_iter().map(|n| {
        let usa = a.doc[clase] == n;
        i(n.clone(), move |a| a.usar_juego(clase, &n)).marca(usa)
    }));
    l
}
fn pagina(n: &str, k: &'static str) -> Item {
    it(n, move |a| a.pagina = k.into())
}
fn manda(n: &str, que: &'static str, datos: Value) -> Item {
    it(n, move |a| a.mandar(que, datos.clone()))
}
fn convertir(a: &mut App) {
    let ext = ["mkv", "mp4", "mov", "ts", "flv", "webm", "avi"];
    a.pedir("elegir", json!({ "ventana": crate::ventana::manija(), "modo": "abrir", "carpeta": a.doc["grabar"]["carpeta"], "filtros": [[t("Grabaciones"), ext]] }), |a, r| {
        let Some(archivo) = r.ok().and_then(|r| r[0].as_str().map(String::from)) else { return };
        let l = ["mp4", "mov", "mkv", "webm", "avi", "gif", "mp3", "m4a", "wav", "flac", "opus"].map(String::from).to_vec();
        a.preguntar(&t("Convertir a"), Some("mp4".into()), l, "Convertir", move |a, f| {
            a.mandar("convertir", json!({ "archivo": archivo, "formato": f }));
            None
        });
    });
}
fn temporizador(a: &mut App, m: u32) {
    a.temporizador = m as f64;
    a.accion("temporizador", json!({ "minutos": m }));
    let s = if m > 0 { tf("Todo se detendrá en {0} minutos.", &[&m.to_string()]) } else { t("Temporizador cancelado.") };
    a.avisar(s, false);
}
/// Cada cuánto se busca una versión nueva con la app abierta, en segundos.
pub const CADA: u32 = 6 * 3600;
/// Busca sin molestar: solo dice algo si hay una versión que todavía no se ofreció.
pub fn buscar_sola(a: &mut App) {
    if a.ui("buscar_version") && !a.en_marcha("") && a.bajando.is_none() {
        a.pedir("buscar_version", json!({}), |a, r| {
            let Some(v) = r.ok().filter(Value::is_object) else { return };
            if a.nueva.as_ref().is_none_or(|n| n.s("version") != v.s("version")) {
                hay(a, v);
            }
        });
    }
}
fn hay(a: &mut App, v: Value) {
    let boton = tf("Actualizar a la {0}", &[v.s("version")]);
    a.avisar_con(tf("Hay una versión nueva: {0}.", &[v.s("version")]), false, Some((boton, Rc::new(actualizar))));
    a.nueva = Some(v);
}
pub fn actualizar(a: &mut App) {
    if a.bajando.is_some() {
        return;
    }
    a.bajando = Some(0.0);
    a.avisar("Descargando la versión nueva. La app se cierra y se abre sola, con tus escenas y ajustes iguales.", false);
    a.pedir("actualizar", json!({}), |a, r| {
        a.bajando = None;
        if let Err(e) = r {
            a.avisar(e, true)
        }
    });
}
pub fn buscar(a: &mut App) {
    a.pedir("buscar_version", json!({}), |a, r| match r {
        Ok(v) if v.is_object() => hay(a, v),
        Ok(_) => a.avisar("Ya tienes la última versión.", false),
        Err(_) => a.avisar("No pude buscar versiones nuevas. Revisa tu conexión.", true),
    });
}
fn salir(a: &mut App) {
    if !a.en_marcha("") {
        return a.mandar("salir_app", json!({}));
    }
    let mut q = t("Estás transmitiendo o grabando. ¿Detener todo y salir?");
    if a.en_marcha("directo:") && a.doc["salida"].n("retraso") > 0.0 {
        q = format!("{q} {}", t("Se perderá lo que el retraso todavía no envió."));
    }
    a.preguntar(&q, None, vec![], "Salir", |a, _| {
        a.mandar("salir_app", json!({}));
        None
    });
}
pub const BARRA: [&str; 8] = ["Archivo", "Editar", "Vista", "Paneles", "Perfil", "Colección de escenas", "Herramientas", "Ayuda"];
/// La barra de menús, con el mismo orden que OBS. Cada menú se arma al abrirlo, así siempre muestra lo que hay.
pub fn de_barra(a: &mut App, cual: usize, en: (i32, i32)) {
    let l = match cual {
        0 => vec![it("Ver grabaciones", |a| a.mandar("abrir_carpeta", json!({ "ruta": a.doc["grabar"]["carpeta"] }))), it("Convertir una grabación", convertir), raya(), pagina("Ajustes", "general"), manda("Abrir la carpeta de ajustes", "abrir_datos", json!({ "que": "ajustes" })), raya(), si(a, "encima", "Siempre visible"), manda("Cerrar la ventana y seguir en segundo plano", "aligerar", json!({})), raya(), it("Salir", salir)],
        1 => {
            let (e, f) = (a.elegido().is_some(), a.elegido().map(|e| e.s("fuente").to_string()).filter(|f| a.fuente(f).is_some()));
            let (copia, filtros) = (!a.portapapeles.is_empty(), a.con_filtros().map(|f| !f.l("filtros").is_empty()));
            vec![
                i(format!("{}\tCtrl+Z", t("Deshacer")), |a| a.volver(false)).si(!a.atras.is_empty()), i(format!("{}\tCtrl+Y", t("Rehacer")), |a| a.volver(true)).si(!a.adelante.is_empty()),
                raya(), i(format!("{}\tCtrl+C", t("Copiar")), App::copiar).si(e), i(format!("{}\tCtrl+V", t("Pegar")), |a| a.pegar(false)).si(copia), it("Pegar como fuente aparte", |a| a.pegar(true)).si(copia), i(format!("{}\tCtrl+D", t("Duplicar")), App::duplicar).si(e), it("Quitar", App::quitar).si(e),
                raya(), it("Copiar filtros", App::copiar_filtros).si(filtros == Some(true)), it("Pegar filtros", App::pegar_filtros).si(filtros.is_some() && !a.filtros.is_empty()),
                raya(), colocar(a), orden(a), si(a, "bloqueo", "Bloquear la vista previa"),
                raya(), it("Propiedades", { let f = f.clone().unwrap_or_default(); move |a| a.abrir_panel("propiedades", &f) }).si(f.is_some()),
            ]
        }
        2 => vec![
            i(format!("{}\tF11", t("Pantalla completa")), App::ver_completa).marca(a.completa), si(a, "estudio", "Modo estudio"),
            raya(), si(a, "guias", "Zonas seguras"), si(a, "iman", "Imán al mover"),
            raya(), sub(t("Tema"), [("oscuro", "Oscuro"), ("claro", "Claro")].map(|(k, n)| it(n, move |a| a.ajuste(|d| d["interfaz"]["tema"] = k.into())).marca(a.doc["interfaz"]["tema"] == k)).to_vec()),
            sub(t("Tamaño de la interfaz"), ESCALAS.map(|z| i(format!("{} %", (z * 100.0).round()), move |a| a.ajuste(|d| d["interfaz"]["escala"] = num(z))).marca(a.doc["interfaz"].n("escala") == z)).to_vec()),
        ],
        3 => {
            let mut l = paneles(a);
            l.extend([raya(), si(a, "fijos", "Bloquear paneles"), it("Volver al orden de fábrica", |a| {
                let mut f = interfaz();
                lista(&mut f["paneles"], "ocultos").retain(|x| x != "estadisticas");
                lista(&mut f["paneles"], "derecha").push("estadisticas".into());
                a.ajuste(|d| encima(&mut d["interfaz"], json!({ "paneles": f["paneles"], "medidas": f["medidas"], "anchos": {} })));
            })]);
            l
        }
        4 => juego(a, "perfil"),
        5 => {
            // Las colecciones de OBS se buscan al abrir el menú, porque pueden cambiar.
            return a.pedir("escenas_obs", json!({}), move |a, r| {
                let mut l = juego(a, "coleccion");
                let de: Vec<_> = r.unwrap_or_default().as_array().into_iter().flatten().map(|x| {
                    let (n, r) = (x.s("nombre").to_string(), x.s("ruta").to_string());
                    i(n.clone(), move |a| a.traer_obs(n.clone(), r.clone()))
                }).collect();
                if !de.is_empty() {
                    l.insert(6, sub(t("Traer escenas de OBS"), de));
                }
                abrir(l, en);
            });
        }
        6 => {
            let mut v: Vec<_> = [15, 30, 60, 120, 180, 240].map(|m| i(if m < 60 { tf("{0} minutos", &[&m.to_string()]) } else if m == 60 { t("1 hora") } else { tf("{0} horas", &[&(m / 60).to_string()]) }, move |a| temporizador(a, m)).marca(a.temporizador == m as f64)).to_vec();
            v.extend([raya(), it("Cancelar", |a| temporizador(a, 0)).si(a.temporizador > 0.0)]);
            vec![pagina("Botones y macros", "macros"), pagina("Chat y bot", "chat"), pagina("Control remoto", "remoto"), pagina("Atajos", "atajos"), raya(), pagina("Perfil de rendimiento", "salida"), sub(t("Detener todo en"), v)]
        }
        _ => vec![manda("Manual", "abrir_manual", json!({})), it("Buscar actualizaciones", buscar), raya(), pagina("Ver el registro", "acerca"), manda("Abrir la carpeta de registros", "abrir_datos", json!({ "que": "registros" })), raya(), pagina("Acerca de", "acerca")],
    };
    abrir(l, en);
}
pub const ESCALAS: [f64; 5] = [0.85, 1.0, 1.15, 1.3, 1.5];
