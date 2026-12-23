<script>
  import { app, accion } from '../nucleo/estado.svelte.js'
  import { t } from '../nucleo/idioma.svelte.js'
</script>
<div class="lista"><div class="botones">{#each app.doc.macros as m (m.id)}<button style:border-color={m.color} onclick={() => accion('macro', { id: m.id })}>{m.nombre}</button>{:else}<p class="tenue">{t('Crea botones que hacen varias cosas de una vez: cambiar de escena, silenciar, esperar, avisar.')}</p>{/each}</div></div>
<div class="pie"><button onclick={() => (app.pagina = 'macros')}>{t('Editar botones')}</button></div>
<style>
  .botones { display: grid; grid-template-columns: repeat(auto-fill, minmax(92px, 1fr)); gap: 6px; padding: 4px; } .botones button { min-height: 52px; overflow-wrap: anywhere; border-width: 2px; } .botones p { grid-column: 1 / -1; padding: 4px; }
</style>
