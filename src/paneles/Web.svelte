<script>
  // Propiedades de un enlace o widget.
  import { app, cambio } from '../nucleo/estado.svelte.js'
  import { chatAjeno } from '../nucleo/documento.js'
  import { WIDGETS } from '../nucleo/widgets.js'
  import { t } from '../nucleo/idioma.svelte.js'
  import Campo from './Campo.svelte'
  import Reloj from './Reloj.svelte'
  let { f } = $props()
  const { emit } = window.__TAURI__.event
  const m = $derived(WIDGETS[f.ajustes.clase])
  const conFondo = $derived((f.ajustes.opacidad ?? 0) > 0)
  let url = $state('')
  $effect(() => { url = f.ajustes.url ?? '' })
  const poner = (k, v) => cambio((d) => {
    // Al cambiar el tamaño de la página, la fuente conserva su escala en la escena.
    if (k === 'w' || k === 'h') for (const e of d.escenas) for (const i of e.elementos) if (i.fuente === f.id) i[k] = Math.round((i[k] * v) / f.ajustes[k])
    f.ajustes[k] = v
  }, k + f.id)
  function cargar() { let u = url.trim(); if (u && !/^https?:\/\//i.test(u)) u = 'https://' + u; url = u; poner('url', u) }
  const trad = (c) => ({ ...c, nombre: t(c.nombre), ...(c.de ? { de: c.de.map((o) => ({ ...o, nombre: t(o.nombre) })) } : {}) })
  const probar = () => emit('simular', { user: 'Nora', text: t('Así se ve un mensaje'), from: f.ajustes.de || 'Twitch', role: '' })
</script>

{#each m.campos as c (c.clave)}
  {#if c.clave === 'fondo'}<label class="fila"><input type="checkbox" checked={conFondo} onchange={(e) => poner('opacidad', e.target.checked ? 0.9 : 0)} /> {t('Con fondo')}</label>{/if}
  {#if !conFondo && (c.clave === 'fondo' || c.clave === 'opacidad')}<!-- Sin fondo, su color y su opacidad no hacen nada. -->
  {:else if c.clave === 'url'}
    <form class="campo" onsubmit={(e) => { e.preventDefault(); cargar() }}><label for="url">{t(c.nombre)}</label><div class="fila"><input id="url" type="text" placeholder="https://…" bind:value={url} /><button class="principal">{t('Cargar')}</button></div></form>
  {:else if c.clase === 'tono'}
    <label class="fila"><input type="color" value={f.ajustes[c.clave]} oninput={(e) => poner(c.clave, e.target.value)} /> {t(c.nombre)}</label>
  {:else if !(f.ajustes.clase === 'reloj' && c.clave === 'fin' && f.ajustes.modo !== 'atras')}<Campo c={trad(c)} valores={f.ajustes} {poner} />{/if}
  {#if f.ajustes.clase === 'reloj' && f.ajustes.modo !== 'hora' && c.clave === 'modo'}<Reloj {f} {poner} parte="marcha" />{#if f.ajustes.modo === 'atras'}<Reloj {f} {poner} parte="donaciones" /><b>{t('Aspecto')}</b>{/if}{/if}
{/each}
{#if f.ajustes.clase === 'chat'}<button onclick={probar}>{t('Probar')}</button>{/if}
{#if f.ajustes.clase === 'chat'}<p class="tenue">{t('Para ver cada chat por separado, agrega un chat en pantalla por plataforma.')}</p>{#if chatAjeno(app.doc).some((x) => x.id === f.id)}<p class="aviso">{t('Este chat sale en tu directo de Twitch con mensajes de otra plataforma, y Twitch no lo permite. Elige «Twitch» o ponlo en otro lienzo.')}</p>{/if}{/if}
{#if m.nota}<p class="tenue">{t(m.nota)}</p>{/if}

<style>
  fieldset { border: 0; margin: 0; padding: 0; display: grid; gap: 6px; } legend { padding: 0 0 4px; }
  input[type='color'] { width: 44px; height: 28px; padding: 2px; border: 1px solid var(--linea); border-radius: 5px; background: var(--hondo); flex: none; }
  input[type='number'] { width: 76px; } .aviso { color: var(--aviso); }
</style>
