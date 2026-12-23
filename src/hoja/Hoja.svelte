<script>
  import { c, empezar } from './vista.svelte.js'
  import Widget from './Widget.svelte'
  import { onMount } from 'svelte'
  onMount(empezar)
  // Un enlace solo se vuelve a cargar si cambia su dirección, no al moverlo.
  const enlaces = $derived(c.piezas.filter((p) => p.ajustes.clase === 'enlace' && /^https?:\/\//i.test(p.ajustes.url ?? '')))
  const propios = $derived(c.piezas.filter((p) => p.ajustes.clase !== 'enlace'))
  const caja = (p, y = p.y) => `left:${p.x}px;top:${y}px;width:${p.w}px;height:${p.h}px`
</script>

<div class="todo" style:zoom={1 / devicePixelRatio}>
  {#each enlaces as p (p.id + p.ajustes.url)}<iframe title={p.id} src={p.ajustes.url} style={caja(p)} allow="autoplay" allowtransparency="true"></iframe>{/each}
  {#each propios as p (p.id)}
    <div class="pieza negro" style={caja(p)}><Widget {p} /></div>
    <div class="pieza blanco" style={caja(p, p.y + p.salto)}><Widget {p} /></div>
  {/each}
</div>

<style>
  /* El color #010101 no se ve en los enlaces. Los widgets propios usan negro y blanco para calcular la transparencia. */
  :global(html), :global(body) { background: #010101 !important; overflow: hidden; color-scheme: normal; margin: 0; }
  .todo { position: absolute; inset: 0; }
  iframe { position: absolute; border: 0; background: transparent; color-scheme: normal; }
  .pieza { position: absolute; overflow: hidden; contain: strict; }
  .negro { background: #000; } .blanco { background: #fff; }
</style>
