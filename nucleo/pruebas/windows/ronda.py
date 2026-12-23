"""Ronda corta para comprobar un arreglo: compara variantes del motor. Uso: ronda.py <motor> <salida> <exe viejo> <exe nuevo>
Base: compara dos motores con el juego de prueba, ligero y con la tarjeta casi al tope, y dice cuántos fps le quita cada uno al juego y si la grabación va pareja.
python cuadritos.py <motor> <salida> <exe viejo> <exe nuevo> <fps del juego>...      Se corta si alguien toca la laptop o si la gráfica llega a 80 °C."""
import calor, ctypes, json, os, statistics as st, subprocess, sys, threading, time
from motor import Motor
base, out = sys.argv[1], os.path.abspath(sys.argv[2]); EXES = {"0.5.6": sys.argv[3], "nueva": sys.argv[4]}; topes = [int(x) for x in sys.argv[5:]]
os.makedirs(out, exist_ok=True); aqui = os.path.dirname(os.path.abspath(__file__)); FF = os.path.join(base, "bin", "64bit", "ffmpeg.exe"); SEG = int(os.environ.get("SEG", "10"))
class L(ctypes.Structure): _fields_ = [("s", ctypes.c_uint), ("t", ctypes.c_uint)]
def toque():
    l = L(8, 0); ctypes.windll.user32.GetLastInputInfo(ctypes.byref(l)); return l.t
marca = [None]
def vigila():
    # El juego de prueba pulsa Alt al abrirse; después de eso, cualquier toque es de una persona.
    while True:
        if marca[0] is not None and toque() != marca[0]:
            print("ALGUIEN TOCÓ LA LAPTOP: se corta la prueba", flush=True)
            for p in calor.abiertos: p.poll() is None and p.terminate()
            os._exit(4)
        time.sleep(0.1)
threading.Thread(target=vigila, daemon=True).start()
def tarjeta():
    return subprocess.run(["nvidia-smi", "--query-gpu=utilization.gpu,utilization.encoder,temperature.gpu,clocks.gr", "--format=csv,noheader,nounits"], capture_output=True, text=True).stdout.strip()
def juego(seg, peso, tope):
    antes = toque() if marca[0] is None else marca[0]; marca[0] = None
    j = subprocess.Popen([aqui + "/juego5.exe", str(seg), str(peso), "0", out + "/juego.txt", "2", "0", f"{1000 / tope:.4f}" if tope else "0"], stdout=subprocess.PIPE, text=True); calor.abiertos.append(j)
    time.sleep(1.5); marca[0] = toque(); time.sleep(max(0, seg / 2 - 1.5)); g = tarjeta()
    r = (j.communicate(timeout=seg + 20)[0] or "").strip(); calor.abiertos.remove(j)
    fps = float(r.split("fps ")[1].split()[0]); p99 = float(r.split("99% ")[1].split(",")[0])
    return fps, p99, g
