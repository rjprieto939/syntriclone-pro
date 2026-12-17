#pragma once
#include "core/StateIO.h"
// Controlador de teclado y panel (KPC) del ASR-10 visto desde la placa: recibe por serie los bytes de la
// pantalla VFD de 22 caracteres y de las luces/indicadores, y devuelve pulsaciones de botones y notas del teclado.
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
        bool hasOutput() const { std::lock_guard<std::mutex> g (lock); return ! out.empty(); }
        uint8_t popOutput() { std::lock_guard<std::mutex> g (lock); const uint8_t b = out.front(); out.pop_front(); return b; }

        // ---- panel (hilo de la interfaz -> se encolan)
        void button (int code, bool down);
        void key (int note, int velocity);   // velocity 0 = soltar
        void keyRaw (int code, int velocity);   // codigo de tecla del enlace (depuracion)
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
        /** Texto escrito por el anfitrion con la maquina apagada (menu de arranque del XS-10). */
        void hostScreen (const std::string& text, int blinkFrom = -1, int blinkTo = -1);
        /** Luces: 0-7 LED rojo de instrumento/pista, 8-15 LED amarillo, 16-31 y 32-47 indicadores de la pantalla.
            Valor 0 apagada, 1 encendida, 2 parpadeando. */
        std::array<uint8_t, 64> lights() const { std::lock_guard<std::mutex> g (lock); return light; }
        uint32_t changes() const { return changeCount; }
        std::function<void (uint8_t)> onUnknownByte;   // depuracion del protocolo
        std::function<void (uint8_t)> onBoardByte;     // depuracion: cada byte que manda la placa
        std::function<void (int idx, int state)> onLight;   // depuracion: luz cambiada (banco*16 + numero)

        void serialize (StateIO& s)
        {
            std::lock_guard<std::mutex> g (lock);
            s.tag (0x4B504320);
            s.all (scr, light, expect, lightCmd, savedCol, curAttr, changeCount);   // (el estado de los campos es pasajero: no cambia el formato de los proyectos)
            s.deq (out); s.deq (pendingEvents);
        }
    private:
        mutable std::mutex lock;
        Screen scr;
        std::array<uint8_t, 64> light {};
        std::deque<uint8_t> out;
        std::deque<uint8_t> pendingEvents;
        int expect = 0;          // byte siguiente esperado: 1 = posicion, 2 = luz, 3 = calibracion, 4 = atributo, 5 = luz por bancos
        int lightCmd = 0;
        int savedCol = 0;        // orden 0x74-0x7C pendiente (banco * 3 + estado)
        uint8_t curAttr = 0;
        // campos editables: 0x62 abre un campo, 0x63 lo reescribe desde su inicio y 0x72 lo cierra; al
        // reescribir con un valor mas corto se borra lo que sobraba del anterior
        int fieldEnd = 0, fieldOldEnd = 0, fieldWrites = 0;
        bool fieldOpen = false, fieldRewrite = false, attrActive = false;
        int meterL = 0, meterR = 0;   // 0x73 a b: medidor de entrada
        uint32_t changeCount = 0;
        void put (char c);
    };
}
