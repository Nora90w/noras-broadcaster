// Decide qué mensajes se muestran y cuáles lee el bot. Sin red y sin dependencias.
// Lista base: LDNOOBW (CC BY 4.0), 28 idiomas, ampliada para español de Latinoamérica y árabe.
import base from './insultos.json'

export function normal(s) {
  return s
    .toLowerCase()
    .normalize('NFKD')
    .replace(/[\p{M}\u0640\u200b-\u200f\u2060\ufeff]/gu, '')
    .replace(/[أإآٱ]/g, 'ا')
    .replace(/ى/g, 'ي')
    .replace(/ة/g, 'ه')
}
const LEET = { 0: 'o', 1: 'i', 3: 'e', 4: 'a', 5: 's', 7: 't', 8: 'b', '@': 'a', $: 's', '!': 'i', '€': 'e' }
const leet = (s) => s.replace(/(?<=[a-z@$!€\d])[013457]|[013457](?=[a-z])|[@$!€](?=[a-z])/g, (c) => LEET[c] ?? c)
const squeeze = (s) => s.replace(/(\p{L})\1+/gu, '$1')
const words = (s) => s.split(/[^\p{L}\p{N}']+/u).filter(Boolean)
// Chino, japonés, coreano y tailandés no separan palabras con espacios.
const NO_SPACES = /[\p{Script=Han}\p{Script=Hiragana}\p{Script=Katakana}\p{Script=Hangul}\p{Script=Thai}]/u

export function makeFilter(extra = [], allowed = []) {
  const ok = new Set(allowed.map((w) => normal(w.trim())))
  const clean = (l) => l.map((w) => normal(w.trim())).filter((w) => w && !ok.has(w))
  const own = clean(extra)
  const single = new Set(), phrases = [], inside = []
  for (const w of [...clean(base.latin), ...clean(base.other), ...own]) {
    if (NO_SPACES.test(w) || !words(w).length) { if (w.length > 1 || own.includes(w)) inside.push(w) }
    else if (/[^\p{L}\p{N}']/u.test(w)) phrases.push(' ' + words(w).join(' ') + ' ')
    else single.add(w)
  }
  const squeezed = new Set([...single].filter((w) => w.length > 3).map(squeeze))
  return (text) => {
    const n = normal(text)
    if (inside.some((w) => n.includes(w))) return true
    for (const v of [n, leet(n)]) {
      const ws = words(v).filter((w) => !ok.has(w))
      // «m i e r d a» o «p.u.t.a»: junta las letras sueltas.
      const spelled = (v.match(/(?<![\p{L}\p{N}])\p{L}(?:[^\p{L}\p{N}]+\p{L}(?![\p{L}\p{N}])){2,}/gu) ?? []).map((x) => x.replace(/[^\p{L}]/gu, ''))
      for (const w of [...ws, ...spelled]) {
        if (single.has(w) || (w !== squeeze(w) && w.length > 4 && /(\p{L})\1{2,}/u.test(w) && squeezed.has(squeeze(w)))) return true
      }
      const flat = ' ' + ws.join(' ') + ' '
      if (phrases.some((p) => flat.includes(p))) return true
    }
    return false
  }
}

/** Devuelve una función que quita solo las palabras malas y deja el resto. */
export function sinInsultos(texto, bad) {
  if (!bad(texto)) return texto
  const l = texto.split(/(\s+)/).filter((w) => !bad(w)).join('').replace(/\s+/g, ' ').trim()
  // Un insulto de varias palabras o escrito letra por letra no se puede quitar por partes.
  return bad(l) ? '' : l
}
const ADORNOS = /\p{Extended_Pictographic}|[\ufe0f\u200d\u20e3\u{1f1e6}-\u{1f1ff}\u{1f3fb}-\u{1f3ff}]/gu
const OTRO = /[^\p{Script=Latin}\p{Script=Common}\p{Script=Inherited}]/u
/** El nombre como se puede leer: letras de fantasía a letras normales y sin emojis. Vacío si no queda nada que decir. */
export function nombreLeible(user, cuerpo, bad) {
  const n = user.normalize('NFKC').replace(ADORNOS, '').replace(/[_|~*]+/g, ' ').replace(/[^\p{L}\p{N}\p{M}\s.'-]/gu, '').replace(/\s+/g, ' ').trim()
  if (!/[\p{L}\p{N}]/u.test(n) || bad(user) || bad(n)) return ''
  // Un nombre en otro alfabeto no lo puede decir la voz que lee un mensaje en letras latinas.
  return OTRO.test(n.replace(/[^\p{L}]/gu, '')) && !OTRO.test(cuerpo.replace(/[^\p{L}]/gu, '')) ? '' : n
}
/** Un mensaje que era solo una imagen o un sticker llega así desde el lector. */
export const STICKER = '(sticker)'
/**
 * Lo que leerá el bot, { texto, cuerpo, id }, o null si no debe leerlo. El idioma (`id`) se decide por el cuerpo, no por el nombre.
 * `o.idioma(texto)` dice cuál es y `o.agregados(id)` da las palabras que se agregan en ese idioma.
 * `insultos`: «quitar» lee el resto, «saltar» no lee el mensaje, «leer» lo lee entero.
 */
export function paraLeer(m, o, bad) {
  const modo = o.insultos ?? 'quitar', limpio = modo === 'leer' ? () => false : bad
  let t = m.text.normalize('NFKC').trim()
  if (!t || (t.startsWith('!') && !o.ordenes)) return null
  if ((o.ignore ?? []).some((u) => u.trim().toLowerCase() === m.user.toLowerCase())) return null
  if (modo === 'saltar' && (bad(t) || bad(m.user))) return null
  if (modo === 'quitar') t = sinInsultos(t, bad)
  const sticker = t === STICKER
  const clean = sticker ? '' : t
    .replace(/(?:https?:\/\/|www\.)\S+/gi, '')
    .replace(/(.)\1{4,}/gu, '$1$1$1')
    .replace(ADORNOS, '')
    .replace(/\s+/g, ' ')
    .trim()
  const max = o.max ?? 180
  let cuerpo = clean.length > max ? clean.slice(0, max).replace(/\s\S*$/, '') : clean
  const solo = !/[\p{L}\p{N}]/u.test(cuerpo), id = o.idioma?.(solo ? '' : cuerpo)
  const { dice = 'dice', alguien = 'Alguien', mando = 'mandó un emoji' } = o.agregados?.(id) ?? {}
  const nombre = nombreLeible(m.user, cuerpo, limpio) || alguien
  if (solo) {
    // Solo emojis: se avisa quién escribió, que es lo que se puede decir.
    ADORNOS.lastIndex = 0
    if (!o.emojis || !(sticker || ADORNOS.test(t))) return null
    return { texto: `${nombre} ${mando}`, cuerpo: mando, id }
  }
  return { texto: o.names ? `${nombre}${dice && ' ' + dice}: ${cuerpo}` : cuerpo, cuerpo, id }
}
