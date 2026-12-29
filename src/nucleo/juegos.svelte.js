// Perfiles (cómo se transmite) y colecciones de escenas (qué se ve). El que está en uso vive en el documento; los demás, en disco.
import { app, ajuste, avisar, cambio, enMarcha, enviar, uid } from './estado.svelte.js'
import { completar, nuevo } from './documento.js'
import { t } from './idioma.svelte.js'
const { invoke } = window.__TAURI__.core
const { open, save } = window.__TAURI__.dialog

export const JUEGOS = {
  perfil: { titulo: 'Perfil', partes: ['fps', 'fps_den', 'fps_tipo', 'salida', 'grabar', 'repeticion', 'destinos'], nuevo: 'Nuevo perfil', borrar: '¿Borrar el perfil «{0}»?' },
  coleccion: { titulo: 'Colección de escenas', partes: ['lienzos', 'fuentes', 'escenas', 'transicion'], nuevo: 'Nueva colección', borrar: '¿Borrar la colección «{0}» con sus escenas?' },
}
const copia = (x) => JSON.parse(JSON.stringify(x))
const tomar = (doc, clase) => copia(Object.fromEntries(JUEGOS[clase].partes.map((k) => [k, doc[k]])))
const guardar = () => invoke('guardar_guardados', { datos: $state.snapshot(app.guardados) }).catch((e) => avisar(e, true))
export const nombres = (clase) => [...new Set([app.doc[clase], ...Object.keys(app.guardados[clase])])].sort((a, b) => a.localeCompare(b))
/** Pide un nombre que no esté usado. */
const pedir = (clase, titulo, valor, f) => (app.pregunta = { titulo: t(titulo), valor, f: (n) => { n = n.trim(); if (!n) return t('Escribe un nombre.'); if (n !== valor && nombres(clase).includes(n)) return t('Ya existe uno con ese nombre.'); f(n) } })
const libre = () => !enMarcha('') || avisar(t('Detén la transmisión y la grabación para cambiar de perfil.'))

