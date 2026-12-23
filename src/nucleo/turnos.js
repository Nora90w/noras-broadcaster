/**
 * Fila de la voz, por turnos entre plataformas. Si el chat va muy rápido se salta mensajes, así la voz no queda atrasada,
 * pero cada plataforma tiene siempre un lugar: un chat rápido no tapa a los demás.
 */
export function turnos(normal = 3) {
  let fila = [], n = 0
  const ultimo = {}
  return {
    entrar(x, sitio = '', tope = normal) {
      if (fila.length >= tope && fila.some((y) => y.sitio === sitio)) return false
      if (fila.length >= tope) {
        // Le quita el lugar más nuevo a quien tenga varios. Si nadie tiene varios, entra igual: a lo más hay uno por plataforma.
        const cuantos = (s) => fila.filter((y) => y.sitio === s).length
        const i = fila.findLastIndex((y) => cuantos(y.sitio) > 1)
        if (i >= 0) fila.splice(i, 1)
      }
      fila.push({ x, sitio })
      return true
    },
    /** Le toca a la plataforma que lleva más tiempo sin hablar. */
    sacar() {
      if (!fila.length) return
      let i = 0
      fila.forEach((y, j) => { if ((ultimo[y.sitio] ?? 0) < (ultimo[fila[i].sitio] ?? 0)) i = j })
      const [{ x, sitio }] = fila.splice(i, 1)
      ultimo[sitio] = ++n
      return x
    },
    vaciar() { fila = [] },
    get largo() { return fila.length },
  }
}
