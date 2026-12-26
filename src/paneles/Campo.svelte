<script>
  // Un campo del formulario que declara el motor. Se dibuja a sí mismo dentro de los grupos.
  import Yo from './Campo.svelte'
  import { app } from '../nucleo/estado.svelte.js'
  import { t } from '../nucleo/idioma.svelte.js'
  let { c, valores, poner, pulsar } = $props()
  const v = $derived(valores[c.clave])
  const id = $props.id()
  const { open, save } = window.__TAURI__.dialog
  // El motor guarda el color al revés: azul, verde, rojo.
  const hex = (n = 0) => '#' + [n & 255, (n >> 8) & 255, (n >> 16) & 255].map((x) => x.toString(16).padStart(2, '0')).join('')
  const num = (h, old = 0) => (((old >>> 24) << 24) | (parseInt(h.slice(5, 7), 16) << 16) | (parseInt(h.slice(3, 5), 16) << 8) | parseInt(h.slice(1, 3), 16)) >>> 0
  const filtros = (f) => (f ?? '').split(';;').map((x) => x.match(/^(.*?)\s*\(([^)]*)\)/)).filter(Boolean).map((m) => ({ name: m[1] || t('Archivos'), extensions: m[2].split(/\s+/).map((e) => e.replace(/^\*\.?/, '')).filter((e) => e && e !== '*') })).filter((x) => x.extensions.length)
  async function elegir(varios) {
    const r = c.modo === 'carpeta' ? await open({ directory: true }) : c.modo === 'guardar' ? await save({ filters: filtros(c.filtro) }) : await open({ multiple: varios, filters: filtros(c.filtro) })
    return r && (Array.isArray(r) ? r : [r]).map((x) => x.replaceAll('\\', '/'))
  }
  const claveLista = (x) => String(x)
  const lista = $derived(c.clase === 'varios' ? (Array.isArray(v) ? v : []) : [])
</script>

