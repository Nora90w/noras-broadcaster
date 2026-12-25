# Hace src/nucleo/frecuentes.json: las palabras más usadas de cada idioma, de la más usada a la menos.
# Datos de wordfreq (https://github.com/rspeer/wordfreq), CC BY-SA 4.0. Uso: pip install wordfreq; python3 docs/frecuentes.py
# El español lleva más porque es el idioma de casi todos los que usan la app: así se lee menos veces en otro idioma por error.
import json, re
from wordfreq import top_n_list, zipf_frequency
CUANTAS = {'es': 5000}
IDIOMAS = 'es en pt fr de it pl tr id nl'.split()
# Las listas traen palabras de otros idiomas («love» sale en la de español): fuera las que en otro se usan 10 veces más.
ajena = lambda p, l: any(zipf_frequency(p, o) - zipf_frequency(p, l) > 1 for o in IDIOMAS if o != l)
salida = {}
for l in IDIOMAS:
    n = CUANTAS.get(l, 2000)
    salida[l] = ' '.join([p for p in top_n_list(l, n * 3) if re.fullmatch(r"[a-zß-ɏ]+(?:'[a-zß-ɏ]+)*", p) and not ajena(p, l)][:n])
with open('src/nucleo/frecuentes.json', 'w', encoding='utf8', newline='\n') as f:
    json.dump(salida, f, ensure_ascii=False, indent=0)
