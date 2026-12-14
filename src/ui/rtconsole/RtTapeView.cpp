#include "ui/rtconsole/RtTapeView.h"

namespace syntri::rtui
{
using namespace juce;

namespace
{
    const Colour vfdOn (0xff33ffaa), vfdRed (0xffff5a4d), vfdDim (0x1a00ffcc);
    String machineShort (const String& m)
    {
        if (m == "reel15") return "TAPE 15";
        if (m == "reel75") return "TAPE 7.5";
        if (m == "cassette") return "CASSETTE";
        if (m == "none") return "DIRECT";
        return "20 BIT";
    }
    String fmtTime (double t) { const int m = (int) (t / 60); return String (m) + ":" + String (t - m * 60, 1).paddedLeft ('0', 4); }
}

// ============================================================================ pantalla VFD
class TapeUnit::Vfd : public Component
{
public:
    explicit Vfd (TapeUnit& u) : unit (u) {}
    void paint (Graphics& g) override
    {
        const auto& tp = unit.ts;
        const float w = (float) getWidth(), h = (float) getHeight();
        g.setColour (Colour (0xff03110f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 3.0f);
        // contador HH:MM:SS:FF (30 fps)
        const double p = unit.hooks.position ? unit.hooks.position() : 0.0;
        const int fr = (int) ((p - std::floor (p)) * 30), ss = (int) p % 60, mm = (int) (p / 60) % 60, hh = (int) (p / 3600);
        const String txt = String (hh).paddedLeft ('0', 2) + ":" + String (mm).paddedLeft ('0', 2) + ":" + String (ss).paddedLeft ('0', 2) + ":" + String (fr).paddedLeft ('0', 2);
        g.setFont (monoFont (40.0f, true));
        g.setColour (vfdDim); g.drawText ("88:88:88:88", 16, 10, 300, 46, Justification::centredLeft);
        g.setColour (vfdOn.withAlpha (0.25f)); g.drawText (txt, 17, 11, 300, 46, Justification::centredLeft);
        g.setColour (vfdOn); g.drawText (txt, 16, 10, 300, 46, Justification::centredLeft);
        g.setFont (monoFont (13.0f, true));
        const bool pre = Time::getMillisecondCounter() < unit.preroll;
        const String st = pre ? "PREROLL" : unit.state == "rec" ? "REC" : unit.state == "play" ? "PLAY" : unit.state == "rew" ? String (CharPointer_UTF8 ("\xe2\x97\x80\xe2\x97\x80 REW"))
                        : unit.state == "ffwd" ? String (CharPointer_UTF8 ("FFWD \xe2\x96\xb6\xe2\x96\xb6")) : String ("STOP");
        auto item = [&g] (const String& t, int x, int y, Colour c) { g.setColour (c); g.drawText (t, x, y, 200, 16, Justification::centredLeft); };
        item (st, 16, 66, unit.state == "rec" ? vfdRed : vfdOn);
        item (String (unit.tm.getSampleRate() / 1000.0, 1) + "k", 120, 66, vfdOn);
        item (tp.clock == "adat" ? "DIG" : "INT", 175, 66, vfdOn);
        item (machineShort (tp.model), 215, 66, vfdOn);
        item ("PITCH " + String (tp.pitch > 0 ? "+" : "") + String (roundToInt (tp.pitch)) + "c", 16, 86, vfdOn);
        item (tp.digital ? "DIGITAL IN" : tp.hot ? "-10 dBV" : "+4 dBu", 150, 86, vfdOn);
        item (tp.monitor == "tape" ? "MON: TAPE" : "MON: INPUT", 16, 106, vfdOn);
        item (String (tp.autoPlay ? "A.PLAY " : "") + (tp.autoReturn ? "A.RTN " : "") + (tp.autoRec ? "A.REC" : ""), 130, 106, vfdOn);
        String locs;
        for (int i = 0; i < 4; ++i) if (tp.locs[(size_t) i] >= 0) locs << "L" << (i + 1) << " " << fmtTime (tp.locs[(size_t) i]) << "  ";
        item (locs, 16, 126, vfdOn.withAlpha (0.8f));
        // medidores de 8 pistas
        const float mx = 330.0f, mw = (w - mx - 14.0f) / 8.0f, mh = h - 34.0f;
        const auto now = Time::getMillisecondCounter();
        for (int i = 0; i < 8; ++i)
        {
            const float x = mx + i * mw;
            auto toN = [] (float v) { return jlimit (0.0f, 1.0f, (20.0f * std::log10 (jmax (v, 1.0e-6f)) + 48.0f) / 48.0f); };
            const float n = toN (unit.meters[(size_t) i]), hn = toN (unit.holds[(size_t) i]);
            const int segs = 20;
            for (int k = 0; k < segs; ++k)
            {
                const float f = (k + 1) / (float) segs, y = 10.0f + mh - (k + 1) * (mh / segs);
                const bool on = f <= n || std::abs (f - hn) < 0.5f / segs;
                g.setColour (on ? (f > 0.95f ? vfdRed : vfdOn) : vfdDim);
                g.fillRect (x + 4, y + 1, mw - 10, mh / segs - 2);
            }
            const bool clip = now - unit.clips[(size_t) i] < 1500;
            g.setColour (clip ? Colour (0xffff3b30) : Colour (0x26ff3b30));
            g.fillRect (x + 4, 2.0f, mw - 10, 5.0f);
            const bool armed = tp.arm[(size_t) i] != 0, live = unit.tm.rec.load() && unit.hooks.isPlaying && unit.hooks.isPlaying();
            const bool blink = armed && ! live && (now / 400) % 2;
            g.setColour (armed ? (live ? vfdRed : blink ? vfdRed : Colour (0xff5a1a18)) : vfdOn);
            g.setFont (monoFont (10.0f, true));
            g.drawText (String (i + 1), (int) (x + mw / 2 - 6), (int) h - 20, 12, 14, Justification::centred);
        }
    }
    TapeUnit& unit;
};

// ============================================================================
TapeUnit::TapeUnit (rtc::TapeMachine& m, rtc::TapeSettings& s, TapeHooks h) : tm (m), ts (s), hooks (std::move (h))
{
    vfd = std::make_unique<Vfd> (*this);
    addAndMakeVisible (*vfd);
    rebuild();
    startTimerHz (30);
}

TapeUnit::~TapeUnit() { stopTimer(); }

void TapeUnit::applySettings()
{
    tm.setSettings (ts, hooks.sourceValues ? [this] { StringArray roles; for (auto v : hooks.sourceValues()) if (v.startsWith ("ch:")) roles.add (v.substring (3)); return roles; }() : StringArray());
    if (hooks.changed) hooks.changed();
}

void TapeUnit::rebuild()
{
    items.clear();
    const auto sym = [] (const char* u) { return String (CharPointer_UTF8 (u)); };
    // ---- transporte
    int x = 930, y = 8;
    auto tbtn = [&] (const String& t, const char* style, std::function<bool()> f, const String& tip, int w) {
        auto* b = add (new Switch (t, style, false, std::move (f), 10.0f), x, y, w, 24); b->setTooltip (tip); x += w + 4; return b; };
    tbtn (sym ("\xe2\x97\x80\xe2\x97\x80"), "plain", [this] { tapeShuttle (-1); return false; }, "REW", 44);
    tbtn (sym ("\xe2\x96\xb6\xe2\x96\xb6"), "plain", [this] { tapeShuttle (1); return false; }, "FFWD", 44);
    tbtn (sym ("\xe2\x96\xa0"), "plain", [this] { tapeStop(); return false; }, "STOP", 44);
    tbtn (sym ("\xe2\x96\xb6"), "lit", [this] { tapePlay(); return false; }, "PLAY", 44);
    tbtn (sym ("\xe2\x97\x8f"), "mute", [this] { setRec (! tm.rec.load()); return tm.rec.load(); }, "RECORD (graba las pistas armadas)", 44);
    // ---- SET y LOCATE 1-4
    x = 930; y = 38;
    setBtn = tbtn ("SET", "lit", [this] { setLoc = ! setLoc; return setLoc; }, "Pulsa SET y despues LOCATE 1-4 para guardar la posicion actual", 40);
    for (int i = 0; i < 4; ++i)
        tbtn ("LOC " + String (i + 1), "plain", [this, i] { tapeLocate (i); return false; },
              ts.locs[(size_t) i] >= 0 ? "Ir a " + fmtTime (ts.locs[(size_t) i]) : String (CharPointer_UTF8 ("Vac\xc3\xado")), 47);
    // ---- automatismos
    auto tog = [&] (const String& t, bool& flag, const String& tip, int bx, int by) {
        auto* b = add (new Switch (t, "lit", flag, [this, &flag] { flag = ! flag; applySettings(); return flag; }, 8.5f), bx, by, 122, 20);
        b->setTooltip (tip); };
    tog ("AUTO PLAY", ts.autoPlay, "Al ir a un LOCATE, empieza a reproducir", 930, 68);
    tog ("AUTO RTN", ts.autoReturn, "Al parar, vuelve al LOCATE 1 (o donde empezaste)", 1056, 68);
    tog ("AUTO REC", ts.autoRec, "Pinchado automatico: solo graba entre LOCATE 1 y LOCATE 2", 930, 92);
    tog ("DIGITAL IN", ts.digital, "Entrada digital: sin la etapa analogica (sin saturacion)", 1056, 92);
    // ---- pistas: REC ENABLE + fuente + nivel + paneo
    const auto vals = hooks.sourceValues ? hooks.sourceValues() : StringArray { "", "stL", "stR" };
    const auto names = hooks.sourceNames ? hooks.sourceNames() : StringArray { String (CharPointer_UTF8 ("\xe2\x80\x94")), "Estereo L", "Estereo R" };
    for (int i = 0; i < 8; ++i)
    {
        const int cx = 8 + i * 146, cy = 164;
        armBtns[(size_t) i] = add (new Switch (String (i + 1), "mute", ts.arm[(size_t) i] != 0, [this, i] { ts.arm[(size_t) i] = ts.arm[(size_t) i] ? 0 : 1; applySettings(); return ts.arm[(size_t) i] != 0; }, 9.0f), cx, cy + 2, 26, 18);
        armBtns[(size_t) i]->setTooltip ("REC ENABLE " + String (i + 1));
        auto* has = add (new Dot (Dot::gate), cx + 32, cy + 6, 10, 10);
        has->set (tm.hasTrack (i) ? 1 : 0);
        has->setHelpText (tm.hasTrack (i) ? "Pista grabada" : "Vacia");
        auto* sel = add (new Select (names, vals, ts.src[(size_t) i], [this, i] (const String& v) { ts.src[(size_t) i] = v; applySettings(); }, true), cx, cy + 26, 56, 14);
        sel->setTooltip (String (CharPointer_UTF8 ("Qu\xc3\xa9 graba esta pista")));
        Knob::Spec lv; lv.label = "LVL"; lv.min = -40; lv.max = 6; lv.def = 0; lv.color = Colour (0xff33ffaa);
        lv.fmt = [] (float v) { return v <= -39.9f ? String (CharPointer_UTF8 ("-\xe2\x88\x9e")) : String (roundToInt (v)); };
        add (new Knob (lv, ts.vol[(size_t) i], [this, i] (float v) { ts.vol[(size_t) i] = v; applySettings(); }), cx + 58, cy, 40, 48);
        Knob::Spec pn; pn.label = "PAN"; pn.min = -1; pn.max = 1; pn.def = 0; pn.center = true; pn.color = Colour (0xffe9e4d2); pn.fmt = fmtPan;
        add (new Knob (pn, ts.pan[(size_t) i], [this, i] (float v) { ts.pan[(size_t) i] = v; applySettings(); }), cx + 100, cy, 40, 48);
    }
    // ---- ajustes
    {
        const int by = 218;
        Knob::Spec pi; pi.label = "PITCH"; pi.min = -300; pi.max = 100; pi.def = 0; pi.center = true; pi.color = Colour (0xff33ffaa);
        pi.fmt = [] (float v) { return String (roundToInt (v)) + "c"; }; pi.tip = "Velocidad/tono de la cinta (al escuchar la cinta)";
        add (new Knob (pi, ts.pitch, [this] (float v) { ts.pitch = v; applySettings(); }), 8, by, 40, 48);
        Knob::Spec wa; wa.label = "WARMTH"; wa.min = 0; wa.max = 100; wa.def = 35; wa.color = Colour (0xffffb347);
        wa.fmt = [] (float v) { return String (roundToInt (v)) + "%"; }; wa.tip = "Calidez de la etapa de entrada analogica (saturacion suave)";
        add (new Knob (wa, ts.warmth, [this] (float v) { ts.warmth = v; applySettings(); }), 52, by, 40, 48);
        int sx = 100;
        auto sel = [&] (const String& label, StringArray itemNames, StringArray itemVals, const String& cur, std::function<void (const String&)> f, int w) {
            add (new Label2 (label, uiFont (8.5f, true), Colour (0xff9aa0a6), 1), sx, by + 6, w, 11);
            add (new Select (itemNames, itemVals, cur, std::move (f), true), sx, by + 20, w, 15);
            sx += w + 8; };
        sel (String (CharPointer_UTF8 ("M\xc3\x81QUINA / FORMATO")), { "Digital 20 bits", String (CharPointer_UTF8 ("Cinta 1/4\" 8 pistas \xc2\xb7 15 ips")), String (CharPointer_UTF8 ("Cinta 1/4\" 8 pistas \xc2\xb7 7,5 ips")), "Casete 4 pistas" },
             { "digital20", "reel15", "reel75", "cassette" }, ts.model, [this] (const String& v) { ts.model = v; applySettings(); repaint(); }, 150);
        sel ("CALIDAD CINTA", { "Pro (cinta nueva)", String (CharPointer_UTF8 ("Est\xc3\xa1ndar")), "Lo-fi (gastada)" }, { "pro", "std", "lofi" }, ts.quality, [this] (const String& v) { ts.quality = v; applySettings(); }, 100);
        sel ("NR", { "ON", "OFF" }, { "1", "0" }, ts.nr ? "1" : "0", [this] (const String& v) { ts.nr = v == "1"; applySettings(); }, 44);
        sel ("INPUT", { "+4 dBu", "-10 dBV" }, { "0", "1" }, ts.hot ? "1" : "0", [this] (const String& v) { ts.hot = v == "1"; applySettings(); }, 64);
        sel ("CLOCK", { "INTERNAL", "ADAT SYNC / WCLK" }, { "int", "adat" }, ts.clock, [this] (const String& v) { ts.clock = v; applySettings(); }, 92);
        sel ("DITHER", { "TPDF", "OFF" }, { "1", "0" }, ts.dither ? "1" : "0", [this] (const String& v) { ts.dither = v == "1"; applySettings(); }, 56);
        sel ("MONITOR", { "INPUT (consola)", "TAPE (cinta)" }, { "console", "tape" }, ts.monitor, [this] (const String& v) { ts.monitor = v; applySettings(); }, 104);
        bool anyTrack = false;
        for (int i = 0; i < 8; ++i) anyTrack = anyTrack || tm.hasTrack (i);
        int ox = sx + 6;
        auto out = [&] (const String& t, std::function<void()> f, const String& tip, bool needs, int w) {
            auto* b = add (new Switch (t, "plain", false, [f, needs, anyTrack, this] { if (needs && ! anyTrack) { if (hooks.message) hooks.message ("Graba primero en la cinta.", true); return false; } if (f) f(); return false; }, 8.5f), ox, by + 16, w, 22);
            b->setTooltip (tip); ox += w + 4; };
        out ("A LA CONSOLA", hooks.toConsole, "Anade las pistas grabadas como canales de la consola", true, 92);
        out ("MEZCLAR CINTA", hooks.mixdown, "Render de las 8 pistas (con sus niveles y paneos) en WAV", true, 96);
        out (String (CharPointer_UTF8 ("CINTA \xe2\x86\x92 DAW")), hooks.toDaw, "Exporta las 8 pistas como proyecto para tu DAW", true, 92);
        out ("BORRAR CINTA", [this] {
            std::set<int> armed; for (int i = 0; i < 8; ++i) if (ts.arm[(size_t) i]) armed.insert (i);
            if (armed.empty()) { if (hooks.message) hooks.message ("Arma (REC ENABLE) las pistas que quieres borrar.", true); return; }
            if (hooks.erase) hooks.erase (armed); }, "Borra las pistas armadas", false, 88);
    }
    applySettings();
    resized();
    repaint();
}

void TapeUnit::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setGradientFill (ColourGradient::vertical (Colour (0xff2d3036), 0, Colour (0xff1c1e22), r.getBottom()));
    g.fillRoundedRectangle (r.reduced (1), 6.0f);
    g.setColour (Colour (0xff050505)); g.drawRoundedRectangle (r.reduced (1), 6.0f, 2.0f);
    // marca
    g.setColour (Colour (0xffe9e4d2));
    drawSpacedText (g, "RETRACKER", { 14, 22, 130, 18 }, uiFont (14, true), 3, Justification::centredLeft);
    g.setColour (Colour (0xffff9a3c));
    drawSpacedText (g, "RT-8", { 14, 46, 130, 30 }, uiFont (26, true), 2, Justification::centredLeft);
    g.setColour (Colour (0xff9aa0a6));
    drawSpacedText (g, "DIGITAL AUDIO", { 14, 84, 130, 12 }, monoFont (9, true), 1, Justification::centredLeft);
    drawSpacedText (g, String (CharPointer_UTF8 ("RECORDER \xc2\xb7 20 BIT")), { 14, 98, 130, 12 }, monoFont (9, true), 1, Justification::centredLeft);
    // separadores
    g.setColour (Colour (0x30ffffff));
    g.drawHorizontalLine (160, 8.0f, (float) getWidth() - 8);
    g.drawHorizontalLine (214, 8.0f, (float) getWidth() - 8);
}

void TapeUnit::resized()
{
    vfd->setBounds (156, 8, 760, 146);
}

void TapeUnit::setRec (bool on)
{
    const bool playing = hooks.isPlaying && hooks.isPlaying();
    if (on)
    {
        bool any = false;
        for (auto a : ts.arm) any = any || a;
        if (! any) { if (hooks.message) hooks.message ("Arma al menos una pista (REC ENABLE 1-8).", true); return; }
        const double len = hooks.length ? hooks.length() : 0.0, pos = hooks.position ? hooks.position() : 0.0;
        if (! playing && pos >= len - 0.5 && hooks.seek) hooks.seek (ts.locs[0] >= 0 ? ts.locs[0] : 0.0);   // al final: rebobina
        uint64 mask = 0;
        for (int i = 0; i < 8; ++i) if (ts.arm[(size_t) i]) { tm.ensureTrack (i); mask |= (uint64) 1 << i; }
        if (hooks.hold) hooks.hold (mask);   // lo que se graba no suena desde la cinta vieja
        tm.rec = true;
        state = "rec";
        if (! playing) tapePlay();
    }
    else
    {
        tm.rec = false;
        if (hooks.hold) hooks.hold (0);
        state = playing ? "play" : "stop";
        std::set<int> done;
        for (int i = 0; i < 8; ++i) if (tm.dirty[(size_t) i].exchange (false)) done.insert (i);
        if (! done.empty() && hooks.tracksRecorded) hooks.tracksRecorded (done);
    }
    for (int i = 0; i < items.size(); ++i)
        if (auto* s = dynamic_cast<Switch*> (items[i])) if (s->getTooltip().startsWith ("RECORD")) s->setOn (tm.rec.load());
}

void TapeUnit::tapePlay()
{
    shuttle = 0;
    state = tm.rec.load() ? "rec" : "play";
    preroll = Time::getMillisecondCounter() + 380;   // arranque del motor
    returnTo = hooks.position ? hooks.position() : 0.0;
    SafePointer<TapeUnit> sp (this);
    Timer::callAfterDelay (380, [sp] { if (sp != nullptr && sp->hooks.play && ! (sp->hooks.isPlaying && sp->hooks.isPlaying())) sp->hooks.play(); });
}

void TapeUnit::tapeStop()
{
    if (tm.rec.load()) setRec (false);
    shuttle = 0;
    if (hooks.pause) hooks.pause();
    state = "stop";
    if (ts.autoReturn && hooks.seek) hooks.seek (ts.locs[0] >= 0 ? ts.locs[0] : returnTo);
}

void TapeUnit::tapeShuttle (int dir)
{
    if (tm.rec.load()) setRec (false);
    if (hooks.pause) hooks.pause();
    shuttle = dir;
    state = dir < 0 ? "rew" : "ffwd";
    lastT = Time::getMillisecondCounter();
    shuttleSpeed = 4;
}

void TapeUnit::tapeLocate (int i)
{
    const double pos = hooks.position ? hooks.position() : 0.0;
    if (setLoc)
    {
        ts.locs[(size_t) i] = std::round (pos * 1000.0) / 1000.0;
        setLoc = false;
        if (hooks.message) hooks.message ("LOCATE " + String (i + 1) + " = " + fmtTime (pos), false);
        applySettings();
        MessageManager::callAsync ([sp = SafePointer<TapeUnit> (this)] { if (sp != nullptr) sp->rebuild(); });
        return;
    }
    if (ts.locs[(size_t) i] < 0) { if (hooks.message) hooks.message ("LOCATE " + String (i + 1) + " vacio: pulsa SET y despues LOCATE " + String (i + 1) + " para guardar la posicion.", true); return; }
    if (hooks.seek) hooks.seek (ts.locs[(size_t) i]);
    if (ts.autoPlay && ! (hooks.isPlaying && hooks.isPlaying())) tapePlay();
}

void TapeUnit::timerCallback()
{
    const bool playing = hooks.isPlaying && hooks.isPlaying();
    // bobinado (acelera como un transporte de cinta)
    if (shuttle != 0 && hooks.position && hooks.seek)
    {
        const auto now = Time::getMillisecondCounter();
        const double dt = (now - lastT) / 1000.0;
        lastT = now;
        shuttleSpeed = jmin (30.0, shuttleSpeed + dt * 6.0);
        const double len = hooks.length ? hooks.length() : 0.0;
        const double p = jlimit (0.0, jmax (0.0, len - 0.01), hooks.position() + shuttle * shuttleSpeed * dt);
        hooks.seek (p);
        if (p <= 0.0 || p >= len - 0.02) { shuttle = 0; state = "stop"; }
    }
    else if (! playing && (state == "play" || state == "rec") && Time::getMillisecondCounter() > preroll + 200)
    {
        if (tm.rec.load()) setRec (false);
        state = "stop";
    }
    // pinchado automatico: fuera en LOCATE 2
    if (ts.autoRec && playing && ts.locs[1] >= 0 && tm.rec.load() && hooks.position && hooks.position() >= ts.locs[1]) setRec (false);
    // medidores
    const auto now = Time::getMillisecondCounter();
    for (int i = 0; i < 8; ++i)
    {
        const float pk = tm.meter[(size_t) i].exchange (0.0f);
        meters[(size_t) i] = jmax (pk, meters[(size_t) i] * 0.85f);
        holds[(size_t) i] = pk >= holds[(size_t) i] ? pk : holds[(size_t) i] * 0.985f;
        if (tm.clip[(size_t) i].exchange (false)) clips[(size_t) i] = now;
        // LED de REC ENABLE: fijo grabando, parpadea armado
        if (auto* b = armBtns[(size_t) i])
        {
            const bool armed = ts.arm[(size_t) i] != 0, live = tm.rec.load() && playing;
            b->setOn (armed && (live || (now / 400) % 2 == 0));
        }
    }
    if (setBtn != nullptr) setBtn->setOn (setLoc);
    vfd->repaint();
}
}
