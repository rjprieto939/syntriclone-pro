#include "ui/rtconsole/RtConsoleView.h"
#include "ui/rtconsole/RtDigitalDesk.h"
#include "ui/InAppWindow.h"

namespace syntri::rtui
{
using namespace juce;
using rtc::ChannelSettings;

// ============================================================================================ modelo
Colour roleColour (const String& role)
{
    static const std::map<String, uint32> c {
        { "vocals", 0xffff6b9a }, { "drums", 0xffffb547 }, { "bass", 0xff4dabff }, { "guitar", 0xff3ddc84 }, { "piano", 0xffc792ea }, { "other", 0xff9aa5b8 },
        { "original", 0xffe9e4d2 }, { "drums_kick", 0xffff8a3d }, { "drums_snare", 0xffffd23f }, { "drums_toms", 0xffd6a21e }, { "drums_hihat", 0xfffff07a },
        { "drums_cymbals", 0xffffe9a8 }, { "drums_perc", 0xffffa36b }, { "inst_keys", 0xffc792ea }, { "inst_guitar", 0xff3ddc84 }, { "inst_synth", 0xff7a5cc8 },
        { "inst_strings", 0xff2a9d9a }, { "inst_winds", 0xff5fb3ff }, { "inst_rest", 0xff9aa5b8 } };
    if (role.startsWith ("tape_")) return Colour (0xff33ffaa);   // pistas de la RT-8
    const auto r = role.upToFirstOccurrenceOf ("_midi", false, false);
    if (auto it = c.find (r); it != c.end()) return Colour (it->second);
    if (auto it = c.find (r.upToFirstOccurrenceOf ("_", false, false)); it != c.end()) return Colour (it->second);
    return Colour (0xff9aa5b8);
}

String roleName (const String& role)
{
    static const std::map<String, String> n {
        { "vocals", "Voces" }, { "drums", CharPointer_UTF8 ("Bater\xc3\xad" "a") }, { "bass", "Bajo" }, { "guitar", "Guitarra" }, { "piano", "Piano" },
        { "other", "Otros" }, { "original", "Original" }, { "drums_kick", "Kick" }, { "drums_snare", "Snare" }, { "drums_toms", "Toms" },
        { "drums_hihat", "Hi-hat" }, { "drums_cymbals", "Platos" }, { "drums_perc", CharPointer_UTF8 ("Percusi\xc3\xb3n") }, { "inst_keys", "Teclados" },
        { "inst_guitar", "Guitarras" }, { "inst_synth", "Synths" }, { "inst_strings", "Cuerdas" }, { "inst_winds", "Vientos" }, { "inst_rest", "Otros (resto)" } };
    if (auto it = n.find (role); it != n.end()) return it->second;
    if (role.startsWith ("tape_")) return "Cinta " + role.substring (5);
    return role;
}

var ConsoleModel::toVar() const
{
    auto* o = new DynamicObject();
    auto* chs = new DynamicObject();
    for (auto& c : ch) chs->setProperty (c.role, c.s.toVar());
    o->setProperty ("ch", var (chs));
    o->setProperty ("master", m.toVar());
    if (! tape.isVoid()) o->setProperty ("tape", tape);
    o->setProperty ("desk", desk);
    if (! autoEv.empty())
    {
        Array<var> a;
        for (auto& e : autoEv) { auto* x = new DynamicObject(); x->setProperty ("t", e.t); x->setProperty ("p", e.p); x->setProperty ("v", e.v); a.add (var (x)); }
        o->setProperty ("auto", a);
    }
    return var (o);
}

void ConsoleModel::fromVar (const var& v)
{
    if (! v.isObject()) return;
    const auto chs = v["ch"];
    for (auto& c : ch)
        if (chs.hasProperty (c.role)) c.s = ChannelSettings::fromVar (chs[Identifier (c.role)], c.role);
    if (v["master"].isObject()) m = rtc::MasterSettings::fromVar (v["master"]);
    if (v.hasProperty ("tape")) tape = v["tape"];
    if (v.hasProperty ("desk")) desk = v["desk"].toString() == "digital" ? "digital" : "analog";
    if (v.hasProperty ("auto"))
    {
        autoEv.clear();
        if (auto* a = v["auto"].getArray())
            for (auto& x : *a) autoEv.push_back ({ (double) x["t"], x["p"].toString(), x["v"] });
        std::stable_sort (autoEv.begin(), autoEv.end(), [] (const AutoEv& a2, const AutoEv& b) { return a2.t < b.t; });
    }
}

// ============================================================================================ automatizacion
namespace
{
    const StringArray autoSkip { "ins", "insFile", "insSig", "pfl", "match" };
    bool autoable (const var& v) { return v.isDouble() || v.isInt() || v.isInt64() || v.isBool(); }
}

std::map<String, var> autoSnapshot (const ConsoleModel& M)
{
    std::map<String, var> out;
    for (auto& c : M.ch)
    {
        const auto v = c.s.toVar();
        if (auto* o = v.getDynamicObject())
            for (auto& p : o->getProperties())
                if (! autoSkip.contains (p.name.toString()) && autoable (p.value)) out["c:" + c.role + ":" + p.name.toString()] = p.value;
    }
    const auto m = M.m.toVar();
    if (auto* o = m.getDynamicObject())
        for (auto& p : o->getProperties())
            if (! autoSkip.contains (p.name.toString()) && (autoable (p.value) || (p.name.toString() == "mon" || p.name.toString() == "machine"))) out["m:" + p.name.toString()] = p.value;
    if (auto* g = m["groups"].getArray())
        for (int i = 0; i < g->size(); ++i)
            if (auto* o = (*g)[i].getDynamicObject())
                for (auto& p : o->getProperties())
                    if (autoable (p.value)) out["g:" + String (i) + ":" + p.name.toString()] = p.value;
    if (auto* o = m["dub"].getDynamicObject()) for (auto& p : o->getProperties()) if (autoable (p.value) || p.name.toString() == "time") out["d:" + p.name.toString()] = p.value;
    if (auto* o = m["dubCh"].getDynamicObject()) for (auto& p : o->getProperties()) if (autoable (p.value)) out["k:" + p.name.toString()] = p.value;
    return out;
}

void autoSetValues (ConsoleModel& M, const std::map<String, var>& vals)
{
    if (vals.empty()) return;
    // cada canal y el master se rehacen en su sitio (los controles apuntan a sus campos)
    std::map<String, var> chVars;
    var m = M.m.toVar();
    bool masterTouched = false;
    for (auto& [path, v] : vals)
    {
        const auto kind = path.upToFirstOccurrenceOf (":", false, false);
        const auto rest = path.fromFirstOccurrenceOf (":", false, false);
        if (kind == "c")
        {
            const auto role = rest.upToLastOccurrenceOf (":", false, false), key = rest.fromLastOccurrenceOf (":", false, false);
            for (auto& c : M.ch)
                if (c.role == role)
                {
                    if (! chVars.count (role)) chVars[role] = c.s.toVar();
                    if (auto* o = chVars[role].getDynamicObject()) o->setProperty (key, v);
                }
        }
        else if (kind == "m") { if (auto* o = m.getDynamicObject()) o->setProperty (rest, v); masterTouched = true; }
        else if (kind == "g")
        {
            const int gi = rest.upToFirstOccurrenceOf (":", false, false).getIntValue();
            if (auto* g = m["groups"].getArray())
                if (isPositiveAndBelow (gi, g->size()))
                    if (auto* o = (*g)[gi].getDynamicObject()) { o->setProperty (rest.fromFirstOccurrenceOf (":", false, false), v); masterTouched = true; }
        }
        else if (kind == "d") { if (auto* o = m["dub"].getDynamicObject()) { o->setProperty (rest, v); masterTouched = true; } }
        else if (kind == "k") { if (auto* o = m["dubCh"].getDynamicObject()) { o->setProperty (rest, v); masterTouched = true; } }
    }
    for (auto& c : M.ch)
        if (chVars.count (c.role)) c.s = rtc::ChannelSettings::fromVar (chVars[c.role], c.role);
    if (masterTouched) M.m = rtc::MasterSettings::fromVar (m);
}

std::map<String, var> autoStateAt (const std::vector<ConsoleModel::AutoEv>& ev, double pos)
{
    std::map<String, var> st;
    for (auto& e : ev) if (e.t <= pos) st[e.p] = e.v;
    return st;
}

void ConsoleModel::pushTo (rtc::Console& con) const
{
    con.setBpm (bpm);
    con.setNumChannels ((int) ch.size());
    for (int i = 0; i < (int) ch.size(); ++i) con.setChannel (i, ch[(size_t) i].s);
    con.setMaster (m);
}

// ============================================================================================ tiras
namespace
{
    enum class StripKind { channel, dub, group, master };

    struct Strip : public Component
    {
        StripKind kind; Colour colour;
        OwnedArray<Component> items;
        Led* led = nullptr; Led* ledL = nullptr; Led* ledR = nullptr;
        Dot* ol = nullptr; Dot* gate = nullptr; Dot* pflLed = nullptr;
        Fader* fader = nullptr; DbBox* fdb = nullptr;
        Strip (StripKind k, Colour c) : kind (k), colour (c) {}
        template <typename T> T* add (T* c, int x, int y, int w, int h) { items.add (c); addAndMakeVisible (c); c->setBounds (x, y, w, h); return c; }
        void paint (Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            ColourGradient gr;
            switch (kind)
            {
                case StripKind::group: gr = ColourGradient::horizontal (Colour (0xff191a1c), 0, Colour (0xff191a1c), r.getWidth()); gr.addColour (0.5, Colour (0xff24252a)); break;
                case StripKind::master: gr = ColourGradient::horizontal (Colour (0xff1d1e21), 0, Colour (0xff1d1e21), r.getWidth()); gr.addColour (0.5, Colour (0xff2e2f34)); break;
                case StripKind::dub: gr = ColourGradient::horizontal (Colour (0xff1f1d14), 0, Colour (0xff1f1d14), r.getWidth()); gr.addColour (0.5, Colour (0xff2e2b1f)); break;
                default: gr = ColourGradient::horizontal (Colour (0xff1e1f22), 0, Colour (0xff1c1d20), r.getWidth()); gr.addColour (0.35, Colour (0xff2b2c30)); gr.addColour (0.65, Colour (0xff29292d)); break;
            }
            g.setGradientFill (gr); g.fillRect (r);
            if (kind == StripKind::master || kind == StripKind::dub) { g.setColour (Colour (0xff0b0b0c)); g.fillRect (0.0f, 0.0f, 3.0f, r.getHeight()); }
            else { g.setColour (Colour (0xff3a3b40)); g.fillRect (0.0f, 0.0f, 1.0f, r.getHeight()); }
            g.setColour (Colour (0xff0e0e10)); g.fillRect (r.getWidth() - 1, 0.0f, 1.0f, r.getHeight());
        }
    };

