"""Prueba de la app instalada, sin transmitir. python prueba_app.py <carpeta de trabajo>
Usa un estudio sin micrófono, cámara, destinos ni canales. El de la persona se guarda antes y se repone al final."""
import json, os, re, shutil, subprocess, sys, time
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
d["salida"]["motor"] = MOTOR; d["destinos"] = []; d["grabar"].update(carpeta=W + r"\grabado", formatos=["mkv", "mp4", "mov", "ts", "flv"], lienzos=["h", "v"], pistas=1); d["fps"] = 60
if QP: d["grabar"].update(calidad="alta", qp=QP)
elif os.environ.get("KBPS"): d["grabar"].update(calidad="kbps", bitrate=int(os.environ["KBPS"]))
else: d["grabar"]["calidad"] = "igual"
# Opciones de la 0.5.2: FPS=60000/1001, SONIDO=opus, CLIP=qp|kbps (repetición de 10 s).
if os.environ.get("FPS"): f, n = os.environ["FPS"].split("/"); d.update(fps=int(f), fps_den=int(n), fps_tipo="fraccion")
if os.environ.get("SONIDO"): d["grabar"].update(audio_tipo=os.environ["SONIDO"], audio=192)
CLIP = os.environ.get("CLIP")
if CLIP: d["repeticion"].update(segundos=10, mb=512, calidad={"qp": "alta", "kbps": "kbps"}[CLIP], qp=20, bitrate=20000, formatos=os.environ.get("FORMATOS", "mp4").split(",")); d.setdefault("macros", []).append({"id": "pruebaclip", "nombre": "PruebaClip", "pasos": [{"hace": "repeticion"}]})
for c in d["chat"]["canales"]: c["on"] = False; c["nombre"] = ""
json.dump(d, open(D + "/estudio.json", "w", encoding="utf-8"), ensure_ascii=False)
def ps(c): return subprocess.run(["powershell", "-NoProfile", "-Command", c], capture_output=True, text=True).stdout.strip()
def orden(*a): subprocess.Popen([EXE, *a]); print(time.strftime("%H:%M:%S"), "orden", *a, flush=True)
def gasto(que, s=8):
    c = "Get-Process nora-motor,nora-nucleo,noras-broadcaster -ea 0 | select Name,CPU,WorkingSet64 | ConvertTo-Json -Compress"
    a = json.loads(ps(c)); t = time.time(); time.sleep(s); b = json.loads(ps(c)); t = time.time() - t
    for x, y in zip(a, b): print(f"   {que}: {y['Name']} CPU {(y['CPU'] - x['CPU']) / t / os.cpu_count() * 100:.1f} %, RAM {y['WorkingSet64'] / 1048576:.0f} MB", flush=True)
    # Memoria de video y uso 3D de cada proceso de la app, y la tarjeta entera con su temperatura.
    print("   " + ps(r"""Get-Process nora-motor,nora-nucleo,noras-broadcaster -ea 0 | % { $i=$_.Id
$g=(Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUEngine -Filter "Name LIKE 'pid_${i}_%engtype_3D'" | measure UtilizationPercentage -Sum).Sum
$v=(Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUProcessMemory -Filter "Name LIKE 'pid_${i}_%'" | measure DedicatedUsage -Sum).Sum
"$($_.ProcessName) VRAM $([int]($v/1MB)) MB, 3D $([int]$g) %" }""").replace("\n", "\n   "), flush=True)
    print("   tarjeta (uso, codificador, C):", subprocess.run(["nvidia-smi", "--query-gpu=utilization.gpu,utilization.encoder,temperature.gpu", "--format=csv,noheader"], capture_output=True, text=True).stdout.strip(), flush=True)
# Segunda parte: solo abre, deja la ventana para probarla a mano y repone al cerrarse.
if len(sys.argv) > 3:
    subprocess.Popen(["explorer.exe", EXE]); time.sleep(10)
    while ps("Get-Process noras-broadcaster -ea 0 | select -exp Id"): time.sleep(2)
    open(D + "/estudio.json", "w", encoding="utf-8", newline="").write(suyo); print("estudio repuesto", flush=True); sys.exit()
try:
    app = subprocess.Popen([EXE]); print("abierta", flush=True); time.sleep(12)
    print("ventana:", ps("(Get-Process noras-broadcaster).MainWindowTitle"), flush=True)
    for i in range(12):
        print(MOTOR, subprocess.run(["nvidia-smi", "--query-gpu=utilization.gpu,clocks.gr,clocks.mem,pstate,power.draw,temperature.gpu", "--format=csv,noheader"], capture_output=True, text=True).stdout.strip(), flush=True); time.sleep(1.5)
finally:
    print(ps("Get-Process noras-broadcaster | % { $_.CloseMainWindow() }")); time.sleep(4)
    ps("Get-Process noras-broadcaster -ea 0 | Stop-Process"); time.sleep(1)
    open(D + "/estudio.json", "w", encoding="utf-8", newline="").write(suyo); print("estudio repuesto", flush=True)
    print("quedan:", ps("Get-Process nora-motor,nora-nucleo,noras-broadcaster -ea 0 | select Name"))
    print(open(D + "/registros/motor.txt", encoding="utf-8", errors="replace").read()[-1800:])
