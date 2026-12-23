<script>
  import { app, ajuste, accion, avisar, uid, enMarcha, usarH264 } from '../nucleo/estado.svelte.js'
  import { SITIOS, PROBADOS, chatAjeno, codecPara, cambianCodec, kbpsDe, memoriaRetraso, minutos } from '../nucleo/documento.js'
  import { menu } from '../nucleo/acciones.svelte.js'
  import { t } from '../nucleo/idioma.svelte.js'
  import Icono from '../nucleo/Icono.svelte'
  const dat = $derived(Object.fromEntries((app.datos.salidas ?? []).map((s) => [s.salida, s])))
  const on = $derived(app.doc.destinos.filter((d) => d.on))
  const kbps = (d) => kbpsDe(app.doc, d)
  const memoria = $derived(memoriaRetraso(app.doc))
  // Con retraso, conectar y cerrar tardan lo mismo que él: se dice cuánto falta.
  const estado = (s, x) => (x?.faltan > 0 && s.estado === 'conectando' ? t('Sale en {0}', minutos(x.faltan)) : x?.faltan > 0 && s.estado === 'deteniendo' ? t('Termina de salir en {0}', minutos(x.faltan)) : t(ESTADO[s.estado] ?? s.estado))
  const subida = $derived((on.reduce((a, d) => a + kbps(d) + app.doc.salida.audio, 0) * 1.1) / 1000)
  // Iguales lienzo, códec y bitrate = la misma compresión.
  const compresiones = $derived(new Set(on.map((d) => d.lienzo + kbps(d) + codecPara(d, app.doc.salida.codec))).size)
  const otro = $derived(cambianCodec(app.doc))
  const ajeno = $derived(chatAjeno(app.doc))
  const hay = (...s) => on.some((d) => s.includes(d.sitio))
  const ESTADO = { conectando: 'Conectando', activa: 'En vivo', reconectando: 'Reconectando', deteniendo: 'Cerrando' }
  function agregar(sitio) {
    const id = uid(), s = SITIOS[sitio]
    ajuste((d) => { d.destinos.push({ id, nombre: sitio === 'Otro' ? t('Servidor propio') : sitio, sitio, url: s.url, on: true, lienzo: s.lienzo ?? d.lienzos[0].id }); if (s.lienzo) d.lienzos.find((l) => l.id === s.lienzo).on = true })
    app.panel = { clase: 'destino', id }
  }
  const quitar = (d) => { if (app.salidas['directo:' + d.id]) return avisar(t('Detén ese directo antes de quitarlo.')); ajuste((x) => (x.destinos = x.destinos.filter((y) => y.id !== d.id))); if (app.panel?.id === d.id) app.panel = null }
</script>

