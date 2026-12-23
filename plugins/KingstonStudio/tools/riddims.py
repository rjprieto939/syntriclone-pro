#!/usr/bin/env python3
"""Riddims y presets de fabrica de la Kingston. Todas las lineas (bajo, acordes, melodias) son originales, escritas
para este instrumento en el estilo que indica cada una. Uso: riddims.py [volumenes.json]  ->  riddims/*.json"""
import json, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, '..', 'riddims')
NAMES = dict(c=0, d=2, e=4, f=5, g=7, a=9, b=11)

def note(t):
    m = re.fullmatch(r'([a-g])([#b]?)(-?\d)', t); assert m, t
    return NAMES[m[1]] + {'#': 1, 'b': -1, '': 0}[m[2]] + 12 * (int(m[3]) + 1)
QUAL = {'': (0, 4, 7), 'm': (0, 3, 7), '7': (0, 4, 10), 'm7': (0, 3, 10), 'maj7': (0, 4, 11), 'sus': (0, 5, 7), '5': (0, 7, 12), 'dim': (0, 3, 6), 'm9': (3, 10, 14)}
def chord(t, low=55):
    m = re.fullmatch(r'([A-G])([#b]?)(.*)', t); r = NAMES[m[1].lower()] + {'#': 1, 'b': -1, '': 0}[m[2]]
    # voces juntas alrededor de Do central: suena a skank, no a acorde de libro
    return sorted({low + (r + i - low) % 12 for i in QUAL[m[3]]})
def line(bars, total, vel=100, low=55):
    """'0a2/3 6{Am}/2' = semicorchea, nota o acorde, duracion en semicorcheas; '!' acento, ',' suave"""
    out = []
    for b in range(total):
        for t in bars[b % len(bars)].split():
            m = re.fullmatch(r'(\d+(?:\.\d+)?)(\{[^}]+\}|[a-g][#b]?-?\d)/(\d*\.?\d+)([!,]?)', t); assert m, t
            v = vel + {'!': 16, ',': -28, '': 0}[m[4]]
            for n in (chord(m[2][1:-1], low) if m[2][0] == '{' else [note(m[2])]):
                out.append([b * 384 + round(float(m[1]) * 24), max(4, round(float(m[3]) * 24) - 2), n, max(1, min(127, v))])
    return sorted(out)
VEL = {'X': 122, 'x': 100, 'o': 72, '.': 0, 'r': -1}
def beat(bars, total, n=60):
    out = []
    for b in range(total):
        s = bars[b % len(bars)]; assert len(s) == 16, s
        for i, c in enumerate(s):
            if c == 'r': out += [[b * 384 + i * 24, 10, n, 84], [b * 384 + i * 24 + 12, 10, n, 98]]     # redoble de fusas
            elif VEL[c]: out.append([b * 384 + i * 24, 20, n, VEL[c]])
    return out

