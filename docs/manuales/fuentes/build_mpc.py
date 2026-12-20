# -*- coding: utf-8 -*-
# Manual del usuario de MPC3000 Studio (X3000)
import sys
sys.path.insert(0, '/home/claude/manual')
from mlib import *
import mlib

mlib.setup('Manual del usuario MPC3000 Studio', 'La MPC3000 real (sistema 3.11) en VST3 y Standalone: manual de usuario',
           'MPC3000 STUDIO  ·  MANUAL DEL USUARIO', 'X3000 · sistema 3.11 real en tu computadora',
           [('Índice', 'indice'), ('Panel', 'panel'), ('Grabar', 'grabar'), ('Programas', 'programas'), ('Problemas', 'problemas')],
           colors.HexColor('#E04A3A'))

story = []
cover(story, 'XSTUDIO SUITE', 'MPC3000 Studio', 'Manual del usuario  ·  VST3, Standalone y paquete de XStudio', 'mpc_panel.png', 4.6 * inch,
      'Corre el sistema operativo 3.11 original de tu MPC.SYS. Akai y MPC son marcas de sus propietarios; el X3000 no está afiliado a ellos ni reproduce sus logotipos.')
toc_page(story)

story.append(H1('1. Qué es MPC3000 Studio', 'que'))
story.append(P('MPC3000 Studio pone la <b>MPC3000 real</b> en tu computadora. Un emulador (basado en MAME) corre el <b>sistema 3.11</b> de tu archivo MPC.SYS, y el panel '
               '<b>X3000</b> lo maneja: pantalla, botones, pads con velocidad, rueda DATA ENTRY, slider NOTE VARIATION y LED. El sonido sale por el plugin: '
               'el estéreo principal y las 8 salidas individuales.'))
story.append(table([
    ['Versión', 'Para qué'],
    ['MPC3000 Studio.exe', 'Usarla sola, sin DAW.'],
    ['MPC3000 Studio.vst3', 'Instrumento en tu DAW: estéreo + 4 buses estéreo (Out 1-2 ... 7-8).'],
    ['En XStudio', 'Pestaña MPC3000 de MÁQUINAS DE ESTUDIO (Ctrl+7), dentro de la ventana de XStudio. También va suelta en la carpeta Plugins\\MPC3000 Studio, con acceso en el menú Inicio.'],
], [1.9 * inch, 4.9 * inch]))
story.append(H2('Qué necesitas', 'necesitas'))
story += bullets([
    'Tu archivo <b>MPC.SYS</b> del disquete de sistema 3.11. No hacen falta las EPROM ni la ROM del panel: el panel se emula.',
    'Windows 10/11 de 64 bits. El emulador viene al lado (carpeta MPC3000-MAME).',
])
story.append(NoteBox('Tu MPC.SYS', 'no se incluye ni se distribuye. Se copia solo a %APPDATA%\\MPC3000-Studio\\roms en tu computadora.'))
story.append(PageBreak())

story.append(H1('2. Instalar y arrancar', 'arranque'))
story += steps([
    'Abre <b>MPC3000 Studio.exe</b>. Busca tu MPC.SYS en Documentos, Escritorio, Descargas, Música y junto al programa.',
    'Si no lo encuentra, el botón oscuro debajo de <i>INTEGRATED RHYTHM MACHINE</i> dice <i>Toca aquí y elige MPC.SYS</i>: elígelo una vez y desde entonces arranca solo.',
    'En 1 a 3 segundos la pantalla muestra ' + disp('Play/Record') + ': lista para usar. La búsqueda de discos SCSI se cancela sola si no hay disco.',
    'Para el DAW: ejecuta <b>Instalar-VST3.bat</b> como administrador (copia el plugin a la carpeta VST3 y el emulador a %APPDATA%\\MPC3000-Studio\\mame). '
    'Con el instalador de XStudio basta marcar la opción de instalar los plugins en la carpeta VST3.',
])
story.append(PageBreak())

