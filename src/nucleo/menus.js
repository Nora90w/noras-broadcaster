// La barra de menús, con el mismo orden que OBS. Cada menú se arma al abrirlo, así siempre muestra lo que hay.
import { app, ajuste, avisar, accion, deshacer, rehacer, fuente, enMarcha } from './estado.svelte.js'
import { elegido, copiar, pegar, pegarAparte, copiarFiltros, pegarFiltros, hay, duplicar, quitar, menuColocar, menuOrden } from './acciones.svelte.js'
import { usar, crear, renombrar, borrar, exportar, importar, deObs, nombres } from './juegos.svelte.js'
import { completar } from './documento.js'
import { t } from './idioma.svelte.js'
const { invoke } = window.__TAURI__.core
const { open } = window.__TAURI__.dialog
const mal = (e) => avisar(e, true)
const pagina = (k) => () => (app.pagina = k)
const si = (clave, texto) => ({ text: t(texto), checked: app.doc.interfaz[clave], f: () => ajuste((d) => (d.interfaz[clave] = !d.interfaz[clave])) })

const juego = (clase) => () => [
  { text: t(clase === 'perfil' ? 'Nuevo perfil' : 'Nueva colección'), f: () => crear(clase) },
  { text: t('Duplicar'), f: () => crear(clase, true) }, { text: t('Cambiar el nombre'), f: () => renombrar(clase) },
  { text: t('Borrar'), enabled: nombres(clase).length > 1, f: () => borrar(clase) },
  '-', { text: t('Importar'), f: importar }, { text: t('Exportar a un archivo'), f: () => exportar(clase) },
  '-', ...nombres(clase).map((n) => ({ text: n, checked: n === app.doc[clase], f: () => usar(clase, n) })),
]
async function convertir() {
  const archivo = await open({ defaultPath: app.doc.grabar.carpeta, filters: [{ name: t('Grabaciones'), extensions: ['mkv', 'mp4', 'mov', 'ts', 'flv', 'webm', 'avi'] }] })
  if (archivo) app.pregunta = { titulo: t('Convertir a'), opciones: ['mp4', 'mov', 'mkv', 'webm', 'avi', 'gif', 'mp3', 'm4a', 'wav', 'flac', 'opus'], valor: 'mp4', si: t('Convertir'), f: (formato) => { invoke('convertir', { archivo, formato }).catch(mal) } }
}
function temporizador(minutos) {
  app.temporizador = minutos
  accion('temporizador', { minutos })
  avisar(minutos ? t('Todo se detendrá en {0} minutos.', minutos) : t('Temporizador cancelado.'))
}
/** Busca una versión nueva y avisa solo si todavía no se ofreció. Devuelve si hay una. */
export async function ofrecer(callada = false) {
  const v = await invoke('buscar_version')
  if (v && !(callada && app.nueva?.version === v.version)) avisar(t('Hay una versión nueva: {0}.', v.version), false, { texto: t('Actualizar a la {0}', v.version), f: actualizar })
  if (v || !callada) app.nueva = v
  return !!v
}
export async function actualizar() {
  if (app.bajando !== null) return
  app.bajando = 0
  avisar(t('Descargando la versión nueva. La app se cierra y se abre sola, con tus escenas y ajustes iguales.'))
  try { await invoke('actualizar') } catch (e) { avisar(e, true) }
  app.bajando = null
}
export async function buscar() {
  try { if (!(await ofrecer())) avisar(t('Ya tienes la última versión.')) } catch { avisar(t('No pude buscar versiones nuevas. Revisa tu conexión.'), true) }
}

