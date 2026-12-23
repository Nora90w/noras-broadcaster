"""Envío propio frente al de OBS: mismos datos, sonido a tiempo, servidores que rechazan, red lenta y RTMPS.
Uso: DISPLAY=:91 python3 envio.py <nora-motor> <raíz de libobs> <carpeta de resultados> <prueba> [puerto]
  iguales  dos destinos propios, uno de OBS y una grabación: mismos paquetes y misma separación de imagen y sonido
  fallas   puerto cerrado, dirección mala, servidor que rechaza, y certificado que no es de confianza
  lenta    la red baja a 2 Mb/s durante 12 s y se recupera
  larga    40 s contra nginx-rtmp, que corta a quien no responde, por RTMP y RTMPS (con el certificado instalado)
fallas y larga piden nginx con RTMP en 3750 (aplicaciones «live» y «no») y TLS en 3751."""
import atexit, json, os, socket, subprocess, sys, threading, time
from motor import Motor

exe, root, out, que = sys.argv[1:5]
puerto = int(sys.argv[5]) if len(sys.argv) > 5 else 3800
out = os.path.abspath(os.path.join(out, "envio-" + que)); os.makedirs(out, exist_ok=True)
m = Motor(exe, root, out + "/config"); m.wait("listo")
W, H, FPS = map(int, os.environ.get("TAMANO", "640,360,30").split(","))
m("estado", estado={"fps": FPS, "lienzos": [{"id": "h", "w": W, "h": H, "escena": "e"}], "transicion": {"tipo": "cut_transition", "ms": 0},
  "fuentes": [{"id": "c", "tipo": "color_source_v3", "nombre": "c", "ajustes": {"color": 0xFF3070A0, "width": W, "height": H}}],
  "escenas": [{"id": "e", "lienzo": "h", "elementos": [{"id": "1", "fuente": "c", "x": 0, "y": 0, "w": W, "h": H}]}]})
VIDEO = {"tipo": "obs_x264", "ajustes": {"rate_control": "CBR", "bitrate": 6000, "preset": "veryfast", "keyint_sec": 2}}  # con cuadros B
if os.environ.get("CODIFICADOR", "obs_x264") != "obs_x264": VIDEO = {"tipo": os.environ["CODIFICADOR"], "ajustes": {"rate_control": "CBR", "bitrate": 6000, "preset": "p3", "keyint_sec": 2, "bf": 2}}
def empezar(id, url, envio="propio", clave="k", **k):
    m("iniciar", salida=id, lienzo="h", url=url, clave=clave, video=VIDEO, sonido={"bitrate": 160}, espera=1, envio=envio, **k)
def estados(id): return [e for e in m.events if e["ev"] == "salida" and e["salida"] == id]
def hasta(id, estado, limite=20): return m.wait("salida", lambda e: e["salida"] == id and e["estado"] == estado, limite)
def datos(id): return next((s for e in reversed(m.events) if e["ev"] == "datos" for s in e["salidas"] if s["salida"] == id), {})
def recibir(n, archivo):
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-listen", "1", "-i", f"rtmp://127.0.0.1:{puerto + n}/live/k", "-c", "copy", archivo], stdin=subprocess.DEVNULL)
    atexit.register(p.kill); return p
def paquetes(archivo):
    r = json.loads(subprocess.run(["ffprobe", "-v", "error", "-show_packets", "-show_data_hash", "md5", "-of", "json", archivo], capture_output=True, text=True).stdout)["packets"]
    return {t: [(p["data_hash"], float(p["pts_time"])) for p in r if p["codec_type"] == t] for t in ("video", "audio")}

