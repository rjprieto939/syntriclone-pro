# -*- coding: utf-8 -*-
# Manual del usuario del XS-12 Turbo (emulador de la SP-12 Turbo en XStudio Suite)
import sys
sys.path.insert(0, '/home/claude/manual')
from mlib import *
import mlib

mlib.setup('Manual del usuario XS-12 Turbo', 'Emulador de la caja de ritmos SP-12 Turbo: manual de usuario',
           'XS-12 TURBO  ·  MANUAL DEL USUARIO', 'Caja de ritmos con tus EPROM en XStudio Suite',
           [('Índice', 'indice'), ('Mapa del panel', 'mapa'), ('Grabar', 'grabar'), ('Problemas', 'problemas')],
           colors.HexColor('#27B7E8'))

story = []
cover(story, 'XSTUDIO SUITE', 'XS-12 Turbo', 'Manual del usuario  ·  sala de XStudio, VST3 y Standalone', 'xs12_machine.png', 5.2 * inch,
      'Corre el sistema 2.6 original de tus EPROM. SP-12 y E-mu son marcas de sus propietarios; el XS-12 no está afiliado a ellos.<br/>'
      'PDF interactivo: el índice, el mapa del panel y las referencias en azul son enlaces.')
toc_page(story)

# 1
story.append(H1('1. Bienvenido al XS-12 Turbo', 'bienvenida'))
story.append(P('El XS-12 Turbo recrea la caja de ritmos sampler <b>SP-12 Turbo</b> de 1987. No imita su sonido: emula la máquina pieza por pieza. '
               'Su procesador Z80 ejecuta el <b>sistema 2.6 original</b> de tus propias EPROM. Las 8 voces de 12 bits tocan los sonidos de fábrica de tus ROM '
               'a 27,5 kHz, con los filtros de cada canal. Funcionan la pantalla de 2×16 caracteres, los LED, el teclado, los faders, el secuenciador, el metrónomo y el MIDI.'))
story.append(P('Hay tres maneras de usarlo, todas con el mismo motor y el mismo panel:'))
story.append(table([
    ['Versión', 'Dónde', 'Para qué'],
    ['XStudio: MÁQUINAS DE ESTUDIO', 'Botón ' + key('MÁQUINAS') + ', pestaña XS-12 Turbo, o Ctrl+6', 'Tocar y grabar dentro del estudio; el audio sale por la tarjeta que uses en XStudio.'],
    ['XS-12 Turbo.exe', 'Carpeta Plugins de XStudio o el paquete XS-12-Turbo', 'Usarlo solo, sin DAW.'],
    ['XS-12 Turbo.vst3', 'C:\\Program Files\\Common Files\\VST3', 'Instrumento en tu DAW: mezcla estéreo y 8 salidas de canal.'],
], [1.6 * inch, 2.4 * inch, 2.8 * inch]))
story.append(H2('Qué necesitas', 'necesitas'))
story += bullets([
    'Las dos EPROM del sistema 2.6: <b>SP12A26</b> (16 KB) y <b>SP12B26</b> (8 KB).',
    'Las ROM de sonidos: <b>SP12MS1</b> a <b>SP12MS4</b>, <b>SP12LS12</b> y <b>SP12LS34</b> (32 KB cada una). Sin ellas la máquina arranca pero no suena.',
    'Pueden estar sueltas o dentro de archivos .zip, en la misma carpeta o en subcarpetas.',
])
story.append(NoteBox('Importante.', 'El programa no incluye ninguna EPROM ni ROM. Se cargan de tu carpeta cada vez que arranca y no se copian a ningún sitio.'))
story.append(PageBreak())

