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
    'Mueve ' + key('FILTER CUTOFF') + '. Si no te gusta, pulsa ' + key('DESHACER') + ' o haz doble clic en el mando.', 'Pulsa ' + key('REC') + ' y luego ' + key('PLAY') + ', y toca encima.',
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

S.append(H1('2. Mapa del panel', 'mapa')); S.append(P('Haz clic en una zona numerada para ir a su explicación.', 'small')); S.append(Spacer(1, 6))
k = 1608 / 1316
def z(x, y, w, h, t, l): return (x * k, 62 + y * k, (x + w) * k, 62 + (y + h) * k, t, l)
Z = [(z(66, 104, 226, 240, 'pads', ''), 'pads', 'Pads', 'Los 16 canales. Su luz indica que suenan; el elegido queda encendido.'), (z(66, 346, 148, 52, 'grabar', ''), 'grabar', 'Transporte', 'PLAY, STOP, REC y TAP TEMPO.'),
     (z(216, 346, 76, 52, 'dub', ''), 'dub', 'Dub siren', 'Mantén pulsado el botón rojo. Al lado, su tono.'), (z(300, 104, 204, 144, 'fm', ''), 'fm', 'Motor FM', 'Nivel de cada operador, algoritmo y realimentación.'),
     (z(300, 256, 204, 142, 'analog', ''), 'analog', 'Analógico y filtro', 'Onda, filtro y LFO. El filtro sirve para los tres motores.'), (z(520, 108, 278, 136, 'pantalla', ''), 'pantalla', 'Pantalla', 'Clic para ampliarla: ocho páginas con todos los datos.'),
     (z(520, 252, 278, 150, 'datos', ''), 'datos', 'Dial, teclas y motores', 'Cambian el dato marcado. Los tres botones eligen el tipo de sonido. A la derecha, el color de sampler.'), (z(812, 104, 136, 294, 'env', ''), 'env', 'Envolventes', 'Arriba la del filtro, abajo la del volumen.'),
     (z(955, 104, 192, 294, 'mezcla', ''), 'mezcla', 'Mezclador', 'Volumen, MUTE y SOLO de los 16 canales.'), (z(1150, 104, 98, 294, 'dub', ''), 'dub', 'Dub FX', 'Eco, muelles, DELAY THROW, EXPORT STEMS, MASTER y vúmetros.'), (z(48, 424, 1198, 186, 'secuencias', ''), 'secuencias', 'Teclado y rejilla', 'Teclado, pasos o piano roll.'),
     (z(32, 632, 1240, 58, 'franja', ''), 'franja', 'Franja de teclas', 'Exploradores, funciones de grabación y secuencias.')]
S.append(PanelMap('main.jpg', 6.75 * inch, [a for a, *_ in Z])); S.append(Spacer(1, 6))
S.append(T([['#', 'Zona', 'Qué hace']] + [[str(i + 1), lnk(t, n), d] for i, (_, t, n, d) in enumerate(Z)], 0.35, 1.8, 4.65))
S.append(H2('La franja de abajo', 'franja'))
S.append(P('El panel es la imagen original. Lo que la imagen no tiene está en dos filas de teclas debajo. Arriba: exploradores (RIDDIMS, SONIDOS, MÁQUINAS, MI BIBLIOTECA), PANTALLA, FULL LEVEL, 16 LEVELS, NOTE REPEAT, ERASE, CORRECCIÓN, METRO, COUNT IN, DESHACER y REHACER. Abajo: qué se ve (TECLADO, PASOS, PIANO ROLL), las ocho secuencias, su menú, CANCIÓN y el compás.'))

S.append(H1('3. Pads y canales', 'pads'))
S.append(P('Los riddims de fábrica usan siempre el mismo orden, así que sabes dónde está todo:'))
S.append(T([['Canal', 'Contenido', 'Canal', 'Contenido'], ['1', 'Bombo', '9', 'Bajo'], ['2', 'Caja', '10', 'Sub, u otra guitarra o piano'], ['3', 'Palmas', '11', 'Skank (piano, clavi, guitarra)'], ['4 y 5', 'Charles cerrado y abierto (se cortan entre sí)', '12', 'Órgano, guitarra o piano'], ['6 y 7', 'Percusión, y redobles (toms, timbales, platillo): cada nota es un instrumento', '13', 'Metales y golpes'], ['8', 'Efecto (sirena de aire, láser, rewind)', '14', 'Melodía (saxo, trompeta, lead...)'], ['', '', '15 y 16', 'Guitarra, vientos, campana o cuerdas']], 0.8, 2.6, 0.8, 2.6))
S.append(Spacer(1, 6))
S += bullets(['Cuanto más abajo golpeas el pad, más fuerte suena. ' + key('FULL LEVEL') + ' los pone todos a 127.', key('16 LEVELS') + ' reparte el canal elegido por los 16 pads. Primera pulsación: 16 fuerzas. Segunda: 16 tonos. Tercera: apagado.',
    'Clic derecho en un pad abre los sonidos para ese canal.', 'Arrastra un WAV o MP3 sobre un pad para cargarlo. Si sueltas varios, llenan los pads siguientes.'])
