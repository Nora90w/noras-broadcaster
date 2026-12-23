"""El juego de prueba, al frente y después tapado por otra ventana, tomado con «Captura de juego». python tapado.py <carpeta del motor> <salida>"""
import ctypes, os, subprocess, sys, time
import tkinter as tk
from motor import Motor
base, out = sys.argv[1], os.path.abspath(sys.argv[2]); os.makedirs(out, exist_ok=True); aqui = os.path.dirname(os.path.abspath(__file__))
m = Motor((sys.argv[3:] or [os.path.join(base, "bin", "64bit", "nora-nucleo.exe")])[0], base, out + "/config-t"); m.wait("listo", limit=30); m("tipos")
m("estado", estado={"fps": 60, "juego": True, "lienzos": [{"id": "h", "w": 1920, "h": 1080, "escena": "e"}], "fuentes": [{"id": "p", "nombre": "p", "tipo": "game_capture", "ajustes": {"capture_mode": "window", "window": "Juego de prueba de Nora:JuegoDeNora:juego.exe"}}], "escenas": [{"id": "e", "lienzo": "h", "elementos": [{"id": "p", "fuente": "p", "x": 0, "y": 0, "w": 1920, "h": 1080, "encaje": "estirar"}]}], "transicion": {"tipo": "cut_transition", "ms": 0}})
j = subprocess.Popen([aqui + "/juego.exe", "15", "40", "0", out + "/juego.txt"], env={**os.environ, "NORMAL": "1"}); time.sleep(1.5)
m("iniciar", salida="g", lienzo="h", clase="archivo", archivo=out + "/tapado.mkv", video={"tipo": "obs_nvenc_h264_tex", "ajustes": {"rate_control": "CQP", "cqp": 20, "preset": "p2"}}, sonido={"bitrate": 160}); time.sleep(4)
v = tk.Tk(); v.title("Tapa de prueba"); v.geometry("1000x700+300+200"); v.configure(bg="#ff00ff"); v.attributes("-topmost", True); v.update(); u = ctypes.windll.user32; u.keybd_event(0x12, 0, 0, 0); h = u.GetAncestor(v.winfo_id(), 2); u.SetForegroundWindow(h); u.keybd_event(0x12, 0, 2, 0); v.update(); print("al frente:", u.GetForegroundWindow() == h); print("tapado a los", 4, flush=True)
fin = time.time() + 5
while time.time() < fin: v.update(); time.sleep(0.02)
v.destroy(); time.sleep(2.5); print([{k: round(e[k], 2) for k in ("cpu", "ram", "fps", "ms") if k in e} for e in m.events if e["ev"] == "datos"][-3:])
m("detener", salida="g"); m.wait("salida", lambda e: e["estado"] == "detenida"); print([e.get("texto") for e in m.events if e["ev"] in ("aviso", "fallo")]); m.close(); j.wait(15)
