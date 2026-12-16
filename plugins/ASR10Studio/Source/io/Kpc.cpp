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

void Kpc::hostScreen (const std::string& text, int blinkFrom, int blinkTo)
{
    std::lock_guard<std::mutex> g (lock);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c)
        {
            const size_t i = (size_t) (r * cols + c);
            scr.text[(size_t) r][(size_t) c] = i < text.size() ? text[i] : ' ';
            scr.attr[(size_t) r][(size_t) c] = (c >= blinkFrom && c < blinkTo) ? 2 : 0;
        }
    scr.cursorOn = false;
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
    if (scr.cursorCol >= cols) return;   // fuera de la pantalla: el VFD lo descarta
    scr.text[(size_t) scr.cursorRow][(size_t) scr.cursorCol] = c;
    scr.attr[(size_t) scr.cursorRow][(size_t) scr.cursorCol] = curAttr;
    ++scr.cursorCol;
    ++changeCount;
}

void Kpc::fromBoard (uint8_t b)
{
    std::lock_guard<std::mutex> g (lock);
    // control de flujo del enlace: el KPC contesta 0xFF a cada byte ("listo para el siguiente");
    // el sistema no manda el byte siguiente de su cola hasta recibirlo
    int reply = 0xFF;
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
        case 2: expect = 0; break;
        case 3: if (b == 0xFD) reply = 0xFF; expect = 0; break;
        case 4: curAttr = b; expect = 0; break;
        case 6:   // 0x60 n: estilo de lo que sigue. 3 = el campo que se esta editando (subrayado), 0/1 = normal
            curAttr = (uint8_t) (b == 3 ? 2 : 0);
            expect = 0;
            break;
        case 7: expect = 0; break;   // argumento de 0x73 (cursor), sin efecto visible
        case 5:   // luz: 0x74 + banco * 3 + orden, luego el numero 0-15
        {
            // banco 0 (LED de instrumento/pista): orden 0 apagar, 1 encender, 2 parpadear
            // bancos 1 y 2 (indicadores de la pantalla): orden 0 encender, 1 apagar, 2 parpadear (asi los
            // usa el sistema: la rutina del ROM en F8A7DC recibe el estado ya en ese orden)
            const int bank = lightCmd / 3, cmd = lightCmd % 3;
            const int state = bank == 0 ? cmd : (cmd == 0 ? 1 : cmd == 1 ? 0 : 2);   // 0 apagada, 1 encendida, 2 parpadeo
            const int idx = bank * 16 + (b & 0x0F);
            if (idx < (int) light.size()) light[(size_t) idx] = (uint8_t) state;
            expect = 0; ++changeCount;
            if (onLight) onLight (idx, state);
            break;
        }
        default:
            if (b >= 0x20 && b < 0x60) put ((char) b);          // caracteres (juego de la familia EPS)
            else if (b == 0x66)                                 // borrar pantalla y cursor al inicio
            {
                for (auto& r : scr.text) r.fill (' ');
                for (auto& r : scr.attr) r.fill (0);
                scr.cursorRow = scr.cursorCol = 0;
                ++changeCount;
            }
            else if (b >= 0x74 && b <= 0x7C) { lightCmd = b - 0x74; expect = 5; }
            // edicion de campos (deducido del flujo del OS: al cambiar un valor manda 0x63 y el valor nuevo)
            else if (b == 0x60) expect = 6;                     // estilo del texto siguiente
            else if (b == 0x62) savedCol = scr.cursorCol;       // marcar el inicio del campo editable
            else if (b == 0x63) scr.cursorCol = savedCol;       // volver al campo para reescribir el valor
            else if (b < 0x16) scr.cursorCol = b;               // 0x00-0x15: llevar el cursor a esa columna
            else if (b == 0x67 || b == 0x72 || b == 0x73) {}    // cursor parpadeante encendido/apagado
            else if (b == 0xE7 || b == 0x71) {}                 // sondeo del KPC (solo respuesta)
            else if (b == 0xFF) expect = 2;
            else if (b == 0xFB) expect = 3;
            else if (onUnknownByte) onUnknownByte (b);
            break;
    }
    if (reply >= 0) out.push_back ((uint8_t) reply);
}

void Kpc::button (int code, bool down)
{
    std::lock_guard<std::mutex> g (lock);
    out.push_back ((uint8_t) ((down ? 0x80 : 0x00) | (code & 0x7F)));
    out.push_back (0x00);
}

void Kpc::key (int note, int velocity)
{
    std::lock_guard<std::mutex> g (lock);
    const int k = (note - 36) & 0x3F;   // teclado de 61 notas desde C2
    if (velocity > 0) { out.push_back ((uint8_t) (0x80 | k)); out.push_back ((uint8_t) (velocity > 127 ? 127 : velocity)); }
    else { out.push_back ((uint8_t) k); out.push_back (0x40); }
}

void Kpc::keyRaw (int code, int velocity)
{
    std::lock_guard<std::mutex> g (lock);
    if (velocity > 0) { out.push_back ((uint8_t) (0x80 | code)); out.push_back ((uint8_t) velocity); }
    else { out.push_back ((uint8_t) code); out.push_back (0x40); }
}

void Kpc::pressure (int note, int value)
{
    std::lock_guard<std::mutex> g (lock);
    out.push_back ((uint8_t) (0x40 | ((note - 36) & 0x3F)));
    out.push_back ((uint8_t) (value > 127 ? 127 : value));
}
}
