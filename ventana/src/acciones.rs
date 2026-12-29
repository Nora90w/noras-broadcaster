//! Lo que se puede hacer con escenas y fuentes. Lo usan los paneles, la vista previa y los menús.
use crate::documento::*;
use crate::estado::{ahora_ms, luego, App};
use crate::idioma::{t, tf};
use crate::widgets;
use serde_json::{json, Value};
use std::collections::HashSet;
use std::rc::Rc;

pub fn libre(nombre: &str, usados: &[String]) -> String {
    let (mut n, mut i) = (nombre.to_string(), 2);
    while usados.contains(&n) {
        n = format!("{nombre} {i}");
        i += 1;
    }
    n
}
fn nombres(l: &[Value]) -> Vec<String> {
    l.iter().map(|x| x.s("nombre").into()).collect()
}
const PANTALLA: [&str; 5] = ["monitor_capture", "xshm_input", "game_capture", "pipewire-desktop-capture-source", "pipewire-screen-capture-source"];

impl App {
    fn nombres_escenas(&self, l: &str) -> Vec<String> {
        self.escenas_de(l).iter().map(|e| e.s("nombre").into()).collect()
    }
    pub fn agregar_escena(&mut self) {
        let (l, id, grupo) = (self.lienzo.clone(), uid(), uid());
        let n = libre(&t("Escena"), &self.nombres_escenas(&l));
        // La misma escena nace en cada lienzo, vinculada: cambiar una cambia la otra.
        self.cambio(|d| {
            for c in d.l("lienzos").to_vec() {
                lista(d, "escenas").push(json!({ "id": if c["id"] == l { id.clone() } else { uid() }, "nombre": n, "lienzo": c["id"], "grupo": grupo, "elementos": [] }));
            }
        });
        self.ir_a(&id);
    }
    pub fn duplicar_escena(&mut self, e: &str) {
        let Some(mut n) = por_id(self.doc.l("escenas"), e).cloned() else { return };
        let id = uid();
        n["nombre"] = libre(n.s("nombre"), &self.nombres_escenas(n.s("lienzo"))).into();
        n["id"] = id.clone().into();
        n["grupo"] = uid().into();
        lista(&mut n, "elementos").iter_mut().for_each(|x| x["id"] = uid().into());
        self.cambio(|d| {
            let l = lista(d, "escenas");
            let i = l.iter().position(|x| x["id"] == e).unwrap_or(0);
            l.insert(i + 1, n);
        });
        self.ir_a(&id);
    }
    pub fn quitar_escena(&mut self, id: &str) {
        let l = por_id(self.doc.l("escenas"), id).map_or("", |e| e.s("lienzo")).to_string();
        if self.escenas_de(&l).len() < 2 {
            return self.avisar("Tiene que quedar al menos una escena.", false);
        }
        self.cambio(|d| {
            sin_escena(d, id);
            limpiar(d);
        });
        let hay: HashSet<String> = self.doc.l("escenas").iter().map(|x| x.s("id").into()).collect();
        self.previa.retain(|_, x| hay.contains(x));
    }

