// Forma del documento: valores de fábrica, migración desde la 0.2 y arreglos al abrir uno viejo.
import ESTILOS from './estilos.json' with { type: 'json' }
const uid = () => Math.random().toString(36).slice(2, 9)
export const SITIOS = {
  Twitch: { url: 'rtmps://ingest.global-contribute.live-video.net:443/app', max: 6000 },
  YouTube: { url: 'rtmps://a.rtmps.youtube.com/live2', max: 51000 },
  Kick: { url: '', max: 8000 },
  TikTok: { url: '', max: 6000, lienzo: 'v' },
  Facebook: { url: 'rtmps://live-api-s.facebook.com:443/rtmp/', max: 8000 },
  Otro: { url: '' },
}
const WIN = (s) => s === 'windows'
export const TIPO = {
  pantalla: (s) => (WIN(s) ? 'monitor_capture' : 'xshm_input'),
  ventana: (s) => (WIN(s) ? 'window_capture' : 'xcomposite_input'),
  pc: (s) => (WIN(s) ? 'wasapi_output_capture' : 'pulse_output_capture'),
  mic: (s) => (WIN(s) ? 'wasapi_input_capture' : 'pulse_input_capture'),
  camara: (s) => (WIN(s) ? 'dshow_input' : 'v4l2_input'),
  texto: (s) => (WIN(s) ? 'text_gdiplus' : 'text_ft2_source'),
}
/** Códec con el que sale un destino. Fuera de YouTube y de los servidores propios, siempre H.264. Igual que `codec_para` en estudio.rs. */
export const codecPara = (x, codec) => (codec !== 'h264' && (!['YouTube', 'Otro'].includes(x.sitio) || /\.live-video\.net/i.test(x.url)) ? 'h264' : codec)
/** Destinos encendidos que no pueden salir con el códec elegido. */
export const cambianCodec = (d) => d.destinos.filter((x) => x.on && codecPara(x, d.salida.codec) !== d.salida.codec)
/** Tope del retraso de la transmisión, en segundos. Igual que `MAX_DELAY` en salidas.cpp. */
export const RETRASO_MAX = 300
export const kbpsDe = (d, x) => x.bitrate || d.lienzos.find((l) => l.id === x.lienzo)?.bitrate || d.salida.bitrate
/** MB que ocupa el retraso: lo comprimido que espera. Hay una sola copia
 * por compresión, y lo que pasa de 64 MB va a un archivo temporal. */
