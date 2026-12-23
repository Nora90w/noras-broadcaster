"""Prueba del motor propio: fuentes, filtros, transiciones, sonido y formularios. Mide los puntos de cada captura.
Uso: DISPLAY=:91 python3 todo.py <nora-nucleo> <carpeta de resultados>"""
import json, math, os, struct, subprocess, sys, time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../motor/pruebas"))
from motor import Motor
exe, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]); os.makedirs(out, exist_ok=True)
W, H = 640, 360
WIN = os.name == "nt"
ff = lambda *a: subprocess.run(["ffmpeg", "-v", "error", "-y", *a], check=True)
if not os.path.exists(f"{out}/v.mp4"):
    ff("-f", "lavfi", "-i", "testsrc2=s=640x360:r=30:d=3", "-f", "lavfi", "-i", "sine=f=440:r=48000:d=3", "-pix_fmt", "yuv420p", "-c:v", "libx264", "-g", "15", "-c:a", "aac", f"{out}/v.mp4")
    ff("-f", "lavfi", "-i", "color=red:s=640x360:d=1", "-frames:v", "1", f"{out}/rojo.png")
    ff("-f", "lavfi", "-i", "color=blue:s=640x360:d=1", "-frames:v", "1", f"{out}/azul.png")
    ff("-f", "lavfi", "-i", "gradients=s=640x360:c0=black:c1=white:x0=0:y0=180:x1=639:y1=180:d=1", "-frames:v", "1", f"{out}/gris.png")
    ff("-f", "lavfi", "-i", "color=0x00FF00:s=640x360,drawbox=x=220:y=80:w=200:h=200:color=red:t=fill", "-frames:v", "1", f"{out}/croma.png")
    # Un aviso transparente para el stinger: tapa todo a la mitad.
    ff("-f", "lavfi", "-i", "color=white:s=640x360:r=30:d=1,format=yuva420p,geq=lum=255:cb=128:cr=128:a='if(between(T,0.3,0.7),255,0)'", "-c:v", "libvpx-vp9", "-b:v", "1M", f"{out}/s.webm")
    n = 9
    open(f"{out}/inv.cube", "w").write(f"LUT_3D_SIZE {n}\n" + "".join(f"{1-r/(n-1)} {1-g/(n-1)} {1-b/(n-1)}\n" for b in range(n) for g in range(n) for r in range(n)))
m = Motor(exe, ".", out + "/config"); m.wait("listo")
malas = []
def ver(que, ok, dato=""):
    print("bien" if ok else "MAL ", que, dato, flush=True)
    if not ok: malas.append(que)
def estado(fuentes, elementos, **k):
    m("estado", estado={"fps": 30, "lienzos": [{"id": "h", "w": W, "h": H, "escena": k.get("escena", "e")}], "transicion": k.get("transicion", {"tipo": "cut_transition", "ms": 0}),
      "fuentes": fuentes, "escenas": [{"id": "e", "lienzo": "h", "elementos": elementos}, {"id": "e2", "lienzo": "h", "elementos": k.get("otra", [])}]})
def el(f, x=0, y=0, w=W, h=H, **k): return {"id": f, "fuente": f, "x": x, "y": y, "w": w, "h": h, "encaje": "estirar", **k}
def foto():
    p = f"{out}/f.bgra"; m("foto", lienzo="h", archivo=p); b = open(p, "rb").read()
    return lambda x, y: (b[(y * W + x) * 4 + 2], b[(y * W + x) * 4 + 1], b[(y * W + x) * 4])
cerca = lambda a, b, t=4: all(abs(x - y) <= t for x, y in zip(a, b))
def color(id, c, w=W, h=H, **k): return {"id": id, "tipo": "color_source_v3", "nombre": id, "ajustes": {"color": c, "width": w, "height": h}, **k}
def imagen(id, f, *filtros): return {"id": id, "tipo": "image_source", "nombre": id, "ajustes": {"file": f"{out}/{f}"}, "filtros": [{"id": f"x{i}", "tipo": t, "ajustes": a} for i, (t, a) in enumerate(filtros)]}
k = m("tipos"); print({a: len(b) for a, b in k.items() if isinstance(b, list)})

# Formularios: todos se abren y traen sus valores.
for g in ("fuentes", "filtros", "transiciones", "codificadores"):
    for t in k[g]:
        try: r = m("opciones", tipo=t["tipo"], ajustes={}, codificador=g == "codificadores"); json.dumps(r)
        except Exception as e: ver(f"formulario {t['tipo']}", False, e)
