#include "plugin/Xs50Editor.h"
#include "plugin/Xs50Photo.h"

#if JucePlugin_Build_Standalone && ! defined (XS50_EMBEDDED)
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

using namespace xs50;

namespace
{
    const juce::Colour kBody (0xff26272a), kBodyLo (0xff1a1b1d), kInk (0xffd9dbe0), kBlue (0xff6f9ad6), kLed (0xffff3b2f), kLcd (0xff9fd28a);
    constexpr int kFirstKey = 36, kLastKey = 96;   // 61 teclas C2-C7
    bool isBlack (int k) { const int n = k % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }
    juce::Font mono (float h) { return juce::Font (juce::FontOptions (h, juce::Font::bold)).withTypefaceStyle ("Bold"); }
    juce::Font label (float h, bool bold = true) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }
}

Xs50Editor::Xs50Editor (Xs50Processor& p) : juce::AudioProcessorEditor (p), proc (p)
{
    buildButtons();
    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (800, (int) (800 * kH / kW), 3200, (int) (3200 * kH / kW));
    getConstrainer()->setFixedAspectRatio (kW / kH);
    {
        float w = kW * 0.9f;
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            w = juce::jlimit (900.0f, kW * 1.6f, (float) d->userArea.getWidth() * 0.92f);
        setSize ((int) w, (int) (w * kH / kW));
    }
   #if JucePlugin_Build_Standalone && ! defined (XS50_EMBEDDED)
    // version independiente: todas las entradas MIDI encendidas (MPK mini, etc.)
    juce::MessageManager::callAsync ([]
    {
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            for (const auto& d : juce::MidiInput::getAvailableDevices())
                if (! holder->deviceManager.isMidiInputDeviceEnabled (d.identifier))
                    holder->deviceManager.setMidiInputDeviceEnabled (d.identifier, true);
    });
   #endif
    startTimerHz (30);
}

Xs50Editor::~Xs50Editor() { proc.keyboard.allNotesOff (1); }

juce::Rectangle<float> Xs50Editor::S (juce::Rectangle<float> r) const
{
    const float s = sc();
    return { r.getX() * s, r.getY() * s, r.getWidth() * s, r.getHeight() * s };
}

//==============================================================================
void Xs50Editor::buildButtons()
{
    buttons.clear();
    for (int i = 0; i < 8; ++i)
    {
        buttons.push_back ({ { 962.0f + i * 30.0f, 86, 24, 20 }, juce::String (i + 1), {}, 1 + i });
        buttons.push_back ({ { 962.0f + i * 30.0f, 150, 24, 20 }, juce::String (i + 1), {}, 11 + i });
    }
    const char* edit[3][4] = { { "U-P1", "U-P2", "UPPER", "PATCH" }, { "L-P1", "L-P2", "LOWER", "NAME" }, { "WRITE", "COMPARE", "EXIT", "INIT" } };
    const int ids[3][4] = { { 20, 21, 22, 26 }, { 23, 24, 25, 42 }, { 40, 41, 43, 46 } };
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c)
            buttons.push_back ({ { 1250.0f + c * 84.0f, 70.0f + r * 46.0f, 66, 22 }, edit[r][c], {}, ids[r][c] });
    const char* nav[6] = { "<", ">", "PAGE -", "PAGE +", "DEC", "INC" };
    for (int i = 0; i < 6; ++i)
        buttons.push_back ({ { 432.0f + i * 84.0f, 164, 62, 22 }, nav[i], {}, 30 + i });
    // izquierda del teclado
    buttons.push_back ({ { 26, 552, 58, 22 }, "PORTA", {}, 44 });
    buttons.push_back ({ { 96, 552, 58, 22 }, "CHASE", {}, 45 });
    // silencio de parciales
    const char* mute[4] = { "U1", "U2", "L1", "L2" };
    for (int i = 0; i < 4; ++i)
        buttons.push_back ({ { 1250.0f + i * 42.0f, 222, 34, 18 }, mute[i], {}, 50 + i });
}

int Xs50Editor::blockOf (int t) const
{
    static const int b[7] = { UP1, UP2, UCOM, LP1, LP2, LCOM, PATCH };
    return b[juce::jlimit (0, 6, t)];
}

