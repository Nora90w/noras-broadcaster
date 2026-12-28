# Pruebas

## Matriz de compatibilidad

| Sistema | Equipo | Qué se verificó |
|---|---|---|
| Windows 10 22H2 (19044) | Laptop, i7 de 12.ª, RTX 3050 | Motor 0.2: grabación, 13 formatos, repetición, vista previa |
| Windows 11 | ninguno | Sin verificar |
| Ubuntu 24.04, X11 | contenedor sin tarjeta gráfica | Motor 0.2 completo |
| Ubuntu 24.04, Wayland (Mutter) | contenedor sin tarjeta gráfica | Motor 0.2: vista previa y grabación |
| AMD e Intel | ninguno | Sin verificar |

## Plan

Cada fase repite las pruebas anteriores. Las medidas se toman en las mismas condiciones que OBS: resolución, FPS, escena, codificador y destinos iguales.

1. App abierta y quieta.
2. Una escena sencilla.
3. Horizontal, vertical y las dos.
4. Cuatro destinos a la vez, a servidores locales de prueba. Nunca a los canales reales.
5. Transmitir y grabar.
6. Chat y overlays activos.
7. Todo a la vez.

Se anota CPU, GPU, RAM, VRAM, FPS y cuadros perdidos.

## Resultados

| Fecha | Prueba | Resultado |
|---|---|---|
| 2026-12-21 | Motor 0.2 en la laptop, 6 formatos y repetición, 1080p60 NVENC sin capas | 2,6 % CPU, 179 MB, 60 fps, 0 perdidos |
| 2026-12-21 | Motor 0.2 en la laptop, con texto y recortes encima | cerca de 5 a 6 % CPU |
| 2026-12-21 | libobs 33.0.3 compilado en Linux sin Qt ni CEF | Correcto, 283 pasos |

## 21 de diciembre de 2026: motor con libobs en la laptop (Laptop, i7 de 12.ª, RTX 3050, Windows 10 19044)

Pantalla de 1280x960 capturada con DXGI, lienzo 1920x1080 a 60 fps, NVENC H.264 CBR 6000 p3, sonido del PC. Servidores RTMP locales. 12 s por prueba, escritorio casi quieto. Cifras solo de `nora-motor.exe`; la GPU y la VRAM son del equipo entero (903 MB antes de empezar).

| Prueba | CPU | RAM | GPU | NVENC | VRAM total | Cuadros perdidos |
|---|---|---|---|---|---|---|
| 4 destinos | 0,91 % | 247 MB | 4 % | 16 % | 1092 MB | 0 |
| 4 destinos, 3 capas con recorte y giro | 0,76 % | 248 MB | 4 % | 16 % | 1097 MB | 0 |
| 3 horizontales + 1 vertical (2 compresiones) | 1,58 % | 382 MB | 9 % | 32 % | 1262 MB | 0 |
| 4 destinos con la vista previa abierta | 1,12 % | 245 MB | 6 % | 16 % | 1098 MB | 0 |
| Solo grabar en MKV | 0,85 % | 240 MB | 5 % | 17 % | 1090 MB | 0 |

Comprobado a la vista: vista previa con líneas, recorte, giro, foto. Falta: medir con un juego abierto y comparar con OBS en las mismas condiciones.

En Linux (X11, sin tarjeta gráfica): `nucleo/pruebas/prueba.py` y `nucleo/pruebas/vista.py` pasan. Corregido: las escenas seguían vivas al cerrar y el motor terminaba con un fallo.

## 22 de diciembre de 2026: auditoría, 0.3.1

| Prueba | Dónde | Resultado |
|---|---|---|
| `npm test` y `cargo test` | Linux | 25 y 8, todas pasan |
| `prueba.py` y `compartir.py` | Linux | Pasan; 3 capturas iguales usan 1 |
| 4 destinos, corte de 7 s en uno | Linux | 1006 cuadros, 0 perdidos en los otros; reconexión sola |
| 16 min con 4 destinos, grabación, chat y widgets | Linux | Motor 340 a 344 MB, 0 perdidos |
| Motor de Windows: 4 destinos y MKV, ventana y 2 juegos iguales | Wine | Imagen y sonido correctos, 0 perdidos |
| Instalador 0.3.1: instalar, `/UPDATE`, quitar | Wine | Correcto; conserva la configuración |
| `.deb` y AppImage | Ubuntu 24.04, X11 | Abren con vista previa |

Wine no confirma: captura de pantalla, `Windows.Graphics.Capture`, NVENC, voz SAPI, contadores de GPU ni WebView2.

## 22 de diciembre de 2026: mejoras después de la 0.3.1

| Prueba | Dónde | Resultado |
|---|---|---|
| `npm test` y `cargo test` | Linux | 30 y 11, todas pasan |
| Claves con GNOME Keyring abierto y sin llavero | Linux | Correcto en los dos casos |
| 4 destinos y un quinto que no responde | Linux | Los 4 siguen, 0 perdidos; el quinto muestra su error |
| Corte de unos 3 s en un destino | Linux | Reconexión sola; los otros tres sin cuadros perdidos |
| Dos chats en pantalla, uno de Kick y otro de Twitch | Linux | El mensaje de Kick sale solo en el de Kick |
| AV1 elegido, con Kick, Twitch, YouTube y otro servidor | Linux | Kick y Twitch salen en H.264; los otros dos en AV1 |
| Servidor que corta al segundo de conectar | Linux | A la tercera vez aparece el aviso; el otro destino sigue |

