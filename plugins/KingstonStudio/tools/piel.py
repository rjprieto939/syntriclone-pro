#!/usr/bin/env python3
"""Piel de la Kingston a partir de la foto del usuario (ampliada x3): separa las piezas moviles, apaga las luces y rehace los rotulos ilegibles.
uso: piel.py foto3x.png RobotoCondensed-SemiBold.ttf salida/"""
import sys, os, json, math
import numpy as np, cv2
from PIL import Image, ImageDraw, ImageFont, ImageFilter
SRC, FONT, OUT = sys.argv[1:4]; os.makedirs(OUT, exist_ok=True)
im = cv2.imread(SRC); base = im.copy(); H, W = im.shape[:2]
sprites = {}
def sprite(name, x0, y0, x1, y1, alpha=None, src=None):
    a = (src if src is not None else im)[y0:y1, x0:x1]; A = np.full(a.shape[:2], 255, np.uint8) if alpha is None else alpha
    sprites[name] = np.dstack([a, A])
def soft_rect(w, h, r, f):
    m = Image.new('L', (w, h), 0); ImageDraw.Draw(m).rounded_rectangle((f, f, w - 1 - f, h - 1 - f), r, fill=255); return np.array(m.filter(ImageFilter.GaussianBlur(f * .55)))
def soft_disc(n, r, f):
    y, x = np.mgrid[0:n, 0:n] - (n - 1) / 2; return (np.clip((r - np.hypot(x, y)) / f + .5, 0, 1) * 255).astype(np.uint8)