const std::vector<Xs50Editor::Page>& Xs50Editor::pagesFor (int t) const
{
    static const std::vector<Page> partial = {
        { "WG PITCH", { { "Cors", pp::coarse }, { "Fine", pp::fine }, { "KF", pp::pitchKF }, { "LFO", pp::lfoMode }, { "ENV", pp::penvMode } } },
        { "WG FORM", { { "Bend", pp::bendMode }, { "Wave", pp::waveform }, { "PCM", pp::pcmWave }, { "PW", pp::pw }, { "Velo", pp::pwVelo } } },
        { "WG PW MOD", { { "Aftr", pp::pwAfter }, { "LFO", pp::pwLfoSel }, { "LFOD", pp::pwLfoDepth } } },
        { "TVF", { { "Freq", pp::tvfFreq }, { "Reso", pp::tvfReso }, { "KF", pp::tvfKF }, { "BP", pp::tvfBiasPoint }, { "Blvl", pp::tvfBiasLevel } } },
        { "TVF ENV", { { "Dpth", pp::tvfEnvDepth }, { "Velo", pp::tvfEnvVelo }, { "DKF", pp::tvfEnvDepthKF }, { "TKF", pp::tvfEnvTimeKF } } },
        { "TVF ENV T", { { "T1", pp::tvfT1 }, { "T2", pp::tvfT2 }, { "T3", pp::tvfT3 }, { "T4", pp::tvfT4 }, { "T5", pp::tvfT5 } } },
        { "TVF ENV L", { { "L1", pp::tvfL1 }, { "L2", pp::tvfL2 }, { "L3", pp::tvfL3 }, { "SusL", pp::tvfSus }, { "EndL", pp::tvfEnd } } },
        { "TVF MOD", { { "LFO", pp::tvfLfoSel }, { "LFOD", pp::tvfLfoDepth }, { "Aftr", pp::tvfAfter } } },
        { "TVA", { { "Levl", pp::tvaLevel }, { "Velo", pp::tvaVelo }, { "BP", pp::tvaBiasPoint }, { "Blvl", pp::tvaBiasLevel } } },
        { "TVA ENV T", { { "T1", pp::tvaT1 }, { "T2", pp::tvaT2 }, { "T3", pp::tvaT3 }, { "T4", pp::tvaT4 }, { "T5", pp::tvaT5 } } },
        { "TVA ENV L", { { "L1", pp::tvaL1 }, { "L2", pp::tvaL2 }, { "L3", pp::tvaL3 }, { "SusL", pp::tvaSus }, { "EndL", pp::tvaEnd } } },
        { "TVA ENV", { { "Velo", pp::tvaVeloFollow }, { "TKF", pp::tvaTimeKF } } },
        { "TVA MOD", { { "LFO", pp::tvaLfoSel }, { "LFOD", pp::tvaLfoDepth }, { "Aftr", pp::tvaAfter } } } };
    static const std::vector<Page> common = {
        { "STRUCTURE", { { "Str", tc::structure }, { "Bal", tc::partialBalance }, { "Mute", tc::partialMute } } },
        { "P-ENV", { { "Velo", tc::penvVelo }, { "TKF", tc::penvTimeKF } } },
        { "P-ENV T", { { "T1", tc::penvT1 }, { "T2", tc::penvT2 }, { "T3", tc::penvT3 }, { "T4", tc::penvT4 } } },
        { "P-ENV L", { { "L0", tc::penvL0 }, { "L1", tc::penvL1 }, { "L2", tc::penvL2 }, { "SusL", tc::penvSus }, { "EndL", tc::penvEnd } } },
        { "PITCH MOD", { { "LFO", tc::pitchLfoDepth }, { "Levr", tc::leverMod }, { "Aftr", tc::afterMod } } },
        { "LFO-1", { { "Wave", tc::lfo1Wave }, { "Rate", tc::lfo1Rate }, { "Dely", tc::lfo1Delay }, { "Sync", tc::lfo1Sync } } },
        { "LFO-2", { { "Wave", tc::lfo2Wave }, { "Rate", tc::lfo2Rate }, { "Dely", tc::lfo2Delay }, { "Sync", tc::lfo2Sync } } },
        { "LFO-3", { { "Wave", tc::lfo3Wave }, { "Rate", tc::lfo3Rate }, { "Dely", tc::lfo3Delay }, { "Sync", tc::lfo3Sync } } },
        { "EQ", { { "Lf", tc::eqLowFreq }, { "Lg", tc::eqLowGain }, { "Hf", tc::eqHighFreq }, { "HQ", tc::eqHighQ }, { "Hg", tc::eqHighGain } } },
        { "CHORUS", { { "Type", tc::chorusType }, { "Rate", tc::chorusRate }, { "Dpth", tc::chorusDepth }, { "Bal", tc::chorusBalance } } } };
    static const std::vector<Page> patch = {
        { "KEY MODE", { { "Mode", pc::keyMode }, { "Splt", pc::splitPoint }, { "Bend", pc::benderRange }, { "Aftr", pc::afterBend } } },
        { "TONE", { { "U-Sh", pc::uKeyShift }, { "U-Fn", pc::uFine }, { "L-Sh", pc::lKeyShift }, { "L-Fn", pc::lFine }, { "Bal", pc::toneBalance } } },
        { "PORTA/HOLD", { { "PMod", pc::portaMode }, { "PTim", pc::portaTime }, { "Hold", pc::holdMode } } },
        { "OUTPUT", { { "Mode", pc::outputMode }, { "RTyp", pc::reverbType }, { "RBal", pc::reverbBalance }, { "Vol", pc::totalVolume } } },
        { "CHASE", { { "Mode", pc::chaseMode }, { "Levl", pc::chaseLevel }, { "Time", pc::chaseTime } } } };
    const int k = kindOf (t);
    return k == 0 ? partial : k == 1 ? common : patch;
}

void Xs50Editor::changeValue (int delta)
{
    if (! editing) return;
    const auto& pg = pagesFor (target)[(size_t) page[kindOf (target)]];
    cursor = juce::jlimit (0, (int) pg.params.size() - 1, cursor);
    const int b = blockOf (target), off = pg.params[(size_t) cursor].offset;
    proc.setParam (b, off, proc.editPatch().get (b, off) + delta);
    repaint();
}

void Xs50Editor::setValue01 (float v01)
{
    if (! editing) return;
    const auto& pg = pagesFor (target)[(size_t) page[kindOf (target)]];
    cursor = juce::jlimit (0, (int) pg.params.size() - 1, cursor);
    const int b = blockOf (target), off = pg.params[(size_t) cursor].offset;
    proc.setParam (b, off, juce::roundToInt (juce::jlimit (0.0f, 1.0f, v01) * (float) paramMax (b, off)));
    repaint();
}

// numeros del panel: el valor entero del parametro bajo el cursor
void Xs50Editor::typeDigit (int d)
{
    if (! editing) return;
    const auto now = juce::Time::getMillisecondCounter();
    typed = typed >= 0 && now - typedAt < 1500 ? juce::jmin (999, typed * 10 + d) : d;
    typedAt = now;
    const auto& pg = pagesFor (target)[(size_t) page[kindOf (target)]];
    cursor = juce::jlimit (0, (int) pg.params.size() - 1, cursor);
    const int b = blockOf (target), off = pg.params[(size_t) cursor].offset;
    proc.setParam (b, off, juce::jlimit (0, paramMax (b, off), typed));
}
void Xs50Editor::toneBalance (float x, float y)
{
    proc.setParam (PATCH, pc::toneBalance, juce::roundToInt (x * 100.0f));
    proc.setParam (UCOM, tc::partialBalance, juce::roundToInt (y * 100.0f));
    proc.setParam (LCOM, tc::partialBalance, juce::roundToInt (y * 100.0f));
}

