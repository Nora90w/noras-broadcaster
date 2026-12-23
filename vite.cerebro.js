// El centro del chat en un solo archivo, para el motor de JavaScript de la app.
import { defineConfig } from 'vite'
export default defineConfig({ publicDir: false, build: { outDir: 'src-tauri/cerebro', emptyOutDir: true, target: 'es2022', modulePreload: false, lib: { entry: 'src/hoja/cerebro.js', formats: ['es'], fileName: () => 'cerebro.js' }, rolldownOptions: { output: { codeSplitting: false } } } })
