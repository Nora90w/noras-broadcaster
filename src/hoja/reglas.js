// Encuestas, sorteos, comandos y eventos: reglas puras, sin ventanas, para poder probarlas.
export const EVENTOS = { sub: 'Suscripción', regalo: 'Suscripciones regaladas', bits: 'Bits', raid: 'Raid', miembro: 'Miembro', superchat: 'Super Chat', kicks: 'Kicks', moneda: 'Regalo' }
/** Lo que llega por el chat de cada plataforma, para el bot y el panel Actividad. El bot no lee los regalos de TikTok. */
export const POR_SITIO = { Twitch: ['sub', 'regalo', 'bits', 'raid'], Kick: ['kicks', 'sub', 'regalo', 'raid'], YouTube: ['miembro', 'superchat'], TikTok: ['moneda'] }
export const nuevaEncuesta = (pregunta, opciones, segundos) => ({ pregunta, opciones: opciones.map((texto) => ({ texto, votos: 0 })), votantes: {}, fin: segundos ? Date.now() + segundos * 1000 : 0, abierta: true })
/** Un voto por persona: escribir el número o el texto exacto. Se puede cambiar de opinión. */
export function votar(e, m) {
  if (!e?.abierta || (e.fin && Date.now() > e.fin)) return false
  const s = m.text.trim().toLowerCase().replace(/^[!#]/, ''), n = /^\d{1,2}$/.test(s) ? +s - 1 : e.opciones.findIndex((o) => o.texto.toLowerCase() === s)
  if (!e.opciones[n]) return false
  const quien = m.from + '|' + m.user.toLowerCase(), antes = e.votantes[quien]
  if (antes === n) return true
  if (antes !== undefined) e.opciones[antes].votos--
  e.votantes[quien] = n; e.opciones[n].votos++
  return true
}
export function participar(s, m) {
  if (!s?.abierto || m.text.trim().toLowerCase() !== s.palabra.toLowerCase()) return false
  const k = m.from + '|' + m.user.toLowerCase()
  if (!s.gente.some((g) => g.k === k)) s.gente.push({ k, user: m.user, from: m.from })
  return true
}
/** Azar del sistema, no Math.random: un sorteo tiene que ser parejo. */
export function ganador(gente, azar = (n) => { const a = new Uint32Array(1), tope = Math.floor(2 ** 32 / n) * n; do crypto.getRandomValues(a); while (a[0] >= tope); return a[0] % n }) { return gente.length ? gente[azar(gente.length)] : null }

const RANGO = { todos: 0, subs: 1, mods: 2 }
export const rango = (m) => (m.role === 'mod' ? 2 : m.role === 'sub' ? 1 : 0)
/** Busca el comando escrito en el chat, respetando quién puede y cada cuánto. */
export function comando(lista, m, usos, ahora = Date.now()) {
  const [p, ...resto] = m.text.trim().split(/\s+/)
  const c = lista.find((x) => x.on !== false && x.palabra && x.palabra.toLowerCase() === p.toLowerCase())
  if (!c || rango(m) < RANGO[c.quien ?? 'todos'] || ahora - (usos[c.id] ?? 0) < (c.espera ?? 5) * 1000) return null
  usos[c.id] = ahora
  return { ...c, texto: resto.join(' '), user: m.user, from: m.from }
}