# 2
story.append(H1('2. Primer arranque', 'arranque'))
story += steps([
    'Abre el XS-12 (en XStudio, el .exe o el VST3). La primera vez busca solo tus EPROM (sueltas o en .zip) en el Escritorio, Documentos, Descargas, Música, '
    'OneDrive y en una carpeta <b>roms</b> junto al programa, hasta tres niveles de subcarpetas. Al encontrarlas guarda una copia privada en '
    '<b>%APPDATA%\\XS-12 Turbo\\roms</b>: desde entonces arranca solo aunque muevas o borres la carpeta original.',
    'Si no la encuentra, pulsa ' + key('Carpeta de la SP-12...') + ' debajo del panel y elígela. Se recuerda para siempre.',
    'La pantalla muestra ' + disp('SP-12 Turbo') + ' / ' + disp('Vers 2.6 1/20/87') + '. Con la memoria vacía (como una máquina con la pila nueva), '
    'el XS-12 hace solo lo que harías tú: ' + key('SET-UP') + ' 23 (Special) › 12 (Clear All Memory) › ' + key('YES') + '. La máquina se reinicia.',
    'Termina en ' + disp('Seg 01 =120.0') + ' con el LED de ' + key('SEGMENT') + ' encendido: lista para tocar y grabar.',
])
story.append(Spacer(1, 6))
story.append(P('Desde entonces la memoria (secuencias, tempo, ajustes y sonidos de usuario) se guarda al cerrar en <b>%APPDATA%\\XS-12 Turbo\\memoria.bin</b> '
               '(y, en el VST3, dentro del proyecto del DAW). La próxima vez arranca directamente con todo como lo dejaste.'))
story += img('xs12_room.png', 6.7 * inch, 'La sala XS-12 dentro de XStudio (Ctrl+6).')
story.append(PageBreak())

# 3 mapa
story.append(H1('3. El panel', 'mapa'))
story.append(P('Haz clic en una zona numerada para ir a su explicación.', 'small'))
story.append(PanelMap('xs12_machine.png', 6.6 * inch, [
    (53, 89, 199, 230, 'setup', 'Set-up'), (209, 89, 365, 230, 'disco', 'Cassette/Disk'), (375, 89, 443, 230, 'sync', 'Sync'),
    (453, 89, 610, 230, 'sample', 'Sample'), (621, 89, 820, 514, 'master', 'Master Control'), (53, 241, 610, 333, 'programming', 'Programming'),
    (53, 344, 610, 522, 'performance', 'Performance'), (53, 522, 610, 624, 'pads', 'Pads'), (621, 521, 820, 625, 'transporte', 'Transporte')]))
story.append(Spacer(1, 8))
story.append(table([
    ['#', 'Zona', 'Qué hace'],
    ['1', lnk('setup', 'Set-up'), 'Funciones 11-23: afinación y nivel multi, modo multi, pads dinámicos, mezclas, asignación de canal, decay/tune, loop, borrar sonido, MIDI y Special.'],
    ['2', lnk('disco', 'Cassette/Disk'), 'Guardar y cargar secuencias y sonidos.'],
    ['3', lnk('sync', 'Sync'), 'Reloj: interno, MIDI, SMPTE o clic.'],
    ['4', lnk('sample', 'Sample'), 'Muestreo y su ganancia.'],
    ['5', lnk('master', 'Master Control'), 'Pantalla, TEMPO, flechas, ENTER, volúmenes de mezcla y metrónomo, teclado numérico (NO = 7, YES = 9).'],
    ['6', lnk('programming', 'Programming'), 'SONG/SEGMENT y las 8 teclas de edición de canción o de segmento.'],
    ['7', lnk('performance', 'Performance'), 'Los 8 faders y su modo (TUNE/DECAY, MIX, MULTI MODE).'],
    ['8', lnk('pads', 'Pads'), 'Los 8 pads y SELECT para los 4 bancos de sonidos.'],
    ['9', lnk('transporte', 'Transporte'), 'TAP/REPEAT, RUN/STOP y RECORD/EDIT.'],
], [0.3 * inch, 1.4 * inch, 5.1 * inch]))
story.append(PageBreak())

story.append(H2('Set-up', 'setup'))
story.append(P('Pulsa ' + key('SET-UP') + ' y escribe el número de la función con el teclado numérico. ' + key('YES') + ' (9) confirma y ' + key('NO') + ' (7) cancela. '
               'La lista está impresa en el panel: 11 Multi Pitch, 12 Multi Level, 13 Edit Multi Mode, 14 Dynamic Buttons, 15 Define Mix, 16 Select Mix, 17 Channel Assign, '
               '18 Decay/Tune Select, 19 Loop/Truncate, 20 Delete Sound, 21 1st Song Step, 22 MIDI Parameters, 23 Special.'))
