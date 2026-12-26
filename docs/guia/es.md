# Manual de Nora's Broadcaster

## Empezar en cinco pasos

1. **Agrega lo que quieres mostrar.** En {Fuentes}, pulsa **+** y elige pantalla, ventana, juego, cámara, imagen, texto, enlace o widget.
2. **Acomódalo en la vista previa.** Arrastra para mover y usa las esquinas para agrandar o achicar.
3. **Agrega tus plataformas.** En {Destinos}, pulsa **+**, elige Twitch, YouTube, Kick, TikTok u otro servidor y pega la clave de transmisión. Se guarda en el almacén seguro de tu sistema.
4. **Escribe tus canales de chat.** Basta con el nombre del canal o el enlace. No hace falta iniciar sesión.
5. Pulsa {Transmitir}, {Grabar} o los dos.

El idioma de la app se cambia en {Ajustes}, {General}.

## Vista previa

| Quiero | Hago |
|---|---|
| Mover una fuente | Arrastrarla. Se pega sola a los bordes y al centro |
| Agrandar o achicar | Arrastrar una esquina o un lado |
| Estirar a tu gusto | Mantener **Shift** y arrastrar una esquina o un lado |
| Recortar | Mantener **Alt** y arrastrar una esquina o un lado |
| Mostrar solo una parte | Mantener **Alt** y arrastrar un cuadro sobre la fuente |
| Cambiar un nombre | Doble clic en la escena o en el sonido. En una fuente, clic derecho y {Cambiar nombre} |
| Mostrar dos partes de lo mismo, por ejemplo vida e inventario | Elegir la primera parte, duplicar la fuente y elegir la otra |
| Girar | Arrastrar el punto de arriba |
| Deshacer y rehacer | Ctrl+Z y Ctrl+Y |

{Horizontal} y {Vertical} se ven y se transmiten a la vez. Una escena vinculada cambia en los dos.

## Capturar tu juego

- {Captura de juego} muestra solo el juego. Si abres el menú de Windows u otra ventana encima, tu público no la ve.
- {Captura de pantalla} muestra todo lo que ves en el monitor.
- Si sale en negro, abre las propiedades de la fuente y cambia el {Método de captura}.
- Con el {Motor de Nora} y una tarjeta NVIDIA, el color que pusiste en NVIDIA se copia solo. Con AMD o Intel, sube {Viveza de los colores} hasta que la vista previa se parezca a tu juego.

## Sonido

Cada sonido tiene volumen, silencio y medidor, y se puede cambiar mientras transmites o grabas. En **⋯** están los filtros, el retraso, las pistas y si quieres escucharlo.

## Chat, voz y tus enlaces

Puedes hacer solo la parte que te interese. Nada de esto pide tu contraseña ni iniciar sesión en la app.

### 1. Leer el chat de tus canales

1. Abre {Ajustes}, {Chat y bot}.
2. En {Tus canales}, escribe el nombre de tu canal o pega su enlace.
3. Vuelve al estudio. Los mensajes aparecen en el panel {Chat}.

![canales]

TikTok solo tiene chat mientras hay un directo. La app mira cada minuto si ya empezaste.

### 2. Elegir la voz del bot

1. En la misma página, baja a {Voz del bot}.
2. En {Voces nuevas}, descárgalas una vez. Son gratis, son las que mejor suenan y después funcionan sin internet.
3. Elige una voz y pulsa {Escuchar una prueba}.

- {Naturales}: más voces, que se descargan una por una.
- {De tu equipo}: las que ya tiene tu sistema.
- {Compactas, ya incluidas}: hablan más de 100 idiomas, pero suenan robóticas.
- {Automática} lee cada mensaje con la mejor voz que tengas en ese idioma.

Las voces las genera una computadora. Cuéntalo en tu canal si alguien puede confundirlas con una persona.

En {Qué lee el bot} eliges cuántos mensajes esperan su turno y qué pasa si traen insultos. Si el chat va muy rápido, el bot se salta algunos mensajes. Si no suena, revisa su volumen y que el sonido del equipo salga por tus audífonos.

### 3. Poner tus alertas, metas y otros enlaces

Las alertas y las metas vienen de tu servicio, como StreamElements o Streamlabs. La app muestra su enlace, igual que OBS.

1. En la página de tu servicio, copia el enlace para OBS de tu alerta u overlay.
2. En {Fuentes}, pulsa **+** y elige {Enlace del navegador}.
3. En {Propiedades}, pégalo en {Dirección} y pulsa {Cargar}.
4. Pon en {Ancho} y {Alto} el tamaño que te indique tu servicio. Para la pantalla completa suele ser 1920 y 1080.
5. Lanza una prueba desde la página de tu servicio.

![menu]

**No muestres esos enlaces en tu directo ni los compartas.** Quien los tenga puede ver tus alertas y, en algunos servicios, enviar avisos falsos.