export function espacioRetraso(d) {
  const mb = (kbps) => (d.salida.retraso * (kbps + d.salida.audio)) / 8000
  const colas = new Map()
  let ram = 0
  let disco = 0
  for (const x of d.destinos.filter((x) => x.on))
    if (x.url.startsWith('rtmp')) colas.set([x.lienzo, kbpsDe(d, x), codecPara(x, d.salida.codec), x.pista ?? 1].join(), mb(kbpsDe(d, x)))
    else ram += mb(kbpsDe(d, x))
  for (const m of colas.values()) (ram += Math.min(m, 64)), (disco += Math.max(0, m - 64))
  return { ram, disco }
}
export const memoriaRetraso = (d) => espacioRetraso(d).ram
/** Segundos como 4:05. */
export const minutos = (s) => `${Math.floor(s / 60)}:${String(Math.floor(s % 60)).padStart(2, '0')}`
/** Lo que cambia mientras corre un reloj. Igual que en reloj.rs: solo lo mueve la app. */
export const MARCHA = ['hasta', 'quedan', 'desde', 'van']
/** Lo que puede cambiar la cuenta atrás: clave, nombre y segundos de fábrica. Los mismos que en reloj.rs. */
export const VALEN = [['s_moneda', 'Cada moneda de TikTok', 1], ['s_kick', 'Cada Kick', 1], ['s_sub', 'Cada suscripción o miembro', 60], ['s_bits', 'Cada 100 bits', 60], ['s_super', 'Cada Super Chat', 60]]
/** Donaciones para probar la cuenta atrás: plataforma, nombre, clase y cantidad. */
export const DONACIONES = [
  ['TikTok', 'Rosa (1 moneda)', 'moneda', 1], ['TikTok', 'TikTok (1 moneda)', 'moneda', 1], ['TikTok', 'Perfume (20 monedas)', 'moneda', 20], ['TikTok', 'Dona (30 monedas)', 'moneda', 30], ['TikTok', 'Galaxia (1000 monedas)', 'moneda', 1000],
  ['Kick', '10 Kicks', 'kicks', 10], ['Kick', '100 Kicks', 'kicks', 100], ['Kick', 'Suscripción', 'sub', 1], ['Kick', '5 suscripciones regaladas', 'regalo', 5],
  ['Twitch', 'Suscripción', 'sub', 1], ['Twitch', '100 bits', 'bits', 100], ['YouTube', 'Miembro', 'miembro', 1], ['YouTube', 'Super Chat', 'superchat', 1],
]
/** Milisegundos como 05:00 o 01:05:00. */
export function comoReloj(ms) {
  const s = Math.ceil(Math.max(0, ms) / 1000), dos = (n) => String(n).padStart(2, '0')
  return (s >= 3600 ? dos(Math.floor(s / 3600)) + ':' : '') + dos(Math.floor(s / 60) % 60) + ':' + dos(s % 60)
}
export const FPS_COMUNES = ['10/1', '20/1', '24000/1001', '24/1', '25/1', '30000/1001', '30/1', '48/1', '50/1', '60000/1001', '60/1', '120/1', '144/1', '165/1', '240/1', '360/1']
/** Fotogramas por segundo escritos a mano. Los de televisión son fracciones: 59,94 es 60000/1001. */
export function fraccion(v) {
  const n = [24000, 30000, 60000, 120000].find((n) => Math.abs(n / 1001 - v) < 0.011)
  return n ? [n, 1001] : [Math.min(1000, Math.max(1, Math.round(v))), 1]
}
/** La misma forma con otro alto (el lado corto). */
export function conAlto(w, h, alto) { const k = alto / Math.max(1, Math.min(w, h)); return { w: Math.round((w * k) / 4) * 4, h: Math.round((h * k) / 2) * 2 } }
/** Cambia el tamaño de un lienzo y lleva todo lo que tiene a la nueva escala. Con `alto` se conserva la forma. */
export function medirLienzo(x, l, alto, w, h) {
  if (alto) ({ w, h } = conAlto(l.w, l.h, alto))
  w = Math.max(64, Math.min(8192, w)); h = Math.max(64, Math.min(8192, h))
  const kx = w / l.w, ky = h / l.h
  x.escenas.filter((e) => e.lienzo === l.id).forEach((e) => e.elementos.forEach((i) => { i.x = Math.round(i.x * kx); i.y = Math.round(i.y * ky); i.w = Math.round(i.w * kx); i.h = Math.round(i.h * ky) }))
  l.w = w; l.h = h
}
/** Destinos a la vez con los que se ha probado la app. */
export const PROBADOS = 4
export const CHATS = { twitch: 'Twitch', kick: 'Kick', youtube: 'YouTube', tiktok: 'TikTok' }
/** Canales de chat encendidos, por su nombre: Kick, Twitch… */
export const canalesActivos = (d) => (d.chat?.canales ?? []).filter((x) => x.on && x.nombre).map((x) => CHATS[x.sitio])
/** Con qué plataforma nace un chat en pantalla: la primera que todavía no tenga el suyo. */
export function chatLibre(d) {
  const hay = canalesActivos(d)
  return hay.find((x) => !d.fuentes.some((f) => f.ajustes?.clase === 'chat' && f.ajustes.de === x)) ?? hay[0] ?? ''
}
/** Los chats en pantalla que mostrarían mensajes de otra plataforma en un directo de Twitch. Sus condiciones no lo permiten. */
export function chatAjeno(d) {
  const lienzos = new Set(d.destinos.filter((x) => x.on && x.sitio === 'Twitch').map((x) => x.lienzo)), hay = canalesActivos(d), malos = new Set()
  const vistas = new Set()
  const mirar = (e) => {
    if (!e || vistas.has(e.id)) return
    vistas.add(e.id)
    for (const i of e.elementos) {
      if (i.on === false) continue
      const f = d.fuentes.find((x) => x.id === i.fuente)
      // Un elemento también puede ser otra escena.
      if (!f) mirar(d.escenas.find((x) => x.id === i.fuente))
      else if (f.ajustes?.clase === 'chat' && (f.ajustes.de ? f.ajustes.de !== 'Twitch' : hay.some((x) => x !== 'Twitch'))) malos.add(f.id)
    }
  }
  d.escenas.filter((e) => lienzos.has(e.lienzo)).forEach(mirar)
  return d.fuentes.filter((f) => malos.has(f.id))
}
/** Pantalla y juego capturándose a la vez en estas escenas: es el doble de trabajo y puede dar tirones. Devuelve las pantallas, o nada. */
export function capturaDoble(d, escenas) {
  const vistas = new Set(), juegos = new Set(), pantallas = new Set()
  const mirar = (id) => {
    if (vistas.has(id)) return
    vistas.add(id)
    for (const i of d.escenas.find((x) => x.id === id)?.elementos ?? []) {
      if (i.on === false) continue
      const f = d.fuentes.find((x) => x.id === i.fuente)
      // Un elemento también puede ser otra escena.
      if (!f) mirar(i.fuente)
      else if (f.tipo === 'game_capture') juegos.add(f)
      else if (f.tipo === 'monitor_capture') pantallas.add(f)
    }
  }
  escenas.forEach(mirar)
  return juegos.size ? [...pantallas] : []
}
/** Las escenas que se están dibujando para la transmisión. */
export const alAire = (d) => d.lienzos.filter((l) => l.on !== false).map((l) => l.escena)
/** ¿Esa fuente se ve ahora? Cuenta también si está en una escena puesta dentro de otra. */
export function seVe(d, id) {
  const vistas = new Set(), entra = (e) => {
    if (vistas.has(e)) return false
    vistas.add(e)
    return (d.escenas.find((x) => x.id === e)?.elementos ?? []).some((i) => i.on !== false && (i.fuente === id || entra(i.fuente)))
  }
  return alAire(d).some(entra)
}
/** Quita una escena. Sus vinculadas en los otros lienzos se van con ella si están vacías; si tienen algo, se quedan. Ningún lienzo queda en una escena vacía. */
export function sinEscena(d, id) {
  const e = d.escenas.find((x) => x.id === id), otra = d.escenas.find((x) => x.lienzo === e.lienzo && x.id !== id)
  if (!otra) return false
  const fuera = new Set([id])
  for (const x of d.escenas) if (e.grupo && x.grupo === e.grupo && x.id !== id && !x.elementos.length && d.escenas.some((y) => y.lienzo === x.lienzo && y.id !== x.id)) fuera.add(x.id)
  for (const l of d.lienzos) if (fuera.has(l.escena)) {
    const quedan = d.escenas.filter((x) => x.lienzo === l.id && !fuera.has(x.id))
    l.escena = (quedan.find((x) => otra.grupo && x.grupo === otra.grupo) ?? quedan[0]).id
  }
  d.escenas = d.escenas.filter((x) => !fuera.has(x.id))
  d.escenas.forEach((x) => (x.elementos = x.elementos.filter((i) => !fuera.has(i.fuente))))
  return true
}
export const elemento = (fuente, x, y, w, h, mas = {}) => ({ id: uid(), fuente, x: Math.round(x), y: Math.round(y), w: Math.round(w), h: Math.round(h), giro: 0, izq: 0, arr: 0, der: 0, aba: 0, encaje: 'dentro', on: true, ...mas })
const sonido = (id, tipo, nombre, ajustes = {}, audio = {}) => ({ id, tipo, nombre, ajustes, global: true, filtros: [], audio: { volumen: 1, pistas: 1, ...audio } })