<div class="lista">
  {#each on.filter((x) => app.cortes[x.id] >= 3) as x}<p class="aviso vacio">{t('{0} acepta la conexión y la corta enseguida. Revisa que la clave sea la actual y que no estés transmitiendo con otro programa.', x.nombre)}</p>{/each}
  {#if otro.length && !enMarcha('')}<div class="aviso vacio">{t('Salen en H.264, el recomendado, y no en {1}: {0}.', otro.map((x) => x.nombre).join(', '), app.doc.salida.codec.toUpperCase())} <button onclick={usarH264}>{t('Usar H.264 en todo')}</button></div>{/if}
  {#each app.doc.destinos as d (d.id)}
    {@const s = app.salidas['directo:' + d.id]}{@const x = dat['directo:' + d.id]}
    <div class="uno" role="group" aria-label={d.nombre} oncontextmenu={(v) => { v.preventDefault(); menu([{ text: t('Editar'), f: () => (app.panel = { clase: 'destino', id: d.id }) }, { text: s ? t('Detener este directo') : t('Empezar solo este'), f: () => accion('destino', { id: d.id }) }, ...(s && x?.retraso ? [{ text: t('Cortar ya, sin enviar lo que falta'), f: () => accion('destino', { id: d.id, on: false, ya: true }) }] : []), '-', { text: t('Quitar'), f: () => quitar(d) }]) }}>
      <input type="checkbox" checked={d.on} aria-label={t('Transmitir a {0}', d.nombre)} disabled={!!s} onchange={(v) => ajuste(() => (d.on = v.target.checked))} />
      <button class="nombre crece corta" onclick={() => (app.panel = { clase: 'destino', id: d.id })}>{d.nombre}
        <small class:mal={!s && (app.fallos[d.id] || !app.claves.includes(d.id) && d.url.startsWith('rtmp'))} title={!s ? app.fallos[d.id] : undefined} class="tenue cifra">{#if s}{estado(s, x)}{x && s.estado === 'activa' ? `${x.retraso ? ` · ${t('retraso {0}', minutos(x.retraso))}` : ''} · ${(x.kbps / 1000).toFixed(1)} Mbps${x.perdidos ? ` · ${t('{0} perdidos', x.perdidos)}` : ''}` : ''}{:else if app.fallos[d.id]}{app.fallos[d.id]}{:else if !d.url}{t('Falta el servidor')}{:else if !app.claves.includes(d.id)}{t('Falta la clave')}{:else}{app.doc.lienzos.find((l) => l.id === d.lienzo)?.nombre}{/if}</small></button>
      <i class="luz" class:activa={s?.estado === 'activa'} class:espera={s && s.estado !== 'activa'}></i>
      <button class="icono" title={s ? t('Detener este directo') : t('Empezar solo este')} aria-label={s ? t('Detener este directo') : t('Empezar solo este')} onclick={() => accion('destino', { id: d.id })}><Icono n={s ? 'cerrar' : 'grabar'} t={14} /></button>
    </div>
  {:else}<p class="tenue vacio">{t('Agrega Twitch, YouTube, Kick, TikTok o cualquier servidor. Puedes transmitir a todos a la vez.')}</p>{/each}
  {#if on.length > 1}<p class="tenue vacio">{t('Necesitas unos {0} Mbps de subida.', subida.toFixed(0))} {compresiones === 1 ? t('El video se comprime una sola vez para todos.') : t('El video se comprime {0} veces.', compresiones)}</p>{/if}
  {#if memoria > 500}<p class="aviso vacio">{t('El retraso usará cerca de {0} MB de RAM. Si tu equipo tiene poca, baja el retraso o usa menos destinos.', Math.round(memoria))}</p>{/if}
  {#if on.length > PROBADOS}<p class="aviso vacio">{t('La app está probada con {0} destinos a la vez. Con más, revisa que tu internet alcance.', PROBADOS)}</p>{/if}
  {#if ajeno.length}<p class="aviso vacio">{t('Twitch no permite mostrar en su directo el chat de otras plataformas. Revisa: {0}.', ajeno.map((f) => f.nombre).join(', '))}</p>{/if}
  {#if hay('Kick') && hay('Twitch', 'YouTube', 'Facebook')}<p class="tenue vacio">{t('Si estás en el programa de socios de Kick (KPP), activa «Multistreaming» en tu panel de Kick al empezar. Solo aparece cuando ya estás en vivo.')}</p>{/if}
</div>
<div class="pie">
  <button class="icono" title={t('Agregar destino')} aria-label={t('Agregar destino')} onclick={() => menu(Object.keys(SITIOS).map((s) => ({ text: s === 'Otro' ? t('Otro servidor (RTMP, SRT o RIST)') : s, f: () => agregar(s) })))}><Icono n="mas" /></button>
</div>

<style>
  .uno { display: flex; align-items: center; gap: 8px; padding: 3px 4px 3px 8px; border-radius: 4px; }
  .uno:hover { background: var(--alza); }
  .nombre { background: none; text-align: left; padding: 2px 0; border-color: transparent !important; }
  small { display: block; font-size: 11.5px; }
  .luz { width: 8px; height: 8px; border-radius: 50%; background: var(--linea); flex: none; }
  .activa { background: var(--verde); } .espera { background: var(--aviso); }
  .vacio { padding: 8px; } .aviso { color: var(--aviso); }
</style>