    /// Corre `f` sobre la escena que se edita y lo elegido en ella.
    pub fn en_escena(&mut self, clave: &str, f: impl FnOnce(&mut Vec<Value>, &[String])) {
        let (id, sel) = (self.escena_vista().s("id").to_string(), self.elegidos.clone());
        self.cambio_en(clave, |d| {
            if let Some(e) = por_id_mut(lista(d, "escenas"), &id) {
                f(lista(e, "elementos"), &sel);
            }
            limpiar(d);
        });
    }
    /// Cambia cada elemento elegido.
    pub fn a_elegidos(&mut self, clave: &str, mut f: impl FnMut(&mut Value)) {
        self.en_escena(clave, |l, sel| l.iter_mut().filter(|x| sel.iter().any(|s| x["id"] == *s)).for_each(&mut f));
    }
    /// Crea una fuente y la pone en la escena. Los micrófonos y salidas de sonido quedan para todas las escenas.
    pub fn agregar_fuente(&mut self, tipo: &str, mut ajustes: Value, nombre: &str) {
        let (tipo, nombre) = (tipo.to_string(), if nombre.is_empty() { self.info(tipo).s("nombre").to_string() } else { nombre.to_string() });
        // Llena las listas que el motor deja en blanco (pantalla, cámara, ventana) con la primera opción real.
        self.motor("opciones", json!({ "tipo": tipo, "ajustes": ajustes }), move |a, r| {
            if let Ok(r) = r {
                for c in r.l("campos").iter().filter(|c| c["clase"] == "lista" && c["valor"] == "texto" && matches!(c.s("clave"), "monitor_id" | "video_device_id" | "device_id" | "capture_window")) {
                    let (k, de) = (c.s("clave"), c.l("de"));
                    let real = de.iter().find(|x| !x.s("v").is_empty() && !x.si("fijo"));
                    if let (Some(x), false) = (real, de.iter().any(|x| x["v"] == r["valores"][k])) {
                        ajustes[k] = x["v"].clone();
                    }
                }
            }
            a.poner_fuente(&tipo, ajustes, &nombre);
        });
    }
    /// Agrega un texto con uno de los estilos de `estilos.json`.
    pub fn agregar_texto(&mut self, e: &Value) {
        let win = self.windows();
        let mut a = json!({ "text": t("Escribe aquí"), "font": { "face": if win { "Segoe UI" } else { "Sans" }, "size": e["tam"], "style": "Bold", "flags": 1 } });
        con_estilo(win, &mut a, e);
        if e["id"] == "archivo" {
            a[if win { "read_from_file" } else { "from_file" }] = true.into();
        }
        // El nombre exacto lo pone el motor: lleva su número de versión.
        let Some(tipo) = self.tipos.l("fuentes").iter().map(|x| x.s("tipo")).find(|x| x.starts_with("text_")).map(str::to_string) else { return };
        self.poner_fuente(&tipo, a, &if e["id"] == "normal" { t("Texto") } else { format!("{} ({})", t("Texto"), t(e.s("nombre")).to_lowercase()) });
        let (id, w) = (self.panel.as_ref().map(|p| p.id.clone()).unwrap_or_default(), self.lienzo_actual().n("w"));
        self.a_estilo(&id, e, w);
    }
    fn a_estilo(&mut self, id: &str, e: &Value, ancho: f64) {
        let nombre = t("En movimiento");
        self.ajuste(|d| if let Some(f) = por_id_mut(lista(d, "fuentes"), id) { con_movimiento(f, e, ancho, nombre) });
    }
    /// Cambia el aspecto de un texto que ya está puesto. Lo que dice y su letra se quedan.
    pub fn estilo_de_texto(&mut self, id: &str, cual: &str) {
        let win = self.windows();
        let Some(e) = estilos(win).find(|e| e["id"] == cual) else { return };
        let w = self.lienzo_actual().n("w");
        self.a_fuente("", id, |f| con_estilo(win, &mut f["ajustes"], e));
        self.a_estilo(id, e, w);
        self.formas.olvidar_formularios();
    }
    fn poner_fuente(&mut self, tipo: &str, ajustes: Value, nombre: &str) {
        let (id, l, esc) = (uid(), self.lienzo_actual().clone(), self.escena_vista().s("id").to_string());
        let (w, h, global, llena) = (l.n("w"), l.n("h"), !self.info(tipo).si("imagen"), PANTALLA.contains(&tipo));
        let mut f = json!({ "id": id, "tipo": tipo, "nombre": libre(nombre, &nombres(self.doc.l("fuentes"))), "ajustes": ajustes, "filtros": [], "audio": { "volumen": 1, "pistas": 1 } });
        let mut e = if llena { elemento(&id, 0., 0., w, h) } else { elemento(&id, w * 0.25, h * 0.25, w * 0.5, h * 0.5) };
        if !llena {
            e["_ajustar"] = true.into();
        }
        let elegido = e.s("id").to_string();
        self.cambio(|d| {
            if global {
                f["global"] = true.into();
            } else if let Some(x) = por_id_mut(lista(d, "escenas"), &esc) {
                lista(x, "elementos").push(e);
            }
            lista(d, "fuentes").push(f);
        });
        if !global {
            self.elegidos = vec![elegido];
        }
        self.abrir_panel("propiedades", &id);
        if tipo == "monitor_capture" {
            self.vigilar(id, None);
        }
    }
    /// Agrega un enlace o un widget. Todos comparten una sola ventana web.
    pub fn agregar_web(&mut self, clase: &str) {
        let Some(m) = widgets::de(clase) else { return };
        let (id, l) = (uid(), self.lienzo_actual().clone());
        let de = if clase == "chat" { chat_libre(&self.doc) } else { "" };
        let nombre = libre(&if de.is_empty() { t(m.nombre) } else { format!("{} ({de})", t(m.nombre)) }, &nombres(self.doc.l("fuentes")));
        let k = (l.n("w") / m.w).min(l.n("h") / m.h).min(1.0);
        let e = elemento(&id, (l.n("w") - m.w * k) / 2., (l.n("h") - m.h * k) / 2., m.w * k, m.h * k);
        let mut a = json!({ "clase": clase, "w": num(m.w), "h": num(m.h) });
        encima(&mut a, m.valores);
        if clase == "reloj" {
            a["fin"] = t(a.s("fin")).into();
        }
        if !de.is_empty() {
            a["de"] = de.into();
        }
        self.elegidos = vec![e.s("id").into()];
        let f = json!({ "id": id, "tipo": "web", "nombre": nombre, "ajustes": a, "filtros": [], "audio": { "volumen": 1, "pistas": 1 } });
        let esc = self.escena_vista().s("id").to_string();
        self.cambio(|d| {
            lista(d, "fuentes").push(f);
            if let Some(x) = por_id_mut(lista(d, "escenas"), &esc) {
                lista(x, "elementos").push(e);
            }
        });
        self.abrir_panel("propiedades", &id);
    }
    pub fn usar_fuente(&mut self, id: &str) {
        let (lw, lh) = (self.lienzo_actual().n("w"), self.lienzo_actual().n("h"));
        let e = if self.fuente(id).is_none() {
            elemento(id, 0., 0., lw, lh)
        } else {
            let (w, h) = self.tamanos.get(id).map_or((lw * 0.5, lh * 0.5), |s| { let w = s.0.min(lw * 0.5); (w, w * s.1 / s.0) });
            elemento(id, (lw - w) / 2., (lh - h) / 2., w, h)
        };
        self.elegidos = vec![e.s("id").into()];
        self.en_escena("", |l, _| l.push(e));
    }
    /// Captura de pantalla en automático: si un método no entrega imagen prueba el otro.
    fn vigilar(&mut self, id: String, probados: Option<(usize, Value)>) {
        if probados.is_none() && !self.vista.vigilados.insert(id.clone()) {
            return;
        }
        let (n, suyo) = probados.unwrap_or_else(|| (0, self.fuente(&id).map_or(Value::Null, |f| f["ajustes"]["method"].clone())));
        luego(3500, move |a| {
            let Some(f) = a.fuente(&id).cloned().filter(|_| !a.tamanos.contains_key(&id) && a.listo) else {
                a.vista.vigilados.remove(&id);
                return;
            };
            // Oculta no entrega imagen, y está bien: se revisa cuando se vea.
            if !se_ve(&a.doc, &id) {
                return a.vigilar(id, Some((n, suyo)));
            }
            let metodo = if a.windows() { [1, 2].get(n).map(|m| json!(m)) } else { None };
            let fin = metodo.is_none();
            if a.windows() {
                a.ajuste(|d| if let Some(f) = por_id_mut(lista(d, "fuentes"), &id) {
                    f["ajustes"]["method"] = metodo.unwrap_or(suyo.clone());
                });
            }
            if !fin {
                return a.vigilar(id, Some((n + 1, suyo)));
            }
            a.vista.vigilados.remove(&id);
            a.avisar(tf("«{0}» no entrega imagen. Prueba otro método de captura o revisa que la pantalla esté conectada.", &[f.s("nombre")]), true);
        });
    }
    /// Al abrir: revisa que las capturas de pantalla tengan una pantalla y entreguen imagen.
    pub fn preparar(&mut self) {
        for f in self.doc.l("fuentes").to_vec().into_iter().filter(|f| f["tipo"] == "monitor_capture") {
            let id = f.s("id").to_string();
            if f["ajustes"].s("monitor_id").is_empty() {
                let quien = id.clone();
                self.motor("opciones", json!({ "tipo": f["tipo"], "ajustes": f["ajustes"] }), move |a, r| {
                    let r = r.unwrap_or_default();
                    let m = r.l("campos").iter().find(|c| c["clave"] == "monitor_id").and_then(|c| c.l("de").iter().find(|x| !x.s("v").is_empty())).map(|x| x["v"].clone());
                    if let Some(m) = m {
                        a.ajuste(|d| if let Some(f) = por_id_mut(lista(d, "fuentes"), &quien) {
                            f["ajustes"]["monitor_id"] = m;
                        });
                    }
                });
            }
            self.vigilar(id, None);
        }
        self.acomodar();
    }
    /// El tamaño real se sabe cuando llega la imagen: recién ahí se acomoda la fuente nueva.
    pub fn acomodar(&mut self) {
        let falta = |i: &Value, s: &App| (i["_obs"].is_object() || i["_ajustar"] == true) && s.tamanos.contains_key(i.s("fuente"));
        if !self.doc.l("escenas").iter().any(|e| e.l("elementos").iter().any(|i| falta(i, self))) {
            return;
        }
        let tam = self.tamanos.clone();
        self.ajuste(|d| {
            let lienzos = d.l("lienzos").to_vec();
            for e in lista(d, "escenas") {
                let (lw, lh) = por_id(&lienzos, e.s("lienzo")).map_or((1920., 1080.), |l| (l.n("w"), l.n("h")));
                for i in lista(e, "elementos") {
                    let Some(&(w, h)) = tam.get(i.s("fuente")) else { continue };
                    if i["_obs"].is_object() {
                        let c = crate::obs::colocar(&i["_obs"], i, w, h);
                        encima(i, c);
                    } else if i["_ajustar"] == true {
                        let k = (lw * 0.6 / w).min(lh * 0.6 / h).min(1.0);
                        let (w, h) = ((w * k).round(), (h * k).round());
                        encima(i, json!({ "w": num(w), "h": num(h), "x": num(((lw - w) / 2.).round()), "y": num(((lh - h) / 2.).round()) }));
                    }
                    let o = i.as_object_mut().unwrap();
                    o.remove("_obs");
                    o.remove("_ajustar");
                }
            }
        });
    }

