#!/usr/bin/env python3
"""medidas.json (de 'niveles medir') -> volumenes.json, con el papel de cada canal en la mezcla"""
import json, math, sys
m = json.load(open(sys.argv[1])); out = {}
PK = {1: -8, 2: -10, 3: -15, 4: -20, 5: -20, 6: -16, 7: -15, 8: -15}
RM = {9: -16, 10: -24, 11: -17.5, 12: -23, 13: -17.5, 14: -18, 15: -19, 16: -26.5}
def vol(level, db): return round(min(.98, max(.12, .7 * math.sqrt(10 ** (db / 20) / level))), 3) if level > 1e-5 else .7
for f, ch in m.items():
    if f == 'presets': out[f] = {n: vol(v[1], -17) for n, v in ch.items()}
    else: out[f] = {c: vol(v[0], PK[int(c)]) if int(c) <= 8 else vol(v[1], RM[int(c)]) for c, v in ch.items() if v[1] > 1e-5}
json.dump(out, open(sys.argv[2], 'w'), indent=0)
