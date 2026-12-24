<script>
  import { app, ajuste, cambio, avisar, motor, uid, enMarcha, enviar, usarH264 } from './nucleo/estado.svelte.js'
  import { JUEGOS, nombres, usar, crear, renombrar, borrar, exportar, importar } from './nucleo/juegos.svelte.js'
  import { buscar } from './nucleo/menus.js'
  import { t, IDIOMAS } from './nucleo/idioma.svelte.js'
  import { RETRASO_MAX, espacioRetraso, minutos } from './nucleo/documento.js'
  import AjustesMacros from './AjustesMacros.svelte'
  import AjustesRemoto from './AjustesRemoto.svelte'
  import AjustesChat from './AjustesChat.svelte'
  import Formulario from './paneles/Formulario.svelte'
  import Calidad from './paneles/Calidad.svelte'
  const { invoke } = window.__TAURI__.core
  const { open } = window.__TAURI__.dialog
  const PAGINAS = [['general', 'General'], ['salida', 'Salida'], ['video', 'Video y lienzos'], ['grabar', 'Grabación'], ['sonido', 'Sonido'], ['chat', 'Chat y bot'], ['macros', 'Botones y macros'], ['remoto', 'Control remoto'], ['atajos', 'Atajos'], ['perfiles', 'Perfiles y colecciones'], ['acerca', 'Diagnóstico']]
  const d = $derived(app.doc), marcha = $derived(enMarcha(''))
  let programada = $state(false)
  invoke('gpu_programada').then((x) => (programada = x)).catch(() => {})
  const FPS = [['10/1', '10'], ['20/1', '20'], ['24000/1001', '24 NTSC'], ['24/1', '24'], ['25/1', '25 PAL'], ['30000/1001', '29.97'], ['30/1', '30'], ['48/1', '48'], ['50/1', '50 PAL'], ['60000/1001', '59.94'], ['60/1', '60'], ['120/1', '120'], ['144/1', '144'], ['165/1', '165'], ['240/1', '240'], ['360/1', '360']]
  function fraccion(f, n, e) {
    f = Math.round(f); n = Math.round(n)
    if (!(f > 0 && n > 0 && f / n >= 1 && f / n <= 1000)) { e.target.value = e.target.min === '1' && e.target.ariaLabel === t('Denominador') ? d.fps_den : d.fps; return avisar(t('Los fotogramas por segundo van de 1 a 1000.')) }
    ajuste((x) => { x.fps = f; x.fps_den = n })
  }
  /** MB que ocupa la repetición. Con QP propio depende de la imagen; con la calidad de la grabación en QP, va a unos kbps de media (codificar.rs). */
  const clip = $derived.by(() => {
    const r = d.repeticion, g = r.calidad === 'grabar' ? d.grabar : r, l = d.lienzos[0], ligera = Math.round(Math.min(80000, Math.max(8000, l.w * l.h * d.fps / (d.fps_den || 1) / 1e6 * 225))), k = g.calidad === 'alta' ? (g === r ? 0 : ligera) : g.calidad === 'kbps' ? g.bitrate : d.salida.bitrate
    return k && Math.ceil((k + (d.grabar.audio || d.salida.audio)) * r.segundos / 8000)
  })
  const VIVOS = ['mkv', 'mp4', 'mov', 'ts', 'flv'], DESPUES = ['avi', 'webm', 'gif', 'mp3', 'm4a', 'wav', 'flac', 'opus']
  const cods = $derived((app.tipos.codificadores ?? []).filter((c) => c.imagen && c.codec === d.salida.codec))
  const alternar = (f, parte = 'grabar') => ajuste((x) => { const l = x[parte].formatos; x[parte].formatos = l.includes(f) ? l.filter((y) => y !== f) : [...l, f]; if (!x[parte].formatos.length) x[parte].formatos = [parte === 'grabar' ? 'mkv' : 'mp4'] })
  // Perfiles de consumo: cambian lo que más pesa, y todo se puede retocar después.
  const RITMO = { ligero: { calidad: 'minimo', fps: 30, bitrate: 4500, alto: 720 }, equilibrado: { calidad: 'minimo', fps: 60, bitrate: 6000, alto: 1080 }, alto: { calidad: 'maxima', fps: 60, bitrate: 8000, alto: 1080 } }
  function ritmo(k) {
    if (marcha) return avisar(t('Detén la transmisión y la grabación para cambiar esto.'))
    const r = RITMO[k]
    cambio((x) => { x.fps = r.fps; x.fps_den = 1; x.fps_tipo = 'comun'; x.lienzos.forEach((l) => medir(x, l, r.alto)) })
    ajuste((x) => Object.assign(x.salida, { calidad: r.calidad, bitrate: r.bitrate, ritmo: k }))
  }
  /** Cambia el tamaño de un lienzo y lleva todo lo que tiene a la nueva escala. */
  function medir(x, l, alto, w, h) {
    if (alto) { const k = alto / Math.min(l.w, l.h); w = Math.round((l.w * k) / 4) * 4; h = Math.round((l.h * k) / 2) * 2 }
    w = Math.max(64, Math.min(8192, w)); h = Math.max(64, Math.min(8192, h))
    const kx = w / l.w, ky = h / l.h
    x.escenas.filter((e) => e.lienzo === l.id).forEach((e) => e.elementos.forEach((i) => { i.x = Math.round(i.x * kx); i.y = Math.round(i.y * ky); i.w = Math.round(i.w * kx); i.h = Math.round(i.h * ky) }))
    l.w = w; l.h = h
  }
  function agregarLienzo() {
    const id = uid(), e = uid(), g = d.escenas.find((x) => x.lienzo === d.lienzos[0].id)
    ajuste((x) => { x.lienzos.push({ id, nombre: t('Cuadrado'), w: 1080, h: 1080, on: true, escena: e }); x.escenas.push({ id: e, nombre: g.nombre, lienzo: id, grupo: g.grupo, elementos: g.elementos.slice(0, 1).map((i) => ({ ...$state.snapshot(i), id: uid(), x: 0, y: 0, w: 1080, h: 1080, encaje: 'llenar' })) }) })
  }
  const quitarLienzo = (l) => ajuste((x) => { x.lienzos = x.lienzos.filter((y) => y.id !== l.id); x.escenas = x.escenas.filter((y) => y.lienzo !== l.id); x.destinos.forEach((y) => { if (y.lienzo === l.id) y.lienzo = x.lienzos[0].id }); if (app.lienzo === l.id) app.lienzo = x.lienzos[0].id })

  const espacio = $derived(espacioRetraso(app.doc))
  const memoria = $derived(Math.round(espacio.ram))
  const ACCIONES = $derived([['todo', 'Empezar o detener todo'], ['transmitir', 'Transmitir'], ['grabar', 'Grabar'], ['pausar', 'Pausar grabación'], ['guardar_repeticion', 'Guardar repetición'], ['foto', 'Tomar una foto'], ...(d.atajos.mudo ? [['mudo', 'Silenciar micrófono']] : []), ...d.fuentes.filter((f) => f.global).map((f) => ['mudo:' + f.id, t('Silenciar {0}', f.nombre)]), ...d.escenas.filter((e) => e.lienzo === d.lienzos[0].id && !e.esGrupo).map((e) => ['escena:' + e.id, t('Ir a {0}', e.nombre)]), ...d.macros.map((m) => ['macro:' + m.id, m.nombre])])
  const bonito = (k) => (k ?? '').replaceAll('+', ' + ').replace(/Key|Digit/g, '')
  function tecla(e, a) {
    e.preventDefault(); e.stopPropagation()
    if (['Backspace', 'Delete', 'Escape'].includes(e.key)) return ajuste((x) => delete x.atajos[a])
    if (/^(Control|Shift|Alt|Meta)/.test(e.key)) return
    const m = [e.ctrlKey && 'Control', e.altKey && 'Alt', e.shiftKey && 'Shift', e.metaKey && 'Super'].filter(Boolean)
    // Una letra suelta como atajo global impediría escribirla en cualquier programa.
    if (!m.length && /^(Key|Digit|Space|Enter|Arrow)/.test(e.code)) return avisar(t('Combina esa tecla con Ctrl, Alt o Shift.'))
    const k = [...m, e.code].join('+')
    ajuste((x) => { for (const y in x.atajos) if (x.atajos[y] === k) delete x.atajos[y]; x.atajos[a] = k })
  }

  /** Botón del medio y los dos de los lados. Con los nombres de OBS: Mouse3, Mouse4 y Mouse5. */
  function raton(e, a) {
    const n = { 1: 3, 3: 4, 4: 5 }[e.button]
    if (!n || app.sistema !== 'windows') return
    e.preventDefault()
    const k = [e.ctrlKey && 'Control', e.altKey && 'Alt', e.shiftKey && 'Shift', `Mouse${n}`].filter(Boolean).join('+')
    ajuste((x) => { for (const y in x.atajos) if (x.atajos[y] === k) delete x.atajos[y]; x.atajos[a] = k })
  }

  let registro = $state('')
  $effect(() => { if (app.pagina === 'acerca') invoke('registro').then((r) => (registro = r)) })
  const nota = $derived(marcha ? t('Algunos ajustes se bloquean mientras transmites o grabas.') : '')
