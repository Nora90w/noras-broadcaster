"""Pausa de 4 s con varios formatos a la vez: cada archivo debe durar unos 8 s.
Uso: DISPLAY=:91 python3 pausa.py <motor> <raíz> <cuántos formatos> <nombre>"""
import sys,time,subprocess,os
from motor import Motor
exe,root,n,tag=sys.argv[1],sys.argv[2],int(sys.argv[3]),sys.argv[4]; out="/tmp/pz-"+tag; os.makedirs(out,exist_ok=True)
m=Motor(exe,root,out+"/c"); m.wait("listo",limit=30)
m("estado",estado={"fps":30,"lienzos":[{"id":"h","w":640,"h":360,"escena":"e"}],"fuentes":[{"id":"c","tipo":"color_source_v3" if "motor" in exe else "color_source_v3","nombre":"c","ajustes":{"color":4278190335,"width":640,"height":360}}],"escenas":[{"id":"e","lienzo":"h","elementos":[{"id":"c","fuente":"c","x":0,"y":0,"w":640,"h":360}]}],"transicion":{"tipo":"cut_transition","ms":0}})
F=["mkv","mp4","mov","ts","flv"][:n]
for f in F: m("iniciar",salida=f,lienzo="h",clase="archivo",archivo=f"{out}/{f}.{f}",video={"tipo":"obs_x264","ajustes":{"bitrate":1000,"preset":"ultrafast"}},sonido={"bitrate":96})
time.sleep(4)
for f in F:
    try: m("pausar",salida=f,si=True)
    except Exception as x: print(f,"pausar",x)
time.sleep(4)
for f in F:
    try: m("pausar",salida=f,si=False)
    except Exception as x: print(f,"seguir",x)
time.sleep(4)
for f in F: m("detener",salida=f)
time.sleep(2); print([ (e["salida"],e["estado"]) for e in m.events if e["ev"]=="salida"][-12:]); m.close()
for f in F: print(tag,f,subprocess.run(["ffprobe","-v","error","-show_entries","format=duration","-of","csv=p=0",f"{out}/{f}.{f}"],capture_output=True,text=True).stdout.strip())
