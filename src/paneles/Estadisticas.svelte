<script>
  import { app, nombreSalida } from '../nucleo/estado.svelte.js'
  import { t } from '../nucleo/idioma.svelte.js'
  const { invoke } = window.__TAURI__.core
  // El resto del equipo se mide cada 3 segundos y solo mientras este panel está a la vista.
  $effect(() => { const f = () => invoke('equipo').then((e) => (app.equipo = e)).catch(() => {}); f(); const i = setInterval(f, 3000); return () => clearInterval(i) })
  const d = $derived(app.datos), e = $derived(app.equipo)
  const g = $derived(e.grafica), n = (v, c = 0) => (v ?? 0).toFixed(c)
  const p = $derived(d.cuadros ? ((d.atrasados ?? 0) / d.cuadros) * 100 : 0)
  const consejo = $derived.by(() => {
    const s = d.salidas ?? []
    if (s.some((x) => x.perdidos > 0 && x.congestion > 0.3)) return t('Tu internet no alcanza a subir todo. Baja el bitrate o quita un destino.')
    if (p > 2) return t('A la tarjeta gráfica le falta tiempo para armar la imagen. Limita los fps del juego o quita fuentes.')
    if (d.saltados > 30) return t('El codificador va atrasado. Elige «Gastar lo mínimo» en Ajustes, Salida.')
    if (e.libre_gb !== undefined && e.libre_gb < 10) return t('Quedan solo {0} GB en el disco de grabaciones.', e.libre_gb.toFixed(1))
    return ''
  })
</script>
<div class="lista cifra">
  <table><tbody>
    <tr><th>{t('Motor de video')}</th><td>{(d.cpu ?? 0).toFixed(1)} %</td><td>{Math.round(d.ram ?? 0)} MB</td></tr>
    <tr><th>{t('Ventana y chats')}</th><td>{(e.cpu_app ?? 0).toFixed(1)} %</td><td>{Math.round(e.ram_app ?? 0)} MB</td></tr>
    <tr><th>{t('Todo el equipo')}</th><td>{(e.cpu ?? 0).toFixed(0)} %</td><td>{((e.ram ?? 0) / 1024).toFixed(1)} GB</td></tr>
    {#if g}
      <tr><th>{t('Tarjeta gráfica')}</th><td>{n(g.total)} %</td><td>{n(g.vram)} MB</td></tr>
      {#if g.app !== undefined}<tr><th>{t('Lo que usa esta app')}</th><td>{n(g.app, 1)} %</td><td>{n(g.vram_app)} MB</td></tr>{/if}
      {#if g.video !== undefined}<tr><th>{t('Codificador de la tarjeta')}</th><td colspan="2">{n(g.video)} %</td></tr>{/if}
      {#if g.temp}<tr><th>{t('Temperatura de la gráfica')}</th><td colspan="2">{n(g.temp)} °C</td></tr>{/if}
    {/if}
    <tr><th>{t('Imagen')}</th><td>{(d.fps ?? 0).toFixed(0)} fps</td><td>{(d.ms ?? 0).toFixed(1)} ms</td></tr>
    <tr><th>{t('Cuadros atrasados')}</th><td>{d.atrasados ?? 0}</td><td>{p.toFixed(1)} %</td></tr>
    <tr><th>{t('Saltados al codificar')}</th><td colspan="2">{d.saltados ?? 0}</td></tr>
    <tr><th>{t('Vista previa')}</th><td colspan="2">{(d.previa ?? 0).toFixed(0)} fps</td></tr>
    <tr><th>{t('Disco libre')}</th><td colspan="2">{e.libre_gb === undefined || e.libre_gb === null ? '' : e.libre_gb.toFixed(0) + ' GB'}</td></tr>
    {#each d.salidas ?? [] as s}<tr><th class="corta">{nombreSalida(s.salida)}</th><td>{s.kbps} kbps</td><td>{t('{0} perdidos', s.perdidos)}</td></tr>{/each}
    {#if e.ultimo}
      <tr><th>{t('Último video o directo')}</th><td>{n(e.ultimo.cpu, 1)} %</td><td>{n(e.ultimo.ram)} MB</td></tr>
      {#if e.ultimo.temp_max}<tr><th>{t('Gráfica: uso y máxima')}</th><td>{n(e.ultimo.grafica)} %</td><td>{n(e.ultimo.temp_max)} °C</td></tr>{/if}
    {/if}
  </tbody></table>
  {#if consejo}<p class="consejo">{consejo}</p>{/if}
</div>
<style>
  table { width: 100%; border-spacing: 0; } th { text-align: left; font-weight: 400; color: var(--tenue); max-width: 130px; } td { text-align: right; } th, td { padding: 3px 5px; }
  .consejo { padding: 8px 5px; color: var(--aviso); }
</style>