    Knob::Spec K (const String& label, float mn, float mx, float def, Colour c, std::function<String (float)> fmt, bool log = false, bool center = false, const String& tip = {})
    {
        Knob::Spec s; s.label = label; s.min = mn; s.max = mx; s.def = def; s.color = c; s.fmt = std::move (fmt); s.log = log; s.center = center; s.tip = tip;
        return s;
    }
    String offOr (float v, const String& t) { return v < 1 ? String ("OFF") : t; }
}

class ConsoleView::Board : public Component
{
public:
    Board (ConsoleView& v) : view (v) {}
    ConsoleView& view;
    OwnedArray<Strip> strips;
    OwnedArray<Vu> vus;           // 4 grupos + L + R
    Rectangle<int> groupRow, stereoRow;
    int stripTop = 130;

    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff26272b));
        // puente
        auto br = getLocalBounds().withHeight (stripTop).toFloat();
        g.setGradientFill (ColourGradient::vertical (Colour (0xff3b3c41), br.getY(), Colour (0xff232427), br.getBottom() - 4));
        g.fillRect (br);
        g.setColour (Colour (0xff5a5c62)); g.fillRect (br.getX(), br.getY(), br.getWidth(), 1.0f);
        g.setColour (Colour (0xff0b0b0c)); g.fillRect (br.getX(), br.getBottom() - 4, br.getWidth(), 4.0f);
        g.setColour (Colour (0xffe9e4d2));
        drawSpacedText (g, "RETRACKER", { 16, 47, 200, 18 }, uiFont (15, true), 4, Justification::centredLeft);
        g.setColour (Colour (0xffa49f8e));
        drawSpacedText (g, CharPointer_UTF8 ("MIXING CONSOLE \xc2\xb7 16\xc3\x97" "4"), { 16, 66, 200, 12 }, monoFont (9, true), 2, Justification::centredLeft);
        for (auto r : { groupRow, stereoRow })
        {
            g.setColour (Colour (0xff4a4b50)); g.fillRoundedRectangle (r.toFloat().translated (0, 1), 4);
            g.setColour (Colour (0xff121213)); g.fillRoundedRectangle (r.toFloat(), 4);
            g.setColour (Colours::black); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 4, 1);
        }
        static const char* names[6] = { "GROUP 1", "GROUP 2", "GROUP 3", "GROUP 4", "STEREO L", "STEREO R" };
        for (int i = 0; i < vus.size(); ++i)
        {
            auto* vu = vus[i];
            const auto b = vu->getBounds();
            const String t (names[i]);
            const auto f = uiFont (9, true);
            float w = 0; for (auto ch : t) w += GlyphArrangement::getStringWidth (f, String::charToString (ch)) + 1;
            const float x0 = b.getCentreX() - (w + 11) / 2.0f;
            g.setColour (Colour (0xffd9d4c3));
            drawSpacedText (g, t, { x0, (float) b.getBottom() + 1, w + 2, 11 }, f, 1, Justification::centredLeft);
            const Rectangle<float> led (x0 + w + 4, (float) b.getBottom() + 3, 7, 7);
            const bool on = vu->peakLit;
            if (on) { Path p; p.addEllipse (led); DropShadow (Colour (0xccff3b30), 6, {}).drawForPath (g, p); }
            g.setColour (on ? Colour (0xffff3b30) : Colour (0xff3b0f0c)); g.fillEllipse (led);
        }
    }

    void layoutBridge()
    {
        const int W = getWidth();
        groupRow = { 190, 10, 4 * 118 + 3 * 10 + 16 + 6, 104 };
        stereoRow = { W - 278, 10, 2 * 118 + 10 + 16 + 6, 104 };
        for (int i = 0; i < 4; ++i) vus[i]->setBounds (198 + i * 128 - 3, 13, 124, 84);
        vus[4]->setBounds (stereoRow.getX() + 8 - 3, 13, 124, 84);
        vus[5]->setBounds (stereoRow.getX() + 8 + 128 - 3, 13, 124, 84);
    }
    void repaintVu (int) { repaint (groupRow.getUnion (stereoRow).expanded (0, 16)); }
};

ConsoleView::ConsoleView (rtc::Console& c, ConsoleModel& m) : console (c), model (m)
{
    addAndMakeVisible (vp);
    vp.setComponentID ("rtconsole");
    vp.setScrollBarsShown (true, true);
    vp.setScrollBarThickness (10);
    buildBar();
    rebuild();
    autoLast = autoSnapshot (model);
    refreshAutoInfo();
    startTimerHz (30);
}

ConsoleView::~ConsoleView()
{
    stopTimer();
    if (dubWin != nullptr) delete dubWin.getComponent();
    if (insWin != nullptr) delete insWin.getComponent();
}

void ConsoleView::channelChanged (int i)
{
    if (isPositiveAndBelow (i, (int) model.ch.size())) console.setChannel (i, model.ch[(size_t) i].s);
    autoCapture();
    if (onChanged) onChanged();
}

void ConsoleView::masterChanged()
{
    console.setMaster (model.m);
    autoCapture();
    if (onChanged) onChanged();
}

/** Tras cualquier cambio: si se esta grabando, guarda lo que cambio en ese instante de la cancion. */
void ConsoleView::autoCapture()
{
    auto snap = autoSnapshot (model);
    const bool playing = isPlaying ? isPlaying() : false;
    if (autoRec && playing && ! autoLast.empty() && position)
    {
        const double t = std::round (position() * 1000.0) / 1000.0;
        for (auto& [k, v] : snap)
        {
            auto it = autoLast.find (k);
            if (it == autoLast.end() || it->second == v) continue;
            if (! autoTouched.count (k))
            {
                // primera vez en esta pasada: reemplaza lo grabado antes desde aqui
                autoTouched.insert (k);
                model.autoEv.erase (std::remove_if (model.autoEv.begin(), model.autoEv.end(), [&] (const ConsoleModel::AutoEv& e) { return e.p == k && e.t >= t; }), model.autoEv.end());
            }
            bool before = false;
            for (auto& e : model.autoEv) if (e.p == k && e.t < t) { before = true; break; }
            if (! before) model.autoEv.push_back ({ jmax (0.0, t - 0.05), k, it->second });   // valor inicial
            model.autoEv.push_back ({ t, k, v });
        }
        std::stable_sort (model.autoEv.begin(), model.autoEv.end(), [] (const ConsoleModel::AutoEv& a, const ConsoleModel::AutoEv& b) { return a.t < b.t; });
        refreshAutoInfo();
    }
    autoLast = std::move (snap);
}

void ConsoleView::autoTick (bool playing)
{
    if (! position) return;
    const double pos = position();
    if (model.autoEv.empty()) { autoLastPos = pos; wasPlaying = playing; return; }
    std::map<String, var> apply;
    if (playing && (! wasPlaying || pos + 0.25 < autoLastPos || pos > autoLastPos + 1.0))
    {
        // al empezar, saltar o dar la vuelta al loop: el estado en esa posicion
        apply = autoStateAt (model.autoEv, pos);
    }
    else if (playing)
        for (auto& e : model.autoEv)
            if (e.t > autoLastPos && e.t <= pos) apply[e.p] = e.v;
    if (autoRec) for (auto& k : autoTouched) apply.erase (k);   // lo que se esta grabando manda el usuario
    // solo lo que cambia
    auto now = autoSnapshot (model);
    for (auto it = apply.begin(); it != apply.end();) { auto f = now.find (it->first); if (f != now.end() && f->second == it->second) it = apply.erase (it); else ++it; }
    if (! apply.empty())
    {
        autoSetValues (model, apply);
        for (int i = 0; i < (int) model.ch.size(); ++i) console.setChannel (i, model.ch[(size_t) i].s);
        console.setMaster (model.m);
        autoLast = autoSnapshot (model);
        uiDirty = true;
    }
    autoLastPos = pos;
    wasPlaying = playing;
    // la consola se redibuja con los valores automatizados (cada 250 ms, nunca mientras se arrastra un control)
    if (uiDirty && ! ModifierKeys::currentModifiers.isAnyMouseButtonDown() && Time::getMillisecondCounter() - autoApplied > 250)
    {
        uiDirty = false;
        autoApplied = Time::getMillisecondCounter();
        rebuildKeepingView();
    }
}

void ConsoleView::setTopUnit (Component* unit, int height)
{
    if (topUnit != nullptr) removeChildComponent (topUnit);
    topUnit = unit;
    topUnitH = height;
    if (topUnit != nullptr) addChildComponent (topUnit);
    for (auto* c : barItems)
        if (c->getComponentID() == "rt8") c->setVisible (topUnit != nullptr);
    resized();
}

void ConsoleView::rebuildKeepingView()
{
    const auto vpPos = vp.getViewPosition();
    rebuild();
    vp.setViewPosition (vpPos);
}

void ConsoleView::setAutoRec (bool on)
{
    autoRec = on;
    autoLast = autoSnapshot (model);
    autoTouched.clear();
    if (! on && onChanged) onChanged();
    if (on && ! (isPlaying && isPlaying()) && onPlay) onPlay();
    refreshAutoInfo();
}

void ConsoleView::refreshAutoInfo()
{
    for (auto* c : barItems)
        if (c->getComponentID() == "autoInfo")
            if (auto* d = dynamic_cast<DbBox*> (c))
            {
                std::set<String> ps;
                for (auto& e : model.autoEv) ps.insert (e.p);
                d->text = ps.empty() ? String ("SIN AUTOMATIZACION") : String ((int) ps.size()) + " AUTOMATIZADOS";
                d->repaint();
            }
}

