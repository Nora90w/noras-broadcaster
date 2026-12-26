<script>
  // La página Salida. Se edita aparte y se aplica todo junto con Guardar.
  import { app, ajuste, cambio, avisar, enMarcha } from './nucleo/estado.svelte.js'
  import { SITIOS, RETRASO_MAX, espacioRetraso, minutos, kbpsDe, medirLienzo, conAlto, fraccion, FPS_COMUNES } from './nucleo/documento.js'
  import { t } from './nucleo/idioma.svelte.js'
  import { onDestroy } from 'svelte'
  import Formulario from './paneles/Formulario.svelte'
  const { invoke } = window.__TAURI__.core
  const marcha = $derived(enMarcha(''))
  const deSalida = (d) => JSON.parse(JSON.stringify({ salida: d.salida, fps: d.fps, fps_den: d.fps_den || 1, lienzos: d.lienzos.map((l) => ({ id: l.id, w: l.w, h: l.h, bitrate: l.bitrate || 0 })) }))
  const real = $derived(JSON.stringify(deSalida(app.doc)))
  let b = $state(app.borrador?.de === JSON.stringify(deSalida(app.doc)) ? app.borrador.b : deSalida(app.doc)), base = JSON.stringify(deSalida(app.doc)), vez = $state(0)
  // Si algo de esto cambió por otro lado, el borrador ya no parte de lo que hay.
  $effect(() => { if (real !== base) { base = real; b = JSON.parse(real); vez++ } })
  const sucio = $derived(JSON.stringify(b) !== real)
  $effect(() => { app.borrador = sucio ? { de: real, b: $state.snapshot(b) } : null })
  // Lo mismo que el documento, con lo que se está editando.
  const d = $derived({ ...app.doc, salida: b.salida, fps: b.fps, fps_den: b.fps_den, lienzos: app.doc.lienzos.map((l) => ({ ...l, ...b.lienzos.find((x) => x.id === l.id) })) })
  const aMano = (f) => { f(); b.salida.ritmo = 'propio' }
  // Perfiles de consumo: cambian lo que más pesa, y todo se puede retocar después.
  const RITMO = { ligero: { calidad: 'minimo', fps: 30, bitrate: 4500, alto: 720 }, equilibrado: { calidad: 'minimo', fps: 60, bitrate: 6000, alto: 1080 }, alto: { calidad: 'maxima', fps: 60, bitrate: 8000, alto: 1080 } }
  function ritmo(k) {
    const r = RITMO[k]
    if (r) { b.fps = r.fps; b.fps_den = 1; for (const l of b.lienzos) Object.assign(l, conAlto(l.w, l.h, r.alto)); Object.assign(b.salida, { calidad: r.calidad, bitrate: r.bitrate }) }
    b.salida.ritmo = k
  }
  const medidas = (l) => [[3840, 2160], [2560, 1440], [1920, 1080], [1664, 936], [1600, 900], [1280, 720], [960, 540], [854, 480]].map(([x, y]) => (l.w === l.h ? [y, y] : l.h > l.w ? [y, x] : [x, y]))
  const fps = $derived(b.fps / b.fps_den), lee = (x) => (Number.isInteger(x) ? x : +x.toFixed(2))
  const cods = $derived((app.tipos.codificadores ?? []).filter((c) => c.imagen && c.codec === b.salida.codec))
  const destinos = $derived(d.destinos.filter((x) => x.on).map((x) => ({ ...x, k: kbpsDe(d, x), max: SITIOS[x.sitio]?.max || 0 })))
  const espacio = $derived(espacioRetraso(d))
  const grande = $derived(b.salida.codec === 'h264' && d.lienzos.some((l) => l.on !== false && Math.max(l.w, l.h) > 4096))
  let programada = $state(false)
  invoke('gpu_programada').then((x) => (programada = x)).catch(() => {})
  function guardar() {
    if (marcha) return avisar(t('Detén la transmisión y la grabación para cambiar esto.'))
    const n = $state.snapshot(b), par = (x) => Math.min(8192, Math.max(64, Math.round((x || 0) / 2) * 2))
    n.salida.bitrate = n.salida.bitrate > 0 ? Math.min(300000, Math.max(100, Math.round(n.salida.bitrate))) : 6000
    // El tamaño de los lienzos y los fps se pueden deshacer con Ctrl+Z; lo demás no.
    cambio((x) => {
      const f = n.fps > 0 ? n.fps : 60
      Object.assign(x, { fps: f, fps_den: n.fps_den, fps_tipo: FPS_COMUNES.includes(`${f}/${n.fps_den}`) ? 'comun' : n.fps_den === 1 ? 'entero' : 'fraccion' })
      for (const l of x.lienzos) {
        const y = n.lienzos.find((q) => q.id === l.id)
        if (!y) continue
        if (l.w !== par(y.w) || l.h !== par(y.h)) medirLienzo(x, l, 0, par(y.w), par(y.h))
        if ((l.bitrate || 0) !== y.bitrate) l.bitrate = y.bitrate
      }
    })
    ajuste((x) => (x.salida = n.salida))
    app.borrador = null
    const l = app.doc.lienzos[0]
    avisar(t('Salida guardada: {0} × {1}, {2} fps, {3} kbps.', l.w, l.h, lee(app.doc.fps / app.doc.fps_den), app.doc.salida.bitrate))
  }
  onDestroy(() => { if (app.borrador) avisar(t('No guardaste los cambios de Salida.'), false, { texto: t('Guardar'), f: guardar }) })
  const descartar = () => { b = JSON.parse(real); vez++ }
