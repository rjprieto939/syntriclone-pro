# XStudio Suite

Editor de audio y DAW multipista **gratuito, 100 % offline y ligero para Windows 10/11 (x64)**, inspirado en el flujo de trabajo y la estética del clásico Cool Edit Pro 2.1.

> Descarga: pestaña **Actions** → última ejecución de *Build Windows* → artefacto `XStudioSuite-Setup-x64` (instalador) o `XStudioSuite-portable-x64` (exe suelto). Al publicar una etiqueta `v*` el instalador se adjunta automáticamente a una *Release*.

## Funciones

**Vista de onda** (verde fosforescente sobre negro, rejilla sutil)
- Selección precisa, zoom suave con la rueda, zoom vertical, reglas de tiempo y dB
- Cortar, copiar, pegar, eliminar, recortar, *Mezclar al pegar* (insertar / superponer / reemplazar / modular, volumen L/R, fundido cruzado, repeticiones)
- Silenciar, invertir, reversa, amplificar, fundidos, normalizar
- Generar tonos (5 formas, barridos), ruido blanco/rosa/marrón y silencio
- Marcadores (F8) guardados como *cue points* en WAV
- Deshacer/rehacer ilimitado **almacenado en disco**
- Vista espectral FFT (paleta negro‑azul‑rojo‑amarillo‑blanco), resolución configurable

**Efectos nativos** (todos con *Vista previa*)
- Reducción de ruido con «Obtener perfil de la selección»
- Ecualizador paramétrico con gráfica interactiva; ecualizador gráfico de 10/20/30 bandas
- Procesado dinámico (puerta / expansor / compresor / limitador) con curva editable y preajustes
- Limitación dura con anticipación, Delay, Eco, Reverb, Chorus, Flanger
- Estirar tiempo / cambiar tono (vocoder de fase) y remuestreo

**Multipista** (F12 alterna)
- Hasta 128 pistas, clips arrastrables, recorte, dividir, duplicar
- Envolventes de volumen y paneo con nodos sobre los clips
- Buses auxiliares, volumen maestro, medidores por pista
- Grabación multipista simultánea con sobregrabación
- Mezcla final a WAV 16/24/32f, FLAC, OGG y MP3 (*)
- Proyectos `.sclp`

**Plugins**
- Host **VST3** (efectos e instrumentos): escáner, racks de inserción por pista y en la vista de onda, editores, MIDI en vivo hacia el rack seleccionado, «Aplicar rack a la selección»
- **VocalStudio Pro**: cadena vocal completa en racks de estudio (puerta con histéresis, paso alto 12/24 dB, afinación en tiempo real YIN + PSOLA con tónica/escala, Retune Speed, Humanize y Formant, preamplificador de 3 sabores con oversampling, de-esser con escucha, compresión FET + óptica, EQ de 5 bandas + aire, Match EQ desde una canción de referencia, doubler mono-compatible, eco de cinta sincronizado con ping-pong y ducking, reverb plate/hall/room/chamber/spring con ducking) reordenable, con bypass y solo por módulo, 2 ranuras para VST3 externos y 28 presets por estilo. Efecto nativo y **VST3 + Standalone** (`plugins/VocalStudio`; el Standalone trae reproductor de beat y grabador WAV). Latencia fija de 20 ms (informada al host).
- **PolyMemory**: sintetizador analógico virtual de 6 voces × 3 VCO (18 osciladores) con la arquitectura del Memorymoog Plus: sierra/triángulo/pulso combinables, 16'–2', sync 2→1, VCO 3 en baja frecuencia, ruido, filtro escalera ZDF de 24 dB que auto-oscila, contornos con Keyboard Follow / Return to Zero / Unconditional, LFO de 5 formas, Voice Modulation, poly y mono/unísono 1–6 voces, glide, HOLD (memoria de acorde), arpegiador, oversampling 2x/4x y 100 programas de fábrica propios. Instrumento del Channel Rack y **VST3 + Standalone** propio (`plugins/PolyMemory`, Windows y macOS Universal). Nombre y logotipo propios.
- **ChromaSuite**: multiefecto de 4 módulos (CHARACTER, MOVEMENT, DIFFUSION, TEXTURE; 5 efectos cada uno) con orden libre (24 combinaciones), GESTURE, CAPTURE de 30 s, tap tempo / tempo del host y 80 presets (20 de fábrica). Va como insert nativo en todos los racks y también como **VST3 + Standalone** propio (`plugins/ChromaSuite`, se puede compilar solo). Diseño y logotipo propios, inspirado en el flujo de trabajo de los multiefectos de pedal de cuatro módulos.

(*) El MP3 usa el codificador LAME: copia `lame.exe` junto a `XStudio Suite.exe` (o indícalo al exportar).

## Atajos principales

| Acción | Tecla | Acción | Tecla |
|---|---|---|---|
| Reproducir / detener | Espacio | Grabar | Ctrl+Espacio |
| Onda ↔ Multipista | F12 | Vista espectral | Alt+S |
| Marcador | F8 | Repetir último efecto | F2 |
| Dispositivos de audio | F9 | Gestor de plugins | F10 |
| Convertir tipo de muestra | F11 | Mix Paste | Ctrl+Shift+V |
| Recortar | Ctrl+T | Dividir clip | Ctrl+K |

La lista completa está en *Ayuda → Atajos de teclado*.

## Compilar

Requisitos: CMake ≥ 3.22 y Visual Studio 2022 (o más reciente). JUCE se descarga solo con `FetchContent`.

```bash
cmake -S . -B build -A x64
cmake --build build --config Release
```

En Linux también compila (útil para desarrollo): `cmake -S . -B build -G Ninja && cmake --build build`.

Las pruebas se compilan por defecto (`SYNTRI_BUILD_TESTS=ON`):
- `SyntriDspTests` — comprobaciones numéricas del DSP, la mezcla multipista y los proyectos
- `SyntriHostTests <ruta>.vst3` — prueba de extremo a extremo del host VST3 con un plugin de prueba

### Opcionales
- **ASIO**: `-DSYNTRI_ASIO_SDK_DIR=C:/sdk/asiosdk`. En CI se activa creando la variable de repositorio `ENABLE_ASIO=true`. El SDK de ASIO se licencia como GPLv3 o propietario: si lo incluyes en binarios distribuidos, revisa que la licencia del proyecto sea compatible.
- **VST2**: Steinberg ya no distribuye el SDK de VST2. Si tienes una copia con licencia: `-DSYNTRI_VST2_SDK_DIR=C:/sdk/vst2`.

## Licencias de terceros
XStudio Suite usa [JUCE](https://juce.com) (AGPLv3 o licencia comercial) y el SDK de VST3 incluido en JUCE (MIT). Elige una licencia para este repositorio que sea compatible con la de JUCE que vayas a usar.

---
XStudio Suite es un proyecto independiente y no está afiliado a Syntrillium ni a Adobe. «Cool Edit Pro» es una marca de sus respectivos propietarios.
