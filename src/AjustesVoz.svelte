<script>
  // Elegir y descargar voces del bot.
  import { app, ajuste, avisar } from './nucleo/estado.svelte.js'
  import { lasVoces, lasPropias, alCambiarVoces } from './nucleo/voz.js'
  import { COMPACTAS } from './nucleo/idiomas.js'
  import { t } from './nucleo/idioma.svelte.js'
  const { invoke } = window.__TAURI__.core, { listen } = window.__TAURI__.event
  const b = $derived(app.doc.chat.bot)
  let voces = $state(lasVoces()), propias = $state.raw(lasPropias()), bajando = $state(''), parte = $state(0), cual = $state('')
  $effect(() => alCambiarVoces(() => { voces = lasVoces(); propias = lasPropias() }))
  $effect(() => { const f = listen('bajando-voz', (e) => { bajando = e.payload.id; parte = e.payload.parte }); return () => f.then((x) => x()) })
  const nombres = $derived(new Intl.DisplayNames([app.doc.interfaz.idioma], { type: 'language' }))
  const nombre = (c) => { let n; try { n = nombres.of(c) } catch {} n = !n || n === c ? c : n; return n[0].toUpperCase() + n.slice(1) }
  const orden = (l) => l.sort((x, y) => x[1].localeCompare(y[1]))
  const otras = $derived(propias.nuevas?.voces ? propias.nuevas : { voces: [], idiomas: [] })
  // Las compactas suenan a robot: solo se ofrecen para los idiomas que no tienen una voz mejor.
  const mejores = $derived(new Set([...otras.idiomas, ...propias.naturales.map((v) => v.idioma.slice(0, 2)), ...(otras.idiomas.length ? ['cmn', 'nb'] : [])]))
  const compactas = $derived(propias.compacta ? orden(COMPACTAS.filter((c) => 'compacta:' + c === b.voz || !mejores.has(c.split('-')[0]) || c === 'cmn').map((c) => ['compacta:' + c, nombre(c)])) : [])
  const texto = (v) => `${nombre(v.idioma)}, ${v.nombre}`
  const puestas = $derived(propias.naturales.filter((v) => v.puesta))
  const nuevas = $derived(orden(propias.naturales.filter((v) => !v.puesta).map((v) => [v.id, texto(v), v])))
  const elegida = $derived(nuevas.find(([id]) => id === cual)?.[2])
  const poner = (v) => ajuste((d) => (d.chat.bot.voz = v))
  async function bajarNuevas() {
    bajando = 'nuevas'; parte = 0
    try { await invoke('voz_bajar', { id: 'nuevas' }); poner('nueva:' + otras.voces[0].id); avisar(t('Voces descargadas. El bot ya las usa.')) } catch (e) { avisar(e, true) }
    bajando = ''
  }
  async function borrarNuevas() { try { await invoke('voz_quitar', { id: 'nuevas' }); if (b.voz.startsWith('nueva:')) poner('') } catch (e) { avisar(e, true) } }
  async function bajar() {
    const id = cual; bajando = id; parte = 0
    try { await invoke('voz_bajar', { id }); poner('natural:' + id); cual = ''; avisar(t('Voz descargada. El bot ya la usa.')) } catch (e) { avisar(e, true) }
    bajando = ''
  }
  async function borrar(id) { try { await invoke('voz_quitar', { id }); if (b.voz === 'natural:' + id) poner('') } catch (e) { avisar(e, true) } }
</script>

<label class="campo">{t('Voz')}<select value={b.voz} onchange={(e) => poner(e.target.value)}>
  <option value="">{t('Automática')}</option>
  {#if otras.puestas}<optgroup label={t('Nuevas, las que mejor suenan')}>{#each otras.voces as v (v.id)}<option value={'nueva:' + v.id}>{t(v.nombre)}</option>{/each}</optgroup>{/if}
  {#if puestas.length}<optgroup label={t('Naturales')}>{#each puestas as v (v.id)}<option value={'natural:' + v.id}>{texto(v)}</option>{/each}</optgroup>{/if}
  {#if voces.length}<optgroup label={t('De tu equipo')}>{#each voces as [n, l]}<option value={n}>{n} ({l})</option>{/each}</optgroup>{/if}
  {#if compactas.length}<optgroup label={t('Compactas, ya incluidas')}>{#each compactas as [v, n] (v)}<option value={v}>{n}</option>{/each}</optgroup>{/if}
</select></label>
<p class="tenue">{t('El bot reconoce el idioma de cada mensaje y lo lee con una voz de ese idioma. Con mensajes muy cortos puede equivocarse.')}</p>
{#if otras.voces.length && !otras.puestas && !bajando}
  <button class="ancho principal" onclick={bajarNuevas}>{t('Descargar las voces nuevas ({0} MB)', otras.mb)}</button>
  <p class="tenue">{t('Son {0} voces que hablan {1} idiomas. Son gratis y se bajan una sola vez, de Hugging Face. Usan memoria solo mientras hablan.', otras.voces.length, otras.idiomas.length)}</p>
{:else if otras.puestas}<div class="fila"><span class="crece">{t('Voces nuevas')} <span class="tenue">{otras.mb} MB</span></span><button onclick={borrarNuevas}>{t('Borrar voces')}</button></div>{/if}
{#if otras.puestas && (!b.voz || b.voz.startsWith('nueva:'))}<p class="tenue">{t('Esta voz la genera una computadora (Supertonic 3). Cuéntalo en tu canal si alguien puede confundirla con una persona.')}</p>{/if}
<label class="campo">{t('Voces para otros idiomas')}<select bind:value={cual} disabled={!!bajando}><option value="">{t('Elige un idioma')}</option>{#each nuevas as [id, n, v] (id)}<option value={id}>{n} ({v.mb} MB)</option>{/each}</select></label>
{#if bajando}<progress max="100" value={parte} aria-label={t('Descargando')}></progress><p class="tenue">{t('Descargando')} {parte} %</p>
{:else if elegida}
  <p class="tenue">{t('Se descarga de Hugging Face. Licencia: {0}.', elegida.licencia)}{#if !propias.motor}{' '}{t('La primera vez suma unos 25 MB del programa que la hace hablar.')}{/if}</p>
  <button class="ancho" onclick={bajar}>{t('Descargar')}</button>
{/if}
{#each puestas as v (v.id)}<div class="fila"><span class="crece">{texto(v)} <span class="tenue">{v.mb} MB</span></span><button onclick={() => borrar(v.id)}>{t('Borrar voz')}</button></div>{/each}

<style>
  progress { width: 100%; height: 6px; accent-color: var(--verde); }
  .ancho { width: auto; justify-self: start; align-self: start; }
</style>
