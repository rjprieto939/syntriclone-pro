# -*- coding: utf-8 -*-
# Manual del usuario de la KINGSTON 90s WORKSTATION. Uso: build_kingston.py salida.pdf (en la carpeta de las capturas)
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mlib import *
import mlib
mlib.setup('Manual del usuario KINGSTON 90s WORKSTATION', 'Estación de trabajo de reggae digital y dancehall: manual de usuario',
           'KINGSTON 90s WORKSTATION  ·  MANUAL DEL USUARIO', 'Riddims, síntesis, sampler y dub en XStudio Suite',
           [('Índice', 'indice'), ('Mapa del panel', 'mapa'), ('Grabar', 'grabar'), ('Sonidos', 'sonidos'), ('Problemas', 'problemas')], colors.HexColor('#43C8BD'))
S = []
ss['h1'].keepWithNext = ss['h2'].keepWithNext = 1
T = lambda rows, *w: table(rows, [x * inch for x in w])
cover(S, 'XSTUDIO SUITE', 'KINGSTON 90s', 'Estación de trabajo de reggae digital y dancehall<br/>Programa, VST3 y sala de XStudio', 'main.jpg', 6.6 * inch,
      'Las marcas de otros fabricantes solo describen el tipo de sonido. Este programa no tiene relación con ellas.<br/>PDF interactivo: el índice, el mapa del panel y las referencias en azul son enlaces.')
toc_page(S)

S.append(H1('1. En dos minutos', 'inicio'))
S.append(P('La Kingston se abre con un riddim cargado y los 16 canales listos. No necesita ROM ni archivos.'))
S += steps(['Pulsa ' + key('PLAY') + ' o la barra espaciadora. Suena el riddim.', 'Pulsa ' + key('RIDDIMS') + ' y haz clic en otro. Si estaba sonando, sigue sonando con el nuevo.',
    'Pulsa el pad 9 (el bajo). Ese canal queda elegido y el teclado toca su sonido.', 'Pulsa ' + key('SONIDOS') + ' y haz clic en otro bajo: el cambio se oye al momento.',
    'Mueve ' + key('FILTER CUTOFF') + '. Si no te gusta, pulsa ' + key('&lt;') + ' (deshacer) o haz doble clic en el mando.', 'Pulsa ' + key('REC') + ' y luego ' + key('PLAY') + ', y toca encima.',
    'Guarda con <b>Proyecto...</b> en la barra de arriba, o saca las pistas con ' + key('EXPORT STEMS') + '.'])
S.append(NoteBox('La idea.', 'Un pad es un canal, y un canal es una tira del mezclador. El que está marcado en ámbar es el que cambian los mandos, la pantalla y el teclado.'))
S.append(H2('Las tres versiones', 'versiones'))
S.append(T([['Versión', 'Dónde', 'Para qué'], ['Kingston 90s Workstation.exe', 'Carpeta Plugins de XStudio o el paquete Kingston', 'Usarla sola, con tu tarjeta de sonido y tu controlador.'],
    ['Kingston 90s Workstation.vst3', 'C:\\Program Files\\Common Files\\VST3', 'Instrumento en tu DAW. Sigue su tempo y su transporte. Además de la mezcla tiene 16 salidas, una por canal, que se activan en el DAW.'],
    ['Sala de XStudio', 'MÁQUINAS DE ESTUDIO, pestaña KINGSTON 90s (Ctrl+Mayús+0)', 'Dentro del estudio. Aquí el sampler graba la propia salida o archivos, no la entrada de audio.']], 2.0, 2.2, 2.6))
S.append(H2('Gestos comunes', 'gestos'))
S += bullets(['<b>Arrastrar</b> arriba o abajo mueve un mando; con <b>Mayús</b> va fino. La rueda del ratón también.', '<b>Doble clic</b>: valor de fábrica. <b>Clic derecho</b>: ' + lnk('midi', 'aprender MIDI') + '.',
    'Al mover algo, la línea baja de la pantalla dice qué es y cuánto vale. Deja el ratón quieto sobre un botón para leer su ayuda.', '<b>Espacio</b> toca y para. <b>Ctrl+Z</b> y <b>Ctrl+Y</b> deshacen y rehacen (60 pasos).'])
S.append(PageBreak())

