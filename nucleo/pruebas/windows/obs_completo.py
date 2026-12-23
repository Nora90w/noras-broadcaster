"""Mide OBS Studio completo en una copia portátil, sin transmitir. python obs_completo.py <carpeta de la copia> <salida> <fps del juego>:<fps de grabación>|reposo ..."""
import ctypes as C_, ctypes.wintypes as W, json, os, subprocess, sys, time
import calor, ciclos
base, out = map(os.path.abspath, sys.argv[1:3]); aqui = os.path.dirname(os.path.abspath(__file__)); os.makedirs(out, exist_ok=True)
C = base + r"\config\obs-studio"; P = C + r"\basic\profiles\Prueba"; S = C + r"\basic\scenes"
for d in (P, S): os.makedirs(d, exist_ok=True)
class DD(C_.Structure): _fields_ = [("cb", W.DWORD), ("n", W.WCHAR * 32), ("s", W.WCHAR * 128), ("f", W.DWORD), ("id", W.WCHAR * 128), ("k", W.WCHAR * 128)]
def principal():
    i = 0; u = C_.windll.user32; d = DD(); d.cb = C_.sizeof(d)
    while u.EnumDisplayDevicesW(None, i, C_.byref(d), 0):
        if d.f & 4: m = DD(); m.cb = C_.sizeof(m); u.EnumDisplayDevicesW(d.n, 0, C_.byref(m), 1); return m.id
        i += 1
def pon(f, t): open(f, "w", encoding="utf-8").write(t)
ini = "[General]\nFirstRun=true\nLastVersion=553648131\nInfoIncrement=99\nEnableAutoUpdates=false\nPre31Migrated=true\n[Basic]\nProfile=Prueba\nProfileDir=Prueba\nSceneCollection=Prueba\nSceneCollectionFile=Prueba\nConfigOnNewProfile=false\n"
pon(C + r"\global.ini", ini); pon(C + r"\user.ini", ini); pon(base + r"\portable_mode.txt", "")
pon(P + r"\recordEncoder.json", json.dumps({"rate_control": "CQP", "cqp": 20, "preset": os.environ.get("AJUSTE", "p2"), "bf": 2, "keyint_sec": 0}))
juego = {"id": "game_capture", "versioned_id": "game_capture", "name": "Juego", "uuid": "11111111-1111-1111-1111-111111111111", "settings": {"capture_mode": "window", "window": "Juego de prueba de Nora:JuegoDeNora:juego5.exe"}, "enabled": True, "mixers": 0, "volume": 1.0}
pantalla = {"id": "monitor_capture", "versioned_id": "monitor_capture", "name": "Pantalla", "uuid": "33333333-3333-3333-3333-333333333333", "settings": {"method": 1, "monitor_id": principal()}, "enabled": True, "mixers": 0, "volume": 1.0}
def coleccion(f):
    e = {"id": "scene", "versioned_id": "scene", "name": "Escena", "uuid": "22222222-2222-2222-2222-222222222222", "enabled": True, "mixers": 0, "volume": 1.0,
         "settings": {"id_counter": 1, "custom_size": False, "items": [{"name": f["name"], "source_uuid": f["uuid"], "visible": True, "locked": False, "rot": 0.0, "pos": {"x": 0.0, "y": 0.0}, "scale": {"x": 1.0, "y": 1.0}, "align": 5, "bounds_type": 1, "bounds_align": 0, "bounds": {"x": 1920.0, "y": 1080.0}, "crop_left": 0, "crop_top": 0, "crop_right": 0, "crop_bottom": 0, "id": 1, "group_item_backup": False, "scale_filter": "disable", "blend_type": "normal", "blend_method": "default"}]}}
    pon(S + r"\Prueba.json", json.dumps({"name": "Prueba", "current_scene": "Escena", "current_program_scene": "Escena", "scene_order": [{"name": "Escena"}], "sources": [f, e], "groups": [], "transitions": [], "current_transition": "Corte", "transition_duration": 300}))