S += [KeepTogether(img('lcd_pads.jpg', 2.3 * inch, 'Página PADS de la pantalla.'))]
S.append(T([['Dato', 'Para qué'], ['MODO DEL PAD', 'ONE SHOT suena entero aunque sueltes. NOTE ON suena mientras mantienes.'], ['NOTA DEL PAD', 'La nota que toca ese pad y la que escribe la vista PASOS. Al cambiarla, el riddim mueve con ella las notas de ese canal. En los juegos de percusión solo elige qué instrumento toca el pad.'], ['GRUPO CHOKE', 'Los canales del mismo grupo (1 a 8) se cortan entre sí, como un charles abierto y uno cerrado.'], ['SHIFT TIMING', 'Adelanta o atrasa el canal hasta 11 ticks sin mover sus notas.']], 1.6, 5.2))

S.append(H1('4. Grabar y editar', 'grabar'))
S += steps(['Elige el valor de ' + key('CORRECCION') + ' (lo normal es 1/16).', 'Pulsa ' + key('REC') + '. Parpadea: está armada.', 'Pulsa ' + key('PLAY') + '. Con ' + key('COUNT IN') + ' hay un compás de cuenta. El metrónomo suena siempre al grabar.', 'Toca pads o teclado. Cada vuelta se suma a la anterior.', key('REC') + ' otra vez deja de grabar sin parar. ' + key('STOP') + ' para.'])
S.append(P('También puedes pulsar ' + key('REC') + ' con la secuencia sonando. Un golpe que das justo antes del final o de la cuenta se graba en el 1. ' + key('DESHACER') + ' quita la última toma.'))
S.append(H2('Corregir un riddim que ya suena', 'corregir'))
S.append(P('Al cambiar ' + key('CORRECCION') + ', en la franja o en la página RIDDIM, las notas del riddim se ajustan a ese valor y se oye al momento. <b>OFF</b> devuelve cada nota a su sitio original. CUANTIZAR CANAL lo hace solo en el canal elegido. Grabando o con NOTE REPEAT encendido solo cambia el valor de lo que tocas. El swing también se oye al momento.'))
S.append(H2('Los secuenciadores de las máquinas', 'swing'))
S.append(P('Clic en ' + key('CORRECCION') + ' y en <b>Secuenciador de...</b> (o en la página RIDDIM). Cada uno tiene su resolución, su swing y sus valores de corrección, y las notas solo caen donde esa máquina podía ponerlas. Puedes cambiarlo después de grabar.'))
S.append(T([['Secuenciador', 'Por negra', 'Swing', 'Corrección', 'De dónde sale'], ['MPC60 / 3000', '96', '50 a 75 %, de uno en uno', '1/8 a 1/32T, OFF', 'Manual de la MPC3000'], ['SP-12 / SP-1200', '48', '50 54 58 63 67 71 %', '1/4 a 1/32T, OFF', 'Tu sistema 2.6'], ['OBERHEIM DMX', '48', '50 54 58 62 66 70 %', '1/4 a 1/32T, OFF', 'Medido con tu sistema 2.21 y su manual'],
    ['ENSONIQ ASR-10', '96', 'El de la MPC, prestado', '1/4 a 1/64T, OFF', 'Pantallas de tu sistema 3.53'], ['ALESIS HR-16', '96', '50 a 67 % en 8 pasos', '1/4 a 1/64, OFF', 'Tu sistema 1.09 y su manual'], ['ROLAND TR-707', '24', '50 58 67 75 %', '1/8T 1/16 1/16T 1/32', 'Aproximado: sin medir en una real'], ['KORG M1', '48', 'No tenía; prestado', '1/4 a 1/32T, OFF', 'Aproximado: sin medir en una real']], 1.35, 0.7, 1.65, 1.35, 1.75))
