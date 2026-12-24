#!/usr/bin/env python3
"""medidas.json (de 'niveles medir') -> volumenes.json, con el papel de cada canal en la mezcla"""
import json, math, os, sys
RID = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'riddims')
m = json.load(open(sys.argv[1])); out = {}
PK = {1: -8, 2: -8, 3: -13, 4: -15.5, 5: -17, 6: -12, 7: -10, 8: -15}
RM = {9: -16, 10: -23, 11: -17.5, 12: -23, 13: -17.5, 14: -18, 15: -19, 16: -26.5}
def vol(level, db): return round(min(.98, max(.12, .7 * math.sqrt(10 ** (db / 20) / level))), 3) if level > 1e-5 else .7
for f, ch in m.items():
    if f == 'presets': out[f] = {n: vol(v[1], -17) for n, v in ch.items()}
    else:
        # el canal 10 lleva un grave o, si no, una guitarra o un piano mas; los instrumentos que cantan van delante de los que acompanan
        names = [c['name'] for c in json.load(open(os.path.join(RID, f)))['channels']]; rm = dict(RM)
        for i in range(9, 16):
            n = names[i]
            if any(w in n for w in ('Saxo', 'Trompeta', 'Trombon', 'Flauta', 'Clarinete')): rm[i + 1] = -15.5
            elif 'Guitarra' in n: rm[i + 1] = -18.5 if i != 10 else -16
            elif 'Piano' in n: rm[i + 1] = -18 if i != 10 else -15.5
            elif 'Cuerdas Reales' == n: rm[i + 1] = -23
            elif i == 9: rm[10] = -25
        out[f] = {c: vol(v[0], PK[int(c)]) if int(c) <= 8 else vol(v[1], rm[int(c)]) for c, v in ch.items() if v[1] > 1e-5}
        out[f]['1'] = min(out[f]['1'], vol(ch['1'][1], -19.5))      # un bombo largo pesa mas que lo que marca su pico
json.dump(out, open(sys.argv[2], 'w'), indent=0)
