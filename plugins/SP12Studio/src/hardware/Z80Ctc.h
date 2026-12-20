// Z80 CTC (contador/temporizador de 4 canales) - implementacion propia segun la hoja de datos de Zilog.
#pragma once
#include <cstdint>
#include <functional>

namespace sp12
{
class Z80Ctc
{
public:
    void reset();
    void write (int ch, uint8_t v);
    uint8_t read (int ch) const;
    void tick();                       // un ciclo de reloj del sistema (fase del CPU)
    void trigger (int ch);             // flanco en CLK/TRG (modo contador o arranque por disparo)
    std::function<void (int ch)> onZeroCount;   // ZC/TO de los canales 0-2 (cascadas)

    // cadena de interrupciones
    bool pending() const;
    uint8_t acknowledge();            // devuelve el vector y pasa el canal a "en servicio"
    bool reti();                      // true si el RETI era de este chip
    bool inService() const { return serving >= 0; }

private:
    struct Channel
    {
        uint8_t control = 0x03;        // reset
        uint8_t constant = 0;
        int counter = 256;
        int prescale = 0;
        bool waitingConstant = false;
        bool running = false;
        bool irq = false;
    } c[4];
    uint8_t vector = 0;
    int serving = -1;
    void zero (int ch);
};
}
