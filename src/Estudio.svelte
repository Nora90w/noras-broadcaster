<script>
  import { onMount } from 'svelte'
  import { app, abrir, retraducir, ajuste, cambio, accion, avisar, cerrarAviso, deshacer, rehacer, enMarcha, pasarAlAire, lienzoActual, irA, escenasDe, motor } from './nucleo/estado.svelte.js'
  import { preparar, acomodar, quitar, duplicar, copiar, pegar, empujar, menu, elegido } from './nucleo/acciones.svelte.js'
  import { idioma, t } from './nucleo/idioma.svelte.js'
  import { MENUS, conObs, completa, ofrecer, actualizar } from './nucleo/menus.js'
  import { minutos } from './nucleo/documento.js'
  import { traerViejos } from './nucleo/juegos.svelte.js'
  import Icono from './nucleo/Icono.svelte'
  import Pregunta from './paneles/Pregunta.svelte'
  import Vista from './paneles/Vista.svelte'
  import Escenas from './paneles/Escenas.svelte'
  import Fuentes from './paneles/Fuentes.svelte'
  import Mezclador from './paneles/Mezclador.svelte'
  import Destinos from './paneles/Destinos.svelte'
  import Controles from './paneles/Controles.svelte'
  import Propiedades from './paneles/Propiedades.svelte'
  import Chat from './paneles/Chat.svelte'
  import Actividad from './paneles/Actividad.svelte'
  import Botones from './paneles/Botones.svelte'
  import Estadisticas from './paneles/Estadisticas.svelte'
  const { invoke } = window.__TAURI__.core
  const { listen } = window.__TAURI__.event

  // El chat y la edición necesitan más alto que los demás para leerse bien.
  const ancho = (id) => ui.anchos[id] ?? { chat: 2, propiedades: 3, actividad: app.creando ? 3 : app.social.encuesta || app.social.sorteo ? 2 : 1 }[id] ?? 1
  // Sin nada elegido, la edición deja su lugar al chat.
  const vacio = (id, lado) => id === 'propiedades' && lado !== 'abajo' && !app.panel && !elegido()
  const PANELES = { escenas: ['Escenas', Escenas], fuentes: ['Fuentes', Fuentes], mezclador: ['Mezclador', Mezclador], destinos: ['Destinos', Destinos], controles: ['Controles', Controles], propiedades: ['Edición', Propiedades], estadisticas: ['Rendimiento', Estadisticas], chat: ['Chat', Chat], actividad: ['Actividad', Actividad], botones: ['Botones', Botones] }
  let error = $state(''), ahora = $state(Date.now())
  const ui = $derived(app.doc?.interfaz)
  const activos = $derived(app.doc?.lienzos.filter((l) => l.on !== false) ?? [])
  const actual = $derived(app.doc && lienzoActual())

  onMount(async () => {
    try { await abrir() } catch (e) { error = String(e); return }
    traerViejos()
    // Al abrir y cada seis horas, sin molestar durante un directo o una grabación.
    const busca = () => ui.buscar_version && !enMarcha('') && app.bajando === null && ofrecer(true).catch(() => {})
    busca(); setInterval(busca, 6 * 3600 * 1000)
    if (ui.ver_estadisticas && oculto('estadisticas')) verPanel('estadisticas', true)
  })
  let listoYa = false
  $effect(() => { if (app.listo && app.doc && !listoYa) { listoYa = true; preparar() } })
  $effect(() => { if (app.doc) { Object.keys(app.tamanos).length; JSON.stringify(app.tamanos); acomodar() } })
  $effect(() => { if (ui) idioma(ui.idioma).then(retraducir) })
  $effect(() => { if (ui) { document.documentElement.dataset.tema = ui.tema; document.documentElement.style.zoom = ui.escala; medidas() } })
  $effect(() => { if (ui) invoke('esconder', { on: ui.esconder }) })
  $effect(() => { if (ui) invoke('modo_ventana', { completa: app.completa, encima: ui.encima }).then(medidas, () => {}) })
  $effect(() => {
    if (!app.doc) return
    const l = Object.entries(app.doc.atajos).filter(([, k]) => k).map(([a, k]) => { const [n, x] = a.split(':'); return [k, n, x ? (n === 'escena' ? { escena: x } : n === 'macro' ? { id: x } : { fuente: x }) : {}] })
    invoke('atajos', { lista: l }).then((m) => m.length && avisar(t('Otro programa ya usa estos atajos: {0}', m.join(', ')), true))
  })
  $effect(() => { if (enMarcha('')) { const i = setInterval(() => (ahora = Date.now()), 1000); return () => clearInterval(i) } })
  listen('actualizando', (e) => (app.bajando = e.payload ?? 0))
  const medidas = () => requestAnimationFrame(() => dispatchEvent(new Event('nora-medidas')))

  const vivoDesde = $derived(Math.min(...Object.values(app.salidas).filter((s) => s.desde).map((s) => s.desde)))
  // Con retraso, el público todavía no ve nada: no se dice que está en vivo.
  const directos = $derived((app.datos.salidas ?? []).filter((s) => s.salida.startsWith('directo:') && app.salidas[s.salida]))
  const saleEn = $derived(directos.length && directos.every((s) => s.faltan > 0 && app.salidas[s.salida].estado === 'conectando') ? Math.min(...directos.map((s) => s.faltan)) : 0)
  const reloj = (ms) => { const s = Math.max(0, Math.floor(ms / 1000)); return [s / 3600, (s / 60) % 60, s % 60].map((x) => String(Math.floor(x)).padStart(2, '0')).join(':') }

  // ---- Bordes que se arrastran para agrandar o achicar
  function borde(ev, lado, signo) {
    const v = lado === 'abajo', x0 = v ? ev.clientY : ev.clientX, m0 = ui.medidas[lado]
    ev.target.setPointerCapture(ev.pointerId)
    const z = ui.escala
    ev.target.onpointermove = (e) => { ajuste((d) => (d.interfaz.medidas[lado] = Math.round(Math.max(v ? 130 : 190, Math.min((v ? innerHeight : innerWidth) / z * 0.7, m0 + (signo * ((v ? e.clientY : e.clientX) - x0)) / z))))); medidas() }
    ev.target.onpointerup = () => (ev.target.onpointermove = null)
  }
  function entre(ev, a, b, vertical) {
    const A = ev.target.previousElementSibling, B = ev.target.nextElementSibling, k = vertical ? 'offsetHeight' : 'offsetWidth'
    const x0 = vertical ? ev.clientY : ev.clientX, wa = A[k], wb = B[k], suma = ancho(a) + ancho(b)
    ev.target.setPointerCapture(ev.pointerId)
    ev.target.onpointermove = (e) => { const d = ((vertical ? e.clientY : e.clientX) - x0) / ui.escala, w = Math.max(90, Math.min(wa + wb - 90, wa + d)); ajuste((q) => { q.interfaz.anchos[a] = (suma * w) / (wa + wb); q.interfaz.anchos[b] = suma - q.interfaz.anchos[a] }) }
    ev.target.onpointerup = () => (ev.target.onpointermove = null)
  }
  // ---- Paneles que se sueltan en otro lado
  let llevo = $state(null)
  function soltar(ev, lado, antes) {
    ev.preventDefault(); ev.stopPropagation()
    if (!llevo || llevo === antes) return (llevo = null)
    ajuste((d) => { const p = d.interfaz.paneles; for (const k in p) p[k] = p[k].filter((x) => x !== llevo); const i = antes ? p[lado].indexOf(antes) : -1; i < 0 ? p[lado].push(llevo) : p[lado].splice(i, 0, llevo) })
    llevo = null; medidas()
  }
  function verPanel(id, si) { ajuste((d) => { const p = d.interfaz.paneles; for (const k in p) p[k] = p[k].filter((x) => x !== id); p[si ? (id === 'propiedades' || id === 'chat' ? 'derecha' : 'abajo') : 'ocultos'].push(id) }); medidas() }
  const oculto = (id) => ui.paneles.ocultos.includes(id) || !['izquierda', 'abajo', 'derecha'].some((k) => ui.paneles[k].includes(id))
  // Abrir propiedades muestra su panel aunque estuviera escondido.
  $effect(() => { if (app.panel && ui && oculto('propiedades')) verPanel('propiedades', true) })

  const barra = MENUS({ lista: Object.entries(PANELES).map(([id, [n]]) => [id, n]), oculto, poner: verPanel })
  async function desplegar(ev, i) {
    const r = ev.currentTarget.getBoundingClientRect(), l = barra[i][1]()
    menu(barra[i][0] === 'Colección de escenas' ? await conObs(l) : l, { x: r.left, y: r.bottom })
  }
  function menuVer() {
    menu([
      ...Object.entries(PANELES).filter(([, x]) => x[1]).map(([id, [n]]) => ({ text: t(n), checked: !oculto(id), f: () => verPanel(id, oculto(id)) })),
      '-',
      { text: t('Imán al mover'), checked: ui.iman, f: () => ajuste((d) => (d.interfaz.iman = !d.interfaz.iman)) },
      { text: t('Zonas seguras'), checked: ui.guias, f: () => ajuste((d) => (d.interfaz.guias = !d.interfaz.guias)) },
    ])
  }
  function alternarLienzo(l) {
    if (l.on !== false && activos.length === 1) return
    if (enMarcha('')) return avisar(t('Detén la transmisión y la grabación para cambiar los lienzos.'))
    ajuste(() => (l.on = l.on === false))
    app.lienzo = l.on ? l.id : app.doc.lienzos.find((x) => x.on !== false).id
    medidas()
  }
  function tecla(e) {
    if (e.target.closest('input:not([type=checkbox],[type=range]), textarea, select')) return
    const c = e.ctrlKey || e.metaKey, k = e.key.toLowerCase(), paso = e.shiftKey ? 10 : 1
    const h = c && k === 'z' && !e.shiftKey ? deshacer : c && (k === 'y' || (k === 'z' && e.shiftKey)) ? rehacer : c && k === 'c' ? copiar : c && k === 'v' ? pegar : c && k === 'd' ? duplicar
      : k === 'f11' ? completa : k === 'delete' ? quitar : k === 'escape' ? () => { app.eligiendo = false; app.elegidos = []; app.panel = null; app.pagina = null }
      : app.elegidos.length && !e.target.closest('input') && { arrowleft: () => empujar(-paso, 0), arrowright: () => empujar(paso, 0), arrowup: () => empujar(0, -paso), arrowdown: () => empujar(0, paso) }[k]
    if (h) { e.preventDefault(); h() }
  }
  // La página de ajustes tapa la vista previa, que es una ventana aparte: hay que esconderla.
  $effect(() => { app.tapada = app.pagina || app.pregunta ? 1 : 0 })
