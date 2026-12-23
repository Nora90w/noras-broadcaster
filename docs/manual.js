// Convierte la guía de cada idioma en una página que viaja con la app y se abre sin internet.
// Los nombres entre llaves son textos de la app: salen de sus traducciones, y así la guía siempre dice lo mismo que los botones.
import { existsSync, readFileSync, readdirSync, writeFileSync } from 'node:fs'
import { marked } from 'marked'
const css = 'body{max-width:720px;margin:40px auto;padding:0 20px;font:16px/1.6 system-ui,sans-serif;color:#17201a;background:#fff}h1,h2{color:#067a2d;line-height:1.25}h2{margin-top:2em}table{border-collapse:collapse;width:100%}img{display:block;max-width:100%;margin:12px 0;border-radius:8px;border:1px solid #8884}td,th{border:1px solid #cbd7cf;padding:7px 10px;text-align:left;vertical-align:top}@media(prefers-color-scheme:dark){body{background:#0f1411;color:#e8f2eb}h1,h2{color:#7dffa8}td,th{border-color:#2a362e}}'
for (const archivo of readdirSync('docs/guia').filter((f) => f.endsWith('.md'))) {
  const idioma = archivo.slice(0, -3)
  const textos = idioma === 'es' ? null : JSON.parse(readFileSync(`src/nucleo/textos/${idioma}.json`, 'utf8'))
  const nombre = (_, s) => {
    if (textos && !textos[s]) throw new Error(`${archivo}: la app no tiene el texto «${s}»`)
    return `**${textos ? textos[s] : s}**`
  }
  // Cada captura va dentro de la página: así la guía sigue siendo un solo archivo.
  const captura = (_, n) => {
    const f = `docs/guia/${idioma}-${n}.png`
    return existsSync(f) ? `![](data:image/png;base64,${readFileSync(f, 'base64')})` : ''
  }
  const md = readFileSync(`docs/guia/${archivo}`, 'utf8').replace(/\{([^}]+)\}/g, nombre).replace(/!\[(\w+)\]/g, captura)
  writeFileSync(`src-tauri/licencias/MANUAL-${idioma}.html`, `<!doctype html><html lang="${idioma}"><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>${md.match(/^# (.+)/)[1]}</title><style>${css}</style>${marked.parse(md)}</html>`)
}
