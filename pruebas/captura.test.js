import { test } from 'node:test'
import assert from 'node:assert/strict'
import { alAire, capturaDoble } from '../src/nucleo/documento.js'
const doc = (...elementos) => ({
  lienzos: [{ id: 'h', escena: 'e' }, { id: 'v', escena: 'w', on: false }],
  fuentes: [{ id: 'j', tipo: 'game_capture' }, { id: 'p', tipo: 'monitor_capture' }, { id: 'c', tipo: 'dshow_input' }],
  escenas: [{ id: 'e', elementos }, { id: 'w', elementos: [{ fuente: 'p' }] }, { id: 'sub', elementos: [{ fuente: 'p' }, { fuente: 'e' }] }],
})
const n = (d) => capturaDoble(d, alAire(d)).length
test('avisa de pantalla y juego a la vez, y solo si los dos se ven', () => {
  assert.equal(n(doc({ fuente: 'j' }, { fuente: 'p' })), 1)
  assert.equal(n(doc({ fuente: 'j' }, { fuente: 'p', on: false })), 0)
  assert.equal(n(doc({ fuente: 'j' }, { fuente: 'c' })), 0)
  assert.equal(n(doc({ fuente: 'p' })), 0)
})
test('mira dentro de otras escenas y en los lienzos encendidos', () => {
  assert.equal(n(doc({ fuente: 'j' }, { fuente: 'sub' })), 1)
  const d = doc({ fuente: 'j' })
  assert.equal(n(d), 0)
  d.lienzos[1].on = true
  assert.equal(n(d), 1)
})