void ConsoleView::buildBar()
{
    barItems.clear();
    auto add = [this] (Component* c) { barItems.add (c); addAndMakeVisible (c); return c; };
    auto* play = (Switch*) add (new Switch (CharPointer_UTF8 ("\xe2\x96\xb6"), "plain", false, [this] { if (onPlay) onPlay(); return false; }, 11));
    auto* stop = (Switch*) add (new Switch (CharPointer_UTF8 ("\xe2\x96\xa0"), "plain", false, [this] { if (onStop) onStop(); return false; }, 11));
    auto* loop = (Switch*) add (new Switch (CharPointer_UTF8 ("\xe2\x9f\xb2"), "lit", false, [this] { if (onLoop) onLoop(); return isLooping ? isLooping() : false; }, 11));
    add (new DbBox());
    auto* dubB = (Switch*) add (new Switch ("DUB FX", "lit", false, [this] { openDubPanel(); return dubWin != nullptr; }, 8.5f));
    auto* reset = (Switch*) add (new Switch ("RESET MIX", "plain", false, [this] {
        for (auto& ch : model.ch) { const auto ins = ch.s.ins; const bool mute = ch.s.mute; ch.s = ChannelSettings::defaultsFor (ch.role); ch.s.ins = ins; ch.s.mute = mute; }
        const auto ins = model.m.ins; model.m = rtc::MasterSettings(); model.m.ins = ins;
        model.pushTo (console);
        MessageManager::callAsync ([sp = SafePointer<ConsoleView> (this)] { if (sp != nullptr) { sp->rebuild(); if (sp->onChanged) sp->onChanged(); } });
        return false; }, 8.5f));
    // automatizacion (grabar movimientos de la consola en la cancion) y ESCUCHAR MASTER
    auto* rec = (Switch*) add (new Switch (CharPointer_UTF8 ("\xe2\x97\x8f REC"), "mute", false, [this] { setAutoRec (! autoRec); return autoRec; }, 8.5f));
    rec->setTooltip (CharPointer_UTF8 ("Automatizaci\xc3\xb3n: graba los movimientos de la consola en la canci\xc3\xb3n mientras suena (vuelve a pulsar para terminar)"));
    rec->setComponentID ("autoRec");
    auto* info = (DbBox*) add (new DbBox());
    info->setComponentID ("autoInfo");
    auto* clr = (Switch*) add (new Switch (CharPointer_UTF8 ("BORRAR AUTO"), "plain", false, [this] {
        if (model.autoEv.empty()) return false;
        model.autoEv.clear(); autoTouched.clear(); refreshAutoInfo(); if (onChanged) onChanged(); return false; }, 8.5f));
    clr->setTooltip (CharPointer_UTF8 ("Borra la automatizaci\xc3\xb3n grabada"));
    auto* desk = (Switch*) add (new Switch ("RT-16D", "lit", model.desk == "digital", [this] { setDesk (model.desk == "digital" ? "analog" : "digital"); return model.desk == "digital"; }, 8.5f));
    desk->setComponentID ("desk");
    desk->setTooltip (CharPointer_UTF8 ("Cambia entre la mesa anal\xc3\xb3gica 16x4 y la mesa digital RT-16D (mismo sonido y mismos ajustes)"));
    auto* rt8 = (Switch*) add (new Switch ("RT-8", "lit", true, [this] { topUnitShown = ! topUnitShown; resized(); return topUnitShown; }, 8.5f));
    rt8->setComponentID ("rt8");
    rt8->setTooltip ("Muestra u oculta la grabadora RETRACKER RT-8 (8 pistas, 20 bits)");
    rt8->setVisible (false);
    auto* lm = (Switch*) add (new Switch (CharPointer_UTF8 ("ESCUCHAR M\xc3\x81STER"), "lit", true, [this] { console.masterInsOn = ! console.masterInsOn.load(); return console.masterInsOn.load(); }, 8.5f));
    lm->setTooltip (CharPointer_UTF8 ("Con la luz encendida se oyen los inserts del m\xc3\xa1ster; ap\xc3\xa1gala para comparar la mezcla sin ellos (A/B)"));
    play->setTooltip ("Reproducir / pausa"); stop->setTooltip ("Parar"); loop->setTooltip ("Loop");
    dubB->setTooltip ("Rack DUB FX: sirenas, golpes, eco de cinta y throws");
    reset->setTooltip ("Vuelve todos los canales y el master a los valores de fabrica (conserva inserts y mutes)");
}

void ConsoleView::setDesk (const String& d)
{
    model.desk = d;
    for (auto* c : barItems) if (c->getComponentID() == "desk") if (auto* s = dynamic_cast<Switch*> (c)) s->setOn (d == "digital");
    MessageManager::callAsync ([sp = SafePointer<ConsoleView> (this)] { if (sp != nullptr) { sp->rebuild(); if (sp->onChanged) sp->onChanged(); } });
}