ver("formularios", True)

estado([color("r", 0xFF0000FF), color("v", 0x8000FF00, 100, 100)], [el("r"), el("v", 100, 100, 200, 100)]); f = foto()
ver("color", cerca(f(10, 10), (255, 0, 0)), f(10, 10)); ver("mezcla en luz lineal", cerca(f(200, 150), (188, 188, 0), 3), f(200, 150))
T = "text_gdiplus" if WIN else "text_ft2_source"
estado([{"id": "t", "tipo": T, "nombre": "t", "ajustes": {"text": "Ñandú █", "font": {"face": "Arial" if WIN else "DejaVu Sans", "size": 80}, "color": 0x0000FF, "color1": 0xFF0000FF, "color2": 0xFF0000FF}}], [el("t", encaje="original")]); f = foto()
n = sum(f(x, y)[0] > 200 and f(x, y)[1] < 60 for x in range(0, W, 4) for y in range(0, H, 4)); ver("texto", n > 100, n)
estado([{"id": "g", "tipo": "slideshow", "nombre": "g", "ajustes": {"files": [{"value": f"{out}/rojo.png"}, {"value": f"{out}/azul.png"}], "slide_time": 400, "transition_speed": 100, "use_custom_size": "640x360"}}], [el("g")])
vistos = set()
for _ in range(12): vistos.add(foto()(300, 100)); time.sleep(0.08)
ver("galería", any(cerca(c, (254, 0, 0)) for c in vistos) and any(cerca(c, (0, 0, 254)) for c in vistos), len(vistos))

# Filtros
def filtro(que, archivo, tipo, ajustes, puntos, t=6):
    estado([imagen("i", archivo, (tipo, ajustes)), color("fondo", 0xFF000000)], [el("fondo"), el("i", encaje="original")]); f = foto()
    d = [(p, f(*p), c) for p, c in puntos]; ver(que, all(cerca(a, c, t) for _, a, c in d), [a for _, a, _ in d])
filtro("croma", "croma.png", "chroma_key_filter_v2", {}, [((20, 20), (0, 0, 0)), ((320, 180), (254, 0, 0))], 12)
filtro("clave de color", "croma.png", "color_key_filter_v2", {}, [((20, 20), (0, 0, 0)), ((320, 180), (254, 0, 0))], 8)
filtro("clave de luz", "gris.png", "luma_key_filter_v2", {"luma_min": 0.5}, [((100, 100), (0, 0, 0)), ((600, 100), (239, 239, 239))], 8)
filtro("corrección de color", "gris.png", "color_filter_v2", {"brightness": 0.2, "color_multiply": 0xFF0000}, [((320, 100), (0, 0, 173))], 4)
filtro("opacidad", "rojo.png", "color_filter_v2", {"opacity": 0.5}, [((320, 100), (187, 0, 0))], 4)
filtro("tono 120°", "rojo.png", "color_filter_v2", {"hue_shift": 120}, [((320, 100), (0, 0, 254))], 8)
filtro("tabla de colores", "rojo.png", "clut_filter", {"image_path": f"{out}/inv.cube"}, [((320, 100), (0, 255, 255))], 4)
filtro("máscara", "rojo.png", "mask_filter_v2", {"image_path": f"{out}/gris.png", "stretch": True}, [((4, 100), (10, 0, 0)), ((636, 100), (254, 0, 0))], 12)
filtro("recorte", "croma.png", "crop_filter", {"left": 220, "top": 80, "right": 220, "bottom": 80}, [((320, 180), (254, 0, 0)), ((225, 85), (254, 0, 0)), ((210, 180), (0, 0, 0))])
filtro("enfoque", "rojo.png", "sharpness_filter_v2", {"sharpness": 1}, [((320, 100), (254, 0, 0))])
filtro("escala", "rojo.png", "scale_filter", {"resolution": "320x180"}, [((320, 180), (254, 0, 0)), ((100, 180), (0, 0, 0))])
for t, a in (("scroll_filter", {"speed_x": 100}), ("gpu_delay", {"delay_ms": 60}), ("async_delay_filter", {"delay_ms": 60})): filtro(t, "rojo.png", t, a, [((320, 100), (254, 0, 0))])

