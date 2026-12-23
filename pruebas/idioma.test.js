import { test } from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync, readdirSync } from 'node:fs'
const dir = 'src/nucleo/textos/', idiomas = Object.fromEntries(readdirSync(dir).map((f) => [f.slice(0, 2), JSON.parse(readFileSync(dir + f, 'utf8'))]))
const archivos = (d) => readdirSync(d, { withFileTypes: true }).flatMap((f) => (f.isDirectory() ? archivos(d + '/' + f.name) : /\.(svelte|js)$/.test(f.name) ? [d + '/' + f.name] : []))
const huecos = (s) => (s.match(/\{\w+\}/g) ?? []).sort()
test('todo lo que se escribe con t() está en cada idioma', () => {
  const usados = new Set()
  for (const f of archivos('src')) for (const m of readFileSync(f, 'utf8').matchAll(/\bt\(\s*(['"])((?:\\.|(?!\1).)+)\1/g)) if (m[2] !== 'Ya vuelvo') usados.add(m[2])
  for (const [id, d] of Object.entries(idiomas)) assert.deepEqual([...usados].filter((s) => !d[s]), [], id)
})
test('todos los idiomas tienen los mismos textos', () => { for (const [id, d] of Object.entries(idiomas)) assert.deepEqual(Object.keys(d).sort(), Object.keys(idiomas.en).sort(), id) })
test('las traducciones conservan los huecos', () => { for (const [id, d] of Object.entries(idiomas)) for (const [a, b] of Object.entries(d)) assert.deepEqual(huecos(b), huecos(a), `${id}: ${a}`) })

test('la guía de cada idioma tiene las mismas partes y nombra los mismos botones', () => {
  const partes = (l) => {
    const s = readFileSync(`docs/guia/${l}.md`, 'utf8')
    return { forma: s.match(/^(#+|\d\.|-|\|)/gm), botones: s.match(/\{[^}]+\}/g).sort() }
  }
  const es = partes('es')
  for (const l of Object.keys(idiomas)) assert.deepEqual(partes(l), es, l)
})