S.append(P('La D-50, el DX100, el CS01, el U-110 y el Proteus no tenían secuenciador.', 'small'))
S.append(P('SWING EN decide si se balancean las semicorcheas o las corcheas. Entre 54 y 62 % está el terreno del dancehall.'))
S.append(H2('Note Repeat', 'repeat'))
S.append(P('Enciende ' + key('NOTE REPEAT') + ' y mantén un pad o una tecla: el sonido se repite al valor de ' + key('CORRECCION') + ', con el swing puesto. Cambia el valor mientras mantienes para hacer redobles. Se graba como cualquier nota y funciona también con la secuencia parada.'))
S.append(H2('Borrar', 'borrar'))
S += bullets(['<b>Sonando:</b> enciende ' + key('ERASE') + ' y mantén un pad. Desaparece lo que pasa mientras lo mantienes.', '<b>Parada:</b> ' + key('ERASE') + ' y un toque al pad borra ese canal en la secuencia.', 'Una sola nota: en PASOS, clic sobre ella. En PIANO ROLL, clic derecho.', 'Apaga ' + key('ERASE') + ' para volver a tocar.'])

S.append(H1('5. Secuencias, pasos y canción', 'secuencias'))
S.append(P('Cada riddim trae diez secuencias: Riddim (la base entera, sin cortes), Voz (sitio para cantar, con el bajo callado un compás), Dub, Entrada, Remate, Puente, Corte (golpe de todos, silencio y redoble), Batería sola, Quiebre (bombo y caja, y lo demás vuelve por escalones) y Solo. Las teclas 1 a 8 de la franja las eligen. Si está sonando, la nueva entra cuando acaba la actual.'))
S += img('pasos.jpg', 6.7 * inch, 'PASOS: 16 canales por 16 pasos del compás elegido.')
S += bullets(['<b>PASOS:</b> clic pone o quita un golpe, arrastrar pinta, la rueda del ratón cambia la fuerza. Con &lt; COMPÁS &gt; pasas de compás.', '<b>PIANO ROLL:</b> las notas del canal elegido. Clic crea, arrastrar mueve, el borde derecho alarga, clic derecho borra. La rueda sube y baja; sobre una nota cambia su fuerza.'])
S += img('roll.jpg', 6.7 * inch, 'PIANO ROLL del bajo.')
S.append(P(key('SECUENCIA...') + ' abre el menú: nueva, duplicar, duración (1 a 64 compases), doblar, nombre, transponer el canal, cambiar el tono de todo el riddim, vaciar y eliminar. COMPASES también se cambia en la página RIDDIM.'))
S.append(H2('Modo canción', 'cancion'))
S.append(P('En la página CANCIÓN cada casilla es un paso: una secuencia y cuántas veces suena. Clic en una para cambiarla, insertar otra antes o quitarla. El botón ' + key('CANCION') + ' de la franja inferior enciende el modo. Los riddims ya traen una canción montada.'))

