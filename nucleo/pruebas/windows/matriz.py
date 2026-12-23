"""Graba el juego de prueba a varios fps con cada motor. python matriz.py <motor> <salida> <tope del juego en ms por cuadro> <exe nuevo> fps fps..."""
import os, subprocess, sys, time
sys.argv, resto = [sys.argv[0], sys.argv[1], sys.argv[2]], sys.argv[3:]
from motor import Motor
base, out = sys.argv[1], os.path.abspath(sys.argv[2]); os.makedirs(out, exist_ok=True); aqui = os.path.dirname(os.path.abspath(__file__)); tope, nuevo = resto[:2]
for fps in map(int, resto[2:]):
    for q, exe in [x for x in (("nora", nuevo), ("obs", os.path.join(base, "bin", "64bit", "nora-motor.exe"))) if x[0] in os.environ.get("MOTORES", "nora,obs")]:
        os.environ["NORA_RITMO"] = f"{out}/{q}-{fps}.txt"
        try:
            m = Motor(exe, base, f"{out}/config-{q}"); m.wait("listo", limit=30); m("tipos")
            m("estado", estado={"fps": fps, "juego": True, "lienzos": [{"id": "h", "w": 1920, "h": 1080, "escena": "e"}], "fuentes": [{"id": "p", "nombre": "p", "tipo": "game_capture", "ajustes": {"capture_mode": "window", "window": "Juego de prueba de Nora:JuegoDeNora:juego5.exe"}}], "escenas": [{"id": "e", "lienzo": "h", "elementos": [{"id": "p", "fuente": "p", "x": 0, "y": 0, "w": 1920, "h": 1080, "encaje": "estirar"}]}], "transicion": {"tipo": "cut_transition", "ms": 0}})
            j = subprocess.Popen([aqui + "/juego5.exe", "30", "60", "0", out + "/juego.txt", "2", "0", tope], stdout=subprocess.PIPE, text=True); time.sleep(6)
            m("iniciar", salida="g", lienzo="h", clase="archivo", archivo=f"{out}/{q}-{fps}.mkv", video={"tipo": "obs_nvenc_h264_tex", "ajustes": {"rate_control": "CQP", "cqp": 20, "preset": "p2", "bf": 2}}, sonido={"bitrate": 160}); time.sleep(8)
            m("detener", salida="g"); m.wait("salida", lambda e: e["estado"] == "detenida")
            d = [e for e in m.events if e["ev"] == "datos"][-1:]; print(q, fps, {k: round(v, 2) for k, v in (d[0] if d else {}).items() if k in ("fps", "ms", "cpu", "ram", "atrasados", "saltados")}, (j.communicate(timeout=20)[0] or "")[:70].strip(), flush=True); m.close()
        except Exception as x: print(q, fps, "FALLO", repr(x)[:300], flush=True)
print("FIN")