void ConsoleView::rebuild()
{
    if (model.desk == "digital")
    {
        // mesa digital RT-16D: mismo audio y mismos ajustes que la analogica
        DigitalDesk::Hooks h;
        h.channelChanged = [this] (int i) { channelChanged (i); };
        h.masterChanged = [this] { masterChanged(); };
        h.openMasterInserts = [this] { openInserts (-1); };
        h.openDub = [this] { openDubPanel(); };
        h.toAnalog = [this] { setDesk ("analog"); };
        vp.setViewedComponent (nullptr, false);
        board.reset();
        digital = std::make_unique<DigitalDesk> (console, model, std::move (h));
        vp.setViewedComponent (digital.get(), false);
        resized();
        return;
    }
    if (digital != nullptr) { vp.setViewedComponent (nullptr, false); digital.reset(); }
    board = std::make_unique<Board> (*this);
    auto& b = *board;
    for (int i = 0; i < 6; ++i) b.addAndMakeVisible (b.vus.add (new Vu()));
    int x = 0;
    const int top = b.stripTop, H = 1189;
    auto& M = model;

    // ---------------------------------------------------------------- canales
    for (int idx = 0; idx < (int) M.ch.size(); ++idx)
    {
        auto& C = M.ch[(size_t) idx];
        auto* st = b.strips.add (new Strip (StripKind::channel, C.colour));
        b.addAndMakeVisible (st);
        st->setBounds (x, top, 84, H); x += 84;
        auto& s = C.s;
        auto ch = [this, idx] { channelChanged (idx); };
        auto knob = [&] (Knob::Spec sp, float v, std::function<void (float)> f, int kx, int ky) { st->add (new Knob (std::move (sp), v, std::move (f)), kx, ky, 40, 48); };
        const String num (idx + 1);
        const int nw = GlyphArrangement::getStringWidth (monoFont (11, true), num) + 14;
        st->add (new NumPlate (num, Colour (0xffe9e4d2), Colour (0xff1b1b1b)), 42 - nw / 2, 5, nw, 13);
        auto* pad = st->add (new Switch ("PAD", "pad", s.pad, [&s, ch] { s.pad = ! s.pad; ch(); return s.pad; }, 8), 13, 21, 32, 40);
        pad->setTooltip (CharPointer_UTF8 ("Atenuador de entrada \xe2\x88\x92" "30 dB"));
        st->ol = st->add (new Dot (Dot::ol), 62, 36, 11, 11);
        st->ol->setHelpText ("OL");
        knob (K ("GAIN", -20, 20, 0, Colour (0xff8e9096), fmtDb, false, true, "Ganancia de entrada (trim)"), s.trim, [&s, ch] (float v) { s.trim = v; ch(); }, 3, 62);
        knob (K ("TUBE", 0, 100, 20, Colour (0xffd9772b), [] (float v) { return offOr (v, String (roundToInt (v))); }, false, false,
                 CharPointer_UTF8 ("Previo a v\xc3\xa1lvulas: arm\xc3\xb3nicos pares, compresi\xc3\xb3n suave y cuerpo de transformador")), s.tube, [&s, ch] (float v) { s.tube = v; ch(); }, 42, 62);
        auto* gs = st->add (new Sect ("GATE"), 3, 114, 78, 14); gs->textRight = 33;
        auto* gin = st->add (new Switch ("IN", "lit", s.gate, [&s, ch] { s.gate = ! s.gate; ch(); return s.gate; }, 7.5f), 38, 117, 24, 11);
        gin->setTooltip (CharPointer_UTF8 ("Puerta de ruido del canal: silencia el ruido y las fugas entre golpes"));
        st->gate = st->add (new Dot (Dot::gate), 67, 116, 13, 13);
        knob (K ("THR", -80, 0, -45, Colour (0xff4caf50), [] (float v) { return String (roundToInt (v)); }, false, false, "Umbral de la puerta (dB)"), s.gThr, [&s, ch] (float v) { s.gThr = v; ch(); }, 3, 129);
        knob (K ("RANGE", -80, 0, -60, Colour (0xff4caf50), [] (float v) { return v <= -79.5f ? String (CharPointer_UTF8 ("\xe2\x88\x92\xe2\x88\x9e")) : String (roundToInt (v)); }, false, false,
                 CharPointer_UTF8 ("Cu\xc3\xa1nto aten\xc3\xba" "a cuando est\xc3\xa1 cerrada")), s.gRng, [&s, ch] (float v) { s.gRng = v; ch(); }, 42, 129);
        knob (K ("REL", 5, 2000, 150, Colour (0xff4caf50), [] (float v) { return v >= 1000 ? String (v / 1000, 1) + "s" : String (roundToInt (v)); }, true, false,
                 CharPointer_UTF8 ("Liberaci\xc3\xb3n (ms)")), s.gRel, [&s, ch] (float v) { s.gRel = v; ch(); }, 22, 178);
        auto* es = st->add (new Sect ("EQ"), 3, 230, 78, 14); es->textRight = 34;
        st->add (new Switch ("IN", "lit", s.eq, [&s, ch] { s.eq = ! s.eq; ch(); return s.eq; }, 7.5f), 39, 233, 24, 11)->setTooltip ("Activar/desactivar el ecualizador");
        knob (K ("HIGH", -15, 15, 0, Colour (0xffc8452f), fmtDb, false, true, CharPointer_UTF8 ("Agudos (\xc2\xb1" "15 dB)")), s.hf, [&s, ch] (float v) { s.hf = v; ch(); }, 3, 245);
        knob (K ("HF", 3000, 16000, 12000, Colour (0xffc8452f), fmtHz, true, false, "Frecuencia de agudos: 3 - 16 kHz"), s.hff, [&s, ch] (float v) { s.hff = v; ch(); }, 42, 245);
        knob (K ("MID", -18, 18, 0, Colour (0xff3f8f5a), fmtDb, false, true, CharPointer_UTF8 ("Medios (\xc2\xb1" "18 dB) con Q proporcional")), s.mid, [&s, ch] (float v) { s.mid = v; ch(); }, 3, 294);
        knob (K ("FREQ", 150, 8000, 1000, Colour (0xff3f8f5a), fmtHz, true, false, "Frecuencia de medios: 150 Hz - 8 kHz"), s.midf, [&s, ch] (float v) { s.midf = v; ch(); }, 42, 294);
        knob (K ("LOW", -15, 15, 0, Colour (0xff2f5f9a), fmtDb, false, true, CharPointer_UTF8 ("Graves (\xc2\xb1" "15 dB)")), s.lf, [&s, ch] (float v) { s.lf = v; ch(); }, 3, 343);
        knob (K ("LF", 30, 400, 80, Colour (0xff2f5f9a), fmtHz, true, false, "Frecuencia de graves: 30 - 400 Hz"), s.lff, [&s, ch] (float v) { s.lff = v; ch(); }, 42, 343);
        knob (K ("COLOR", 0, 100, 35, Colour (0xffb8862f), [] (float v) { return offOr (v, String (roundToInt (v))); }, false, false,
                 "Color del EQ: inductores y transformador. 0 = limpio"), s.eqColor, [&s, ch] (float v) { s.eqColor = v; ch(); }, 22, 392);
        st->add (new Sect (CharPointer_UTF8 ("BITS \xc2\xb7 RATE")), 3, 444, 78, 13);
        st->add (new Select ({ "BITS", "16 bit", "12 bit", "10 bit", "8 bit", "6 bit" }, { "0", "16", "12", "10", "8", "6" }, String (roundToInt (s.bits)),
                             [&s, ch] (const String& v) { s.bits = v.getFloatValue(); ch(); }), 4, 459, 38, 14)->setTooltip ("Resolucion (sonido de sampler)");
        st->add (new Select ({ "RATE", "32 kHz", "26 kHz", "22 kHz", "16 kHz", "11 kHz", "8 kHz" }, { "0", "32000", "26040", "22050", "16000", "11025", "8000" }, String (roundToInt (s.srate)),
                             [&s, ch] (const String& v) { s.srate = v.getFloatValue(); ch(); }), 43, 459, 38, 14)->setTooltip ("Frecuencia de muestreo de la pista");
        st->add (new Sect (CharPointer_UTF8 ("FILTER \xc2\xb7 FX")), 3, 479, 78, 13);
        knob (K ("LPF", 150, 20000, 20000, Colour (0xff7a5cc8), [] (float v) { return v >= 19500 ? String ("OFF") : fmtHz (v); }, true, false, "Filtro paso bajo (barrido tipo dub)"), s.lpf, [&s, ch] (float v) { s.lpf = v; ch(); }, 3, 493);
        knob (K ("RES", 0.5f, 15, 0.7f, Colour (0xff7a5cc8), [] (float v) { return String (v, 1); }, true, false, "Resonancia del filtro"), s.res, [&s, ch] (float v) { s.res = v; ch(); }, 42, 493);
        knob (K ("PHASER", 0, 100, 0, Colour (0xff2a9d9a), [] (float v) { return offOr (v, String (roundToInt (v)) + "%"); }, false, false, "Cantidad de phaser"), s.ph, [&s, ch] (float v) { s.ph = v; ch(); }, 3, 542);
        knob (K ("RATE", 0.05f, 8, 0.5f, Colour (0xff2a9d9a), [] (float v) { return String (v, 2); }, true, false, "Velocidad del phaser (Hz)"), s.phRate, [&s, ch] (float v) { s.phRate = v; ch(); }, 42, 542);
        knob (K ("FLANGER", 0, 100, 0, Colour (0xff3a7fc8), [] (float v) { return offOr (v, String (roundToInt (v)) + "%"); }, false, false, "Cantidad de flanger"), s.fl, [&s, ch] (float v) { s.fl = v; ch(); }, 3, 591);
        knob (K ("RATE", 0.03f, 5, 0.25f, Colour (0xff3a7fc8), [] (float v) { return String (v, 2); }, true, false, "Velocidad del flanger (Hz)"), s.flRate, [&s, ch] (float v) { s.flRate = v; ch(); }, 42, 591);
        st->add (new Sect ("INSERT"), 3, 643, 78, 13);
        auto* is = st->add (new InsertSlots(), 3, 657, 78, 46);
        for (auto& it : s.ins)
            if (it.isNative()) is->lines.push_back ({ String (rtc::nativeDef (it.native)->name).upToFirstOccurrenceOf (CharPointer_UTF8 (" \xc2\xb7"), false, false), it.bypass ? 2 : 1 });
        if (s.ins.size() > 2) is->more = "+" + String ((int) s.ins.size() - 2) + String (CharPointer_UTF8 (" m\xc3\xa1s"));
        is->onClick = [this, idx] { openInserts (idx); };
        is->setTooltip ("Inserts RT de " + C.name + ": clic para elegir efectos");
        st->add (new Sect ("AUX"), 3, 707, 78, 13);
        knob (K ("REVERB", 0, 10, 0, Colour (0xffd6a21e), [] (float v) { return String (v, 1); }, false, false, CharPointer_UTF8 ("Env\xc3\xado EFFECT (post-fader) \xe2\x86\x92 retorno 1: reverb")), s.efx, [&s, ch] (float v) { s.efx = v; ch(); }, 3, 721);
        knob (K ("ECHO", 0, 10, 0, Colour (0xffd6a21e), [] (float v) { return String (v, 1); }, false, false, CharPointer_UTF8 ("Env\xc3\xado FOLDBACK (pre-fader) \xe2\x86\x92 retorno 2: eco a tempo")), s.fb, [&s, ch] (float v) { s.fb = v; ch(); }, 42, 721);
        knob (K ("PAN", -1, 1, 0, Colour (0xffe9e4d2), fmtPan, false, true, "Paneo"), s.pan, [&s, ch] (float v) { s.pan = v; ch(); }, 22, 770);
        st->add (new Switch ("1-2", "bus", s.b12, [this, &s, ch] { s.b12 = ! s.b12; ch(); MessageManager::callAsync ([sp = SafePointer<ConsoleView> (this)] { if (sp) sp->repaint(); }); return s.b12; }, 8), 3, 822, 25, 16)->setTooltip ("Enviar al par de grupos 1-2");
        st->add (new Switch ("3-4", "bus", s.b34, [&s, ch] { s.b34 = ! s.b34; ch(); return s.b34; }, 8), 30, 822, 25, 16)->setTooltip ("Enviar al par de grupos 3-4");
        st->add (new Switch ("L-R", "bus", s.blr, [&s, ch] { s.blr = ! s.blr; ch(); return s.blr; }, 8), 57, 822, 25, 16)->setTooltip ("Enviar directo al bus estereo");
        st->add (new Switch ("MUTE", "mute", s.mute, [&s, ch] { s.mute = ! s.mute; ch(); return s.mute; }, 7.5f), 4, 842, 25, 17)->setTooltip ("Silenciar el canal");
        auto* solo = st->add (new Switch ("SOLO", "solo", s.solo, [this, &s, ch] {
            if (ModifierKeys::currentModifiers.isAltDown())
            {
                for (auto& c2 : model.ch) c2.s.solo = false;
                for (int k = 0; k < (int) model.ch.size(); ++k) console.setChannel (k, model.ch[(size_t) k].s);
                if (onChanged) onChanged();
                MessageManager::callAsync ([sp = SafePointer<ConsoleView> (this)] { if (sp) sp->rebuild(); });
                return false;
            }
            s.solo = ! s.solo; ch(); return s.solo; }, 7.5f), 30, 842, 25, 17);
        solo->setTooltip ("Solo (Alt+clic: quita todos los solos)");
        st->add (new Switch ("PFL", "pfl", s.pfl, [&s, ch] { s.pfl = ! s.pfl; ch(); return s.pfl; }, 7.5f), 56, 842, 25, 17)->setTooltip ("Escucha pre-fader (no cambia la mezcla exportada)");
        auto* sc = st->add (new Scribble (C.name + (C.role == "original" ? " REF" : ""), C.colour, false), 3, 864, 78, 20);
        if (C.tip.isNotEmpty()) sc->setTooltip (C.tip);
        if (C.tools)
        {
            st->add (new Switch ("AUD", "plain", false, [this, idx] { if (onAud) onAud (idx); return false; }, 7), 2, 887, 25, 13)->setTooltip ("Editar el audio de este canal");
            if (C.role != "original")
            {
                st->add (new Switch ("MIDI", "plain", false, [this, idx] { if (onMidi) onMidi (idx); return false; }, 7), 29, 887, 25, 13)->setTooltip ("Editar las notas (piano roll)");
                st->add (new Switch ("INST", "plain", false, [this, idx] { if (onInst) onInst (idx); return false; }, 7), 57, 887, 25, 13)->setTooltip ("Instrumento que toca las notas de esta pista");
            }
        }
        st->add (new Scale(), 13, 905, 16, 260);
        st->fdb = st->add (new DbBox(), 20, 1169, 44, 13);
        auto showDb = [fdb = st->fdb, &s] { fdb->text = s.vol <= -59.9f ? String (CharPointer_UTF8 ("-\xe2\x88\x9e")) : fmtDb (s.vol); fdb->repaint(); };
        showDb();
        st->fader = st->add (new Fader (s.vol, C.colour, [&s, ch, showDb] (float v) { s.vol = v; showDb(); ch(); }), 32, 905, 28, 260);
        st->led = st->add (new Led(), 63, 905, 8, 260);
    }

    // ---------------------------------------------------------------- DUB FX
    {
        auto& D = M.m.dubCh;
        auto* st = b.strips.add (new Strip (StripKind::dub, Colour (0xffffd23f)));
        b.addAndMakeVisible (st);
        st->setBounds (x, top, 84, H); x += 84;
        auto mc = [this] { masterChanged(); };
        st->add (new NumPlate ("DUB", Colour (0xffffd23f), Colour (0xff1b1b1b)), 26, 5, 34, 13);
        st->add (new Switch ("PANEL", "lit", false, [this] { openDubPanel(); return dubWin != nullptr; }, 8), 13, 21, 60, 16)->setTooltip ("Abre el rack DUB FX (sirenas, golpes, eco)");
        st->add (new Sect ("EQ"), 5, 41, 76, 13);
        st->add (new Knob (K ("HIGH", -12, 12, 0, Colour (0xffc8452f), fmtDb, false, true), D.hf, [&D, mc] (float v) { D.hf = v; mc(); }), 23, 55, 40, 48);
        st->add (new Knob (K ("LOW", -12, 12, 0, Colour (0xff2f5f9a), fmtDb, false, true), D.lf, [&D, mc] (float v) { D.lf = v; mc(); }), 23, 104, 40, 48);
        st->add (new Knob (K ("LPF", 150, 20000, 20000, Colour (0xff7a5cc8), [] (float v) { return v >= 19500 ? String ("OFF") : fmtHz (v); }, true, false, "Barrido de filtro sobre todo el dub"),
                           D.lpf, [&D, mc] (float v) { D.lpf = v; mc(); }), 23, 153, 40, 48);
        st->add (new Sect ("ECO"), 5, 205, 76, 13);
        st->add (new Knob (K ("FEEDBK", 0, 0.97f, 0.6f, Colour (0xffd6a21e), [] (float v) { return String (roundToInt (v * 100)) + "%"; }, false, false, "Repeticiones del eco dub"),
                           M.m.dub.fb, [this, mc] (float v) { model.m.dub.fb = v; mc(); }), 23, 219, 40, 48);
        st->add (new Knob (K ("PAN", -1, 1, 0, Colour (0xffe9e4d2), fmtPan, false, true), D.pan, [&D, mc] (float v) { D.pan = v; mc(); }), 23, 268, 40, 48);
        st->add (new Switch ("MUTE", "mute", D.mute, [&D, mc] { D.mute = ! D.mute; mc(); return D.mute; }, 8.5f), 25, 857, 36, 18)->setTooltip ("Silenciar el dub");
        st->add (new Scribble ("DUB FX", Colour (0xffffd23f), false), 4, 880, 78, 20);
        st->add (new Scale(), 14, 905, 16, 260);
        st->fdb = st->add (new DbBox(), 21, 1169, 44, 13);
        auto showDb = [fdb = st->fdb, &D] { fdb->text = D.vol <= -59.9f ? String (CharPointer_UTF8 ("-\xe2\x88\x9e")) : fmtDb (D.vol); fdb->repaint(); };
        showDb();
        st->fader = st->add (new Fader (D.vol, Colour (0xffffd23f), [&D, mc, showDb] (float v) { D.vol = v; showDb(); mc(); }), 33, 905, 28, 260);
        st->led = st->add (new Led(), 64, 905, 8, 260);
    }

    // ---------------------------------------------------------------- grupos
    for (int gi = 0; gi < 4; ++gi)
    {
        auto& G = M.m.groups[gi];
        auto* st = b.strips.add (new Strip (StripKind::group, Colour (0xffe9e4d2)));
        b.addAndMakeVisible (st);
        st->setBounds (x, top, 84, H); x += 84;
        auto mc = [this] { masterChanged(); };
        st->add (new NumPlate ("G" + String (gi + 1), Colour (0xffc8452f), Colours::white), 28, 5, 27, 13);
        st->add (new Label2 ("GROUP " + String (gi + 1), uiFont (9, true), Colour (0xffe9e4d2), 1), 12, 25, 60, 11);
        int n = 0;
        for (auto& c : M.ch) if (gi < 2 ? c.s.b12 : c.s.b34) ++n;
        st->add (new Label2 (n ? String (n) + " canal" + (n > 1 ? "es" : "") : String ("sin canales"), monoFont (9), Colour (0xff8f8b7e)), 4, 37, 76, 10);
        st->add (new Knob (K ("PAN", -1, 1, gi % 2 ? 1.0f : -1.0f, Colour (0xffe9e4d2), fmtPan, false, true, "Paneo del grupo " + String (gi + 1) + " en el bus estereo"),
                           G.pan, [&G, mc] (float v) { G.pan = v; mc(); }), 22, 52, 40, 48);
        // procesado del grupo: filtros, EQ, compresor e inserts
        auto gk = [&] (Knob::Spec sp, float v, std::function<void (float)> f, int kx, int ky) { st->add (new Knob (std::move (sp), v, std::move (f)), kx, ky, 40, 48); };
        st->add (new Sect ("FILTER"), 3, 104, 78, 13);
        gk (K ("HPF", 20, 1000, 20, Colour (0xff7a5cc8), [] (float v) { return v <= 20.5f ? String ("OFF") : fmtHz (v); }, true, false, "Filtro paso alto del grupo"), G.hpf, [&G, mc] (float v) { G.hpf = v; mc(); }, 3, 118);
        gk (K ("LPF", 1000, 20000, 20000, Colour (0xff7a5cc8), [] (float v) { return v >= 19500 ? String ("OFF") : fmtHz (v); }, true, false, "Filtro paso bajo del grupo"), G.lpf, [&G, mc] (float v) { G.lpf = v; mc(); }, 42, 118);
        st->add (new Sect ("EQ"), 3, 170, 78, 13);
        gk (K ("HIGH", -15, 15, 0, Colour (0xffc8452f), fmtDb, false, true), G.hf, [&G, mc] (float v) { G.hf = v; mc(); }, 3, 184);
        gk (K ("HF", 2000, 16000, 10000, Colour (0xffc8452f), fmtHz, true), G.hff, [&G, mc] (float v) { G.hff = v; mc(); }, 42, 184);
        gk (K ("MID", -15, 15, 0, Colour (0xff3f8f5a), fmtDb, false, true), G.mid, [&G, mc] (float v) { G.mid = v; mc(); }, 3, 233);
        gk (K ("FREQ", 150, 8000, 1000, Colour (0xff3f8f5a), fmtHz, true), G.midf, [&G, mc] (float v) { G.midf = v; mc(); }, 42, 233);
        gk (K ("LOW", -15, 15, 0, Colour (0xff2f5f9a), fmtDb, false, true), G.lf, [&G, mc] (float v) { G.lf = v; mc(); }, 3, 282);
        gk (K ("LF", 30, 400, 100, Colour (0xff2f5f9a), fmtHz, true), G.lff, [&G, mc] (float v) { G.lff = v; mc(); }, 42, 282);
        auto* cs = st->add (new Sect ("COMP"), 3, 334, 78, 14); cs->textRight = 36;
        st->add (new Switch ("IN", "lit", G.cOn, [&G, mc] { G.cOn = ! G.cOn; mc(); return G.cOn; }, 7.5f), 40, 337, 24, 11)->setTooltip ("Compresor del grupo (RMS, rodilla suave)");
        gk (K ("THR", -40, 0, -18, Colour (0xff8e9096), [] (float v) { return String (roundToInt (v)); }), G.cThr, [&G, mc] (float v) { G.cThr = v; mc(); }, 3, 349);
        gk (K ("RATIO", 1, 10, 3, Colour (0xff8e9096), [] (float v) { return String (v, 1) + ":1"; }), G.cRatio, [&G, mc] (float v) { G.cRatio = v; mc(); }, 42, 349);
        gk (K ("ATT", 0.1f, 100, 10, Colour (0xff8e9096), [] (float v) { return String (v, v < 10 ? 1 : 0); }, true), G.cAtt, [&G, mc] (float v) { G.cAtt = v; mc(); }, 3, 398);
        gk (K ("REL", 10, 1500, 150, Colour (0xff8e9096), [] (float v) { return String (roundToInt (v)); }, true), G.cRel, [&G, mc] (float v) { G.cRel = v; mc(); }, 42, 398);
        gk (K ("GAIN", 0, 18, 0, Colour (0xff8e9096), [] (float v) { return "+" + String (v, 1); }), G.cMk, [&G, mc] (float v) { G.cMk = v; mc(); }, 22, 447);
        st->add (new Sect ("INSERT"), 3, 500, 78, 13);
        auto* gis = st->add (new InsertSlots(), 3, 514, 78, 46);
        for (auto& it : G.ins)
            if (it.isNative()) gis->lines.push_back ({ String (rtc::nativeDef (it.native)->name).upToFirstOccurrenceOf (CharPointer_UTF8 (" \xc2\xb7"), false, false), it.bypass ? 2 : 1 });
        if (G.ins.size() > 2) gis->more = "+" + String ((int) G.ins.size() - 2) + String (CharPointer_UTF8 (" m\xc3\xa1s"));
        gis->onClick = [this, gi] { openInserts (-2 - gi); };
        gis->setTooltip ("Inserts RT del grupo " + String (gi + 1));
        st->add (new Scribble ("GRP " + String (gi + 1), Colour (0xffc8452f), true), 3, 879, 78, 21);
        st->add (new Scale(), 19, 905, 16, 260);
        st->fdb = st->add (new DbBox(), 20, 1169, 44, 13);
        auto showDb = [fdb = st->fdb, &G] { fdb->text = G.vol <= -59.9f ? String (CharPointer_UTF8 ("-\xe2\x88\x9e")) : fmtDb (G.vol); fdb->repaint(); };
        showDb();
        st->fader = st->add (new Fader (G.vol, Colour (0xffe9e4d2), [&G, mc, showDb] (float v) { G.vol = v; showDb(); mc(); }), 38, 905, 28, 260);
    }

    // ---------------------------------------------------------------- master
    {
        auto& m = M.m;
        auto* st = b.strips.add (new Strip (StripKind::master, Colour (0xffff4d3d)));
        b.addAndMakeVisible (st);
        st->setBounds (x, top, 180, H); x += 180;
        auto mc = [this] { masterChanged(); };
        auto knob = [&] (Knob::Spec sp, float v, std::function<void (float)> f, int kx, int ky) { st->add (new Knob (std::move (sp), v, std::move (f)), kx, ky, 40, 48); };
        st->add (new NumPlate ("MASTER", Colour (0xffc8452f), Colours::white, 2), 54, 5, 74, 13);
        st->add (new Sect ("ANALOG SUM"), 5, 24, 172, 13);
        knob (K ("ANALOG", 0, 100, 30, Colour (0xffd9772b), [] (float v) { return offOr (v, String (roundToInt (v))); }, false, false,
                 CharPointer_UTF8 ("Color de la suma anal\xc3\xb3gica: v\xc3\xa1lvula, transformador y diafon\xc3\xad" "a sutil")), m.analog, [&m, mc] (float v) { m.analog = v; mc(); }, 71, 38);
        st->add (new Sect ("MASTER MACHINE"), 5, 90, 172, 13);
        auto litMachine = [&m] (const String&) { return m.machine != "none"; };
        auto* s1 = st->add (new Select (StringArray { String (CharPointer_UTF8 ("Directo (sin m\xc3\xa1quina)")), "Digital 20 bits", "Cinta 1/4\" 15 ips", "Cinta 1/4\" 7,5 ips", "Casete 4 pistas" },
                                        { "none", "digital20", "reel15", "reel75", "cassette" }, m.machine, [&m, mc] (const String& v) { m.machine = v; mc(); }, true), 15, 105, 150, 15);
        auto* s2 = st->add (new Select (StringArray { "Pro (cinta nueva)", String (CharPointer_UTF8 ("Est\xc3\xa1ndar")), "Lo-fi (gastada)" }, { "pro", "std", "lofi" }, m.mQuality,
                                        [&m, mc] (const String& v) { m.mQuality = v; mc(); }, true), 15, 123, 150, 15);
        auto* s3 = st->add (new Select ({ "NR ON", "NR OFF" }, { "true", "false" }, m.mNr ? "true" : "false", [&m, mc] (const String& v) { m.mNr = v == "true"; mc(); }, true), 15, 141, 150, 15);
        for (auto* sel : { s1, s2, s3 }) sel->setLit (litMachine);
        s1->setTooltip (CharPointer_UTF8 ("M\xc3\xa1quina final del m\xc3\xa1ster: se oye en vivo y se imprime al exportar"));
        st->add (new Sect ("AUX MASTER"), 5, 171, 172, 13);
        knob (K ("EFFECT", -30, 10, 0, Colour (0xffd6a21e), [] (float v) { return String (roundToInt (v)) + "dB"; }), m.efxM, [&m, mc] (float v) { m.efxM = v; mc(); }, 28, 185);
        knob (K ("FOLDBK", -30, 10, 0, Colour (0xffd6a21e), [] (float v) { return String (roundToInt (v)) + "dB"; }), m.fbM, [&m, mc] (float v) { m.fbM = v; mc(); }, 114, 185);
        st->add (new Sect (CharPointer_UTF8 ("RETURN 1 \xc2\xb7 REVERB")), 5, 237, 172, 13);
        auto lvl = [] (float v) { return v <= -39.9f ? String ("OFF") : String (roundToInt (v)) + "dB"; };
        knob (K ("LEVEL", -40, 6, 0, Colour (0xff8e9096), lvl), m.ret1, [&m, mc] (float v) { m.ret1 = v; mc(); }, 28, 251);
        knob (K ("PAN", -1, 1, 0, Colour (0xffe9e4d2), fmtPan, false, true), m.ret1pan, [&m, mc] (float v) { m.ret1pan = v; mc(); }, 114, 251);
        st->add (new Sect (CharPointer_UTF8 ("RETURN 2 \xc2\xb7 DELAY")), 5, 303, 172, 13);
        knob (K ("LEVEL", -40, 6, -6, Colour (0xff8e9096), lvl), m.ret2, [&m, mc] (float v) { m.ret2 = v; mc(); }, 28, 317);
        knob (K ("PAN", -1, 1, 0, Colour (0xffe9e4d2), fmtPan, false, true), m.ret2pan, [&m, mc] (float v) { m.ret2pan = v; mc(); }, 114, 317);
        st->add (new Sect ("MONITOR SELECT"), 5, 369, 172, 13);
        struct MonBtns { Switch* b[3] {}; };
        auto mb = std::make_shared<MonBtns>();
        const char* keys[3] = { "stereo", "effect", "foldback" };
        const char* txt[3] = { "STEREO", "EFFECT", "FOLDBK" };
        for (int k = 0; k < 3; ++k)
            mb->b[k] = st->add (new Switch (txt[k], "bus", m.mon == keys[k], [&m, mc, mb, k, keys] {
                m.mon = keys[k]; mc();
                for (int j = 0; j < 3; ++j) if (j != k) mb->b[j]->setOn (false);
                return true; }, 8), 11 + k * 54, 386, 52, 16);
        knob (K ("SOLO", -20, 10, 0, Colour (0xffe07a1f), [] (float v) { return String (roundToInt (v)) + "dB"; }, false, false, "Nivel de escucha PFL"), m.soloLvl, [&m, mc] (float v) { m.soloLvl = v; mc(); }, 36, 403);
        st->pflLed = st->add (new Dot (Dot::pfl), 136, 421, 13, 13);
        st->add (new Sect ("REFERENCE"), 5, 455, 172, 13);
        {
            struct RefName : public Component
            {
                String text; std::function<void()> onClick;
                void paint (Graphics& g) override
                {
                    g.setColour (Colour (0xff0c0c0d)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 3);
                    g.setColour (Colours::black); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 3, 1);
                    g.setColour (Colour (0xff7dffb0)); g.setFont (monoFont (9.5f));
                    g.drawText (text, getLocalBounds().reduced (5, 0), Justification::centredLeft, true);
                }
                void mouseUp (const MouseEvent&) override { if (onClick) onClick(); }
            };
            auto* rn = st->add (new RefName(), 15, 470, 150, 17);
            rn->text = model.referenceName.isNotEmpty() ? model.referenceName : String (CharPointer_UTF8 ("\xe2\x80\x94 sin referencia \xe2\x80\x94"));
            rn->onClick = [this] { if (onReference) onReference(); };
            rn->setMouseCursor (MouseCursor::PointingHandCursor);
            st->add (new Switch (isAB && isAB() ? "B: REF" : "A/B", "bus", isAB && isAB(), [this] { if (onAB) onAB(); return isAB ? isAB() : false; }, 8), 15, 490, 49, 16)
                ->setTooltip ("Escucha la referencia (al mismo volumen) en lugar de tu mezcla");
            st->add (new Switch ("MATCH", "lit", false, [this] { if (onMatch) onMatch(); return false; }, 8), 66, 490, 49, 16)
                ->setTooltip ("Analiza tu mezcla y la referencia y ajusta un EQ de 10 bandas + ganancia en el master");
            st->add (new Switch ("EQ IN", "lit", false, [] { return false; }, 8), 117, 490, 49, 16)->enabled = false;
        }
        st->add (new Sect ("MASTER INSERT"), 5, 510, 172, 13);
        auto* is = st->add (new InsertSlots(), 15, 524, 150, 46);
        for (auto& it : m.ins)
            if (it.isNative()) is->lines.push_back ({ rtc::nativeDef (it.native)->name, it.bypass ? 2 : 1 });
        if (m.ins.size() > 2) is->more = "+" + String ((int) m.ins.size() - 2) + String (CharPointer_UTF8 (" m\xc3\xa1s"));
        is->onClick = [this] { openInserts (-1); };
        is->setTooltip (CharPointer_UTF8 ("Inserts del m\xc3\xa1ster: clic para elegir efectos"));
        st->add (new Scribble ("STEREO", Colour (0xffc8452f), true), 52, 604, 78, 21);
        st->ledL = st->add (new Led(), 57, 630, 8, 260);
        st->add (new Scale(), 68, 630, 16, 260);
        st->fdb = st->add (new DbBox(), 69, 894, 44, 13);
        auto showDb = [fdb = st->fdb, &m] { fdb->text = m.vol <= -59.9f ? String (CharPointer_UTF8 ("-\xe2\x88\x9e")) : fmtDb (m.vol); fdb->repaint(); };
        showDb();
        st->fader = st->add (new Fader (m.vol, Colour (0xffff4d3d), [&m, mc, showDb] (float v) { m.vol = v; showDb(); mc(); }), 87, 630, 28, 260);
        st->ledR = st->add (new Led(), 118, 630, 8, 260);
    }
    const int width = jmax (x, 900);
    b.setSize (width, top + H + 4);
    b.layoutBridge();
    vp.setViewedComponent (board.get(), false);
    resized();
}

