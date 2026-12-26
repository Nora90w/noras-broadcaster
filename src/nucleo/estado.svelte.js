// Estado compartido de la ventana. El documento (escenas, fuentes, destinos…) vive aquí y se copia al motor.
import { migrar, nuevo, completar, sinAlertas, sinVerde, alAire, capturaDoble, CHATS, MARCHA } from './documento.js'
import { t, deFuera, nombres, idioma } from './idioma.svelte.js'
const { invoke } = window.__TAURI__.core
const { listen, emit } = window.__TAURI__.event

export const app = $state({
  doc: null, tipos: {}, listo: false, caido: '', salidas: {}, fallos: {}, cortes: {}, datos: {}, equipo: {}, tamanos: {}, claves: [], convirtiendo: [],
  avisos: [], sistema: '', version: '',
  mensajes: [], sucesos: [], social: { conexiones: {}, voces: [] },
  guardados: { perfil: {}, coleccion: {} }, pregunta: null, nueva: null, bajando: null, temporizador: 0, completa: false,
  lienzo: 'h', previa: {}, elegidos: [], panel: null, creando: '', pagina: null, tapada: 0, deshacer: 0, rehacer: 0, eligiendo: false, nombrando: null, borrador: null,
})
export const uid = () => Math.random().toString(36).slice(2, 9)
/** Lo que llega muchas veces por segundo no pasa por Svelte: cada quien lo dibuja directo. */
export const rapidos = { medidores: new Set(), raton: new Set() }

export function avisar(texto, mal = false, accion = null) {
  const a = { id: uid(), texto: deFuera(String(texto).replace(/^Error: /, '')), mal, accion }
  if (app.avisos.some((x) => x.texto === a.texto)) return
  app.avisos.push(a)
  // La vista previa tapa lo que suba más: se quedan los tres últimos.
  if (app.avisos.length > 3) app.avisos.shift()
  setTimeout(() => cerrarAviso(a.id), mal ? 12000 : 6000)
}
export const cerrarAviso = (id) => (app.avisos = app.avisos.filter((x) => x.id !== id))
// Un cambio se envía en el próximo cuadro. Lo que se pide justo después espera a que llegue: si no, la escena o la fuente recién creada todavía no existe.
const alDia = () => (enviado ? Promise.race([enviado, new Promise((r) => setTimeout(r, 1000))]) : null)
export const accion = async (nombre, datos = {}) => { try { if (enviado) await alDia(); return await invoke('accion', { nombre, datos }) } catch (e) { avisar(e, true) } }
export const motor = async (orden, datos = {}) => { if (enviado) await alDia(); const r = await invoke('motor', { orden: { orden, ...datos } }); return r?.campos ? { ...r, campos: nombres(r.campos) } : r }

// ---- Historial: cada paso guarda el documento entero, que pesa unos pocos KB.
let atras = [], adelante = [], junto = '', juntoAt = 0
// La interfaz y los destinos no se deshacen: serían sorpresas en medio de un directo.
const foto = (d) => JSON.stringify({ lienzos: d.lienzos, fuentes: d.fuentes, escenas: d.escenas, transicion: d.transicion })
function volver(de, a) {
  if (!de.length) return
  a.push(foto(app.doc))
  Object.assign(app.doc, JSON.parse(de.pop()))
  junto = ''
  app.deshacer = atras.length; app.rehacer = adelante.length
  app.elegidos = app.elegidos.filter((id) => escenaVista()?.elementos.some((e) => e.id === id))
  enviar()
}
app.olvidar = () => { atras = []; adelante = []; app.deshacer = app.rehacer = 0 }
export const deshacer = () => volver(atras, adelante)
export const rehacer = () => volver(adelante, atras)

/** Cambia el documento. Los cambios seguidos con la misma `clave` son un solo paso al deshacer. */
export function cambio(f, clave = '') {
  const now = Date.now()
  if (!clave || clave !== junto || now - juntoAt > 1500) {
    atras.push(foto(app.doc))
    if (atras.length > 100) atras.shift()
    adelante = []
  }
  junto = clave; juntoAt = now
  const r = f(app.doc)
  app.deshacer = atras.length; app.rehacer = 0
  enviar()
  return r
}
/** Cambia algo que no se deshace: ajustes, destinos, paneles. */
export function ajuste(f) { const r = f(app.doc); enviar(); return r }

export const usarH264 = () => ajuste((x) => Object.assign(x.salida, { codec: 'h264', codificador: 'auto' }))

