//! Cuentas de la vista previa: qué se toca, mover, cambiar tamaño, recortar, girar e imán.
use crate::documento::Lee;
use serde_json::{json, Value};

/// Un elemento de la escena, en números.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Caja {
    pub x: f64,
    pub y: f64,
    pub w: f64,
    pub h: f64,
    pub giro: f64,
    pub izq: f64,
    pub arr: f64,
    pub der: f64,
    pub aba: f64,
    /// 0 dentro, 1 llenar, 2 estirar, 3 original.
    pub encaje: u8,
}
impl Caja {
    pub fn de(e: &Value) -> Self {
        let encaje = match e.s("encaje") {
            "llenar" => 1,
            "estirar" => 2,
            "original" => 3,
            _ => 0,
        };
        Caja { x: e.n("x"), y: e.n("y"), w: e.n("w"), h: e.n("h"), giro: e.n("giro"), izq: e.n("izq"), arr: e.n("arr"), der: e.n("der"), aba: e.n("aba"), encaje }
    }
    pub fn centro(&self) -> (f64, f64) {
        (self.x + self.w / 2.0, self.y + self.h / 2.0)
    }
    fn girar(&self, x: f64, y: f64, grados: f64) -> (f64, f64) {
        let ((cx, cy), a) = (self.centro(), grados.to_radians());
        let (dx, dy) = (x - cx, y - cy);
        (cx + dx * a.cos() - dy * a.sin(), cy + dx * a.sin() + dy * a.cos())
    }
    /// Punto del lienzo visto desde el elemento sin girar.
    pub fn local(&self, x: f64, y: f64) -> (f64, f64) {
        self.girar(x, y, -self.giro)
    }
    pub fn global(&self, x: f64, y: f64) -> (f64, f64) {
        self.girar(x, y, self.giro)
    }
    pub fn dentro(&self, x: f64, y: f64) -> bool {
        let (a, b) = self.local(x, y);
        a >= self.x && a <= self.x + self.w && b >= self.y && b <= self.y + self.h
    }
    /// Zona del cuadro que de verdad ocupa la imagen, según el encaje y el recorte: x, y, ancho, alto y escalas.
    fn imagen(&self, s: Tam) -> [f64; 6] {
        let (sw, sh) = s.unwrap_or((self.w, self.h));
        let (w, h) = ((sw - self.izq - self.der).max(1.0), (sh - self.arr - self.aba).max(1.0));
        let (kx, ky) = (self.w / w, self.h / h);
        if self.encaje == 2 || s.is_none() {
            return [self.x, self.y, self.w, self.h, kx, ky];
        }
        let k = match self.encaje {
            1 => kx.max(ky),
            3 => kx.min(ky).min(1.0),
            _ => kx.min(ky),
        };
        [self.x + (self.w - w * k) / 2.0, self.y + (self.h - h * k) / 2.0, w * k, h * k, k, k]
    }
    fn bordes(&self) -> [f64; 4] {
        let p = [(0., 0.), (1., 0.), (1., 1.), (0., 1.)].map(|(a, b)| self.global(self.x + a * self.w, self.y + b * self.h));
        p.iter().fold([f64::MAX, f64::MAX, f64::MIN, f64::MIN], |m, q| [m[0].min(q.0), m[1].min(q.1), m[2].max(q.0), m[3].max(q.1)])
    }
}
/// Tamaño real de la fuente, si ya se conoce.
pub type Tam = Option<(f64, f64)>;
pub const TIRADORES: [(f64, f64, &str); 8] = [(0., 0., "nwse"), (0.5, 0., "ns"), (1., 0., "nesw"), (1., 0.5, "ew"), (1., 1., "nwse"), (0.5, 1., "ns"), (0., 1., "nesw"), (0., 0.5, "ew")];
pub const GIRO: usize = 8;
/// Tirador bajo el ratón: su número, `GIRO` o nada. `k` son píxeles de pantalla por píxel del lienzo.
pub fn tirador(e: &Caja, x: f64, y: f64, k: f64) -> Option<usize> {
    let (r, (lx, ly)) = (9.0 / k, e.local(x, y));
    if (lx - (e.x + e.w / 2.0)).hypot(ly - (e.y - 26.0 / k)) < r {
        return Some(GIRO);
    }
    TIRADORES.iter().position(|(a, b, _)| (lx - (e.x + a * e.w)).abs() < r && (ly - (e.y + b * e.h)).abs() < r)
}
pub struct Iman {
    pub tol: f64,
    pub bordes: bool,
    pub centro: bool,
    pub fuentes: bool,
}
/// Mueve con imán a los bordes y centros del lienzo y de los demás. Devuelve el desplazamiento y las guías.
pub fn mover(sel: &[Caja], otros: &[Caja], ancho: f64, alto: f64, dx: f64, dy: f64, a: &Iman) -> (f64, f64, Vec<[f64; 4]>) {
    let b = sel.iter().map(Caja::bordes).fold([f64::MAX, f64::MAX, f64::MIN, f64::MIN], |m, c| [m[0].min(c[0]), m[1].min(c[1]), m[2].max(c[2]), m[3].max(c[3])]);
    let o: Vec<_> = if a.fuentes { otros.iter().map(Caja::bordes).collect() } else { vec![] };
    let pegar = |p1: f64, p2: f64, d: f64, n: f64, i: usize| {
        let (mut mejor, mut r, mut g) = (a.tol, d, None);
        let mut lineas = vec![];
        if a.bordes {
            lineas.extend([0.0, n]);
        }
        if a.centro {
            lineas.push(n / 2.0);
        }
        lineas.extend(o.iter().flat_map(|q| [q[i], (q[i] + q[i + 2]) / 2.0, q[i + 2]]));
        for l in lineas {
            for p in [p1, (p1 + p2) / 2.0, p2] {
                if (p + d - l).abs() < mejor {
                    (mejor, r, g) = ((p + d - l).abs(), l - p, Some(l));
                }
            }
        }
        (r, g)
    };
    let (mx, gx) = pegar(b[0], b[2], dx, ancho, 0);
    let (my, gy) = pegar(b[1], b[3], dy, alto, 1);
    let guias = gx.map(|g| [g, 0.0, g, alto]).into_iter().chain(gy.map(|g| [0.0, g, ancho, g])).collect();
    (mx, my, guias)
}
/// Al tirar de un lado, o de cualquier tirador con Shift (`libre`), la imagen lo sigue: el cuadro parte de lo que se ve de la imagen y pasa a estirarla.
/// En una esquina sin Shift queda igual, y si la fuente llena su cuadro recortando, también en un lado.
pub fn para_estirar(e: &Caja, s: Tam, i: usize, libre: bool) -> Caja {
    let (a, b, _) = TIRADORES[i];
    if e.encaje == 2 || !libre && ((a != 0.5 && b != 0.5) || e.encaje == 1) {
        return *e;
    }
    let [x, y, w, h, kx, ky] = e.imagen(s);
    if e.encaje == 1 {
        // Lo que ya quedaba fuera del cuadro sigue fuera.
        let (rx, ry) = (((w - e.w) / 2.0 / kx).round(), ((h - e.h) / 2.0 / ky).round());
        return Caja { izq: e.izq + rx, der: e.der + rx, arr: e.arr + ry, aba: e.aba + ry, encaje: 2, ..*e };
    }
    Caja { x, y, w, h, encaje: 2, ..*e }
}
/// Cambia el tamaño desde un tirador. La esquina contraria no se mueve aunque esté girado.
pub fn estirar(e: &Caja, i: usize, x: f64, y: f64, libre: bool) -> Caja {
    let ((a, b, _), (lx, ly)) = (TIRADORES[i], e.local(x, y));
    let (mut x1, mut y1, mut x2, mut y2) = (e.x, e.y, e.x + e.w, e.y + e.h);
    if a == 0. { x1 = lx.min(x2 - 8.0) }
    if a == 1. { x2 = lx.max(x1 + 8.0) }
    if b == 0. { y1 = ly.min(y2 - 8.0) }
    if b == 1. { y2 = ly.max(y1 + 8.0) }
    let (mut w, mut h) = (x2 - x1, y2 - y1);
    if a != 0.5 && b != 0.5 && !libre {
        let k = (w / e.w).max(h / e.h);
        (w, h) = (e.w * k, e.h * k);
        if a == 0. { x1 = x2 - w }
        if b == 0. { y1 = y2 - h }
    }
    // El punto fijo queda en su lugar del lienzo.
    let fijo = e.global(e.x + (1. - a) * e.w, e.y + (1. - b) * e.h);
    let n = Caja { x: x1, y: y1, w, h, ..*e };
    let ahora = n.global(x1 + (1. - a) * w, y1 + (1. - b) * h);
    Caja { x: x1 + fijo.0 - ahora.0, y: y1 + fijo.1 - ahora.1, ..n }
}
/// Recorta desde un lado o esquina sin cambiar la escala de la imagen.
pub fn recortar(e: &Caja, s: Tam, i: usize, x: f64, y: f64) -> Caja {
    let Some((sw, sh)) = s else { return *e };
    let ((a, b, _), [gx, gy, gw, gh, kx, ky], (lx, ly)) = (TIRADORES[i], e.imagen(s), e.local(x, y));
    let lim = |v: f64, max: f64| v.max(0.0).min(max).round();
    let mut n = *e;
    if a == 0. { n.izq = lim(e.izq + (lx - gx) / kx, sw - e.der - 8.0) }
    if a == 1. { n.der = lim(e.der + (gx + gw - lx) / kx, sw - e.izq - 8.0) }
    if b == 0. { n.arr = lim(e.arr + (ly - gy) / ky, sh - e.aba - 8.0) }
    if b == 1. { n.aba = lim(e.aba + (gy + gh - ly) / ky, sh - e.arr - 8.0) }
    (n.w, n.h) = ((sw - n.izq - n.der) * kx, (sh - n.arr - n.aba) * ky);
    n.x = if a == 0. { gx + gw - n.w } else { gx };
    n.y = if b == 0. { gy + gh - n.h } else { gy };
    let fijo = e.global(if a == 0. { gx + gw } else { gx }, if b == 0. { gy + gh } else { gy });
    let ahora = n.global(if a == 0. { n.x + n.w } else { n.x }, if b == 0. { n.y + n.h } else { n.y });
    n.x += fijo.0 - ahora.0;
    n.y += fijo.1 - ahora.1;
    n
}
/// Convierte un rectángulo dibujado sobre el lienzo en el recorte de esa fuente.
pub fn parte(e: &Caja, s: Tam, x1: f64, y1: f64, x2: f64, y2: f64) -> Option<Caja> {
    let [gx, gy, gw, gh, kx, ky] = e.imagen(s);
    let (x0, xf, y0, yf) = (gx.max(e.x), (gx + gw).min(e.x + e.w), gy.max(e.y), (gy + gh).min(e.y + e.h));
    let (ax, bx) = (x1.min(x2).max(x0).min(xf), x1.max(x2).max(x0).min(xf));
    let (ay, by) = (y1.min(y2).max(y0).min(yf), y1.max(y2).max(y0).min(yf));
    (bx - ax >= 8.0 && by - ay >= 8.0).then(|| Caja {
        x: ax,
        y: ay,
        w: bx - ax,
        h: by - ay,
        giro: 0.0,
        izq: (e.izq + (ax - gx) / kx).round(),
        arr: (e.arr + (ay - gy) / ky).round(),
        der: (e.der + (gx + gw - bx) / kx).round(),
        aba: (e.aba + (gy + gh - by) / ky).round(),
        encaje: 0,
    })
}
pub fn linea(x1: f64, y1: f64, x2: f64, y2: f64, g: f64, c: u32) -> Value {
    json!({ "x1": x1, "y1": y1, "x2": x2, "y2": y2, "g": g, "c": c })
}
/// Líneas que dibuja el motor alrededor de un elemento elegido. Con `solo` va sin tiradores.
pub fn marco(e: &Caja, k: f64, c: u32, solo: bool) -> Vec<Value> {
    let p = |a: f64, b: f64, dy: f64| e.global(e.x + a * e.w, e.y + b * e.h + dy);
    let l = |p: (f64, f64), q: (f64, f64), g: f64| linea(p.0, p.1, q.0, q.1, g, c);
    let q = [p(0., 0., 0.), p(1., 0., 0.), p(1., 1., 0.), p(0., 1., 0.)];
    let mut v: Vec<_> = (0..4).map(|i| l(q[i], q[(i + 1) % 4], 2.0)).collect();
    if solo {
        return v;
    }
    let (r, a) = (4.0 / k, e.giro.to_radians());
    let (ux, uy) = (a.cos() * r, a.sin() * r);
    let punto = |p: (f64, f64)| l((p.0 - ux, p.1 - uy), (p.0 + ux, p.1 + uy), 8.0);
    let arriba = p(0.5, 0., -26.0 / k);
    v.push(l(p(0.5, 0., 0.), arriba, 1.5));
    v.push(punto(arriba));
    v.extend(TIRADORES.iter().map(|(a, b, _)| punto(p(*a, *b, 0.))));
    v
}