#=============================================================================== presets de canal
P = {}
def fm(cat, name, voice, **k): P[name] = dict(cat=cat, engine='fm', fm=voice, **k)
def an(cat, name, **k): P[name] = dict(cat=cat, engine='analog', **k)
def ro(cat, name, src, **k): P[name] = dict(cat=cat, engine='rompler', source=src, **k)
TRI, SAW, SQR, PUL, PWM = 0.0, 0.25, 0.5, 0.75, 1.0
B = 'Bajos'
an(B, 'Bajo Casio 85', mono=True, knobs=dict(x1=SQR, cutoff=.56, reso=.05, envAmt=.12, fDecay=.34, fSustain=.2, decay=.55, sustain=.75, release=.12, drive=.15))
an(B, 'Bajo CS Resonante', mono=True, knobs=dict(x1=SAW, cutoff=.34, reso=.5, envAmt=.42, fDecay=.4, fSustain=.1, decay=.6, sustain=.8, release=.12, x3=.35, drive=.2))
an(B, 'Bajo Yard Gordo', mono=True, knobs=dict(x1=PWM, lfoRate=.3, cutoff=.38, reso=.22, envAmt=.28, fDecay=.42, fSustain=.2, sustain=.85, release=.14, x3=.6, drive=.35, glide=.12))
an(B, 'Sub Seno', mono=True, knobs=dict(x1=TRI, cutoff=.42, x3=.8, sustain=.95, release=.16, drive=.1))
an(B, 'Sub Pulso', mono=True, knobs=dict(x1=PUL, x2=.6, cutoff=.33, reso=.12, envAmt=.2, fDecay=.3, fSustain=.1, x3=.7, sustain=.8, release=.12))
fm(B, 'Lately Bass', 'Lately Bass', mono=True, knobs=dict(release=.12))
fm(B, 'Solid Bass', 'Solid Bass', mono=True, knobs=dict(release=.12))
fm(B, 'Bajo de Goma', 'Bajo de Goma', mono=True, knobs=dict(release=.14, glide=.14))
fm(B, 'Sub FM', 'Sub FM', mono=True, knobs=dict(release=.16))
fm(B, 'Lately Oscuro', 'Lately Bass', mono=True, knobs=dict(x1=.36, cutoff=.6, reso=.1, release=.12, drive=.25))
ro(B, 'Slap 90', 'U110/Slap Bass', mono=True, knobs=dict(release=.1))
ro(B, 'Sub U-110', 'U110/Sub Bass', mono=True, knobs=dict(release=.14))
ro(B, 'Bajo Acustico', 'PROTEUS/Acoustic Bass', mono=True, knobs=dict(release=.12))
ro(B, 'Bajo Synth Proteus', 'PROTEUS/Synth Bass', mono=True, knobs=dict(release=.12))
K = 'Pianos y skanks'
ro(K, 'M1 Piano 16', 'M1/Piano 16', knobs=dict(decay=.52, sustain=.25, release=.16))
ro(K, 'M1 Piano Seco', 'M1/Piano 16', knobs=dict(decay=.4, sustain=.1, release=.1, cutoff=.88))
ro(K, 'Piano Skank', 'M1/Piano 16', knobs=dict(decay=.32, sustain=0, release=.08), eqLow=.28, eqHigh=.58)
ro(K, 'Piano y Cuerdas', 'M1/Piano 16', source2='PROTEUS/Strings', knobs=dict(decay=.6, sustain=.5, release=.25, x2=.4))
fm(K, 'Clavi Skank', 'Clavi Skank', knobs=dict(release=.08, decay=.35, sustain=.2), eqLow=.3)
fm(K, 'Piano Electrico FM', 'Piano Electrico FM', insert=1, insDepth=.35, insMix=.4)
O = 'Organos'
ro(O, 'M1 Organ 2', 'M1/Organ 2', knobs=dict(sustain=.9, release=.08))
ro(O, 'Organ Bubble', 'M1/Organ 2', knobs=dict(decay=.3, sustain=.35, release=.07, cutoff=.82), eqLow=.3)
fm(O, 'Organo FM', 'Organo FM', knobs=dict(release=.07), insert=1, insRate=.62, insDepth=.3, insMix=.5)
M = 'Metales y golpes'
ro(M, 'M1 Brass 1', 'M1/Brass 1', knobs=dict(decay=.55, sustain=.7, release=.14))
ro(M, 'Brass Staccato', 'M1/Brass 1', source2='PROTEUS/Brass Section', knobs=dict(decay=.36, sustain=.15, release=.09, x2=.6))
ro(M, 'Proteus Brass Section', 'PROTEUS/Brass Section', knobs=dict(sustain=.8, release=.16))
ro(M, 'Orch Hit', 'U110/Orch Hit', oneShot=True, knobs=dict(release=.2))
fm(M, 'Metales FM', 'Metales FM', knobs=dict(release=.14))
an(M, 'Stab Analogico', knobs=dict(x1=SAW, cutoff=.5, reso=.2, envAmt=.35, fDecay=.34, fSustain=.1, decay=.36, sustain=.2, release=.12), insert=6, insDepth=.5, insMix=.6)
G = 'Guitarras'
ro(G, 'U-110 Mute Guitar', 'U110/Mute Guitar', knobs=dict(release=.1))
ro(G, 'U-110 Clean Guitar', 'U110/Clean Guitar', knobs=dict(decay=.6, sustain=.5, release=.18), insert=1, insDepth=.4, insMix=.4)
ro(G, 'Guitarra Picada', 'U110/Clean Guitar', knobs=dict(decay=.38, sustain=.1, release=.12), eqLow=.35)
L = 'Leads'
an(L, 'Lead Sierra Filtrada', mono=True, knobs=dict(x1=SAW, cutoff=.55, reso=.25, envAmt=.18, fDecay=.5, fSustain=.4, sustain=.85, release=.2, glide=.18, lfoRate=.68, lfoPitch=.08), insert=1, insDepth=.35, insMix=.4)
an(L, 'Lead Cuadrada', mono=True, knobs=dict(x1=SQR, cutoff=.66, sustain=.8, release=.16, glide=.08, lfoRate=.66, lfoPitch=.07))
an(L, 'Lead Triangulo', mono=True, knobs=dict(x1=TRI, cutoff=.75, sustain=.85, release=.18, glide=.12, lfoRate=.68, lfoPitch=.08))
an(L, 'Quack CS', mono=True, knobs=dict(x1=PUL, x2=.5, cutoff=.3, reso=.72, envAmt=.55, fAttack=.1, fDecay=.28, fSustain=0, decay=.3, sustain=.1, release=.08), filter='lp24')
an(L, 'Quack Duck', mono=True, knobs=dict(x1=SAW, cutoff=.34, reso=.8, envAmt=.5, fAttack=.14, fDecay=.24, fSustain=0, decay=.32, sustain=0, release=.08), filter='bp')
C = 'Campanas y percusion'
fm(C, 'FM Tubular Bell', 'FM Tubular Bell', knobs=dict(release=.45))
fm(C, 'Metallic Spring', 'Metallic Spring', knobs=dict(release=.3))
fm(C, 'Agogo FM', 'Agogo FM', knobs=dict(release=.25))
fm(C, 'FM Marimba', 'FM Marimba', knobs=dict(release=.3))
A = 'Pads y atmosferas'
ro(A, 'D-50 Fantasia', 'D50/Fantasia', knobs=dict(sustain=.9, release=.42), insert=1, insDepth=.35, insMix=.35)
ro(A, 'D-50 Native Dance', 'D50/Native Dance', knobs=dict(sustain=.9, release=.4))
ro(A, 'Cuerdas Proteus', 'PROTEUS/Strings', knobs=dict(attack=.24, sustain=.9, release=.4))
an(A, 'Pad PWM', knobs=dict(x1=PWM, lfoRate=.32, cutoff=.48, reso=.08, attack=.34, sustain=.9, release=.45), insert=6, insDepth=.5, insMix=.6)
# CS01: los 24 sonidos de la XS-01 (12 con los valores del usuario) en el motor analogico
# nombre, mono, pies, onda, [corte, reso, eg, A, D, S, R, gliss, lfo, lfo>tono, lfo>filtro]
CS01 = [
    ('Duck Sub Bass', True, 'F32', 'Triangle', [0.25, 0.1, 0.2, 0.0, 0.45, 0.6, 0.15, 0.0, 0, 0, 0]),
    ('Son Bow Duck Quack', True, 'F16', 'Sawtooth', [0.22, 0.85, 0.75, 0.12, 0.2, 0.0, 0.1, 0.15, 0, 0, 0]),
    ('Nuff Man A Dead Piano', False, 'F8', 'NarrowPulse', [0.42, 0.45, 0.68, 0.0, 0.18, 0.05, 0.12, 0.0, 0, 0, 0]),
    ('Rod Out Heavy Bass', True, 'F32', 'Square', [0.3, 0.55, 0.52, 0.0, 0.32, 0.48, 0.1, 0.1, 0, 0, 0]),
    ('Dem Bow Deep Sub', True, 'F32', 'Triangle', [0.22, 0.15, 0.25, 0.0, 0.5, 0.65, 0.15, 0.0, 0, 0, 0]),
    ('Bogle Dancehall Organ', False, 'F8', 'Square', [0.5, 0.3, 0.2, 0.02, 0.25, 0.7, 0.12, 0.0, 0.58, 0.12, 0]),
    ('Murder She Wrote Pluck', True, 'F16', 'Sawtooth', [0.28, 0.65, 0.6, 0.0, 0.24, 0.2, 0.1, 0.0, 0, 0, 0]),
    ('The Stopper Brass Stab', False, 'F8', 'Sawtooth', [0.4, 0.55, 0.72, 0.06, 0.28, 0.35, 0.12, 0.0, 0.48, 0.1, 0]),
    ('Poco Heavy Square', True, 'F32', 'Square', [0.32, 0.2, 0.4, 0.0, 0.35, 0.5, 0.1, 0.0, 0, 0, 0]),
    ('Punanny Pluck Bass', True, 'F16', 'Square', [0.2, 0.6, 0.55, 0.0, 0.22, 0.15, 0.08, 0.0, 0, 0, 0]),
    ('Jammys Rubber Sub', True, 'F32', 'Sawtooth', [0.28, 0.7, 0.48, 0.05, 0.4, 0.45, 0.12, 0.0, 0, 0, 0]),
    ('Digital Yard Glide', True, 'F32', 'Square', [0.35, 0.2, 0.35, 0.0, 0.5, 0.7, 0.15, 0.35, 0, 0, 0]),
    ('Solo de Sierra', True, 'F8', 'Sawtooth', [0.62, 0.35, 0.3, 0.05, 0.45, 0.75, 0.22, 0.22, 0.7, 0.06, 0]),
    ('Bajo Redondo', True, 'F16', 'Square', [0.36, 0.25, 0.35, 0.0, 0.38, 0.55, 0.12, 0.0, 0, 0, 0]),
    ('Flauta de Bolsillo', True, 'F8', 'Triangle', [0.6, 0.05, 0.1, 0.2, 0.4, 0.85, 0.22, 0.0, 0.7, 0.05, 0]),
    ('PWM Ancho', False, 'F8', 'Pwm', [0.58, 0.15, 0.2, 0.35, 0.5, 0.8, 0.4, 0.0, 0.32, 0.02, 0]),
    ('Metal Soplado', True, 'F8', 'Sawtooth', [0.38, 0.2, 0.45, 0.22, 0.4, 0.7, 0.2, 0.0, 0.68, 0.04, 0]),
    ('Bajo Acido', True, 'F16', 'Sawtooth', [0.24, 0.88, 0.55, 0.0, 0.26, 0.1, 0.1, 0.12, 0, 0, 0]),
    ('Organo de Juguete', False, 'F4', 'Square', [0.66, 0.05, 0.0, 0.0, 0.2, 1.0, 0.1, 0.0, 0.68, 0.05, 0]),
    ('Viento', True, 'WhiteNoise', 'Triangle', [0.48, 0.8, 0.15, 0.55, 0.6, 0.8, 0.55, 0.0, 0.12, 0.0, 0.3]),
    ('Caja de Ruido', True, 'WhiteNoise', 'Triangle', [0.7, 0.2, 0.3, 0.0, 0.22, 0.0, 0.2, 0.0, 0, 0, 0]),
    ('Filtro que Canta', True, 'F16', 'Sawtooth', [0.4, 0.7, 0.1, 0.05, 0.4, 0.9, 0.2, 0.0, 0.62, 0.0, 0.45]),
    ('Cuerdas Finas', False, 'F8', 'Sawtooth', [0.56, 0.1, 0.15, 0.45, 0.5, 0.85, 0.45, 0.0, 0.66, 0.05, 0]),
    ('Sirena', True, 'F8', 'Square', [0.75, 0.1, 0.0, 0.05, 0.3, 1.0, 0.2, 0.0, 0.36, 0.75, 0]),
]
import math
for name, mono, feet, wave, f in CS01:
    cut, res, eg, a, d, sus, rel, gl, lsp, lp, lv = f; t = lambda sec: round(min(1, (max(0, sec - .001) / 6) ** (1 / 3)), 3); at, de, re_ = .001 + 5 * a ** 3, .005 + 10 * d ** 3, .005 + 10 * rel ** 3
    kn = dict(x1=dict(Triangle=TRI, Sawtooth=SAW, Square=SQR, NarrowPulse=PUL, Pwm=PWM)[wave], x2=.7, cutoff=round(max(0, math.log(20 * 900 ** cut / 25) / math.log(760)), 3), reso=round(res * .9, 3), envAmt=round(eg * .8, 3),
              fAttack=t(at), fDecay=t(de), fSustain=sus, fRelease=t(re_), attack=t(at), decay=t(de), sustain=sus, release=t(re_), glide=round(gl * .6, 3), lfoRate=round(max(0, math.log(.1 * 300 ** lsp / .05) / math.log(500)), 3), lfoPitch=lp, lfoFilter=lv,
              tune=dict(F32=0.0, F16=.25, F8=.5, F4=.75).get(feet, .5), noise=1.0 if feet == 'WhiteNoise' else 0.0)
    an('YAMAHA CS01', 'CS01 ' + name, mono=mono, filter='lp12', knobs=kn)
