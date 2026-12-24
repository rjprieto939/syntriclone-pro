#!/usr/bin/env python3
"""Riddims y presets de fabrica de la Kingston. Todas las lineas (bajo, acordes, melodias) son originales, escritas
para este instrumento en el estilo que indica cada una. Uso: riddims.py [volumenes.json]  ->  riddims/*.json"""
import json, os, random, re, sys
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
def horns(t):
    m = re.fullmatch(r'([A-G])([#b]?)(.*)', t); r = NAMES[m[1].lower()] + {'#': 1, 'b': -1, '': 0}[m[2]]; q = QUAL[m[3]]
    near = lambda pc, at: min((n for n in range(36, 96) if n % 12 == (r + pc) % 12), key=lambda n: abs(n - at))
    return [near(q[0], 52), near(q[1], 62), near(q[2], 70)]
def line(bars, total, vel=100, low=55, brass=False):
    """'0a2/3 6{Am}/2' = semicorchea, nota o acorde, duracion en semicorcheas; '!' acento, ',' suave"""
    out = []
    for b in range(total):
        for t in bars[b % len(bars)].split():
            m = re.fullmatch(r'(\d+(?:\.\d+)?)(\{[^}]+\}|[a-g][#b]?-?\d)/(\d*\.?\d+)([!,]?)', t); assert m, t
            v = vel + {'!': 16, ',': -28, '': 0}[m[4]]
            for n in ((horns(m[2][1:-1]) if brass else chord(m[2][1:-1], low)) if m[2][0] == '{' else [note(m[2])]):
                out.append([b * 384 + round(float(m[1]) * 24), max(4, round(float(m[3]) * 24) - 2), n, max(1, min(127, v))])
    return sorted(out)
VEL = {'X': 122, 'x': 100, 'o': 72, '.': 0, 'r': -1, **{str(i): 14 + 12 * i for i in range(1, 10)}}      # 1-9: acentos medidos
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
an(B, 'Bajo Yard Seno', mono=True, knobs=dict(x1=TRI, cutoff=.44, reso=0, envAmt=0, attack=.133, decay=.7, sustain=1, release=.19, drive=0, glide=.04))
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
# el D-50 de verdad: cuatro parciales, golpe grabado, anillo, chorus y sala, en estereo (y con tus ROM, sus ondas)
D5 = 'Campanas del D-50'
for n, w, rel, ks in (('Campana D-50', 'Campana de Cristal', .5, 0), ('Arpa Metalica D-50', 'Arpa Metalica', .45, 0), ('Agogo D-50', 'Agogo LA', .34, 0), ('Marimba D-50', 'Marimba LA', .34, 0), ('Vibrafono D-50', 'Vibrafono Vidrio', .5, 0), ('Muelle D-50', 'Muelle Metalico', .4, 0)):
    ro(D5, n, 'D50P/' + w, knobs=dict(sustain=1, release=rel, velocity=.6), eqLow=.3, eqHigh=.55)
SG = 'Sintes y bajos grabados'      # nada calculado: el instrumento de verdad en cinta o en disco. Con tus CD de Akai, un Minimoog, un Jupiter, un Oberheim y un Clavinet
GRABADO = {'Bajo Sub Grabado': ('Bajo Electrico', '3120 BASS #2/MM BASS#01', .5), 'Bajo Moog Grabado': ('Bajo Electrico', '3120 BASS #2/MM BASS#05', .62), 'Bajo Digital Grabado': ('Bajo Electrico', '1132 SYNBASS/DANCE BASS 5', .7), 'Bajo Oscuro Grabado': ('Bajo Electrico', '1132 SYNBASS/DANCE BASS 2', .55),
           'Bajo Solido Grabado': ('Bajo Electrico Corto', '3088 DIGI BS/DIGIT BASS C', .7), 'Bajo Redondo Grabado': ('Bajo Electrico', 'WS3006 HOUSE/TRANS BASS', .58), 'Bajo Fretless Grabado': ('Contrabajo', '3024 BASS #1/ELE BASS 3', .6), 'Bajo Profundo Grabado': ('Bajo Electrico', '3120 BASS #2/MM BASS#03', .48)}
for n, (src, _, cut) in GRABADO.items(): ro(SG, n, 'REAL/' + src, mono=True, eqMid=.44, knobs=dict(sustain=1, release=.16, velocity=.35, cutoff=cut, glide=.03))
TECLA = {'Stab Grabado': ('Metales Cortos', '3034 ANA BRS/JUP-ANA BRAS'), 'Stab Oberheim Grabado': ('Metales Largos', '3034 ANA BRS/OBX-ANA BRAS'), 'Clavi Grabado': ('Piano Electrico CP80', '1081 CLAVI/CLAVINET 1'), 'Piano Electrico Grabado': ('Wurlitzer', '3097 E.PF 3/NORMAL E.PF'), 'Organ Percusivo Grabado': ('Wurlitzer', '3002 ORGAN 1/ATTCK ORGAN'),
         'Lead Moog Grabado': ('Clarinete', '3031 ANA LED/MOG-ANA LEAD'), 'Lead Jupiter Grabado': ('Clarinete', '3031 ANA LED/JUP-ANA LEAD')}
for n, (src, _) in TECLA.items(): ro(SG, n, 'REAL/' + src, knobs=dict(sustain=1, release=.12, velocity=.6))
VO = 'Voces humanas'
ro(VO, 'Voz Aah', 'REAL/Voz Aah', human=.7, knobs=dict(sustain=1, release=.2, velocity=.6), reverbSend=.3); ro(VO, 'Coro Humano', 'REAL/Coro Humano', knobs=dict(sustain=1, release=.3), reverbSend=.4); ro(VO, 'Voz Corta', 'REAL/Voz Corta', knobs=dict(sustain=1, release=.12, velocity=.6), reverbSend=.25, delaySend=.2)
VOCES = (288, 290, 294, 295, 303, 304, 308, 324, 341, 345, 347, 374, 375, 392, 395, 398, 410, 430, 437)      # gritos y frases cortas de tu disco SM_COOK
for q, k in enumerate(VOCES): ro(VO, f'Grito {q + 1}', 'REAL/Voz Corta', rom=f'AKAI/SM_COOK VOX/~{k}_COOK', oneShot=True, knobs=dict(sustain=1, release=.3), reverbSend=.22, delaySend=.4)
MT = 'Mellotron y cinta al reves'
ro(MT, 'Mellotron Flauta', 'REAL/Mellotron Flauta', knobs=dict(sustain=1, release=.12))
ro(MT, 'Mellotron Cuerdas', 'REAL/Mellotron Cuerdas', knobs=dict(sustain=1, release=.16))
ro(MT, 'Mellotron Flauta y Cuerdas', 'REAL/Mellotron Flauta', source2='REAL/Mellotron Cuerdas', knobs=dict(sustain=1, release=.16, x2=.5))
ro(MT, 'Guitarra al Reves', 'REAL/Guitarra al Reves', knobs=dict(sustain=1, release=.06), reverbSend=.3, delaySend=.2)
ro(MT, 'Piano al Reves', 'REAL/Piano al Reves', knobs=dict(sustain=1, release=.06), reverbSend=.3)
for n in ('Platillo al Reves', 'Caja al Reves'): ro('Efectos', n, 'REAL/' + n, oneShot=True, knobs=dict(sustain=1, release=.3))
A = 'Pads y atmosferas'
ro(A, 'D-50 Fantasia', 'D50/Fantasia', knobs=dict(sustain=.9, release=.42), insert=1, insDepth=.35, insMix=.35)
ro(A, 'D-50 Native Dance', 'D50/Native Dance', knobs=dict(sustain=.9, release=.4))
ro(A, 'Cuerdas Proteus', 'PROTEUS/Strings', knobs=dict(attack=.24, sustain=.9, release=.4))
an(A, 'Pad PWM', knobs=dict(x1=PWM, lfoRate=.32, cutoff=.48, reso=.08, attack=.34, sustain=.9, release=.45), insert=6, insDepth=.5, insMix=.6)
# grabaciones reales (reales/), con el color de los samplers de la epoca
T = 'Pianos reales'
ro(T, 'Piano de Cola Real', 'REAL/Piano de Cola', knobs=dict(sustain=1, release=.3), color='asr10')
ro(T, 'Piano House Real', 'REAL/Piano de Cola', knobs=dict(decay=.56, sustain=.35, release=.2), color='asr10', eqLow=.38, eqMid=.54, eqHigh=.62)
ro(T, 'Piano Seco Real', 'REAL/Piano de Cola', knobs=dict(decay=.42, sustain=.1, release=.12), color='mpc60', eqLow=.34, eqHigh=.6)
ro(T, 'Piano Skank Real', 'REAL/Piano de Cola', source2='REAL/Piano Electrico CP80', knobs=dict(decay=.34, sustain=0, release=.1, x2=.45), color='asr10', eqLow=.24, eqHigh=.58)
ro(T, 'Piano CP80 Real', 'REAL/Piano Electrico CP80', knobs=dict(sustain=1, release=.28), insert=1, insRate=.3, insDepth=.35, insMix=.35)
ro(T, 'Piano y Cuerdas Reales', 'REAL/Piano de Cola', source2='REAL/Cuerdas', knobs=dict(sustain=1, release=.36, x2=.4), color='asr10')
ro(T, 'Wurlitzer Real', 'REAL/Wurlitzer', knobs=dict(sustain=1, release=.24, drive=.12), insert=4, insRate=.62, insDepth=.35)
T = 'Guitarras reales'
ro(T, 'Guitarra Limpia Real', 'REAL/Guitarra Limpia', knobs=dict(sustain=1, release=.24), insert=1, insRate=.34, insDepth=.4, insMix=.4, eqLow=.4)
ro(T, 'Guitarra Picada Real', 'REAL/Guitarra Limpia', knobs=dict(decay=.46, sustain=.15, release=.16), insert=1, insRate=.3, insDepth=.3, insMix=.3, eqLow=.34, eqHigh=.56)
ro(T, 'Guitarra Skank Real', 'REAL/Guitarra Limpia', knobs=dict(decay=.24, sustain=0, release=.07, drive=.1), eqLow=.2, eqHigh=.6, color='asr10')
ro(T, 'Guitarra Tapada Real', 'REAL/Guitarra Tapada', knobs=dict(sustain=1, release=.14, drive=.14), eqLow=.44, insert=1, insRate=.3, insDepth=.25, insMix=.25)
T = 'Bajos reales'
ro(T, 'Bajo Electrico Real', 'REAL/Bajo Electrico', mono=True, knobs=dict(sustain=1, release=.14, cutoff=.72, envAmt=.1, fDecay=.4, fSustain=.2, drive=.28), eqLow=.58)
ro(T, 'Bajo Electrico Redondo', 'REAL/Bajo Electrico', mono=True, knobs=dict(sustain=1, release=.16, cutoff=.46, reso=.1, envAmt=.16, fDecay=.36, fSustain=.1, drive=.35, glide=.06), eqLow=.62)
ro(T, 'Bajo Slap Real', 'REAL/Bajo Electrico Corto', mono=True, knobs=dict(sustain=1, release=.1, drive=.2), eqLow=.58, eqHigh=.64, color='mpc60')
ro(T, 'Contrabajo Real', 'REAL/Contrabajo', mono=True, knobs=dict(sustain=1, release=.16, drive=.2), eqLow=.56, color='mpc60')
T = 'Metales reales'
ro(T, 'Metales Cortos Reales', 'REAL/Trio de Vientos', human=.8, knobs=dict(sustain=1, release=.17, velocity=.7))
ro(T, 'Metales Largos Reales', 'REAL/Trio de Vientos', human=1.0, knobs=dict(sustain=1, release=.22, velocity=.7))
ro(T, 'Seccion de Metales', 'REAL/Metales Largos', human=.6, knobs=dict(sustain=1, release=.2))
ro(T, 'Trompeta Real', 'REAL/Trompeta', mono=True, human=1, knobs=dict(velocity=.65, sustain=1, glide=.1, release=.18))
ro(T, 'Trompeta con Sordina', 'REAL/Trompeta con Sordina', mono=True, human=0.9, knobs=dict(velocity=.65, sustain=1, glide=.1, release=.18))
ro(T, 'Trombon Real', 'REAL/Trombon', mono=True, human=1, knobs=dict(velocity=.65, sustain=1, release=.2, glide=.1))
ro(T, 'Trombon con Caida', 'REAL/Trombon Caida', knobs=dict(sustain=1, release=.3))
ro(T, 'Golpe de Orquesta Real', 'REAL/Metales Cortos', source2='REAL/Cuerdas', knobs=dict(decay=.5, sustain=.1, release=.24, x2=.6, drive=.25), color='sp1200', eqLow=.62)
T = 'Vientos reales'
ro(T, 'Saxo Alto Real', 'REAL/Saxo Alto', mono=True, human=1, knobs=dict(velocity=.65, sustain=1, release=.18, glide=.1))
ro(T, 'Saxo Tenor Real', 'REAL/Saxo Tenor', mono=True, human=1, knobs=dict(velocity=.65, sustain=1, release=.18, glide=.1))
ro(T, 'Saxo Tenor Vibrato', 'REAL/Saxo Tenor Vibrato', mono=True, human=0.5, knobs=dict(velocity=.65, sustain=1, glide=.1, release=.2))
ro(T, 'Dos Saxos', 'REAL/Saxo Alto', source2='REAL/Saxo Tenor', human=.9, knobs=dict(velocity=.65, sustain=1, release=.18, x1=0, x2=.75))
ro(T, 'Flauta Real', 'REAL/Flauta', mono=True, human=0.8, knobs=dict(velocity=.65, sustain=1, glide=.1, release=.2))
ro(T, 'Clarinete Real', 'REAL/Clarinete', mono=True, human=0.8, knobs=dict(velocity=.65, sustain=1, release=.2, glide=.1))
ro(T, 'Armonica Real', 'REAL/Armonica', human=0.4, knobs=dict(velocity=.65, sustain=1, glide=.1, release=.18))
T = 'Cuerdas reales'
ro(T, 'Cuerdas Reales', 'REAL/Cuerdas', knobs=dict(attack=.2, sustain=1, release=.42), insert=6, insDepth=.4, insMix=.5)
ro(T, 'Cuerdas Cortas Reales', 'REAL/Cuerdas', source2='REAL/Pizzicato', knobs=dict(decay=.4, sustain=.2, release=.2, x2=.6), insert=6, insDepth=.4, insMix=.4)
ro(T, 'Pizzicato Real', 'REAL/Pizzicato', knobs=dict(sustain=1, release=.3), insert=6, insDepth=.3, insMix=.4)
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
GOLPES = ['Bombo Real', 'Caja Real', 'Rimshot Real', 'Aro Real', 'Flam Real', 'Hat Real', 'Hat Abierto Real', 'Tom Alto Real', 'Tom Bajo Real', 'Platillo Real', 'Ride Real', 'Campana de Ride', 'Conga Abierta', 'Conga Tapada', 'Tumba', 'Bongo Alto', 'Bongo Bajo', 'Timbal Alto', 'Timbal Bajo', 'Pandereta Real',
          'Shaker Real', 'Cabasa', 'Cencerro Real', 'Agogo Alto', 'Agogo Bajo', 'Claves Reales', 'Caja China', 'Guiro', 'Triangulo', 'Vibraslap', 'Silbato',
          'Bombo Yard', 'Bombo Yard Largo', 'Bombo Yard Duro', 'Caja Yard Timbal', 'Caja Yard Seca', 'Caja Yard Alta', 'Palmas Yard', 'Hat Yard', 'Hat Yard Abierto']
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
    R.append(dict(name=name, style=style, bpm=bpm, swing=swing, kit=kit, clock=clock, kick=kick, snare=snare, hat=hat, clap=clap, opn=opn, perc=perc, perc2=perc2, sfx=sfx, bass=bass, sub=sub, skank=skank, organ=organ, brass=brass, lead=lead, bell=bell, pad=pad, fill=fill, fx=fx or {}, mix=mix or {}, grave=False))

