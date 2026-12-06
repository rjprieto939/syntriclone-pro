"""Punto de entrada del motor de Xtraker incluido en XStudio: el servidor original de Xtraker
mas las extensiones de XStudio (bateria por piezas con DrumSep y deteccion de golpes)."""
import multiprocessing

if __name__ == "__main__":
    multiprocessing.freeze_support()
    from xtraker_engine import server
    from xtraker_engine import xstudio_ext

    xstudio_ext.register(server.HANDLERS)
    try:
        from xtraker_engine import xstudio_download

        xstudio_download.register(server.HANDLERS)
    except Exception as e:  # noqa: BLE001  (sin yt-dlp, el resto del motor sigue funcionando)
        import sys

        print("descargas no disponibles:", e, file=sys.stderr)
    server.main()
