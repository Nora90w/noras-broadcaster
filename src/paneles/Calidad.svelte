<script>
  // Con qué calidad se comprime una grabación o una repetición: la del directo, QP o kbps fijos.
  import { app, ajuste } from '../nucleo/estado.svelte.js'
  import { t } from '../nucleo/idioma.svelte.js'
  /** `parte`: «grabar» o «repeticion». `opciones`: [clave, nombre, detalle]. */
  let { parte, opciones, titulo } = $props()
  const g = $derived(app.doc[parte])
  const pon = (k, v) => ajuste((x) => (x[parte][k] = v))
</script>
<div class="campo">{titulo}<div class="tres">{#each opciones as [k, n, s]}<button aria-pressed={g.calidad === k} onclick={() => pon('calidad', k)}><b>{n}</b><small>{s}</small></button>{/each}</div></div>
{#if g.calidad === 'alta'}
  <div class="campo">{t('Nivel de QP (más bajo es más nítido)')}<div class="fila niveles">{#each [[24, 'Ahorra espacio'], [20, 'Alta'], [17, 'Muy alta']] as [q, n]}<button aria-pressed={g.qp === q} onclick={() => pon('qp', q)}>{t(n)} ({q})</button>{/each}<input type="number" min="1" max="51" aria-label="QP" value={g.qp} onchange={(e) => pon('qp', Math.min(51, Math.max(1, Math.round(+e.target.value) || 20)))} /></div></div>
  <p class="tenue">{t('Cuanto más bajo, más nítido y más pesado: 20 pesa cerca de un 30 % menos que 17, y 24 cerca de la mitad. El tamaño exacto depende del movimiento del juego.')}</p>
{:else if g.calidad === 'kbps'}
  <label class="campo">{t('Tasa de bits constante (kbps)')}<input type="number" min="500" max="300000" step="1000" value={g.bitrate} onchange={(e) => pon('bitrate', Math.min(300000, Math.max(500, Math.round(+e.target.value) || 20000)))} /></label>
  <p class="tenue">{t('Unos {0} GB por hora.', (g.bitrate * 0.00045).toFixed(1))}</p>
{/if}
<style>
  .tres { display: grid; grid-template-columns: repeat(auto-fit, minmax(140px, 1fr)); gap: 8px; }
  .tres button { display: grid; gap: 3px; padding: 9px; text-align: center; justify-items: center; }
  .tres button[aria-pressed='true'], .niveles button[aria-pressed='true'] { border-color: var(--verde); color: var(--claro); }
  .niveles { flex-wrap: wrap; } .niveles button { white-space: nowrap; flex: none; } .niveles input { width: 92px; flex: none; }
  .tres small { color: var(--tenue); font-weight: 400; }
</style>
