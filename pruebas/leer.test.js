import { test } from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync, writeFileSync, mkdtempSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { pathToFileURL } from 'node:url'
import { turnos } from '../src/nucleo/turnos.js'
const f = join(mkdtempSync(join(tmpdir(), 'nora-')), 'filtro.mjs')
writeFileSync(f, readFileSync('src/hoja/filtro.js', 'utf8').replace("import base from './insultos.json'", 'const base = ' + readFileSync('src/hoja/insultos.json', 'utf8')))
const { makeFilter, paraLeer } = await import(pathToFileURL(f))
const malo = makeFilter(), lee = (user, text, o) => paraLeer({ user, text }, { names: true, emojis: true, ...o }, malo)?.texto ?? null
test('lee a todos: nombres raros, emojis e insultos', () => {
  assert.equal(lee('𝑮𝒂𝒃𝒓𝒊𝒆𝒍', 'q onda Nora'), 'Gabriel dice: q onda Nora')
  assert.equal(lee('🌚', 'Buenaaa'), 'Alguien dice: Buenaaa')
  assert.equal(lee('نورا محمد', 'hola que tal'), 'Alguien dice: hola que tal')
  assert.equal(lee('نورا', 'مرحبا كيف حالك'), 'نورا dice: مرحبا كيف حالك')
  assert.equal(lee('さくら', 'hola'), 'Alguien dice: hola')
  assert.equal(lee('jose', '😂😂'), 'jose mandó un emoji')
  assert.equal(lee('jose', '(sticker)'), 'jose mandó un emoji')
  assert.equal(lee('jose', '...'), null)
  assert.equal(lee('jose', 'puta que juegas bien'), 'jose dice: que juegas bien')
  assert.equal(lee('ass_king', 'hola'), 'Alguien dice: hola')
  assert.equal(lee('jose', 'm i e r d a'), null, 'un insulto escrito letra por letra no se lee')
})
test('cada filtro se puede cambiar', () => {
  assert.equal(lee('jose', '😂😂', { emojis: false }), null)
  assert.equal(lee('jose', '!hola'), null)
  assert.equal(lee('jose', '!hola', { ordenes: true }), 'jose dice: !hola')
  assert.equal(lee('jose', 'puta que juegas bien', { insultos: 'saltar' }), null)
  assert.equal(lee('jose', 'puta que juegas bien', { insultos: 'leer' }), 'jose dice: puta que juegas bien')
  assert.equal(lee('Nightbot', 'hola', { ignore: ['nightbot'] }), null)
  assert.equal(lee('jose', 'hola', { names: false }), 'hola')
})
test('esperan más mensajes si la persona quiere', () => {
  const q = turnos()
  for (let i = 0; i < 8; i++) q.entrar(i, 'TikTok', 6)
  assert.equal(q.largo, 6)
  assert.equal(q.sacar(), 0)
})
test('agrega «dice» en el idioma del mensaje', () => {
  const o = { names: true, emojis: true, idioma: (t) => (t === 'hello' ? 'en' : 'es'), agregados: (id) => ({ en: { dice: 'says', alguien: 'Someone', mando: 'sent' }, es: { dice: 'dice', alguien: 'Alguien', mando: 'mandó un emoji' } })[id] }
  assert.deepEqual(paraLeer({ user: 'Ana', text: 'hello' }, o, malo), { texto: 'Ana says: hello', cuerpo: 'hello', id: 'en' })
  assert.equal(paraLeer({ user: 'Ana', text: '😂' }, o, malo).texto, 'Ana mandó un emoji')
})