</script>

{#snippet pie()}<div class="fila"><button class="principal" disabled={!sucio || marcha} onclick={guardar}>{t('Guardar cambios')}</button><button disabled={!sucio} onclick={descartar}>{t('Descartar')}</button><span class="tenue">{sucio ? t('Tienes cambios sin guardar.') : t('Todo está guardado.')}</span></div>{/snippet}

<h2>{t('Salida')}</h2>
<p class="tenue">{t('Cambia todo lo que quieras y pulsa Guardar una sola vez.')}</p>
<fieldset disabled={marcha}>
  {@render pie()}
  <div class="campo">{t('Rendimiento')}<div class="tres">{#each [['ligero', 'Ultra ligero', '720p, 30 fps'], ['equilibrado', 'Equilibrado', '1080p, 60 fps'], ['alto', 'Alto rendimiento', '1080p, 60 fps, más calidad'], ['propio', 'Personalizado', 'Lo que tú elijas']] as [k, n, s]}<button aria-pressed={(b.salida.ritmo || 'propio') === k} onclick={() => ritmo(k)}><b>{t(n)}</b><small>{t(s)}</small></button>{/each}</div></div>
  <h3>{t('Resolución')}</h3>
  {#each b.lienzos as l (l.id)}
    <div class="campo">{#if b.lienzos.length > 1}{app.doc.lienzos.find((x) => x.id === l.id)?.nombre}{/if}<div class="fila">
      <select aria-label={t('Resolución')} value={`${l.w}x${l.h}`} onchange={(e) => { const [w, h] = e.target.value.split('x').map(Number); aMano(() => Object.assign(l, { w, h })) }}>{#if !medidas(l).some(([w, h]) => w === l.w && h === l.h)}<option value={`${l.w}x${l.h}`}>{t('Personalizada')}</option>{/if}{#each medidas(l) as [w, h]}<option value={`${w}x${h}`}>{w} × {h}</option>{/each}</select>
      <input type="number" min="64" max="8192" aria-label={t('Ancho')} value={l.w} oninput={(e) => aMano(() => (l.w = Math.round(+e.target.value) || 0))} />×<input type="number" min="64" max="8192" aria-label={t('Alto')} value={l.h} oninput={(e) => aMano(() => (l.h = Math.round(+e.target.value) || 0))} />
    </div></div>
  {/each}
  {#if grande}<p class="aviso">{t('Con H.264 muchas tarjetas llegan hasta 4096 de ancho o alto. Para más, usa HEVC.')}</p>{/if}
  <p class="tenue">{t('Puedes escribir cualquier medida. Lo que tienes en tus escenas se acomoda solo.')}</p>
  <div class="campo">{t('Fotogramas por segundo (Hz)')}<div class="fila">{#each [24, 30, 48, 60, 120] as x}<button aria-pressed={fps === x} onclick={() => aMano(() => { b.fps = x; b.fps_den = 1 })}>{x}</button>{/each}<input type="number" min="1" max="1000" step="any" aria-label={t('Fotogramas por segundo (Hz)')} value={lee(fps)} oninput={(e) => { if (+e.target.value >= 1) aMano(() => ([b.fps, b.fps_den] = fraccion(+e.target.value))) }} /><span class="tenue">{t('u otro número')}</span></div></div>
  {#if fps > 60}<p class="tenue">{t('Las plataformas suelen mostrar hasta 60. Para transmitir, usa 60: con los mismos kbps, más fotogramas se ven más pixelados.')}</p>
  {:else if fps === 60}<p class="tenue">{t('Con 60, tu directo sale a 60 cuadros reales. La plataforma decide a cuánto lo muestra: si alguien lo ve a 30, debe elegir la calidad que termina en 60 en el reproductor.')}</p>{/if}
  <div class="campo">{t('Bitrate de video (kbps)')}<div class="fila"><input type="number" min="100" max="300000" aria-label={t('Bitrate de video (kbps)')} value={b.salida.bitrate} oninput={(e) => aMano(() => (b.salida.bitrate = Math.round(+e.target.value) || 0))} />{#each [3000, 4500, 6000, 8000, 12000] as x}<button aria-pressed={b.salida.bitrate === x} onclick={() => aMano(() => (b.salida.bitrate = x))}>{x}</button>{/each}</div></div>
  {#each destinos as x (x.id)}
    {#if x.max && x.k > x.max}<p class="aviso">{t('{0} recomienda no pasar de {1} kbps.', x.nombre, x.max)}</p>{/if}
    {#if x.bitrate > 0}<p class="tenue">{t('{0} usa su propia calidad: {1} kbps. Se cambia en Destinos.', x.nombre, x.k)}</p>{/if}
  {/each}
  {#each b.lienzos.filter((l) => l.bitrate > 0) as l (l.id)}<div class="fila"><span class="tenue">{t('El lienzo {0} tiene su propio bitrate: {1} kbps.', app.doc.lienzos.find((x) => x.id === l.id)?.nombre, l.bitrate)}</span><button onclick={() => (l.bitrate = 0)}>{t('Usar el de arriba')}</button></div>{/each}
  <h3>{t('Compresión y sonido')}</h3>
  <label class="campo">{t('Códec')}<select value={b.salida.codec} onchange={(e) => Object.assign(b.salida, { codec: e.target.value, codificador: 'auto' })}><option value="h264">{t('H.264 (sirve en todas las plataformas)')}</option><option value="hevc">HEVC</option><option value="av1">AV1</option></select></label>
  {#if b.salida.codec !== 'h264'}<div class="fila"><p class="tenue crece">{t('Recomendado: H.264. Con otro códec, la app comprime el video otra vez para Kick, Twitch, TikTok y Facebook, y gasta más.')}</p><button onclick={() => Object.assign(b.salida, { codec: 'h264', codificador: 'auto' })}>{t('Usar H.264 en todo')}</button></div>{/if}
  <label class="campo">{t('Codificador')}<select value={b.salida.codificador} onchange={(e) => (b.salida.codificador = e.target.value)}><option value="auto">{t('Automático: el que menos gasta en tu equipo')}</option>{#each cods as c}<option value={c.tipo}>{c.nombre}{c.grafica ? '' : ` (${t('usa el procesador')})`}</option>{/each}</select></label>
  <label class="campo">{t('Prioridad')}<select value={b.salida.calidad} onchange={(e) => aMano(() => (b.salida.calidad = e.target.value))}><option value="minimo">{t('Gastar lo mínimo')}</option><option value="equilibrado">{t('Equilibrado')}</option><option value="maxima">{t('Máxima calidad')}</option></select></label>
  <label class="campo">{t('Sonido (kbps)')}<select value={b.salida.audio} onchange={(e) => (b.salida.audio = +e.target.value)}>{#each [96, 128, 160, 192, 256, 320] as k}<option value={k}>{k}</option>{/each}</select></label>
  <label class="campo">{t('Retraso de la transmisión (segundos)')}<input type="number" min="0" max={RETRASO_MAX} value={b.salida.retraso} oninput={(e) => (b.salida.retraso = Math.min(RETRASO_MAX, Math.max(0, Math.round(+e.target.value) || 0)))} /></label>
  <div class="fila">{#each [0, 30, 60, 120, 300] as s}<button aria-pressed={b.salida.retraso === s} onclick={() => (b.salida.retraso = s)}>{s === 0 ? t('Sin retraso') : s < 60 ? `${s} s` : `${s / 60} min`}</button>{/each}</div>
  {#if b.salida.retraso}<p class="tenue">{t('El público ve tu juego {0} después. La calidad no cambia. Si se corta internet, el retraso no se acorta.', minutos(b.salida.retraso))}{Math.round(espacio.ram) ? ` ${t('Usa cerca de {0} MB de RAM con tus destinos encendidos.', Math.round(espacio.ram))}` : ''}{espacio.disco ? ` ${t('Otros {0} MB van a un archivo temporal que se borra solo.', Math.round(espacio.disco))}` : ''}</p>{/if}
  {#if b.salida.codificador !== 'auto'}
    {#key vez}<details><summary>{t('Opciones avanzadas de {0}', cods.find((c) => c.tipo === b.salida.codificador)?.nombre ?? '')}</summary><div class="avanzado"><Formulario pedir={{ codificador: true, tipo: b.salida.codificador, ajustes: { bitrate: b.salida.bitrate, ...(b.salida.avanzado[b.salida.codificador] ?? {}) } }} guardar={(k, v) => ((b.salida.avanzado[b.salida.codificador] ??= {})[k] = v)} />
      <button onclick={() => { delete b.salida.avanzado[b.salida.codificador]; vez++ }}>{t('Volver a las de fábrica')}</button></div></details>{/key}
  {/if}
  <h3>{t('Mientras juegas')}</h3>
  <label class="fila"><input type="checkbox" checked={b.salida.juego} onchange={(e) => (b.salida.juego = e.target.checked)} /> {t('Modo juego: dar prioridad a los FPS del juego')}</label>
  <p class="tenue">{t('Con otra ventana al frente, la vista previa baja a unos 10 cuadros por segundo, y el juego se copia solo las veces que el directo necesita. Lo que ven tus espectadores no baja.')}</p>
  {#if programada}<div class="campo">{t('¿La grabación se ve a tirones?')}<span class="tenue">{t('Windows tiene encendida la programación de GPU acelerada por hardware, que en algunos equipos traba la captura. Puedes apagarla y reiniciar.')}</span><button class="ancho" onclick={() => invoke('abrir_graficos').catch((e) => avisar(e, true))}>{t('Abrir la configuración de gráficos')}</button></div>{/if}
  {@render pie()}
</fieldset>

<style>
  fieldset { border: 0; margin: 0; padding: 0; display: grid; gap: 14px; min-width: 0; } .fila { flex-wrap: wrap; }
  .tres { display: grid; grid-template-columns: repeat(4, 1fr); gap: 8px; } .tres button { display: grid; gap: 2px; padding: 9px; } small { color: var(--tenue); }
  [aria-pressed='true'] { border-color: var(--verde); color: var(--claro); } .fila input[type='number'] { width: 92px; flex: none; } .fila select { width: auto; }
  h3 { margin: 8px 0 0; } p { margin: 0; } .aviso { color: var(--aviso); } .ancho { justify-self: start; }
  .avanzado { display: grid; gap: 10px; padding: 10px 0; } summary { cursor: pointer; }
</style>
