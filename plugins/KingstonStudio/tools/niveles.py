#!/usr/bin/env python3
"""medidas.json (de 'niveles medir') -> volumenes.json, con el papel de cada canal en la mezcla"""
import json, math, os, sys
RID = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'riddims')
m = json.load(open(sys.argv[1])); out = {}
PK = {1: -6, 2: -5, 3: -15, 4: -11.5, 5: -15, 6: -12.5, 7: -8.5, 8: -15}      # la bateria y el bajo mandan: en los discos el resto va de 8 a 14 dB por debajo
RM = {9: -17, 10: -24, 11: -19.5, 12: -25, 13: -19.5, 14: -19, 15: -20.5, 16: -28}
def vol(level, db): return round(min(.98, max(.12, .7 * math.sqrt(10 ** (db / 20) / level))), 3) if level > 1e-5 else .7
for f, ch in m.items():
    if f == 'presets': out[f] = {n: vol(v[1], -17) for n, v in ch.items()}
    else:
        # el canal 10 lleva un grave o, si no, una guitarra o un piano mas; los instrumentos que cantan van delante de los que acompanan
        names = [c['name'] for c in json.load(open(os.path.join(RID, f)))['channels']]; rm = dict(RM)
        for i in range(9, 16):
            n = names[i]
            if any(w in n for w in ('Saxo', 'Trompeta', 'Trombon', 'Flauta', 'Clarinete')): rm[i + 1] = -18.5
            elif 'Guitarra' in n: rm[i + 1] = -21.5 if i != 10 else -19.5
            elif 'Piano' in n: rm[i + 1] = -21.5 if i != 10 else -19.5
            elif 'Cuerdas Reales' == n: rm[i + 1] = -29
            elif i == 9: rm[10] = -25
        out[f] = {c: vol(v[0], PK[int(c)]) if int(c) <= 8 else vol(v[1], rm[int(c)]) for c, v in ch.items() if v[1] > 1e-5}
        out[f]['1'] = min(out[f]['1'], vol(ch['1'][1], -15))      # un bombo largo pesa mas que lo que marca su pico
json.dump(out, open(sys.argv[2], 'w'), indent=0)