OFF = ['..x...x...x...x.']; EIGHT = ['x.o.x.o.x.o.x.o.']; SIX = ['xoxoxoxoxoxoxoxo']
def off(*c, l=1.5): return [' '.join(f'{s}{{{x}}}/{l}' for s in (4, 12)) for x in c]             # skank a tiempo 2 y 4
def bub(*c): return [' '.join(f'{s}{{{x}}}/1' + ('' if s % 4 == 2 else ',') for s in (2, 3, 6, 7, 10, 11, 14, 15)) for x in c]
def up(*c): return [' '.join(f'{s}{{{x}}}/1.2' for s in (2, 6, 10, 14)) for x in c]
def hold(*c): return [f'0{{{x}}}/15.5' for x in c]

# bateria de 1992 medida en un disco: bombo en los cuatro tiempos, caja en 2 y 4, tom en el contratiempo y charles con sus acentos
T92K = ['X...X...X...X...', 'X...X...X...X...', 'X...X...X...X...', 'X...X...X...X.6.']; T92S = ['....X.......X...', '....X.......X...', '....X.......X...', '....X.......X..5']; T92H = ['9.3.859698967596'.replace('698967596', '69.9.7596')]; T92T = ['..X....X..X....X', '..X....X..X....X', '..X....X..X....X', '..X....X..X..5.X']
riddim('Patio Digital', 'Estilo Sleng Teng (digital 1985)', 90, 50, 'DMX', ['X.....x.X.......', 'X.....x.X.....x.'], ['....X.......X...'], EIGHT,
    ('Bajo Casio 85', ['0d2/2 2d2/2, 4a2/2 6d2/2 8f2/2 10f2/2, 12g2/2 14a2/2', '0c2/2 2c2/2, 4g2/2 6c2/2 8e2/2 10e2/2, 12g2/1 13g2/1, 14c3/2', '0d2/2 2d2/2, 4a2/2 6d2/2 8f2/2 10f2/2, 12g2/2 14a2/2', '0bb1/2 2bb1/2, 4f2/2 6bb1/2 8c2/2 10c2/2, 12e2/2 14c2/2']),
    ('Clavi Skank', off('Dm', 'C', 'Dm', 'C')), clock=2, clap=['............x..o'], perc=('Cencerro', ['..........o...o.', EMPTY]), perc2=('Tom Bajo', [EMPTY, EMPTY, EMPTY, '..........x.xx..']),
    organ=('Organo FM', bub('Dm', 'C', 'Dm', 'Bb')), lead=('Lead Cuadrada', ['0a4/2 3f4/1 4g4/2 7a4/3', '2g4/2 4e4/2 6c4/4', '0d5/2 3c5/1 4a4/2 6f4/2 8g4/4', EMPTY.replace('.', '') + '4f4/2 6e4/2 8c4/6']), bell=('Agogo FM', ['12d5/2 14f5/2', '', '12a5/2 14g5/2', '']), pad=('Pad PWM', ['0{Dm}/15.5', '0{C}/15.5', '0{Dm}/15.5', '0{Bb}/7.5 8{C}/7.5']), sfx='Laser')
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
    sub=('Sub Seno', ['0f1/6 8f1/6', '0f1/6 10gb1/2 12f1/3']), perc=('Conga', ['x..x..x.x..x..x.']), perc2=('Tom Alto', [EMPTY, '..........x.xx..']), clap=['...o..x....o..x.'], bell=('FM Tubular Bell', ['0f4/8', '', '0ab4/8', '10gb4/2 12f4/4']),
    brass=('Orch Hit', ['0f3/3!', '', '', '14f3/2']), pad=('Cuerdas Proteus', ['0{Fm}/15.5']), sfx='Rewind', fx=dict(springDecay=.65))
riddim('Accion Directa', 'Estilo Action (1993)', 100, 56, 'MPC60', ['X..X..X.....X...', 'X..X..X.......x.'], ['....X.......X..x', '....X..x....X...'], ['x.x.x.x.x.x.x.x.'],
    ('Sub U-110', ['0e1/2! 3e1/2 6g1/3 10e1/2', '0e1/2! 3e1/2 6d1/3 12b1/2 14d2/1.5']), ('M1 Piano Seco', ['0{Em}/1! 3{Em}/1 6{Em}/2 10{D}/1', '0{Em}/1! 3{Em}/1 6{G}/2 11{D}/1 14{D}/1']),
    sub=('Sub Seno', ['0e1/2.5 3e1/2.5 6g1/3', '0e1/2.5 3e1/2.5 6d1/3']), clap=['....x.......x...'], perc=('Shaker', SIX), perc2=('Conga', ['..........x..x..', '......x...x.x...']), opn=['..............x.', EMPTY],
    brass=('Proteus Brass Section', ['', '6{G}/1! 8{G}/1 11{D}/2', '', '0{Em}/1! 3{Em}/1']), lead=('M1 Piano 16', ['', '', '0b4/1 2g4/1 3e4/2 6d4/2 8e4/3', '']), sfx='Air Horn')
riddim('Pega Pega', 'Estilo Stick It Up (1991)', 98, 54, 'SP1200', ['X...X...X...X...', 'X...X...X...X.x.'], ['...X..X....X..X.'], ['x.x.x.x.x.x.x.x.'],
    ('Bajo de Goma', ['0c2/2! 2c2/1 3eb2/2 6c2/1 8g1/2! 10bb1/2 12c2/2', '0c2/2! 2c2/1 3eb2/2 6f2/2 8g2/1 10f2/1 11eb2/2 14bb1/2']), ('Piano Skank', up('Cm', 'Bb')), clock=1, clap=['......x.......x.'],
    perc=('Pandereta', ['....x.......x...']), perc2=('Tom Bajo', [EMPTY, EMPTY, EMPTY, '........x..x..x.']), organ=('Organ Bubble', bub('Cm', 'Bb')), brass=('M1 Brass 1', ['', '', '', '8{Bb}/1 11{Bb}/1 14{Cm}/2!']), bell=('FM Marimba', ['0g4/1 3c5/1 6eb5/1 8d5/1 11bb4/1', '', '0g4/1 3c5/1 6f5/1 8eb5/1 11c5/1', '']))
riddim('Rueda Fuera', 'Estilo Rod Out (1992)', 97, 50, 'MPC60', T92K, T92S, T92H,
    ('Sub Pulso', ['0a1/2! 3a1/2 6a1/2 10c2/2 12d2/2', '0f1/2! 3f1/2 6g1/2 10g1/2 14g1/1']), ('M1 Piano 16', ['0{Am}/2! 3{Am}/1 6{Am}/1 8{Am}/1 11{Am}/2', '0{F}/2! 3{F}/1 6{G}/1 8{G}/1 11{G}/2']),
    sub=('Sub Seno', ['0a1/6 8a1/6', '0f1/5 6g1/8']), clap=['....x.......x...'], perc=('Tom de Yard', T92T), perc2=None, lead=('M1 Piano 16', ['0e5/1 2e5/1 3c5/2 6a4/1 8c5/2', '0c5/1 2c5/1 3a4/2 6b4/1 8d5/2', '0e5/1 2e5/1 3g5/2 6e5/1 8c5/2', '4a4/1 6b4/1 8c5/1 10b4/1 12g4/3']), brass=('Orch Hit', ['0a3/2!', '', '', '']))
riddim('Noche de Fuego', 'Estilo Night Nurse / Enfermo de Amor (1990)', 88, 58, 'HR16', ['......x.X.......', '......x.X.....x.'], ['........X.......', '........X...x...'], ['x.o.x.o.x.o.x.o.'],
    ('Solid Bass', ['0d2/3! 4f2/2 6g2/2 8a2/4', '0bb1/3! 4d2/2 6f2/2 8c2/3 12e2/2', '0d2/3! 4f2/2 6a2/2 8g2/4', '0g1/3! 4bb1/2 6d2/2 8a1/3 12c#2/2']), ('Piano Skank', off('Dm', 'Bb', 'Dm') + ['4{Gm}/1.5 12{A}/1.5']),
    organ=('M1 Organ 2', bub('Dm', 'Bb', 'Dm') + ['2{Gm}/1 3{Gm}/1, 6{Gm}/1 7{Gm}/1, 10{A}/1 11{A}/1, 14{A}/1 15{A}/1,']), clap=['............o...'], perc=('Rim', ['....x.......x...', '....x.......x.x.']), perc2=('Tom Alto', [EMPTY, EMPTY, EMPTY, '..........x.x.x.']),
    lead=('Lead Sierra Filtrada', ['0a4/3 4d5/2 6e5/2 8f5/5', '0e5/2 2d5/2 4bb4/3 8c5/6', '0a4/3 4d5/2 6f5/2 8g5/5', '0f5/2 2e5/2 4d5/3 8c#5/6']), pad=('Pad PWM', hold('Dm', 'Bb', 'Dm') + ['0{Gm}/7.5 8{A}/7.5']), bell=('Piano Electrico FM', ['8{Dm}/6,', '8{C}/6,', '8{Gm}/6,', '8{A}/6,']), fx=dict(reverb=1))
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
    clap=['......x.......x.'], perc=('Shaker', SIX), perc2=('Tom Alto', [EMPTY, '........x..x..x.']), pad=('Cuerdas Proteus', ['0{Dm}/7.5 8{C}/7.5', '0{Bb}/7.5 8{C}/7.5']), lead=('Lead Cuadrada', ['0a4/1 1a4/1 3f4/2 6d4/2 8e4/3', '0f4/1 1f4/1 3d4/2 6f4/2 8g4/4', '0a4/1 1a4/1 3d5/2 6a4/2 8g4/3', '8e4/1 10g4/1 12a4/3']), brass=('Orch Hit', ['0d4/2!', '', '', '']))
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
    lead=('Lead Sierra Filtrada', ['0g4/3 4e4/2 6g4/2 8c5/5', '0a4/3 4f4/2 6a4/2 8g4/5', '0g4/3 4e4/2 6g4/2 8e5/5', '0c5/3 4d5/2 6c5/2 8b4/3 12d5/3']), brass=('Metales FM', ['', '', '', '8{G}/2 12{G}/2']))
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
    pad=('D-50 Native Dance', ['0{Bbm}/15.5', '0{Gb}/5.5 6{Ab}/9.5']), lead=('Piano y Cuerdas', ['0f5/3 4db5/2 6bb4/2 8c5/5', '0db5/3 4bb4/2 6gb4/2 8ab4/5', '0f5/3 4db5/2 6f5/2 8ab5/5', '0gb5/3 4f5/2 6eb5/2 8c5/6']), brass=('Orch Hit', ['', '', '', '12ab3/3!']))
riddim('El Dia mas Largo', 'Estilo Saddest Day (1995)', 98, 58, 'HR16', ['X..X..X...X.....', 'X..X..X...X...x.'], ['....X.......X...', '....X.......X.x.'], ['x.o.x.o.x.o.x.o.'],
    ('Bajo Synth Proteus', ['0c#2/3! 3c#2/2 6b1/2 8b1/3 12g#1/3', '0a1/3! 3a1/2 6b1/2 8b1/3 12b1/2']), ('Piano y Cuerdas', ['0{C#m}/6 8{B}/6', '0{A}/6 8{B}/6']), sub=('Sub FM', ['0c#2/6 8b1/6', '0a1/6 8b1/6']), clap=['....x.......x...'], perc=('Shaker', EIGHT), perc2=('Tom Alto', [EMPTY, EMPTY, EMPTY, '..........x.x.x.']),
    lead=('Lead Sierra Filtrada', ['0g#4/4 4b4/2 6c#5/2 8b4/6', '0a4/4 4g#4/2 6e4/2 8f#4/6', '0g#4/4 4c#5/2 6e5/2 8d#5/6', '0c#5/4 4b4/2 6a4/2 8g#4/6']), pad=('Cuerdas Proteus', ['0{C#m}/7.5 8{B}/7.5', '0{A}/7.5 8{B}/7.5']), bell=('Piano Electrico FM', ['4{C#m}/3, 12{B}/3,', '4{A}/3, 12{B}/3,']), fx=dict(reverb=3))
riddim('Mango Verde', 'Estilo libre: one drop digital', 78, 62, 'SP1200', ['........X.......', '......o.X.......'], ['........X.......', '........X.....oo'], ['x.x.x.x.x.x.x.xo'],
    ('Sub FM', ['0a1/3! 6c2/2 8e2/4', '0d2/3! 4c2/2 6a1/2 8g1/5', '0a1/3! 6c2/2 8e2/4', '0f1/3! 6g1/2 8g1/3 12b1/3']), ('Piano Skank', off('Am', 'Dm', 'Am', 'G')), clock=1, organ=('Organ Bubble', bub('Am', 'Dm', 'Am', 'G')), perc=('Rim', ['....o..o....o...']), perc2=('Shaker', EIGHT),
    lead=('Lead Triangulo', ['', '8f5/2 10e5/2 12d5/3', '0e5/4 6c5/2 8a4/6', '']), bell=('U-110 Clean Guitar', ['0a3/1 2c4/1 4e4/2', '0d4/1 2f4/1 4a4/2']), brass=('Proteus Brass Section', ['', '', '', '4{G}/2 8{G}/5']), fx=dict(delayFeedback=.55, springDecay=.65, consoleHp=.05))

