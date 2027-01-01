# Candidato público de validación — NORA'S BROADCASTER 1.0.11

**Rama:** `test/1.0.11-public-validation`  
**Base:** `main` pública / 1.0.10  
**Estado:** candidato de pruebas; no es release ni instalador distribuible.

## Cambios incluidos
- Versión 1.0.11 en package.json, package-lock.json, Cargo.toml, Cargo.lock y tauri.conf.json.
- Cambio experimental de recuperación de cola en nucleo/src/envio.cpp: umbral de 4 s a 2 s y recuperación desde cuadro clave.
- Motor Windows reconstruido contra FFmpeg 8.1.4 GPL shared con x264 disponible para codificación por CPU.
- Empaquetado del bundle de CA para el fallback TLS de RTMP/RTMPS.
- Corrección de rutas de AppData con caracteres acentuados al iniciar el motor.
- Workflow de firma que compila motor, ventana y voz, genera NSIS y prepara latest.json.

## Seguridad y publicación
- No se copiaron claves privadas, secretos ni archivos de custodia desde el respaldo privado.
- Se conserva la clave pública del actualizador ya presente en el repositorio público.
- No se modificó main ni la release 1.0.10.
- No se publicó release ni tag. Los artefactos firmados solo se subirán como artefactos de revisión.
- No instalar este candidato sobre una máquina de uso diario hasta completar las pruebas.

## Límites de esta primera ejecución
El pipeline actualizado compila el runtime de voz en Ubuntu, el motor C++ en Windows/MinGW contra el paquete FFmpeg fijado y la ventana Rust; después genera el instalador NSIS firmado y latest.json. La ejecución del workflow firmado todavía debe completarse y revisarse.

En el Lenovo Y520 se verificó el motor con la GTX 1050: enumeró NVENC H.264/HEVC, Intel Quick Sync H.264/HEVC, x264 por CPU, audio Realtek y fuentes de captura. El runtime de voz cargó ONNX Runtime y eSpeak NG generó un WAV español válido.

Siguen pendientes la instalación limpia del NSIS, captura y grabación reales, emisión RTMP/RTMPS bajo congestión, multistream, prueba de actualización real 1.0.10 → 1.0.11 y validación en el HP Victus. El cambio de recuperación de cola de envío es experimental y requiere pruebas de estrés antes de publicarse.
