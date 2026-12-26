// Lo que muestran los adornos. El chat, las encuestas y los sorteos los lleva el centro (centro.js); aquí solo se copian.
import { idioma } from '../nucleo/idioma.svelte.js'
const { invoke } = window.__TAURI__.core
const { listen, emit } = window.__TAURI__.event
export const c = $state({ piezas: [], w: 64, h: 64, mensajes: [], encuesta: null, sorteo: null, prueba: null })
export async function empezar() {
  let lengua
  const poner = (d) => {
    if (d.idioma !== lengua) idioma((lengua = d.idioma) || 'es')
    Object.assign(c, { piezas: d.piezas, w: d.w, h: d.h })
  }
  await Promise.all([
    listen('hoja', (e) => poner(e.payload)),
    listen('mensaje', (e) => { if (c.mensajes.push(e.payload) > 200) c.mensajes.splice(0, 50) }),
    listen('mensajes', (e) => (c.mensajes = e.payload)),
    listen('quitado', (e) => (c.mensajes = c.mensajes.filter((m) => m.id !== e.payload))),
    listen('reloj-prueba', (e) => (c.prueba = e.payload)),
    listen('estado-chat', (e) => Object.assign(c, { encuesta: e.payload.encuesta, sorteo: e.payload.sorteo })),
  ])
  poner(await invoke('datos_hoja'))
  emit('centro', { que: 'estado' })
}
