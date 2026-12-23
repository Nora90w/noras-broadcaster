import { test } from 'node:test'
import assert from 'node:assert/strict'
import { SITIOS, chatLibre, chatAjeno, canalesActivos, codecPara, cambianCodec, memoriaRetraso, espacioRetraso, minutos } from '../src/nucleo/documento.js'
const canal = (sitio, on = true) => ({ sitio, nombre: 'nora', on })
const doc = (de, mas = {}) => ({
  chat: { canales: [canal('twitch'), canal('kick'), canal('tiktok', false)] },
  fuentes: [{ id: 'c', nombre: 'Chat', ajustes: { clase: 'chat', de } }, { id: 'x', ajustes: {} }],
  escenas: [{ id: 'h1', lienzo: 'h', elementos: [{ fuente: 'c' }, { fuente: 'x' }] }, { id: 'v1', lienzo: 'v', elementos: [] }],
  destinos: [{ sitio: 'Twitch', on: true, lienzo: 'h' }, { sitio: 'Kick', on: true, lienzo: 'v' }], ...mas,
})
const n = (d) => chatAjeno(d).length
test('avisa del chat de otra plataforma solo en el directo de Twitch', () => {
  assert.equal(n(doc('')), 1)
  assert.equal(n(doc(undefined)), 1)
  assert.equal(n(doc('Kick')), 1)
  assert.equal(n(doc('Twitch')), 0)
  assert.equal(n(doc('', { chat: { canales: [canal('twitch')] } })), 0)
  assert.equal(n(doc('', { destinos: [{ sitio: 'Twitch', on: false, lienzo: 'h' }] })), 0)
  assert.equal(n(doc('', { destinos: [{ sitio: 'Twitch', on: true, lienzo: 'v' }] })), 0)
  assert.equal(n(doc('', { escenas: [{ id: 'h1', lienzo: 'h', elementos: [{ fuente: 'c', on: false }] }] })), 0)
})
test('encuentra el chat dentro de otra escena y no se pierde en círculos', () => {
  const e = (id, lienzo, ...f) => ({ id, lienzo, elementos: f.map((fuente) => ({ fuente })) })
  assert.equal(n(doc('Kick', { escenas: [e('h1', 'h', 'sub'), e('sub', 'otro', 'c', 'h1')] })), 1)
})
test('cada chat nuevo toma una plataforma distinta', () => {
  assert.deepEqual(canalesActivos(doc('')), ['Twitch', 'Kick'])
  assert.equal(chatLibre(doc('')), 'Twitch')
  assert.equal(chatLibre(doc('Twitch')), 'Kick')
  assert.equal(chatLibre({ fuentes: [], chat: { canales: [] } }), '')
})
test('los servidores de fábrica van cifrados', () => { for (const s of Object.values(SITIOS)) if (s.url) assert.match(s.url, /^rtmps:/) })
test('cada destino sale con un códec que acepta', () => {
  for (const sitio of ['Kick', 'Twitch', 'TikTok', 'Facebook']) assert.equal(codecPara({ sitio, url: '' }, 'hevc'), 'h264')
  assert.equal(codecPara({ sitio: 'YouTube', url: 'rtmps://a.rtmps.youtube.com/live2' }, 'hevc'), 'hevc')
  assert.equal(codecPara({ sitio: 'Otro', url: 'rtmps://fa7.global-contribute.live-video.net:443/app' }, 'av1'), 'h264')
  const d = { salida: { codec: 'hevc' }, destinos: [{ sitio: 'Kick', on: true }, { sitio: 'TikTok', on: false }, { sitio: 'YouTube', on: true }] }
  assert.equal(cambianCodec(d).length, 1)
  assert.equal(cambianCodec({ ...d, salida: { codec: 'h264' } }).length, 0)
})
test('la memoria del retraso suma una copia por destino', () => {
  const d = { salida: { bitrate: 6000, audio: 160, retraso: 300 }, lienzos: [{ id: 'h' }, { id: 'v', bitrate: 3000 }], destinos: [{ on: true, lienzo: 'h' }, { on: true, lienzo: 'v' }, { on: false, lienzo: 'h' }] }
  assert.equal(Math.round(memoriaRetraso(d)), 350)
  assert.equal(memoriaRetraso({ ...d, salida: { ...d.salida, retraso: 0 } }), 0)
  // El envío propio guarda una copia por compresión, con tope en la RAM.
  const propio = { salida: { codec: 'h264', bitrate: 6000, audio: 160, retraso: 300, envio: 'propio' }, lienzos: [], destinos: [1, 2, 3, 4].map((id) => ({ id, on: true, lienzo: 'h', sitio: 'Kick', url: 'rtmps://a/app' })) }
  assert.deepEqual(espacioRetraso(propio), { ram: 64, disco: 167 })
  assert.equal(minutos(300), '5:00'); assert.equal(minutos(65), '1:05')
})
