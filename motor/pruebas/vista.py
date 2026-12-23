"""Vista previa y ratón en X11: dibuja, avisa de clics, cambia de tamaño, se esconde y se cierra."""
import ctypes, json, os, subprocess, sys, time
from motor import Motor
exe, root, out = sys.argv[1:4]
os.makedirs(out, exist_ok=True)
x = ctypes.CDLL("libX11.so.6")
x.XOpenDisplay.restype = ctypes.c_void_p
for f in ("XDefaultRootWindow", "XMapWindow", "XSync", "XCreateSimpleWindow"):
    getattr(x, f).argtypes = None
d = ctypes.c_void_p(x.XOpenDisplay(None))
x.XCreateSimpleWindow.restype = x.XDefaultRootWindow.restype = ctypes.c_ulong
w = x.XCreateSimpleWindow(d, ctypes.c_ulong(x.XDefaultRootWindow(d)), 0, 0, 900, 600, 0, ctypes.c_ulong(0), ctypes.c_ulong(0x203020))
x.XMapWindow(d, ctypes.c_ulong(w)); x.XSync(d, 0)
def do(*a): subprocess.run(["xdotool", *map(str, a)], check=True)
def shot(n): subprocess.run(["import", "-window", str(w), f"{out}/{n}.png"], check=True)
m = Motor(exe, root, out + "/config"); m.wait("listo")
S = lambda i, c, **k: {"id": i, "tipo": "color_source_v3", "nombre": i, "ajustes": {"color": c, "width": 400, "height": 300}, **k}
m("estado", estado={"fps": 30, "lienzos": [{"id": "h", "w": 1280, "h": 720, "escena": "e"}, {"id": "v", "w": 720, "h": 1280, "escena": "f"}],
  "fuentes": [S("rojo", 0xFF2020E0), S("azul", 0xFFE07020)],
  "escenas": [{"id": "e", "lienzo": "h", "elementos": [{"id": "1", "fuente": "rojo", "x": 100, "y": 100, "w": 400, "h": 300}]},
              {"id": "f", "lienzo": "v", "elementos": [{"id": "1", "fuente": "azul", "x": 100, "y": 100, "w": 500, "h": 900}]}],
  "transicion": {"tipo": "cut_transition", "ms": 0}})
box = [{"x1": a, "y1": b, "x2": c, "y2": e, "g": 2} for a, b, c, e in ((100, 100, 500, 100), (500, 100, 500, 400), (500, 400, 100, 400), (100, 400, 100, 100))]
m("vista", vista="a", lienzo="h", ventana=w, x=10, y=10, w=640, h=360, margen=0, on=True, lineas=box)
m("vista", vista="b", lienzo="v", ventana=w, x=660, y=10, w=230, h=400, margen=0, on=True)
time.sleep(1.5); shot("1")
do("mousemove", 10 + 100, 10 + 100, "mousedown", 1); time.sleep(.1); do("mousemove", 10 + 200, 10 + 150); time.sleep(.1); do("mouseup", 1); time.sleep(.3)
r = [e for e in m.events if e["ev"] == "raton"]
b = next(e for e in r if e["que"] == "baja"); u = next(e for e in r if e["que"] == "sube")
assert abs(b["x"] - 200) < 3 and abs(b["y"] - 200) < 3 and abs(u["x"] - 400) < 3, (b, u)
assert any(e["que"] == "mueve" and e["boton"] == 0 for e in r), r
do("keydown", "shift", "click", 3, "keyup", "shift", "click", 4); time.sleep(.3)
r = [e for e in m.events if e["ev"] == "raton"]
assert any(e["boton"] == 2 and e["shift"] for e in r) and any(e["que"] == "rueda" and e["rueda"] == 1 for e in r), r
for i in range(30):
    m("vista", vista="a", lienzo="h", ventana=w, x=10, y=10, w=300 + i * 11, h=170 + i * 9, margen=20, on=True, lineas=box)
time.sleep(.6); shot("2")
m("vista", vista="a", lienzo="h", ventana=w, x=10, y=10, w=620, h=430, on=False)
m("vista", vista="b", cerrar=True, lienzo="v"); time.sleep(.6); shot("3")
m("vista", vista="a", lienzo="h", escena="e", ventana=w, x=10, y=10, w=620, h=430, on=True); time.sleep(.6); shot("4")
m("foto", lienzo="h", archivo=out + "/foto ñ.bgra")
assert os.path.getsize(out + "/foto ñ.bgra") == 1280 * 720 * 4
print("salida", m.close()); print("VISTA OK")
