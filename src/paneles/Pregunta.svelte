<script>
  // Una pregunta corta: un nombre, una opción o un sí o no.
  import { app } from '../nucleo/estado.svelte.js'
  import { t } from '../nucleo/idioma.svelte.js'
  const p = app.pregunta
  let valor = $state(p.valor ?? ''), error = $state('')
  const cerrar = () => (app.pregunta = null)
  function aceptar(e) { e.preventDefault(); const r = p.f(valor); if (typeof r === 'string') error = r; else if (app.pregunta === p || app.pregunta?.f === p.f) cerrar() }
  const enfocar = (n, si = true) => { if (si) { n.focus(); n.select?.() } }
</script>

<!-- svelte-ignore a11y_no_noninteractive_element_interactions -->
<div class="fondo" role="dialog" aria-modal="true" aria-label={p.titulo} tabindex="-1" onkeydown={(e) => { e.stopPropagation(); if (e.key === 'Escape') cerrar() }}>
  <form onsubmit={aceptar}>
    <h2>{p.titulo}</h2>
    {#if p.opciones}<select aria-label={p.titulo} bind:value={valor} use:enfocar>{#each p.opciones as o}<option value={o}>{o.toUpperCase()}</option>{/each}</select>
    {:else if p.valor !== undefined}<input type="text" aria-label={t('Nombre')} bind:value={valor} use:enfocar />{/if}
    {#if error}<p class="mal">{error}</p>{/if}
    <div class="fila fin"><button type="button" onclick={cerrar} use:enfocar={p.valor === undefined}>{t('Cancelar')}</button><button class="principal">{p.si ?? t('Aceptar')}</button></div>
  </form>
</div>

<style>
  .fondo { position: absolute; inset: 0; display: grid; place-items: center; background: #0009; z-index: 6; }
  form { width: min(400px, 90%); display: grid; gap: 14px; padding: 18px; border-radius: 8px; background: var(--panel); }
  .fin { justify-content: flex-end; } .mal { color: var(--mal); margin: 0; }
</style>