S = 'Efectos'
for n, s in (('Air Horn', 'SFX/Air Horn'), ('Laser', 'SFX/Laser'), ('Rewind', 'SFX/Rewind'), ('Zap Quack', 'SFX/Zap Quack')): ro(S, n, s, oneShot=True, delaySend=.45)
DRUMS = ['Kick', 'Snare', 'Rim', 'Clap', 'Hat Cerrado', 'Hat Abierto', 'Tom Alto', 'Tom Bajo', 'Pandereta', 'Shaker', 'Cencerro', 'Conga', 'Platillo']
KITS = {'DMX': 'dmx', 'TR707': 'tr707', 'HR16': 'hr16', 'MPC60': 'mpc60', 'SP1200': 'sp1200'}
def drum(kit, d, **k):
    c = dict(name=d, engine='rompler', source=f'{kit}/{d}', oneShot=True, color=KITS[kit], knobs=dict(velocity=.7, release=.3))
    if d.startswith('Hat'): c['choke'] = 1
    if d in ('Snare', 'Rim', 'Clap'): c['reverbSend'] = .32
    if d in ('Tom Alto', 'Tom Bajo', 'Conga', 'Cencerro'): c['reverbSend'] = .25; c['pan'] = .62 if d in ('Tom Alto', 'Conga') else .38
    if d in ('Shaker', 'Pandereta'): c['pan'] = .66
    kn = k.pop('knobs', {}); c.update(k); c['knobs'] = {**c['knobs'], **kn}
    return c
def inst(name, **k):
    c = {a: v for a, v in P[name].items() if a != 'cat'}; c['name'] = name
    kn = k.pop('knobs', {}); c.update(k); c['knobs'] = {**c.get('knobs', {}), **kn}
    return c

#=============================================================================== riddims
# canales (y pads) siempre en el mismo orden: 1 bombo 2 caja 3 aro/palmas 4 charles 5 abierto 6-7 percusion 8 efecto
# 9 bajo 10 sub 11 skank 12 organo 13 metales 14 melodia 15 campana/guitarra 16 colchon
R = []; PV = {}
EMPTY = '.' * 16
def riddim(name, style, bpm, swing, kit, kick, snare, hat, bass, skank, clock=0, clap=None, opn=None, perc=None, perc2=None, sfx='Air Horn', sub=None, organ=None, brass=None, lead=None, bell=None, pad=None, fill=None, fx=None, mix=None):
    R.append(dict(name=name, style=style, bpm=bpm, swing=swing, kit=kit, clock=clock, kick=kick, snare=snare, hat=hat, clap=clap, opn=opn, perc=perc, perc2=perc2, sfx=sfx, bass=bass, sub=sub, skank=skank, organ=organ, brass=brass, lead=lead, bell=bell, pad=pad, fill=fill, fx=fx or {}, mix=mix or {}))

OFF = ['..x...x...x...x.']; EIGHT = ['x.o.x.o.x.o.x.o.']; SIX = ['xoxoxoxoxoxoxoxo']
def off(*c, l=1.5): return [' '.join(f'{s}{{{x}}}/{l}' for s in (4, 12)) for x in c]             # skank a tiempo 2 y 4
def bub(*c): return [' '.join(f'{s}{{{x}}}/1' + ('' if s % 4 == 2 else ',') for s in (2, 3, 6, 7, 10, 11, 14, 15)) for x in c]
def up(*c): return [' '.join(f'{s}{{{x}}}/1.2' for s in (2, 6, 10, 14)) for x in c]
def hold(*c): return [f'0{{{x}}}/15.5' for x in c]

