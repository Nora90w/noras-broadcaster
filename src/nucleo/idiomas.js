// Idiomas de las voces del bot. Sin dependencias, para poder probarlo.
import { lengua } from './lengua.js'
/** Los que habla la voz compacta que viene con la app (eSpeak NG). */
export const COMPACTAS = 'af am an ar as az ba be bg bn bs ca cmn cs cv cy da de el en-gb en-us eo es es-419 et eu fa fi fo fr-be fr-ch fr-fr ga gd gn gu hak haw he hi hr ht hu hy hyw ia id io is it ja ka kaa kk kl kn ko kok ku ky la lb lfn lt ltg lv mi mk ml mr ms mt my nb ne nl nog om or pa pap pl pt pt-br qu quc ro ru sd shn si sk sl smj sq sr sv sw ta te th ti tk tn tr tt ug uk ur uz vi yue'.split(' ')
/** Con qué voz compacta se lee cada idioma cuando nadie eligió una. */
export const compacta = (id) => ({ es: 'es-419', pt: 'pt-br', en: 'en-us', fr: 'fr-fr', zh: 'cmn', no: 'nb' })[id] ?? (COMPACTAS.includes(id) ? id : 'es-419')
const ALFABETOS = [['ar', /\p{Script=Arabic}/gu], ['he', /\p{Script=Hebrew}/gu], ['ru', /\p{Script=Cyrillic}/gu], ['el', /\p{Script=Greek}/gu], ['ja', /[\p{Script=Hiragana}\p{Script=Katakana}]/gu], ['zh', /\p{Script=Han}/gu], ['ko', /\p{Script=Hangul}/gu], ['th', /\p{Script=Thai}/gu], ['hi', /\p{Script=Devanagari}/gu], ['bn', /\p{Script=Bengali}/gu], ['pa', /\p{Script=Gurmukhi}/gu], ['gu', /\p{Script=Gujarati}/gu], ['or', /\p{Script=Oriya}/gu], ['ta', /\p{Script=Tamil}/gu], ['te', /\p{Script=Telugu}/gu], ['kn', /\p{Script=Kannada}/gu], ['ml', /\p{Script=Malayalam}/gu], ['si', /\p{Script=Sinhala}/gu], ['my', /\p{Script=Myanmar}/gu], ['ka', /\p{Script=Georgian}/gu], ['hy', /\p{Script=Armenian}/gu], ['am', /\p{Script=Ethiopic}/gu]]
/** Idioma de un texto escrito en otro alfabeto, o null si está en letras latinas. */
export function otroAlfabeto(texto) {
  const letras = texto.match(/\p{L}/gu)?.length ?? 0
  let mejor = null, n = 0
  for (const [id, r] of ALFABETOS) { const c = texto.match(r)?.length ?? 0; if (c > n) { mejor = id; n = c } }
  // Los nombres suelen ir en letras latinas: basta con un tercio.
  if (!n || n < letras / 3) return null
  if (mejor === 'zh' && /[\p{Script=Hiragana}\p{Script=Katakana}]/u.test(texto)) return 'ja'
  if (mejor === 'ar') return /[ٹڈڑے]/.test(texto) ? 'ur' : /[پچژگ]/.test(texto) ? 'fa' : 'ar'
  if (mejor === 'ru' && /[іїєґ]/i.test(texto)) return 'uk'
  return mejor
}
/** El idioma de un mensaje. `base` es el que gana con la duda. */
export const idiomaDe = (texto, base = 'es') => otroAlfabeto(texto) ?? (/[ơưạảấầẩậắằặẹẻẽếềểễệịọỏốồổỗộớờởợụủứừửữựỳỵỷỹ]/i.test(texto) ? 'vi' : lengua(texto, base))
/** Cómo se dice «Ana dice: …» en cada idioma. En los demás se dice solo el nombre. */
const DICE = { es: 'dice', en: 'says', pt: 'diz', fr: 'dit', de: 'sagt', it: 'dice', pl: 'mówi', tr: 'diyor', id: 'bilang', nl: 'zegt', ru: 'говорит', uk: 'каже' }
const ALGUIEN = { es: 'Alguien', en: 'Someone', pt: 'Alguém', fr: "Quelqu'un", de: 'Jemand', it: 'Qualcuno', pl: 'Ktoś', tr: 'Biri', id: 'Seseorang', nl: 'Iemand', ru: 'Кто-то', uk: 'Хтось' }
const EMOJI = { es: 'mandó un emoji', en: 'sent an emoji', pt: 'mandou um emoji', fr: 'a envoyé un emoji', de: 'hat ein Emoji geschickt', it: 'ha mandato un emoji', pl: 'wysyła emoji', tr: 'bir emoji gönderdi', id: 'mengirim emoji', nl: 'stuurde een emoji', ru: 'отправил эмодзи', uk: 'надіслав емодзі' }
/** Las palabras que el bot agrega a un mensaje, en el idioma del mensaje. */
export const agregados = (id) => ({ dice: DICE[id] ?? '', alguien: ALGUIEN[id] ?? ALGUIEN.en, mando: EMOJI[id] ?? EMOJI.en })
const de = (v) => v.toLowerCase().split(/[-_]/)[0]
/** El idioma de una voz con idioma fijo, o vacío si habla varios. */
export const idiomaVoz = (v, windows = []) => (!v || v.startsWith('nueva:') ? '' : v.startsWith('compacta:') ? de(v.slice(9)) : v.startsWith('natural:') ? de(v.slice(8)) : de(windows.find(([n]) => n === v)?.[1] ?? '')).replace(/^cmn$/, 'zh').replace(/^nb$/, 'no')
/**
 * Qué voces probar, de la mejor a la última. `windows` son [nombre, idioma]; `naturales`, las descargadas.
 * `nuevas` son las de Supertonic 3, que hablan muchos idiomas cada una: { puestas, voces, idiomas }.
 * `id` es el idioma del mensaje, si ya se sabe. Si la voz elegida no lo habla, se usa una que sí: leer inglés o francés con una
 * voz en español no se entiende.
 */
export function plan(texto, elegida, base, { windows = [], naturales = [], compacta: hay = true, nuevas = {} }, sabido) {
  const suya = (v) => idiomaVoz(v, windows)
  const existe = !elegida ? false : elegida.startsWith('compacta:') ? hay : elegida.startsWith('natural:') ? naturales.some((x) => x.id === elegida.slice(8)) : windows.some(([n]) => n === elegida)
  const id = sabido ?? idiomaDe(texto, existe ? suya(elegida) : base)
  const l = [], una = (nuevas.voces ?? []).find((x) => 'nueva:' + x.id === elegida) ?? nuevas.voces?.[0]
  const poner = () => nuevas.puestas && una && nuevas.idiomas.includes(id) && l.push(`nueva:${una.id}@${id}`)
  // Sin ninguna elegida, las nuevas van primero: son las que mejor suenan.
  if (!existe) poner()
  if (existe && suya(elegida) === id) l.push(elegida)
  const n = naturales.find((x) => de(x.idioma) === id), w = windows.find(([, i]) => de(i) === id)
  if (existe) poner()
  if (n) l.push('natural:' + n.id)
  if (w) l.push(w[0])
  if (hay) l.push('compacta:' + compacta(id))
  return [...new Set(l)]
}
