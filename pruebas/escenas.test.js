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
