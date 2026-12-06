"""Descarga de audio desde un enlace (integracion de AudioConverter en XStudio).

Misma logica que la app AudioConverter: yt-dlp con el mejor audio, conversion con el FFmpeg
incluido (imageio-ffmpeg, sin ffprobe) y SponsorBlock para quitar patrocinios, intros y
outros. En XStudio el formato por defecto es WAV para abrirlo sin perdidas en el editor de onda.

  xs.download {url, outDir, format: "wav"|"mp3"|"m4a"|"flac", quality: "320", sponsorblock: true}
"""
from __future__ import annotations

import os
import re
import subprocess

_DURATION_RE = re.compile(r"Duration:\s*(\d+):(\d{2}):(\d{2}(?:\.\d+)?)")
_INPUT_RE = re.compile(r"Input #0,\s*([^,]+(?:,[^,\s]+)*?),\s*from")
_STREAM_RE = re.compile(r"Stream #0:\d+.*?:\s*(Audio|Video|Subtitle|Data):\s*([A-Za-z0-9_]+)")
_patched = False


class Cancelled(Exception):
    pass


def _patch_ffprobe():
    """imageio-ffmpeg trae ffmpeg pero no ffprobe: yt-dlp lee la duracion con 'ffmpeg -i'."""
    global _patched
    if _patched:
        return
    from yt_dlp.postprocessor.ffmpeg import FFmpegPostProcessor
    from yt_dlp.utils import PostProcessingError

    original = FFmpegPostProcessor.get_metadata_object

    def get_metadata_object(self, path, opts=[]):  # noqa: B006
        if self.probe_available and self.probe_basename == "ffprobe":
            return original(self, path, opts)
        if not self.available:
            raise PostProcessingError("No se encontro ffmpeg.")
        kw = {"creationflags": 0x08000000} if os.name == "nt" else {}
        proc = subprocess.run([self.executable, "-hide_banner", "-i", self._ffmpeg_filename_argument(path)],
                              stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                              encoding="utf-8", errors="replace", **kw)
        out = proc.stderr or ""
        fmt: dict = {}
        m = _DURATION_RE.search(out)
        if m:
            h, mi, s = m.groups()
            fmt["duration"] = str(int(h) * 3600 + int(mi) * 60 + float(s))
        m = _INPUT_RE.search(out)
        if m:
            fmt["format_name"] = m.group(1).strip()
        return {"format": fmt, "streams": [{"codec_type": k.lower(), "codec_name": c.lower()} for k, c in _STREAM_RE.findall(out)]}

    FFmpegPostProcessor.get_metadata_object = get_metadata_object
    _patched = True


def _friendly(message: str) -> str:
    message = re.sub(r"\x1b\[[0-9;]*m", "", message).replace("ERROR: ", "").strip()
    low = message.lower()
    if "unsupported url" in low:
        return "El enlace no es compatible o no es un video valido."
    if "private video" in low or "sign in" in low:
        return "El video es privado o requiere iniciar sesion."
    if "unable to download" in low or "urlopen error" in low or "getaddrinfo" in low:
        return "No se pudo conectar. Revisa tu conexion a Internet. " + message[:300]
    return message[:500] or "Error desconocido."


def h_download(p, ctx):
    import imageio_ffmpeg
    import yt_dlp
    from yt_dlp.utils import DownloadError

    _patch_ffprobe()
    progress, cancelled = ctx["progress"], ctx["cancelled"]
    url = str(p["url"]).strip()
    out_dir = p.get("outDir") or os.path.join(os.path.expanduser("~"), "Downloads")
    codec = str(p.get("format", "wav")).lower()
    quality = str(p.get("quality", "320"))
    os.makedirs(out_dir, exist_ok=True)
    ffmpeg = imageio_ffmpeg.get_ffmpeg_exe()
    argv = ["--ignore-config", "--no-playlist", "--format", "bestaudio/best", "--extract-audio", "--audio-format", codec,
            "--audio-quality", quality if codec in ("mp3", "m4a") else "0", "--embed-metadata" if codec != "wav" else "--no-embed-metadata",
            "--windows-filenames", "--ffmpeg-location", ffmpeg, "--output", os.path.join(out_dir, "%(title).180B.%(ext)s"), url]
    if p.get("sponsorblock", True):
        argv[argv.index("--windows-filenames"):argv.index("--windows-filenames")] = ["--sponsorblock-remove", "all"]
    opts = yt_dlp.parse_options(argv).ydl_opts
    state = {"path": None}

    def hook(d):
        if cancelled():
            raise Cancelled()
        if d.get("status") == "downloading":
            total = d.get("total_bytes") or d.get("total_bytes_estimate") or 0
            done = d.get("downloaded_bytes") or 0
            pct = min(done / total, 1.0) * 85 if total else None
            parts = ["Descargando audio"]
            if d.get("speed"):
                parts.append(f"{d['speed'] / 1_048_576:.1f} MB/s")
            if d.get("eta") is not None:
                parts.append(f"quedan {int(d['eta'])} s")
            progress({"stage": "download", "pct": pct, "message": " - ".join(parts)})
        elif d.get("status") == "finished":
            progress({"stage": "download", "pct": 85, "message": "Descarga completa. Procesando audio..."})

    names = {"SponsorBlock": "Buscando anuncios y patrocinios (SponsorBlock)...", "ExtractAudio": "Convirtiendo audio con FFmpeg...",
             "ModifyChapters": "Eliminando segmentos patrocinados...", "Metadata": "Escribiendo metadatos...", "MoveFiles": "Guardando archivo..."}

    def pp_hook(d):
        if cancelled():
            raise Cancelled()
        pp = d.get("postprocessor", "")
        if d.get("status") == "started":
            steps = list(names)
            i = steps.index(pp) if pp in steps else 0
            progress({"stage": "convert", "pct": 85 + 15 * i / len(steps), "message": names.get(pp, "Procesando...")})
        elif d.get("status") == "finished":
            fp = (d.get("info_dict") or {}).get("filepath")
            if fp:
                state["path"] = fp

    class _Log:
        def debug(self, m): pass
        def info(self, m): pass
        def warning(self, m):
            if "SponsorBlock" in m:
                progress({"stage": "convert", "message": "Aviso SponsorBlock: " + m.split("] ")[-1][:120]})
        def error(self, m): pass

    opts.update({"sponsorblock_remove": ["all"] if p.get("sponsorblock", True) else [], "quiet": True, "noprogress": True,
                 "logger": _Log(), "progress_hooks": [hook], "postprocessor_hooks": [pp_hook], "overwrites": True,
                 "retries": 10, "fragment_retries": 10, "concurrent_fragment_downloads": 4})
    progress({"stage": "download", "pct": 0, "message": "Obteniendo informacion del enlace..."})
    try:
        with yt_dlp.YoutubeDL(opts) as ydl:
            info = ydl.extract_info(url, download=True)
    except DownloadError as e:
        if cancelled():
            raise Cancelled()
        raise RuntimeError(_friendly(str(e)))
    if info and not state["path"]:
        dl = info.get("requested_downloads") or []
        if dl:
            state["path"] = dl[-1].get("filepath")
    if not state["path"] or not os.path.exists(state["path"]):
        raise RuntimeError("La descarga termino pero no se encontro el archivo de audio.")
    progress({"stage": "convert", "pct": 100, "message": "Listo"})
    return {"path": state["path"], "title": (info or {}).get("title") or "audio", "duration": (info or {}).get("duration")}


def register(handlers: dict) -> None:
    handlers["xs.download"] = h_download
