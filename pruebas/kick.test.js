import { test } from 'node:test'
import assert from 'node:assert/strict'
import { kick, leer, mensaje } from '../src/hoja/kick.js'
const ev = (n, d) => JSON.stringify({ event: 'App\\Events\\' + n, data: JSON.stringify(d), channel: 'chatrooms.7.v2' })
const msj = (id, content, type) => ({ id, content, sender: { username: 'Ana', identity: { color: '#fff', badges: type ? [{ type }] : [] } } })
test('lee mensajes, rangos y emotes de Kick', () => {
  assert.deepEqual(leer(ev('ChatMessageEvent', msj('a', 'hola [emote:37226:KEKW]', 'moderator'))).mensaje, { id: 'a', from: 'Kick', user: 'Ana', color: '#fff', role: 'mod', text: 'hola KEKW' })
  assert.equal(mensaje(msj('a', 'x', 'founder')).role, 'sub')
  assert.equal(mensaje({ content: 'x' }), null)
})
test('convierte suscripciones, regalos y visitas en eventos', () => {
  assert.equal(leer(ev('SubscriptionEvent', { username: 'Ana', months: 3 })).suceso.texto, 'lleva 3 meses de suscripción')
  assert.equal(leer(ev('GiftedSubscriptionsEvent', { gifter_username: 'Ana', gifted_usernames: ['a', 'b'] })).suceso.monto, 2)
  assert.equal(leer(ev('StreamHostEvent', { host_username: 'Ana', number_viewers: 9 })).suceso.clase, 'raid')
  assert.deepEqual(leer('basura'), {})
})
class Falso { static todos = []; readyState = 1; enviado = []; constructor(u) { this.url = u; Falso.todos.push(this) } send(x) { this.enviado.push(JSON.parse(x)) } close() { this.onclose?.() } }
const pausa = (ms) => new Promise((f) => setTimeout(f, ms))
test('se conecta, muestra lo anterior como viejo y se reconecta', async () => {
  Falso.todos = []
  const r = [], e = []
  const fin = kick(async () => ({ sala: 7, url: 'wss://x', mensajes: [msj('v', 'antes')] }), { recibir: (m) => r.push(m), estado: (x) => e.push(x), suceso() {}, alFallar() {} }, Falso)
  await pausa(5)
  const s = Falso.todos[0]
  s.onmessage({ data: '{"event":"pusher:connection_established","data":"{}"}' })
  assert.equal(s.enviado[0].data.channel, 'chatrooms.7.v2')
  s.onmessage({ data: '{"event":"pusher_internal:subscription_succeeded","data":"{}"}' })
  s.onmessage({ data: ev('ChatMessageEvent', msj('n', 'ahora')) })
  assert.deepEqual(r.map((m) => [m.text, !!m.old]), [['antes', true], ['ahora', false]])
  s.close()
  await pausa(1100)
  assert.equal(Falso.todos.length, 2)
  assert.equal(r.length, 2)
  fin()
  assert.deepEqual(e.slice(0, 3), ['Conectando', 'Conectado', 'Reconectando'])
})
test('un canal que no existe lo dice y no insiste', async () => {
  let n = 0, e = ''
  kick(async () => { n++; throw 'Ese canal de Kick no existe.' }, { recibir() {}, estado: (x) => (e = x), suceso() {}, alFallar() {} }, Falso)
  await pausa(1200)
  assert.equal(n, 1); assert.equal(e, 'Ese canal de Kick no existe.')
})
