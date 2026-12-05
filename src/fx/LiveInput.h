#pragma once
#include <atomic>

namespace syntri::fx
{
    /** Entrada en vivo de la tarjeta (canal 1) para el microfono de la unidad de dub: la escribe el
        motor de audio al principio de cada bloque y la leen los inserts en el mismo bloque. */
    struct LiveInput
    {
        static constexpr int capacity = 16384;
        static std::atomic<int> users;
        static void write (const float* const* inputs, int numInputs, int numSamples);
        /** Copia hasta n muestras del bloque actual (devuelve cuantas habia). */
        static int read (float* dest, int n);
    };
}