#=============================================================================== los cinco nuevos
def pick(chords, steps=(0, 2, 3, 6, 8, 10, 11, 14), order=(0, 2, 1, 2), low=50, l=.8):
    """linea picada de guitarra o piano con las notas del acorde"""
    out = []
    for c in chords:
        cs = c.split('+'); t = []
        for i, s in enumerate(steps):
            v = chord(cs[0] if s < 8 or len(cs) < 2 else cs[1], low); n = v[order[i % len(order)] % len(v)]
            t.append(f'{s}{"c c# d eb e f f# g ab a bb b".split()[n % 12]}{n // 12 - 1}/{l}' + ('' if s % 4 == 0 else ','))
        out.append(' '.join(t))
    return out
def sk(*c, at=(4, 12), l=.9):      # rasgueo de guitarra: 'Am+G' cambia a mitad de compas; con su golpe flojo detras
    return [' '.join(f'{s}{{{(q.split("+") * 2)[0 if s < 8 else 1]}}}/{l} {s + 1}{{{(q.split("+") * 2)[0 if s < 8 else 1]}}}/.5,' for s in at) for q in c]
def hits(steps, *c, l=1): return [' '.join(f'{s}{{{(q.split("+") * 2)[0 if s < 8 else 1]}}}/{l}' + ('!' if i == 0 else '') for i, s in enumerate(steps)) for q in c]

riddim('Reina de la Loma', 'Estilo Rich Girl (1993)', 101, 56, 'MPC60', ['X..X..X...X.....', 'X..X..X...X..x..'], ['....X.......X...', '....X.......X..x'], ['x.xxx.xxx.xxx.xx'],
    ('Bajo Electrico Real', ['0g1/2! 3g1/2 6bb1/2 8d2/2 11c2/2 14bb1/1.5', '0eb1/2! 3eb1/2 6g1/2 8f1/2 11f1/2 14f#1/1.5', '0g1/2! 3g1/2 6d2/2 8c2/2 11bb1/2 14a1/1.5', '0c2/2! 3c2/2 6bb1/2 8a1/3 12d1/3']),
    ('Piano House Real', hits((0, 3, 6, 11), 'Gm+Gm', 'Eb+F', 'Gm+Gm', 'Cm+D')), sub=('Sub Seno', ['0g1/6 8d2/3 11c2/4', '0eb1/6 8f1/7', '0g1/6 8c2/3 11bb1/4', '0c2/6 8d1/7']), clap=['....x.......x...'],
    perc=('Conga', ['..x.x.x...x.x.xx']), perc2=('Pandereta', ['..o.x.o...o.x.o.']), organ=('Guitarra Tapada Real', pick(['Gm', 'Eb+F', 'Gm', 'Cm+D'])),
    lead=('Clarinete Real', ['0g4/1.5 2a4/1 3bb4/2 6d5/1.5 8c5/2 11a4/2 14g4/1.5', '2g4/1 3bb4/2 6g4/1.5 8f4/2 11a4/4', '0d5/2 3c5/1 4bb4/1.5 6a4/1.5 8g4/2 11bb4/1 12d5/3', '0eb5/2 3d5/1 4c5/1.5 6bb4/1.5 8a4/2 11f#4/4'], '11110000'),
    brass=('Metales Cortos Reales', ['', '11{F}/1! 14{F}/1', '', '8{D}/1! 11{D}/1 14{D}/1'], '11111111'), bell=('Trompeta Real', ['0bb4/3! 4a4/1 6g4/1.5 8d5/5', '0g4/1.5 2bb4/1.5 4eb5/3 8c5/3 12a4/3', '0bb4/3! 4c5/1 6d5/1.5 8f5/3 12d5/3', '0c5/1.5 2d5/1.5 4eb5/3 8d5/6'], '00001111'), pad=('Cuerdas Reales', ['0{Gm}/15.5', '0{Eb}/7.5 8{F}/7.5', '0{Gm}/15.5', '0{Cm}/7.5 8{D}/7.5']), fx=dict(reverb=2))
riddim('Arco del Son', 'Estilo Son Bow (1990)', 94, 54, 'HR16', ['X...X...X...X...', 'X...X...X..xX...'], ['...X..X....X..X.', '...X..X....X..Xo'], ['..x...x...x...x.'],
    ('Bajo CS Resonante', ['0e1/2! 3e1/1.5 6g1/1.5 8b1/2 11a1/1.5 14g1/1.5', '0e1/2! 3e1/1.5 6d1/1.5 8d1/2 11f#1/1.5 14g1/1']), ('Piano Skank Real', hits((3, 6, 11, 14), 'Em+Em', 'Em+D')), sub=('Bajo Electrico Redondo', ['0e1/5 8b1/3 11a1/4', '0e1/5 8d1/6']),
    clap=['......x.......x.'], perc=('Conga', ['x..x..x.x.xx..x.']), perc2=('Tom Bajo', ['x.......x.......']), organ=('Guitarra Tapada Real', pick(['Em', 'Em+D'], (0, 3, 4, 6, 8, 11, 12, 14), (0, 1, 2, 1))),
    lead=('Quack Duck', ['0e3/1! 3g3/1 6e3/1 8b3/1.5', '3a3/1 6f#3/1 8d3/1.5', '0e3/1! 3g3/1 6b3/1 8d4/1.5 11b3/1', '3a3/1 6g3/1 8e3/2'], '11110011'), brass=('Metales Cortos Reales', ['', '', '', '8{D}/1! 11{D}/1 14{Em}/1.5!']),
    bell=('Trombon Real', ['0e3/3! 4g3/2 6b3/2 8a3/5', '0f#3/2 3a3/2 6g3/2 8d3/5', '0e3/3! 4g3/2 6b3/2 8d4/5', '0c4/2 3b3/2 6a3/2 8g3/2 11f#3/1 12e3/3.5'], '00001111'), pad=('Guitarra Skank Real', sk('Em', 'Em+D')), sfx='Zap Quack')
riddim('Bolsillo Pesado', 'Estilo Gun in a Baggy (1989)', 97, 54, 'DMX', ['X..x..X...x.....', 'X..x..X...x..x..'], ['......X.......X.', '......X.......Xo'], ['x...x...x...x...'],
    ('Solid Bass', ['0bb1/2.5! 3bb1/2 6db2/1.5 10ab1/2 12bb1/3', '0bb1/2.5! 3f1/2 6ab1/1.5 10ab1/1.5 12a1/1.5 14bb1/1']), ('Piano Seco Real', ['4{Bbm}/1! 12{Bbm}/1', '4{Bbm}/1! 12{Ab}/1']), clock=2, sub=('Bajo Electrico Redondo', ['0bb1/5 10ab1/2 12bb1/3', '0bb1/5 10ab1/5']),
    clap=['......x.......x.'], perc=('Conga', ['x..x..x...x.x.x.', 'x..x..x...xxx.x.']), perc2=('Cencerro', ['..........x.....']), brass=('Golpe de Orquesta Real', ['0{Bbm}/2!', '', '', '14{Ab}/1!']), organ=('Guitarra Skank Real', sk('Bbm', 'Bbm+Ab')),
    lead=('Quack CS', ['8bb3/1 10db4/1 11bb3/1', '', '8f4/1 10eb4/1 11db4/1', '0bb3/1 3ab3/1'], '11110011'), bell=('Saxo Tenor Real', ['0f4/1.5! 3db4/1 6bb3/1.5', '8ab3/1.5 10bb3/1.5 12db4/3', '0f4/1.5! 3ab4/1 6f4/1.5 10eb4/1.5', '0db4/2 3c4/1 4ab3/1.5 8bb3/5'], '00001111'), pad=('Cuerdas Reales', ['', '', '0{Bbm}/15.5', '0{Bbm}/7.5 8{Ab}/7.5']), sfx='Rewind')
riddim('Opera del Puerto', 'Estilo Fade Away (1998)', 99, 54, 'SP1200', ['X..X..X.X..X....', 'X..X..X.X..X..x.'], ['....X.......X...', '....X.......X.xx'], ['x.x.x.x.x.x.x.x.'],
    ('Bajo Yard Seno', ['0d1/2.5! 3d1/2 6f1/1.5 8a1/3 12d2/2', '0bb1/2.5! 3bb1/2 6a1/1.5 8f1/3 12bb1/2', '0f1/2.5! 3f1/2 6a1/1.5 8c2/3 12a1/2', '0c2/2.5! 3c2/2 6bb1/1.5 8g1/3 12c#2/2']),
    ('Pizzicato Real', ['0a4/1 2f4/1 3d5/1 6a4/1 8f5/1 10d5/1 11a4/1 14e5/1', '0bb4/1 2f4/1 3d5/1 6bb4/1 8g5/1 10f5/1 11d5/1 14bb4/1', '0c5/1 2a4/1 3f5/1 6c5/1 8a5/1 10f5/1 11c5/1 14g5/1', '0e5/1 2c5/1 3g4/1 6e5/1 8bb4/1 10g4/1 11e5/1 14c#5/1']), sub=('Sub Seno', ['0d2/6 8a1/6', '0bb1/6 8f1/6', '0f1/6 8c2/6', '0c2/6 8g1/6']),
    clap=['....x.......x...'], perc=('Shaker', SIX), perc2=('Conga', ['..x..x..x.x..x.x']), organ=('Piano CP80 Real', hits((0, 6, 11), 'Dm+Dm', 'Bb+Bb', 'F+F', 'C+A', l=2)), brass=('Metales Largos Reales', ['', '', '0{F}/3! 6{F}/1.5', '0{C}/3! 8{A}/5'], '00110011'),
    lead=('Flauta Real', ['0d5/5 6e5/1.5 8f5/6', '0d5/3 4c5/3 8bb4/6', '0c5/5 6d5/1.5 8f5/6', '0g5/3 4e5/3 8c#5/6'], '00001111'), bell=('Cuerdas Cortas Reales', hits((0, 3, 8, 11), 'Dm+Dm', 'Bb+Bb', 'F+F', 'C+A')), pad=('Cuerdas Reales', ['0{Dm}/15.5', '0{Bb}/15.5', '0{F}/15.5', '0{C}/7.5 8{A}/7.5']), fx=dict(reverb=1))
riddim('Vecina de Arriba', 'Estilo Mi Vecina (reggae en espanol)', 96, 56, 'TR707', ['X...X...X...X...', 'X...X...X...X.x.'], ['...X..X....X..X.', '...X..X....X..r.'], ['x.x.x.x.x.x.x.x.'],
    ('Bajo Electrico Real', ['0a1/2.5! 3a1/2 6c2/1.5 8e2/2.5 11d2/2 14c2/1.5', '0f1/2.5! 3f1/2 6a1/1.5 8g1/2.5 11g1/2 14g#1/1.5']), ('Guitarra Skank Real', sk('Am', 'F+G', at=(2, 6, 10, 14))), sub=('Sub Seno', ['0a1/6 8e2/6', '0f1/6 8g1/6']),
    clap=['......x.......x.'], perc=('Conga', ['x.xx..x.x.xx..xx']), perc2=('Shaker', EIGHT), organ=('Piano House Real', ['0a4/1 0e5/1 3c5/1 5a4/1 6e5/1 8c5/1 8a5/1 11e5/1 13c5/1 14a4/1', '0a4/1 0f5/1 3c5/1 5a4/1 6f5/1 8b4/1 8g5/1 11d5/1 13b4/1 14g#4/1']),
    lead=('Saxo Alto Real', ['0e5/1.5 2d5/1 3c5/2 6a4/2', '4a4/1 6c5/1.5 8d5/2 11b4/3', '0e5/1.5 2g5/1 3e5/2 6d5/2 8c5/3', '0a4/1.5 2c5/1 3a4/2 6g4/1.5 8b4/5'], '11110000'), brass=('Metales Cortos Reales', ['', '8{G}/1! 11{G}/1 14{G}/1', '', '8{G}/1! 10{G}/1 12{E}/2!']),
    bell=('Trompeta Real', ['0c5/3! 4e5/2 6a5/2 8g5/2 11e5/3', '0f5/2 3e5/1 4c5/3 8d5/6', '0c5/3! 4e5/2 6a5/2 8b5/2 11a5/3', '0a5/2 3f5/1 4c5/3 8b4/3 12e5/3'], '00001111'), pad=('Cuerdas Reales', ['0{Am}/15.5', '0{F}/7.5 8{G}/7.5', '0{Am}/15.5', '0{F}/7.5 8{G}/3.5 12{E}/3.8']), sfx='Air Horn')

#=============================================================================== orquestacion con instrumentos reales
REAL = {'Bajo Yard Seno': 'Bajo Sub Grabado', 'Sub U-110': 'Bajo Sub Grabado', 'Bajo Yard Gordo': 'Bajo Sub Grabado', 'Sub Pulso': 'Bajo Profundo Grabado', 'Bajo CS Resonante': 'Bajo Moog Grabado', 'Lately Bass': 'Bajo Digital Grabado', 'Bajo Synth Proteus': 'Bajo Digital Grabado', 'Lately Oscuro': 'Bajo Oscuro Grabado', 'Solid Bass': 'Bajo Solido Grabado',
        'Bajo de Goma': 'Bajo Redondo Grabado', 'Bajo Casio 85': 'Bajo Fretless Grabado', 'Sub FM': 'Bajo Profundo Grabado', 'Stab Analogico': 'Stab Grabado', 'Clavi Skank': 'Clavi Grabado', 'Piano Electrico FM': 'Piano Electrico Grabado', 'Organo FM': 'Organ Percusivo Grabado', 'Quack CS': 'Lead Moog Grabado', 'Quack Duck': 'Lead Moog Grabado', 'Lead Cuadrada': 'Lead Jupiter Grabado', 'Lead Triangulo': 'Lead Moog Grabado', 'Lead Sierra Filtrada': 'Lead Jupiter Grabado', 'FM Tubular Bell': 'Campana D-50', 'Metallic Spring': 'Muelle D-50', 'Agogo FM': 'Agogo D-50', 'FM Marimba': 'Marimba D-50', 'M1 Piano 16': 'Piano House Real', 'M1 Piano Seco': 'Piano Seco Real', 'Piano Skank': 'Piano Skank Real', 'Piano y Cuerdas': 'Piano y Cuerdas Reales', 'Slap 90': 'Bajo Slap Real', 'Bajo Acustico': 'Contrabajo Real',
        'M1 Brass 1': 'Metales Cortos Reales', 'Brass Staccato': 'Metales Cortos Reales', 'Proteus Brass Section': 'Metales Largos Reales', 'Metales FM': 'Metales Cortos Reales', 'Orch Hit': 'Golpe de Orquesta Real', 'U-110 Mute Guitar': 'Guitarra Tapada Real', 'U-110 Clean Guitar': 'Guitarra Limpia Real', 'Guitarra Picada': 'Guitarra Picada Real', 'Cuerdas Proteus': 'Cuerdas Reales'}