S.append(H1('2. Mapa del panel', 'mapa')); S.append(P('Haz clic en una zona numerada para ir a su explicación.', 'small'))
k = 1508 / 1600
def z(x, y, w, h, t, l): return (x * k, 62 + y * k, (x + w) * k, 62 + (y + h) * k, t, l)
Z = [(z(42, 72, 304, 310, 'pads', ''), 'pads', 'Pads', 'Los 16 canales. Su luz indica que suenan.'), (z(42, 384, 304, 120, 'grabar', ''), 'grabar', 'Secuenciador', 'Grabar, borrar, corrección de tiempo, NOTE REPEAT, metrónomo, deshacer.'),
     (z(42, 510, 304, 130, 'dub', ''), 'dub', 'Dub siren', 'Mantén pulsado el botón redondo.'), (z(354, 72, 240, 266, 'fm', ''), 'fm', 'Motor FM', 'Programa, nivel de cada operador, algoritmo.'),
     (z(354, 352, 240, 290, 'analog', ''), 'analog', 'Analógico y filtro', 'Onda, filtro y LFO. El filtro sirve para los tres motores.'), (z(602, 72, 480, 312, 'pantalla', ''), 'pantalla', 'Pantalla', 'Ocho páginas con todos los datos.'),
     (z(602, 388, 480, 250, 'datos', ''), 'datos', 'Dial y teclas', 'Cambian el dato marcado. RIDDIMS, SONIDOS y color de sampler.'), (z(1090, 72, 148, 570, 'env', ''), 'env', 'Envolventes', 'Arriba la del filtro, abajo la del volumen.'),
     (z(1246, 72, 312, 392, 'mezcla', ''), 'mezcla', 'Mezclador', 'Volumen, panorama, M y S de cada canal.'), (z(1246, 478, 312, 164, 'dub', ''), 'dub', 'Dub FX', 'Eco, reverb, DELAY THROW, exportar y MASTER.'), (z(38, 650, 1524, 246, 'secuencias', ''), 'secuencias', 'Teclado y rejilla', 'Teclado, pasos o piano roll, y las secuencias.')]
S.append(PanelMap('main.jpg', 6.75 * inch, [a for a, *_ in Z])); S.append(Spacer(1, 6))
S.append(T([['#', 'Zona', 'Qué hace']] + [[str(i + 1), lnk(t, n), d] for i, (_, t, n, d) in enumerate(Z)], 0.35, 1.8, 4.65))
S.append(PageBreak())

S.append(H1('3. Pads y canales', 'pads'))
S.append(P('Los riddims de fábrica usan siempre el mismo orden, así que sabes dónde está todo:'))
S.append(T([['Canal', 'Contenido', 'Canal', 'Contenido'], ['1', 'Bombo', '9', 'Bajo'], ['2', 'Caja', '10', 'Sub'], ['3', 'Palmas', '11', 'Skank (piano, clavi, guitarra)'], ['4 y 5', 'Charles cerrado y abierto (se cortan entre sí)', '12', 'Órgano'], ['6 y 7', 'Percusión', '13', 'Metales y golpes'], ['8', 'Efecto (sirena de aire, láser, rewind)', '14', 'Melodía'], ['', '', '15 y 16', 'Campana o guitarra, y colchón']], 0.8, 2.6, 0.8, 2.6))
S.append(Spacer(1, 6))
S += bullets(['Cuanto más abajo golpeas el pad, más fuerte suena. ' + key('FULL LEVEL') + ' los pone todos a 127.', key('16 LEVELS') + ' reparte el canal elegido por los 16 pads. Primera pulsación: 16 fuerzas. Segunda: 16 tonos. Tercera: apagado.',
    'Clic derecho en un pad abre los sonidos para ese canal.', 'Arrastra un WAV o MP3 sobre un pad para cargarlo. Si sueltas varios, llenan los pads siguientes.'])
S += [KeepTogether(img('lcd_pads.jpg', 3.4 * inch, 'Página PADS de la pantalla.'))]
S.append(T([['Dato', 'Para qué'], ['MODO DEL PAD', 'ONE SHOT suena entero aunque sueltes. NOTE ON suena mientras mantienes.'], ['NOTA DEL PAD', 'La nota que toca ese pad y la que escribe la vista PASOS.'], ['GRUPO CHOKE', 'Los canales del mismo grupo (1 a 8) se cortan entre sí, como un charles abierto y uno cerrado.'], ['SHIFT TIMING', 'Adelanta o atrasa el canal hasta 11 ticks sin mover sus notas.']], 1.6, 5.2))
S.append(PageBreak())