story.append(H2('Cassette / Disk', 'disco'))
story.append(P('Las pantallas funcionan, pero el XS-12 todavía no emula la cinta ni la disquetera. Tus secuencias se conservan en la memoria guardada (capítulo ' + lnk('memoria', '9') + ').'))
story.append(H2('Sync', 'sync'))
story.append(P('1 Internal (por defecto), 2 MIDI (sigue el reloj MIDI que llegue), 3 SMPTE y 4 Click.'))
story.append(H2('Sample', 'sample'))
story.append(P('Las pantallas de muestreo responden, pero el XS-12 todavía no samplea la entrada de audio. Para meter sonidos propios usa ' + lnk('propios', 'arrastrar WAV o MP3 a un pad') + '.'))
story.append(H2('Master Control', 'master'))
story += bullets([
    key('TEMPO') + ' y luego el número (por ejemplo 9 0 ' + key('ENTER') + ') cambia el tempo; las flechas ' + key('←') + ' ' + key('→') + ' recorren opciones.',
    key('MIX VOLUME') + ': volumen general. ' + key('METRONOME VOLUME') + ': volumen del clic. Gira las perillas con el ratón (arrastrar arriba/abajo o rueda).',
    'Teclado numérico: dígitos, y ' + key('NO') + ' / ' + key('YES') + ' debajo del 7 y del 9 como en la máquina.',
])
story.append(H2('Programming', 'programming'))
story.append(P(key('SONG/SEGMENT') + ' cambia entre modo canción (LED SONG) y modo segmento (LED SEGMENT). Cada una de las 8 teclas tiene dos funciones: '
               'en <b>modo segmento</b> hace la de abajo y en <b>modo canción</b> la de arriba.'))
story.append(table([
    ['Tecla', 'Modo canción (arriba)', 'Modo segmento (abajo)'],
    ['1', 'TRIGGER', 'METRONOME (figura del clic)'], ['2', 'REPEAT', 'SWING'], ['3', 'SUBSONG', 'COPY'], ['4', 'END', 'TIME SIGNATURE'],
    ['5', 'INSERT', 'SEGMENT LENGTH'], ['6', 'DELETE', 'ERASE'], ['7', 'TEMPO CHANGE', 'AUTO CORRECT (cuantizar)'], ['8', 'MIX CHANGE', 'STEP PROGRAM'],
], [0.8 * inch, 2.6 * inch, 3.4 * inch]))
story.append(H2('Performance', 'performance'))
story.append(P('Los 8 faders se arrastran con el ratón (o la rueda encima). ' + key('PERFORMANCE') + ' elige qué controlan: ' + key('TUNE/DECAY') + ' (afinación o caída de cada pad), ' +
               key('MIX') + ' (nivel de cada pad) o ' + key('MULTI MODE') + ' (un solo sonido repartido en los 8 faders). Con la MPK mini se mueven con sus perillas (' + lnk('mpk', 'capítulo 7') + ').'))
story.append(H2('Pads y bancos', 'pads'))
story.append(P('Los 8 pads negros disparan sonidos. ' + key('SELECT') + ' cambia de banco; los LED 1-4 indican cuál. Debajo y encima de cada pad están los nombres de fábrica '
               '(banco 1: bombos, cajas, toms y percusión; los bancos de USER son para tus sonidos).'))
story.append(H2('Transporte', 'transporte'))
story.append(P(key('RUN/STOP') + ' arranca y para (LED verde). ' + key('RECORD/EDIT') + ' activa la grabación (LED rojo). ' + key('TAP/REPEAT') + ' repite el pad mientras lo mantienes.'))
story.append(PageBreak())

# 4 tocar / teclado
story.append(H1('4. Tocar', 'tocar'))
story.append(P('Haz clic en los pads o usa el teclado de la computadora:'))
story.append(table([
    ['Tecla del PC', 'En el XS-12', 'Tecla del PC', 'En el XS-12'],
    ['A S D F', 'Pads 1-4', 'G H J K', 'Pads 5-8'],
    ['Espacio', 'RUN/STOP', 'R', 'RECORD/EDIT'],
    ['T', 'TAP/REPEAT', 'Enter', 'ENTER'],
    ['0-9', 'Teclado numérico', '← →', 'Flechas'],
], [1.4 * inch, 1.9 * inch, 1.4 * inch, 2.1 * inch]))
story.append(P('Las teclas del PC se pueden mantener a la vez (por ejemplo R + Espacio para grabar). Con el ratón solo se puede pulsar una cosa a la vez; por eso ' + key('RECORD/EDIT') + ' se queda hundida (ver el capítulo siguiente).'))
story.append(PageBreak())

