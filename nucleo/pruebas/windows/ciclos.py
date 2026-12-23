"""Procesador usado, contado en ciclos. Windows reparte el tiempo por turnos de 15 ms y no ve a quien despierta un instante y se duerme.
python ciclos.py <segundos> <nombre de proceso>...   (sin .exe; suma los hijos)"""
import ctypes as C, ctypes.wintypes as W, os, sys, time
k = C.WinDLL("kernel32", use_last_error=True); k.OpenProcess.restype = W.HANDLE; k.GetCurrentThread.restype = W.HANDLE
k.QueryProcessCycleTime.argtypes = [W.HANDLE, C.POINTER(C.c_ulonglong)]; k.QueryThreadCycleTime.argtypes = [W.HANDLE, C.POINTER(C.c_ulonglong)]
class P(C.Structure): _fields_ = [("s", W.DWORD), ("u", W.DWORD), ("id", W.DWORD), ("h", C.c_size_t), ("m", W.DWORD), ("t", W.DWORD), ("padre", W.DWORD), ("p", W.LONG), ("f", W.DWORD), ("n", W.WCHAR * 260)]
k.CreateToolhelp32Snapshot.restype = W.HANDLE; k.Process32FirstW.argtypes = k.Process32NextW.argtypes = [W.HANDLE, C.POINTER(P)]; k.CloseHandle.argtypes = [W.HANDLE]
def procesos():
    h = k.CreateToolhelp32Snapshot(2, 0); p = P(); p.s = C.sizeof(p); r = []; ok = k.Process32FirstW(h, C.byref(p))
    while ok: r.append((p.id, p.padre, p.n.lower())); ok = k.Process32NextW(h, C.byref(p))
    k.CloseHandle(h); return r
def suyos(nombres):
    r = procesos(); ids = {i for i, _, n in r if n.removesuffix(".exe") in nombres}
    while True:
        m = {i for i, d, _ in r if d in ids} | ids
        if m == ids: return ids, {i: n for i, _, n in r}
        ids = m
def ritmo():
    a, b = C.c_ulonglong(), C.c_ulonglong(); h = k.GetCurrentThread(); t = time.perf_counter(); k.QueryThreadCycleTime(h, C.byref(a))
    while time.perf_counter() - t < 0.2: pass
    k.QueryThreadCycleTime(h, C.byref(b)); return (b.value - a.value) / (time.perf_counter() - t)
def cpu(nombres, s=4):
    ids, nom = suyos(nombres); hs = {i: k.OpenProcess(0x1000, False, i) for i in ids}; hs = {i: h for i, h in hs.items() if h}
    def lee():
        r = {}
        for i, h in hs.items(): v = C.c_ulonglong(); k.QueryProcessCycleTime(h, C.byref(v)); r[i] = v.value
        return r
    hz = ritmo(); a = lee(); t = time.perf_counter(); time.sleep(s); b = lee(); t = time.perf_counter() - t; por = {}
    for i in hs: por[nom[i]] = por.get(nom[i], 0) + (b[i] - a[i]) / hz / t / os.cpu_count() * 100
    for h in hs.values(): k.CloseHandle(h)
    return round(sum(por.values()), 2), {n: round(v, 2) for n, v in por.items()}
if __name__ == "__main__": print(cpu({x.lower() for x in sys.argv[2:]}, float(sys.argv[1])))
