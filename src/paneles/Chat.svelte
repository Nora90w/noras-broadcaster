<script>
  import { app, ajuste, avisar, centro } from '../nucleo/estado.svelte.js'
  import { menu } from '../nucleo/acciones.svelte.js'
  import { t } from '../nucleo/idioma.svelte.js'
  import Icono from '../nucleo/Icono.svelte'
  const { invoke } = window.__TAURI__.core
  const c = $derived(app.doc.chat), activos = $derived(c.canales.filter((x) => x.on && x.nombre))
  const COLOR = { twitch: '#a970ff', kick: '#3fc411', youtube: '#ff4e45', tiktok: '#12b8b2' }, NOMBRE = { twitch: 'Twitch', kick: 'Kick', youtube: 'YouTube', tiktok: 'TikTok' }
  let caja = $state(), abajo = $state(true), alto = 0, solo = $state('')
  const vistos = $derived(app.mensajes.filter((m) => !solo || m.from === NOMBRE[solo]))
  // Sigue el chat solo si ya estabas al final: leer hacia arriba no te lo mueve.
  $effect(() => { vistos.length; if (abajo && caja) caja.scrollTop = caja.scrollHeight })
  // Si el panel cambia de alto, se queda en el último mensaje.
  $effect(() => { if (!caja) return; const o = new ResizeObserver(() => { alto = caja.clientHeight; if (abajo) caja.scrollTop = caja.scrollHeight }); o.observe(caja); return () => o.disconnect() })
  const mover = () => { if (caja.clientHeight === alto) abajo = caja.scrollHeight - caja.scrollTop - caja.clientHeight < 30 }
  const bloquear = (que, v) => ajuste((d) => (d.chat.bot[que] = [d.chat.bot[que], v].filter(Boolean).join(', ')))
  const opciones = (m) => menu([
    { text: t('Quitar este mensaje'), f: () => centro('quitar', { id: m.id }) },
    { text: t('Que el bot no lea a {0}', m.user), f: () => bloquear('ignorar', m.user) },
    { text: t('Leer en voz alta'), f: () => centro('voz', { texto: `${m.user}: ${m.text}` }) },
    { text: t('Copiar'), f: () => navigator.clipboard.writeText(`${m.user}: ${m.text}`) },
  ])
  // Escribir y moderar se hace en el navegador de siempre, con la cuenta de la persona: la app nunca ve esa cuenta.
  const responder = (x) => invoke('responder_chat', { site: x.sitio, name: x.nombre }).catch((e) => avisar(e, true))
  const abrirPagina = (x) => invoke('open_chat', { site: x.sitio, name: x.nombre, ver: true }).catch((e) => avisar(e, true))
  const escribir = () => (activos.length === 1 ? responder(activos[0]) : menu(activos.map((x) => ({ text: NOMBRE[x.sitio], f: () => responder(x) }))))
  const listos = $derived(activos.filter((x) => app.social.conexiones[x.sitio] === 'Conectado').map((x) => NOMBRE[x.sitio]))
</script>

{#if activos.length}
  <div class="estado">{#each activos as x}<button class="canal" aria-pressed={solo === x.sitio} title={app.social.conexiones[x.sitio] ?? t('Conectando')} onclick={() => (solo = solo === x.sitio ? '' : x.sitio)}><i style:background={app.social.conexiones[x.sitio] === 'Conectado' ? COLOR[x.sitio] : 'var(--aviso)'}></i>{NOMBRE[x.sitio]}</button>{/each}</div>
  {#each activos.filter((x) => !['Conectado', 'Conectando', undefined].includes(app.social.conexiones[x.sitio])) as x}<p class="pega" class:calma={/no está en vivo/.test(app.social.conexiones[x.sitio])}>{NOMBRE[x.sitio]}: {t(app.social.conexiones[x.sitio])}{#if /Pulsa Abrir/.test(app.social.conexiones[x.sitio])} <button class="abre" onclick={() => abrirPagina(x)}>{t('Abrir')}</button>{/if}</p>{/each}
{/if}
<div class="lista chat" style:font-size="{c.letra}px" bind:this={caja} onscroll={mover} role="log" aria-label={t('Chat')}>
  {#each vistos as m (m.id)}
    <p class:oculto={m.oculto} oncontextmenu={(e) => { e.preventDefault(); opciones(m) }}><i style:background={COLOR[m.from.toLowerCase()] ?? 'var(--tenue)'} title={m.from}></i><b class:mod={m.role === 'mod'}>{m.user}</b> {m.oculto ? t('mensaje ocultado por el filtro') : m.text}</p>
  {:else}
    <div class="vacio"><p class="tenue">{listos.length ? t('Conectado a {0}. Los mensajes nuevos aparecen aquí.', listos.join(', ')) : activos.length ? t('Los mensajes nuevos aparecen aquí.') : t('Escribe el nombre de tu canal y el chat aparece aquí. No hace falta iniciar sesión.')}</p>{#if !activos.length}<button class="principal" onclick={() => (app.pagina = 'chat')}>{t('Agregar mis canales')}</button>{/if}</div>
  {/each}
</div>
{#if !abajo}<button class="bajar" onclick={() => { abajo = true; caja.scrollTop = caja.scrollHeight }}>{t('Ir al último mensaje')}</button>{/if}
<div class="pie">
  <button class="icono" class:si={c.bot.leer} aria-pressed={c.bot.leer} title={c.bot.leer ? t('El bot lee en voz alta. Clic para callarlo') : t('Que el bot lea en voz alta')} aria-label={t('Voz del bot')} onclick={() => { if (c.bot.leer) centro('callar'); ajuste((d) => (d.chat.bot.leer = !d.chat.bot.leer)) }}><Icono n={c.bot.leer ? 'sonido' : 'mudo'} /></button>
  <button class="icono" title={t('Limpiar la lista')} aria-label={t('Limpiar la lista')} onclick={() => centro('limpiar')}><Icono n="cerrar" /></button>
  <span class="crece"></span>
  {#if activos.length}<button title={t('Abre el chat oficial en tu navegador, con tu cuenta, para responder y moderar')} onclick={escribir}>{t('Responder')}</button>{/if}
  <button class="icono" title={t('Ajustes del chat y del bot')} aria-label={t('Ajustes del chat y del bot')} onclick={() => (app.pagina = 'chat')}><Icono n="ajustes" /></button>
</div>

<style>
  .estado { display: flex; flex-wrap: wrap; gap: 2px; padding: 0 6px 4px; }
  .canal { background: none; padding: 2px 7px; display: flex; align-items: center; gap: 5px; } .canal[aria-pressed='true'] { background: var(--alza); color: var(--claro); }
  i { display: inline-block; width: 7px; height: 7px; border-radius: 50%; margin-right: 6px; flex: none; } .canal i { margin: 0; }
  .chat p { padding: 3px 5px; line-height: 1.4; font-size: inherit; overflow-wrap: anywhere; user-select: text; border-radius: 4px; } .chat p:hover { background: var(--alza); }
  .mod { color: var(--claro); } .oculto { opacity: .5; font-style: italic; }
  .vacio { padding: 8px; display: grid; gap: 10px; justify-items: start; }
  .pega { color: var(--aviso); padding: 0 10px 4px; }
  .calma { color: var(--tenue); font-size: 12px; }
  .bajar { margin: 0 6px; }
</style>
