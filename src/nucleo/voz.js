// La voz del bot. Usa la voz elegida; si no hay o no responde, sigue con la que mejor hable ese idioma y, al final, la del sistema.
import { turnos } from './turnos.js'
import { plan, idiomaDe, idiomaVoz } from './idiomas.js'
const { invoke } = window.__TAURI__.core
const s = window.speechSynthesis
// En el lector sin navegador (cerebro.rs) el sonido lo hace la parte nativa.
const nativo = window.__TAURI__.nativo === true
const fila = turnos()
let voces = [], hablando = false, rota = 0, propias = { compacta: false, naturales: [] }, sonando = null, corte = 0
const cambio = new Set()
if (s) { const f = () => { voces = s.getVoices(); cambio.forEach((x) => x()) }; f(); s.addEventListener?.('voiceschanged', f) }
if (nativo) invoke('voces_sistema').then((x) => { voces = x; cambio.forEach((f) => f()) }).catch(() => {})
const mirar = () => invoke('voces').then((x) => { propias = x; cambio.forEach((f) => f()) }).catch(() => {})
let miradas = mirar()
/** Las voces de la app que fallaron o tardaron de más descansan un minuto: mientras, lee otra. */
const descansa = {}
window.__TAURI__.event.listen('voces', () => { for (const k in descansa) delete descansa[k]; miradas = mirar() })
const aTiempo = (p, ms) => new Promise((bien, mal) => {
  const z = setTimeout(() => mal('La voz tardó demasiado.'), ms)
  p.then((x) => { clearTimeout(z); bien(x) }, (e) => { clearTimeout(z); mal(e) })
})
export const lasVoces = () => voces.map((v) => [v.name, v.lang])
export const lasPropias = () => propias
export const alCambiarVoces = (f) => { cambio.add(f); return () => cambio.delete(f) }
const idioma = () => (document.documentElement.lang || 'es').slice(0, 2)

