# SP1200-Studio

Emulador de la E-mu SP-1200 para XStudio Suite: VST3 + Standalone propios y, mas adelante, una sala
dentro de la suite. Arranca con la EPROM y el disco del sistema **del usuario**: nada de firmware ni
sonidos va al repositorio (`.gitignore` excluye `*.bin`, `*.rom`, `*.epm`, `*.img`, `*.hfe` y `*.pdf`).

## Lo que dice el manual de servicio (comprobado)

- Z-80A a 3,3 MHz, 8 KB de EPROM y 64 KB de RAM dinamica; una PAL decodifica la memoria (p. 43).
- CTC Z80: interrupcion cada 1,2 ms para leer botones y faders, y tempo del secuenciador (ZC2 -> CT1).
- SIO Z80: canal A para MIDI y disquete, canal B para SMPTE/Sync. El disquete se maneja con el SIO y
  un separador de sincronismo propio (fig. 4), **no** con un WD177x.
- ADC de 8 entradas para los faders (dos puertos de E/S); el fader 8 comparte entrada con los botones dinamicos.
- La EPROM (8 KB, "SP-1200 REV B") solo arranca, prueba y guarda: el sistema operativo se carga del disquete.

## Fases

1. **Estructura, compilacion y validacion** (hecho): Z80 exacto a nivel de ciclo (floooh/chips, zlib),
   carpeta del usuario con SHA1/CRC32, VST3/Standalone y GitHub Actions.
2. Mapa de memoria y E/S desde el esquema; CTC, SIO, LCD, botones y faders; arrancar la EPROM hasta
   "Loading Software / Insert Diskette".
3. Disquete (formato del SIO) y carga del sistema operativo; motor de sonido a 26,04 kHz y 12 bits.
4. Interfaz fotorrealista, sala en XStudio, 8 salidas + Mix, entrada para samplear, MIDI y sincronia.
