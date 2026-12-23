// Chat de Twitch en modo lectura: el servidor oficial acepta lectores anónimos, sin iniciar sesión.
export function parse(line) {
  const m = line.match(/^(?:@(\S+) )?:([^!\s]+)!\S+ PRIVMSG #(\S+) :(.*)$/)
  if (!m) return null
  const tags = Object.fromEntries((m[1] ?? '').split(';').map((t) => t.split(/=(.*)/s).slice(0, 2)))
  const text = m[4].replace(/^\u0001ACTION (.*)\u0001$/, '$1')
  return { id: tags.id || crypto.randomUUID(), from: 'Twitch', user: tags['display-name'] || m[2], color: tags.color || '', role: role(tags), text }
}

/** Subs, regalos, bits y raids. Devuelve { clase, user, texto, monto } o null. */
export function event(line) {
  const m = line.match(/^@(\S+) \S+ (USERNOTICE|PRIVMSG) #\S+/)
  if (!m) return null
  const t = Object.fromEntries(m[1].split(';').map((x) => x.split(/=(.*)/s).slice(0, 2)))
  const user = t['display-name'] || t.login || 'Alguien', e = (clase, texto, monto) => ({ clase, user, texto, monto, from: 'Twitch' })
  if (m[2] === 'PRIVMSG') return t.bits ? e('bits', `envió ${t.bits} bits`, +t.bits) : null
  const n = +t['msg-param-mass-gift-count'] || 1, months = +t['msg-param-cumulative-months'] || 1
  switch (t['msg-id']) {
    case 'sub': return e('sub', 'se suscribió', 1)
    case 'resub': return e('sub', `lleva ${months} meses de suscripción`, months)
    case 'submysterygift': return e('regalo', `regaló ${n} ${n === 1 ? 'suscripción' : 'suscripciones'}`, n)
    // Los regalos masivos llegan también uno por uno: esos se omiten.
    case 'subgift': return t['msg-param-community-gift-id'] ? null : e('regalo', `regaló una suscripción a ${t['msg-param-recipient-display-name']}`, 1)
    case 'raid': return e('raid', `llegó con ${t['msg-param-viewerCount']} personas`, +t['msg-param-viewerCount'])
  }
  return null
}
const role = (t) => (/broadcaster|moderator/.test(t.badges ?? '') || t.mod === '1' ? 'mod' : /subscriber|founder|vip/.test(t.badges ?? '') || t.subscriber === '1' ? 'sub' : '')

export function twitch(channel, onMessage, onState, onEvent = () => {}, onDelete = () => {}, onBan = () => {}) {
  let ws, timer, closed = false, wait = 1000
  const connect = () => {
    onState('Conectando')
    ws = new WebSocket('wss://irc-ws.chat.twitch.tv:443')
    ws.onopen = () => {
      ws.send('CAP REQ :twitch.tv/tags twitch.tv/commands')
      ws.send('NICK justinfan' + Math.floor(10000 + Math.random() * 80000))
      ws.send('JOIN #' + channel.toLowerCase())
    }
    ws.onmessage = (e) => {
      for (const l of e.data.split('\r\n')) {
        if (l.startsWith('PING')) ws.send('PONG' + l.slice(4))
        else if (l.includes(' 366 ')) { wait = 1000; onState('Conectado') }
        else if (l.includes(' CLEARMSG ')) onDelete(l.match(/target-msg-id=([^;\s]+)/)?.[1])
        else if (l.includes(' CLEARCHAT ')) onBan(l.match(/ CLEARCHAT #\S+ :(\S+)/)?.[1], 'Twitch')
        else if (/ NOTICE \* :/.test(l)) onState(l.split(' :').pop())
        else { const m = parse(l); if (m) onMessage(m); const e = event(l); if (e) onEvent(e) }
      }
    }
    ws.onclose = () => {
      if (closed) return
      onState('Reconectando')
      timer = setTimeout(connect, wait)
      wait = Math.min(wait * 2, 30000)
    }
  }
  connect()
  return () => { closed = true; clearTimeout(timer); ws.close() }
}