    // ---- Lo elegido
    pub fn quitar(&mut self) {
        if !self.elegidos.is_empty() {
            self.en_escena("", |l, sel| l.retain(|x| !sel.iter().any(|s| x["id"] == *s)));
            self.elegidos.clear();
        }
    }
    /// Copia: la misma captura en otro lugar no gasta otra captura.
    pub fn duplicar(&mut self) {
        let mut n = vec![];
        self.en_escena("", |l, sel| {
            for s in sel {
                let Some(i) = l.iter().position(|x| x["id"] == *s) else { continue };
                let mut c = l[i].clone();
                let id = uid();
                let (x, y) = (c.n("x") + 30., c.n("y") + 30.);
                encima(&mut c, json!({ "id": id, "x": num(x), "y": num(y) }));
                n.push(id);
                l.insert(i + 1, c);
            }
        });
        if !n.is_empty() {
            self.elegidos = n;
        }
    }
    fn seleccion(&self) -> Vec<Value> {
        self.escena_vista().l("elementos").iter().filter(|x| self.elegidos.iter().any(|s| x["id"] == *s)).cloned().collect()
    }
    pub fn copiar(&mut self) {
        self.portapapeles = self.seleccion();
    }
    /// Con `aparte`, pega fuentes nuevas e independientes: cambiar una no cambia la otra.
    pub fn pegar(&mut self, aparte: bool) {
        let mut l = self.portapapeles.clone();
        l.retain(|x| self.fuente(x.s("fuente")).is_some() || !aparte && por_id(self.doc.l("escenas"), x.s("fuente")).is_some());
        if l.is_empty() {
            return;
        }
        let mut usados = nombres(self.doc.l("fuentes"));
        let mut nuevas = vec![];
        for x in &mut l {
            x["id"] = uid().into();
            if aparte {
                let mut f = self.fuente(x.s("fuente")).cloned().unwrap();
                let id = uid();
                let nombre = libre(f.s("nombre"), &usados);
                encima(&mut f, json!({ "id": id, "nombre": nombre }));
                usados.push(f.s("nombre").into());
                lista(&mut f, "filtros").iter_mut().for_each(|y| y["id"] = uid().into());
                encima(x, json!({ "fuente": id, "x": num(x.n("x") + 30.), "y": num(x.n("y") + 30.) }));
                nuevas.push(f);
            }
        }
        self.elegidos = l.iter().map(|x| x.s("id").into()).collect();
        let esc = self.escena_vista().s("id").to_string();
        self.cambio(|d| {
            lista(d, "fuentes").extend(nuevas);
            if let Some(e) = por_id_mut(lista(d, "escenas"), &esc) {
                lista(e, "elementos").extend(l);
            }
        });
    }
    /// La fuente a la que se le copian o pegan filtros.
    pub fn con_filtros(&self) -> Option<&Value> {
        self.panel.as_ref().and_then(|p| self.fuente(&p.id)).or(self.elegido().and_then(|e| self.fuente(e.s("fuente"))))
    }
    pub fn copiar_filtros(&mut self) {
        self.filtros = self.con_filtros().map_or(vec![], |f| f.l("filtros").to_vec());
    }
    pub fn pegar_filtros(&mut self) {
        let Some(id) = self.con_filtros().map(|f| f.s("id").to_string()) else { return };
        let mut l = self.filtros.clone();
        l.iter_mut().for_each(|x| x["id"] = uid().into());
        self.a_fuente("", &id, |f| lista(f, "filtros").extend(l));
    }
    pub fn a_fuente(&mut self, clave: &str, id: &str, f: impl FnOnce(&mut Value)) {
        self.cambio_en(clave, |d| por_id_mut(lista(d, "fuentes"), id).map(f));
    }
    /// Cambia el nombre de una escena, de un elemento de la escena a la vista o de una fuente. Sirve mientras se escribe: todo se deshace de una vez.
    pub fn renombrar(&mut self, id: &str, nombre: &str) {
        let n = nombre.trim();
        if n.is_empty() {
            return;
        }
        let clave = format!("nombre{id}");
        if por_id(self.doc.l("escenas"), id).is_some() {
            return self.cambio_en(&clave, |d| drop(por_id_mut(lista(d, "escenas"), id).map(|e| e["nombre"] = n.into())));
        }
        let Some(e) = por_id(self.escena_vista().l("elementos"), id).cloned() else { return self.a_fuente(&clave, id, |f| f["nombre"] = n.into()) };
        // Las partes de una misma pantalla tienen nombre propio; el resto comparte el de la fuente.
        let f = e.s("fuente").to_string();
        let propio = !e.s("nombre").is_empty() || self.fuente(&f).is_none() || self.doc.l("escenas").iter().any(|e| e.l("elementos").iter().filter(|x| x["fuente"] == f.as_str()).count() > 1);
        if !propio {
            return self.a_fuente(&clave, &f, |x| x["nombre"] = n.into());
        }
        let esc = self.escena_vista().s("id").to_string();
        self.cambio_en(&clave, |d| if let Some(x) = por_id_mut(lista(d, "escenas"), &esc).and_then(|e| por_id_mut(lista(e, "elementos"), id)) { x["nombre"] = n.into() });
    }
    /// Sube (1) o baja (-1) lo elegido una capa.
    pub fn subir(&mut self, paso: i64) {
        self.en_escena("", |l, sel| {
            let es = |x: &Value| sel.iter().any(|s| x["id"] == *s);
            let n = l.len() as i64;
            let orden: Vec<i64> = if paso > 0 { (0..n).rev().collect() } else { (0..n).collect() };
            for i in orden {
                let j = i + paso;
                if es(&l[i as usize]) && j >= 0 && j < n && !es(&l[j as usize]) {
                    l.swap(i as usize, j as usize);
                }
            }
        });
    }
    pub fn al_frente(&mut self, si: bool) {
        self.en_escena("", |l, sel| l.sort_by_key(|x| sel.iter().any(|s| x["id"] == *s) == si));
    }
    pub fn empujar(&mut self, dx: f64, dy: f64) {
        self.a_elegidos("empujar", |x| {
            if !x.si("fijo") {
                x["x"] = num(x.n("x") + dx);
                x["y"] = num(x.n("y") + dy);
            }
        });
    }
    pub fn colocar(&mut self, que: &str) {
        let (lw, lh, tam) = (self.lienzo_actual().n("w"), self.lienzo_actual().n("h"), self.tamanos.clone());
        self.a_elegidos("", |e| {
            let (ew, eh) = (e.n("w"), e.n("h"));
            let (w, h) = tam.get(e.s("fuente")).map_or((ew, eh), |s| (s.0 - e.n("izq") - e.n("der"), s.1 - e.n("arr") - e.n("aba")));
            let r = |x: f64| num(x.round());
            let n = match que {
                "ajustar" => {
                    let k = (lw / w).min(lh / h);
                    json!({ "w": r(w * k), "h": r(h * k), "x": r((lw - w * k) / 2.), "y": r((lh - h * k) / 2.), "giro": 0 })
                }
                "llenar" | "estirar" => json!({ "x": 0, "y": 0, "w": r(lw), "h": r(lh), "giro": 0, "encaje": que }),
                "centro" => json!({ "x": r((lw - ew) / 2.), "y": r((lh - eh) / 2.) }),
                "original" => json!({ "x": r(e.n("x") + (ew - w) / 2.), "y": r(e.n("y") + (eh - h) / 2.), "w": r(w), "h": r(h), "encaje": "dentro" }),
                "reiniciar" => json!({ "giro": 0, "espejo": false, "volteo": false, "izq": 0, "arr": 0, "der": 0, "aba": 0, "encaje": "dentro" }),
                "espejo" | "volteo" => json!({ que: !e.si(que) }),
                _ => json!({ "giro": num((e.n("giro") + 90.) % 360.) }),
            };
            encima(e, n);
        });
    }
    /// Junta lo elegido en una escena interna, que se mueve como una sola cosa.
    pub fn agrupar(&mut self) {
        let (l, id, sel, esc) = (self.lienzo_actual().clone(), uid(), self.seleccion(), self.escena_vista().s("id").to_string());
        if sel.is_empty() {
            return;
        }
        let e = elemento(&id, 0., 0., l.n("w"), l.n("h"));
        let nombre = libre(&t("Grupo"), &nombres(self.doc.l("escenas")));
        let elegido = e.s("id").to_string();
        self.cambio(|d| {
            lista(d, "escenas").push(json!({ "id": id, "nombre": nombre, "lienzo": l["id"], "esGrupo": true, "elementos": sel }));
            let x = lista(por_id_mut(lista(d, "escenas"), &esc).unwrap(), "elementos");
            let i = x.iter().position(|y| y["id"] == sel[0]["id"]).unwrap_or(0);
            x.retain(|y| !sel.iter().any(|s| s["id"] == y["id"]));
            x.insert(i.min(x.len()), e);
        });
        self.elegidos = vec![elegido];
    }
    pub fn desagrupar(&mut self) {
        let Some(x) = self.elegido().cloned() else { return };
        let Some(g) = por_id(self.doc.l("escenas"), x.s("fuente")).cloned() else { return };
        let (lw, lh, esc) = (self.lienzo_actual().n("w"), self.lienzo_actual().n("h"), self.escena_vista().s("id").to_string());
        let k = (x.n("w") / lw).min(x.n("h") / lh);
        let (dx, dy) = (x.n("x") + (x.n("w") - lw * k) / 2., x.n("y") + (x.n("h") - lh * k) / 2.);
        let mut n = g.l("elementos").to_vec();
        for i in &mut n {
            encima(i, json!({ "id": uid(), "x": num((dx + i.n("x") * k).round()), "y": num((dy + i.n("y") * k).round()), "w": num((i.n("w") * k).round()), "h": num((i.n("h") * k).round()) }));
        }
        self.elegidos = n.iter().map(|i| i.s("id").into()).collect();
        self.cambio(|d| {
            let l = lista(por_id_mut(lista(d, "escenas"), &esc).unwrap(), "elementos");
            let at = l.iter().position(|q| q["id"] == x["id"]).unwrap_or(0);
            l.splice(at..=at, n);
            if g.si("esGrupo") && !d.l("escenas").iter().any(|q| q.l("elementos").iter().any(|i| i["fuente"] == g["id"])) {
                lista(d, "escenas").retain(|q| q["id"] != g["id"]);
            }
        });
    }