LEAD = '11110000'; WIND = '00001111'      # la melodia canta los cuatro primeros compases y los vientos contestan los otros cuatro
def mas(name, **k):
    r = next(r for r in R if r['name'] == name)
    for a, v in k.items():
        assert a == 'swap' or r[a] is None, (name, a)
        if a == 'swap': r.update(v)
        else: r[a] = v
    if r['lead'] and len(r['lead']) == 2: r['lead'] = (*r['lead'], '11110011')
GT, GS, GP, GL = 'Guitarra Tapada Real', 'Guitarra Skank Real', 'Guitarra Picada Real', 'Guitarra Limpia Real'
mas('Patio Digital', sub=(GS, sk('Dm', 'C', 'Dm', 'Bb')), brass=('Saxo Tenor Real', ['0f4/3! 4e4/1.5 6d4/1.5 8a4/5', '0g4/3 4e4/2 8c4/5', '0a4/3! 4g4/1.5 6f4/1.5 8d4/5', '0bb3/2 3d4/2 6f4/1.5 8e4/5'], WIND))
mas('Muelle 7', sub=('Piano CP80 Real', ['', '8{F}/3', '', '8{F}/3']), organ=(GT, pick(['Gm', 'F+Gm', 'Gm', 'Cm+F'], (0, 3, 6, 8, 10, 12), (0, 2, 1))), pad=('Trombon Real', ['0g3/2! 3bb3/1.5 6d4/2 10c4/2', '0a3/2 3f3/1.5 6g3/5', '0g3/2! 3bb3/1.5 6d4/2 10f4/2', '0eb4/2 3d4/1.5 6c4/2 8a3/2 12g3/3.5'], WIND))
mas('Poco Yard', sub=('Sub Seno', ['0a1/6 8a1/3 11g1/4', '0a1/6 8d2/3 11c2/4']), organ=(GT, pick(['Am+G', 'Am+F'], (0, 2, 3, 6, 8, 11, 14), (0, 2, 1, 0))), pad=('Dos Saxos', ['0a4/1.5! 3a4/1 6c5/1.5 8b4/2 11g4/3', '0a4/1.5 3e4/1 6g4/1.5 8a4/5', '0a4/1.5! 3a4/1 6e5/1.5 8d5/2 11b4/3', '0c5/1.5 3b4/1 6a4/1.5 8g4/2 11a4/4'], WIND))
mas('Poco de Medianoche', lead=('Trompeta con Sordina', ['0c5/4 6ab4/2 8f4/6', '4gb4/1 6ab4/2 8c5/5', '0f5/4 6eb5/2 8c5/6', '0db5/3 4c5/2 8f4/6'], WIND), organ=(GP, pick(['Fm', 'Fm', 'Fm', 'Fm+Gb'], (0, 3, 6, 10, 12), (0, 1, 2))))
mas('Accion Directa', bell=(GP, pick(['Em', 'Em+D', 'Em', 'G+D'], (0, 3, 6, 8, 10, 13, 14), (2, 1, 0))), organ=('Trompeta Real', ['0b4/2! 3e5/1.5 6d5/1.5 8b4/4', '2a4/1 4b4/1 6d5/3 10a4/4', '0b4/2! 3e5/1.5 6g5/1.5 8f#5/4', '0e5/2 3d5/1.5 6b4/1.5 8a4/2 11g4/1 12e4/3.5'], WIND), pad=('Cuerdas Reales', ['0{Em}/9.5 10{D}/5.5', '0{Em}/5.5 6{G}/4.5 11{D}/4.8']))
mas('Pega Pega', sub=('Sub Seno', ['0c2/5 6c2/2 8g1/6', '0c2/5 6f2/4 11eb2/4']), lead=('Saxo Alto Real', ['0c5/2! 3eb5/1.5 6d5/1.5 8c5/2 11bb4/3', '0g4/2 3bb4/1.5 6c5/6', '0c5/2! 3eb5/1.5 6f5/1.5 8g5/2 11f5/3', '0eb5/2 3d5/1.5 6bb4/1.5 8c5/6'], WIND), pad=(GT, pick(['Cm', 'Bb'], (0, 2, 4, 6, 8, 10, 12, 14), (0, 1, 2, 1))))
mas('Rueda Fuera', swap=dict(lead=('Piano de Cola Real', ['0e5/1 2e5/1 3c5/2 6a4/1 8c5/2', '0c5/1 2c5/1 3a4/2 6b4/1 8d5/2', '0e5/1 2e5/1 3g5/2 6e5/1 8c5/2', '4a4/1 6b4/1 8c5/1 10b4/1 12g4/3'])), organ=(GT, pick(['Am', 'F+G'], (0, 2, 3, 6, 8, 10, 11, 14), (0, 2, 1, 2))), bell=('Metales Cortos Reales', ['', '8{G}/1! 11{G}/1', '0{Am}/1!', '8{G}/1! 10{G}/1 11{G}/1 14{Am}/1.5!']), pad=('Saxo Tenor Real', ['0a3/2! 3c4/1.5 6e4/1.5 8d4/4', '0c4/2 3a3/1.5 6b3/1.5 8g3/5', '0a3/2! 3c4/1.5 6e4/1.5 8g4/4', '0f4/2 3e4/1.5 6d4/1.5 8b3/2 11g3/1 12a3/3.5'], WIND))
mas('Noche de Fuego', sub=(GL, pick(['Dm', 'Bb', 'Dm', 'Gm+A'], (0, 3, 6, 8, 11, 14), (0, 1, 2, 1), l=2)), brass=('Saxo Tenor Vibrato', ['0f4/5 6e4/1.5 8d4/6', '0f4/3 4g4/3 8e4/6', '0a4/5 6g4/1.5 8f4/6', '0g4/3 4f4/3 8c#4/2 10e4/5'], WIND))
mas('Ella Escribe', organ=('Piano Skank Real', sk('Gm', 'F+Bb', at=(4, 12))), pad=('Trompeta Real', ['0g4/3! 4bb4/1.5 6d5/1.5 8c5/5', '0a4/3 4c5/1.5 6a4/1.5 8bb4/5', '0g4/3! 4bb4/1.5 6d5/1.5 8f5/5', '0eb5/3 4d5/1.5 6c5/1.5 8bb4/2 10a4/1.5 12g4/3.5'], WIND))
mas('Calor de Julio', sub=('Sub Seno', ['0c2/7 8eb2/3 11f2/4', '0c2/5 6g1/2 8bb1/7']), organ=('Piano House Real', hits((3, 6, 11), 'Cm', 'Cm+Bb')), pad=(GT, pick(['Cm', 'Cm+Bb'], (0, 1, 3, 6, 8, 9, 11, 14), (0, 0, 2, 1))))
mas('Semilla Picante', organ=(GP, pick(['F#m+E', 'F#m+E', 'F#m+E', 'A+E'], (0, 3, 6, 8, 11, 14), (0, 2, 1))), brass=('Metales Cortos Reales', ['', '10{E}/1! 12{E}/1.5', '', '6{A}/1! 10{E}/1 12{E}/1.5']), pad=('Saxo Alto Real', ['0c#5/2! 3f#5/1.5 6e5/1.5 8c#5/5', '0a4/2 3c#5/1.5 6b4/6', '0c#5/2! 3f#5/1.5 6a5/1.5 8g#5/5', '0f#5/2 3e5/1.5 6c#5/1.5 8b4/2 11a4/1 12f#4/3.5'], WIND))
mas('Vuelta en Moto', organ=(GT, pick(['Dm+C', 'Bb+C'], (0, 2, 3, 6, 8, 10, 11, 14), (0, 1, 2, 1))), bell=('Dos Saxos', ['0d5/1.5! 2d5/1 3f5/2 6e5/1.5 8c5/5', '0d5/1.5 2bb4/1 3d5/2 6c5/6', '0d5/1.5! 2d5/1 3a5/2 6g5/1.5 8e5/5', '0f5/1.5 2d5/1 3bb4/2 6c5/1.5 8d5/6'], WIND))
mas('Bogotazo', sub=('Sub Seno', ['0e1/6 8g1/3 11a1/4', '0b1/6 8g1/4 12d1/3']), lead=('Trombon Real', ['0e3/2! 3g3/1.5 6b3/1.5 8a3/5', '0g3/2 3e3/1.5 6d3/5', '0e3/2! 3g3/1.5 6b3/1.5 8d4/5', '0b3/2 3a3/1.5 6g3/1.5 8f#3/2 12e3/3.5'], WIND), pad=('Piano House Real', hits((0, 3, 6, 11), 'Em', 'Em+D')))
mas('Hora del Show', organ=(GT, pick(['Gm', 'Gm+F'], (0, 3, 4, 6, 8, 11, 12, 14), (0, 2, 1, 2))), bell=('Piano House Real', hits((0, 6, 11), 'Gm', 'Gm+F')), pad=('Trompeta Real', ['0d5/1.5! 3g5/1.5 6f5/1.5 8d5/5', '0c5/1.5 3bb4/1.5 6c5/6', '0d5/1.5! 3g5/1.5 6bb5/1.5 8a5/5', '0g5/1.5 3f5/1.5 6d5/1.5 8c5/2 11bb4/1 12g4/3.5'], WIND))
mas('Paso del Pato', sub=('Sub Seno', ['0bb1/4 4d2/4 8eb2/7', '0bb1/6 8f1/3 11ab1/4']), organ=('Piano Skank Real', hits((3, 6, 11, 14), 'Bb+Eb', 'Bb+Ab')), bell=(GT, pick(['Bb+Eb', 'Bb+Ab'], (0, 2, 3, 6, 8, 10, 11, 14), (0, 1, 2, 1))), pad=('Clarinete Real', ['0f4/1.5 2g4/1 3bb4/2 6d5/1.5 8c5/2 11bb4/3', '0ab4/1.5 2bb4/1 3f4/2 6ab4/6', '0f4/1.5 2g4/1 3bb4/2 6f5/1.5 8eb5/2 11c5/3', '0d5/1.5 2c5/1 3ab4/2 6bb4/6'], WIND))
mas('Trailer de Oro', sub=('Sub Seno', ['0c2/7 8a1/7', '0f1/7 8g1/7']), bell=(GP, pick(['C', 'F', 'C', 'G'], (0, 2, 3, 6, 8, 10, 11, 14), (0, 1, 2, 1))), pad=('Dos Saxos', ['0e4/3! 4g4/3 8c5/2 11b4/3', '0a4/3 4c5/3 8b4/6', '0e4/3! 4g4/3 8e5/2 11d5/3', '0a4/3 4c5/3 8b4/3 12g4/3'], WIND))
mas('Corta Corta', organ=(GS, sk('Am', 'Am+G', at=(2, 6, 10, 14), l=.6)), lead=('Saxo Tenor Real', ['0a4/1! 2a4/1 3c5/1.5 6a4/1.5 9g4/1 11e4/2', '0g4/1 2a4/1 6c5/1.5 10b4/3', '0a4/1! 2a4/1 3e5/1.5 6d5/1.5 9c5/1 11a4/2', '0c5/1 2b4/1 6g4/1.5 8a4/5'], WIND), pad=('Cuerdas Reales', ['0{Am}/15.5', '0{Am}/7.5 8{G}/7.5']))
mas('Pasaporte Azul', sub=('Sub Seno', ['0e1/6 8a1/6', '0c2/6 8a1/4 12d2/3']), brass=('Metales Cortos Reales', ['', '14{C}/1', '', '8{D}/1! 11{D}/1 12{D}/1.5']), lead=('Flauta Real', ['0e5/3 4g5/3 8b5/6', '0c6/3 4b5/2 6g5/2 8a5/6', '0e5/3 4g5/3 8d6/6', '0b5/3 4a5/2 6f#5/2 8e5/6'], WIND), swap=dict(bell=(GP, ['0b4/2 3e5/1 6d5/2 8b4/2', '0c5/2 3e5/1 6g5/2 8f#5/2', '0b4/2 3e5/1 6g5/2 8e5/2', '0d5/2 3c5/1 6a4/2 8b4/4'])))
mas('Veterano', organ=('Piano House Real', hits((0, 3, 6, 10), 'Cm', 'Ab+Gm')), lead=('Trombon Real', ['0c4/3! 4eb4/1.5 6d4/1.5 8c4/5', '0bb3/3 4g3/1.5 6ab3/1.5 8g3/5', '0c4/3! 4eb4/1.5 6f4/1.5 8eb4/5', '0d4/3 4c4/1.5 6ab3/1.5 8bb3/2 11b3/1 12c4/3.5'], WIND), pad=('Cuerdas Reales', ['0{Cm}/15.5', '0{Cm}/5.5 6{Ab}/2 8{Gm}/7.5']))
mas('Luna de Desierto', organ=('Clarinete Real', ['0d5/3 4eb5/1 5d5/1 6c5/2 8bb4/6', '0a4/2 2bb4/2 4a4/2 6f#4/2 8g4/6', '0d5/3 4eb5/1 5d5/1 6f5/2 8eb5/6', '0c5/2 2bb4/2 4a4/2 6f#4/2 8d4/6'], WIND), brass=(GP, pick(['D5', 'D5+Eb'], (0, 2, 3, 6, 8, 10, 11, 14), (0, 1, 0, 2))))
mas('Estrella de Cine', organ=(GP, pick(['Bbm', 'Gb+Ab'], (0, 3, 6, 8, 11, 14), (0, 1, 2, 1))), bell=('Saxo Alto Real', ['0bb4/3! 4db5/3 8f5/6', '0gb5/3 4f5/2 6db5/2 8eb5/6', '0bb4/3! 4db5/3 8ab5/6', '0gb5/3 4f5/2 6eb5/2 8db5/6'], WIND))
mas('El Dia mas Largo', organ=(GL, pick(['C#m+B', 'A+B'], (0, 2, 4, 6, 8, 10, 12, 14), (0, 1, 2, 1), l=1.8)), brass=('Trompeta con Sordina', ['0c#5/5 6b4/1.5 8g#4/6', '0a4/3 4b4/3 8c#5/6', '0e5/5 6d#5/1.5 8b4/6', '0c#5/3 4b4/3 8g#4/6'], WIND))
mas('Mango Verde', sub=('Sub Seno', ['0a1/7 8e2/6', '0d2/7 8g1/6', '0a1/7 8e2/6', '0f1/7 8g1/7']), pad=(GS, sk('Am', 'Dm', 'Am', 'G')))