void ConsoleView::paint (Graphics& g)
{
    g.fillAll (Colour (0xff161618));
    if (! barItems.isEmpty())
    {
        auto bar = getLocalBounds().withHeight (32).toFloat();
        g.setGradientFill (ColourGradient::vertical (Colour (0xff2a2b2f), 0, Colour (0xff1c1d20), bar.getBottom()));
        g.fillRect (bar);
        g.setColour (Colours::black); g.fillRect (bar.withTop (bar.getBottom() - 1));
    }
}

void ConsoleView::resized()
{
    const bool bar = showTransport ? showTransport() : true;
    int x = 8;
    for (int i = 0; i < barItems.size(); ++i)
    {
        auto* c = barItems[i];
        const bool transport = i <= 3;
        c->setVisible ((bar || ! transport) && (c->getComponentID() != "rt8" || topUnit != nullptr));
        if (! c->isVisible()) continue;
        const auto id = c->getComponentID();
        const int w = i <= 2 ? 30 : i == 3 ? 130 : i == 4 ? 60 : id == "autoRec" ? 58 : id == "autoInfo" ? 140 : id == "rt8" ? 44 : id == "desk" ? 56 : 96;
        c->setBounds (x, 6, w, 20);
        x += w + 6;
    }
    auto area = getLocalBounds().withTrimmedTop (32);
    if (topUnit != nullptr)
    {
        topUnit->setVisible (topUnitShown);
        if (topUnitShown) topUnit->setBounds (area.removeFromTop (topUnitH).reduced (6, 2).withWidth (jmin (area.getWidth() - 12, 1190)));
    }
    vp.setBounds (area.reduced (6, 4));
}

