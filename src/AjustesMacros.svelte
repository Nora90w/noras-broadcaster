<script>
  import { app, ajuste, accion, uid } from './nucleo/estado.svelte.js'
  import { t } from './nucleo/idioma.svelte.js'
  import Icono from './nucleo/Icono.svelte'
  const PASOS = [['escena', 'Cambiar de escena'], ['mudo', 'Silenciar o activar un sonido'], ['volumen', 'Poner un volumen'], ['esperar', 'Esperar'], ['transmitir', 'Transmitir'], ['destino', 'Un solo destino'], ['grabar', 'Grabar'], ['repeticion', 'Repetición instantánea'], ['guardar_repeticion', 'Guardar repetición'], ['foto', 'Tomar una foto'], ['voz', 'Decir en voz alta'], ['web', 'Avisar a una dirección web']]
  const CUANDO = [['boton', 'Solo cuando lo pulso'], ['escena', 'Al entrar a una escena'], ['directo_inicia', 'Al empezar a transmitir'], ['directo_termina', 'Al terminar de transmitir'], ['graba_inicia', 'Al empezar a grabar'], ['graba_termina', 'Al terminar de grabar']]
  const escenas = $derived(app.doc.escenas.filter((e) => e.lienzo === app.doc.lienzos[0].id && !e.esGrupo)), sonidos = $derived(app.doc.fuentes.filter((f) => f.global))
  let abierta = $state(null)
  const nueva = () => { const id = uid(); ajuste((d) => d.macros.push({ id, nombre: t('Botón {0}', d.macros.length + 1), color: '#16e05a', cuando: { tipo: 'boton' }, pasos: [{ hace: 'escena', dato: escenas[0].id }] })); abierta = id }
  // Cada tipo de paso nace con algo que ya funciona.
  const base = (hace) => ({ hace, ...({ escena: { dato: escenas[0]?.id }, mudo: { dato: sonidos[0]?.id, on: true }, volumen: { dato: sonidos[0]?.id, valor: 1 }, esperar: { segundos: 1 }, transmitir: { on: true }, destino: { dato: app.doc.destinos[0]?.id ?? '', on: true }, grabar: { on: true }, repeticion: { on: true }, voz: { dato: '' }, web: { dato: '', cuerpo: '' } }[hace] ?? {}) })
  const SINO = { mudo: ['Silenciar', 'Activar'], transmitir: ['Empezar', 'Detener'], destino: ['Empezar', 'Detener'], grabar: ['Empezar', 'Detener'], repeticion: ['Encender', 'Apagar'] }
</script>

