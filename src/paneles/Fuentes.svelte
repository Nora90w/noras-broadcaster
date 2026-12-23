<script>
  import { app, cambio, escenaVista, fuente, nombreDe } from '../nucleo/estado.svelte.js'
  import { menuAgregar, menuElemento, quitar, subir, moverEn } from '../nucleo/acciones.svelte.js'
  import { alAire, capturaDoble } from '../nucleo/documento.js'
  import { t } from '../nucleo/idioma.svelte.js'
  import Icono from '../nucleo/Icono.svelte'
  const e = $derived(escenaVista())
  // Arriba en la lista es adelante en la imagen.
  const lista = $derived([...(e?.elementos ?? [])].reverse())
  const doble = $derived(e ? capturaDoble(app.doc, [...alAire(app.doc), e.id]) : [])
  let nombrando = $state(null), llevo = null
  const nombre = (i) => i.nombre || nombreDe(i.fuente)
  function elegir(i, v) {
    if (v.ctrlKey) app.elegidos = app.elegidos.includes(i.id) ? app.elegidos.filter((x) => x !== i.id) : [...app.elegidos, i.id]
    else if (v.shiftKey && app.elegidos.length) {
      const ids = lista.map((x) => x.id), [a, b] = [ids.indexOf(app.elegidos[0]), ids.indexOf(i.id)].sort((x, y) => x - y)
      app.elegidos = ids.slice(a, b + 1)
    } else app.elegidos = [i.id]
    if (app.panel && app.panel.clase !== 'posicion' && fuente(i.fuente)) app.panel = { clase: app.panel.clase, fuente: i.fuente }
  }
  // Las partes de una misma pantalla tienen nombre propio; el resto comparte el de la fuente.
  function nombrar(i, v) { nombrando = null; v = v.trim(); if (v) cambio((d) => { const f = d.fuentes.find((x) => x.id === i.fuente); if (i.nombre || !f || d.escenas.some((x) => x.elementos.filter((q) => q.fuente === f.id).length > 1)) i.nombre = v; else f.nombre = v }) }
  const soltar = (i) => llevo && llevo !== i.id && cambio(() => moverEn(e.elementos, e.elementos.findIndex((x) => x.id === llevo), e.elementos.findIndex((x) => x.id === i.id)))
  const abrir = (i) => (app.panel = fuente(i.fuente) ? { clase: 'propiedades', fuente: i.fuente } : { clase: 'posicion' })
</script>

<div class="lista" role="listbox" aria-label={t('Fuentes')} aria-multiselectable="true">
  {#each lista as i (i.id)}
    <div class="uno" class:si={app.elegidos.includes(i.id)} class:off={i.on === false} role="option" tabindex="0" aria-selected={app.elegidos.includes(i.id)} draggable={nombrando !== i.id}
      ondragstart={() => (llevo = i.id)} ondragover={(v) => v.preventDefault()} ondrop={() => soltar(i)}
      onclick={(v) => elegir(i, v)} onkeydown={(v) => { if (v.target === v.currentTarget && (v.key === 'Enter' || v.key === ' ')) { v.preventDefault(); elegir(i, v) } }} ondblclick={() => abrir(i)}
      oncontextmenu={(v) => { v.preventDefault(); if (!app.elegidos.includes(i.id)) app.elegidos = [i.id]; menuElemento() }}>
      {#if nombrando === i.id}
        <!-- svelte-ignore a11y_autofocus -->
        <input type="text" autofocus value={nombre(i)} aria-label={t('Nombre')} onblur={(v) => nombrar(i, v.target.value)} onkeydown={(v) => { v.stopPropagation(); if (v.key === 'Enter') v.target.blur() }} />
      {:else}<span class="corta crece">{nombre(i)}</span>{/if}
      <button class="icono" title={i.on === false ? t('Mostrar') : t('Ocultar')} aria-label={i.on === false ? t('Mostrar') : t('Ocultar')} onclick={(v) => { v.stopPropagation(); cambio(() => (i.on = i.on === false)) }}><Icono n={i.on === false ? 'ciego' : 'ojo'} t={14} /></button>
      <button class="icono" title={i.fijo ? t('Desbloquear') : t('Bloquear')} aria-label={i.fijo ? t('Desbloquear') : t('Bloquear')} onclick={(v) => { v.stopPropagation(); cambio(() => (i.fijo = !i.fijo)) }}><Icono n={i.fijo ? 'llave' : 'abierto'} t={14} /></button>
    </div>
  {:else}
    <p class="tenue vacio">{t('Esta escena está vacía. Agrega tu pantalla, un juego, la cámara o una imagen.')}</p>
  {/each}
  {#if doble.length}<p class="aviso vacio">{t('Estás capturando la pantalla y el juego a la vez. Eso puede dar tirones en el juego. Si no la necesitas, oculta: {0}.', doble.map((f) => f.nombre).join(', '))}</p>{/if}
</div>
<div class="pie">
  <button class="icono" title={t('Agregar fuente')} aria-label={t('Agregar fuente')} disabled={!app.listo} onclick={menuAgregar}><Icono n="mas" /></button>
  <button class="icono" title={t('Quitar fuente')} aria-label={t('Quitar fuente')} disabled={!app.elegidos.length} onclick={quitar}><Icono n="menos" /></button>
  <button class="icono" title={t('Subir')} aria-label={t('Subir')} disabled={!app.elegidos.length} onclick={() => subir(1)}><Icono n="arriba" /></button>
  <button class="icono" title={t('Bajar')} aria-label={t('Bajar')} disabled={!app.elegidos.length} onclick={() => subir(-1)}><Icono n="abajo" /></button>
  <button class="icono" title={t('Cambiar nombre')} aria-label={t('Cambiar nombre')} disabled={app.elegidos.length !== 1} onclick={() => (nombrando = app.elegidos[0])}>Aa</button>
  <button class="icono" title={t('Más opciones')} aria-label={t('Más opciones')} disabled={!app.elegidos.length} onclick={menuElemento}><Icono n="puntos" /></button>
</div>

<style>
  .uno { display: flex; align-items: center; gap: 2px; border-radius: 4px; padding: 1px 4px 1px 8px; }
  .uno:hover { background: var(--alza); }
  .si { background: var(--alza); color: var(--claro); }
  .off > span { opacity: .5; }
  .vacio { padding: 8px; } .aviso { color: var(--aviso); }
</style>