</script>

<svelte:window onkeydown={tecla} oncontextmenu={(e) => { if (!e.target.closest('input, textarea')) e.preventDefault() }} />

{#snippet panel(id, lado)}
  {@const [nombre, C] = PANELES[id]}
  <section class="panel" class:corto={vacio(id, lado)} style:flex-grow={ancho(id)} role="region" aria-label={t(nombre)} ondragover={(e) => llevo && e.preventDefault()} ondrop={(e) => soltar(e, lado, id)}>
    <!-- svelte-ignore a11y_no_static_element_interactions -->
    <header draggable={!ui.fijos} class:quieto={ui.fijos} ondragstart={(e) => { llevo = id; e.dataTransfer.effectAllowed = 'move'; e.dataTransfer.setData('text', id) }} ondragend={() => (llevo = null)}><span class="crece">{t(nombre)}</span>
      <button class="icono" title={t('Esconder panel')} aria-label={t('Esconder panel')} onclick={() => verPanel(id, false)}><Icono n="cerrar" t={12} /></button></header>
    <C />
  </section>
{/snippet}
{#snippet grupo(lado)}
  {@const l = ui.paneles[lado].filter((id) => PANELES[id]?.[1])}
  {#each l as id, i (id)}
    {#if i}<!-- svelte-ignore a11y_no_static_element_interactions --><div class="entre" onpointerdown={(e) => entre(e, l[i - 1], id, lado !== 'abajo')}></div>{/if}
    {@render panel(id, lado)}
  {/each}
{/snippet}

{#if error}<p class="cargando mal">{error}</p>
{:else if app.doc}
  <div class="todo">
    <div class="menus" role="menubar" aria-label={t('Menú')}>{#each barra as [n], i}<button role="menuitem" aria-haspopup="menu" onclick={(e) => desplegar(e, i)}>{t(n)}</button>{/each}<span class="crece"></span><small class="corta" title={t('Perfil y colección en uso')}>{app.doc.perfil} · {app.doc.coleccion}</small></div>
    <div class="barra">
      <img src="/n.png" alt="" width="24" height="24" />
      <div class="fila lienzos" role="group" aria-label={t('Lienzos')}>
        {#each app.doc.lienzos as l (l.id)}<button aria-pressed={l.on !== false} title={l.on === false ? t('Encender {0} ({1}×{2})', l.nombre, l.w, l.h) : `${l.w}×${l.h}`} onclick={() => alternarLienzo(l)}>{l.nombre}</button>{/each}
      </div>
      <button class="icono" title={t('Deshacer')} aria-label={t('Deshacer')} disabled={!app.deshacer} onclick={deshacer}><Icono n="deshacer" /></button>
      <button class="icono" title={t('Rehacer')} aria-label={t('Rehacer')} disabled={!app.rehacer} onclick={rehacer}><Icono n="rehacer" /></button>
      <button class="icono" class:si={app.eligiendo} title={t('Elegir una parte de la pantalla. También sirve Alt y arrastrar.')} aria-label={t('Elegir una parte')} onclick={() => (app.eligiendo = !app.eligiendo)}><Icono n="recorte" /></button>
      <button class="icono" title={t('Paneles y guías')} aria-label={t('Paneles y guías')} onclick={menuVer}><Icono n="ojo" /></button>
      <span class="crece"></span>
      {#if app.nueva}<button class="principal" disabled={app.bajando !== null || enMarcha('')} title={enMarcha('') ? t('Detén la transmisión o la grabación antes de actualizar.') : app.nueva.notas} onclick={actualizar}>{app.bajando !== null ? t('Descargando {0} %', Math.round(app.bajando * 100)) : t('Actualizar a la {0}', app.nueva.version)}</button>{/if}
      {#if app.convirtiendo.length}<span class="tenue">{t('Creando {0}…', app.convirtiendo.join(', '))}</span>{/if}
      {#if saleEn}<span class="marca">{t('SALE EN {0}', minutos(saleEn))}</span>{:else if enMarcha('directo:')}<span class="marca vivo">{t('EN VIVO')}</span>{/if}
      {#if enMarcha('grabar:')}<span class="marca graba">REC</span>{/if}
      {#if vivoDesde !== Infinity}<span class="cifra">{reloj(ahora - vivoDesde)}</span>{/if}
      <span class="cifra tenue" title={t('Uso del motor de video')}>{t('motor')} {(app.datos.cpu ?? 0).toFixed(1)} % CPU · {Math.round(app.datos.fps ?? 0)} fps</span>
      <button class="icono" title={t('Ajustes')} aria-label={t('Ajustes')} onclick={() => (app.pagina = 'general')}><Icono n="ajustes" t={18} /></button>
    </div>

    {#if app.caido}<div class="cinta" role="alert">{app.caido}</div>{/if}
    <div class="medio">
      {#if ui.paneles.izquierda.length || llevo}
        <div class="lado" class:destino={llevo} style:width="{ui.paneles.izquierda.length ? ui.medidas.izquierda : 70}px" role="group" ondragover={(e) => llevo && e.preventDefault()} ondrop={(e) => soltar(e, 'izquierda')}>{@render grupo('izquierda')}</div>
        <!-- svelte-ignore a11y_no_static_element_interactions --><div class="corre" onpointerdown={(e) => borde(e, 'izquierda', 1)}></div>
      {/if}
      <div class="centro">
        <div class="vistas">
          {#if ui.estudio}
            {#key actual.id}
              <div class="hoja"><small>{t('Previa')}</small><Vista lienzo={actual} modo="previa" /></div>
              <div class="pasar"><button class="principal" onclick={pasarAlAire}>{t('Pasar al aire')}</button></div>
              <div class="hoja"><small class="rojo">{t('En el aire')}</small><Vista lienzo={actual} modo="programa" /></div>
            {/key}
          {:else}
            {#each activos as l (l.id)}<div class="hoja" style:flex-grow={l.w / l.h}>{#if activos.length > 1}<small class:sel={app.lienzo === l.id}>{l.nombre}</small>{/if}<Vista lienzo={l} /></div>{/each}
          {/if}
        </div>
      </div>
      {#if ui.paneles.derecha.length || llevo}
        <!-- svelte-ignore a11y_no_static_element_interactions --><div class="corre" onpointerdown={(e) => borde(e, 'derecha', -1)}></div>
        <div class="lado" class:destino={llevo} style:width="{ui.paneles.derecha.length ? ui.medidas.derecha : 70}px" role="group" ondragover={(e) => llevo && e.preventDefault()} ondrop={(e) => soltar(e, 'derecha')}>{@render grupo('derecha')}</div>
      {/if}
    </div>
    <!-- svelte-ignore a11y_no_static_element_interactions --><div class="corre horiz" onpointerdown={(e) => borde(e, 'abajo', -1)}></div>
    <div class="abajo" class:destino={llevo} style:height="{ui.paneles.abajo.length ? ui.medidas.abajo : 40}px" role="group" ondragover={(e) => llevo && e.preventDefault()} ondrop={(e) => soltar(e, 'abajo')}>{@render grupo('abajo')}</div>

    {#if app.avisos.length}
      <div class="avisos" role="status">{#each app.avisos as a (a.id)}<div class:mal={a.mal}><span>{a.texto}</span>{#if a.accion}<button onclick={() => { a.accion.f(); cerrarAviso(a.id) }}>{a.accion.texto}</button>{/if}<button class="icono" aria-label={t('Cerrar')} onclick={() => cerrarAviso(a.id)}><Icono n="cerrar" t={13} /></button></div>{/each}</div>
    {/if}
    {#if app.pagina}{#await import('./Ajustes.svelte') then { default: A }}<A />{/await}{/if}
    {#if app.pregunta}{#key app.pregunta}<Pregunta />{/key}{/if}
  </div>
{:else}<p class="cargando tenue">Nora's Broadcaster</p>{/if}

<style>
  .todo { display: flex; flex-direction: column; height: 100%; position: relative; }
  .cargando { display: grid; place-content: center; height: 100%; }
  .barra { display: flex; align-items: center; gap: 8px; padding: 6px 10px; background: var(--panel); }
  .menus { display: flex; align-items: center; padding: 2px 10px 0 4px; background: var(--panel); min-width: 0; } .menus button { background: none; padding: 3px 9px; white-space: nowrap; } .menus button:hover { background: var(--alza); border-color: transparent; } .menus small { color: var(--tenue); }
  .lienzos { gap: 3px; margin: 0 8px; }
  .lienzos button { background: none; color: var(--tenue); padding: 4px 10px; }
  .lienzos button[aria-pressed='true'] { background: var(--alza); color: var(--claro); }
  .marca { font-weight: 700; font-size: 11.5px; padding: 2px 7px; border-radius: 4px; color: #fff; background: var(--vivo); }
  .graba { background: none; color: var(--vivo); box-shadow: inset 0 0 0 1.5px var(--vivo); }
  .cinta { padding: 7px 12px; background: var(--aviso); color: #1d1400; }
  .medio { flex: 1; display: flex; min-height: 120px; }
  .centro { flex: 1; display: flex; min-width: 0; background: var(--hondo); }
  .vistas { flex: 1; display: flex; gap: 4px; min-width: 0; }
  .hoja { flex: 1 1 0; display: flex; flex-direction: column; min-width: 0; }
  .hoja small { padding: 4px 10px 0; color: var(--tenue); }
  .hoja .sel { color: var(--claro); } .hoja .rojo { color: var(--vivo); }
  .pasar { display: grid; place-content: center; padding: 0 4px; }
  .lado { display: flex; flex-direction: column; flex: none; min-height: 0; background: var(--panel); }
  .abajo { display: flex; flex: none; background: var(--panel); }
  .panel { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; min-height: 0; overflow: hidden; }
  .corto { flex: 0 0 auto !important; }
  .panel header { display: flex; align-items: center; padding: 5px 6px 4px 10px; font-weight: 600; cursor: grab; }
  .panel header.quieto { cursor: default; }
  .panel header button { opacity: 0; } .panel header:hover button, .panel header button:focus-visible { opacity: 1; }
  .panel :global(.lista) { flex: 1; overflow: auto; padding: 0 5px; min-height: 0; }
  .panel :global(.pie) { display: flex; gap: 2px; padding: 4px 6px 5px; }
  .corre { flex: none; width: 5px; cursor: ew-resize; background: var(--fondo); touch-action: none; }
  .corre.horiz { width: auto; height: 5px; cursor: ns-resize; }
  .entre { flex: none; background: var(--fondo); touch-action: none; }
  .abajo > .entre { width: 4px; cursor: ew-resize; } .lado > .entre { height: 4px; cursor: ns-resize; }
  .corre:hover, .entre:hover { background: var(--verde); }
  .destino { outline: 2px dashed var(--verde); outline-offset: -3px; }
  .avisos { position: absolute; left: 50%; translate: -50% 0; bottom: 8px; display: grid; gap: 6px; max-width: min(720px, 92%); z-index: 5; }
  .avisos > div { display: flex; align-items: center; gap: 10px; padding: 8px 8px 8px 14px; border-radius: 7px; background: var(--alza); box-shadow: 0 4px 18px #0008; color: var(--texto); }
  .avisos > .mal { background: #4a1616; color: #ffe9e9; }
  .avisos span { flex: 1; overflow-wrap: anywhere; white-space: pre-line; user-select: text; }
</style>