<h2>{t('Botones y macros')}</h2>
<p class="tenue">{t('Cada botón hace sus pasos en orden. Sirve desde el panel Botones, un atajo, el celular, el chat o un Stream Deck con la orden --macro y su nombre.')}</p>
{#each app.doc.macros as m, i (m.id)}
  <div class="macro">
    <div class="fila"><input type="color" value={m.color} aria-label={t('Color')} oninput={(e) => ajuste(() => (m.color = e.target.value))} /><input type="text" aria-label={t('Nombre')} value={m.nombre} oninput={(e) => ajuste(() => (m.nombre = e.target.value))} />
      <button onclick={() => (abierta = abierta === m.id ? null : m.id)} aria-expanded={abierta === m.id}>{abierta === m.id ? t('Cerrar') : t('Editar')}</button><button onclick={() => accion('macro', { id: m.id })}>{t('Probar')}</button><button class="icono" aria-label={t('Quitar')} title={t('Quitar')} onclick={() => ajuste((d) => { d.macros.splice(i, 1); delete d.atajos['macro:' + m.id] })}><Icono n="cerrar" t={14} /></button></div>
    {#if abierta === m.id}
      <div class="fila"><select aria-label={t('Cuándo')} value={m.cuando.tipo} onchange={(e) => ajuste(() => (m.cuando = { tipo: e.target.value, ...(e.target.value === 'escena' ? { escena: escenas[0].id } : {}) }))}>{#each CUANDO as [k, n]}<option value={k}>{t(n)}</option>{/each}</select>
        {#if m.cuando.tipo === 'escena'}<select aria-label={t('Escena')} value={m.cuando.escena} onchange={(e) => ajuste(() => (m.cuando.escena = e.target.value))}>{#each escenas as e}<option value={e.id}>{e.nombre}</option>{/each}</select>{/if}</div>
      {#each m.pasos as p, j}
        <div class="paso"><span class="tenue cifra">{j + 1}</span>
          <select aria-label={t('Paso {0}', j + 1)} value={p.hace} onchange={(e) => ajuste(() => (m.pasos[j] = base(e.target.value)))}>{#each PASOS as [k, n]}<option value={k}>{t(n)}</option>{/each}</select>
          <div class="fila crece">
            {#if p.hace === 'escena'}<select aria-label={t('Escena')} value={p.dato} onchange={(e) => ajuste(() => (p.dato = e.target.value))}>{#each escenas as e}<option value={e.id}>{e.nombre}</option>{/each}</select>
            {:else if p.hace === 'mudo' || p.hace === 'volumen'}<select aria-label={t('Sonido')} value={p.dato} onchange={(e) => ajuste(() => (p.dato = e.target.value))}>{#each sonidos as f}<option value={f.id}>{f.nombre}</option>{/each}</select>
            {:else if p.hace === 'destino'}<select aria-label={t('Destino')} value={p.dato} onchange={(e) => ajuste(() => (p.dato = e.target.value))}>{#each app.doc.destinos as x}<option value={x.id}>{x.nombre}</option>{/each}</select>
            {:else if p.hace === 'esperar'}<input type="number" min="0" max="3600" step="0.1" aria-label={t('Segundos')} value={p.segundos} onchange={(e) => ajuste(() => (p.segundos = Math.max(0, +e.target.value || 0)))} /> {t('segundos')}
            {:else if ['voz', 'web'].includes(p.hace)}<input type="text" aria-label={p.hace === 'web' ? t('Dirección') : t('Texto')} placeholder={p.hace === 'web' ? 'https://…' : t('Texto')} value={p.dato} onchange={(e) => ajuste(() => (p.dato = e.target.value.trim()))} />{#if p.hace === 'web'}<input type="text" aria-label={t('Mensaje JSON')} placeholder={'{"content":"…"}'} value={p.cuerpo} onchange={(e) => ajuste(() => (p.cuerpo = e.target.value))} />{/if}{/if}
            {#if p.hace === 'volumen'}<input type="range" min="0" max="1" step="0.01" aria-label={t('Volumen')} value={Math.cbrt(p.valor)} oninput={(e) => ajuste(() => (p.valor = e.target.value ** 3))} />{/if}
            {#if SINO[p.hace]}<select aria-label={t('Qué hace')} value={p.on === undefined ? '' : String(p.on)} onchange={(e) => ajuste(() => { if (e.target.value) p.on = e.target.value === 'true'; else delete p.on })}><option value="true">{t(SINO[p.hace][0])}</option><option value="false">{t(SINO[p.hace][1])}</option><option value="">{t('Cambiar al contrario')}</option></select>{/if}
          </div>
          <button class="icono" aria-label={t('Subir')} title={t('Subir')} disabled={!j} onclick={() => ajuste(() => m.pasos.splice(j - 1, 2, p, m.pasos[j - 1]))}><Icono n="arriba" t={14} /></button><button class="icono" aria-label={t('Quitar')} title={t('Quitar')} onclick={() => ajuste(() => m.pasos.splice(j, 1))}><Icono n="cerrar" t={14} /></button></div>
      {/each}
      <button class="ancho" onclick={() => ajuste(() => m.pasos.push(base('esperar')))}>{t('Agregar paso')}</button>
    {/if}
  </div>
{/each}
<button class="ancho principal" onclick={nueva}>{t('Nuevo botón')}</button>

<style>
  .macro { display: grid; gap: 9px; padding-bottom: 11px; border-bottom: 1px solid var(--linea); max-width: 760px !important; }
  .paso { display: flex; gap: 7px; align-items: center; } .paso > select { width: 210px; flex: none; }
  input[type='color'] { width: 36px; height: 28px; padding: 2px; border: 1px solid var(--linea); border-radius: 5px; background: var(--hondo); flex: none; } input[type='number'] { width: 90px; }
  .ancho { width: auto !important; justify-self: start; align-self: start; }
</style>
