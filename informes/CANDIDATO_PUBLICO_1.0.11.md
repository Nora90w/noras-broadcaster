# Candidato público de validación — NORA'S BROADCASTER 1.0.11

**Rama:** `test/1.0.11-public-validation`  
**Base:** `main` pública / 1.0.10  
**Estado:** candidato de pruebas; no es release ni instalador distribuible.

## Cambios incluidos
- Versión 1.0.11 en package.json, package-lock.json, Cargo.toml, Cargo.lock y tauri.conf.json.
- Cambio experimental de recuperación de cola en nucleo/src/envio.cpp: umbral de 4 s a 2 s y recuperación desde cuadro clave.
- Workflow público de validación en Windows 2022 para pruebas JS, build frontend y pruebas Rust.

## Seguridad y publicación
- No se copiaron claves privadas, secretos ni archivos de custodia desde el respaldo privado.
- Se conserva la clave pública del actualizador ya presente en el repositorio público.
- No se modificó main ni la release 1.0.10.
- No se generó instalador firmado, manifiesto 1.0.11 ni parche incremental.
- No instalar este candidato sobre una máquina de uso diario.

## Límites de esta primera ejecución
Este workflow valida frontend y Rust, pero no compila todavía el motor C++ contra el runtime FFmpeg 8.1. Esa compilación debe añadirse usando dependencias reproducibles y públicas antes de considerar validado el motor. También faltan pruebas de congestión RTMP/RTMPS, multistream, codificadores y actualización real 1.0.10 → 1.0.11.