S.append(H1('6. Los sonidos', 'sonidos'))
S += img('presets.jpg', 5.0 * inch, 'El explorador: un clic pone el sonido en el canal elegido.')
S.append(T([['Pestaña', 'Contenido'], ['RIDDIMS', '28 instrumentales propias, cada una con el estilo que sigue.'], ['PRESETS', '<b>Instrumentos reales grabados</b> (pianos, guitarras, bajos, metales, saxos, flauta, clarinete, armónica, cuerdas, batería y percusión), y además bajos, pianos y skanks, órganos, metales, guitarras, leads, campanas, colchones, efectos y las baterías DMX, TR707, HR16, MPC60 y SP1200.'], ['MÁQUINAS', 'Los presets originales leídos de tus ROM y discos, por máquina, y las ondas sueltas. Ver ' + lnk('maquinas', 'Tus máquinas') + '.'], ['FM', 'Programas de fábrica y tus bancos .syx.'], ['MI BIBLIOTECA', 'Tu carpeta de sonidos. Un clic escucha, doble clic carga en el canal. Escribe en Buscar para mirar en las subcarpetas.']], 1.3, 5.5))
S.append(NoteBox('Sobre los riddims.', 'Son composiciones originales con el tipo de sonido, tempo, swing y batería de cada estilo. No contienen las notas de las canciones. Si tienes un MIDI de una, mira abajo. Para publicar una versión hace falta la licencia de sus autores.'))
S.append(H2('Montar un cover desde un MIDI', 'cover'))
S += steps(['Consigue el MIDI de la canción (.mid).', 'Arrástralo a la Kingston o usa <b>Cargar...</b>.', 'Pulsa ' + key('PLAY') + '.'])
S.append(P('Las notas y los tiempos quedan tal como están en el archivo. La Kingston pone cada parte en un canal con su instrumento (bajo, piano, guitarra, metales, saxo, cuerdas, órgano...), la batería con el juego del riddim que tenías cargado, la percusión y los redobles en los canales 6 y 7, y monta la canción completa. Carga antes el riddim con la batería que quieras. Si el MIDI trae solo una o dos partes, entra como una secuencia nueva del riddim. Caben 9 instrumentos además de la batería.'))
S.append(H2('Cargar una canción separada en pistas', 'pistas'))
S.append(P('<b>Cargar... &gt; Hacer un riddim desde una grabación tuya</b> muestra las canciones que ya separaste con Retracker. Un clic saca el tempo y el patrón de batería, corta los golpes de esa grabación (bombo, caja, tom y charles, cada uno en su canal) y pone su bajo y sus instrumentos en bucle. Sale con cuatro secuencias: Completo A, Completo B, Bajo y batería, y Solo batería. Si después cambias el sonido de un canal, el patrón se queda. Todo ocurre en tu PC.'))
S.append(P('<b>EXPRESION</b> y <b>DINAMICA</b> (página SONIDO) dan vida a un canal: con EXPRESION la nota entra algo baja, sube y vibra al final, como un viento; con DINAMICA, tocar flojo suena más oscuro y tocar fuerte abre el sonido.'))
S.append(P('<b>Cargar...</b> tiene dos opciones para una carpeta con las pistas de una canción, como las que hace Retracker. <b>Con los sonidos de la Kingston</b> junta sus .mid y los toca con estos instrumentos; suena tan bien como la transcripción. <b>Con su audio</b> pone cada pista en un canal: silencia la que quieras y toca la tuya encima.'))
S.append(H2('Pasar los sonidos a las máquinas', 'pasar'))
S.append(P('<b>Exportar... › Pasar los 16 sonidos a...</b> guarda cada canal seco: WAV para el disco del ASR-10, WAV de 12 bits y 27,5 kHz para la SP (si la SP-12 está encendida en vivo, los ocho primeros van a sus pads) y .SND con WAV para la MPC.'))
S.append(H2('De dónde salen los instrumentos reales', 'creditos'))
S.append(P('Grabaciones de bibliotecas libres: VSCO 2 CE y VCSL (Versilian Studios), Karoryfer Samples, Virtuosity Drums y Splendid Grand Piano (dominio público o CC0), y los pianos eléctricos CP-80 y Wurlitzer de Greg Sullivan (CC BY 3.0, modificados). La lista completa está en CREDITOS_SONIDOS.txt.'))
S.append(H2('Motor FM', 'fm'))
S.append(P('De 4 operadores, como un DX100 o TX81Z (8 algoritmos y 8 ondas), o de 6, como un DX7 (32 algoritmos). Los seis faders son el nivel de cada operador. Clic derecho en uno abre su ratio, desafinación, rates, levels, velocidad y onda. En el dibujo del algoritmo, los de borde ámbar son los que se oyen y los demás les cambian el timbre.'))
S.append(H2('Motor analógico y filtro', 'analog'))
S.append(P('Mueve el interruptor SAW, SQUARE o PULSE y el canal pasa a ser analógico. Otro clic en SAW da triángulo, y otro en PULSE, PWM. En la página SONIDO tienes además ancho de pulso, suboscilador, ruido y portamento. El filtro, el LFO y las envolventes valen para los tres motores. Tipos de filtro: LP 24 y 12 dB, pasabanda, pasaaltos y notch. Para un bajo <i>quack</i>: corte bajo, resonancia alta, ENV AMOUNT alto y caída corta.'))
S.append(H2('Motor PCM', 'pcm')); S.append(P('Toca muestras en una o dos capas. En la página SONIDO eliges CAPA 2, su afinación y su nivel, y el punto de inicio.'))
S.append(H2('Envolventes', 'env')); S.append(P('A: ataque. D: caída. S: nivel sostenido. R: relajación al soltar. Para un skank seco: D corta, S a cero y R corta.'))
S.append(H2('Color de sampler', 'color'))
S.append(P('El interruptor tiene CLEAN, MPC60, SP1200 y HR16. Con clic derecho aparecen también DMX, TR707 y ASR10.'))
S.append(T([['Color', 'Qué hace al canal'], ['CLEAN', 'Nada.'], ['MPC60', '40 kHz, 12 bits no lineales y una saturación suave.'], ['SP1200', '26,04 kHz, 12 bits y un filtro de 4 polos que se cierra con la caída.'], ['HR16', '47 kHz, 16 bits, algo más de brillo.'], ['DMX', '8 bits companded. RELOJ SAMPLER afina todo como el mando de la máquina.'], ['TR707', '25 kHz y 8 bits.'], ['ASR10', '29,76 kHz y 16 bits.']], 1.1, 5.7))

