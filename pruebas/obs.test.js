import { test } from 'node:test'
import assert from 'node:assert/strict'
import { desdeObs, colocarObs } from '../src/nucleo/obs.js'
let n = 0
const uid = () => 'u' + ++n
const item = (m) => ({ visible: true, rot: 0, align: 5, bounds_type: 0, pos: { x: 0, y: 0 }, scale: { x: 1, y: 1 }, crop_left: 0, crop_right: 0, crop_top: 0, crop_bottom: 0, ...m })
const obs = {
  resolution: { x: 1920, y: 1080 }, scene_order: [{ name: 'B' }, { name: 'A' }], current_program_scene: 'A',
  DesktopAudioDevice1: { id: 'wasapi_output_capture', name: 'PC', uuid: 'pc', settings: { device_id: 'default' }, volume: 0.5 },
  sources: [
    { id: 'game_capture', versioned_id: 'game_capture', name: 'Juego', uuid: 'j', settings: { capture_mode: 'any_fullscreen' }, filters: [{ versioned_id: 'crop_filter', name: 'Recorte', settings: {} }, { versioned_id: 'raro', name: 'Raro' }] },
    { id: 'browser_source', name: 'Alertas', uuid: 'w', settings: { url: 'https://ejemplo.test/a', width: 800, height: 600 } },
    { id: 'cosa_rara', name: 'Plugin', uuid: 'x' },
    { id: 'scene', name: 'A', uuid: 'a', settings: { items: [item({ source_uuid: 'j', name: 'Juego', bounds_type: 2, bounds: { x: 1920, y: 1080 } }), item({ source_uuid: 'w', name: 'Alertas', pos: { x: 100, y: 50 }, scale: { x: 0.5, y: 0.5 } }), item({ source_uuid: 'x', name: 'Plugin' })] } },
    { id: 'scene', name: 'B', uuid: 'b', settings: { items: [item({ source_uuid: 'a', name: 'A' }), item({ source_uuid: 'j', name: 'Juego', align: 10, pos: { x: 1920, y: 1080 }, scale: { x: 0.25, y: 0.25 } })] } },
  ],
}
const mio = { tipos: ['game_capture', 'wasapi_output_capture'], filtros: ['crop_filter'], lienzos: [{ id: 'h', w: 1280, h: 720 }, { id: 'v', w: 1080, h: 1920 }], transicion: {} }
test('trae las escenas de OBS a la escala del lienzo', () => {
  const { doc, faltan } = desdeObs(obs, mio, uid)
  assert.deepEqual(faltan.sort(), ['Plugin', 'Raro'])
  assert.deepEqual(doc.escenas.map((e) => e.nombre), ['B', 'A', 'A'])
  const [b, a, v] = doc.escenas
  assert.deepEqual(doc.lienzos.map((l) => l.escena), [a.id, v.id])
  assert.equal(v.elementos[0].fuente, a.id)
  assert.equal(b.elementos[0].fuente, a.id)
  const [juego, web] = a.elementos
  assert.deepEqual([juego.w, juego.h, juego.encaje], [1280, 720, 'dentro'])
  assert.deepEqual([web.x, web.y, web.w, web.h], [67, 33, 267, 200])
  const pc = doc.fuentes.find((f) => f.nombre === 'PC')
  assert.ok(pc.global && pc.audio.volumen === 0.5)
  // Anclado abajo a la derecha: al conocer su tamaño queda pegado a esa esquina.
  const s = b.elementos[1], r = colocarObs(s._obs, s, { w: 1920, h: 1080 })
  assert.deepEqual([r.x, r.y, r.w, r.h], [960, 540, 320, 180])
})
test('un archivo que no es de OBS se rechaza', () => { assert.throws(() => desdeObs({}, mio, uid)); assert.throws(() => desdeObs({ sources: [] }, mio, uid)) })