{#if c.clase === 'grupo'}
  <fieldset>
    <legend>{#if c.marca}<label class="fila"><input type="checkbox" checked={!!v} onchange={(e) => poner(c.clave, e.target.checked)} /> {c.nombre}</label>{:else}{c.nombre}{/if}</legend>
    {#if !c.marca || v}{#each c.de ?? [] as x (x.clave)}<Yo c={x} {valores} {poner} {pulsar} />{/each}{/if}
  </fieldset>
{:else if c.clase === 'si'}
  <label class="fila" title={c.ayuda}><input type="checkbox" checked={!!v} disabled={c.fijo} onchange={(e) => poner(c.clave, e.target.checked)} /> {c.nombre}</label>
{:else if c.clase === 'boton'}
  <button disabled={c.fijo} title={c.ayuda} onclick={() => pulsar?.(c.clave)}>{c.nombre}</button>
{:else if c.clase === 'texto' && c.modo === 'nota'}
  <p class="tenue nota">{(c.nombre || v || '').replace(/<[^>]*>/g, '')}</p>
{:else}
  <div class="campo" title={c.ayuda}>
    <label for={id}>{c.nombre}</label>
    {#if c.clase === 'lista'}
      {#if c.libre}
        <input {id} type="text" list="{id}l" value={v ?? ''} disabled={c.fijo} onchange={(e) => poner(c.clave, e.target.value)} /><datalist id="{id}l">{#each c.de ?? [] as o}<option value={o.v}>{o.nombre}</option>{/each}</datalist>
      {:else}
        <select {id} value={claveLista(v)} disabled={c.fijo} onchange={(e) => poner(c.clave, c.de.find((o) => claveLista(o.v) === e.target.value)?.v, true)}>
          {#if !c.de?.some((o) => claveLista(o.v) === claveLista(v))}<option value={claveLista(v)}>{v ? t('No disponible ahora') : t('Elige una opción')}</option>{/if}
          {#each c.de ?? [] as o}<option value={claveLista(o.v)} disabled={o.fijo}>{o.nombre}</option>{/each}
        </select>
      {/if}
    {:else if c.clase === 'entero' || c.clase === 'decimal'}
      <div class="fila">
        {#if c.barra}<input type="range" aria-label={c.nombre} min={c.min} max={c.max} step={c.paso || 'any'} value={v} disabled={c.fijo} oninput={(e) => poner(c.clave, +e.target.value)} />{/if}
        <input {id} type="number" class:chico={c.barra} min={c.min} max={c.max} step={c.paso || 'any'} value={v} disabled={c.fijo} onchange={(e) => poner(c.clave, Math.min(c.max, Math.max(c.min, +e.target.value || 0)))} />{#if c.unidad}<span class="tenue">{c.unidad}</span>{/if}
      </div>
    {:else if c.clase === 'color' || c.clase === 'color_alfa'}
      <div class="fila"><input {id} type="color" value={hex(v)} oninput={(e) => poner(c.clave, num(e.target.value, v))} />
        {#if c.clase === 'color_alfa'}<input type="range" min="0" max="255" value={(v ?? 0xff000000) >>> 24} aria-label={t('Opacidad')} title={t('Opacidad')} oninput={(e) => poner(c.clave, ((((v ?? 0) & 0xffffff) | (+e.target.value << 24)) >>> 0))} />{/if}</div>
    {:else if c.clase === 'archivo'}
      <div class="fila"><input {id} type="text" value={v ?? ''} onchange={(e) => poner(c.clave, e.target.value)} /><button aria-label={t('Buscar')} onclick={async () => { const r = await elegir(false); if (r) poner(c.clave, r[0]) }}>{t('Buscar')}</button></div>
    {:else if c.clase === 'letra'}
      <div class="fila"><input {id} type="text" list="{id}f" value={v?.face ?? ''} onchange={(e) => poner(c.clave, { ...v, face: e.target.value })} /><input type="number" class="chico" min="6" max="600" aria-label={t('Tamaño')} title={t('Tamaño')} value={v?.size ?? 64} onchange={(e) => poner(c.clave, { ...v, size: +e.target.value })} />
        <button aria-pressed={!!((v?.flags ?? 0) & 1)} title={t('Negrita')} onclick={() => { const f = (v?.flags ?? 0) ^ 1; poner(c.clave, { ...v, flags: f, style: f & 1 ? 'Bold' : 'Regular' }) }}><b>N</b></button><datalist id="{id}f">{#each app.tipos.letras ?? [] as l}<option value={l}></option>{/each}</datalist></div>
    {:else if c.clase === 'varios'}
      {#each lista as x, i}<div class="fila"><span class="corta crece" title={x.value ?? x}>{(x.value ?? x).split(/[\\/]/).pop()}</span><button class="icono" aria-label={t('Quitar')} onclick={() => poner(c.clave, lista.filter((_, j) => j !== i))}>×</button></div>{/each}
      <button {id} onclick={async () => { const r = await elegir(true); if (r) poner(c.clave, [...lista, ...r.map((value) => ({ value, hidden: false, selected: false }))]) }}>{t('Agregar archivos')}</button>
    {:else if c.clave === 'letra'}
      <input {id} type="text" list="{id}f" value={v ?? ''} onchange={(e) => poner(c.clave, e.target.value)} /><datalist id="{id}f">{#each app.tipos.letras ?? [] as l}<option value={l}></option>{/each}</datalist>
    {:else if c.modo === 'largo'}
      <textarea {id} rows="4" value={v ?? ''} oninput={(e) => poner(c.clave, e.target.value)}></textarea>
    {:else}
      <input {id} type={c.modo === 'secreto' ? 'password' : 'text'} autocomplete="off" value={v ?? ''} disabled={c.fijo} oninput={(e) => poner(c.clave, e.target.value)} />
    {/if}
  </div>
{/if}

<style>
  fieldset { border: 0; border-top: 1px solid var(--linea); margin: 4px 0 0; padding: 8px 0 0; display: grid; gap: 10px; min-width: 0; }
  legend { padding: 0 8px 0 0; font-weight: 600; }
  .chico { width: 76px !important; flex: none; }
  .nota { white-space: pre-line; overflow-wrap: anywhere; }
  input[type='color'] { width: 44px; height: 28px; padding: 2px; border: 1px solid var(--linea); border-radius: 5px; background: var(--hondo); flex: none; }
  [aria-pressed='true'] { color: var(--claro); border-color: var(--verde); }
</style>
