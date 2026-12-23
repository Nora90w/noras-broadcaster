"""Compara punto por punto los filtros del motor propio con los del motor de OBS.
Uso: DISPLAY=:91 python3 comparar.py <nora-nucleo> <nora-motor> <raíz de libobs> <carpeta>"""
import os, subprocess, sys, threading, time
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../motor/pruebas"))
from motor import Motor
propio, obs, raiz, out = sys.argv[1:5]; os.makedirs(out, exist_ok=True)
W, H = 640, 360
def ff(*a): subprocess.run(["ffmpeg", "-v", "error", "-y", *a], check=True)
# La mitad de arriba, un arcoíris con todos los brillos; abajo, formas, y a la derecha se va haciendo transparente.
y, x = np.mgrid[0:H, 0:W]; h = x / W * 6; v = 1 - (y % 180) / 180
c = np.stack([np.clip(np.abs((h + k) % 6 - 3) - 1, 0, 1) for k in (0, 4, 2)], 2); s = np.where(y < 180, 1, 0.4)[..., None]
rgb = ((1 - s) + c * s) * v[..., None]; a = np.where((y >= 180) & (x > 400), 1 - (x - 400) / 240, 1.0)
open(f"{out}/i.raw", "wb").write((np.dstack([rgb, a]) * 255 + 0.5).astype("uint8").tobytes())
ff("-f", "rawvideo", "-pix_fmt", "rgba", "-s", f"{W}x{H}", "-i", f"{out}/i.raw", f"{out}/i.png")
ff("-f", "lavfi", "-i", "gradients=s=640x360:c0=black:c1=white:x0=0:y0=0:x1=639:y1=359:d=1", "-frames:v", "1", f"{out}/g.png")
open(f"{out}/t.cube", "w").write("LUT_3D_SIZE 9\n" + "".join(f"{(r/8)**1.4} {g/8*0.8+0.1} {1-b/8}\n" for b in range(9) for g in range(9) for r in range(9)))
C = "color_filter_v2"
P = [("nada", None, {}), *[(f"color {k} {v}", C, {k: v}) for k, v in (("brightness", 0.2), ("contrast", 1.0), ("contrast", -1.0), ("gamma", 0.8), ("gamma", -0.8), ("saturation", 1.5), ("saturation", -1.0), ("hue_shift", 70), ("hue_shift", -120), ("opacity", 0.4), ("color_multiply", 0x3080FF), ("color_add", 0x402010))],
  ("color todo", C, {"brightness": 0.1, "contrast": 0.5, "gamma": 0.3, "saturation": 0.6, "hue_shift": 30, "color_multiply": 0xC0E0FF}),
  ("croma", "chroma_key_filter_v2", {}), ("croma azul", "chroma_key_filter_v2", {"key_color_type": "blue", "similarity": 300, "smoothness": 200, "spill": 300}), ("croma ajustes", "chroma_key_filter_v2", {"brightness": 0.1, "contrast": 0.3, "gamma": 0.2, "opacity": 0.7}),
  ("clave", "color_key_filter_v2", {}), ("clave roja", "color_key_filter_v2", {"key_color_type": "red", "similarity": 300, "smoothness": 300, "brightness": 0.1}),
  ("luz", "luma_key_filter_v2", {"luma_min": 0.3, "luma_min_smooth": 0.2, "luma_max": 0.8, "luma_max_smooth": 0.1}), ("nitidez", "sharpness_filter_v2", {"sharpness": 0.6}),
  ("tabla", "clut_filter", {"image_path": f"{out}/t.cube"}), ("tabla media", "clut_filter", {"image_path": f"{out}/t.cube", "clut_amount": 0.5}),
  *[(f"máscara {t}", "mask_filter_v2", {"type": t, "image_path": f"{out}/g.png", "stretch": True, "opacity": 0.9, "color": 0xFFFFC0}) for t in ("mask_color_filter.effect", "mask_alpha_filter.effect", "blend_mul_filter.effect", "blend_add_filter.effect", "blend_sub_filter.effect")],
  ("recorte", "crop_filter", {"left": 33, "top": 21, "right": 101, "bottom": 5}), ("escala", "scale_filter", {"resolution": "427x240"}), ("escala lanczos", "scale_filter", {"resolution": "427x240", "sampling": "lanczos"}), ("escala área", "scale_filter", {"resolution": "213x120", "sampling": "area"})]
R = {}
def correr(quien, exe):
    m = Motor(exe, raiz, f"{out}/c-{quien}"); m.wait("listo"); r = R[quien] = []
    for n, t, a in P:
        F = [{"id": "f", "tipo": "color_source_v3", "nombre": "f", "ajustes": {"color": 0xFF604020, "width": W, "height": H}},
             {"id": "i", "tipo": "image_source", "nombre": "i", "ajustes": {"file": f"{out}/i.png"}, "filtros": [{"id": "x", "tipo": t, "ajustes": a}] if t else []}]
        m("estado", estado={"fps": 30, "lienzos": [{"id": "h", "w": W, "h": H, "escena": "e"}], "fuentes": F,
          "escenas": [{"id": "e", "lienzo": "h", "elementos": [{"id": k, "fuente": k, "x": 0, "y": 0, "w": W, "h": H, "encaje": "original"} for k in "fi"]}]})
        time.sleep(0.4); m("foto", lienzo="h", archivo=f"{out}/{quien}.bgra"); r.append(np.fromfile(f"{out}/{quien}.bgra", "uint8").reshape(H, W, 4)[..., :3].astype(int))
    m.close()
h = [threading.Thread(target=correr, args=x) for x in (("propio", propio), ("obs", obs))]; [t.start() for t in h]; [t.join() for t in h]
mal = 0
for (n, *_), p, o in zip(P, R["propio"], R["obs"]):
    d = np.abs(p - o); ok = d.mean() < 1.5; mal += not ok
    y, x = np.unravel_index(d.max(2).argmax(), (H, W)); print("bien" if ok else "MAL ", n, f"media {d.mean():.2f}, 99 % {np.percentile(d, 99):.0f}, máximo {d.max()}", "" if ok else f"en {x},{y}: propio {p[y, x][::-1]} obs {o[y, x][::-1]}")
print("TODO BIEN" if not mal else f"FALLAN {mal}")
