"""Cuánto tarda la vista previa en revivir al volver a la app, y cuánto espera la app al motor.
Pide un gestor de ventanas (openbox) y xdotool. Uso: DISPLAY=:91 python3 volver.py <nora-nucleo> <carpeta del motor> <carpeta de resultados>"""
import ctypes, os, subprocess, sys, time
from motor import Motor

exe, root, out = sys.argv[1:4]
os.makedirs(out, exist_ok=True)
x = ctypes.CDLL("libX11.so.6"); u = ctypes.c_ulong
x.XOpenDisplay.restype = x.XGetImage.restype = ctypes.c_void_p
x.XCreateSimpleWindow.restype = x.XDefaultRootWindow.restype = x.XGetPixel.restype = u
d = ctypes.c_void_p(x.XOpenDisplay(None)); raiz = u(x.XDefaultRootWindow(d))
ventana = lambda t, c: (w := x.XCreateSimpleWindow(d, raiz, 0, 0, 900, 600, 0, u(0), u(c)), x.XStoreName(d, u(w), t), x.XMapWindow(d, u(w)), x.XSync(d, 0))[0]
app, juego = ventana(b"app", 0x203020), ventana(b"juego", 0x101010)
frente = lambda w: subprocess.run(["xdotool", "windowactivate", "--sync", str(w)], check=True)
def color(px, py):
    x.XSync(d, 0); i = ctypes.c_void_p(x.XGetImage(d, raiz, px, py, 1, 1, u(0xFFFFFF), 2))
    v = x.XGetPixel(i, 0, 0); x.XDestroyImage(i); return v & 0xFFFFFF
time.sleep(1); frente(app)
m = Motor(exe, root, out + "/config"); m.wait("listo")
colores = [0xFF2020E0, 0xFF20E020]
def pinta(n):
    m("estado", estado={"fps": 60, "lienzos": [{"id": "h", "w": 1280, "h": 720, "escena": "e"}], "transicion": {"tipo": "cut_transition", "ms": 0},
      "fuentes": [{"id": "r", "tipo": "color_source_v3", "nombre": "r", "ajustes": {"color": colores[n % 2], "width": 1280, "height": 720}}],
      "escenas": [{"id": "e", "lienzo": "h", "elementos": [{"id": "1", "fuente": "r", "x": 0, "y": 0, "w": 1280, "h": 720}]}]})
pinta(0); m("vista", vista="a", lienzo="h", ventana=app, x=0, y=0, w=640, h=360, margen=0, on=True); time.sleep(2)
g = dict(l.split("=") for l in subprocess.run(["xdotool", "getwindowgeometry", "--shell", str(app)], capture_output=True, text=True).stdout.split() if "=" in l)
px, py = int(g["X"]) + 300, int(g["Y"]) + 180
revive, espera = [], []
for n in range(1, 9):
    subprocess.run(["xdotool", "windowminimize", str(app)], check=True); m("reposo", si=True)
    time.sleep(2.9 + n * 0.11); pinta(n); time.sleep(0.2)
    quiero = 0xE02020 if n % 2 == 0 else 0x20E020
    frente(app); t = time.time(); m("reposo", si=False); visto = None; peor = time.time() - t
    while time.time() - t < 1.6:
        a = time.time(); m("vista", vista="a", lienzo="h"); peor = max(peor, time.time() - a)
        if visto is None and all(abs((color(px, py) >> s & 255) - (quiero >> s & 255)) < 12 for s in (0, 8, 16)): visto = time.time() - t
        time.sleep(0.004)
    revive.append(visto); espera.append(peor)
ms = lambda l: [None if v is None else round(v * 1000) for v in l]
print("la vista previa revive, ms:", ms(revive)); print("la app espera al motor, ms:", ms(espera)); print("cierre", m.close())
if "--medir" not in sys.argv:
    assert None not in revive and max(revive) < 0.3 and max(espera) < 0.2
    print("bien")
