<script>
  // Pide a libobs el formulario de una fuente, filtro, transición o codificador, y manda los cambios al documento.
  import { app, motor, avisar } from '../nucleo/estado.svelte.js'
  import Campo from './Campo.svelte'
  let { pedir, guardar } = $props()
  let campos = $state.raw([]), valores = $state({}), vuelta = 0, reloj
  // Lo que dice un texto va primero, para verlo sin bajar.
  const primero = (l) => [...l.filter((c) => c.clave === 'text'), ...l.filter((c) => c.clave !== 'text')]
  async function leer() {
    const n = ++vuelta
    try { const r = await motor('opciones', $state.snapshot(pedir)); if (n === vuelta) { campos = primero(r.campos); valores = r.valores } } catch (e) { if (n === vuelta) { campos = []; avisar(e, true) } }
  }
  const clave = $derived(JSON.stringify([pedir.fuente, pedir.filtro, pedir.tipo, app.listo]))
  $effect(() => { clave; if (app.listo) leer() })
  $effect(() => () => clearTimeout(reloj))
  function poner(k, v) {
    valores[k] = v
    guardar(k, v)
    // Algunas opciones muestran u ocultan otras: se vuelve a pedir el formulario al dejar de tocar.
    clearTimeout(reloj)
    reloj = setTimeout(leer, 350)
  }
  async function pulsar(k) {
    try { const r = await motor('boton', { ...$state.snapshot(pedir), clave: k }); campos = primero(r.campos); valores = r.valores } catch (e) { avisar(e, true) }
  }
</script>
{#each campos as c (c.clave)}<Campo {c} {valores} {poner} {pulsar} />{/each}
