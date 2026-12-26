// Se inyecta solo en las ventanas de chat de Kick, YouTube y TikTok. Lee los mensajes que la
// página ya muestra y los pasa por el título de la ventana: la página nunca puede llamar a la app.
// Los selectores salen de estudiar Social Stream Ninja (GPL-3.0, Steve Seguin).
(() => {
  if (window.top !== window || window.__nora) return
  window.__nora = true
  const h = location.hostname
  const site = /(^|\.)kick\.com$/.test(h) ? 'Kick' : /(^|\.)youtube\.com$/.test(h) ? 'YouTube' : /(^|\.)tiktok\.com$/.test(h) ? 'TikTok' : null
  if (!site) return
  // Aquí solo hace falta el chat. El video del directo es lo que más memoria y tarjeta gráfica gasta: no se baja ni se reproduce.
  if (site === 'TikTok') {
    const video = (u) => { try { return /\.(flv|m3u8|ts|m4s|mp4)$/i.test(new URL(u, location.href).pathname) } catch { return false } }
    const pedir = window.fetch
    // Queda esperando, como un internet lento: si fallara, el reproductor insistiría sin parar.
    if (pedir) window.fetch = function (r, o) {
      if (!video(r?.url ?? r)) return pedir.apply(this, arguments)
      return new Promise((_, mal) => { const s = o?.signal ?? r?.signal; s?.addEventListener('abort', () => mal(s.reason), { once: true }) })
    }
    const abrir = XMLHttpRequest.prototype.open, enviar = XMLHttpRequest.prototype.send
    XMLHttpRequest.prototype.open = function (m, u) { this.__video = video(u); return abrir.apply(this, arguments) }
    XMLHttpRequest.prototype.send = function () { if (!this.__video) return enviar.apply(this, arguments) }
    // Mientras nadie la mira, la página dibuja 4 veces por segundo y no 60. Si la persona la abre, vuelve a lo normal.
    const lejos = () => window.screenX < -4000, dibujar = window.requestAnimationFrame.bind(window), soltar = window.cancelAnimationFrame.bind(window)
    window.requestAnimationFrame = (f) => (lejos() ? -setTimeout(() => f(performance.now()), 250) : dibujar(f))
    window.cancelAnimationFrame = (n) => (n < 0 ? clearTimeout(-n) : soltar(n))
    const quieta = new CSSStyleSheet()
    quieta.replaceSync('*, ::before, ::after { animation-play-state: paused !important }')
    setInterval(() => { const hay = document.adoptedStyleSheets.includes(quieta); if (hay !== lejos()) document.adoptedStyleSheets = hay ? document.adoptedStyleSheets.filter((x) => x !== quieta) : [...document.adoptedStyleSheets, quieta] }, 1000)
    // Lo mismo que cuando un navegador no deja empezar un video solo.
    HTMLMediaElement.prototype.play = function () { return Promise.reject(new DOMException('Sin video', 'NotAllowedError')) }
  }
  const $ = (s, r = document) => r.querySelector(s), $$ = (s, r = document) => [...r.querySelectorAll(s)]
  const ROWS = {
    Kick: '#chatroom-messages [data-index], [data-chat-entry]',
    YouTube: 'yt-live-chat-text-message-renderer, yt-live-chat-paid-message-renderer, yt-live-chat-membership-item-renderer',
    TikTok: '[data-e2e="chat-message"]',
  }[site]
  // Donde van los mensajes, aunque todavía no haya ninguno.
  const LISTA = {
    Kick: '#chatroom-messages, [data-chat-entry]',
    YouTube: 'yt-live-chat-item-list-renderer #items',
    TikTok: '[data-e2e="chat-room"], [data-e2e="live-chat-container"], [data-e2e="public-screen-live-chat-slot"], [class*="DivChatRoomContent"], .live-shared-ui-chat-list-scrolling-list, [data-e2e="chat-message"]',
  }[site]
  const text = (n) => {
    if (!n) return ''
    let s = ''
    n.childNodes.forEach((c) => {
      if (c.nodeType === 3) s += c.data
      else if (c.nodeName === 'IMG') s += /^\p{Extended_Pictographic}/u.test(c.alt) ? c.alt : ''
      else if (c.nodeType === 1 && !/^(STYLE|SCRIPT|SVG)$/i.test(c.nodeName)) s += text(c)
    })
    return s
  }
  // «$1,234.50», «1.234,50 €» y «CLP 1.000» según el último separador.
  const monto = (s) => { const n = s.replace(/[^\d.,]/g, ''); return +(/[.,]\d{1,2}$/.test(n) ? n.slice(0, -3).replace(/[.,]/g, '') + '.' + n.slice(-2).replace(/[.,]/, '') : n.replace(/[.,]/g, '')) || 0 }
  /** Lo que viene después del nombre, subiendo hasta encontrar algo escrito. */
  const despues = (r, u) => {
    for (let n = u; n && n !== r; n = n.parentElement) {
      let s = ''
      for (let x = n.nextSibling; x; x = x.nextSibling) s += x.nodeType === 3 ? x.data : x.nodeType === 1 && x.nodeName !== 'BUTTON' ? text(x) : ''
      s = s.replace(/^[\s:]+/, '').trim()
      if (s) return s
    }
    return ''
  }
  const read = (r) => {
    let u, m
    if (site === 'YouTube') {
      u = $('#author-name', r)
      m = text($('#message', r)) || ($('#message img', r) ? '(sticker)' : '')
    } else if (site === 'TikTok') {
      u = $('[data-e2e="message-owner-name"]', r)
      const k = $('[class*="-DivComment"], .live-shared-ui-chat-list-chat-message-comment, .break-words.align-middle', r)
      m = text(k) || (u ? despues(r, u) : '') || (k && $('img', k) ? '(sticker)' : '')
    } else {
      if ($('.line-through, [class^="deleted-message"]', r)) return {}
      u = $('button[data-prevent-expand].font-bold, button[title], .chat-entry-username, button.font-bold', r)
      const k = $('.chat-entry-content', r)
      m = text(k) || (u ? despues(r, u) : '') || (k && $('img', k) ? '(sticker)' : '')
    }
    const x = { user: (text(u) || u?.title || '').trim().replace(/^@/, ''), text: m.trim() }
    if (site === 'YouTube') {
      const a = r.getAttribute('author-type')
      x.role = /owner|moderator/.test(a) ? 'mod' : a === 'member' ? 'sub' : ''
      if (/PAID-MESSAGE/.test(r.nodeName)) { const a = text($('#purchase-amount', r)).trim(); x.event = 'envió ' + a; x.kind = 'superchat'; x.amount = monto(a) }
      if (/MEMBERSHIP/.test(r.nodeName)) { x.event = 'es miembro del canal'; x.kind = 'miembro' }
      if (x.event && !x.text) x.text = x.event
    }
    return x
  }
  const seVe = (e) => { const r = e.getBoundingClientRect(), c = getComputedStyle(e); return r.width > 40 && r.height > 20 && c.visibility !== 'hidden' && c.display !== 'none' && +c.opacity > 0.05 }
  const desde = Date.now()
  /** Cómo está la página de verdad: abrirla no es lo mismo que poder leerla. */
  const estado = () => {
    const paso = Date.now() - desde
    if ($(ROWS)) return 'listo'
    if (/just a moment|un momento/i.test(document.title) || $('#challenge-form, #challenge-running, iframe[src*="challenges.cloudflare.com"]') || $$('[id*="captcha"], [class*="captcha"], iframe[src*="captcha"]').some(seVe)) return paso > 4000 ? 'verifica' : 'cargando'
    if (site === 'TikTok') {
      let s = null
      try { const j = JSON.parse($('#SIGI_STATE')?.textContent ?? '{}'); s = j.LiveRoom?.liveRoomUserInfo?.liveRoom?.status ?? j.CurrentRoom?.status } catch {}
      const dice = $$('h1, h2, h3, .H2-Medium, [class*="LiveEnd"], [data-e2e*="live-end"]').some((e) => /^(LIVE has ended|El LIVE ha (finalizado|terminado)|LIVE finalizado|La transmisión .*(finalizado|terminado))/i.test(e.textContent.trim()) && seVe(e))
      if (paso > 6000 && (+s === 4 || dice)) return 'fuera'
      if ($(LISTA)) return 'listo'
      if (paso > 15000) return $('[data-e2e*="login"], a[href*="/login"]') ? 'entrar' : paso > 25000 ? 'nada' : 'cargando'
      return 'cargando'
    }
    if ($(LISTA)) return 'listo'
    if (site === 'YouTube' && paso > 5000 && $('yt-live-chat-message-renderer')) return 'apagado'
    return paso > 20000 ? 'nada' : 'cargando'
  }
  /** TikTok tapa el chat con «Inicia sesión», aunque para leerlo no hace falta. Si pide comprobar que no eres un robot, no se toca. */
  const quitarEntrada = () => {
    if (!$(LISTA)) return
    const t = $$('h1, h2, h3, [id*="login" i] [class*="title" i], [class*="login" i] [class*="title" i]').find((e) => /^(inicia(r)? sesión|log in|entrar no tiktok|iniciar sessão)/i.test(e.textContent.trim()) && seVe(e))
    if (!t) return
    let caja = t
    while (caja.parentElement && caja.parentElement !== document.body && !caja.contains($(LISTA)) && getComputedStyle(caja).position !== 'fixed') caja = caja.parentElement
    if (caja === document.body || caja.contains($(LISTA)) || $('[class*="captcha"], [id*="captcha"]', caja)) return
    const x = $('[data-e2e="modal-close-inner-button"], [aria-label="Close"], [aria-label="Cerrar"]', caja)
    if (x && !x.__nora) { x.__nora = true; x.click() } else caja.style.setProperty('display', 'none', 'important')
  }
  let queue = [], n = 0, first = true, dicho = ''
  // ---- Regalos de TikTok. La página ya los trae leídos: se escuchan ahí, o se miran en las filas del chat si no se puede.
  // Una racha llega muchas veces con la cuenta acumulada: solo vale lo que creció.
  const rachas = new Map(), juntos = new Map(), mirados = new WeakMap()
  let regalos = null
  const regalo = (p, msg, callado) => {
    const g = p?.gift ?? {}, u = p?.user ?? {}
    const nombre = String(u.nickname || u.display_id || 'Alguien'), gid = String(p?.gift_id ?? g.id ?? g.name ?? '')
    if (!gid) return
    const racha = +g.type === 1, grupo = String(p.group_id || '').replace(/^0$/, ''), fin = +p.repeat_end === 1
    const k = [u.id_str || u.id || nombre, gid, racha ? grupo : 'm' + (p.common?.msg_id || msg || Math.random())].join('|')
    const van = Math.max(1, +p.repeat_count || 1), antes = rachas.get(k) ?? 0
    // Sin grupo, la racha siguiente empieza de cero: se olvida al terminar.
    if (fin && racha && !grupo) rachas.delete(k)
    else rachas.set(k, Math.max(van, antes))
    if (rachas.size > 3000) rachas.delete(rachas.keys().next().value)
    if (callado || van <= antes) return
    const j = juntos.get(k) ?? { nombre, que: String(g.name || 'regalo'), n: 0, monedas: +(g.diamond_count || g.coins || g.coin_count) || 1, desde: Date.now() }
    j.n += van - antes
    j.toque = Date.now()
    juntos.set(k, j)
  }
  const alRegalo = (p, m) => { try { regalo(p, m?.msg_id) } catch {} }
  /** Las propiedades de React de un elemento y de los que lo contienen. */
  function* props(e, hasta) {
    const k = e && Object.keys(e).find((x) => x.startsWith('__reactFiber'))
    for (let f = k && e[k], i = 0; f && i < hasta; i++, f = f.return) if (f.memoizedProps) yield f.memoizedProps
  }
  const buscarRegalos = () => {
    for (const e of [$(LISTA), $(ROWS)]) for (const p of props(e, 64)) {
      const im = p.value?.imInstance
      if (typeof im?.on !== 'function') continue
      if (im !== regalos) { regalos?.off?.('GiftMessage', alRegalo); regalos = im; im.on('GiftMessage', alRegalo) }
      return
    }
    if (regalos) return
    for (const r of $$('[data-index]')) for (const e of [r, r.firstElementChild]) for (const { message: m } of props(e, 8)) {
      if (m?.messageType !== 'GiftMessage' || !m.payload) continue
      const k = m.msgId + '|' + m.payload.repeat_count
      if (mirados.get(r) !== k) { mirados.set(r, k); regalo(m.payload, m.msgId, first) }
      break
    }
  }
  /** Una racha se cuenta en trozos: al parar un momento, o cada tres segundos si no para. */
  const soltarRegalos = () => {
    const ya = Date.now()
    for (const [k, j] of juntos) if (ya - j.toque > 1200 || ya - j.desde > 3000) {
      juntos.delete(k)
      queue.push({ user: j.nombre.slice(0, 60), text: '', event: `regaló ${j.n} × ${j.que.slice(0, 60)}`, kind: 'moneda', amount: j.n * j.monedas })
    }
  }
  const seen = new WeakMap(), recent = []
  const scan = () => {
    const viejos = []
    for (const r of $$(ROWS)) {
      const x = read(r)
      if (!x.user || !x.text) continue
      // Kick reutiliza los números de fila: solo sirven junto con lo que dice el mensaje.
      const id = r.id || r.dataset.chatEntry || r.dataset.index || ''
      const k = id + '|' + x.user + '|' + x.text
      if (seen.get(r) === k) continue
      seen.set(r, k)
      if (id && recent.includes(k)) continue
      recent.push(k)
      if (recent.length > 400) recent.shift()
      if (first) viejos.push({ ...x, old: true, event: '' }); else queue.push(x)
    }
    // Lo que ya estaba al abrir se muestra, pero el bot no lo lee.
    if (viejos.length) { queue.push(...viejos.slice(-15)); first = false }
  }
  const listo = () => {
    setInterval(scan, 200)
    if (site === 'TikTok') setInterval(() => { try { buscarRegalos(); soltarRegalos() } catch {} }, 500)
    setTimeout(() => (first = false), 8000)
    let e = 'cargando'
    const mirar = () => {
      if (site === 'TikTok') { $$('video, audio').forEach((v) => { v.muted = true; v.pause() }); quitarEntrada() }
      e = estado()
    }
    setInterval(mirar, 1000)
    // Los mensajes salen apenas aparecen. Revisar el resto de la página pesa más y va aparte.
    setInterval(() => {
      if (queue.length && e === 'cargando') e = 'listo'
      if (queue.length || e !== dicho) { dicho = e; document.title = 'NORA' + JSON.stringify({ n: ++n, site, estado: e, m: queue.splice(0, 15) }) }
    }, 200)
  }
  document.readyState === 'loading' ? addEventListener('DOMContentLoaded', listo) : listo()
})()
