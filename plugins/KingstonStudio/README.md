# KINGSTON 90s WORKSTATION

Estacion de trabajo de reggae digital y dancehall en C++20 / JUCE 8: Standalone, VST3 y pestana de XStudio.
Uso y carpetas de ROM: [LEEME.txt](LEEME.txt). Manual: [Manual_Kingston.pdf](../../docs/manuales/Manual_Kingston.pdf).

## Compilar

```
cmake -S plugins/KingstonStudio -B build-kingston -DCMAKE_BUILD_TYPE=Release
cmake --build build-kingston --config Release
```

JUCE se baja solo (FetchContent). Los binarios quedan en `build-kingston/KingstonStudio_artefacts/Release`.
En GitHub: cada push que toque esta carpeta lanza **Actions > Kingston**; al acabar, el paquete `Kingston-Windows-x64`
esta en *Artifacts*. Tambien se puede lanzar a mano con *Run workflow*.

## Donde esta cada cosa

| Carpeta | Contenido |
|---|---|
| `src/core` | Motor sin JUCE: FM de 4 y 6 operadores, analogico, PCM, colores de sampler, efectos, secuenciador, `.json`, ROM |
| `src/plugin` | Procesador, panel, pantalla LCD y explorador |
| `riddims` | 23 riddims y los presets, generados por `tools/riddims.py` |
| `tests` | `KingstonTests` (motor) y `KingstonPluginTests` (procesador entero) |

## Carpetas de ROM

`Documentos/XStudio/Kingston/ROMs/` con `M1`, `D50`, `U110`, `PROTEUS`, `MPC60`, `SP1200`, `DMX`, `TR707`, `HR16` y `FM` (`.syx`).
Sin ROM suenan los modelos propios. Las ROM son de cada usuario y no se distribuyen.