riddim('Patio Digital', 'Estilo Sleng Teng (digital 1985)', 90, 50, 'DMX', ['X.....x.X.......', 'X.....x.X.....x.'], ['....X.......X...'], EIGHT,
    ('Bajo Casio 85', ['0d2/2 2d2/2, 4a2/2 6d2/2 8f2/2 10f2/2, 12g2/2 14a2/2', '0c2/2 2c2/2, 4g2/2 6c2/2 8e2/2 10e2/2, 12g2/1 13g2/1, 14c3/2', '0d2/2 2d2/2, 4a2/2 6d2/2 8f2/2 10f2/2, 12g2/2 14a2/2', '0bb1/2 2bb1/2, 4f2/2 6bb1/2 8c2/2 10c2/2, 12e2/2 14c2/2']),
    ('Clavi Skank', off('Dm', 'C', 'Dm', 'C')), clock=2, clap=['............x..o'], perc=('Cencerro', ['..........o...o.', EMPTY]), perc2=('Tom Bajo', [EMPTY, EMPTY, EMPTY, '..........x.xx..']),
    organ=('Organo FM', bub('Dm', 'C', 'Dm', 'Bb')), lead=('Lead Cuadrada', ['0a4/2 3f4/1 4g4/2 7a4/3', '2g4/2 4e4/2 6c4/4', '0d5/2 3c5/1 4a4/2 6f4/2 8g4/4', EMPTY.replace('.', '') + '4f4/2 6e4/2 8c4/6']), bell=('Agogo FM', ['12d5/2 14f5/2', '', '12a5/2 14g5/2', '']), pad=('Pad PWM', hold('Dm', 'C', 'Dm', 'Bb')), sfx='Laser')
riddim('Muelle 7', 'Estilo Punanny (digital 1986)', 94, 54, 'DMX', ['X..x..x.X.......', 'X..x..x.X...x...'], ['......X.......X.', '......X.....r.X.'], ['x...x...x...x...'],
    ('Solid Bass', ['0g1/3! 3g1/2 6bb1/3 10c2/1.5 12d2/3', '0g1/3! 6f1/2 8f1/2 10g1/4', '0g1/3! 3g1/2 6bb1/3 10d2/1.5 12c2/3', '0eb2/2! 3d2/2 6c2/2 8bb1/2 11f1/2 14f1/1.5']),
    ('Piano Skank', ['4{Gm}/1 12{Gm}/1', '4{F}/1 12{Gm}/1', '4{Gm}/1 12{Gm}/1', '4{Cm}/1 12{F}/1']), clock=2, clap=['......x.......x.'], perc=('Conga', ['x..x..x...x.x...']), perc2=('Tom Alto', [EMPTY, '........x.x.xx..']),
    brass=('Metales FM', ['0{Gm}/1!', '', '', '10{F}/1 12{F}/1 14{Gm}/2!']), lead=('Quack CS', ['8g3/1 10bb3/1 11g3/1', '', '8d4/1 10c4/1 11bb3/1', '']), sfx='Zap Quack', bell=('Agogo FM', ['2d5/1 5d5/1', '2c5/1 5c5/1']))
riddim('Poco Yard', 'Estilo Poco Man / Dem Bow (1990)', 92, 54, 'HR16', ['X...X...X...X...'], ['...X..X....X..X.'], ['..x...x...x...x.'],
    ('Lately Bass', ['0a1/2.5! 3a1/2 6e2/2 8a1/2.5 11g1/2 14g1/1.5', '0a1/2.5! 3a1/2 6c2/2 8d2/2.5 11c2/2 14e2/1.5']),
    ('M1 Piano Seco', ['3{Am}/1 6{Am}/1 11{G}/1 14{G}/1', '3{Am}/1 6{Am}/1 11{F}/1 14{G}/1']), clap=['...x..x....x..x.'], perc=('Conga', ['x..x..x.x..x..x.', 'x..x..x.x.xx.xx.']), perc2=('Tom Bajo', ['x...............']), opn=[EMPTY, '..............x.'],
    brass=('Brass Staccato', ['0{Am}/2! 6{Am}/1 8{G}/2', '', '0{Am}/2! 6{Am}/1 8{C}/2', '12{G}/1 14{G}/1!']), lead=('Quack Duck', ['', '8a3/1 9c4/1 11a3/1 14e4/1', '', '0e4/1 3d4/1 6c4/1 8a3/2']), sfx='Zap Quack', bell=('Metallic Spring', ['', '', '', '0a4/2 6a4/2 12e5/2']))
riddim('Poco de Medianoche', 'Estilo Nuff Man a Dead (oscuro 1991)', 93, 54, 'TR707', ['X...X...X...X...', 'X...X...X..xX...'], ['...X..X....X..X.', '...X..X....X.rX.'], ['o.x.o.x.o.x.o.x.'],
    ('Lately Oscuro', ['0f1/3! 3f1/2 6ab1/2 8f1/3 12c2/2', '0f1/3! 3eb1/2 6f1/2 10gb1/2 12f1/3']), ('Clavi Skank', ['3{Fm}/1 6{Fm}/1 11{Fm}/1 14{Fm}/1', '3{Fm}/1 6{Fm}/1 11{Gb}/1 14{Fm}/1']),
    sub=('Sub Seno', ['0f1/6 8f1/6', '0f1/6 10gb1/2 12f1/3']), perc=('Conga', ['x..x..x.x..x..x.']), perc2=('Tom Alto', [EMPTY, '..........x.xx..']), clap=['...o..x....o..x.'], bell=('FM Tubular Bell', ['0f4/8', '', '0ab4/8', '8gb4/6']),
    brass=('Orch Hit', ['0f3/3!', '', '', '14f3/2']), pad=('Cuerdas Proteus', hold('Fm', 'Fm', 'Fm', 'Gb')), sfx='Rewind', fx=dict(springDecay=.65))
riddim('Accion Directa', 'Estilo Action (1993)', 100, 56, 'MPC60', ['X..X..X.....X...', 'X..X..X.......x.'], ['....X.......X..x', '....X..x....X...'], ['x.x.x.x.x.x.x.x.'],
    ('Sub U-110', ['0e1/2! 3e1/2 6g1/3 10e1/2', '0e1/2! 3e1/2 6d1/3 12b1/2 14d2/1.5']), ('M1 Piano Seco', ['0{Em}/1! 3{Em}/1 6{Em}/2 10{D}/1', '0{Em}/1! 3{Em}/1 6{G}/2 11{D}/1 14{D}/1']),
    sub=('Sub Seno', ['0e1/2.5 3e1/2.5 6g1/3', '0e1/2.5 3e1/2.5 6d1/3']), clap=['....x.......x...'], perc=('Shaker', SIX), perc2=('Conga', ['..........x..x..', '......x...x.x...']), opn=['..............x.', EMPTY],
    brass=('Proteus Brass Section', ['', '6{G}/1! 8{G}/1 11{D}/2', '', '0{Em}/1! 3{Em}/1']), lead=('M1 Piano 16', ['', '', '0b4/1 2g4/1 3e4/2 6d4/2 8e4/3', '']), sfx='Air Horn')
riddim('Pega Pega', 'Estilo Stick It Up (1991)', 98, 54, 'SP1200', ['X...X...X...X...', 'X...X...X...X.x.'], ['...X..X....X..X.'], ['x.x.x.x.x.x.x.x.'],
    ('Bajo de Goma', ['0c2/2! 2c2/1 3eb2/2 6c2/1 8g1/2! 10bb1/2 12c2/2', '0c2/2! 2c2/1 3eb2/2 6f2/2 8g2/1 10f2/1 11eb2/2 14bb1/2']), ('Piano Skank', up('Cm', 'Bb')), clock=1, clap=['......x.......x.'],
    perc=('Pandereta', ['....x.......x...']), perc2=('Tom Bajo', [EMPTY, EMPTY, EMPTY, '........x..x..x.']), organ=('Organ Bubble', bub('Cm', 'Bb')), brass=('M1 Brass 1', ['', '', '', '8{Bb}/1 11{Bb}/1 14{Cm}/2!']), bell=('FM Marimba', ['0g4/1 3c5/1 6eb5/1 8d5/1 11bb4/1', '', '0g4/1 3c5/1 6f5/1 8eb5/1 11c5/1', '']))