S.append(H1('4. Grabar y editar', 'grabar'))
S += steps(['Elige el valor de ' + key('CORREC.') + ' (lo normal es 1/16).', 'Pulsa ' + key('REC') + '. Parpadea: está armada.', 'Pulsa ' + key('PLAY') + '. Con ' + key('COUNT IN') + ' hay un compás de cuenta. El metrónomo suena siempre al grabar.', 'Toca pads o teclado. Cada vuelta se suma a la anterior.', key('REC') + ' otra vez deja de grabar sin parar. ' + key('STOP') + ' para.'])
S.append(P('También puedes pulsar ' + key('REC') + ' con la secuencia sonando. Un golpe que das justo antes del final o de la cuenta se graba en el 1. ' + key('&lt;') + ' quita la última toma.'))
S.append(H2('Corrección de tiempo, swing y reloj', 'swing'))
S.append(P('El secuenciador trabaja a <b>96 ticks por negra</b>, como la MPC60 y la MPC3000. La corrección ofrece 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T y OFF (cada tick). El <b>swing</b> retrasa la segunda nota de cada pareja y se elige en la página RIDDIM. Puedes cambiarlo después de grabar.'))
S.append(T([['RELOJ DE', 'Resolución', 'Swing', 'De dónde sale'], ['MPC60 / 3000', '96 por negra', '50 a 75 %, de uno en uno', 'Manual de la MPC3000'], ['SP-12 / SP-1200', '48 por negra', '50, 54, 58, 63, 67, 71 %', 'Valores habituales de la máquina, sin medir en una real'], ['OBERHEIM DMX', '48 por negra', '50, 54, 58, 62, 66, 70 %', 'Medido con su sistema 2.21 en el emulador XS-81']], 1.4, 1.2, 2.0, 2.2))
S.append(P('SWING EN decide si se balancean las semicorcheas o las corcheas. Entre 54 y 62 % está el terreno del dancehall.'))
S.append(H2('Note Repeat', 'repeat'))
S.append(P('Enciende ' + key('NOTE REPEAT') + ' y mantén un pad o una tecla: el sonido se repite al valor de ' + key('CORREC.') + ', con el swing puesto. Cambia el valor mientras mantienes para hacer redobles. Se graba como cualquier nota y funciona también con la secuencia parada.'))
S.append(H2('Borrar', 'borrar'))
S += bullets(['<b>Sonando:</b> enciende ' + key('ERASE') + ' y mantén un pad. Desaparece lo que pasa mientras lo mantienes.', '<b>Parada:</b> ' + key('ERASE') + ' y un toque al pad borra ese canal en la secuencia.', 'Una sola nota: en PASOS, clic sobre ella. En PIANO ROLL, clic derecho.', 'Apaga ' + key('ERASE') + ' para volver a tocar.'])
S.append(PageBreak())

S.append(H1('5. Secuencias, pasos y canción', 'secuencias'))
S.append(P('Cada riddim trae cinco secuencias: Riddim (completa), Voz (batería, bajo y skank, con sitio para cantar), Dub, Entrada y Remate. Los botones verdes las eligen. Si está sonando, la nueva entra cuando acaba la actual.'))
S += img('pasos.jpg', 6.7 * inch, 'PASOS: 16 canales por 16 pasos del compás elegido.')
S += bullets(['<b>PASOS:</b> clic pone o quita un golpe, arrastrar pinta, la rueda del ratón cambia la fuerza. Con &lt; COMPÁS &gt; pasas de compás.', '<b>PIANO ROLL:</b> las notas del canal elegido. Clic crea, arrastrar mueve, el borde derecho alarga, clic derecho borra. La rueda sube y baja; sobre una nota cambia su fuerza.'])
S += img('roll.jpg', 6.7 * inch, 'PIANO ROLL del bajo.')
S.append(P(key('SECUENCIA...') + ' abre el menú: nueva, duplicar, duración (1 a 64 compases), doblar, nombre, transponer el canal, cambiar el tono de todo el riddim, vaciar y eliminar. COMPASES también se cambia en la página RIDDIM.'))
S.append(H2('Modo canción', 'cancion'))
S.append(P('En la página CANCIÓN cada casilla es un paso: una secuencia y cuántas veces suena. Clic en una para cambiarla, insertar otra antes o quitarla. El botón ' + key('CANCION') + ' de la franja inferior enciende el modo. Los riddims ya traen una canción montada.'))
S.append(PageBreak())

