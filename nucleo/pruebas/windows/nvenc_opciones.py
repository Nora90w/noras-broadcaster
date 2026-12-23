"""Graba 4 s con cada forma de comprimir. python nvenc_opciones.py <motor> <salida> <exe>"""
import os, subprocess, sys, time
import calor
from motor import Motor
base, out, exe = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3]; os.makedirs(out, exist_ok=True); aqui = os.path.dirname(os.path.abspath(__file__))
H, V = "obs_nvenc_h264_tex", "obs_nvenc_hevc_tex"
C = {"cbr": (H, {"rate_control": "CBR", "bitrate": 6000, "preset": "p1", "bf": 0, "keyint_sec": 2, "adaptive_quantization": False}), "cbr-p5-qres": (H, {"rate_control": "CBR", "bitrate": 8000, "preset": "p5", "bf": 2, "keyint_sec": 2, "multipass": "qres"}),
     "vbr": (H, {"rate_control": "VBR", "bitrate": 6000, "max_bitrate": 9000, "preset": "p4"}), "hevc-qp": (V, {"rate_control": "CQP", "cqp": 20, "preset": "p5"}), "hevc-cbr": (V, {"rate_control": "CBR", "bitrate": 6000, "preset": "p4", "keyint_sec": 2}),
     "main": (H, {"rate_control": "CQP", "cqp": 23, "profile": "main", "bf": 0}), "base": (H, {"rate_control": "CQP", "cqp": 23, "profile": "baseline"}), "p7": (H, {"rate_control": "CQP", "cqp": 20, "preset": "p7"}), "lookahead": (H, {"rate_control": "CBR", "bitrate": 6000, "lookahead": True}), "bf4": (H, {"rate_control": "CQP", "cqp": 20, "bf": 4})}
m = Motor(exe, base, out + "/config"); calor.abiertos.append(m.p); m.wait("listo", limit=30); m("tipos")
j = subprocess.Popen([aqui + "/juego5.exe", "75", "60", "0", out + "/juego.txt", "2", "0", "8.3333"]); calor.abiertos.append(j)
m("estado", estado={"fps": 60, "juego": True, "lienzos": [{"id": "h", "w": 1920, "h": 1080, "escena": "e"}], "fuentes": [{"id": "p", "nombre": "p", "tipo": "monitor_capture", "ajustes": {}}], "escenas": [{"id": "e", "lienzo": "h", "elementos": [{"id": "p", "fuente": "p", "x": 0, "y": 0, "w": 1920, "h": 1080, "encaje": "estirar"}]}], "transicion": {"tipo": "cut_transition", "ms": 0}})
time.sleep(4)
for n, (t, a) in C.items():
    k = len(m.events)
    try:
        m("iniciar", salida=n, lienzo="h", clase="archivo", archivo=f"{out}/{n}.mkv", video={"tipo": t, "ajustes": a}, sonido={"bitrate": 160}); time.sleep(4); m("detener", salida=n); m.wait("salida", lambda e: e["estado"] == "detenida" and e.get("salida", n) == n)
        print("bien", n, [e["texto"] for e in m.events[k:] if e["ev"] == "registro"], flush=True)
    except Exception as x: print("MAL", n, repr(x)[:200], [e.get("texto") for e in m.events[k:] if e["ev"] == "registro"], flush=True)
m.close(); j.terminate(); print("FIN", f"{calor.maximo:.0f} °C")
