import { test } from 'node:test'
import assert from 'node:assert/strict'
import { seVe, sinEscena, sinAlertas } from '../src/nucleo/documento.js'
const doc = (enVertical = []) => ({
  lienzos: [{ id: 'h', escena: 'nh' }, { id: 'v', escena: 'nv' }],
  escenas: [{ id: 'ph', lienzo: 'h', grupo: 'p', elementos: [{ fuente: 'nh' }, { fuente: 'pantalla', on: false }] }, { id: 'xv', lienzo: 'v', elementos: [] }, { id: 'pv', lienzo: 'v', grupo: 'p', elementos: [{ fuente: 'cam' }] }, { id: 'nh', lienzo: 'h', grupo: 'n', elementos: [] }, { id: 'nv', lienzo: 'v', grupo: 'n', elementos: enVertical }],
})
test('quitar una escena se lleva su pareja vacía y el vertical vuelve a la que corresponde', () => {
  const d = doc(); assert.ok(sinEscena(d, 'nh'))
  assert.deepEqual(d.escenas.map((x) => x.id), ['ph', 'xv', 'pv']); assert.deepEqual(d.lienzos.map((x) => x.escena), ['ph', 'pv']); assert.equal(d.escenas[0].elementos.length, 1)
})
test('si la pareja tiene algo, no se borra', () => {
  const d = doc([{ fuente: 'cam' }]); sinEscena(d, 'nh'); assert.ok(d.escenas.some((x) => x.id === 'nv')); assert.deepEqual(d.lienzos.map((x) => x.escena), ['ph', 'nv'])
})
test('la última escena de un lienzo no se quita', () => {
  const d = { lienzos: [{ id: 'h', escena: 'a' }], escenas: [{ id: 'a', lienzo: 'h', elementos: [] }] }; assert.equal(sinEscena(d, 'a'), false); assert.equal(d.escenas.length, 1)
})
test('una fuente oculta no se ve, y una dentro de otra escena sí', () => {
  const d = doc(); d.lienzos[0].escena = 'ph'; assert.ok(!seVe(d, 'pantalla')); d.escenas.at(-2).elementos.push({ fuente: 'pantalla' }, { fuente: 'ph' }); assert.ok(seVe(d, 'pantalla'))
})
test('quita las alertas propias de antes y no toca lo demás', () => {
  const web = (id, clase) => ({ id, tipo: 'web', ajustes: { clase } })
  const d = { fuentes: [web('a', 'alertas'), web('m', 'meta'), web('u', 'evento'), web('e', 'enlace'), web('c', 'chat'), { id: 'cam', tipo: 'dshow_input', ajustes: {} }], escenas: [{ id: 'p', elementos: ['a', 'e', 'm', 'cam', 'u', 'c'].map((fuente) => ({ fuente })) }], macros: [{ id: 1, pasos: [{ hace: 'foto' }, { hace: 'alerta', dato: 'x' }] }], chat: { comandos: [{ palabra: '!a', hace: 'alerta' }, { palabra: '!b', hace: 'decir' }] } }
  assert.equal(sinAlertas(d), true)
  assert.deepEqual(d.fuentes.map((f) => f.id), ['e', 'c', 'cam']); assert.deepEqual(d.escenas[0].elementos.map((i) => i.fuente), ['e', 'cam', 'c'])
  assert.deepEqual(d.macros[0].pasos, [{ hace: 'foto' }]); assert.deepEqual(d.chat.comandos.map((k) => k.palabra), ['!b'])
  assert.equal(sinAlertas(d), false); assert.equal(sinAlertas({}), false)
})
test('cualquier resolución y fps: lo que hay en las escenas se acomoda', async () => {
  const { medirLienzo, fraccion, comoReloj } = await import('../src/nucleo/documento.js')
  const l = { id: 'h', w: 1920, h: 1080 }, i = { x: 960, y: 540, w: 960, h: 540 }, x = { escenas: [{ lienzo: 'h', elementos: [i] }] }
  medirLienzo(x, l, 0, 1000, 562)
  assert.deepEqual([l.w, l.h, i.x, i.y, i.w, i.h], [1000, 562, 500, 281, 500, 281])
  assert.deepEqual([fraccion(59.94), fraccion(60), fraccion(75), fraccion(5000)], [[60000, 1001], [60, 1], [75, 1], [1000, 1]])
  assert.deepEqual([comoReloj(300000), comoReloj(3900000), comoReloj(1)], ['05:00', '01:05:00', '00:01'])
})
test('un estilo de texto cambia el aspecto y respeta lo escrito', async () => {
  const { estilos, conEstilo, conMovimiento, textoNuevo } = await import('../src/nucleo/documento.js')
  const de = (id) => estilos('windows').find((e) => e.id === id)
  const a = textoNuevo('windows', 'Hola', de('neon')), b = conEstilo('windows', a, de('degradado'))
  assert.ok(a.glow > 0 && !b.glow && b.gradient)
  assert.equal(b.text, 'Hola'); assert.deepEqual(b.font, a.font)
  assert.ok(!estilos('linux').some((e) => e.id === 'vertical'))
  const f = { id: 'a', filtros: [] }
  conMovimiento(f, de('movimiento'), 1920, 'x'); assert.equal(f.filtros[0].ajustes.speed_x, 120)
  conMovimiento(f, de('normal'), 1920, 'x'); assert.equal(f.filtros.length, 0)
})
test('el fondo verde de fábrica se quita una sola vez, y el elegido a mano no cambia', async () => {
  const { sinVerde } = await import('../src/nucleo/documento.js')
  const w = (clase, fondo, opacidad) => ({ ajustes: { clase, fondo, opacidad } })
  const d = { fuentes: [w('reloj', '#0e2316', 0.9), w('encuesta', '#0e2316', 0.9), w('reloj', '#ff0000', 0.9), w('reloj', '#0e2316', 0.5), {}] }
  assert.ok(sinVerde(d))
  assert.deepEqual(d.fuentes.slice(0, 4).map((f) => [f.ajustes.fondo, f.ajustes.opacidad]), [['#111111', 0], ['#111111', 0.9], ['#ff0000', 0.9], ['#0e2316', 0.5]])
  d.fuentes[0] = w('reloj', '#0e2316', 0.9)
  assert.ok(!sinVerde(d)); assert.equal(d.fuentes[0].ajustes.fondo, '#0e2316')
})
