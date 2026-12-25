"""Capturas iguales comparten una sola por dentro, y «escuchar solo yo» no llega a la grabación.
Uso: DISPLAY=:91 python3 compartir.py <nora-nucleo> <carpeta del motor> <carpeta de resultados>"""
import copy, os, re, subprocess, sys, time
from motor import Motor

exe, root, out = sys.argv[1:4]
os.makedirs(out, exist_ok=True)
m = Motor(exe, root, out + "/config")
m.wait("listo")
item = lambda id, fuente: {"id": id, "fuente": fuente, "x": 0, "y": 0, "w": 1280, "h": 720}
cap = lambda id, **k: {"id": id, "tipo": "xshm_input_v2", "nombre": id, "ajustes": {"screen": 0, "cut_left": 0}, **k}
state = {
    "fps": 30, "lienzos": [{"id": "h", "w": 1280, "h": 720, "escena": "e"}, {"id": "v", "w": 720, "h": 1280, "escena": "w"}],
    "fuentes": [cap("a"), cap("b"), cap("c"), {"id": "tono", "tipo": "ffmpeg_source", "nombre": "Tono", "global": True, "audio": {"volumen": 0.5, "escuchar": 0}, "ajustes": {"is_local_file": False, "input": "sine=f=440:r=48000", "input_format": "lavfi"}}],
    "escenas": [{"id": "e", "lienzo": "h", "elementos": [item("1", "a"), item("2", "b")]}, {"id": "w", "lienzo": "v", "elementos": [item("3", "c")]}],
}
def capturas():
    time.sleep(1.5)
    return len(re.findall(r"^.*SYSV.*$", open(f"/proc/{m.p.pid}/maps").read(), re.M))
def pon(): m("estado", estado=copy.deepcopy(state)); return capturas()
def ver(que, n, bien): n -= base; print("bien" if n == bien else "MAL", que, n); assert n == bien
# Sin nadie mirando ni grabando, el motor descansa y no captura: se graba para que las capturas trabajen.
video = {"tipo": "obs_x264", "ajustes": {"rate_control": "CBR", "bitrate": 1000, "preset": "ultrafast"}}
m("estado", estado=state)
for l in "hv": m("iniciar", salida=l, lienzo=l, clase="archivo", archivo=f"{out}/{l}.mkv", video=video, sonido={"bitrate": 160})
lleno = state["fuentes"]; state["fuentes"] = lleno[3:]; base = pon(); state["fuentes"] = lleno
ver("tres iguales", pon(), 1)
state["fuentes"][1]["ajustes"]["cut_left"] = 100
ver("una distinta", pon(), 2)
state["fuentes"][1]["ajustes"]["cut_left"] = 0
ver("igual otra vez", pon(), 1)
state["fuentes"].pop(0); state["escenas"][0]["elementos"].pop(0)
ver("se borró la primera", pon(), 1)
tam = {k for e in m.events if e["ev"] == "tamanos" for k in e["de"]}
print("tamaños de", sorted(tam))
for modo in (0, 1, 2):
    state["fuentes"][-1]["audio"]["escuchar"] = modo; pon()
    f = f"{out}/m{modo}.mkv"
    m("iniciar", salida=f"m{modo}", lienzo="h", clase="archivo", archivo=f, video=video, sonido={"bitrate": 160})
    time.sleep(3); m("detener", salida=f"m{modo}")
    m.wait("salida", lambda e: e["salida"] == f"m{modo}" and e["estado"] == "detenida")
    v = float(re.search(r"max_volume: (\S+)", subprocess.run(["ffmpeg", "-i", f, "-af", "volumedetect", "-f", "null", "-"], capture_output=True, text=True).stderr)[1])
    print("escuchar", modo, "máximo grabado", v, "dB"); assert (v < -80) == (modo == 1)
print("cierre", m.close(), {e["texto"] for e in m.events if e["ev"] == "registro"})
