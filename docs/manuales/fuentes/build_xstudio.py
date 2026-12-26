# -*- coding: utf-8 -*-
# Manual del usuario de XStudio Suite
import sys
sys.path.insert(0, '/home/claude/manual')
from mlib import *
import mlib

mlib.setup('Manual del usuario XStudio Suite', 'Estudio de producción, grabación y edición para Windows: manual de usuario',
           'XSTUDIO SUITE  ·  MANUAL DEL USUARIO', 'Producción, grabación, edición, stems con IA y máquinas clásicas',
           [('Índice', 'indice'), ('Salas', 'salas'), ('Onda', 'onda'), ('Atajos', 'atajos'), ('Problemas', 'problemas')],
           colors.HexColor('#3EC8FF'))

story = []
cover(story, 'MANUAL DEL USUARIO', 'XStudio Suite', 'Estudio gratuito y sin conexión para Windows 10/11', 'xstudio_room0.png', 6.0 * inch,
      'Incluye las máquinas XS-10 (ASR-10), XS-12 Turbo (SP-12) y MPC3000 Studio, con sus propios manuales.<br/>'
      'PDF interactivo: el índice y las referencias en azul son enlaces.')
toc_page(story)

story.append(H1('1. Bienvenido', 'bienvenida'))
story.append(P('XStudio Suite es un estudio completo para Windows 10/11 de 64 bits que funciona sin internet. Reúne en una sola ventana la producción de ritmos, '
               'la grabación multipista, la edición de audio, la separación de stems con IA y réplicas de máquinas clásicas que corren su propio sistema operativo.'))
story.append(H2('Instalar', 'instalar'))
story += bullets([
    '<b>Instalador:</b> descarga <i>XStudioSuite-Setup-x64</i> y ejecuta el Setup.exe. Opciones: icono en el escritorio, asociar los proyectos .sclp '
    'e instalar los plugins (ChromaSuite, PolyMemory, VocalStudio Pro, ASR10-Studio, XS-12 Turbo y MPC3000 Studio) en la carpeta VST3 estándar.',
    '<b>Portable:</b> descomprime <i>XStudioSuite-portable-x64</i> y abre <b>XStudio Suite.exe</b>.',
    'Si Windows SmartScreen avisa, pulsa <i>Más información › Ejecutar de todas formas</i> (el programa no está firmado digitalmente).',
])
story.append(H2('Qué trae', 'trae'))
story.append(table([
    ['Parte', 'Qué es'],
    ['XStudio Suite.exe', 'El estudio con sus seis salas.'],
    ['xtraker-engine', 'El motor de IA de XTRAKER (separación de stems y notas), incluido.'],
    ['Plugins', 'VocalStudio Pro, PolyMemory, ChromaSuite, ASR10-Studio (XS-10), XS-12 Turbo y MPC3000 Studio: cada uno como VST3 y como programa independiente.'],
    ['Manuales', 'Este, y los del XS-10, el XS-12 Turbo y MPC3000 Studio.'],
], [1.7 * inch, 5.1 * inch]))
story.append(PageBreak())

story.append(H1('2. Las salas del estudio', 'salas'))
story.append(P('La barra de arriba tiene un botón por sala. La flecha de la izquierda vuelve a la sala anterior y la bombilla de la derecha se pone verde al reproducir y roja al grabar. '
               'Al cambiar de sala se para el transporte.'))
story.append(table([
    ['Sala', 'Atajo', 'Para qué'],
    ['CREAR · producción', 'Ctrl+1', 'Channel Rack, pads, piano roll, estilos y patrones: hacer ritmos y canciones.'],
    ['MULTIPISTA · grabación', 'Ctrl+2', 'Hasta 128 pistas de audio y MIDI, grabar, editar clips y mezclar.'],
    ['ONDA · edición', 'Ctrl+3', 'Editor de audio con efectos, vista espectral y guardado para las máquinas.'],
    ['XTRAKER · stems con IA', 'Ctrl+4', 'Separar una canción en voz, batería, bajo, guitarra, piano y otros; notas y clon exacto.'],
    ['MÁQUINAS · de estudio', 'Ctrl+5', 'Las emulaciones: XS-10 (ASR-10), XS-12 Turbo (SP-12) y MPC3000, cada una en su pestaña.'],
], [1.9 * inch, 0.7 * inch, 4.2 * inch]))
story.append(Spacer(1, 6))
story.append(P('<b>MESA:</b> el selector de la barra elige el mezclador de cada sala: <i>simple</i>, la consola analógica <i>RETRACKER</i> o la mesa digital <i>RT-16D</i>. '
               '<i>Abrir la mesa de esta sala</i> la muestra.'))
