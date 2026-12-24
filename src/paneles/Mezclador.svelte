<script>
  import { app, cambio, rapidos, tieneSonido } from '../nucleo/estado.svelte.js'
  import { agregarFuente, menu, renombrar } from '../nucleo/acciones.svelte.js'
  import { TIPO } from '../nucleo/documento.js'
  import { t } from '../nucleo/idioma.svelte.js'
  import Icono from '../nucleo/Icono.svelte'
  // Suena lo general y lo que está puesto en alguna escena que se transmite.
  const vivas = $derived.by(() => {
    const v = new Set(), ver = (id) => { const e = app.doc.escenas.find((x) => x.id === id); e?.elementos.forEach((i) => { if (i.on !== false && !v.has(i.fuente)) { v.add(i.fuente); ver(i.fuente) } }) }
    app.doc.lienzos.forEach((l) => l.on !== false && ver(l.escena))
    return v
  })
  const lista = $derived(app.doc.fuentes.filter((f) => tieneSonido(f) && (f.global || vivas.has(f.id))))
  // Escala de decibelios: el recorrido de la barra se parece a lo que se oye.
  const aBarra = (v) => (v <= 0 ? 0 : Math.max(0, 1 + (20 * Math.log10(v)) / 60)), aVolumen = (b) => (b <= 0 ? 0 : 10 ** (((b - 1) * 60) / 20))
  const db = (v) => (v <= 0 ? '−∞' : (20 * Math.log10(v)).toFixed(1).replace('-', '−')) + ' dB'
  const barras = {}, nivel = {}
  $effect(() => {
    // Los medidores se dibujan directo, 15 veces por segundo, sin volver a armar el panel.
    const f = (m) => { for (const id in m) nivel[id] = m[id]; for (const id in nivel) if (barras[id]) barras[id].style.transform = `scaleX(${1 - Math.max(0, Math.min(1, 1 + nivel[id] / 60))})` }
    rapidos.medidores.add(f)
    return () => rapidos.medidores.delete(f)
  })
  function opciones(f) {
    const a = f.audio, poner = (o) => cambio(() => Object.assign(f.audio, o))
    menu([
      { text: t('Propiedades'), f: () => (app.panel = { clase: 'propiedades', fuente: f.id }) },
      { text: t('Filtros'), f: () => (app.panel = { clase: 'filtros', fuente: f.id }) },
      { text: t('Balance, retraso y pistas'), f: () => (app.panel = { clase: 'audio', fuente: f.id }) },
      { text: t('Cambiar nombre'), f: () => (app.nombrando = f.id) },
      '-',
      ...[[0, 'No escucharlo'], [1, 'Escucharlo solo yo'], [2, 'Escucharlo y transmitirlo']].map(([v, n]) => ({ text: t(n), checked: (a.escuchar ?? 0) === v, f: () => poner({ escuchar: v }) })),
      '-',
      { text: t('Volumen original (0 dB)'), f: () => poner({ volumen: 1 }) },
      { text: t('Quitar'), f: () => cambio((d) => { d.fuentes = d.fuentes.filter((x) => x.id !== f.id); d.escenas.forEach((e) => (e.elementos = e.elementos.filter((i) => i.fuente !== f.id))) }) },
    ])
  }
</script>

<div class="lista">
  {#each lista as f (f.id)}
    <div class="canal" class:mudo={f.audio.mudo} role="group" aria-label={f.nombre} oncontextmenu={(v) => { v.preventDefault(); opciones(f) }}>
      <div class="fila">{#if app.nombrando === f.id}
        <!-- svelte-ignore a11y_autofocus -->
        <input class="crece" type="text" autofocus value={f.nombre} aria-label={t('Nombre')} onblur={(v) => { app.nombrando = null; renombrar(null, f, v.target.value) }} onkeydown={(v) => { v.stopPropagation(); if (v.key === 'Enter') v.target.blur() }} />
      {:else}<span class="corta crece" role="presentation" ondblclick={() => (app.nombrando = f.id)}>{f.nombre}</span>{/if}{#if f.audio.escuchar}<span class="tenue" title={t('Lo estás escuchando')}><Icono n="oreja" t={13} /></span>{/if}<span class="tenue cifra">{db(f.audio.volumen)}</span></div>
      <div class="medidor"><i bind:this={barras[f.id]}></i></div>
      <div class="fila">
        <button class="icono" title={f.audio.mudo ? t('Activar sonido') : t('Silenciar')} aria-label={f.audio.mudo ? t('Activar sonido') : t('Silenciar')} aria-pressed={!!f.audio.mudo} onclick={() => cambio(() => (f.audio.mudo = !f.audio.mudo))}><Icono n={f.audio.mudo ? 'mudo' : 'sonido'} /></button>
        <input type="range" min="0" max="1.1" step="0.005" value={aBarra(f.audio.volumen)} aria-label={t('Volumen de {0}', f.nombre)} oninput={(v) => cambio(() => (f.audio.volumen = +aVolumen(+v.target.value).toFixed(4)), 'vol' + f.id)} ondblclick={() => cambio(() => (f.audio.volumen = 1))} />
        <button class="icono" title={t('Más opciones')} aria-label={t('Más opciones')} onclick={() => opciones(f)}><Icono n="puntos" /></button>
      </div>
    </div>
  {:else}<p class="tenue vacio">{t('Agrega el sonido del PC o un micrófono.')}</p>{/each}
</div>
<div class="pie">
  <button class="icono" title={t('Agregar sonido')} aria-label={t('Agregar sonido')} disabled={!app.listo} onclick={() => menu([
    { text: t('Sonido del PC'), f: () => agregarFuente(TIPO.pc(app.sistema), { device_id: 'default' }, t('Sonido del PC')) },
    { text: t('Micrófono'), f: () => agregarFuente(TIPO.mic(app.sistema), { device_id: 'default' }, t('Micrófono')) },
    ...app.tipos.fuentes.filter((x) => x.sonido && !x.imagen && ![TIPO.pc(app.sistema), TIPO.mic(app.sistema)].includes(x.tipo)).map((x) => ({ text: x.nombre, f: () => agregarFuente(x.tipo) })),
  ])}><Icono n="mas" /></button>
</div>

<style>
  .canal { padding: 6px 8px 4px; display: grid; gap: 4px; }
  .canal + .canal { border-top: 1px solid var(--linea); }
  .mudo > .fila:first-child, .mudo .medidor { opacity: .45; }
  .medidor { height: 6px; border-radius: 3px; overflow: hidden; background: linear-gradient(90deg, #13b54a 0 70%, #d9a520 70% 88%, #e04343 88%); position: relative; }
  .medidor i { position: absolute; inset: 0; background: var(--hondo); transform-origin: right; }
  .vacio { padding: 8px; }
</style>
