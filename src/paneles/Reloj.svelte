<script>
  // El tiempo, los botones y las donaciones de una cuenta atrás. La regla de cuánto suma cada donación vive en src-tauri/src/reloj.rs.
  import { app, accion } from '../nucleo/estado.svelte.js'
  import { VALEN, DONACIONES, comoReloj, canalesActivos, CHATS } from '../nucleo/documento.js'
  import { t } from '../nucleo/idioma.svelte.js'
  let { f, poner, parte } = $props()
  const a = $derived(f.ajustes)
  const atras = $derived(a.modo === 'atras'), dura = $derived(a.dura ?? 300)
  const corre = $derived(atras ? a.hasta > Date.now() : !!a.desde)
  const quieto = $derived(atras ? a.quedan == null && a.hasta == null : a.van == null && a.desde == null)
  const hace = (que, seg = 0) => accion('reloj', { id: f.id, hace: que, seg })
  // Hasta que elijan otra, se prueba una donación de su propio canal que se note al sumar.
  const puestos = $derived(canalesActivos(app.doc))
  const mia = $derived(['Dona (30 monedas)', '100 Kicks', 'Suscripción', 'Miembro'].map((n) => DONACIONES.findIndex((x) => x[1] === n && puestos.includes(x[0]))).find((i) => i >= 0) ?? 3)
  let elegida = $state(null), probado = $state(null), paso = $state(''), sube = $state(false)
  // La prueba parte del tiempo que eligió la persona.
  const marca = $derived(probado ?? dura * 1000)
  const cual = $derived(elegida ?? mia)
  const conSigno = (ms) => `${ms < 0 ? '−' : '+'} ${comoReloj(Math.abs(ms))}`
  async function probar() {
    const [sitio, n, clase, monto] = DONACIONES[cual]
    const ms = await accion('reloj', { id: f.id, hace: 'probar', donar: a.donar, clase, monto })
    if (typeof ms !== 'number') return
    probado = Math.min(359999000, Math.max(0, marca + ms))
    sube = ms > 0
    paso = ms ? `${sitio} · ${t(n)}: ${conSigno(ms)}` : t('No cambia nada: vale 0 segundos.')
  }
  function volver() { probado = null; paso = '' }
  // Al elegir se ve de inmediato lo que hace.
  function donar(k) { volver(); poner('donar', k); if (k !== 'no') probar() }
</script>

{#if parte === 'marcha'}
  {#if atras}
    <div class="campo">{t('Tiempo de la cuenta')}<div class="fila">
      <input type="number" min="0" max="5999" aria-label={t('Minutos')} value={Math.floor(dura / 60)} oninput={(e) => poner('dura', Math.min(5999, Math.max(0, Math.floor(+e.target.value))) * 60 + (dura % 60))} /> min
      <input type="number" min="0" max="59" aria-label={t('Segundos')} value={dura % 60} oninput={(e) => poner('dura', Math.floor(dura / 60) * 60 + Math.min(59, Math.max(0, Math.floor(+e.target.value))))} /> s
    </div></div>
    <div class="fila">{#each [5, 10, 30, 60] as m}<button aria-pressed={dura === m * 60} onclick={() => poner('dura', m * 60)}>{m < 60 ? `${m} min` : '1 h'}</button>{/each}</div>
  {/if}
  <div class="fila">
    {#if corre}<button onclick={() => hace('pausar')}>{t('Pausar')}</button>{:else}<button class="principal" onclick={() => hace('empezar')}>{quieto || a.hasta ? t('Empezar') : t('Seguir')}</button>{/if}
    <button disabled={quieto} onclick={() => hace('reiniciar')}>{t('Reiniciar')}</button>
  </div>
  {#if atras}
    <div class="fila">{#each [[-300, '− 5 min'], [-60, '− 1 min'], [60, '+ 1 min'], [300, '+ 5 min']] as [s, n]}<button onclick={() => hace('mover', s)}>{n}</button>{/each}</div>
    {#if corre}<p class="tenue">{t('Está corriendo. Si cambias el tiempo, pulsa Reiniciar para usarlo.')}</p>{:else if quieto}<p class="tenue">{t('Se ve quieta con su tiempo hasta que pulses Empezar.')}</p>{/if}
  {/if}
{:else}
  <b>{t('Donaciones')}</b>
  <div class="campo">{t('Cuando te donan, la cuenta')}<div class="fila">{#each [['no', 'No cambia'], ['sumar', 'Suma tiempo'], ['restar', 'Resta tiempo']] as [k, n]}<button aria-pressed={(a.donar ?? 'no') === k} onclick={() => donar(k)}>{t(n)}</button>{/each}</div></div>
  {#if a.donar === 'sumar' || a.donar === 'restar'}
    <div class="marca" role="status" aria-label={t('Vista previa de prueba')}><strong>{marca > 0 ? comoReloj(marca) : t(a.fin || '¡Ya!')}</strong><span class={!paso ? 'tenue' : sube ? 'sube' : 'aviso'}>{paso || t('Elige una donación y pruébala.')}</span></div>
    <select value={cual} onchange={(e) => (elegida = +e.target.value)} aria-label={t('Donaciones')}>{#each DONACIONES as [s, n], i}<option value={i}>{s} · {t(n)}</option>{/each}</select>
    <div class="fila"><button class="principal" onclick={probar}>{t('Probar donación')}</button><button onclick={volver}>{t('Volver a {0}', comoReloj(dura * 1000))}</button></div>
    <p class="tenue">{t('Tu cuenta de verdad no se mueve. Si no estás transmitiendo ni grabando, la prueba también se ve un momento en tu escena.')}</p>
    <b>{t('Conexión con tus canales')}</b>
    {#each Object.entries(CHATS) as [s, n]}{@const e = app.social.conexiones[s] ?? 'Conectando'}
      {#if puestos.includes(n)}<p class={e === 'Conectado' ? 'sube' : 'aviso'}>{e === 'Conectado' ? '●' : '○'} {n} · {t(e)}</p>
      {:else if n === 'TikTok' || n === 'Kick'}<p class="tenue">○ {n} · {t('Sin canal puesto')}</p>{/if}
    {/each}
    {#if !puestos.includes('TikTok') || !puestos.includes('Kick')}<button onclick={() => (app.pagina = 'chat')}>{t('Poner mi canal')}</button>{/if}
    <p class="tenue">{#if a.ultima}{t('Última donación:')} {a.ultima.from} · {a.ultima.user} {a.ultima.texto}: {conSigno(a.ultima.ms)}{:else}{t('Todavía no llega ninguna donación de verdad.')}{/if}</p>
    <b>{t('Cuánto vale cada una')}</b>
    <p class="tenue">{t('Segundos que vale cada una. Con 0 no cambia nada.')}</p>
    {#each VALEN as [k, n, base]}<label class="fila"><span class="crece">{t(n)}</span><input type="number" min="0" max="86400" step="any" value={a[k] ?? base} oninput={(e) => poner(k, Math.min(86400, Math.max(0, +e.target.value || 0)))} /> s</label>{/each}
  {/if}
{/if}

<style>
  .fila { flex-wrap: wrap; } input[type='number'] { width: 76px; } .aviso { color: var(--aviso); margin: 0; } p { margin: 0; }
  .marca { display: grid; justify-items: center; gap: 2px; padding: 10px; border: 1px solid var(--linea); border-radius: 8px; background: var(--hondo); text-align: center; } .marca strong { font-size: 38px; line-height: 1.2; font-variant-numeric: tabular-nums; } .sube { color: var(--claro); }
  [aria-pressed='true'] { color: var(--claro); border-color: var(--verde); }
</style>
