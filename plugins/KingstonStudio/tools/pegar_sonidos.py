#!/usr/bin/env python3
"""Mete un paquete .k9p al final del programa o del VST3: pegar_sonidos.py "Kingston sonidos.k9p" archivo.exe [archivo.vst3 ...]"""
import struct, sys
p = open(sys.argv[1], 'rb').read(); assert p[:5] == b'K9P1\n'
for f in sys.argv[2:]:
    b = open(f, 'rb').read()
    if b[-4:] == b'K9PX': b = b[:-12 - struct.unpack('<Q', b[-12:-4])[0]]
    open(f, 'wb').write(b + p + struct.pack('<Q', len(p)) + b'K9PX'); print(f, len(b), '->', len(b) + len(p) + 12)