/**
 * Quita las alertas, metas y últimos eventos que la app traía antes. Ahora eso llega con el enlace del servicio de cada persona.
 * También sus pasos en macros y comandos. Devuelve si había algo.
 */
export function sinAlertas(d) {
  const fuera = new Set((d.fuentes ?? []).filter((f) => f.tipo === 'web' && ['alertas', 'meta', 'evento'].includes(f.ajustes?.clase)).map((f) => f.id))
  const pasos = (d.macros ?? []).some((m) => m.pasos?.some((p) => p.hace === 'alerta')), comandos = d.chat?.comandos?.some((k) => k.hace === 'alerta')
  if (fuera.size) {
    d.fuentes = d.fuentes.filter((f) => !fuera.has(f.id))
    for (const e of d.escenas ?? []) e.elementos = e.elementos.filter((i) => !fuera.has(i.fuente))
  }
  if (pasos) for (const m of d.macros) m.pasos = m.pasos?.filter((p) => p.hace !== 'alerta')
  if (comandos) d.chat.comandos = d.chat.comandos.filter((k) => k.hace !== 'alerta')
  return !!(fuera.size || pasos || comandos)
}
/** Antes los relojes nacían con un fondo verde. Una sola vez, a los que siguen como vinieron se les quita; los elegidos a mano no cambian. */
export function sinVerde(d) {
  if (d.interfaz?.sin_verde) return false
  let hubo = false
  for (const { ajustes: a } of d.fuentes ?? []) if (a?.clase && a.fondo === '#0e2316' && a.opacidad === 0.9) { a.fondo = '#111111'; if (a.clase === 'reloj') a.opacidad = 0; hubo = true }
  d.interfaz = { ...d.interfaz, sin_verde: true }
  return hubo
}
export function completar(d, { carpeta, sistema }) {
  sinAlertas(d)
  d.v = 1
  d.fps ??= 60; d.suave ??= false; d.fps_den ??= 1; d.fps_tipo ??= [10, 20, 24, 25, 30, 48, 50, 60, 120, 144, 165, 240, 360].includes(d.fps) ? 'comun' : 'entero'
  d.transicion ??= { tipo: 'fade_transition', ms: 300, ajustes: {} }
  d.destinos ??= []
  d.salida = { codec: 'h264', codificador: 'auto', bitrate: 6000, calidad: 'minimo', clave_seg: 2, audio: 160, retraso: 0, juego: false, avanzado: {}, ...d.salida }
  d.grabar = { formatos: ['mkv'], calidad: 'igual', qp: 20, bitrate: 20000, audio_tipo: 'aac', audio: 0, pistas: 1, cortar_min: 0, lienzos: [], al_transmitir: false, mantener: false, ...d.grabar }
  d.grabar.carpeta ||= carpeta
  d.repeticion = { formatos: ['mp4'], segundos: 30, mb: 512, calidad: 'grabar', qp: 20, bitrate: 20000, al_transmitir: false, mantener: false, ...d.repeticion }
  d.perfil ??= 'Principal'
  d.coleccion ??= 'Principal'
  d.atajos ??= {}
  d.chat ??= {}
  // Datos públicos del registro de la app en cada plataforma. Las claves no van aquí.
  delete d.chat.apps; delete d.chat.tikfinity
  d.chat = { canales: ['twitch', 'kick', 'youtube', 'tiktok'].map((sitio) => ({ sitio, nombre: '', on: false })), comandos: [], guardar: false, letra: 14, ...d.chat, bot: { leer: true, vel: 1, vol: 1, max: 180, decir: true, quien: 'todos', eventos: true, insultos: 'quitar', emojis: true, ordenes: false, espera: 6, bloquear: '', permitir: '', ignorar: 'Nightbot, StreamElements, Streamlabs', voz: '', ...d.chat.bot } }
  d.macros ??= []
  d.remoto = { on: false, celular: false, puerto: 4747, ...d.remoto }
  d.monitor ??= { nombre: 'Default', dispositivo: 'default' }
  d.interfaz = {
    idioma: 'es', tema: 'oscuro', escala: 1, estudio: false, intercambiar: true, iman: true, guias: false, confirmar: true, confirmar_inicio: false, confirmar_grabar: false, esconder: false, buscar_version: true, ver_estadisticas: false, inicio_oculto: false, seguir_oculto: false, encima: false, bloqueo: false, fijos: false,
    iman_fuerza: 9, iman_bordes: true, iman_centro: true, iman_fuentes: true,
    paneles: { izquierda: [], abajo: ['escenas', 'fuentes', 'mezclador', 'destinos', 'controles'], derecha: ['propiedades', 'chat'], ocultos: ['actividad', 'botones', 'estadisticas'] },
    medidas: { abajo: 250, izquierda: 270, derecha: 310 }, anchos: {}, ...d.interfaz,
  }
  for (const f of d.fuentes) { if (f.ajustes?.clase === 'chat') f.ajustes.de ??= ''; f.filtros ??= []; f.ajustes ??= {}; f.audio ??= { volumen: 1, pistas: 1 } }
  for (const l of d.lienzos) if (!d.escenas.some((e) => e.id === l.escena && e.lienzo === l.id)) l.escena = d.escenas.find((e) => e.lienzo === l.id)?.id
  return d
}
function base(s) {
  return {
    lienzos: [{ id: 'h', nombre: 'Horizontal', w: 1920, h: 1080, on: true, escena: 'e1' }, { id: 'v', nombre: 'Vertical', w: 1080, h: 1920, on: false, escena: 'v1' }],
    fuentes: [
      { id: 'pantalla', tipo: TIPO.pantalla(s), nombre: 'Pantalla', ajustes: WIN(s) ? { method: 0 } : {} },
      sonido('pc', TIPO.pc(s), 'Sonido del PC', { device_id: 'default' }),
      sonido('mic', TIPO.mic(s), 'Micrófono', { device_id: 'default' }),
    ],
    escenas: [
      { id: 'e1', nombre: 'Principal', lienzo: 'h', grupo: 'g1', elementos: [elemento('pantalla', 0, 0, 1920, 1080)] },
      { id: 'v1', nombre: 'Principal', lienzo: 'v', grupo: 'g1', elementos: [elemento('pantalla', 0, 0, 1080, 1920, { encaje: 'llenar' })] },
    ],
  }
}
export function nuevo({ sistema, idioma }) {
  const d = base(sistema)
  if (idioma) d.interfaz = { ...d.interfaz, idioma }
  d.fuentes.push({ id: 'pausa', tipo: TIPO.texto(sistema), nombre: 'Ya vuelvo', ajustes: texto(sistema, 'Ya vuelvo', 160) })
  for (const [l, w, h] of [['h', 1920, 1080], ['v', 1080, 1920]])
    d.escenas.push({ id: l + '2', nombre: 'Pausa', lienzo: l, grupo: 'g2', elementos: [elemento('pausa', w * 0.15, h * 0.4, w * 0.7, h * 0.2)] })
  return d
}
export const texto = (s, text, size = 96) => ({ text, font: { face: WIN(s) ? 'Segoe UI' : 'Sans', size, style: 'Bold', flags: 1 }, ...(WIN(s) ? { color: 0xffffff, outline: true, outline_size: 4, outline_color: 0x0c0f0b } : { outline: true }) })

