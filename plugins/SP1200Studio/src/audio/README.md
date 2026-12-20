# Motor de sonido (fase 3)

Lo que el manual de servicio describe (pp. 41-44) y se va a emular aqui:

- Memoria de sonido: DRAM 4464, 256 K palabras de 12 bits en 4 bancos de 2,5 s.
- DAC de 12 bits **lineal** (el mismo para reproducir y samplear, con un registro de aproximaciones sucesivas).
- Nivel de cada sonido: DAC multiplicador de 8 bits como atenuador; el valor lo guarda el microcontrolador.
- Frecuencia: 26,04 kHz. Cambio de afinacion por salto de muestras, sin interpolacion.
- Demultiplexor a 8 sample/hold: los canales 7 y 8 salen directos, los demas pasan por filtro
  (SSM2044 en los dinamicos), y todos se suman en la salida de mezcla.