S.append(H1('6. Los sonidos', 'sonidos'))
S += img('presets.jpg', 5.0 * inch, 'El explorador: un clic pone el sonido en el canal elegido.')
S.append(T([['Pestaña', 'Contenido'], ['RIDDIMS', '23 instrumentales propias, cada una con el estilo que sigue.'], ['PRESETS', 'Bajos, pianos y skanks, órganos, metales, guitarras, leads, campanas, colchones, efectos y las baterías DMX, TR707, HR16, MPC60 y SP1200.'], ['PCM Y ROM', 'Los sonidos de muestra: 83 modelados por el programa, más tus ROM y tus muestras.'], ['FM', 'Programas de fábrica y tus bancos .syx.'], ['MI BIBLIOTECA', 'Tu carpeta de sonidos. Un clic escucha, doble clic carga en el canal. Escribe en Buscar para mirar en las subcarpetas.']], 1.3, 5.5))
S.append(NoteBox('Sobre los riddims.', 'Son composiciones originales con el tipo de sonido, tempo, swing y batería de cada estilo. No contienen las notas de las canciones. Si tienes un MIDI de una, <b>Cargar...</b> lo reparte por los canales y lo tocas con estos sonidos. Para publicar una versión hace falta la licencia de sus autores.'))
S.append(H2('Motor FM', 'fm'))
S.append(P('De 4 operadores, como un DX100 o TX81Z (8 algoritmos y 8 ondas), o de 6, como un DX7 (32 algoritmos). Los seis faders son el nivel de cada operador. En el dibujo del algoritmo, los rojos son los que se oyen y los demás les cambian el timbre. ' + key('BRILLO') + ' sube o baja todos los que modulan. ' + key('EDITAR OPS') + ' abre ratio, desafinación, rates, levels, velocidad y onda de cada uno.'))
S.append(H2('Motor analógico y filtro', 'analog'))
S.append(P('Pulsa TRI, SAW, SQR, PUL o PWM y el canal pasa a ser analógico. En la página SONIDO tienes además ancho de pulso, suboscilador, ruido y portamento. El filtro, el LFO y las envolventes valen para los tres motores. Tipos de filtro: LP 24 y 12 dB, pasabanda, pasaaltos y notch. Para un bajo <i>quack</i>: corte bajo, resonancia alta, ENV AMOUNT alto y caída corta.'))
S.append(H2('Motor PCM', 'pcm')); S.append(P('Toca muestras en una o dos capas. En la página SONIDO eliges CAPA 2, su afinación y su nivel, y el punto de inicio.'))
S.append(H2('Envolventes', 'env')); S.append(P('A: ataque. D: caída. S: nivel sostenido. R: relajación al soltar. Para un skank seco: D corta, S a cero y R corta.'))
S.append(H2('Color de sampler', 'color'))
S.append(T([['Botón', 'Qué hace al canal'], ['CLEAN', 'Nada.'], ['MPC60', '40 kHz, 12 bits no lineales y una saturación suave.'], ['SP1200', '26,04 kHz, 12 bits y un filtro de 4 polos que se cierra con la caída.'], ['HR16', '47 kHz, 16 bits, algo más de brillo.'], ['DMX', '8 bits companded. RELOJ SAMPLER afina todo como el mando de la máquina.'], ['TR707', '25 kHz y 8 bits.']], 1.1, 5.7))
S.append(PageBreak())