# Transiciones: a la mitad y al final.
for t in k["transiciones"]:
    tipo = t["tipo"]; aj = {"path": f"{out}/s.webm", "transition_point": 500, "hw_decode": False} if "stinger" in tipo else {"color": 0xFF00FF00} if "to_color" in tipo else {}
    F = [imagen("a", "rojo.png"), imagen("b", "azul.png")]; tr = {"tipo": tipo, "ms": 0 if tipo == "cut_transition" else 1000, "ajustes": aj}
    base = dict(transicion=tr, otra=[el("b")]); estado(F, [el("a")], **{**base, "transicion": {"tipo": "cut_transition", "ms": 0}}, escena="e")
    m("iniciar", salida="x", lienzo="h", clase="archivo", archivo=f"{out}/x.mkv", video={"tipo": "obs_x264", "ajustes": {"bitrate": 1000, "preset": "ultrafast"}}, sonido={"bitrate": 96})
    time.sleep(0.2); estado(F, [el("a")], **base, escena="e2"); time.sleep(0.5); f = foto(); c = [f(20, 180), f(320, 100), f(620, 180)]
    time.sleep(1.3); fin = foto()(320, 100); m("detener", salida="x"); m.wait("salida", lambda e: e["salida"] == "x" and e["estado"] == "detenida"); m.events.clear()
    ok = cerca(fin, (0, 0, 254)) and (tipo == "cut_transition" or not all(cerca(x, (0, 0, 254)) for x in c)); ver("transición " + tipo, ok, [c, fin])

# Video, con su sonido, y filtros de sonido.
S = lambda *fl: [{"id": "m", "tipo": "ffmpeg_source", "nombre": "m", "ajustes": {"local_file": f"{out}/v.mp4", "looping": True}, "audio": {"volumen": 1, "pistas": 1}, "filtros": [{"id": f"s{i}", "tipo": t, "ajustes": a} for i, (t, a) in enumerate(fl)]}]
NIVEL = sys.argv[3:] != ["sin-ffmpeg"]
def grabar(n, fuentes, s=2.5):
    estado(fuentes, [el("m")]); time.sleep(0.8)
    m("iniciar", salida="s", lienzo="h", clase="archivo", archivo=f"{out}/{n}.mkv", video={"tipo": "obs_x264", "ajustes": {"bitrate": 1500, "preset": "ultrafast"}}, sonido={"bitrate": 160}); time.sleep(s); m("detener", salida="s")
    m.wait("salida", lambda e: e["salida"] == "s" and e["estado"] == "detenida"); m.events.clear()
    r = subprocess.run(["ffmpeg", "-hide_banner", "-ss", "0.5", "-i", f"{out}/{n}.mkv", "-af", "volumedetect", "-vf", "mpdecimate", "-f", "null", "-"], capture_output=True, text=True).stderr
    db = float(r.split("mean_volume: ")[1].split(" dB")[0]); q = int(r.rsplit("frame=", 1)[1].split()[0]); return db, q
base, q = grabar("video", S()); ver("video y sonido", abs(base + 21.1) < 0.6 and q > 45, (base, q))
for n, fl, d, t in (("ganancia", ("gain_filter", {"db": -10}), -10, 0.6), ("limitador", ("limiter_filter", {"threshold": -30}), -30 - (base + 3), 2), ("compresor", ("compressor_filter", {"threshold": -40, "ratio": 32}), -40 - (base + 3) + 0.7, 3), ("puerta cerrada", ("noise_gate_filter", {"open_threshold": -5.0, "close_threshold": -6.0}), -60, 20),
                    ("ecualizador", ("basic_eq_filter", {"low": -20}), 1.4, 0.4)  # lo mismo que da OBS a 440 Hz
                    , ("polaridad", ("invert_polarity_filter", {}), 0, 0.6), ("expansor", ("expander_filter", {"threshold": -10, "ratio": 3}), None, 0), ("ascendente", ("upward_compressor_filter", {"threshold": -5, "ratio": 0.5}), None, 0), ("rnnoise", ("noise_suppress_filter_v2", {}), None, 0), ("speex", ("noise_suppress_filter_v2", {"method": "speex"}), None, 0)):
    v, _ = grabar("s", S(fl), 1.6); ver("sonido " + n, v < 0 and (d is None or abs(v - base - d) <= t), f"{v - base:+.1f} dB")
print("cierre", m.close()); print([e for e in m.events if e["ev"] in ("aviso", "fallo") or e.get("error") or (e["ev"] == "registro" and e["nivel"] < 300)][:8])
print("TODO BIEN" if not malas else f"FALLAN {len(malas)}: {malas}")
