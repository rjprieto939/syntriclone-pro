"""Prepara el motor de Xtraker para incluirlo en XStudio (lo usa la compilacion en GitHub).

uso: python prepare_engine.py <carpeta del repo xtraker>
  - copia las extensiones de XStudio (bateria por piezas, deteccion de golpes, descargas) dentro del motor
  - genera xtraker-engine-xstudio.spec: el mismo spec de Xtraker con el punto de entrada de XStudio
    y yt-dlp + FFmpeg (imageio-ffmpeg) incluidos
"""
import shutil
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
repo = Path(sys.argv[1]).resolve()
eng = repo / "engine"
shutil.copy(here / "xstudio_ext.py", eng / "xtraker_engine" / "xstudio_ext.py")
shutil.copy(here / "xstudio_download.py", eng / "xtraker_engine" / "xstudio_download.py")
shutil.copy(here / "xstudio_engine.py", eng / "xstudio_engine.py")
spec = (eng / "xtraker-engine.spec").read_text(encoding="utf-8")
assert '["run_engine.py"]' in spec, "el spec de Xtraker cambio: revisar prepare_engine.py"
spec = spec.replace('["run_engine.py"]', '["xstudio_engine.py"]')
extra = '''
# ---- XStudio: descargas (AudioConverter) con yt-dlp y el FFmpeg de imageio-ffmpeg
hiddenimports += collect_submodules("yt_dlp") + collect_submodules("imageio_ffmpeg")
hiddenimports += ["xtraker_engine.xstudio_ext", "xtraker_engine.xstudio_download"]
datas += collect_data_files("imageio_ffmpeg", include_py_files=False) + collect_data_files("yt_dlp")
binaries += collect_dynamic_libs("imageio_ffmpeg")
for _pkg in ("yt-dlp", "imageio-ffmpeg"):
    try:
        datas += copy_metadata(_pkg)
    except Exception:
        pass

excludes = ['''
spec = spec.replace("\nexcludes = [", extra, 1)
(eng / "xtraker-engine-xstudio.spec").write_text(spec, encoding="utf-8")
print("motor preparado:", eng)
