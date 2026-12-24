#!/usr/bin/env python3
"""Instrumentos reales de la Kingston a partir de grabaciones libres (ver reales/CREDITOS.txt).
Uso: reales.py CARPETA_CON_LOS_REPOSITORIOS SALIDA   (repositorios clonados con --filter=blob:none --no-checkout)
Cada .k9r: 'K9R1 ritmo zonas\\n', una linea por zona 'raiz velMin velMax inicio largo bucle\\n' y un OGG mono con todas seguidas."""
import os, re, subprocess, sys
import numpy as np
SRC, OUT = sys.argv[1], sys.argv[2]; ONLY = sys.argv[3:]; SR = 32000
NAME = dict(c=0, d=2, e=4, f=5, g=7, a=9, b=11)
lists = {}
def files(repo, rx):
    if repo not in lists: lists[repo] = subprocess.run(['git', 'ls-tree', '-r', '-z', '--name-only', 'HEAD'], cwd=f'{SRC}/{repo}', capture_output=True, text=True).stdout.split('\0')
    return [f for f in lists[repo] if re.search(rx, f)]
def fetch(repo, fs):
    fs = [f for f in fs if not os.path.exists(f'{SRC}/{repo}/{f}')]
    for i in range(0, len(fs), 60): subprocess.run(['git', 'checkout', '-q', 'HEAD', '--', *fs[i:i + 60]], cwd=f'{SRC}/{repo}', check=True)
def load(repo, f, gain=1):
    p = subprocess.run(['ffmpeg', '-v', 'error', '-i', f'{SRC}/{repo}/{f}', '-af', 'aresample=32000:filter_size=64', '-ac', '1', '-f', 'f32le', '-'], capture_output=True)
    return np.frombuffer(p.stdout, np.float32).astype(np.float64) * gain
def midi(t):
    m = re.fullmatch(r'([A-Ga-g])([#b]?)(-?\d)', t); return NAME[m[1].lower()] + {'#': 1, 'b': -1, '': 0}[m[2]] + 12 * (int(m[3]) + 1)