Sin probar: HEVC con tarjeta gráfica, RTMPS contra Twitch, KDE Wallet y estos cambios en Windows.

## 22 de diciembre de 2026: menos trabajo mientras se juega

`nucleo/pruebas/hoja.py`, Linux sin tarjeta gráfica, 4 núcleos, 30 fps, dos enlaces de 1080p, uno quieto y otro en movimiento. CPU de todo el motor, con el dibujo también en el procesador.

| Escena | 0.3.1, CPU de un núcleo | Ahora | Copiado ahora |
|---|---|---|---|
| Solo el enlace quieto (el otro se mueve sin verse) | 104 a 107 % | 66 a 70 % | 0 MB/s |
| Solo el enlace que se mueve | 106 % | 85 % | 225 MB/s |
| Ninguno | 47 % | 41 % | 0 MB/s |

Pasan `npm test` (31), `cargo test` (9), `prueba.py`, `compartir.py`, `vista.py` y `reposo.py`.
El motor de Windows compila y exporta la petición de la tarjeta de más potencia, pero no se ejecutó: Wine no abrió en este contenedor. Falta en Windows: la hoja, las dos tarjetas y medir con un juego abierto.

## 22 de diciembre de 2026: salir de la app y volver

`nucleo/pruebas/volver.py`, Linux con openbox y sin tarjeta gráfica. Ocho vueltas: minimizar, esperar unos 3 s y volver.

| Tiempo hasta que la vista previa revive | 0.3.1 | Ahora |
|---|---|---|
| Sin nada en marcha | 760 a 942 ms | 105 a 139 ms |
| Grabando | 536 a 885 ms | 105 a 149 ms |

El motor descansa tras 5 minutos sin que nadie lo mire (antes, unos 2,5 s) y baja a 10 fps en vez de 1. `NORA_REPOSO` cambia los segundos de espera en las pruebas.
En Windows el aviso de ventana al frente (`SetWinEventHook`) compila, pero falta probarlo.

## 22 de diciembre de 2026: turnos de la voz

| Prueba | Resultado |
|---|---|
| Un chat que manda cinco mensajes por cada uno que se lee (`npm test`) | Twitch, YouTube y TikTok se leen completos; Kick, el rápido, se salta el resto |

Sin probar: un directo real y las voces de Windows.

## 22 de diciembre de 2026: retraso de hasta 5 minutos

`nucleo/pruebas/retraso.py` en Linux sin tarjeta gráfica, contra servidores RTMP locales. Mide cuánto tarda en llegar un cambio de color y descuenta lo que tarda sin retraso (unos 0,4 s).

| Prueba | Resultado |
|---|---|
| 0, 20, 60, 120 y 300 s, 10 medidas de cada uno | A 0,03 s o menos de lo pedido |
| Servidor caído 2, 10 y 60 s, con 20 s de retraso | Vuelve solo. El retraso sigue igual |
| «Cortar ya», 5 veces antes de salir y 5 al aire | Termina en el momento |
| Detener normal con 8 s | Sale todo lo que faltaba y cierra |
| 4 destinos con 300 s, 6000 kbps | De 173 a 1050 MB de RAM: libobs guarda una copia por destino |
| App completa: cuenta atrás, en vivo, enviando lo que falta y cortar | Correcto con 4 destinos |

Sin probar: Windows, tarjetas gráficas y plataformas reales.

### Envío propio

`ENVIO=propio` en `retraso.py`, y `nucleo/pruebas/envio.py`. Linux, x264, servidores locales (ffmpeg y nginx-rtmp).

| Prueba | Resultado |
|---|---|
| 0, 15 y 300 s, 10 medidas de cada uno | A 0,02 s o menos de lo pedido |
| Servidor caído 2, 10 y 60 s, con 20 s de retraso | Vuelve solo. El retraso sigue igual |
| 4 destinos con 300 s, 6000 kbps | De 168 a 256 MB de RAM, y 152 MB en el archivo temporal |
| Mismos datos que la grabación, con y sin retraso, frente al envío de OBS | Los mismos paquetes en el mismo orden, sonido e imagen juntos. Igual si un destino se detiene y sigue otro |
| La red baja a 2 Mb/s durante 12 s | Salta cuadros (hueco de 1,6 s), el sonido no se corta y se recupera |
| 40 s contra nginx-rtmp, que corta a quien no responde, por RTMP y RTMPS | Sin cortes ni cuadros perdidos |
| AV1 por el envío propio (libsvtav1) | Llega y se puede leer |
| App completa con 4 destinos y 300 s | Cuenta atrás, en vivo a los 5 minutos y «Cortar ya» |
| Puerto cerrado, dirección mala, clave rechazada, certificado que no es de confianza | Cada uno con su aviso. Con retraso, el servidor caído se avisa al empezar |

### En Windows