    // ---- Lienzos y destinos
    pub fn alternar_lienzo(&mut self, id: &str) {
        let activos: Vec<_> = self.doc.l("lienzos").iter().filter(|l| l.on()).map(|l| l.s("id").to_string()).collect();
        let on = activos.iter().any(|x| x == id);
        if on && activos.len() == 1 {
            return;
        }
        if self.en_marcha("") {
            return self.avisar("Detén la transmisión y la grabación para cambiar los lienzos.", false);
        }
        self.ajuste(|d| por_id_mut(lista(d, "lienzos"), id).map(|l| l["on"] = (!on).into()));
        self.lienzo = if on { activos.into_iter().find(|x| x != id).unwrap() } else { id.into() };
        self.elegidos.clear();
    }
    pub fn agregar_destino(&mut self, nombre: &str) {
        let (id, s) = (uid(), sitio(nombre));
        let d = json!({ "id": id, "nombre": if nombre == "Otro" { t("Servidor propio") } else { nombre.into() }, "sitio": nombre, "url": s.url, "on": true, "lienzo": if nombre == "TikTok" { json!("v") } else { self.doc["lienzos"][0]["id"].clone() } });
        self.ajuste(|x| {
            // TikTok sale en vertical: si su lienzo no existe, va en el primero.
            let mut d = d;
            match por_id_mut(lista(x, "lienzos"), d.s("lienzo")) {
                Some(l) if nombre == "TikTok" => l["on"] = true.into(),
                Some(_) => {}
                None => d["lienzo"] = x["lienzos"][0]["id"].clone(),
            }
            lista(x, "destinos").push(d);
        });
        self.abrir_panel("destino", &id);
    }
    pub fn quitar_destino(&mut self, id: &str) {
        if self.salidas.contains_key(&format!("directo:{id}")) {
            return self.avisar("Detén ese directo antes de quitarlo.", false);
        }
        self.ajuste(|x| lista(x, "destinos").retain(|y| y["id"] != id));
        self.panel = self.panel.take().filter(|p| p.id != id);
    }
    pub fn usar_h264(&mut self) {
        self.ajuste(|x| encima(&mut x["salida"], json!({ "codec": "h264", "codificador": "auto" })));
    }

