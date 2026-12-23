"""Cuánto le quita al juego cada ajuste de NVENC. python carga.py <motor> <salida> <exe> <fps> <ajuste...>; 'nada' es sin grabar."""
import os, subprocess, sys, time
sys.argv, resto = [sys.argv[0], sys.argv[1], sys.argv[2]], sys.argv[3:]
from motor import Motor
base, out = sys.argv[1], os.path.abspath(sys.argv[2]); os.makedirs(out, exist_ok=True); aqui = os.path.dirname(os.path.abspath(__file__)); exe, fps = resto[0], int(resto[1])
for vuelta in range(2):
    for a in resto[2:]:
        try:
            m = Motor(exe, base, f"{out}/config"); m.wait("listo", limit=30); m("tipos")
            m("estado", estado={"fps": fps, "juego": True, "lienzos": [{"id": "h", "w": 1920, "h": 1080, "escena": "e"}], "fuentes": [{"id": "p", "nombre": "p", "tipo": "game_capture", "ajustes": {"capture_mode": "window", "window": "Juego de prueba de Nora:JuegoDeNora:juego5.exe"}}], "escenas": [{"id": "e", "lienzo": "h", "elementos": [{"id": "p", "fuente": "p", "x": 0, "y": 0, "w": 1920, "h": 1080, "encaje": "estirar"}]}], "transicion": {"tipo": "cut_transition", "ms": 0}})
            if a != "nada": m("iniciar", salida="g", lienzo="h", clase="archivo", archivo=f"{out}/{a}.mkv", video={"tipo": "obs_nvenc_h264_tex", "ajustes": {"rate_control": "CQP", "cqp": 20, "preset": a, "bf": 2}}, sonido={"bitrate": 160})
            j = subprocess.Popen([aqui + "/juego5.exe", "10", "60", "0", out + "/juego.txt", "2", "0"], stdout=subprocess.PIPE, text=True); time.sleep(5)
            u = subprocess.run(["nvidia-smi", "--query-gpu=utilization.gpu,utilization.encoder,memory.used,temperature.gpu", "--format=csv,noheader"], capture_output=True, text=True).stdout.strip()
            print(a, fps, "| 3D, codificador, VRAM, temp:", u, "|", (j.communicate(timeout=20)[0] or "").strip()[:110], flush=True)
            if a != "nada": m("detener", salida="g"); m.wait("salida", lambda e: e["estado"] == "detenida")
            m.close()
        except Exception as x: print(a, "FALLO", repr(x)[:300], flush=True)
print("FIN")