#=============================================================================== baterias copiadas de los discos del usuario
# tools/discos.json: medidas de 35 instrumentales (tempo, swing, fuerza de cada paso, golpes mas parecidos y balance). La bateria se copia; el bajo y los instrumentos son lineas propias
MEDIDAS = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'discos.json')))
DISCOS = {'Ella Escribe': ('murder she', 'Murder She Wrote'), 'Poco Yard': ('poco man', 'Poco Man Jam'), 'Accion Directa': ('action', 'Action'), 'Corta Corta': ('chop chop', 'Chop Chop'), 'El Dia mas Largo': ('saddest', 'Saddest Day'), 'Trailer de Oro': ('trailer', 'Trailer Load Pocomix'), 'Noche de Fuego': ('noche', 'Noche Enferma'),
          'Estante': ('bookshelf', 'Bookshelf'), 'Realidad': ('dem bow', 'Dem Bow'), 'Hijo de la Costa': ('a mi son', 'A Mi Son'), 'Hijo del Barrio': ('mi son-', 'Mi Son'), 'Que Hacen': ('a wha', 'A Wha Do Dem So'), 'Fruta Madura': ('all fruits', 'All Fruits Ripe'), 'Golpe Doble': ('bam bam', 'Bam Bam'), 'Forajido': ('bandelero', 'Bandelero'),
          'Respeto Grande': ('big up', 'Big Up'), 'Lista de Gatos': ('bow cat', 'Bow Cat List / Penny for U'), 'Respira Hondo': ('breath', 'Breath Again'), 'Bufa Bufa': ('buduff', 'Buduff Baff'), 'Salon Yard': ('dancehall rock', 'Dancehall Rock'), 'Dia de Muelle': ('day o', 'Day O'), 'Corbatin': ('dickie-', 'Dickie'), 'Corbatin Remix': ('dickie remix', 'Dickie Remix'),
          'Padre Cangrejo': ('father', 'Father Crab'), 'Harto Ya': ('fed up', 'Fed Up'), 'Plaza del Pescado': ('fish', 'Fish Market'), 'Salta Salta': ('hippitti', 'Hippitti Hop'), 'Espiritu de Yard': ('holy', 'Holy Spirit'), 'Tono Dub': ('pitch', 'Pitch Dub'), 'Machacadora': ('pounder', 'Pounder'), 'Santa del Sur': ('santa', 'Santa Barbara'),
          'Mascaras': ('shipment', 'Shipment a Mask'), 'Temblor': ('terremoto', 'Terremoto'), 'Te Ves Bien': ('teves', 'Te Ves Buena'), 'Cuando Sea': ('when', 'When')}
