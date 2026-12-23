"""Graba el juego de prueba con distintos topes de fps y a distintos fps. python matriz4.py <motor> <salida> <exe nuevo> <fps del juego>:<fps de grabación>...
MOTORES=nora,obs  SUAVE=1  AJUSTE=p2  SEG=8  LIENZOS=1|2"""
import os, subprocess, sys, time
import calor
from motor import Motor
base, out, nuevo = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3]; os.makedirs(out, exist_ok=True); aqui = os.path.dirname(os.path.abspath(__file__))
seg = float(os.environ.get("SEG", "8")); dos = os.environ.get("LIENZOS") == "2"
for par in sys.argv[4:]:
    tope, fps = map(int, par.split(":"))
    for q, exe in [x for x in (("nora", nuevo), ("obs", os.path.join(base, "bin", "64bit", "nora-motor.exe"))) if x[0] in os.environ.get("MOTORES", "nora,obs")]:
        calor.espera(); nombre = f"{q}-{tope}-{fps}" + ("s" if os.environ.get("SUAVE") else "")
        try:
            m = Motor(exe, base, f"{out}/config-{q}"); calor.abiertos.append(m.p); m.wait("listo", limit=30); m("tipos")
            L = [("h", 1920, 1080)] + ([("v", 1080, 1920)] if dos else [])
            m("estado", estado={"fps": fps, "juego": True, "suave": bool(os.environ.get("SUAVE")), "lienzos": [{"id": i, "w": w, "h": h, "escena": i} for i, w, h in L], "fuentes": [{"id": "p", "nombre": "p", "tipo": "game_capture", "ajustes": {"capture_mode": "window", "window": "Juego de prueba de Nora:JuegoDeNora:juego5.exe"}}], "escenas": [{"id": i, "lienzo": i, "elementos": [{"id": "p", "fuente": "p", "x": 0, "y": 0, "w": w, "h": h, "encaje": "estirar"}]} for i, w, h in L], "transicion": {"tipo": "cut_transition", "ms": 0}})
            j = subprocess.Popen([aqui + "/juego5.exe", str(int(seg + 14)), "60", "0", out + "/juego.txt", "2", "0", f"{1000 / tope:.4f}" if tope else "0"], stdout=subprocess.PIPE, text=True); calor.abiertos.append(j); time.sleep(5)
            for i, w, h in L: m("iniciar", salida=i, lienzo=i, clase="archivo", archivo=f"{out}/{nombre}{'' if i == 'h' else '-v'}.mkv", video={"tipo": "obs_nvenc_h264_tex", "ajustes": {"rate_control": "CQP", "cqp": 20, "preset": os.environ.get("AJUSTE", "p2"), "bf": 2}}, sonido={"bitrate": 160})
            time.sleep(seg)
            for i, w, h in L: m("detener", salida=i)
            for i, w, h in L: m.wait("salida", lambda e: e["estado"] == "detenida" and e.get("salida", i) == i)
            d = [e for e in m.events if e["ev"] == "datos"][-1:]
            print(nombre, {k: round(v, 2) for k, v in (d[0] if d else {}).items() if k in ("fps", "ms", "cpu", "ram", "atrasados", "saltados")}, (j.communicate(timeout=25)[0] or "")[:70].strip(), f"{calor.maximo:.0f} °C", flush=True)
            print("   ", [e["texto"] for e in m.events if e["ev"] == "registro" and e.get("nivel", 0) <= (300 if q == "nora" else 200)][-4:], flush=True)
            m.close()
        except Exception as x: print(nombre, "FALLO", repr(x)[:300], [e.get("texto") for e in m.events if e["ev"] == "registro"][-5:], flush=True); m.p.poll() is None and m.p.terminate()
        calor.abiertos.clear()
print("FIN", f"máximo {calor.maximo:.0f} °C")
