"""Retraso de la transmisión: que sea el pedido, que no se acorte tras un corte y que se pueda cortar en el momento.
Uso: DISPLAY=:91 python3 retraso.py <nora-motor> <raíz de libobs> <carpeta de resultados> <prueba> [puerto] [segundos…]
  exacto   0, 20, 60, 120 y 300 s a la vez, 10 cambios de color medidos en cada uno (unos 7 min). Se pueden elegir los segundos
  cortes   20 s de retraso con el servidor caído 2, 10 y 60 s
  detener  10 veces empezar y cortar ya, y una vez dejar salir lo que falta
  memoria  300 s con 4 destinos
Con ENVIO=propio usa el envío propio en vez del de OBS. CODIFICADOR=obs_nvenc_h264_tex y TAMANO=1920,1080,60 cambian el video."""
import atexit, os, subprocess, sys, threading, time
from motor import Motor

exe, root, out, que = sys.argv[1:5]
puerto = int(sys.argv[5]) if len(sys.argv) > 5 else 3700
out = os.path.join(out, que)
os.makedirs(out, exist_ok=True)
m = Motor(exe, root, out + "/config"); m.wait("listo")
W, H, FPS = map(int, os.environ.get("TAMANO", "640,360,30").split(","))
def color(claro):
    m("estado", estado={"fps": FPS, "lienzos": [{"id": "h", "w": W, "h": H, "escena": "e"}], "transicion": {"tipo": "cut_transition", "ms": 0},
      "fuentes": [{"id": "c", "tipo": "color_source_v3", "nombre": "c", "ajustes": {"color": 0xFFFFFFFF if claro else 0xFF000000, "width": W, "height": H}}],
      "escenas": [{"id": "e", "lienzo": "h", "elementos": [{"id": "1", "fuente": "c", "x": 0, "y": 0, "w": W, "h": H}]}]})
    return time.time()
VIDEO = {"tipo": "obs_x264", "ajustes": {"rate_control": "CBR", "bitrate": 6000, "preset": "ultrafast", "keyint_sec": 2}}
if os.environ.get("CODIFICADOR", "obs_x264") != "obs_x264": VIDEO = {"tipo": os.environ["CODIFICADOR"], "ajustes": {"rate_control": "CBR", "bitrate": 6000, "preset": "p3", "keyint_sec": 2, "bf": 2}}

class Servidor:
    """Recibe un directo y anota cuándo llega cada cambio de claro a oscuro."""
    def __init__(self, n):
        self.n, self.cambios, self.cuadros, self.primero = n, [], 0, None
        self.abrir()
        atexit.register(self.cerrar)  # uno olvidado se quedaría con el directo de la prueba siguiente
    def abrir(self):
        self.cerrado = False
        self.p = subprocess.Popen(["ffmpeg", "-v", "quiet", "-fflags", "nobuffer", "-flags", "low_delay", "-probesize", "4096", "-analyzeduration", "0", "-listen", "1",
            "-i", f"rtmp://127.0.0.1:{puerto + self.n}/live/k", "-an", "-vf", "scale=2:2", "-pix_fmt", "gray", "-f", "rawvideo", "-"], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE)
        threading.Thread(target=self._leer, args=(self.p,), daemon=True).start()
    def _leer(self, p):
        antes = None
        while len(b := p.stdout.read(4)) == 4:
            claro = b[0] > 127
            self.cuadros += 1
            self.primero = self.primero or time.time()
            if antes is not None and claro != antes:
                self.cambios.append((time.time(), claro))
            antes = claro
        # El envío propio comprueba el servidor antes de publicar y cuelga: ffmpeg atiende una sola conexión.
        if not self.primero and p is self.p and not self.cerrado: self.abrir()
    def cerrar(self):
        self.cerrado = True
        self.p.kill(); self.p.wait()
def empezar(id, n, retraso):
    m("iniciar", salida=id, lienzo="h", url=f"rtmp://127.0.0.1:{puerto + n}/live", clave="k", video=VIDEO, sonido={"bitrate": 160}, retraso=retraso, espera=2, envio=os.environ.get("ENVIO", "obs"))
    return time.time()
def datos(id):
    d = [e for e in m.events if e["ev"] == "datos"]
    return next((s for s in d[-1]["salidas"] if s["salida"] == id), {}) if d else {}
def ram():
    if os.name == "nt": return [e for e in m.events if e["ev"] == "datos"][-1]["ram"]
    return int(next(l for l in open(f"/proc/{m.p.pid}/status") if l.startswith("VmRSS")).split()[1]) / 1024
def esperar(f, limite):
    t = time.time()
    while time.time() - t < limite:
        if f(): return time.time() - t
        time.sleep(0.02)
    raise TimeoutError(f"{que}: pasaron {limite} s")
