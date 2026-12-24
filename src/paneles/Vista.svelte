<script>
  import { onDestroy, untrack } from 'svelte'
  // La imagen la dibuja el motor en una ventana propia encima de este hueco. Aquí solo se decide qué hace el ratón.
  import { app, cambio, motor, rapidos, uid, fuente, escenaDe, avisar } from '../nucleo/estado.svelte.js'
  import * as g from '../nucleo/geometria.js'
  import { menuElemento, elegido } from '../nucleo/acciones.svelte.js'
  import { t } from '../nucleo/idioma.svelte.js'
  let { lienzo, modo = 'vivo' } = $props()
  const id = $derived(`${modo}-${lienzo.id}`)
  // En modo estudio se edita la previa y el programa solo se mira.
  const edita = $derived(modo !== 'programa')
  const escena = $derived(modo === 'programa' ? app.doc.escenas.find((e) => e.id === lienzo.escena) : escenaDe(lienzo))
  let caja, zona = $state({ x: 0, y: 0, w: 0, h: 0 })
  let guias = $state.raw([]), rect = $state.raw(null), cursor = $state('')
  let tomado = null
  const MARGEN = 10
  const k = $derived(Math.min((zona.w - 2 * MARGEN) / lienzo.w, (zona.h - 2 * MARGEN) / lienzo.h) || 1)
  const activos = $derived(app.lienzo === lienzo.id && edita ? escena.elementos.filter((e) => app.elegidos.includes(e.id)) : [])

  const seguras = (a) => {
    const { w, h } = lienzo, c = 0x66ffffff, m = [0.05, 0.05, 0.05, 0.05], l = []
    // En vertical, la app tapa arriba el nombre y abajo el chat y los botones.
    const [i, s, d, b] = h > w ? [0.04, 0.1, 0.16, 0.28] : m
    const [x1, y1, x2, y2] = [w * i, h * s, w * (1 - d), h * (1 - b)]
    for (const [p, q, r, u] of [[x1, y1, x2, y1], [x2, y1, x2, y2], [x2, y2, x1, y2], [x1, y2, x1, y1], [w / 2, h / 2 - 20, w / 2, h / 2 + 20], [w / 2 - 20, h / 2, w / 2 + 20, h / 2]]) l.push({ x1: p, y1: q, x2: r, y2: u, g: 1, c })
    return l
  }
  const lineas = $derived.by(() => {
    const l = app.doc.interfaz.guias ? seguras() : []
    if (activos.length === 1) l.push(...g.marco(activos[0], k, activos[0].fijo ? 0xff8ea696 : undefined))
    else for (const e of activos) l.push(...g.marco(e, k).slice(0, 4))
    for (const x of guias) l.push({ ...x, g: 1, c: 0xff57c8ff })
    if (rect) { const [a, b, c, d] = rect; l.push(...[[a, b, c, b], [c, b, c, d], [c, d, a, d], [a, d, a, b]].map(([x1, y1, x2, y2]) => ({ x1, y1, x2, y2, g: 2, c: 0xffa8ff7d }))) }
    return l
  })

  let pedido = 0, ultimo = ''
  $effect(() => {
    const o = { vista: id, lienzo: lienzo.id, ...zona, margen: MARGEN, on: app.listo && !app.tapada && zona.w > 4, lineas, cursor, ...(modo === 'previa' ? { escena: escena.id } : {}) }
    cancelAnimationFrame(pedido)
    pedido = requestAnimationFrame(() => {
      const s = JSON.stringify(o)
      if (s === ultimo || !app.listo) return
      ultimo = s
      motor('vista', o).catch(() => (ultimo = ''))
    })
  })
  // Si el motor se reinició hay que pedirle la vista de nuevo.
  $effect(() => { if (!app.listo) ultimo = '' })
  // Cada lienzo tiene su propio componente, así que estos dos datos no cambian mientras vive.
  const cierre = untrack(() => ({ vista: id, lienzo: lienzo.id, cerrar: true }))
  onDestroy(() => { cancelAnimationFrame(pedido); motor('vista', cierre).catch(() => {}) })

  function medir() {
    const r = caja.getBoundingClientRect(), p = devicePixelRatio
    const n = { x: Math.round(r.left * p), y: Math.round(r.top * p), w: Math.round(r.width * p), h: Math.round(r.height * p) }
    if (n.x !== zona.x || n.y !== zona.y || n.w !== zona.w || n.h !== zona.h) zona = n
  }
  $effect(() => {
    const o = new ResizeObserver(medir)
    o.observe(caja); o.observe(document.body)
    // Mover otro panel puede correr esta vista sin cambiarle el tamaño.
    addEventListener('nora-medidas', medir)
    medir()
    return () => { o.disconnect(); removeEventListener('nora-medidas', medir) }
  })

  const tocado = (x, y) => [...escena.elementos].reverse().find((e) => e.on !== false && !e.fijo && g.dentro(e, x, y))
  function baja(v) {
    app.lienzo = lienzo.id
    const uno = activos.length === 1 ? activos[0] : null
    if (v.boton === 2) {
      const e = tocado(v.x, v.y)
      if (e && !app.elegidos.includes(e.id)) app.elegidos = [e.id]
      if (!e) (app.elegidos = [], app.panel = null)
      return menuElemento()
    }
    if (app.doc.interfaz.bloqueo) { const e = tocado(v.x, v.y); return (app.elegidos = e ? [e.id] : []) }
    // Shift nunca recorta: estira. Alt recorta desde un tirador y, fuera de ellos, elige una parte.
    const agarra = uno && !uno.fijo && g.tirador(uno, v.x, v.y, k) !== null
    if ((v.alt && !agarra) || app.eligiendo) {
      const e = uno && g.dentro(uno, v.x, v.y) ? uno : [...escena.elementos].reverse().find((e) => e.on !== false && g.dentro(e, v.x, v.y) && app.tamanos[e.fuente]?.w)
      if (!e) { app.eligiendo = false; return avisar(t('Empieza a arrastrar sobre una pantalla, juego o cámara.')) }
      return (tomado = { que: 'parte', e: $state.snapshot(e), x: v.x, y: v.y })
    }
    if (uno && !uno.fijo) {
      const i = g.tirador(uno, v.x, v.y, k)
      if (i !== null) return (tomado = { que: i === 'giro' ? 'giro' : v.alt && !v.shift ? 'recorte' : 'tamano', i, id: uno.id, e: $state.snapshot(uno), clave: uid() })
    }
    const e = tocado(v.x, v.y)
    if (!e) return v.ctrl || ((app.elegidos = []), (app.panel = null))
    if (v.ctrl) app.elegidos = app.elegidos.includes(e.id) ? app.elegidos.filter((x) => x !== e.id) : [...app.elegidos, e.id]
    else if (!app.elegidos.includes(e.id)) app.elegidos = [e.id]
    tomado = { que: 'mover', x: v.x, y: v.y, sel: escena.elementos.filter((x) => app.elegidos.includes(x.id) && !x.fijo).map((x) => $state.snapshot(x)), otros: escena.elementos.filter((x) => x.on !== false && !app.elegidos.includes(x.id)).map((x) => $state.snapshot(x)), clave: uid(), lejos: false }
  }
  function mueve(v) {
    if (!tomado || v.boton !== 0) {
      const uno = activos.length === 1 && !activos[0].fijo ? activos[0] : null
      const i = uno ? g.tirador(uno, v.x, v.y, k) : null
      cursor = app.eligiendo || (v.alt && i === null) ? 'cruz' : i === 'giro' ? 'mano' : i !== null ? (uno.giro ? 'mover' : g.TIRADORES[i][2]) : tocado(v.x, v.y) ? 'mover' : ''
      return
    }
    const T = tomado, busca = (d, id) => d.escenas.find((e) => e.id === escena.id)?.elementos.find((e) => e.id === id)
    const ui = app.doc.interfaz, iman = ui.iman && !v.ctrl
    if (T.que === 'parte') return (rect = [T.x, T.y, v.x, v.y])
    if (T.que === 'mover') {
      // Un clic con pulso no debe mover nada.
      if (!T.lejos && Math.hypot(v.x - T.x, v.y - T.y) * k < 4) return
      T.lejos = true
      if (!T.sel.length) return
      const r = g.mover(T.sel, T.otros, lienzo.w, lienzo.h, v.x - T.x, v.y - T.y, iman ? ui.iman_fuerza / k : 0, { bordes: ui.iman_bordes, centro: ui.iman_centro, fuentes: ui.iman_fuentes })
      guias = r.guias
      return cambio((d) => T.sel.forEach((s) => { const e = busca(d, s.id); if (e) { e.x = Math.round(s.x + r.dx); e.y = Math.round(s.y + r.dy) } }), T.clave)
    }
    let n
    if (T.que === 'giro') {
      const [cx, cy] = g.centro(T.e); let a = (Math.atan2(v.y - cy, v.x - cx) * 180) / Math.PI + 90
      if (iman) { const p = Math.round(a / 45) * 45; if (Math.abs(a - p) < 5) a = p }
      n = { giro: Math.round(((a % 360) + 360) % 360 * 10) / 10 }
    } else if (T.que === 'recorte') n = g.recortar(T.e, app.tamanos[T.e.fuente], T.i, v.x, v.y)
    else {
      let { x, y } = v
      if (iman && !T.e.giro) { const pega = (p, n) => [...(ui.iman_bordes ? [0, n] : []), ...(ui.iman_centro ? [n / 2] : [])].find((l) => Math.abs(p - l) * k < ui.iman_fuerza) ?? p; x = pega(x, lienzo.w); y = pega(y, lienzo.h) }
      const de = g.paraEstirar(T.e, app.tamanos[T.e.fuente], T.i, v.shift)
      // El encaje va siempre: al soltar Shift a medio camino vuelve a como estaba.
      n = { ...g.estirar(de, T.i, x, y, v.shift), encaje: de.encaje, izq: de.izq, der: de.der, arr: de.arr, aba: de.aba }
    }
    for (const q of ['x', 'y', 'w', 'h']) if (q in n) n[q] = Math.round(n[q])
    cambio((d) => { const e = busca(d, T.id); if (e) Object.assign(e, n) }, T.clave)
  }
  function sube(v) {
    const T = tomado
    tomado = null; guias = []
    if (T?.que !== 'parte') return
    rect = null; app.eligiendo = false
    const p = g.parte(T.e, app.tamanos[T.e.fuente], T.x, T.y, v.x, v.y)
    if (!p) return
    const n = { ...T.e, id: uid(), giro: 0, encaje: 'dentro', nombre: `${t('Parte de')} ${fuente(T.e.fuente)?.nombre ?? ''}`, ...p }
    cambio((d) => { const l = d.escenas.find((e) => e.id === escena.id).elementos; l.splice(l.findIndex((e) => e.id === T.e.id) + 1, 0, n) })
    app.elegidos = [n.id]
    // Arriba del original no se nota: se ofrece esconder el resto.
    avisar(t('Parte creada. Arrástrala a su lugar.'), false, { texto: t('Ocultar el resto'), f: () => cambio((d) => { const o = d.escenas.find((e) => e.id === escena.id)?.elementos.find((e) => e.id === T.e.id); if (o) o.on = false }) })
  }
  $effect(() => {
    const f = (v) => {
      if (v.vista !== id || !edita) return
      if (v.que === 'baja') baja(v)
      else if (v.que === 'mueve') mueve(v)
      else if (v.que === 'sube') sube(v)
      else if (v.que === 'doble') { const e = elegido(); if (e && fuente(e.fuente)) app.panel = { clase: 'propiedades', fuente: e.fuente } }
    }
    rapidos.raton.add(f)
    return () => rapidos.raton.delete(f)
  })
</script>

<div class="vista" bind:this={caja} class:activa={app.lienzo === lienzo.id}>
  {#if !app.listo}<p>{app.caido || t('Abriendo el motor de video…')}</p>{/if}
</div>

<style>
  .vista { flex: 1; min-width: 0; min-height: 0; background: var(--hondo); display: grid; place-items: center; color: var(--tenue); }
  p { padding: 0 20px; text-align: center; }
</style>