# 5 grabar
story.append(H1('5. Grabar un ritmo (RECORD + RUN)', 'grabar'))
story.append(P('En la SP-12 se graba en <b>modo segmento</b>. El XS-12 ya arranca así (LED ' + key('SEGMENT') + ' encendido y ' + disp('Seg 01') + ' en pantalla).'))
story += steps([
    'Si estás en canción (LED SONG), pulsa ' + key('SONG/SEGMENT') + ' hasta ver ' + disp('Seg 01') + '. Con los números eliges otro segmento.',
    'Opcional: ' + key('TEMPO') + ', escribe el tempo y ' + key('ENTER') + '. ' + key('METRONOME') + ' (la tecla 1 de Programming) muestra la figura del clic, ' + disp('Metronome: 1/4') + ' de fábrica.',
    '<b>Con el ratón:</b> haz clic en ' + key('RECORD/EDIT') + ' (se queda hundida) y después clic en ' + key('RUN/STOP') + '. '
    '<b>Con el teclado:</b> mantén R y pulsa Espacio. <b>Con la MPK mini:</b> igual, con el ratón o el teclado, y toca en sus pads.',
    'Se encienden los LED rojo y verde y suena el metrónomo en cada negra. Toca los pads: el segmento da la vuelta y vas añadiendo golpes (sobregrabación).',
    key('RUN/STOP') + ' para. Vuelve a pulsarlo para escucharlo. ' + key('AUTO CORRECT') + ' ajusta la cuantización y ' + key('ERASE') + ' borra golpes de un pad mientras suena.',
])
story.append(NoteBox('El metrónomo', 'suena mientras grabas, por la mezcla, con el volumen de ' + key('METRONOME VOLUME') + '. Si no lo oyes, sube esa perilla.'))
story.append(Spacer(1, 6))
story.append(H2('Canciones', 'canciones'))
story.append(P('En modo canción encadenas segmentos paso a paso: con ' + key('SONG/SEGMENT') + ' pasa a ' + disp('Song 01') + ', y con ' + key('INSERT') + ', ' + key('DELETE') + ', ' +
               key('REPEAT') + ', ' + key('END') + ', ' + key('TEMPO CHANGE') + ' y ' + key('MIX CHANGE') + ' construyes la lista; ' + key('RUN/STOP') + ' la reproduce.'))
story.append(PageBreak())

# 6 sonidos propios
story.append(H1('6. Tus propios sonidos (WAV / MP3)', 'propios'))
story += steps([
    'Arrastra un archivo WAV o MP3 (también AIFF, FLAC u OGG) encima de un pad. El borde del pad se ilumina al pasar por encima.',
    'Se convierte a mono, 27,5 kHz y 12 bits (como lo sampleraría la máquina) y sustituye al sonido de ese pad <b>en el banco elegido</b> con SELECT.',
    'El pad muestra el nombre del archivo y un punto azul. Funciona con el secuenciador, el MIDI y los faders de afinación y nivel, como un sonido de la máquina.',
])
story.append(P('Clic derecho en un pad: <i>Cargar WAV/MP3 en este pad...</i> o <i>Volver al sonido de fábrica</i>. La asignación se recuerda (se guarda la ruta del archivo: no lo muevas de carpeta).'))
story.append(H2('Desde la Onda de XStudio', 'onda'))
story.append(P('Edita un sonido en la Onda (recorta, normaliza, aplica efectos) y elige <b>Archivo › Guardar sonido para XS-10 / MPC3000 / XS-12 › XS-12 Turbo › Pad n</b>. '
               'Si hay una selección se guarda solo esa parte. Se abre la sala XS-12 con el sonido ya en el pad. El WAV queda en Documentos\\XStudio\\Sonidos\\XS-12.'))
story.append(PageBreak())