riddim('Rueda Fuera', 'Estilo Rod Out (1992)', 99, 56, 'MPC60', ['X..x..X...x.....', 'X..x..X...x...x.'], ['....X.......X...', '....X.......X.xx'], ['x.xox.xox.xox.xo'],
    ('Sub Pulso', ['0a1/2! 3a1/2 6a1/2 10c2/2 12d2/2', '0f1/2! 3f1/2 6g1/2 10g1/2 14g1/1']), ('M1 Piano 16', ['0{Am}/2! 3{Am}/1 6{Am}/1 8{Am}/1 11{Am}/2', '0{F}/2! 3{F}/1 6{G}/1 8{G}/1 11{G}/2']),
    sub=('Sub Seno', ['0a1/6 8a1/6', '0f1/5 6g1/8']), clap=['....x.......x...'], perc=('Conga', ['......x...x...x.']), perc2=('Shaker', SIX), lead=('M1 Piano 16', ['0e5/1 2e5/1 3c5/2 6a4/1 8c5/2', '0c5/1 2c5/1 3a4/2 6b4/1 8d5/2', '0e5/1 2e5/1 3g5/2 6e5/1 8c5/2', '4a4/1 6b4/1 8c5/1 10b4/1 12g4/3']), brass=('Orch Hit', ['0a3/2!', '', '', '']))
riddim('Noche de Fuego', 'Estilo Night Nurse / Enfermo de Amor (1990)', 88, 58, 'HR16', ['......x.X.......', '......x.X.....x.'], ['........X.......', '........X...x...'], ['x.o.x.o.x.o.x.o.'],
    ('Solid Bass', ['0d2/3! 4f2/2 6g2/2 8a2/4', '0bb1/3! 4d2/2 6f2/2 8c2/3 12e2/2', '0d2/3! 4f2/2 6a2/2 8g2/4', '0g1/3! 4bb1/2 6d2/2 8a1/3 12c#2/2']), ('Piano Skank', off('Dm', 'Bb', 'Dm', 'A')),
    organ=('M1 Organ 2', bub('Dm', 'Bb', 'Dm', 'Gm')), clap=['............o...'], perc=('Rim', ['....x.......x...', '....x.......x.x.']), perc2=('Tom Alto', [EMPTY, EMPTY, EMPTY, '..........x.x.x.']),
    lead=('Lead Sierra Filtrada', ['0a4/3 4d5/2 6e5/2 8f5/5', '0e5/2 2d5/2 4bb4/3 8c5/6', '0a4/3 4d5/2 6f5/2 8g5/5', '0f5/2 2e5/2 4d5/3 8c#5/6']), pad=('Pad PWM', hold('Dm', 'Bb', 'Dm', 'A')), bell=('Piano Electrico FM', ['8{Dm}/6,', '8{C}/6,', '8{Gm}/6,', '8{A}/6,']), fx=dict(reverb=1))
riddim('Ella Escribe', 'Estilo Murder She Wrote (1992)', 96, 58, 'SP1200', ['X...X...X...X...'], ['...X..X....X..X.', '...X..X....X..Xo'], ['..x...x...x...x.'],
    ('Bajo Yard Gordo', ['0g1/4! 6g1/2 8d2/4 14c2/2', '0f1/4! 6f1/2 8c2/3 12bb1/3']), ('U-110 Mute Guitar', ['2{Gm}/1 3{Gm}/1, 6{Gm}/1 10{Gm}/1 11{Gm}/1, 14{Gm}/1', '2{F}/1 3{F}/1, 6{F}/1 10{F}/1 11{F}/1, 14{Bb}/1']), clock=1,
    sub=('Sub Seno', ['0g1/5 8d2/4', '0f1/5 8c2/4']), perc=('Conga', ['x..x..x.x..x..x.']), perc2=('Shaker', EIGHT), clap=['......x.......x.'],
    bell=('U-110 Clean Guitar', ['0d5/2 2bb4/1 3g4/3 8a4/1 10bb4/2', '0c5/2 2a4/1 3f4/3 8g4/4', '0d5/2 2f5/1 3d5/3 8c5/1 10bb4/2', '0a4/2 2bb4/1 3a4/3 8g4/5']), lead=('Lead Triangulo', ['', '', '', '10d5/1 11f5/1 12g5/3']), brass=('Brass Staccato', ['', '14{F}/1', '', '14{F}/1']))
riddim('Calor de Julio', 'Estilo Hot This Year / A Nuh So (1992)', 97, 54, 'DMX', ['X..x..x.X..x..x.'], ['......X.......X.', '......X.....x.Xx'], ['x.x.x.x.x.x.x.x.'],
    ('Bajo CS Resonante', ['0c2/2! 3c2/2 6c2/1 8eb2/2 11f2/2', '0c2/2! 3bb1/2 6g1/1 8bb1/2 11bb1/2 14b1/1']), ('Clavi Skank', ['4{Cm}/1 12{Cm}/1', '4{Cm}/1 12{Bb}/1']), clock=2, clap=['......x.......x.'], perc=('Cencerro', ['x..x..x...x.x...']), perc2=('Tom Bajo', ['...........x..x.', EMPTY]),
    bell=('Metallic Spring', ['0c5/2! 3g4/2 6c5/1 8eb5/2 11d5/2', '0c5/2! 3g4/2 6bb4/1 8g4/4', '0c5/2! 3g4/2 6c5/1 8f5/2 11eb5/2', '0d5/2! 3bb4/2 6c5/4']), lead=('Quack CS', ['', '10c4/1 12eb4/1 14c4/1']), brass=('Metales FM', ['', '', '', '8{Bb}/2 12{Cm}/3!']))
riddim('Semilla Picante', 'Estilo Pepper Seed (1994)', 102, 54, 'MPC60', ['X..X..X...X.X...', 'X..X..X...X.....'], ['....X..X....X...', '....X..X....X.r.'], ['x.x.x.x.x.x.x.x.'],
    ('Sub Pulso', ['0f#1/2! 3f#1/2 6a1/2 10f#1/1 12e1/3', '0f#1/2! 3f#1/2 6c#2/2 10b1/1 12a1/3']), ('M1 Piano Seco', ['0{F#m}/1 6{F#m}/1 10{E}/1', '0{F#m}/1 6{A}/1 10{E}/1 12{E}/1']), sub=('Sub Seno', ['0f#1/5 6a1/4 12e1/3', '0f#1/5 6c#2/4 12a1/3']),
    clap=['....x.......x...'], perc=('Conga', ['x.x..x.x.x..x.x.']), perc2=('Pandereta', ['....x.......x...']), lead=('Stab Analogico', ['', '', '0{F#m}/1! 3{F#m}/1 6{E}/2', '8{E}/1 10{E}/1 12{F#m}/3!']), bell=('FM Marimba', ['0c#5/1 2a4/1 4f#4/1 7a4/1 10c#5/1 12b4/2', '']))