Laptop, Windows 10, RTX 3050, NVENC H.264 a 6000 kbps. Motor nuevo ejecutado en una carpeta aparte, sin la app, contra servidores locales.

| Prueba | Resultado |
|---|---|
| Mismos datos que la grabación, 1080p60, con y sin retraso, y al irse un destino | Idénticos con el envío propio y con el de OBS |
| 0, 60 y 300 s, 10 medidas de cada uno, 360p30 | A 0,06 s o menos de lo pedido, con los dos envíos |
| 4 destinos con 300 s | Envío propio: de 207 a 278 MB, y 152 MB en disco. OBS: de 219 a 1127 MB |
| Servidor caído 2, 10 y 60 s, con 20 s de retraso | Vuelve solo. El retraso sigue igual |
| Red a 2 Mb/s durante 12 s, 720p60 | Hueco de imagen de 1,6 s, el sonido no se corta y se recupera |
| «Cortar ya» 10 veces, y detener normal | En el momento, y sale todo lo que faltaba |

Al medir el retraso a 1080p60 con nueve receptores que descomprimían en la misma laptop, los dos envíos parecían atrasarse igual: era el receptor. A 360p30 no ocurre.

Sin probar: la app completa con este motor en Windows, RTMPS en Windows, HEVC, AMD, Intel y plataformas reales. Por eso viene apagado.

## 22 de diciembre de 2026: 0.3.2 en la laptop y fallos corregidos

Laptop, Windows 10, motor nuevo. Unos 7 minutos abierta, sin transmitir.

| Prueba | Resultado |
|---|---|
| Vista previa tras 10 s minimizada | Imagen en el primer fotograma al volver |
| Grabación | H.264, 1080p a 60 fps, con imagen |
| En reposo | Motor: 1,7 % de CPU y 207 MB. Resto de la app: 0,2 % y unos 600 MB |

Salieron cuatro fallos. Corregidos después y probados solo en Linux: el aviso falso al agregar una escena, el de una fuente recién agregada, y la escena vertical vacía al quitar su pareja. El cambio de método de una pantalla oculta se corrigió con una prueba automática de la parte que decide si se ve; falta confirmarlo en Windows.

## 22 de diciembre de 2026: voces propias

App completa en Linux (Xvfb) con una salida de sonido virtual que se graba. Se quitó el inicio de sesión que se había probado antes ese día.

| Prueba | Resultado |
|---|---|
| 53 voces naturales descargadas y puestas a hablar | 51 quedan en la lista. Se quitaron urdu (el motor no la abre) y armenio (no se entendía) |
| Escuchar una prueba con la voz compacta y con una natural | Suenan las dos |
| Descargar una voz desde Ajustes, dos veces desde cero | La primera vez bajó el motor y falló la voz; al repetir, bien. Ahora reintenta tres veces: la segunda, completa en 5 s |
| Tres mensajes seguidos en español, árabe y ruso | Suenan los tres seguidos, sin errores |
| Abrir una configuración con alertas propias y una macro que mostraba una alerta | Se quitan, avisa una vez y lo demás queda igual. El chat y la voz del bot siguen |

Sin probar: las voces en Windows (aquí Wine se cierra) y cuánto pesan mientras se juega.

## 22 de diciembre de 2026: motor propio y 0.5.0 en la laptop

RTX 3050, monitor de 240 Hz. Solo grabación, sin transmitir.

**Fluidez.** Juego de prueba a pantalla completa, 1920x1080, cerca de 160 fps, NVENC H.264 CBR 6000 a 60 fps. No es un juego real.

| Caso | FPS del juego | Hasta el monitor (mediana) | CPU del motor | RAM |
|---|---|---|---|---|
| Sin grabar | 159,9 y 158,7 | 9,8 y 9,9 ms | | |
| Motor propio, pantalla | 160,1 | 10,1 ms | 0,3 % | 209 MB |
| Motor propio, juego | 161,0 | 10,1 ms | 0,1 % | 214 MB |
| Motor de OBS, pantalla | 160,4 | 10,1 ms | 0,7 % | 208 MB |
| Motor de OBS, juego | 158,3 | 9,9 ms | | |

**El escritorio de esa laptop se traba.** El compositor de Windows se detiene de 70 a 90 ms unas siete veces por segundo, sin nada de Nora abierto (`DwmFlush`). Al monitor el juego llega fluido, pero toda copia que pasa por el compositor (DXGI, `BitBlt`, `PrintWindow`) sale con esas pausas, en cualquiera de los dos motores. La captura de juego de OBS, que entra en el juego, no pasa por ahí. No depende del tipo de ventana, del puntero, de la carga de la tarjeta, del turno en la tarjeta ni de la ventana de Spotify, y ningún otro programa usa Desktop Duplication. Causa sin hallar; falta repetirlo después de reiniciar.

**Pausa con varios formatos.** En libobs la pausa vive en el codificador, que las grabaciones comparten: pausar la segunda daba error y la app seguía grabando. El motor propio podía perder hasta 2 s al reanudar. Corregidos los dos (`pause_output`), a 0,11 s o menos en 5 formatos.

**Consumo.** Pantalla capturada, horizontal y vertical a 1080p60 a la vez, NVENC, con el juego de prueba abierto. Dos medidas de 9 s por motor, alternadas.

