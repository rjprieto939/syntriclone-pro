#include "gui/Asr10Panel.h"

namespace asr10
{
using namespace juce;

namespace
{
    const Colour chassisTop (0xff2b2d31), chassisDark (0xff16171a), silk (0xffd9d4c7), silkDim (0xff8f8a80);
    const Colour vfdGlow (0xff7cf5e1), vfdBg (0xff06100f);
    constexpr int firstNote = 36, numKeys = 61;   // C2 .. C7

    bool isBlackKey (int n) { const int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }

    // matriz de 5x7 del VFD (juego ASCII 0x20-0x5F, columnas de bits; bit 0 = fila de arriba)
    const uint8_t font5x7[64][5] = {
        {0,0,0,0,0},{0,0,95,0,0},{0,7,0,7,0},{20,127,20,127,20},{36,42,127,42,18},{35,19,8,100,98},{54,73,85,34,80},{0,5,3,0,0},
        {0,28,34,65,0},{0,65,34,28,0},{20,8,62,8,20},{8,8,62,8,8},{0,80,48,0,0},{8,8,8,8,8},{0,96,96,0,0},{32,16,8,4,2},
        {62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},{24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},
        {54,73,73,73,54},{6,73,73,41,30},{0,54,54,0,0},{0,86,54,0,0},{8,20,34,65,0},{20,20,20,20,20},{0,65,34,20,8},{2,1,81,9,6},
        {50,73,121,65,62},{126,17,17,17,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},
        {127,8,8,8,127},{0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},{127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},
        {127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},{1,1,127,1,1},{63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},
        {99,20,8,20,99},{7,8,112,8,7},{97,81,73,69,67},{0,127,65,65,0},{2,4,8,16,32},{0,65,65,127,0},{4,2,1,2,4},{64,64,64,64,64} };
}

Asr10Panel::Asr10Panel (Asr10Host& h) : host (h)
{
    buildLayout();
    setOpaque (true);
    startTimerHz (30);
}

Asr10Panel::~Asr10Panel() = default;

void Asr10Panel::buildLayout()
{
    // Distribucion del panel original (de izquierda a derecha): disquetera, volumen, botones de modo y de
    // pagina, Data Entry, flechas y Enter/Cancel, pantalla con sus indicadores y los 8 botones de
    // instrumento/pista debajo, sampleo/efectos, medidores de entrada y transporte del secuenciador.
    buttons.clear();
    // codigos reales del enlace KPC (comprobados con el sistema operativo original: cada pulsacion
    // lleva a la pagina o al modo que indica la etiqueta)
    int code = 0;
    auto add = [&] (const String& label, const String& label2, const String& group, Rectangle<float> r, int red, int yellow = -1) {
        PanelButton b;
        b.label = label; b.label2 = label2; b.group = group; b.r = r; b.code = code; b.light = red; b.light2 = yellow;
        buttons.push_back (b);
    };
    driveArea = { 58, 64, 176, 150 };
    volumeArea = { 270, 70, 26, 170 };
    dataArea = { 700, 70, 26, 170 };
    vfdArea = { 822, 62, 330, 96 };
    meterArea = { 1196, 70, 40, 92 };
    logoArea = { 1350, 60, 220, 150 };

    const float bw = 50, bh = 20;
    // modos
    code = 0x1a; add ("LOAD", "(SELECT PRESET)", "MODE", { 330, 86, bw, bh }, -1);
    code = 0x06; add ("COMMAND", "(CREATE PRESET)", "MODE", { 330, 136, bw, bh }, -1);
    code = 0x05; add ("EDIT", "", "MODE", { 330, 186, bw, bh }, -1);
    // paginas: 4 arriba y el teclado numerico 1-0 en dos filas
    const char* top[] = { "INSTRUMENT", "SEQ \xe2\x80\xa2 SONG", "SYSTEM \xe2\x80\xa2 MIDI", "EFFECTS" };
    const int topCode[] = { 0x0f, 0x15, 0x1b, 0x09 };
    for (int i = 0; i < 4; ++i)
    {
        code = topCode[i];
        add (String (CharPointer_UTF8 (top[i])), "", "PAGES", { 410.0f + i * 70.0f, 86.0f, 56, bh }, -1);
    }
    const char* num[] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0" };
    const char* sub[] = { "ENV 1", "ENV 2", "ENV 3", "PITCH", "FILTER", "AMP", "LFO", "WAVE", "LAYER", "TRACK" };
    const int numCode[] = { 0x0d, 0x12, 0x13, 0x18, 0x19, 0x1e, 0x1f, 0x24, 0x25, 0x0c };
    for (int i = 0; i < 10; ++i)
    {
        code = numCode[i];
        add (num[i], sub[i], "PAGES", { 410.0f + (i % 5) * 56.0f, 136.0f + (i / 5) * 50.0f, 42, bh }, -1);
    }
    // data entry
    code = 0x0a; add (String (CharPointer_UTF8 ("\xe2\x96\xb2")), "", "DATA", { 750, 86, 40, bh }, -1);
    code = 0x0b; add (String (CharPointer_UTF8 ("\xe2\x96\xbc")), "", "DATA", { 750, 126, 40, bh }, -1);
    // flechas izquierda = 0x10 y derecha = 0x11 (comprobado con el cursor del nombre al guardar)
    code = 0x10; add (String (CharPointer_UTF8 ("\xe2\x97\x80")), "", "DATA", { 750, 186, 34, bh }, -1);
    code = 0x11; add (String (CharPointer_UTF8 ("\xe2\x96\xb6")), "", "DATA", { 790, 186, 34, bh }, -1);
    code = 0x23; add ("ENTER", "YES", "DATA", { 750, 236, 40, bh }, -1);
    code = 0x21; add ("CANCEL", "NO", "DATA", { 796, 236, 40, bh }, -1);
    // instrumento / pista 1-8 (LED rojo = cargado, amarillo = seleccionado). El modelo de teclado no tiene
    // los botones de pista de audio A/B (solo el rack)
    const int trackCode[] = { 0x02, 0x08, 0x0e, 0x14, 0x04, 0x22, 0x1c, 0x16 };
    for (int i = 0; i < 8; ++i)
    {
        code = trackCode[i];
        add (String (i + 1), "", String (CharPointer_UTF8 ("INSTRUMENT \xe2\x80\xa2 SEQUENCE TRACK")), { 855.0f + i * 34.0f, 214.0f, 26, 18 }, i, 8 + i);
    }
    // sampleo y efectos
    code = 0x20; add ("SAMPLE", "SOURCE SELECT", "", { 1196, 196, 56, bh }, -1);
    code = 0x07; add ("FX SELECT", "FX BYPASS", "", { 1264, 196, 56, bh }, -1);
    // transporte
    code = 0x17; add ("STOP", "CONTINUE", "SEQUENCER", { 1196, 256, 46, bh }, -1);
    code = 0x03; add ("RECORD", "", "SEQUENCER", { 1250, 256, 46, bh }, -1);
    code = 0x1d; add ("PLAY", "", "SEQUENCER", { 1304, 256, 46, bh }, -1);
    // interruptor POWER (en el original esta detras; aqui en el panel, junto al piloto)
    code = powerCode; add ("POWER", "ON / OFF", "", { 70, 250, 56, 22 }, -1);
    // patch select (junto a las ruedas)
    // Patch Select (pines PB10/PB11 del 68302) y Audio Track A/B (PB5/PB6): no pasan por el micro del panel
    code = patchCode;     add ("", "", "PATCH SELECT", { 92, 352, 40, 14 }, -1);
    code = patchCode + 1; add ("", "", "PATCH SELECT", { 150, 352, 40, 14 }, -1);
    code = audioCode;     add ("A", "", "AUDIO TRACK", { 1368, 256, 26, bh }, -1);
    code = audioCode + 1; add ("B", "", "AUDIO TRACK", { 1400, 256, 26, bh }, -1);
    renderChassis();
}

void Asr10Panel::resized()
{
    const float sx = (float) getWidth() / designW, sy = (float) getHeight() / designH;
    transform = jmin (sx, sy);
    offset = { ((float) getWidth() - designW * transform) * 0.5f, ((float) getHeight() - designH * transform) * 0.5f };
    renderChassis();
}

Point<float> Asr10Panel::toDesign (Point<float> p) const
{
    return { (p.x - offset.x) / transform, (p.y - offset.y) / transform };
}

void Asr10Panel::renderChassis()
{
    const auto* disp = Desktop::getInstance().getDisplays().getPrimaryDisplay();   // sin pantalla (pruebas) no hay
    const float scale = jmax (1.0f, transform * (disp != nullptr ? (float) disp->scale : 1.0f));
    const int w = roundToInt (designW * scale), h = roundToInt (designH * scale);
    if (w <= 0 || h <= 0) return;
    chassis = Image (Image::RGB, w, h, true);
    Graphics g (chassis);
    g.addTransform (AffineTransform::scale (scale));
    // cuerpo: plastico negro mate con textura fina
    g.setGradientFill (ColourGradient (chassisTop, 0, 0, chassisDark, 0, 340, false));
    g.fillRect (0, 0, designW, 340);
    Random rnd (7);
    for (int i = 0; i < 26000; ++i)
    {
        g.setColour (Colours::white.withAlpha (rnd.nextFloat() * 0.035f));
        g.fillRect ((float) rnd.nextInt (designW), (float) rnd.nextInt (330), 1.0f, 1.0f);
    }
    // bisel superior y canto delantero
    g.setColour (Colours::white.withAlpha (0.10f));
    g.drawHorizontalLine (2, 0, designW);
    g.setGradientFill (ColourGradient (Colour (0xff3a3c41), 0, 300, Colour (0xff101113), 0, 340, false));
    g.fillRect (0, 300, designW, 40);
    // laterales (tapas)
    for (float x : { 0.0f, (float) designW - 26.0f })
    {
        g.setGradientFill (ColourGradient (Colour (0xff222327), x, 0, Colour (0xff0c0c0e), x + 26, 0, false));
        g.fillRect (x, 0.0f, 26.0f, (float) designH);
    }
    // zona del teclado
    g.setColour (Colour (0xff0d0e10));
    g.fillRect (26, 340, designW - 52, designH - 340);
    // serigrafia de grupos
    g.setColour (silkDim);
    g.setFont (FontOptions (11.0f, Font::bold));
    std::map<String, Rectangle<float>> groups;
    for (auto& b : buttons)
    {
        auto it = groups.find (b.group);
        if (it == groups.end()) groups[b.group] = b.r; else it->second = it->second.getUnion (b.r);
    }
    for (auto& [name, r] : groups)
    {
        if (name.isEmpty() || name == "PATCH SELECT") continue;
        // lineas de serigrafia de cada grupo, como en el panel original (titulo centrado sobre una raya)
        auto box = r.expanded (8, 26);
        g.setColour (silkDim.withAlpha (0.7f));
        g.drawHorizontalLine (roundToInt (box.getY() + 6), box.getX(), box.getRight());
        g.setColour (silk);
        g.setFont (FontOptions (9.5f, Font::bold));
        const float tw = (float) GlyphArrangement::getStringWidthInt (FontOptions (9.5f, Font::bold), name) + 10.0f;
        g.setColour (chassisTop);
        g.fillRect (box.getCentreX() - tw * 0.5f, box.getY(), tw, 12.0f);
        g.setColour (silk);
        g.drawText (name, Rectangle<float> (box.getCentreX() - tw * 0.5f, box.getY(), tw, 12.0f), Justification::centred);
    }
    g.setColour (silk);
    g.setFont (FontOptions (11.0f, Font::bold));
    g.drawText ("VOLUME", volumeArea.translated (-12, volumeArea.getHeight() + 8).withSize (58, 14), Justification::centred);
    g.drawText ("DATA ENTRY", dataArea.translated (-22, dataArea.getHeight() + 8).withSize (78, 14), Justification::centred);
    // logotipo propio (letras doradas finas con raya, mismo lugar que el original; sin marcas ajenas)
    {
        const Colour gold (0xffd6b37a);
        g.setColour (gold);
        g.setFont (FontOptions (58.0f, Font::plain));
        const auto lr = logoArea.withHeight (90);
        g.drawText ("X S 1 0", lr, Justification::centred);
        g.drawHorizontalLine (roundToInt (lr.getCentreY() + 6), lr.getX() + 10, lr.getRight() - 10);
        g.setFont (FontOptions (12.5f, Font::italic));
        g.drawText ("Advanced Sampling Recorder", logoArea.withTrimmedTop (92).withHeight (18), Justification::centred);
        g.setColour (silkDim);
        g.setFont (FontOptions (9.0f));
        g.drawText ("XStudio  -  corre tus EPROM y tu sistema", logoArea.withTrimmedTop (114).withHeight (14), Justification::centred);
        // placa de modelo arriba a la derecha
        auto badge = Rectangle<float> (designW - 150, 22, 104, 22);
        g.setColour (Colour (0xffc9c6bf));
        g.fillRoundedRectangle (badge, 2.0f);
        g.setColour (Colour (0xff1a1a1c));
        g.setFont (FontOptions (13.0f, Font::bold));
        g.drawText ("xstudio", badge, Justification::centred);
    }
    // rotulos de los medidores de entrada
    g.setColour (silk);
    g.setFont (FontOptions (8.5f, Font::bold));
    g.drawText ("INPUT LEVEL", meterArea.withY (meterArea.getY() - 16).withHeight (12).expanded (14, 0), Justification::centred);
    g.drawText ("L", meterArea.withY (meterArea.getBottom() + 2).withWidth (16).withHeight (12), Justification::centred);
    g.drawText ("R", meterArea.withY (meterArea.getBottom() + 2).withX (meterArea.getRight() - 16).withWidth (16).withHeight (12), Justification::centred);
    g.drawText ("PEAK", meterArea.withY (meterArea.getY() - 2).withX (meterArea.getRight() + 4).withSize (30, 12), Justification::centredLeft);
    g.drawText ("SIGNAL", meterArea.withY (meterArea.getBottom() - 12).withX (meterArea.getRight() + 4).withSize (40, 12), Justification::centredLeft);
    // marco de la pantalla
    g.setColour (Colour (0xff050506));
    g.fillRoundedRectangle (vfdArea.expanded (12, 10), 6.0f);
    g.setColour (Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (vfdArea.expanded (12, 10), 6.0f, 1.0f);
    // ranuras de los deslizadores
    for (auto r : { volumeArea, dataArea })
    {
        g.setColour (Colour (0xff050505));
        g.fillRoundedRectangle (r.withSizeKeepingCentre (6, r.getHeight()), 3.0f);
        g.setColour (silkDim);
        for (int k = 0; k <= 10; ++k)
            g.drawHorizontalLine (roundToInt (r.getY() + r.getHeight() * k / 10.0f), r.getRight() + 3, r.getRight() + (k % 5 == 0 ? 11.0f : 7.0f));
    }
}

void Asr10Panel::paintVfd (Graphics& g, Rectangle<float> r)
{
    Graphics::ScopedSaveState st (g);
    g.addTransform (AffineTransform::translation (-vfdArea.getX(), -vfdArea.getY()).scaled (r.getWidth() / vfdArea.getWidth(), r.getHeight() / vfdArea.getHeight()).translated (r.getX(), r.getY()));
    drawVfd (g);
}

void Asr10Panel::drawVfd (Graphics& g)
{
    // pantalla fluorescente: zona de indicadores arriba (modo, pagina, estado del secuenciador, tipo de
    // archivo) y 22 caracteres de matriz de puntos abajo
    const auto scr = host.panel().screen();
    const auto lights = host.panel().lights();
    const bool powered = host.isPoweredOn();
    g.setColour (vfdBg);
    g.fillRect (vfdArea);
    auto top = vfdArea.withHeight (vfdArea.getHeight() * 0.38f).reduced (8, 4);
    auto bottom = vfdArea.withTrimmedTop (vfdArea.getHeight() * 0.38f).reduced (8, 4);
    // indicadores: se encienden con las ordenes de luz que manda el sistema (bancos 1 y 2 del KPC).
    // Numeros comprobados con el OS original: modo (LOAD/COMMAND/EDIT), pagina y estado del secuenciador.
    struct Ann { const char* t; int idx; float gapAfter; };
    static const Ann ann[] = {
        { "LOAD", 16 + 0x07, 2 }, { "COMMAND", 16 + 0x0d, 2 }, { "EDIT", 16 + 0x05, 9 },
        { "INST", 16 + 0x0e, 2 }, { "SEQ", 16 + 0x02, 2 }, { "SYSTEM", 16 + 0x0c, 2 }, { "FX", 32 + 0x05, 2 }, { "DISK", 16 + 0x0f, 0 },
    };
    static const Ann ann2[] = {
        { "ENV", 32 + 0x0f, 2 }, { "PITCH", 16 + 0x0a, 2 }, { "FILTER", 16 + 0x06, 2 }, { "AMP", 32 + 0x0d, 2 }, { "LFO", 16 + 0x09, 2 },
        { "WAVE", 16 + 0x08, 2 }, { "LAYER", 16 + 0x0b, 9 },
        { "STOP", 32 + 0x0b, 2 }, { "PLAY", 32 + 0x0c, 2 }, { "REC", 32 + 0x03, 2 }, { "CONT", 32 + 0x0e, 0 },
    };
    const FontOptions annFont (8.6f, Font::bold);
    auto drawRow = [&] (const Ann* list, int n, Rectangle<float> row) {
        float x = row.getX();
        for (int i = 0; i < n; ++i)
        {
            const String t (list[i].t);
            const float w = (float) GlyphArrangement::getStringWidthInt (annFont, t) + 6.0f;
            const uint8_t st = lights[(size_t) list[i].idx];
            const bool on = powered && (st == 1 || (st == 2 && blinkOn));
            g.setColour (on ? vfdGlow : vfdGlow.withAlpha (0.07f));
            g.setFont (annFont);
            g.drawText (t, Rectangle<float> (x, row.getY(), w, row.getHeight()), Justification::centredLeft);
            x += w + list[i].gapAfter;
        }
    };
    drawRow (ann, (int) std::size (ann), top.withHeight (top.getHeight() * 0.5f));
    drawRow (ann2, (int) std::size (ann2), top.withTrimmedTop (top.getHeight() * 0.5f));
    const int cols = Kpc::cols;
    const float cw = bottom.getWidth() / cols, ch = bottom.getHeight();
    const float dot = jmin (cw / 6.2f, ch / 7.6f);
    for (int c = 0; c < cols; ++c)
    {
        char chr = scr.text[0][(size_t) c];
        const bool blink = (scr.attr[0][(size_t) c] & 1) != 0;
        // el juego de caracteres del visor del ASR tiene las cifras con punto decimal en codigos propios:
        // ! = 0.  # = 1.  % = 2.  ( = 3.  ) = 4.  : = 5.  ; = 6.  [ = 7.  \ = 8.  ] = 9.
        bool dp = true;
        switch (chr)
        {
            case '!': chr = '0'; break;  case '#': chr = '1'; break;  case '%': chr = '2'; break;
            case '(': chr = '3'; break;  case ')': chr = '4'; break;  case ':': chr = '5'; break;
            case ';': chr = '6'; break;  case '[': chr = '7'; break;  case '\\': chr = '8'; break;
            case ']': chr = '9'; break;  default: dp = false; break;
        }
        const int idx = jlimit (0, 63, (int) (uint8_t) chr - 32);
        const float x0 = bottom.getX() + c * cw + (cw - dot * 5) * 0.5f, y0 = bottom.getY() + (ch - dot * 7) * 0.5f;
        for (int col = 0; col < 5; ++col)
            for (int row = 0; row < 7; ++row)
            {
                const bool on = powered && (! blink || blinkOn) && (font5x7[idx][col] >> row) & 1;
                const Rectangle<float> d (x0 + col * dot, y0 + row * dot, dot * 0.8f, dot * 0.8f);
                if (on)
                {
                    g.setColour (vfdGlow.withAlpha (0.22f));
                    g.fillRect (d.expanded (dot * 0.35f));
                    g.setColour (vfdGlow);
                }
                else g.setColour (vfdGlow.withAlpha (0.04f));
                g.fillRect (d);
            }
        if (dp && powered && (! blink || blinkOn))   // punto decimal abajo a la derecha
        {
            const Rectangle<float> d (x0 + 5.2f * dot, y0 + 6 * dot, dot * 0.8f, dot * 0.8f);
            g.setColour (vfdGlow.withAlpha (0.22f)); g.fillRect (d.expanded (dot * 0.35f));
            g.setColour (vfdGlow); g.fillRect (d);
        }
        const uint8_t at = scr.attr[0][(size_t) c];
        // subrayado: campo que se edita (2), cursor de edicion (4, parpadea) y opcion marcada (8, KEEP = OLD NEW)
        if (powered && ((at & 2) || (at & 8) || ((at & 4) && blinkOn)))
        {
            g.setColour (vfdGlow);
            g.fillRect (x0, y0 + dot * 7.4f, dot * 4.8f, dot * 0.7f);
        }
        if (scr.cursorOn && c == scr.cursorCol && blinkOn && powered)
        {
            g.setColour (vfdGlow);
            g.fillRect (x0, y0 + dot * 7.4f, dot * 4.8f, dot * 0.7f);
        }
    }
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.07f), vfdArea.getX(), vfdArea.getY(), Colours::transparentWhite, vfdArea.getX(), vfdArea.getCentreY(), false));
    g.fillRect (vfdArea);
}

