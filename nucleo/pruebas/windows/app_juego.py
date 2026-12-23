"""Consumo de la app entera mientras graba el juego de prueba. python app_juego.py <carpeta de trabajo> propio|obs <fps del juego>:<fps de grabación>...
Usa un estudio sin micrófono, cámara, destinos ni canales. El de la persona se guarda antes y se repone al final."""
import calor, ciclos, json, os, re, shutil, subprocess, sys, time
W = os.path.abspath(sys.argv[1]); os.makedirs(W + "/grabado", exist_ok=True)
D = os.path.expandvars(r"%APPDATA%\app.norasbroadcaster"); EXE = os.path.expandvars(r"%LOCALAPPDATA%\Nora's Broadcaster\noras-broadcaster.exe")
FF = os.path.join(os.path.dirname(EXE), "motor", "bin", "64bit", "ffmpeg.exe")
MOTOR = sys.argv[2]
if subprocess.run(["powershell", "-NoProfile", "-Command", "Get-Process noras-broadcaster,nora-motor,nora-nucleo -ea 0 | select -exp Id"], capture_output=True, text=True).stdout.strip(): sys.exit("La app está abierta: no sigo.")
# Su estudio de este momento, tal cual, byte por byte.
suyo = open(D + "/estudio.json", encoding="utf-8", newline="").read(); open(W + "/estudio-suyo.json", "w", encoding="utf-8", newline="").write(suyo)
QP = int(os.environ.get("QP", "0"))
shutil.rmtree(W + "/grabado", ignore_errors=True); os.makedirs(W + "/grabado")
d = json.loads(suyo)
fuera = {f["id"] for f in d["fuentes"] if f["tipo"] in ("dshow_input", "wasapi_input_capture", "web", "game_capture")}
d["fuentes"] = [f for f in d["fuentes"] if f["id"] not in fuera]
for e in d["escenas"]:
    e["elementos"] = [x for x in e["elementos"] if x["fuente"] not in fuera]
    for x in e["elementos"]:
        if x["fuente"] == "pantalla": x["on"] = True
d["salida"]["motor"] = MOTOR; d["destinos"] = []; d["grabar"].update(carpeta=W + r"\grabado", formatos=["mkv"], lienzos=["h"], pistas=1); d["fps"] = 60
if QP: d["grabar"].update(calidad="alta", qp=QP)
elif os.environ.get("KBPS"): d["grabar"].update(calidad="kbps", bitrate=int(os.environ["KBPS"]))
else: d["grabar"]["calidad"] = "igual"
# Opciones de la 0.5.2: FPS=60000/1001, SONIDO=opus, CLIP=qp|kbps (repetición de 10 s).
if os.environ.get("FPS"): f, n = os.environ["FPS"].split("/"); d.update(fps=int(f), fps_den=int(n), fps_tipo="fraccion")
if os.environ.get("SONIDO"): d["grabar"].update(audio_tipo=os.environ["SONIDO"], audio=192)
CLIP = os.environ.get("CLIP")
if CLIP: d["repeticion"].update(segundos=10, mb=512, calidad={"qp": "alta", "kbps": "kbps"}[CLIP], qp=20, bitrate=20000, formatos=os.environ.get("FORMATOS", "mp4").split(",")); d.setdefault("macros", []).append({"id": "pruebaclip", "nombre": "PruebaClip", "pasos": [{"hace": "repeticion"}]})
for c in d["chat"]["canales"]: c["on"] = False; c["nombre"] = ""
d.setdefault("interfaz", {})["seguir_oculto"] = True
def fps_de(n):
    d.update(fps=n, fps_den=1, fps_tipo="entero")
    json.dump(d, open(D + "/estudio.json", "w", encoding="utf-8"), ensure_ascii=False)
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
    print("    CPU por ciclos:", ciclos.cpu({"noras-broadcaster"}), flush=True)
def juego_a(tope):
    j = subprocess.Popen([os.path.dirname(os.path.abspath(__file__)) + "/juego5.exe", "52", "60", "0", W + "/juego.txt", "2", "0", f"{1000 / tope:.4f}"], stdout=subprocess.PIPE, text=True); calor.abiertos.append(j); return j
def repone():
    ps("Get-Process noras-broadcaster -ea 0 | Stop-Process"); time.sleep(1.5)
    open(D + "/estudio.json", "w", encoding="utf-8", newline="").write(suyo); print("estudio repuesto; quedan:", ps("Get-Process nora-motor,nora-nucleo,noras-broadcaster -ea 0 | select Name"), "FIN", f"máximo {calor.maximo:.0f} °C", flush=True)
calor.antes_de_salir.append(repone)
try:
    for par in sys.argv[3:]:
        nada = par == "escritorio"; tope, n = (0, 60) if nada else map(int, par.split(":")); calor.espera(); fps_de(n); antes = set(os.listdir(W + "/grabado"))
        app = subprocess.Popen([EXE]); time.sleep(10); j = None if nada else juego_a(tope); time.sleep(3)
        if nada: gasto("en reposo, ventana abierta")
        orden("--grabar"); time.sleep(8); gasto(f"{par} ventana abierta, detrás del juego")
        ps("(Get-Process noras-broadcaster).CloseMainWindow()"); time.sleep(5); gasto(f"{par} ventana cerrada"); orden("--grabar"); time.sleep(3)
        if nada: time.sleep(4); gasto("en reposo, ventana cerrada")
        else: print("   ", (j.communicate(timeout=60)[0] or "")[:90].strip(), flush=True); calor.abiertos.clear()
        ps("Get-Process noras-broadcaster -ea 0 | Stop-Process"); time.sleep(2)
        for x in set(os.listdir(W + "/grabado")) - antes: os.replace(f"{W}/grabado/{x}", f"{W}/app-{tope}-{n}.mkv")
finally: repone()
