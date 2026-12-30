import { test } from 'node:test'
import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { existsSync, readFileSync } from 'node:fs'
import { resolve } from 'node:path'
import { COMPACTAS, agregados, compacta, idiomaDe, otroAlfabeto, plan } from '../src/nucleo/idiomas.js'
test('reconoce el alfabeto del mensaje', () => {
  const casos = { 'Hola, ¿cómo estás?': null, 'Ahmed dice: مرحبا كيف حالك': 'ar', 'سلام، چطوری؟': 'fa', 'ہیلو، آپ کیسے ہیں؟ بڑے': 'ur', 'Иван dice: привет, как дела': 'ru', 'Привіт, як її справи': 'uk', '你好，今天怎么样': 'zh', '今日はとても楽しい': 'ja', '안녕하세요': 'ko', 'नमस्ते': 'hi', 'שלום': 'he', '12345 !!': null, 'gran directo de hoy, saludos я': null }
  for (const [t, id] of Object.entries(casos)) assert.equal(otroAlfabeto(t), id, t)
})
test('elige la voz que habla el idioma', () => {
  const ingles = [['David', 'en-US'], ['Zira', 'en-US']], sabina = [...ingles, ['Sabina', 'es-MX']], ald = [{ id: 'es_MX-ald-x_low', idioma: 'es-MX' }]
  assert.deepEqual(plan('hola', '', 'es', { windows: ingles }), ['compacta:es-419'], 'sin voz en español no lee con acento inglés')
  assert.deepEqual(plan('hola', '', 'es', { windows: sabina }), ['Sabina', 'compacta:es-419'])
  assert.deepEqual(plan('hola', '', 'es', { windows: sabina, naturales: ald }), ['natural:es_MX-ald-x_low', 'Sabina', 'compacta:es-419'])
  assert.deepEqual(plan('what game is this', 'David', 'es', { windows: ingles }), ['David', 'compacta:en-us'], 'la elegida manda en su idioma')
  assert.deepEqual(plan('hola', 'David', 'es', { windows: ingles }), ['compacta:es-419'], 'una voz en inglés no lee español')
  assert.deepEqual(plan('مرحبا', 'natural:es_MX-ald-x_low', 'es', { naturales: ald }), ['compacta:ar'])
  assert.deepEqual(plan('你好', 'compacta:cmn', 'es', {}), ['compacta:cmn'])
  assert.deepEqual(plan('hola', 'natural:borrada', 'es', {}), ['compacta:es-419'], 'una voz borrada no deja mudo al bot')
  const nuevas = { puestas: true, voces: [{ id: 'M2' }, { id: 'F1' }], idiomas: ['es', 'en', 'ar'] }
  assert.deepEqual(plan('hola', '', 'es', { nuevas }), ['nueva:M2@es', 'compacta:es-419'], 'las nuevas van primero')
  assert.deepEqual(plan('hola', 'nueva:F1', 'es', { nuevas }), ['nueva:F1@es', 'compacta:es-419'])
  assert.deepEqual(plan('مرحبا', 'nueva:F1', 'es', { nuevas }), ['nueva:F1@ar', 'compacta:ar'], 'la misma voz cambia de idioma')
  assert.deepEqual(plan('你好', 'nueva:F1', 'es', { nuevas }), ['compacta:cmn'])
  assert.deepEqual(plan('hola', 'nueva:F1', 'es', { nuevas: { ...nuevas, puestas: false } }), ['compacta:es-419'])
  assert.deepEqual(plan('nice shot, well played', 'David', 'es', { windows: ingles, nuevas })[0], 'David')
  assert.deepEqual(plan('what game is this', 'nueva:F1', 'es', { nuevas })[0], 'nueva:F1@en', 'la misma voz, con el idioma del mensaje')
  assert.deepEqual(plan('what game is this', 'Sabina', 'es', { windows: sabina, nuevas })[0], 'nueva:M2@en')
  assert.deepEqual(plan('what game is this', 'Sabina', 'es', { windows: sabina })[0], 'David', 'sin las nuevas, una de Windows que hable ese idioma')
  assert.deepEqual(plan('hola', '', 'es', { compacta: false }), [])
})
test('reconoce el idioma de mensajes cortos', () => {
  const casos = {
    es: ['hola', 'hola nora', 'gg', 'jajajaja', 'xd', 'que buen tiro', 'wena compa', 'q pro', 'saludos desde Chile', 'mata a ese', 'juega fortnite', 'Lo compre en una oferta', 'No funciona', '1234', ''],
    en: ['hello everyone', 'what game is this', 'you are so good at this'], pt: ['que jogo é esse', 'você joga muito bem', 'obrigado'],
    fr: ['bonjour', 'tu joues trop bien', "tu viens d'où"], de: ['guten Abend zusammen', 'woher kommst du'], it: ['ciao a tutti', 'giochi molto bene'],
    pl: ['skąd jesteś', 'co to za gra'], tr: ['çok iyi oynuyorsun', 'bu hangi oyun'], id: ['kamu dari mana', 'ini game apa'], nl: ['hoe oud ben je'], vi: ['bạn chơi hay quá'], ru: ['привет всем'],
  }
  for (const [id, l] of Object.entries(casos)) for (const t of l) assert.equal(idiomaDe(t, 'es'), id, t)
  assert.equal(idiomaDe('gg', 'en'), 'en', 'con la duda gana el idioma de la voz')
  assert.equal(agregados('fr').dice, 'dit')
  assert.equal(agregados('ko').dice, '', 'si no sabe decirlo, solo dice el nombre')
})
test('un mensaje en español no se lee en otro idioma, y los de otros idiomas se reconocen', () => {
  const { es, ...otros } = JSON.parse(readFileSync('pruebas/mensajes.json', 'utf8'))
  assert.deepEqual(es.filter((t) => idiomaDe(t, 'es') !== 'es'), [])
  for (const [id, l] of Object.entries(otros)) {
    const mal = l.filter((t) => idiomaDe(t, 'es') !== id)
    assert.ok(mal.length <= l.length * 0.15, `${id}: ${mal}`)
    assert.deepEqual(l.filter((t) => idiomaDe(t, id) !== id), [], `${id} con la voz en ese idioma`)
  }
})
const carpetaVoz = process.platform === 'win32' ? 'src-tauri/bin/voz-windows' : 'src-tauri/bin/voz-linux'
const ejecutableVoz = process.platform === 'win32' ? 'espeak-ng.exe' : 'espeak-ng'
test('cada voz compacta existe en los datos incluidos', { skip: !existsSync(carpetaVoz) }, () => {
  const { stdout, status, error } = spawnSync(resolve(carpetaVoz, ejecutableVoz), ['--path=.', '--voices'], { cwd: carpetaVoz, encoding: 'utf8' })
  assert.equal(status, 0, error?.message)
  const hay = new Set(stdout.split('\n').map((l) => l.trim().split(/\s+/)[1])); assert.deepEqual(COMPACTAS.filter((c) => !hay.has(c)), [])
  for (const v of JSON.parse(readFileSync('src-tauri/src/voces.json', 'utf8'))) assert.ok(hay.has(compacta(v.idioma.split('-')[0])), v.idioma)
})
test('la voz nueva se abre antes del primer mensaje, y solo ella', async () => {
  const pedidas = [], nuevas = { puestas: true, voces: [{ id: 'M2' }], idiomas: ['es'] }
  globalThis.document = { documentElement: { lang: 'es' } }
  globalThis.window = { __TAURI__: { nativo: true, event: { listen() {} }, core: { invoke: async (q) => (pedidas.push(q), q === 'voces' ? { compacta: true, naturales: [], nuevas } : q === 'voces_sistema' ? [{ name: 'Sabina', lang: 'es-MX' }] : null) } } }
  const { calentar } = await import('../src/nucleo/voz.js')
  await calentar({ voz: 'Sabina' })
  await calentar({ voz: 'compacta:es-419' })
  assert.ok(!pedidas.includes('calentar'))
  await calentar({ voz: 'nueva:M2' })
  await calentar({ voz: '' })
  assert.equal(pedidas.filter((q) => q === 'calentar').length, 2)
})
