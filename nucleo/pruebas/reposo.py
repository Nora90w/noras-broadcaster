"""Entrar y salir del reposo muchas veces: cada lienzo debe seguir mostrando su propia escena.
Uso: DISPLAY=:91 python3 reposo.py <nora-nucleo> <carpeta del motor> <carpeta de resultados>"""
import os, sys, time
from motor import Motor

exe, root, out = sys.argv[1:4]
os.makedirs(out, exist_ok=True)
m = Motor(exe, root, out + "/config", env={**os.environ, "NORA_REPOSO": "0"}) # sin esperar los 5 minutos
m.wait("listo")
el = lambda f, w, h: [{"id": "a", "fuente": f, "x": 0, "y": 0, "w": w, "h": h}]
state = {
    "fps": 30,
    "lienzos": [{"id": "h", "w": 1280, "h": 720, "escena": "e1"}, {"id": "v", "w": 720, "h": 1280, "escena": "v1"}],
    "fuentes": [{"id": i, "tipo": "color_source_v3", "nombre": i, "ajustes": {"color": c, "width": w, "height": h}} for i, c, w, h in (("rojo", 0xFF0000FF, 1280, 720), ("verde", 0xFF00FF00, 720, 1280))],
    "escenas": [{"id": "e1", "lienzo": "h", "elementos": el("rojo", 1280, 720)}, {"id": "v1", "lienzo": "v", "elementos": el("verde", 720, 1280)}],
    "transicion": {"tipo": "fade_transition", "ms": 100},
}
m("estado", estado=state)
time.sleep(1)
bad = 0
for n in range(int(os.environ.get("VECES", 6)) + 1):
    if n: # la primera vuelta comprueba el punto de partida
        m("reposo", si=True)
        time.sleep(1.5)
        m("reposo", si=False)
        time.sleep(1.2)
    for c, w, h, want in (("h", 1280, 720, (0, 0, 255)), ("v", 720, 1280, (0, 255, 0))):
        f = f"{out}/{c}.bgra"
        m("foto", lienzo=c, archivo=f)
        b = open(f, "rb").read()
        for x, y in ((40, 40), (w - 40, h - 40)):
            p = (y * w + x) * 4
            if len(b) != w * h * 4 or max(abs(a - q) for a, q in zip(b[p:p + 3], want)) > 12:
                bad += 1
                print(n, c, (x, y), len(b), tuple(b[p:p + 3]))
for e in m.events:
    if e["ev"] == "registro" and os.environ.get("REGISTRO"): print(e["texto"][:200])
print("fallos:", bad, flush=True)
print("cierre:", m.close())
sys.exit(bool(bad))