/** Los estilos de texto que se pueden agregar. */
export const estilos = (s) => ESTILOS.filter((e) => WIN(s) || e.solo !== 'windows')
/** Lo que cambia un estilo. Lo demás (lo que dice, la letra, el archivo) es de la persona. */
const LOOK = ['gap', 'color', 'opacity', 'gradient', 'gradient_color', 'gradient_opacity', 'color1', 'color2', 'bk_color', 'bk_opacity', 'bk_margin', 'bk_round', 'outline', 'outline_size', 'outline_color', 'outline_opacity', 'glow', 'glow_color', 'drop_shadow', 'vertical']
// El motor guarda el color al revés: azul, verde, rojo.
const tono = (h) => { const n = parseInt(h.slice(1), 16); return ((n & 0xff) << 16) | (n & 0xff00) | (n >> 16) }
export function conEstilo(s, a, e) {
  const r = Object.fromEntries(Object.entries(a).filter(([k]) => !LOOK.includes(k))), arriba = tono(e.arriba), abajo = e.abajo ? tono(e.abajo) : arriba
  Object.assign(r, WIN(s) ? { color: arriba, gradient: !!e.abajo, gradient_color: abajo } : { color1: (arriba | 0xff000000) >>> 0, color2: (abajo | 0xff000000) >>> 0 })
  for (const [k, v] of Object.entries(e.ajustes)) r[k] = typeof v === 'string' ? tono(v) : v
  return r
}
/** Pone o quita el movimiento de un texto: es un filtro como los demás. */
export function conMovimiento(f, e, ancho, nombre) {
  const id = 'mov-' + f.id
  f.filtros = f.filtros.filter((x) => x.id !== id)
  if (e.corre) f.filtros.push({ id, tipo: 'scroll_filter', nombre, on: true, ajustes: { speed_x: e.corre, speed_y: 0, loop: true, limit_cx: true, cx: ancho } })
}
export const textoNuevo = (s, text, e) => ({ ...conEstilo(s, { text, font: { face: WIN(s) ? 'Segoe UI' : 'Sans', size: e.tam, style: 'Bold', flags: 1 } }, e), ...(e.id === 'archivo' ? { [WIN(s) ? 'read_from_file' : 'from_file']: true } : {}) })

