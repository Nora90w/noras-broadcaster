"""De la hoja web solo se copia lo que se ve en la escena.
Uso: DISPLAY=:91 python3 hoja.py <nora-nucleo> <carpeta del motor> <carpeta de resultados>"""
import atexit, os, subprocess, sys, time
from motor import Motor

exe, root, out = sys.argv[1:4]
os.makedirs(out, exist_ok=True)
aqui = os.path.dirname(os.path.abspath(__file__))
subprocess.run(["cc", aqui + "/hoja.c", "-o", out + "/hoja", "-lX11"], check=True)
falsa = subprocess.Popen([out + "/hoja"], stdout=subprocess.PIPE, text=True)
atexit.register(falsa.kill)
ventana = int(falsa.stdout.readline())
m = Motor(exe, root, out + "/config")
print([e["texto"] for e in m.events if e["ev"] == "registro"] if m.wait("listo") else "")
web = lambda id, y: {"id": id, "tipo": "nora_web", "nombre": id, "ajustes": {"x": 0, "y": y, "w": 1920, "h": 1080, "salto": 0}}
item = lambda f: {"id": "i" + f, "fuente": f, "x": 0, "y": 0, "w": 1280, "h": 720}
state = {"fps": 30, "lienzos": [{"id": "h", "w": 1280, "h": 720, "escena": "quieta"}], "fuentes": [web("a", 0), web("b", 1084)],
         "escenas": [{"id": "quieta", "lienzo": "h", "elementos": [item("a")]}, {"id": "movida", "lienzo": "h", "elementos": [item("b")]}, {"id": "vacia", "lienzo": "h", "elementos": []}],
         "transicion": {"tipo": "cut_transition", "ms": 0}}
# Con una grabación en marcha el motor no entra en reposo.
m("estado", estado=state); m("hoja", ventana=ventana)
m("iniciar", salida="g", lienzo="h", clase="archivo", archivo=out + "/g.mkv", video={"tipo": "obs_x264", "ajustes": {"preset": "ultrafast", "bitrate": 1000}}, sonido={"bitrate": 96})
def cpu(): f = open(f"/proc/{m.p.pid}/stat").read().rsplit(")", 1)[1].split(); return (int(f[11]) + int(f[12])) / os.sysconf("SC_CLK_TCK")
datos = lambda: [e for e in m.events if e["ev"] == "datos"][-1].get("hoja_mb", 0)
def escena(e, segundos=6):
    state["lienzos"][0]["escena"] = e; m("estado", estado=state); time.sleep(2.2)
    a, c = datos(), cpu(); time.sleep(segundos); b, d = datos(), cpu()
    m("foto", lienzo="h", archivo=out + "/f.bgra")
    p = open(out + "/f.bgra", "rb").read(); i = (200 * 1280 + 250) * 4
    print(f"{e}: {(b - a) / segundos:.0f} MB/s copiados, CPU {(d - c) / segundos * 100:.0f} % de un núcleo, color {tuple(p[i:i+3])}")
    return (b - a) / segundos, tuple(p[i:i+3])
q, m1, v, q2 = escena("quieta"), escena("movida"), escena("vacia"), escena("quieta")
m("detener", salida="g"); m.wait("salida", lambda e: e.get("salida") == "g" and e["estado"] == "detenida")
print("cierre", m.close())
if "--medir" not in sys.argv:
    assert q[1] == q2[1] == (0, 0, 255) and m1[1] == (0, 255, 0) and v[1] == (0, 0, 0)
    assert q[0] == v[0] == q2[0] == 0 and m1[0] > 50, "se copió algo que no se ve"
    print("bien")
