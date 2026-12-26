// Lo que se puede hacer con escenas y fuentes. Lo usan los paneles, la vista previa y los menús.
import { app, cambio, ajuste, avisar, motor, uid, lienzoActual, escenaVista, escenasDe, escenaDe, fuente, irA, nombreDe } from './estado.svelte.js'
import { elemento, texto, chatLibre, seVe, sinEscena, estilos, textoNuevo, conEstilo, conMovimiento } from './documento.js'
import { colocarObs } from './obs.js'
import { WIDGETS } from './widgets.js'
import { t } from './idioma.svelte.js'

const W = () => app.sistema === 'windows'
export const elegido = () => escenaVista()?.elementos.find((e) => e.id === app.elegidos[0])
const libre = (nombre, usados) => { let n = nombre, i = 2; while (usados.includes(n)) n = `${nombre} ${i++}`; return n }

export function agregarEscena(nombre) {
  const l = lienzoActual(), id = uid(), grupo = uid()
  cambio((d) => {
    const n = libre(nombre || t('Escena'), escenasDe(l.id).map((e) => e.nombre))
    // La misma escena nace en cada lienzo, vinculada: cambiar una cambia la otra.
    for (const c of d.lienzos) d.escenas.push({ id: c.id === l.id ? id : uid(), nombre: n, lienzo: c.id, grupo, elementos: [] })
  })
  irA(id)
}
export function duplicarEscena(e) {
  const id = uid()
  cambio((d) => d.escenas.splice(d.escenas.findIndex((x) => x.id === e.id) + 1, 0, { ...$state.snapshot(e), id, grupo: uid(), nombre: libre(e.nombre, escenasDe(e.lienzo).map((x) => x.nombre)), elementos: e.elementos.map((x) => ({ ...$state.snapshot(x), id: uid() })) }))
  irA(id)
}
export function quitarEscena(e) {
  if (escenasDe(e.lienzo).length < 2) return avisar(t('Tiene que quedar al menos una escena.'))
  cambio((d) => {
    sinEscena(d, e.id)
    limpiar(d)
  })
  for (const l in app.previa) if (!app.doc.escenas.some((x) => x.id === app.previa[l])) delete app.previa[l]
}
export const moverEn = (lista, de, a) => { const [x] = lista.splice(de, 1); lista.splice(a, 0, x) }