</script>

{#snippet opciones(l)}{#each l as [k, n]}<label class="fila"><input type="checkbox" checked={d.interfaz[k]} onchange={(e) => ajuste((x) => (x.interfaz[k] = e.target.checked))} /> {t(n)}</label>{/each}{/snippet}
<div class="ajustes" role="dialog" aria-label={t('Ajustes')}>
  <nav>{#each PAGINAS as [k, n]}<button aria-pressed={app.pagina === k} onclick={() => (app.pagina = k)}>{t(n)}</button>{/each}<span class="crece"></span><button class="principal" onclick={() => (app.pagina = null)}>{t('Volver al estudio')}</button></nav>
  <div class="hoja">
    {#if nota}<p class="tenue">{nota}</p>{/if}
    {#if app.pagina === 'general'}
      <h2>{t('General')}</h2>
      <label class="campo">Idioma / Language<select value={d.interfaz.idioma} onchange={(e) => ajuste((x) => (x.interfaz.idioma = e.target.value))}>{#each IDIOMAS as [k, n]}<option value={k}>{n}</option>{/each}</select><span class="tenue">{t('Las opciones de cada fuente cambian de idioma al volver a abrir la app.')}</span></label>
      <label class="campo">{t('Tema')}<select value={d.interfaz.tema} onchange={(e) => ajuste((x) => (x.interfaz.tema = e.target.value))}><option value="oscuro">{t('Oscuro')}</option><option value="claro">{t('Claro')}</option></select></label>
      <label class="campo">{t('Tamaño de la interfaz')}<select value={d.interfaz.escala} onchange={(e) => ajuste((x) => (x.interfaz.escala = +e.target.value))}>{#each [0.85, 1, 1.15, 1.3, 1.5] as z}<option value={z}>{Math.round(z * 100)} %</option>{/each}</select></label>
      {@render opciones([['ver_estadisticas', 'Abrir el rendimiento al iniciar'], ['esconder', 'Que esta app no salga en la transmisión'], ['intercambiar', 'En modo estudio, intercambiar la previa y el aire']])}
      <h3>{t('Actualizaciones')}</h3>
      {@render opciones([['buscar_version', 'Buscar actualizaciones al iniciar']])}
      <div class="fila"><button onclick={buscar}>{t('Buscar ahora')}</button><span class="tenue">{t('Tienes la {0}', app.version)}</span></div>
      <h3>{t('Transmisión y grabación')}</h3>
      {@render opciones([['confirmar_inicio', 'Pedir un segundo clic antes de salir en vivo'], ['confirmar', 'Pedir un segundo clic antes de detener un directo'], ['confirmar_grabar', 'Pedir un segundo clic antes de detener la grabación']])}
      {#each [['grabar', 'Grabar cada vez que transmito', 'Seguir grabando cuando termina el directo'], ['repeticion', 'Encender la repetición cada vez que transmito', 'Dejar la repetición encendida cuando termina el directo']] as [k, n, m]}
        <label class="fila"><input type="checkbox" checked={d[k].al_transmitir} onchange={(e) => ajuste((x) => (x[k].al_transmitir = e.target.checked))} /> {t(n)}</label>
        <label class="fila dentro"><input type="checkbox" disabled={!d[k].al_transmitir} checked={d[k].mantener} onchange={(e) => ajuste((x) => (x[k].mantener = e.target.checked))} /> {t(m)}</label>
      {/each}
      <h3>{t('Imán al mover')}</h3>
      {@render opciones([['iman', 'Encendido. Con Ctrl se suelta un momento']])}
      <fieldset disabled={!d.interfaz.iman}>
        <label class="campo">{t('Fuerza (píxeles)')}<input type="number" min="1" max="100" value={d.interfaz.iman_fuerza} onchange={(e) => ajuste((x) => (x.interfaz.iman_fuerza = Math.min(100, Math.max(1, +e.target.value || 9))))} /></label>
        {@render opciones([['iman_bordes', 'A los bordes de la pantalla'], ['iman_centro', 'Al centro'], ['iman_fuentes', 'A las otras fuentes']])}
      </fieldset>
      <h3>{t('Ventana')}</h3>
      <div class="campo"><div class="tres">{#each [['ligera', 'Ligera', 'Nueva, sin navegador'], ['web', 'La de antes', 'Usa más memoria']] as [k, n, s]}<button aria-pressed={(d.interfaz.ventana ?? 'ligera') === k} onclick={() => ajuste((x) => (x.interfaz.ventana = k))}><b>{t(n)}</b><small>{t(s)}</small></button>{/each}</div><span class="tenue">{t('Tienen las mismas funciones. El cambio se ve al volver a abrir la ventana.')}</span></div>
      <h3>{t('Icono junto al reloj')}</h3>
      {@render opciones([['inicio_oculto', 'Empezar escondida junto al reloj'], ['seguir_oculto', 'Al cerrar la ventana, seguir junto al reloj']])}
      <div class="campo"><button class="ancho" onclick={() => { app.pagina = null; invoke('aligerar') }}>{t('Cerrar la ventana y seguir en segundo plano')}</button><span class="tenue">{t('Libera la memoria de la ventana. Vuelve a abrirla desde el icono junto al reloj.')}</span></div>
    {:else if app.pagina === 'salida'}
      <h2>{t('Salida')}</h2>
      <label class="fila"><input type="checkbox" checked={d.salida.juego} onchange={(e) => ajuste((x) => (x.salida.juego = e.target.checked))} /> {t('Modo juego: dar prioridad a los FPS del juego')}</label>
      <p class="tenue">{t('Con otra ventana al frente, la vista previa baja a unos 10 cuadros por segundo, y el juego se copia solo las veces que el directo necesita. Lo que ven tus espectadores no baja.')}</p>
      {#if programada}<div class="campo">{t('¿La grabación se ve a tirones?')}<span class="tenue">{t('Windows tiene encendida la programación de GPU acelerada por hardware, que en algunos equipos traba la captura. Puedes apagarla y reiniciar.')}</span><button class="ancho" onclick={() => invoke('abrir_graficos').catch((e) => avisar(e, true))}>{t('Abrir la configuración de gráficos')}</button></div>{/if}
      <fieldset disabled={marcha}>
        <div class="campo">{t('Motor de video')}<div class="tres">{#each [['obs', 'OBS', 'El de siempre'], ['propio', 'Motor de Nora', 'Nuevo y más liviano, en pruebas']] as [k, n, s]}<button aria-pressed={(d.salida.motor ?? 'obs') === k} onclick={() => ajuste((x) => (x.salida.motor = k))}><b>{t(n)}</b><small>{t(s)}</small></button>{/each}</div></div>
        <div class="campo">{t('Rendimiento')}<div class="tres">{#each [['ligero', 'Ultra ligero', '720p, 30 fps'], ['equilibrado', 'Equilibrado', '1080p, 60 fps'], ['alto', 'Alto rendimiento', '1080p, 60 fps, más calidad']] as [k, n, s]}<button aria-pressed={d.salida.ritmo === k} onclick={() => ritmo(k)}><b>{t(n)}</b><small>{t(s)}</small></button>{/each}</div></div>
        <label class="campo">{t('Bitrate de video (kbps)')}<input type="number" min="500" max="80000" step="500" value={d.salida.bitrate} onchange={(e) => ajuste((x) => (x.salida.bitrate = Math.max(500, +e.target.value || 6000)))} /></label>
        <label class="campo">{t('Códec')}<select value={d.salida.codec} onchange={(e) => ajuste((x) => Object.assign(x.salida, { codec: e.target.value, codificador: 'auto' }))}><option value="h264">{t('H.264 (sirve en todas las plataformas)')}</option><option value="hevc">HEVC</option><option value="av1">AV1</option></select></label>
        {#if d.salida.codec !== 'h264'}<div class="fila"><p class="tenue crece">{t('Recomendado: H.264. Con otro códec, la app comprime el video otra vez para Kick, Twitch, TikTok y Facebook, y gasta más.')}</p><button onclick={usarH264}>{t('Usar H.264 en todo')}</button></div>{/if}
        <label class="campo">{t('Codificador')}<select value={d.salida.codificador} onchange={(e) => ajuste((x) => (x.salida.codificador = e.target.value))}><option value="auto">{t('Automático: el que menos gasta en tu equipo')}</option>{#each cods as c}<option value={c.tipo}>{c.nombre}{c.grafica ? '' : ` (${t('usa el procesador')})`}</option>{/each}</select></label>
        <label class="campo">{t('Prioridad')}<select value={d.salida.calidad} onchange={(e) => ajuste((x) => Object.assign(x.salida, { calidad: e.target.value, ritmo: '' }))}><option value="minimo">{t('Gastar lo mínimo')}</option><option value="equilibrado">{t('Equilibrado')}</option><option value="maxima">{t('Máxima calidad')}</option></select></label>
        <label class="campo">{t('Sonido (kbps)')}<select value={d.salida.audio} onchange={(e) => ajuste((x) => (x.salida.audio = +e.target.value))}>{#each [96, 128, 160, 192, 256, 320] as k}<option value={k}>{k}</option>{/each}</select></label>
        <label class="campo">{t('Retraso de la transmisión (segundos)')}<input type="number" min="0" max={RETRASO_MAX} value={d.salida.retraso} onchange={(e) => ajuste((x) => (x.salida.retraso = Math.min(RETRASO_MAX, Math.max(0, Math.round(+e.target.value) || 0))))} /></label>
        <div class="fila">{#each [0, 30, 60, 120, 300] as s}<button aria-pressed={d.salida.retraso === s} onclick={() => ajuste((x) => (x.salida.retraso = s))}>{s === 0 ? t('Sin retraso') : s < 60 ? `${s} s` : `${s / 60} min`}</button>{/each}</div>
        {#if d.salida.retraso}<p class="tenue">{t('El público ve tu juego {0} después. La calidad no cambia. Si se corta internet, el retraso no se acorta.', minutos(d.salida.retraso))}{memoria ? ` ${t('Usa cerca de {0} MB de RAM con tus destinos encendidos.', memoria)}` : ''}{espacio.disco ? ` ${t('Otros {0} MB van a un archivo temporal que se borra solo.', Math.round(espacio.disco))}` : ''}</p>{/if}
        {#if d.salida.motor !== 'propio'}
          <label class="fila"><input type="checkbox" checked={d.salida.envio === 'propio'} onchange={(e) => ajuste((x) => (x.salida.envio = e.target.checked ? 'propio' : 'obs'))} />{t('Usar el envío propio de Nora (en pruebas)')}</label>
          <p class="tenue">{t('Con retraso y varios destinos usa mucha menos RAM. Si algo falla, apágalo y la app vuelve al envío de OBS.')}</p>
        {/if}
        {#if d.salida.codificador !== 'auto'}
          <details><summary>{t('Opciones avanzadas de {0}', cods.find((c) => c.tipo === d.salida.codificador)?.nombre ?? '')}</summary><div class="avanzado"><Formulario pedir={{ codificador: true, tipo: d.salida.codificador, ajustes: { bitrate: d.salida.bitrate, ...(d.salida.avanzado[d.salida.codificador] ?? {}) } }} guardar={(k, v) => ajuste((x) => ((x.salida.avanzado[x.salida.codificador] ??= {})[k] = v))} />
            <button onclick={() => ajuste((x) => delete x.salida.avanzado[x.salida.codificador])}>{t('Volver a las de fábrica')}</button></div></details>
        {/if}
      </fieldset>
    {:else if app.pagina === 'video'}
      <h2>{t('Video y lienzos')}</h2>
      <fieldset disabled={marcha}>
        <div class="campo">{t('Fotogramas por segundo')}<div class="fila">
          <select aria-label={t('Tipo de valor')} value={d.fps_tipo} onchange={(e) => ajuste((x) => { x.fps_tipo = e.target.value; if (e.target.value !== 'fraccion') { const f = Math.round(x.fps / x.fps_den); x.fps = f; x.fps_den = 1; if (e.target.value === 'comun' && !FPS.some(([v]) => v === `${f}/1`)) x.fps = 60 } })}><option value="comun">{t('Valores comunes')}</option><option value="entero">{t('Número entero')}</option><option value="fraccion">{t('Fraccional')}</option></select>
          {#if d.fps_tipo === 'comun'}<select aria-label={t('Fotogramas por segundo')} value={`${d.fps}/${d.fps_den}`} onchange={(e) => { const [f, n] = e.target.value.split('/').map(Number); ajuste((x) => { x.fps = f; x.fps_den = n }) }}>{#each FPS as [v, n]}<option value={v}>{n}</option>{/each}</select>
          {:else if d.fps_tipo === 'entero'}<input type="number" min="1" max="1000" aria-label={t('Fotogramas por segundo')} value={d.fps} onchange={(e) => ajuste((x) => { x.fps = Math.min(1000, Math.max(1, Math.round(+e.target.value) || 60)); x.fps_den = 1 })} />
          {:else}<input type="number" min="1" aria-label={t('Numerador')} value={d.fps} onchange={(e) => fraccion(+e.target.value, d.fps_den, e)} />/<input type="number" min="1" aria-label={t('Denominador')} value={d.fps_den} onchange={(e) => fraccion(d.fps, +e.target.value, e)} /><span class="tenue" style="white-space: nowrap">= {(d.fps / d.fps_den).toFixed(2)}</span>{/if}
        </div></div>
        {#if d.fps_tipo === 'fraccion'}<p class="tenue">{t('El primer número se divide por el segundo: 120 / 2 son 60 y 120 / 1 son 120.')}</p>{/if}
        <p class="tenue">{t('Para que el movimiento se vea parejo, limita los FPS del juego a un múltiplo de este número: con 60, a 120, 180 o 240.')}</p>
        {#if d.salida.motor === 'propio'}<label class="fila"><input type="checkbox" checked={d.suave} onchange={(e) => ajuste((x) => (x.suave = e.target.checked))} /> {t('Movimiento suave: mezcla en cada fotograma todo lo que mostró el juego desde el anterior')}</label>
        <p class="tenue">{t('Sirve para un juego a 200 o 209 FPS grabado a 60: el movimiento se ve parejo, con un leve desenfoque.')}</p>{/if}
        {#if d.fps / d.fps_den > 60}<p class="tenue">{t('Las plataformas suelen mostrar hasta 60. Para transmitir, usa 60: con los mismos kbps, más fotogramas se ven más pixelados.')}</p>{/if}
        {#each d.lienzos as l, i (l.id)}
          <div class="lienzo">
            <div class="fila"><input type="text" aria-label={t('Nombre')} value={l.nombre} onchange={(e) => ajuste(() => (l.nombre = e.target.value || l.nombre))} />
              <input type="number" aria-label={t('Ancho')} value={l.w} onchange={(e) => ajuste((x) => medir(x, l, 0, +e.target.value || l.w, l.h))} />×<input type="number" aria-label={t('Alto')} value={l.h} onchange={(e) => ajuste((x) => medir(x, l, 0, l.w, +e.target.value || l.h))} />
              {#if i}<button onclick={() => quitarLienzo(l)}>{t('Quitar')}</button>{/if}</div>
            <div class="fila">{#each [720, 1080, 1440, 2160] as a}<button aria-pressed={Math.min(l.w, l.h) === a} onclick={() => ajuste((x) => medir(x, l, a))}>{a}p</button>{/each}
              <label class="fila crece">{t('Bitrate propio')}<input type="number" min="0" step="500" placeholder={d.salida.bitrate} value={l.bitrate || ''} onchange={(e) => ajuste(() => (l.bitrate = +e.target.value || 0))} /></label></div>
          </div>
        {/each}
        <button onclick={agregarLienzo}>{t('Agregar un lienzo')}</button>
        <p class="tenue">{t('Cada lienzo encendido se comprime aparte. Apaga los que no uses para no gastar.')}</p>
      </fieldset>
    {:else if app.pagina === 'grabar'}
      <h2>{t('Grabación')}</h2>
      <fieldset disabled={marcha}>
        <label class="campo">{t('Carpeta')}<div class="fila"><input type="text" value={d.grabar.carpeta} onchange={(e) => ajuste((x) => (x.grabar.carpeta = e.target.value))} /><button onclick={async () => { const r = await open({ directory: true }); if (r) ajuste((x) => (x.grabar.carpeta = r)) }}>{t('Cambiar')}</button><button onclick={() => invoke('abrir_carpeta', { ruta: d.grabar.carpeta }).catch((e) => avisar(e, true))}>{t('Abrir')}</button></div></label>
        <div class="campo">{t('Se graban en vivo, sin gastar más')}<div class="fichas">{#each VIVOS as f}<button aria-pressed={d.grabar.formatos.includes(f)} onclick={() => alternar(f)}>{f}</button>{/each}</div></div>
        <div class="campo">{t('Se crean al terminar')}<div class="fichas">{#each DESPUES as f}<button aria-pressed={d.grabar.formatos.includes(f)} onclick={() => alternar(f)}>{f}</button>{/each}</div></div>
        <p class="tenue">{t('MKV, MP4 y MOV se pueden abrir aunque el equipo se apague de golpe.')}</p>
        <Calidad parte="grabar" titulo={t('Calidad de la grabación')} opciones={[['igual', t('La del directo'), `${d.salida.bitrate} kbps`], ['alta', 'QP', t('La mejor para grabar')], ['kbps', t('Tasa de bits propia'), t('Tamaño predecible')]]} />
        <p class="tenue">{d.grabar.calidad === 'igual' ? t('Transmitir y grabar a la vez no gasta más, pero la grabación se ve igual que el directo.') : t('Tu directo sigue con sus kbps. Si transmites y grabas a la vez, el video se comprime dos veces y la tarjeta trabaja más.')}</p>
        <label class="campo">{t('Codificador de sonido')}<select value={d.grabar.audio_tipo} onchange={(e) => ajuste((x) => (x.grabar.audio_tipo = e.target.value))}><option value="aac">{t('AAC (se abre en todos lados)')}</option><option value="opus">{t('Opus (solo MKV y MP4)')}</option></select></label>
        <label class="campo">{t('Sonido de la grabación (kbps)')}<select value={d.grabar.audio} onchange={(e) => ajuste((x) => (x.grabar.audio = +e.target.value))}><option value={0}>{t('El del directo ({0})', d.salida.audio)}</option>{#each [96, 128, 160, 192, 256, 320] as k}<option value={k}>{k}</option>{/each}</select></label>
        <div class="campo">{t('Lienzos que se graban')}<div class="fila">{#each d.lienzos as l, i}<label class="fila"><input type="checkbox" checked={d.grabar.lienzos.length ? d.grabar.lienzos.includes(l.id) : !i} onchange={(e) => ajuste((x) => { const s = new Set(x.grabar.lienzos.length ? x.grabar.lienzos : [x.lienzos[0].id]); e.target.checked ? s.add(l.id) : s.delete(l.id); x.grabar.lienzos = [...s] })} /> {l.nombre}</label>{/each}</div></div>
        <div class="campo">{t('Pistas de sonido')}<div class="fila">{#each [0, 1, 2, 3, 4, 5] as n}<label class="fila"><input type="checkbox" checked={!!(d.grabar.pistas & (1 << n))} onchange={() => ajuste((x) => (x.grabar.pistas = (x.grabar.pistas ^ (1 << n)) || 1))} />{n + 1}</label>{/each}</div></div>
        <label class="campo">{t('Cortar el archivo cada (minutos)')}<input type="number" min="0" placeholder={t('Nunca')} value={d.grabar.cortar_min || ''} onchange={(e) => ajuste((x) => (x.grabar.cortar_min = Math.max(0, +e.target.value || 0)))} /></label>
        <h3>{t('Repetición instantánea')}</h3>
        <div class="campo">{t('Formato del clip')}<div class="fichas">{#each [...VIVOS, ...DESPUES] as f}<button aria-pressed={d.repeticion.formatos.includes(f)} onclick={() => alternar(f, 'repeticion')}>{f}</button>{/each}</div></div>
        <p class="tenue">{t('Puedes elegir varios. Los que cambian la compresión, como WEBM y GIF, tardan un poco más en aparecer.')}</p>
        <label class="campo">{t('Tiempo máximo (segundos)')}<input type="number" min="5" max="1200" value={d.repeticion.segundos} onchange={(e) => ajuste((x) => (x.repeticion.segundos = Math.min(1200, Math.max(5, +e.target.value || 30))))} /></label>
        <label class="campo">{t('Memoria máxima (MB)')}<input type="number" min="32" max="16384" step="32" value={d.repeticion.mb} onchange={(e) => ajuste((x) => (x.repeticion.mb = Math.min(16384, Math.max(32, Math.round(+e.target.value) || 512))))} /></label>
        <Calidad parte="repeticion" titulo={t('Calidad del clip')} opciones={[['grabar', t('La de la grabación'), t('Recomendado')], ['igual', t('La del directo'), `${d.salida.bitrate} kbps`], ['alta', 'QP', t('Más nítida')], ['kbps', t('Tasa de bits propia'), t('Tamaño predecible')]]} />
        <p class={clip > d.repeticion.mb ? '' : 'tenue'}>{clip > d.repeticion.mb ? t('El clip saldrá más corto: necesita unos {0} MB. Sube la memoria o baja el tiempo.', clip) : clip ? t('Usará unos {0} MB de RAM.', clip) : t('Con QP el tamaño depende de la imagen. Si llega a la memoria máxima, el clip sale más corto.')}</p>
      </fieldset>
    {:else if app.pagina === 'sonido'}
      <h2>{t('Sonido')}</h2>
      <label class="campo">{t('Dónde escuchas lo que monitoreas')}<select value={d.monitor.dispositivo} onchange={(e) => { const x = app.tipos.altavoces.find((y) => y.dispositivo === e.target.value) ?? { nombre: 'Default', dispositivo: 'default' }; ajuste((y) => (y.monitor = { ...x })); motor('monitor', { ...x }).catch((m) => avisar(m, true)) }}><option value="default">{t('El predeterminado')}</option>{#each app.tipos.altavoces ?? [] as a}<option value={a.dispositivo}>{a.nombre}</option>{/each}</select></label>
      <p class="tenue">{t('Los volúmenes, filtros y pistas están en el mezclador. Funcionan también mientras grabas.')}</p>
    {:else if app.pagina === 'chat'}
      <AjustesChat />
    {:else if app.pagina === 'macros'}
      <AjustesMacros />
    {:else if app.pagina === 'remoto'}
      <AjustesRemoto />
    {:else if app.pagina === 'atajos'}
      <h2>{t('Atajos')}</h2>
      <p class="tenue">{t('Funcionan dentro de los juegos y con esta ventana cerrada. Pulsa Supr para borrar uno.')}</p>
      {#each ACCIONES as [a, n]}<label class="atajo"><span class="corta">{t(n)}</span><input type="text" readonly placeholder={t('Pulsa la tecla')} value={bonito(d.atajos[a])} onkeydown={(e) => e.key !== 'Tab' && tecla(e, a)} onmousedown={(e) => raton(e, a)} onauxclick={(e) => e.preventDefault()} /></label>{/each}
    {:else if app.pagina === 'perfiles'}
      <h2>{t('Perfiles y colecciones')}</h2>
      <p class="tenue">{t('El perfil guarda cómo transmites: calidad, destinos y grabación. La colección guarda tus escenas y fuentes. Las claves nunca salen del almacén seguro.')}</p>
      {#each Object.entries(JUEGOS) as [k, j]}
        <h3>{t(j.titulo)}</h3>
        {#each nombres(k) as n}<div class="fila"><span class="crece corta">{n}</span>{#if n === d[k]}<span class="tenue">{t('En uso')}</span>{:else}<button disabled={marcha} onclick={() => usar(k, n)}>{t('Usar')}</button>{/if}</div>{/each}
        <div class="fila"><button disabled={marcha} onclick={() => crear(k)}>{t('Nuevo')}</button><button disabled={marcha} onclick={() => crear(k, true)}>{t('Duplicar')}</button><button onclick={() => renombrar(k)}>{t('Cambiar el nombre')}</button><button disabled={marcha || nombres(k).length < 2} onclick={() => borrar(k)}>{t('Borrar')}</button><button onclick={() => exportar(k)}>{t('Exportar')}</button></div>
      {/each}
      <div class="fila"><button disabled={marcha} onclick={importar}>{t('Importar un archivo')}</button></div>
    {:else}
      <h2>{t('Diagnóstico')}</h2>
      <p>Nora's Broadcaster {app.version}</p>
      <p class="tenue">{t('Software libre con licencia GPL 3. Usa libobs, FFmpeg y x264.')}</p>
      <label class="campo">{t('Registro del motor')}<textarea class="registro" readonly rows="18" value={registro}></textarea></label>
    {/if}
  </div>
</div>

<style>
  .ajustes { position: absolute; inset: 0; display: flex; background: var(--fondo); z-index: 3; }
  nav { width: 200px; flex: none; display: flex; flex-direction: column; gap: 3px; padding: 14px 10px; background: var(--panel); }
  nav button { text-align: left; } nav button:not(.principal) { background: none; } nav button[aria-pressed='true'] { background: var(--alza); color: var(--claro); } nav .principal { text-align: center; }
  .hoja { flex: 1; overflow: auto; padding: 22px 28px; display: flex; flex-direction: column; gap: 14px; } .hoja > :global(*) { width: 100%; max-width: 620px; flex: none; }
  fieldset { border: 0; margin: 0; padding: 0; display: grid; gap: 14px; min-width: 0; }
  .tres { display: grid; grid-template-columns: repeat(3, 1fr); gap: 8px; } .tres button { display: grid; gap: 2px; padding: 9px; } small { color: var(--tenue); }
  [aria-pressed='true']:is(.tres button, .fichas button, .lienzo button) { border-color: var(--verde); color: var(--claro); }
  .fichas { display: flex; flex-wrap: wrap; gap: 6px; }
  .lienzo { display: grid; gap: 8px; padding-bottom: 12px; border-bottom: 1px solid var(--linea); } .lienzo input[type='number'] { width: 92px; flex: none; }
  h3 { margin-top: 8px; } .dentro { padding-left: 23px; }
  .atajo { display: grid; grid-template-columns: 1fr 220px; align-items: center; gap: 12px; }
  .avanzado { display: grid; gap: 10px; padding: 10px 0; } summary { cursor: pointer; }
  .registro { font-family: ui-monospace, Consolas, monospace; font-size: 11px; user-select: text; } .ancho { justify-self: start; }
</style>
