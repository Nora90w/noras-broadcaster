// El español es el texto original. Los demás idiomas salen de un diccionario que se carga solo si se usa.
const TEXTOS = import.meta.glob('./textos/*.json')
export const IDIOMAS = [['es', 'Español'], ['en', 'English'], ['pt', 'Português'], ['fr', 'Français'], ['de', 'Deutsch'], ['it', 'Italiano'], ['pl', 'Polski'], ['tr', 'Türkçe'], ['ru', 'Русский'], ['id', 'Bahasa Indonesia']]
let otro = $state.raw(null), moldes = []
export async function idioma(cual) {
  const f = TEXTOS[`./textos/${cual}.json`]
  otro = f ? (await f()).default : null
  // Los avisos del motor traen un nombre adentro: «No pude abrir la cámara «Logitech»…».
  moldes = Object.keys(otro ?? {}).filter((k) => k.split('{0}').length === 2 && !k.includes('{1}') && k.length > 18).map((k) => [...k.split('{0}'), otro[k]])
  document.documentElement.lang = cual
}
export const t = (s, ...x) => { let r = otro?.[s] ?? s; x.forEach((v, i) => (r = r.replace(`{${i}}`, v))); return r }
/** Un texto que ya viene armado desde el motor o la app. */
export function deFuera(s) {
  if (!otro || otro[s]) return t(s)
  const m = moldes.find(([a, b]) => s.length > a.length + b.length && s.startsWith(a) && s.endsWith(b))
  return m ? m[2].replace('{0}', () => s.slice(m[0].length, s.length - m[1].length)) : s
}
/** Los nombres de fuentes, filtros y opciones que manda el motor. */
export const nombres = (x) => Array.isArray(x) ? x.map(nombres) : x && typeof x === 'object' ? Object.fromEntries(Object.entries(x).map(([k, v]) => [k, typeof v === 'string' && ['nombre', 'ayuda', 'filtro'].includes(k) ? t(v) : k === 'v' || k === 'clave' ? v : nombres(v)])) : x