function poner(clase, nombre, datos) {
  const d = completar({ ...copia($state.snapshot(app.doc)), ...copia(datos), [clase]: nombre }, { carpeta: app.doc.grabar.carpeta, sistema: app.sistema })
  for (const x of d.destinos) if (!d.lienzos.some((l) => l.id === x.lienzo)) x.lienzo = d.lienzos[0].id
  d.grabar.lienzos = d.grabar.lienzos.filter((x) => d.lienzos.some((l) => l.id === x))
  // Deshacer guarda escenas y fuentes: al cambiar de colección no debe mezclar las dos.
  if (clase === 'coleccion') app.olvidar()
  Object.assign(app, { elegidos: [], previa: {}, panel: null })
  app.doc = d
  app.lienzo = d.lienzos.find((l) => l.id === app.lienzo && l.on !== false)?.id ?? d.lienzos[0].id
  enviar()
}
export function usar(clase, nombre) {
  if (nombre === app.doc[clase] || !libre()) return
  const g = app.guardados[clase], datos = g[nombre]
  if (!datos) return
  g[app.doc[clase]] = tomar(app.doc, clase)
  poner(clase, nombre, datos)
  delete g[nombre]
  guardar()
}
export function crear(clase, duplicar) {
  if (!libre()) return
  pedir(clase, duplicar ? 'Duplicar' : JUEGOS[clase].nuevo, duplicar ? `${app.doc[clase]} 2` : '', (n) => {
    const limpio = completar({ ...nuevo({ sistema: app.sistema }) }, { carpeta: app.doc.grabar.carpeta, sistema: app.sistema })
    app.guardados[clase][app.doc[clase]] = tomar(app.doc, clase)
    // Los destinos son de la persona: un perfil nuevo empieza con los mismos, para no tener que poner las claves otra vez.
    poner(clase, n, duplicar ? tomar(app.doc, clase) : { ...tomar(limpio, clase), ...(clase === 'perfil' ? { destinos: app.doc.destinos } : {}) })
    guardar()
  })
}
export const renombrar = (clase) => pedir(clase, 'Cambiar el nombre', app.doc[clase], (n) => ajuste((d) => (d[clase] = n)))
export function borrar(clase) {
  const n = app.doc[clase], otro = nombres(clase).find((x) => x !== n)
  if (!otro) return avisar(t('Tiene que quedar al menos uno.'))
  if (libre()) app.pregunta = { titulo: t(JUEGOS[clase].borrar, n), si: t('Borrar'), f: () => { usar(clase, otro); delete app.guardados[clase][n]; guardar() } }
}
export async function exportar(clase) {
  const ruta = await save({ defaultPath: `${app.doc[clase].replace(/[\\/:*?"<>|]/g, '-')}.nora`, filters: [{ name: "Nora's Broadcaster", extensions: ['nora'] }] })
  // Las claves no están en el documento: el archivo se puede compartir sin miedo.
  if (ruta) invoke('escribir_archivo', { ruta, texto: JSON.stringify({ nora: clase, nombre: app.doc[clase], ...tomar(app.doc, clase) }, null, 1) }).then(() => avisar(t('Guardado sin tus claves de transmisión.'))).catch((e) => avisar(e, true))
}
export async function importar() {
  if (!libre()) return
  const ruta = await open({ filters: [{ name: "Nora's Broadcaster", extensions: ['nora', 'json'] }] })
  if (!ruta) return
  try {
    const x = JSON.parse(await invoke('leer_archivo', { ruta })), base = x.nombre || ruta.replace(/^.*[\\/]|\.\w+$/g, '')
    // Los archivos de antes traían todo junto: se separa en sus dos partes.
    const clases = x.nora ? [x.nora] : ['coleccion', 'perfil']
    if (!clases.every((c) => JUEGOS[c]?.partes.every((k) => x[k] !== undefined))) throw t('Ese archivo no es de Nora’s Broadcaster.')
    // Si trae las dos partes basta un aviso, el de la colección.
    const quedo = clases.map((c) => sumar(c, base, tomar(x, c)))
    avisarImportado(clases[0], quedo[0])
  } catch (e) { avisar(e instanceof SyntaxError ? t('Ese archivo está dañado.') : e, true) }
}
function sumar(clase, base, datos) {
  let n = base, i = 2
  while (nombres(clase).includes(n)) n = `${base} ${i++}`
  app.guardados[clase][n] = datos
  // Primero queda guardado; después se pone en uso.
  guardar()
  usar(clase, n)
  return app.doc[clase] === n && n
}
const avisarImportado = (clase, n) => n && avisar(t(clase === 'perfil' ? 'Perfil «{0}» importado y en uso. No trae escenas ni claves de transmisión: las claves se ponen otra vez en cada destino.' : 'Colección «{0}» importada y en uso.', n))
/** Al abrir: separa los perfiles de versiones anteriores, que guardaban todo junto. */
export function traerViejos() {
  const v = JSON.parse(localStorage.getItem('perfiles') ?? '{}')
  if (!Object.keys(v).length) return
  for (const [n, d] of Object.entries(v)) for (const c of ['perfil', 'coleccion']) if (!nombres(c).includes(n)) app.guardados[c][n] = tomar(completar(d, { carpeta: app.doc.grabar.carpeta, sistema: app.sistema }), c)
  localStorage.removeItem('perfiles')
  guardar()
}

/** Trae las escenas de OBS. Las fuentes se llaman igual; lo que no exista aquí se avisa. */
export async function deObs({ nombre, ruta }) {
  if (!libre()) return
  try {
    const { doc, faltan } = desdeObs(JSON.parse(await invoke('leer_archivo', { ruta })), { sistema: app.sistema, tipos: app.tipos.fuentes.map((x) => x.tipo), filtros: app.tipos.filtros.map((x) => x.tipo), lienzos: $state.snapshot(app.doc.lienzos), transicion: $state.snapshot(app.doc.transicion) }, uid)
    avisarImportado('coleccion', sumar('coleccion', nombre, doc))
    if (faltan.length) avisar(t('Esto de OBS no se pudo traer: {0}', faltan.join(', ')), true)
  } catch (e) { avisar(e instanceof SyntaxError ? t('Ese archivo está dañado.') : e, true) }
}
import { desdeObs } from './obs.js'