S.append(H1('Tus máquinas', 'maquinas'))
S.append(P('La Kingston busca sola en tu escritorio las carpetas con nombre de máquina, también dentro de los .zip, y en la carpeta ' + lnk('roms', 'ROMs') + '. Los presets aparecen en ' + key('MAQUINAS') + '. Los riddims de fábrica cambian solos a los sonidos de tus máquinas, a la misma octava y volumen; sin ROM usan los sonidos propios. Pianos, guitarras, metales, vientos y cuerdas usan siempre los instrumentos reales grabados.'))
S.append(T([['Máquina', 'Qué se lee', 'Qué suena'], ['Yamaha DX100', '192 voces de su ROM', 'El motor FM de 4 operadores, con sus datos.'], ['Ensoniq ASR-10', '10 instrumentos de tus discos y 42 golpes sueltos', 'Grabados de su propio sistema en la placa emulada. La primera vez tarda unos 3 minutos, en segundo plano.'],
    ['Oberheim DX y DMX', '36 sonidos: los de serie, las EPROM adicionales y los platillos nuevos', 'Las muestras reales.'], ['E-mu SP-12', '12 sonidos', 'Las muestras reales. Sus nombres no están en la ROM.'], ['Alesis HR-16 y HR-16B', '95 sonidos', 'Las muestras reales.'], ['Roland TR-707', '15 sonidos', 'Las muestras reales.'],
    ['Librerías Akai (CD-ROM en .iso)', 'Programas y golpes sueltos de discos S1000 y S3000', 'Las muestras reales, en su tono y con sus grupos de teclas.'], ['Akai MPC60 y E-mu SP-1200', 'Tus golpes y los de fábrica', 'Pasados por el sonido de 12 bits de cada una. Tus ROM traen su sistema, no sonidos.'],
    ['Roland D-50', '64 patches y 100 ondas', 'El motor LA del XS-50 con tus ondas. Los patches son propios: los de fábrica no están en la ROM. Carga su .syx y se añaden.'], ['Yamaha CS01', '24 sonidos', 'El motor analógico. La original no tenía memorias.'],
    ['E-mu Proteus/1', '191 presets', 'Nombres y parámetros de la ROM; las ondas son <b>modeladas</b>.'], ['Korg M1', '160 multisonidos y 112 percusiones', 'Nombres de la ROM; las ondas son <b>modeladas</b>.'], ['Roland U-110', '64 tonos', 'Nombres de la ROM; las ondas son <b>modeladas</b>.']], 1.4, 2.4, 3.0))