void Xs50Editor::press (int id)
{
    if (id >= 1 && id <= 8) { pendingBank = id - 1; bankBlink = juce::Time::getMillisecondCounter(); repaint(); return; }
    if (id >= 11 && id <= 18)
    {
        const int bank = pendingBank >= 0 ? pendingBank : proc.patchNumber() / 8;
        proc.selectPatch (bank * 8 + (id - 11));
        pendingBank = -1;
        editing = false;
        repaint();
        return;
    }
    if (id >= 20 && id <= 26)
    {
        const int t = id - 20;
        if (editing && target == t)
        {
            // pulsar otra vez: siguiente pagina
            auto& pg = page[kindOf (t)];
            pg = (pg + 1) % (int) pagesFor (t).size();
            cursor = 0;
        }
        else { editing = true; target = t; cursor = 0; }
        repaint();
        return;
    }
    switch (id)
    {
        case 30: if (editing) cursor = juce::jmax (0, cursor - 1); break;
        case 31: if (editing) cursor = juce::jmin ((int) pagesFor (target)[(size_t) page[kindOf (target)]].params.size() - 1, cursor + 1); break;
        case 32: if (editing) { auto& pg = page[kindOf (target)]; pg = (pg + (int) pagesFor (target).size() - 1) % (int) pagesFor (target).size(); cursor = 0; } break;
        case 33: if (editing) { auto& pg = page[kindOf (target)]; pg = (pg + 1) % (int) pagesFor (target).size(); cursor = 0; } break;
        case 34: changeValue (-1); break;
        case 35: changeValue (+1); break;
        case 43: editing = false; proc.compare (false); break;
        case 41: proc.compare (! proc.comparing()); showMessage (proc.comparing() ? "COMPARE: escuchas el patch guardado" : "COMPARE: escuchas tu edicion"); break;
        case 44: proc.portamento = ! proc.portamento.load(); break;
        case 45: proc.chase = ! proc.chase.load(); break;
        case 46:
        {
            juce::PopupMenu m;
            m.addItem ("Copiar el tono superior al inferior", [this] { auto p = proc.editPatch(); for (int k = 0; k < 64; ++k) { p.at (LP1, k) = p.get (UP1, k); p.at (LP2, k) = p.get (UP2, k); p.at (LCOM, k) = p.get (UCOM, k); } proc.setWholePatch (p); showMessage ("Tono superior copiado al inferior"); });
            m.addItem ("Copiar el tono inferior al superior", [this] { auto p = proc.editPatch(); for (int k = 0; k < 64; ++k) { p.at (UP1, k) = p.get (LP1, k); p.at (UP2, k) = p.get (LP2, k); p.at (UCOM, k) = p.get (LCOM, k); } proc.setWholePatch (p); showMessage ("Tono inferior copiado al superior"); });
            m.addItem ("Volver al patch guardado", [this] { proc.selectPatch (proc.patchNumber()); showMessage ("Edicion descartada"); });
            m.addSeparator();
            m.addItem ("Banco propio del XS-50 (borra la memoria)", [this] { proc.resetBank(); showMessage ("Banco propio del XS-50 cargado"); });
            m.showMenuAsync (juce::PopupMenu::Options());
            break;
        }
        case 40:
        {
            juce::PopupMenu m;
            m.addSectionHeader ("Guardar la edicion en la memoria (WRITE)");
            for (int b = 0; b < 8; ++b)
            {
                juce::PopupMenu sub;
                for (int n = 0; n < 8; ++n)
                {
                    const int idx = b * 8 + n;
                    sub.addItem ("I-" + juce::String (b + 1) + juce::String (n + 1) + "  " + juce::String (proc.bank()[(size_t) idx].name()).trim(),
                                 [this, idx] { proc.writePatch (idx); showMessage ("Guardado en I-" + juce::String (idx / 8 + 1) + juce::String (idx % 8 + 1)); });
                }
                m.addSubMenu ("Banco " + juce::String (b + 1), sub, true, nullptr, b == proc.patchNumber() / 8);
            }
            m.showMenuAsync (juce::PopupMenu::Options());
            break;
        }
        case 42:
        {
            const bool patchName = ! editing || target == tPATCH || kindOf (target) == 0;
            const bool upper = target == tUCOM || target == tUP1 || target == tUP2;
            const auto current = patchName ? juce::String (proc.editPatch().name()).trim() : juce::String (proc.editPatch().toneName (upper)).trim();
            auto* w = new juce::AlertWindow ("Nombre", patchName ? "Nombre del patch (18 letras):" : juce::String ("Nombre del tono ") + (upper ? "superior" : "inferior") + " (10 letras):",
                                             juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("n", current);
            w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, patchName, upper] (int r)
            {
                if (r != 1) return;
                auto p = proc.editPatch();
                const auto s = w->getTextEditorContents ("n").toStdString();
                if (patchName) p.setName (s); else p.setToneName (upper, s);
                proc.setWholePatch (p);
                repaint();
            }), true);
            break;
        }
        default:
            if (id >= 50 && id <= 53)
            {
                const int com = id <= 51 ? UCOM : LCOM;
                const int bit = (id == 50 || id == 52) ? 2 : 1;   // bit 1 = parcial 1, bit 0 = parcial 2
                proc.setParam (com, tc::partialMute, proc.editPatch().get (com, tc::partialMute) ^ bit);
            }
            break;
    }
    repaint();
}

//==============================================================================
juce::String Xs50Editor::lcdLine (int line) const
{
    const auto& P = proc.editPatch();
    auto pad = [] (juce::String s, int n) { s = s.substring (0, n); while (s.length() < n) s << " "; return s; };
    auto padL = [] (juce::String s, int n) { s = s.substring (0, n); while (s.length() < n) s = " " + s; return s; };
    if (! proc.powered()) return line == 0 ? pad ("", 40) : pad ("", 40);
    if (! proc.romsReady() && line == 1 && ! editing) return pad ("FALTAN LAS ROM: Studio Bridge > Carpeta ROM", 40);
    const bool msg = message.isNotEmpty() && juce::Time::getMillisecondCounter() < messageUntil;
    if (msg && line == 1) return pad (message, 40);
    if (! editing)
    {
        const int n = proc.patchNumber();
        if (line == 0)
            return pad ("I-" + juce::String (n / 8 + 1) + juce::String (n % 8 + 1) + (proc.edited() ? "*" : " ") + juce::String (P.name()) + " "
                        + paramText (PATCH, pc::keyMode, P.get (PATCH, pc::keyMode)), 40);
        return pad ("U:" + juce::String (P.toneName (true)) + " L:" + juce::String (P.toneName (false)) + " " + (proc.comparing() ? "CMP" : "")
                    + (pendingBank >= 0 ? " BANK " + juce::String (pendingBank + 1) : juce::String()), 40);
    }
    static const char* tname[7] = { "U-P1", "U-P2", "UPPR", "L-P1", "L-P2", "LOWR", "PTCH" };
    const auto& pg = pagesFor (target)[(size_t) page[kindOf (target)]];
    const int b = blockOf (target);
    if (line == 0)
    {
        juce::String title = juce::String (tname[target]) + " " + pg.title;
        // con el cursor en PCM se ve el nombre del sonido
        if (kindOf (target) == 0 && cursor < (int) pg.params.size() && pg.params[(size_t) cursor].offset == pp::pcmWave)
            title = juce::String (tname[target]) + " " + proc.waveName (P.get (b, pp::pcmWave));
        juce::String s = pad (title, 15);
        for (auto& prm : pg.params) s << padL (prm.label, 5);
        return pad (s, 40);
    }
    juce::String s = pad (editing && kindOf (target) == 1 ? juce::String (P.toneName (target == tUCOM)) : juce::String(), 15);
    if (kindOf (target) == 0)
    {
        static const char* kStr[7] = { "S S", "S RS", "P S", "P RS", "S RP", "P P", "P RP" };
        const int com = target <= tUCOM ? UCOM : LCOM;
        const int st = juce::jlimit (0, 6, (int) P.get (com, tc::structure));
        const bool isPcm = (target == tUP1 || target == tLP1) ? (st == 2 || st == 3 || st >= 5) : (st == 4 || st >= 5);
        s = pad (juce::String ("Str") + juce::String (st + 1) + " " + kStr[st] + (isPcm ? " PCM" : " SYN"), 15);
    }
    for (auto& prm : pg.params) s << padL (paramText (b, prm.offset, P.get (b, prm.offset)), 5);
    return pad (s, 40);
}

