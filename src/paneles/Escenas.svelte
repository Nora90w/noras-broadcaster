<script>
  import { app, cambio, escenasDe, escenaDe, lienzoActual, irA } from '../nucleo/estado.svelte.js'
  import { agregarEscena, duplicarEscena, quitarEscena, moverEn, menu } from '../nucleo/acciones.svelte.js'
  import { t } from '../nucleo/idioma.svelte.js'
  import Icono from '../nucleo/Icono.svelte'
  const l = $derived(lienzoActual())
  const lista = $derived(escenasDe(l.id).filter((e) => !e.esGrupo))
  const vista = $derived(escenaDe(l))
  let nombrando = $state(null), llevo = null
  function opciones(e) {
    const otras = app.doc.lienzos.filter((x) => x.id !== e.lienzo)
    menu([
      { text: t('Cambiar nombre'), f: () => (nombrando = e.id) }, { text: t('Duplicar'), f: () => duplicarEscena(e) },
      ...otras.map((o) => ({ text: t('Vincular en {0}', o.nombre), items: [
        { text: t('Ninguna'), checked: !escenasDe(o.id).some((x) => x.grupo && x.grupo === e.grupo), f: () => cambio((d) => d.escenas.filter((x) => x.lienzo === o.id && x.grupo === e.grupo).forEach((x) => (x.grupo = ''))) },
        ...escenasDe(o.id).map((x) => ({ text: x.nombre, checked: !!x.grupo && x.grupo === e.grupo, f: () => cambio((d) => { const g = e.grupo || e.id; d.escenas.filter((y) => y.lienzo === o.id && y.grupo === g).forEach((y) => (y.grupo = '')); d.escenas.find((y) => y.id === e.id).grupo = d.escenas.find((y) => y.id === x.id).grupo = g }) })),
      ] })),
      '-', { text: t('Quitar'), enabled: lista.length > 1, f: () => quitarEscena(e) },
    ])
  }
  function nombrar(e, v) { nombrando = null; if (v.trim() && v !== e.nombre) cambio(() => (e.nombre = v.trim())) }
  function soltar(e) {
    if (!llevo || llevo === e.id) return
    cambio((d) => moverEn(d.escenas, d.escenas.findIndex((x) => x.id === llevo), d.escenas.findIndex((x) => x.id === e.id)))
  }
</script>

<div class="lista" role="listbox" aria-label={t('Escenas')}>
  {#each lista as e (e.id)}
    {#if nombrando === e.id}
      <!-- svelte-ignore a11y_autofocus -->
      <input type="text" autofocus value={e.nombre} aria-label={t('Nombre')} onblur={(v) => nombrar(e, v.target.value)} onkeydown={(v) => { if (v.key === 'Enter') v.target.blur(); if (v.key === 'Escape') { v.target.value = e.nombre; v.target.blur() } }} />
    {:else}
      <button class="uno" role="option" aria-selected={e.id === vista?.id} class:vista={e.id === vista?.id} class:vivo={app.doc.interfaz.estudio && e.id === l.escena} draggable="true"
        ondragstart={() => (llevo = e.id)} ondragover={(v) => v.preventDefault()} ondrop={() => soltar(e)}
        onclick={() => irA(e.id)} ondblclick={() => (nombrando = e.id)} oncontextmenu={(v) => { v.preventDefault(); opciones(e) }}>
        <span class="corta crece">{e.nombre}</span>
        {#if e.grupo && app.doc.escenas.some((x) => x.id !== e.id && x.grupo === e.grupo)}<span class="tenue" title={t('Cambia junto con la del otro lienzo')}><Icono n="vinculo" t={13} /></span>{/if}
      </button>
    {/if}
  {/each}
</div>
<div class="pie">
  <button class="icono" title={t('Agregar escena')} aria-label={t('Agregar escena')} onclick={() => agregarEscena()}><Icono n="mas" /></button>
  <button class="icono" title={t('Quitar escena')} aria-label={t('Quitar escena')} disabled={lista.length < 2} onclick={() => quitarEscena(vista)}><Icono n="menos" /></button>
  <button class="icono" title={t('Más opciones')} aria-label={t('Más opciones')} onclick={() => opciones(vista)}><Icono n="puntos" /></button>
</div>

<style>
  .uno { display: flex; align-items: center; gap: 6px; width: 100%; text-align: left; background: none; border-radius: 4px; padding: 5px 8px; }
  .uno:hover { background: var(--alza); border-color: transparent !important; }
  .vista { background: var(--alza); color: var(--claro); font-weight: 600; }
  .vivo { box-shadow: inset 3px 0 var(--vivo); }
</style>