void ConsoleView::timerCallback()
{
    autoTick (isPlaying ? isPlaying() : false);
    if (digital != nullptr)
    {
        if (barItems.size() > 3)
            if (auto* t = dynamic_cast<DbBox*> (barItems[3])) { const auto txt = timeText ? timeText() : String(); if (txt != t->text) { t->text = txt; t->repaint(); } }
        digital->tick (isPlaying ? isPlaying() : true);
        return;
    }
    if (board == nullptr) return;
    // reloj del transporte
    if (barItems.size() > 3)
        if (auto* t = dynamic_cast<DbBox*> (barItems[3]))
        {
            const auto txt = timeText ? timeText() : String();
            if (txt != t->text) { t->text = txt; t->repaint(); }
        }
    if (barItems.size() > 2)
        if (auto* l = dynamic_cast<Switch*> (barItems[2])) l->setOn (isLooping ? isLooping() : false);
    const bool playing = isPlaying ? isPlaying() : true;
    auto& b = *board;
    int ci = 0;
    bool anyPfl = false;
    for (auto& c : model.ch) anyPfl = anyPfl || c.s.pfl;
    for (auto* st : b.strips)
    {
        if (st->kind == StripKind::channel)
        {
            if (st->led) st->led->push (console.chPost[ci].takePeak());
            if (st->ol) st->ol->set (console.chPre[ci].takePeak() > 0.7f ? 1 : 0);
            if (st->gate)
            {
                const bool on = isPositiveAndBelow (ci, (int) model.ch.size()) && model.ch[(size_t) ci].s.gate && playing;
                st->gate->set (on ? (console.gateOpen[ci].load() ? 1 : 2) : 0);
            }
            ++ci;
        }
        else if (st->kind == StripKind::dub) { if (st->led) st->led->push (console.dub.takePeak()); }
        else if (st->kind == StripKind::master)
        {
            const float pl = console.masterL.takePeak(), pr = console.masterR.takePeak();
            if (st->ledL) st->ledL->push (pl);
            if (st->ledR) st->ledR->push (pr);
            b.vus[4]->push (console.masterL.rms.load(), pl, 0.9f);
            b.vus[5]->push (console.masterR.rms.load(), pr, 0.9f);
            if (st->pflLed) st->pflLed->set (anyPfl ? 1 : 0);
        }
    }
    for (int g = 0; g < 4; ++g) b.vus[g]->push (console.groups[g].rms.load(), console.groups[g].takePeak(), 0.7f);
    b.repaintVu (0);
}

