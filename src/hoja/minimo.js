// Lo poco del navegador que usa el centro del chat, para correrlo en un motor de JavaScript mínimo dentro de la app.
// Rust da __pedir (órdenes y avisos), __azar (bytes al azar) y llama a __llega y __relojes.
const g = globalThis, pedir = (o) => g.__pedir(JSON.stringify(o))
let n = 0
const espera = new Map(), oyen = new Map(), relojes = new Map(), redes = new Map()
g.window = g
g.document = { documentElement: { lang: 'es' } }
g.crypto = {
  getRandomValues: (a) => { new Uint8Array(a.buffer, a.byteOffset, a.byteLength).set(g.__azar(a.byteLength)); return a },
  randomUUID: () => g.__azar(16).map((x) => x.toString(16).padStart(2, '0')).join(''),
}
const poner = (f, ms, cada) => { relojes.set(++n, { f, a: Date.now() + (ms || 0), cada }); return n }
g.setTimeout = (f, ms) => poner(f, ms, 0)
g.setInterval = (f, ms) => poner(f, ms, Math.max(ms, 1))
g.clearTimeout = g.clearInterval = (i) => relojes.delete(i)
g.WebSocket = class {
  readyState = 0
  constructor(url) { this.id = ++n; redes.set(this.id, this); pedir({ red: this.id, url }) }
  send(t) { if (this.readyState === 1) pedir({ red: this.id, texto: t }) }
  close() { if (this.readyState < 2) { this.readyState = 2; pedir({ red: this.id, cerrar: true }) } }
}
g.__TAURI__ = {
  nativo: true,
  core: { invoke: (que, datos = {}) => new Promise((bien, mal) => { espera.set(++n, { bien, mal }); pedir({ id: n, que, datos }) }) },
  event: {
    listen: async (ev, f) => { oyen.set(ev, [...(oyen.get(ev) ?? []), f]); return () => {} },
    emit: async (ev, v) => pedir({ emitir: ev, datos: v ?? null }),
  },
}
const llega = {
  aviso: ({ ev, datos }) => (oyen.get(ev) ?? []).forEach((f) => f({ payload: datos })),
  respuesta: ({ id, ok, error }) => { const e = espera.get(id); espera.delete(id); if (error !== undefined) e?.mal(error); else e?.bien(ok) },
  red: ({ id, abre, texto, cierra }) => {
    const w = redes.get(id)
    if (!w) return
    if (abre) { w.readyState = 1; w.onopen?.({}) }
    if (texto !== undefined) w.onmessage?.({ data: texto })
    if (cierra) { w.readyState = 3; redes.delete(id); w.onclose?.({}) }
  },
}
g.__llega = (s) => { const x = JSON.parse(s); llega[x.t](x) }
/** Corre lo que ya toca y dice cuántos milisegundos faltan para lo próximo. */
g.__relojes = () => {
  for (const [i, r] of [...relojes]) if (relojes.has(i) && r.a <= Date.now()) {
    if (r.cada) r.a = Date.now() + r.cada
    else relojes.delete(i)
    r.f()
  }
  let falta = 60000
  for (const r of relojes.values()) falta = Math.min(falta, r.a - Date.now())
  return Math.max(falta, 0)
}
