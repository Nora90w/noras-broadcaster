"""Mismo juego de prueba a 200 fps grabado con cada motor, a 60 fps y con el mismo QP. python comparar200.py <carpeta del motor> <salida> [fps] [qp]"""
import os, subprocess, sys, time
from motor import Motor
base, out = sys.argv[1], os.path.abspath(sys.argv[2]); fps = int((sys.argv[3:] or ["60"])[0]); qp = int((sys.argv[4:] or ["20"])[0])
os.makedirs(out, exist_ok=True); aqui = os.path.dirname(os.path.abspath(__file__))
def con(n, exe, fuente):
    m = Motor(exe if os.path.isabs(exe) else os.path.join(base, "bin", "64bit", exe), base, out + "/config-" + os.path.basename(exe)[:-4]); m.wait("listo", limit=30); m("tipos")
    if fuente == "juego": F = {"tipo": "game_capture", "ajustes": {"capture_mode": "window", "window": "Juego de prueba de Nora:JuegoDeNora:juego5.exe"}}
    else:
        o = m("opciones", tipo="monitor_capture", ajustes={}); ids = [v["v"] for c in o["campos"] if c["clave"] == "monitor_id" for v in c["de"] if v["v"] and v["v"] != "DUMMY"]
        F = {"tipo": "monitor_capture", "ajustes": {"monitor_id": ids[0], "method": 1, "capture_cursor": True}}
    m("estado", estado={"fps": fps, "juego": True, "lienzos": [{"id": "h", "w": 1920, "h": 1080, "escena": "e"}], "fuentes": [{"id": "p", "nombre": "p", **F}], "escenas": [{"id": "e", "lienzo": "h", "elementos": [{"id": "p", "fuente": "p", "x": 0, "y": 0, "w": 1920, "h": 1080, "encaje": "estirar"}]}], "transicion": {"tipo": "cut_transition", "ms": 0}})
    j = subprocess.Popen([aqui + "/juego5.exe", "15", "60", "0", out + "/juego.txt", "2", "0", "5"], stdout=subprocess.PIPE, text=True); time.sleep(3.5)
    m("iniciar", salida="g", lienzo="h", clase="archivo", archivo=f"{out}/{n}.mkv", video={"tipo": "obs_nvenc_h264_tex", "ajustes": {"rate_control": "CQP", "cqp": qp, "preset": "p2", "bf": 2}}, sonido={"bitrate": 160}); time.sleep(9)
    m("detener", salida="g"); m.wait("salida", lambda e: e["estado"] == "detenida")
    d = [e for e in m.events if e["ev"] == "datos"][-1:]; print(n, os.path.getsize(f"{out}/{n}.mkv") // 1024, "KB", {k: round(v, 2) for k, v in (d[0] if d else {}).items() if k in ("fps", "ms", "cpu", "ram", "atrasados", "saltados")}, [e.get("texto") for e in m.events if e["ev"] in ("aviso", "fallo")][:2], flush=True)
    print("   ", (j.communicate(timeout=20)[0] or "").strip()[:230], flush=True); m.close()
if sys.argv[5:]:
    # Solo el motor nuevo, varias veces.
    for i in range(1, 1 + int(sys.argv[6])):
        for f in ("juego", "pantalla") if i == 1 else ("juego",):
            try: con(f"nuevo-{f}-{i}", sys.argv[5], f)
            except Exception as x: print(f, "FALLO", repr(x)[:300], flush=True)
    sys.exit(print("FIN"))
for i in (1, 2):
    for q, e in (("nora", "nora-nucleo.exe"), ("obs", "nora-motor.exe")):
        for f in ("juego", "pantalla") if i == 1 else ("juego",):
            try: con(f"{q}-{f}-{i}", e, f)
            except Exception as x: print(q, f, "FALLO", repr(x)[:300], flush=True)
print("FIN")