story += img('xstudio_room1.png', 6.4 * inch, 'MULTIPISTA.')
story.append(PageBreak())

story.append(H1('3. CREAR: producción', 'crear'))
story += img('xstudio_room0.png', 6.6 * inch, 'CREAR: Channel Rack, pads y patrones.')
story += bullets([
    '<b>Channel Rack:</b> cada canal es un sample, un instrumento (PolyMemory, VST3) o una batería; con su rack de efectos.',
    '<b>Pads</b> al estilo MPC y <b>piano roll</b> grande para las notas; secuenciador de 96 PPQ con swing y note repeat.',
    '<b>Estilos:</b> aplica un estilo por género (canales, efectos y canción en la Playlist). También están el constructor de kits, el afinador y el asistente de mezcla.',
    'Los proyectos de Crear se guardan en Documentos\\XStudio\\Proyectos\\Crear, con copia automática en Autoguardado.',
])
story.append(PageBreak())

story.append(H1('4. MULTIPISTA: grabación', 'multipista'))
story += bullets([
    'Hasta 128 pistas, clips que se arrastran, recortan, dividen (Ctrl+K) y duplican.',
    'Envolventes de volumen y paneo con nodos sobre los clips; buses auxiliares, volumen maestro y medidores por pista.',
    'Grabación de varias pistas a la vez con sobregrabación (Ctrl+Espacio).',
    'Mezcla final a WAV 16/24/32 bits, FLAC, OGG y MP3 (con lame.exe junto al programa). Las sesiones se guardan como .sclp.',
    'Inserts VST3 y nativos por pista; F12 alterna entre Onda y Multipista.',
])
story.append(PageBreak())

story.append(H1('5. ONDA: edición', 'onda'))
story += img('xstudio_room2.png', 5.4 * inch, 'ONDA.')
story += bullets([
    'Selección precisa, zoom con la rueda, zoom vertical y reglas de tiempo y dB.',
    'Cortar, copiar, pegar, eliminar, recortar (Ctrl+T) y <i>Mezclar al pegar</i> (Ctrl+Shift+V).',
    'Silenciar, invertir, reversa, amplificar, fundidos, normalizar; generar tonos y ruido; marcadores (F8); deshacer ilimitado.',
    'Efectos nativos con vista previa: reducción de ruido, ecualizadores, dinámica, limitador, delay, eco, reverb, chorus, flanger, cambio de tiempo y tono, y más. F2 repite el último.',
    'Vista espectral (Alt+S).',
])
story.append(H2('Guardar un sonido para las máquinas', 'maquinas'))
story.append(P('Edita el sonido (o selecciona solo una parte) y elige <b>Archivo › Guardar sonido para XS-10 / MPC3000 / XS-12</b>:'))
story.append(table([
    ['Opción', 'Qué hace'],
    ['XS-10 (ASR-10)', 'Guarda el WAV y la propia máquina lo samplea y lo graba con SAVE INSTRUMENT en un disquete del XS-10, que entra en su disquetera. Necesita tus EPROM y el disco del sistema.'],
    ['MPC3000', 'Guarda un .SND (formato de la MPC, 44,1 kHz mono) y un .wav para <i>Crear programa con WAV/MP3</i> de MPC3000 Studio.'],
    ['XS-12 Turbo › Pad 1-8', 'Lo convierte a 27,5 kHz / 12 bits, abre la sala XS-12 y lo pone en ese pad del banco elegido.'],
    ['Abrir la carpeta de sonidos', 'Documentos\\XStudio\\Sonidos (una subcarpeta por máquina).'],
], [1.8 * inch, 5.0 * inch]))
story.append(PageBreak())

