"""Extensiones del motor de Xtraker para XStudio.

Se registran encima del servidor RPC original de Xtraker (mismo protocolo, mismos modelos):

  xs.drums.separate  {input, outDir, isolate?, sensitivity?, quality? ("max" | "auto" | "balanced" | "fast")}
      Separa una bateria en piezas con MDX23C DrumSep (bombo, caja, toms, charles, ride, crash),
      reconcilia las piezas para que sumen exactamente la bateria y detecta los golpes de cada
      pieza (tiempos y velocidades) para crear un canal con sus notas MIDI por pieza.
      Con isolate=true primero aisla la bateria de la mezcla (HTDemucs 6s).

  xs.hits  {path, sensitivity?}
      Solo la deteccion de golpes de un archivo (para stems de pieza ya separados).
"""
from __future__ import annotations

from pathlib import Path

import numpy as np

PARTS = [  # (clave del modelo, id, nombre, nota General MIDI)
    ("kick", "kick", "Bombo", 36),
    ("snare", "snare", "Caja", 38),
    ("toms", "toms", "Toms", 45),
    ("hh", "hihat", "Charles", 42),
    ("ride", "ride", "Ride", 51),
    ("crash", "crash", "Crash", 49),
]


def detect_hits(y: np.ndarray, sr: int, sensitivity: float = 0.5, min_gap: float = 0.045, ref_peak: float | None = None) -> list[dict]:
    """Golpes de una pieza ya separada: inicio exacto (muestra donde arranca el ataque) y velocidad 1..127.

    Detector de envolvente pensado para piezas aisladas (bombo, caja, charles...): un golpe es una
    subida rapida de nivel (>= ~9 dB en 30 ms) que llega cerca del nivel tipico de la pieza. Asi no
    se confunden las colas largas ni el sangrado de otras piezas con golpes nuevos."""
    mono = y.mean(axis=0) if y.ndim == 2 else np.asarray(y, dtype=np.float64)
    mono = np.asarray(mono, dtype=np.float64)
    if mono.size < sr // 20:
        return []
    sens = float(np.clip(sensitivity, 0.0, 1.0))
    pad = int(0.05 * sr)
    x = np.concatenate([np.zeros(pad), np.abs(mono)])
    hop = 64
    nfr = x.size // hop
    from scipy.ndimage import maximum_filter1d, minimum_filter1d

    raw = x[: nfr * hop].reshape(nfr, hop).max(axis=1)
    if raw.max() < 1e-5:
        return []
    # envolvente de pico causal de 12 ms: cubre medio ciclo de 40 Hz (un bombo no "late" como golpes)
    def past_max(v, n):   # maximo de v[f-n+1 .. f]
        c = maximum_filter1d(v, size=n, mode="nearest")
        sh = (n - 1) // 2 if n % 2 else n // 2 - 1
        return np.concatenate([np.full(sh, c[0]), c[: c.size - sh]]) if sh > 0 else c

    def future_max(v, n):  # maximo de v[f .. f+n-1]
        return past_max(v[::-1], n)[::-1]

    def past_min(v, n):    # minimo de v[f-n .. f-1]
        c = -past_max(-v, n)
        return np.concatenate([[c[0]], c[:-1]])

    k = max(1, int(np.ceil(0.012 * sr / hop)))
    env = past_max(raw, k)
    db = 20 * np.log10(env + 1e-9)
    look = max(2, int(0.03 * sr / hop))          # 30 ms
    # nivel tipico de los golpes: percentil alto de los maximos locales
    win = max(3, int(0.05 * sr / hop))
    locmax = env[(env == maximum_filter1d(env, size=win)) & (env > env.max() * 1e-3)]
    top = float(np.percentile(locmax, 90)) if locmax.size else float(env.max())
    level_min = top * 10 ** ((-26.0 - 10.0 * (sens - 0.5)) / 20.0)   # -21..-31 dB segun sensibilidad
    rise_need = 12.0 - 6.0 * sens                                      # 9 dB con sensibilidad 0.5
    prev_min = past_min(db, look)        # minimo de los 30 ms anteriores
    ahead_max = future_max(raw, look)    # maximo de los 30 ms siguientes
    cands = []
    f = 1
    while f < nfr:
        if db[f] - prev_min[f] >= rise_need and ahead_max[f] >= level_min:
            pk = float(ahead_max[f])
            # inicio exacto en muestras: primera muestra que supera el 10 % del pico del golpe
            a = max(0, (f - k - 1) * hop)
            seg = x[a: (f + look + 1) * hop]
            idx = np.nonzero(seg >= 0.1 * pk)[0]
            start = a + (int(idx[0]) if idx.size else 0)
            cands.append((start, pk))
            f = max(f + 2, start // hop + 2)
            continue
        f += 1
    cands.sort()
    # golpes demasiado debiles frente a la bateria completa: sangrado (p. ej. bajo dentro de "toms")
    if ref_peak:
        floor = ref_peak * 10 ** ((-20.0 - 8.0 * (sens - 0.5)) / 20.0)
        cands = [c for c in cands if c[1] >= floor]
    # un golpe puede disparar varias veces (pre-eco de la separacion, rebotes): en cada grupo de
    # candidatos a menos de min_gap se queda el mas fuerte, con su propio inicio
    out = []
    i = 0
    gap_s = int(min_gap * sr)
    while i < len(cands):
        j = i
        best = cands[i]
        while j + 1 < len(cands) and cands[j + 1][0] - max(cands[j][0], best[0]) < gap_s:
            j += 1
            if cands[j][1] > best[1]:
                best = cands[j]
        start, pk = best
        t = (start - pad) / sr
        if t >= 0:
            vel = int(np.clip(round(127 * min(1.0, pk / top) ** 0.6), 1, 127))
            out.append({"t": round(t, 5), "vel": vel, "peak": round(pk, 5)})
        i = j + 1
    return out


def h_hits(p, ctx):
    from .audio_io import load_audio

    a, sr = load_audio(p["path"])
    return {"hits": detect_hits(a, sr, float(p.get("sensitivity", 0.5)))}


def h_drums_separate(p, ctx):
    from . import models
    from .audio_io import load_audio, save_audio, to_2d
    from .reconcile import reconcile_stems
    from .separation import DEFAULT_SR, Cancelled, _fit, _pick, _Runner

    progress = ctx["progress"]
    need = ["drumsep"] + (["htdemucs_6s"] if p.get("isolate") else [])
    models.ensure(need, progress)
    drums, sr = load_audio(p["input"], DEFAULT_SR)
    drums = to_2d(drums)
    if drums.shape[0] == 1:
        drums = np.repeat(drums, 2, axis=0)
    from .separation import device_info
    quality = p.get("quality", "max")
    gpu = device_info().get("device") in ("cuda", "mps")
    if quality == "auto":
        # con tarjeta grafica sale gratis la maxima calidad; en CPU, el punto medio (unas 3-4 veces mas rapido)
        quality = "max" if gpu else "balanced"
    r = _Runner(progress, ctx["cancelled"], "studio" if quality != "fast" else "fast")
    if quality == "max":
        # maxima calidad: mas solapamiento (menos artefactos en las uniones) y
        # desplazamientos aleatorios en HTDemucs (promedia varias pasadas)
        r.params["mdxc_params"]["overlap"] = 8
        r.params["demucs_params"]["shifts"] = 2
        r.params["demucs_params"]["overlap"] = 0.25
    elif quality == "balanced":
        r.params["mdxc_params"]["overlap"] = 4
        r.params["demucs_params"]["shifts"] = 0
        r.params["demucs_params"]["overlap"] = 0.25
    if p.get("isolate"):
        progress({"stage": "drums", "message": "Aislando la bateria de la mezcla (HTDemucs 6s)", "pct": 5})
        r.stage_cb = lambda f: progress({"stage": "drums", "message": "Aislando la bateria", "pct": 5 + 35 * f})
        s6 = r.run("htdemucs_6s", drums, sr)
        drums = _fit(_pick(s6, "drums"), drums)
    base = 40 if p.get("isolate") else 5
    progress({"stage": "drums", "message": "Separando piezas de la bateria (DrumSep)", "pct": base})
    r.stage_cb = lambda f: progress({"stage": "drums", "message": "Separando piezas (DrumSep)", "pct": base + (85 - base) * f})
    d = r.run("drumsep", drums, sr)
    kit = {}
    for key, pid, _name, _gm in PARTS:
        x = _pick(d, key)
        if x is not None:
            kit[pid] = _fit(x, drums)
    if not kit:
        raise RuntimeError("DrumSep no devolvio piezas")
    kit = reconcile_stems(drums, kit, power=2.0)
    out = Path(p["outDir"])
    out.mkdir(parents=True, exist_ok=True)
    save_audio(out / "drums.wav", drums, sr)
    parts = []
    kit_peak = max(float(np.max(np.abs(v))) for v in kit.values())
    for i, (key, pid, name, gm) in enumerate(PARTS):
        if pid not in kit:
            continue
        if ctx["cancelled"]():
            raise Cancelled()
        progress({"stage": "drums", "message": f"Golpes de {name}", "pct": 86 + 12 * i / len(PARTS)})
        a = kit[pid]
        path = save_audio(out / f"{pid}.wav", a, sr)
        rms = float(np.sqrt(np.mean(np.square(a)))) if a.size else 0.0
        rel_db = 20 * np.log10((float(np.max(np.abs(a))) + 1e-9) / (kit_peak + 1e-9))
        # piezas que casi no suenan (p. ej. sin toms): sin golpes, para no crear canales vacios
        hits = detect_hits(a, sr, float(p.get("sensitivity", 0.5)), ref_peak=kit_peak) if rel_db > -30 and rms > 1e-4 else []
        parts.append({"id": pid, "name": name, "gm": gm, "path": str(path), "rmsDb": round(20 * np.log10(rms + 1e-9), 1),
                      "hits": hits})
    progress({"stage": "drums", "message": "Listo", "pct": 100})
    return {"sr": sr, "duration": drums.shape[1] / sr, "drums": str(out / "drums.wav"), "parts": parts}


def register(handlers: dict) -> None:
    # Cada peticion va en su hilo: si dos cargan scipy a la vez por primera vez, una lo encuentra a medias
    # ("partially initialized module"). Se carga aqui, antes de atender a nadie.
    try:
        import scipy.ndimage  # noqa: F401
        import scipy.signal  # noqa: F401

        from . import audio_io  # noqa: F401
    except Exception:  # sin scipy sigue sirviendo lo demas
        pass
    handlers["xs.drums.separate"] = h_drums_separate
    handlers["xs.hits"] = h_hits
    handlers["xs.version"] = lambda p, ctx: {"ext": 1}