def pareja(f, fps):
    """Cada imagen trae dibujada la hora del juego: se ve cuáles se repiten y cuánto se apartan de su momento."""
    r = subprocess.run([FF, "-v", "error", "-i", f, "-an", "-fps_mode", "passthrough", "-vf", "crop=768:24:0:12,scale=48:1:flags=area,format=gray", "-f", "rawvideo", "-"], capture_output=True).stdout
    v = []
    for n in range(len(r) // 48):
        c = [r[n * 48 + i * 3 + 1] for i in range(16)]
        v.append(sum((x > 125) << i for i, x in enumerate(c)) if all(x < 60 or x > 190 for x in c) else None)
    v = [(i, x) for i, x in enumerate(v) if x is not None and 2500 < x < SEG * 1000 - 500]
    if len(v) < 100: return f"sin hora ({len(v)} de {len(r) // 48})"
    d = [b[1] - a[1] for a, b in zip(v, v[1:]) if b[0] - a[0] == 1]; e = [x - (i - v[0][0]) * 1000 / fps for i, x in v]; m = st.median(e); paso = 1000 / fps
    return f"{len(v)} imágenes, repetidas {sum(x == 0 for x in d)}, saltos largos {sum(x > paso * 1.6 for x in d)}, desvío {st.pstdev([x - m for x in e]):.2f} ms"
def corre(nombre, exe, fps, peso, tope, color=True, junto=False):
    os.environ.pop("NORA_JUNTO", None)
    if junto: os.environ["NORA_JUNTO"] = "1"
    calor.espera(66, 45); m = None
    try:
        if exe:
            m = Motor(exe, base, f"{out}/config-prueba"); calor.abiertos.append(m.p); m.wait("listo", limit=30); m("tipos")
            m("estado", estado={"fps": fps, "juego": True, "lienzos": [{"id": "h", "w": 1920, "h": 1080, "escena": "h"}], "fuentes": [{"id": "p", "nombre": "p", "tipo": "game_capture", "ajustes": {"capture_mode": "window", "monitor_color": color, "window": "Juego de prueba de Nora:JuegoDeNora:juego5.exe"}}], "escenas": [{"id": "h", "lienzo": "h", "elementos": [{"id": "p", "fuente": "p", "x": 0, "y": 0, "w": 1920, "h": 1080, "encaje": "estirar"}]}], "transicion": {"tipo": "cut_transition", "ms": 0}})
            f = f"{out}/{nombre.replace(' ', '-')}-{tope}-{peso}.mkv"
            m("iniciar", salida="h", lienzo="h", clase="archivo", archivo=f, video={"tipo": "obs_nvenc_h264_tex", "ajustes": {"rate_control": "CQP", "cqp": 20, "preset": "p5" if fps <= 60 else "p4", "bf": 2}}, sonido={"bitrate": 160}); time.sleep(0.5)
        a, p99, g = juego(SEG, peso, tope); s = f"  {nombre:10} juego {a:7.1f} fps, 99 % en {p99:.2f} ms | 3D, codif, °C, MHz: {g}"
        if exe:
            d = [e for e in m.events if e["ev"] == "datos"][-1:]; m("detener", salida="h"); m.wait("salida", lambda e: e["estado"] == "detenida"); m.close(); calor.abiertos.remove(m.p)
            s += " | " + ", ".join(f"{k} {round(v, 2)}" for k, v in (d[0] if d else {}).items() if k in ("fps", "atrasados", "saltados", "cpu")) + " | " + pareja(f, fps)
            if (tope, peso) != (240, 264): os.remove(f)
        print(s, flush=True)
        if exe and fps == 60 and tope == 240 and peso == 40: print("     ", [t for e in m.events for t in [e.get("texto") or e.get("msg") or ""] if any(k in str(t) for k in ("Turno", "NVENC", "Color", "Encima"))], flush=True)
        return a
    except Exception as x:
        print(f"  {nombre} FALLO {x!r}"[:300], flush=True)
        if m and m.p.poll() is None: m.p.terminate()
        calor.abiertos.clear()
# Antes de empezar: 10 minutos sin que nadie la toque y sin juegos ni programas de transmisión abiertos.
def quieta():
    return ((ctypes.windll.kernel32.GetTickCount() - toque()) & 0xFFFFFFFF) / 60000
def ocupada():
    q = subprocess.run(["tasklist", "/fo", "csv", "/nh"], capture_output=True, text=True, errors="replace").stdout.lower()
    return [k for k in ("fortnite", "noras-broadcaster", "obs64", "cs2.exe", "fivem", "gta5") if k in q]
print("esperando", time.strftime("%H:%M:%S"), flush=True); limite = time.time() + 3 * 3600
while quieta() < 10 or ocupada():
    if time.time() > limite: sys.exit("no quedó libre")
    time.sleep(5)
print("empieza", time.strftime("%H:%M:%S"), flush=True)
for tope, peso in ((240, 40), (240, 264), (500, 115)):
    print(f"== {tope} fps, peso {peso}", flush=True); corre("nada", None, 0, peso, tope)
    for fps in (60, 120):
        corre(f"0.5.6 a{fps}", EXES["0.5.6"], fps, peso, tope)
        corre(f"junto a{fps}", EXES["nueva"], fps, peso, tope, junto=True)
        corre(f"aparte a{fps}", EXES["nueva"], fps, peso, tope)
        corre(f"sincolor a{fps}", EXES["nueva"], fps, peso, tope, color=False)
    corre("nada", None, 0, peso, tope)
print("FIN", f"máximo {calor.maximo:.0f} °C", flush=True)