#---- chapa lisa: color de los bordes interpolado + grano de una zona vacia de la foto
_g = im[942:984, 1890:2400].astype(float); _g -= cv2.GaussianBlur(_g, (0, 0), 12)
def grain(h, w):
    t = np.vstack([_g, _g[::-1]]); t = np.hstack([t, t[:, ::-1]]); return np.tile(t, (h // t.shape[0] + 1, w // t.shape[1] + 1, 1))[:h, :w]
def plain(x0, y0, x1, y1, hole=None, f=5):
    h, w = y1 - y0, x1 - x0; med = lambda q: np.median(q.reshape(-1, 3), 0).astype(float)
    n = 6; T = np.array([med(base[y0 - 5:y0, x0 + w * i // n:x0 + w * (i + 1) // n]) for i in range(n)]); B = np.array([med(base[y1:y1 + 5, x0 + w * i // n:x0 + w * (i + 1) // n]) for i in range(n)])
    T, B = [cv2.resize(cv2.GaussianBlur(q[None].astype(np.float32), (3, 1), 0), (w, 1), interpolation=cv2.INTER_LINEAR).astype(float) for q in (T, B)]
    k = np.linspace(0, 1, h)[:, None, None]; fill = T * (1 - k) + B * k + grain(h, w) * .8; m = soft_rect(w + 2 * f, h + 2 * f, f, f)[f:-f, f:-f, None] / 255.; m = np.maximum(m, .0)
    if hole: yy, xx = np.mgrid[y0:y1, x0:x1]; m = m * np.clip((np.hypot(xx - hole[0], yy - hole[1]) - hole[2]) / 3 + .5, 0, 1)[..., None]
    base[y0:y1, x0:x1] = np.clip(fill * m + base[y0:y1, x0:x1] * (1 - m), 0, 255).astype(np.uint8)
#---- faders: cada fila tapada por el capuchon se copia de otra fila libre de la misma ranura (raya con raya, liso con liso)
def clean_slot(x, half, top, bot, t0, t1, ticks, capy, caph):
    st = (t1 - t0) / (ticks - 1); lo, hi = capy - caph // 2, capy + caph // 2; src = im.copy()
    rows = [y for y in range(top + 16, bot - 14) if not lo - 4 <= y <= hi + 4]; ph = lambda y: ((y - t0) / st + .5) % 1 - .5
    far = lambda y: y < t0 - 6 or y > t1 + 6
    for y in range(max(lo, top + 2), min(hi + 14, bot - 2)):
        if far(y): c = [q for q in rows if far(q)] or [q for q in rows if abs(ph(q)) > .3]; f = min(c, key=lambda q: abs(q - y))
        else: f = min((q for q in rows if not far(q)), key=lambda q: abs(ph(q) - ph(y)) * 40 + abs(q - y) * .02)
        base[y, x - half:x + half] = src[f, x - half:x + half]
ENV_X = [2554, 2639, 2725, 2810]; MIX_X = [2969, 3035, 3102, 3168, 3234, 3300, 3367, 3433]
def cap(name, x, y, w, h): sprite(name, x - w // 2, y - h // 2, x - w // 2 + w, y - h // 2 + h, soft_rect(w, h, 5, 2))
for i, (x, y) in enumerate(zip(ENV_X, [728, 748, 744, 719])): cap('capF%d' % i, x + 2, y, 52, 82)
for i, (x, y) in enumerate(zip(ENV_X, [1146, 1193, 1164, 1201])): cap('capA%d' % i, x + 2, y, 52, 82)
cap('capMix', 2971, 717, 50, 74); cap('capMaster', 3567, 1185, 56, 96); cap('capOp', 1187, 638, 42, 42)
for x, y in zip(ENV_X, [728, 748, 744, 719]): clean_slot(x + 2, 42, 606, 870, 627, 844, 11, y + 2, 92)
for x, y in zip(ENV_X, [1146, 1193, 1164, 1201]): clean_slot(x + 2, 42, 1055, 1318, 1078, 1293, 11, y + 2, 92)
for x, y in zip(MIX_X, [717, 758, 736, 698, 700, 744, 755, 687]): clean_slot(x, 33, 606, 848, 624, 827, 11, y + 2, 86)
for x, y in zip(MIX_X, [1194, 1164, 1203, 1196, 1144, 1213, 1166, 1149]): clean_slot(x, 33, 1061, 1315, 1085, 1292, 11, y + 2, 86)
clean_slot(3567, 42, 1061, 1315, 1085, 1292, 11, 1187, 106)
for x, y in zip([1008, 1068, 1128, 1187, 1247, 1306], [637, 647, 702, 638, 673, 703]): clean_slot(x, 30, 604, 725, 617, 713, 8, y + 2, 52)

for x in (1008, 1128, 1187, 1306): base[596:732, x - 29:x + 29] = base[596:732, 1068 - 29:1068 + 29]

#---- perillas: se borra la aguja copiando el metal de al lado (misma distancia al centro) y luego se dibuja girada
def polar_fill(cx, cy, r0, r1, a0, half):
    R = int(r1) + 2
    for y in range(cy - R, cy + R + 1):
        for x in range(cx - R, cx + R + 1):
            r = math.hypot(x - cx, y - cy)
            if not r0 <= r <= r1: continue
            a = math.atan2(x - cx, -(y - cy)); d = (a - a0 + math.pi) % (2 * math.pi) - math.pi
            if abs(d) > half: continue
            t = (d + half) / (2 * half); v = 0
            for w, q in ((1 - t, a0 - half - (d + half) * .5), (t, a0 + half + (half - d) * .5)):
                sx, sy = cx + math.sin(q) * r, cy - math.cos(q) * r; v = v + w * cv2.getRectSubPix(im, (1, 1), (sx, sy))[0, 0].astype(float)
            base[y, x] = np.clip(v, 0, 255)
KN = [(1452, 829, 40), (1452, 1098, 40), (1452, 1276, 40), (1070, 1274, 40), (1270, 1274, 40), (834, 1298, 38), (1267, 1095, 64), (3583, 642, 30), (3720, 642, 30), (3585, 799, 30)]
for x, y, r in KN: polar_fill(x, y, 3 if r < 60 else 6, r, 0, .42)

#---- selector de algoritmo: la pieza entera gira
sel = 100; x, y = 1452, 652; sprite('selector', x - 50, y - 50, x + 50, y + 50, soft_disc(100, 47, 3))
def texture_fill(x0, y0, x1, y1, sx, sy):      # tapa con chapa cepillada de otro sitio, igualando el brillo
    a = im[sy:sy + y1 - y0, sx:sx + x1 - x0].astype(float); ring = np.concatenate([base[y0:y1, x0 - 6:x0].reshape(-1, 3), base[y0:y1, x1:x1 + 6].reshape(-1, 3)]).astype(float)
    a = a - np.median(a.reshape(-1, 3), 0) + np.median(ring, 0); m = soft_rect(x1 - x0, y1 - y0, 6, 4)[..., None] / 255.; base[y0:y1, x0:x1] = np.clip(a * m + base[y0:y1, x0:x1] * (1 - m), 0, 255).astype(np.uint8)

#---- dial: sin hoyuelo; el hoyuelo aparte
sprite('dimple', 1735 - 34, 1021 - 34, 1735 + 34, 1021 + 34, soft_disc(68, 30, 5)); polar_fill(1737, 1066, 8, 84, 0, .74)

#---- LCD vacio
x0, y0, x1, y1 = 1680, 583, 2352, 855; g = im[y0:y1, x0:x1]; big = cv2.dilate(cv2.medianBlur(g, 5), np.ones((61, 61), np.uint8)); big = cv2.GaussianBlur(big, (0, 0), 26); m = soft_rect(x1 - x0, y1 - y0, 6, 8)[..., None] / 255.
base[y0:y1, x0:x1] = (big * m + g * (1 - m)).astype(np.uint8); inner = base[y0 + 14:y1 - 14, x0 + 14:x1 - 14]
t = cv2.inpaint(base[y0 - 4:y1 + 4, x0 - 4:x1 + 4], (lambda q: (cv2.dilate((q.max(2) < 118).astype(np.uint8), np.ones((5, 5)))) * np.pad(np.ones((y1 - y0 - 24, x1 - x0 - 24), np.uint8), 16))(base[y0 - 4:y1 + 4, x0 - 4:x1 + 4]), 5, cv2.INPAINT_TELEA); base[y0 - 4:y1 + 4, x0 - 4:x1 + 4] = t

#---- botones con luz: encendido = el de la foto con su halo; apagado = el mismo, sin luz
def lamp(name, x, y, w, h, halo=16, lit_from=None, grey=False, keep=0):
    X0, Y0, X1, Y1 = x - w // 2 - halo, y - h // 2 - halo, x + w // 2 + halo, y + h // 2 + halo; s = im[Y0:Y1, X0:X1].copy()
    if grey:                                            # gris: encendido = blanco calido
        f = s.astype(float); m = soft_rect(X1 - X0, Y1 - Y0, 6, halo)[..., None] / 255.; f = f * (1 + .55 * m) + np.array([10, 34, 50]) * m; s = np.clip(f, 0, 255).astype(np.uint8)
    sprites[name] = np.dstack([s, soft_rect(X1 - X0, Y1 - Y0, 8, max(3, halo // 2))])
    if grey: return
    f = im[Y0:Y1, X0:X1].astype(float); lum = f.mean(2, keepdims=True); body = soft_rect(X1 - X0, Y1 - Y0, 5, halo)[..., None] / 255.
    off = (f * .5 + lum * .5) * .36 + 14; ring = np.median(np.concatenate([base[Y0 - 4:Y0, X0:X1].reshape(-1, 3), base[Y1:Y1 + 4, X0:X1].reshape(-1, 3)]), 0); glow = np.clip(ring + (lum - lum.min()) * 0, 0, 255)
    g_ = 26; hx0, hy0, hx1, hy1 = X0 - g_ + halo, y - h // 2 - (10 if h > 50 else 8), X1 + g_ - halo, Y1 + g_ - halo; plain(hx0, hy0, hx1, hy1)
    w_, h_ = X1 - X0, Y1 - Y0; m = np.zeros((h_, w_), np.uint8); m[halo - 1:h_ - halo + 1, halo - 1:w_ - halo + 1] = soft_rect(w + 2, h + 2, 8, 2)[:h_ - 2 * halo + 2, :w_ - 2 * halo + 2]; m = m[..., None] / 255.
    base[Y0:Y1, X0:X1] = np.clip(off * m + base[Y0:Y1, X0:X1] * (1 - m), 0, 255).astype(np.uint8)
lamp('play', 315, 1302, 66, 66); lamp('rec', 498, 1302, 66, 66); lamp('stop', 406, 1302, 66, 66, 8, grey=True); lamp('tap', 590, 1302, 66, 66, 8, grey=True)
lamp('engRed', 1645, 1309, 64, 44); lamp('engAmber', 1735, 1309, 64, 44); lamp('engGrey', 1826, 1309, 64, 44, 8, grey=True)
sprite('export', 3640 - 120, 972 - 50, 3640 + 120, 972 + 50, soft_rect(240, 100, 10, 12))
s = im[1299 - 66:1299 + 66, 709 - 66:709 + 66].astype(float); m = soft_disc(132, 46, 6)[..., None] / 255.; sprites['siren'] = np.dstack([np.clip(s * (1 + .5 * m) + np.array([30, 40, 90]) * m, 0, 255).astype(np.uint8), soft_disc(132, 60, 14)])

#---- mezclador: cuatro filas de botones (mute y solo de 1-8, mute y solo de 9-16) con las mismas piezas
def grab(cx, cy, w=52, h=32): return im[cy - h // 2:cy + h // 2, cx - w // 2:cx + w // 2].copy()
red1, grey, dred = grab(2969, 906), grab(3035, 906), grab(3035, 962); amb1, amb0 = grab(2969, 1003), (grab(3035, 1003) * .62).astype(np.uint8)
sprites['muteOn'] = np.dstack([red1, soft_rect(52, 32, 6, 2)]); sprites['soloOn'] = np.dstack([amb1, soft_rect(52, 32, 6, 2)])
plain(2935, 856, 3470, 1056)
MY = [882, 920, 992, 1030]; mk = soft_rect(52, 32, 6, 2)[..., None] / 255.
for x in MIX_X:
    for yy, b in zip(MY, (dred, amb0, dred, amb0)): base[yy - 16:yy + 16, x - 26:x + 26] = (b * mk + base[yy - 16:yy + 16, x - 26:x + 26] * (1 - mk)).astype(np.uint8)

#---- medidores: apagados en la base; una fila encendida por color
vx = [3662, 3732]; vy = [1311 - 20.5 * i for i in range(13)]
led = im[int(1311) - 10:int(1311) + 10, 3662 - 20:3662 + 20].copy()
hsv = cv2.cvtColor(led, cv2.COLOR_BGR2HSV)
for nm, h in (('ledG', None), ('ledA', 14), ('ledR', 0)):
    q = hsv.copy();
    if h is not None: q[..., 0] = h
    sprites[nm] = np.dstack([cv2.cvtColor(q, cv2.COLOR_HSV2BGR), soft_rect(40, 20, 3, 2)])
    off = (cv2.cvtColor(q, cv2.COLOR_HSV2BGR) * .22 + 6).astype(np.uint8)
    for i, yy in enumerate(vy):
        if nm != ('ledG' if i < 9 else 'ledA' if i < 11 else 'ledR'): continue
        for x in vx: yy_ = int(round(yy)); q_ = soft_rect(40, 20, 3, 2)[..., None] / 255.; base[yy_ - 10:yy_ + 10, x - 20:x + 20] = (off * q_ + np.array([14, 15, 15]) * (1 - q_)).astype(np.uint8)

#---- interruptores
sprite('thumb', 1008 - 17, 1095 - 11, 1008 + 17, 1095 + 11, soft_rect(34, 22, 3, 2))
for x, a, b in ((1008, 1056, 1148), (2271, 1262, 1358)): base[a + 10:b - 10, x - 19:x + 19] = np.clip(cv2.GaussianBlur(np.tile(np.median(im[a + 14:a + 20, x - 19:x + 19], 0), (b - a - 20, 1, 1)).astype(np.float32), (0, 0), 1), 0, 255)
sprite('throwOff', 3705 - 44, 800 - 46, 3705 + 44, 800 + 46, soft_rect(88, 92, 20, 6)); sprites['throwOn'] = sprites['throwOff'][::-1].copy()
# ruedas
sprite('wheelP', 264, 1662, 326, 1876); sprite('wheelM', 400, 1662, 460, 1876)
# tecla del teclado numerico sin numero, para los botones de la franja de abajo
key = im[1018 - 28:1018 + 28, 1960 - 38:1960 + 38].copy(); mask = np.zeros(key.shape[:2], np.uint8); mask[13:43, 24:52] = 255; key = cv2.inpaint(key, mask, 5, cv2.INPAINT_TELEA); sprites['key'] = np.dstack([key, soft_rect(76, 56, 8, 2)])
ex = im[972 - 28:972 + 28, 3640 - 100:3640 + 100].copy(); mask = np.zeros(ex.shape[:2], np.uint8); mask[12:44, 24:176] = 255; ex = cv2.inpaint(ex, mask, 7, cv2.INPAINT_TELEA); lit = np.hstack([ex[:, :38], ex[:, -38:]]); sprites['keyLit'] = np.dstack([lit, soft_rect(76, 56, 10, 3)])

#---- rotulos
def erase(x0, y0, x1, y1, dark=False, thr=14):
    a = base[y0 - 8:y1 + 8, x0 - 8:x1 + 8]; g = cv2.cvtColor(a, cv2.COLOR_BGR2GRAY).astype(int); md = np.median(g); m = (g < md - thr) if dark else (g > md + thr)
    m = cv2.dilate(m.astype(np.uint8), np.ones((5, 5), np.uint8)); m[:8] = m[-8:] = 0; m[:, :8] = m[:, -8:] = 0; base[y0 - 8:y1 + 8, x0 - 8:x1 + 8] = cv2.inpaint(a, m, 5, cv2.INPAINT_TELEA)
labels = []
def label(t, cx, cy, size, col=(204, 198, 184), anchor='mm', region=None, dark=False):
    if region: erase(*region, dark=dark)
    labels.append((t, cx, cy, size, col, anchor))
INK = (38, 35, 31)
label('SOUND WORKSTATION', 455, 366, 27, (222, 214, 196), region=(316, 350, 596, 380), dark=False)
for r in range(4):
    for c in range(4): x = [283, 439, 595, 752][c]; y = [557, 717, 879, 1039][r]; label('PAD %d' % ((3 - r) * 4 + c + 1), x, y, 21, anchor='lm', region=(x - 6, y - 12, x + 84, y + 11))
label('FM ENGINE (DX7 / TX81Z)', 1248, 517, 30, INK, region=(1080, 500, 1412, 534), dark=True); label('6 OPERATORS', 1159, 750, 23, region=(1086, 736, 1228, 763))
plain(1352, 554, 1548, 662, hole=(1452, 652, 49)); label('ALGORITHM', 1451, 720, 23, region=(1386, 706, 1516, 736)); label('FEEDBACK', 1451, 894, 23, region=(1392, 880, 1510, 908))
label('RESONANCE', 1451, 1161, 23, region=(1386, 1147, 1516, 1177)); label('VCF ENV AMOUNT', 1451, 1340, 23, region=(1360, 1326, 1540, 1356)); label('FILTER CUTOFF', 1270, 1184, 23, region=(1194, 1168, 1350, 1200))
label('LFO RATE', 1070, 1340, 23, region=(1018, 1324, 1122, 1356)); label('LFO DEPTH', 1270, 1340, 23, region=(1210, 1324, 1332, 1356)); plain(1106, 1206, 1186, 1324, hole=(1070, 1274, 56))
label('SAW', 1072, 1070, 22, anchor='lm', region=(1032, 1054, 1166, 1150)); label('SQUARE', 1072, 1101, 22, anchor='lm'); label('PULSE', 1072, 1132, 22, anchor='lm')
label('TAP', 590, 1222, 22, region=(550, 1206, 634, 1262)); label('TEMPO', 590, 1246, 22); label('DUB SIREN', 709, 1225, 22, region=(646, 1208, 770, 1242)); label('SIREN PITCH', 839, 1352, 22, region=(776, 1336, 906, 1366)); plain(812, 1204, 862, 1250)
label('DATA DIAL', 1735, 1194, 23, region=(1678, 1180, 1792, 1210))
for a, b, x, w in (('FM', 'DX / TX', 1643, 40), ('ANALOG', 'CS01', 1735, 46), ('M1 / D50', 'U110 / PROTEUS', 1826, 34)): erase(x - w, 1226, x + w, 1280)
label('FM', 1643, 1241, 21); label('DX / TX', 1643, 1264, 21); label('ANALOG', 1735, 1241, 21); label('CS01', 1735, 1264, 21); label('M1 / D50', 1826, 1264, 21); erase(1680, 1332, 1790, 1390); label('U110 /', 1826, 1351, 21); label('PROTEUS', 1826, 1374, 21)
label('CURSOR', 1960, 1264, 21, region=(1916, 1250, 2006, 1280)); label('LAYOUT', 2127, 1264, 21, region=(2084, 1250, 2170, 1280)); label('SAMPLER COLOR', 2316, 1240, 23, region=(2226, 1226, 2406, 1256))
erase(2316, 1256, 2400, 1366)
for t, y in (('CLEAN', 1270), ('MPC60', 1296), ('SP1200', 1321), ('HR16', 1347)): label(t, 2321, y, 21, anchor='lm')
label('TIME', 3570, 706, 23, region=(3536, 692, 3606, 722)); label('FEEDBACK', 3707, 706, 23, region=(3646, 692, 3768, 722)); label('SPRING', 3572, 863, 23, region=(3526, 850, 3618, 900)); label('REVERB', 3572, 887, 23)
label('VU', 3662, 1342, 22, region=(3640, 1328, 3686, 1358)); label('VU', 3732, 1342, 22, region=(3710, 1328, 3756, 1358))
for y, t in ((901, 'MUTE  /  SOLO'), (1011, 'MUTE  /  SOLO')): pass
plain(975, 768, 1350, 912)                                 # los algoritmos se dibujan vivos
S = 3; layer = Image.new('RGBA', (W, H), (0, 0, 0, 0)); d = ImageDraw.Draw(layer)
for t, x, y, s, c, an in labels: d.text((x, y), t, font=ImageFont.truetype(FONT, s), fill=c + (235,), anchor=an)
# iconos de onda
for y, pts in ((1070, [(1038, 1076), (1048, 1064), (1048, 1076), (1058, 1064), (1058, 1076)]), (1101, [(1038, 1107), (1038, 1095), (1048, 1095), (1048, 1107), (1058, 1107), (1058, 1095)]), (1132, [(1038, 1138), (1038, 1126), (1042, 1126), (1042, 1138), (1054, 1138), (1054, 1126), (1058, 1126)])): d.line(pts, fill=(204, 198, 184, 230), width=2)
layer = layer.filter(ImageFilter.GaussianBlur(.7)); L = np.array(layer).astype(float); a = L[..., 3:] / 255.; rgb = L[..., 2::-1]
base = np.clip(base * (1 - a) + rgb * a, 0, 255).astype(np.uint8)
# 'EXPORT STEMS' en la pieza y en la base
def export_text(arr, cx, cy):
    q = Image.fromarray(arr[..., 2::-1].copy() if arr.shape[2] == 3 else arr[..., [2, 1, 0]].copy()); ImageDraw.Draw(q).text((cx, cy), 'EXPORT STEMS', font=ImageFont.truetype(FONT, 26), fill=(58, 32, 10), anchor='mm'); return np.array(q)[..., ::-1]
b = base[940:1004, 3540:3740]; mm = np.zeros(b.shape[:2], np.uint8); mm[16:46, 14:186] = 255; mm = mm * (cv2.dilate((cv2.cvtColor(b, cv2.COLOR_BGR2GRAY) < 165).astype(np.uint8), np.ones((5, 5)))); b2 = cv2.inpaint(b, mm, 5, cv2.INPAINT_TELEA); base[940:1004, 3540:3740] = export_text(b2, 100, 32)
sprites.pop('export')
#---- recorte: instrumento con su suelo
CX0, CY0, CX1, CY1 = 42, 186, 3990, 2268
cv2.imwrite(os.path.join(OUT, 'kingston_panel.jpg'), base[CY0:CY1, CX0:CX1], [cv2.IMWRITE_JPEG_QUALITY, 91])
# atlas
x = y = rowh = 0; AW = 1024; pos = {}
order = sorted(sprites.items(), key=lambda kv: -kv[1].shape[0]); placed = []
for n, s in order:
    h, w = s.shape[:2]
    if x + w + 2 > AW: x = 0; y += rowh + 2; rowh = 0
    placed.append((n, x, y, w, h)); x += w + 2; rowh = max(rowh, h)
atlas = np.zeros((y + rowh, AW, 4), np.uint8)
for n, x, y, w, h in placed: atlas[y:y + h, x:x + w] = sprites[n]
cv2.imwrite(os.path.join(OUT, 'kingston_piezas.png'), atlas)
with open(os.path.join(OUT, 'KingstonSkin.h'), 'w') as f:
    f.write('// generado por tools/piel.py: donde esta cada pieza en kingston_piezas.png (pixeles, a 3x)\n#pragma once\nnamespace kingston_skin\n{\nstruct Piece { int x, y, w, h; };\n')
    for n, x, y, w, h in sorted(placed): f.write('inline constexpr Piece %s { %d, %d, %d, %d };\n' % (n, x, y, w, h))
    f.write('}\n')
print(base.shape, atlas.shape, len(sprites))