story.append(H1('3. El panel X3000', 'panel'))
story += img('mpc_panel.png', 5.0 * inch, 'MPC3000 Studio con el sistema 3.11 en Play/Record.')
story.append(table([
    ['Zona', 'Qué hace'],
    ['Pantalla y SOFT KEY 1-4', 'La pantalla de 240×64 de la MPC; las cuatro teclas debajo eligen las opciones de cada página.'],
    ['DATA ENTRY', 'Teclado numérico, ENTER, − y +, y la rueda (arrástrala o usa la rueda del ratón encima).'],
    ['COMMANDS', 'DISK, PROGRAM/SOUNDS, MIXER/EFFECTS, MIDI, SONG, OTHER, SEQ EDIT, STEP EDIT, EDIT LOOP, TEMPO/SYNC, TRANSPOSE, SIMUL SEQ, AUTO PUNCH, COUNT IN y WAIT FOR KEY.'],
    ['CURSOR', 'Las cuatro flechas para moverte entre campos.'],
    ['DRUMS', '16 pads con velocidad (más fuerte cuanto más cerca del centro haces clic) y PAD BANK A-D, FULL LEVEL, 16 LEVELS.'],
    ['NOTE VARIATION', 'ASSIGN, AFTER y el slider.'],
    ['REAL TIME y PLAY/REC', 'ERASE, TIMING CORRECT, TAP TEMPO, MAIN SCREEN, HELP; << < LOCATE > >>, REC, OVER DUB, STOP, PLAY y PLAY START.'],
    ['Botón oscuro (menú)', 'MPC.SYS, disquetes, disco SCSI, crear programas con WAV/MP3 y la carpeta de datos.'],
], [1.8 * inch, 5.0 * inch]))
story.append(PageBreak())

story.append(H1('4. Teclado de la computadora', 'teclado'))
story.append(table([
    ['Tecla', 'En la MPC', 'Tecla', 'En la MPC'],
    ['1 2 3 4', 'Pads 13-16 (fila de arriba)', 'Q W E R', 'Pads 9-12'],
    ['A S D F', 'Pads 5-8', 'Z X C V', 'Pads 1-4 (fila de abajo)'],
    ['Mayús + pad', 'Golpe fuerte', 'Tab', 'PAD BANK'],
    ['Espacio', 'PLAY', 'Inicio', 'PLAY START'],
    ['Esc', 'STOP', 'Enter', 'ENTER'],
    ['F1-F4', 'SOFT KEY 1-4', 'F5', 'REC'],
    ['F6', 'OVER DUB', 'F7', 'TAP TEMPO'],
    ['F8', 'MAIN SCREEN', 'Flechas', 'CURSOR'],
    ['Teclado numérico', 'Números, punto, + y −', '', ''],
], [1.3 * inch, 2.1 * inch, 1.2 * inch, 2.2 * inch]))
story.append(PageBreak())

story.append(H1('5. Grabar (REC + PLAY)', 'grabar'))
story.append(P('Con el ratón no se pueden pulsar dos teclas a la vez, así que ' + key('REC') + ', ' + key('OVER DUB') + ' y ' + key('ERASE') + ' se quedan hundidas al hacer clic:'))
story += bullets([
    '<b>Grabar:</b> clic en ' + key('REC') + ' (se queda hundida) y después clic en ' + key('PLAY') + ' o ' + key('PLAY START') + '.',
    '<b>Sobregrabar:</b> clic en ' + key('OVER DUB') + ' y después en ' + key('PLAY') + '.',
    '<b>Borrar:</b> clic en ' + key('ERASE') + ' (se queda hundida mientras tocas los pads); otro clic la suelta.',
    'Para soltar una tecla hundida sin hacer nada, vuelve a hacer clic en ella.',
    '<b>Con el teclado:</b> mantén F5 (REC) y pulsa Espacio (PLAY).',
])
story.append(P('Antes de grabar, en la pantalla principal elige la secuencia, los compases y el tempo con el cursor y DATA ENTRY. ' + key('COUNT IN') + ' da un compás de entrada y ' + key('TIMING CORRECT') + ' cuantiza.'))
story.append(PageBreak())

story.append(H1('6. Crear programas con tus WAV / MP3', 'programas'))
story += img('mpc_maker.png', 3.0 * inch, 'Crear programa con WAV / MP3.')
story += steps([
    'Botón oscuro › <b>Crear programa con WAV / MP3...</b>',
    'Arrastra archivos WAV, MP3, AIFF, FLAC u OGG a los pads (o haz clic en un pad). Si sueltas varios a la vez llenan ese pad y los siguientes. Hay 4 bancos (A-D) de 16 pads.',
    'Escribe el nombre del programa y pulsa <b>Crear programa en el disco SCSI</b>. Los sonidos se convierten a 16 bits mono 44,1 kHz (el formato de la MPC3000) y se '
    'guardan con el programa en el disco duro SCSI (MPC3000-SCSI.hd en %APPDATA%\\MPC3000-Studio).',
    'La máquina se reinicia con el disco puesto y, con <i>Cargar solo al encender</i> marcado, el programa ya está cargado: toca los pads. Se pueden cargar hasta 24 programas. '
    'Sin esa casilla, cárgalo con DISK › 7 › NOMBRE.PGM.',
])
story.append(P('Lo que guardes desde la MPC en ese disco (secuencias, etc.) se conserva al crear programas nuevos.'))
story.append(H2('Desde la Onda de XStudio', 'onda'))
story.append(P('En XStudio, edita el sonido en la Onda y elige <b>Archivo › Guardar sonido para XS-10 / MPC3000 / XS-12 › MPC3000</b>. Se guarda un <b>.SND</b> '
               '(el formato de la propia MPC) y un <b>.wav</b> de 44,1 kHz en Documentos\\XStudio\\Sonidos\\MPC3000. Arrastra ese .wav a un pad de <i>Crear programa</i>.'))
