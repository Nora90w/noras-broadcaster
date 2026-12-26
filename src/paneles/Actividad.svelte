<script>
  // Eventos recientes, encuestas y sorteos.
  import { app, centro } from '../nucleo/estado.svelte.js'
  import { menu } from '../nucleo/acciones.svelte.js'
  import { EVENTOS, POR_SITIO } from '../hoja/reglas.js'
  import { t } from '../nucleo/idioma.svelte.js'
  const { emit } = window.__TAURI__.event
  const s = $derived(app.social)
  let pregunta = $state(''), opciones = $state(t('Sí') + '\nNo'), minutos = $state(2), palabra = $state('!participar'), premio = $state('')
  const foco = (n) => n.focus()
  const total = $derived(s.encuesta?.opciones.reduce((a, o) => a + o.votos, 0) || 0)
  const conectado = $derived(app.doc.chat.canales.some((c) => c.on && c.nombre) || app.doc.fuentes.some((f) => f.tipo === 'web'))
  function encuesta(e) { e.preventDefault(); const l = opciones.split('\n').map((x) => x.trim()).filter(Boolean).slice(0, 10); if (l.length > 1 && pregunta.trim()) { centro('encuesta', { pregunta: pregunta.trim(), opciones: l, segundos: minutos * 60 }); app.creando = '' } }
  function sorteo(e) { e.preventDefault(); if (palabra.trim()) { centro('sorteo', { palabra: palabra.trim(), premio: premio.trim() }); app.creando = '' } }
  const TEXTO = { sub: 'se suscribió', regalo: 'regaló 5 suscripciones', bits: 'envió 100 bits', raid: 'llegó con 20 personas', miembro: 'es miembro del canal', superchat: 'envió $5', kicks: 'envió 100 Kicks', moneda: 'regaló 1 × Rose' }
  const simular = () => menu([...Object.entries(POR_SITIO).map(([s, l]) => ({ text: s, items: l.map((k) => ({ text: t(EVENTOS[k]), f: () => emit('simular', { clase: k, user: 'Nora', texto: TEXTO[k], monto: ['regalo', 'superchat'].includes(k) ? 5 : 100, from: s }) })) })), '-', { text: t('Mensaje de chat'), f: () => emit('simular', { user: 'Nora', text: t('Hola, esto es una prueba'), from: 'Twitch', role: '' }) }])
</script>

<div class="lista act">
  {#if app.creando === 'encuesta'}
    <form onsubmit={encuesta}><label class="campo">{t('Pregunta')}<input type="text" required {@attach foco} bind:value={pregunta} /></label><label class="campo">{t('Opciones, una por línea')}<textarea rows="3" bind:value={opciones}></textarea></label><label class="campo">{t('Minutos')}<input type="number" min="0" max="60" step="0.5" bind:value={minutos} /></label><div class="fila"><button class="principal">{t('Empezar')}</button><button type="button" onclick={() => (app.creando = '')}>{t('Cancelar')}</button></div></form>
  {:else if app.creando === 'sorteo'}
    <form onsubmit={sorteo}><label class="campo">{t('Premio')}<input type="text" {@attach foco} bind:value={premio} /></label><label class="campo">{t('Palabra para participar')}<input type="text" required bind:value={palabra} /></label><div class="fila"><button class="principal">{t('Empezar')}</button><button type="button" onclick={() => (app.creando = '')}>{t('Cancelar')}</button></div></form>
  {/if}
  {#if s.encuesta}
    <section><b>{s.encuesta.pregunta}</b>{#each s.encuesta.opciones as o, i}<div class="fila"><span class="crece corta">{i + 1}. {o.texto}</span><span class="cifra">{o.votos}</span></div><progress max={total || 1} value={o.votos} aria-label={o.texto}></progress>{/each}
      <div class="fila">{#if s.encuesta.abierta}<button onclick={() => centro('cerrarEncuesta')}>{t('Terminar')}</button>{/if}<button onclick={() => centro('quitarEncuesta')}>{t('Quitar')}</button></div></section>
  {/if}
  {#if s.sorteo}
    <section><b>{s.sorteo.premio || t('Sorteo')}</b>{#if s.sorteo.ganador}<p>{t('Ganó {0}', s.sorteo.ganador.user)} <span class="tenue">{s.sorteo.ganador.from}</span></p>{:else}<p class="tenue">{t('Escriben {0}. Participan {1}.', s.sorteo.palabra, s.sorteo.gente)}</p>{/if}
      <div class="fila"><button class="principal" disabled={!s.sorteo.gente} onclick={() => centro('sortear')}>{s.sorteo.ganador ? t('Sortear otra vez') : t('Sortear')}</button><button onclick={() => centro('quitarSorteo')}>{t('Quitar')}</button></div></section>
  {/if}
  {#each app.sucesos as e (e.id)}<p class="suceso">{#if e.from}<span class="tenue">{e.from}</span> {/if}<b>{e.user}</b> {e.texto}{#if e.prueba} <span class="tenue">{t('prueba')}</span>{/if}</p>{:else}{#if !app.creando && !s.encuesta && !s.sorteo}<p class="tenue vacio">{t('Aquí ves suscripciones, bits, Kicks, regalos, raids y Super Chat apenas llegan.')}</p>{/if}{/each}
</div>
<div class="pie">
  <button disabled={!conectado} onclick={() => (app.creando = 'encuesta')}>{t('Encuesta')}</button><button disabled={!conectado} onclick={() => (app.creando = 'sorteo')}>{t('Sorteo')}</button><button disabled={!conectado} title={conectado ? '' : t('Primero conecta un chat o agrega un widget.')} onclick={simular}>{t('Probar evento')}</button>
</div>

<style>
  form, section { display: grid; gap: 7px; padding: 6px; margin-bottom: 6px; border-bottom: 1px solid var(--linea); }
  progress { width: 100%; height: 5px; accent-color: var(--verde); }
  .suceso { padding: 3px 5px; user-select: text; } .vacio { padding: 8px; }
</style>
