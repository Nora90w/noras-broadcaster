import { test } from 'node:test'
import assert from 'node:assert/strict'
import { nuevaEncuesta, votar, participar, ganador, comando } from '../src/hoja/reglas.js'
import { event, parse } from '../src/hoja/twitch.js'
const m = (user, text, role = '') => ({ from: 'Twitch', user, text, role })
test('un voto por persona, y se puede cambiar', () => {
  const e = nuevaEncuesta('¿?', ['Sí', 'No'], 0)
  assert.ok(votar(e, m('ana', '1'))); assert.ok(votar(e, m('Ana', '2'))); assert.ok(votar(e, m('leo', 'sí'))); assert.ok(!votar(e, m('leo', 'hola'))); assert.ok(!votar(e, m('x', '9')))
  assert.deepEqual(e.opciones.map((o) => o.votos), [1, 1])
  e.abierta = false; assert.ok(!votar(e, m('z', '1')))
})
test('el sorteo cuenta a cada quien una vez y reparte parejo', () => {
  const s = { palabra: '!yo', abierto: true, gente: [] }
  participar(s, m('a', '!YO')); participar(s, m('A', '!yo')); participar(s, m('b', '!yo ')); participar(s, m('c', 'yo'))
  assert.equal(s.gente.length, 2)
  const n = { a: 0, b: 0 }; for (let i = 0; i < 4000; i++) n[ganador(s.gente).user]++
  assert.ok(Math.abs(n.a - 2000) < 250); assert.equal(ganador([]), null)
})
test('los comandos respetan permiso y espera', () => {
  const l = [{ id: 'q', palabra: '!hola', quien: 'mods', espera: 5 }], u = {}
  assert.equal(comando(l, m('a', '!hola'), u, 1e6), null)
  assert.equal(comando(l, m('a', '!HOLA que tal', 'mod'), u, 1e6).texto, 'que tal')
  assert.equal(comando(l, m('a', '!hola', 'mod'), u, 1e6 + 4000), null)
  assert.ok(comando(l, m('a', '!hola', 'mod'), u, 1e6 + 6000))
})
test('Twitch: mensajes, bits y regalos sin contar doble', () => {
  assert.equal(parse('@display-name=Ana;badges=moderator/1 :ana!a@a PRIVMSG #x :hola: tal').text, 'hola: tal')
  assert.equal(event('@display-name=Ana;bits=100 :ana!a@a PRIVMSG #x :cheer100').monto, 100)
  assert.equal(event('@display-name=Ana;msg-id=submysterygift;msg-param-mass-gift-count=5 :t USERNOTICE #x').monto, 5)
  assert.equal(event('@msg-id=subgift;msg-param-community-gift-id=1 :t USERNOTICE #x'), null)
})
