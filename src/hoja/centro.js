// Centro del chat. Corre sin navegador (src-tauri/src/cerebro.rs), así el bot sigue leyendo aunque cierres la ventana.
// La ventana de adornos, si hace falta, solo muestra lo que este centro avisa (vista.svelte.js).
import { twitch } from './twitch.js'
import { kick } from './kick.js'
import { decir, callar, calentar, lasVoces, alCambiarVoces, enQueIdioma } from '../nucleo/voz.js'
import { agregados } from '../nucleo/idiomas.js'
import { makeFilter, paraLeer } from './filtro.js'
import { nuevaEncuesta, votar, participar, ganador, comando, rango } from './reglas.js'
const { invoke } = window.__TAURI__.core
const { listen, emit } = window.__TAURI__.event

const c = { chat: null, mensajes: [], encuesta: null, sorteo: null, conexiones: {} }
const copia = (x) => JSON.parse(JSON.stringify(x ?? null))
let id = 0, dejar = {}, malo = () => false, clave = '', anotar = [], usos = {}
const lista = (s) => (s ?? '').split(/[,\n]/).map((x) => x.trim()).filter(Boolean)
const bot = () => c.chat?.bot ?? {}

export async function empezar() {
  const poner = (d) => {
    document.documentElement.lang = d.idioma || 'es'
    // Apagar la voz también corta lo que esté diciendo, venga del botón, de los ajustes o de otra parte.
    const leia = c.chat?.bot?.leer
    c.chat = d.chat
    if (leia && !bot().leer) callar()
    const k = JSON.stringify([bot().bloquear, bot().permitir])
    if (k !== clave) { clave = k; malo = makeFilter(lista(bot().bloquear), lista(bot().permitir)) }
    conectar()
  }
  listen('hoja', (e) => poner(e.payload))
  listen('crudo', (e) => {
    const yo = dejar[SITIO[e.payload.site]]
    // Kick ya llega por su conexión: la página abierta para responder no debe repetir los mensajes.
    if (!yo?.pagina) return
    if (e.payload.m.length) yo.ultimo = Date.now()
    if (e.payload.estado) yo.pagina(e.payload.estado)
    e.payload.m.forEach((m) => (m.event ? suceso({ clase: m.kind || 'sub', user: m.user, texto: m.event, monto: m.amount, from: e.payload.site }) : recibir({ ...m, from: e.payload.site })))
  })
  listen('simular', (e) => (e.payload.text ? recibir({ ...e.payload, prueba: true }) : suceso({ ...e.payload, prueba: true })))
  listen('centro', (e) => ordenes[e.payload.que]?.(e.payload))
  poner(await invoke('datos_hoja'))
  alCambiarVoces(contar)
  setInterval(() => { if (anotar.length) invoke('anotar_chat', { lineas: anotar.splice(0).join('') }).catch(() => {}) }, 5000)
  setInterval(() => { if (bot().leer && Object.values(c.conexiones).includes('Conectado')) calentar(bot()).catch(() => {}) }, 15000)
  setInterval(() => { if (c.encuesta?.abierta && c.encuesta.fin && Date.now() > c.encuesta.fin) { c.encuesta.abierta = false; contar() } }, 500)
}
/** Cuenta a la ventana principal cómo va todo. Se junta para no avisar por cada voto. */
let avisado = 0
function contar() {
  clearTimeout(avisado)
  avisado = setTimeout(() => {
    const e = copia(c.encuesta), s = copia(c.sorteo)
    if (e) delete e.votantes
    emit('estado-chat', { conexiones: copia(c.conexiones), encuesta: e, sorteo: s && { ...s, gente: s.gente.length }, voces: lasVoces() })
  }, 120)
}