if que == "iguales":
    ps = [recibir(n, f"{out}/{n}.mkv") for n in range(3)]; time.sleep(1.5)
    m("iniciar", salida="g", lienzo="h", clase="grabar", archivo=out + "/g.mkv", video=VIDEO, sonido={"bitrate": 160})
    empezar("p0", f"rtmp://127.0.0.1:{puerto}/live"); empezar("o", f"rtmp://127.0.0.1:{puerto + 1}/live", "obs")
    time.sleep(3); empezar("p1", f"rtmp://127.0.0.1:{puerto + 2}/live", retraso=5)
    hasta("p1", "activa"); time.sleep(9)
    m("detener", salida="p0"); time.sleep(4)  # p1 pasa a llenar la cola: no debe perder nada
    for s in ("o", "p1", "g"): m("detener", salida=s)
    for s in ("p0", "o", "p1", "g"): hasta(s, "detenida")
    for p in ps: p.wait(10)
    todo = {n: paquetes(f"{out}/{a}.mkv") for n, a in (("propio", 0), ("OBS", 1), ("propio con 5 s", 2), ("grabación", "g"))}
    ref = todo["grabación"]
    for n, d in todo.items():
        desfase = {}
        for t in ("video", "audio"):
            # La imagen quieta y el silencio repiten paquetes: se busca el punto donde calzan todos seguidos.
            a, b = [h for h, _ in d[t]], [h for h, _ in ref[t]]
            iguales = lambda k: sum(x == y for x, y in zip(a[max(0, -k):], b[max(0, k):]))
            corre = max(sorted(range(-60, len(b)), key=abs), key=iguales); n_ig = iguales(corre)
            v = [(ref[t][i + corre], s) for i, (h, s) in enumerate(d[t]) if 0 <= i + corre < len(b) and ref[t][i + corre][0] == h]
            desfase[t] = sum(s - r[1] for r, s in v) / len(v)
            print(f"{n}: {t} {len(a)} paquetes, {n_ig} iguales a la grabación y en el mismo orden")
            assert len(a) - n_ig <= 5
        sep = (desfase["audio"] - desfase["video"]) * 1000
        print(f"{n}: el sonido se separa {sep:.1f} ms de la grabación")
elif que == "fallas":
    for id, url, dice in (("cerrado", "rtmp://127.0.0.1:9/live", "conectar"), ("mala", "rtmp://", "dirección"), ("no", "rtmp://127.0.0.1:3750/no", "rechazó"), ("tls", "rtmps://127.0.0.1:3751/live", "conectar")):
        t = time.time(); empezar(id, url); e = hasta(id, "detenida"); print(f"{id}: {e['error']} ({e.get('detalle')}) en {time.time() - t:.1f} s")
        assert dice in e["error"]
    t = time.time(); empezar("espera", "rtmp://127.0.0.1:9/live", retraso=60); e = hasta("espera", "detenida"); print(f"con 60 s de retraso avisa en {time.time() - t:.1f} s: {e['error']}")
    m.events[:] = [e for e in m.events if not e.get("error")]
elif que == "lenta":
    ritmo = [None]
    def puente():
        s = socket.create_server(("127.0.0.1", puerto + 5)); a, _ = s.accept(); a.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 65536); b = socket.create_connection(("127.0.0.1", puerto))
        def pasa(x, y, lento):
            while d := x.recv(16384):
                y.sendall(d)
                if lento and ritmo[0]: time.sleep(len(d) * 8 / ritmo[0])
            y.shutdown(socket.SHUT_WR)
        threading.Thread(target=pasa, args=(b, a, False), daemon=True).start(); pasa(a, b, True)
    p = recibir(0, out + "/l.mkv"); time.sleep(1); threading.Thread(target=puente, daemon=True).start(); time.sleep(0.3)
    empezar("l", f"rtmp://127.0.0.1:{puerto + 5}/live"); hasta("l", "activa"); time.sleep(6)
    ritmo[0] = 2e6; time.sleep(12); peor = datos("l"); ritmo[0] = None; time.sleep(6); luego = datos("l"); time.sleep(4); fin = datos("l")
    m("detener", salida="l"); hasta("l", "detenida"); p.wait(10); d = paquetes(out + "/l.mkv")
    huecos = lambda v: max(b[1] - a[1] for a, b in zip(v, v[1:]))
    print("durante", peor, "\ndespués", luego, "\nfinal", fin); print(f"mayor hueco: video {huecos(sorted(d['video'], key=lambda x: x[1])):.2f} s, sonido {huecos(d['audio']):.2f} s", [e["estado"] for e in estados("l")])
    assert peor["perdidos"] > 0 and fin["perdidos"] == luego["perdidos"] and fin["congestion"] < 0.2 and huecos(d["audio"]) < 0.1
elif que == "larga":
    empezar("a", "rtmp://127.0.0.1:3750/live", clave="uno"); empezar("b", "rtmps://localhost:3751/live", clave="dos"); hasta("a", "activa"); hasta("b", "activa"); time.sleep(40)
    for s in "ab": print(s, datos(s), [e["estado"] for e in estados(s)]); assert [e["estado"] for e in estados(s)] == ["conectando", "activa"]; m("detener", salida=s); hasta(s, "detenida")
errores = [e for e in m.events if e.get("error")]
print("errores", errores, "cierre", m.close())
assert not errores
