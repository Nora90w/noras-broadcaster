"""Prueba completa del motor en Linux: escenas, dos lienzos, cuatro destinos y grabación.
Uso: DISPLAY=:91 python3 prueba.py <nora-motor> <raíz de libobs> <carpeta de resultados>"""
import os, subprocess, sys, time
from motor import Motor

exe, root, out = sys.argv[1:4]
os.makedirs(out, exist_ok=True)
for f in os.listdir(out):
    if os.path.isfile(f"{out}/{f}"): os.remove(f"{out}/{f}")
m = Motor(exe, root, out + "/config")
ready = m.wait("listo")
print("libobs", ready["libobs"], [k for k, v in ready["modulos"].items() if v])
kinds = m("tipos")
print({k: len(v) for k, v in kinds.items() if isinstance(v, list)}, [e["tipo"] for e in kinds["codificadores"]])

item = lambda id, fuente, x, y, w, h, **k: {"id": id, "fuente": fuente, "x": x, "y": y, "w": w, "h": h, **k}
state = {
    "fps": 30,
    "lienzos": [{"id": "h", "w": 1280, "h": 720, "escena": "e1"}, {"id": "v", "w": 720, "h": 1280, "escena": "v1"}],
    "fuentes": [
        {"id": "pantalla", "tipo": "xshm_input_v2", "nombre": "Pantalla", "ajustes": {"screen": 0}},
        {"id": "logo", "tipo": "image_source", "nombre": "Logo", "ajustes": {"file": os.path.abspath(__file__ + "/../../../public/n.png")}},
        {"id": "rojo", "tipo": "color_source_v3", "nombre": "Color", "ajustes": {"color": 0xFF2020E0, "width": 400, "height": 200}},
        {"id": "tono", "tipo": "ffmpeg_source", "nombre": "Tono", "global": True, "audio": {"volumen": 0.5},
         "ajustes": {"is_local_file": False, "input": "sine=f=440:r=48000", "input_format": "lavfi"}},
    ],
    "escenas": [
        {"id": "e1", "lienzo": "h", "elementos": [item("a", "pantalla", 0, 0, 1280, 720), item("b", "logo", 20, 20, 160, 160), item("c", "rojo", 900, 500, 300, 150, giro=20)]},
        {"id": "e2", "lienzo": "h", "elementos": [item("a", "rojo", 200, 100, 880, 520), item("b", "logo", 500, 220, 280, 280)]},
        {"id": "v1", "lienzo": "v", "elementos": [item("a", "pantalla", 0, 400, 720, 880, encaje="llenar"), item("b", "logo", 210, 40, 300, 300)]},
    ],
    "transicion": {"tipo": "fade_transition", "ms": 300},
}
m("estado", estado=state)
servers = [subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-listen", "1", "-i", f"rtmp://127.0.0.1:{3400+i}/live/k{i}", "-c", "copy", f"{out}/r{i}.flv"], stdin=subprocess.DEVNULL) for i in range(4)]
time.sleep(1)
video = {"tipo": "obs_x264", "ajustes": {"rate_control": "CBR", "bitrate": 2500, "preset": "ultrafast", "keyint_sec": 2}}
for i in range(4):
    m("iniciar", salida=f"d{i}", lienzo="v" if i == 3 else "h", url=f"rtmp://127.0.0.1:{3400+i}/live", clave=f"k{i}", video=video, sonido={"bitrate": 160})
for ext in ["mkv", "mp4", "mov", "flv", "ts"]:
    m("iniciar", salida=ext, lienzo="h", clase="archivo", archivo=f"{out}/g.{ext}", video=video, sonido={"bitrate": 160})
m("iniciar", salida="rep", lienzo="h", clase="repeticion", carpeta=out, segundos=5, video=video, sonido={"bitrate": 160})
for i in range(4):
    m.wait("salida", lambda e: e["salida"] == f"d{i}" and e["estado"] == "activa")
m("medidores", si=True)
time.sleep(4)
state["lienzos"][0]["escena"] = "e2"
m("estado", estado=state)
time.sleep(3)
# Con todo en marcha: mueve, gira, agrega una fuente y le pone un filtro.
state["fuentes"].append({"id": "verde", "tipo": "color_source_v3", "nombre": "Verde", "ajustes": {"color": 0xFF5AE016, "width": 300, "height": 300},
                         "filtros": [{"id": "f", "tipo": "color_filter_v2", "ajustes": {"opacity": 0.5}}]})
state["escenas"][1]["elementos"] = [item("b", "logo", 40, 40, 280, 280, giro=45), item("d", "verde", 700, 100, 500, 500)]
m("estado", estado=state)
m("repeticion")
time.sleep(3)
print(m("opciones", fuente="verde", filtro="f")["valores"])
data = [e for e in m.events if e["ev"] == "datos"][-1]
print({k: v for k, v in data.items() if k != "salidas"})
for s in data["salidas"]: print("  ", s)
print("medidor", [e["db"] for e in m.events if e["ev"] == "medidores"][-1], "repetición", m.wait("repeticion")["archivo"])
m("foto", lienzo="h", archivo=f"{out}/foto.bgra")
for o in ["d0", "d1", "d2", "d3", "mkv", "mp4", "mov", "flv", "ts", "rep"]: m("detener", salida=o)
m.wait("salida", lambda e: e["salida"] == "ts" and e["estado"] == "detenida")
time.sleep(1)
print("cierre", m.close())
for s in servers: s.wait(8)
print([e for e in m.events if e["ev"] in ("aviso", "fallo") or e.get("error")])
print({e["texto"] for e in m.events if e["ev"] == "registro"})
probe = lambda f: subprocess.run(["ffprobe", "-v", "error", "-show_entries", "stream=codec_name,width,height,avg_frame_rate:format=duration", "-of", "csv=p=0", f], capture_output=True, text=True).stdout.replace("\n", " ")
for f in sorted(os.listdir(out)):
    if f.rsplit(".")[-1] in ("flv", "mkv", "mp4", "mov", "ts"): print(f, probe(f"{out}/{f}"))