def disco(n): k = DISCOS[n][0]; return next(v for q, v in MEDIDAS.items() if (q.startswith(k) if k in ('mi son-', 'a mi son', 'dickie-') else k in q))
NOTAS = ('c', 'c#', 'd', 'eb', 'e', 'f', 'f#', 'g', 'ab', 'a', 'bb', 'b')
BAJOS_ = ('Bajo Yard Seno', 'Lately Bass', 'Bajo CS Resonante', 'Solid Bass', 'Bajo de Goma', 'Bajo Casio 85', 'Sub FM', 'Bajo Yard Seno'); GOLPE_ = ('Piano Seco Real', 'Clavi Skank', 'Piano House Real', 'Stab Analogico', 'Guitarra Tapada Real', 'Organ Bubble', 'Guitarra Skank Real'); GANCHO_ = ('Muelle D-50', 'Quack CS', 'Marimba D-50', 'Golpe de Orquesta Real', 'Agogo D-50', 'Stab Analogico', 'Piano Electrico FM', 'M1 Organ 2', 'Campana D-50')
CELDAS = [((0, 1.7), (3, 1.3), (6, 1.2), (8, 1.7), (14, 1.2)), ((0, 2.2), (6, 1.4), (11, 1.4), (14, 1)), ((0, 1.6), (4, 1), (6, 1), (8, 1.6), (12, 1.8)), ((2, 1.4), (6, 1.6), (8, 1.4), (11, 1.6)), ((0, 1.4), (3, 1.4), (8, 1.4), (11, 1.4)), ((0, 2.6), (8, 1), (10, 1), (12, 2)), ((0, 1.2), (6, 1.2), (7, .9), (10, 1.6), (14, 1.3))]
GRADOS = [(0, 0, 7, 0, 10), (0, 7, 10, 7, 0), (0, 3, 0, 10, 7), (0, 0, 10, 12, 7), (0, 5, 7, 0, 3)]
SKANKS = [(4, 12), (3, 6), (2, 6, 10, 14), (3, 11), (4, 7, 12), (6, 14), (0, 3, 6), (10, 12)]
for q, n in enumerate(DISCOS):
    if any(r['name'] == n for r in R): continue
    g = random.Random(900 + q * 31); raiz = (q * 5 + 2) % 12; nota = lambda k: NOTAS[k % 12] + str(1 + k // 12); m_ = disco(n)['kick']; cel = max(CELDAS, key=lambda c: (sum(int(m_[a]) if m_[a] != '.' else -5 for a, _ in c) / len(c), g.random()))      # el bajo va con el bombo
    gr = GRADOS[g.randrange(5)]; g2 = GRADOS[g.randrange(5)]; ac = lambda k, m='m': NOTAS[k % 12][0].upper() + NOTAS[k % 12][1:] + m
    bajo = [' '.join(f'{a}{nota(raiz + G[i % 5])}/{l}' + ('!' if i == 0 else '') for i, (a, l) in enumerate(cel if v == 0 else cel[:-1] + ((min(14, cel[-1][0]), 1.2),))) for v, G in enumerate((gr, g2))]
    sk_ = SKANKS[(q * 3) % 8]; seg = raiz + g.choice((0, 10, 8, 5)); golpe = [' '.join(f'{a}{{{ac(raiz)}}}/.8' for a in sk_), ' '.join(f'{a}{{{ac(raiz) if i == 0 else ac(seg, "" if (seg - raiz) in (10, 8) else "m")}}}/.8' for i, a in enumerate(sk_))]
    pos = sorted(g.sample([a for a in (0, 2, 3, 5, 8, 10, 11, 13, 14) if a not in sk_], g.choice((2, 3)))); gancho = [' '.join(f'{a}{NOTAS[(raiz + g.choice((0, 3, 7, 10))) % 12]}{4 + g.randrange(2)}/.8' for a in pos), '']
    riddim(n, 'x', 95, 50, 'SP1200', ['X...X...X...X...'], ['...X..X....X..X.'], EIGHT, (BAJOS_[q % 8], bajo), (GOLPE_[q % 7], golpe), bell=(GANCHO_[q % 9], gancho[::-1] if q % 2 else gancho))
# tres latinos (cumbia, tambores de murga y cumbia de barrio): lineas propias con el pulso, el tono y los instrumentos del estilo
GUIRA = ['X.xoX.xoX.xoX.xo']; LLAMADOR = ['..x...xx..x...xx', '..x...xx..x..xxx']
riddim('Carretera Larga', 'Estilo Los Caminos de la Vida (cumbia)', 92, 52, 'MPC60', ['X.......X.....x.'], ['............x...', '..........x.x...'], ['x.xox.xox.xox.xo'],
    ('Bajo Electrico Real', ['0d2/3.4! 8a1/2.6 12d2/2.6', '0a1/3.4! 8e2/2.6 12a1/2.6', '0g1/3.4! 8d2/2.6 12g1/2.6', '0a1/3.4! 8e2/2.6 12c#2/2.6']), ('Guitarra Skank Real', sk('D', 'A', 'G', 'A', at=(2, 6, 10, 14), l=.7)),
    perc=('Conga', LLAMADOR), perc2=('Shaker', GUIRA), organ=('Organ Bubble', ['6{D}/1 14{D}/1', '6{A}/1 14{A}/1', '6{G}/1 14{G}/1', '6{A}/1 14{A}/1']),
    lead=('Armonica Real', ['0f#4/1.5! 2a4/1.5 4d5/3 8b4/1.5 10a4/4', '2c#5/1.5 4b4/1.5 6a4/1.5 8e4/5', '0b4/1.5! 2d5/1.5 4g4/3 8a4/1.5 10b4/4', '2a4/1.5 4g4/1.5 6e4/1.5 8c#4/6']), pad=('Trompeta Real', ['', '8a4/1.5 10c#5/1.5 12e5/3', '', '8e5/1.5 10c#5/1.5 12a4/3'], WIND))
riddim('Cien Tambores', 'Estilo Matador (murga y samba reggae)', 97, 50, 'MPC60', ['X...x...X...x.x.', 'X...x...X..xx.x.'], ['Xo.xo.xo.oxo.xo.', 'Xo.xo.xo.oxo.xxx'], ['x.x.x.x.x.x.x.x.'],
    ('Bajo Electrico Real', ['0a1/1.6! 3a1/1.4 6c2/1.6 10e2/1.6 13d2/1.4', '0a1/1.6! 3a1/1.4 6g1/1.6 10a1/3', '0d2/1.6! 3d2/1.4 6f2/1.6 10a1/1.6 13c2/1.4', '0e2/1.6! 3e2/1.4 6d2/1.6 10b1/1.6 13g1/1.4']), ('Guitarra Skank Real', sk('Am', 'Am', 'Dm', 'Em', at=(2, 6, 10, 14), l=.6)),
    perc=('Tom Bajo', ['....X.......X.x.', '....X.......X.xx']), perc2=('Pandereta', SIX), organ=('Organ Bubble', bub('Am', 'Am', 'Dm', 'Em')),
    brass=('Seccion de Metales', ['', '6{Am}/1! 8{G}/1 10{Am}/2.5', '', '0{Em}/1! 3{Em}/1 6{Em}/2.5']), lead=('Trompeta Real', ['0e4/1.5! 3a4/1.5 6g4/1.5 8a4/3', '0c5/1.5 3b4/1.5 6a4/4', '0d5/1.5! 3f4/1.5 6a4/1.5 8d5/3', '0b4/1.5 3g4/1.5 6e4/5'], WIND))
riddim('Cumbia del Barrio', 'Estilo Padre Nuestro (cumbia villera)', 94, 52, 'HR16', ['X.......X.......', 'X.......X.....x.'], ['....x.......x..x', '....x.......x.xx'], ['x.xox.xox.xox.xo'],
    ('Bajo Yard Seno', ['0a1/3! 8e1/2.4 12a1/2.4', '0g1/3! 8d2/2.4 12g1/2.4', '0f1/3! 8c2/2.4 12f1/2.4', '0e1/3! 8b1/2.4 12e1/2.4']), ('Piano House Real', sk('Am', 'G', 'F', 'E', at=(2, 6, 10, 14), l=.8)),
    perc=('Conga', LLAMADOR), perc2=('Cencerro', ['x...x...x...x...']), sfx='Laser',
    lead=('Lead Cuadrada', ['0a4/1! 1c5/1 2e5/2 6d5/1 7c5/1 8b4/2 10a4/3', '2b4/1 3d5/1 4g5/2 8f5/1 9e5/1 10d5/3', '0c5/1! 1f5/1 2a5/2 6g5/1 7f5/1 8e5/2 10c5/3', '2b4/1 3g#4/1 4b4/2 8e5/4']), pad=('Saxo Alto Real', ['0e4/3 6a4/2 8c5/5', '0d4/3 6g4/2 8b4/5', '0c4/3 6f4/2 8a4/5', '0b3/3 6e4/2 8g#4/5'], WIND))
riddim('Copa Vacia', 'Estilo Vasos Vacios (ska y reggae latino)', 134, 52, 'MPC60', ['X.......X...x...', 'X.......X.....x.'], ['....X.......X...', '....X.......X..x'], ['x.x.x.x.x.x.x.x.'],
    ('Bajo Electrico Real', ['0g1/1.8! 4b1/1.8 8d2/1.8 12b1/1.8', '0c2/1.8! 4e2/1.8 8g2/1.8 12e2/1.8', '0d2/1.8! 4f#2/1.8 8a2/1.8 12f#2/1.8', '0g1/1.8! 4d2/1.8 8b1/1.8 12a1/1.8']), ('Guitarra Skank Real', sk('G', 'C', 'D', 'G', at=(2, 6, 10, 14), l=.6)),
    perc=('Conga', ['..x...xx..x...xx']), perc2=('Pandereta', ['....x.......x...']), organ=('Organ Bubble', bub('G', 'C', 'D', 'G')),
    brass=('Seccion de Metales', ['', '', '0{D}/1! 3{D}/1 6{D}/2', '8{G}/1! 11{G}/1 14{G}/1.5']), lead=('Trompeta Real', ['0b4/2! 4d5/2 6e5/1.5 8d5/4', '0c5/2 4g4/2 6a4/1.5 8c5/4', '0a4/2! 4d5/2 6f#5/1.5 8e5/4', '0d5/2 4b4/2 6a4/1.5 8g4/5'], WIND))
riddim('Llanto de Tambor', 'Estilo Hoy Llore Cancion (salsa)', 94, 50, 'MPC60', ['...x..x....x..x.'], ['X..X..X...X.X...'], ['x.x.x.x.x.x.x.x.'],
    ('Contrabajo Real', ['3e2/2.4! 6a1/4.5 11e2/2.4 14d2/4', '3a2/2.4! 6d2/4.5 11a1/2.4 14e2/4', '3b1/2.4! 6e2/4.5 11g#1/2.4 14a1/4', '3e2/2.4! 6a1/4.5 11c2/2.4 14a1/1.5']), ('Piano House Real', ['0{Am}/.9 3{Am}/.9 5{Am}/.9 7{Am}/.9 10{Am}/.9 13{Am}/.9', '0{Dm}/.9 3{Dm}/.9 5{Dm}/.9 7{Dm}/.9 10{Dm}/.9 13{Dm}/.9', '0{E7}/.9 3{E7}/.9 5{E7}/.9 7{E7}/.9 10{E7}/.9 13{E7}/.9', '0{Am}/.9 3{Am}/.9 5{Am}/.9 7{Am}/.9 10{Am}/.9 13{Am}/.9']),
    perc=('Conga', ['o.X.o.xxo.X.o.xx']), perc2=('Cencerro', ['X.x.X.x.X.x.X.x.']),
    brass=('Seccion de Metales', ['', '10{Dm}/1! 13{Dm}/1', '', '0{Am}/1! 3{Am}/1 6{Am}/2.5']), lead=('Trombon Real', ['0c4/2! 3e4/1.5 6d4/1.5 8c4/4', '0a3/2 3d4/1.5 6f4/1.5 8e4/4', '0b3/2! 3e4/1.5 6g#3/1.5 8b3/4', '0c4/2 3b3/1.5 6a3/6'], WIND))
riddim('Bum del Barrio', 'Estilo Tu Boom Boom (reggae en espanol)', 98, 50, 'SP1200', ['X...X...X...X...'], ['...X..X....X..X.'], ['x.x.x.x.x.x.x.x.'],
    ('Bajo de Goma', ['0g1/1.8! 3g1/1.2 6bb1/1.2 8g1/1.8 14f1/1.2', '0g1/1.8! 3g1/1.2 6d2/1.2 8c2/1.8 14bb1/1.2']), ('Piano Seco Real', ['3{Gm}/.8 6{Gm}/.8 11{Gm}/.8', '3{Gm}/.8 6{Gm}/.8 14{F}/.8']), clap=['...x..x....x..x.'], bell=('Muelle D-50', ['2g5/.8 5bb5/.8 10d5/.8', '']))
riddim('Bicho Bravo', 'Estilo Mal Bicho (ska, ragga y mambo)', 103, 50, 'MPC60', ['X..X..X.X..X..X.', 'X..X..X.X...X.x.'], ['....X.......X...', '....X..x....X.xx'], ['x.x.x.x.x.x.x.x.'],
    ('Bajo Electrico Real', ['0a1/1.4! 3a1/1.4 6c2/1.4 8a1/1.4 11g1/1.4 14e1/1.4', '0a1/1.4! 3a1/1.4 6d2/1.4 8c2/1.4 11a1/2.6']), ('Guitarra Skank Real', sk('Am', 'Am+G', at=(2, 6, 10, 14), l=.6)),
    perc=('Conga', ['x.X.x.xxx.X.x.xx']), perc2=('Cencerro', ['X...X...X...X...']), organ=('Piano House Real', ['', '', '0{Am}/.9 3{Am}/.9 6{Am}/.9 10{G}/.9 12{G}/.9', '0{Am}/.9 3{Am}/.9 6{Am}/.9 10{G}/.9 12{E}/.9']),
    brass=('Seccion de Metales', ['0{Am}/1!', '10{G}/1! 12{Am}/2.5', '0{Am}/1!', '6{E}/1! 8{E}/1 10{Am}/2.5']), lead=('Saxo Tenor Real', ['0e4/1.5! 2g4/1 3a4/2.5 8c5/1.5 10a4/3', '0d4/1.5 2e4/1 3g4/2.5 8e4/4', '0e4/1.5! 2g4/1 3a4/2.5 8d5/1.5 10c5/3', '0b4/1.5 2g4/1 3e4/2.5 8a4/5'], WIND))
riddim('Huerta Morada', 'Estilo Strawberry Fields (psicodelia en reggae)', 95, 52, 'MPC60', ['X.....x.X.......', 'X.....x.X..x....'], ['....X.......X...', '....X.......X.xx'], ['x.o.x.o.x.o.x.o.'],
    ('Bajo Electrico Real', ['0bb1/5! 8f2/3 12d2/3', '0eb2/5! 8bb1/3 12g1/3', '0f1/5! 8c2/3 12a1/3', '0g1/5! 8d2/3 12f1/3']), ('Piano Seco Real', sk('Bb', 'Eb', 'F', 'Gm', at=(4, 12), l=1.2)),
    perc=('Shaker', EIGHT), organ=('Mellotron Flauta', ['0{Bb}/3.5 4{Bb}/3.5 8{Bbmaj7}/3.5 12{Bb}/3.5', '0{Eb}/3.5 4{Eb}/3.5 8{Ebmaj7}/3.5 12{Eb}/3.5', '0{F}/3.5 4{F}/3.5 8{F7}/3.5 12{F}/3.5', '0{Gm}/3.5 4{Gm}/3.5 8{Gm7}/3.5 12{F}/3.5']),
    brass=('Seccion de Metales', ['', '', '8{F}/1.5 11{F}/1.5', '0{Gm}/3! 12{F}/3']), lead=('Trompeta con Sordina', ['0d5/3 4f5/2 6eb5/1.5 8c5/5', '0g4/3 4bb4/2 6c5/1.5 8d5/5', '0c5/3 4a4/2 6f4/1.5 8g4/5', '0bb4/3 4d5/2 6c5/1.5 8a4/5'], WIND), pad=('Mellotron Cuerdas', hold('Bb', 'Eb', 'F', 'Gm')), bell=('Guitarra al Reves', ['', '6{Bb}/9.4', '', '6{Bb}/9.4']), sfx='Platillo al Reves', fx=dict(reverb=1, delayFeedback=.5, springMix=.7))
LATINOS = ('Carretera Larga', 'Cien Tambores', 'Cumbia del Barrio', 'Copa Vacia', 'Llanto de Tambor', 'Bicho Bravo', 'Huerta Morada')
COPIA = {}
for n, (k, titulo) in DISCOS.items():
    m = disco(n); kick, sn = m['kick'], m['snare']; caja = ''.join('.' if i % 8 == 0 and kick[i] >= '7' and kick[i] != '.' and sum(c != '.' for c in sn) > 2 else c for i, c in enumerate(sn))
    COPIA[n] = dict(style=f'Estilo {titulo}', bpm=m['bpm'], swing=m['swing'], clock=0, kick=[kick], snare=[caja], clap=[''.join('.' if c == '.' else str(max(2, int(c) - 1)) for c in caja)], hat=[m['hat']], opn=None, perc=None, perc2=None, grave=m['mezcla'][0] > -7.5, nivel=m.get('nivel', {}))
#=============================================================================== montaje
SENDS = {'skank': dict(reverbSend=.4, delaySend=.2, pan=.44), 'organ': dict(reverbSend=.3, pan=.24), 'brass': dict(reverbSend=.5, delaySend=.26, pan=.6), 'lead': dict(reverbSend=.44, delaySend=.36, pan=.54),
         'bell': dict(reverbSend=.44, delaySend=.28, pan=.28), 'pad': dict(reverbSend=.44, pan=.74), 'bass': {}, 'sub': {}}
# cada instrumento con sus efectos: el chorus de las guitarras y los pianos de la epoca, el Leslie del organo, la sala de los vientos, el eco de las campanas
EFECTO = [('Mellotron', dict(reverbSend=.34, delaySend=.06)), ('al Reves', dict(reverbSend=.36, delaySend=.22)), ('Guitarra Tapada', dict(insert=1, insRate=.3, insDepth=.3, insMix=.3, delaySend=.3, reverbSend=.26, touch=.6)), ('Guitarra Picada', dict(insert=1, insRate=.26, insDepth=.42, insMix=.4, delaySend=.34, reverbSend=.34, touch=.6)),
          ('Guitarra Skank', dict(insert=3, insRate=.16, insDepth=.35, insMix=.26, reverbSend=.36, delaySend=.16, eqLow=.32, touch=.7)), ('Guitarra Limpia', dict(insert=1, insRate=.28, insDepth=.5, insMix=.46, delaySend=.32, reverbSend=.42, touch=.6)),
          ('Piano Electrico', dict(insert=5, insRate=.42, insDepth=.45, insMix=1, reverbSend=.34, delaySend=.12, touch=.6)), ('Piano CP80', dict(insert=1, insRate=.3, insDepth=.42, insMix=.42, reverbSend=.34, touch=.6)),
          ('Piano', dict(insert=6, insRate=.25, insDepth=.3, insMix=.22, reverbSend=.32, delaySend=.08, eqLow=.38, touch=.7)), ('Organ', dict(insert=5, insRate=.62, insDepth=.3, insMix=1, reverbSend=.3, touch=.3)),
          ('Trompeta con Sordina', dict(reverbSend=.46, delaySend=.4)), ('Trompeta', dict(reverbSend=.44, delaySend=.24)), ('Trombon', dict(reverbSend=.42, delaySend=.18)), ('Dos Saxos', dict(reverbSend=.44, delaySend=.2, insert=6, insRate=.22, insDepth=.3, insMix=.24)),
          ('Saxo', dict(reverbSend=.46, delaySend=.3)), ('Flauta', dict(reverbSend=.5, delaySend=.42)), ('Clarinete', dict(reverbSend=.46, delaySend=.26)), ('Metales', dict(reverbSend=.4, delaySend=.14, insert=6, insRate=.2, insDepth=.24, insMix=.2)),
          ('Cuerdas', dict(insert=6, insRate=.32, insDepth=.5, insMix=.5, reverbSend=.5, touch=.5)), ('D-50', dict(reverbSend=.44, delaySend=.44, touch=.5)), ('Lead', dict(insert=2, insRate=.14, insDepth=.4, insMix=.24, reverbSend=.36, delaySend=.46)),
          ('Quack', dict(reverbSend=.24, delaySend=.34)), ('Stab', dict(insert=1, insRate=.24, insDepth=.4, insMix=.36, reverbSend=.4, delaySend=.34)), ('Pad', dict(insert=6, insRate=.3, insDepth=.5, insMix=.5, reverbSend=.5)), ('Clavi', dict(insert=3, insRate=.2, insDepth=.5, insMix=.4, delaySend=.22, reverbSend=.22, touch=.5))]
def efecto(c, bajo, latino=False):
    if bajo: c['touch'] = .25; return
    for k, d in EFECTO:
        if k in c['name']: c.update(d); break
    if latino: return
    c['reverbSend'] = round(c.get('reverbSend', .2) * .5, 2); c['delaySend'] = round(c.get('delaySend', 0) * .55, 2); c['color'] = 'asr10'; c['insert'] = c['insert'] if 'Organ' in c['name'] else 0; c['knobs'] = {**c.get('knobs', {}), 'release': .1}
# movimiento: la frase crece y se recoge, lo agudo se toca mas fuerte y el final se suelta
def dinamica(q, rng):
    for c in range(10, 17):
        v = q.get(c) or []
        if not v: continue
        v.sort(key=lambda x: x[0]); mid = sum(x[2] for x in v) / len(v)
        for i, x in enumerate(v):
            b = x[0] / 384; arc = -9 + 13 * (b % 4) / 4 + (4 if b % 8 >= 4 else 0); end = i + 1 == len(v) or v[i + 1][0] - x[0] - x[1] > 60
            x[3] = max(34, min(126, round(x[3] + arc + max(-8, min(8, (x[2] - mid) * .7)) - (7 if end and x[0] % 96 else 0))))
SPARE = {'sub': 'Sub Seno', 'organ': 'Organ Bubble', 'brass': 'Metales Cortos Reales', 'lead': 'Saxo Alto Real', 'bell': 'Guitarra Limpia Real', 'pad': 'Cuerdas Reales'}
# baterias: el golpe que trae la Kingston y, si estan tus discos de Akai, el mas parecido a los de la epoca (elegido midiendo una grabacion de 1992)
AK = 'AKAI/'
JUEGOS = {
    'yard92': (('Bombo Yard', '3041 KICK+SN/~MG KICK 9 EQ@2.4;2'), ('Caja Yard Timbal', '3039 HOUSEDR/~HOUC PX01 SA@1.2;0;8;0|3068 REMIX 4/~EX-MIX SD08S@-4.9;9;-5;-9;.65'), ('Palmas Yard', 'WS3011 HIP K/~909CLAP@4'), ('Hat Yard', '3066 REMIX 2/~FX+MIX HHC S@-1.3'), ('Hat Yard Abierto', '3039 HOUSEDR/~HOUC HO01 SA')),
    'yard91': (('Bombo Yard', '3041 KICK+SN/~MG KICK 10EQ@5.6;0;-3;2'), ('Caja Yard Alta', '1155 CUBA/~PAILA HI@7.6;0;0;0;.62|3055 V.M.PER/~CLAP001@3.1'), ('Palmas Yard', '3055 V.M.PER/~CLAP001@3'), ('Hat Yard', 'WS#7 ELECTRC/~ELEK HAT2@1.4;0;-1;10'), ('Hat Yard Abierto', '3039 HOUSEDR/~HOUC HO02 SA')),
    'yard94': (('Bombo Yard Duro', '3068 REMIX 4/~EX-MIX BD07S@1.9;0;-10;2'), ('Caja Yard Timbal', 'TIMBALES/~TIM SI16@6.2;0;0;0;.4|WS3011 HIP K/~909CLAP@8.7;0;0;7;.7|3068 REMIX 4/~EX-MIX SD08S@-3;4;-3;-6;.5'), ('Palmas Yard', 'WS#5 DANCE/~CLAPS@3'), ('Hat Yard', '3066 REMIX 2/~FX+MIX HHC S@0'), ('Hat Yard Abierto', '3039 HOUSEDR/~HOUC HO03 SA')),
    'yard97': (('Bombo Yard Duro', '3065 REMIX 1/~PW+MIX BD04S@1.5;0;-8;4'), ('Caja Yard Seca', '3039 HOUSEDR/~HOUC PX01 SA@.7;0;0;0;.64|WS3011 HIP K/~909CLAP@9|3068 REMIX 4/~EX-MIX SD08S@-2;5;-3;-6;.6'), ('Palmas Yard', 'WS3011 HIP K/~909CLAP@2'), ('Hat Yard', '1004 DRUM #1/~CM2 CL HAT 2@-3.1;0;-10;12'), ('Hat Yard Abierto', 'WS3011 HIP K/~808 OP HH')) }
JUEGO = {'Poco Yard': 'yard91', 'Poco de Medianoche': 'yard91', 'Accion Directa': 'yard94', 'Pega Pega': 'yard92', 'Rueda Fuera': 'yard92', 'Ella Escribe': 'yard92', 'Calor de Julio': 'yard91', 'Semilla Picante': 'yard97', 'Vuelta en Moto': 'yard97', 'Bogotazo': 'yard92', 'Hora del Show': 'yard97',
         'Paso del Pato': 'yard91', 'Corta Corta': 'yard94', 'Pasaporte Azul': 'yard91', 'Veterano': 'yard94', 'Luna de Desierto': 'yard94', 'Estrella de Cine': 'yard97', 'El Dia mas Largo': 'yard94', 'Reina de la Loma': 'yard94', 'Arco del Son': 'yard92', 'Bolsillo Pesado': 'yard91', 'Opera del Puerto': 'yard97', 'Vecina de Arriba': 'yard92'}      # los demas, la DMX de siempre
# instrumentos: el programa de tus discos de Akai que toma el sitio del grabado
DISCO = {'Piano House Real': '3106 POP PF/POPLT-PIANO1', 'Piano Seco Real': '3059 PIANOS/PIANO CLEAR', 'Piano Skank Real': '3059 PIANOS/PIANO ROOM', 'Piano CP80 Real': '3097 E.PF 3/ELEC GRAND', 'Piano de Cola Real': '3059 PIANOS/PIANO CLEAR',
         'Guitarra Tapada Real': 'WS3001 FUNK/FUNK MUTE GT', 'Guitarra Skank Real': '3076 2-EL GT/E.GUITAR STT', 'Guitarra Limpia Real': '1040 EL.G #1/CHORUSTRAT 2', 'Guitarra Picada Real': '3076 2-EL GT/E.GUITAR TLC',
         'Golpe de Orquesta Real': 'WS#5 DANCE/DANCE ORCH',          'Cuerdas Reales': '3104 POP STR/ARCOSTRINGS-', 'Pizzicato Real': '3009STR SCT1/PIZZ SECT',
         'Organ Bubble': '3002 ORGAN 1/B3 ORGAN-1', 'M1 Organ 2': '1059 ORGAN#2/LESLIE B3', 'Bajo Electrico Real': '3024 BASS #1/ELE BASS 1', 'Stab Analogico': '3034 ANA BRS/OBX-ANA BRAS'}
# la caja, el bombo y los platos mas parecidos a cada disco entre los 1912 golpes de todas las maquinas (DMX, HR-16, TR-707, SP-12 y tus Akai)
def rom_(q, i=0): n, t = q[i][0], q[i][1]; return n + (f'@{t:g}' if t and n.startswith('AKAI') else '')
for n in DISCOS:
    m = disco(n); duro = m['mezcla'][1] > m['mezcla'][0] + 2; claro = 'RIM' in m['caja'][0][0].upper()
    JUEGOS[n] = (('Bombo Yard Duro' if duro else 'Bombo Yard', rom_(m['bombo'])), ('Caja Yard Timbal' if claro else 'Caja Yard Seca', rom_(m['caja'])), ('Caja Yard Alta', rom_(m['caja'], 1)), ('Hat Yard', rom_(m['plato'])), ('Hat Yard Abierto', 'AKAI/3039 HOUSEDR/~HOUC HO01 SA')); JUEGO[n] = n
JUEGO.update({'Carretera Larga': 'yard94', 'Cien Tambores': 'yard97', 'Cumbia del Barrio': 'yard92', 'Copa Vacia': 'yard94', 'Llanto de Tambor': 'yard94', 'Bum del Barrio': 'yard92', 'Bicho Bravo': 'yard97', 'Huerta Morada': 'yard94'})
for r in R:
    if r['name'] in COPIA: r.update(COPIA[r['name']])
DISCO.update({n: v[1] for d in (GRABADO, TECLA) for n, v in d.items()})
def bateria(r):
    if r['name'] not in JUEGO: return [drum('DMX', d, **k) for d, k in (('Kick', {}), ('Snare', dict(reverbSend=.34)), ('Clap', dict(reverbSend=.4)), ('Hat Cerrado', {}), ('Hat Abierto', {}))]
    out = []
    for name, (src, rom), k in zip(('Bombo', 'Caja', 'Palmas', 'Hat', 'Hat Abierto'), JUEGOS[JUEGO[r['name']]], ({}, dict(reverbSend=.14 if r['name'] in COPIA else .3), dict(reverbSend=.14 if r['name'] in COPIA else .34, pan=.5), dict(choke=1, pan=.42, eqHigh=.56), dict(choke=1, pan=.42, reverbSend=.12, eqHigh=.68))):
        out.append(dict(name=name, engine='rompler', source='REAL/' + src, rom=rom if '/' in rom and rom.split('/')[0] in ('AKAI', 'TR707', 'HR16', 'HR16B', 'DMX', 'SP1200') else AK + rom, oneShot=True, color='mpc60', touch=.35, knobs=dict(velocity=.6, release=.3), **k))
    return out
KIT6 = dict(name='Percusion', touch=.5, engine='rompler', source='REAL/Kit Percusion', oneShot=True, color='mpc60', padNote=63, pan=.7, reverbSend=.3, eqHigh=.6, eqLow=.4, delaySend=.05, knobs=dict(velocity=.75, release=.3))
KIT7 = dict(name='Redobles', touch=.4, engine='rompler', source='REAL/Kit Bateria', oneShot=True, color='mpc60', padNote=47, pan=.36, reverbSend=.4, eqHigh=.58, delaySend=.08, knobs=dict(velocity=.75, release=.3))
CONGA = {0: 62, 1: 62, 2: 63, 3: 63, 4: 62, 5: 62, 6: 64, 7: 62, 8: 62, 9: 62, 10: 63, 11: 63, 12: 62, 13: 62, 14: 64, 15: 63}
def percussion(part, n, out6, out7):
    if not part: return
    kind = part[0]; k = 0
    for t, l, _, v in beat(part[1], n):
        s = t // 24 % 16
        if kind == 'Conga': out6.append([t, 20, CONGA[s], v - (22 if CONGA[s] == 62 else 0)])
        elif kind in ('Shaker', 'Pandereta', 'Cencerro'): out6.append([t, 20, dict(Shaker=70, Pandereta=54, Cencerro=56)[kind], v - (14 if kind == 'Shaker' else 6)])
        elif kind == 'Tom de Yard': out7.append([t, 20, 47, min(127, v)]); out6.append([t, 20, 63 if s in (2, 10) else 64, v - 30])
        elif kind == 'Rim': out7.append([t, 20, 37, v])
        else: out7.append([t, 20, ((50, 48, 47) if kind == 'Tom Alto' else (45, 43, 41))[k % 3], v]); k += 1
# redobles: (ticks desde el tercer tiempo del compas, nota del Kit Bateria o 'S' = caja, fuerza)
FILLS = [
    ([(0, 'S', 100), (72, 'S', 104), (120, 'S', 96), (144, 'S', 112), (168, 'S', 90)], 'caja'),
    ([(0, 47, 112), (72, 47, 112), (120, 47, 104), (144, 47, 118), (168, 47, 100)], 'tom de yard'),
    ([(96, 'S', 96), (120, 'S', 104), (144, 'S', 110), (156, 'S', 92), (168, 'S', 116)], 'caja corta'),
    ([(0, 'S', 104), (48, 47, 104), (72, 47, 96), (120, 'S', 108), (144, 47, 112), (168, 'S', 100)], 'caja y tom'),
    ([(144, 'S', 104), (168, 'S', 112)], 'dos golpes'),
    ([(0, 'S', 112), (120, 47, 108), (144, 47, 100), (168, 47, 114)], 'corte'),
]
SMALL = [[(144, 'S', 88), (168, 'S', 100)], [(168, 47, 104)], [(120, 47, 96), (168, 47, 108)], [(168, 'S', 96)], [(144, 47, 96), (168, 47, 106)]]
def fill(full, bar, f):
    base = bar * 384 + 192
    for t, n, v in f:
        if n == 'S': full[2].append([base + t, 11, 60, v])
        else: full.setdefault(7, []).append([base + t, 20, n, v])
        if v > 105 and t % 24 == 0: full[2 if n == 'S' else 7].append([base + t - 4, 4, 60 if n == 'S' else n, v - 50])      # flam
# la mano del percusionista: repiques cortos al final de cada dos y cada cuatro compases, distintos cada vez, con su apoyatura
REPIQUES = [[(12, 63, 92), (13, 62, 58), (14, 64, 98), (15, 64, 86)], [(10, 64, 84), (12, 63, 96), (12.67, 63, 70), (13.33, 63, 82), (14, 64, 102)], [(13, 60, 78), (13.5, 60, 64), (14, 61, 96), (15, 61, 88)],
            [(11, 62, 56), (12, 64, 94), (13, 64, 76), (14, 63, 100), (15, 62, 58), (15.5, 63, 84)], [(14, 63, 88), (14.5, 63, 66), (15, 64, 100), (15.5, 64, 82)], [(9, 56, 74), (12, 65, 90), (13, 66, 78), (15, 65, 98)]]
def repiques(q, rng, n, muchos):
    bag = REPIQUES[:]; rng.shuffle(bag)
    for b in range(1, n, 2):
        if b == n - 1: continue                       # ahi va el redoble grande
        run = bag[b // 2 % len(bag)]; run = run if b % 4 == 3 or muchos else run[-2:]; a = b * 384; first = int(run[0][0] * 24)
        q[6] = [x for x in q.get(6, []) if x[2] in (70, 54) or not a + first <= x[0] < a + 384]
        for s, note, v in run:
            c = 7 if note >= 65 else 6; t = a + round(s * 24); q.setdefault(c, []).append([t, 12, note, v])
            if v > 94: q[c].append([max(0, t - 3), 3, note, v - 44])                            # apoyatura
# cortes: el grupo entero se calla de golpe y vuelve en el uno; 'q' son los canales que callan
def corte(p, bar, de, a, q):
    s, e = bar * 384 + de * 24, bar * 384 + a * 24
    for c in q:
        if c not in p: continue
        p[c] = [[x[0], min(x[1], max(3, s - x[0])) if x[0] < s < x[0] + x[1] else x[1], *x[2:]] for x in p[c] if not s <= x[0] < e]
BANDA = tuple(range(9, 17))
# toque humano: cada papel tiene su holgura (ticks) y su variacion de fuerza; los acordes de guitarra y piano no caen a la vez
FEEL = {1: (0, 0, 3), 2: (0, 1, 5), 3: (0, 1, 6), 4: (0, 1, 8), 5: (0, 1, 6), 6: (0, 1, 8), 7: (0, 0, 5), 8: (0, 0, 0), 9: (0, 1, 5), 10: (0, 1, 5), 11: (0, 2, 8), 12: (0, 2, 8), 13: (0, 2, 7), 14: (0, 2, 7), 15: (0, 2, 7), 16: (0, 2, 5)}
# el patron de bateria es sagrado: aqui no se anade ni se quita un golpe, solo se da a cada uno su fuerza dentro del pulso
ACENTO = (0, -26, -9, -20, 3, -28, -5, -22, -1, -24, -11, -17, 5, -27, -7, -13)
def viva(q, rng, n, medido):
    for b in range(n):
        lift = (0, -3, 1, -2)[b % 4] + (3 if b >= n // 2 else 0)
        for c in (1, 2, 3, 4, 6, 7):
            for x in q.get(c, []):
                if x[0] // 384 != b or x[0] % 24: continue
                s = x[0] % 384 // 24
                if c == 4 and not medido: x[3] = x[3] + ACENTO[s] // (1 if x[3] < 118 else 2)
                elif c == 6: x[3] = x[3] + ACENTO[s] // 2
                elif c == 2 and not medido and s not in (4, 12) and x[3] > 110: x[3] -= rng.choice((0, 4, 8))
                x[3] = max(12, min(127, x[3] + lift))
def human(notes, c, preset, rng, total):
    a, b, dv = FEEL[c]; out = []; groups = {}
    walk = 0.0; last = -1      # el musico no tiembla nota a nota: se atrasa y se adelanta poco a poco, y vuelve al sitio en el uno
    for x in sorted(notes): groups.setdefault(x[0], []).append(x)
    for t, g in groups.items():
        if c >= 9 and t // 192 != last: last = t // 192; walk = .55 * walk + rng.uniform(-1.1, 1.3)
        late = max(0, rng.randint(a, b) + (round(walk) if c >= 9 and t % 384 else 0)); g = sorted(g, key=lambda x: x[2]); up = t // 48 % 2 == 1
        if 'Guitarra' in preset and len(g) > 1 and up: g = g[::-1]
        for i, (_, l, n, v) in enumerate(g):
            q = i if 'Guitarra' in preset and len(g) > 1 else i // 2 if 'Piano' in preset else 0
            t2 = max(0, min(total - 2, t + late + q)); out.append([t2, max(4, l - q), n, max(1, min(127, v + rng.randint(-dv, dv)))])
    if any(w in preset for w in ('Saxo', 'Trompeta', 'Trombon', 'Flauta', 'Clarinete')):
        out.sort(); more = []
        for i, x in enumerate(out):
            nx = out[i + 1] if i + 1 < len(out) else None
            if nx and abs(nx[2] - x[2]) <= 3 and nx[2] != x[2] and nx[0] - (x[0] + x[1]) < 16 and rng.random() < .55: x[1] = nx[0] - x[0] + 3      # ligadas
            else: x[1] = max(6, int(x[1] * rng.uniform(.8, .97)))
            x[3] = max(60, min(124, x[3] + (8 if x[1] > 90 else -6) + (6 if x[0] % 96 < 4 else -4)))
            if x[1] > 80 and x[0] > 14 and rng.random() < .4 and not any(0 <= x[0] - y[0] < 16 for y in out[max(0, i - 2):i]): more.append([x[0] - 9, 11, x[2] - rng.choice((1, 2)), x[3] - 26])      # apoyatura
        out += more
    elif c in (9, 11, 12):      # acentos de mano: fuerte en el tiempo, suave en el contratiempo
        for x in out: x[3] = max(30, min(127, x[3] + (5 if x[0] % 96 < 5 else -5 if x[0] % 48 < 5 else -11)))
    # la misma nota no puede pisarse a si misma
    seen = {}; clean = []
    for x in sorted(out):
        k = (x[2]); p = seen.get(k)
        if p and x[0] - p[0] < 3: continue
        if p and p[0] + p[1] > x[0]: p[1] = max(2, x[0] - p[0] - 1)
        seen[k] = x; clean.append(x)
    return clean
ROLES = ('bass', 'sub', 'skank', 'organ', 'brass', 'lead', 'bell', 'pad')
for r in R:
    for k in ROLES:
        if r[k]: r[k] = (REAL.get(r[k][0], r[k][0]), *r[k][1:])
# ragga digital, medido en un disco de 1992: cada golpe dura una semicorchea, los instrumentos callan el 60 % del compas, el bajo deja huecos
# y todo es un bucle de dos compases. Ni vientos, ni cuerdas, ni colchones, ni melodias largas, ni congas
FUERA = ('Saxo', 'Trompeta', 'Trombon', 'Flauta', 'Clarinete', 'Armonica', 'Cuerdas', 'Pad', 'Fantasia', 'Native', 'Lead', 'Limpia')
CAMBIO = {'Metales Cortos Reales': 'Stab Grabado', 'Metales Largos Reales': 'Stab Oberheim Grabado', 'Seccion de Metales': 'Stab Grabado', 'Piano y Cuerdas Reales': 'Piano House Real', 'Piano de Cola Real': 'Piano House Real'}
def ragga(r):
    r = dict(r); r['perc'], r['perc2'] = [q if q and q[0] in ('Tom de Yard', 'Rim', 'Tom Alto', 'Tom Bajo', 'Cencerro') else None for q in (r['perc'], r['perc2'])]
    kept = 0
    for k in ('organ', 'bell', 'brass', 'lead', 'pad', 'sub'):
        q = r[k]
        if not q: continue
        if any(w in q[0] for w in FUERA) or q[0].startswith('Sub') or kept >= 2: r[k] = None; continue
        r[k] = (CAMBIO.get(q[0], q[0]), *q[1:]); kept += 1
    return r
def corto(q):
    for c in list(q):
        if c < 9: continue
        v = [x for x in q[c] if x[0] < 768]                                                  # dos compases que se repiten
        for x in v: x[1] = min(int(x[1] * .72), 84) if c == 9 else min(x[1], 21)
        q[c] = [[x[0] + 768 * i, *x[1:]] for i in range(4) for x in v]
def build(r, vol, index):
    latino = r['name'] in LATINOS; r = r if latino else ragga(r)
    rng = random.Random(index * 77 + 5); n = 8; total = n * 384
    grave = lambda q: q and q[0].startswith(('Sub', 'Bajo'))
    # un solo instrumento en los graves: entre 60 y 120 Hz, como en los discos. Dos a la vez retumban y desafinan
    low = sorted(x[2] for x in line(r['bass'][1], 4)); up = (12 if low[len(low) // 2] < 29 else 0 if low[len(low) // 2] < 41 else -12) if r.get('grave') else 12 if low[len(low) // 2] < 36 else 0
    extra = None if grave(r['sub']) else r['sub']
    ch = bateria(r) + [json.loads(json.dumps(KIT6)), json.loads(json.dumps(KIT7)), inst(r['sfx'] if 'Reves' in r['sfx'] else f'Grito {index % len(VOCES) + 1}', reverbSend=.3, delaySend=.44)]
    parts = {k: r[k] for k in ROLES}; parts['sub'] = extra
    for k in ROLES: ch.append(inst(parts[k][0] if parts[k] else SPARE[k], **SENDS[k]))
    if extra: ch[9].update(reverbSend=.34, delaySend=.16, pan=.8)
    names = [c['name'] for c in ch]
    for i in range(8, 16): efecto(ch[i], i == 8 or (i == 9 and bool(extra) and grave(extra)), latino)
    eco = not extra      # canal 10 libre: el mismo skank con todo el envio al eco, para lanzar el ultimo golpe antes de cada corte
    if eco: ch[9] = json.loads(json.dumps(ch[10])); ch[9].update(delaySend=1.0, reverbSend=.6, pan=.62); names[9] = ch[9]['name']
    for i, c in enumerate(ch):
        if i >= 8 and names[i] in DISCO: c['rom'] = AK + DISCO[names[i]]
        c['volume'] = vol.get(str(i + 1), round(PV.get(names[i], .6) * .6, 3))
        dB = r.get('nivel', {}).get('bombo' if i == 0 else 'caja' if i in (1, 2) else 'platos' if i in (3, 4) else 'bajo' if i == 8 else 'instr' if i > 8 else '', 0); c['volume'] = round(max(.08, min(1.0, c['volume'] * 10 ** (dB / 40))), 3)
        if i >= 8: root = low[0] + up; c['padNote'] = root if i == 8 else 60 + root % 12
    full = {1: beat(r['kick'], n), 2: beat(r['snare'], n), 4: beat(r['hat'], n), 6: [], 7: []}
    if r['clap']: full[3] = beat(r['clap'], n)
    full[5] = beat(r['opn'], n) if r['opn'] else [[(b * 16 + 14) * 24, 24, 60, 78] for b in (3,)]
    full[4] = [x for x in full[4] if not any(0 <= x[0] - y[0] < 24 for y in full[5])]
    percussion(r['perc'], n, full[6], full[7]); percussion(r['perc2'], n, full[6], full[7])
    kinds = [q[0] for q in (r['perc'], r['perc2']) if q]
    if False and 'Shaker' not in kinds and 'Tom de Yard' not in kinds and index % 2: full[6] += [[b * 384 + s * 24, 20, 70, 58 if s % 4 == 2 else 40] for b in range(n) for s in range(0, 16, 2)]
    if False and 'Conga' not in kinds and 'Tom de Yard' not in kinds and index % 3 == 0: full[6] += [[t, 20, CONGA[t // 24 % 16], v - 24] for t, _, _, v in beat(['..x....x..x....x'], n)]
    for i, k in enumerate(ROLES):
        q = parts[k]
        if not q: continue
        mask = q[2] if len(q) > 2 else '1' * 8; v = 104 if k == 'bass' else 98 if k == 'skank' else 94
        full[9 + i] = [x for x in line(q[1], n, v, 52 if 'Guitarra' in q[0] else 55, 'Metales' in q[0]) if mask[x[0] // 384] == '1']
    full[9] = [[t, l, a + up, v] for t, l, a, v in full[9]]
    if not latino: corto(full)
    small, big = r['fill'] or (index % len(SMALL), index % len(FILLS)); base = {k: [list(x) for x in v] for k, v in full.items()}
    keep = lambda src, *c: {k: [list(x) for x in v] for k, v in src.items() if k in c}
    bars = lambda v, *b: [list(x) for x in v if x[0] // 384 in b]
    _ = latino and repiques(base, rng, n, True); viva(base, rng, n, r['hat'] is T92H or r['name'] in COPIA); dinamica(base, rng)
    # el riddim: bateria y bajo delante, el skank siempre, y una sola voz mas cada vez. Primero la melodia; luego contestan los vientos o la guitarra
    full = keep(base, 1, 2, 3, 4, 5, 6, 7, 9, 11); wind = [9 + i for i, k in enumerate(ROLES) if parts[k] and len(parts[k]) > 2 and parts[k][2] == WIND and k != 'sub']
    hook = [c for c in (14, 15, 13) if c in base and c not in wind][:1]
    for c in hook: full[c] = bars(base[c], 0, 1, 2, 3)
    if wind: full[wind[0]] = bars(base[wind[0]], 4, 5, 6, 7)
    elif len([c for c in (15, 13) if c in base and c not in hook]): c = [c for c in (15, 13) if c in base and c not in hook][0]; full[c] = bars(base[c], 4, 5, 6, 7)
    if 13 in base and 13 not in full: full[13] = bars(base[13], 3, 7)
    if 12 in base and 'rgan' in names[11]: full[12] = [list(x) for x in base[12]]
    if r['name'] == 'Huerta Morada':      # el Mellotron, la cuerda y la cinta al reves no se callan: la cola invertida acaba justo en el uno
        for c in (12, 15, 16): full[c] = [list(x) for x in base[c]]
        full[8] = [[b * 384 + 48, 336, 60, 112] for b in (1, 3, 5, 7)]
    else: full.setdefault(8, []).append([7 * 384 + 192, 150, 60, 104])      # la voz, una vez por vuelta, encima del redoble
    clean = {k: [list(x) for x in v] for k, v in full.items()}
    fill(full, 3, SMALL[small])
    for c in (2, 3, 4, 7): full[c] = [x for x in full.get(c, []) if x[0] < 7 * 384 + 192]
    fill(full, 7, FILLS[big][0]); 
    # 'Riddim' es la esencia: su bateria, su bajo y su skank, siempre enteros. Los mutes, los cortes y los quiebres van en las otras secuencias
    def lanza(p, *donde):
        if not eco or 11 not in base: return
        for b, s in donde:
            prev = [x for x in base[11] if x[0] < b * 384 + s * 24]
            if prev: t = max(x[0] for x in prev); p.setdefault(10, []).extend([[x[0], 14, x[2], 112] for x in prev if x[0] >= t - 3])
    voz = keep(clean, 1, 2, 3, 4, 5, 6, 9, 11); fill(voz, 7, SMALL[(small + 1) % len(SMALL)])
    if 12 in clean: voz[12] = bars(clean[12], 4, 5, 6, 7)
    corte(voz, 4, 0, 16, (9,)); lanza(voz, (4, 0), (7, 8)); corte(voz, 3, 12, 16, (9,)); corte(voz, 7, 8 if index % 2 else 12, 16, BANDA)
    dub = keep(base, 1, 2, 3, 6, 9); dub[11] = bars(base[11], 0, 3, 4); dub[8] = [[0, 96, 60, 104], [4 * 384 + 192, 48, 60, 90]]
    if 13 in base: dub[13] = bars(base[13], 1, 5)[:6]
    for c in (1, 2): dub[c] = [x for x in dub[c] if not 6 * 384 + 192 <= x[0] < 7 * 384]
    dub[9] = [x for x in dub[9] if x[0] // 384 != 3]; fill(dub, 7, FILLS[(big + 2) % len(FILLS)][0]); dub[1] = [x for x in dub[1] if x[0] < 7 * 384 + 192]
    four = lambda q, frm=0: {k: [[x[0] - frm * 384, *x[1:]] for x in v if frm * 384 <= x[0] < (frm + 4) * 384] for k, v in q.items()}
    intro = four(keep(base, 6, 11, 16)); intro[4] = [x for x in base[4] if 2 * 384 <= x[0] < 3.5 * 384]
    for c in hook: intro[c] = bars(base[c], 0, 1, 2, 3)
    intro[2] = []; intro[8] = [[0, 96, 60, 110]]; fill(intro, 3, FILLS[(big + 1) % len(FILLS)][0])
    puente = four(keep(base, 3, 6, 9, 11, 12, 15, 16), 4); puente[1] = [[b * 384, 20, 60, 116] for b in range(3)]; puente[2] = []
    for c in wind[:1]: puente[c] = [[x[0] - 1536, *x[1:]] for x in bars(base[c], 4, 5, 6, 7)]
    fill(puente, 3, FILLS[(big + 3) % len(FILLS)][0])
    lanza(dub, (1, 0), (2, 8), (4, 0), (6, 8))
    # bateria sola antes de que entre el bajo; el quiebre (bombo y caja, y todo vuelve por escalones); y el solo
    sola = four(keep(clean, 1, 2, 3, 4, 5, 6, 7, 11)); corte(sola, 3, 8, 16, (1, 4, 11)); fill(sola, 3, FILLS[(big + 5) % len(FILLS)][0])
    quiebre = keep(clean, 1, 2, 3, 9, 11); corte(quiebre, 0, 0, 16, (9,)); lanza(quiebre, (1, 0), (4, 0))
    for c, frm in ((7, 4), (6, 5), (4, 6), (5, 6)): quiebre[c] = [list(x) for x in clean.get(c, base.get(c, [])) if x[0] >= frm * 384]
    for c in hook[:1]: quiebre[c] = bars(base[c], 2, 3, 6, 7)
    quiebre[2] = [x for x in quiebre[2] if x[0] < 7 * 384 + 192]; fill(quiebre, 7, FILLS[(big + 6) % len(FILLS)][0])
    solo = keep(clean, 1, 2, 3, 4, 5, 6, 7, 9, 11); who = wind[0] if wind else hook[0] if hook else 11; k = ROLES[who - 9]
    if who != 11: b2 = {who: line(parts[k][1], n, 100, 55, 'Metales' in parts[k][0])}; corto(b2); dinamica(b2, rng); solo[who] = b2[who]
    corte(solo, 3, 12, 16, (9,)); fill(solo, 3, SMALL[(small + 2) % len(SMALL)]); fill(solo, 7, SMALL[(small + 3) % len(SMALL)]); lanza(solo, (3, 12))
    end = four(full, 4)
    # el corte: golpe de todos en el uno, silencio con el eco, contestan la caja y los timbales, y otra vez arriba
    stop = {c: [x for x in v if x[0] == 0] for c, v in clean.items()}; stop = {c: [[0, 36, *x[2:3], min(127, x[3] + 8)] for x in v] for c, v in stop.items() if v}
    stop.update({1: [[0, 20, 60, 122], [240, 20, 60, 104], [288, 20, 60, 116]], 2: [[0, 11, 60, 120], [264, 11, 60, 98], [312, 11, 60, 116]], 7: [[0, 40, 49, 92]], 8: [[96, 96, 60, 96]]})
    for c in (11, 9): stop[c] = stop.get(c) or [[0, 30, *base[c][0][2:]]] if base.get(c) else []
    for t, note, v in ((144, 47, 96), (168, 47, 110)): stop[7].append([t, 14, note, v])
    fill(stop, 1, FILLS[(big + 4) % len(FILLS)][0]); stop[1].append([384, 20, 60, 120]); stop[9] = stop.get(9, []) + [[384 + x[0], x[1], *x[2:]] for x in clean.get(9, []) if x[0] < 150]
    fx = dict(delayDiv=3, delayFeedback=.42, delayMix=.75, reverb=0 if r['name'] not in JUEGO else 2, springDecay=.42, springTone=.62, springMix=.6, consoleHp=.16, drive=.2, limiter=.44, master=.8); fx.update(r['fx'])
    pats = [('Riddim', 8, full), ('Voz', 8, voz), ('Dub', 8, dub), ('Entrada', 4, intro), ('Remate', 4, end), ('Puente', 4, puente), ('Corte', 2, stop), ('Bateria sola', 4, sola), ('Quiebre', 8, quiebre), ('Solo', 8, solo)]
    for a, m, b in pats:
        for c in list(b): b[c] = human(b[c], c, names[c - 1] or '', rng, m * 384)
    for c in ch: c.pop('cat', None)
    return dict(format='kingston-1', name=r['name'], style=r['style'], bpm=r['bpm'], clock=r['clock'], swing=r['swing'], swing8=False, effects=fx, channels=ch,
                patterns=[dict(name=a, bars=m, notes={str(k): v for k, v in sorted(b.items()) if v}) for a, m, b in pats], song=[[3, 1], [7, 1], [0, 1], [1, 1], [6, 1], [0, 1], [9, 1], [8, 1], [1, 2], [5, 1], [0, 1], [2, 1], [1, 1], [4, 1]])
def slug(s): return re.sub(r'[^a-z0-9]+', '_', s.lower()).strip('_')
if __name__ == '__main__':
    vols = json.load(open(sys.argv[1])) if len(sys.argv) > 1 else {}
    PV.update(vols.get('presets', {})); os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT): os.remove(os.path.join(OUT, f))
    for i, r in enumerate(R):
        f = f'{i + 1:02d}_{slug(r["name"])}.json'
        json.dump(build(r, vols.get(f, {}), i), open(os.path.join(OUT, f), 'w'), separators=(',', ':'))
    pv = vols.get('presets', {})
    pres = [dict(cat=p['cat'], patch={**{a: v for a, v in p.items() if a != 'cat'}, 'name': n, 'volume': pv.get(n, .7)}) for n, p in P.items()]
    for k in KITS:
        for d in DRUMS: pres.append(dict(cat='Bateria ' + k, patch=drum(k, d)))
    pres += [dict(cat='Bateria y percusion reales', patch={**KIT7, 'name': 'Kit de Bateria Real'}), dict(cat='Bateria y percusion reales', patch={**KIT6, 'name': 'Kit de Percusion Real'})]
    for d in GOLPES: pres.append(dict(cat='Bateria y percusion reales', patch=dict(name=d, engine='rompler', source='REAL/' + d, oneShot=True, color='mpc60', reverbSend=.2, knobs=dict(velocity=.7, release=.3))))
    pres.sort(key=lambda q: 'reales' not in q['cat'])      # los instrumentos grabados, los primeros de la lista
    json.dump(pres, open(os.path.join(OUT, 'presets.json'), 'w'), separators=(',', ':'))
    print(len(R), 'riddims,', len(pres), 'presets')