story.append(H1('6. XTRAKER: stems con IA', 'xtraker'))
story += img('xstudio_room3.png', 6.6 * inch, 'XTRAKER con una canción separada en stems.')
story += steps([
    key('ABRIR CANCIÓN') + ' y elige la calidad: <i>Rápido</i> (6 stems, unos 3 minutos sin GPU) o más lentas y finas.',
    key('SEPARAR') + '. Las pistas se llenan con voz, batería, bajo, guitarra, piano y otros; se tocan con el transporte y se mezclan en la consola.',
    'En <b>PRODUCIR (un clic)</b>: clon exacto al Channel Rack, batería por canales con MIDI, instrumental o acapella al Multipista, stems a los pads de la MPC, notas al piano roll.',
    'En <b>NOTAS</b> detectas las notas de un stem y puedes cambiar tono, formantes, vibrato y ajustarlas a la escala.',
])
story.append(P('El motor de IA viene incluido (carpeta xtraker-engine). La primera vez puede descargar sus componentes de IA (una sola vez).'))
story.append(PageBreak())

story.append(H1('7. MÁQUINAS DE ESTUDIO', 'maquinas2'))
story.append(P('El botón ' + key('MÁQUINAS') + ' de la barra abre el área de emulaciones. Arriba hay una pestaña por máquina; la última que usaste se abre sola.'))
story += img('xstudio_maquinas.png', 6.4 * inch, 'MÁQUINAS DE ESTUDIO con la pestaña XS-12 Turbo.')
story += bullets([
    '<b>XS-10</b> (pestaña o Ctrl+5): el Ensoniq ASR-10 completo con tus EPROM y tus discos. Ver el <i>Manual del usuario XS-10</i>.',
    '<b>XS-12 Turbo</b> (pestaña o Ctrl+6): la SP-12 Turbo con tus EPROM, metrónomo, secuenciador y sonidos propios. Ver el <i>Manual del usuario XS-12 Turbo</i>.',
    '<b>MPC3000</b> (pestaña o Ctrl+7): MPC3000 Studio dentro de XStudio, con tu MPC.SYS 3.11 (usa el VST3 de la carpeta Plugins\\MPC3000 Studio; si no lo encuentra, el botón <i>Elegir MPC3000 Studio.vst3</i>). También va suelta en el menú Inicio. Ver su manual.',
    '<b>XS-81, XS-50, XS-01 y Kingston 90s</b>: cada una en su pestaña.',
    '<b>M1, TR-707, HR-16, MPC60, PROTEUS, U-110 y DX100</b>: en la segunda fila de pestañas, con su sistema y sus sonidos originales (de tus ROM). También van sueltas en el menú Inicio: M1 Studio, TR-707 Studio y así con las siete.',
    '<b>B-16 y CONSOLA 1604</b>: la grabadora de cinta de 16 pistas y la mesa de 16 canales. Son dos máquinas separadas que se ven juntas y conectadas; <b>Las dos juntas</b> deja ver una sola en grande.',
    'Para grabar otra máquina en la cinta usa la barra <b>CINTA B-16</b>, bajo las pestañas: elige las pistas y pulsa <b>GRABAR</b>. La cinta arranca sola con el primer golpe. <b>Por canales</b> graba cada salida en su pista (XS-12, XS-81, Kingston y MPC3000).',
    'Mientras una sala de máquina está abierta, su audio sale por la tarjeta de XStudio y el controlador MIDI toca solo esa máquina.',
])
story.append(PageBreak())

story.append(H1('8. Controladores MIDI y MPK mini', 'midi'))
story.append(P('XStudio activa solo los controladores conectados (también los que enchufes después) al entrar en una sala de máquina. Con la MPK mini:'))
story.append(table([
    ['Sala', 'Pads de la MPK (canal 10)', 'Teclas y perillas'],
    ['CREAR', 'Tocan los pads y el instrumento del canal elegido', 'Notas al instrumento elegido'],
    ['XS-10', 'Tocan el instrumento elegido (se pasan al canal base 1)', 'Teclas al ASR; perillas asignables a DATA ENTRY y VOLUME'],
    ['XS-12', 'Pulsan los pads 1-8 del panel (sirven para grabar)', 'Perillas K1-K8 = faders 1-8'],
    ['MPC3000 Studio', 'Tocan los pads 1-16 de la MPC con su velocidad', 'Teclas al MIDI IN de la MPC'],
], [1.3 * inch, 2.7 * inch, 2.8 * inch]))
story.append(H2('Audio', 'audio'))
story.append(P('F9 abre la configuración de audio: elige la tarjeta, la frecuencia y el tamaño del búfer. Para tocar en vivo usa 256 samples o menos con audífonos con cable; '
               'si oyes cortes, súbelo. La barra de estado muestra la carga de la CPU.'))