#[cfg(test)]
mod tests {
    use super::*;
    const E: Caja = Caja { x: 100., y: 100., w: 400., h: 200., giro: 0., izq: 0., arr: 0., der: 0., aba: 0., encaje: 0 };
    fn cerca(a: f64, b: f64) {
        assert!((a - b).abs() < 0.01, "{a} y {b}");
    }
    #[test]
    fn la_esquina_contraria_no_se_mueve() {
        for giro in [0., 30., 90., 200.] {
            let e = Caja { giro, ..E };
            for i in 0..8 {
                let (a, b, _) = TIRADORES[i];
                let n = estirar(&e, i, 700., 450., false);
                let (f, g) = (e.global(e.x + (1. - a) * e.w, e.y + (1. - b) * e.h), n.global(n.x + (1. - a) * n.w, n.y + (1. - b) * n.h));
                cerca(f.0, g.0);
                cerca(f.1, g.1);
            }
        }
        let n = estirar(&E, 4, 900., 300., false);
        cerca(n.w / n.h, 2.0);
    }
    #[test]
    fn un_lado_estira_la_imagen() {
        // Una pantalla 4:3 a todo el alto de un lienzo 16:9 llega hasta el borde derecho.
        let (e, s) = (Caja { x: 0., y: 0., w: 1440., h: 1080., ..E }, Some((1280., 960.)));
        let n = estirar(&para_estirar(&e, s, 3, false), 3, 1920., 500., false);
        assert_eq!((n.x, n.y, n.w, n.h, n.encaje), (0., 0., 1920., 1080., 2));
        let [x, y, w, h, ..] = n.imagen(s);
        assert_eq!((x, y, w, h), (0., 0., 1920., 1080.));
        // Con franjas negras dentro del cuadro, parte de la imagen y no del cuadro.
        let n = para_estirar(&Caja { w: 1920., ..e }, s, 3, false);
        assert_eq!((n.x, n.w), (240., 1440.));
        // Las esquinas y las fuentes que llenan su cuadro no cambian.
        assert_eq!(para_estirar(&e, s, 4, false), e);
        assert_eq!(para_estirar(&Caja { encaje: 1, ..e }, s, 3, false).encaje, 1);
        // Con Shift, la esquina estira a lo ancho y a lo alto por separado.
        let n = estirar(&para_estirar(&e, s, 4, true), 4, 1920., 700., true);
        assert_eq!((n.w, n.h, n.encaje), (1920., 700., 2));
        // Una fuente que llena su cuadro no salta: conserva fuera lo que ya no se veía.
        let n = para_estirar(&Caja { encaje: 1, h: 810., ..e }, s, 4, true);
        assert_eq!((n.w, n.h, n.arr, n.aba, n.izq, n.encaje), (1440., 810., 120., 120., 0., 2));
    }
    #[test]
    fn el_iman_pega_al_borde_y_al_centro() {
        let i = Iman { tol: 10., bordes: true, centro: true, fuentes: true };
        assert_eq!(mover(&[E], &[], 1920., 1080., -95., 0., &i).0, -100.);
        cerca(mover(&[E], &[], 1920., 1080., 655., 0., &i).0, 660.);
        assert_eq!(mover(&[E], &[], 1920., 1080., 55., 57., &Iman { tol: 0., ..i }).2.len(), 0);
    }
    #[test]
    fn recortar_conserva_la_escala() {
        let s = Some((800., 400.));
        let n = recortar(&E, s, 7, 200., 200.);
        assert_eq!((n.izq, n.x, n.w, n.h), (200., 200., 300., 200.));
        let p = parte(&E, s, 150., 150., 250., 250.).unwrap();
        assert_eq!((p.izq, p.arr, p.der, p.aba, p.w), (100., 100., 500., 100., 100.));
        assert!(parte(&E, s, 150., 150., 152., 250.).is_none());
    }
}
