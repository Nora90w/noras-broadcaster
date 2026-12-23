// Lee una colección de escenas de OBS y la pasa a la forma de este documento. Sin dependencias, para poder probarla.
const LADO = { 1: 'izq', 2: 'der', 4: 'arr', 8: 'aba' }
const SONIDO = /^(wasapi_|pulse_|alsa_)/
/** Esquina de arriba a la izquierda a partir del punto de anclaje de OBS. */
function esquina(x, y, w, h, ancla = 5) {
  const lado = Object.keys(LADO).filter((k) => ancla & k).map((k) => LADO[k])
  return [lado.includes('der') ? x - w : lado.includes('izq') ? x : x - w / 2, lado.includes('aba') ? y - h : lado.includes('arr') ? y : y - h / 2]
}
export function desdeObs(o, { tipos, filtros, lienzos, transicion }, uid) {
  if (!Array.isArray(o?.sources)) throw 'Ese archivo no es de OBS.'
  const base = lienzos[0], W = o.resolution?.x || 1920, H = o.resolution?.y || 1080, kx = base.w / W, ky = base.h / H
  const faltan = new Set(), ids = new Map(), fuentes = [], escenas = []
  const clave = (s) => s.uuid ?? s.name
  const todas = [...o.sources, ...(o.groups ?? []), ...Object.entries(o).filter(([k, v]) => /^(DesktopAudio|AuxAudio)Device\d*$/.test(k) && v?.id).map(([, v]) => ({ ...v, _global: true }))]
  const filtrar = (s) => (s.filters ?? []).flatMap((f) => {
    const tipo = f.versioned_id ?? f.id
    if (!filtros.includes(tipo)) return faltan.add(f.name), []
    return [{ id: uid(), tipo, nombre: f.name, on: f.enabled !== false, ajustes: f.settings ?? {} }]
  })
  for (const s of todas) {
    if (s.id === 'scene' || s.id === 'group') { ids.set(clave(s), uid()); continue }
    let tipo = s.versioned_id ?? s.id, ajustes = s.settings ?? {}
    if (s.id === 'browser_source') { tipo = 'web'; ajustes = { clase: 'enlace', url: ajustes.is_local_file ? '' : ajustes.url ?? '', w: ajustes.width || 800, h: ajustes.height || 600 } }
    else if (!tipos.includes(tipo)) tipo = tipos.includes(s.id) ? s.id : null
    if (!tipo || (tipo === 'web' && !ajustes.url)) { faltan.add(s.name); continue }
    const id = uid()
    ids.set(clave(s), id)
    fuentes.push({ id, tipo, nombre: s.name, ajustes, filtros: filtrar(s), audio: { volumen: s.volume ?? 1, mudo: !!s.muted, pistas: s.mixers || 1, ...(s.monitoring_type ? { escuchar: s.monitoring_type } : {}) }, ...(s._global ? { global: true } : {}) })
  }
  for (const s of todas.filter((s) => s.id === 'scene' || s.id === 'group')) {
    const elementos = (s.settings?.items ?? []).flatMap((i) => {
      const fuente = ids.get(i.source_uuid) ?? ids.get(i.name)
      if (!fuente) return []
      const f = fuentes.find((x) => x.id === fuente)
      // Un sonido puesto en una escena suena siempre aquí.
      if (f && SONIDO.test(f.tipo)) { f.global = true; return [] }
      const e = { id: uid(), fuente, giro: i.rot ?? 0, izq: i.crop_left ?? 0, arr: i.crop_top ?? 0, der: i.crop_right ?? 0, aba: i.crop_bottom ?? 0, on: i.visible !== false, fijo: !!i.locked, encaje: 'dentro', x: 0, y: 0, w: base.w, h: base.h }
      if (i.scale?.x < 0) e.espejo = true
      if (i.scale?.y < 0) e.volteo = true
      const px = i.pos?.x ?? 0, py = i.pos?.y ?? 0
      if (i.bounds_type) {
        const [w, h] = [i.bounds.x, i.bounds.y], [x, y] = esquina(px, py, w, h, i.align)
        Object.assign(e, { x: x * kx, y: y * ky, w: w * kx, h: h * ky, encaje: { 1: 'estirar', 3: 'llenar', 6: 'original' }[i.bounds_type] ?? 'dentro' })
      } else {
        const sx = Math.abs(i.scale?.x ?? 1), sy = Math.abs(i.scale?.y ?? 1)
        const w = f?.ajustes.clase === 'enlace' ? f.ajustes.w : f ? 0 : W, h = f?.ajustes.clase === 'enlace' ? f.ajustes.h : f ? 0 : H
        // El tamaño real de una captura se sabe recién cuando llega la imagen.
        if (!w) e._obs = { px: px * kx, py: py * ky, sx: sx * kx, sy: sy * ky, ancla: i.align ?? 5 }
        else Object.assign(e, colocarObs({ px: px * kx, py: py * ky, sx: sx * kx, sy: sy * ky, ancla: i.align ?? 5 }, e, { w, h }))
      }
      for (const k of ['x', 'y', 'w', 'h']) e[k] = Math.round(e[k])
      return [e]
    })
    escenas.push({ id: ids.get(clave(s)), nombre: s.name, lienzo: base.id, elementos, ...(s.id === 'group' ? { esGrupo: true } : {}) })
  }
  const orden = (o.scene_order ?? []).map((x) => x.name), puesto = (e) => (orden.indexOf(e.nombre) + 1 || 999)
  escenas.sort((a, b) => puesto(a) - puesto(b))
  if (!escenas.some((e) => !e.esGrupo)) throw 'Ese archivo no tiene escenas.'
  const activa = escenas.find((e) => e.nombre === (o.current_program_scene ?? o.current_scene)) ?? escenas.find((e) => !e.esGrupo)
  // Los otros lienzos nacen con la misma escena adentro, para acomodarla a gusto.
  const otros = lienzos.slice(1).map((l) => ({ id: uid(), nombre: activa.nombre, lienzo: l.id, elementos: [{ id: uid(), fuente: activa.id, x: 0, y: 0, w: l.w, h: l.h, giro: 0, izq: 0, arr: 0, der: 0, aba: 0, encaje: 'dentro', on: true }] }))
  return { doc: { lienzos: lienzos.map((l, i) => ({ ...l, escena: i ? otros[i - 1].id : activa.id })), fuentes, escenas: [...escenas, ...otros], transicion }, faltan: [...faltan] }
}
export function colocarObs(o, e, s) {
  const w = Math.max(8, (s.w - e.izq - e.der) * o.sx), h = Math.max(8, (s.h - e.arr - e.aba) * o.sy), [x, y] = esquina(o.px, o.py, w, h, o.ancla)
  return { x: Math.round(x), y: Math.round(y), w: Math.round(w), h: Math.round(h), encaje: Math.abs(o.sx - o.sy) < 0.001 ? 'dentro' : 'estirar' }
}