//==============================================================================
void Xs50Editor::paint (juce::Graphics& g)
{
    drawBody (g);
    drawChart (g);
    drawLcd (g);
    drawStick (g);
    drawSliders (g);
    for (auto& b : buttons) drawButton (g, b);
    drawKeyboard (g);
}

void Xs50Editor::drawBody (juce::Graphics& g)
{
    const float s = sc();
    auto all = getLocalBounds().toFloat();
    g.fillAll (juce::Colour (0xff111213));
    juce::ColourGradient bg (kBody.brighter (0.08f), 0, 0, kBodyLo, 0, all.getHeight(), false);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (all.reduced (2 * s), 10 * s);
    // panel superior inclinado
    auto top = S ({ 8, 8, kW - 16, 300 });
    juce::ColourGradient tg (juce::Colour (0xff303135), top.getX(), top.getY(), juce::Colour (0xff222326), top.getX(), top.getBottom(), false);
    g.setGradientFill (tg);
    g.fillRoundedRectangle (top, 6 * s);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawLine (top.getX() + 6 * s, top.getY() + 1, top.getRight() - 6 * s, top.getY() + 1, 1.2f * s);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawLine (top.getX(), top.getBottom(), top.getRight(), top.getBottom(), 2.0f * s);
    // logo
    g.setColour (kInk);
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (juce::Font (juce::FontOptions (64.0f * s, juce::Font::bold | juce::Font::italic)), "XS-50", 38 * s, 118 * s);
        juce::Path p;
        ga.createPath (p);
        g.strokePath (p, juce::PathStrokeType (2.0f * s));
    }
    g.setFont (label (13.0f * s));
    g.drawText ("LINEAR SYNTHESIZER", S ({ 40, 124, 220, 18 }), juce::Justification::centredLeft);
    g.setColour (kBlue);
    g.fillRect (S ({ 40, 146, 196, 2 }));
    g.setColour (kInk.withAlpha (0.55f));
    g.setFont (label (11.0f * s, false));
    g.drawText ("XStudio Suite", S ({ 40, 152, 200, 16 }), juce::Justification::centredLeft);
    // rotulos de secciones
    g.setColour (kInk.withAlpha (0.85f));
    g.setFont (label (11.0f * s));
    g.drawText ("BALANCE", S ({ 272, 52, 120, 14 }), juce::Justification::centred);
    g.drawText ("BANK", S ({ 960, 52, 240, 14 }), juce::Justification::centredLeft);
    g.drawText ("NUMBER", S ({ 960, 116, 240, 14 }), juce::Justification::centredLeft);
    g.drawText ("EDIT", S ({ 1250, 50, 320, 14 }), juce::Justification::centredLeft);
    g.drawText ("DATA ENTRY", S ({ 432, 196, 200, 14 }), juce::Justification::centredLeft);
    g.drawText ("PARTIAL MUTE", S ({ 1250, 206, 200, 14 }), juce::Justification::centredLeft);
    g.drawText ("VOLUME", S ({ 18, 330, 70, 14 }), juce::Justification::centred);
    g.drawText ("BALANCE", S ({ 88, 330, 70, 14 }), juce::Justification::centred);
    g.drawText ("BENDER", S ({ 20, 598, 140, 14 }), juce::Justification::centred);
    // indicador de encendido
    g.setColour (proc.powered() ? kLed : kLed.darker (0.8f));
    g.fillEllipse (S ({ 1556, 22, 9, 9 }));
    g.setColour (kInk.withAlpha (0.6f));
    g.setFont (label (9.0f * s));
    g.drawText ("POWER", S ({ 1500, 20, 52, 12 }), juce::Justification::centredRight);
    // tornillos
    for (auto pt : { juce::Point<float> (22, 22), juce::Point<float> (kW - 22, 296) })
    {
        g.setColour (juce::Colour (0xff4a4b4f));
        g.fillEllipse (S ({ pt.x - 5, pt.y - 5, 10, 10 }));
    }
}

void Xs50Editor::drawLcd (juce::Graphics& g)
{
    const float s = sc();
    auto bezel = S ({ 420, 52, 520, 98 });
    g.setColour (juce::Colour (0xff0b0b0c));
    g.fillRoundedRectangle (bezel, 4 * s);
    auto r = S ({ 430, 62, 500, 78 });
    const bool on = proc.powered();
    g.setColour (on ? kLcd : juce::Colour (0xff3d4a37));
    g.fillRect (r);
    if (! on) return;
    // celdas de la matriz
    const float cw = r.getWidth() / 40.0f, ch = r.getHeight() / 2.0f;
    g.setColour (kLcd.darker (0.08f));
    for (int row = 0; row < 2; ++row)
        for (int c = 0; c < 40; ++c)
            g.fillRect (r.getX() + c * cw + cw * 0.08f, r.getY() + row * ch + ch * 0.12f, cw * 0.84f, ch * 0.76f);
    g.setFont (mono (ch * 0.52f));
    for (int row = 0; row < 2; ++row)
    {
        const auto text = lcdLine (row);
        for (int c = 0; c < 40; ++c)
        {
            const auto cell = juce::Rectangle<float> (r.getX() + c * cw, r.getY() + row * ch, cw, ch);
            bool inv = false;
            if (editing && row == 1 && message.isEmpty())
            {
                const int col0 = 15 + cursor * 5;
                inv = c >= col0 && c < col0 + 5;
            }
            if (inv)
            {
                g.setColour (juce::Colour (0xff1d2a17));
                g.fillRect (cell.reduced (cw * 0.04f, ch * 0.1f));
            }
            g.setColour (inv ? kLcd : juce::Colour (0xff1d2a17));
            g.drawSingleLineText (text.substring (c, c + 1), juce::roundToInt (cell.getCentreX()), juce::roundToInt (cell.getY() + ch * 0.74f), juce::Justification::horizontallyCentred);
        }
    }
    if (message.isNotEmpty() && juce::Time::getMillisecondCounter() >= messageUntil) const_cast<Xs50Editor*> (this)->message.clear();
}

