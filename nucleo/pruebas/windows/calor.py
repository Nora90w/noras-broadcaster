"""Vigila la temperatura mientras se prueba. Si la gráfica llega al tope, cierra lo que esta prueba abrió y termina."""
import os, subprocess, threading, time
TOPE = float(os.environ.get("TOPE_GRADOS", "80")); maximo = 0; abiertos = []; antes_de_salir = []
def grados():
    r = subprocess.run(["nvidia-smi", "--query-gpu=temperature.gpu", "--format=csv,noheader,nounits"], capture_output=True, text=True, creationflags=0x08000000).stdout
    return float(r.split()[0])
def vigila():
    global maximo
    while True:
        t = grados(); maximo = max(maximo, t)
        if t >= TOPE:
            print(f"CALOR: {t:.0f} °C, se corta la prueba", flush=True)
            for p in abiertos:
                if p.poll() is None: p.terminate()
            for f in antes_de_salir: f()
            os._exit(3)
        time.sleep(1)
def espera(meta=60, limite=60):
    """Antes de otra tanda, deja bajar la temperatura."""
    fin = time.time() + limite
    while grados() > meta and time.time() < fin: time.sleep(2)
threading.Thread(target=vigila, daemon=True).start()
