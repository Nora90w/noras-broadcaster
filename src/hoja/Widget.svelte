<script>
  import { c } from './vista.svelte.js'
  import { fade } from 'svelte/transition'
  import { t } from '../nucleo/idioma.svelte.js'
  let { p } = $props()
  const a = $derived(p.ajustes)
  const estilo = $derived(`font-family:${a.letra || "'Segoe UI', system-ui, sans-serif"};color:${a.color || '#ffffff'};--acento:${a.acento || '#16e05a'};--fondo:${a.fondo || '#0e2316'};--op:${a.opacidad ?? 0.9};font-size:${a.tam || 28}px`)
  // ---- Reloj y cuenta atrás
  let ahora = $state(Date.now())
  $effect(() => { if (a.clase === 'reloj') { const i = setInterval(() => (ahora = Date.now()), 250); return () => clearInterval(i) } })
  const dos = (n) => String(Math.floor(n)).padStart(2, '0')
  const tiempo = $derived.by(() => {
    if (a.modo === 'hora') return new Date(ahora).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' })
    const s = Math.max(0, (a.modo === 'atras' ? (a.hasta ?? 0) - ahora : ahora - (a.desde ?? ahora)) / 1000)
    return a.modo === 'atras' && s <= 0 ? t(a.fin || '¡Ya!') : (s >= 3600 ? dos(s / 3600) + ':' : '') + dos((s / 60) % 60) + ':' + dos(s % 60)
  })

  // Si no cabe, se achica todo junto (título, texto y márgenes): la letra elegida es el máximo.
  const caber = (_cambios) => (caja) => {
    caja.style.fontSize = ''
    const e = getComputedStyle(caja), hijos = [...caja.children]
    const ancho = 2 * parseFloat(e.paddingLeft) + Math.max(...hijos.map((x) => x.scrollWidth))
    const alto = 2 * parseFloat(e.paddingTop) + parseFloat(e.rowGap) * (hijos.length - 1) + hijos.reduce((x, y) => x + y.offsetHeight, 0)
    const k = Math.min(caja.parentElement.clientWidth / ancho, caja.parentElement.clientHeight / alto)
    if (k > 0 && k < 1) caja.style.fontSize = k + 'em'
  }

  // ---- Chat en pantalla
  const vistos = $derived(c.mensajes.filter((m) => !m.oculto && (!a.de || m.from === a.de) && !m.text.startsWith('!')).slice(-(a.lineas || 10)))
  const COLOR = { Twitch: '#a970ff', Kick: '#53fc18', YouTube: '#ff4e45', TikTok: '#25f4ee' }
  // La vida de cada mensaje la lleva CSS: no hay relojes por mensaje.
  const vida = $derived(a.segundos ? `apagar .6s ${a.segundos}s forwards` : 'none')
  const total = $derived(c.encuesta?.opciones.reduce((x, o) => x + o.votos, 0) || 0)
</script>

<div class="w w-{a.clase}" style={estilo}>
  {#if a.clase === 'chat'}
    <div class="chat">{#each vistos as m (m.id)}<p style:animation="entrar .25s, {vida}">{#if a.sitios !== false}<i style:background={COLOR[m.from] ?? '#888'}></i>{/if}<b style:color={a.colores !== false ? m.color || COLOR[m.from] : null}>{m.user}</b> {m.text}</p>{/each}</div>
  {:else if a.clase === 'reloj'}
    <div class="caja" {@attach caber(tiempo + a.tam + a.letra + p.w + p.h + a.titulo)}>{#if a.titulo}<small>{a.titulo}</small>{/if}<b class="num">{tiempo}</b></div>
  {:else if a.clase === 'encuesta'}
    {#if c.encuesta}<div class="panel" in:fade><b>{c.encuesta.pregunta}</b>{#each c.encuesta.opciones as o, i}{@const q = total ? o.votos / total : 0}<div class="op"><i style:width="{q * 100}%"></i><span>{i + 1}. {o.texto}</span><em>{Math.round(q * 100)} %</em></div>{/each}</div>
    {:else if c.sorteo}<div class="panel" in:fade><b>{c.sorteo.premio || t('Sorteo')}</b>{#if c.sorteo.ganador}<strong>{c.sorteo.ganador.user}</strong>{:else}<span>{t('Escribe {0} en el chat', c.sorteo.palabra)}</span><span>{t('{0} participan', c.sorteo.gente)}</span>{/if}</div>{/if}
  {:else if a.clase === 'html'}
    <!-- Aislado: el código de la persona no puede tocar la app. -->
    <iframe title="html" sandbox="allow-scripts" srcdoc={`<style>html,body{margin:0;background:transparent;overflow:hidden}${a.css ?? ''}</style>${a.html ?? ''}`}></iframe>
  {/if}
</div>

<style>
  .w { position: absolute; inset: 0; line-height: 1.25; display: flex; overflow: hidden; }
  .w :global(*) { box-sizing: border-box; }
  .w-encuesta { place-items: center; justify-content: center; align-items: center; }
  .panel, .caja { background: color-mix(in srgb, var(--fondo) calc(var(--op) * 100%), transparent); border-radius: .5em; padding: .6em 1.1em; display: grid; gap: .1em; justify-items: center; text-align: center; overflow-wrap: anywhere; max-width: 100%; }
  .chat { margin-top: auto; width: 100%; padding: .3em; } .chat p { margin: .22em 0; overflow-wrap: anywhere; text-shadow: 0 0 .15em #000, 0 .05em .1em #000; }
  .chat i { display: inline-block; width: .42em; height: .42em; border-radius: 50%; margin-right: .35em; vertical-align: middle; }
  .caja { align-content: center; width: 100%; } small { font-size: .6em; white-space: nowrap; opacity: .85; } .caja b { font-size: 1.2em; } .num { font-variant-numeric: tabular-nums; white-space: nowrap; }
  .panel { width: 100%; justify-items: stretch; text-align: left; gap: .4em; } .panel strong { font-size: 1.6em; color: var(--acento); }
  .op { position: relative; display: flex; justify-content: space-between; padding: .25em .6em; border-radius: .3em; background: #0004; overflow: hidden; } .op i { position: absolute; inset: 0 auto 0 0; background: var(--acento); opacity: .55; transition: width .4s; } .op span, .op em { position: relative; font-style: normal; }
  iframe { width: 100%; height: 100%; border: 0; background: transparent; color-scheme: normal; }
  @keyframes -global-entrar { from { opacity: 0; transform: translateY(.5em); } }
  @keyframes -global-apagar { to { opacity: 0; } }
</style>