void Xs50Editor::drawButton (juce::Graphics& g, const Btn& b)
{
    const float s = sc();
    auto r = S (b.r);
    bool lit = false;
    if (b.id >= 1 && b.id <= 8) lit = (pendingBank >= 0 ? pendingBank : proc.patchNumber() / 8) == b.id - 1 && (pendingBank < 0 || ((juce::Time::getMillisecondCounter() / 250) & 1));
    else if (b.id >= 11 && b.id <= 18) lit = pendingBank < 0 && proc.patchNumber() % 8 == b.id - 11;
    else if (b.id >= 20 && b.id <= 26) lit = editing && target == b.id - 20;
    else if (b.id == 41) lit = proc.comparing();
    else if (b.id == 40) lit = proc.edited();
    else if (b.id == 44) lit = proc.portamento.load();
    else if (b.id == 45) lit = proc.chase.load();
    else if (b.id >= 50 && b.id <= 53)
    {
        const int com = b.id <= 51 ? UCOM : LCOM;
        const int bit = (b.id == 50 || b.id == 52) ? 2 : 1;
        lit = (proc.editPatch().get (com, tc::partialMute) & bit) != 0;
    }
    // sombra y cuerpo
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (r.translated (0, 2 * s), 2.5f * s);
    juce::ColourGradient grad (juce::Colour (0xff5a5c61), r.getX(), r.getY(), juce::Colour (0xff3a3b3f), r.getX(), r.getBottom(), false);
    if (b.id >= 40 && b.id <= 41) grad = juce::ColourGradient (juce::Colour (0xff8a2e2a), r.getX(), r.getY(), juce::Colour (0xff5e1e1b), r.getX(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, 2.5f * s);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawLine (r.getX() + 2 * s, r.getY() + 1, r.getRight() - 2 * s, r.getY() + 1, 1.0f * s);
    // LED
    const bool hasLed = (b.id >= 1 && b.id <= 26) || b.id == 40 || b.id == 41 || b.id == 44 || b.id == 45 || (b.id >= 50 && b.id <= 53);
    if (hasLed)
    {
        auto led = juce::Rectangle<float> (r.getCentreX() - 3.5f * s, r.getY() - 8 * s, 7 * s, 4 * s);
        g.setColour (lit ? kLed : kLed.darker (0.85f).withAlpha (0.8f));
        g.fillRoundedRectangle (led, 1.5f * s);
        if (lit) { g.setColour (kLed.withAlpha (0.25f)); g.fillEllipse (led.expanded (4 * s, 3 * s)); }
    }
    g.setColour (kInk);
    g.setFont (label ((b.label.length() > 5 ? 9.5f : 11.0f) * s));
    g.drawText (b.label, r, juce::Justification::centred, false);
}

void Xs50Editor::drawStick (juce::Graphics& g)
{
    const float s = sc();
    auto box = S ({ 282, 72, 100, 100 });
    g.setColour (juce::Colour (0xff141516));
    g.fillRoundedRectangle (box, 8 * s);
    g.setColour (kBlue.withAlpha (0.5f));
    g.drawRoundedRectangle (box, 8 * s, 1.0f * s);
    g.setFont (label (8.5f * s));
    g.setColour (kInk.withAlpha (0.7f));
    g.drawText ("LOWER", S ({ 282, 174, 40, 12 }), juce::Justification::centredLeft);
    g.drawText ("UPPER", S ({ 342, 174, 40, 12 }), juce::Justification::centredRight);
    g.drawText ("P1", S ({ 384, 72, 20, 12 }), juce::Justification::centredLeft);
    g.drawText ("P2", S ({ 384, 160, 20, 12 }), juce::Justification::centredLeft);
    const auto& P = proc.editPatch();
    if (drag != dStick)
        stickPos = { (float) P.get (PATCH, pc::toneBalance) / 100.0f, (float) P.get (UCOM, tc::partialBalance) / 100.0f };
    const auto c = box.getCentre();
    const auto knob = juce::Point<float> (box.getX() + box.getWidth() * (0.15f + 0.7f * stickPos.x), box.getY() + box.getHeight() * (0.15f + 0.7f * stickPos.y));
    g.setColour (juce::Colour (0xff2c2d30));
    g.fillEllipse (juce::Rectangle<float> (30 * s, 30 * s).withCentre (c));
    g.setColour (juce::Colour (0xff0f0f10));
    g.drawLine (c.x, c.y, knob.x, knob.y, 7 * s);
    juce::ColourGradient kg (juce::Colour (0xff6d6f74), knob.x - 6 * s, knob.y - 6 * s, juce::Colour (0xff222326), knob.x + 8 * s, knob.y + 8 * s, true);
    g.setGradientFill (kg);
    g.fillEllipse (juce::Rectangle<float> (22 * s, 22 * s).withCentre (knob));
}

void Xs50Editor::drawSliders (juce::Graphics& g)
{
    const float s = sc();
    auto slider = [&] (juce::Rectangle<float> track, float v01, bool vertical)
    {
        auto t = S (track);
        g.setColour (juce::Colour (0xff0c0c0d));
        g.fillRoundedRectangle (t, 2 * s);
        juce::Rectangle<float> cap;
        if (vertical) cap = juce::Rectangle<float> (t.getWidth() + 16 * s, 14 * s).withCentre ({ t.getCentreX(), t.getBottom() - v01 * t.getHeight() });
        else cap = juce::Rectangle<float> (14 * s, t.getHeight() + 14 * s).withCentre ({ t.getX() + v01 * t.getWidth(), t.getCentreY() });
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (cap.translated (0, 2 * s), 2 * s);
        juce::ColourGradient cg (juce::Colour (0xff6a6c71), cap.getX(), cap.getY(), juce::Colour (0xff2b2c2f), cap.getX(), cap.getBottom(), false);
        g.setGradientFill (cg);
        g.fillRoundedRectangle (cap, 2 * s);
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        if (vertical) g.drawLine (cap.getX() + 3 * s, cap.getCentreY(), cap.getRight() - 3 * s, cap.getCentreY(), 1.2f * s);
        else g.drawLine (cap.getCentreX(), cap.getY() + 3 * s, cap.getCentreX(), cap.getBottom() - 3 * s, 1.2f * s);
    };
    slider ({ 49, 352, 6, 180 }, proc.volume.load(), true);
    slider ({ 119, 352, 6, 180 }, (float) proc.editPatch().get (PATCH, pc::toneBalance) / 100.0f, true);
    // deslizador de valor (DATA ENTRY)
    float v01 = 0.0f;
    if (editing)
    {
        const auto& pg = pagesFor (target)[(size_t) page[kindOf (target)]];
        const int c = juce::jlimit (0, (int) pg.params.size() - 1, cursor);
        const int b = blockOf (target), off = pg.params[(size_t) c].offset;
        v01 = (float) proc.editPatch().get (b, off) / (float) juce::jmax (1, paramMax (b, off));
    }
    slider ({ 432, 222, 490, 6 }, v01, false);
    // palanca del bender
    auto lever = S ({ 30, 618, 120, 40 });
    g.setColour (juce::Colour (0xff0c0c0d));
    g.fillRoundedRectangle (lever, 6 * s);
    const float x = lever.getX() + lever.getWidth() * benderPos;
    juce::ColourGradient lg (juce::Colour (0xff6d6f74), x - 8 * s, lever.getY(), juce::Colour (0xff27282b), x + 8 * s, lever.getBottom(), false);
    g.setGradientFill (lg);
    g.fillRoundedRectangle (juce::Rectangle<float> (16 * s, lever.getHeight() + 10 * s).withCentre ({ x, lever.getCentreY() }), 4 * s);
    g.setColour (kInk.withAlpha (0.5f));
    g.setFont (label (8.5f * s));
    g.drawText ("-", S ({ 30, 660, 20, 12 }), juce::Justification::centred);
    g.drawText ("+", S ({ 130, 660, 20, 12 }), juce::Justification::centred);
    g.drawText ("MOD: arrastra hacia arriba", S ({ 16, 676, 148, 12 }), juce::Justification::centred);
}

// tabla impresa de las 7 estructuras (como la del panel original, dibujada aqui)
void Xs50Editor::drawChart (juce::Graphics& g)
{
    const float s = sc();
    auto area = S ({ 430, 248, 1150, 50 });
    g.setColour (kBlue.withAlpha (0.8f));
    g.drawRoundedRectangle (area, 4 * s, 1.0f * s);
    g.setFont (label (9.5f * s));
    g.drawText ("STRUCTURE", S ({ 436, 250, 80, 46 }), juce::Justification::centred);
    static const char* kParts[7][2] = { { "S", "S" }, { "S", "S" }, { "P", "S" }, { "P", "S" }, { "S", "P" }, { "P", "P" }, { "P", "P" } };
    static const bool kRing[7] = { false, true, false, true, true, false, true };
    const int curSt = proc.editPatch().get (editing && target >= tLP1 && target <= tLCOM ? LCOM : UCOM, tc::structure);
    for (int i = 0; i < 7; ++i)
    {
        const float x0 = 530.0f + i * 148.0f;
        const bool sel = i == curSt;
        g.setColour (sel ? kLed.withAlpha (0.9f) : kInk.withAlpha (0.8f));
        g.setFont (label (10.0f * s));
        g.drawText (juce::String (i + 1), S ({ x0, 254, 14, 14 }), juce::Justification::centred);
        for (int k = 0; k < 2; ++k)
        {
            auto box = S ({ x0 + 18 + k * 40.0f, 256, 26, 16 });
            g.setColour (juce::String (kParts[i][k]) == "P" ? kBlue.withAlpha (0.35f) : juce::Colours::transparentBlack);
            g.fillRect (box);
            g.setColour (sel ? kLed : kInk.withAlpha (0.8f));
            g.drawRect (box, 1.0f * s);
            g.drawText (kParts[i][k], box, juce::Justification::centred);
        }
        g.setColour (sel ? kLed : kInk.withAlpha (0.7f));
        // lineas a la salida
        g.drawLine (S ({ x0 + 31, 272, 0, 14 }).getX(), 272 * s, (x0 + 31) * s, 288 * s, 1.0f * s);
        g.drawLine ((x0 + 71) * s, 272 * s, (x0 + 71) * s, 288 * s, 1.0f * s);
        g.drawLine ((x0 + 31) * s, 288 * s, (x0 + 71) * s, 288 * s, 1.0f * s);
        if (kRing[i])
        {
            auto rc = juce::Rectangle<float> (14 * s, 14 * s).withCentre ({ (x0 + 51) * s, 279 * s });
            g.drawEllipse (rc, 1.0f * s);
            g.drawText ("R", rc, juce::Justification::centred);
        }
    }
}

void Xs50Editor::drawKeyboard (juce::Graphics& g)
{
    const float s = sc();
    auto kb = S ({ 170, 330, 1420, 378 });
    g.setColour (juce::Colour (0xff0a0a0b));
    g.fillRect (kb.expanded (4 * s));
    const int whites = 36;
    const float ww = kb.getWidth() / whites;
    int wi = 0;
    std::map<int, juce::Rectangle<float>> blackRects;
    for (int k = kFirstKey; k <= kLastKey; ++k)
    {
        if (isBlack (k)) continue;
        auto r = juce::Rectangle<float> (kb.getX() + wi * ww, kb.getY(), ww, kb.getHeight());
        const bool down = proc.keyboard.isNoteOnForChannels (0xffff, k);
        juce::ColourGradient wg (down ? juce::Colour (0xffd8dde6) : juce::Colour (0xfff7f7f2), r.getX(), r.getY(), down ? juce::Colour (0xffb8bfcc) : juce::Colour (0xffdcdcd4), r.getX(), r.getBottom(), false);
        g.setGradientFill (wg);
        g.fillRect (r.reduced (0.6f * s, 0));
        g.setColour (juce::Colour (0xff8a8a86));
        g.drawLine (r.getRight(), r.getY(), r.getRight(), r.getBottom(), 1.0f * s);
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        g.fillRect (r.withTop (r.getBottom() - 6 * s));
        if (k % 12 == 0)
        {
            g.setColour (juce::Colour (0xff70706a));
            g.setFont (label (9.0f * s, false));
            g.drawText ("C" + juce::String (k / 12 - 1), r.withTop (r.getBottom() - 22 * s), juce::Justification::centred);
        }
        ++wi;
    }
    wi = 0;
    for (int k = kFirstKey; k <= kLastKey; ++k)
    {
        if (isBlack (k)) continue;
        if (k + 1 <= kLastKey && isBlack (k + 1))
        {
            auto r = juce::Rectangle<float> (kb.getX() + (wi + 1) * ww - ww * 0.3f, kb.getY(), ww * 0.6f, kb.getHeight() * 0.62f);
            const bool down = proc.keyboard.isNoteOnForChannels (0xffff, k + 1);
            juce::ColourGradient bg (down ? juce::Colour (0xff4a4f58) : juce::Colour (0xff2a2a2c), r.getX(), r.getY(), juce::Colour (0xff050505), r.getX(), r.getBottom(), false);
            g.setGradientFill (bg);
            g.fillRoundedRectangle (r, 2 * s);
            g.setColour (juce::Colours::white.withAlpha (down ? 0.08f : 0.18f));
            g.fillRect (r.reduced (r.getWidth() * 0.2f, 0).withHeight (r.getHeight() * 0.85f).withTrimmedTop (2 * s).withWidth (2 * s));
        }
        ++wi;
    }
    // sombra del borde superior
    juce::ColourGradient sh (juce::Colours::black.withAlpha (0.55f), 0, kb.getY(), juce::Colours::transparentBlack, 0, kb.getY() + 14 * s, false);
    g.setGradientFill (sh);
    g.fillRect (kb.withHeight (14 * s));
}

int Xs50Editor::keyAt (juce::Point<float> p, int& velocity) const
{
    const float s = sc();
    auto kb = S ({ 170, 330, 1420, 378 });
    if (! kb.contains (p)) return -1;
    const float ww = kb.getWidth() / 36.0f;
    velocity = juce::jlimit (30, 127, (int) (40 + 87 * (p.y - kb.getY()) / kb.getHeight()));
    // negras primero
    if (p.y < kb.getY() + kb.getHeight() * 0.62f)
    {
        int wi = 0;
        for (int k = kFirstKey; k <= kLastKey; ++k)
        {
            if (isBlack (k)) continue;
            if (k + 1 <= kLastKey && isBlack (k + 1))
            {
                const float x = kb.getX() + (wi + 1) * ww - ww * 0.3f;
                if (p.x >= x && p.x < x + ww * 0.6f) return k + 1;
            }
            ++wi;
        }
    }
    const int wi = juce::jlimit (0, 35, (int) ((p.x - kb.getX()) / ww));
    int count = 0;
    for (int k = kFirstKey; k <= kLastKey; ++k)
    {
        if (isBlack (k)) continue;
        if (count == wi) return k;
        ++count;
    }
    (void) s;
    return -1;
}

//==============================================================================
void Xs50Editor::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    const auto p = e.position;
    const float s = sc();
    for (auto& b : buttons)
        if (S (b.r).expanded (2 * s).contains (p)) { press (b.id); return; }
    int vel = 100;
    const int k = keyAt (p, vel);
    if (k >= 0) { mouseKey = k; proc.keyboard.noteOn (1, k, (float) vel / 127.0f); repaint(); return; }
    if (S ({ 282, 72, 100, 100 }).contains (p)) { drag = dStick; mouseDrag (e); return; }
    if (S ({ 20, 610, 140, 60 }).contains (p)) { drag = dBender; mouseDrag (e); return; }
    if (S ({ 30, 340, 44, 204 }).contains (p)) { drag = dVolume; mouseDrag (e); return; }
    if (S ({ 100, 340, 44, 204 }).contains (p)) { drag = dBalance; mouseDrag (e); return; }
    if (S ({ 420, 210, 520, 30 }).contains (p)) { drag = dValue; mouseDrag (e); return; }
    auto lcd = S ({ 430, 62, 500, 78 });
    if (lcd.contains (p))
    {
        if (! editing) { editing = true; target = tUP1; cursor = 0; repaint(); return; }
        const int col = (int) ((p.x - lcd.getX()) / (lcd.getWidth() / 40.0f));
        if (col >= 15)
        {
            const auto& pg = pagesFor (target)[(size_t) page[kindOf (target)]];
            cursor = juce::jlimit (0, (int) pg.params.size() - 1, (col - 15) / 5);
        }
        drag = dLcd;
        lcdDragAccum = 0.0f;
        repaint();
    }
}

