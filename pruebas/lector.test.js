// Corre el lector de páginas en un navegador de verdad con páginas de mentira. Sin Playwright instalado se salta.
import { test } from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { createRequire } from 'node:module'
let chromium
for (const d of [import.meta.url, '/opt/node22/lib/node_modules/x.js']) try { ({ chromium } = createRequire(d)('playwright')); break } catch {}
const lector = readFileSync('src-tauri/src/lector.js', 'utf8')
async function abrir(url, html, ms, luego) {
  const b = await chromium.launch(), p = await b.newPage(), r = { estados: [], m: [] }
  try {
    await p.route('**/*', (q) => q.fulfill({ contentType: 'text/html', body: `<!doctype html><title>x</title>${html}` }))
    await p.exposeFunction('sale', (t) => { const j = JSON.parse(t.slice(4)); if (r.estados.at(-1) !== j.estado) r.estados.push(j.estado); r.m.push(...j.m) })
    await p.addInitScript(() => { const d = Object.getOwnPropertyDescriptor(Document.prototype, 'title'); Object.defineProperty(document, 'title', { get() { return d.get.call(this) }, set(v) { if (v.startsWith('NORA')) window.sale(v); d.set.call(this, v) } }) })
    await p.addInitScript(lector)
    await p.goto(url)
    await p.waitForTimeout(ms)
    if (luego) { await p.evaluate(luego); await p.waitForTimeout(1500) }
  } finally { await b.close() }
  return r
}
const fila = (u, t) => `<div data-e2e="chat-message"><img alt=""><div><div data-e2e="message-owner-name" title="${u}">${u}</div></div><div class="css-1-DivComment">${t}</div></div>`
const op = { skip: !chromium && 'falta Playwright' }
test('TikTok en vivo: lo de antes es viejo y lo nuevo no', op, async () => {
  const r = await abrir('https://www.tiktok.com/@nora/live', `<div data-e2e="chat-room"><div id="l">${fila('Ana', 'hola')}</div></div>`, 1500, () => { const n = document.querySelector('[data-e2e="chat-message"]').cloneNode(true); n.lastChild.textContent = 'nuevo'; document.getElementById('l').append(n) })
  assert.deepEqual(r.m.map((x) => [x.user, x.text, !!x.old]), [['Ana', 'hola', true], ['Ana', 'nuevo', false]])
  assert.equal(r.estados.at(-1), 'listo')
})
test('TikTok sin directo lo dice', op, async () => {
  const r = await abrir('https://www.tiktok.com/@nora/live', '<script id="SIGI_STATE" type="application/json">{"LiveRoom":{"liveRoomUserInfo":{"liveRoom":{"status":4}}}}</script>', 7500)
  assert.deepEqual(r.estados, ['cargando', 'fuera'])
})
test('TikTok apartado dibuja pocas veces, y al traerlo a la pantalla vuelve a lo normal', op, async () => {
  const b = await chromium.launch(), p = await b.newPage()
  try {
    await p.route('**/*', (q) => q.fulfill({ contentType: 'text/html', body: '<!doctype html><title>x</title><style>@keyframes g { to { opacity: 0 } } i { animation: g 9s }</style><i>x</i>' }))
    await p.addInitScript(() => { window.lugar = -6000; Object.defineProperty(window, 'screenX', { get: () => window.lugar }) })
    await p.addInitScript(lector)
    await p.goto('https://www.tiktok.com/@nora/live')
    const contar = () => p.evaluate(() => new Promise((ya) => { let n = 0, si = true; const f = () => { n++; if (si) requestAnimationFrame(f) }; requestAnimationFrame(f); setTimeout(() => { si = false; ya([n, getComputedStyle(document.querySelector('i')).animationPlayState]) }, 1200) }))
    await p.waitForTimeout(1100)
    const lejos = await contar()
    assert.ok(lejos[0] <= 6 && lejos[1] === 'paused', lejos.join())
    await p.evaluate(() => { window.lugar = 100 })
    await p.waitForTimeout(1100)
    const cerca = await contar()
    assert.ok(cerca[0] > 15 && cerca[1] === 'running', cerca.join())
  } finally { await b.close() }
})
test('una verificación no se confunde con estar conectado', op, async () => {
  const r = await abrir('https://www.tiktok.com/@nora/live', '<div class="captcha-box" style="width:300px;height:300px">x</div>', 5500)
  assert.deepEqual(r.estados, ['cargando', 'verifica'])
})
test('YouTube: mensajes, moderadores y Super Chat', op, async () => {
  const m = (e, a, u, t, x = '') => `<yt-live-chat-${e} id="${u}" author-type="${a}"><span id="author-name">@${u}</span>${x}<span id="message">${t}</span></yt-live-chat-${e}>`
  const r = await abrir('https://www.youtube.com/live_chat?v=1', `<yt-live-chat-item-list-renderer><div id="items"></div></yt-live-chat-item-list-renderer><template>${m('text-message-renderer', 'moderator', 'mod', 'hola')}${m('paid-message-renderer', '', 'rico', 'toma', '<span id="purchase-amount">CLP 5.000</span>')}</template>`, 9500, () => document.getElementById('items').append(document.querySelector('template').content.cloneNode(true)))
  assert.equal(r.estados.at(-1), 'listo')
  assert.deepEqual(r.m.map((x) => [x.user, x.role, x.kind, x.amount]), [['mod', 'mod', undefined, undefined], ['rico', '', 'superchat', 5000]])
})
test('Kick por página: filas recicladas', op, async () => {
  const k = (i, u, t) => `<div data-index="${i}"><div><button class="inline font-bold" data-prevent-expand title="${u}">${u}</button><span>: </span><span class="font-normal">${t}</span></div></div>`
  const r = await abrir('https://kick.com/popout/nora/chat', `<div id="chatroom-messages">${k(0, 'Ana', 'hola')}</div>`, 1500, () => { const f = document.querySelector('[data-index]'); f.querySelector('button').textContent = 'Beto'; f.querySelector('.font-normal').textContent = 'buenas' })
  assert.deepEqual(r.m.map((x) => [x.user, x.text]), [['Ana', 'hola'], ['Beto', 'buenas']])
})
test('TikTok no baja ni reproduce el video, y el resto sigue', op, async () => {
  const r = await abrir('https://www.tiktok.com/@nora/live', `<div data-e2e="chat-room">${fila('Ana', 'hola')}</div>`, 2000, () => {
    let pidio = ''
    const u = fila2('Bot', 'sin video')
    const a = new AbortController()
    Promise.race([fetch('https://pull-f5.tiktokcdn.com/a/b.flv?x=1', { signal: a.signal }).then(() => 'bajó', () => 'cortó'), new Promise((b) => setTimeout(b, 200, 'espera'))])
      .then((x) => (pidio = x)).then(() => document.createElement('video').play()).catch((e) => { document.querySelector('[data-e2e="chat-room"]').insertAdjacentHTML('beforeend', u.replace('sin video', pidio + ' ' + e.name)) })
    function fila2(n, t) { const e = document.querySelector('[data-e2e="chat-message"]').cloneNode(true); e.querySelector('[data-e2e="message-owner-name"]').textContent = n; e.lastChild.textContent = t; return e.outerHTML }
  })
  assert.match(JSON.stringify(r), /espera NotAllowedError/)
})
test('TikTok: una racha de regalos se cuenta una sola vez, con sus monedas', op, async () => {
  const r = await abrir('https://www.tiktok.com/@nora/live', `<div data-e2e="chat-room"><div id="l">${fila('Ana', 'hola')}</div></div><script>
    const oyen = []; window.im = { on: (n, f) => n === 'GiftMessage' && oyen.push(f), off() {} }
    window.da = (p) => oyen.forEach((f) => f({ user: { id_str: '1', nickname: 'Ana' }, ...p }, { msg_id: Math.random() }))
    document.querySelector('[data-e2e="chat-room"]').__reactFiber$x = { memoizedProps: {}, return: { memoizedProps: { value: { imInstance: window.im } } } }
  </script>`, 2500, async () => {
    const rosa = { gift_id: 5655, gift: { type: 1, name: 'Rose', diamond_count: 1 }, group_id: '77' }
    for (const n of [1, 2, 5, 5]) window.da({ ...rosa, repeat_count: n })
    window.da({ ...rosa, repeat_count: 5, repeat_end: 1 })
    window.da({ gift_id: 1, gift: { type: 2, name: 'Galaxy', diamond_count: 1000 }, repeat_count: 1 })
    await new Promise((f) => setTimeout(f, 1500))
  })
  assert.deepEqual(r.m.filter((x) => x.kind).map((x) => [x.user, x.event, x.kind, x.amount]), [['Ana', 'regaló 5 × Rose', 'moneda', 5], ['Ana', 'regaló 1 × Galaxy', 'moneda', 1000]])
})
