<script>
  import { app, ajuste, avisar, enviar } from './nucleo/estado.svelte.js'
  import { t } from './nucleo/idioma.svelte.js'
  const { invoke } = window.__TAURI__.core
  const r = $derived(app.doc.remoto)
  let d = $state.raw(null), ver = $state(false)
  const leer = (nueva = false) => invoke('datos_remoto', { nueva }).then((x) => (d = x)).catch((e) => avisar(e, true))
  // Espera a que el cambio llegue antes de preguntar la dirección.
  $effect(() => { const k = r.on + '|' + r.celular + '|' + r.puerto; if (!r.on) { d = null; return } const x = setTimeout(leer, 400); return () => clearTimeout(x, k) })
</script>

<h2>{t('Control remoto')}</h2>
<label class="fila"><input type="checkbox" checked={r.on} onchange={(e) => ajuste((x) => (x.remoto.on = e.target.checked))} /> {t('Permitir que otros programas de este equipo controlen el estudio')}</label>
<label class="fila"><input type="checkbox" disabled={!r.on} checked={r.celular} onchange={(e) => ajuste((x) => (x.remoto.celular = e.target.checked))} /> {t('Permitir también mi celular, en la misma red wifi')}</label>
{#if r.on && r.celular}<p class="aviso">{t('Úsalo solo en la red de tu casa: quien tenga el código puede controlar tu transmisión. Windows puede preguntarte si permites el acceso a la red privada.')}</p>{/if}
<label class="campo">{t('Puerto')}<input type="number" min="1024" max="65535" value={r.puerto} onchange={(e) => ajuste((x) => (x.remoto.puerto = Math.min(65535, Math.max(1024, Math.round(+e.target.value) || 4747))))} /></label>
{#if d}
  {#if r.celular}
    <p>{t('Abre la cámara del celular y apunta al código.')}</p>
    {#if ver}<svg viewBox="0 0 {d.qr.lado} {d.qr.lado}" width="220" height="220" role="img" aria-label={t('Código QR')}><rect width="100%" height="100%" fill="#fff" /><path d={d.qr.d} fill="#000" shape-rendering="crispEdges" /></svg>{/if}
  {/if}
  <!-- Escondido hasta pedirlo: esta ventana puede estar saliendo en la transmisión. -->
  <div class="fila"><button onclick={() => (ver = !ver)}>{ver ? t('Esconder el código') : t('Mostrar el código')}</button><button onclick={() => navigator.clipboard.writeText(d.url).then(() => avisar(t('Dirección copiada.')))}>{t('Copiar dirección')}</button><button onclick={() => leer(true)}>{t('Cambiar el código')}</button></div>
  {#if ver}<p class="dir">{d.url}</p>{/if}
  <details><summary>{t('Para programadores')}</summary><p class="tenue dir">POST /api/accion · GET /api/estado · ws /ws
Authorization: Bearer …
{'{"accion":"escena","datos":{"nombre":"Pausa"}}'}</p></details>
{/if}
<style>.aviso { color: var(--aviso); } .dir { user-select: text; overflow-wrap: anywhere; white-space: pre-line; font-family: ui-monospace, Consolas, monospace; font-size: 12px; } svg { width: 220px !important; }</style>