def llegada(s, t, claro, limite):
    """Segundos entre el cambio hecho en `t` y su llegada."""
    esperar(lambda: any(a > t and c == claro for a, c in s.cambios), limite)
    return next(a for a, c in s.cambios if a > t and c == claro) - t

color(False)
if que == "exacto":
    tiempos = [0, *map(int, sys.argv[6:])] if sys.argv[6:] else [0, 20, 60, 120, 300]
    ss = [Servidor(n) for n in range(len(tiempos))]; time.sleep(1.5)
    for n, r in enumerate(tiempos): empezar(f"r{r}", n, r)
    esperar(lambda: ss[0].primero, 20); time.sleep(3)
    hechos = []
    for n in range(10): hechos.append(color(n % 2 == 0)); time.sleep(3.3)
    base = None
    for s, r in zip(ss, tiempos):
        try: esperar(lambda: len(s.cambios) >= 10, r + 40)
        except TimeoutError: print(r, "s: llegaron", s.cuadros, "cuadros y", len(s.cambios), "cambios.", datos(f"r{r}"), [e for e in m.events if e["ev"] == "salida" and e["salida"] == f"r{r}"]); raise
        v = [a - t for (a, _), t in zip(s.cambios, hechos)]
        base = base or sum(v) / len(v)
        print(f"{r:3} s pedidos: {min(v) - base:7.2f} a {max(v) - base:7.2f} s, {len(v)} medidas")
        assert all(abs(x - base - r) < 0.3 for x in v), v
    print("perdidos", {f"r{r}": datos(f"r{r}").get("perdidos") for r in tiempos}, "retraso que informa", [datos(f"r{r}").get("retraso") for r in tiempos])
elif que == "cortes":
    R, cortes = 20, [2, 10, 60]
    ss = [Servidor(n) for n in range(3)]; time.sleep(1.5)
    for n in range(3): empezar(f"c{n}", n, R)
    for s in ss: esperar(lambda: s.primero, R + 15)
    t = color(True); antes = [llegada(s, t, True, R + 10) for s in ss]
    def cortar(s, seg): s.cerrar(); time.sleep(seg); s.abrir()
    hs = [threading.Thread(target=cortar, args=x) for x in zip(ss, cortes)]
    [h.start() for h in hs]; [h.join() for h in hs]
    n = [s.cuadros for s in ss]
    for s, k in zip(ss, n): esperar(lambda: s.cuadros > k + 30, 40)
    t = color(False); luego = [llegada(s, t, False, R + 15) for s in ss]
    for c, a, l in zip(cortes, antes, luego):
        print(f"corte de {c:2} s: antes {a:.2f} s, después {l:.2f} s")
        assert l > a - 0.3 and l < a + 1.5
elif que == "detener":
    parado = lambda id, n: sum(e["ev"] == "salida" and e["salida"] == id and e["estado"] == "detenida" for e in m.events) > n
    for n in range(10):
        s = Servidor(0); time.sleep(0.8)
        empezar("d", 0, 5 if n % 2 else 30)
        if n % 2: esperar(lambda: s.primero, 20); time.sleep(3)  # al aire; las otras, antes de salir
        else: time.sleep(1.5)
        antes = s.cuadros; m("detener", salida="d", ya=True); tarda = esperar(lambda: parado("d", n), 10); time.sleep(0.5)
        print(f"cortar ya {'al aire' if n % 2 else 'antes de salir'}: {tarda:.2f} s, {s.cuadros - antes} cuadros después")
        assert tarda < 2 and s.cuadros - antes < 20
        s.cerrar()
    s = Servidor(0); time.sleep(1); empezar("fin", 0, 8); esperar(lambda: s.primero, 25)
    t = color(True); time.sleep(0.5); m("detener", salida="fin"); time.sleep(1.5); falta = datos("fin").get("faltan")
    print(f"detener normal: el último cambio llega a los {llegada(s, t, True, 15):.2f} s, a mitad faltaban {falta} s, cierra {esperar(lambda: parado('fin', 0), 15):.2f} s después")
    assert falta and 4 <= falta <= 8
    s.cerrar()
elif que == "memoria":
    ss = [Servidor(n) for n in range(4)]; time.sleep(1.5)
    for n in range(4): empezar(f"m{n}", n, 300)
    time.sleep(5); a = ram(); print("faltan", datos("m0").get("faltan"))
    for s in ss: esperar(lambda: s.primero, 320)
    time.sleep(3); print(f"4 destinos con 300 s: {a:.0f} a {ram():.0f} MB. Cola:", {k: round(v) for k, v in [e for e in m.events if e["ev"] == "datos"][-1].items() if k.startswith("cola")})
errores = [e for e in m.events if e.get("error")]
for n in {e["salida"] for e in m.events if e["ev"] == "salida"}:
    try: m("detener", salida=n, ya=True)
    except RuntimeError: pass
print("errores", errores, "cierre", m.close())
assert not errores