S.append(NoteBox('Por qué modeladas.', 'Las ROM de ondas del Proteus, el M1 y el U-110 no están en tus carpetas: solo está su sistema. Si consigues las muestras en .wav, ponlas en la carpeta de su máquina.'))
S.append(PageBreak())
S.append(H1('Máquinas en vivo', 'envivo'))
S += img('vivo.jpg', 3.5 * inch, 'El ASR-10 dentro de la Kingston.')
S.append(P('<b>En vivo...</b>, en la barra de arriba, enciende la máquina entera, con su sistema, su panel y su secuenciador. Puedes tenerlas todas encendidas a la vez. Cada una suena por el canal que la usa: su volumen, panorama, MUTE, SOLO, eco y reverb son los de ese canal. Sus notas vienen del teclado, los pads y las secuencias de la Kingston.'))
S.append(T([['Máquina', 'Qué corre', 'Para que siga tu tempo'], ['ASR-10', 'Sus EPROM y su sistema. 8 canales MIDI.', 'EDIT, SEQ•SONG: CLOCK SOURCE=MIDI.'], ['SP-12 Turbo', 'Su sistema 2.6.', 'SYNC y elige MIDI.'], ['DMX', 'Su sistema 2.21. Bombo y caja tienen tres fuerzas.', 'Nada: la Kingston escribe el tempo y pulsa PLAY.'], ['D-50', 'El motor LA completo del XS-50.', 'No tiene secuenciador.'], ['CS01', 'El XS-01 completo.', 'No tiene secuenciador.'], ['MPC3000', 'Su sistema original. Viene en la carpeta Plugins, junto al programa.', 'Pon su sincronía en MIDI.'], ['DX100', 'Su sistema 1.1 y sus 192 voces de fábrica (menú Voces de fabrica).', 'No tiene secuenciador.'], ['TR-707', 'Su sistema y sus 16 sonidos. Arranca en modo PATTERN.', 'Nada: sigue el PLAY y el reloj.'], ['HR-16', 'Su sistema 1.09 y sus 49 sonidos. HR-16 / HR-16B cambia de modelo.', 'Nada: sigue el PLAY y el reloj.'], ['Proteus/1', 'Su sistema 2.05 y sus memorias; 16 canales MIDI. Sin sus 8 ROM de sonido, toca con ondas de la Kingston.', 'No tiene secuenciador.'], ['U-110', 'Su sistema (2.03 o 2.00) y sus 64 patches; 6 partes por canales MIDI y 4 ranuras para tarjetas. Sin sus 4 ROM de sonido, los tonos van montados con ondas de la Kingston.', 'No tiene secuenciador.'], ['MPC60', 'Su sistema 1.12: secuenciador, sampleo y disquetes. Trae 34 sonidos cargados.', 'Nada: la Kingston escribe el tempo en MASTER y pulsa PLAY START.'], ['M1', 'Su sistema (rev. 19), sus 100 programas, 100 combinaciones y su secuenciador. Sin sus 8 ROM de sonido, toca con ondas de la Kingston.', 'GLOBAL, página MIDI GLOBAL: CLK=EXT.']], 1.1, 2.9, 2.8))
S.append(Spacer(1, 6))
S += bullets(['<b>Tus fotos.</b> Si en el escritorio hay una carpeta «imagenes maquinas», cada máquina usa tu foto como panel, con sus botones, mandos, luces y pantalla funcionando. Lo que la foto no trae sale en una franja debajo.', '<b>Escribir un patrón en la TR-707:</b> EDIT, luego PLAY, y marca los pasos. INSTRUMENT SELECT + una tecla cambia de sonido. EDIT otra vez para volver a tocar.', '<b>Piano del M1.</b> Un .sf2 con «M1» en el nombre, en el escritorio o en la carpeta korg m1, da el Piano 16\' original a todos los presets y riddims que lo usan. Los volcados de programas de fábrica (.syx) del M1 y del M1EX añaden sus programas y kits con sus ajustes; las ondas que falten suenan con la grabación o el modelo más parecido.', '<b>D-50 de fábrica.</b> Deja el banco original (.syx, .mid o .zip) en tu carpeta roland d50: el D-50 en vivo abre con él y sale en MÁQUINAS. Tus carpetas pueden estar juntas dentro de otra, como «proyecto maquinas».', '<b>MPC60: tus sonidos en los pads.</b> SONIDOS DEL RIDDIM pone los 16 del riddim abierto. También puedes arrastrar un WAV o MP3 a un pad.', '<b>MPC60: grabar.</b> Pulsa REC, que queda hundida, y PLAY START; toca los pads. Con TIMING CORRECT hundida (botón derecho) los pads repiten. Para borrar, ERASE hundida y el pad.', '<b>MPC60: guardar.</b> Lleva dentro un disquete vacío: GUARDAR EN DISQUETE guarda las secuencias. DISQUETE... lo guarda como imagen en tu PC. Al cerrar, la máquina queda como la dejaste.', '<b>M1: editar.</b> La primera pulsación de COMBI o PROG entra en el modo y la segunda en su edición. Las letras A a H eligen el campo de la pantalla; VALUE o UP y DOWN lo cambian.', '<b>SIGUE EL PLAY Y EL TEMPO</b> apagado: la máquina va por su cuenta.', '<b>VOLVER A LA KINGSTON</b> la deja encendida. <b>APAGAR</b> la quita y libera su canal.', 'La SP-12 y la DMX guardan aquí su propia memoria, aparte de las salas de XStudio. La primera vez copian la que ya tenías. En el ASR-10, guarda con <b>Guardar proyecto...</b> antes de apagar.', '<b>Exportar pistas</b> no incluye las máquinas en vivo. Para grabarlas usa <b>Grabar WAV</b> con las demás en silencio.'])
S.append(PageBreak())

S.append(H1('7. La pantalla', 'pantalla'))
S.append(P('En el panel ves riddim, tempo, swing, posición, canal, sonido, la onda que suena y los 16 niveles. La rueda del ratón cambia tempo, swing y canal. Clic en cualquier otra parte la amplía; <b>CERRAR</b> o Esc la cierra.'))
S.append(Table([[Image('lcd_sonido.jpg', 3.25 * inch, 3.25 * inch * 278 / 437), Image('lcd_fm.jpg', 3.25 * inch, 3.25 * inch * 278 / 437)]], colWidths=[3.4 * inch] * 2)); S.append(P('Páginas SONIDO y FM.', 'caption'))
S.append(H2('Cambiar un dato', 'datos'))
S += bullets(['Arrástralo arriba o abajo, o usa la rueda del ratón encima.', 'O márcalo con las flechas y gira el dial.', 'O escribe el número y pulsa ' + key('CURSOR') + ' (o Intro en el teclado del ordenador).', 'En los datos con opciones, un clic pasa a la siguiente o abre la lista.'])
S.append(T([['Página', 'Contenido'], ['RIDDIM', 'Tempo, swing, reloj, secuencia, compases, corrección y canal. Clic en el nombre para elegir riddim.'], ['SONIDO', 'Motor, fuente, afinación, voces, color de sampler, nombre.'], ['MODUL.', 'Filtro, dos envolventes y LFO (onda, velocidad y destino: tono, filtro o volumen).'], ['EFECTOS', 'Inserción y EQ del canal; delay, reverb, consola y sirena.'], ['PADS', lnk('pads', 'Modo, nota, choke y shift timing') + '.'], ['SAMPLER', lnk('sampler', 'Grabar, recortar y trocear') + '.'], ['CANCION', lnk('cancion', 'Orden de las secuencias') + '.'], ['FM', lnk('fm', 'Cada operador') + '.']], 1.2, 5.6))