/** Quita las fuentes que ya no usa ninguna escena. */
function limpiar(d) {
  const usadas = new Set(d.escenas.flatMap((e) => e.elementos.map((i) => i.fuente)))
  d.fuentes = d.fuentes.filter((f) => f.global || usadas.has(f.id))
}
const IMAGEN_PANTALLA = ['monitor_capture', 'xshm_input', 'game_capture', 'pipewire-desktop-capture-source', 'pipewire-screen-capture-source']
/** Crea una fuente y la pone en la escena. Los micrófonos y salidas de sonido quedan para todas las escenas. */
export async function agregarFuente(tipo, ajustes = {}, nombre = '', mas = {}) {
  const info = app.tipos.fuentes.find((x) => x.tipo === tipo), id = uid(), l = lienzoActual(), esc = escenaVista()
  const global = !info.imagen
  if (tipo.startsWith('text_') && !ajustes.text) ajustes = { ...texto(app.sistema, t('Escribe aquí')), ...ajustes }
  ajustes = await elegirPrimero(tipo, ajustes)
  const f = { id, tipo, nombre: libre(nombre || info.nombre, app.doc.fuentes.map((x) => x.nombre)), ajustes, filtros: [], audio: { volumen: 1, pistas: 1 }, ...(global ? { global } : {}) }
  const llena = IMAGEN_PANTALLA.includes(tipo)
  const caja = llena ? [0, 0, l.w, l.h] : [l.w * 0.25, l.h * 0.25, l.w * 0.5, l.h * 0.5]
  const e = elemento(id, ...caja, { ...mas, ...(llena ? {} : { _ajustar: true }) })
  cambio((d) => { d.fuentes.push(f); if (!global) d.escenas.find((x) => x.id === esc.id).elementos.push(e) })
  if (!global) app.elegidos = [e.id]
  app.panel = { clase: 'propiedades', fuente: id }
  if (tipo === 'monitor_capture') vigilar(id)
  return id
}
/** Agrega un texto con uno de los estilos de `estilos.json`. */
export async function agregarTexto(e) {
  const tipo = app.tipos.fuentes.find((x) => x.tipo.startsWith('text_')).tipo, w = lienzoActual().w
  const id = await agregarFuente(tipo, textoNuevo(app.sistema, t('Escribe aquí'), e), e.id === 'normal' ? t('Texto') : `${t('Texto')} (${t(e.nombre).toLowerCase()})`)
  if (e.corre) ajuste(() => conMovimiento(fuente(id), e, w, t('En movimiento')))
}
/** Cambia el aspecto de un texto que ya está puesto. Lo que dice y su letra se quedan. */
export function estiloDeTexto(id, cual) {
  const e = estilos(app.sistema).find((x) => x.id === cual), w = lienzoActual().w
  if (e) cambio(() => { const f = fuente(id); f.ajustes = conEstilo(app.sistema, f.ajustes, e); conMovimiento(f, e, w, t('En movimiento')) })
}
export function usarFuente(id) {
  const l = lienzoActual(), s = app.tamanos[id], w = Math.min(l.w * 0.5, s?.w || l.w * 0.5), h = s?.w ? (w * s.h) / s.w : l.h * 0.5
  const escena = app.doc.escenas.some((e) => e.id === id)
  const e = escena ? elemento(id, 0, 0, l.w, l.h) : elemento(id, (l.w - w) / 2, (l.h - h) / 2, w, h)
  cambio((d) => d.escenas.find((x) => x.id === escenaVista().id).elementos.push(e))
  app.elegidos = [e.id]
}
/** Llena las listas que el motor deja en blanco (pantalla, cámara, ventana) con la primera opción real. */
async function elegirPrimero(tipo, ajustes) {
  try {
    const r = await motor('opciones', { tipo, ajustes })
    for (const c of r.campos.filter((c) => c.clase === 'lista' && c.valor === 'texto' && c.de?.length)) {
      const v = r.valores[c.clave], real = c.de.filter((x) => x.v && !x.fijo)
      if (['monitor_id', 'video_device_id', 'device_id', 'capture_window'].includes(c.clave) && !c.de.some((x) => x.v === v) && real.length) ajustes = { ...ajustes, [c.clave]: real[0].v }
    }
  } catch {}
  return ajustes
}
/** Captura de pantalla en automático: si un método no entrega imagen prueba el otro. */
const vigilados = new Set()
export function vigilar(id) {
  if (vigilados.has(id)) return
  vigilados.add(id)
  const suyo = fuente(id)?.ajustes.method
  const probar = (metodos) => setTimeout(() => {
    const f = fuente(id)
    if (!f || app.tamanos[id]?.w || !app.listo) return vigilados.delete(id)
    // Oculta no entrega imagen, y está bien: se revisa cuando se vea.
    if (!seVe(app.doc, id)) return probar(metodos)
    if (!metodos.length) { if (W()) ajuste(() => { if (suyo === undefined) delete f.ajustes.method; else f.ajustes.method = suyo }); vigilados.delete(id); return avisar(t('«{0}» no entrega imagen. Prueba otro método de captura o revisa que la pantalla esté conectada.', f.nombre), true) }
    ajuste(() => (f.ajustes.method = metodos[0]))
    probar(metodos.slice(1))
  }, 3500)
  probar(W() ? [1, 2] : [])
}
/** Al abrir: busca los equipos que venían de la versión anterior por su nombre. */
export async function preparar() {
  for (const f of app.doc.fuentes) {
    const buscar = async (clave, test) => {
      const r = await motor('opciones', { tipo: f.tipo, ajustes: $state.snapshot(f.ajustes) }).catch(() => null)
      const de = r?.campos.find((c) => c.clave === clave)?.de?.filter((x) => x.v) ?? []
      return test(de)?.v ?? de[0]?.v
    }
    const nuevo = {}
    if (f.tipo === 'monitor_capture' && !f.ajustes.monitor_id) nuevo.monitor_id = await buscar('monitor_id', (de) => de[f._monitor ?? 0])
    if (f._camara) { const k = W() ? 'video_device_id' : 'device_id'; nuevo[k] = await buscar(k, (de) => de.find((x) => f._camara.includes(x.nombre) || x.v === f._camara)) }
    if (f._dispositivo) { const x = await buscar('device_id', (de) => de.find((x) => x.nombre.includes(f._dispositivo) || f._dispositivo.includes(x.nombre)) ?? { v: 'default' }); nuevo.device_id = x }
    if (Object.keys(nuevo).length || f._monitor !== undefined) ajuste(() => { Object.assign(f.ajustes, nuevo); delete f._monitor; delete f._camara; delete f._dispositivo })
    if (f.tipo === 'monitor_capture') vigilar(f.id)
  }
}
/** El tamaño real se sabe cuando llega la imagen: recién ahí se acomoda la fuente nueva. */
export function acomodar() {
  for (const e of app.doc.escenas) for (const i of e.elementos) {
    const s = app.tamanos[i.fuente]
    if (i._obs && s?.w) ajuste(() => { Object.assign(i, colocarObs(i._obs, i, s)); delete i._obs })
    if (!i._ajustar || !s?.w) continue
    const l = app.doc.lienzos.find((x) => x.id === e.lienzo), k = Math.min(1, (l.w * 0.6) / s.w, (l.h * 0.6) / s.h)
    ajuste(() => { i.w = Math.round(s.w * k); i.h = Math.round(s.h * k); i.x = Math.round((l.w - i.w) / 2); i.y = Math.round((l.h - i.h) / 2); delete i._ajustar })
  }
}

