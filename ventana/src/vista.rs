//! La vista previa. La imagen la dibuja el motor en una ventana propia encima del hueco; aquí solo se decide qué hace el ratón.
use crate::documento::*;
use crate::estado::{solo, App};
use crate::geometria::{self as g, Caja, Iman, Tam};
use crate::idioma::t;
use serde_json::{json, Value};
use std::collections::{HashMap, HashSet};
use std::rc::Rc;

#[derive(Default)]
pub struct Vista {
    /// Lugar de cada vista en la ventana, en píxeles de verdad.
    pub zonas: HashMap<String, [i32; 4]>,
    ultimo: HashMap<String, Value>,
    guias: Vec<[f64; 4]>,
    rect: Option<[f64; 4]>,
    cursor: String,
    tomado: Option<Tomado>,
    pedido: bool,
    pub vigilados: HashSet<String>,
    pub seguro_at: i64,
}
impl Vista {
    /// Si el motor se reinició hay que pedirle las vistas de nuevo.
    pub fn olvidar(&mut self) {
        self.ultimo.clear();
    }
}
#[derive(Clone, Copy, PartialEq)]
enum Que {
    Parte,
    Mover,
    Giro,
    Recorte,
    Tamano,
}
#[derive(Clone)]
struct Tomado {
    que: Que,
    escena: String,
    e: Value,
    i: usize,
    x: f64,
    y: f64,
    sel: Vec<Value>,
    otros: Vec<Caja>,
    clave: String,
    lejos: bool,
}
const MARGEN: f64 = 10.0;
/// Una vista en pantalla: su nombre, su lienzo y su modo.
pub struct Hoja {
    pub id: String,
    pub lienzo: Value,
    pub modo: &'static str,
}
fn seguras(w: f64, h: f64) -> Vec<Value> {
    // En vertical, la app tapa arriba el nombre y abajo el chat y los botones.
    let [i, s, d, b] = if h > w { [0.04, 0.1, 0.16, 0.28] } else { [0.05; 4] };
    let (x1, y1, x2, y2) = (w * i, h * s, w * (1. - d), h * (1. - b));
    [[x1, y1, x2, y1], [x2, y1, x2, y2], [x2, y2, x1, y2], [x1, y2, x1, y1], [w / 2., h / 2. - 20., w / 2., h / 2. + 20.], [w / 2. - 20., h / 2., w / 2. + 20., h / 2.]].map(|[a, b, c, d]| g::linea(a, b, c, d, 1.0, 0x66ffffff)).to_vec()
}
impl App {
    pub fn hojas(&self) -> Vec<Hoja> {
        let h = |l: &Value, modo: &'static str| Hoja { id: format!("{modo}-{}", l.s("id")), lienzo: l.clone(), modo };
        if self.ui("estudio") {
            let l = self.lienzo_actual();
            vec![h(l, "previa"), h(l, "programa")]
        } else {
            self.doc.l("lienzos").iter().filter(|l| l.on()).map(|l| h(l, "vivo")).collect()
        }
    }
    /// Píxeles de pantalla por píxel del lienzo.
    fn escala(&self, h: &Hoja) -> f64 {
        let z = self.vista.zonas.get(&h.id).copied().unwrap_or_default();
        let k = ((z[2] as f64 - 2. * MARGEN) / h.lienzo.n("w")).min((z[3] as f64 - 2. * MARGEN) / h.lienzo.n("h"));
        if k > 0.0 { k } else { 1.0 }
    }
    fn tam(&self, e: &Value) -> Tam {
        self.tamanos.get(e.s("fuente")).copied()
    }
    /// Pide las vistas en el próximo cuadro. Mover el ratón rápido no debe pedir más.
    pub fn pedir_vistas(&mut self) {
        if !std::mem::replace(&mut self.vista.pedido, true) {
            slint::Timer::single_shot(std::time::Duration::from_millis(12), || solo(App::mandar_vistas));
        }
    }
    fn mandar_vistas(&mut self) {
        self.vista.pedido = false;
        if !self.listo {
            return;
        }
        let (tapada, ventana) = (!self.pagina.is_empty() || self.pregunta.is_some(), crate::ventana::manija());
        let hojas = self.hojas();
        let idas: Vec<_> = self.vista.ultimo.keys().filter(|k| !hojas.iter().any(|h| h.id == **k)).cloned().collect();
        for id in idas {
            let o = self.vista.ultimo.remove(&id).unwrap();
            self.vista.zonas.remove(&id);
            self.motor("vista", json!({ "vista": id, "lienzo": o["lienzo"], "cerrar": true, "ventana": ventana }), |_, _| crate::ventana::repintar());
        }
        for h in hojas {
            let Some(z) = self.vista.zonas.get(&h.id).copied() else { continue };
            let k = self.escala(&h);
            let (w, alto) = (h.lienzo.n("w"), h.lienzo.n("h"));
            let edita = h.modo != "programa" && h.lienzo["id"] == self.lienzo;
            let mut l = if self.ui("guias") { seguras(w, alto) } else { vec![] };
            if edita {
                let act: Vec<_> = self.escena_vista().l("elementos").iter().filter(|e| self.elegidos.iter().any(|x| e["id"] == *x)).collect();
                for e in &act {
                    let c = if act.len() == 1 && e.si("fijo") { 0xff8ea696 } else { 0xff5ae016 };
                    l.extend(g::marco(&Caja::de(e), k, c, act.len() > 1));
                }
                l.extend(self.vista.guias.iter().map(|q| g::linea(q[0], q[1], q[2], q[3], 1.0, 0xff57c8ff)));
                if let Some([a, b, c, d]) = self.vista.rect {
                    l.extend([[a, b, c, b], [c, b, c, d], [c, d, a, d], [a, d, a, b]].map(|q| g::linea(q[0], q[1], q[2], q[3], 2.0, 0xffa8ff7d)));
                }
            }
            let mut o = json!({ "vista": h.id, "lienzo": h.lienzo["id"], "x": z[0], "y": z[1], "w": z[2], "h": z[3], "margen": MARGEN, "on": !tapada && z[2] > 4, "lineas": l, "cursor": if edita { self.vista.cursor.as_str() } else { "" }, "ventana": ventana });
            if h.modo == "previa" {
                o["escena"] = self.escena_de(&h.lienzo)["id"].clone();
            }
            if self.vista.ultimo.get(&h.id) != Some(&o) {
                let antes = self.vista.ultimo.insert(h.id.clone(), o.clone());
                // Si la imagen se movió o se achicó, lo que tapaba hay que dibujarlo de nuevo.
                let descubre = tapada || antes.is_some_and(|a| ["x", "y", "w", "h"].iter().any(|k| a[*k] != o[*k]));
                let id = h.id;
                self.motor("vista", o, move |a, r| {
                    if r.is_err() {
                        a.vista.ultimo.remove(&id);
                    }
                    if descubre {
                        crate::ventana::repintar();
                    }
                });
            }
        }
    }
    /// Lo que hizo el ratón sobre la imagen. Devuelve si hay que volver a pintar los paneles.
    pub fn raton(&mut self, v: &Value) -> bool {
        let Some(h) = self.hojas().into_iter().find(|h| v["vista"] == h.id && h.modo != "programa") else { return false };
        let (que, mueve) = (v.s("que"), v["que"] == "mueve");
        let antes = (self.vista.cursor.clone(), self.vista.tomado.is_some());
        match que {
            "baja" => {
                crate::menus::cerrar();
                if !std::mem::take(&mut self.nombrando).is_empty() {
                    crate::ventana::con_ventana(|v| v.invoke_soltar_teclado());
                }
                self.baja(&h, v);
            }
            "mueve" => self.mueve(&h, v),
            "sube" => self.sube(v),
            "doble" => {
                if let Some(f) = self.elegido().map(|e| e.s("fuente").to_string()).filter(|f| self.fuente(f).is_some()) {
                    self.abrir_panel("propiedades", &f);
                }
            }
            _ => return false,
        }
        if mueve && (antes.1 || antes.0 != self.vista.cursor) {
            self.pedir_vistas();
        }
        // Mientras se arrastra solo cambian los números de la posición, si están a la vista.
        !mueve || antes.1 && self.panel.as_ref().is_some_and(|p| p.clase == "posicion")
    }
    fn tocado(&self, h: &Hoja, x: f64, y: f64) -> Option<&Value> {
        self.escena_de(&h.lienzo).l("elementos").iter().rev().find(|e| e.on() && !e.si("fijo") && Caja::de(e).dentro(x, y))
    }
    fn baja(&mut self, h: &Hoja, v: &Value) {
        let (x, y, k) = (v.n("x"), v.n("y"), self.escala(h));
        if self.lienzo != h.lienzo.s("id") {
            self.lienzo = h.lienzo.s("id").into();
            self.elegidos.clear();
        }
        let uno = self.elegido().filter(|_| self.elegidos.len() == 1).cloned();
        let bajo = self.tocado(h, x, y).cloned();
        let id = |e: &Value| e.s("id").to_string();
        if v["boton"] == 2 {
            match &bajo {
                Some(e) if !self.elegidos.contains(&id(e)) => self.elegidos = vec![id(e)],
                None => {
                    self.elegidos.clear();
                    self.panel = None;
                }
                _ => {}
            }
            let z = self.vista.zonas.get(&h.id).copied().unwrap_or_default();
            let en = |i: usize, t: f64, p: f64| z[i] as f64 + (z[i + 2] as f64 - t * k) / 2. + p * k;
            return crate::menus::elemento(self, (en(0, h.lienzo.n("w"), x) as i32, en(1, h.lienzo.n("h"), y) as i32));
        }
        if self.ui("bloqueo") {
            self.elegidos = bajo.iter().map(id).collect();
            return;
        }
        let escena = self.escena_vista().s("id").to_string();
        let base = |que, e: &Value| Tomado { que, escena: escena.clone(), e: e.clone(), i: 0, x, y, sel: vec![], otros: vec![], clave: uid(), lejos: false };
        // Shift nunca recorta: estira. Alt recorta desde un tirador y, fuera de ellos, elige una parte.
        let agarra = uno.as_ref().is_some_and(|e| !e.si("fijo") && g::tirador(&Caja::de(e), x, y, k).is_some());
        if v.si("alt") && !agarra || self.eligiendo {
            let todos = self.escena_vista().l("elementos");
            let e = uno.filter(|e| Caja::de(e).dentro(x, y)).or_else(|| todos.iter().rev().find(|e| e.on() && Caja::de(e).dentro(x, y) && self.tam(e).is_some()).cloned());
            let Some(e) = e else {
                self.eligiendo = false;
                return self.avisar("Empieza a arrastrar sobre una pantalla, juego o cámara.", false);
            };
            self.vista.tomado = Some(base(Que::Parte, &e));
            return;
        }
        if let Some(e) = uno.filter(|e| !e.si("fijo")) {
            if let Some(i) = g::tirador(&Caja::de(&e), x, y, k) {
                let que = if i == g::GIRO { Que::Giro } else if v.si("alt") && !v.si("shift") { Que::Recorte } else { Que::Tamano };
                self.vista.tomado = Some(Tomado { i, ..base(que, &e) });
                return;
            }
        }
        let Some(e) = bajo else {
            if !v.si("ctrl") {
                self.elegidos.clear();
                self.panel = None;
            }
            return;
        };
        let (id, esta) = (id(&e), self.elegidos.contains(&id(&e)));
        if v.si("ctrl") {
            if esta { self.elegidos.retain(|x| *x != id) } else { self.elegidos.push(id) }
        } else if !esta {
            self.elegidos = vec![id];
        }
        let es = |x: &Value| self.elegidos.iter().any(|s| x["id"] == *s);
        let l = self.escena_vista().l("elementos");
        let t = Tomado { sel: l.iter().filter(|x| es(x) && !x.si("fijo")).cloned().collect(), otros: l.iter().filter(|x| x.on() && !es(x)).map(Caja::de).collect(), ..base(Que::Mover, &e) };
        self.vista.tomado = Some(t);
    }
    fn mueve(&mut self, h: &Hoja, v: &Value) {
        let (x, y, k) = (v.n("x"), v.n("y"), self.escala(h));
        let (lw, lh) = (h.lienzo.n("w"), h.lienzo.n("h"));
        if self.vista.tomado.is_none() || v["boton"] != 0 {
            let uno = self.elegido().filter(|e| self.elegidos.len() == 1 && !e.si("fijo") && h.lienzo["id"] == self.lienzo).map(Caja::de);
            let i = uno.and_then(|e| g::tirador(&e, x, y, k));
            self.vista.cursor = match i {
                _ if self.eligiendo => "cruz",
                Some(g::GIRO) => "mano",
                Some(i) => if uno.unwrap().giro != 0.0 { "mover" } else { g::TIRADORES[i].2 },
                None if v.si("alt") => "cruz",
                None => if self.tocado(h, x, y).is_some() { "mover" } else { "" },
            }
            .into();
            return;
        }
        let mut tm = self.vista.tomado.clone().unwrap();
        let ui = &self.doc["interfaz"];
        let iman = ui.si("iman") && !v.si("ctrl");
        let (fuerza, bordes, centro, fuentes) = (ui.n("iman_fuerza"), ui.si("iman_bordes"), ui.si("iman_centro"), ui.si("iman_fuentes"));
        let mut cambios: Vec<(Value, Value)> = vec![];
        let e = Caja::de(&tm.e);
        let cuadro = |c: &Caja| json!({ "x": num(c.x.round()), "y": num(c.y.round()), "w": num(c.w.round()), "h": num(c.h.round()) });
        match tm.que {
            Que::Parte => {
                self.vista.rect = Some([tm.x, tm.y, x, y]);
                return;
            }
            Que::Mover => {
                // Un clic con pulso no debe mover nada.
                if !tm.lejos && (x - tm.x).hypot(y - tm.y) * k < 4.0 {
                    return;
                }
                tm.lejos = true;
                self.vista.tomado = Some(tm.clone());
                if tm.sel.is_empty() {
                    return;
                }
                let sel: Vec<_> = tm.sel.iter().map(Caja::de).collect();
                let (dx, dy, guias) = g::mover(&sel, &tm.otros, lw, lh, x - tm.x, y - tm.y, &Iman { tol: if iman { fuerza / k } else { 0.0 }, bordes, centro, fuentes });
                self.vista.guias = guias;
                cambios.extend(tm.sel.iter().map(|s| (s["id"].clone(), json!({ "x": num((s.n("x") + dx).round()), "y": num((s.n("y") + dy).round()) }))));
            }
            Que::Giro => {
                let (cx, cy) = e.centro();
                let mut a = (y - cy).atan2(x - cx).to_degrees() + 90.0;
                let p = (a / 45.0).round() * 45.0;
                if iman && (a - p).abs() < 5.0 {
                    a = p;
                }
                cambios.push((tm.e["id"].clone(), json!({ "giro": num((a.rem_euclid(360.0) * 10.0).round() / 10.0) })));
            }
            Que::Recorte => {
                let n = g::recortar(&e, self.tam(&tm.e), tm.i, x, y);
                let mut c = cuadro(&n);
                encima(&mut c, json!({ "izq": num(n.izq), "arr": num(n.arr), "der": num(n.der), "aba": num(n.aba) }));
                cambios.push((tm.e["id"].clone(), c));
            }
            Que::Tamano => {
                let pega = |p: f64, n: f64| [(bordes, 0.0), (bordes, n), (centro, n / 2.0)].iter().find(|(si, l)| iman && e.giro == 0.0 && *si && (p - l).abs() * k < fuerza).map_or(p, |x| x.1);
                let libre = v.si("shift");
                let de = g::para_estirar(&e, self.tam(&tm.e), tm.i, libre);
                let mut c = cuadro(&g::estirar(&de, tm.i, pega(x, lw), pega(y, lh), libre));
                // También al soltar Shift a medio camino, para volver a como estaba.
                let encaje = if de.encaje != e.encaje { json!("estirar") } else { tm.e.get("encaje").cloned().unwrap_or(json!("dentro")) };
                encima(&mut c, json!({ "encaje": encaje, "izq": num(de.izq), "arr": num(de.arr), "der": num(de.der), "aba": num(de.aba) }));
                cambios.push((tm.e["id"].clone(), c));
            }
        }
        self.cambio_en(&tm.clave, |d| {
            let Some(l) = por_id_mut(lista(d, "escenas"), &tm.escena).map(|e| lista(e, "elementos")) else { return };
            for (id, c) in cambios {
                if let Some(e) = l.iter_mut().find(|e| e["id"] == id) {
                    encima(e, c);
                    // Ya tiene el lugar que eligió la persona: cuando llegue la primera imagen no se vuelve a acomodar sola.
                    if let Some(o) = e.as_object_mut() {
                        o.remove("_ajustar");
                    }
                }
            }
        });
    }
    fn sube(&mut self, v: &Value) {
        let tm = self.vista.tomado.take();
        self.vista.guias.clear();
        let Some(tm) = tm.filter(|t| t.que == Que::Parte) else { return };
        self.vista.rect = None;
        self.eligiendo = false;
        let Some(p) = g::parte(&Caja::de(&tm.e), self.tam(&tm.e), tm.x, tm.y, v.n("x"), v.n("y")) else { return };
        let (id, mut n) = (uid(), tm.e.clone());
        encima(&mut n, json!({ "id": id, "giro": 0, "encaje": "dentro", "nombre": format!("{} {}", t("Parte de"), self.nombre_de(tm.e.s("fuente"))), "x": num(p.x.round()), "y": num(p.y.round()), "w": num(p.w.round()), "h": num(p.h.round()), "izq": num(p.izq), "arr": num(p.arr), "der": num(p.der), "aba": num(p.aba) }));
        let (esc, viejo) = (tm.escena.clone(), tm.e.s("id").to_string());
        self.cambio(|d| if let Some(e) = por_id_mut(lista(d, "escenas"), &esc) {
            let l = lista(e, "elementos");
            let i = l.iter().position(|x| x["id"] == viejo).map_or(l.len(), |i| i + 1);
            l.insert(i, n);
        });
        self.elegidos = vec![id];
        // Arriba del original no se nota: se ofrece esconder el resto.
        self.avisar_con("Parte creada. Arrástrala a su lugar.", false, Some((t("Ocultar el resto"), Rc::new(move |a: &mut App| {
            a.cambio(|d| por_id_mut(lista(d, "escenas"), &esc).and_then(|e| por_id_mut(lista(e, "elementos"), &viejo)).map(|e| e["on"] = false.into()));
        }))));
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn arrastrar_el_lado_derecho_llena_lo_negro() {
        let mut a = App::default();
        a.lienzo = "h".into();
        a.doc = json!({ "interfaz": { "iman": true, "iman_fuerza": 10, "iman_bordes": true }, "fuentes": [{ "id": "p", "tipo": "monitor_capture" }],
            "lienzos": [{ "id": "h", "w": 1920, "h": 1080, "on": true, "escena": "e" }],
            "escenas": [{ "id": "e", "lienzo": "h", "elementos": [crate::documento::elemento("p", 0., 0., 1440., 1080.)] }] });
        a.tamanos.insert("p".into(), (1280., 960.));
        a.elegidos = vec![a.doc["escenas"][0]["elementos"][0].s("id").into()];
        let h = a.hojas()[0].id.clone();
        a.vista.zonas.insert(h.clone(), [0, 0, 960, 540]);
        for (que, x) in [("baja", 1440), ("mueve", 1700), ("mueve", 1912), ("sube", 1912)] {
            a.raton(&json!({ "vista": h, "que": que, "x": x, "y": 540, "boton": 0 }));
        }
        let e = &a.doc["escenas"][0]["elementos"][0];
        assert_eq!((e.n("x"), e.n("y"), e.n("w"), e.n("h"), e.s("encaje")), (0., 0., 1920., 1080., "estirar"));
        // Deshacer lo deja como estaba, de una vez.
        a.volver(false);
        let e = &a.doc["escenas"][0]["elementos"][0];
        assert_eq!((e.n("w"), e.s("encaje")), (1440., "dentro"));
    }
    #[test]
    fn mover_antes_de_la_primera_imagen_se_respeta() {
        let mut a = App::default();
        a.lienzo = "h".into();
        let mut e = crate::documento::elemento("j", 480., 270., 960., 540.);
        e["_ajustar"] = true.into();
        a.doc = json!({ "interfaz": {}, "fuentes": [{ "id": "j", "tipo": "game_capture" }], "lienzos": [{ "id": "h", "w": 1920, "h": 1080, "on": true, "escena": "e" }],
            "escenas": [{ "id": "e", "lienzo": "h", "elementos": [e] }] });
        let h = a.hojas()[0].id.clone();
        a.vista.zonas.insert(h.clone(), [0, 0, 960, 540]);
        for (que, x) in [("baja", 900), ("mueve", 600), ("mueve", 500), ("sube", 500)] {
            a.raton(&json!({ "vista": h, "que": que, "x": x, "y": 540, "boton": 0 }));
        }
        assert_eq!(a.doc["escenas"][0]["elementos"][0].n("x"), 80.);
        // Llega la imagen del juego: no vuelve al centro.
        a.tamanos.insert("j".into(), (1920., 1080.));
        a.acomodar();
        assert_eq!(a.doc["escenas"][0]["elementos"][0].n("x"), 80.);
    }
}