riddim('Vuelta en Moto', 'Estilo Joyride (1996)', 104, 54, 'HR16', ['X...X...X...X...'], ['...X..X....X..X.'], ['x.xox.xox.xox.xo'],
    ('Bajo Synth Proteus', ['0d2/2! 3d2/2 6d2/1 8c2/2 11c2/2 14a1/1', '0bb1/2! 3bb1/2 6bb1/1 8c2/2 11c2/2 14c#2/1']), ('Piano Skank', ['3{Dm}/1 6{Dm}/1 11{C}/1 14{C}/1', '3{Bb}/1 6{Bb}/1 11{C}/1 14{C}/1']), sub=('Sub FM', ['0d2/6 8c2/6', '0bb1/6 8c2/6']),
    clap=['......x.......x.'], perc=('Shaker', SIX), perc2=('Tom Alto', [EMPTY, '........x..x..x.']), pad=('Cuerdas Proteus', hold('Dm', 'Bb', 'Dm', 'C')), lead=('Lead Cuadrada', ['0a4/1 1a4/1 3f4/2 6d4/2 8e4/3', '0f4/1 1f4/1 3d4/2 6f4/2 8g4/4', '0a4/1 1a4/1 3d5/2 6a4/2 8g4/3', '8e4/1 10g4/1 12a4/3']), brass=('Orch Hit', ['0d4/2!', '', '', '']))
riddim('Bogotazo', 'Estilo Bogle (1992)', 96, 56, 'MPC60', ['X..x..x.X..x....', 'X..x..x.X..x..x.'], ['....x...X...x...', '....x...X...x.xx'], ['o.x.o.x.o.x.o.x.'],
    ('Bajo Yard Gordo', ['0e1/3! 3e1/2 8g1/3 11a1/3', '0b1/3! 3a1/2 8g1/3 12d1/3']), ('Organ Bubble', ['2{Em}/1 6{Em}/1 10{Em}/1 14{Em}/1', '2{Em}/1 6{Em}/1 10{D}/1 14{D}/1']), clap=['....o.......o...'], perc=('Conga', ['x..xx.x.x..xx.x.']), perc2=('Cencerro', ['........o.......']),
    brass=('Proteus Brass Section', ['0{Em}/1! 3{Em}/1 6{G}/2', '', '0{Em}/1! 3{Em}/1 6{A}/2', '8{D}/2 12{D}/2']), bell=('Guitarra Picada', ['8b4/1 9d5/1 11e5/2', '0d5/1 1b4/1 3a4/2', '8b4/1 9d5/1 11g5/2', '0e5/1 1d5/1 3b4/2']))
riddim('Hora del Show', 'Estilo Showtime (1997)', 103, 54, 'SP1200', ['X..X..X.X..X..X.'], ['....X.......X...', '....X.......X..X'], ['x.x.x.x.x.x.x.x.'],
    ('Lately Bass', ['0g1/1.5! 3g1/1.5 6g1/1.5 8bb1/2 11c2/2', '0g1/1.5! 3g1/1.5 6f1/1.5 8d2/2 11c2/2 14bb1/1.5']), ('Stab Analogico', ['0{Gm}/1! 3{Gm}/1 6{Gm}/1', '0{Gm}/1! 3{Gm}/1 6{F}/1 11{F}/1']), sub=('Sub Seno', ['0g1/6 8bb1/2.5 11c2/3', '0g1/6 8d2/2.5 11c2/3']), clock=1,
    clap=['....X.......X...'], perc=('Pandereta', ['..x...x...x...x.']), perc2=('Tom Bajo', [EMPTY, EMPTY, EMPTY, 'x..x..x.x.x.x.x.']), brass=('Brass Staccato', ['8{Bb}/1 11{Cm}/2', '', '8{Bb}/1 11{Dm}/2', '14{F}/1']), lead=('Lead Triangulo', ['0d5/3 4bb4/2 6g4/2', '8f4/2 10g4/4', '0d5/3 4f5/2 6d5/2', '8c5/2 10bb4/4']))
riddim('Paso del Pato', 'Estilo Duck Dance (1991)', 95, 54, 'TR707', ['X...X...X...X...', 'X...X...X...X.X.'], ['...X..X....X..X.'], ['x.x.x.x.x.x.x.x.'],
    ('Solid Bass', ['0bb1/2! 3bb1/1 4d2/2 6f2/2 8eb2/2 11eb2/1 12f2/2', '0bb1/2! 3ab1/1 4bb1/2 8f1/2 11ab1/1 12bb1/3']), ('Clavi Skank', ['4{Bb}/1 12{Eb}/1', '4{Bb}/1 12{Ab}/1']), clap=['......x.......x.'], perc=('Conga', ['x.xx..x.x.xx..x.']), perc2=('Pandereta', ['....x.......x...']),
    lead=('Quack Duck', ['0bb3/1! 2bb3/1 3d4/1 6bb3/1 8g3/1 10bb3/1', '0ab3/1! 3f3/1 6ab3/1 8bb3/2', '0bb3/1! 2bb3/1 3f4/1 6d4/1 8eb4/1 10c4/1', '0d4/1! 3c4/1 6ab3/1 8bb3/2']), brass=('M1 Brass 1', ['', '12{Ab}/1 14{Bb}/2', '', '12{Ab}/1 14{Bb}/2']), sfx='Zap Quack')
riddim('Trailer de Oro', 'Estilo Trailer Load a Girls (1991)', 91, 58, 'DMX', ['X.......X..x....', 'X.....x.X..x....'], ['....X.......X...'], ['x.o.x.o.x.o.x.o.'],
    ('Bajo Casio 85', ['0c2/3! 4e2/2 6g2/2 8a2/2 10g2/2 12e2/3', '0f2/3! 4e2/2 6d2/2 8g1/3 12b1/3']), ('Piano Skank', off('C', 'F', 'C', 'G')), clock=2, organ=('M1 Organ 2', bub('C', 'F', 'C', 'G')), clap=['............x...'], perc=('Rim', ['..x..x.......x..']), perc2=('Tom Alto', [EMPTY, EMPTY, EMPTY, '........x.x.x.x.']),
    lead=('Lead Sierra Filtrada', ['0g4/3 4e4/2 6g4/2 8c5/5', '0a4/3 4f4/2 6a4/2 8g4/5', '0g4/3 4e4/2 6g4/2 8e5/5', '0d5/3 4c5/2 6b4/2 8c5/6']), brass=('Metales FM', ['', '', '', '8{G}/2 12{G}/2']))
