// Cuentas de la vista previa: qué se toca, mover, cambiar tamaño, recortar, girar e imán. Sin dependencias, para poder probarlas.
const rad = (g) => (g * Math.PI) / 180
export const centro = (e) => [e.x + e.w / 2, e.y + e.h / 2]
/** Punto del lienzo visto desde el elemento sin girar. */
export function local(e, x, y) {
  const [cx, cy] = centro(e), a = -rad(e.giro || 0), dx = x - cx, dy = y - cy
  return [cx + dx * Math.cos(a) - dy * Math.sin(a), cy + dx * Math.sin(a) + dy * Math.cos(a)]
}
export function global(e, x, y) {
  const [cx, cy] = centro(e), a = rad(e.giro || 0), dx = x - cx, dy = y - cy
  return [cx + dx * Math.cos(a) - dy * Math.sin(a), cy + dx * Math.sin(a) + dy * Math.cos(a)]
}
export const dentro = (e, x, y) => { const [a, b] = local(e, x, y); return a >= e.x && a <= e.x + e.w && b >= e.y && b <= e.y + e.h }

/** Zona del cuadro que de verdad ocupa la imagen, según el encaje y el recorte. */
export function imagen(e, s) {
  const w = Math.max(1, (s?.w || e.w) - e.izq - e.der), h = Math.max(1, (s?.h || e.h) - e.arr - e.aba)
  if (e.encaje === 'estirar' || !s?.w) return { x: e.x, y: e.y, w: e.w, h: e.h, kx: e.w / w, ky: e.h / h }
  let k = e.encaje === 'llenar' ? Math.max(e.w / w, e.h / h) : Math.min(e.w / w, e.h / h)
  if (e.encaje === 'original') k = Math.min(1, k)
  return { x: e.x + (e.w - w * k) / 2, y: e.y + (e.h - h * k) / 2, w: w * k, h: h * k, kx: k, ky: k }
}
export const TIRADORES = [[0, 0, 'nwse'], [0.5, 0, 'ns'], [1, 0, 'nesw'], [1, 0.5, 'ew'], [1, 1, 'nwse'], [0.5, 1, 'ns'], [0, 1, 'nesw'], [0, 0.5, 'ew']]
/** Tirador bajo el ratón: su número, 'giro' o null. `k` son píxeles de pantalla por píxel del lienzo. */
export function tirador(e, x, y, k) {
  const r = 9 / k, [lx, ly] = local(e, x, y)
  if (Math.hypot(lx - (e.x + e.w / 2), ly - (e.y - 26 / k)) < r) return 'giro'
  const i = TIRADORES.findIndex(([a, b]) => Math.abs(lx - (e.x + a * e.w)) < r && Math.abs(ly - (e.y + b * e.h)) < r)
  return i < 0 ? null : i
}
export function bordes(e) {
  const p = [[0, 0], [1, 0], [1, 1], [0, 1]].map(([a, b]) => global(e, e.x + a * e.w, e.y + b * e.h))
  const xs = p.map((q) => q[0]), ys = p.map((q) => q[1])
  return { x1: Math.min(...xs), y1: Math.min(...ys), x2: Math.max(...xs), y2: Math.max(...ys) }
}

