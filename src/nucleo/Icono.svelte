<script>
  // Dibujos propios de 16×16, sin biblioteca de iconos.
  const D = {
    mas: 'M8 3v10M3 8h10', menos: 'M3 8h10', arriba: 'M4 10l4-4 4 4', abajo: 'M4 6l4 4 4-4', cerrar: 'M4 4l8 8M12 4l-8 8',
    ojo: 'M1.5 8S4 3.5 8 3.5 14.5 8 14.5 8 12 12.500 8 12.500 1.500 8 1.500 8zM8 6a2 2 0 100 4 2 2 0 000-4z', ciego: 'M2 2l12 12M6.500 3.700A6.500 6.500 0 018 3.500c4 0 6.500 4.500 6.500 4.500a12 12 0 01-2 2.500M4 5a11 11 0 00-2.500 3S4 12.500 8 12.500a6 6 0 002.500-.6',
    llave: 'M4.500 7.500v-2a3.500 3.500 0 017 0v2M3.500 7.500h9v6h-9z', abierto: 'M4.500 7.500v-2a3.500 3.500 0 016.700-1.400M3.500 7.500h9v6h-9z',
    ajustes: 'M2 4.500h7M12 4.500h2M2 11.500h2M7 11.500h7M10.500 3v3M5.500 10v3', filtro: 'M2 3h12l-4.500 5.500V13l-3-1.500v-3z',
    sonido: 'M2.500 6v4H5l3.500 3V3L5 6zM11 5.500a3.500 3.500 0 010 5M12.800 3.500a6.300 6.300 0 010 9', mudo: 'M2.500 6v4H5l3.500 3V3L5 6zM11 6l3.500 4M14.500 6L11 10',
    grabar: 'M8 3.500a4.500 4.500 0 100 9 4.500 4.500 0 000-9z', pausa: 'M5.500 3.500v9M10.500 3.500v9', foto: 'M2 5h2.500L6 3h4l1.500 2H14v8H2zM8 6.500a2.300 2.300 0 100 4.600 2.300 2.300 0 000-4.600z',
    puntos: 'M3.500 8h.01M8 8h.01M12.500 8h.01', deshacer: 'M5 3L2 6l3 3M2 6h7a4 4 0 010 8H6', rehacer: 'M11 3l3 3-3 3M14 6H7a4 4 0 000 8h3', vinculo: 'M6.500 9.500l3-3M7 4.500l1.500-1.500a3 3 0 014.500 4.500L11.500 9M9 11.500L7.500 13A3 3 0 013 8.500L4.500 7',
    recorte: 'M4 1.500V12h10.500M1.500 4H12v10.500', repetir: 'M3 8a5 5 0 018.700-3.400L13 6M13 3v3h-3M13 8a5 5 0 01-8.700 3.400L3 10M3 13v-3h3', carpeta: 'M1.500 4h4.500l1.500 2h7v7h-13z', oreja: 'M3 9V8a5 5 0 0110 0v1M3 9h2v4H3zM11 9h2v4h-2z',
  }
  let { n, t = 16 } = $props()
</script>
<svg width={t} height={t} viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d={D[n]} /></svg>
