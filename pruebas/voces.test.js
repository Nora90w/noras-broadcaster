import { test } from 'node:test'
import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { existsSync, readFileSync } from 'node:fs'
import { COMPACTAS, compacta, otroAlfabeto, plan } from '../src/nucleo/idiomas.js'
test('reconoce el alfabeto del mensaje', () => {
  const casos = { 'Hola, ¿cómo estás?': null, 'Ahmed dice: مرحبا كيف حالك': 'ar', 'سلام، چطوری؟': 'fa', 'ہیلو، آپ کیسے ہیں؟ بڑے': 'ur', 'Иван dice: привет, как дела': 'ru', 'Привіт, як її справи': 'uk', '你好，今天怎么样': 'zh', '今日はとても楽しい': 'ja', '안녕하세요': 'ko', 'नमस्ते': 'hi', 'שלום': 'he', '12345 !!': null, 'gran directo de hoy, saludos я': null }
  for (const [t, id] of Object.entries(casos)) assert.equal(otroAlfabeto(t), id, t)
})
test('elige la voz que habla el idioma', () => {
  const ingles = [['David', 'en-US'], ['Zira', 'en-US']], sabina = [...ingles, ['Sabina', 'es-MX']], ald = [{ id: 'es_MX-ald-x_low', idioma: 'es-MX' }]
  assert.deepEqual(plan('hola', '', 'es', { windows: ingles }), ['compacta:es-419'], 'sin voz en español no lee con acento inglés')
  assert.deepEqual(plan('hola', '', 'es', { windows: sabina }), ['Sabina', 'compacta:es-419'])
  assert.deepEqual(plan('hola', '', 'es', { windows: sabina, naturales: ald }), ['natural:es_MX-ald-x_low', 'Sabina', 'compacta:es-419'])
  assert.deepEqual(plan('hola', 'David', 'es', { windows: ingles }), ['David', 'Zira', 'compacta:en-us'].filter((x) => x !== 'Zira'), 'la elegida manda')
  assert.deepEqual(plan('مرحبا', 'natural:es_MX-ald-x_low', 'es', { naturales: ald }), ['compacta:ar'])
  assert.deepEqual(plan('你好', 'compacta:cmn', 'es', {}), ['compacta:cmn'])
  assert.deepEqual(plan('hola', 'natural:borrada', 'es', {}), ['compacta:es-419'], 'una voz borrada no deja mudo al bot')
  const nuevas = { puestas: true, voces: [{ id: 'M2' }, { id: 'F1' }], idiomas: ['es', 'en', 'ar'] }
  assert.deepEqual(plan('hola', '', 'es', { nuevas }), ['nueva:M2@es', 'compacta:es-419'], 'las nuevas van primero')
  assert.deepEqual(plan('hola', 'nueva:F1', 'es', { nuevas }), ['nueva:F1@es', 'compacta:es-419'])
  assert.deepEqual(plan('مرحبا', 'nueva:F1', 'es', { nuevas }), ['nueva:F1@ar', 'compacta:ar'], 'la misma voz cambia de idioma')
  assert.deepEqual(plan('你好', 'nueva:F1', 'es', { nuevas }), ['compacta:cmn'])
  assert.deepEqual(plan('hola', 'nueva:F1', 'es', { nuevas: { ...nuevas, puestas: false } }), ['compacta:es-419'])
  assert.deepEqual(plan('hola', 'David', 'es', { windows: ingles, nuevas })[0], 'David')
  assert.deepEqual(plan('hola', '', 'es', { compacta: false }), [])
})
test('cada voz compacta existe en los datos incluidos', { skip: !existsSync('src-tauri/bin/voz-linux') }, () => {
  const { stdout } = spawnSync('./espeak-ng', ['--path=.', '--voices'], { cwd: 'src-tauri/bin/voz-linux', encoding: 'utf8' })
  const hay = new Set(stdout.split('\n').map((l) => l.trim().split(/\s+/)[1])); assert.deepEqual(COMPACTAS.filter((c) => !hay.has(c)), [])
  for (const v of JSON.parse(readFileSync('src-tauri/src/voces.json', 'utf8'))) assert.ok(hay.has(compacta(v.idioma.split('-')[0])), v.idioma)
})
