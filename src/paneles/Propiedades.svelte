<script>
  // Panel de la derecha: lo que se esté editando, sin tapar la vista previa.
  import { app, cambio, ajuste, avisar, fuente, lienzoActual, uid } from '../nucleo/estado.svelte.js'
  import { elegido, renombrar, moverEn, menu, colocar, estiloDeTexto } from '../nucleo/acciones.svelte.js'
  import { SITIOS, codecPara, estilos } from '../nucleo/documento.js'
  import { t } from '../nucleo/idioma.svelte.js'
  import Formulario from './Formulario.svelte'
  import Web from './Web.svelte'
  import Icono from '../nucleo/Icono.svelte'
  const { invoke } = window.__TAURI__.core
  const p = $derived(app.panel)
  const f = $derived(p?.fuente ? fuente(p.fuente) : null)
  const e = $derived(elegido())
  const tipo = $derived(app.tipos.fuentes?.find((x) => x.tipo === f?.tipo))
  const d = $derived(p?.clase === 'destino' ? app.doc.destinos.find((x) => x.id === p.id) : null)
  let abierto = $state(null), clave = $state('')
  const PESTANAS = $derived(f ? [['propiedades', 'Propiedades'], ['filtros', 'Filtros'], ...(tipo?.sonido ? [['audio', 'Sonido']] : []), ...(e && !f.global ? [['posicion', 'Posición']] : [])] : e ? [['posicion', 'Posición']] : [])
  function agregarFiltro() {
    const l = app.tipos.filtros.filter((x) => (x.imagen && tipo.imagen && !(x.camara && !x.sonido && !/dshow|v4l2|ffmpeg_source/.test(f.tipo))) || (x.sonido && !x.imagen && tipo.sonido))
    menu(l.map((x) => ({ text: x.nombre, f: () => { const id = uid(); cambio(() => f.filtros.push({ id, tipo: x.tipo, nombre: x.nombre, on: true, ajustes: {} })); abierto = id } })))
  }
  // La viveza es un filtro de color como los demás, con un mando a la vista. En cero se quita y no gasta nada.
  const color = $derived(f?.filtros.find((x) => x.id === 'color-' + f.id))
  const viveza = (v) => cambio(() => {
    if (!v) f.filtros = f.filtros.filter((x) => x.id !== 'color-' + f.id)
    else if (color) { color.ajustes.saturation = v / 100; color.on = true }
    else f.filtros.push({ id: 'color-' + f.id, tipo: 'color_filter_v2', nombre: t('Viveza de los colores'), on: true, ajustes: { saturation: v / 100 } })
  }, 'color' + f.id)
  const num = (k, v) => cambio(() => (e[k] = Math.round(+v || 0)), k + e.id)
  async function guardarClave() {
    try { const r = await invoke('poner_clave', { id: d.id, clave }); app.claves = clave.trim() ? [...new Set([...app.claves, d.id])] : app.claves.filter((x) => x !== d.id); clave = ''; delete app.fallos[d.id]; avisar(r === 'archivo' ? t('Clave guardada en un archivo que solo puede leer tu usuario. Tu sistema no tiene un llavero abierto.') : t('Clave guardada en el almacén seguro de tu sistema.')) } catch (x) { avisar(x, true) }
  }
  const AYUDA = {
    Kick: 'En Kick: Ajustes del canal, Stream key. Copia la dirección y la clave.', TikTok: 'TikTok solo da dirección y clave a cuentas con acceso a LIVE desde programas. Cambian en cada directo.',
    Twitch: 'En Twitch: Panel del creador, Ajustes, Transmisión.', YouTube: 'En YouTube Studio: Crear, Emitir en directo.', Facebook: 'En Facebook: Live Producer, Software de streaming.',
  }
</script>

