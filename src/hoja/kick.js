// Chat de Kick en modo lectura, por la misma conexión pública que usa su página. No abre ninguna ventana ni pide cuenta.
const EMOTE = /\[emote:\d+:([^\]]*)\]/g
const rol = (b) => { const l = [...(b?.badges ?? []), ...(b?.badges_v2 ?? [])].map((x) => x.type); return l.some((x) => ['broadcaster', 'moderator', 'staff'].includes(x)) ? 'mod' : l.some((x) => ['subscriber', 'founder', 'vip', 'og'].includes(x)) ? 'sub' : '' }
const json = (x) => { try { return typeof x === 'string' ? JSON.parse(x) : x ?? {} } catch { return {} } }
export function mensaje(d) {
  if (!d?.sender?.username || !d.content) return null
  const text = d.content.replace(EMOTE, ' $1 ').replace(/\s+/g, ' ').trim()
  return text ? { id: d.id, from: 'Kick', user: d.sender.username, color: d.sender.identity?.color ?? '', role: rol(d.sender.identity), text } : null
}
/** Convierte lo que manda Kick en un mensaje, un evento o algo que se borró. */
export function leer(crudo) {
  const p = json(crudo), d = json(p.data), n = String(p.event ?? '').split('\\').pop(), canal = String(p.channel ?? ''), e = (clase, user, texto, monto) => ({ suceso: { clase, user: user || 'Alguien', texto, monto, from: 'Kick' } })
  // Los otros dos canales repiten parte de lo que ya llega por la sala: de cada uno se toma solo lo que trae de más.
  const extra = canal.startsWith('chatroom_') ? 'GiftedSubscriptionsEvent' : canal.startsWith('channel_') ? 'KicksGifted' : ''
  if (extra && n !== extra) return {}
  switch (n) {
    case 'pusher:connection_established': return { abierta: true }
    case 'pusher_internal:subscription_succeeded': return { lista: true }
    case 'pusher:ping': return { ping: true }
    case 'pusher:error': return { error: d.code ?? 1 }
    case 'ChatMessageEvent': return { mensaje: mensaje(d) }
    case 'MessageDeletedEvent': return { quitar: d.message?.id }
    case 'UserBannedEvent': return { vetado: d.user?.username }
    case 'ChatroomClearEvent': return { limpiar: true }
    case 'SubscriptionEvent': return e('sub', d.username, +d.months > 1 ? `lleva ${d.months} meses de suscripción` : 'se suscribió', +d.months || 1)
    case 'GiftedSubscriptionsEvent': { const c = d.gifted_usernames?.length || 1; return { ...e('regalo', d.gifter_username, `regaló ${c} ${c === 1 ? 'suscripción' : 'suscripciones'}`, c), unico: `${d.gifter_username}|${c}|${d.gifted_usernames?.[0]}` } }
    case 'KicksGifted': { const c = +d.gift?.amount || 0; return c > 0 ? { ...e('kicks', d.sender?.username, `envió ${c} Kicks${d.gift.name ? ` (${d.gift.name})` : ''}`, c), unico: d.gift_transaction_id } : {} }
    case 'StreamHostEvent': return e('raid', d.host_username, `llegó con ${d.number_viewers ?? 0} personas`, +d.number_viewers || 0)
  }
  return {}
}
/** `datos` consigue la sala y la dirección; `Socket` se cambia al probar. Avisa con `alFallar` si por aquí no se puede. */
export function kick(datos, { recibir, estado, suceso, quitar = () => {}, vetar = () => {}, limpiar = () => {}, alFallar }, Socket = WebSocket) {
  let ws, reloj, latido, cerrado = false, espera = 1000, fallos = 0, primera = true
  // El mismo regalo puede llegar por dos canales.
  let vistos = []
  const nuevo = (k) => {
    const ya = Date.now()
    vistos = vistos.filter((v) => ya - v.a < 60000)
    if (k && vistos.some((v) => v.k === k)) return false
    vistos.push({ k, a: ya })
    return true
  }
  const conectar = async () => {
    estado('Conectando')
    let d
    try { d = await datos(fallos > 1) } catch (e) {
      if (cerrado) return
      // Un nombre mal escrito no se arregla insistiendo; un corte de internet sí.
      if (/no existe|no reconozco|no tiene chat/i.test(e)) return estado(String(e))
      if (++fallos > 3) return alFallar(String(e))
      estado('Reconectando')
      reloj = setTimeout(conectar, espera)
      espera = Math.min(espera * 2, 30000)
      return
    }
    if (cerrado) return
    if (primera) { primera = false; (d.mensajes ?? []).map(mensaje).filter(Boolean).forEach((m) => recibir({ ...m, old: true })) }
    ws = new Socket(d.url)
    const mandar = (event, data = {}) => ws.send(JSON.stringify({ event, data }))
    ws.onmessage = ({ data }) => {
      const x = leer(data)
      if (x.abierta) [`chatrooms.${d.sala}.v2`, `chatroom_${d.sala}`, d.canal && `channel_${d.canal}`].filter(Boolean).forEach((channel) => mandar('pusher:subscribe', { auth: '', channel }))
      else if (x.lista) { espera = 1000; fallos = 0; estado('Conectado') }
      else if (x.ping) mandar('pusher:pong')
      else if (x.error) { fallos += 2; ws.close() }
      else if (x.mensaje) recibir(x.mensaje)
      else if (x.suceso) { if (nuevo(x.unico)) suceso(x.suceso) }
      else if (x.quitar) quitar(x.quitar)
      else if (x.vetado) vetar(x.vetado, 'Kick')
      else if (x.limpiar) limpiar('Kick')
    }
    clearInterval(latido)
    latido = setInterval(() => ws.readyState === 1 && mandar('pusher:ping'), 60000)
    ws.onclose = () => {
      clearInterval(latido)
      if (cerrado) return
      if (++fallos > 6) return alFallar('Kick no responde.')
      estado('Reconectando')
      reloj = setTimeout(conectar, espera)
      espera = Math.min(espera * 2, 30000)
    }
  }
  conectar()
  return () => { cerrado = true; clearTimeout(reloj); clearInterval(latido); ws?.close() }
}
