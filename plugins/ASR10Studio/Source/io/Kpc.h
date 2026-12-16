#pragma once
// Controlador de teclado y panel (KPC) del ASR-10 visto desde la placa: recibe por serie los bytes de la
// pantalla VFD 2x40 y de las luces, y devuelve pulsaciones de botones y notas del teclado.
// Protocolo de la familia EPS: el KPC responde con un byte a cada byte recibido.
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>

namespace asr10
{
    class Kpc
    {
    public:
        static constexpr int rows = 1, cols = 22;   // pantalla de 22 caracteres (zona de indicadores encima)
        void reset();
        /** Byte que llega desde la placa (DUART canal B). */
        void fromBoard (uint8_t b);
        /** Bytes que el KPC tiene para la placa. */
        bool hasOutput() const { return ! out.empty(); }
        uint8_t popOutput() { const uint8_t b = out.front(); out.pop_front(); return b; }

        // ---- panel (hilo de la interfaz -> se encolan)
        void button (int code, bool down);
        void key (int note, int velocity);   // velocity 0 = soltar
        void pressure (int note, int value);

        // ---- pantalla
        struct Screen
        {
            std::array<std::array<char, cols>, rows> text {};
            std::array<std::array<uint8_t, cols>, rows> attr {};   // 1 = parpadeo, 2 = subrayado
            int cursorRow = 0, cursorCol = 0;
            bool cursorOn = false;
        };
        Screen screen() const { std::lock_guard<std::mutex> g (lock); return scr; }
        std::string screenText() const;
        std::array<uint8_t, 64> lights() const { std::lock_guard<std::mutex> g (lock); return light; }
        uint32_t changes() const { return changeCount; }
        std::function<void (uint8_t)> onUnknownByte;   // depuracion del protocolo

    private:
        mutable std::mutex lock;
        Screen scr;
        std::array<uint8_t, 64> light {};
        std::deque<uint8_t> out;
        std::deque<uint8_t> pendingEvents;
        int expect = 0;          // byte siguiente esperado: 1 = posicion, 2 = luz, 3 = calibracion, 4 = atributo
        uint8_t curAttr = 0;
        uint32_t changeCount = 0;
        void put (char c);
    };
}
