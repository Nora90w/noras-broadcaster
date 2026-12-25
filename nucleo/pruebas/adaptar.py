"""El directo baja sus kbps cuando el internet no alcanza y los recupera después. Con dos destinos, uno lento no afecta al otro.
Uso: DISPLAY=:91 python3 adaptar.py <nora-nucleo> <carpeta de resultados> <uno|dos|tarda|bajon|juntos> [puerto]
  tarda  el servidor demora 1,2 s en contestar al empezar, con 9 Mbps de subida: eso no baja los kbps
  bajon  dos destinos por el mismo internet, que cae a la sexta parte durante 4 s: no se pierde nada ni bajan los kbps
  juntos dos destinos por el mismo internet, que baja de verdad"""
import atexit, os, socket, subprocess, sys, threading, time
from motor import Motor
exe, out, que = sys.argv[1:4]
puerto = int(sys.argv[4]) if len(sys.argv) > 4 else 3900
out = os.path.abspath(os.path.join(out, "adaptar-" + que)); os.makedirs(out, exist_ok=True)
m = Motor(exe, ".", out + "/config"); m.wait("listo")
m("estado", estado={"fps": 30, "lienzos": [{"id": "h", "w": 640, "h": 360, "escena": "e"}], "transicion": {"tipo": "cut_transition", "ms": 0},
  "fuentes": [{"id": "c", "tipo": "color_source_v3", "nombre": "c", "ajustes": {"color": 0xFF3070A0, "width": 640, "height": 360}}],
  "escenas": [{"id": "e", "lienzo": "h", "elementos": [{"id": "1", "fuente": "c", "x": 0, "y": 0, "w": 640, "h": 360}]}]})
VIDEO = {"tipo": os.environ.get("CODIFICADOR", "obs_x264"), "ajustes": {"rate_control": "CBR", "bitrate": 6000, "preset": "veryfast" if "CODIFICADOR" not in os.environ else "p3", "keyint_sec": 2}}
ritmo = {}
def puente(n):
    """Un internet que deja pasar solo `ritmo` bits por segundo."""
    s = socket.create_server(("127.0.0.1", puerto + 10 + n)); s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 65536)
    a, _ = s.accept(); time.sleep(1.2 if que == "tarda" else 0); b = socket.create_connection(("127.0.0.1", puerto + n))
    def pasa(x, y, lento):
        try:
            while d := x.recv(16384):
                y.sendall(d)
                if lento and ritmo.get(n): time.sleep(len(d) * 8 / ritmo[n])
            y.shutdown(socket.SHUT_WR)
        except OSError: pass
    threading.Thread(target=pasa, args=(b, a, False), daemon=True).start(); pasa(a, b, True)
def datos(n): return next((s for e in reversed(m.events) if e["ev"] == "datos" for s in e["salidas"] if s["salida"] == f"d{n}"), {})
if que == "tarda": ritmo[0] = 9e6
hay = range(2 if que in ("dos", "bajon", "juntos") else 1)
for n in hay:
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-listen", "1", "-i", f"rtmp://127.0.0.1:{puerto + n}/live/k", "-c", "copy", f"{out}/{n}.mkv"], stdin=subprocess.DEVNULL); atexit.register(p.kill)
    threading.Thread(target=puente, args=(n,), daemon=True).start()
time.sleep(1)
for n in hay: m("iniciar", salida=f"d{n}", lienzo="h", url=f"rtmp://127.0.0.1:{puerto + 10 + n}/live", clave="k", video=VIDEO, sonido={"bitrate": 160}, espera=1)
for n in hay: m.wait("salida", lambda e: e["salida"] == f"d{n}" and e["estado"] == "activa")
def mirar(que, s):
    antes = [datos(n).get("perdidos", 0) for n in hay]; k = [[] for _ in hay]
    for _ in range(s):
        time.sleep(1)
        for n in hay: k[n].append(datos(n).get("kbps", 0))
    fin = [sum(x[-4:]) // 4 for x in k]; per = [datos(n).get("perdidos", 0) - a for n, a in zip(hay, antes)]
    print(f"{que}: kbps al final {fin}, cuadros perdidos {per}", flush=True); return fin, per
if que == "bajon":
    mirar("normal", 6); ritmo.update({0: 1e6, 1: 1e6}); time.sleep(4); ritmo.clear(); k, p = mirar("después de un bajón de 4 s", 15)
    avisos = [e for e in m.events if e["ev"] == "aviso"]
    for n in hay: m("detener", salida=f"d{n}"); m.wait("salida", lambda e: e["salida"] == f"d{n}" and e["estado"] == "detenida")
    print("cierre", m.close(), "avisos", len(avisos)); assert p == [0, 0] and min(k) > 5000 and not avisos; print("BIEN"); sys.exit()
if que == "tarda":
    k, p = mirar("al empezar", 12); avisos = [e for e in m.events if e["ev"] == "aviso"]
    m("detener", salida="d0"); m.wait("salida", lambda e: e["salida"] == "d0" and e["estado"] == "detenida"); print("cierre", m.close())
    assert not avisos and k[0] > 5000 and datos(0)["perdidos"] == 0; print("BIEN"); sys.exit()
mirar("normal", 6); ritmo.update({0: 3e6, 1: 3e6} if que == "juntos" else {0: 3e6})
(k1, _), (k2, p2) = mirar("lento, al empezar", 20), mirar("lento, ya adaptado", 12)
ritmo.clear(); k3, p3 = mirar("recuperado", 45)
avisos = [e["texto"] for e in m.events if e["ev"] == "aviso"]; print("avisos", avisos)
for n in hay: m("detener", salida=f"d{n}")
for n in hay: m.wait("salida", lambda e: e["salida"] == f"d{n}" and e["estado"] == "detenida")
print("cierre", m.close())
if que != "dos": assert sum(p2) == 0 and k3[0] > k2[0] * 1.2 and len(avisos) == 1
else: assert p2[1] == 0 and k2[1] > 5000 and not avisos
print("BIEN")
