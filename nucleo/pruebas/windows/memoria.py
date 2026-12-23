"""En qué se va la RAM del motor, por etapas. python memoria.py <motor> <salida> <exe>"""
import collections, ctypes as C, ctypes.wintypes as W, os, sys, time
from motor import Motor
base, out, exe = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3]; os.makedirs(out, exist_ok=True)
k = C.WinDLL("kernel32", use_last_error=True); p = C.WinDLL("psapi")
class MBI(C.Structure): _fields_ = [("base", C.c_ulonglong), ("alloc", C.c_ulonglong), ("aprot", W.DWORD), ("part", W.WORD), ("size", C.c_ulonglong), ("state", W.DWORD), ("prot", W.DWORD), ("type", W.DWORD), ("x", W.DWORD)]
class WS(C.Structure): _fields_ = [("va", C.c_ulonglong), ("f", C.c_ulonglong)]
k.OpenProcess.restype = W.HANDLE; k.VirtualQueryEx.argtypes = [W.HANDLE, C.c_ulonglong, C.POINTER(MBI), C.c_size_t]; k.VirtualQueryEx.restype = C.c_size_t
p.QueryWorkingSetEx.argtypes = [W.HANDLE, C.c_void_p, W.DWORD]; p.GetMappedFileNameW.argtypes = [W.HANDLE, C.c_ulonglong, C.c_wchar_p, W.DWORD]
def mapa(pid, etapa):
    h = k.OpenProcess(0x0410, False, pid); a = 0; m = MBI(); R = collections.Counter(); cosas = collections.Counter(); propia = 0
    while k.VirtualQueryEx(h, a, C.byref(m), C.sizeof(m)):
        if m.state == 0x1000 and not m.prot & 0x101:
            n = m.size // 4096; q = (WS * n)()
            for i in range(n): q[i].va = m.base + i * 4096
            p.QueryWorkingSetEx(h, q, C.sizeof(q)); on = [x.f for x in q if x.f & 1]; mb = len(on) / 256; propia += sum(not (f >> 15) & 1 for f in on) / 256
            t = {0x1000000: "archivos de programa", 0x40000: "compartida", 0x20000: "privada"}[m.type]; R[t] += mb
            if t == "privada": cosas["privada %x" % m.alloc] += mb
            else:
                b = C.create_unicode_buffer(300); p.GetMappedFileNameW(h, m.base, b, 300); cosas[t[:4] + " " + os.path.basename(b.value)] += mb
        a = m.base + m.size
    print(f"== {etapa}: total {sum(R.values()):.0f} MB, solo suya {propia:.0f};", {a: round(b) for a, b in R.items()}); print("   ", ", ".join(f"{a} {b:.1f}" for a, b in cosas.most_common(16)), flush=True)
    g = collections.Counter(round(b, 1) for a, b in cosas.items() if a.startswith("privada") and b >= 0.2); print("    por tamaño:", ", ".join(f"{n}x{t}" for t, n in sorted(g.items(), key=lambda x: -x[0] * x[1])[:14]), flush=True)
m = Motor(exe, base, f"{out}/config"); m.wait("listo", limit=30); pid = m.p.pid if hasattr(m, "p") else m.proc.pid
time.sleep(1); mapa(pid, "abierto"); m("tipos"); time.sleep(2); mapa(pid, "buscó codificadores")
f = [{"id": "p", "nombre": "p", "tipo": "monitor_capture", "ajustes": {}}]
def lz(i, w, h): return {"id": i, "w": w, "h": h, "escena": i}
def es(i, w, h): return {"id": i, "lienzo": i, "elementos": [{"id": "p", "fuente": "p", "x": 0, "y": 0, "w": w, "h": h, "encaje": "estirar"}]}
m("estado", estado={"fps": 60, "lienzos": [lz("h", 1920, 1080), lz("v", 1080, 1920)], "fuentes": f, "escenas": [es("h", 1920, 1080), es("v", 1080, 1920)], "transicion": {"tipo": "cut_transition", "ms": 0}})
v = {"tipo": "obs_nvenc_h264_tex", "ajustes": {"rate_control": "CQP", "cqp": 20, "preset": os.environ.get("PRE", "p4"), "bf": int(os.environ.get("BF", "2"))}}
def g(i, l, ext): m("iniciar", salida=i, lienzo=l, clase="archivo", archivo=f"{out}/{i}.{ext}", video=v, sonido={"bitrate": 160})
g("a", "h", "mkv"); time.sleep(5); mapa(pid, "graba horizontal"); g("b", "v", "mkv"); time.sleep(5); mapa(pid, "graba los dos")
for i, e in enumerate(() if os.environ.get("CORTO") else ("mp4", "mov", "ts", "flv")): g(f"c{i}", "h", e); g(f"d{i}", "v", e)
time.sleep(5); mapa(pid, "graba los dos en 5 formatos")
for i in ["a", "b"] + ([] if os.environ.get("CORTO") else [x + str(n) for n in range(4) for x in "cd"]): m("detener", salida=i)
time.sleep(4); mapa(pid, "dejó de grabar"); m.close()
for x in os.listdir(out):
    if x[-4:] in (".mkv", ".mp4", ".mov", ".flv") or x.endswith(".ts"): os.remove(f"{out}/{x}")
print("FIN")