def ps(c): return subprocess.run(["powershell", "-NoProfile", "-Command", c], capture_output=True, text=True).stdout.strip()
CONSULTA = r"""$ids=@(RAIZ); $all=Get-CimInstance Win32_Process | select ProcessId,ParentProcessId; do { $n=$ids.Count; $ids+=@($all | ? { $ids -contains $_.ParentProcessId -and $ids -notcontains $_.ProcessId } | % ProcessId) } while ($ids.Count -gt $n)
$gpu=Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUEngine -Filter "Name LIKE '%engtype_3D'"; $mem=Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUProcessMemory
$r=@(0,0,0,0,0,0); Get-CimInstance Win32_PerfRawData_PerfProc_Process | ? { $ids -contains $_.IDProcess } | % { $i=$_.IDProcess; $r[0]+=$_.WorkingSetPrivate/1MB; $r[1]+=$_.WorkingSet/1MB; $r[2]+=(Get-Process -Id $i).CPU; $r[3]+=($mem | ? Name -like "pid_${i}_*" | measure DedicatedUsage -Sum).Sum/1MB; $r[4]+=($gpu | ? Name -like "pid_${i}_*" | measure UtilizationPercentage -Sum).Sum; $r[5]++ }; $r -join '|' """
def mide(pid):
    lee = lambda: [float(x) for x in ps(CONSULTA.replace("RAIZ", str(pid))).replace(",", ".").split("|")]
    a = lee(); t = time.time(); time.sleep(3); b = lee(); t = time.time() - t
    n = subprocess.run(["nvidia-smi", "--query-gpu=utilization.gpu,utilization.encoder,power.draw,temperature.gpu,clocks.gr", "--format=csv,noheader"], capture_output=True, text=True).stdout.strip()
    return f"privada {b[0]:.0f} MB, total {b[1]:.0f} MB, CPU {(b[2] - a[2]) / t / os.cpu_count() * 100:.2f} %, VRAM {b[3]:.0f} MB, 3D {b[4]:.0f} % ({b[5]:.0f} procesos), tarjeta {n}, CPU por ciclos {ciclos.cpu({'obs64'})}"
for par in sys.argv[3:]:
    calor.espera(); reposo = par == "reposo"; escritorio = par in ("reposo", "escritorio"); tope, fps = (0, 60) if escritorio else map(int, par.split(":"))
    coleccion(pantalla if escritorio else juego)
    pon(P + r"\basic.ini", f"[General]\nName=Prueba\n[Output]\nMode=Advanced\n[AdvOut]\nRecType=Standard\nRecFilePath={out.replace(chr(92), '/')}\nRecFormat2=mkv\nRecEncoder=obs_nvenc_h264_tex\nRecTracks=1\nEncoder=obs_nvenc_h264_tex\n[Video]\nBaseCX=1920\nBaseCY=1080\nOutputCX=1920\nOutputCY=1080\nFPSType=1\nFPSInt={fps}\n[Audio]\nSampleRate=48000\n")
    antes = set(os.listdir(out)); j = None
    if not escritorio: j = subprocess.Popen([aqui + "/juego5.exe", "34", "60", "0", out + "/juego.txt", "2", "0", f"{1000 / tope:.4f}"], stdout=subprocess.PIPE, text=True); calor.abiertos.append(j)
    o = subprocess.Popen([base + r"\bin\64bit\obs64.exe", "--portable", "--multi", "--only-bundled-plugins", "--disable-updater", "--disable-shutdown-check", "--disable-missing-files-check", "--collection", "Prueba", "--profile", "Prueba"] + ([] if reposo else ["--startrecording"]) + (["--minimize-to-tray"] if os.environ.get("OCULTO") else []), cwd=base + r"\bin\64bit"); calor.abiertos.append(o)
    try: time.sleep(15); print(par, mide(o.pid), flush=True)
    except BaseException: o.terminate(); raise
    if j: print("   ", (j.communicate(timeout=40)[0] or "")[:70].strip(), flush=True)
    o.terminate(); o.wait(10); calor.abiertos.clear(); time.sleep(1)
    for x in set(os.listdir(out)) - antes:
        if x.endswith(".mkv"): os.replace(f"{out}/{x}", f"{out}/obscompleto-{par.replace(':', '-')}.mkv")
    r = sorted(os.listdir(C + r"\logs"))[-1]; print("   ", [l.strip()[13:] for l in open(C + r"\logs" + "\\" + r, encoding="utf-8", errors="replace") if any(k in l for k in ("lagged", "skipped", "[game-capture", "monitor-capture", "monitor:", "Recording", "not found"))][-6:], flush=True)
print("FIN", f"máximo {calor.maximo:.0f} °C")