const DICE = {
  cargando: 'Conectando', listo: 'Conectado',
  verifica: 'La página pide comprobar que no eres un robot. Pulsa Abrir y resuélvelo una vez.',
  entrar: 'La página pide iniciar sesión para mostrar el chat. Pulsa Abrir.',
  fuera: 'El canal no está en vivo. El chat aparece solo cuando empiece.',
  apagado: 'El chat de este directo está desactivado.',
  nada: 'No encuentro el chat en la página. Pulsa Abrir para ver qué muestra.',
}
const SITIO = { Kick: 'kick', YouTube: 'youtube', TikTok: 'tiktok' }
function conectar() {
  const quiere = Object.fromEntries((c.chat?.canales ?? []).filter((x) => x.on && x.nombre).map((x) => [x.sitio, x.nombre]))
  for (const s in dejar) if (dejar[s].nombre !== quiere[s]) soltar(s)
  for (const s in quiere) if (!dejar[s]) {
    const nombre = quiere[s], yo = (dejar[s] = { nombre, fin: () => {}, pagina: null })
    yo.estado = (x) => { if (dejar[s] !== yo || c.conexiones[s] === x) return; c.conexiones[s] = x; contar() }
    if (s === 'twitch') yo.fin = twitch(nombre.trim().replace(/^.*twitch\.tv\//, '').replace(/[^\w]/g, ''), recibir, yo.estado, suceso, quitarRef, vetar)
    else if (s === 'kick') yo.fin = kick((otra) => invoke('kick_datos', { name: nombre, otra }), { recibir, estado: yo.estado, suceso, quitar: quitarRef, vetar, limpiar: vaciar, alFallar: () => dejar[s] === yo && porPagina(s, yo) })
    else porPagina(s, yo)
  }
}
function soltar(s) { dejar[s].fin(); delete dejar[s]; delete c.conexiones[s]; contar() }
/** Lee el chat desde la página oficial, abierta fuera de la vista. Si el directo no empieza, vuelve a mirar cada minuto. */
function porPagina(s, yo) {
  let vivo = true, reloj, fallos = 0, enVano = 0
  const cerrar = () => invoke('close_chat', { site: s })
  const luego = (ms = 60000) => { clearTimeout(reloj); reloj = setTimeout(probar, ms) }
  const probar = async () => {
    if (!vivo) return
    yo.estado(c.conexiones[s] === DICE.fuera ? DICE.fuera : 'Conectando')
    if (s === 'tiktok') {
      const si = await invoke('tiktok_vivo', { name: yo.nombre }).catch(() => null)
      if (!vivo) return
      if (si === false) { fallos = 0; yo.estado(DICE.fuera); return luego() }
      // Sin respuesta (el internet recién conecta, por ejemplo) se insiste: abrir la página gasta mucha más memoria.
      if (si === null && ++fallos < 4) { clearTimeout(reloj); reloj = setTimeout(probar, 5000 * fallos); return }
      fallos = 0
    }
    if (vivo) invoke('open_chat', { site: s, name: yo.nombre, ver: false }).catch((e) => { if (vivo) { yo.estado(String(e)); luego() } })
  }
  yo.pagina = (e) => {
    yo.estado(DICE[e] ?? DICE.nada)
    clearTimeout(reloj)
    // Sin directo no hace falta tener la página abierta gastando memoria.
    // Cada vez que se abre para nada se espera más, hasta 5 minutos: abrirla cuesta memoria y procesador.
    if (e === 'fuera' || e === 'apagado') { invoke('close_chat', { site: s, oculta: true }); luego(Math.min(300000, 60000 * 2 ** enVano++)) }
    if (e === 'listo') enVano = 0
  }
  yo.fin = () => { vivo = false; clearTimeout(reloj); clearInterval(yo.vigia); cerrar() }
  // En YouTube cada directo tiene su propio chat: si empieza otro, se pasa a ese.
  if (s === 'youtube') yo.vigia = setInterval(async () => {
    if (c.conexiones[s] !== 'Conectado' || Date.now() - (yo.ultimo ?? 0) < 180000) return
    const id = await invoke('youtube_directo', { name: yo.nombre }).catch(() => null)
    if (vivo && id && yo.id && id !== yo.id) probar()
    yo.id = id ?? yo.id
  }, 120000)
  probar()
}
const quitar = (f) => { for (const m of c.mensajes.filter(f)) emit('quitado', m.id); c.mensajes = c.mensajes.filter((m) => !f(m)) }
const quitarRef = (ref) => quitar((m) => m.ref === ref)
/** Un moderador lo expulsó: sus mensajes también desaparecen aquí. */
const vetar = (user, from) => user && quitar((m) => m.from === from && m.user.toLowerCase() === user.toLowerCase())
const vaciar = (from) => quitar((m) => m.from === from)

function recibir(m) {
  if (!m.text?.trim() || !m.user) return
  // Al volver a abrir una página trae mensajes que ya estaban en la lista.
  if (m.old && c.mensajes.some((x) => x.from === m.from && x.user === m.user && x.text === m.text)) return
  const oculto = malo(m.text) || malo(m.user), b = bot()
  const x = { id: ++id, ref: m.id, viejo: m.old, user: m.user, text: m.text, from: m.from, role: m.role ?? '', color: m.color ?? '', oculto, hora: Date.now(), prueba: m.prueba }
  c.mensajes.push(x)
  if (c.mensajes.length > 300) c.mensajes.splice(0, 50)
  emit('mensaje', x)
  if (m.old) return
  if (c.chat?.guardar) anotar.push(`${new Date().toLocaleTimeString('es')} [${m.from}] ${m.user}: ${m.text}\n`)
  if (votar(c.encuesta, m)) contar()
  if (participar(c.sorteo, m)) contar()
  const k = comando(c.chat?.comandos ?? [], m, usos)
  if (k && !oculto) ejecutar(k)
  if (b.leer && (rango(m) >= ({ subs: 1, mods: 2 }[b.quien] ?? 0) || m.from === 'TikTok')) {
    const s = paraLeer(m, { max: b.max, names: b.decir !== false, ignore: lista(b.ignorar), insultos: b.insultos, emojis: b.emojis, ordenes: b.ordenes, idioma: (t) => enQueIdioma(t, b), agregados }, malo)
    if (s) hablar(s.texto, m.from, s.cuerpo, s.id)
  }
}
function ejecutar(k) {
  if (k.hace === 'decir') { const s = k.dato.replaceAll('{usuario}', k.user).replaceAll('{texto}', k.texto); if (!malo(s)) hablar(s, k.from, k.dato.replaceAll('{usuario}', '').replaceAll('{texto}', k.texto)) }
  else if (k.hace) invoke('accion', { nombre: k.hace, datos: k.dato ? { [k.hace === 'escena' ? 'escena' : k.hace === 'macro' ? 'id' : 'fuente']: k.dato } : {} }).catch(() => {})
}
/** Las donaciones mueven la cuenta atrás. Se juntan un momento: cien rosas seguidas son un solo cambio. */
let donado = [], espera = 0
function contarDonacion({ clase, monto, user, texto, from }) {
  if (clase === 'raid') return
  donado.push({ clase, monto: +monto || 0, user, texto, from })
  espera ||= setTimeout(() => {
    const sucesos = donado
    donado = []; espera = 0
    invoke('accion', { nombre: 'reloj', datos: { sucesos } }).catch(() => {})
  }, 800)
}
export function suceso(e) {
  if (malo(e.user) || malo(e.texto ?? '')) e = { ...e, user: 'Alguien', texto: malo(e.texto ?? '') ? '' : e.texto }
  emit('suceso', e)
  if (!e.prueba) contarDonacion(e)
  // Los regalos de TikTok mueven la cuenta atrás, pero el bot no los lee: serían demasiados.
  if (bot().leer && bot().eventos && e.clase !== 'moneda') hablar(`${e.user} ${e.texto}`, e.from, e.texto) // el idioma lo da el texto, no el nombre
}

export function hablar(t, sitio, cuerpo, id) { decir(t, bot(), (e) => emit('motor', { ev: 'error', texto: `El bot no pudo hablar: ${e}` }), sitio, cuerpo, id) }
const ordenes = {
  estado: () => { contar(); emit('mensajes', copia(c.mensajes.slice(-200))) },
  voz: ({ texto }) => hablar(texto || 'Hola, soy el bot de Nora'),
  callar,
  limpiar: () => { c.mensajes = []; emit('mensajes', []) },
  quitar: ({ id }) => { c.mensajes = c.mensajes.filter((m) => m.id !== id); emit('quitado', id) },
  reconectar: ({ sitio }) => { if (dejar[sitio]) soltar(sitio); conectar() },
  encuesta: ({ pregunta, opciones, segundos }) => { c.encuesta = nuevaEncuesta(pregunta, opciones, segundos); contar() },
  cerrarEncuesta: () => { if (c.encuesta) c.encuesta.abierta = false; contar() },
  quitarEncuesta: () => { c.encuesta = null; contar() },
  sorteo: ({ palabra, premio }) => { c.sorteo = { palabra, premio, gente: [], abierto: true, ganador: null }; contar() },
  sortear: () => { if (!c.sorteo) return; c.sorteo.abierto = false; c.sorteo.ganador = copia(ganador(c.sorteo.gente)); contar() },
  quitarSorteo: () => { c.sorteo = null; contar() },
}