S.append(H1('7. La pantalla', 'pantalla'))
S.append(Table([[Image('lcd_sonido.jpg', 3.25 * inch, 3.25 * inch * 278 / 437), Image('lcd_fm.jpg', 3.25 * inch, 3.25 * inch * 278 / 437)]], colWidths=[3.4 * inch] * 2)); S.append(P('Páginas SONIDO y FM.', 'caption'))
S.append(H2('Cambiar un dato', 'datos'))
S += bullets(['Arrástralo arriba o abajo, o usa la rueda del ratón encima.', 'O márcalo con las flechas y gira el dial.', 'O escribe el número y pulsa ' + key('ENTER') + '. Para el tempo: 9 4 . 5 ENTER.', 'En los datos con opciones, un clic pasa a la siguiente o abre la lista.'])
S.append(T([['Página', 'Contenido'], ['RIDDIM', 'Tempo, swing, reloj, secuencia, compases, corrección y canal. Clic en el nombre para elegir riddim.'], ['SONIDO', 'Motor, fuente, afinación, voces, color de sampler, nombre.'], ['MODUL.', 'Filtro, dos envolventes y LFO (onda, velocidad y destino: tono, filtro o volumen).'], ['EFECTOS', 'Inserción y EQ del canal; delay, reverb, consola y sirena.'], ['PADS', lnk('pads', 'Modo, nota, choke y shift timing') + '.'], ['SAMPLER', lnk('sampler', 'Grabar, recortar y trocear') + '.'], ['CANCION', lnk('cancion', 'Orden de las secuencias') + '.'], ['FM', lnk('fm', 'Cada operador') + '.']], 1.2, 5.6))

S.append(PageBreak())
S.append(H1('8. Mezcla y efectos', 'mezcla'))
S += bullets(['Cada tira tiene panorama, fader con medidor, ' + key('M') + ' (mute) y ' + key('S') + ' (solo). Mayús + S deja solo ese canal.', key('DELAY') + ' y ' + key('REVERB') + ', junto al dial, son los envíos del canal elegido.', 'En la página EFECTOS cada canal tiene una inserción (chorus, flanger, phaser, trémolo, autopan o dimension) y EQ de tres bandas.'])
S.append(H2('La consola de dub', 'dub'))
S.append(T([['Mando', 'Qué hace'], ['DUB SIREN', 'Suena mientras la mantienes. PITCH tono, RATE velocidad, SWEEP recorrido, ONDA forma del barrido.'], ['DELAY', 'Eco de cinta a tempo. De fábrica, corchea con puntillo (1/8 PUNT.).'], ['FEEDBACK', 'Cuánto se repite.'], ['DELAY THROW', 'Manda toda la mezcla al eco. Púlsalo al final de una frase y suéltalo.'], ['REVERB', 'Nivel y tipo: muelles, hall, room, plate o gate.'], ['MASTER', 'Volumen final, después del limitador. En EFECTOS están CONSOLA HP (quita graves), CONSOLA DRIVE y LIMITADOR.']], 1.4, 5.4))

S.append(H1('9. Sampler', 'sampler'))
S += [KeepTogether(img('lcd_sampler.jpg', 2.5 * inch, 'Página SAMPLER.'))]
S += steps(['Elige de dónde graba: <b>ENTRADA</b> (micrófono o línea) o <b>SALIDA</b> (lo que toca la Kingston).', key('GRABAR') + '. Espera a que entre sonido y empieza sola. Hasta 60 segundos.', key('PARAR') + '. La onda aparece en la pantalla.', 'Arrastra las dos líneas rojas para marcar el trozo. RECORTAR, NORMALIZAR, AL REVES, FUNDIDO y MAS FUERTE trabajan sobre él.', key('AL CANAL n') + ' lo pone en el canal elegido.'])
S.append(P('ABRIR... carga un archivo para editarlo y DEL CANAL trae el sonido que ya tiene el canal. <b>TROCEAR GOLPES</b> busca los ataques; EN 8 y EN 16 cortan a partes iguales. Los trozos quedan en 16 LEVELS y en las teclas desde el Do central. La mezcla se convierte a mono.'))
S.append(NoteBox('Se guardan contigo.', 'Tus muestras van dentro del proyecto .json y del proyecto del DAW: no se pierden al mover la carpeta.'))

S.append(PageBreak())
S.append(H1('10. Controlador MIDI', 'midi'))
S += bullets(['En el programa, <b>MIDI...</b> (barra de arriba) muestra tus controladores. Marca el tuyo. En XStudio y en un DAW el MIDI llega solo.', 'Pads: canal 10, notas 36 a 51, como la MPK mini. Teclas: tocan el canal elegido.', 'Rueda de tono, modulación (vibrato) y pedal funcionan sobre el canal elegido.', '<b>MIDI... › Cada canal MIDI toca su pista</b> usa los canales 1 a 16 para las 16 pistas, útil desde un DAW.'])
S.append(T([['Perilla', 'CC', 'Mueve', 'Perilla', 'CC', 'Mueve'], ['1', '70', 'Corte', '5', '74', 'Volumen del canal'], ['2', '71', 'Resonancia', '6', '75', 'Envío a delay'], ['3', '72', 'Env &gt; filtro', '7', '76', 'Envío a reverb'], ['4', '73', 'Caída', '8', '77', 'Master']], 0.7, 0.6, 2.1, 0.7, 0.6, 2.1))
S.append(P('<b>Aprender MIDI:</b> clic derecho en un mando o fader, elige Aprender y mueve la perilla. Se recuerda la próxima vez.'))

