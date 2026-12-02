# SyntriClone Pro

Editor de audio y DAW multipista **gratuito, 100 % offline y ligero para Windows 11**, inspirado en el flujo de trabajo y la estética del clásico Cool Edit Pro 2.1.

- C++20 + [JUCE](https://juce.com) (descargado automáticamente con CMake `FetchContent`)
- Motor de audio en coma flotante de 32 bits; WASAPI / DirectSound (ASIO opcional, ver abajo)
- Vista de onda (verde sobre negro) y vista multipista, alternables con **F12**

## Compilar

```bash
cmake -S . -B build -A x64            # Windows (Visual Studio)
cmake --build build --config Release
```

En Linux (para desarrollo) también compila: `cmake -S . -B build -G Ninja && cmake --build build`.

### ASIO (opcional)
El SDK de ASIO de Steinberg no se incluye en el repositorio. Descárgalo y pasa su ruta:
`cmake -S . -B build -DSYNTRI_ASIO_SDK_DIR=C:/sdk/asiosdk`.

## Integración continua
Cada `push` a `main` compila el `.exe` en GitHub Actions (`.github/workflows/build-windows.yml`) y lo publica como artefacto descargable.

---
SyntriClone Pro es un proyecto independiente y no está afiliado a Syntrillium ni a Adobe. "Cool Edit Pro" es una marca de sus respectivos propietarios.