{#if d}
  <div class="cuerpo">
    <h3>{d.nombre}</h3>
    {#if AYUDA[d.sitio]}<p class="tenue">{t(AYUDA[d.sitio])}</p><button onclick={() => invoke('abrir_panel', { sitio: d.sitio }).catch((x) => avisar(x, true))}>{t('Abrir esa página')}</button>{/if}
    {#if d.sitio === 'Kick'}<p><b>{t('Kick funciona solo en H.264.')}</b> {t('La app ya lo envía así, aunque elijas otro códec.')}</p>{/if}
    <label class="campo">{t('Nombre')}<input type="text" value={d.nombre} oninput={(v) => ajuste(() => (d.nombre = v.target.value))} /></label>
    <label class="campo">{t('Servidor')}<input type="text" placeholder="rtmps://…" value={d.url} oninput={(v) => ajuste(() => (d.url = v.target.value.trim()))} /></label>
    {#if d.sitio === 'Twitch' && /^rtmp:\/\/live\.twitch\.tv\/app\/?$/.test(d.url)}<p class="aviso">{t('Esta dirección envía tu clave sin cifrar.')}</p><button disabled={!!app.salidas['directo:' + d.id]} onclick={() => ajuste(() => (d.url = SITIOS.Twitch.url))}>{t('Usar la conexión cifrada')}</button>{/if}
    <form class="campo" onsubmit={(v) => { v.preventDefault(); guardarClave() }}><label for="clave">{t('Clave de transmisión')}</label><div class="fila"><input id="clave" type="password" autocomplete="off" bind:value={clave} placeholder={app.claves.includes(d.id) ? t('Guardada. Escribe otra para cambiarla') : ''} /><button class="principal">{t('Guardar')}</button></div></form>
    <label class="campo">{t('Lienzo')}<select value={d.lienzo} onchange={(v) => ajuste((x) => { d.lienzo = v.target.value; x.lienzos.find((l) => l.id === d.lienzo).on = true })}>{#each app.doc.lienzos as l}<option value={l.id}>{l.nombre} ({l.w}×{l.h})</option>{/each}</select></label>
    <label class="campo">{t('Calidad propia (kbps)')}<input type="number" min="0" max="51000" step="500" placeholder={t('La misma que los demás')} value={d.bitrate || ''} onchange={(v) => ajuste(() => (d.bitrate = +v.target.value || 0))} /></label>
    {#if d.bitrate}<p class="tenue">{t('Una calidad distinta obliga a comprimir el video otra vez y gasta más.')}</p>{/if}
    {#if SITIOS[d.sitio]?.max && (d.bitrate || app.doc.salida.bitrate) > SITIOS[d.sitio].max}<p class="aviso">{t('{0} recomienda no pasar de {1} kbps.', d.sitio, SITIOS[d.sitio].max)}</p>{/if}
    {#if d.sitio !== 'Kick' && codecPara(d, app.doc.salida.codec) !== app.doc.salida.codec}<p class="tenue">{t('Este destino sale en H.264 aunque en Ajustes haya otro códec.')}</p>{/if}
  </div>
{:else if p && (f || e)}
  <nav>{#each PESTANAS as [k, n]}<button aria-pressed={p.clase === k} onclick={() => (app.panel = { ...p, clase: k, fuente: f?.id })}>{t(n)}</button>{/each}</nav>
  <div class="cuerpo">
    {#if f && p.clase !== 'propiedades'}<h3 class="corta">{f.nombre}</h3>{/if}
    {#if p.clase === 'propiedades' && f}
      {@const uno = e?.fuente === f.id ? e : null}
      <label class="campo">{t('Nombre')}<input type="text" value={uno?.nombre || f.nombre} oninput={(v) => renombrar(uno, f, v.target.value)} /></label>
      {#if f.tipo.startsWith('text_')}
        {@const mov = f.filtros.find((x) => x.id === 'mov-' + f.id && x.on !== false)}
        <label class="campo">{t('Estilo')}<select value="" onchange={(v) => { estiloDeTexto(f.id, v.target.value); v.target.value = '' }}><option value="" disabled>{t('Cambiar el estilo')}</option>{#each estilos(app.sistema).filter((x) => !x.nuevo) as x}<option value={x.id}>{t(x.nombre)}</option>{/each}</select></label>
        {#if mov}<label class="campo">{t('Velocidad del movimiento')}<input type="range" min="-400" max="400" step="10" value={mov.ajustes.speed_x ?? 0} oninput={(v) => cambio(() => (mov.ajustes.speed_x = +v.target.value), mov.id)} /></label>{/if}
      {/if}
      {#if f.tipo === 'web'}<Web {f} />{:else}<Formulario pedir={{ fuente: f.id }} guardar={(k, v) => cambio(() => (f.ajustes[k] = v), k + f.id)} />{/if}
      {#if tipo?.imagen && f.tipo !== 'web'}
        <label class="campo">{t('Viveza de los colores')} {Math.round((color?.on ? color.ajustes.saturation ?? 0 : 0) * 100)} %<input type="range" min="0" max="100" step="5" value={(color?.on ? color.ajustes.saturation ?? 0 : 0) * 100} oninput={(v) => viveza(+v.target.value)} /></label>
        {#if /game|window|monitor/.test(f.tipo)}<p class="tenue">{t('Con el Motor de Nora, el color que pusiste en NVIDIA se copia solo. Con AMD o Intel, súbelo aquí hasta que la vista previa se parezca a tu juego.')}</p>{/if}
      {/if}
    {:else if p.clase === 'filtros' && f}
      {#each f.filtros as x, i (x.id)}
        <div class="filtro">
          <div class="fila">
            <input type="checkbox" checked={x.on} aria-label={t('Activar {0}', x.nombre)} onchange={(v) => cambio(() => (x.on = v.target.checked))} />
            <button class="nombre crece corta" aria-expanded={abierto === x.id} onclick={() => (abierto = abierto === x.id ? null : x.id)}>{x.nombre}</button>
            <button class="icono" aria-label={t('Subir')} title={t('Subir')} disabled={!i} onclick={() => cambio(() => moverEn(f.filtros, i, i - 1))}><Icono n="arriba" t={14} /></button>
            <button class="icono" aria-label={t('Bajar')} title={t('Bajar')} disabled={i === f.filtros.length - 1} onclick={() => cambio(() => moverEn(f.filtros, i, i + 1))}><Icono n="abajo" t={14} /></button>
            <button class="icono" aria-label={t('Quitar')} title={t('Quitar')} onclick={() => cambio(() => f.filtros.splice(i, 1))}><Icono n="cerrar" t={14} /></button>
          </div>
          {#if abierto === x.id}<div class="campos"><Formulario pedir={{ fuente: f.id, filtro: x.id }} guardar={(k, v) => cambio(() => (x.ajustes[k] = v), k + x.id)} /></div>{/if}
        </div>
      {:else}<p class="tenue">{t('Sin filtros. Se aplican en orden, de arriba hacia abajo.')}</p>{/each}
      <button onclick={agregarFiltro}>{t('Agregar filtro')}</button>
    {:else if p.clase === 'audio' && f}
      {@const a = f.audio}
      <label class="campo">{t('Balance')}<input type="range" min="0" max="1" step="0.01" value={a.balance ?? 0.5} oninput={(v) => cambio(() => (a.balance = +v.target.value), 'bal' + f.id)} ondblclick={() => cambio(() => (a.balance = 0.5))} /></label>
      <label class="campo">{t('Retraso (ms)')}<input type="number" min="-950" max="20000" step="10" value={a.retraso ?? 0} onchange={(v) => cambio(() => (a.retraso = +v.target.value || 0))} /></label>
      <label class="fila"><input type="checkbox" checked={!!a.mono} onchange={(v) => cambio(() => (a.mono = v.target.checked))} /> {t('Mezclar a un solo canal')}</label>
      <div class="campo">{t('Pistas de grabación')}<div class="fila">{#each [0, 1, 2, 3, 4, 5] as n}<label class="pista"><input type="checkbox" checked={!!((a.pistas ?? 1) & (1 << n))} onchange={() => cambio(() => (a.pistas = (a.pistas ?? 1) ^ (1 << n)))} />{n + 1}</label>{/each}</div></div>
      <p class="tenue">{t('La pista 1 es la que se transmite. Las demás sirven para editar cada sonido por separado en la grabación.')}</p>
      <label class="campo">{t('Escucharlo en tus audífonos')}<select value={a.escuchar ?? 0} onchange={(v) => cambio(() => (a.escuchar = +v.target.value))}><option value={0}>{t('No')}</option><option value={1}>{t('Solo yo')}</option><option value={2}>{t('Yo y la transmisión')}</option></select></label>
    {:else if p.clase === 'posicion' && e}
      <div class="cuatro">{#each [['x', 'X'], ['y', 'Y'], ['w', 'Ancho'], ['h', 'Alto']] as [k, n]}<label class="campo">{t(n)}<input type="number" value={Math.round(e[k])} onchange={(v) => num(k, v.target.value)} /></label>{/each}</div>
      <label class="campo">{t('Giro (grados)')}<input type="number" min="0" max="360" value={e.giro ?? 0} onchange={(v) => num('giro', ((+v.target.value % 360) + 360) % 360)} /></label>
      <label class="campo">{t('Encaje')}<select value={e.encaje} onchange={(v) => cambio(() => (e.encaje = v.target.value))}><option value="dentro">{t('Entera, sin deformar')}</option><option value="llenar">{t('Llenar y recortar lo que sobra')}</option><option value="estirar">{t('Estirar')}</option><option value="original">{t('Tamaño original como máximo')}</option></select></label>
      <h3>{t('Recorte')}</h3>
      <div class="cuatro">{#each [['izq', 'Izquierda'], ['arr', 'Arriba'], ['der', 'Derecha'], ['aba', 'Abajo']] as [k, n]}<label class="campo">{t(n)}<input type="number" min="0" value={e[k]} onchange={(v) => num(k, Math.max(0, v.target.value))} /></label>{/each}</div>
      <button onclick={() => (app.eligiendo = true)}>{app.eligiendo ? t('Arrastra sobre la vista previa…') : t('Elegir una parte')}</button>
      <label class="campo">{t('Mezcla')}<select value={e.mezcla ?? 'normal'} onchange={(v) => cambio(() => (e.mezcla = v.target.value))}>{#each [['normal', 'Normal'], ['sumar', 'Sumar'], ['restar', 'Restar'], ['trama', 'Trama'], ['multiplicar', 'Multiplicar'], ['aclarar', 'Aclarar'], ['oscurecer', 'Oscurecer']] as [k, n]}<option value={k}>{t(n)}</option>{/each}</select></label>
      <label class="campo">{t('Suavizado al cambiar de tamaño')}<select value={e.escala ?? 'auto'} onchange={(v) => cambio(() => (e.escala = v.target.value))}>{#each [['auto', 'Automático'], ['punto', 'Ninguno (píxeles)'], ['bilineal', 'Bilineal'], ['bicubico', 'Bicúbico'], ['lanczos', 'Lanczos'], ['area', 'Área']] as [k, n]}<option value={k}>{t(n)}</option>{/each}</select></label>
      <button onclick={() => colocar('reiniciar')}>{t('Quitar recorte y giro')}</button>
    {/if}
  </div>
{:else}
  <p class="tenue vacio">{t('Haz doble clic en una fuente para ver sus propiedades, filtros y posición.')}</p>
{/if}

<style>
  nav { display: flex; gap: 2px; padding: 6px 6px 0; flex-wrap: wrap; }
  nav button { background: none; padding: 4px 9px; }
  nav button[aria-pressed='true'] { background: var(--alza); color: var(--claro); }
  .cuerpo { padding: 10px; display: grid; gap: 11px; align-content: start; overflow: auto; flex: 1; }
  .cuerpo > :global(*) { min-width: 0; }
  .cuatro { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; }
  .filtro { border-bottom: 1px solid var(--linea); padding-bottom: 6px; }
  .filtro .nombre { background: none; text-align: left; padding: 4px; }
  .campos { display: grid; gap: 10px; padding: 8px 2px 8px 22px; }
  .pista { display: grid; justify-items: center; gap: 2px; }
  .aviso { color: var(--aviso); }
  .vacio { padding: 12px; }
</style>
