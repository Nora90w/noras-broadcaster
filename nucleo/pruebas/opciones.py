"""Prueba de los FPS (enteros y fraccionales), la calidad de la grabación (kbps fijos y QP), el sonido y la repetición.
Uso: DISPLAY=:91 python3 opciones.py <motor> <carpeta de resultados> [codificador] [carpeta del motor de OBS]. Sirve con los dos motores.
Con SOLO=clips prueba solo la repetición."""
import json, os, subprocess, sys, time
from fractions import Fraction as F
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../motor/pruebas"))
from motor import Motor
exe, out, enc = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), (sys.argv[3:] or ["obs_x264"])[0]
os.makedirs(out, exist_ok=True)
if not os.path.exists(f"{out}/v.mp4"):
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=1280x720:r=60:d=4,noise=alls=20:allf=t", "-f", "lavfi", "-i", "sine=f=440:r=48000:d=4", "-pix_fmt", "yuv420p", "-c:v", "libx264", "-preset", "ultrafast", "-c:a", "aac", f"{out}/v.mp4"], check=True)
m = Motor(exe, (sys.argv[4:] or ["."])[0], out + "/config"); m.wait("listo"); malas = []
def ver(que, ok, dato=""):
    print("bien" if ok else "MAL ", que, dato, flush=True)
    if not ok: malas.append(que)
def estado(f):
    m("estado", estado={"fps": f.numerator, "fps_den": f.denominator, "lienzos": [{"id": "h", "w": 1280, "h": 720, "escena": "e"}], "transicion": {"tipo": "cut_transition", "ms": 0},
      "fuentes": [{"id": "m", "tipo": "ffmpeg_source", "nombre": "m", "ajustes": {"local_file": f"{out}/v.mp4", "looping": True}, "audio": {"volumen": 1, "pistas": 1}}],
      "escenas": [{"id": "e", "lienzo": "h", "elementos": [{"id": "m", "fuente": "m", "x": 0, "y": 0, "w": 1280, "h": 720, "encaje": "estirar"}]}]})
def mirar(a):
    return json.loads(subprocess.run(["ffprobe", "-v", "error", "-show_streams", "-show_format", "-show_entries", "packet=pts_time,stream_index", "-of", "json", a], capture_output=True, text=True, check=True).stdout)
CAL = {"cbr": {"rate_control": "CBR", "bitrate": 8000}, "qp": {"rate_control": "CRF", "crf": 20} if enc == "obs_x264" else {"rate_control": "CQP", "cqp": 20}}
rapido = {"preset": "ultrafast"} if enc == "obs_x264" else {}
def orden(cal): return {"tipo": enc, "ajustes": {**CAL[cal], **rapido}}
def grabar(nombre, f, cal, s=3, sonido=None):
    a = f"{out}/{nombre}.mkv"; estado(f); time.sleep(0.8)
    m("iniciar", salida="s", lienzo="h", clase="archivo", archivo=a, video=orden(cal), sonido=sonido or {"bitrate": 160}); time.sleep(s); m("detener", salida="s")
    m.wait("salida", lambda e: e["salida"] == "s" and e["estado"] == "detenida"); m.events.clear()
    d = mirar(a); v = next(x for x in d["streams"] if x["codec_type"] == "video"); t = sorted(float(p["pts_time"]) for p in d["packets"] if p["stream_index"] == v["index"])
    return d, v, t
if os.environ.get("SOLO") != "clips":
    for f in (F(24000, 1001), F(30000, 1001), F(60000, 1001), F(25), F(60), F(75), F(144)):
        d, v, t = grabar(f"fps-{float(f):.2f}", f, "cbr", 2)
        # El contenedor guarda milisegundos: la media de todo el archivo da el ritmo real, y ningún paso puede saltarse un cuadro.
        real = (len(t) - 1) / (t[-1] - t[0]); peor = max(b - a for a, b in zip(t, t[1:])) * float(f)
        ver(f"{float(f):.3f} fps", abs(real - f) / f < 0.0009 and peor < 1.3 and abs(F(v["avg_frame_rate"]) - f) / f < 0.001, (v["avg_frame_rate"], round(real, 3), round(peor, 2)))
    for cal in CAL:
        d, v, _ = grabar(cal, F(60), cal, 4); k = float(d["format"]["size"]) * 8 / float(d["format"]["duration"]) / 1000
        ver("calidad " + cal, abs(k - 8160) / 8160 < 0.15 if cal == "cbr" else k > 500, f"{k:.0f} kbps")
    d, _, _ = grabar("opus", F(60), "cbr", 2, {"tipo": "ffmpeg_opus", "bitrate": 192})
    ver("sonido Opus", any(x["codec_name"] == "opus" for x in d["streams"]))
estado(F(60)); time.sleep(0.5)
def repetir(nombre, cal, seg, mb, espera, formato='mp4'):
    m("iniciar", salida="r", lienzo="h", clase="repeticion", carpeta=out, segundos=seg, mb=mb, formato=formato, video=orden(cal), sonido={"bitrate": 160}); time.sleep(espera)
    m.events.clear(); m("repeticion"); e = m.wait("repeticion"); m("detener", salida="r"); m.wait("salida", lambda e: e["salida"] == "r" and e["estado"] == "detenida"); time.sleep(0.5)
    d = mirar(e["archivo"]); return float(d["format"]["duration"]), float(d["format"]["size"]) / 2**20
for cal in CAL:
    s, mb = repetir(cal, cal, 5, 512, 9); ver(f"repetición {cal}, 5 s", 4.5 <= s <= 7.6, f"{s:.1f} s, {mb:.1f} MB")
for x in ('mkv', 'mov', 'ts', 'flv'):
    s, mb = repetir(x, 'cbr', 5, 512, 6, x); ver('clip en ' + x, 4 <= s <= 7.6, f'{s:.1f} s')
# A 8000 kbps, 4 MB son unos 4 segundos: el clip se corta por memoria antes que por tiempo.
s, mb = repetir("tope", "cbr", 30, 4, 10); ver("repetición con tope de 4 MB", mb <= 4.4 and s < 7, f"{s:.1f} s, {mb:.1f} MB")
print("cierre", m.close()); print([e for e in m.events if e["ev"] in ("aviso", "fallo") or e.get("error")][:8])
print("TODO BIEN" if not malas else f"FALLAN {len(malas)}: {malas}")