S.append(PageBreak())
S.append(H1('8. Mezcla y efectos', 'mezcla'))
S += bullets(['Cada canal tiene fader, ' + key('MUTE') + ' y ' + key('SOLO') + '. Las dos filas de arriba son de los canales 1 a 8 y las de abajo, de los 9 a 16. Mayús + SOLO deja solo ese canal. Mayús + arrastrar el fader mueve el panorama.', 'Los envíos a delay y reverb del canal están en la página EFECTOS.', 'En la página EFECTOS cada canal tiene una inserción (chorus, flanger, phaser, trémolo, autopan o dimension) y EQ de tres bandas.'])
S.append(H2('La consola de dub', 'dub'))
S.append(T([['Mando', 'Qué hace'], ['DUB SIREN', 'Suena mientras la mantienes. SIREN PITCH es el tono; velocidad, recorrido y onda están en EFECTOS.'], ['TIME', 'Eco de cinta a tempo. De fábrica, corchea con puntillo (1/8 PUNT.).'], ['FEEDBACK', 'Cuánto se repite.'], ['DELAY THROW', 'Manda toda la mezcla al eco. Púlsalo al final de una frase y suéltalo.'], ['SPRING REVERB', 'Nivel. En EFECTOS eliges el tipo: muelles, hall, room, plate o gate.'], ['MASTER', 'Volumen final, después del limitador. En EFECTOS están CONSOLA HP (quita graves), CONSOLA DRIVE y LIMITADOR.']], 1.4, 5.4))

S.append(H1('9. Sampler', 'sampler'))
S += [KeepTogether(img('lcd_sampler.jpg', 2.5 * inch, 'Página SAMPLER.'))]
S += steps(['Elige de dónde graba: <b>ENTRADA</b> (micrófono o línea) o <b>SALIDA</b> (lo que toca la Kingston).', key('GRABAR') + '. Espera a que entre sonido y empieza sola. Hasta 60 segundos.', key('PARAR') + '. La onda aparece en la pantalla.', 'Arrastra las dos líneas rojas para marcar el trozo. RECORTAR, NORMALIZAR, AL REVES, FUNDIDO y MAS FUERTE trabajan sobre él.', key('AL CANAL n') + ' lo pone en el canal elegido.'])
S.append(P('ABRIR... carga un archivo para editarlo y DEL CANAL trae el sonido que ya tiene el canal. <b>TROCEAR GOLPES</b> busca los ataques; EN 8 y EN 16 cortan a partes iguales. Los trozos quedan en 16 LEVELS y en las teclas desde el Do central. La mezcla se convierte a mono.'))
S.append(NoteBox('Se guardan contigo.', 'Tus muestras van dentro del proyecto .json y del proyecto del DAW: no se pierden al mover la carpeta.'))

S.append(H1('10. Controlador MIDI', 'midi'))
S += bullets(['En el programa, <b>MIDI...</b> (barra de arriba) muestra tus controladores. Marca el tuyo. En XStudio y en un DAW el MIDI llega solo.', 'Pads: canal 10, notas 36 a 51, como la MPK mini. Teclas: tocan el canal elegido.', 'Rueda de tono, modulación (vibrato) y pedal funcionan sobre el canal elegido.', '<b>MIDI... › Cada canal MIDI toca su pista</b> usa los canales 1 a 16 para las 16 pistas, útil desde un DAW.'])
S.append(T([['Perilla', 'CC', 'Mueve', 'Perilla', 'CC', 'Mueve'], ['1', '70', 'Corte', '5', '74', 'Volumen del canal'], ['2', '71', 'Resonancia', '6', '75', 'Envío a delay'], ['3', '72', 'Env &gt; filtro', '7', '76', 'Envío a reverb'], ['4', '73', 'Caída', '8', '77', 'Master']], 0.7, 0.6, 2.1, 0.7, 0.6, 2.1))
S.append(P('<b>Aprender MIDI:</b> clic derecho en un mando o fader, elige Aprender y mueve la perilla. Se recuerda la próxima vez.'))