/** Mueve con imán a los bordes y centros del lienzo y de los demás. Devuelve el desplazamiento y las guías. */
export function mover(sel, otros, W, H, dx, dy, tol, a = { bordes: true, centro: true, fuentes: true }) {
  const b = sel.map(bordes).reduce((m, c) => ({ x1: Math.min(m.x1, c.x1), y1: Math.min(m.y1, c.y1), x2: Math.max(m.x2, c.x2), y2: Math.max(m.y2, c.y2) }))
  const o = a.fuentes ? otros.map(bordes) : [], guias = []
  const propias = (n) => [...(a.bordes ? [0, n] : []), ...(a.centro ? [n / 2] : [])]
  const pegar = (p1, p2, d, lineas) => {
    let best = tol, r = d, g = null
    for (const l of lineas) for (const p of [p1, (p1 + p2) / 2, p2]) if (Math.abs(p + d - l) < best) { best = Math.abs(p + d - l); r = l - p; g = l }
    return [r, g]
  }
  const [mx, gx] = tol ? pegar(b.x1, b.x2, dx, [...propias(W), ...o.flatMap((q) => [q.x1, (q.x1 + q.x2) / 2, q.x2])]) : [dx, null]
  const [my, gy] = tol ? pegar(b.y1, b.y2, dy, [...propias(H), ...o.flatMap((q) => [q.y1, (q.y1 + q.y2) / 2, q.y2])]) : [dy, null]
  if (gx !== null) guias.push({ x1: gx, y1: 0, x2: gx, y2: H })
  if (gy !== null) guias.push({ x1: 0, y1: gy, x2: W, y2: gy })
  return { dx: mx, dy: my, guias }
}
/** Al tirar de un lado, o de cualquier tirador con Shift (`libre`), la imagen lo sigue: el cuadro parte de lo que se ve de la imagen y pasa a estirarla. En una esquina sin Shift queda igual, y si la fuente llena su cuadro recortando, también en un lado. */
export function paraEstirar(e, s, i, libre) {
  const [a, b] = TIRADORES[i]
  if (e.encaje === 'estirar' || (!libre && ((a !== 0.5 && b !== 0.5) || e.encaje === 'llenar'))) return e
  const { x, y, w, h, kx, ky } = imagen(e, s)
  if (e.encaje === 'llenar') {
    // Lo que ya quedaba fuera del cuadro sigue fuera.
    const rx = Math.round((w - e.w) / 2 / kx), ry = Math.round((h - e.h) / 2 / ky)
    return { ...e, izq: e.izq + rx, der: e.der + rx, arr: e.arr + ry, aba: e.aba + ry, encaje: 'estirar' }
  }
  return { ...e, x, y, w, h, encaje: 'estirar' }
}
/** Cambia el tamaño desde un tirador. La esquina contraria no se mueve aunque esté girado. */
export function estirar(e, i, x, y, libre) {
  const [a, b] = TIRADORES[i], [lx, ly] = local(e, x, y)
  let x1 = e.x, y1 = e.y, x2 = e.x + e.w, y2 = e.y + e.h
  if (a === 0) x1 = Math.min(lx, x2 - 8); if (a === 1) x2 = Math.max(lx, x1 + 8)
  if (b === 0) y1 = Math.min(ly, y2 - 8); if (b === 1) y2 = Math.max(ly, y1 + 8)
  let w = x2 - x1, h = y2 - y1
  if (a !== 0.5 && b !== 0.5 && !libre) {
    const k = Math.max(w / e.w, h / e.h)
    w = e.w * k; h = e.h * k
    if (a === 0) x1 = x2 - w; if (b === 0) y1 = y2 - h
  }
  // El punto fijo queda en su lugar del lienzo.
  const fijo = global(e, e.x + (1 - a) * e.w, e.y + (1 - b) * e.h)
  const n = { ...e, x: x1, y: y1, w, h }
  const ahora = global(n, n.x + (1 - a) * w, n.y + (1 - b) * h)
  return { x: x1 + fijo[0] - ahora[0], y: y1 + fijo[1] - ahora[1], w, h }
}
/** Recorta desde un lado o esquina sin cambiar la escala de la imagen. */
export function recortar(e, s, i, x, y) {
  if (!s?.w) return {}
  const [a, b] = TIRADORES[i], g = imagen(e, s), [lx, ly] = local(e, x, y), r = { izq: e.izq, der: e.der, arr: e.arr, aba: e.aba }
  const lim = (v, max) => Math.round(Math.min(Math.max(0, v), max))
  if (a === 0) r.izq = lim(e.izq + (lx - g.x) / g.kx, s.w - e.der - 8)
  if (a === 1) r.der = lim(e.der + (g.x + g.w - lx) / g.kx, s.w - e.izq - 8)
  if (b === 0) r.arr = lim(e.arr + (ly - g.y) / g.ky, s.h - e.aba - 8)
  if (b === 1) r.aba = lim(e.aba + (g.y + g.h - ly) / g.ky, s.h - e.arr - 8)
  const w = (s.w - r.izq - r.der) * g.kx, h = (s.h - r.arr - r.aba) * g.ky
  const n = { ...e, ...r, x: a === 0 ? g.x + g.w - w : g.x, y: b === 0 ? g.y + g.h - h : g.y, w, h }
  const fijo = global(e, a === 0 ? g.x + g.w : g.x, b === 0 ? g.y + g.h : g.y), ahora = global(n, a === 0 ? n.x + w : n.x, b === 0 ? n.y + h : n.y)
  return { ...r, w, h, x: n.x + fijo[0] - ahora[0], y: n.y + fijo[1] - ahora[1] }
}
/** Convierte un rectángulo dibujado sobre el lienzo en el recorte de esa fuente. */
export function parte(e, s, x1, y1, x2, y2) {
  const g = imagen(e, s)
  const c = (v, a, b) => Math.min(Math.max(v, a), b)
  const ax = c(Math.min(x1, x2), Math.max(g.x, e.x), Math.min(g.x + g.w, e.x + e.w)), bx = c(Math.max(x1, x2), Math.max(g.x, e.x), Math.min(g.x + g.w, e.x + e.w))
  const ay = c(Math.min(y1, y2), Math.max(g.y, e.y), Math.min(g.y + g.h, e.y + e.h)), by = c(Math.max(y1, y2), Math.max(g.y, e.y), Math.min(g.y + g.h, e.y + e.h))
  if (bx - ax < 8 || by - ay < 8) return null
  const izq = e.izq + (ax - g.x) / g.kx, arr = e.arr + (ay - g.y) / g.ky
  const der = e.der + (g.x + g.w - bx) / g.kx, aba = e.aba + (g.y + g.h - by) / g.ky
  return { x: ax, y: ay, w: bx - ax, h: by - ay, izq: Math.round(izq), arr: Math.round(arr), der: Math.round(der), aba: Math.round(aba) }
}
/** Líneas que dibuja el motor alrededor de un elemento elegido. */
export function marco(e, k, color = 0xff5ae016) {
  const P = (a, b, dy = 0) => global(e, e.x + a * e.w, e.y + b * e.h + dy)
  const L = (p, q, g, c = color) => ({ x1: p[0], y1: p[1], x2: q[0], y2: q[1], g, c })
  const c = [P(0, 0), P(1, 0), P(1, 1), P(0, 1)], l = c.map((p, i) => L(p, c[(i + 1) % 4], 2))
  const r = 4 / k, a = rad(e.giro || 0), ux = Math.cos(a) * r, uy = Math.sin(a) * r
  const punto = (p) => L([p[0] - ux, p[1] - uy], [p[0] + ux, p[1] + uy], 8)
  const arriba = P(0.5, 0, -26 / k)
  l.push(L(P(0.5, 0), arriba, 1.5), punto(arriba), ...TIRADORES.map(([a, b]) => punto(P(a, b))))
  return l
}