let pendiente = false, enviando = false, enviado = null
export function enviar() {
  if (pendiente) return
  pendiente = true
  let listo
  const este = (enviado = new Promise((r) => (listo = r)))
  requestAnimationFrame(async function mandar() {
    // Uno a la vez: si el motor va atrasado, solo le llega el último estado.
    if (enviando) return requestAnimationFrame(mandar)
    pendiente = false; enviando = true
    try { await invoke('cambiar', { doc: $state.snapshot(app.doc) }) } catch (e) { avisar(e, true) }
    enviando = false
    listo()
    if (enviado === este) enviado = null
  })
}

// ---- Atajos de lectura
export const lienzoActual = () => app.doc.lienzos.find((l) => l.id === app.lienzo) ?? app.doc.lienzos[0]
export const escenasDe = (l) => app.doc.escenas.filter((e) => e.lienzo === l)
/** La escena que se edita: en modo estudio es la previa; si no, la que está en vivo. */
export const escenaDe = (l) => { const id = (app.doc.interfaz.estudio && app.previa[l.id]) || l.escena; return app.doc.escenas.find((e) => e.id === id) ?? escenasDe(l.id)[0] }
export const escenaVista = () => escenaDe(lienzoActual())
export const fuente = (id) => app.doc.fuentes.find((f) => f.id === id)
export const nombreDe = (id) => fuente(id)?.nombre ?? app.doc.escenas.find((e) => e.id === id)?.nombre ?? '?'
export const tieneSonido = (f) => app.tipos.fuentes?.find((x) => x.tipo === f.tipo)?.sonido
export const enMarcha = (prefijo) => Object.keys(app.salidas).some((k) => k.startsWith(prefijo))

export function irA(escena) {
  const e = app.doc.escenas.find((x) => x.id === escena)
  app.elegidos = []
  if (app.doc.interfaz.estudio) {
    app.previa[e.lienzo] = escena
    // Las vinculadas cambian juntas también en la previa.
    if (e.grupo) app.doc.escenas.filter((x) => x.grupo === e.grupo).forEach((x) => (app.previa[x.lienzo] = x.id))
  } else accion('escena', { escena })
}
export function pasarAlAire() {
  const l = lienzoActual(), id = app.previa[l.id]
  if (!id || id === l.escena) return
  const antes = l.escena
  accion('escena', { escena: id })
  if (app.doc.interfaz.intercambiar) app.previa[l.id] = antes
}

export async function abrir() {
  const d = await invoke('cargar')
  Object.assign(app, { sistema: d.sistema, version: d.version, claves: d.claves })
  Object.assign(app.guardados, d.guardados ?? {})
  recibirTipos(d.resumen.tipos)
  d.resumen.salidas.forEach((x) => (app.salidas[x.salida] = x))
  let doc = d.estudio, primera = !doc
  if (!doc) {
    doc = (d.anterior && migrar(d.anterior, d)) || nuevo(d)
    if (doc.interfaz?.idioma) { await idioma(doc.interfaz.idioma); for (const x of [doc.fuentes, doc.escenas, doc.lienzos].flat()) x.nombre = t(x.nombre) }
  }
  const antiguas = sinAlertas(doc), verdes = sinVerde(doc)
  completar(doc, d)
  app.doc = doc
  app.lienzo = doc.lienzos.find((l) => l.id === doc.interfaz.lienzo && l.on !== false)?.id ?? doc.lienzos[0].id
  app.listo = d.resumen.listo
  if (primera || antiguas || verdes) enviar()
  if (antiguas) avisar(t('Se quitaron las alertas y metas de la app. Ahora se ponen con el enlace de tu servicio: en Fuentes, +, Enlace del navegador.'))
  centro('estado')
}
/** Órdenes para la ventana de widgets, que lee los chats y lleva encuestas y sorteos. */
export const centro = (que, datos = {}) => emit('centro', { que, ...datos })
listen('mensaje', (e) => { app.mensajes.push(e.payload); if (app.mensajes.length > 250) app.mensajes.splice(0, 50) })
listen('mensajes', (e) => (app.mensajes = e.payload))
listen('quitado', (e) => (app.mensajes = app.mensajes.filter((m) => m.id !== e.payload)))
listen('suceso', (e) => { app.sucesos.unshift({ ...e.payload, id: uid(), hora: Date.now() }); app.sucesos.length = Math.min(app.sucesos.length, 100) })
listen('estado-chat', (e) => (app.social = e.payload))
let crudos = null
/** Al cambiar de idioma, los nombres que mandó el motor se vuelven a traducir. */
export const retraducir = () => recibirTipos(crudos)
function recibirTipos(x) {
  if (!x?.fuentes) return
  crudos = x
  x = nombres(x)
  // Las fuentes web las arma la app; la del motor es solo la pieza que las dibuja.
  app.tipos = { ...x, fuentes: [...x.fuentes.filter((f) => f.tipo !== 'nora_web'), { tipo: 'web', nombre: 'Web', imagen: true }] }
}