// ============================================================================================ panel DUB FX
namespace
{
    class DubPanelComp : public Component
    {
    public:
        DubPanelComp (ConsoleView& v, rtc::Console& c, ConsoleModel& m) : view (v), con (c), model (m) { build(); }
        void build()
        {
            items.clear();
            auto& D = model.m.dub;
            int y = 8;
            auto title = [&] (const String& t) { sects.push_back ({ y, t }); y += 16; };
            auto pads = [&] (const StringArray& kinds, const String& style, bool hold) {
                const int w = (getWidth() > 0 ? getWidth() : 540) - 24;
                const int pw = (w - 5 * 5) / 6;
                for (int i = 0; i < kinds.size(); ++i)
                {
                    const auto k = kinds[i];
                    auto* p = new Switch (rtc::Console::dubKindName (k), "pad2", false, [] { return false; }, 10);
                    auto voice = std::make_shared<int> (0);
                    p->onPress = [this, k, voice, p, hold] { *voice = con.dubStart (k); p->setOn (true);
                        if (! hold) Timer::callAfterDelay (180, [sp = SafePointer<Switch> (p)] { if (sp) sp->setOn (false); }); };
                    if (hold) p->onRelease = [this, voice, p] { con.dubStop (*voice); p->setOn (false); };
                    else p->onRelease = [] {};
                    items.add (p); addAndMakeVisible (p);
                    p->setBounds (12 + i * (pw + 5), y, pw, 40);
                    padStyle[p] = style;
                }
                y += 46;
            };
            auto knobs = [&] (std::vector<std::pair<Knob::Spec, std::pair<float*, float>>> ks) {
                int x = 12;
                for (auto& [sp, ref] : ks)
                {
                    float* target = ref.first;
                    auto* k = new Knob (sp, *target, [this, target] (float v) { *target = v; view.masterChanged(); });
                    items.add (k); addAndMakeVisible (k); k->setBounds (x, y, 40, 48); x += 56;
                }
                y += 52;
            };
            sects.clear();
            title (CharPointer_UTF8 ("SIRENAS \xc2\xb7 mant\xc3\xa9n pulsado"));
            pads (rtc::Console::sirenKinds(), "siren", true);
            knobs ({ { K ("PITCH", -12, 12, 0, Colour (0xffc8452f), [] (float v) { return (v > 0 ? "+" : "") + String (v, 1) + "st"; }, false, true), { &D.pitch, 0 } },
                     { K ("RATE", 0.25f, 4, 1, Colour (0xffc8452f), [] (float v) { return String (CharPointer_UTF8 ("\xc3\x97")) + String (v, 2); }, true), { &D.rate, 0 } },
                     { K ("DEPTH", 0, 2, 1, Colour (0xffc8452f), [] (float v) { return String (CharPointer_UTF8 ("\xc3\x97")) + String (v, 2); }), { &D.depth, 0 } },
                     { K ("LEVEL", -30, 6, -8, Colour (0xff8e9096), [] (float v) { return String (roundToInt (v)) + "dB"; }), { &D.sirenLvl, 0 } } });
            title ("GOLPES");
            pads (rtc::Console::hitKinds(), "hit", false);
            title (CharPointer_UTF8 ("ECO DUB \xc2\xb7 CINTA + MUELLE"));
            {
                const char* times[5] = { "1/8", "1/4", "3/8", "1/2", "3/4" };
                auto group = std::make_shared<std::vector<Switch*>>();
                for (int i = 0; i < 5; ++i)
                {
                    const String tm (times[i]);
                    auto* b = new Switch (tm, "bus", D.time == tm, [this, tm, group, i] {
                        model.m.dub.time = tm; view.masterChanged();
                        for (int j = 0; j < (int) group->size(); ++j) if (j != i) (*group)[(size_t) j]->setOn (false);
                        return true; }, 8);
                    group->push_back (b);
                    items.add (b); addAndMakeVisible (b); b->setBounds (12 + i * 48, y, 44, 18);
                }
                y += 24;
            }
            knobs ({ { K ("FEEDBACK", 0, 0.97f, 0.6f, Colour (0xffd6a21e), [] (float v) { return String (roundToInt (v * 100)) + "%"; }), { &D.fb, 0 } },
                     { K ("TONE", 300, 12000, 2600, Colour (0xffd6a21e), fmtHz, true), { &D.tone, 0 } },
                     { K ("HPF", 20, 2000, 180, Colour (0xffd6a21e), fmtHz, true), { &D.hpf, 0 } },
                     { K ("SPRING", 0, 1, 0.35f, Colour (0xff2a9d9a), [] (float v) { return String (roundToInt (v * 100)) + "%"; }), { &D.spring, 0 } },
                     { K ("RETURN", -40, 6, 0, Colour (0xff8e9096), [] (float v) { return v <= -39.9f ? String ("OFF") : String (roundToInt (v)) + "dB"; }), { &D.ret, 0 } } });
            {
                auto* kill = new Switch ("CORTAR ECO", "pad2", false, [] { return false; }, 10);
                kill->onPress = [this, kill] { con.dubKill (true); kill->setOn (true); };
                kill->onRelease = [this, kill] { con.dubKill (false); kill->setOn (false); };
                kill->setTooltip ("Mientras lo pulsas, el eco deja de repetirse");
                items.add (kill); addAndMakeVisible (kill); kill->setBounds (12, y, 120, 32);
                padStyle[kill] = "hit";
                y += 38;
            }
            title (CharPointer_UTF8 ("THROWS \xc2\xb7 mant\xc3\xa9n para mandar la pista al eco"));
            {
                int i = 0;
                const int w = (getWidth() > 0 ? getWidth() : 540) - 24, pw = (w - 5 * 5) / 6;
                for (int c = 0; c < (int) model.ch.size(); ++c)
                {
                    if (model.ch[(size_t) c].role == "original") continue;
                    auto* p = new Switch (model.ch[(size_t) c].name, "pad2", false, [] { return false; }, 9.5f);
                    p->onPress = [this, c, p] { con.dubThrow (c, true); p->setOn (true); };
                    p->onRelease = [this, c, p] { con.dubThrow (c, false); p->setOn (false); };
                    items.add (p); addAndMakeVisible (p);
                    p->setBounds (12 + (i % 6) * (pw + 5), y + (i / 6) * 37, pw, 32);
                    throwColour[p] = model.ch[(size_t) c].colour;
                    ++i;
                }
                y += ((i + 5) / 6) * 37 + 6;
            }
            totalH = y + 6;
        }
        void paint (Graphics& g) override
        {
            g.fillAll (Colour (0xff1d1e21));
            for (auto& [y, t] : sects)
            {
                const int next = nextSectY (y);
                g.setColour (Colour (0xff141416)); g.fillRoundedRectangle (6.0f, (float) y - 4, (float) getWidth() - 12, (float) (next - y) - 2, 6);
                g.setColour (Colours::black); g.drawRoundedRectangle (6.0f, (float) y - 4, (float) getWidth() - 12, (float) (next - y) - 2, 6, 1);
                g.setColour (Colour (0xffe9e4d2));
                drawSpacedText (g, t, { 12.0f, (float) y, 500, 12 }, uiFont (9, true), 1.5f, Justification::centredLeft);
            }
        }
        void paintOverChildren (Graphics& g) override
        {
            for (auto& [c, style] : padStyle)
            {
                const auto b = c->getBounds().toFloat();
                g.setColour (style == "siren" ? Colour (0xffc8452f) : Colour (0xffd6a21e));
                g.fillRect (b.withTop (b.getBottom() - 3));
            }
            for (auto& [c, col] : throwColour)
            {
                const auto b = c->getBounds().toFloat();
                g.setColour (col); g.fillRect (b.withTop (b.getBottom() - 3));
            }
        }
        int nextSectY (int y) const
        {
            for (auto& [yy, t] : sects) if (yy > y) return yy;
            return totalH;
        }
        int totalH = 400;
    private:
        ConsoleView& view; rtc::Console& con; ConsoleModel& model;
        OwnedArray<Component> items;
        std::vector<std::pair<int, String>> sects;
        std::map<Component*, String> padStyle;
        std::map<Component*, Colour> throwColour;
    };
}

