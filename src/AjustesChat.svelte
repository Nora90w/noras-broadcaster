<script>
  import { app, ajuste, uid } from './nucleo/estado.svelte.js'
  import { decir } from './nucleo/voz.js'
  import { avisar } from './nucleo/estado.svelte.js'
  import { t } from './nucleo/idioma.svelte.js'
  import AjustesVoz from './AjustesVoz.svelte'
  const c = $derived(app.doc.chat), b = $derived(c.bot)
  const EJ = { twitch: t('Nombre del canal'), kick: t('Nombre del canal'), youtube: '@…', tiktok: '@…' }, NOMBRE = { twitch: 'Twitch', kick: 'Kick', youtube: 'YouTube', tiktok: 'TikTok' }
  let oir = $state(false)
  // Se prueba desde esta ventana: funciona aunque todavía no haya ningún canal.
  const probar = () => { oir = true; decir(t('Hola, soy el bot de Nora'), $state.snapshot(b), (e) => avisar(e, true)); setTimeout(() => (oir = false), 3000) }
  const bot = (k, v) => ajuste((d) => (d.chat.bot[k] = v))
  const escenas = $derived(app.doc.escenas.filter((e) => e.lienzo === app.doc.lienzos[0].id && !e.esGrupo))
  const HACE = [['decir', 'Decir en voz alta'], ['escena', 'Cambiar de escena'], ['mudo', 'Silenciar una fuente'], ['macro', 'Usar un botón o macro'], ['foto', 'Tomar una foto'], ['guardar_repeticion', 'Guardar repetición']]
</script>

