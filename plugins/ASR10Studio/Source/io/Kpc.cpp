#include "io/Kpc.h"

namespace asr10
{
void Kpc::reset()
{
    std::lock_guard<std::mutex> g (lock);
    for (auto& r : scr.text) r.fill (' ');
    for (auto& r : scr.attr) r.fill (0);
    scr.cursorRow = scr.cursorCol = 0;
    light.fill (0);
    out.clear();
    pendingEvents.clear();
    expect = 0;
    curAttr = 0;
    ++changeCount;
}

std::string Kpc::screenText() const
{
    std::lock_guard<std::mutex> g (lock);
    std::string s;
    for (auto& r : scr.text) { s.append (r.begin(), r.end()); s += '\n'; }
    return s;
}

void Kpc::put (char c)
{
    if (scr.cursorRow < 0 || scr.cursorRow >= rows) scr.cursorRow = 0;
    if (scr.cursorCol >= cols) scr.cursorCol = cols - 1;
    scr.text[(size_t) scr.cursorRow][(size_t) scr.cursorCol] = c;
    scr.attr[(size_t) scr.cursorRow][(size_t) scr.cursorCol] = curAttr;
    if (scr.cursorCol < cols - 1) ++scr.cursorCol;
    ++changeCount;
}

void Kpc::fromBoard (uint8_t b)
{
    std::lock_guard<std::mutex> g (lock);
    // respuesta de cortesia por cada byte (la placa la espera antes de mandar el siguiente)
    uint8_t reply = b == 0xE7 || b == 0x71 ? 0x00 : b;
    switch (expect)
    {
        case 1:   // posicion del cursor: fila en bits 7-4? (0x00-0x27 fila 1, 0x28-0x4F fila 2)
        {
            const int pos = b & 0x7F;
            scr.cursorRow = pos / cols;
            scr.cursorCol = pos % cols;
            expect = 0;
            break;
        }
        case 2: light[(size_t) (b & 0x3F)] = (uint8_t) ((b >> 6) & 3); expect = 0; ++changeCount; break;
        case 3: if (b == 0xFD) reply = 0xFF; expect = 0; break;
        case 4: curAttr = b; expect = 0; break;
        default:
            if (b >= 0x20 && b < 0x60) put ((char) b);          // caracteres (juego de la familia EPS)
            else if (b == 0x66)                                 // borrar pantalla y cursor al inicio
            {
                for (auto& r : scr.text) r.fill (' ');
                for (auto& r : scr.attr) r.fill (0);
                scr.cursorRow = scr.cursorCol = 0;
                ++changeCount;
            }
            else if (b == 0xE7 || b == 0x71) {}                 // sondeo del KPC (solo respuesta)
            else if (b == 0xFF) expect = 2;
            else if (b == 0xFB) expect = 3;
            else if (onUnknownByte) onUnknownByte (b);
            break;
    }
    out.push_back (reply);
    // eventos del panel en cola: van detras de la respuesta
    while (! pendingEvents.empty()) { out.push_back (pendingEvents.front()); pendingEvents.pop_front(); }
}

void Kpc::button (int code, bool down)
{
    std::lock_guard<std::mutex> g (lock);
    pendingEvents.push_back ((uint8_t) ((down ? 0x80 : 0x00) | (code & 0x7F)));
    pendingEvents.push_back (0x00);
}

void Kpc::key (int note, int velocity)
{
    std::lock_guard<std::mutex> g (lock);
    const int k = (note - 36) & 0x3F;   // teclado de 61 notas desde C2
    if (velocity > 0) { pendingEvents.push_back ((uint8_t) (0x80 | k)); pendingEvents.push_back ((uint8_t) (velocity > 127 ? 127 : velocity)); }
    else { pendingEvents.push_back ((uint8_t) k); pendingEvents.push_back (0x40); }
}

void Kpc::pressure (int note, int value)
{
    std::lock_guard<std::mutex> g (lock);
    pendingEvents.push_back ((uint8_t) (0x40 | ((note - 36) & 0x3F)));
    pendingEvents.push_back ((uint8_t) (value > 127 ? 127 : value));
}
}