/** Dice algo con una voz de Windows. Se rinde si en unos segundos no empieza: a veces Windows se queda callado sin avisar. */
const conVentana = (t, b, v) => nativo ? invoke('speak', { text: t, rate: b.vel ?? 1, volume: b.vol ?? 1, voz: v.name }) : new Promise((bien, mal) => {
  const u = new SpeechSynthesisUtterance(t)
  if (v) { u.voice = v; u.lang = v.lang }
  u.rate = b.vel ?? 1; u.volume = b.vol ?? 1
  let empezo = false
  const fin = (f, x) => { clearTimeout(a); clearTimeout(z); f(x) }
  const a = setTimeout(() => { if (!empezo) { s.cancel(); fin(mal, 'La voz de Windows no respondió.') } }, 5000)
  const z = setTimeout(() => { s.cancel(); fin(bien) }, 45000)
  u.onstart = () => (empezo = true)
  u.onend = () => fin(bien)
  u.onerror = (e) => (['interrupted', 'canceled'].includes(e.error) ? fin(bien) : fin(mal, e.error))
  s.resume(); s.speak(u)
})
/** Prepara el sonido con una voz de la app. Entrega la función que lo toca y espera a que termine. */
async function conPropia(t, b, voz) {
  if (nativo) { const n = await invoke('preparar', { voz, texto: t, vel: b.vel ?? 1, vol: b.vol ?? 1 }); return () => invoke('tocar', { n }) }
  const wav = await invoke('voz_wav', { voz, texto: t, vel: b.vel ?? 1 })
  return async () => {
    const url = URL.createObjectURL(new Blob([wav], { type: 'audio/wav' })), a = new Audio(url)
    a.volume = b.vol ?? 1
    try {
      await new Promise((bien, mal) => {
        sonando = () => { a.pause(); bien() }
        const z = setTimeout(sonando, 60000)
        a.onended = () => { clearTimeout(z); bien() }
        a.onerror = () => { clearTimeout(z); mal('No pude reproducir la voz.') }
        a.play().catch((e) => { clearTimeout(z); mal(e.message) })
      })
    } finally { sonando = null; URL.revokeObjectURL(url) }
  }
}
const conSistema = (t, b) => invoke('speak', { text: t, rate: b.vel ?? 1, volume: b.vol ?? 1 })
/** El idioma en que se va a leer un mensaje. */
export const enQueIdioma = (texto, b = {}) => idiomaDe(texto, idiomaVoz(b.voz, lasVoces()) || idioma())
/** Deja listo un mensaje con la primera voz que responda. Las de Windows casi no tardan: se piden al tocar. */
async function preparar({ t, b, cuerpo, id }, turno) {
  await aTiempo(miradas, 5000).catch(() => {})
  let error
  const l = plan(cuerpo ?? t, b.voz, idioma(), { windows: Date.now() - rota < 60000 ? [] : lasVoces(), naturales: propias.naturales.filter((x) => x.puesta), compacta: propias.compacta, nuevas: propias.nuevas }, id)
  const buscar = async () => {
    for (let v; (v = l.shift()); ) {
      if (turno !== corte) return async () => {}
      const w = voces.find((x) => x.name === v)
      if (w) return () => conVentana(t, b, w).catch(async (e) => { error ??= e; rota = Date.now(); return (await buscar())() }) // descansa un minuto y se vuelve a intentar
      const clase = v.split(':')[0]
      if (Date.now() < (descansa[clase] ?? 0)) continue
      // En un equipo lento o con el juego a tope una voz puede no terminar nunca: el mensaje se lee con la siguiente.
      try { return await aTiempo(conPropia(t, b, v), 12000) } catch (e) {
        error ??= e
        if (clase !== 'compacta') descansa[clase] = Date.now() + 60000
      }
    }
    return () => (turno === corte ? conSistema(t, b).catch((e) => { throw error ?? e }) : undefined)
  }
  return buscar()
}
// El próximo mensaje se prepara mientras suena el de ahora: así no hay una pausa entre los dos.
let lista = null
function adelantar() {
  if (lista) return
  const x = fila.sacar(), turno = corte
  if (!x) return
  // Con varios esperando habla algo más rápido, para alcanzar a leerlos a todos.
  if (fila.largo > 2) x.b = { ...x.b, vel: Math.min(2, (x.b.vel ?? 1) * 1.2) }
  lista = { turno, tocar: preparar(x, turno) }
  lista.tocar.catch(() => {}) // la falla se avisa cuando le toca
}
/** Una voz que no contesta nunca no puede dejar mudo al bot: a los 90 segundos se sigue con el próximo mensaje. */
const conTope = (p) => new Promise((bien, mal) => {
  const z = setTimeout(() => mal('La voz no respondió.'), 90000)
  p.then((x) => { clearTimeout(z); bien(x) }, (e) => { clearTimeout(z); mal(e) })
})
async function seguir(alFallar) {
  if (hablando) return adelantar()
  // Al callar al bot empieza otro turno: esta vuelta termina sola y el próximo mensaje abre una nueva, sin esperar a lo que quedó a medias.
  const turno = corte
  hablando = true
  for (adelantar(); lista; adelantar()) {
    const esta = lista
    try {
      const tocar = await conTope(esta.tocar)
      if (turno !== corte) return
      lista = null
      adelantar()
      await conTope(Promise.resolve(tocar()))
    } catch (e) {
      if (turno !== corte) return
      if (lista === esta) lista = null
      alFallar?.(String(e))
    }
    if (turno !== corte) return
  }
  hablando = false
}
/** Abre la voz antes de que llegue un mensaje: abrirla en ese momento hace hablar tarde al bot. Las demás voces no lo necesitan. */
export async function calentar(b = {}) {
  await miradas
  if (nativo && plan('', b.voz, idioma(), { windows: lasVoces(), naturales: propias.naturales.filter((x) => x.puesta), compacta: propias.compacta, nuevas: propias.nuevas }, idioma())[0]?.startsWith('nueva:')) await invoke('calentar')
}
/** `sitio` es la plataforma de donde viene: se turnan entre ellas. */
export function decir(t, b = {}, alFallar, sitio, cuerpo, id) {
  if (!fila.entrar({ t, b, cuerpo, id }, sitio, b.espera ?? 6)) return false
  seguir(alFallar)
  return true
}
export function callar() { corte++; fila.vaciar(); lista = null; hablando = false; s?.cancel(); sonando?.(); invoke('callar').catch(() => {}) }
