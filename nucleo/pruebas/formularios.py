"""Compara los tipos y formularios del motor propio con los de OBS, guardados en un archivo.
Uso: python3 formularios.py <nora-nucleo> <raíz> <referencia.json> <carpeta>"""
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../motor/pruebas"))
from motor import Motor
exe, raiz, ref, out = sys.argv[1:5]; R = json.load(open(ref, encoding="utf-8")); os.makedirs(out, exist_ok=True)
m = Motor(exe, raiz, out + "/config"); m.wait("listo"); T = m("tipos"); mal = 0
def plano(c):
    for x in c: yield x; yield from plano(x.get("campos", []))
for g in ("fuentes", "filtros", "transiciones", "codificadores"):
    a, b = [x["tipo"] for x in T[g]], [x["tipo"] for x in R["tipos"][g]]
    print(g, "faltan", [x for x in b if x not in a], "sobran", [x for x in a if x not in b])
    for t in a:
        o = R["opciones"].get(f"{g}/{t}")
        if not o or "campos" not in o: continue
        r = m("opciones", tipo=t, ajustes={}, codificador=g == "codificadores")
        P, O = ({x["clave"]: x for x in plano(z["campos"])} for z in (r, o)); d = []
        if [*P] != [*O]: d.append(f"campos: faltan {[x for x in O if x not in P]} sobran {[x for x in P if x not in O]}" if {*P} != {*O} else "orden distinto")
        for k in P:
            if k in O:
                for q in {*P[k], *O[k]} - {"campos", "de"}:
                    if P[k].get(q) != O[k].get(q): d.append(f"{k}.{q}: {P[k].get(q)!r} por {O[k].get(q)!r}")
                if (x := [v.get("v") for v in P[k].get("de", [])]) != (y := [v.get("v") for v in O[k].get("de", [])]) and "device" not in k and k not in ("window", "monitor_id", "face"): d.append(f"{k}.de: {x} por {y}"[:200])
        V = {k: (r["valores"].get(k), v) for k, v in o["valores"].items() if r["valores"].get(k) != v and not isinstance(v, dict)}
        if V: d.append(f"valores: {V}"[:300])
        mal += bool(d)
        if d: print("MAL ", g, t, *d, sep="\n     ")
m.close(); print("TODO BIEN" if not mal else f"DISTINTOS {mal}")