    // ---- Perfiles (cómo se transmite) y colecciones de escenas (qué se ve). El que está en uso vive en el documento; los demás, en disco.
    pub fn nombres_juego(&self, clase: &str) -> Vec<String> {
        let mut l: Vec<String> = self.guardados[clase].as_object().into_iter().flatten().map(|x| x.0.clone()).filter(|n| self.doc[clase] != *n).collect();
        l.push(self.doc.s(clase).into());
        l.sort_by_key(|x| x.to_lowercase());
        l
    }
    fn libre_juego(&mut self) -> bool {
        if self.en_marcha("") {
            self.avisar("Detén la transmisión y la grabación para cambiar de perfil.", false);
        }
        !self.en_marcha("")
    }
    fn guardar_juegos(&mut self) {
        // Una sola escritura con lo último: dos seguidas podrían llegar al disco en otro orden.
        if !std::mem::replace(&mut self.por_guardar, true) {
            slint::Timer::single_shot(std::time::Duration::ZERO, || crate::estado::solo(|a| {
                a.por_guardar = false;
                let datos = a.guardados.clone();
                a.pedir_ya("guardar_guardados", json!({ "datos": datos }), |a, r| if let Err(e) = r { a.avisar(e, true) });
            }));
        }
    }
    fn poner_juego(&mut self, clase: &str, nombre: &str, datos: &Value) {
        let mut d = self.doc.clone();
        encima(&mut d, tomar(datos, clase));
        d[clase] = nombre.into();
        completar(&mut d, &self.carpeta);
        let ids: Vec<Value> = d.l("lienzos").iter().map(|l| l["id"].clone()).collect();
        lista(&mut d, "destinos").iter_mut().filter(|x| !ids.contains(&x["lienzo"])).for_each(|x| x["lienzo"] = ids[0].clone());
        lista(&mut d["grabar"], "lienzos").retain(|x| ids.contains(x));
        // Deshacer guarda escenas y fuentes: al cambiar de colección no debe mezclar las dos.
        if clase == "coleccion" {
            self.olvidar();
        }
        self.elegidos.clear();
        self.previa.clear();
        self.panel = None;
        self.lienzo = por_id(d.l("lienzos"), &self.lienzo).filter(|l| l.on()).unwrap_or(&d["lienzos"][0]).s("id").into();
        self.doc = d;
        self.enviar();
    }
    pub fn usar_juego(&mut self, clase: &str, nombre: &str) {
        if self.doc[clase] == nombre || !self.guardados[clase][nombre].is_object() || !self.libre_juego() {
            return;
        }
        // La copia se queda también en `guardados`: si la app se cierra antes de escribir el documento, el perfil no se pierde.
        let datos = self.guardados[clase][nombre].clone();
        self.guardados[clase][self.doc.s(clase)] = tomar(&self.doc, clase);
        self.poner_juego(clase, nombre, &datos);
        self.guardar_juegos();
    }
    fn pedir_nombre(&mut self, clase: &'static str, titulo: &str, valor: String, f: impl Fn(&mut App, &str) + 'static) {
        let antes = valor.clone();
        self.preguntar(&t(titulo), Some(valor), vec![], "", move |a, n| {
            let n = n.trim();
            if n.is_empty() {
                return Some(t("Escribe un nombre."));
            }
            if n != antes && a.nombres_juego(clase).iter().any(|x| x == n) {
                return Some(t("Ya existe uno con ese nombre."));
            }
            f(a, n);
            None
        });
    }
    pub fn preguntar(&mut self, titulo: &str, valor: Option<String>, opciones: Vec<String>, si: &str, f: impl Fn(&mut App, &str) -> Option<String> + 'static) {
        self.pregunta = Some(crate::estado::Pregunta { titulo: titulo.into(), valor, opciones, si: t(if si.is_empty() { "Aceptar" } else { si }), error: String::new(), f: Rc::new(f) });
        crate::paneles::abrir_pregunta(self);
    }
    pub fn crear_juego(&mut self, clase: &'static str, duplicar: bool) {
        if !self.libre_juego() {
            return;
        }
        let titulo = if duplicar { "Duplicar" } else if clase == "perfil" { "Nuevo perfil" } else { "Nueva colección" };
        let valor = if duplicar { format!("{} 2", self.doc.s(clase)) } else { String::new() };
        self.pedir_nombre(clase, titulo, valor, move |a, n| {
            let actual = tomar(&a.doc, clase);
            let datos = if duplicar {
                actual.clone()
            } else {
                let mut d = nuevo(a.windows());
                completar(&mut d, &a.carpeta);
                // Los destinos son de la persona: un perfil nuevo empieza con los mismos, para no tener que poner las claves otra vez.
                d["destinos"] = a.doc["destinos"].clone();
                tomar(&d, clase)
            };
            a.guardados[clase][a.doc.s(clase)] = actual;
            a.poner_juego(clase, n, &datos);
            a.guardar_juegos();
        });
    }
    pub fn renombrar_juego(&mut self, clase: &'static str) {
        let v = self.doc.s(clase).to_string();
        self.pedir_nombre(clase, "Cambiar el nombre", v, move |a, n| {
            let antes = a.doc.s(clase).to_string();
            a.ajuste(|d| d[clase] = n.into());
            // Que la copia guardada con el nombre de antes no aparezca como si fuera otro.
            if antes != n && a.guardados[clase].as_object_mut().is_some_and(|m| m.remove(&antes).is_some()) {
                a.guardar_juegos();
            }
        });
    }
    pub fn borrar_juego(&mut self, clase: &'static str) {
        let n = self.doc.s(clase).to_string();
        let Some(otro) = self.nombres_juego(clase).into_iter().find(|x| *x != n) else { return self.avisar("Tiene que quedar al menos uno.", false) };
        if self.libre_juego() {
            let q = tf(if clase == "perfil" { "¿Borrar el perfil «{0}»?" } else { "¿Borrar la colección «{0}» con sus escenas?" }, &[&n]);
            self.preguntar(&q, None, vec![], "Borrar", move |a, _| {
                a.usar_juego(clase, &otro);
                a.guardados[clase].as_object_mut().unwrap().remove(&n);
                a.guardar_juegos();
                None
            });
        }
    }
    pub fn exportar_juego(&mut self, clase: &'static str) {
        let nombre = self.doc.s(clase).to_string();
        let archivo = format!("{}.nora", nombre.replace(['\\', '/', ':', '*', '?', '"', '<', '>', '|'], "-"));
        self.pedir_ya("elegir", json!({ "ventana": crate::ventana::manija(), "modo": "guardar", "nombre": archivo, "filtros": [["Nora's Broadcaster", ["nora"]]] }), move |a, r| {
            let Some(ruta) = a.ruta_elegida(r) else { return };
            let mut x = json!({ "nora": clase, "nombre": nombre });
            encima(&mut x, tomar(&a.doc, clase));
            // Las claves no están en el documento: el archivo se puede compartir sin miedo.
            a.pedir_ya("escribir_archivo", json!({ "ruta": ruta, "texto": serde_json::to_string_pretty(&x).unwrap() }), |a, r| match r {
                Ok(_) => a.avisar("Guardado sin tus claves de transmisión.", false),
                Err(e) => a.avisar(e, true),
            });
        });
    }
    pub fn importar_juego(&mut self) {
        if !self.libre_juego() {
            return;
        }
        self.pedir_ya("elegir", json!({ "ventana": crate::ventana::manija(), "modo": "abrir", "filtros": [["Nora's Broadcaster", ["nora", "json"]]] }), |a, r| {
            let Some(ruta) = a.ruta_elegida(r) else { return };
            a.leer_json(ruta, |a, ruta, x| {
                let archivo = ruta.rsplit(['/', '\\']).next().unwrap_or("").rsplit_once('.').map_or("", |n| n.0).to_string();
                let base = if x.s("nombre").is_empty() { archivo } else { x.s("nombre").into() };
                // Los archivos de antes traían todo junto: se separa en sus dos partes.
                let clases = match x.s("nora") { "" => vec!["coleccion", "perfil"], "perfil" => vec!["perfil"], _ => vec!["coleccion"] };
                if clases.iter().any(|c| partes(c).iter().any(|k| x[*k].is_null() && !matches!(*k, "fps_den" | "fps_tipo" | "repeticion"))) {
                    return a.avisar("Ese archivo no es de Nora’s Broadcaster.", true);
                }
                // Si trae las dos partes basta un aviso, el de la colección.
                let nombres: Vec<_> = clases.iter().map(|c| a.sumar_juego(c, &base, &x)).collect();
                a.avisar_importado(clases[0], nombres.into_iter().next().flatten());
            });
        });
    }
    /// El archivo que se eligió. Si el diálogo falló lo dice; si se canceló, no hay nada que decir.
    fn ruta_elegida(&mut self, r: Result<Value, String>) -> Option<String> {
        match r {
            Ok(l) => l[0].as_str().map(String::from),
            Err(e) => {
                self.avisar(e, true);
                None
            }
        }
    }
    fn leer_json(&mut self, ruta: String, f: impl FnOnce(&mut App, String, Value) + 'static) {
        self.pedir_ya("leer_archivo", json!({ "ruta": ruta }), move |a, r| match r.map(|x| serde_json::from_str(x.as_str().unwrap_or(""))) {
            Ok(Ok(x)) => f(a, ruta, x),
            Ok(Err(_)) => a.avisar("Ese archivo está dañado.", true),
            Err(e) => a.avisar(e, true),
        });
    }
    /// Lo guarda y lo pone en uso. Devuelve con qué nombre quedó, si se pudo usar.
    fn sumar_juego(&mut self, clase: &str, base: &str, datos: &Value) -> Option<String> {
        let n = libre(base, &self.nombres_juego(clase));
        self.guardados[clase][&n] = tomar(datos, clase);
        // Primero queda guardado; después se pone en uso.
        self.guardar_juegos();
        self.usar_juego(clase, &n);
        (self.doc[clase] == n).then_some(n)
    }
    fn avisar_importado(&mut self, clase: &str, n: Option<String>) {
        if let Some(n) = n {
            self.avisar(tf(if clase == "perfil" { "Perfil «{0}» importado y en uso. No trae escenas ni claves de transmisión: las claves se ponen otra vez en cada destino." } else { "Colección «{0}» importada y en uso." }, &[&n]), false);
        }
    }
    /// Trae las escenas de OBS. Lo que no exista aquí se avisa.
    pub fn traer_obs(&mut self, nombre: String, ruta: String) {
        if !self.libre_juego() {
            return;
        }
        self.leer_json(ruta, move |a, _, x| {
            let tipos = |k: &str| a.tipos.l(k).iter().map(|x| x.s("tipo")).collect::<Vec<_>>();
            match crate::obs::desde_obs(&x, &tipos("fuentes"), &tipos("filtros"), a.doc.l("lienzos"), &a.doc["transicion"]) {
                Ok((d, faltan)) => {
                    let n = a.sumar_juego("coleccion", &nombre, &d);
                    a.avisar_importado("coleccion", n);
                    a.acomodar();
                    if !faltan.is_empty() {
                        a.avisar(tf("Esto de OBS no se pudo traer: {0}", &[&faltan.join(", ")]), true);
                    }
                }
                Err(e) => a.avisar(e, true),
            }
        });
    }

    // ---- Botones que piden un segundo clic
    pub fn pedir_dos(&mut self, que: &str, hace_falta: bool, f: impl FnOnce(&mut App)) {
        if hace_falta && self.seguro != que {
            self.seguro = que.into();
            let (que, at) = (que.to_string(), ahora_ms());
            self.vista.seguro_at = at;
            return luego(3000, move |a| if a.seguro == que && a.vista.seguro_at == at { a.seguro.clear() });
        }
        self.seguro.clear();
        f(self);
    }
}
fn partes(clase: &str) -> &'static [&'static str] {
    if clase == "perfil" { &["fps", "fps_den", "fps_tipo", "salida", "grabar", "repeticion", "destinos"] } else { &["lienzos", "fuentes", "escenas", "transicion"] }
}
fn tomar(d: &Value, clase: &str) -> Value {
    Value::Object(partes(clase).iter().filter(|k| !d[**k].is_null()).map(|k| (k.to_string(), d[*k].clone())).collect())
}
