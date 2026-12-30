<img src="docs/imagenes/portada.png" alt="Nora's Broadcaster: transmite a varias plataformas a la vez, graba y lee tu chat. Gratis y de código abierto">

# Nora's Broadcaster

Transmite a varias plataformas a la vez, graba, guarda clips y muestra tu chat, gastando lo mínimo de tu PC. **Es gratis**: sin pagos, sin anuncios, sin cuenta y de código abierto (GPL-3.0 o posterior).

## Descargar

[**Descargar para Windows 10 y 11**](https://github.com/Nora90w/noras-broadcaster/releases/latest)

**Está en beta:** puede tener fallas. Si encuentras una, abre un ticket en nuestro [Discord](https://discord.gg/5XCkYngKKF), en el canal **#✉crear-ticket**.

**Por ahora está solo para Windows.** Linux y Mac vienen después, cuando estén probados.

La app no tiene una firma de pago, así que Windows puede mostrar «Windows protegió su PC» la primera vez. Si la bajaste de esta página, elige «Más información» y «Ejecutar de todas formas».

## Qué hace

- Transmite a varias plataformas a la vez, en horizontal y vertical.
- Retraso de hasta 5 minutos para partidas competitivas.
- Graba, y guarda clips de lo que acaba de pasar.
- Captura solo el juego, desde afuera: no se mete dentro del juego.
- Lee los chats de Kick, Twitch, TikTok y YouTube, con un bot que los dice en voz alta y salta los insultos.
- 10 idiomas.

## Ayuda

¿Algo falla o tienes una duda? Entra a nuestro [Discord](https://discord.gg/5XCkYngKKF) y abre un ticket en el canal **#✉crear-ticket**. Respondemos en 24 a 48 horas, a veces antes.

**English:** Problems or questions? Join our [Discord](https://discord.gg/5XCkYngKKF) and open a ticket in the **#✉crear-ticket** channel. We reply within 24 to 48 hours, sometimes sooner.

Si no usas Discord, también puedes contarlo en [Issues](https://github.com/Nora90w/noras-broadcaster/issues).

## Más información

- Manual: [docs/guia/es.md](docs/guia/es.md)
- Qué se probó y cuánto gasta: [docs/PRUEBAS.md](docs/PRUEBAS.md)
- Licencias de lo que incluye: [src-tauri/licencias/LEEME.txt](src-tauri/licencias/LEEME.txt)

## Cómo está hecho

La interfaz va aparte del motor y puede cerrarse sin cortar la transmisión.

- `nucleo/`: `nora-nucleo`, el Motor de Nora, en C++. Dibuja, mezcla, comprime y transmite. Recibe órdenes JSON, una por línea, por la entrada estándar y responde por la salida estándar.
- `ventana/`: la ventana de la app, en Rust con Slint.
- `voz/`: `nora-voz`, el programa que hace hablar las voces nuevas, y cómo compilar la compacta.
- `src-tauri/src/`: la app, en Rust con Tauri 2. Guarda el documento del estudio, abre y vigila el motor, y ejecuta todas las acciones.
  - `estudio.rs`: el documento y las acciones. `motor.rs`: el proceso del motor. `codificar.rs`: codificadores y conversiones.
  - `hoja.rs`: la única ventana web oculta, con todos los enlaces y widgets. El motor recorta cada pedazo.
  - `chat.rs` y `lector.js`: lectura del chat. `macros.rs`, `atajos.rs`, `remoto.rs`: automatización y control desde el celular.
- `src/`: la interfaz en JavaScript con Svelte 5. `src/hoja/` es lo que corre dentro de la ventana oculta: chat, bot, encuestas y widgets.

El documento (`estudio.json`) manda: lienzos, escenas, fuentes, sonidos, destinos y ajustes. Cada cambio se guarda, se envía al motor y este aplica solo la diferencia. De ahí salen deshacer, los perfiles y las copias diarias (`copias/`). Las claves de transmisión van al almacén seguro del sistema (en Linux sin llavero, a un archivo privado del usuario), nunca al documento.

## Compilar

Necesitas Node 22, Rust y las dependencias de Tauri 2.

1. Motor
   - Hacen falta las bibliotecas de FFmpeg 8.1 y sus cabeceras (`FF_SRC`, el código de FFmpeg 8.1).
   - Windows (MSYS2 MINGW64): instala `mingw-w64-x86_64-gcc`, `mingw-w64-x86_64-binutils` y `mingw-w64-x86_64-curl`. Con FFmpeg 8.1 shared (carpetas `include` y `bin`): `FF_SRC=<FFmpeg/include> sh nucleo/windows.sh <FFmpeg/bin> <carpeta de compilación>` y después `sh nucleo/juntar-windows.sh <FFmpeg/bin> <carpeta de compilación>/listo/nora-nucleo.exe src-tauri/bin/motor-windows <MSYS2/mingw64/bin>`. El cuarto argumento aporta `libcurl-4.dll` y sus dependencias; se empaqueta como `libcurl.dll`.
   - Linux: `FF_LIB=<bibliotecas de FFmpeg> sh nucleo/linux.sh /tmp/nl` y `sh nucleo/juntar-linux.sh <carpeta con bin/ffmpeg y lib/> /tmp/nl/nora-nucleo src-tauri/bin/motor-linux`.
   - Voces: `sh voz/compilar.sh`.
2. App
   - Para programar: `NORA_MOTOR=<carpeta del motor> npm run app`
   - Instalador de Windows: `npx tauri build --target x86_64-pc-windows-gnu`
   - Paquetes de Linux: `sh src-tauri/linux/construir.sh`

## Pruebas

    node --test pruebas/*.test.js                 # geometría, bot, comandos, traducción
    cd src-tauri && cargo test                    # codificadores, widgets, macros, control remoto
    python3 nucleo/pruebas/prueba.py <motor> <carpeta> <salida>   # motor completo: 4 transmisiones locales, grabación y formatos

Nunca se prueba contra canales reales: todo va a servidores RTMP locales.

## Publicar una versión

1. Sube el número en `src-tauri/tauri.conf.json`, `src-tauri/Cargo.toml` y `package.json`.
2. Compila con `TAURI_SIGNING_PRIVATE_KEY` definida. Esa clave no va en el repositorio. Si se pierde, las apps instaladas no aceptarán más actualizaciones.
3. Windows: `python3 src-tauri/windows/parche.py lista <target>/release/nsis/x64 lista-<versión>.json` guarda la huella de cada archivo. Consérvala: con ella, `parche.py armar <target>/release/nsis/x64 lista-<versión anterior>.json parche.exe` arma el parche de la versión siguiente. Fírmalo con `npx tauri signer sign`.
4. `desde-<versión anterior>.json` tiene el mismo formato que `latest.json`, pero en Windows apunta al parche. La app lo busca primero y, si no existe, usa `latest.json`.
5. Publica los instaladores, los parches, `latest.json` y el código fuente de esa versión. Las apps instaladas avisan solas.

## Autoría y licencia

Copyright © 2026 Nora90w. Desarrollado por Nora90w con [Claude Code](https://claude.com/claude-code), de Anthropic.

La app, su motor propio (`nora-nucleo`) y su ventana se publican con la licencia GPL-3.0 o posterior: cualquiera puede usarlos, estudiarlos y mejorarlos gratis, y quien reparta una versión modificada tiene que mantener los avisos de autoría y publicar su código con la misma licencia.

El nombre «Nora's Broadcaster» y el logo de la N verde no entran en esa licencia: una versión modificada debe usar otro nombre y otro logo.

Las piezas de otros proyectos siguen siendo de sus autores, con sus propias licencias: [src-tauri/licencias/LEEME.txt](src-tauri/licencias/LEEME.txt).

## Créditos

- OBS Studio (GPL-2.0 o posterior), FFmpeg (GPL) y x264 (GPL).
- Lista base de insultos: LDNOOBW, Shutterstock, CC BY 4.0. Se modificó: se quitaron palabras comunes en español e inglés y se agregaron otras.
- Palabras más usadas de cada idioma, para saber en cuál leer un mensaje: [wordfreq](https://github.com/rspeer/wordfreq), de Robyn Speer, CC BY-SA 4.0. Se modificó: solo las más usadas, sin las que son de otro idioma. Se rehace con `docs/frecuentes.py`.
- Los selectores para leer chats salen de Social Stream Ninja, de Steve Seguin (GPL-3.0).

OBS es una marca de OBS Project. Esta app no está afiliada a OBS Project.