void Asr10Panel::drawButton (Graphics& g, const PanelButton& b, uint8_t lightState)
{
    auto r = b.r;
    const bool down = b.down;
    g.setColour (Colours::black.withAlpha (0.65f));
    g.fillRoundedRectangle (r.translated (0, 2.0f).expanded (1.0f), 3.0f);
    auto body = down ? r.translated (0, 1.5f) : r;
    // goma gris clara como en el original
    g.setGradientFill (ColourGradient (Colour (down ? 0xff8a8b8e : 0xffa3a4a7), body.getX(), body.getY(), Colour (down ? 0xff6a6b6e : 0xff7b7c80), body.getX(), body.getBottom(), false));
    g.fillRoundedRectangle (body, 3.0f);
    g.setColour (Colours::white.withAlpha (hoverButton >= 0 && &buttons[(size_t) hoverButton] == &b ? 0.45f : 0.22f));
    g.drawHorizontalLine (roundToInt (body.getY() + 1), body.getX() + 3, body.getRight() - 3);
    auto drawLed = [&] (Rectangle<float> led, uint8_t st, Colour col) {
        const bool on = st == 1 || (st == 2 && blinkOn);
        if (on) { g.setColour (col.withAlpha (0.35f)); g.fillEllipse (led.expanded (4)); }
        g.setColour (on ? col : col.darker (2.6f));
        g.fillEllipse (led);
    };
    const auto lights = host.panel().lights();
    if (b.code == audioCode || b.code == audioCode + 1)
    {
        // Audio Track A/B: SOURCE MONITOR (rojo, PA11/PA12) y SELECTED (amarillo, PA5/PA6) del 68302
        const int t = b.code - audioCode;
        auto& mm = host.machine();
        drawLed ({ r.getCentreX() - 9, r.getY() - 12, 6, 6 }, mm.audioTrackLed (2 + t) ? 1 : 0, Colour (0xffff3a24));
        drawLed ({ r.getCentreX() + 3, r.getY() - 12, 6, 6 }, mm.audioTrackLed (t) ? 1 : 0, Colour (0xffffd23a));
    }
    else if (b.light >= 0 && b.light2 >= 0)
    {
        // botones de pista: LED rojo y amarillo encima del boton
        drawLed ({ r.getCentreX() - 9, r.getY() - 12, 6, 6 }, lights[(size_t) (b.light & 63)], Colour (0xffff3a24));
        drawLed ({ r.getCentreX() + 3, r.getY() - 12, 6, 6 }, lights[(size_t) (b.light2 & 63)], Colour (0xffffd23a));
    }
    else if (b.light >= 0)
        drawLed ({ r.getCentreX() - 3, r.getY() - 11, 6, 6 }, lightState, Colour (0xffff3a24));
    // serigrafia: rotulo encima del boton, secundario debajo
    g.setColour (silk);
    if (b.label.length() <= 2 && b.label2.isEmpty() && b.group != "PAGES")
    {
        g.setColour (Colour (0xff202124));
        g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (b.label, body, Justification::centred);
        if (b.group.contains ("TRACK")) { g.setColour (silk); }
        return;
    }
    if (b.group == "PAGES" && b.label.length() == 1)
    {
        g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (b.label, Rectangle<float> (r.getX(), r.getY() - 14, r.getWidth(), 12), Justification::centred);
        g.setFont (FontOptions (8.5f, Font::bold));
        g.drawText (b.label2, Rectangle<float> (r.getX() - 8, r.getBottom() + 2, r.getWidth() + 16, 11), Justification::centred);
        return;
    }
    g.setFont (FontOptions (8.8f, Font::bold));
    g.drawText (b.label, Rectangle<float> (r.getX() - 14, r.getY() - 13, r.getWidth() + 28, 11), Justification::centred);
    if (b.label2.isNotEmpty())
    {
        g.setFont (FontOptions (7.8f, Font::bold));
        g.setColour (silkDim);
        g.drawText (b.label2, Rectangle<float> (r.getX() - 14, r.getBottom() + 2, r.getWidth() + 28, 10), Justification::centred);
    }
}