const enEscena = (f, clave) => cambio((d) => { const e = d.escenas.find((x) => x.id === escenaVista().id); f(e, e.elementos.filter((x) => app.elegidos.includes(x.id))); limpiar(d) }, clave)
export const quitar = () => { if (app.elegidos.length) { enEscena((e) => (e.elementos = e.elementos.filter((x) => !app.elegidos.includes(x.id)))); app.elegidos = [] } }
/** Copia: la misma captura en otro lugar no gasta otra captura. */
export function duplicar() {
  const n = []
  enEscena((e, sel) => { for (const x of sel) { const c = { ...$state.snapshot(x), id: uid(), x: x.x + 30, y: x.y + 30 }; n.push(c.id); e.elementos.splice(e.elementos.indexOf(x) + 1, 0, c) } })
  if (n.length) app.elegidos = n
}
let portapapeles = []
export const copiar = () => (portapapeles = escenaVista().elementos.filter((x) => app.elegidos.includes(x.id)).map((x) => $state.snapshot(x)))
export function pegar() {
  const n = portapapeles.filter((x) => fuente(x.fuente) || app.doc.escenas.some((e) => e.id === x.fuente)).map((x) => ({ ...x, id: uid() }))
  if (n.length) { enEscena((e) => e.elementos.push(...n)); app.elegidos = n.map((x) => x.id) }
}
/** Pega una fuente nueva e independiente: cambiar una no cambia la otra. */
export function pegarAparte() {
  const n = portapapeles.filter((x) => fuente(x.fuente))
  if (!n.length) return
  cambio((d) => {
    const e = d.escenas.find((x) => x.id === escenaVista().id)
    app.elegidos = n.map((x) => {
      const f = $state.snapshot(fuente(x.fuente)), id = uid(), c = { ...x, id: uid(), fuente: id, x: x.x + 30, y: x.y + 30 }
      d.fuentes.push({ ...f, id, nombre: libre(f.nombre, d.fuentes.map((y) => y.nombre)), filtros: f.filtros.map((y) => ({ ...y, id: uid() })) })
      e.elementos.push(c)
      return c.id
    })
  })
}
let filtros = []
const conFiltros = () => fuente(app.panel?.fuente ?? elegido()?.fuente)
export const copiarFiltros = () => (filtros = $state.snapshot(conFiltros()?.filtros ?? []))
export const pegarFiltros = () => { const f = conFiltros(); if (f && filtros.length) cambio(() => f.filtros.push(...filtros.map((x) => ({ ...x, id: uid() })))) }
export const hay = () => ({ copia: portapapeles.length > 0, filtros: filtros.length > 0, fuente: !!conFiltros(), propios: !!conFiltros()?.filtros.length })
export const subir = (paso) => enEscena((e, sel) => { for (const x of paso > 0 ? sel.reverse() : sel) { const i = e.elementos.indexOf(x), j = i + paso; if (j >= 0 && j < e.elementos.length && !app.elegidos.includes(e.elementos[j].id)) moverEn(e.elementos, i, j) } })
export const alFrente = (si) => enEscena((e, sel) => (e.elementos = si ? [...e.elementos.filter((x) => !sel.includes(x)), ...sel] : [...sel, ...e.elementos.filter((x) => !sel.includes(x))]))
export const empujar = (dx, dy) => enEscena((_, sel) => sel.forEach((x) => { if (!x.fijo) { x.x += dx; x.y += dy } }), 'empujar')
export function colocar(que) {
  const l = lienzoActual()
  enEscena((_, sel) => sel.forEach((e) => {
    const s = app.tamanos[e.fuente], w = s?.w ? s.w - e.izq - e.der : e.w, h = s?.h ? s.h - e.arr - e.aba : e.h
    if (que === 'ajustar') { const k = Math.min(l.w / w, l.h / h); Object.assign(e, { w: w * k, h: h * k, x: (l.w - w * k) / 2, y: (l.h - h * k) / 2, giro: 0 }) }
    if (que === 'llenar') Object.assign(e, { x: 0, y: 0, w: l.w, h: l.h, giro: 0, encaje: 'llenar' })
    if (que === 'estirar') Object.assign(e, { x: 0, y: 0, w: l.w, h: l.h, giro: 0, encaje: 'estirar' })
    if (que === 'centro') Object.assign(e, { x: (l.w - e.w) / 2, y: (l.h - e.h) / 2 })
    if (que === 'original') Object.assign(e, { x: e.x + (e.w - w) / 2, y: e.y + (e.h - h) / 2, w, h, encaje: 'dentro' })
    if (que === 'reiniciar') Object.assign(e, { giro: 0, espejo: false, volteo: false, izq: 0, arr: 0, der: 0, aba: 0, encaje: 'dentro' })
    if (que === 'espejo' || que === 'volteo') e[que] = !e[que]
    if (que === 'girar') e.giro = ((e.giro || 0) + 90) % 360
    for (const k of ['x', 'y', 'w', 'h']) e[k] = Math.round(e[k])
  }))
}
/** Junta lo elegido en una escena interna, que se mueve como una sola cosa. */
export function agrupar() {
  const l = lienzoActual(), id = uid(), nuevo = elemento(id, 0, 0, l.w, l.h)
  cambio((d) => {
    const e = d.escenas.find((x) => x.id === escenaVista().id), sel = e.elementos.filter((x) => app.elegidos.includes(x.id))
    d.escenas.push({ id, nombre: libre(t('Grupo'), d.escenas.map((x) => x.nombre)), lienzo: l.id, esGrupo: true, elementos: $state.snapshot(sel) })
    const at = e.elementos.indexOf(sel[0])
    e.elementos = e.elementos.filter((x) => !sel.includes(x))
    e.elementos.splice(at, 0, nuevo)
  })
  app.elegidos = [nuevo.id]
}
export function desagrupar() {
  const x = elegido(), g = app.doc.escenas.find((e) => e.id === x?.fuente)
  if (!g) return
  const l = lienzoActual(), k = Math.min(x.w / l.w, x.h / l.h), dx = x.x + (x.w - l.w * k) / 2, dy = x.y + (x.h - l.h * k) / 2
  const n = g.elementos.map((i) => ({ ...$state.snapshot(i), id: uid(), x: dx + i.x * k, y: dy + i.y * k, w: i.w * k, h: i.h * k }))
  cambio((d) => {
    const e = d.escenas.find((q) => q.id === escenaVista().id)
    e.elementos.splice(e.elementos.findIndex((q) => q.id === x.id), 1, ...n)
    if (g.esGrupo && !d.escenas.some((q) => q.elementos.some((i) => i.fuente === g.id))) d.escenas = d.escenas.filter((q) => q.id !== g.id)
  })
  app.elegidos = n.map((i) => i.id)
}

