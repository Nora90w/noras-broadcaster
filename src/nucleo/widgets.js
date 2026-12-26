// Catálogo de widgets: tamaño inicial y formulario. Usa los mismos campos que declara el motor.
const n = (clave, nombre, min, max, paso = 1, barra) => ({ clase: 'entero', clave, nombre, min, max, paso, barra })
const l = (clave, nombre, de) => ({ clase: 'lista', clave, nombre, de: de.map(([v, nombre]) => ({ v, nombre })) })
const x = (clave, nombre, modo) => ({ clase: 'texto', clave, nombre, modo })
const si = (clave, nombre) => ({ clase: 'si', clave, nombre })
const MEDIDA = [n('w', 'Ancho', 16, 1920), n('h', 'Alto', 16, 1920)]
const CUERPO = [x('letra', 'Tipo de letra'), n('tam', 'Tamaño de letra', 8, 200)]
const ESTILO = [...CUERPO, { clase: 'tono', clave: 'color', nombre: 'Color de la letra' }, { clase: 'tono', clave: 'acento', nombre: 'Color de acento' }, { clase: 'tono', clave: 'fondo', nombre: 'Color de fondo' }, n('opacidad', 'Opacidad del fondo', 0.05, 1, 0.05, true)]
const base = { letra: 'Segoe UI', tam: 28, color: '#ffffff', acento: '#16e05a', fondo: '#111111', opacidad: 0.9 }

export const WIDGETS = {
  enlace: { nombre: 'Enlace del navegador', w: 800, h: 600, campos: [x('url', 'Dirección'), ...MEDIDA], valores: { url: '' }, nota: 'Sirve para enlaces de Social Stream Ninja, StreamElements, Streamlabs y cualquier página. Su sonido sale por tus parlantes y se transmite con el sonido del PC.' },
  chat: { nombre: 'Chat en pantalla', w: 480, h: 640, valores: { ...base, tam: 24, lineas: 10, segundos: 0, de: '', sitios: true, colores: true }, campos: [l('de', 'Qué chat muestra', [['Kick', 'Kick'], ['Twitch', 'Twitch'], ['YouTube', 'YouTube'], ['TikTok', 'TikTok'], ['', 'Todos juntos']]), n('lineas', 'Mensajes a la vez', 1, 40), n('segundos', 'Ocultar después de (segundos, 0 nunca)', 0, 600), si('sitios', 'Marcar de qué sitio viene'), si('colores', 'Nombres con color'), ...ESTILO.slice(0, 3), ...MEDIDA] },
  reloj: { nombre: 'Reloj y cuenta atrás', w: 420, h: 130, valores: { ...base, tam: 48, opacidad: 0, titulo: '', modo: 'atras', fin: '¡Ya empezamos!', dura: 300, donar: 'no' }, campos: [l('modo', 'Modo', [['atras', 'Cuenta atrás'], ['adelante', 'Cronómetro'], ['hora', 'Hora actual']]), x('titulo', 'Título'), x('fin', 'Al terminar'), ...ESTILO, ...MEDIDA] },
  encuesta: { nombre: 'Encuesta y sorteo', w: 560, h: 360, valores: { ...base }, campos: [...ESTILO, ...MEDIDA], nota: 'Se ve solo mientras hay una encuesta o un sorteo. Se crean en el panel Actividad.' },
  html: { nombre: 'HTML y CSS propio', w: 800, h: 400, valores: { html: '<h1>Hola</h1>', css: 'h1 { color: #16e05a; font: 700 80px sans-serif }' }, campos: [x('html', 'HTML', 'largo'), x('css', 'CSS', 'largo'), ...MEDIDA], nota: 'Por seguridad no ejecuta programas. Si tu diseño usa JavaScript, ponlo como enlace del navegador.' },
}