void ConsoleView::openDubPanel()
{
    if (dubWin != nullptr) { delete dubWin.getComponent(); return; }
    auto* comp = new DubPanelComp (*this, console, model);
    comp->setSize (560, 10);
    comp->build();
    comp->setSize (560, comp->totalH);
    auto* w = new InAppWindow ("DUB FX  -  Pulsa y toca: sirenas, golpes, eco de cinta y throws", comp, true, this, false);
    dubWin = w;
}

// ============================================================================================ editor de inserts
namespace
{
    class InsertEditorComp : public Component
    {
    public:
        InsertEditorComp (ConsoleView& v, rtc::Console& c, std::vector<rtc::InsertItem>& list, int channel)
            : view (v), con (c), ins (list), ch (channel) { setSize (720, 200); rebuild(); }

        void rebuild()
        {
            items.clear(); plates.clear();
            int y = 8;
            for (int i = 0; i < (int) ins.size(); ++i)
            {
                auto& it = ins[(size_t) i];
                const auto* def = rtc::nativeDef (it.native);
                if (def == nullptr) continue;
                // cabecera: numero, nombre, bypass, subir, bajar, quitar
                auto* name = new Label2 (String (i + 1) + ".  " + def->name, uiFont (12, true), Colour (0xffe9e4d2));
                addItem (name, 10, y, 420, 20);
                auto* byp = new Switch ("BYPASS", "mute", it.bypass, [this, i] { ins[(size_t) i].bypass = ! ins[(size_t) i].bypass; changed (true); return ins[(size_t) i].bypass; }, 8.5f);
                addItem (byp, 440, y, 62, 20);
                addItem (new Switch (CharPointer_UTF8 ("\xe2\x96\xb2"), "plain", false, [this, i] { if (i > 0) { std::swap (ins[(size_t) i], ins[(size_t) i - 1]); changed (true); } return false; }, 9), 506, y, 26, 20);
                addItem (new Switch (CharPointer_UTF8 ("\xe2\x96\xbc"), "plain", false, [this, i] { if (i + 1 < (int) ins.size()) { std::swap (ins[(size_t) i], ins[(size_t) i + 1]); changed (true); } return false; }, 9), 536, y, 26, 20);
                addItem (new Switch ("QUITAR", "plain", false, [this, i] { ins.erase (ins.begin() + i); changed (true); return false; }, 8.5f), 566, y, 60, 20);
                y += 24;
                // placa con las perillas
                const int rows = ((int) def->params.size() + 9) / 10;
                const int ph = 26 + rows * 54 + 8;
                plates.push_back ({ Rectangle<int> (10, y, getWidth() - 20, ph), def->family, def->name, i });
                int kx = 20, ky = y + 26, k = 0;
                for (auto& pd : def->params)
                {
                    Knob::Spec sp;
                    sp.label = String (pd.key).toUpperCase(); sp.min = pd.min; sp.max = pd.max; sp.def = pd.def; sp.log = pd.log && pd.min > 0;
                    sp.color = Colour (0xffd8d3c2);
                    const auto choices = pd.choices; const String unit (pd.unit);
                    sp.fmt = [choices, unit] (float v) {
                        if (! choices.isEmpty()) return choices[jlimit (0, choices.size() - 1, roundToInt (v))];
                        const float a = std::abs (v);
                        return String (v, a >= 100 ? 0 : a >= 10 ? 1 : 2) + unit;
                    };
                    const String key (pd.key);
                    auto* kn = new Knob (sp, it.get (key), [this, i, key] (float v) { ins[(size_t) i].p[key] = v; changed (false); });
                    addItem (kn, kx, ky, 40, 48);
                    kx += 62; ++k;
                    if (k % 10 == 0) { kx = 20; ky += 54; }
                }
                y += ph + 10;
            }
            // anadir
            addItem (new Label2 (CharPointer_UTF8 ("A\xc3\xb1" "adir efecto RT:"), uiFont (11, true), Colour (0xffb9b39f)), 10, y + 2, 120, 18);
            int ax = 130, ay = y;
            for (auto& d : rtc::nativeDefs())
            {
                const String id (d.id);
                auto* b = new Switch (id.toUpperCase(), "plain", false, [this, id] {
                    rtc::InsertItem it; it.native = id;
                    ins.push_back (it); changed (true); return false; }, 8);
                b->setTooltip (d.name);
                addItem (b, ax, ay, 62, 20);
                ax += 66;
                if (ax > getWidth() - 70) { ax = 130; ay += 24; }
            }
            totalH = ay + 32;
            setSize (getWidth(), totalH);
        }

        void paint (Graphics& g) override
        {
            g.fillAll (Colour (0xff1a1c20));
            for (auto& p : plates)
            {
                Colour a (0xff333333), b (0xff1c1c1c), brand (0xffe9e4d2);
                if (String (p.family) == "dyn") { a = Colour (0xff2b2d33); b = Colour (0xff17181c); brand = Colour (0xffcfd6e4); }
                else if (String (p.family) == "eq") { a = Colour (0xff4a5a6e); b = Colour (0xff2c3746); brand = Colour (0xfff2e6c9); }
                else if (String (p.family) == "space") { a = Colour (0xff24403a); b = Colour (0xff142621); brand = Colour (0xffbff3e2); }
                else if (String (p.family) == "mod") { a = Colour (0xff3d2c52); b = Colour (0xff221832); brand = Colour (0xffe6d2ff); }
                else if (String (p.family) == "sat") { a = Colour (0xff5a2a22); b = Colour (0xff321511); brand = Colour (0xffffd9c9); }
                const auto r = p.r.toFloat();
                DropShadow (Colour (0x88000000), 6, { 0, 2 }).drawForRectangle (g, p.r);
                g.setGradientFill (ColourGradient::vertical (a, r.getY(), b, r.getBottom()));
                g.fillRoundedRectangle (r, 7);
                g.setColour (Colours::black); g.drawRoundedRectangle (r.reduced (0.5f), 7, 1);
                for (float sx : { r.getX() + 6, r.getRight() - 13 })
                {
                    ColourGradient sg (Colour (0xffdddddd), sx + 2, r.getY() + 9, Colour (0xff222222), sx + 7, r.getY() + 14, true);
                    g.setGradientFill (sg); g.fillEllipse (sx, r.getY() + 7, 7, 7);
                }
                const String nm (p.name);
                g.setColour (brand);
                drawSpacedText (g, nm.upToFirstOccurrenceOf (CharPointer_UTF8 (" \xc2\xb7"), false, false).toUpperCase(), { r.getX() + 18, r.getY() + 4, 220, 18 }, uiFont (11, true), 1.5f, Justification::centredLeft);
                g.setColour (brand.withAlpha (0.75f)); g.setFont (uiFont (10, false));
                g.drawText (nm.fromFirstOccurrenceOf (CharPointer_UTF8 ("\xc2\xb7 "), false, false), Rectangle<float> (r.getX() + 230, r.getY() + 4, r.getWidth() - 300, 18), Justification::centredLeft, true);
                // medidor de reduccion de ganancia
                if (String (p.family) == "dyn")
                {
                    const float gr = con.insertGr (ch, p.index);
                    Rectangle<float> bar (r.getRight() - 150, r.getY() + 9, 90, 7);
                    g.setColour (Colour (0xff0b0b0b)); g.fillRect (bar);
                    const float w = jlimit (0.0f, 1.0f, -gr / 30.0f) * bar.getWidth();
                    g.setGradientFill (ColourGradient::horizontal (Colour (0xffff3b30), bar.getRight() - 90, Colour (0xff3dff6a), bar.getRight()));
                    g.fillRect (bar.withLeft (bar.getRight() - w));
                    g.setColour (Colour (0xffffd23f)); g.setFont (monoFont (9, true));
                    g.drawText (gr > -0.05f ? "0.0" : String (gr, 1), Rectangle<float> (bar.getRight() + 4, bar.getY() - 3, 40, 12), Justification::centredLeft);
                }
            }
        }
        int totalH = 200;
        std::function<void()> onStructure;

    private:
        struct Plate { Rectangle<int> r; const char* family; const char* name; int index; };
        ConsoleView& view; rtc::Console& con; std::vector<rtc::InsertItem>& ins; int ch;
        OwnedArray<Component> items;
        std::vector<Plate> plates;
        void addItem (Component* c, int x, int y, int w, int h) { items.add (c); addAndMakeVisible (c); c->setBounds (x, y, w, h); }
        void changed (bool structure)
        {
            if (ch < 0) view.masterChanged(); else view.channelChanged (ch);
            if (structure)
                MessageManager::callAsync ([sp = SafePointer<InsertEditorComp> (this)] { if (sp != nullptr) { sp->rebuild(); if (sp->onStructure) sp->onStructure(); } });
        }
    };

    class InsertHolder : public Component, private Timer
    {
    public:
        explicit InsertHolder (InsertEditorComp* c) : comp (c)
        {
            addAndMakeVisible (vp);
            vp.setViewedComponent (comp, true);
            vp.setScrollBarsShown (true, false);
            startTimerHz (15);
        }
        void resized() override { vp.setBounds (getLocalBounds()); comp->setSize (jmax (700, getWidth() - 12), comp->totalH); }
        void timerCallback() override { comp->repaint(); }
        InsertEditorComp* comp;
        Viewport vp;
    };
}

void ConsoleView::openInserts (int channel)
{
    if (insWin != nullptr) delete insWin.getComponent();
    auto& list = channel <= -2 ? model.m.groups[-2 - channel].ins : channel < 0 ? model.m.ins : model.ch[(size_t) channel].s.ins;
    const String who = channel <= -2 ? "grupo " + String (-1 - channel) : channel < 0 ? String (CharPointer_UTF8 ("m\xc3\xa1ster")) : model.ch[(size_t) channel].name;
    auto* comp = new InsertEditorComp (*this, console, list, channel);
    comp->onStructure = [sp = SafePointer<ConsoleView> (this)] { if (sp != nullptr) sp->rebuild(); };
    auto* holder = new InsertHolder (comp);
    holder->setSize (740, jlimit (220, 640, comp->totalH + 8));
    insWin = new InAppWindow ("INSERTS RT  -  " + who, holder, true, this, true);
}
}