S.append(H1('11. Studio Bridge y archivos', 'archivos'))
S.append(T([['Botón', 'Qué hace'], ['Encendido', 'Apaga la máquina: corta el sonido y no gasta procesador.'], ['Cargar...', 'WAV, MP3, AIFF, FLAC, OGG, .SND de MPC, .syx, .mid o .json. También arrastrando el archivo.'], ['Grabar WAV', 'Graba la mezcla en 24 bits. Pulsa otra vez para parar.'], ['Grabar MIDI', 'Graba en un .mid lo que suena.'], ['Proyecto...', 'Guarda o abre un .json con sonidos, secuencias, mezcla y muestras.'], ['Exportar...', 'Pistas WAV a 16 o 24 bits y 44,1 o 48 kHz, de la secuencia o de la canción: un archivo por canal, uno de efectos y la mezcla. O un MIDI con las 16 pistas.'], ['ROMs...', 'Tus carpetas de ROM y de sonidos.'], ['MIDI...', 'Controladores.']], 1.3, 5.5))
S.append(P('Todo se guarda en <b>Documentos\\XStudio\\Kingston</b>. Las pistas van a la subcarpeta Stems, con el nombre del riddim y la hora.'))
S.append(PageBreak())
S.append(H2('Tus ROM', 'roms'))
S.append(P('Son opcionales. Ponlas en <b>Documentos\\XStudio\\Kingston\\ROMs</b>, cada una en la carpeta de su máquina, y pulsa ROMs... › Volver a leer.'))
S.append(T([['Carpeta', 'Qué admite'], ['D50', 'Las tres ROM del D-50 (sistema y dos de PCM): 100 sonidos.'], ['DMX', 'EPROM de voces de la DMX.'], ['M1, U110, PROTEUS, MPC60, SP1200, TR707, HR16', 'Muestras .wav, .aif, .mp3, .flac o .snd, y volcados .bin de PCM lineal, que se cortan solos. Un volcado cifrado o comprimido no se puede leer y el programa lo salta: usa muestras.'], ['FM', 'Bancos .syx de DX7, DX100 y TX81Z.']], 2.2, 4.6))
S.append(P('Si un archivo se llama como un sonido de fábrica (por ejemplo DMX\\Kick.wav), lo sustituye en todos los riddims. La Kingston también encuentra las ROM que ya usan el XS-50 y el XS-81. El programa no incluye ninguna ROM.'))

S.append(H1('12. Problemas y soluciones', 'problemas'))
S.append(T([['Qué pasa', 'Qué hacer'], ['No suena nada', 'Mira que esté ENCENDIDA, que ningún canal tenga S encendido y que MASTER esté arriba. En el programa, comprueba la tarjeta en Options › Audio Settings.'], ['Un canal no suena', 'Apaga su M. Si tiene notas, compruébalas en PASOS.'], ['Los pads no tocan, solo se ilumina ERASE', 'ERASE está encendido. Púlsalo para apagarlo.'], ['Todos los pads tocan lo mismo', '16 LEVELS está encendido. Púlsalo hasta apagarlo.'], ['El sampler se queda en ESPERANDO', 'No llega señal. En el programa revisa la entrada en Audio Settings, o cambia a SALIDA.'], ['El tempo no cambia en el DAW', 'Lo manda el DAW.'], ['El controlador no responde', 'Actívalo en MIDI... y cierra otros programas que lo estén usando.'], ['macOS dice que no puede abrirla', 'No está firmada por Apple. Clic derecho › Abrir la primera vez.']], 2.4, 4.4))
S.append(Spacer(1, 8))
S.append(P('Descargas: ' + ext('https://github.com/rjprieto939/syntriclone-pro/actions', 'github.com/rjprieto939/syntriclone-pro › Actions') + ' (Kingston y Build Windows).', 'small'))
out = sys.argv[1]
ManualDoc(out).multiBuild(S); print('ok')
