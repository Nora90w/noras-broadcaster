import { mount } from 'svelte'
const target = document.getElementById('app')
if (location.hash === '#hoja') mount((await import('./hoja/Hoja.svelte')).default, { target })
else {
  await import('./app.css')
  mount((await import('./Estudio.svelte')).default, { target })
}