export const MENUS = (ver) => [
  ['Archivo', () => [
    { text: t('Ver grabaciones'), f: () => invoke('abrir_carpeta', { ruta: app.doc.grabar.carpeta }).catch(mal) }, { text: t('Convertir una grabación'), f: convertir },
    '-', { text: t('Ajustes'), f: pagina('general') }, { text: t('Abrir la carpeta de ajustes'), f: () => invoke('abrir_datos', { que: 'ajustes' }).catch(mal) },
    '-', si('encima', 'Siempre visible'), { text: t('Cerrar la ventana y seguir en segundo plano'), f: () => invoke('aligerar') },
    '-', { text: t('Salir'), f: () => (Object.keys(app.salidas).length ? (app.pregunta = { titulo: (t('Estás transmitiendo o grabando. ¿Detener todo y salir?') + (enMarcha('directo:') && app.doc.salida.retraso ? ' ' + t('Se perderá lo que el retraso todavía no envió.') : '')), si: t('Salir'), f: () => { invoke('salir_app') } }) : invoke('salir_app')) },
  ]],
  ['Editar', () => {
    const h = hay(), e = elegido(), f = fuente(e?.fuente)
    return [
      { text: t('Deshacer'), enabled: app.deshacer > 0, f: deshacer }, { text: t('Rehacer'), enabled: app.rehacer > 0, f: rehacer },
      '-', { text: t('Copiar'), enabled: !!e, f: copiar }, { text: t('Pegar'), enabled: h.copia, f: pegar }, { text: t('Pegar como fuente aparte'), enabled: h.copia, f: pegarAparte },
      { text: t('Duplicar'), enabled: !!e, f: duplicar }, { text: t('Quitar'), enabled: !!e, f: quitar },
      '-', { text: t('Copiar filtros'), enabled: h.propios, f: copiarFiltros }, { text: t('Pegar filtros'), enabled: h.filtros && h.fuente, f: pegarFiltros },
      '-', menuColocar(), menuOrden(), si('bloqueo', 'Bloquear la vista previa'),
      '-', { text: t('Propiedades'), enabled: !!f, f: () => (app.panel = { clase: 'propiedades', fuente: f.id }) },
    ]
  }],
  ['Vista', () => [
    { text: `${t('Pantalla completa')}\tF11`, checked: app.completa, f: completa }, si('estudio', 'Modo estudio'),
    { text: t('Rendimiento'), checked: !ver.oculto('estadisticas'), f: () => ver.poner('estadisticas', ver.oculto('estadisticas')) },
    '-', si('guias', 'Zonas seguras'), si('iman', 'Imán al mover'),
    '-', { text: t('Tema'), items: [['oscuro', 'Oscuro'], ['claro', 'Claro']].map(([k, n]) => ({ text: t(n), checked: app.doc.interfaz.tema === k, f: () => ajuste((d) => (d.interfaz.tema = k)) })) },
    { text: t('Tamaño de la interfaz'), items: [0.85, 1, 1.15, 1.3, 1.5].map((z) => ({ text: `${Math.round(z * 100)} %`, checked: app.doc.interfaz.escala === z, f: () => ajuste((d) => (d.interfaz.escala = z)) })) },
  ]],
  ['Paneles', () => [
    ...ver.lista.map(([id, n]) => ({ text: t(n), checked: !ver.oculto(id), f: () => ver.poner(id, ver.oculto(id)) })),
    '-', si('fijos', 'Bloquear paneles'),
    { text: t('Volver al orden de fábrica'), f: () => { const { paneles, medidas } = completar({ fuentes: [], lienzos: [], escenas: [], chat: {} }, {}).interfaz; ajuste((d) => Object.assign(d.interfaz, { paneles, medidas, anchos: {} })); dispatchEvent(new Event('nora-medidas')) } },
  ]],
  ['Perfil', juego('perfil')],
  ['Colección de escenas', () => juego('coleccion')()],
  ['Herramientas', () => [
    { text: t('Botones y macros'), f: pagina('macros') }, { text: t('Chat y bot'), f: pagina('chat') }, { text: t('Control remoto'), f: pagina('remoto') }, { text: t('Atajos'), f: pagina('atajos') },
    '-', { text: t('Perfil de rendimiento'), f: pagina('salida') },
    { text: t('Detener todo en'), items: [...[15, 30, 60, 120, 180, 240].map((m) => ({ text: m < 60 ? t('{0} minutos', m) : m === 60 ? t('1 hora') : t('{0} horas', m / 60), checked: app.temporizador === m, f: () => temporizador(m) })), '-', { text: t('Cancelar'), enabled: app.temporizador > 0, f: () => temporizador(0) }] },
  ]],
  ['Ayuda', () => [
    { text: t('Manual'), f: () => invoke('abrir_manual').catch(mal) }, { text: t('Buscar actualizaciones'), f: buscar },
    '-', { text: t('Ver el registro'), f: pagina('acerca') }, { text: t('Abrir la carpeta de registros'), f: () => invoke('abrir_datos', { que: 'registros' }).catch(mal) },
    '-', { text: t('Acerca de'), f: pagina('acerca') },
  ]],
]
/** Las colecciones de OBS se buscan al abrir el menú, porque pueden cambiar. */
export async function conObs(items) {
  const l = await invoke('escenas_obs').catch(() => [])
  return l.length ? [...items.slice(0, 6), { text: t('Traer escenas de OBS'), items: l.map((x) => ({ text: x.nombre, f: () => deObs(x) })) }, ...items.slice(6)] : items
}
export function completa() {
  app.completa = !app.completa
  dispatchEvent(new Event('nora-medidas'))
}