story.append(CondPageBreak(1.2 * inch))
story.append(H2('Disquetes', 'disquetes'))
story.append(P('Botón oscuro › <b>Meter disquete...</b> (.img o .hfe de 720 KB / 1,44 MB). La máquina se reinicia con el disco. <b>Sacar disquete</b> lo quita.'))
story.append(PageBreak())

story.append(H1('7. MIDI, MPK mini y salidas', 'midi'))
story.append(table([
    ['Controlador', 'En la MPC'],
    ['Pads de la MPK mini (canal 10, notas 36-51)', 'Tocan los pads 1-16 de la MPC con su velocidad: el pad 1 de la MPK es el pad 1 de la MPC (banco B de la MPK = pads 9-16).'],
    ['Teclado de la MPK u otro controlador', 'Entra por el MIDI IN de la máquina; la MPC toca la nota asignada en PROGRAM/SOUNDS (pads en las notas 37-100).'],
    ['DAW', 'Lo que mandes a la pista entra por el MIDI IN.'],
], [2.6 * inch, 4.2 * inch]))
story.append(Spacer(1, 6))
story.append(P('<b>Salidas:</b> el estéreo principal más 4 buses estéreo (Out 1-2 ... 7-8) con las 8 salidas individuales. Si el DAW no activa esos buses, las salidas individuales se mezclan en el estéreo.'))
story.append(PageBreak())

story.append(H1('8. Problemas y soluciones', 'problemas'))
story.append(table([
    ['Qué pasa', 'Qué hacer'],
    ['Dice "Toca aquí y elige MPC.SYS"', 'No encontró tu MPC.SYS: elígelo con ese botón (una sola vez).'],
    ['"No se encontró el emulador"', 'Deja la carpeta MPC3000-MAME junto al .exe, o botón oscuro › Elegir el emulador mpc3000...'],
    ['No graba con el ratón', 'Clic en REC (queda hundida) y luego clic en PLAY. Con el teclado: mantén F5 y pulsa Espacio.'],
    ['Los pads de la MPK no suenan', 'Sus pads deben ir por el canal 10 (de fábrica). En el .exe activa la entrada MIDI en Options.'],
    ['El programa nuevo no aparece', 'Marca "Cargar solo al encender", o cárgalo con DISK › 7 › NOMBRE.PGM.'],
    ['Cortes en el sonido', 'Usa un búfer de audio mayor en Options, enchufa la laptop y cierra programas pesados.'],
], [2.4 * inch, 4.4 * inch]))
story.append(Spacer(1, 10))
story.append(H1('9. Especificaciones', 'especificaciones'))
story.append(table([
    ['Componente', 'En MPC3000 Studio'],
    ['Sistema', 'MPC.SYS 3.11 original corriendo en el emulador (MAME con los arreglos de este proyecto)'],
    ['Panel', 'Emulado: el mismo protocolo serie que la ROM IC602 (botones, 16 pads con velocidad y presión, rueda, slider)'],
    ['Audio', '44,1 kHz, estéreo + 8 salidas individuales'],
    ['Disco SCSI', 'Imagen de 64 MB con 3 particiones (formato comprobado con el sistema 3.11)'],
    ['Disquetes', '.img, .hfe, .mfi, .dsk, .td0, .imd'],
], [1.6 * inch, 5.2 * inch]))
story.append(Spacer(1, 8))
story.append(P('Descargas: ' + ext('https://github.com/rjprieto939/mpc3000-mame/actions', 'github.com/rjprieto939/mpc3000-mame › Actions') + ' (MPC3000-Studio-Completo). '
               'Basado en MAME (licencia GPL-2.0+). Akai y MPC son marcas de sus propietarios.', 'small'))

doc = ManualDoc('/home/claude/manual/Manual_MPC3000_Studio.pdf')
doc.multiBuild(story)
print('ok')