S.append(H1('11. Studio Bridge y archivos', 'archivos'))
S.append(T([['Botón', 'Qué hace'], ['Encendido', 'Apaga la máquina: corta el sonido y no gasta procesador.'], ['Cargar...', 'WAV, MP3, AIFF, FLAC, OGG, .SND de MPC, .syx, .mid o .json. También arrastrando el archivo.'], ['Grabar WAV', 'Graba la mezcla en 24 bits. Pulsa otra vez para parar.'], ['Grabar MIDI', 'Graba en un .mid lo que suena.'], ['Proyecto...', 'Guarda o abre un .json con sonidos, secuencias, mezcla y muestras.'], ['Exportar...', 'Pistas WAV a 16 o 24 bits y 44,1 o 48 kHz, de la secuencia o de la canción: un archivo por canal, uno de efectos y la mezcla. O un MIDI con las 16 pistas.'], ['ROMs...', 'Tus carpetas de ROM y de sonidos.'], ['En vivo...', lnk('envivo', 'Máquinas en vivo') + '.'], ['MIDI...', 'Controladores.']], 1.3, 5.5))
S.append(P('Todo se guarda en <b>Documentos\\XStudio\\Kingston</b>. Las pistas van a la subcarpeta Stems, con el nombre del riddim y la hora.'))
S.append(PageBreak())
S.append(H2('Tus ROM', 'roms'))
S.append(P('Son opcionales. Si están en tu escritorio, en carpetas con el nombre de la máquina, las encuentra sola. También puedes ponerlas en <b>Documentos\\XStudio\\Kingston\\ROMs</b>, cada una en la carpeta de su máquina, y pulsa ROMs... › Volver a leer.'))
S.append(T([['Carpeta', 'Qué admite'], ['D50', 'Las tres ROM del D-50 (sistema y dos de PCM): 100 sonidos.'], ['DMX', 'EPROM de voces de la DMX.'], ['M1, U110, PROTEUS, MPC60, SP1200, TR707, HR16', 'Muestras .wav, .aif, .mp3, .flac o .snd, y volcados .bin de PCM lineal, que se cortan solos. Un volcado cifrado o comprimido no se puede leer y el programa lo salta: usa muestras.'], ['FM', 'Bancos .syx de DX7, DX100 y TX81Z.']], 2.2, 4.6))
S.append(P('Si un archivo se llama como un sonido de fábrica (por ejemplo DMX\\Kick.wav), lo sustituye en todos los riddims. La Kingston también encuentra las ROM que ya usan el XS-50 y el XS-81. El programa no incluye ninguna ROM.'))

S.append(H1('12. Problemas y soluciones', 'problemas'))
S.append(T([['Qué pasa', 'Qué hacer'], ['No suena nada', 'Mira que esté ENCENDIDA, que ningún canal tenga SOLO encendido y que MASTER esté arriba. En el programa, comprueba la tarjeta en Options › Audio Settings.'], ['Un canal no suena', 'Apaga su MUTE. Si tiene notas, compruébalas en PASOS.'], ['Los pads no tocan, solo se ilumina ERASE', 'ERASE está encendido. Púlsalo para apagarlo.'], ['Todos los pads tocan lo mismo', '16 LEVELS está encendido. Púlsalo hasta apagarlo.'], ['El sampler se queda en ESPERANDO', 'No llega señal. En el programa revisa la entrada en Audio Settings, o cambia a SALIDA.'], ['El tempo no cambia en el DAW', 'Lo manda el DAW.'], ['MÁQUINAS sale casi vacío', 'No encontró tus ROM. Usa ROMs... › Elegir otra carpeta.'], ['La máquina en vivo no suena', 'Mira que un canal la use y no esté en MUTE. En el ASR-10, carga antes un instrumento con LOAD.'], ['El controlador no responde', 'Actívalo en MIDI... y cierra otros programas que lo estén usando.'], ['macOS dice que no puede abrirla', 'No está firmada por Apple. Clic derecho › Abrir la primera vez.']], 2.4, 4.4))
S.append(Spacer(1, 8))
S.append(P('Descargas: ' + ext('https://github.com/rjprieto939/syntriclone-pro/actions', 'github.com/rjprieto939/syntriclone-pro › Actions') + ' (Kingston y Build Windows).', 'small'))
out = sys.argv[1]
ManualDoc(out).multiBuild(S); print('ok')