<button class="ancho" onclick={() => window.__TAURI__.core.invoke('abrir_manual').catch((e) => avisar(e, true))}>{t('Ver la guía paso a paso')}</button>
<h2>{t('Tus canales')}</h2>
<p class="tenue">{t('Pon el nombre del canal o pega su enlace. Solo se lee lo que cualquiera puede ver, sin tu cuenta.')}</p>
{#each c.canales as x (x.sitio)}
  <div class="canal"><label class="fila"><input type="checkbox" checked={x.on} disabled={!x.nombre} onchange={(e) => ajuste(() => (x.on = e.target.checked))} /> {NOMBRE[x.sitio]}</label>
    <input type="text" aria-label={NOMBRE[x.sitio]} placeholder={EJ[x.sitio]} value={x.nombre} onchange={(e) => ajuste(() => { x.nombre = e.target.value.trim(); x.on = !!x.nombre })} />
    <span class="tenue">{x.on ? t(app.social.conexiones[x.sitio] ?? 'Conectando') : ''}</span></div>
{/each}
<label class="campo">{t('Tamaño de la letra del chat')}<input type="range" min="11" max="28" step="1" value={c.letra} onchange={(e) => ajuste((d) => (d.chat.letra = +e.target.value))} /></label>
<label class="fila"><input type="checkbox" checked={c.guardar} onchange={(e) => ajuste((d) => (d.chat.guardar = e.target.checked))} /> {t('Guardar el chat de cada día en un archivo de texto')}</label>

<h2>{t('Voz del bot')}</h2>
<label class="fila"><input type="checkbox" checked={b.leer} onchange={(e) => bot('leer', e.target.checked)} /> {t('Leer los mensajes en voz alta')}</label>
<label class="fila"><input type="checkbox" checked={b.decir} onchange={(e) => bot('decir', e.target.checked)} /> {t('Decir quién escribe')}</label>
<label class="fila"><input type="checkbox" checked={b.eventos} onchange={(e) => bot('eventos', e.target.checked)} /> {t('Leer también suscripciones y donaciones')}</label>
<AjustesVoz />
<label class="campo">{t('Velocidad')}<input type="range" min="0.5" max="2" step="0.05" value={b.vel} onchange={(e) => bot('vel', +e.target.value)} /></label>
<label class="campo">{t('Volumen')}<input type="range" min="0" max="1" step="0.05" value={b.vol} onchange={(e) => bot('vol', +e.target.value)} /></label>
<label class="campo">{t('A quién lee')}<select value={b.quien} onchange={(e) => bot('quien', e.target.value)}><option value="todos">{t('A todos')}</option><option value="subs">{t('Suscriptores y moderadores')}</option><option value="mods">{t('Solo moderadores')}</option></select></label>
<button class="ancho" disabled={oir} onclick={probar}>{t('Escuchar una prueba')}</button>
<p class="tenue">{t('La voz sale por tus parlantes o audífonos, y por eso también se transmite con el sonido del PC.')}</p>

<h2>{t('Qué lee el bot')}</h2>
<label class="fila"><input type="checkbox" checked={b.emojis} onchange={(e) => bot('emojis', e.target.checked)} /> {t('Avisar quién mandó solo emojis o un sticker')}</label>
<label class="fila"><input type="checkbox" checked={b.ordenes} onchange={(e) => bot('ordenes', e.target.checked)} /> {t('Leer también los mensajes que empiezan con !')}</label>
<label class="campo">{t('Cuántos mensajes pueden esperar su turno')}<select value={String(b.espera)} onchange={(e) => bot('espera', +e.target.value)}>{#each [3, 6, 10, 20] as n}<option value={String(n)}>{n}</option>{/each}</select></label>
<p class="tenue">{t('Con más, el bot lee a más gente pero puede ir atrasado. Si se juntan varios, habla un poco más rápido.')}</p>
<label class="campo">{t('Si un mensaje trae insultos')}<select value={b.insultos} onchange={(e) => bot('insultos', e.target.value)}><option value="quitar">{t('Leerlo sin el insulto')}</option><option value="saltar">{t('No leerlo')}</option><option value="leer">{t('Leerlo entero')}</option></select></label>

<h2>{t('Filtro de insultos')}</h2>
<p class="tenue">{t('Ya reconoce insultos en muchos idiomas, incluido el árabe, aunque cambien letras por números. En el chat en pantalla no se muestran.')}</p>
<label class="campo">{t('Palabras que también quieres bloquear, separadas por comas')}<input type="text" value={b.bloquear} onchange={(e) => bot('bloquear', e.target.value)} /></label>
<label class="campo">{t('Palabras que sí se permiten')}<input type="text" value={b.permitir} onchange={(e) => bot('permitir', e.target.value)} /></label>
<label class="campo">{t('Personas a las que el bot no lee')}<input type="text" value={b.ignorar} onchange={(e) => bot('ignorar', e.target.value)} /></label>

<h2>{t('Comandos')}</h2>
<p class="tenue">{t('Alguien escribe la palabra en el chat y la app hace algo. En los textos puedes usar {usuario} y {texto}.')}</p>
{#each c.comandos as k, i (k.id)}
  <div class="comando">
    <input type="text" aria-label={t('Palabra')} placeholder="!hola" value={k.palabra} onchange={(e) => ajuste(() => (k.palabra = e.target.value.trim().split(/\s/)[0]))} />
    <select aria-label={t('Qué hace')} value={k.hace} onchange={(e) => ajuste(() => Object.assign(k, { hace: e.target.value, dato: '' }))}>{#each HACE as [v, n]}<option value={v}>{t(n)}</option>{/each}</select>
    {#if k.hace === 'escena'}<select aria-label={t('Escena')} value={k.dato} onchange={(e) => ajuste(() => (k.dato = e.target.value))}><option value="" disabled>{t('Elige una escena')}</option>{#each escenas as e}<option value={e.id}>{e.nombre}</option>{/each}</select>
    {:else if k.hace === 'mudo'}<select aria-label={t('Fuente')} value={k.dato} onchange={(e) => ajuste(() => (k.dato = e.target.value))}><option value="" disabled>{t('Elige una fuente')}</option>{#each app.doc.fuentes.filter((f) => f.global) as f}<option value={f.id}>{f.nombre}</option>{/each}</select>
    {:else if k.hace === 'macro'}<select aria-label={t('Macro')} value={k.dato} onchange={(e) => ajuste(() => (k.dato = e.target.value))}><option value="" disabled>{t('Elige una')}</option>{#each app.doc.macros as m}<option value={m.id}>{m.nombre}</option>{/each}</select>
    {:else if k.hace === 'decir'}<input type="text" aria-label={t('Texto')} placeholder={t('Hola {usuario}')} value={k.dato} onchange={(e) => ajuste(() => (k.dato = e.target.value))} />{:else}<span></span>{/if}
    <select aria-label={t('Quién puede')} value={k.quien} onchange={(e) => ajuste(() => (k.quien = e.target.value))}><option value="todos">{t('Todos')}</option><option value="subs">{t('Suscriptores')}</option><option value="mods">{t('Moderadores')}</option></select>
    <button aria-label={t('Quitar')} title={t('Quitar')} onclick={() => ajuste((d) => d.chat.comandos.splice(i, 1))}>×</button>
  </div>
{/each}
<button class="ancho" onclick={() => ajuste((d) => d.chat.comandos.push({ id: uid(), palabra: '', hace: 'decir', dato: '', quien: 'todos', espera: 5 }))}>{t('Agregar comando')}</button>

<style>
  h2:not(:first-child) { margin-top: 14px; }
  .canal { display: grid; grid-template-columns: 110px 1fr minmax(130px, .7fr); gap: 10px; align-items: center; }
  .comando { display: grid; grid-template-columns: 90px 1fr 1fr 110px 32px; gap: 6px; } .comando button { padding: 0; }
  .ancho { width: auto !important; align-self: start; }
</style>