// Solo la marcha de los relojes: así una donación no borra lo que se está editando.
listen('reloj', (e) => { for (const f of app.doc?.fuentes ?? []) { const m = e.payload[f.id]; if (m) { for (const k of MARCHA) delete f.ajustes[k]; Object.assign(f.ajustes, m) } } })
listen('doc', (e) => { if (app.doc) app.doc = e.payload })
listen('motor', ({ payload: v }) => {
  switch (v.ev) {
    case 'medidores': rapidos.medidores.forEach((f) => f(v.db)); break
    case 'raton': rapidos.raton.forEach((f) => f(v)); break
    case 'listo': recibirTipos(v.tipos); app.listo = true; app.caido = ''; app.doc && enviar(); break
    case 'caido':
      app.listo = false; app.tamanos = {}
      app.caido = v.final ? t('El motor de video no pudo abrir. Revisa el registro en Ajustes.') : t('El motor de video se cerró. Lo estoy abriendo otra vez.')
      break
    case 'fallo': app.caido = v.texto; break
    case 'tamanos': Object.assign(app.tamanos, v.de); break
    case 'datos': app.datos = v; break
    case 'salida':
      // El último error de cada destino queda a la vista hasta que se vuelva a intentar.
      if (v.salida.startsWith('directo:')) { const d = v.salida.slice(8); if (v.error) app.fallos[d] = t(v.error); else if (v.estado !== 'detenida') delete app.fallos[d]; cortes(d, v.estado) }
      if (v.estado === 'conectando' && v.salida.startsWith('directo:')) {
        const p = capturaDoble(app.doc, alAire(app.doc))
        if (p.length) avisar(t('Estás capturando la pantalla y el juego a la vez. Eso puede dar tirones en el juego. Si no la necesitas, oculta: {0}.', p.map((f) => f.nombre).join(', ')))
      }
      if (v.estado === 'detenida') {
        delete app.salidas[v.salida]
        if (v.error) avisar(`${nombreSalida(v.salida)}: ${v.error}${v.detalle ? ` (${v.detalle})` : ''}`, true)
        else if (v.archivo) guardado(v.archivo)
      } else app.salidas[v.salida] = { ...app.salidas[v.salida], ...v, desde: app.salidas[v.salida]?.desde ?? (v.estado === 'activa' ? Date.now() : undefined) }
      break
    case 'repeticion': guardado(v.archivo); break
    case 'temporizador': app.temporizador = 0; avisar(t('Se cumplió el tiempo: todo quedó detenido.')); break
    case 'convertir':
      app.convirtiendo = app.convirtiendo.filter((x) => x !== v.formato)
      if (v.estado === 'activa') app.convirtiendo.push(v.formato)
      else if (v.error) avisar(v.error, true)
      break
    case 'aviso': case 'error': avisar(v.texto, true); break
  }
})
/** Cuenta los cortes que llegan a los pocos segundos de conectar: un servidor que rechaza el directo hace justo eso. */
const desde = {}
function cortes(d, estado) {
  if (estado === 'activa') {
    const yo = (desde[d] = Date.now())
    setTimeout(() => { if (desde[d] === yo) delete app.cortes[d] }, 30000)
  } else {
    if (estado === 'reconectando' && desde[d]) app.cortes[d] = Date.now() - desde[d] < 15000 ? (app.cortes[d] ?? 0) + 1 : 0
    else if (estado === 'conectando') delete app.cortes[d]
    delete desde[d]
  }
}
/** Varias grabaciones que terminan juntas dan un solo aviso. */
let archivos = [], relojArchivos
function guardado(a) {
  archivos.push(/^[a-z]:/i.test(a) ? a.replaceAll('/', '\\') : a)
  clearTimeout(relojArchivos)
  relojArchivos = setTimeout(() => {
    const l = archivos.splice(0), carpeta = l[0].replace(/[\\/][^\\/]*$/, '')
    avisar(l.length > 1 ? t('{0} archivos guardados en {1}', l.length, carpeta) : t('Guardado en {0}', l[0]), false, { texto: t('Abrir carpeta'), f: () => invoke('abrir_carpeta', { ruta: l[0] }).catch((e) => avisar(e, true)) })
  }, 400)
}
export function nombreSalida(id) {
  const [clase, x] = id.split(':')
  return clase === 'directo' ? app.doc?.destinos.find((d) => d.id === x)?.nombre ?? x : clase === 'grabar' ? t('Grabación') : t('Repetición')
}