void Xs50Editor::mouseDrag (const juce::MouseEvent& e)
{
    const auto p = e.position;
    switch (drag)
    {
        case dStick:
        {
            auto box = S ({ 282, 72, 100, 100 });
            stickPos = { juce::jlimit (0.0f, 1.0f, ((p.x - box.getX()) / box.getWidth() - 0.15f) / 0.7f),
                         juce::jlimit (0.0f, 1.0f, ((p.y - box.getY()) / box.getHeight() - 0.15f) / 0.7f) };
            proc.setParam (PATCH, pc::toneBalance, juce::roundToInt (stickPos.x * 100.0f));
            proc.setParam (UCOM, tc::partialBalance, juce::roundToInt (stickPos.y * 100.0f));
            proc.setParam (LCOM, tc::partialBalance, juce::roundToInt (stickPos.y * 100.0f));
            break;
        }
        case dBender:
        {
            auto lever = S ({ 30, 618, 120, 40 });
            benderPos = juce::jlimit (0.0f, 1.0f, (p.x - lever.getX()) / lever.getWidth());
            proc.uiBend = (benderPos - 0.5f) * 2.0f;
            proc.uiMod = juce::jlimit (0.0f, 1.0f, (lever.getY() - p.y) / (80.0f * sc()));
            break;
        }
        case dVolume:
        {
            auto t = S ({ 49, 352, 6, 180 });
            proc.volume = juce::jlimit (0.0f, 1.0f, (t.getBottom() - p.y) / t.getHeight());
            break;
        }
        case dBalance:
        {
            auto t = S ({ 119, 352, 6, 180 });
            proc.setParam (PATCH, pc::toneBalance, juce::roundToInt (juce::jlimit (0.0f, 1.0f, (t.getBottom() - p.y) / t.getHeight()) * 100.0f));
            break;
        }
        case dValue:
        {
            auto t = S ({ 432, 222, 490, 6 });
            setValue01 ((p.x - t.getX()) / t.getWidth());
            break;
        }
        case dLcd:
        {
            lcdDragAccum += (float) -e.getDistanceFromDragStartY() * 0.0f;
            const int steps = (int) (-(float) e.getDistanceFromDragStartY() / (6.0f * sc()));
            static int lastSteps = 0;
            if (e.mouseWasDraggedSinceMouseDown())
            {
                if (steps != lastSteps) changeValue (steps - lastSteps);
                lastSteps = steps;
            }
            else lastSteps = 0;
            break;
        }
        case dNone:
        default:
        {
            int vel = 100;
            const int k = keyAt (p, vel);
            if (mouseKey >= 0 && k != mouseKey)
            {
                proc.keyboard.noteOff (1, mouseKey, 0.0f);
                mouseKey = k;
                if (k >= 0) proc.keyboard.noteOn (1, k, (float) vel / 127.0f);
            }
            break;
        }
    }
    repaint();
}