def f0(x, guess):
    # autocorrelacion cerca de cada octava del nombre: decide la octava y afina en centesimas
    a = x[int(.12 * SR):int(.12 * SR) + 16384]; a = a - a.mean()
    if len(a) < 6000: a = x[int(.03 * SR):]; a = a - a.mean()
    F = np.fft.rfft(a, 65536); ac = np.fft.irfft(np.abs(F) ** 2)[:SR // 24]; ac /= ac[0] + 1e-12; n = len(a); ac *= n / np.maximum(1, n - np.arange(len(ac)))
    best = None
    for o in (-24, -12, 0, 12, 24):
        lag = SR / (440 * 2 ** ((guess + o - 69) / 12)); lo, hi = int(lag * .955), int(lag * 1.045) + 2
        if lo < 8 or hi >= len(ac): continue
        k = lo + int(np.argmax(ac[lo:hi])); d = ac[k - 1] - 2 * ac[k] + ac[k + 1]; kk = k + (.5 * (ac[k - 1] - ac[k + 1]) / d if d else 0)
        if best is None or ac[k] > best[0] + .04 or (ac[k] > best[0] - .04 and kk < best[1]): best = (ac[k], kk)
    return 69 + 12 * np.log2(SR / best[1] / 440), best[0]
def fino(x, root):
    # segunda medida, en centesimas: mediana pesada de los ocho primeros armonicos
    s = x[int(.12 * SR):int(.47 * SR)]
    if len(s) < 4000: s = x[int(.04 * SR):int(.04 * SR) + max(4000, int(.2 * SR))]
    if len(s) < 3000: return root
    N = 1 << 18; S = np.abs(np.fft.rfft(s * np.hanning(len(s)), N)); f0_ = 440 * 2 ** ((root - 69) / 12); o = []
    for k in range(1, 9):
        f = f0_ * k
        if f > 12000: break
        i = int(f * .96 * N / SR); i += int(np.argmax(S[i:int(f * 1.04 * N / SR)])); o.append((12 * np.log2(i * SR / N / f), S[i]))
    o = np.array(sorted(o)); c = np.cumsum(o[:, 1]); return root + o[np.searchsorted(c, c[-1] / 2), 0]
def trim(x, sec, fade=.12, pre=.002):
    pk = np.abs(x).max() + 1e-9; a = max(0, int(np.argmax(np.abs(x) > pk * .02)) - int(pre * SR)); x = x[a:a + int(sec * SR)].copy()
    n = min(len(x), int(fade * SR)); x[-n:] *= np.linspace(1, 0, n) ** 1.5; m = int(pre * SR); x[:m] *= np.linspace(0, 1, m); e = len(x)
    while e > 800 and np.abs(x[e - 400:e]).max() < pk * .0015: e -= 400
    return x[:e]
def shift(x, semis):
    p = np.arange(0, len(x) - 3, 2 ** (semis / 12)); i = p.astype(int); f = p - i; i = np.maximum(i, 1); a, b, c, d = x[i - 1], x[i], x[i + 1], x[i + 2]
    return (((.5 * (d - a) + 1.5 * (b - c)) * f + a - 2.5 * b + 2 * c - .5 * d) * f + .5 * (c - a)) * f + b
def save(name, zones, own=.7):
    """zones: (raiz, velMin, velMax, onda, bucle). Cada capa de velocidad se iguala y el motor pone la fuerza"""
    if not zones: print('VACIO', name); return
    tops = [np.abs(z[3]).max() for z in zones]; data = []; head = []; pos = 0; ref = max(tops)
    for (root, lo, hi, x, loop), t in zip(zones, tops):
        lay = max(q for q, z in zip(tops, zones) if z[1] == lo); x = x * (.89 / (lay * (1 - own) + t * own)); x = np.clip(x, -.99, .99)
        head.append(f'{root:.3f} {lo} {hi} {pos} {len(x)} {loop}'); data += [x, np.zeros(640)]; pos += len(x) + 640
    y = np.concatenate(data).astype(np.float32); tmp = f'/tmp/_{os.getpid()}.ogg'
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ar', str(SR), '-ac', '1', '-i', '-', '-c:a', 'libvorbis', '-q:a', '5', tmp], input=y.tobytes(), check=True)
    b = open(tmp, 'rb').read(); os.remove(tmp); open(f'{OUT}/{name}.k9r', 'wb').write((f'K9R1 {SR} {len(zones)}\n' + '\n'.join(head) + '\n').encode() + b); print(f'{name:22s} {len(zones):3d} zonas {len(y) / SR:6.1f} s {len(b) / 1024:6.0f} KB', flush=True)
want = lambda n: not ONLY or n in ONLY
def melodic(name, repo, layers, sec, note=lambda f: re.search(r'([A-Ga-g][#b]?-?\d)', f.split('/')[-1])[1], keep=None, report=True):
    if not want(name): return
    z = []; al = [(lo, hi, f) for lo, hi, rx in layers for f in files(repo, rx)]
    al = [t for t in al if keep is None or keep(midi(note(t[2])))]; fetch(repo, [t[2] for t in al]); off = []
    for lo, hi, f in al:
        g = midi(note(f)); x = trim(load(repo, f), sec); r, q = f0(x, g); o = round((r - g) / 12) * 12
        off.append(o); z.append([g + o + max(-.6, min(.6, r - g - o)), lo, hi, x, -1, g])
    o = max(set(off), key=off.count)       # la octava buena es la de la mayoria
    for t in z: c = (t[0] - t[5] + 6) % 12 - 6; t[0] = t[5] + o + (c if abs(c) < .6 else 0)
    for t in z: t[0] = fino(t[3], t[0])
    print('   octava', o, 'discrepan', sum(a != o for a in off), 'desafinacion max', round(max(abs((t[0] - t[5] + 6) % 12 - 6) for t in z), 2)); save(name, sorted((tuple(t[:5]) for t in z), key=lambda t: t[:2]))
K = 'sfzinstruments_'; V = 'sgossner_VSCO-2-CE'; C = 'sgossner_VCSL'; D = K + 'virtuosity_drums'
def pick(*notes): s = {midi(n) for n in notes}; return lambda n: n in s
melodic('Piano de Cola', K + 'SplendidGrandPiano', [(0, 92, r'Samples/M[fF] '), (93, 127, r'Samples/FF ')], 2.8, keep=pick('C2', 'E2', 'G2', 'B2', 'D3', 'F3', 'A3', 'C4', 'E4', 'G4', 'B4', 'D5', 'F5', 'G#5', 'B5', 'A#4', 'G1', 'C1' if 0 else 'D1', 'A1'))
melodic('Piano Electrico CP80', K + 'GregSullivan.E-Pianos', [(0, 92, r'CP80/Samples/.*-MP\.'), (93, 127, r'CP80/Samples/.*-F\.')], 2.4, note=lambda f: re.search(r'-([A-G]#?\d)-', f)[1], keep=lambda n: 40 <= n <= 92)
melodic('Wurlitzer', K + 'GregSullivan.E-Pianos', [(0, 88, r'Wurl.*/[a-g]b?\dmp\.'), (89, 127, r'Wurl.*/[a-g]b?\df\.')], 2.4)
melodic('Bajo Electrico', K + 'karoryfer.growlybass', [(0, 96, r'sustain/.*_f_rr[12]'), (97, 127, r'sustain/.*_ff_rr[12]')], 2.0, keep=lambda n: n <= 60)
melodic('Bajo Electrico Corto', K + 'karoryfer.growlybass', [(0, 127, r'staccato/.*rr[123]')], .7, keep=lambda n: n <= 60)
melodic('Contrabajo', K + 'karoryfer.meatbass', [(0, 96, r'pizz/.*vl3_rr[12]\.'), (97, 127, r'pizz/.*vl4_rr[12]\.')], 1.8, keep=lambda n: n <= 50)
melodic('Guitarra Limpia', K + 'karoryfer.emilyguitar', [(0, 88, r'notes/.*_mp_rr1'), (89, 127, r'notes/.*_f_rr1')], 2.2)
melodic('Guitarra Tapada', K + 'karoryfer.black-and-green-guitars', [(0, 127, r'green/stac/.*_(e|g|bb|db)\d_rr[123]\.')], .5, note=lambda f: re.search(r'_([a-g]b?\d)_', f)[1])
melodic('Pizzicato', V, [(0, 127, r'Violin Section/Pizz/.*v2_rr[12]')], 1.1, note=lambda f: re.search(r'_([A-G]#?\d)_', f)[1])
melodic('Flauta', V, [(0, 127, r'Flute/(susvib|expvib)/.*')], 2.4, note=lambda f: re.search(r'_([A-G]#?\d)_', f)[1])
N = lambda f: re.search(r'_([A-G]#?\d)[_.]', f)[1]
melodic('Saxo Alto', K + 'karoryfer.weresax', [(0, 88, r'[a-g]b?\d_p_rr1_dnm'), (89, 127, r'[a-g]b?\d_f_rr1_dnm')], 1.8, note=lambda f: f.split('/')[-1].split('_')[0], keep=lambda n: n % 12 in (0, 2, 4, 6, 8, 10))
melodic('Saxo Tenor', C, [(0, 88, r'Tenor Saxophone/Non-Vib.*vl2_rr1'), (89, 127, r'Tenor Saxophone/Non-Vib.*vl3_rr1')], 2.2, note=N)
melodic('Saxo Tenor Vibrato', C, [(0, 127, r'Tenor Saxophone/Vibrato/')], 2.8, note=N)
melodic('Trompeta', V, [(0, 88, r'Trumpet/susvib/.*_v1_'), (89, 127, r'Trumpet/susvib/.*_v[23]_')], 2.4, note=N)
melodic('Trompeta con Sordina', V, [(0, 127, r'Trumpet/harmonM-sus/')], 2.2, note=N)
melodic('Trombon', V, [(0, 127, r'Tenor Trombone/(vib|sus)/.*_v[23]_')], 2.2, note=N)
melodic('Trombon Caida', V, [(0, 127, r'OldTrombone/Fall/.*\.wav')], 1.4, note=N)
melodic('Clarinete', V, [(0, 127, r'Clarinet/susLong/.*_v2')], 2.4, note=N)
melodic('Armonica', C, [(0, 127, r'Super64/Sustains/Vib/')], 2.4, note=N)
def section(name, trumpets, bones, saxes, notes, sec, layers):
    if not want(name): return
    src = {}
    for key, rx in (('t', trumpets), ('b', bones), ('s', saxes)):
        R = C if key == 's' else V; fs = files(R, rx); fetch(R, fs); L = []
        for f in fs:
            g = midi(re.search(r'_([A-G]#?\d)_', f)[1]); v = int(re.search(r'_vl?(\d)', f)[1]); x = trim(load(R, f), sec + .3, pre=.004); r, q = f0(x, g); L.append([g, v, x / (np.sqrt((x[:SR // 2] ** 2).mean()) + 1e-9), r])
        o = [round((a[3] - a[0]) / 12) * 12 for a in L]; o = max(set(o), key=o.count)
        for a in L: c = (a[3] - a[0] + 6) % 12 - 6; a[3] = fino(a[2], a[0] + o + (c if abs(c) < .6 else 0))
        src[key] = L; print('   octava', key, o, 'registro', min(a[3] for a in L), max(a[3] for a in L))
    rng = np.random.default_rng(3); z = []
    for n in notes:
        for lo, hi, vt, vb, vs in layers:
            y = np.zeros(int((sec + .4) * SR))
            for key, v, d, det, g in (('t', vt, 0, 2, 1), ('b', vb, -12, -2, .9), ('s', vs, 0, -3, .7)):
                c = [a for a in src[key] if a[1] == v]; m = min(abs(a[3] - n - d) for a in c); c = [a for a in c if abs(a[3] - n - d) < m + .3]; a = c[rng.integers(len(c))]
                x = shift(a[2], n + d + det / 100 - a[3]); s = int(rng.uniform(0, .011) * SR); e = min(len(y) - s, len(x)); y[s:s + e] += x[:e] * g
            z.append((n, lo, hi, trim(y, sec), -1))
    save(name, z)
section('Metales Cortos', r'Trumpet/stac/.*_v[23]_', r'Tenor Trombone/stac/.*_v[34]_', r'Tenor Saxophone/Staccato/.*vl[12]', range(46, 83, 3), .75, [(0, 98, 2, 3, 1), (99, 127, 3, 4, 2)])
section('Metales Largos', r'Trumpet/sus/.*_v3_', r'Tenor Trombone/sus/.*_v[23]_', r'Tenor Saxophone/Non-Vib.*vl3', range(46, 83, 3), 2.2, [(0, 127, 3, 2, 3)])
if want('Trio de Vientos'):      # un musico por nota: trombon abajo, saxo tenor en medio, trompeta arriba
    z = []
    for R_, rx, lo, hi, amp in ((V, r'Tenor Trombone/sus/.*_v3_', 40, 57, .95), (C, r'Tenor Saxophone/Non-Vib.*vl3_rr1', 58, 66, .85), (V, r'Trumpet/sus/.*_v3_', 67, 84, 1)):
        fs = files(R_, rx); fetch(R_, fs); M = []
        for f in fs: g = midi(N(f)); x = trim(load(R_, f), 2.0, pre=.003); r, q = f0(x, g); M.append([g, x, r])
        o = [round((a[2] - a[0]) / 12) * 12 for a in M]; o = max(set(o), key=o.count)
        for a in M: c = (a[2] - a[0] + 6) % 12 - 6; a[2] = fino(a[1], a[0] + o + (c if abs(c) < .6 else 0))
        for n in range(lo, hi + 1, 2):      # cada dos semitonos, desde la toma mas cercana
            a = min(M, key=lambda a: abs(a[2] - n)); x = shift(a[1], n - a[2]); z.append((n, 0, 127, x / np.sqrt((x[:SR // 2] ** 2).mean()) * amp, -1))
    save('Trio de Vientos', z, .2)
if want('Cuerdas'):
    L = []
    for d in ('Violin', 'Viola', 'Cello'):
        fs = files(V, rf'Strings/{d} Section/(susVib|susvib|SusVib)/.*_v[1-3](_1)?\.wav'); hi = {}
        for f in fs: hi[re.search(r'_([A-G]#?\d)_', f)[1]] = f
        fetch(V, list(hi.values())); M = []
        for nt, f in hi.items(): x = trim(load(V, f), 5.2, pre=.01); r, q = f0(x, midi(nt)); M.append([midi(nt), x / np.sqrt((x[SR:2 * SR] ** 2).mean()), r])
        o = [round((a[2] - a[0]) / 12) * 12 for a in M]
        if not M: print('   sin', d); continue
        o = max(set(o), key=o.count); print('   octava', d, o, len(M))
        for a in M: c = (a[2] - a[0] + 6) % 12 - 6; a[2] = fino(a[1], a[0] + o + (c if abs(c) < .6 else 0))
        L.append(M)
    z = []
    for n in range(45, 88, 4):
        y = np.zeros(int(5 * SR))
        for M, g in zip(L, (1, .9, .7)):
            a = min(M, key=lambda a: abs(a[2] - n)); 
            if abs(a[2] - n) > 7: continue
            x = shift(a[1], n - a[2]); e = min(len(x), len(y)); y[:e] += x[:e] * g
        y = trim(y, 4.6, fade=.02); lp = int(1.6 * SR); fd = lp // 2; e = len(y) - int(.05 * SR); y = y[:e]; t = np.linspace(0, 1, fd); y[e - fd:] = y[e - fd:] * np.sqrt(1 - t) + y[e - lp - fd:e - lp] * np.sqrt(t); z.append((n, 0, 127, y, e - lp))
    save('Cuerdas', z)
def hit(name, sec, layers, mix=(('close', 1),), root=60):
    """layers: (velMin, velMax, patron con {m} = microfono)"""
    if not want(name): return
    z = []
    for lo, hi, rx in layers:
        base = files(D, 'Samples/' + rx.replace('{m}', mix[0][0]).replace('{M}', mix[0][0].capitalize()))[:4]
        for f in base:
            y = None; al = [(f.replace(mix[0][0], m).replace(mix[0][0].capitalize(), m.capitalize()), g) for m, g in mix]; fetch(D, [a for a, g in al])
            for a, g in al: x = load(D, a, g); y = x if y is None else y[:min(len(y), len(x))] + x[:min(len(y), len(x))]
            z.append((root, lo, hi, trim(y, sec, fade=min(.25, sec / 2), pre=.001), -1))
    save(name, z, .4)
kit = (('snaremic', .8), ('mid', .7)); per = (('close', 1),)
hit('Bombo Real', .6, [(0, 100, r'{m}/kick/{m}_kick_snoff_vl3_rr[123]'), (101, 127, r'{m}/kick/{m}_kick_snoff_vl4_rr[123]')], (('kickmic', 1), ('mid', .4)))
hit('Caja Real', .6, [(0, 60, r'{m}/snare/{m}_snare_center_vl(12|13|14)\.'), (61, 100, r'{m}/snare/{m}_snare_center_vl(24|25|26)\.'), (101, 127, r'{m}/snare/{m}_snare_center_vl(33|34|35|36)\.')], kit)
hit('Rimshot Real', .6, [(0, 100, r'{m}/snare/{m}_snare_rimshot_vl(7|8|9)\.'), (101, 127, r'{m}/snare/{m}_snare_rimshot_vl(10|11|12)\.')], kit)
hit('Aro Real', .35, [(0, 90, r'{m}/snare/{m}_snare_crossstick_vl(9|10|11)\.'), (91, 127, r'{m}/snare/{m}_snare_crossstick_vl(14|15|16)\.')], kit)
hit('Hat Real', .3, [(0, 80, r'{m}/hh/{m}_hh_closed_vl2_rr'), (81, 127, r'{m}/hh/{m}_hh_closed_vl3_rr')], (('mid', .8), ('snaremic', .5)))
hit('Hat Abierto Real', .8, [(0, 127, r'{m}/hh/{m}_hh_open_vl3_rr')], (('mid', .8), ('snaremic', .5)))
hit('Tom Alto Real', .9, [(0, 95, r'{m}/htom/{m}_htom_center_vl(9|10|11)\.'), (96, 127, r'{m}/htom/{m}_htom_center_vl(14|15|16)\.')], (('mid', 1), ('snaremic', .4)))
hit('Tom Bajo Real', 1.0, [(0, 95, r'{m}/ltom/{m}_ltom_center_vl(9|10|11)\.'), (96, 127, r'{m}/ltom/{m}_ltom_center_vl(14|15|16)\.')], (('mid', 1), ('snaremic', .4)))
hit('Conga Abierta', .7, [(0, 90, r'perc/{m}/conga/Conga_22_HitN_51_100'), (91, 127, r'perc/{m}/conga/Conga_22_HitN_101_127')], per)
hit('Conga Tapada', .35, [(0, 80, r'perc/{m}/conga/Conga_17_HitHM1_1_70'), (81, 127, r'perc/{m}/conga/Conga_17_HitHM1_71_127')], per)
hit('Tumba', .8, [(0, 90, r'perc/{m}/tumba/Tumba_24_HitN_71_100'), (91, 127, r'perc/{m}/tumba/Tumba_24_HitN_101_127')], per)
hit('Bongo Alto', .5, [(0, 90, r'perc/{m}/bongoh/BongoH_Hit1_v2'), (91, 127, r'perc/{m}/bongoh/BongoH_Hit1_v3')], per)
hit('Bongo Bajo', .5, [(0, 90, r'perc/{m}/bongol/BongoL_Hit1_v2'), (91, 127, r'perc/{m}/bongol/BongoL_Hit1_v3')], per)
hit('Timbal Alto', .8, [(0, 85, r'perc/{m}/timbales/timb13_vl3'), (86, 127, r'perc/{m}/timbales/timb13_vl5')], (('oh', 1),))
hit('Timbal Bajo', .9, [(0, 85, r'perc/{m}/timbales/timb14_vl2'), (86, 127, r'perc/{m}/timbales/timb14_vl4')], (('oh', 1),))
hit('Pandereta Real', .3, [(0, 127, r'perc/{m}/tambourine/Tamb1_Shake')], per)
hit('Shaker Real', .25, [(0, 80, r'perc/{m}/shaker/LShaker_Shake1U'), (81, 127, r'perc/{m}/shaker/LShaker_Shake1D')], per)
hit('Cabasa', .3, [(0, 127, r'perc/{m}/cabasa/Cabasa1_Rub_v2')], per)
hit('Cencerro Real', .5, [(0, 90, r'perc/{m}/cowbell/Cowbell1_Normal_v2'), (91, 127, r'perc/{m}/cowbell/Cowbell1_Normal_v3')], per)
hit('Agogo Alto', .7, [(0, 127, r'perc/{m}/agogo/Agogo_High_v3')], per)
hit('Agogo Bajo', .7, [(0, 127, r'perc/{m}/agogo/Agogo_Low_v2')], per)
hit('Claves Reales', .3, [(0, 127, r'perc/{m}/claves/Claves1_Hit_v3')], per)
hit('Guiro', .6, [(0, 127, r'perc/{m}/guiro/Guiro_Med')], per)
hit('Triangulo', 1.2, [(0, 127, r'perc/{m}/triangle/Triangle1_Hit_v2')], per)
hit('Vibraslap', 1.6, [(0, 127, r'perc/{m}/vibraslap/Vibraslap1_1_Hit_71')], per)
hit('Platillo Real', 2.2, [(0, 127, r'{m}/crash/{m}_crash_crash_vl3_rr[123]')], (('oh', .8), ('mid', .5)))
hit('Ride Real', 1.2, [(0, 127, r'{m}/ride/{m}_ride_ride_vl3_rr[123]')], (('oh', .8), ('mid', .5)))
hit('Campana de Ride', 1.2, [(0, 127, r'{m}/ride/{m}_ride_bell_vl3_rr[123]')], (('oh', .8), ('mid', .5)))
hit('Flam Real', .6, [(0, 127, r'{m}/snare/{m}_snare_flam_vl(10|11|12)\.')], kit)
hit('Silbato', .5, [(0, 127, r'perc/{m}/whistle/Close_BallWhistle_Short-00[13]')], per)
hit('Caja China', .3, [(0, 127, r'perc/oh/woodblock/woodblock_hi_v[l]?3')], (('oh', 1),))

# golpes propios, con la forma medida en discos de dancehall de los 90: bombo corto que pega entre 90 y 100 Hz y caja de timbal con palmas
def make(name, waves):
    if want(name): save(name, [(60, 0, 127, w / np.abs(w).max(), -1) for w in waves], .4)
rng = np.random.default_rng(11); tt = lambda s: np.arange(int(s * SR)) / SR
def band(x, lo, hi): F = np.fft.rfft(x); f = np.fft.rfftfreq(len(x), 1 / SR); F *= 1 / (1 + (lo / np.maximum(f, 1)) ** 6) / (1 + (f / hi) ** 6); return np.fft.irfft(F, len(x))
def nz(s): return rng.standard_normal(int(s * SR))
def bombo(f0, f1, fall, tail, click, sec=.34, body=.35):
    t = tt(sec); f = f1 + (f0 - f1) * np.exp(-t / fall); y = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / tail); y = np.tanh(y * (1 + 2.2 * body)); c = band(nz(sec), 1800, 9000) * np.exp(-t / .0028); k = band(nz(sec), 180, 900) * np.exp(-t / .009)
    y = y + click * c / np.abs(c).max() + .35 * k / np.abs(k).max(); y[:12] *= np.linspace(0, 1, 12); return y
def caja(tones, decay, noise, ndecay, lo, hi, claps=0, sec=.42):
    t = tt(sec); y = sum(a * np.sin(2 * np.pi * f * t + 2.2 * f * .012 * (1 - np.exp(-t / .012))) * np.exp(-t / (decay * d)) for f, a, d in tones); n = band(nz(sec), lo, hi); n /= np.abs(n).max(); e = np.exp(-t / ndecay)
    if claps:
        e = np.zeros(len(t)); 
        for i in range(claps): d = i * .0095; e += (t >= d) * np.exp(-np.maximum(0, t - d) / (.0045 if i < claps - 1 else ndecay))
    y = y + noise * n * e; c = band(nz(sec), 2500, 12000) * np.exp(-t / .0016); return np.tanh(1.5 * (y + .5 * c / np.abs(c).max()))
make('Bombo Yard', [bombo(210, 92, .011, .030, .30), bombo(212, 93, .011, .031, .27)])
make('Bombo Yard Largo', [bombo(190, 58, .020, .085, .25), bombo(192, 58, .020, .083, .28)])
make('Bombo Yard Duro', [bombo(260, 74, .014, .052, .5, body=.9), bombo(262, 74, .014, .050, .46, body=.9)])
make('Caja Yard Timbal', [caja([(390, .8, 1), (590, .5, .8), (905, .35, .6), (1420, .2, .45)], .040, .75, .055, 900, 9500, 3) for _ in range(3)])
make('Caja Yard Seca', [caja([(232, .9, 1), (345, .5, .7), (520, .2, .5)], .042, .95, .062, 1400, 11000) for _ in range(3)])
make('Caja Yard Alta', [caja([(480, .8, 1), (735, .5, .7), (1130, .3, .5)], .030, .7, .040, 1800, 12000) for _ in range(3)])
make('Palmas Yard', [caja([(1, 0, 1)], .01, 1, .075, 800, 7000, 4) for _ in range(3)])
def hat(dec, sec): t = tt(sec); m = sum(np.sign(np.sin(2 * np.pi * f * t + rng.uniform(0, 6))) for f in (2730, 3517, 4211, 5302, 6148, 7391)); y = band(m * .4 + nz(sec) * .8, 6500, 14500) * np.exp(-t / dec); return y
make('Hat Yard', [hat(.016, .12) for _ in range(4)]); make('Hat Yard Abierto', [hat(.075, .5) for _ in range(2)])
#=============================================================================== Mellotron y cinta al reves, a partir de los instrumentos ya afinados
def abre(name):
    b = open(f'{OUT}/{name}.k9r', 'rb').read(); l, rest = b.split(b'\n', 1); n = int(l.split()[2]); H = []
    for _ in range(n): l, rest = rest.split(b'\n', 1); r, lo, hi, pos, ln, lp = l.split(); H.append((float(r), int(lo), int(hi), int(pos), int(ln), int(lp)))
    tmp = f'/tmp/_{os.getpid()}.in'; open(tmp, 'wb').write(rest); y = np.frombuffer(subprocess.run(['ffmpeg', '-v', 'error', '-i', tmp, '-f', 'f32le', '-ac', '1', '-ar', str(SR), '-'], capture_output=True).stdout, np.float32).astype(float); os.remove(tmp)
    return [(r, lo, hi, y[p:p + ln].copy(), lp) for r, lo, hi, p, ln, lp in H]
def largo(x, sec):      # la cinta dura casi ocho segundos: se alarga el sostenido con fundidos cruzados
    a, b = int(.45 * SR), int(len(x) - .3 * SR); seg = x[a:b]; f = len(seg) // 3; w = np.sin(np.linspace(0, np.pi / 2, f)); out = x[:b].copy()
    while len(out) < sec * SR: out = np.concatenate([out[:-f], out[-f:] * w[::-1] + seg[:f] * w, seg[f:]])
    return out[:int(sec * SR)]
def cinta(x, lo, hi, nota):      # un cabezal y una cinta por tecla: lloro y vibracion del motor, desafinacion propia, banda estrecha, saturacion, bajones y siseo
    n = len(x); t = np.arange(n) / SR; c = 5.5 * np.sin(2 * np.pi * .7 * t + rng.uniform(0, 6)) + 3.5 * np.sin(2 * np.pi * 5.6 * t + rng.uniform(0, 6)) + 1.6 * np.sin(2 * np.pi * 13 * t + rng.uniform(0, 6)); c = c - 38 * np.exp(-t / .035)      # el motor tarda un instante en agarrar la cinta
    pos = np.cumsum(2 ** (c / 1200)); pos *= (n - 2) / max(pos[-1], n - 2); y = np.interp(pos, np.arange(n), x); y /= np.abs(y).max() + 1e-9
    y = band(np.tanh(y * 1.9) / np.tanh(1.9), lo, hi); y /= np.abs(y).max() + 1e-9; k = np.interp(t, np.arange(0, t[-1] + .2, .11), 1 - np.abs(rng.standard_normal(int((t[-1] + .2) / .11) + 1)) * .055)
    y = y * k * np.minimum(1, t / .012) + band(rng.standard_normal(n), 900, 6500) * .0045; y[:int(.02 * SR)] += band(rng.standard_normal(n), 500, 3000)[:int(.02 * SR)] * .05 * np.exp(-np.arange(int(.02 * SR)) / 200)      # golpe de la palanca
    f = int(.12 * SR); y[-f:] *= np.linspace(1, 0, f); return y
def mellotron(name, base, notas, sec, voces, lo, hi):
    if not want(name): return
    Z = [z for z in abre(base) if z[2] == 127]; out = []
    for m in notas:
        z = min(Z, key=lambda z: abs(z[0] - m)); s = largo(shift(z[3], m - z[0]), sec); mix = 0
        for det, d, g in voces: q = shift(s, det / 100); q = np.concatenate([np.zeros(int(d * SR)), q])[:len(s)]; mix = mix + np.pad(q, (0, len(s) - len(q))) * g
        out.append((m + rng.uniform(-.045, .045), 0, 127, cinta(mix, lo, hi, m), -1))
    save(name, out, 1)
mellotron('Mellotron Flauta', 'Flauta', range(53, 82, 2), 6.5, ((0, 0, 1), (4, .013, .45)), 170, 4800)
mellotron('Mellotron Cuerdas', 'Cuerdas', range(48, 80, 3), 6.0, ((0, 0, 1), (-9, .021, .7), (8, .034, .7)), 190, 5200)
def alreves(name, base, sec, gate=.02):
    if not want(name): return
    out = []
    for r, lo, hi, x, _ in abre(base):
        x = x[:int(sec * SR)].copy(); f = int(.08 * SR); x[-f:] *= np.linspace(1, 0, f); y = x[::-1].copy(); q = int(.004 * SR); y[-q:] *= np.linspace(1, 0, q); out.append((r, lo, hi, y, -1))
    save(name, out)
alreves('Platillo al Reves', 'Platillo Real', 2.2); alreves('Caja al Reves', 'Caja Real', .5); alreves('Guitarra al Reves', 'Guitarra Limpia', 1.5); alreves('Piano al Reves', 'Piano de Cola', 1.5)
#=============================================================================== voz humana (cantante real, vocal A)
VZ = '/tmp/voz/legato_vocal_tutorial/Samples/'
def canta(f, sec, pre=.004):
    p = VZ + f; x = np.frombuffer(subprocess.run(['ffmpeg', '-v', 'error', '-i', p, '-f', 'f32le', '-ac', '1', '-ar', str(SR), '-'], capture_output=True).stdout, np.float32).astype(float); return trim(x, sec, pre=pre)
if want('Voz Aah') or want('Coro Humano') or want('Voz Corta'):
    NT = [n + o for o in '34' for n in ('c', 'eb', 'gb', 'a')] + ['d3', 'f3', 'ab3', 'b3', 'd4', 'f4', 'bb4']; larga = []
    for n in NT: x = canta(f'vowel_sustain/a/vowel_a_{n}.wav', 3.2); larga.append((fino(x, midi(n)), x))
    save('Voz Aah', [(r, 0, 127, x, -1) for r, x in sorted(larga, key=lambda t: t[0])], .5)
    def coro(m):      # ocho cantantes: tomas distintas llevadas a la misma nota, cada una con su entrada, su afinacion y su garganta; las graves, como hombres
        mix = np.zeros(int(3.1 * SR)); near = sorted(larga, key=lambda t: abs(t[0] - m))[:4]
        for k in range(8): r, x = near[k % 4]; y = shift(x, m - r + rng.uniform(-.09, .09)); d = int(rng.uniform(.0, .06) * SR) + (k // 4) * 700; y = np.concatenate([np.zeros(d), y])[:len(mix)]; mix[:len(y)] += y * rng.uniform(.7, 1)
        return mix * np.minimum(1, np.arange(len(mix)) / (.05 * SR))
    save('Coro Humano', [(m, 0, 127, coro(m), -1) for m in range(43, 80, 3)], .7)
    save('Voz Corta', [(fino(x, midi(n)), 0, 127, x, -1) for n in ('c3', 'e3', 'g3', 'bb3', 'c4', 'e4', 'g4', 'a4') for k in (1, 2, 3) for x in (canta(f'vowel_short/a/vowel_a_{n}_short_rr{k}.wav', .7),)])