# 7 MIDI / MPK
story.append(H1('7. MIDI y MPK mini', 'mpk'))
story.append(table([
    ['En la MPK mini', 'En el XS-12'],
    ['Pads (notas 36-43 por cualquier canal; banco B 44-51 por el canal 10)', 'Pulsan los pads 1-8 del panel en el banco elegido, como con la mano: sirven para grabar.'],
    ['Perillas K1-K8 (CC 70-77; MK2: CC 1-8)', 'Mueven los faders 1-8 (y los faders de pantalla las siguen).'],
    ['Teclado y demás MIDI', 'Entra por el MIDI IN de la máquina; el sistema lo interpreta según ' + key('SET-UP') + ' 22 (MIDI Parameters).'],
], [2.5 * inch, 4.3 * inch]))
story.append(Spacer(1, 6))
story.append(P('El controlador se activa solo: en XStudio al entrar en MÁQUINAS DE ESTUDIO, y en el .exe en cuanto lo enchufas. Los pads 1-8 de la MPK (notas 36-43) funcionan por cualquier canal. En el DAW, pon el MIDI de la pista en el XS-12.'))
story.append(H2('Salidas', 'salidas'))
story.append(P('El VST3 tiene la mezcla estéreo y 8 salidas mono, una por canal, como las salidas individuales de la máquina. Los canales 1 y 2 tienen filtro y envolvente (toms), '
               'los 3 a 6 un filtro fijo y los 7 y 8 salen directos. La mezcla no lleva el metrónomo en las salidas individuales.'))
story.append(PageBreak())

# 8/9 memoria y problemas
story.append(H1('8. Problemas y soluciones', 'problemas'))
story.append(table([
    ['Qué pasa', 'Causa', 'Qué hacer'],
    ['"Elige la carpeta con las EPROM"', 'No encontró SP12A26 / SP12B26.', 'Pulsa Carpeta de la SP-12... y elige la carpeta (sirven .zip).'],
    ['Arranca pero no suena', 'Faltan ROM de sonidos o MIX VOLUME abajo.', 'Comprueba SP12MS1-4 y SP12LS12/34; sube MIX VOLUME y los faders en modo MIX.'],
    ['RECORD + RUN no graba', 'Estás en modo canción.', 'SONG/SEGMENT hasta ver Seg 01 (LED SEGMENT) y repite.'],
    ['No oigo el metrónomo', 'METRONOME VOLUME abajo.', 'Sube la perilla; el clic suena mientras grabas.'],
    ['La pantalla de la sala está en blanco', 'XStudio no tiene salida de audio.', 'Elige la tarjeta en Configuración de audio (F9): la máquina corre con el audio.'],
    ['Los pads de la MPK no hacen nada', 'Otro programa usa la MPK, o los pads mandan notas distintas.', 'Cierra los otros programas; los pads deben mandar las notas 36-43 (de fábrica en la MPK mini).'],
    ['Quiero empezar de cero', 'Memoria guardada.', 'SET-UP 23 › 12 › YES (Clear All Memory), o borra memoria.bin.'],
], [1.8 * inch, 2.0 * inch, 3.0 * inch]))
story.append(Spacer(1, 10))
story.append(H1('9. Memoria y especificaciones', 'memoria'))
story.append(table([
    ['Componente', 'En el XS-12'],
    ['CPU', 'Z80 a 3,3 MHz ejecutando tus EPROM (16 KB + 8 KB) con 40 KB de RAM'],
    ['Temporizador y reloj', 'Z80 CTC: barrido del panel cada 1,2 ms y reloj del secuenciador (canales encadenados)'],
    ['Pantalla', 'LCD HD44780 de 2×16 con caracteres propios'],
    ['Sonido', '8 voces de 12 bits a 27,5 kHz; ROM de fábrica (bancos 1-4) y 2 bancos de RAM de usuario'],
    ['MIDI', 'Z80 SIO: MIDI IN interpretado por el propio sistema'],
    ['Memoria guardada', '%APPDATA%\\XS-12 Turbo\\memoria.bin y el proyecto del DAW'],
    ['Pendiente', 'Muestreo por la entrada, cinta, disquetera y MIDI OUT'],
], [1.8 * inch, 5.0 * inch]))
story.append(Spacer(1, 8))
story.append(P('Descargas: ' + ext('https://github.com/rjprieto939/syntriclone-pro/actions', 'github.com/rjprieto939/syntriclone-pro › Actions') + ' (XS-12-Turbo y Build Windows). '
               'El núcleo Z80 es de Andre Weissflog (chips, licencia zlib). SP-12 y E-mu Systems son marcas de sus propietarios; el XS-12 no reproduce sus logotipos.', 'small'))

doc = ManualDoc('/home/claude/manual/Manual_XS-12_Turbo.pdf')
doc.multiBuild(story)
print('ok')
