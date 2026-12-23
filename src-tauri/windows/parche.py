"""Arma el parche de Windows: un instalador que lleva solo los archivos que cambiaron desde otra versión.

Se usa después de «npx tauri build», que deja el guion del instalador completo:
  parche.py lista  <carpeta nsis/x64> <lista.json>                 guarda la huella de cada archivo de esta versión
  parche.py armar  <carpeta nsis/x64> <lista de antes.json> <salida.exe>
"""
import hashlib, json, pathlib, re, subprocess, sys

def archivos(guion):
    """Cada archivo del instalador: línea del guion, nombre ya instalado y ruta de origen."""
    app = re.search(r'!define MAINBINARYSRCPATH "(.+)"', guion)[1]
    for linea in guion.splitlines(keepends=True):
        if linea.strip() == 'File "${MAINBINARYSRCPATH}"':
            yield linea, pathlib.Path(app).name, app
        elif m := re.match(r'\s*File /a "/oname=(.+?)" "(.+)"', linea):
            yield linea, m[1], m[2]

def huellas(guion):
    return {n: hashlib.sha256(pathlib.Path(r).read_bytes()).hexdigest() for _, n, r in archivos(guion)}

def armar(carpeta, antes, salida):
    guion = (carpeta / "installer.nsi").read_text("utf-8-sig")
    antes, ahora = json.loads(pathlib.Path(antes).read_text()), huellas(guion)
    iguales = {n for n in ahora if antes["archivos"].get(n) == ahora[n]}
    for linea, nombre, _ in list(archivos(guion)):
        if nombre in iguales:
            guion = guion.replace(linea, "", 1)
    sobran = [n for n in antes["archivos"] if n not in ahora]
    borrar = "".join(f'  Delete "$INSTDIR\\{n}"\n' for n in sobran)
    marca = "  ; Copy main executable\n"
    assert marca in guion
    guion = guion.replace(marca, borrar + marca, 1)
    # El parche necesita justo la versión de antes: si falta, avisa y no toca nada.
    falta = f'Este parche es para la versión {antes["version"]} de ${{PRODUCTNAME}}. Descarga el instalador completo.'
    revisa = f'''  ReadRegStr $0 SHCTX "${{UNINSTKEY}}" "DisplayVersion"
  ${{If}} $0 != "{antes["version"]}"
  ${{OrIfNot}} ${{FileExists}} "$INSTDIR\\${{MAINBINARYNAME}}.exe"
    MessageBox MB_OK|MB_ICONEXCLAMATION "{falta}" /SD IDOK
    Abort
  ${{EndIf}}
FunctionEnd

; Sections run in the order'''
    guion, n = re.subn(r"FunctionEnd\n\n; Sections run in the order", lambda _: revisa, guion, count=1)
    assert n == 1
    # Un parche nunca desinstala: sin los demás archivos la app quedaría incompleta.
    guion = guion.replace("Page custom PageReinstall PageLeaveReinstall\n", "", 1)
    guion = re.sub(r'!define OUTFILE ".*"', lambda _: f'!define OUTFILE "{pathlib.Path(salida).resolve()}"', guion, count=1)
    p = carpeta / "parche.nsi"
    p.write_text(guion, "utf-8-sig")
    r = subprocess.run(["makensis", "-V2", "-INPUTCHARSET", "UTF8", p.name], cwd=carpeta, capture_output=True, text=True)
    p.unlink()
    if r.returncode:
        sys.exit(r.stdout[-3000:] + r.stderr)
    print(f"{len(ahora) - len(iguales)} archivos cambiaron, {len(iguales)} siguen igual, {len(sobran)} sobran")

if __name__ == "__main__":
    orden, carpeta = sys.argv[1], pathlib.Path(sys.argv[2])
    if orden == "lista":
        guion = (carpeta / "installer.nsi").read_text("utf-8-sig")
        version = re.search(r'!define VERSION "(.+)"', guion)[1]
        pathlib.Path(sys.argv[3]).write_text(json.dumps({"version": version, "archivos": huellas(guion)}, indent=1))
    else:
        armar(carpeta, *sys.argv[3:5])