riddim('Corta Corta', 'Estilo Chop Chop (1995)', 101, 50, 'MPC60', ['X.x...X...X...x.', 'X.x...X...X.....'], ['....X..x.x..X...', '....X..x.x..X.rr'], SIX,
    ('Slap 90', ['0a1/1! 2a1/1 6a1/1 10c2/1 11a1/1 14g1/1', '0a1/1! 2a1/1 6e2/1 10d2/1 11c2/1 14g1/1']), ('M1 Piano Seco', ['0{Am}/.7! 2{Am}/.7 6{Am}/.7 10{Am}/.7', '0{Am}/.7! 2{Am}/.7 6{G}/.7 10{G}/.7 14{G}/.7']), sub=('Sub Seno', ['0a1/3 6a1/3 10c2/3', '0a1/3 6e2/3 10d2/3']),
    clap=['....x.......x...'], perc=('Conga', ['..x..x..x..x.x..']), perc2=('Rim', ['...x...x...x...x']), brass=('Orch Hit', ['0a3/1!', '', '0a3/1! 6a3/1', '12g3/1 14g3/1']), bell=('U-110 Mute Guitar', ['0a4/.8 1a4/.8 3c5/.8 5a4/.8 8g4/.8 9a4/.8', '']))
riddim('Pasaporte Azul', 'Estilo Passport Buddy (1991)', 94, 56, 'HR16', ['X...X...X...X...'], ['...X..X....X..X.', '...X..X....X..r.'], ['..x...x...x...x.'],
    ('Bajo de Goma', ['0e1/3! 3e1/1 6b1/2 8a1/3 12g1/2 14a1/2', '0c2/3! 3c2/1 6b1/2 8a1/3 12d2/3']), ('Piano Skank', up('Em', 'C', 'Em', 'D')), organ=('Organo FM', bub('Em', 'C', 'Em', 'D')), clap=['......x.......x.'], perc=('Shaker', EIGHT), perc2=('Tom Bajo', [EMPTY, EMPTY, EMPTY, '......x..x..x.x.']),
    bell=('FM Marimba', ['0b4/2 3e5/1 6d5/2 8b4/2', '0c5/2 3e5/1 6g5/2 8f#5/2', '0b4/2 3e5/1 6g5/2 8e5/2', '0d5/2 3c5/1 6a4/2 8b4/4']), pad=('D-50 Fantasia', hold('Em', 'C', 'Em', 'D')))
riddim('Veterano', 'Estilo Old Veteran (1995)', 98, 58, 'SP1200', ['X..x..X.X..x..X.'], ['....X.......X...', '....X......xX...'], ['x.x.x.x.x.x.x.x.'],
    ('Bajo Acustico', ['0c2/3! 3c2/2 6g2/2 8eb2/3 11d2/2', '0c2/3! 3bb1/2 6ab1/2 8g1/3 12bb1/2']), ('U-110 Mute Guitar', ['2{Cm}/1 6{Cm}/1 10{Cm}/1 14{Cm}/1', '2{Cm}/1 6{Ab}/1 10{Gm}/1 14{Gm}/1']), clock=1, sub=('Sub Seno', ['0c2/6 8eb2/6', '0c2/5 6ab1/2 8g1/6']),
    perc=('Conga', ['x..x.xx.x..x.xx.']), perc2=('Pandereta', ['....x.......x...']), clap=['....o.......o...'], brass=('Proteus Brass Section', ['0{Cm}/3!', '8{Gm}/2 11{Gm}/2', '0{Cm}/3!', '6{Ab}/1 8{Gm}/2 12{Gm}/3']), bell=('Guitarra Picada', ['0eb5/1 2d5/1 3c5/2 8g4/1 10bb4/1 11c5/2', '', '0eb5/1 2d5/1 3g5/2 8f5/1 10eb5/1 11d5/2', '']))
riddim('Luna de Desierto', 'Estilo Muslim (oriental 1994)', 97, 54, 'TR707', ['X..x..x.X..x..x.', 'X..x..x.X...X...'], ['......X.......X.'], ['x.x.x.x.x.x.x.x.'],
    ('Lately Oscuro', ['0d1/3! 3d1/2 6eb1/2 8d1/3 12a1/2', '0d1/3! 3d1/2 6f#1/2 8g1/2 10f#1/2 12eb1/3']), ('Clavi Skank', ['4{D5}/1 12{D5}/1', '4{D5}/1 12{Eb}/1']), sub=('Sub Seno', ['0d2/6 8d2/4 12a1/3', '0d2/6 8g1/4 12eb2/3']), clap=['......x.......x.'], perc=('Conga', ['x.xx..x.x.xx..x.']), perc2=('Pandereta', ['x..x..x...x.x...']),
    lead=('Lead Triangulo', ['0a4/2 2bb4/1 3a4/1 4g4/2 6f#4/2 8g4/4', '0f#4/2 2eb4/2 4d4/6', '0a4/2 2bb4/1 3c5/1 4bb4/2 6a4/2 8bb4/4', '0a4/1 1g4/1 2f#4/2 4eb4/2 6d4/6']), pad=('Cuerdas Proteus', ['0d4/15.5 0a3/15.5']), bell=('FM Tubular Bell', ['0d4/8', '', '', '8eb4/6']), fx=dict(reverb=1, springDecay=.6))
riddim('Estrella de Cine', 'Estilo Movie Star (1995)', 100, 56, 'MPC60', ['X..X..X.X.......', 'X..X..X.X...x.x.'], ['....X.......X...'], ['x.xox.xox.xox.xo'],
    ('Sub U-110', ['0bb1/2! 3bb1/2 6db2/3 10eb2/2 12f2/2', '0gb1/2! 3gb1/2 6ab1/3 10ab1/2 12a1/2']), ('M1 Piano 16', ['0{Bbm}/2! 6{Bbm}/2 11{Bbm}/1', '0{Gb}/2! 6{Ab}/2 11{Ab}/1']), sub=('Sub Seno', ['0bb1/5 6db2/4 12f2/3', '0gb1/5 6ab1/6']), clap=['....x.......x...'], perc=('Shaker', SIX), perc2=('Conga', ['......x..x....x.']),
    pad=('D-50 Native Dance', hold('Bbm', 'Gb', 'Bbm', 'Ab')), lead=('Piano y Cuerdas', ['0f5/3 4db5/2 6bb4/2 8c5/5', '0db5/3 4bb4/2 6gb4/2 8ab4/5', '0f5/3 4db5/2 6f5/2 8ab5/5', '0gb5/3 4f5/2 6eb5/2 8c5/6']), brass=('Orch Hit', ['', '', '', '12bb3/3!']))
riddim('El Dia mas Largo', 'Estilo Saddest Day (1995)', 98, 58, 'HR16', ['X..X..X...X.....', 'X..X..X...X...x.'], ['....X.......X...', '....X.......X.x.'], ['x.o.x.o.x.o.x.o.'],
    ('Bajo Synth Proteus', ['0c#2/3! 3c#2/2 6b1/2 8b1/3 12g#1/3', '0a1/3! 3a1/2 6b1/2 8b1/3 12b1/2']), ('Piano y Cuerdas', ['0{C#m}/6 8{B}/6', '0{A}/6 8{B}/6']), sub=('Sub FM', ['0c#2/6 8b1/6', '0a1/6 8b1/6']), clap=['....x.......x...'], perc=('Shaker', EIGHT), perc2=('Tom Alto', [EMPTY, EMPTY, EMPTY, '..........x.x.x.']),
    lead=('Lead Sierra Filtrada', ['0g#4/4 4b4/2 6c#5/2 8b4/6', '0a4/4 4g#4/2 6e4/2 8f#4/6', '0g#4/4 4c#5/2 6e5/2 8d#5/6', '0c#5/4 4b4/2 6a4/2 8g#4/6']), pad=('Cuerdas Proteus', hold('C#m', 'A', 'C#m', 'B')), bell=('Piano Electrico FM', ['4{C#m}/3, 12{B}/3,', '4{A}/3, 12{B}/3,']), fx=dict(reverb=3))
