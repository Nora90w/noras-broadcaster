"""Qué hilo gasta procesador. python hilos.py <programa.exe> [segundos]"""
import ctypes as C, ctypes.wintypes as W, os, sys, time
k = C.WinDLL("kernel32", use_last_error=True)
class PE(C.Structure): _fields_ = [("n", W.DWORD), ("u", W.DWORD), ("pid", W.DWORD), ("h", C.c_void_p), ("m", W.DWORD), ("t", W.DWORD), ("pp", W.DWORD), ("b", W.LONG), ("f", W.DWORD), ("exe", C.c_wchar * 260)]
class TE(C.Structure): _fields_ = [("n", W.DWORD), ("u", W.DWORD), ("tid", W.DWORD), ("pid", W.DWORD), ("b", W.LONG), ("d", W.LONG), ("f", W.DWORD)]
k.CreateToolhelp32Snapshot.restype = k.OpenThread.restype = W.HANDLE; k.OpenThread.argtypes = [W.DWORD, W.BOOL, W.DWORD]
k.GetThreadDescription.argtypes = [W.HANDLE, C.POINTER(C.c_wchar_p)]; k.GetThreadTimes.argtypes = [W.HANDLE] + [C.c_void_p] * 4; k.QueryThreadCycleTime.argtypes = [W.HANDLE, C.c_void_p]
for n in ("Process32FirstW", "Process32NextW", "Thread32First", "Thread32Next"): getattr(k, n).argtypes = [W.HANDLE, C.c_void_p]
def todos(flag, T, first, nxt):
    s = k.CreateToolhelp32Snapshot(flag, 0); e = T(); e.n = C.sizeof(T); ok = getattr(k, first)(s, C.byref(e))
    while ok: yield e; ok = getattr(k, nxt)(s, C.byref(e))
pid = [e.pid for e in todos(2, PE, "Process32FirstW", "Process32NextW") if e.exe.lower() == sys.argv[1].lower()][0]; seg = float(sys.argv[2]) if len(sys.argv) > 2 else 5
def foto():
    r = {}
    for e in todos(4, TE, "Thread32First", "Thread32Next"):
        if e.pid != pid: continue
        h = k.OpenThread(0x1840 | 0x40, False, e.tid)
        if not h: continue
        c = C.c_ulonglong(); k.QueryThreadCycleTime(h, C.byref(c)); d = C.c_wchar_p(); k.GetThreadDescription(h, C.byref(d)); t = [C.c_ulonglong() for _ in range(4)]; k.GetThreadTimes(h, *[C.byref(x) for x in t]); r[e.tid] = (c.value, d.value or "?", (t[2].value + t[3].value) / 1e7)
    return r
a = foto(); time.sleep(seg); b = foto()
f = sorted(((v[0] - a.get(t, (0,))[0], v[1], v[2] - a.get(t, (0, 0, 0))[2]) for t, v in b.items()), reverse=True)
print(sys.argv[1], "hilos", len(b), "| Mciclos/s:", ", ".join(f"{n} {c / 1e6 / seg:.1f} ({s / seg * 100:.1f} %)" for c, n, s in f[:14]), flush=True)