void Xs50Editor::mouseUp (const juce::MouseEvent&)
{
    if (mouseKey >= 0) { proc.keyboard.noteOff (1, mouseKey, 0.0f); mouseKey = -1; }
    if (drag == dBender) { benderPos = 0.5f; proc.uiBend = 0.0f; proc.uiMod = 0.0f; }
    drag = dNone;
    repaint();
}

void Xs50Editor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (S ({ 420, 52, 520, 190 }).contains (e.position) && editing)
        changeValue (w.deltaY > 0 ? 1 : -1);
}

bool Xs50Editor::keyPressed (const juce::KeyPress& k)
{
    if (k.getKeyCode() == juce::KeyPress::leftKey) { press (30); return true; }
    if (k.getKeyCode() == juce::KeyPress::rightKey) { press (31); return true; }
    if (k.getKeyCode() == juce::KeyPress::upKey) { press (35); return true; }
    if (k.getKeyCode() == juce::KeyPress::downKey) { press (34); return true; }
    if (k.getKeyCode() == juce::KeyPress::pageUpKey) { press (33); return true; }
    if (k.getKeyCode() == juce::KeyPress::pageDownKey) { press (32); return true; }
    if (k.getKeyCode() == juce::KeyPress::escapeKey) { press (43); return true; }
    const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
    if (c == 'z') { octave = juce::jmax (-2, octave - 1); showMessage ("Octava " + juce::String (octave)); return true; }
    if (c == 'x') { octave = juce::jmin (2, octave + 1); showMessage ("Octava " + juce::String (octave)); return true; }
    return keyStateChanged (true);
}

