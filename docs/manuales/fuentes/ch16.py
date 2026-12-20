# -*- coding: utf-8 -*-
# Capitulo 16: novedades de diciembre de 2026 (Onda -> XS-10, pads del MPK mini)
story.append(PageBreak())
story.append(H1('16. Sonidos desde la Onda y pads del MPK mini', 'novedades'))
story.append(H2('Guardar un sonido de la Onda para el XS-10', 'onda_xs10'))
story.append(P('En XStudio puedes preparar un sample en la Onda (recortar, normalizar, quitar ruido, aplicar efectos) y mandarlo al XS-10 ya grabado en un disquete:'))
story += steps([
    'Abre o graba el sonido en la sala ONDA. Si solo quieres una parte, selecciónala.',
    'Menú <b>Archivo › Guardar sonido para XS-10 / MPC3000 / XS-12 › XS-10 (ASR-10): disquete con el sonido</b>.',
    'XStudio guarda el WAV en Documentos\\XStudio\\Sonidos\\XS-10 y una máquina aparte, con tus mismas EPROM y tu disco del sistema, lo samplea y lo graba con SAVE INSTRUMENT '
    'en un disquete nuevo («nombre (disco XS-10).img») en esa carpeta.',
    'Cuando termina, el disco entra en la disquetera del XS-10. Abre la sala XS-10 (Ctrl+5) y cárgalo con ' + key('LOAD') + ' como cualquier disco (' + lnk('cargar', 'capítulo 6') + ').',
])
story.append(NoteBox('Necesitas', 'tus EPROM y el disco del sistema elegidos en el XS-10. Si aún no están, XStudio guarda el WAV y te avisa; elige la carpeta en la sala XS-10 y vuelve a guardar.'))
story.append(H2('Pads del MPK mini', 'pads_mpk'))
story.append(P('Los pads del MPK mini mandan sus notas por el canal 10, y el ASR-10 escucha en su canal base (1). El XS-10 pasa esas notas al canal 1, '
               'así que los pads tocan el instrumento elegido igual que las teclas, con su velocidad, y se graban en el secuenciador. '
               'Las perillas K1/K2 siguen moviendo DATA ENTRY y VOLUME (' + lnk('midi', 'capítulo 12') + ').'))