El bot no puede leer lo que aparece en un enlace, porque solo llega como imagen y sonido.

### 4. Mostrar el chat en tu directo

1. En {Fuentes}, pulsa **+**, entra en {Widgets} y elige {Chat en pantalla}.
2. En {Propiedades} elige una plataforma o {Todos juntos}.

Twitch no permite mostrar en su directo el chat de otras plataformas. La app avisa si pasa.

### 5. Encuestas y sorteos

Abre el menú {Paneles} y marca {Actividad}. Ahí se crean, y la gente participa escribiendo en el chat. Para mostrarlos en tu directo, agrega el widget {Encuesta y sorteo}.

### 6. Cuenta atrás que cambia con las donaciones

1. Agrega el widget {Reloj y cuenta atrás}, escribe el {Tiempo de la cuenta} y pulsa {Empezar}.
2. En {Donaciones}, elige {Suma tiempo} o {Resta tiempo} y cuántos segundos vale cada una.
3. Pulsa {Probar donación} para ver qué pasaría. Tu cuenta de verdad no se mueve.
4. En {Conexión con tus canales}, revisa que TikTok y Kick digan {Conectado}. TikTok solo se conecta mientras estás en directo.

Cuentan los regalos de TikTok, los Kicks y las suscripciones de Kick, y las suscripciones, bits y Super Chat de Twitch y YouTube.

## Grabar

En {Ajustes}, {Grabación}, eliges el formato, la calidad y la carpeta. MKV, MP4, MOV, TS y FLV se guardan en vivo. AVI, WebM, GIF, MP3, M4A, WAV, FLAC y OPUS se crean al terminar.

{Repetición instantánea} guarda los últimos segundos cuando algo bueno ya pasó.

## Gastar menos

- Deja {Prioridad} en {Gastar lo mínimo} y {Codificador} en automático.
- Usa el mismo lienzo para varias plataformas: se comprime una sola vez para todas.
- En {Ajustes}, {General}, {Ventana}, deja {Ligera}. {La de antes} tiene las mismas funciones y usa más memoria. Elígela si la ligera te da problemas.
- Evita capturar la pantalla y el juego en la misma escena. La app te avisa si pasa.
- {Cerrar la ventana y seguir en segundo plano} libera la memoria de la ventana. Vuelve desde el icono junto al reloj.

## Botones, macros y celular

{Botones y macros} junta varios pasos en uno: cambiar de escena, silenciar, esperar o decir algo en voz alta. {Control remoto} muestra un código QR para manejar la app desde el celular en la misma red. Viene apagado.

## El menú de arriba

| Menú | Para qué |
|---|---|
| {Archivo} | Ver y convertir grabaciones, ajustes, siempre visible, salir |
| {Editar} | Deshacer, copiar, pegar, filtros, colocar, orden, bloquear la vista previa |
| {Vista} | Pantalla completa (F11), modo estudio, rendimiento, imán, tema y tamaño |
| {Paneles} | Mostrar, esconder, bloquear o devolver los paneles a su lugar |
| {Perfil} | Cómo transmites: calidad, destinos y grabación |
| {Colección de escenas} | Tus escenas y fuentes. Aquí también se traen las escenas de OBS |
| {Herramientas} | Macros, chat, control remoto, atajos y detener todo a una hora |
| {Ayuda} | Este manual, actualizaciones y registros |

{Traer escenas de OBS} solo lee sus archivos: OBS queda igual.

## Transmitir a varias plataformas

- Está probado con 4 destinos a la vez. Con más, la app avisa.
- Deja el códec en **H.264**. Kick, Twitch, TikTok y Facebook salen siempre en H.264 aunque elijas otro.
- Si un destino falla, su error queda escrito debajo del nombre. Los demás siguen.
- Si una plataforma corta enseguida varias veces, suele ser la clave.
- En {Ajustes}, {Salida}, elige {Personalizado} para poner la resolución, los fotogramas y el bitrate que quieras. Al final pulsa {Guardar cambios}.

### Retraso para partidas competitivas

En {Ajustes}, {Salida}, elige cuánto después ve el público tu juego: de 0 a 300 segundos (5 minutos). Se elige antes de transmitir y la calidad no cambia.

- Al empezar, cada destino dice en cuánto sale. Hasta entonces nadie ve nada.
- Si se corta internet, el retraso no se acorta.
- {Detener transmisión} deja salir lo que falta. {Cortar ya, sin enviar lo que falta} termina en el momento.
- Una clave equivocada se nota recién cuando termina el retraso. Prueba antes un directo corto sin retraso.

## Problemas

{Ajustes}, {Diagnóstico}, muestra qué está usando el equipo y abre los registros. Si el motor de video se cierra, la app lo vuelve a abrir sola.

En Linux con Wayland, el sistema pregunta qué pantalla compartir. Es normal.
