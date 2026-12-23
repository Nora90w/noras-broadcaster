"""RAM de la app instalada con sus adornos web, según cómo se abra el navegador escondido. No graba ni transmite.
python ram_web.py <carpeta de trabajo>. Quita cámara, micrófono, captura de juego, destinos y canales; al final repone el estudio."""
import json, os, subprocess, sys, time
W = os.path.abspath(sys.argv[1]); os.makedirs(W + "/grabado", exist_ok=True)
D = os.path.expandvars(r"%APPDATA%\app.norasbroadcaster"); EXE = os.path.expandvars(r"%LOCALAPPDATA%\Nora's Broadcaster\noras-broadcaster.exe")
FF = os.path.join(os.path.dirname(EXE), "motor", "bin", "64bit", "ffmpeg.exe")
if subprocess.run(["powershell", "-NoProfile", "-Command", "Get-Process noras-broadcaster,nora-motor,nora-nucleo -ea 0 | select -exp Id"], capture_output=True, text=True).stdout.strip(): sys.exit("La app está abierta: no sigo.")
# Su estudio de este momento, tal cual, byte por byte.
suyo = open(D + "/estudio.json", encoding="utf-8", newline="").read(); open(W + "/estudio-suyo.json", "w", encoding="utf-8", newline="").write(suyo)
d = json.loads(suyo)
def estudio(web):
    d = json.loads(suyo)
    fuera = {f["id"] for f in d["fuentes"] if f["tipo"] in ("dshow_input", "wasapi_input_capture", "game_capture") or (f["tipo"] == "web" and not web)}
    d["fuentes"] = [f for f in d["fuentes"] if f["id"] not in fuera]
    for e in d["escenas"]: e["elementos"] = [x for x in e["elementos"] if x["fuente"] not in fuera]
    d["destinos"] = []
    for c in d["chat"]["canales"]: c["on"] = False; c["nombre"] = ""
    json.dump(d, open(D + "/estudio.json", "w", encoding="utf-8"), ensure_ascii=False)
    return sum(f["tipo"] == "web" for f in d["fuentes"])
def ps(c): return subprocess.run(["powershell", "-NoProfile", "-Command", c], capture_output=True, text=True).stdout.strip()
def orden(*a): subprocess.Popen([EXE, *a]); print(time.strftime("%H:%M:%S"), "orden", *a, flush=True)

CONSULTA = r"""$r=Get-Process noras-broadcaster | select -First 1 -exp Id
$all=Get-CimInstance Win32_Process | select ProcessId,ParentProcessId,Name; $ids=@($r); do { $n=$ids.Count; $ids+=@($all | ? { $ids -contains $_.ParentProcessId -and $ids -notcontains $_.ProcessId } | % ProcessId) } while ($ids.Count -gt $n)
$perf=Get-CimInstance Win32_PerfRawData_PerfProc_Process | ? { $ids -contains $_.IDProcess }
$gpu=Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUEngine -Filter "Name LIKE '%engtype_3D'"; $mem=Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUProcessMemory
$perf | % { $i=$_.IDProcess; $p=Get-Process -Id $i; "$($_.Name -replace '#.*')|$($_.WorkingSetPrivate/1MB)|$($_.WorkingSet/1MB)|$($p.CPU)|$(($mem | ? Name -like "pid_${i}_*" | measure DedicatedUsage -Sum).Sum/1MB)|$(($gpu | ? Name -like "pid_${i}_*" | measure UtilizationPercentage -Sum).Sum)" }"""
def lee():
    d = {}
    for l in ps(CONSULTA).replace(",", ".").splitlines():
        a = l.split("|"); v = d.setdefault(a[0], [0] * 6)
        for i, x in enumerate(a[1:]): v[i] += float(x or 0)
        v[5] += 1
    return d
def gasto(que):
    a = lee(); t = time.time(); time.sleep(4); b = lee(); t = time.time() - t
    f = lambda n, v, c: f"{n}: privada {v[0]:.0f} MB, total {v[1]:.0f} MB, CPU {c / t / os.cpu_count() * 100:.2f} %, VRAM {v[3]:.0f} MB, 3D {v[4]:.0f} % ({v[5]} procesos)"
    print("==", que, "|", subprocess.run(["nvidia-smi", "--query-gpu=utilization.gpu,utilization.encoder,power.draw,temperature.gpu,clocks.gr", "--format=csv,noheader"], capture_output=True, text=True).stdout.strip(), flush=True)
    for n, v in b.items(): print("   ", f(n, v, v[2] - a.get(n, v)[2]), flush=True)
    print("   ", f("TODO", [sum(x[i] for x in b.values()) for i in range(6)], sum(v[2] - a.get(n, v)[2] for n, v in b.items())), flush=True)
def temp(): return float(subprocess.run(["nvidia-smi", "--query-gpu=temperature.gpu", "--format=csv,noheader"], capture_output=True, text=True).stdout.strip() or 0)
CASOS = [("sin web", None), ("web como hoy", ""), ("sin tarjeta", "--disable-gpu"), ("tarjeta en el mismo proceso", "--in-process-gpu"), ("tarjeta de bajo consumo", "--force_low_power_gpu"),
    ("sin tarjeta y poco proceso", "--disable-gpu --renderer-process-limit=1 --disable-background-networking --disable-extensions --disable-component-update"), ("web como hoy, otra vez", "")]
try:
    for nombre, op in CASOS:
        if temp() >= 80: print("Demasiado calor: paro."); break
        n = estudio(op is not None)
        app = subprocess.Popen([EXE], env={**os.environ, "NORA_WEB": op or ""}); time.sleep(16); gasto(f"{nombre} ({n} webs)")
        ps(f"Stop-Process -Id {app.pid}"); time.sleep(3)
finally:
    ps("Get-Process noras-broadcaster -ea 0 | Stop-Process"); time.sleep(1.5)
    open(D + "/estudio.json", "w", encoding="utf-8", newline="").write(suyo); print("estudio repuesto; quedan:", ps("Get-Process nora-motor,nora-nucleo,noras-broadcaster,nora-ventana -ea 0 | select Name"), flush=True)