riddim('Mango Verde', 'Estilo libre: one drop digital', 78, 62, 'SP1200', ['........X.......', '......o.X.......'], ['........X.......', '........X.....oo'], ['x.x.x.x.x.x.x.xo'],
    ('Sub FM', ['0a1/3! 6c2/2 8e2/4', '0d2/3! 4c2/2 6a1/2 8g1/5', '0a1/3! 6c2/2 8e2/4', '0f1/3! 6g1/2 8g1/3 12b1/3']), ('Piano Skank', off('Am', 'Dm', 'Am', 'G')), clock=1, organ=('Organ Bubble', bub('Am', 'Dm', 'Am', 'G')), perc=('Rim', ['....o..o....o...']), perc2=('Shaker', EIGHT),
    lead=('Lead Triangulo', ['', '8f5/2 10e5/2 12d5/3', '0e5/4 6c5/2 8a4/6', '']), bell=('U-110 Clean Guitar', ['0a3/1 2c4/1 4e4/2', '0d4/1 2f4/1 4a4/2']), brass=('Proteus Brass Section', ['', '', '', '4{G}/2 8{G}/5']), fx=dict(delayFeedback=.55, springDecay=.65, consoleHp=.05))

#=============================================================================== montaje
SENDS = {'skank': dict(reverbSend=.3, delaySend=.12), 'organ': dict(reverbSend=.22, pan=.4), 'brass': dict(reverbSend=.36, delaySend=.22), 'lead': dict(reverbSend=.28, delaySend=.3, pan=.56),
         'bell': dict(reverbSend=.34, delaySend=.28, pan=.42), 'pad': dict(reverbSend=.3), 'bass': {}, 'sub': {}}
SPARE = {'sub': 'Sub Seno', 'organ': 'M1 Organ 2', 'brass': 'Brass Staccato', 'lead': 'Lead Cuadrada', 'bell': 'FM Marimba', 'pad': 'D-50 Fantasia'}
def build(r, vol):
    kit = r['kit']
    ch = [drum(kit, 'Kick'), drum(kit, 'Snare'), drum(kit, 'Clap', reverbSend=.4), drum(kit, 'Hat Cerrado'), drum(kit, 'Hat Abierto')]
    for q, d in ((r['perc'], 'Conga'), (r['perc2'], 'Tom Alto')): ch.append(drum(kit, q[0] if q else d))
    ch.append(inst(r['sfx'], reverbSend=.3))
    for k in ('bass', 'sub', 'skank', 'organ', 'brass', 'lead', 'bell', 'pad'): ch.append(inst(r[k][0] if r[k] else SPARE[k], **SENDS[k]))
    names = [None] * 7 + [r['sfx']] + [(r[k][0] if r[k] else SPARE[k]) for k in ('bass', 'sub', 'skank', 'organ', 'brass', 'lead', 'bell', 'pad')]
    for i, c in enumerate(ch):
        # los canales que el riddim no usa quedan con un sonido listo para tocar
        c['volume'] = vol.get(str(i + 1), round(PV.get(names[i], .8) * .75, 3) if names[i] else .42)
        if i >= 8: c['padNote'] = {8: 36, 9: 36}.get(i, 60)
        if c['engine'] != 'rompler' or i >= 8:
            low = r['bass'][1][0].split()[0]; root = note(re.fullmatch(r'\d+([a-g][#b]?-?\d)/.*', low)[1])
            c['padNote'] = root if i in (8, 9) else 60 + root % 12
    n = 4
    full = {1: beat(r['kick'], n), 2: beat(r['snare'], n), 4: beat(r['hat'], n), 9: line(r['bass'][1], n, 104), 11: line(r['skank'][1], n, 98)}
    if r['clap']: full[3] = beat(r['clap'], n)
    if r['opn']: full[5] = beat(r['opn'], n)
    for i, k in ((6, 'perc'), (7, 'perc2')):
        if r[k]: full[i] = beat(r[k][1], n)
    for i, k in ((10, 'sub'), (12, 'organ'), (13, 'brass'), (14, 'lead'), (15, 'bell'), (16, 'pad')):
        if r[k]: full[i] = line(r[k][1], n, 96)
    pick = lambda *c: {k: v for k, v in full.items() if k in c}
    # remate de caja en el ultimo compas
    end = dict(full); end[2] = [x for x in full[2] if x[0] < 3.5 * 384] + [[int(3.5 * 384) + i * 24, 20, 60, 70 + i * 8] for i in (0, 2, 3, 4, 5, 6, 7)]
    end[1] = [x for x in full[1] if x[0] < 3.75 * 384]
    dub = pick(1, 2, 3, 6, 7, 9, 10); dub[2] = full[2]
    intro = pick(4, 6, 7, 11, 12, 14, 15); intro[1] = [x for x in full[1] if x[0] >= 3 * 384]; intro[2] = end[2][-7:]
    intro[8] = [[0, 96, 60, 110]]
    pats = [('Riddim', full), ('Voz', pick(1, 2, 3, 4, 5, 6, 9, 10, 11, 12)), ('Dub', dub), ('Entrada', intro), ('Remate', end)]
    fx = dict(delayDiv=3, delayFeedback=.45, delayMix=.7, springDecay=.5, springMix=.55, drive=.25, limiter=.45, master=.78); fx.update(r['fx'])
    for c in ch: c.pop('cat', None)
    return dict(format='kingston-1', name=r['name'], style=r['style'], bpm=r['bpm'], clock=r['clock'], swing=r['swing'], swing8=False, effects=fx, channels=ch,
                patterns=[dict(name=a, bars=n, notes={str(k): v for k, v in sorted(b.items()) if v}) for a, b in pats], song=[[3, 1], [0, 2], [1, 3], [4, 1], [2, 2], [0, 2], [1, 2], [2, 1], [4, 1]])
def slug(s): return re.sub(r'[^a-z0-9]+', '_', s.lower()).strip('_')
if __name__ == '__main__':
    vols = json.load(open(sys.argv[1])) if len(sys.argv) > 1 else {}
    PV.update(vols.get('presets', {})); os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT): os.remove(os.path.join(OUT, f))
    for i, r in enumerate(R):
        f = f'{i + 1:02d}_{slug(r["name"])}.json'
        json.dump(build(r, vols.get(f, {})), open(os.path.join(OUT, f), 'w'), separators=(',', ':'))
    pv = vols.get('presets', {})
    pres = [dict(cat=p['cat'], patch={**{a: v for a, v in p.items() if a != 'cat'}, 'name': n, 'volume': pv.get(n, .7)}) for n, p in P.items()]
    for k in KITS:
        for d in DRUMS: pres.append(dict(cat='Bateria ' + k, patch=drum(k, d)))
    json.dump(pres, open(os.path.join(OUT, 'presets.json'), 'w'), separators=(',', ':'))
    print(len(R), 'riddims,', len(pres), 'presets')