| | Motor de Nora | Motor de OBS |
|---|---|---|
| CPU | 0,2 % | 0,7 % |
| RAM | 248 MB | 347 MB |
| Memoria de video | 167 MB | 419 MB |
| Codificador | 43 % | 48 % |
| Gráfica (3D) | 15,6 y 18,4 % | 16,4 y 17,4 % |
| RAM sin grabar | 38 MB | 64 MB |

En la gráfica (3D) hay empate: la diferencia entre dos medidas del mismo motor es mayor que la que hay entre motores.

**Cambiar de motor desde Ajustes.** Con la app instalada y abierta: de OBS a Motor de Nora sin cerrar la app, y después grabar en 5 formatos en horizontal y vertical con el botón. Bien.

**«Abrir carpeta» abría Documentos.** El aviso de grabación pasaba la ruta con `/` y el Explorador de Windows no la entiende. Ahora va con `\` y deja marcado el video.

## 22 de diciembre de 2026: 0.5.1, tirones de la grabación

**La laptop.** Con la programación de GPU por hardware apagada y tras reiniciar (las dos cosas a la vez), el compositor pasó de 88 paradas de más de 40 ms en 12 s a 1. La app avisa en Ajustes, Salida, si está encendida.

**El Motor de Nora.** Con el compositor sano aparecieron dos fallos propios:

- Cada segundo preguntaba los nombres de los monitores (`QueryDisplayConfig`), que detiene unos 40 ms el escritorio y el juego. Ahora solo si las pantallas cambiaron.
- Pedía el turno normal en la tarjeta y llegaba tarde con la tarjeta llena. Ahora pide el más alto que Windows permita.

Juego de prueba sin límite de FPS (unos 450 a 550), 1920x1080, motores abiertos sin permisos de administrador, unos 9 s de juego:

| Caso | FPS del juego | Peor 0,1 % | Cuadros atrasados | Imágenes repetidas con el juego en marcha |
|---|---|---|---|---|
| Nora, pantalla, antes | 437,8 | 3,3 ms | 21 | |
| Nora, pantalla | 472,9 | 3,9 ms | 0 | 2 |
| Nora, juego | 448,1 | 4,0 ms | 0 | 4 |
| OBS, pantalla | 442,5 | 4,4 ms | 0 | 1 a 6 |
| OBS, juego | 503,9 | 3,7 ms | 0 | no enganchó el juego: imagen fija unos 10 s |

Sin grabar, el juego dio entre 520 y 566 FPS. Falta con un juego real.

**App 0.5.1 instalada en la laptop.** Con cada motor: abrir, foto, 5 formatos en horizontal y vertical, pausa y reanudar. Los 20 videos con unos 26,5 s, 60 cuadros por segundo y sin errores. Grabando: Motor de Nora 1,6 % de CPU y 180 MB; OBS 2,3 % y 268 MB. La configuración quedó igual. Sin probar: directos, juego real, AMD.

## 22 de diciembre de 2026: 0.5.2, Fortnite real

Grabado por la persona con el Motor de Nora 0.5.1, 6000 kbps fijos:

| Video | Resultado |
|---|---|
| 1080p60, 59 s | Unos 38 s de juego seguidos sin imágenes repetidas |
| 1080p60, 34 s | Unos 31 s seguidos sin imágenes repetidas |
| 1080p120, 65 s | 7840 cuadros, sin saltos de tiempo |

Se ve pixelado: la grabación usaba la compresión del directo. Ahora Ajustes, Grabación, separa «La del directo» y «QP», con el nivel a elegir. El Motor de Nora usaba además el perfil main de H.264 y pasa a high.

**Cámara.** El Motor de Nora no abría cámaras de 30 cuadros: pedía 30,00003 y DirectShow compara el intervalo exacto (333332 contra 333333). Comprobada la cuenta con `av_parse_video_rate` para 11 intervalos; falta abrirla en la laptop.

## 0.5.4: fps de 30 a 240 (Windows, RTX 3050, monitor de 240 Hz)

Juego de prueba a 240 fps, 8 segundos por grabación. `matriz.py` graba y `hora.py` cuenta los cuadros repetidos.

| fps | Motor de Nora, repetidos |
|---|---|
| 30 y 60 | 0 |
| 90 | 1 de 721 |
| 120 | 3 de 958 |
| 144 | entre 2 y 14 de unos 1150 |
| 165 | 36 de 1313 |
| 180 | 47 de 1434 |
| 200 | 30 de 1592 |
| 240 | entre 122 y 211 de unos 1900 |

A más de 144 fps parte de los repetidos vienen de Windows, que no muestra todas las imágenes del juego.
El motor de OBS cambia mucho de una prueba a otra: a 144 fps dio 1 y 279 repetidos de 872.

Calidad de grabación en H.264 con QP 20: el ajuste p5 pesa 5 % menos que p2 y se parece más al original (`calidad.py`).
Ninguno de los dos cambia los fps del juego (`carga.py`).

## 23 de diciembre de 2026: 0.5.6, consumo y fps

Todo en la Laptop (RTX 3050, monitor de 240 Hz), grabando en 1080p con H.264 y QP 20. Las pruebas se paran solas si la gráfica llega a 80 °C.

**Cambios.** Codificador propio para NVIDIA (`nucleo/src/nvidia.cpp`); nada se redibuja si la imagen no cambió; tope de 1000 fps; captura por turnos cuando el juego y la grabación van a la misma velocidad; opción «Movimiento suave», que mezcla las imágenes del juego que caen en cada cuadro; la memoria de video se devuelve tras 3 s sin uso.

CPU contada en ciclos (`ciclos.py`): Windows no ve bien a quien despierta un instante.

| Medida (app entera contra OBS Studio 33.0.3 entero) | Nora, segundo plano | Nora, ventana abierta | OBS Studio |
|---|---|---|---|
| Sin grabar: RAM propia, CPU, VRAM, 3D | 47 MB, 0,15 %, 54 MB, 0 % | 118 MB, 0,56 %, 114 MB, 0 % | 53 MB, 1,06 %, 37 MB, 23 % |
| Juego a 240, graba a 60 | 84 MB, 0,39 %, 134 MB, 3 % | 170 MB, 0,50 %, 183 MB, 2 % | 210 MB, 0,96 %, 217 MB, 5 % |
| Juego a 240, graba a 144 | 110 MB, 0,80 %, 202 MB, 6 % | 195 MB, 0,95 %, 251 MB, 6 % | 211 MB, 2,20 %, 269 MB, 8 % |
| Juego a 240, graba a 240 | 112 MB, 1,20 %, 202 MB, 11 % | 202 MB, 1,33 %, 252 MB, 9 % | 212 MB, 3,77 %, 269 MB, 18 % |

Punto débil: con la ventana abierta y sin grabar Nora usa más RAM, porque la ventana web pide unos 82 MB.

**Pasos parejos.** Porcentaje de pasos que se apartan más de un 40 % del ideal, sin contar el primer segundo (`matriz4.py`, 8 s):

| Juego a grabación (fps) | Fuera de paso |
|---|---|
| 60 a 60, 120 a 120, 144 a 144, 200 a 200 | entre 0 y 3 % |
| 240 a 60 y a 30 | 0 % |
| 240 a 90 | entre 0 y 12 % |
| 240 a 120 | entre 0 y 39 % según la prueba |
| 120 a 60 | entre 3 y 7 % |

A 240 por 120 las horas de Windows salen parejas en 689 de 699 pasos. La diferencia parece venir de la fase entre el juego y el compositor de Windows, no de la captura.

Lecciones: descansar entre pedidos con un juego en marcha pierde imágenes durante 200 ms seguidos; al pedir una imagen por cuadro no se puede medir la velocidad del juego; el hilo despierta hasta 1,5 ms tarde, así que se pide antes de la media vuelta.

Grabó 300, 360 y 500 fps sin saltos; pidiendo 700 dio 687, y pidiendo 1000, unos 339.
Movimiento suave, juego a 200 y grabación a 60: la desviación de cada paso baja de 0,94 a 0,35 píxeles.

## 23 de diciembre de 2026: 0.5.6 contra el motor en curso, con la gráfica ligera y casi al tope
Laptop con RTX 3050, monitor de 240 Hz, Windows 10, juego de prueba de cuadraditos, grabando H.264 a QP 20 en 1920x1080. Guion: `nucleo/pruebas/windows/cuadritos.py`. Máximo 72 °C. Fps del juego:

| Juego | Sin grabar | A 60: 0.5.6 / en curso | A 120: 0.5.6 / en curso |
|---|---|---|---|
| 240 ligero | 240 | 240 / 240 | 240 / 240 |
| 240 casi al tope | 239 | 206 / 209 | 198 / 205 |
| 360 ligero | 360 | 359 / 359 | 359 / 359 |
| 360 casi al tope | 347 | 294 / 298 | 283 / 292 |
| 500 ligero | 499 | 499 / 497 | 498 / 497 |
| 500 casi al tope | 459 | 394 / 396 | 384 / 381 |
| 1000 ligero | 963 | 852 / 805 | 790 / 746 |
| 1000 casi al tope | 897 | 773 / 736 | 803 / 686 |

Imágenes repetidas en 7 segundos (420 a 60, 840 a 120):

| Juego | A 60: 0.5.6 / en curso | A 120: 0.5.6 / en curso |
|---|---|---|
| 240 ligero | 105 / 102 | 27 / 212 |
| 240 casi al tope | 32 / 67 | 212 / 318 |
| 360 ligero | 2 / 3 | 4 / 3 |
| 360 casi al tope | 17 / 64 | 177 / 322 |
| 500 ligero | 0 / 6 | 2 / 5 |
| 500 casi al tope | 2 / 67 | 186 / 328 |
| 1000 ligero | 1 / 74 | 119 / 387 |
| 1000 casi al tope | 0 / 41 | 8 / 351 |

El video a 60 con el juego a 240 repetía con un ciclo exacto de 3 cuadros (0, 33 y 17 ms), igual al grupo de cuadros B: NVENC ocupaba el acceso a la tarjeta mientras comprimía el grupo y la captura esperaba. Desde la 0.5.7 NVENC tiene su propio acceso y los cuadros se comparten sin copiarlos.

Segunda ronda, ya con el arreglo (`ronda.py`, máximo 73 °C). Imágenes repetidas en 7 segundos y, entre paréntesis, fps del juego. La 0.5.6 corrió con el turno más alto en la tarjeta y la nueva con el turno alto:

| Juego | Graba a | 0.5.6 | Nueva sin el arreglo | Nueva con el arreglo | Con el arreglo y sin copiar el color |
|---|---|---|---|---|---|
| 240 ligero | 60 | 76 (240) | 110 (240) | 0 (240) | 0 (240) |
| 240 ligero | 120 | 80 (240) | 20 (240) | 2 (240) | 1 (240) |
| 240 casi al tope | 60 | 34 (208) | 49 (211) | 5 (212) | 0 (211) |
| 240 casi al tope | 120 | 246 (199) | 380 (206) | 40 (210) | 29 (203) |
| 500 casi al tope | 60 | 3 (404) | 44 (404) | 4 (406) | 1 (407) |
| 500 casi al tope | 120 | 6 (382) | 321 (382) | 99 (400) | 71 (384) |

Falta mejorar: 120 con la gráfica casi al tope. En 500 por 120 la 0.5.6 dio 186 en la primera ronda y 6 en la segunda, así que ese caso cambia mucho de una vez a otra.

## 2026-12-23, RAM de la app entera en la laptop (0.5.7, `ram_web.py`, sin grabar, máximo unos 46 °C)

| Caso | En uso | Pedida | CPU | VRAM |
|---|---|---|---|---|
| Sin adornos web ni chats: programa 8, motor 27, ventana 7 | 43 MB | 118 MB | 0,22 % | 26 MB |
| Con un enlace web, como hoy (dos veces) | 199 y 189 MB | 375 y 362 MB | 0,42 y 0,35 % | 51 y 43 MB |
| `--disable-gpu` | 178 MB | 314 MB | 0,49 % | 30 MB |
| `--in-process-gpu` | 189 MB | 363 MB | 0,31 % | 43 MB |
| `--force_low_power_gpu` | 212 MB | 416 MB | 0,51 % | 45 MB |
| `--disable-gpu` y pocos procesos | 180 MB | 324 MB | 0,25 % | 30 MB |

Ninguna opción del navegador ahorra más de un 10 %, así que se deja como estaba: sin la tarjeta, un adorno animado gastaría procesador. Con la página de TikTok abierta, el proceso gráfico del navegador llegó a 199 MB pedidos (17:50 UTC).

**Cambios de la 0.5.8, sin probar en Windows:** el chat de Kick y Twitch lo lee `cerebro.rs` sin navegador (probado en Linux con el canal propio de Kick; Twitch solo con mensajes simulados); la página de TikTok no baja ni reproduce el video (probado con páginas de mentira); registro de consumo por grabación en la carpeta `consumo` de la configuración; color de AMD (ADL) e Intel y tabla de gamma de cualquier tarjeta. Intel: saturación leída de su matriz de color (ControlLib.dll), sin equipo para probarla. Lo que se cambia en los botones del monitor no llega al equipo.

## 23 de diciembre de 2026: voces en otros idiomas (1.0.1)

Hasta la 1.0.0, el bot leía el inglés, el francés o el alemán con las reglas de la voz elegida, casi siempre español. Ahora `src/nucleo/lengua.js`
reconoce el idioma de cada mensaje.

| Prueba en Linux | Resultado |
|---|---|
| Bajar las voces nuevas y las 40 naturales con el código de la app (`todas_las_voces` en `voz.rs`) | Todas bajan, sin fallas |
| Cada voz nueva en cada idioma, 9 por 31, transcrita con Whisper small | 279 de 279 hablan; entre 2 y 3 letras mal de cada 100 en promedio. Lo más flojo, el hindi (hasta 22) |
| Las 40 naturales | Todas hablan. Se quitó Aivars, en letón: 28 letras mal de cada 100, y las nuevas hablan letón mejor |
| Bengalí, canarés, malabar, cingalés, telugu, guyaratí, maratí, albanés, islandés | Hablan, pero Whisper small no sirve para juzgarlas: falta que las oiga alguien que hable el idioma |
| Reconocer el idioma: trozos de 3 a 6 palabras de textos ajenos, 10 idiomas | 4.176 de 4.477 (93 %); en español, 492 de 499 |

Sin probar: las voces en un directo real y en Windows. El chino sigue con la voz compacta.

### Voces limpias, después de oírlas en la laptop

Con la velocidad en 1,65 el modelo nuevo se comía los mensajes cortos («wenas» casi no se oía); las de Piper llegaban al volumen máximo, unos 8 dB
sobre las nuevas; y el motor de Piper quedó a medias en la laptop (57 diccionarios menos y sin `intonations`), así que no podía hablar.

| Prueba en Linux | Antes | Ahora |
|---|---|---|
| Letras mal entendidas (Whisper small), voz M2, mensajes cortos, velocidad 1,65 | 54 % | 2 % |
| Las otras ocho voces nuevas a 1,65 (`mensajes_cortos` en `voz.rs`) | sin medir | entre 2 y 12 % |
| Punto más alto del sonido de Piper | 100 % | 70 % como máximo |
| Preparar «Nora90w dice: wenas», con el programa ya abierto | 1,3 s | 0,6 s |
| Memoria del programa de voz | 494 MB | 494 MB; se cierra a los 30 s callado |
| Pausa entre dos mensajes seguidos | lo que tarda en prepararse | se prepara mientras suena el anterior |

Las naturales de idiomas que ya hablan las nuevas (24 de 39) no se ofrecen más; quien ya bajó una la conserva. Sin probar: en un directo real.

## Consumo y envío de la 1.0.1

| Prueba | Resultado |
|---|---|
| `nucleo/pruebas/adaptar.py juntos`: dos destinos y el internet baja a la mitad durante 32 s | 1.0.0: 288 cuadros perdidos en cada uno. 1.0.1: 0, y los kbps vuelven a subir solos después |
| `adaptar.py bajon`: dos destinos y un corte casi total de 4 s | Ninguno perdido, y la calidad no baja |
| `adaptar.py dos`: solo un destino va lento | El otro sigue a 6 Mbps sin perder ninguno |
| `adaptar.py tarda`: el servidor demora en contestar al empezar | La calidad no baja (en la primera 1.0.1 bajó al 70 % en un directo real de las 21:02, y ese cambio de kbps con NVENC funcionó sin cortes) |
| 3 s de tres clips de Fortnite (66 a 79 Mbps) comprimidos otra vez con x264 veryfast, SSIM | 8 Mbps: 0,887 a 0,925. 12: 0,924 a 0,952. 16: 0,943 a 0,965. 20: 0,954 a 0,972. **28 (repetición nueva): 0,968 a 0,981** |
| Lo mismo con HEVC (x265 faster) | A 16 Mbps, igual que H.264 o peor: no ayuda y muchos programas no lo abren |
| Página de TikTok apartada | Dibuja 4 veces por segundo, y al traerla a la pantalla vuelve a lo normal |


**Botón Actualizar (Wine 9, 23 de diciembre):** una 1.0.0 compilada aparte, con el mismo código pero buscando en un servidor local, encontró la 1.0.1, bajó el parche, comprobó la firma y quedó con los 664 archivos iguales a los del instalador completo. En Wine la app no se volvió a abrir sola al terminar: falta verlo en Windows.

## Versión 1.0.4: solo el Motor de Nora (25 de diciembre de 2026)

La app deja de traer el motor de OBS (libobs). Todo pasa por `nora-nucleo`. Si alguien tenía elegido OBS, la app abre igual con el Motor de Nora.

| Prueba | Dónde | Resultado |
|---|---|---|
| Grabar en MP4, MKV, MOV, TS y FLV, 4 destinos RTMP, repetición, pausa, reposo, captura compartida, vista | Linux | Correcto |
| Internet flojo (5 casos de `adaptar.py`), cortar y detener con retraso, retraso exacto de 20 s | Linux | Correcto |
| App entera con un `estudio.json` que decía `motor: "obs"` | Linux | Abre, dibuja y mide |
| Pruebas de la app: 52 de JavaScript, 26 de Rust y 6 de la ventana | Linux | Correcto |
| De la 1.0.3 a la 1.0.4 con el parche y con el instalador completo | Wine | No queda ningún archivo del motor de OBS; de 665 a 404 archivos y de 106 a 96 MB |
| Voz natural: memoria propia hablando | Linux | De 478 a 46 MB, con el sonido idéntico byte por byte |
| Voz natural: convierte los modelos y habla | Wine | Correcto |

La voz lee sus modelos desde el disco (formato ORT, `mmap`) en vez de copiarlos a la memoria. La primera vez los convierte en un proceso aparte, en 1 s aquí.

Sin probar: esta versión en un Windows real, tarjetas AMD e Intel, y una cámara.

## Actualizar desde la app (para la versión siguiente a la 1.0.4)

La app busca sola al abrir y cada 6 horas, menos durante un directo o una grabación, y ofrece «Actualizar a la …» en un aviso y arriba. El motor se cierra recién al abrir el instalador.

| Prueba | Dónde | Resultado |
|---|---|---|
| Aviso y botón con la ventana real, y un instalador que no sirve | Linux | Lo dice y la app sigue, con el motor en marcha |
| La app real recibe un archivo alterado | Wine, ventana simulada | No lo instala: falla la firma y la app sigue abierta |
| La app real recibe el parche de la 1.0.3 a la 1.0.4 | Wine, ventana simulada | Baja, se cierra sola y queda la 1.0.4 completa (404 archivos) |

Sin probar: el botón en un Windows real. En Wine la app no se vuelve a abrir sola; en la laptop, el mismo instalador con las mismas opciones sí la abrió.

## Versión 1.0.5: salida a medida, cuenta atrás con donaciones y estilos de texto (25 de diciembre de 2026)

| Prueba | Dónde | Resultado |
|---|---|---|
| Escribir 1366 × 768 y 5300 kbps, y pulsar Guardar con el cursor todavía en la casilla | Linux, las dos ventanas | Se guarda todo junto y las escenas se acomodan |
| Directo a un servidor RTMP local, 1600 × 900, 60 fps y 4200 kbps | Linux | 832 cuadros a 60,0 fps, ninguno separado más de 17 ms, 4207 kbps |
| Cuenta atrás recién agregada | Linux | Se ve con su tiempo. Antes quedaba vacía hasta empezarla |
| 100 Kicks y dos suscripciones regaladas desde un Kick simulado, y una suscripción restando | Linux | +100 s, +120 s y −60 s en la cuenta |
| Racha de rosas y una galaxia en una página de TikTok simulada | Chromium | 5 y 1000 monedas, sin contar dos veces |
| Siete de los estilos de texto | Linux | Entran en la escena y se ven |
| Estilos de texto con el motor de Windows | Wine | Correcto salvo «Vertical», que Wine no dibuja. Se corrigió que un texto con borde podía perder la última letra |
| Instalar la 1.0.4 y encima el parche o el instalador completo de la 1.0.5 | Wine | Los dos dejan los mismos 404 archivos. El parche pesa 9,8 MB |
| Cuenta atrás corregida (sin fondo verde, vista previa que suma al elegir, conexión de cada canal y última donación) | App abierta en Linux, Kick simulado, las dos ventanas | Un reloj con el verde de fábrica se abre sin fondo; «Con fondo» lo pone gris oscuro; 100 Kicks suman o restan 01:40 en la prueba y, al llegar por el Kick simulado, en la cuenta de verdad. Sin probar: regalos reales de TikTok |
| Silenciar al bot y volver a activarlo: en reposo, mientras habla con cuatro en espera, con mensajes que llegan callado y pulsando rápido | App abierta en Linux, Kick simulado | Lee el primer mensaje que llega después de activarlo, en unas 3 centésimas de segundo. Lo que llegó callado no se lee |
| El sonido nuevo de Windows: cortar a la mitad y tocar el siguiente, 5 veces | Wine, con una salida de sonido simulada | Se corta al momento y el siguiente suena entero. Falta oírlo en un Windows real |
| Pruebas de la app: 56 de JavaScript, 31 de Rust y 6 de la ventana; `todo.py` del motor | Linux | Correcto |

Sin probar: regalos en un directo real de TikTok (dependen de cómo TikTok arma su página), Kicks en un canal real, y esta versión en un Windows real. La ventana de antes (web) se congeló una vez en Linux al cerrar un menú con Escape; no se repitió en cinco intentos.

## Versión 1.0.6: el bot lee aunque otra parte falle (26 de diciembre de 2026)

El bot no leía en el equipo de otra persona. No se sabe todavía cuál fue la causa ahí; estas son las que se hallaron y se corrigieron.

| Prueba | Dónde | 1.0.5 | 1.0.6 |
| --- | --- | --- | --- |
| Perfil nuevo, Kick simulado, dos mensajes | Wine | Habla | Habla |
| Lo mismo, con el motor de video sin abrir | Wine | Mudo: el chat no se conecta | Habla |
| Una voz que nunca contesta | Prueba de código | Esperaba 90 s por mensaje | A los 12 s lee con otra y la descansa un minuto |
| Instalar encima de la 1.0.4 y de la 1.0.5 con el parche | Wine | | 403 de 403 archivos, configuración igual |

El control remoto con el puerto ocupado también cortaba el chat al abrir: corregido leyendo el código, sin prueba propia. `registros/bot.txt` guarda si cada chat conecta, cuántos mensajes llegan y se leen, y los errores de la voz; nunca los mensajes ni los nombres de quienes escriben.

## Versión 1.0.7: la app no se traba con un juego pesado abierto (28 de diciembre de 2026)

En la captura de un amigo la app iba a 30 fps, con 33,3 ms por imagen y 4204 imágenes perdidas. Con el juego llenando la tarjeta gráfica, el motor esperaba en dos sitios: al mostrar la vista previa (`Present`) y al traer la imagen para grabar (`Map`). Mientras esperaba, mover una fuente o pulsar un botón también esperaba.

Medido con un juego de prueba en Windows Server 2022 y 2025 en la nube, sin tarjeta gráfica (todo se dibuja por procesador):

| Prueba | 1.0.6 | 1.0.7 |
| --- | --- | --- |
| Motor con un juego ligero | 56 a 60 fps, 1 a 13 ms | 60 fps, 0,2 a 0,3 ms |
| Motor con la tarjeta saturada | 0 a 49 fps, hasta 120 ms | 51 a 60 fps, 0,1 a 0,3 ms (una medida de arranque, 29 fps) |
| Peor espera al mover la captura | 179 a 196 ms | 1 a 6 ms |
| Imágenes distintas grabadas, juego ligero | 191 y 248 | 341 a 454 |
| Imágenes distintas grabadas, tarjeta saturada | 30 a 148 | 31 a 74: aquí el límite es la tarjeta |

También se corrigió: la captura automática elegía la propia ventana de Nora; FiveM no se encontraba si cambiaba su número de edición; la captura saltaba al centro al moverla antes de la primera imagen; si la tarjeta gráfica se reinicia, el motor se vuelve a abrir solo; y, en automático, un juego ya abierto quedaba en negro hasta volver a él.
