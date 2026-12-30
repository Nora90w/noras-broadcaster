# Informe de verificación — NORA'S BROADCASTER 1.0.8

**Estado:** candidato local compilado; no publicado ni instalado sobre la versión existente.
**Equipo:** Windows x64, NVIDIA GeForce RTX 3050 Laptop GPU.
**Herramientas:** Node.js 22.24.0 / npm 10.9.9, Rust 1.101.0, Visual Studio Build Tools 17.14.47, Windows SDK 10.0.26100, CMake 4.5.2, Ninja 1.13.2, MinGW-w64, FFmpeg 8.1 Shared.

## Resultados

- `npm ci`: correcto.
- `npm test`: **49 aprobadas, 0 fallidas, 8 omitidas**. Las 8 omitidas son pruebas de navegador que requieren Playwright.
- `npm run build`: correcto. Vite produjo los recursos de producción; Svelte aún emite advertencias de sintaxis/directivas obsoletas, no errores.
- `cargo test --manifest-path src-tauri/Cargo.toml`: **31 aprobadas, 0 fallidas, 1 ignorada**.
- `cargo build --manifest-path src-tauri/Cargo.toml`: correcto; se generó `src-tauri/target/debug/noras-broadcaster.exe`.
- Ventana Slint: compilación Windows release correcta (`nora-ventana.exe`).
- Motor C++: compilación Windows con FFmpeg 8.1 y MinGW correcta. Prueba local de arranque: detectó RTX 3050, inicializó D3D11, emitió `listo`, cero salidas activas y código de salida 0.
- libcurl: se añadió validación de `curl_easy_init`, `curl_easy_setopt`, `curl_easy_perform`, `curl_easy_getinfo` y del socket; prueba de carga de `libcurl.dll` correcta con libcurl 8.24.0 y sus funciones requeridas.
- Voz compacta: eSpeak NG 1.52 compilado; prueba de síntesis en español generó WAV de 118180 bytes, código 0.
- Voz neuronal: `nora-voz.exe` y ONNX Runtime 1.22.1 compilados; prueba local de inicialización, código 0.
- Pruebas de voces: **6 aprobadas, 0 fallidas**. Se corrigió el test para comprobar los recursos Windows además de Linux; ya no se omite en Windows.
- Se corrigió la condición de compatibilidad MinGW en `mfx_dispatcher_defs.h` para no definir `wcscpy_s` cuando `_MSC_VER` no existe.

## Pendiente antes de distribuir

1. Ejecutar las 8 pruebas de navegador instalando Playwright y sus navegadores.
2. Revisar y migrar las advertencias Svelte no bloqueantes.
3. Hacer pruebas manuales de interfaz, captura, audio, grabación y reproducción en la aplicación candidata.
4. Las emisiones reales a Kick/TikTok no se probaron, por indicación expresa; no se inició ninguna transmisión.
5. No se creó instalador NSIS ni artefacto de actualización firmado. No se utilizó ni se sustituyó la clave privada de firma.
6. No se reemplazó ni modificó la aplicación instalada del usuario.

**Conclusión:** la interfaz, el núcleo Rust, el motor multimedia y los dos motores de voz tienen compilaciones locales y pruebas de humo satisfactorias. Esto no equivale todavía a certificar la versión para distribución: faltan las pruebas de navegador y la validación manual completa de la interfaz y los flujos de grabación/captura.


## Auditoría complementaria — 29-12-2026

- Confirmado: `package.json`, `src-tauri/tauri.conf.json` y `src-tauri/Cargo.toml` declaran 1.0.8.
- Confirmado: el árbol remoto `origin/main` no contiene `.github/workflows`; no existe CI configurado en el repositorio remoto. No se subió código ni se creó una publicación.
- Las 8 omisiones de navegador corresponden a los 8 casos de `pruebas/lector.test.js`, que se saltan cuando falta el paquete Playwright. No está declarado en `package.json` ni en `package-lock.json`.
- El test de voces compactas se omite si no existe `src-tauri/bin/voz-windows` en Windows; en caso de existir, comprueba el ejecutable y los idiomas incluidos.
- `git diff --check`: correcto. Se corrigió la codificación UTF-8 de comentarios y mensajes españoles en `nucleo/src/rtmp.cpp`; esta corrección textual no se ha vuelto a compilar tras el cambio.
- No se encontraron artefactos de instalador/actualizador en la carpeta `target/release` durante esta auditoría.
- Se mantiene pendiente: ejecutar Playwright, probar interfaz/captura/audio/grabación/reproducción y ejecutar la prueba completa del motor con servidores RTMP locales. Las emisiones reales siguen excluidas.
- No se abrió NORA'S BROADCASTER ni se modificó la instalación existente. No se ejecutaron pruebas de carga durante la sesión de juego.

- Reejecución de `npm.cmd test` en Windows el 29-12-2026, después de corregir la codificación de `rtmp.cpp`: **49 aprobadas, 0 fallidas, 8 omitidas**, 57 casos totales, 2,95 s de pruebas. Los 8 casos omitidos son exclusivamente los de navegador que requieren Playwright; la prueba de voces compactas sí se ejecutó y aprobó.