// ---- Menús del sistema: se ven por encima de la vista previa y no gastan memoria del navegador.
export async function menu(items, en) {
  const { Menu } = window.__TAURI__.menu
  const conv = (l) => l.filter(Boolean).map((x) => (x === '-' ? { item: 'Separator' } : x.items ? { text: x.text, enabled: x.enabled !== false, items: conv(x.items) } : { text: x.text, enabled: x.enabled !== false, ...(x.checked !== undefined ? { checked: x.checked } : {}), action: x.f }))
  const m = await Menu.new({ items: conv(items) })
  await m.popup(en && new window.__TAURI__.dpi.LogicalPosition(en.x, en.y))
}
const paso = (texto, f) => ({ text: t(texto), f, enabled: app.elegidos.length > 0 })
export const menuColocar = () => ({ text: t('Colocar'), items: [
  ...[['Ajustar a la pantalla', 'ajustar'], ['Llenar la pantalla', 'llenar'], ['Estirar a la pantalla', 'estirar'], ['Centrar', 'centro'], ['Tamaño original', 'original']].map(([n, k]) => paso(n, () => colocar(k))),
  '-', ...[['Girar 90 grados', 'girar'], ['Espejo horizontal', 'espejo'], ['Espejo vertical', 'volteo']].map(([n, k]) => paso(n, () => colocar(k))), '-', paso('Quitar recorte y giro', () => colocar('reiniciar')),
] })
export const menuOrden = () => ({ text: t('Orden'), items: [paso('Traer al frente', () => alFrente(true)), paso('Subir', () => subir(1)), paso('Bajar', () => subir(-1)), paso('Enviar al fondo', () => alFrente(false))] })
/** Cambia el nombre de una fuente o de un elemento. Las partes de una misma pantalla tienen nombre propio; el resto comparte el de la fuente. */
export function renombrar(i, f, v) {
  v = v.trim()
  if (v) cambio((d) => { if (i && (i.nombre || !f || d.escenas.some((x) => x.elementos.filter((q) => q.fuente === f.id).length > 1))) i.nombre = v; else f.nombre = v }, 'nombre' + (i ?? f).id)
}
export function menuElemento() {
  const e = elegido()
  if (!e) return menuAgregar()
  const f = fuente(e.fuente), n = app.elegidos.length > 1
  menu([
    f && { text: t('Propiedades'), f: () => (app.panel = { clase: 'propiedades', fuente: f.id }) },
    f && { text: t('Filtros'), f: () => (app.panel = { clase: 'filtros', fuente: f.id }) },
    f?.tipo.startsWith('text_') && { text: t('Cambiar texto'), f: () => (app.panel = { clase: 'propiedades', fuente: f.id }) },
    !n && { text: t('Cambiar nombre'), f: () => (app.nombrando = e.id) },
    { text: t('Posición y recorte'), f: () => (app.panel = { clase: 'posicion' }) },
    '-',
    menuColocar(), menuOrden(),
    '-',
    { text: t('Elegir una parte'), f: () => (app.eligiendo = true) },
    { text: t('Duplicar'), f: duplicar }, { text: t('Copiar'), f: copiar }, { text: t('Pegar'), f: pegar },
    n && { text: t('Agrupar'), f: agrupar },
    !f && { text: t('Desagrupar'), f: desagrupar },
    '-',
    { text: e.on === false ? t('Mostrar') : t('Ocultar'), f: () => enEscena((_, s) => s.forEach((x) => (x.on = e.on === false))) },
    { text: e.fijo ? t('Desbloquear') : t('Bloquear'), f: () => { const v = !e.fijo; enEscena((_, s) => s.forEach((x) => (x.fijo = v))) } },
    { text: t('Quitar'), f: quitar },
  ])
}
/** Agrega un enlace o un widget. Todos comparten una sola ventana web. */
export function agregarWeb(clase) {
  const m = WIDGETS[clase], id = uid(), l = lienzoActual(), { w, h } = m
  const de = clase === 'chat' ? chatLibre(app.doc) : ''
  const nombre = libre(t(m.nombre) + (de && ` (${de})`), app.doc.fuentes.map((x) => x.nombre))
  const k = Math.min(1, l.w / w, l.h / h), e = elemento(id, (l.w - w * k) / 2, (l.h - h * k) / 2, w * k, h * k)
  cambio((d) => { d.fuentes.push({ id, tipo: 'web', nombre, ajustes: { clase, w, h, ...structuredClone(m.valores ?? {}), ...(m.valores?.fin ? { fin: t(m.valores.fin) } : {}), ...(de ? { de } : {}) }, filtros: [], audio: { volumen: 1, pistas: 1 } }); d.escenas.find((x) => x.id === escenaVista().id).elementos.push(e) })
  app.elegidos = [e.id]
  app.panel = { clase: 'propiedades', fuente: id }
}
const GRUPOS = [
  ['Capturar', ['monitor_capture', 'window_capture', 'game_capture', 'xshm_input', 'xcomposite_input', 'pipewire']],
  ['Cámara y archivos', ['dshow_input', 'v4l2_input', 'image_source', 'slideshow', 'ffmpeg_source']],
  ['Texto y color', ['text_', 'color_source']],
  ['Sonido', ['wasapi', 'pulse', 'alsa']],
]
export function menuAgregar() {
  const restantes = app.tipos.fuentes.filter((x) => x.tipo !== 'web'), esc = escenaVista()
  const grupos = GRUPOS.map(([n, ps]) => [n, restantes.filter((x) => ps.some((p) => x.tipo.startsWith(p)))])
  const otros = restantes.filter((x) => !grupos.some(([, l]) => l.includes(x)))
  const ya = app.doc.fuentes.filter((f) => !f.global)
  const escenas = escenasDe(app.lienzo).filter((e) => e.id !== esc.id)
  menu([
    ...grupos.flatMap(([n, l], i) => [i ? '-' : null, ...l.map((x) => (x.tipo.startsWith('text_') ? { text: t('Texto'), items: estilos(app.sistema).map((e) => ({ text: t(e.nombre), f: () => agregarTexto(e).catch((x) => avisar(x, true)) })) } : { text: x.nombre, f: () => agregarFuente(x.tipo).catch((e) => avisar(e, true)) }))]),
    '-', { text: t('Enlace del navegador'), f: () => agregarWeb('enlace') },
    { text: t('Widgets'), items: Object.entries(WIDGETS).filter(([k]) => k !== 'enlace').map(([k, w]) => ({ text: t(w.nombre), f: () => agregarWeb(k) })) },
    otros.length && { text: t('Más'), items: otros.map((x) => ({ text: x.nombre, f: () => agregarFuente(x.tipo).catch((e) => avisar(e, true)) })) },
    '-',
    ya.length && { text: t('Usar otra vez una fuente'), items: ya.map((f) => ({ text: f.nombre, f: () => usarFuente(f.id) })) },
    escenas.length && { text: t('Una escena dentro de esta'), items: escenas.map((e) => ({ text: e.nombre, f: () => usarFuente(e.id) })) },
  ])
}
