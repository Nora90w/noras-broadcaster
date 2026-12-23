<script>
  import { app, accion, ajuste, pasarAlAire, enMarcha, avisar, lienzoActual } from '../nucleo/estado.svelte.js'
  import { t } from '../nucleo/idioma.svelte.js'
  import Icono from '../nucleo/Icono.svelte'
  const vivo = $derived(enMarcha('directo:')), graba = $derived(enMarcha('grabar:')), repite = $derived(enMarcha('repeticion:'))
  const pausada = $derived(Object.entries(app.salidas).some(([k, s]) => k.startsWith('grabar:') && s.estado === 'pausada'))
  const directos = $derived((app.datos.salidas ?? []).filter((s) => s.salida.startsWith('directo:') && app.salidas[s.salida]))
  const retraso = $derived(Math.max(0, ...directos.map((s) => s.retraso ?? 0)))
  // Ya se pidió terminar y el retraso sigue enviando lo que falta.
  const cerrando = $derived(vivo && Object.entries(app.salidas).every(([k, s]) => !k.startsWith('directo:') || s.estado === 'deteniendo'))
  let seguro = $state(''), reloj
  // Un clic sin querer no debe cortar un directo.
  function pedir(que, hace_falta, f) {
    if (hace_falta && seguro !== que) { seguro = que; clearTimeout(reloj); reloj = setTimeout(() => (seguro = ''), 3000); return }
    seguro = ''
    f()
  }
  const transmitir = () => pedir('directo', app.doc.interfaz[vivo ? 'confirmar' : 'confirmar_inicio'], () => accion('transmitir', { on: !vivo }))
  const cortar = () => pedir('cortar', true, () => accion('transmitir', { on: false, ya: true }))
  const grabar = () => pedir('grabar', graba && app.doc.interfaz.confirmar_grabar, () => accion('grabar', { on: !graba }))
</script>

<div class="controles">
  <button class={vivo ? 'en-vivo' : 'principal'} disabled={!app.listo || cerrando} onclick={transmitir}>{seguro === 'directo' ? (vivo ? t('Pulsa otra vez para detener') : t('Pulsa otra vez para salir en vivo')) : cerrando && retraso ? t('Enviando lo que falta') : vivo ? t('Detener transmisión') : t('Transmitir')}</button>
  {#if vivo && retraso}<button title={t('Corta en el momento y descarta lo que el público todavía no vio.')} onclick={cortar}>{seguro === 'cortar' ? t('Pulsa otra vez para cortar') : t('Cortar ya, sin enviar lo que falta')}</button>{/if}
  <div class="fila">
    <button class="crece" class:en-vivo={graba} disabled={!app.listo} onclick={grabar}>{seguro === 'grabar' ? t('Pulsa otra vez para detener') : graba ? t('Detener grabación') : t('Grabar')}</button>
    {#if graba}<button title={pausada ? t('Seguir grabando') : t('Pausar grabación')} aria-label={pausada ? t('Seguir grabando') : t('Pausar grabación')} onclick={() => accion('pausar', { on: !pausada })}><Icono n={pausada ? 'grabar' : 'pausa'} /></button>{/if}
  </div>
  <div class="fila">
    <button class="crece" aria-pressed={repite} disabled={!app.listo} onclick={() => accion('repeticion', { on: !repite })}>{repite ? t('Apagar repetición') : t('Repetición instantánea')}</button>
    {#if repite}<button class="principal" onclick={() => accion('guardar_repeticion')}>{t('Guardar')}</button>{/if}
  </div>
  <div class="fila">
    <button class="crece" aria-pressed={app.doc.interfaz.estudio} onclick={() => ajuste((d) => (d.interfaz.estudio = !d.interfaz.estudio))}>{app.doc.interfaz.estudio ? t('Salir del modo estudio') : t('Modo estudio')}</button>
    <button title={t('Tomar una foto')} aria-label={t('Tomar una foto')} disabled={!app.listo} onclick={() => accion('foto', { lienzo: app.lienzo }).then((f) => f && avisar(t('Foto guardada en {0}', f)))}><Icono n="foto" /></button>
  </div>
  <label class="fila"><span class="tenue">{t('Transición')}</span>
    <select class="crece" value={app.doc.transicion.tipo} onchange={(v) => ajuste((d) => (d.transicion.tipo = v.target.value))}>{#each app.tipos.transiciones ?? [] as x}<option value={x.tipo}>{x.nombre}</option>{/each}</select>
    <input type="number" min="50" max="10000" step="50" style:width="74px" aria-label={t('Duración en milisegundos')} title={t('Duración en milisegundos')} value={app.doc.transicion.ms} onchange={(v) => ajuste((d) => (d.transicion.ms = Math.max(50, +v.target.value || 300)))} /></label>
</div>

<style>
  .controles { display: grid; gap: 7px; padding: 8px; align-content: start; overflow: auto; flex: 1; }
  .controles button { padding-block: 7px; }
  button[aria-pressed='true'] { color: var(--claro); border-color: var(--verde); }
</style>