story.append(PageBreak())

story.append(H1('9. Proyectos y archivos', 'proyectos'))
story.append(table([
    ['Carpeta', 'Qué guarda'],
    ['Documentos\\XStudio\\Proyectos\\Crear', 'Proyectos de la sala Crear.'],
    ['Documentos\\XStudio\\Proyectos\\Multipista', 'Sesiones .sclp.'],
    ['Documentos\\XStudio\\Proyectos\\Exportaciones', 'Mezclas y exportaciones.'],
    ['Documentos\\XStudio\\Proyectos\\Autoguardado', 'Copias automáticas de Crear.'],
    ['Documentos\\XStudio\\Sonidos', 'Sonidos guardados desde la Onda para cada máquina.'],
], [3.0 * inch, 3.8 * inch]))
story.append(P('<i>Archivo › Abrir la carpeta de PROYECTOS</i> la abre. <i>Exportar para OTRO DAW</i> prepara los stems y el MIDI para Ableton, FL, Cubase, Studio One, Bitwig, Reaper o Pro Tools.'))
story.append(Spacer(1, 8))
story.append(H1('10. Atajos de teclado', 'atajos'))
story.append(table([
    ['Acción', 'Tecla', 'Acción', 'Tecla'],
    ['Reproducir / detener', 'Espacio', 'Grabar', 'Ctrl+Espacio'],
    ['Salas / máquinas', 'Ctrl+1 ... Ctrl+7', 'Onda / Multipista', 'F12'],
    ['Vista espectral', 'Alt+S', 'Repetir último efecto', 'F2'],
    ['Marcador', 'F8', 'Dispositivos de audio', 'F9'],
    ['Gestor de plugins', 'F10', 'Convertir tipo de muestra', 'F11'],
    ['Mezclar al pegar', 'Ctrl+Shift+V', 'Recortar', 'Ctrl+T'],
    ['Dividir clip', 'Ctrl+K', 'Guardar / Guardar como', 'Ctrl+S / Ctrl+Shift+S'],
], [1.8 * inch, 1.5 * inch, 1.9 * inch, 1.6 * inch]))
story.append(P('La lista completa está en <i>Ayuda › Atajos de teclado</i>.', 'small'))
story.append(PageBreak())

story.append(H1('11. Problemas y soluciones', 'problemas'))
story.append(table([
    ['Qué pasa', 'Qué hacer'],
    ['XStudio se cierra solo', 'Mira <b>XStudio-crash.txt</b> en Documentos (o junto al programa) y compártelo: dice dónde falló. Actualiza a la última versión: el cierre al abrir XTRAKER con la tarjeta de sonido activa está corregido.'],
    ['"Motor de Xtraker no disponible"', 'La carpeta xtraker-engine debe estar junto a XStudio Suite.exe (el instalador la pone). También sirve una instalación de Xtraker o elegir xtraker-engine.exe a mano.'],
    ['Una sala de máquina sale en blanco', 'No hay salida de audio: elige la tarjeta con F9. Las máquinas corren con el audio.'],
    ['El controlador no toca', 'Entra en la sala (activa las entradas MIDI) y cierra otros programas que lo usen.'],
    ['Cortes de audio', 'Búfer mayor en F9, laptop enchufada y plan de energía de máximo rendimiento.'],
    ['MP3 no disponible al exportar', 'Copia lame.exe junto a XStudio Suite.exe.'],
], [2.0 * inch, 4.8 * inch]))
story.append(Spacer(1, 10))
story.append(P('Código y descargas: ' + ext('https://github.com/rjprieto939/syntriclone-pro/actions', 'github.com/rjprieto939/syntriclone-pro › Actions') + ' (Build Windows: instalador y portable). '
               'XStudio usa JUCE y el SDK de VST3. Es un proyecto independiente; Ensoniq, E-mu, Akai, ASR-10, SP-12 y MPC son marcas de sus propietarios.', 'small'))

doc = ManualDoc('/home/claude/manual/Manual_XStudio_Suite.pdf')
doc.multiBuild(story)
print('ok')