void Asr10Panel::drawSlider (Graphics& g, Rectangle<float> r, float v, const String&)
{
    const float y = r.getBottom() - v * r.getHeight();
    auto cap = Rectangle<float> (r.getCentreX() - 16, y - 9, 32, 18);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (cap.translated (0, 3), 3.0f);
    g.setGradientFill (ColourGradient (Colour (0xff5a5d63), cap.getX(), cap.getY(), Colour (0xff1e1f22), cap.getX(), cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 3.0f);
    g.setColour (Colours::white.withAlpha (0.8f));
    g.fillRect (cap.withSizeKeepingCentre (cap.getWidth() - 6, 2.0f));
}

void Asr10Panel::drawWheel (Graphics& g, Rectangle<float> r, float v, bool spring, const String& label)
{
    g.setColour (Colour (0xff050506));
    g.fillRoundedRectangle (r.expanded (5), 5.0f);
    g.setGradientFill (ColourGradient (Colour (0xff2a2b2f), r.getX(), r.getY(), Colour (0xff0e0f11), r.getRight(), r.getY(), false));
    g.fillRoundedRectangle (r, 4.0f);
    // estrias
    const float pos = (v - 0.5f) * r.getHeight() * 0.8f;
    for (int i = -12; i <= 12; ++i)
    {
        const float y = r.getCentreY() + i * 7.0f - std::fmod (pos, 7.0f);
        if (y < r.getY() + 3 || y > r.getBottom() - 3) continue;
        const float shade = 1.0f - std::abs (y - r.getCentreY()) / (r.getHeight() * 0.5f);
        g.setColour (Colours::white.withAlpha (0.05f + 0.12f * shade));
        g.drawHorizontalLine ((int) y, r.getX() + 3, r.getRight() - 3);
    }
    const float my = jlimit (r.getY() + 4, r.getBottom() - 8, r.getBottom() - v * r.getHeight());
    g.setColour (Colours::white.withAlpha (0.65f));
    g.fillRect (r.getX() + 3, my, r.getWidth() - 6, 3.0f);
    g.setColour (silk);
    g.setFont (FontOptions (10.0f, Font::bold));
    g.drawText (label, r.translated (0, r.getHeight() + 6).withHeight (12).expanded (12, 0), Justification::centred);
    (void) spring;
}

Rectangle<float> Asr10Panel::keyRect (int note, bool& black) const
{
    black = isBlackKey (note);
    int whiteIndex = 0;
    for (int n = firstNote; n < note; ++n) if (! isBlackKey (n)) ++whiteIndex;
    const float ww = keysArea.getWidth() / 36.0f;
    if (! black) return { keysArea.getX() + whiteIndex * ww, keysArea.getY(), ww, keysArea.getHeight() };
    return { keysArea.getX() + whiteIndex * ww - ww * 0.32f, keysArea.getY(), ww * 0.64f, keysArea.getHeight() * 0.62f };
}

int Asr10Panel::keyAt (Point<float> p, float* velocity) const
{
    if (! keysArea.contains (p)) return -1;
    for (int pass = 0; pass < 2; ++pass)
        for (int n = firstNote; n < firstNote + numKeys; ++n)
        {
            bool black;
            auto r = keyRect (n, black);
            if (black != (pass == 0)) continue;
            if (r.contains (p))
            {
                if (velocity) *velocity = jlimit (0.08f, 1.0f, (p.y - r.getY()) / r.getHeight() * 1.15f);
                return n;
            }
        }
    return -1;
}

void Asr10Panel::drawKeyboard (Graphics& g)
{
    for (int pass = 0; pass < 2; ++pass)
        for (int n = firstNote; n < firstNote + numKeys; ++n)
        {
            bool black;
            auto r = keyRect (n, black);
            if (black != (pass == 1)) continue;
            const bool midi = host.midiKeyHeld (n);   // pulsada en el controlador MIDI: se marca en ambar
            const bool down = keyVel[(size_t) n] > 0 || extKeys[(size_t) n] || midi;
            if (! black)
            {
                g.setGradientFill (ColourGradient (Colour (down ? 0xffd8d4cb : 0xfff4f1ea), r.getX(), r.getY(), Colour (down ? 0xffc2bdb2 : 0xffe1ddd3), r.getX(), r.getBottom(), false));
                g.fillRect (r.reduced (0.8f, 0).withTrimmedTop (down ? 2.0f : 0.0f));
                g.setColour (Colour (0xff8a857c));
                g.drawRect (r.reduced (0.4f, 0), 0.8f);
                if (midi) { g.setColour (Colour (0xffffa040).withAlpha (0.55f)); g.fillRect (r.reduced (1.5f, 0).withTrimmedTop (r.getHeight() * 0.55f)); }
            }
            else
            {
                g.setColour (Colours::black.withAlpha (0.45f));
                g.fillRect (r.translated (2.0f, 2.0f));
                g.setGradientFill (ColourGradient (Colour (down ? 0xff2d2e32 : 0xff17181b), r.getX(), r.getY(), Colour (0xff050506), r.getX(), r.getBottom(), false));
                g.fillRoundedRectangle (r, 2.0f);
                g.setColour (Colours::white.withAlpha (0.12f));
                g.drawLine (r.getX() + 3, r.getY() + 2, r.getX() + 3, r.getBottom() - 6, 1.0f);
                if (midi) { g.setColour (Colour (0xffffa040).withAlpha (0.75f)); g.fillRoundedRectangle (r.reduced (1.5f).withTrimmedTop (r.getHeight() * 0.5f), 1.5f); }
            }
        }
    // fieltro rojo sobre las teclas
    g.setColour (Colour (0xff5a1010));
    g.fillRect (keysArea.getX(), keysArea.getY() - 4, keysArea.getWidth(), 4.0f);
}

void Asr10Panel::drawDrive (Graphics& g)
{
    auto r = driveArea;
    g.setColour (Colour (0xff09090a));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    auto slot = Rectangle<float> (r.getX() + 14, r.getCentreY() - 6, r.getWidth() - 28, 10);
    g.setColour (Colour (0xff000000));
    g.fillRoundedRectangle (slot, 2.0f);
    g.setColour (Colours::white.withAlpha (0.10f));
    g.drawLine (slot.getX(), slot.getBottom() + 1, slot.getRight(), slot.getBottom() + 1);
    const bool busy = host.driveActive();
    if (busy) { g.setColour (Colour (0xff40ff60).withAlpha (0.35f)); g.fillEllipse (r.getX() + 12, r.getBottom() - 26, 15, 15); }
    g.setColour (busy ? Colour (0xff50ff70) : Colour (0xff1a4a22));
    g.fillEllipse (r.getX() + 16, r.getBottom() - 22, 7, 7);
    if (host.diskName().isNotEmpty())
    {
        g.setColour (Colour (0xff2a3a8a));   // disquete dentro (se ve el borde)
        g.fillRect (slot.reduced (6, 3));
    }
    g.setColour (Colour (0xff35373c));
    g.fillRoundedRectangle (r.getRight() - 44, r.getBottom() - 26, 28, 12, 3.0f);
    g.setColour (silkDim);
    g.setFont (FontOptions (10.0f, Font::bold));
    g.drawText ("3.5\" DISK", r.withTrimmedTop (6).withHeight (14), Justification::centred);
}

void Asr10Panel::paint (Graphics& g)
{
    g.fillAll (Colours::black);
    g.saveState();
    g.addTransform (AffineTransform::scale (transform).translated (offset));
    if (chassis.isValid())
        g.drawImage (chassis, Rectangle<float> (0, 0, designW, designH));
    pitchWheel = { 92, 386, 40, 138 };
    modWheel = { 150, 386, 40, 138 };
    keysArea = { 214, 352, (float) designW - 214 - 30, (float) designH - 352 - 8 };
    drawDrive (g);
    drawVfd (g);
    const auto lights = host.panel().lights();
    for (auto& b : buttons) drawButton (g, b, b.light >= 0 ? lights[(size_t) (b.light & 63)] : 0);
    // medidores de entrada (verde SIGNAL / rojo PEAK): en el ASR-10 los maneja la placa analogica directamente
    // con el nivel que entra al conversor, no el sistema; aqui salen del nivel de la entrada de sampleo
    const float inPk = host.machine().inputPeak();
    for (int ch = 0; ch < 2; ++ch)
    {
        const float x = meterArea.getX() + ch * 24.0f;
        const uint8_t sig = inPk > 0.01f ? 1 : 0, pk = inPk > 0.89f ? 1 : 0;
        auto led = [&] (float y, uint8_t st, Colour c) {
            const bool on = st == 1 || (st == 2 && blinkOn);
            if (on) { g.setColour (c.withAlpha (0.35f)); g.fillEllipse (x - 3, y - 3, 14, 14); }
            g.setColour (on ? c : c.darker (2.6f));
            g.fillEllipse (x, y, 8, 8);
        };
        led (meterArea.getY() + 2, pk, Colour (0xffff3a24));
        led (meterArea.getBottom() - 10, sig, Colour (0xff40e060));
    }
    drawSlider (g, volumeArea, volume, "VOLUME");
    drawSlider (g, dataArea, data, "DATA ENTRY");
    drawWheel (g, pitchWheel, pitch, true, "PITCH");
    drawWheel (g, modWheel, mod, false, "MOD");
    drawKeyboard (g);
    // piloto de encendido
    const bool on = host.isPoweredOn();
    for (auto pos : { Point<float> (40, 60), Point<float> (54, 256) })   // piloto de la disquetera y el del POWER
    {
        g.setColour (on ? Colour (0xff40ff60) : Colour (0xff103018));
        g.fillEllipse (pos.x, pos.y, 9, 9);
        if (on) { g.setColour (Colour (0xff40ff60).withAlpha (0.3f)); g.fillEllipse (pos.x - 5, pos.y - 5, 19, 19); }
    }
    if (! host.roms().complete())
    {
        g.setColour (Colour (0xffd6b37a));
        g.setFont (FontOptions (11.0f));
        g.drawText ("Sin EPROM: elige la carpeta arriba", vfdArea.reduced (8), Justification::centred);
    }
    g.restoreState();
}

// ============================================================================
void Asr10Panel::mouseDown (const MouseEvent& e)
{
    const auto p = toDesign (e.position);
    for (size_t i = 0; i < buttons.size(); ++i)
        if (buttons[i].r.expanded (2).contains (p))
        {
            if (buttons[i].code == powerCode)
            {
                if (recLatch >= 0) releaseRecLatch();
                host.togglePower();
                repaint();
                return;
            }
            if (recLatch >= 0 && (int) i == recLatch)   // segundo clic en RECORD: soltarlo
            {
                releaseRecLatch();
                return;
            }
            if (recLatch >= 0) recLatchUntil = 0;       // se suelta al levantar este boton (RECORD + PLAY)
            buttons[i].down = true;
            if (buttons[i].code >= patchCode && buttons[i].code <= audioCode + 1)
            {
                if (buttons[i].code < audioCode) host.patchSelect (buttons[i].code - patchCode, true);
                else host.audioTrackButton (buttons[i].code - audioCode, true);
                dragTarget = 100 + (int) i;
                repaint();
                return;
            }
            dragTarget = 100 + (int) i;
            host.button (buttons[i].code, true);
            repaint();
            return;
        }
    auto in = [&] (Rectangle<float> r) { return r.expanded (12, 10).contains (p); };
    if (in (volumeArea)) { dragTarget = 0; mouseDrag (e); return; }
    if (in (dataArea)) { dragTarget = 1; mouseDrag (e); return; }
    if (in (pitchWheel)) { dragTarget = 2; mouseDrag (e); return; }
    if (in (modWheel)) { dragTarget = 3; mouseDrag (e); return; }
    float vel = 0.7f;
    const int k = keyAt (p, &vel);
    if (k >= 0)
    {
        heldKey = k;
        dragTarget = 10;
        keyVel[(size_t) k] = jlimit (1, 127, roundToInt (vel * 127.0f));
        host.key (k, keyVel[(size_t) k]);
        if (onLocalNote) onLocalNote (k, keyVel[(size_t) k]);
        repaint();
    }
}

void Asr10Panel::mouseDrag (const MouseEvent& e)
{
    const auto p = toDesign (e.position);
    auto valueIn = [&] (Rectangle<float> r) { return jlimit (0.0f, 1.0f, (r.getBottom() - p.y) / r.getHeight()); };
    switch (dragTarget)
    {
        case 0: volume = valueIn (volumeArea); sendAnalog(); break;
        case 1: data = valueIn (dataArea); sendAnalog(); break;
        case 2: pitch = valueIn (pitchWheel); sendAnalog(); break;
        case 3: mod = valueIn (modWheel); sendAnalog(); break;
        case 10:
        {
            // arrastre vertical sobre la tecla = presion polifonica; lateral = glissando
            float vel = 0.7f;
            const int k = keyAt (p, &vel);
            if (k >= 0 && k != heldKey)
            {
                if (heldKey >= 0) { keyVel[(size_t) heldKey] = 0; host.key (heldKey, 0); if (onLocalNote) onLocalNote (heldKey, 0); }
                heldKey = k;
                keyVel[(size_t) k] = jlimit (1, 127, roundToInt (vel * 127.0f));
                host.key (k, keyVel[(size_t) k]);
                if (onLocalNote) onLocalNote (k, keyVel[(size_t) k]);
            }
            else if (heldKey >= 0)
                host.panel().pressure (heldKey, jlimit (0, 127, roundToInt (jmax (0.0f, e.getDistanceFromDragStartY() / 60.0f) * 127.0f)));
            break;
        }
        default: return;
    }
    repaint();
}

void Asr10Panel::mouseUp (const MouseEvent&)
{
    if (dragTarget >= 100)
    {
        auto& b = buttons[(size_t) (dragTarget - 100)];
        if (b.code >= patchCode && b.code <= audioCode + 1)
        {
            b.down = false;
            if (b.code < audioCode) host.patchSelect (b.code - patchCode, false);
            else host.audioTrackButton (b.code - audioCode, false);
        }
        else if (b.code == 0x03 && recLatch < 0)
        {
            // En el ASR-10 se graba MANTENIENDO RECORD y pulsando PLAY. Con un raton no se pueden mantener
            // dos botones, asi que RECORD queda pulsado hasta 3 s (o hasta el siguiente boton, que se toca
            // con RECORD aun abajo, como en la maquina) y entonces se suelta.
            recLatch = dragTarget - 100;
            recLatchUntil = Time::getMillisecondCounter() + 3000;
        }
        else
        {
            b.down = false;
            host.button (b.code, false);
            if (recLatch >= 0 && recLatchUntil == 0) releaseRecLatch();
        }
    }
    if (dragTarget == 10 && heldKey >= 0)
    {
        keyVel[(size_t) heldKey] = 0;
        host.key (heldKey, 0);
        if (onLocalNote) onLocalNote (heldKey, 0);
        heldKey = -1;
    }
    if (dragTarget == 2) { pitch = 0.5f; sendAnalog(); }   // la rueda de pitch vuelve al centro
    dragTarget = -1;
    repaint();
}

void Asr10Panel::sendAnalog()
{
    // deslizadores y ruedas -> entradas analogicas que el sistema lee por el A/D del OTTO (10 bits alineados a la izquierda)
    auto& a = host.machine().analog;
    // canales (como los lee el OS): 0 pitch, 2 modulacion, 3 volumen, 5 Data Entry; 7 es la referencia (800):
    // el volumen va de 0 a 1000 y el Data Entry llega al tope de su escala hacia 0,85 x referencia; nunca lee
    // 0 exacto (el OS tomaria un 0 como el deslizador moviendose y bloquearia las flechas)
    auto raw = [] (float v, float lo, float hi) { return (uint16_t) (jlimit (0, 1023, roundToInt (lo + jlimit (0.0f, 1.0f, v) * (hi - lo))) << 6); };
    a[0] = raw (pitch, 0, 1023);
    a[2] = raw (mod, 0, 1023);
    a[3] = raw (volume, 0, 1000);
    a[5] = raw (data, 8, 720);
}

void Asr10Panel::mouseMove (const MouseEvent& e)
{
    const auto p = toDesign (e.position);
    int h = -1;
    for (size_t i = 0; i < buttons.size(); ++i)
        if (buttons[i].r.expanded (2).contains (p)) h = (int) i;
    if (h != hoverButton) { hoverButton = h; repaint(); }
    setMouseCursor (h >= 0 || keyAt (p, nullptr) >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}

void Asr10Panel::mouseExit (const MouseEvent&)
{
    if (hoverButton >= 0) { hoverButton = -1; repaint(); }
}

void Asr10Panel::noteFromMidi (int note, int velocity)
{
    if (isPositiveAndBelow (note, 128)) extKeys[(size_t) note] = velocity > 0;
    if (note >= firstNote && note < firstNote + numKeys) host.key (note, velocity);
}

void Asr10Panel::releaseRecLatch()
{
    if (recLatch < 0) return;
    auto& r = buttons[(size_t) recLatch];
    r.down = false;
    host.button (r.code, false);
    recLatch = -1;
    repaint();
}

void Asr10Panel::timerCallback()
{
    if (recLatch >= 0 && recLatchUntil != 0 && Time::getMillisecondCounter() > recLatchUntil) releaseRecLatch();
    if (++blinkCount >= 12) { blinkCount = 0; blinkOn = ! blinkOn; repaint(); return; }
    const auto c = host.panel().changes();
    const bool busy = host.driveActive();
    const bool pw = host.isPoweredOn();
    // luces de las Audio Tracks (puerto A del 68302, no pasan por el panel)
    int at = 0;
    for (int k = 0; k < 4; ++k) if (host.machine().audioTrackLed (k)) at |= 1 << k;
    // perillas del controlador asignadas al DATA ENTRY y al VOLUME
    {
        bool moved = false;
        if (const float v = host.takeKnobValue (Asr10Host::knobDataEntry); v >= 0.0f) { data = v; moved = true; }
        if (const float v = host.takeKnobValue (Asr10Host::knobVolume); v >= 0.0f)    { volume = v; moved = true; }
        if (moved) { sendAnalog(); repaint(); }
    }
    const auto mk = host.midiKeysVersion();
    if (mk != lastMidiKeysVersion) { lastMidiKeysVersion = mk; repaint (keysArea.toNearestInt().expanded (4)); }
    if (c != lastChanges || busy != lastBusy || pw != lastPower || at != lastAudioLeds) { lastChanges = c; lastBusy = busy; lastPower = pw; lastAudioLeds = at; repaint(); }
}
}