/** Trae lo que la persona ya tenía puesto en la versión 0.2. */
export function migrar(a, { sistema }) {
  const d = base(sistema), s = sistema
  const [h1, v1] = [d.escenas[0].elementos, d.escenas[1].elementos]
  const c = a.capture ?? {}
  if (c.kind === 'window' && c.exe) Object.assign(d.fuentes[0], { tipo: TIPO.ventana(s), nombre: c.exe, ajustes: { window: `::${c.exe}`, priority: 2, method: 0 } })
  d.fuentes[0].ajustes[WIN(s) ? 'capture_cursor' : 'show_cursor'] = c.cursor !== false
  if (c.kind === 'window') d.fuentes[0].ajustes.cursor = c.cursor !== false
  d.fuentes[0]._monitor = c.monitor ?? 0
  if (c.stretch) h1[0].encaje = 'estirar'
  const [W, H] = [1920, 1080]
  // Cada parte recortada es la misma fuente con otro recorte.
  const sw = c.source_width || 1920, sh = c.source_height || 1080
  for (const p of a.crops ?? []) {
    const [x, y, w, h] = p.from ?? [0, 0, 1, 1]
    const crop = { izq: Math.round(x * sw), arr: Math.round(y * sh), der: Math.round((1 - x - w) * sw), aba: Math.round((1 - y - h) * sh), nombre: p.name, on: !!p.enabled }
    const shape = (w * sw) / (h * sh)
    if (p.in_wide !== false && p.wide) h1.push(elemento('pantalla', p.wide[0] * W, p.wide[1] * H, p.wide[2] * W, (p.wide[2] * W) / shape, crop))
    if (p.in_tall !== false && p.tall) v1.push(elemento('pantalla', p.tall[0] * 1080, p.tall[1] * 1920, p.tall[2] * 1080, (p.tall[2] * 1080) / shape, crop))
  }
  if (a.crops_only) h1[0].on = v1[0].on = false
  const esquina = (at = '', size = 25, forma) => { const w = (size / 100) * W, h = w / forma; return [at.includes('derecha') ? W - w - 38 : 38, at.includes('abajo') ? H - h - 32 : 32, w, h] }
  const cam = a.camera ?? {}, logo = a.logo ?? {}, over = a.overlay ?? {}
  if (cam.source) {
    d.fuentes.push({ id: 'camara', tipo: TIPO.camara(s), nombre: 'Cámara', ajustes: {}, _camara: cam.source })
    h1.push(elemento('camara', ...esquina(cam.corner, cam.size, 16 / 9), { on: !!cam.enabled }))
    v1.push(elemento('camara', 0, 0, 1080, 607, { encaje: 'llenar', on: !!cam.enabled }))
    if (a.vertical_layout && a.vertical_layout !== 'recorte') Object.assign(v1[0], { y: 607, h: 1313 })
  }
  if (logo.source) {
    d.fuentes.push({ id: 'logo', tipo: 'image_source', nombre: 'Imagen', ajustes: { file: logo.source } })
    h1.push(elemento('logo', ...esquina(logo.corner, logo.size ?? 10, 1), { on: !!logo.enabled }))
    v1.push(elemento('logo', 40, 40, 220, 220, { on: !!logo.enabled }))
  }
  if (over.text) {
    d.fuentes.push({ id: 'texto', tipo: TIPO.texto(s), nombre: 'Texto', ajustes: texto(s, over.text) })
    h1.push(elemento('texto', 38, 940, 900, 100, { on: !!over.text_on }))
  }
  d.fuentes.push({ id: 'pausa', tipo: TIPO.texto(s), nombre: 'Texto de la pausa', ajustes: texto(s, over.pause_text || 'Ya vuelvo', 160) })
  for (const [l, w, h] of [['h', W, H], ['v', 1080, 1920]])
    d.escenas.push({ id: l + '2', nombre: 'Pausa', lienzo: l, grupo: 'g2', elementos: [elemento('pausa', w * 0.15, h * 0.4, w * 0.7, h * 0.2)] })
  // Los enlaces del navegador llegan como fuentes web, en el mismo lugar que tenían.
  for (const l of (over.links ?? []).filter((l) => l.url)) {
    const id = uid(), w = l.w ?? l.width ?? 800, h = l.h ?? l.height ?? 600
    d.fuentes.push({ id, tipo: 'web', nombre: l.name || 'Enlace', ajustes: { clase: 'enlace', url: l.url, w, h } })
    h1.push(elemento(id, (W - w) / 2, (H - h) / 2, w, h, { on: l.on !== false }))
  }
  const au = a.audio ?? {}
  Object.assign(d.fuentes[1], { _dispositivo: au.system_device, audio: { volumen: au.system_volume ?? 1, mudo: au.system === false, pistas: 1 } })
  Object.assign(d.fuentes[2], { _dispositivo: au.mic_device, audio: { volumen: au.mic_volume ?? 1, mudo: au.mic === false, pistas: 1 } })
  for (const x of au.extra ?? []) d.fuentes.push({ ...sonido(uid(), x.input ? TIPO.mic(s) : TIPO.pc(s), x.device, {}, { volumen: x.volume ?? 1, mudo: !!x.off }), _dispositivo: x.device })
  d.destinos = (a.destinations ?? []).map((x) => ({ id: x.id, nombre: x.name, sitio: Object.keys(SITIOS).find((k) => x.name?.startsWith(k)) ?? 'Otro', url: x.url, on: !!x.enabled, lienzo: x.vertical ? 'v' : 'h' }))
  d.lienzos[1].on = d.destinos.some((x) => x.on && x.lienzo === 'v')
  const v = a.video ?? {}
  d.fps = v.fps ?? 60
  d.salida = { bitrate: v.bitrate ?? 6000, codec: v.codec ?? 'h264', calidad: v.quality ?? 'minimo', audio: au.bitrate ?? 160 }
  d.grabar = { formatos: a.record?.formats ?? ['mkv'], carpeta: a.record?.dir, calidad: a.record?.high_quality ? 'alta' : 'igual' }
  if (a.replay_seconds) d.repeticion = { segundos: a.replay_seconds }
  const k = a.hotkeys ?? {}
  d.atajos = Object.fromEntries(Object.entries({ todo: k.go, mudo: k.mute, guardar_repeticion: k.replay, 'escena:h2': k.pause }).filter(([, x]) => x))
  return d
}
