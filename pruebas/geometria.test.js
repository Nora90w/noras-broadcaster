import test from 'node:test'
import assert from 'node:assert/strict'
import * as g from '../src/nucleo/geometria.js'
import { nuevo, migrar, completar, elemento } from '../src/nucleo/documento.js'
const E = (m = {}) => ({ x: 100, y: 100, w: 400, h: 200, giro: 0, izq: 0, der: 0, arr: 0, aba: 0, encaje: 'dentro', ...m })
const near = (a, b, m) => assert.ok(Math.abs(a - b) < 0.01, `${m ?? ''} ${a} ≠ ${b}`)
test('la esquina contraria no se mueve al estirar girado', () => {
  for (const giro of [0, 30, 90, 200]) for (const i of [0, 1, 2, 3, 4, 5, 6, 7]) {
    const e = E({ giro }), [a, b] = g.TIRADORES[i]
    const p = g.global(e, e.x + (1 - a) * e.w, e.y + (1 - b) * e.h)
    const m = g.global(e, e.x + a * e.w + 37, e.y + b * e.h + 21)
    const n = { ...e, ...g.estirar(e, i, ...m) }, q = g.global(n, n.x + (1 - a) * n.w, n.y + (1 - b) * n.h)
    near(p[0], q[0], `x ${giro}/${i}`); near(p[1], q[1], `y ${giro}/${i}`)
  }
})
test('estirar desde una esquina conserva la proporción', () => { const n = g.estirar(E(), 4, 900, 500); near(n.w / n.h, 2); assert.ok(n.w === 800) })
test('tirar de un lado estira la imagen hasta el borde', () => {
  const s = { w: 1280, h: 960 }, e = E({ x: 0, y: 0, w: 1440, h: 1080 }), de = g.paraEstirar(e, s, 3)
  const r = g.imagen({ ...de, ...g.estirar(de, 3, 1920, 500, false) }, s)
  assert.deepEqual([r.x, r.y, r.w, r.h], [0, 0, 1920, 1080])
  assert.equal(g.paraEstirar(e, s, 4), e)
  assert.equal(g.paraEstirar({ ...e, encaje: 'llenar' }, s, 3).encaje, 'llenar')
  const l = g.estirar(g.paraEstirar(e, s, 4, true), 4, 1920, 700, true)
  assert.deepEqual([l.w, l.h], [1920, 700])
  const n = g.paraEstirar({ ...e, h: 810, encaje: 'llenar' }, s, 4, true)
  assert.deepEqual([n.w, n.h, n.arr, n.aba, n.encaje], [1440, 810, 120, 120, 'estirar'])
})
test('elegir una parte recorta justo esa zona', () => {
  const s = { w: 1920, h: 1080 }, e = E({ x: 0, y: 0, w: 960, h: 540 })
  assert.deepEqual(g.parte(e, s, 100, 50, 300, 150), { x: 100, y: 50, w: 200, h: 100, izq: 200, arr: 100, der: 1320, aba: 780 })
  assert.equal(g.parte(e, s, 100, 50, 102, 51), null)
  const p = { ...e, ...g.parte(e, s, 100, 50, 300, 150) }, r = g.imagen(p, s)
  near(r.kx, 0.5); near(r.w, 200) // sigue a la misma escala
  const q = g.parte(p, s, 150, 60, 200, 100) // una parte de una parte
  assert.equal(q.izq, 300)
})
test('recortar mantiene la escala y el lado contrario', () => {
  const s = { w: 800, h: 400 }, e = E(), r = g.recortar(e, s, 7, 150, 200)
  assert.equal(r.izq, 100); near(r.x, 150); near(r.w, 350); near(r.h, 200)
})
test('imán a los bordes y al centro', () => {
  const r = g.mover([E()], [], 1920, 1080, -95, 0, 10)
  assert.equal(r.dx, -100); assert.equal(r.guias.length, 1)
  assert.equal(g.mover([E()], [], 1920, 1080, 655, 0, 10).dx, 660)
  assert.equal(g.mover([E()], [], 1920, 1080, -95, 0, 0).dx, -95)
})
test('tiradores', () => { assert.equal(g.tirador(E(), 100, 100, 1), 0); assert.equal(g.tirador(E(), 300, 74, 1), 'giro'); assert.equal(g.tirador(E(), 300, 200, 1), null) })
test('documento nuevo y migrado son válidos', () => {
  const info = { sistema: 'windows', carpeta: 'C:/V' }
  const old = { capture: { kind: 'monitor', source_width: 1280, source_height: 960 }, crops: [{ name: 'Vida', enabled: true, from: [0.1, 0.8, 0.2, 0.1], wide: [0.1, 0.1, 0.3], tall: [0, 0, 1], in_wide: true, in_tall: false }],
    camera: { source: 'Web Camera', enabled: true, corner: 'abajo-derecha', size: 25 }, overlay: { pause_text: 'Vuelvo', links: [] }, audio: { system_device: 'Sonar', extra: [{ device: 'Sonar - Chat', input: false, volume: 0.5 }] },
    destinations: [{ id: 'k1', name: 'Kick', url: 'rtmps://x', enabled: true, vertical: false }, { id: 't1', name: 'TikTok', url: 'rtmp://y', enabled: true, vertical: true }], video: { bitrate: 6000, codec: 'hevc', fps: 60 }, hotkeys: { mute: 'F8' }, record: { formats: ['mkv'], dir: 'D:/v' } }
  for (const d of [completar(nuevo(info), info), completar(migrar(old, info), info)]) {
    const ids = [...d.fuentes, ...d.escenas].map((x) => x.id)
    assert.equal(new Set(ids).size, ids.length)
    for (const e of d.escenas) for (const i of e.elementos) assert.ok(ids.includes(i.fuente))
    for (const l of d.lienzos) assert.ok(d.escenas.some((e) => e.id === l.escena && e.lienzo === l.id))
  }
  const d = completar(migrar(old, info), info)
  assert.deepEqual(d.destinos.map((x) => [x.id, x.sitio, x.lienzo]), [['k1', 'Kick', 'h'], ['t1', 'TikTok', 'v']])
  assert.equal(d.escenas[0].elementos[1].izq, 128)
  assert.equal(d.lienzos[1].on, true)
  assert.equal(elemento('a', 1.4, 2, 3, 4).x, 1)
})