bool Xs50Editor::keyStateChanged (bool)
{
    // teclado del ordenador como piano: A W S E D F T G Y H U J K O L P
    static const char* keys = "awsedftgyhujkolp";
    bool used = false;
    for (int i = 0; keys[i] != 0; ++i)
    {
        const int note = 60 + octave * 12 + i;
        const bool down = juce::KeyPress::isKeyCurrentlyDown (keys[i]);
        const bool was = computerKeys.count (note) > 0;
        if (down && ! was) { computerKeys.insert (note); proc.keyboard.noteOn (1, note, 0.8f); used = true; }
        else if (! down && was) { computerKeys.erase (note); proc.keyboard.noteOff (1, note, 0.0f); used = true; }
    }
    if (used) repaint();
    return used;
}

void Xs50Editor::timerCallback()
{
    proc.pullUiChanges();
    static int tick = 0;
    if (++tick % 3 == 0 || proc.patchNumber() != shownPatch) { shownPatch = proc.patchNumber(); repaint(); }
    // pruebas: XS50_SNAPSHOT=archivo.png:segundos
    static const auto snap = juce::SystemStats::getEnvironmentVariable ("XS50_SNAPSHOT", {});
    if (snap.isNotEmpty())
    {
        static int ticks = 0;
        ++ticks;
        if (ticks == 10) std::fprintf (stderr, "LCD0 [%s]\nLCD1 [%s]\n", lcdLine (0).toRawUTF8(), lcdLine (1).toRawUTF8());
        if (ticks == 20 && juce::SystemStats::getEnvironmentVariable ("XS50_SNAP_EDIT", {}).isNotEmpty()) { editing = true; target = tUP2; page[0] = 3; cursor = 1; }
        if ((float) ticks / 30.0f >= snap.fromLastOccurrenceOf (":", false, false).getFloatValue())
        {
            juce::FileOutputStream out (juce::File (snap.upToLastOccurrenceOf (":", false, false)));
            if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (createComponentSnapshot (getLocalBounds()), out); }
            stopTimer();
           #if ! defined (XS50_EMBEDDED)
            juce::JUCEApplicationBase::quit();
           #endif
        }
    }
}

//==============================================================================
juce::AudioProcessorEditor* makeXs50Editor (Xs50Processor& proc)
{
    auto* photo = makeXs50Photo (proc); juce::AudioProcessorEditor* panel = photo; if (panel == nullptr) panel = new Xs50Editor (proc);      // con la foto del usuario si esta; si no, el panel dibujado
    auto* ed = new xstudio::BridgedEditor (proc, panel, photo != nullptr ? photo->aspect() : Xs50Editor::kW / Xs50Editor::kH, "XS-50", juce::Colour (0xff6f9ad6));
    auto& bar = ed->getBar();
    auto* barPtr = &bar;
    auto* procPtr = &proc;
    bar.isOn = [procPtr] { return procPtr->powered(); };
    bar.setOn = [procPtr, panel] (bool on) { procPtr->setPowered (on); panel->repaint(); };
    bar.statusText = [procPtr] { return procPtr->status(); };
    bar.add ({ "Carpeta ROM...", "Elige la carpeta con el sistema del D-50 (64 KB) y las 2 ROM de PCM (IC30 e IC29). Vale con los .zip. Se hace una copia privada.",
        [procPtr, barPtr, panel] (juce::Component&)
        {
            xstudio::chooseFile ("Carpeta con las ROM del D-50", procPtr->romFolder(), {},
                                 juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                 [procPtr, barPtr, panel] (const juce::File& f) { procPtr->setRomFolder (f); barPtr->say (procPtr->status()); panel->repaint(); });
        }, {} });
    bar.add ({ "Bancos .syx...", "Carga o guarda bancos y patches en el formato sysex del D-50 (DT1)",
        [procPtr, barPtr, panel] (juce::Component& b)
        {
            juce::PopupMenu m;
            m.addItem ("Cargar banco o patch (.syx)...", [procPtr, barPtr, panel]
            {
                xstudio::chooseFile ("Banco del D-50", xstudio::bridgeFolder ("XS-50"), "*.syx;*.mid",
                                     juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                     [procPtr, barPtr, panel] (const juce::File& f) { barPtr->say (procPtr->loadSysexFile (f)); panel->repaint(); });
            });
            m.addItem ("Guardar el banco (64 patches)...", [procPtr, barPtr]
            {
                xstudio::chooseFile ("Guardar banco", xstudio::bridgeFolder ("XS-50").getChildFile ("Banco XS-50 " + xstudio::stamp() + ".syx"), "*.syx",
                                     juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                     [procPtr, barPtr] (const juce::File& f) { barPtr->say (procPtr->saveBankFile (f.withFileExtension (".syx"))); });
            });
            m.addItem ("Guardar el patch en edicion...", [procPtr, barPtr]
            {
                const auto name = juce::String (procPtr->editPatch().name()).trim();
                xstudio::chooseFile ("Guardar patch", xstudio::bridgeFolder ("XS-50").getChildFile ((name.isEmpty() ? "Patch" : name) + ".syx"), "*.syx",
                                     juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                     [procPtr, barPtr] (const juce::File& f) { barPtr->say (procPtr->savePatchFile (f.withFileExtension (".syx"))); });
            });
            m.addSeparator();
            m.addItem ("Volver al banco propio del XS-50", [procPtr, barPtr, panel] { procPtr->resetBank(); barPtr->say ("Banco propio del XS-50"); panel->repaint(); });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&b));
        }, {} });
    xstudio::addCommonItems (bar, proc, proc.recorder, "XS-50", ".xs50");
    bar.add ({ "MIDI...", "Controladores MIDI (la MPK mini toca; sus perillas: corte, resonancia, ataque, caida, reverb, chorus, balance, volumen)",
        [] (juce::Component& b)
        {
            juce::AudioDeviceManager* dm = nullptr;
           #if JucePlugin_Build_Standalone && ! defined (XS50_EMBEDDED)
            if (auto* holder = juce::StandalonePluginHolder::getInstance()) dm = &holder->deviceManager;
           #endif
            xstudio::midiDevicesMenu (b, dm, "Dentro de XStudio o de un DAW, el MIDI lo reparte el anfitrion");
        }, {} });
    bar.refresh();
    return ed;
}

juce::AudioProcessorEditor* Xs50Processor::createEditor() { return makeXs50Editor (*this); }
