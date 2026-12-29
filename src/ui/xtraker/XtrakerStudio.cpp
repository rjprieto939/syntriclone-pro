#include "ui/xtraker/XtrakerStudio.h"
#include "seq/DawExport.h"
#include "core/ProjectsFolder.h"
#include "ui/rtconsole/RtOffline.h"
#include "core/XtrakerEngine.h"
#include "core/AudioEngine.h"
#include "ui/CreateView.h"
#include "ui/ToolWindow.h"
#include "ui/InAppWindow.h"
#include "seq/SampleChannel.h"
#include "seq/Synth.h"
#include "seq/NativeSynths2.h"
#include "seq/LoopCloner.h"
#include "ui/UiPrefs.h"
#include "ui/xtraker/DrumKitBuilder.h"

namespace syntri
{
using namespace juce;
using namespace seq;
using xtk::Engine;

namespace
{
    // colores del tema de la aplicacion (referencias: cambian con el boton COLORES)
    const Colour &bg = theme::background, &panelC = theme::panel, &panel2 = theme::panelLight, &line = theme::bevelLight, &accent = theme::wave, &accent2 = theme::hot,
                 &good = theme::green, &warn = theme::amber, &bad = theme::red;
    const char* pcNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    var obj (std::initializer_list<std::pair<const char*, var>> kv)
    {
        auto* o = new DynamicObject();
        for (auto& p : kv) o->setProperty (p.first, p.second);
        return var (o);
    }

    // ---- catalogo de efectos de Xtraker (mismos tipos y parametros que effects.py)
    struct FxParam { const char* key; const char* label; double mn, mx, def; const char* unit; double skewMid = 0; };
    struct FxType { const char* type; const char* name; std::vector<FxParam> params; };
    const std::vector<FxType>& fxCatalog()
    {
        static const std::vector<FxType> c {
            { "eq8", "EQ parametrico (8 bandas)", {} },
            { "compressor", "Compresor", { { "threshold", "Umbral", -60, 0, -18, "dB" }, { "ratio", "Ratio", 1, 20, 3, ":1", 4 },
                                            { "attack", "Ataque", 0.1, 100, 10, "ms", 10 }, { "release", "Release", 10, 1000, 120, "ms", 150 },
                                            { "makeup", "Ganancia", 0, 24, 0, "dB" } } },
            { "multiband", "Compresor multibanda", { { "lowX", "Cruce graves", 50, 1000, 200, "Hz", 200 }, { "highX", "Cruce agudos", 1000, 12000, 3000, "Hz", 3000 },
                                                     { "bands.0.threshold", "Graves umbral", -60, 0, -20, "dB" }, { "bands.0.ratio", "Graves ratio", 1, 10, 2.5, ":1" },
                                                     { "bands.1.threshold", "Medios umbral", -60, 0, -20, "dB" }, { "bands.1.ratio", "Medios ratio", 1, 10, 2.5, ":1" },
                                                     { "bands.2.threshold", "Agudos umbral", -60, 0, -20, "dB" }, { "bands.2.ratio", "Agudos ratio", 1, 10, 2.5, ":1" },
                                                     { "makeup", "Ganancia", 0, 18, 0, "dB" } } },
            { "deesser", "De-esser", { { "freq", "Frecuencia", 3000, 12000, 6500, "Hz" }, { "threshold", "Umbral", -60, 0, -30, "dB" }, { "range", "Rango", 0, 24, 12, "dB" } } },
            { "reverb", "Reverb", { { "roomSize", "Sala", 0, 1, 0.5, "" }, { "damping", "Amortiguacion", 0, 1, 0.5, "" }, { "wet", "Efecto", 0, 1, 0.25, "" },
                                    { "dry", "Directo", 0, 1, 0.8, "" }, { "width", "Anchura", 0, 1, 1, "" } } },
            { "delay", "Delay estereo", { { "timeL", "Tiempo L", 1, 2000, 375, "ms", 400 }, { "timeR", "Tiempo R", 1, 2000, 500, "ms", 400 },
                                          { "feedback", "Realimentacion", 0, 0.95, 0.3, "" }, { "mix", "Mezcla", 0, 1, 0.25, "" } } },
            { "saturation", "Saturacion", { { "drive", "Drive", 0, 24, 6, "dB" }, { "mix", "Mezcla", 0, 1, 0.5, "" } } },
            { "filter", "Filtro resonante", { { "mode", "Modo (0 LP, 1 HP, 2 BP)", 0, 2, 0, "" }, { "cutoff", "Corte", 20, 20000, 2000, "Hz", 1000 },
                                              { "resonance", "Resonancia", 0, 1, 0.2, "" }, { "drive", "Drive", 1, 10, 1, "" } } },
            { "gate", "Puerta de ruido", { { "threshold", "Umbral", -90, 0, -50, "dB" }, { "ratio", "Ratio", 1, 20, 10, ":1" },
                                            { "attack", "Ataque", 0.1, 50, 1, "ms" }, { "release", "Release", 10, 1000, 100, "ms", 150 } } },
            { "gain", "Ganancia", { { "gain", "Ganancia", -24, 24, 0, "dB" } } },
            { "limiter", "Limitador", { { "threshold", "Techo", -24, 0, -1, "dB" }, { "release", "Release", 1, 1000, 100, "ms", 100 } } },
        };
        return c;
    }
    const FxType* fxType (const String& t) { for (auto& f : fxCatalog()) if (t == f.type) return &f; return nullptr; }

    var defaultEqBands()
    {
        Array<var> b;
        struct B { const char* t; double f, g, q; } d[] = { { "highpass", 30, 0, 0.707 }, { "lowshelf", 100, 0, 0.707 }, { "peak", 250, 0, 1.0 }, { "peak", 500, 0, 1.0 },
                                                            { "peak", 1000, 0, 1.0 }, { "peak", 3000, 0, 1.0 }, { "highshelf", 8000, 0, 0.707 }, { "lowpass", 20000, 0, 0.707 } };
        for (int i = 0; i < 8; ++i)
            b.add (obj ({ { "type", d[i].t }, { "freq", d[i].f }, { "gain", d[i].g }, { "q", d[i].q }, { "enabled", i != 0 && i != 7 } }));
        return b;
    }

    var newFx (const String& type)
    {
        auto* params = new DynamicObject();
        if (type == "eq8") params->setProperty ("bands", defaultEqBands());
        else if (auto* t = fxType (type))
        {
            if (type == "multiband")
            {
                Array<var> bands;
                for (int i = 0; i < 3; ++i) bands.add (obj ({ { "threshold", -20.0 }, { "ratio", 2.5 } }));
                params->setProperty ("bands", bands);
            }
            for (auto& p : t->params)
                if (! String (p.key).contains (".")) params->setProperty (p.key, p.def);
            if (type == "filter") params->setProperty ("mode", "lowpass");
        }
        return obj ({ { "type", type }, { "enabled", true }, { "params", var (params) } });
    }

    // lectura / escritura de "a.b.c" dentro de un var
    var getPath (const var& root, const String& path)
    {
        var v = root;
        for (auto& part : StringArray::fromTokens (path, ".", ""))
            v = part.containsOnly ("0123456789") ? v[part.getIntValue()] : v[Identifier (part)];
        return v;
    }
    void setPath (var& root, const String& path, const var& value)
    {
        auto parts = StringArray::fromTokens (path, ".", "");
        var cur = root;
        for (int i = 0; i < parts.size() - 1; ++i)
            cur = parts[i].containsOnly ("0123456789") ? cur[parts[i].getIntValue()] : cur[Identifier (parts[i])];
        if (auto* o = cur.getDynamicObject()) o->setProperty (parts[parts.size() - 1], value);
    }

    double noteStart (const var& n) { return (double) n["start"] + (double) n.getProperty ("timeOffset", 0.0); }
    double noteEnd (const var& n) { return noteStart (n) + ((double) n["end"] - (double) n["start"]) * (double) n.getProperty ("stretch", 1.0); }
    double notePitch (const var& n) { return (double) n["pitch"] + (double) n.getProperty ("pitchOffset", 0.0); }

    void styleBig (TextButton& b, Colour c)
    {
        b.setColour (TextButton::buttonColourId, c.withAlpha (0.25f));
        b.setColour (TextButton::buttonOnColourId, c.withAlpha (0.6f));
        b.setColour (TextButton::textColourOffId, Colours::white);
    }
}

// ============================================================================
// Pistas: una linea por stem con su onda, regla con compases y acordes
// ============================================================================
class XtrakerStudio::LaneView : public Component
{
public:
    explicit LaneView (XtrakerStudio& s) : st (s) {}
    static constexpr int rulerH = 22, chordH = 18, headW = 150;
    double secondsToX (double s) const { return headW + (s / jmax (0.001, length())) * (getWidth() - headW - 4); }
    double xToSeconds (float x) const { return jmax (0.0, (x - headW) / jmax (1.0, (double) getWidth() - headW - 4) * length()); }
    double length() const { return jmax (st.session.duration, st.player.lengthSeconds(), 1.0); }
    int laneH() const { const int n = jmax (1, (int) st.session.stems.size()); return jlimit (26, 90, (getHeight() - rulerH - chordH) / n); }

    void paint (Graphics& g) override
    {
        g.fillAll (bg);
        auto& ses = st.session;
        if (ses.isEmpty())
        {
            g.setColour (Colours::white.withAlpha (0.8f));
            g.setFont (theme::uiFont (22.0f, true));
            g.drawText ("Arrastra una cancion aqui", getLocalBounds().withTrimmedBottom (40), Justification::centred);
            g.setFont (theme::uiFont (13.5f));
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawText ("o pulsa ABRIR CANCION. Xtraker la separa en voz, bateria, bajo, guitarra, piano y otros con IA.",
                        getLocalBounds().withTrimmedTop (40), Justification::centred);
            return;
        }
        // regla (segundos y compases si hay BPM)
        auto ruler = getLocalBounds().removeFromTop (rulerH);
        g.setColour (panel2);
        g.fillRect (ruler);
        const double bpm = ses.bpm();
        g.setFont (theme::monoFont (10.0f));
        if (bpm > 0)
        {
            const double bar = 240.0 / bpm;
            const int step = jmax (1, (int) std::ceil (40.0 / (bar / length() * (getWidth() - headW))));
            for (int b = 0; b * bar < length(); b += step)
            {
                const float x = (float) secondsToX (b * bar);
                g.setColour (Colours::white.withAlpha (0.18f));
                g.drawVerticalLine ((int) x, (float) rulerH, (float) getHeight());
                g.setColour (Colours::white.withAlpha (0.7f));
                g.drawText (String (b + 1), (int) x + 3, 2, 40, rulerH - 4, Justification::centredLeft);
            }
        }
        else
            for (int s = 0; s < length(); s += 10)
            {
                const float x = (float) secondsToX (s);
                g.setColour (Colours::white.withAlpha (0.7f));
                g.drawText (String (s / 60) + ":" + String (s % 60).paddedLeft ('0', 2), (int) x + 3, 2, 50, rulerH - 4, Justification::centredLeft);
            }
        // acordes
        auto chordRow = getLocalBounds().withTrimmedTop (rulerH).removeFromTop (chordH);
        g.setColour (panelC);
        g.fillRect (chordRow);
        if (auto* ch = ses.analysis["chords"].getArray())
            for (auto& c : *ch)
            {
                const double a = c.getProperty ("start", 0.0), b = c.getProperty ("end", a + 1.0);
                const auto name = c.getProperty ("chord", c["name"]).toString();
                if (name.isEmpty() || name == "N") continue;
                const float x0 = (float) secondsToX (a), x1 = (float) secondsToX (b);
                g.setColour (accent2.withAlpha (0.25f));
                g.fillRect (x0 + 1, (float) chordRow.getY() + 2, jmax (2.0f, x1 - x0 - 2), (float) chordH - 4);
                g.setColour (Colours::white.withAlpha (0.85f));
                g.setFont (theme::uiFont (10.5f, true));
                g.drawText (name, (int) x0 + 3, chordRow.getY(), (int) (x1 - x0) - 3, chordH, Justification::centredLeft, true);
            }
        // stems
        const int lh = laneH();
        for (int i = 0; i < (int) ses.stems.size(); ++i)
        {
            const auto& s = ses.stems[(size_t) i];
            auto r = Rectangle<int> (0, rulerH + chordH + i * lh, getWidth(), lh);
            const bool sel = i == st.selected;
            g.setColour (sel ? panel2.brighter (0.08f) : (i % 2 ? panelC : bg));
            g.fillRect (r);
            auto head = r.removeFromLeft (headW);
            g.setColour (s.colour);
            g.fillRect (head.removeFromLeft (5));
            g.setColour (s.mute ? Colours::white.withAlpha (0.35f) : Colours::white);
            g.setFont (theme::uiFont (13.0f, true));
            g.drawText (s.name, head.reduced (8, 0).withTrimmedBottom (lh > 40 ? lh / 2 : 0), Justification::centredLeft, true);
            if (lh > 40)
            {
                g.setFont (theme::uiFont (10.5f));
                g.setColour (Colours::white.withAlpha (0.5f));
                String tags = s.kind == "drums" ? "bateria" : s.kind == "mono" ? "monofonico" : "polifonico";
                if (s.hasFx()) tags << "  FX";
                if (s.notes.isArray()) tags << "  " << s.notes.size() << " notas";
                if (s.current != s.original) tags << "  editado";
                g.drawText (tags, head.reduced (8, 0).withTrimmedTop (lh / 2), Justification::centredLeft, true);
            }
            // onda
            if (! s.peaks.empty())
            {
                const auto c = s.mute ? Colours::grey.withAlpha (0.35f) : s.colour.withAlpha (0.85f);
                g.setColour (c);
                const float mid = (float) r.getCentreY(), hh = r.getHeight() * 0.45f;
                const int w = r.getWidth() - 4;
                const double scale = st.session.duration > 0 ? jmin (1.0, st.session.duration / length()) : 1.0;
                for (int x = 0; x < (int) (w * scale); ++x)
                {
                    const size_t b = (size_t) jmin<int> ((int) s.peaks.size() - 1, (int) ((double) x / (w * scale) * s.peaks.size()));
                    const float v = jmin (1.0f, s.peaks[b] * 1.1f) * hh;
                    g.drawVerticalLine (r.getX() + x, mid - v, mid + v);
                }
            }
            g.setColour (line);
            g.drawHorizontalLine (r.getBottom() - 1, 0.0f, (float) getWidth());
        }
        // cursor de reproduccion
        const float px = (float) secondsToX (st.player.getPositionSeconds());
        g.setColour (Colours::white);
        g.drawLine (px, 0.0f, px, (float) getHeight(), 1.5f);
    }

    void mouseDown (const MouseEvent& e) override
    {
        if (st.session.isEmpty()) { st.openBtn.triggerClick(); return; }
        if (e.x < headW && e.y > rulerH + chordH)
        {
            const int i = (e.y - rulerH - chordH) / laneH();
            if (isPositiveAndBelow (i, (int) st.session.stems.size()))
            {
                st.selectStem (i);
                if (e.mods.isPopupMenu()) st.showStemMenu (i);
            }
            return;
        }
        st.player.setPositionSeconds (xToSeconds ((float) e.x));
        repaint();
    }
    void mouseDrag (const MouseEvent& e) override { if (e.x >= headW) { st.player.setPositionSeconds (xToSeconds ((float) e.x)); repaint(); } }
    void mouseDoubleClick (const MouseEvent& e) override
    {
        if (e.x < headW && e.y > rulerH + chordH)
        {
            st.notesView = true;
            st.resized();
        }
    }

private:
    XtrakerStudio& st;
};

// ============================================================================
// Editor de notas del stem seleccionado
// ============================================================================
class XtrakerStudio::NoteEditor : public Component
{
public:
    explicit NoteEditor (XtrakerStudio& s) : st (s) { setWantsKeyboardFocus (true); }
    static constexpr int keysW = 46, rulerH = 20;
    double t0 = 0.0, visible = 20.0;   // segundos a la vista
    double lowPitch = 36, highPitch = 84;
    std::set<String> selection;

    var* notesVar()
    {
        if (! isPositiveAndBelow (st.selected, (int) st.session.stems.size())) return nullptr;
        auto& n = st.session.stems[(size_t) st.selected].notes;
        return n.isArray() ? &n : nullptr;
    }
    void fitPitchRange()
    {
        lowPitch = 127; highPitch = 0;
        if (auto* n = notesVar())
            for (auto& x : *n->getArray()) { lowPitch = jmin (lowPitch, notePitch (x)); highPitch = jmax (highPitch, notePitch (x)); }
        if (lowPitch > highPitch) { lowPitch = 40; highPitch = 76; }
        lowPitch = std::floor (lowPitch) - 4; highPitch = std::ceil (highPitch) + 4;
        if (highPitch - lowPitch < 24) { const double c = (highPitch + lowPitch) * 0.5; lowPitch = c - 12; highPitch = c + 12; }
        visible = jlimit (4.0, 40.0, st.session.duration > 0 ? st.session.duration : 20.0);
    }
    float tx (double s) const { return keysW + (float) ((s - t0) / visible * (getWidth() - keysW)); }
    double xt (float x) const { return t0 + (x - keysW) / jmax (1.0f, (float) getWidth() - keysW) * visible; }
    float py (double p) const { return rulerH + (float) ((highPitch - p) / (highPitch - lowPitch) * (getHeight() - rulerH)); }
    double yp (float y) const { return highPitch - (y - rulerH) / jmax (1.0f, (float) getHeight() - rulerH) * (highPitch - lowPitch); }
    float rowH() const { return (float) (getHeight() - rulerH) / (float) (highPitch - lowPitch); }

    void paint (Graphics& g) override
    {
        g.fillAll (bg);
        auto* nv = notesVar();
        const auto* stem = isPositiveAndBelow (st.selected, (int) st.session.stems.size()) ? &st.session.stems[(size_t) st.selected] : nullptr;
        if (stem == nullptr)
        {
            g.setColour (Colours::white.withAlpha (0.6f));
            g.setFont (theme::uiFont (16.0f));
            g.drawText ("Elige un stem en la mesa para editar sus notas", getLocalBounds(), Justification::centred);
            return;
        }
        // filas del teclado y escala de la cancion iluminada
        const auto scale = st.session.keyScale();
        const int tonic = st.session.keyTonicPc();
        for (int p = (int) lowPitch; p <= (int) highPitch; ++p)
        {
            const float y = py (p + 0.5);
            const int pc = ((p % 12) + 12) % 12;
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            const bool inScale = scale.contains (var ((pc - tonic + 12) % 12));
            g.setColour (inScale ? theme::waveBg.interpolatedWith (theme::wave, 0.10f) : (black ? theme::waveBg.darker (0.25f) : theme::waveBg));
            g.fillRect ((float) keysW, y, (float) getWidth() - keysW, rowH());
            g.setColour (black ? Colour (0xff222831) : Colour (0xffd9dde2));
            g.fillRect (0.0f, y, (float) keysW - 2, rowH() - 0.5f);
            if (pc == 0)
            {
                g.setColour (Colours::black);
                g.setFont (theme::uiFont (9.0f, true));
                g.drawText ("C" + String (p / 12 - 1), 2, (int) y, keysW - 6, (int) rowH(), Justification::centredRight);
                g.setColour (line);
                g.drawHorizontalLine ((int) (y + rowH()), (float) keysW, (float) getWidth());
            }
        }
        // regla
        g.setColour (panel2);
        g.fillRect (0, 0, getWidth(), rulerH);
        g.setColour (Colours::white.withAlpha (0.7f));
        g.setFont (theme::monoFont (10.0f));
        const double bpm = st.session.bpm();
        if (bpm > 0)
            for (double t = std::floor (t0 / (60.0 / bpm)) * (60.0 / bpm); t < t0 + visible; t += 60.0 / bpm)
            {
                const float x = tx (t);
                const int beat = (int) std::round (t * bpm / 60.0);
                g.setColour (Colours::white.withAlpha (beat % 4 == 0 ? 0.22f : 0.07f));
                g.drawVerticalLine ((int) x, (float) rulerH, (float) getHeight());
                if (beat % 4 == 0) { g.setColour (Colours::white.withAlpha (0.7f)); g.drawText (String (beat / 4 + 1), (int) x + 2, 2, 30, rulerH - 4, Justification::centredLeft); }
            }
        if (nv == nullptr)
        {
            g.setColour (Colours::white.withAlpha (0.8f));
            g.setFont (theme::uiFont (16.0f, true));
            g.drawText ("Pulsa DETECTAR NOTAS para convertir \"" + stem->name + "\" en notas editables", getLocalBounds(), Justification::centred);
            return;
        }
        // notas: bloque + curva de entonacion
        for (auto& n : *nv->getArray())
        {
            const double s = noteStart (n), e = noteEnd (n);
            if (e < t0 || s > t0 + visible) continue;
            const double p = notePitch (n);
            auto r = Rectangle<float> (tx (s), py (p + 0.5), jmax (2.0f, tx (e) - tx (s)), jmax (3.0f, rowH()));
            const bool sel = selection.count (n["id"].toString()) > 0;
            const bool muted = n["muted"];
            const bool edited = std::abs ((double) n.getProperty ("pitchOffset", 0.0)) > 1e-4 || std::abs ((double) n.getProperty ("timeOffset", 0.0)) > 1e-5
                                || std::abs ((double) n.getProperty ("stretch", 1.0) - 1.0) > 1e-4 || std::abs ((double) n.getProperty ("formant", 0.0)) > 1e-4
                                || std::abs ((double) n.getProperty ("gain", 0.0)) > 1e-3 || (double) n["correction"].getProperty ("strength", 0.0) > 0;
            const auto c = muted ? Colours::grey : (edited ? accent2 : stem->colour);
            g.setColour (c.withAlpha (sel ? 0.75f : 0.45f));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (sel ? Colours::white : c.brighter (0.3f));
            g.drawRoundedRectangle (r, 3.0f, sel ? 1.8f : 1.0f);
            // curva original desplazada por la edicion
            if (auto* cv = n["curve"].getArray(); cv != nullptr && cv->size() > 1 && r.getWidth() > 6)
            {
                Path path;
                bool started = false;
                const double off = (double) n.getProperty ("pitchOffset", 0.0), stretch = (double) n.getProperty ("stretch", 1.0);
                for (int i = 0; i < cv->size(); ++i)
                {
                    const auto& v = (*cv)[i];
                    if (v.isVoid() || ! (v.isDouble() || v.isInt())) { started = false; continue; }
                    const auto pt = Point<float> (tx (s + i * 0.005 * stretch), py ((double) v + off));
                    if (! started) { path.startNewSubPath (pt); started = true; } else path.lineTo (pt);
                }
                g.setColour (Colours::white.withAlpha (0.8f));
                g.strokePath (path, PathStrokeType (1.2f));
            }
        }
        // cursor
        const float px = tx (st.player.getPositionSeconds());
        g.setColour (Colours::white);
        g.drawLine (px, 0, px, (float) getHeight(), 1.4f);
        if (marquee) { g.setColour (accent.withAlpha (0.18f)); g.fillRect (marqueeRect); g.setColour (accent); g.drawRect (marqueeRect, 1.0f); }
    }

    var* hit (Point<float> p, bool& edge)
    {
        auto* nv = notesVar();
        if (nv == nullptr) return nullptr;
        for (auto& n : *nv->getArray())
        {
            auto r = Rectangle<float> (tx (noteStart (n)), py (notePitch (n) + 0.5), jmax (2.0f, tx (noteEnd (n)) - tx (noteStart (n))), jmax (3.0f, rowH()));
            if (r.expanded (1.0f, 2.0f).contains (p)) { edge = p.x > r.getRight() - 6; return &n; }
        }
        return nullptr;
    }

    void mouseDown (const MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (e.y < rulerH || e.x < keysW) { st.player.setPositionSeconds (xt ((float) jmax (keysW, e.x))); repaint(); return; }
        bool edge = false;
        auto* n = hit (e.position, edge);
        dragMode = 0;
        if (n == nullptr)
        {
            if (! e.mods.isShiftDown()) selection.clear();
            marquee = true;
            marqueeRect = {};
            st.syncNoteInspector();
            repaint();
            return;
        }
        const auto id = (*n)["id"].toString();
        if (e.mods.isShiftDown() || e.mods.isCommandDown()) { if (selection.count (id)) selection.erase (id); else selection.insert (id); }
        else if (selection.count (id) == 0) { selection.clear(); selection.insert (id); }
        dragMode = edge ? 2 : 1;
        // guardar los valores al empezar el arrastre
        startVals.clear();
        if (auto* nv = notesVar())
            for (auto& x : *nv->getArray())
                if (selection.count (x["id"].toString()))
                    startVals[x["id"].toString()] = { (double) x.getProperty ("pitchOffset", 0.0), (double) x.getProperty ("timeOffset", 0.0), (double) x.getProperty ("stretch", 1.0) };
        st.syncNoteInspector();
        repaint();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (marquee)
        {
            marqueeRect = Rectangle<float> (e.mouseDownPosition, e.position);
            if (auto* nv = notesVar())
                for (auto& x : *nv->getArray())
                {
                    auto r = Rectangle<float> (tx (noteStart (x)), py (notePitch (x) + 0.5), jmax (2.0f, tx (noteEnd (x)) - tx (noteStart (x))), rowH());
                    if (r.intersects (marqueeRect)) selection.insert (x["id"].toString());
                }
            repaint();
            return;
        }
        if (dragMode == 0) return;
        const double dPitch = (e.mouseDownPosition.y - e.position.y) / rowH();
        const double dTime = (e.position.x - e.mouseDownPosition.x) / jmax (1.0f, (float) getWidth() - keysW) * visible;
        const bool fine = e.mods.isAltDown();
        if (auto* nv = notesVar())
            for (auto& x : *nv->getArray())
            {
                auto it = startVals.find (x["id"].toString());
                if (it == startVals.end()) continue;
                auto* o = x.getDynamicObject();
                if (dragMode == 1)
                {
                    // vertical: semitonos (Alt = cents); horizontal: tiempo (solo con Shift para no moverlas sin querer)
                    double p = it->second[0] + dPitch;
                    if (! fine) p = std::round (p + (double) x["pitch"]) - (double) x["pitch"];
                    o->setProperty ("pitchOffset", jlimit (-24.0, 24.0, p));
                    if (e.mods.isShiftDown()) o->setProperty ("timeOffset", it->second[1] + dTime);
                }
                else
                {
                    const double dur = jmax (0.01, (double) x["end"] - (double) x["start"]);
                    o->setProperty ("stretch", jlimit (0.25, 4.0, it->second[2] + dTime / dur));
                }
            }
        st.dirtyNotes.insert (st.selected);
        st.syncNoteInspector();
        repaint();
    }
    void mouseUp (const MouseEvent&) override { marquee = false; dragMode = 0; st.syncNoteInspector(); repaint(); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (e.mods.isCommandDown())
        {
            const double at = xt ((float) e.x);
            visible = jlimit (0.5, jmax (2.0, st.session.duration), visible * (w.deltaY > 0 ? 0.8 : 1.25));
            t0 = jmax (0.0, at - (e.x - keysW) / jmax (1.0f, (float) getWidth() - keysW) * visible);
        }
        else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
            t0 = jlimit (0.0, jmax (0.0, st.session.duration - visible), t0 - (w.deltaX != 0 ? w.deltaX : w.deltaY) * visible * 0.5);
        else
        {
            const double d = (w.deltaY > 0 ? 2 : -2);
            lowPitch = jlimit (0.0, 110.0, lowPitch + d); highPitch = jlimit (lowPitch + 12, 127.0, highPitch + d);
        }
        repaint();
    }
    bool keyPressed (const KeyPress& k) override
    {
        if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey)
        {
            st.editSelectedNotes ([] (DynamicObject& o) { o.setProperty ("muted", ! (bool) o.getProperty ("muted")); });
            return true;
        }
        if (k == KeyPress ('a', ModifierKeys::commandModifier, 0))
        {
            if (auto* nv = notesVar()) for (auto& x : *nv->getArray()) selection.insert (x["id"].toString());
            st.syncNoteInspector();
            repaint();
            return true;
        }
        if (k == KeyPress::upKey || k == KeyPress::downKey)
        {
            const double d = (k == KeyPress::upKey ? 1.0 : -1.0) * (k.getModifiers().isAltDown() ? 0.1 : 1.0);
            st.editSelectedNotes ([d] (DynamicObject& o) { o.setProperty ("pitchOffset", jlimit (-24.0, 24.0, (double) o.getProperty ("pitchOffset") + d)); });
            return true;
        }
        return false;
    }

private:
    XtrakerStudio& st;
    int dragMode = 0;
    bool marquee = false;
    Rectangle<float> marqueeRect;
    std::map<String, std::array<double, 3>> startVals;
};

// ============================================================================
// Tira de la mesa (un stem) y master
// ============================================================================
class XtrakerStudio::StemStrip : public Component
{
public:
    StemStrip (XtrakerStudio& s, int idx) : st (s), index (idx)
    {
        fader.setSliderStyle (Slider::LinearVertical);
        fader.setTextBoxStyle (Slider::TextBoxBelow, false, 56, 16);
        fader.setRange (-60.0, 12.0, 0.1);
        fader.setSkewFactorFromMidPoint (-12.0);
        fader.setTextValueSuffix (" dB");
        fader.setDoubleClickReturnValue (true, 0.0);
        pan.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        pan.setRange (-1.0, 1.0, 0.01);
        pan.setDoubleClickReturnValue (true, 0.0);
        for (auto* b : { &muteBtn, &soloBtn }) { b->setClickingTogglesState (true); addAndMakeVisible (b); }
        muteBtn.setColour (TextButton::buttonOnColourId, warn.darker (0.2f));
        soloBtn.setColour (TextButton::buttonOnColourId, good.darker (0.2f));
        addAndMakeVisible (fader);
        addAndMakeVisible (pan);
        addAndMakeVisible (addFx);
        addFx.setTooltip ("Agregar un efecto de Xtraker a este stem");
        addFx.onClick = [this] {
            PopupMenu m;
            for (auto& f : fxCatalog())
                m.addItem (f.name, [this, t = String (f.type)] {
                    auto& chain = fxChain();
                    if (auto* a = chain.getArray()) a->add (newFx (t));
                    st.showFxEditor (index, chain.size() - 1);
                    if (index >= 0) st.printFx (index);
                    refresh();
                });
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (addFx));
        };
        fader.onValueChange = [this] { if (auto* s = stem()) s->volumeDb = (float) fader.getValue(); else st.session.masterDb = (float) fader.getValue(); st.syncMix(); };
        pan.onValueChange = [this] { if (auto* s = stem()) s->pan = (float) pan.getValue(); st.syncMix(); };
        muteBtn.onClick = [this] { if (auto* s = stem()) s->mute = muteBtn.getToggleState(); st.syncMix(); };
        soloBtn.onClick = [this] { if (auto* s = stem()) s->solo = soloBtn.getToggleState(); st.syncMix(); };
        if (index < 0) { pan.setVisible (false); muteBtn.setVisible (false); soloBtn.setVisible (false); }
        refresh();
    }
    xtk::Stem* stem() { return isPositiveAndBelow (index, (int) st.session.stems.size()) ? &st.session.stems[(size_t) index] : nullptr; }
    var& fxChain() { if (auto* s = stem()) return s->fx; return st.session.masterFx; }
    void refresh()
    {
        if (auto* s = stem())
        {
            fader.setValue (s->volumeDb, dontSendNotification);
            pan.setValue (s->pan, dontSendNotification);
            muteBtn.setToggleState (s->mute, dontSendNotification);
            soloBtn.setToggleState (s->solo, dontSendNotification);
        }
        else fader.setValue (st.session.masterDb, dontSendNotification);
        repaint();
    }
    void paint (Graphics& g) override
    {
        const bool sel = index == st.selected;
        auto r = getLocalBounds().reduced (2);
        g.setColour (sel ? panel2.brighter (0.1f) : panel2);
        g.fillRoundedRectangle (r.toFloat(), 5.0f);
        const auto c = stem() != nullptr ? stem()->colour : accent;
        g.setColour (c);
        g.fillRoundedRectangle (r.removeFromTop (5).toFloat(), 2.0f);
        g.setColour (Colours::white);
        g.setFont (theme::uiFont (12.0f, true));
        g.drawFittedText (stem() != nullptr ? stem()->name : String ("MASTER"), r.removeFromTop (20).reduced (4, 0), Justification::centred, 1);
        // efectos
        auto fxArea = fxBox();
        g.setColour (theme::waveBg);
        g.fillRect (fxArea);
        g.setFont (theme::uiFont (10.5f));
        if (auto* a = fxChain().getArray())
            for (int i = 0; i < jmin (5, a->size()); ++i)
            {
                const auto& f = (*a)[i];
                auto row = Rectangle<int> (fxArea.getX() + 2, fxArea.getY() + 2 + i * 15, fxArea.getWidth() - 4, 14);
                const bool on = f.getProperty ("enabled", true);
                g.setColour ((on ? accent : Colours::grey).withAlpha (0.25f));
                g.fillRect (row);
                g.setColour (on ? Colours::white : Colours::grey);
                auto* t = fxType (f["type"].toString());
                g.drawText (t != nullptr ? String (t->name).upToFirstOccurrenceOf (" (", false, false) : f["type"].toString(), row.reduced (3, 0), Justification::centredLeft, true);
            }
        if (index >= 0 && st.fxPending.count (index))
        {
            g.setColour (warn);
            g.drawText ("aplicando...", fxArea.removeFromBottom (14), Justification::centred);
        }
        // medidor
        const float m = index >= 0 ? st.player.meter (index) : jmax (st.player.masterMeter (0), st.player.masterMeter (1));
        auto meter = fader.getBounds().withX (fader.getRight() + 2).withWidth (8).reduced (0, 4).toFloat();
        g.setColour (theme::waveBg);
        g.fillRect (meter);
        const float db = Decibels::gainToDecibels (m, -60.0f);
        const float h = jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f) * meter.getHeight();
        g.setGradientFill (ColourGradient (bad, 0, meter.getY(), good, 0, meter.getBottom(), false));
        g.fillRect (meter.withTop (meter.getBottom() - h));
    }
    Rectangle<int> fxBox() const { return { 6, 30, getWidth() - 12, 78 }; }
    void resized() override
    {
        auto r = getLocalBounds().reduced (6);
        r.removeFromTop (24 + 80);
        addFx.setBounds (r.removeFromTop (20));
        r.removeFromTop (4);
        auto ms = r.removeFromTop (22);
        muteBtn.setBounds (ms.removeFromLeft (ms.getWidth() / 2).reduced (1, 0));
        soloBtn.setBounds (ms.reduced (1, 0));
        pan.setBounds (r.removeFromTop (44).withSizeKeepingCentre (44, 44));
        fader.setBounds (r.withTrimmedRight (12));
    }
    void mouseDown (const MouseEvent& e) override
    {
        if (index >= 0) st.selectStem (index);
        if (fxBox().contains (e.getPosition()))
        {
            const int i = (e.y - fxBox().getY() - 2) / 15;
            if (auto* a = fxChain().getArray(); a != nullptr && isPositiveAndBelow (i, a->size()))
            {
                if (e.mods.isPopupMenu())
                {
                    PopupMenu m;
                    m.addItem ((bool) (*a)[i].getProperty ("enabled", true) ? "Desactivar (bypass)" : "Activar", [this, i] {
                        auto f = (*fxChain().getArray())[i];
                        f.getDynamicObject()->setProperty ("enabled", ! (bool) f.getProperty ("enabled", true));
                        if (index >= 0) st.printFx (index);
                        repaint();
                    });
                    m.addItem ("Quitar", [this, i] { fxChain().getArray()->remove (i); if (index >= 0) st.printFx (index); repaint(); });
                    m.showMenuAsync ({});
                }
                else st.showFxEditor (index, i);
            }
            return;
        }
        if (e.mods.isPopupMenu() && index >= 0) st.showStemMenu (index);
    }

    XtrakerStudio& st;
    int index;
    Slider fader, pan;
    TextButton muteBtn { "M" }, soloBtn { "S" }, addFx { "+ FX" };
};

// ============================================================================
// Editor de un efecto (parametros con deslizadores; EQ de 8 bandas)
// ============================================================================
class XtrakerStudio::FxEditor : public Component, private Timer
{
public:
    FxEditor (XtrakerStudio& s, int stemIdx, int fxIdx) : st (s), stem (stemIdx), fx (fxIdx)
    {
        auto f = current();
        const auto type = f["type"].toString();
        addAndMakeVisible (enabled);
        enabled.setToggleState (f.getProperty ("enabled", true), dontSendNotification);
        enabled.onClick = [this] { if (auto* o = current().getDynamicObject()) o->setProperty ("enabled", enabled.getToggleState()); changed(); };
        if (type == "eq8")
        {
            const StringArray types { "peak", "lowshelf", "highshelf", "highpass", "lowpass" };
            for (int b = 0; b < 8; ++b)
            {
                auto* on = new ToggleButton (String (b + 1));
                on->setToggleState (getPath (current(), "params.bands." + String (b) + ".enabled"), dontSendNotification);
                on->onClick = [this, b, on] { auto v = current(); setPath (v, "params.bands." + String (b) + ".enabled", on->getToggleState()); changed(); };
                addAndMakeVisible (on); owned.add (on); eqRows.push_back ({ on });
                auto* tb = new ComboBox();
                tb->addItemList ({ "Campana", "Graves (shelf)", "Agudos (shelf)", "Paso alto", "Paso bajo" }, 1);
                tb->setSelectedItemIndex (jmax (0, types.indexOf (getPath (current(), "params.bands." + String (b) + ".type").toString())), dontSendNotification);
                tb->onChange = [this, b, tb, types] { auto v = current(); setPath (v, "params.bands." + String (b) + ".type", types[tb->getSelectedItemIndex()]); changed(); };
                addAndMakeVisible (tb); owned.add (tb); eqRows.back().push_back (tb);
                for (auto spec : { std::make_tuple ("freq", 20.0, 20000.0, 1000.0, " Hz"), std::make_tuple ("gain", -24.0, 24.0, 0.0, " dB"), std::make_tuple ("q", 0.1, 10.0, 1.0, "") })
                {
                    auto* sl = new Slider (Slider::LinearHorizontal, Slider::TextBoxRight);
                    sl->setRange (std::get<1> (spec), std::get<2> (spec), 0.01);
                    if (String (std::get<0> (spec)) == "freq") sl->setSkewFactorFromMidPoint (1000.0);
                    if (String (std::get<0> (spec)) == "q") sl->setSkewFactorFromMidPoint (1.0);
                    sl->setTextValueSuffix (std::get<4> (spec));
                    sl->setValue (getPath (current(), "params.bands." + String (b) + "." + std::get<0> (spec)), dontSendNotification);
                    const String key = "params.bands." + String (b) + "." + std::get<0> (spec);
                    sl->onValueChange = [this, key, sl] { auto v = current(); setPath (v, key, sl->getValue()); changed(); };
                    addAndMakeVisible (sl); owned.add (sl); eqRows.back().push_back (sl);
                }
            }
            setSize (720, 60 + 8 * 30);
        }
        else if (auto* t = fxType (type))
        {
            for (auto& p : t->params)
            {
                auto* l = new Label ({}, String (p.label));
                l->setColour (Label::textColourId, Colours::white);
                addAndMakeVisible (l); owned.add (l);
                auto* sl = new Slider (Slider::LinearHorizontal, Slider::TextBoxRight);
                sl->setRange (p.mn, p.mx, (p.mx - p.mn) > 50 ? 1.0 : 0.01);
                if (p.skewMid > 0) sl->setSkewFactorFromMidPoint (p.skewMid);
                sl->setTextValueSuffix (String (" ") + p.unit);
                sl->setDoubleClickReturnValue (true, p.def);
                const String key = "params." + String (p.key);
                if (type == "filter" && String (p.key) == "mode")
                {
                    const auto m = getPath (current(), key).toString();
                    sl->setRange (0, 2, 1);
                    sl->setValue (m == "highpass" ? 1 : m == "bandpass" ? 2 : 0, dontSendNotification);
                    sl->textFromValueFunction = [] (double v) { return v < 0.5 ? String ("Paso bajo") : v < 1.5 ? String ("Paso alto") : String ("Paso banda"); };
                    sl->onValueChange = [this, key, sl] { auto v = current(); const int m = (int) sl->getValue(); setPath (v, key, m == 1 ? "highpass" : m == 2 ? "bandpass" : "lowpass"); changed(); };
                }
                else
                {
                    const auto cur = getPath (current(), key);
                    sl->setValue (cur.isVoid() ? p.def : (double) cur, dontSendNotification);
                    sl->onValueChange = [this, key, sl] { auto v = current(); setPath (v, key, sl->getValue()); changed(); };
                }
                addAndMakeVisible (sl); owned.add (sl);
                rows.push_back ({ l, sl });
            }
            setSize (480, 60 + (int) rows.size() * 30);
        }
        addAndMakeVisible (info);
        info.setColour (Label::textColourId, Colours::white.withAlpha (0.6f));
        info.setText ("Procesado por el motor de Xtraker en 32 bits flotante (Pedalboard). Se aplica al soltar los controles.", dontSendNotification);
    }
    var current()
    {
        auto& chain = stem >= 0 && isPositiveAndBelow (stem, (int) st.session.stems.size()) ? st.session.stems[(size_t) stem].fx : st.session.masterFx;
        return chain[fx];
    }
    void changed() { startTimer (450); }   // aplicar cuando el usuario deja de mover
    void timerCallback() override { stopTimer(); if (stem >= 0) st.printFx (stem); st.session.save(); }
    void paint (Graphics& g) override { g.fillAll (panelC); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto top = r.removeFromTop (24);
        enabled.setBounds (top.removeFromLeft (140));
        info.setBounds (r.removeFromBottom (22));
        for (auto& row : eqRows)
        {
            auto rr = r.removeFromTop (30);
            row[0]->setBounds (rr.removeFromLeft (44));
            row[1]->setBounds (rr.removeFromLeft (130).reduced (2, 3));
            const int w = rr.getWidth() / 3;
            for (int k = 2; k < 5; ++k) row[(size_t) k]->setBounds (rr.removeFromLeft (w).reduced (2, 3));
        }
        for (auto& row : rows)
        {
            auto rr = r.removeFromTop (30);
            row.first->setBounds (rr.removeFromLeft (150));
            row.second->setBounds (rr.reduced (0, 3));
        }
    }

private:
    XtrakerStudio& st;
    int stem, fx;
    ToggleButton enabled { "Activado" };
    Label info;
    OwnedArray<Component> owned;
    std::vector<std::pair<Label*, Slider*>> rows;
    std::vector<std::vector<Component*>> eqRows;
};

// ============================================================================
// XtrakerStudio
// ============================================================================
XtrakerStudio::XtrakerStudio (SequencerEngine& e, CreateView& o, AudioEngine* a, AudioFormatManager& fm)
    : engine (e), owner (o), audio (a), formats (fm)
{
    setWantsKeyboardFocus (true);
    lanes = std::make_unique<LaneView> (*this);
    notes = std::make_unique<NoteEditor> (*this);
    addAndMakeVisible (*lanes);
    addChildComponent (*notes);
    addChildComponent (mixerView);       // mesa simple anterior (ya no se muestra: la mesa es la consola RETRACKER)
    mixerView.setViewedComponent (&mixerContent, false);
    mixerView.setScrollBarsShown (false, true);
    consoleMode = jlimit (0, 2, UiPrefs::get().getIntValue ("xtrakerDesk", 1));
    player.setConsole (consoleMode == 0 ? nullptr : &console);
    addAndMakeVisible (tabTracks);
    addAndMakeVisible (tabConsole);
    for (auto* t : { &tabTracks, &tabConsole })
    {
        t->setClickingTogglesState (false);
        t->setColour (TextButton::buttonColourId, theme::panel);
        t->setColour (TextButton::buttonOnColourId, theme::panelLight);
        t->setColour (TextButton::textColourOnId, Colours::white);
    }
    tabTracks.onClick = [this] { showConsoleTab (false); };
    tabConsole.onClick = [this] { showConsoleTab (true); };
    tabTracks.setToggleState (true, dontSendNotification);
    tabConsole.setTooltip ("Consola analogica RETRACKER 16x4: la mesa original de Retracker con su sonido");

    for (Component* c : { (Component*) &openBtn, (Component*) &fromWaveBtn, (Component*) &sessionsBtn, (Component*) &separateBtn, (Component*) &cancelBtn,
                          (Component*) &engineBtn, (Component*) &playBtn, (Component*) &stopBtn, (Component*) &loopBtn, (Component*) &viewBtn,
                          (Component*) &exportBtn, (Component*) &presetBox, (Component*) &dereverbBtn, (Component*) &denoiseBtn,
                          (Component*) &cloneBtn, (Component*) &drumChansBtn, (Component*) &instToMtBtn, (Component*) &acapellaBtn, (Component*) &stemsRackBtn,
                          (Component*) &stemsMtBtn, (Component*) &stemsPadsBtn, (Component*) &drumsClonerBtn, (Component*) &notesPrBtn,
                          (Component*) &tempoBtn, (Component*) &detectBtn, (Component*) &applyBtn, (Component*) &harmonyBtn, (Component*) &snapBtn,
                          (Component*) &resetNotesBtn, (Component*) &analyzeBtn, (Component*) &infoLabel })
        addAndMakeVisible (c);
    styleBig (separateBtn, accent);
    styleBig (openBtn, accent);
    styleBig (drumChansBtn, warn);
    styleBig (cloneBtn, accent);
    cloneBtn.setTooltip ("Clon exacto del loop o la cancion: cada parte (bateria por piezas, bajo, voces, guitarra, piano, otros) en su canal con su audio real, "
                         "al BPM exacto y desde el primer tiempo; ademas canales MIDI silenciados con los golpes y las notas para editar");
    cloneBtn.onClick = [this] { cloneToRack(); };
    styleBig (instToMtBtn, accent2);
    styleBig (stemsRackBtn, good);
    styleBig (applyBtn, accent2);
    styleBig (exportBtn, good);
    presetBox.addItem ("Rapido (6 stems, ~3 min sin GPU)", 1);
    presetBox.addItem ("Equilibrado (mas limpio, ~15 min sin GPU)", 2);
    presetBox.addItem ("Estudio: maxima calidad (bateria por piezas, coros)", 3);
    presetBox.setSelectedId (UiPrefsPreset(), dontSendNotification);
    presetBox.onChange = [this] { UiPrefs::set ("xtrakerPreset", presetBox.getSelectedId()); };
    for (auto* b : { &playBtn, &loopBtn, &viewBtn }) b->setClickingTogglesState (true);
    cancelBtn.setEnabled (false);
    infoLabel.setColour (Label::textColourId, Colours::white.withAlpha (0.75f));
    infoLabel.setFont (theme::uiFont (12.0f));
    infoLabel.setJustificationType (Justification::topLeft);

    // inspector de notas
    struct Spec { Slider* s; Label* l; const char* name; double mn, mx, def; const char* unit; };
    for (auto sp : { Spec { &pitchS, &pitchL, "Tono", -12, 12, 0, " st" }, Spec { &formantS, &formantL, "Formantes", -12, 12, 0, " st" },
                     Spec { &gainS, &gainL, "Volumen", -24, 12, 0, " dB" }, Spec { &vibratoS, &vibratoL, "Vibrato", 0, 2, 1, "x" },
                     Spec { &strengthS, &strengthL, "Auto-pitch", 0, 100, 0, " %" }, Spec { &speedS, &speedL, "Velocidad", 0, 100, 50, " %" } })
    {
        sp.s->setSliderStyle (Slider::LinearHorizontal);
        sp.s->setTextBoxStyle (Slider::TextBoxRight, false, 64, 18);
        sp.s->setRange (sp.mn, sp.mx, 0.01);
        sp.s->setValue (sp.def, dontSendNotification);
        sp.s->setDoubleClickReturnValue (true, sp.def);
        sp.s->setTextValueSuffix (sp.unit);
        sp.l->setText (sp.name, dontSendNotification);
        sp.l->setColour (Label::textColourId, Colours::white.withAlpha (0.8f));
        addAndMakeVisible (sp.s);
        addAndMakeVisible (sp.l);
    }
    pitchS.onValueChange = [this] { const double v = pitchS.getValue(); editSelectedNotes ([v] (DynamicObject& n) { n.setProperty ("pitchOffset", v); }); };
    formantS.onValueChange = [this] { const double v = formantS.getValue(); editSelectedNotes ([v] (DynamicObject& n) { n.setProperty ("formant", v); }); };
    gainS.onValueChange = [this] { const double v = gainS.getValue(); editSelectedNotes ([v] (DynamicObject& n) { n.setProperty ("gain", v); }); };
    vibratoS.onValueChange = [this] { const double v = vibratoS.getValue(); editSelectedNotes ([v] (DynamicObject& n) { n.setProperty ("vibrato", v); }); };
    auto corr = [this] {
        const double s = strengthS.getValue() / 100.0, sp = speedS.getValue() / 100.0;
        editSelectedNotes ([s, sp] (DynamicObject& n) {
            auto c = n.getProperty ("correction");
            auto* o = c.getDynamicObject() != nullptr ? c.getDynamicObject() : new DynamicObject();
            o->setProperty ("strength", s);
            o->setProperty ("speed", sp);
            o->setProperty ("preserveVibrato", true);
            n.setProperty ("correction", var (o));
        });
    };
    strengthS.onValueChange = corr;
    speedS.onValueChange = corr;

    openBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Cancion para separar", File::getSpecialLocation (File::userMusicDirectory), formats.getWildcardForAllFormats());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c) {
            if (c.getResult().existsAsFile()) startSeparation (c.getResult());
        });
    };
    fromWaveBtn.setTooltip ("Separa lo que esta abierto en el editor de Onda");
    fromWaveBtn.onClick = [this] { if (onEditInWave) {} done ("Usa Archivo > Enviar a Xtraker desde la vista Onda, o arrastra un archivo aqui."); };
    sessionsBtn.onClick = [this] { showSessionsMenu(); };
    separateBtn.onClick = [this] {
        if (session.source.existsAsFile()) startSeparation (session.source);
        else openBtn.triggerClick();
    };
    cancelBtn.onClick = [this] { if (busyCall > 0) Engine::get().cancel (busyCall); };
    engineBtn.onClick = [this] { showEngineMenu(); };
    playBtn.onClick = [this] { if (playBtn.getToggleState()) player.play(); else player.stop(); };
    stopBtn.onClick = [this] { player.stop(); player.setPositionSeconds (0); playBtn.setToggleState (false, dontSendNotification); repaint(); };
    loopBtn.onClick = [this] { player.loop = loopBtn.getToggleState(); };
    viewBtn.onClick = [this] { notesView = viewBtn.getToggleState(); if (notesView) notes->fitPitchRange(); resized(); };
    exportBtn.onClick = [this] { showExportMenu(); };

    drumChansBtn.setTooltip ("Separa la bateria en bombo, caja, toms, charles, ride y crash con IA y crea un canal por pieza con sus notas MIDI");
    drumChansBtn.onClick = [this] { drumsToRackChannels(); };
    instToMtBtn.setTooltip ("Mezcla todo menos las voces y lo pone en el multipista, con el BPM en el proyecto: listo para grabar tu voz encima");
    instToMtBtn.onClick = [this] { sendMixToMultitrack ([] (const xtk::Stem& s) { return ! s.id.contains ("vocal"); }, "Instrumental - " + session.songName); };
    acapellaBtn.onClick = [this] { sendMixToMultitrack ([] (const xtk::Stem& s) { return s.id.contains ("vocal") && s.id != "vocal_noise"; }, "Acapella - " + session.songName); };
    stemsRackBtn.onClick = [this] { const int n = stemsToRack(); done (n > 0 ? String (n) + " stems en el Channel Rack (patron nuevo)" : "No hay stems audibles", n <= 0); };
    stemsMtBtn.onClick = [this] {
        Array<File> files; StringArray names;
        for (auto& s : session.stems) if (! s.mute) { files.add (s.playing()); names.add (s.name); }
        if (onToMultitrack && ! files.isEmpty()) { onToMultitrack (files, names, session.bpm()); done (String (files.size()) + " stems en el multipista"); }
    };
    stemsPadsBtn.onClick = [this] { const int n = stemsToPads (engine.padBank.load() * 16); done (String (n) + " stems en los pads del banco " + String::charToString ((juce_wchar) ('A' + engine.padBank.load()))); };
    drumsClonerBtn.onClick = [this] {
        for (auto& s : session.stems)
            if (s.id == "drums")
            {
                AudioBuffer<float> b; double r = 44100.0;
                if (xtk::readAudio (s.playing(), b, r)) owner.showDrumCloner (&b, r, "Bateria - " + session.songName);
                return;
            }
        done ("No hay stem de bateria", true);
    };
    notesPrBtn.onClick = [this] {
        if (! isPositiveAndBelow (selected, (int) session.stems.size())) { done ("Elige un stem", true); return; }
        PopupMenu m;
        m.addSectionHeader ("Instrumento para las notas de " + session.stems[(size_t) selected].name);
        m.addItem ("Sinte analogico (bajos, leads)", [this] { notesToPianoRoll (selected, "analog"); });
        for (auto& id : StringArray { "ob8", "fm6", "latinws", "sampler" })
            m.addItem (extraSynthName (id).upToFirstOccurrenceOf (" (", false, false), [this, id] { notesToPianoRoll (selected, id); });
        m.addItem ("El mismo stem en un Sampler (afinado por nota)", [this] { notesToPianoRoll (selected, "stem"); });
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (notesPrBtn));
    };
    tempoBtn.onClick = [this] { setProjectTempo(); };
    detectBtn.onClick = [this] { if (isPositiveAndBelow (selected, (int) session.stems.size())) detectNotes (selected); };
    applyBtn.onClick = [this] { if (isPositiveAndBelow (selected, (int) session.stems.size())) applyNoteEdits (selected); };
    harmonyBtn.onClick = [this] {
        PopupMenu m;
        const StringArray keys { "third", "fourth", "fifth", "sixth", "octave" }, names { "Terceras", "Cuartas", "Quintas", "Sextas", "Octavas" };
        for (int i = 0; i < keys.size(); ++i)
        {
            m.addItem (names[i] + " arriba", [this, k = keys[i]] { makeHarmony (k, false); });
            m.addItem (names[i] + " abajo", [this, k = keys[i]] { makeHarmony (k, true); });
        }
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (harmonyBtn));
    };
    snapBtn.setTooltip ("Corrige las notas seleccionadas (o todas) a la escala de la cancion, conservando el vibrato");
    snapBtn.onClick = [this] {
        if (notes->selection.empty())
            if (auto* nv = notes->notesVar()) for (auto& n : *nv->getArray()) notes->selection.insert (n["id"].toString());
        const auto scale = session.keyScale();
        const int tonic = session.keyTonicPc();
        editSelectedNotes ([scale, tonic] (DynamicObject& n) {
            const double p = (double) n.getProperty ("pitch") + (double) n.getProperty ("pitchOffset");
            int best = (int) std::round (p);
            double bestD = 99;
            for (int c = (int) std::floor (p) - 2; c <= (int) std::ceil (p) + 2; ++c)
                if (scale.contains (var (((c - tonic) % 12 + 12) % 12)) && std::abs (c - p) < bestD) { bestD = std::abs (c - p); best = c; }
            auto* o = new DynamicObject();
            o->setProperty ("strength", 1.0);
            o->setProperty ("speed", 0.6);
            o->setProperty ("preserveVibrato", true);
            o->setProperty ("target", best - (double) n.getProperty ("pitchOffset"));
            n.setProperty ("correction", var (o));
        });
    };
    resetNotesBtn.onClick = [this] {
        editSelectedNotes ([] (DynamicObject& n) {
            for (auto* k : { "pitchOffset", "timeOffset", "formant", "gain" }) n.setProperty (k, 0.0);
            n.setProperty ("stretch", 1.0); n.setProperty ("vibrato", 1.0); n.setProperty ("muted", false);
            n.setProperty ("correction", var (new DynamicObject()));
        });
    };
    analyzeBtn.onClick = [this] { runAnalysis(); };

    Engine::get().onStateChanged = [sp = SafePointer<XtrakerStudio> (this)] { if (sp != nullptr) sp->askEngineInfo(); };
    if (audio != nullptr) audio->setAuxSource (&player);
    // ultima sesion abierta
    if (auto last = File (UiPrefs::get().getValue ("xtrakerLastSession")); last.getChildFile ("session.json").existsAsFile()) openSession (last);
    askEngineInfo();
    setSize (1500, 900);
    startTimerHz (24);
}

int XtrakerStudio::UiPrefsPreset() { return jlimit (1, 3, UiPrefs::get().getIntValue ("xtrakerPreset", 1)); }

XtrakerStudio::~XtrakerStudio()
{
    stopTimer();
    if (audio != nullptr && audio->getAuxSource() == &player) audio->setAuxSource (nullptr);
    Engine::get().onStateChanged = nullptr;
    if (busyCall > 0) Engine::get().cancel (busyCall);
    console.tape = nullptr;
    session.save();
    saveConsole();
    if (consoleView != nullptr) consoleView->setTopUnit (nullptr, 0);
    tapeUnit.reset();
    consoleView.reset();
}

double XtrakerStudio::deviceRate() const
{
    const double r = audio != nullptr ? audio->getDeviceSampleRate() : 0.0;
    return r > 0 ? r : 44100.0;
}

void XtrakerStudio::askEngineInfo()
{
    auto& eng = Engine::get();
    if (! eng.isRunning() && ! eng.ensureStarted())
    {
        engineOk = false;
        engineState = "Motor de Xtraker no disponible";
        statusText = eng.getLastError();
        repaint();
        return;
    }
    if (! eng.isReady()) { engineState = "Iniciando el motor de Xtraker..."; repaint(); return; }
    if (engineInfoAsked) return;
    engineInfoAsked = true;
    eng.call ("info", {}, [sp = SafePointer<XtrakerStudio> (this)] (const var& r, const String& err) {
        if (sp == nullptr) return;
        sp->engineInfoAsked = false;
        if (err.isNotEmpty()) { sp->engineOk = false; sp->engineState = "Motor con error"; sp->statusText = err; sp->repaint(); return; }
        sp->engineOk = true;
        const auto dev = r["device"].toString();
        sp->engineState = "Motor Xtraker " + r["version"].toString() + "  |  " + (dev == "cuda" ? "GPU NVIDIA: " : dev == "mps" ? "Apple Silicon: " : "CPU: ")
                          + r["name"].toString();
        int ready = 0;
        if (auto* ps = r["models"]["presets"].getArray()) for (auto& p : *ps) if ((bool) p["ready"]) ++ready;
        if (ready == 0) sp->engineState << "  |  los modelos se descargan solos la primera vez";
        if (dev != "cuda" && dev != "mps" && sp->presetBox.getSelectedId() != 1)
            sp->engineState << "  |  sin GPU: el modo Rapido separa una cancion en ~3 min; Equilibrado ~15 min y Estudio mas";
        sp->repaint();
    });
}

void XtrakerStudio::busy (const String& what, int id)
{
    busyCall = id;
    busyWhat = what;
    busyPct = 0;
    busyMsg = what + "...";
    cancelBtn.setEnabled (id > 0);
    separateBtn.setEnabled (false);
    drumChansBtn.setEnabled (false);
    repaint();
}

void XtrakerStudio::done (const String& message, bool error)
{
    busyCall = -1;
    busyWhat.clear();
    cancelBtn.setEnabled (false);
    separateBtn.setEnabled (true);
    drumChansBtn.setEnabled (true);
    statusText = (error ? "ERROR: " : "") + message;
    repaint();
}

void XtrakerStudio::filesDropped (const StringArray& files, int, int)
{
    for (auto& f : files)
    {
        const File file (f);
        if (file.isDirectory() && file.getChildFile ("session.json").existsAsFile()) { openSession (file); return; }
        if (file.existsAsFile()) { startSeparation (file); return; }
    }
}

void XtrakerStudio::startSeparation (const File& song)
{
    if (busyCall > 0) { done ("Ya hay una operacion en curso", true); return; }
    const String preset = presetBox.getSelectedId() == 1 ? "fast" : presetBox.getSelectedId() == 3 ? "studio" : "balanced";
    const auto dir = Engine::workDir().getChildFile ("sesiones").getChildFile (File::createLegalFileName (song.getFileNameWithoutExtension()).substring (0, 40)
                                                                             + "_" + Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S"));
    dir.createDirectory();
    auto* cleanup = new DynamicObject();
    cleanup->setProperty ("dereverb", dereverbBtn.getToggleState());
    cleanup->setProperty ("denoise", denoiseBtn.getToggleState());
    auto params = obj ({ { "input", song.getFullPathName() }, { "outDir", dir.getFullPathName() }, { "preset", preset }, { "cleanup", var (cleanup) } });
    player.stop();
    playBtn.setToggleState (false, dontSendNotification);
    session = xtk::Session();
    session.source = song;
    session.songName = song.getFileNameWithoutExtension();
    rebuildStrips();
    SafePointer<XtrakerStudio> sp (this);
    const int id = Engine::get().call ("separate", params,
        [sp, dir, song] (const var& r, const String& err) {
            if (sp == nullptr) return;
            if (err.isNotEmpty()) { sp->done (err.contains ("Cancelled") ? String ("Separacion cancelada") : err, ! err.contains ("Cancelled")); return; }
            sp->onSeparated (r, dir, song);
        },
        [sp] (const var& d) {
            if (sp == nullptr) return;
            sp->busyPct = (float) (double) d.getProperty ("pct", sp->busyPct);
            String m = d["message"].toString();
            if (d["stage"].toString() == "download")
            {
                m = "Descargando " + d["model"].toString();
                if ((double) d.getProperty ("total", 0.0) > 0) m << "  " << String ((double) d["bytes"] / 1e6, 0) << " / " << String ((double) d["total"] / 1e6, 0) << " MB";
            }
            if (m.isNotEmpty()) sp->busyMsg = m;
            sp->repaint (sp->statusArea);
        });
    busy ("Separando " + song.getFileName(), id);
}

void XtrakerStudio::onSeparated (const var& r, const File& dir, const File& src)
{
    session = xtk::Session::fromSeparation (r, dir, src);
    done ("Separada en " + String ((int) session.stems.size()) + " stems (" + r["seconds"].toString() + " s, " + r["name"].toString() + ")");
    afterSessionLoaded ([sp = SafePointer<XtrakerStudio> (this)] {
        if (sp == nullptr) return;
        sp->runAnalysis();
        if (std::exchange (sp->pendingClone, false)) sp->cloneToRack();
    });
}

bool XtrakerStudio::openSession (const File& dir)
{
    xtk::Session s;
    if (! xtk::Session::load (dir, s)) return false;
    player.stop();
    session = std::move (s);
    afterSessionLoaded();
    statusText = "Sesion abierta: " + session.songName;
    return true;
}

void XtrakerStudio::afterSessionLoaded (std::function<void()> then)
{
    // envolventes en segundo plano (no bloquea la pantalla)
    for (auto& st : session.stems) if (st.peaks.size() <= 1) st.peaks.assign (1, 0.0f);
    auto files = std::make_shared<Array<File>>();
    for (auto& st : session.stems) files->add (st.playing());
    SafePointer<XtrakerStudio> sp (this);
    Thread::launch ([sp, files] {
        auto peaks = std::make_shared<std::vector<std::vector<float>>>();
        for (auto& f : *files) peaks->push_back (xtk::computePeaks (f, 2400));
        MessageManager::callAsync ([sp, peaks, files] {
            if (sp == nullptr) return;
            for (size_t i = 0; i < jmin (peaks->size(), sp->session.stems.size()); ++i)
                if (sp->session.stems[i].playing() == (*files)[(int) i]) sp->session.stems[i].peaks = (*peaks)[i];
            sp->repaint();
        });
    });
    // las tiras y la seleccion se ven al instante; el audio llega cuando termina de cargar
    selected = session.stems.empty() ? -1 : jlimit (0, (int) session.stems.size() - 1, selected < 0 ? 0 : selected);
    if (selected == 0) for (int i = 0; i < (int) session.stems.size(); ++i) if (! session.stems[(size_t) i].mute) { selected = i; break; }
    rebuildStrips();
    session.save();
    UiPrefs::set ("xtrakerLastSession", session.dir.getFullPathName());
    loadingMsg = "Cargando stems...";
    resized();
    repaint();
    player.loadAsync (session, deviceRate(), [sp, then] {
        if (sp == nullptr) return;
        sp->loadingMsg.clear();
        sp->attachInserts();
        sp->buildConsole();
        sp->setConsoleMode (sp->consoleMode, false);
        if (sp->session.duration <= 0) sp->session.duration = sp->player.lengthSeconds();
        sp->rebuildStrips();
        sp->notes->fitPitchRange();
        sp->resized();
        sp->repaint();
        if (then) then();
    });
}

void XtrakerStudio::runAnalysis()
{
    if (! session.mix.existsAsFile() && session.stems.empty()) return;
    const auto path = session.mix.existsAsFile() ? session.mix : session.stems.front().original;
    SafePointer<XtrakerStudio> sp (this);
    Engine::get().call ("analyze", obj ({ { "path", path.getFullPathName() } }), [sp] (const var& r, const String& err) {
        if (sp == nullptr) return;
        if (err.isNotEmpty()) { sp->statusText = "Analisis: " + err; sp->repaint(); return; }
        sp->session.analysis = r;
        sp->session.save();
        sp->statusText = "Tempo " + String (sp->session.bpm(), 1) + " BPM  |  Tonalidad " + sp->session.keyName();
        sp->repaint();
    });
}

void XtrakerStudio::rebuildStrips()
{
    strips.clear();
    for (int i = 0; i < (int) session.stems.size(); ++i)
    {
        strips.push_back (std::make_unique<StemStrip> (*this, i));
        mixerContent.addAndMakeVisible (*strips.back());
    }
    masterStrip = std::make_unique<StemStrip> (*this, -1);
    addChildComponent (*masterStrip);
    layoutMixer();
}

void XtrakerStudio::layoutMixer()
{
    const int w = 112, h = mixerView.getHeight() - (mixerView.isHorizontalScrollBarShown() ? 10 : 0);
    for (size_t i = 0; i < strips.size(); ++i) strips[i]->setBounds ((int) i * w, 0, w, jmax (200, h));
    mixerContent.setSize (jmax (1, (int) strips.size() * w), jmax (200, h));
}

void XtrakerStudio::syncMix()
{
    player.syncMix (session);
    for (auto& s : strips) s->repaint();
    lanes->repaint();
}

void XtrakerStudio::selectStem (int i)
{
    selected = i;
    notes->selection.clear();
    notes->fitPitchRange();
    syncNoteInspector();
    for (auto& s : strips) s->repaint();
    repaint();
}

// ---- efectos: la cadena se "imprime" con el motor (misma calidad que Xtraker) y suena al momento
void XtrakerStudio::printFx (int i)
{
    if (! isPositiveAndBelow (i, (int) session.stems.size())) return;
    auto& s = session.stems[(size_t) i];
    if (! s.hasFx())
    {
        s.printed = File();
        player.reloadStemAsync (i, s.playing(), deviceRate(), [sp = SafePointer<XtrakerStudio> (this)] { if (sp != nullptr) sp->repaint(); });
        session.save();
        return;
    }
    auto layer = obj ({ { "id", s.id }, { "name", s.id + "_fx" + String (++renderCounter) }, { "kind", s.kind },
                        { "path", (s.current.existsAsFile() ? s.current : s.original).getFullPathName() }, { "fx", s.fx }, { "volume", 0.0 }, { "pan", 0.0 } });
    Array<var> layers; layers.add (layer);
    const auto outDir = session.dir.getChildFile ("fx");
    SafePointer<XtrakerStudio> sp (this);
    const int id = Engine::get().call ("export.stems", obj ({ { "layers", layers }, { "outDir", outDir.getFullPathName() }, { "format", "wav32f" }, { "withFx", true } }),
        [sp, i] (const var& r, const String& err) {
            if (sp == nullptr) return;
            sp->fxPending.erase (i);
            if (! isPositiveAndBelow (i, (int) sp->session.stems.size())) return;
            if (err.isNotEmpty()) { sp->statusText = "Efectos: " + err; sp->repaint(); return; }
            auto& st = sp->session.stems[(size_t) i];
            const File old = st.printed;
            st.printed = File (r["paths"][0].toString());
            if (old.existsAsFile() && old != st.printed && old.isAChildOf (sp->session.dir)) old.deleteFile();
            sp->player.reloadStemAsync (i, st.playing(), sp->deviceRate(), [sp] { if (sp != nullptr) sp->repaint(); });
            sp->session.save();
            if (isPositiveAndBelow (i, (int) sp->strips.size())) sp->strips[(size_t) i]->repaint();
        });
    fxPending[i] = id;
    if (isPositiveAndBelow (i, (int) strips.size())) strips[(size_t) i]->repaint();
}

void XtrakerStudio::showFxEditor (int stem, int fxIndex)
{
    auto& chain = stem >= 0 ? session.stems[(size_t) stem].fx : session.masterFx;
    auto* t = fxType (chain[fxIndex]["type"].toString());
    ToolWindow::show (String (t != nullptr ? t->name : "Efecto") + "  -  " + (stem >= 0 ? session.stems[(size_t) stem].name : String ("MASTER")),
                      new FxEditor (*this, stem, fxIndex), this, false);
}

// ---- notas
void XtrakerStudio::detectNotes (int i, std::function<void()> then)
{
    if (! isPositiveAndBelow (i, (int) session.stems.size())) return;
    auto& s = session.stems[(size_t) i];
    const String kind = s.kind == "drums" ? "drums" : s.kind;
    SafePointer<XtrakerStudio> sp (this);
    const int id = Engine::get().call ("notes.detect", obj ({ { "path", s.original.getFullPathName() }, { "kind", kind }, { "layer", s.id } }),
        [sp, i, then] (const var& r, const String& err) {
            if (sp == nullptr) return;
            if (err.isNotEmpty()) { sp->done ("Notas: " + err, true); return; }
            if (! isPositiveAndBelow (i, (int) sp->session.stems.size())) return;
            sp->session.stems[(size_t) i].notes = r["notes"];
            sp->session.save();
            sp->done (String (r["notes"].size()) + " notas detectadas en " + sp->session.stems[(size_t) i].name);
            if (i == sp->selected) { sp->notes->fitPitchRange(); sp->notesView = true; sp->viewBtn.setToggleState (true, dontSendNotification); sp->resized(); }
            if (then) then();
        },
        [sp] (const var& d) { if (sp != nullptr) { sp->busyPct = (float) (double) d.getProperty ("pct", sp->busyPct); sp->busyMsg = d["message"].toString(); sp->repaint(); } });
    busy ("Detectando notas de " + s.name, id);
}

void XtrakerStudio::editSelectedNotes (const std::function<void (DynamicObject&)>& fn)
{
    auto* nv = notes->notesVar();
    if (nv == nullptr || notes->selection.empty()) return;
    for (auto& n : *nv->getArray())
        if (notes->selection.count (n["id"].toString()))
            if (auto* o = n.getDynamicObject()) fn (*o);
    dirtyNotes.insert (selected);
    notes->repaint();
    repaint();
}

void XtrakerStudio::syncNoteInspector()
{
    auto* nv = notes->notesVar();
    if (nv == nullptr || notes->selection.empty()) return;
    for (auto& n : *nv->getArray())
        if (notes->selection.count (n["id"].toString()))
        {
            pitchS.setValue (n.getProperty ("pitchOffset", 0.0), dontSendNotification);
            formantS.setValue (n.getProperty ("formant", 0.0), dontSendNotification);
            gainS.setValue (n.getProperty ("gain", 0.0), dontSendNotification);
            vibratoS.setValue (n.getProperty ("vibrato", 1.0), dontSendNotification);
            strengthS.setValue ((double) n["correction"].getProperty ("strength", 0.0) * 100.0, dontSendNotification);
            speedS.setValue ((double) n["correction"].getProperty ("speed", 0.5) * 100.0, dontSendNotification);
            break;
        }
}

void XtrakerStudio::applyNoteEdits (int i)
{
    if (! isPositiveAndBelow (i, (int) session.stems.size())) return;
    auto& s = session.stems[(size_t) i];
    if (! s.notes.isArray()) { detectNotes (i); return; }
    const auto out = session.dir.getChildFile ("render").getChildFile (s.id + "_" + String (++renderCounter) + ".wav");
    auto params = obj ({ { "path", s.original.getFullPathName() }, { "notes", s.notes }, { "kind", s.kind }, { "out", out.getFullPathName() } });
    if (s.id.startsWith ("harmony"))   // las armonias se generan desde el silencio con las notas de su fuente
        if (auto src = s.notes; src.isArray())
            params.getDynamicObject()->setProperty ("silent", true);
    SafePointer<XtrakerStudio> sp (this);
    const int id = Engine::get().call ("render", params,
        [sp, i] (const var& r, const String& err) {
            if (sp == nullptr) return;
            if (err.isNotEmpty()) { sp->done ("Re-sintesis: " + err, true); return; }
            if (! isPositiveAndBelow (i, (int) sp->session.stems.size())) return;
            auto& st = sp->session.stems[(size_t) i];
            const File old = st.current;
            st.current = File (r["path"].toString());
            if (old != st.original && old.existsAsFile() && old != st.current) old.deleteFile();
            sp->dirtyNotes.erase (i);
            if (st.hasFx()) sp->printFx (i);
            else sp->player.reloadStemAsync (i, st.playing(), sp->deviceRate(), [sp] { if (sp != nullptr) sp->repaint(); });
            st.peaks = xtk::computePeaks (st.playing(), 2400);
            sp->session.save();
            sp->done ("Cambios aplicados a " + st.name + " (re-sintesis de las notas editadas)");
        },
        [sp] (const var& d) { if (sp != nullptr) { sp->busyPct = (float) (double) d.getProperty ("pct", sp->busyPct); sp->busyMsg = d["message"].toString(); sp->repaint(); } });
    busy ("Re-sintetizando " + s.name, id);
}

void XtrakerStudio::makeHarmony (const String& interval, bool below)
{
    if (! isPositiveAndBelow (selected, (int) session.stems.size())) return;
    auto& src = session.stems[(size_t) selected];
    if (! src.notes.isArray()) { const int sel = selected; detectNotes (sel, [this, interval, below] { makeHarmony (interval, below); }); return; }
    if (session.analysis["key"].isVoid()) { done ("Analiza la cancion primero (tonalidad)", true); return; }
    Array<var> scale = session.keyScale();
    const auto layerId = "harmony_" + interval + (below ? "_down" : "_up") + String (++renderCounter);
    SafePointer<XtrakerStudio> sp (this);
    const File srcPath = src.original;
    const var srcNotes = src.notes;
    const auto srcKind = src.kind, srcName = src.name;
    const int srcIndex = selected;
    Engine::get().call ("harmony", obj ({ { "notes", srcNotes }, { "interval", interval }, { "tonicPc", session.keyTonicPc() }, { "scale", scale },
                                          { "below", below }, { "layer", layerId } }),
        [sp, srcPath, srcNotes, srcKind, srcName, layerId, interval, below, srcIndex] (const var& r, const String& err) {
            if (sp == nullptr) return;
            if (err.isNotEmpty()) { sp->done ("Armonia: " + err, true); return; }
            const auto out = sp->session.dir.getChildFile ("render").getChildFile (layerId + ".wav");
            auto params = obj ({ { "path", srcPath.getFullPathName() }, { "silent", true }, { "notes", r["notes"] }, { "kind", srcKind },
                                 { "out", out.getFullPathName() },
                                 { "source", obj ({ { "path", srcPath.getFullPathName() }, { "notes", srcNotes }, { "kind", srcKind } }) } });
            const auto hNotes = r["notes"];
            const int id = Engine::get().call ("render", params,
                [sp, out, hNotes, srcKind, srcName, layerId, interval, below, srcIndex] (const var& rr, const String& e2) {
                    if (sp == nullptr) return;
                    if (e2.isNotEmpty()) { sp->done ("Armonia: " + e2, true); return; }
                    xtk::Stem h;
                    h.id = layerId;
                    const std::map<String, String> nm { { "third", "3as" }, { "fourth", "4as" }, { "fifth", "5as" }, { "sixth", "6as" }, { "octave", "8vas" } };
                    h.name = "Armonia " + nm.at (interval) + (below ? " abajo" : " arriba") + " (" + srcName + ")";
                    h.kind = srcKind;
                    h.original = h.current = File (rr["path"].toString());
                    h.notes = hNotes;
                    h.colour = sp->session.stems[(size_t) jlimit (0, (int) sp->session.stems.size() - 1, srcIndex)].colour.withRotatedHue (0.12f);
                    h.volumeDb = -4.0f;
                    sp->session.stems.push_back (h);
                    sp->afterSessionLoaded();
                    sp->selectStem ((int) sp->session.stems.size() - 1);
                    sp->done ("Armonia creada: " + h.name);
                });
            sp->busy ("Generando armonia", id);
        });
    busy ("Calculando armonia", -1);
}

// ---- integraciones con XStudio
void XtrakerStudio::setProjectTempo()
{
    if (session.bpm() <= 0) { done ("Todavia no hay tempo: pulsa Analizar", true); return; }
    engine.setTempo (session.bpm());
    owner.refreshAll();
    done ("Proyecto a " + String (session.bpm(), 2) + " BPM" + (session.keyName().isNotEmpty() ? "  |  tonalidad " + session.keyName() : String()));
}

int XtrakerStudio::stemsToRack (bool onlyAudible)
{
    std::vector<int> idx;
    bool anySolo = false;
    for (auto& s : session.stems) anySolo = anySolo || s.solo;
    for (int i = 0; i < (int) session.stems.size(); ++i)
    {
        const auto& s = session.stems[(size_t) i];
        if (! onlyAudible || (! s.mute && (! anySolo || s.solo))) idx.push_back (i);
    }
    if (idx.empty()) return 0;
    if (engine.getNumInstruments() + (int) idx.size() > SequencerEngine::maxChannels) { done ("El Channel Rack no tiene sitio para " + String ((int) idx.size()) + " canales", true); return -1; }
    const double bpm = session.bpm() > 0 ? session.bpm() : engine.getTempo();
    const int seqBefore = (int) engine.edit().size();
    owner.newSequence (false);
    if ((int) engine.edit().size() == seqBefore) return 0;
    engine.setTempo (bpm);
    auto& sq0 = engine.currentSequence();
    sq0.bars = jlimit (1, 999, (int) std::ceil (session.duration / (240.0 / bpm)));
    sq0.beatsPerBar = 4;
    sq0.name = ("Stems " + session.songName).substring (0, 24);
    std::vector<int> chans;
    for (int i : idx)
    {
        const auto& s = session.stems[(size_t) i];
        AudioBuffer<float> b; double r = 44100.0;
        if (! xtk::readAudio (s.playing(), b, r)) continue;
        auto sc = std::make_unique<SampleChannel>();
        sc->set ("poly", 1.0f);
        sc->set ("sustain", 1.0f);
        sc->setSample (std::move (b), r, s.name);
        const int ch = engine.addInstrument (std::move (sc));
        engine.channelVolume[(size_t) ch] = Decibels::decibelsToGain (s.volumeDb);
        engine.channelPan[(size_t) ch] = s.pan;
        chans.push_back (ch);
    }
    engine.ensureTracks();
    auto& sq = engine.currentSequence();
    for (int ch : chans)
    {
        if (! isPositiveAndBelow (ch, (int) sq.tracks.size())) continue;
        Note n;
        n.tick = 0;
        n.length = (int) std::min<juce::int64> (sq.lengthTicks(), (int64) std::ceil (session.duration * bpm / 60.0 * PPQ) + 1);
        n.note = 60; n.velocity = 100; n.id = engine.nextNoteId();
        sq.tracks[(size_t) ch].notes.push_back (n);
    }
    engine.commit();
    owner.refreshAll();
    return (int) chans.size();
}

int XtrakerStudio::stemsToPads (int firstPad)
{
    auto& smp = engine.getDrumSampler();
    int pad = firstPad, made = 0;
    for (auto& s : session.stems)
    {
        if (s.mute || pad >= firstPad + 16 || pad >= PadSampler::numPads) continue;
        AudioBuffer<float> b; double r = 44100.0;
        if (! xtk::readAudio (s.playing(), b, r)) continue;
        smp.setPadSample (pad++, std::move (b), r, s.name.substring (0, 12));
        ++made;
    }
    owner.refreshAll();
    return made;
}

int XtrakerStudio::notesToPianoRoll (int i, const String& synthId)
{
    if (! isPositiveAndBelow (i, (int) session.stems.size())) return 0;
    auto& s = session.stems[(size_t) i];
    if (! s.notes.isArray()) { detectNotes (i, [this, i, synthId] { notesToPianoRoll (i, synthId); }); return 0; }
    if (engine.getNumInstruments() >= SequencerEngine::maxChannels) { done ("Channel Rack lleno", true); return 0; }
    std::unique_ptr<Instrument> inst;
    if (synthId == "analog") inst = std::make_unique<SubSynth>();
    else if (synthId == "stem")
    {
        // el propio stem en un Sampler: cada nota lo reproduce afinado (util para remezclas)
        auto sc = std::make_unique<SampleChannel>();
        AudioBuffer<float> b; double r = 44100.0;
        if (xtk::readAudio (s.playing(), b, r)) sc->setSample (std::move (b), r, s.name);
        inst = std::move (sc);
    }
    else inst = createExtraSynth (synthId);
    if (inst == nullptr) return 0;
    const double bpm = session.bpm() > 0 ? session.bpm() : engine.getTempo();
    const int ch = engine.addInstrument (std::move (inst));
    engine.ensureTracks();
    auto& sq = engine.currentSequence();
    const double ticksPerSec = bpm / 60.0 * PPQ;
    const int needBars = (int) std::ceil (session.duration / (240.0 / bpm));
    if (sq.bars < needBars) sq.bars = jmin (999, needBars);
    int made = 0;
    for (auto& n : *s.notes.getArray())
    {
        if ((bool) n["muted"]) continue;
        const double st0 = noteStart (n), en = noteEnd (n);
        Note x;
        x.tick = (int64) std::llround (st0 * ticksPerSec);
        x.length = jmax (6, (int) std::llround ((en - st0) * ticksPerSec));
        x.note = jlimit (0, 127, (int) std::round (notePitch (n)));
        x.velocity = jlimit (1, 127, (int) std::round ((double) n.getProperty ("velocity", 0.8) * std::pow (10.0, (double) n.getProperty ("gain", 0.0) / 40.0) * 127.0));
        x.id = engine.nextNoteId();
        if (x.tick < sq.lengthTicks() && isPositiveAndBelow (ch, (int) sq.tracks.size())) { sq.tracks[(size_t) ch].notes.push_back (x); ++made; }
    }
    if (isPositiveAndBelow (ch, (int) sq.tracks.size())) sq.tracks[(size_t) ch].sort();
    engine.commit();
    owner.selectChannel (ch);
    owner.refreshAll();
    done (String (made) + " notas de " + s.name + " en el Piano Roll (canal " + String (ch) + ")");
    return made;
}

std::vector<XtrakerStudio::DrumPart> XtrakerStudio::analyseDrums() { return {}; }

int XtrakerStudio::drumsToRackChannels()
{
    // 1) piezas ya separadas por el preset Estudio: solo hace falta detectar los golpes
    // 2) si no, el stem de bateria se separa en piezas con DrumSep (maxima calidad)
    File drums;
    for (auto& s : session.stems) if (s.id == "drums") drums = s.playing();
    const bool fromKitStems = std::any_of (session.stems.begin(), session.stems.end(), [] (const xtk::Stem& s) { return s.id == "kick" || s.id == "snare"; });
    File input = drums;
    bool isolate = false;
    if (! drums.existsAsFile() && ! fromKitStems)
    {
        if (session.mix.existsAsFile()) { input = session.mix; isolate = true; }
        else if (session.source.existsAsFile()) { input = session.source; isolate = true; }
        else { done ("Primero abre o separa una cancion", true); return 0; }
    }
    if (fromKitStems)
    {
        // combina los stems de pieza en un archivo de bateria para separar con las 6 piezas (charles, ride y crash por separado)
        AudioBuffer<float> sum; double r = 44100.0;
        for (auto& s : session.stems)
            if (s.kind == "drums")
            {
                AudioBuffer<float> b; double rr = 44100.0;
                if (! xtk::readAudio (s.playing(), b, rr)) continue;
                if (sum.getNumSamples() == 0) { sum.makeCopyOf (b); r = rr; }
                else for (int c = 0; c < jmin (sum.getNumChannels(), b.getNumChannels()); ++c) sum.addFrom (c, 0, b, c, 0, jmin (sum.getNumSamples(), b.getNumSamples()));
            }
        input = session.dir.getChildFile ("drumkit").getChildFile ("bateria_suma.wav");
        xtk::writeWav32 (input, sum, r);
    }
    const auto outDir = session.dir.getChildFile ("drumkit");
    SafePointer<XtrakerStudio> sp (this);
    const int id = Engine::get().call ("xs.drums.separate",
        obj ({ { "input", input.getFullPathName() }, { "outDir", outDir.getFullPathName() }, { "isolate", isolate }, { "quality", drumQuality() }, { "sensitivity", 0.5 } }),
        [sp] (const var& r, const String& err) {
            if (sp == nullptr) return;
            if (err.isNotEmpty())
            {
                sp->done (err.contains ("Unknown method") ? String ("Este motor de Xtraker no tiene la bateria por piezas: usa el motor incluido con XStudio")
                                                          : err.contains ("Cancelled") ? String ("Cancelado") : err, true);
                return;
            }
            auto parts = drumkit::partsFromResult (r);
            sp->session.analysis.isObject();   // (el tempo de la cancion alinea los golpes)
            drumkit::Options o;
            o.bpm = sp->session.bpm() > 0 ? sp->session.bpm() : sp->engine.getTempo();
            o.lengthSeconds = sp->session.duration;
            o.maxBars = 999;
            o.patternName = "Bateria " + sp->session.songName;
            const int n = drumkit::buildChannels (sp->engine, sp->owner, parts, o);
            // MIDI por pistas junto a la sesion (tambien se puede exportar desde EXPORTAR)
            drumkit::writeMidi (parts, o.bpm, 0.0, sp->session.dir.getChildFile ("bateria_por_piezas.mid"));
            int hits = 0;
            String detail;
            for (auto& p : parts) if (! p.hits.empty()) { hits += (int) p.hits.size(); detail << p.name << " " << (int) p.hits.size() << "  "; }
            sp->done (n < 0 ? String ("El Channel Rack no tiene sitio para las piezas")
                            : String (n) + " canales de bateria con " + String (hits) + " notas MIDI  (" + detail.trim() + ")", n < 0);
        },
        [sp] (const var& d) {
            if (sp == nullptr) return;
            sp->busyPct = (float) (double) d.getProperty ("pct", sp->busyPct);
            String m = d["message"].toString();
            if (d["stage"].toString() == "download") m = "Descargando " + d["model"].toString();
            if (m.isNotEmpty()) sp->busyMsg = m;
            sp->repaint();
        });
    busy ("Bateria por canales (IA)", id);
    return 0;
}

void XtrakerStudio::cloneFile (const File& f)
{
    pendingClone = true;
    startSeparation (f);
}

void XtrakerStudio::cloneToRack()
{
    if (session.isEmpty()) { done ("Primero abre un loop o una cancion (se separa con IA y se clona)", true); return; }
    if (busyCall != -1) { done ("Espera a que termine la operacion en curso", true); return; }
    // tempo y primer tiempo: en loops (hasta 40 s) se mide del propio audio; en canciones, el analisis
    const auto mixFile = session.mix.existsAsFile() ? session.mix : session.source;
    AudioFormatManager fmx; fmx.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> mr (fmx.createReaderFor (mixFile));
    if (mr == nullptr || mr->sampleRate <= 0) { done ("No se pudo leer el audio de la sesion", true); return; }
    const double rate = mr->sampleRate;
    double bpm = session.bpm(), start = 0.0;
    int bars = 0;
    const double dur = mr->lengthInSamples / rate;
    if (dur <= 40.0 || bpm <= 0)
    {
        // solo se lee lo necesario (los loops son cortos; en canciones largas, los primeros 40 s)
        AudioBuffer<float> mix ((int) jlimit (1u, 2u, mr->numChannels), (int) std::min<juce::int64> (mr->lengthInSamples, (juce::int64) (40.0 * rate)));
        mr->read (&mix, 0, mix.getNumSamples(), 0, true, true);
        const auto lt = seq::analyseLoopTempo (mix, rate);
        bpm = lt.bpm;
        start = lt.startSample / rate;
        bars = lt.bars;
    }
    if (bars <= 0) bars = jmax (1, (int) std::ceil ((dur - start) / (240.0 / bpm) - 0.05));
    bars = jmin (bars, 999);
    const double barLen = 240.0 / bpm;
    struct Plan { double bpm, start; int bars; };
    const Plan plan { bpm, start, bars };

    SafePointer<XtrakerStudio> sp (this);
    using StemAudio = std::map<int, std::pair<std::shared_ptr<AudioBuffer<float>>, double>>;
    auto assemble = [sp, plan] (std::vector<drumkit::Part> parts, std::shared_ptr<StemAudio> audio) {
        if (sp == nullptr) return;
        auto& st = *sp;
        const bool haveParts = std::any_of (parts.begin(), parts.end(), [] (const drumkit::Part& p) { return ! p.hits.empty(); });
        // canales necesarios
        int need = 0;
        for (auto& s : st.session.stems) if (! s.mute && ! (haveParts && s.kind == "drums")) ++need;
        for (auto& p : parts) if (! p.hits.empty()) need += 2;
        if (st.engine.getNumInstruments() + need > SequencerEngine::maxChannels) { st.done ("El Channel Rack no tiene sitio para " + String (need) + " canales", true); return; }
        const int seqBefore = (int) st.engine.edit().size();
        st.owner.newSequence (false);
        if ((int) st.engine.edit().size() == seqBefore) { st.done ("No se pudo crear el patron (limite de patrones)", true); return; }
        st.engine.setTempo (plan.bpm);
        {
            auto& sq = st.engine.currentSequence();
            sq.bars = plan.bars;
            sq.beatsPerBar = 4;
            sq.name = ("Clon " + st.session.songName).substring (0, 24);
        }
        const double len = plan.bars * 240.0 / plan.bpm;
        std::vector<int> audioChans;
        int made = 0;
        for (int si = 0; si < (int) st.session.stems.size(); ++si)
        {
            auto& s = st.session.stems[(size_t) si];
            if (s.mute || (haveParts && s.kind == "drums")) continue;
            // el audio ya llega leido y recortado desde el hilo de fondo
            auto it = audio->find (si);
            if (it == audio->end() || it->second.first == nullptr) continue;
            const double r = it->second.second;
            AudioBuffer<float> part (std::move (*it->second.first));
            auto sc = std::make_unique<SampleChannel>();
            sc->set ("poly", 1.0f);
            sc->set ("sustain", 1.0f);
            sc->setSample (std::move (part), r, s.name);
            const int ch = st.engine.addInstrument (std::move (sc));
            st.engine.channelVolume[(size_t) ch] = Decibels::decibelsToGain (s.volumeDb);
            st.engine.channelPan[(size_t) ch] = s.pan;
            audioChans.push_back (ch);
            ++made;
        }
        st.engine.ensureTracks();
        {
            auto& sq = st.engine.currentSequence();
            for (int ch : audioChans)
            {
                Note x;
                x.tick = 0; x.length = (int) sq.lengthTicks(); x.note = 60; x.velocity = 100; x.id = st.engine.nextNoteId();
                if (isPositiveAndBelow (ch, (int) sq.tracks.size())) sq.tracks[(size_t) ch].notes.push_back (x);
            }
        }
        int drumChans = 0;
        if (haveParts)
        {
            drumkit::Options o;
            o.bpm = plan.bpm;
            o.startSeconds = plan.start;
            o.lengthSeconds = len;
            o.maxBars = 999;
            o.fullAudioChannels = true;
            o.midiMuted = true;
            o.newPattern = false;
            drumChans = drumkit::buildChannels (st.engine, st.owner, parts, o);
            drumkit::writeMidi (parts, plan.bpm, plan.start, st.session.dir.getChildFile ("bateria_por_piezas.mid"));
        }
        // notas del bajo como MIDI (silenciado) para poder cambiar el sonido
        for (auto& s : st.session.stems)
            if (s.id == "bass" && s.notes.isArray() && st.engine.getNumInstruments() < SequencerEngine::maxChannels)
            {
                const int ch = st.engine.addInstrument (std::make_unique<SubSynth>());
                st.engine.channelMute[(size_t) ch] = true;
                st.engine.ensureTracks();
                auto& sq = st.engine.currentSequence();
                const double tps = plan.bpm / 60.0 * PPQ;
                for (auto& n : *s.notes.getArray())
                {
                    if ((bool) n["muted"]) continue;
                    const double t = noteStart (n) - plan.start;
                    if (t < 0 || t >= len) continue;
                    Note x;
                    x.tick = (int64) std::llround (t * tps);
                    x.length = jmax (6, (int) std::llround ((noteEnd (n) - noteStart (n)) * tps));
                    x.note = jlimit (0, 127, (int) std::round (notePitch (n)));
                    x.velocity = jlimit (1, 127, (int) std::round ((double) n.getProperty ("velocity", 0.8) * 127.0));
                    x.id = st.engine.nextNoteId();
                    sq.tracks[(size_t) ch].notes.push_back (x);
                }
                sq.tracks[(size_t) ch].sort();
            }
        for (auto& t : st.engine.currentSequence().tracks) t.sort();
        st.engine.commit();
        st.owner.refreshAll();
        st.done ("Clon exacto: " + String (made + jmax (0, drumChans)) + " canales en el Channel Rack, " + String (plan.bpm, 2) + " BPM, "
                 + String (plan.bars) + (plan.bars == 1 ? " compas" : " compases") + (haveParts ? " (bateria por piezas + MIDI silenciado)" : String()));
    };
    // lee y recorta los stems en segundo plano (antes se leian enteros con la pantalla congelada)
    auto build = [sp, plan, assemble] (std::vector<drumkit::Part> parts) {
        if (sp == nullptr) return;
        const bool haveParts = std::any_of (parts.begin(), parts.end(), [] (const drumkit::Part& p) { return ! p.hits.empty(); });
        auto jobs = std::make_shared<std::vector<std::pair<int, File>>>();
        for (int i = 0; i < (int) sp->session.stems.size(); ++i)
        {
            const auto& s = sp->session.stems[(size_t) i];
            if (! s.mute && ! (haveParts && s.kind == "drums")) jobs->push_back ({ i, s.playing() });
        }
        sp->busyMsg = "Clonando: preparando el audio";
        sp->repaint (sp->statusArea);
        Thread::launch ([sp, plan, assemble, parts, jobs] {
            auto audio = std::make_shared<StemAudio>();
            const double len = plan.bars * 240.0 / plan.bpm;
            for (auto& [idx, f] : *jobs)
            {
                AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<AudioFormatReader> rd (fm.createReaderFor (f));
                if (rd == nullptr) continue;
                const double r = rd->sampleRate;
                const juce::int64 s0 = juce::jlimit<juce::int64> (0, rd->lengthInSamples, (juce::int64) std::llround (plan.start * r));
                const int n = jmax (1, (int) std::llround (len * r));
                auto part = std::make_shared<AudioBuffer<float>> ((int) jlimit (1u, 2u, rd->numChannels), n);
                part->clear();
                rd->read (part.get(), 0, (int) std::min<juce::int64> (n, rd->lengthInSamples - s0), s0, true, true);   // solo el tramo que se usa
                (*audio)[idx] = { part, r };
            }
            MessageManager::callAsync ([assemble, parts, audio] { assemble (parts, audio); });
        });
    };

    // 1) notas del bajo (si hay bajo y faltan)  2) bateria por piezas con DrumSep  3) construir
    auto drumsThenBuild = [sp, build] {
        if (sp == nullptr) return;
        auto& st = *sp;
        File drums;
        for (auto& s : st.session.stems) if (s.id == "drums" && ! s.mute) drums = s.playing();
        if (! drums.existsAsFile()) { build ({}); return; }
        const int id = Engine::get().call ("xs.drums.separate",
            obj ({ { "input", drums.getFullPathName() }, { "outDir", st.session.dir.getChildFile ("drumkit").getFullPathName() }, { "quality", st.drumQuality() }, { "sensitivity", 0.5 } }),
            [sp, build] (const var& r, const String& err) {
                if (sp == nullptr) return;
                sp->busyCall = -1;
                if (err.isNotEmpty())
                {
                    if (err.contains ("Cancelled")) { sp->done ("Cancelado"); return; }
                    sp->statusText = "Bateria por piezas no disponible (" + err.substring (0, 80) + "): la bateria va como un canal";
                    build ({});
                    return;
                }
                build (drumkit::partsFromResult (r));
            },
            [sp] (const var& d) { if (sp != nullptr) { sp->busyPct = (float) (double) d.getProperty ("pct", sp->busyPct); if (d["message"].toString().isNotEmpty()) sp->busyMsg = d["message"].toString(); sp->repaint(); } });
        st.busy ("Clonando: bateria por piezas", id);
    };
    int bassIdx = -1;
    for (int i = 0; i < (int) session.stems.size(); ++i) if (session.stems[(size_t) i].id == "bass" && ! session.stems[(size_t) i].mute) bassIdx = i;
    if (bassIdx >= 0 && ! session.stems[(size_t) bassIdx].notes.isArray()) detectNotes (bassIdx, drumsThenBuild);
    else drumsThenBuild();
}

bool XtrakerStudio::exportDrumMidi (const File& f)
{
    const auto src = session.dir.getChildFile ("bateria_por_piezas.mid");
    return src.existsAsFile() && src.copyFileTo (f);
}

File XtrakerStudio::exportMixTo (const File& out, std::function<bool (const xtk::Stem&)> include, std::function<void (bool)> then)
{
    auto ls = session.layers (true);
    Array<var> keep;
    for (int i = 0; i < (int) session.stems.size(); ++i)
        if (include (session.stems[(size_t) i]))
        {
            auto l = ls[i];
            l.getDynamicObject()->setProperty ("mute", false);
            l.getDynamicObject()->setProperty ("solo", false);
            keep.add (l);
        }
    SafePointer<XtrakerStudio> sp (this);
    const int id = Engine::get().call ("export.mix", obj ({ { "layers", keep }, { "out", out.getFullPathName() }, { "format", "wav24" }, { "masterFx", session.masterFx } }),
        [sp, then] (const var&, const String& err) {
            if (sp == nullptr) return;
            if (err.isNotEmpty()) sp->done ("Exportar: " + err, true);
            if (then) then (err.isEmpty());
        });
    busy ("Mezclando", id);
    return out;
}

void XtrakerStudio::sendMixToMultitrack (std::function<bool (const xtk::Stem&)> include, const String& name)
{
    if (session.isEmpty()) { done ("Primero separa una cancion", true); return; }
    const auto out = session.dir.getChildFile (File::createLegalFileName (name) + ".wav");
    SafePointer<XtrakerStudio> sp (this);
    exportMixTo (out, include, [sp, out, name] (bool ok) {
        if (sp == nullptr || ! ok) return;
        if (sp->session.bpm() > 0) sp->engine.setTempo (sp->session.bpm());
        if (sp->onToMultitrack) sp->onToMultitrack ({ out }, { name }, sp->session.bpm());
        sp->done (name + " en el multipista" + (sp->session.bpm() > 0 ? " (proyecto a " + String (sp->session.bpm(), 1) + " BPM)" : String()));
    });
}

void XtrakerStudio::showStemMenu (int i)
{
    if (! isPositiveAndBelow (i, (int) session.stems.size())) return;
    const auto& s = session.stems[(size_t) i];
    PopupMenu m;
    m.addSectionHeader (s.name);
    m.addItem ("Efectos VST / nativos del stem (rack de inserts)...", openInserts != nullptr, false, [this, i] {
        auto& st = session.stems[(size_t) i];
        if (insertFor) player.setInsert (i, insertFor (session.dir, st.id, st.name, true));
        openInserts (session.dir, st.id, st.name);
    });
    m.addSeparator();
    m.addItem ("Detectar notas", [this, i] { detectNotes (i); });
    m.addItem ("Editar notas", [this, i] { selectStem (i); notesView = true; viewBtn.setToggleState (true, dontSendNotification); resized(); });
    m.addItem ("Notas al Piano Roll...", [this, i] { selectStem (i); notesPrBtn.triggerClick(); });
    m.addSeparator();
    m.addItem ("Al Channel Rack (solo este)", [this, i] {
        std::vector<bool> prev;
        for (auto& st : session.stems) prev.push_back (st.solo);
        for (auto& st : session.stems) st.solo = false;
        session.stems[(size_t) i].solo = true;
        stemsToRack();
        for (size_t k = 0; k < prev.size(); ++k) session.stems[k].solo = prev[k];
    });
    m.addItem ("Al multipista (solo este)", [this, i] { if (onToMultitrack) onToMultitrack ({ session.stems[(size_t) i].playing() }, { session.stems[(size_t) i].name }, session.bpm()); });
    m.addItem ("Abrir en el editor de Onda", onEditInWave != nullptr, false, [this, i] { onEditInWave (session.stems[(size_t) i].playing()); });
    m.addItem ("Al primer pad libre del banco actual de la MPC", [this, i] {
        AudioBuffer<float> b; double r = 44100.0;
        if (! xtk::readAudio (session.stems[(size_t) i].playing(), b, r)) return;
        auto& smp = engine.getDrumSampler();
        const int base = engine.padBank.load() * 16;
        int pad = base;
        while (pad < base + 15 && smp.getPad (pad).hasSound()) ++pad;
        smp.setPadSample (pad, std::move (b), r, session.stems[(size_t) i].name.substring (0, 12));
        owner.refreshAll();
        done (session.stems[(size_t) i].name + " en el pad " + String::charToString ((juce_wchar) ('A' + pad / 16)) + String (pad % 16 + 1).paddedLeft ('0', 2));
    });
    if (s.kind == "drums") m.addItem ("Bateria por canales (IA) con MIDI", [this] { drumsToRackChannels(); });
    m.addSeparator();
    m.addItem ("Restaurar el original (quitar ediciones de notas)", s.current != s.original, false, [this, i] {
        auto& st = session.stems[(size_t) i];
        st.current = st.original;
        if (st.hasFx()) printFx (i); else player.reloadStemAsync (i, st.playing(), deviceRate(), [sp = SafePointer<XtrakerStudio> (this)] { if (sp != nullptr) sp->repaint(); });
        session.save();
        repaint();
    });
    m.showMenuAsync ({});
}

void XtrakerStudio::showSessionsMenu()
{
    PopupMenu m;
    m.addSectionHeader ("Sesiones de Xtraker (stems ya separados)");
    int n = 0;
    for (auto& d : xtk::Session::recentSessions())
    {
        if (++n > 25) break;
        m.addItem (d.getFileName().replaceCharacter ('_', ' '), [this, d] { openSession (d); });
    }
    if (n == 0) m.addItem ("(todavia no hay sesiones)", false, false, [] {});
    m.addSeparator();
    m.addItem ("Abrir carpeta de una sesion...", [this] {
        chooser = std::make_unique<FileChooser> ("Carpeta de sesion de Xtraker", Engine::workDir().getChildFile ("sesiones"));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& c) {
            if (! openSession (c.getResult())) done ("Esa carpeta no tiene una sesion de Xtraker", true);
        });
    });
    m.addItem ("Mostrar las sesiones en el explorador", [] { Engine::workDir().getChildFile ("sesiones").revealToUser(); });
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (sessionsBtn));
}

void XtrakerStudio::showEngineMenu()
{
    auto& eng = Engine::get();
    PopupMenu m;
    const auto loc = Engine::locate();
    m.addSectionHeader (loc.valid() ? "Motor: " + loc.source : String ("Motor no encontrado"));
    if (loc.valid()) m.addItem (loc.exe.getFullPathName(), false, false, [] {});
    m.addItem ("Elegir xtraker-engine.exe...", [this] {
        chooser = std::make_unique<FileChooser> ("Motor de Xtraker (xtraker-engine)", File(), "*");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c) {
            if (! c.getResult().existsAsFile()) return;
            Engine::setChosenEngineFile (c.getResult());
            Engine::get().stop();
            askEngineInfo();
        });
    });
    m.addItem ("Reiniciar el motor", [this] { Engine::get().stop(); engineInfoAsked = false; askEngineInfo(); });
    m.addSeparator();
    for (auto [key, label] : { std::pair<const char*, const char*> { "fast", "Descargar modelos: Rapido" }, { "balanced", "Descargar modelos: Equilibrado" },
                               { "studio", "Descargar modelos: Estudio (maxima calidad)" } })
        m.addItem (label, [this, key = String (key)] {
            SafePointer<XtrakerStudio> sp (this);
            const int id = Engine::get().call ("models.download", obj ({ { "preset", key } }),
                [sp] (const var&, const String& err) { if (sp != nullptr) { sp->done (err.isEmpty() ? String ("Modelos listos") : err, err.isNotEmpty()); sp->askEngineInfo(); } },
                [sp] (const var& d) {
                    if (sp == nullptr) return;
                    sp->busyPct = (float) (double) d.getProperty ("pct", 0.0);
                    sp->busyMsg = "Descargando " + d["model"].toString() + (d["message"].toString().isNotEmpty() ? " - " + d["message"].toString() : String());
                    sp->repaint();
                });
            busy ("Descargando modelos", id);
        });
    m.addItem ("Diagnostico (que falta y por que)", [this] {
        SafePointer<XtrakerStudio> sp (this);
        Engine::get().call ("diagnose", {}, [sp] (const var& r, const String& err) {
            if (sp == nullptr) return;
            String t;
            if (err.isNotEmpty()) t = err;
            else if (auto* a = r["checks"].getArray())
                for (auto& c : *a) t << ((bool) c["ok"] ? "OK   " : "FALLA ") << c["name"].toString() << ": " << c["detail"].toString() << "\n";
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Diagnostico del motor de Xtraker", t, {}, sp.getComponent());
        });
    });
    m.addItem ("Ver registro del motor", [] {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Registro del motor", Engine::get().getLogTail (30));
    });
    juce::ignoreUnused (eng);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (engineBtn));
}

void XtrakerStudio::showExportMenu()
{
    if (session.isEmpty()) { done ("Primero separa una cancion", true); return; }
    PopupMenu m;
    auto pickSave = [this] (const String& title, const String& name, const String& ext, std::function<void (const File&)> fn) {
        chooser = std::make_unique<FileChooser> (title, File::getSpecialLocation (File::userMusicDirectory).getChildFile (name + ext), "*" + ext);
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [fn, ext] (const FileChooser& c) {
            if (c.getResult() != File()) fn (c.getResult().withFileExtension (ext));
        });
    };
    for (auto [fmt, label, ext] : { std::tuple<const char*, const char*, const char*> { "wav24", "Mezcla WAV 24 bits", ".wav" }, { "wav32f", "Mezcla WAV 32 bits flotante", ".wav" },
                                    { "flac", "Mezcla FLAC", ".flac" }, { "mp3", "Mezcla MP3 320 kbps", ".mp3" } })
        m.addItem (label, [this, pickSave, f = String (fmt), e = String (ext)] {
            pickSave ("Exportar la mezcla", session.songName + " - mezcla", e, [this, f] (const File& out) {
                SafePointer<XtrakerStudio> sp (this);
                const int id = Engine::get().call ("export.mix", obj ({ { "layers", session.layers (true) }, { "out", out.getFullPathName() }, { "format", f },
                                                                        { "masterFx", session.masterFx } }),
                    [sp] (const var& r, const String& err) { if (sp != nullptr) sp->done (err.isEmpty() ? "Exportado: " + r["path"].toString() : err, err.isNotEmpty()); });
                busy ("Exportando la mezcla", id);
            });
        });
 m.addSeparator();
    m.addItem ("Mezcla de la CONSOLA RETRACKER (WAV 24 bits, con todo su sonido)...", [this, pickSave] {
        pickSave ("Exportar la mezcla de la consola", session.songName + " - mezcla consola", ".wav", [this] (const File& out) {
            busy ("Imprimiendo la mezcla de la consola", -2);
            renderConsoleTo (out, -1, [this, out] (bool ok) { busyCall = -1; done (ok ? "Exportado: " + out.getFullPathName() : String ("No se pudo exportar la mezcla"), ! ok); });
        });
    });
    m.addItem ("Pistas con el sonido de la consola (una por canal) a una carpeta...", [this] {
        chooser = std::make_unique<FileChooser> ("Carpeta para las pistas", File::getSpecialLocation (File::userMusicDirectory));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& c) {
            if (! c.getResult().isDirectory()) return;
            const auto dir = c.getResult();
            busy ("Imprimiendo las pistas con el sonido de la consola", -2);
            auto left = std::make_shared<int> ((int) consoleModel.ch.size());
            for (int i = 0; i < (int) consoleModel.ch.size(); ++i)
            {
                const auto name = File::createLegalFileName (String (i + 1).paddedLeft ('0', 2) + " " + consoleModel.ch[(size_t) i].name) + ".wav";
                renderConsoleTo (dir.getChildFile (name), i, [this, left, dir] (bool) {
                    if (--(*left) == 0) { busyCall = -1; done ("Pistas exportadas en " + dir.getFullPathName()); }
                });
            }
        });
    });
    m.addSeparator();
    for (bool withFx : { true, false })
        m.addItem (withFx ? "Stems (con efectos) a una carpeta..." : "Stems (sin efectos) a una carpeta...", [this, withFx] {
            chooser = std::make_unique<FileChooser> ("Carpeta para los stems", File::getSpecialLocation (File::userMusicDirectory));
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this, withFx] (const FileChooser& c) {
                if (! c.getResult().isDirectory()) return;
                SafePointer<XtrakerStudio> sp (this);
                const int id = Engine::get().call ("export.stems", obj ({ { "layers", session.layers (withFx) }, { "outDir", c.getResult().getFullPathName() },
                                                                          { "format", "wav24" }, { "withFx", withFx } }),
                    [sp] (const var& r, const String& err) { if (sp != nullptr) sp->done (err.isEmpty() ? String (r["paths"].size()) + " stems exportados" : err, err.isNotEmpty()); });
                busy ("Exportando stems", id);
            });
        });
    m.addSeparator();
    for (bool bends : { true, false })
        m.addItem (bends ? "Partituras MIDI de todos los stems (con pitch bend fiel)..." : "Partituras MIDI limpias (sin pitch bend, para partitura)...", [this, pickSave, bends] {
            pickSave ("Exportar MIDI", session.songName + (bends ? " - MIDI" : " - partitura"), ".mid", [this, bends] (const File& out) {
                // detecta las notas que falten (en orden) y luego exporta
                auto pendingStems = std::make_shared<std::vector<int>>();
                for (int i = 0; i < (int) session.stems.size(); ++i)
                    if (! session.stems[(size_t) i].mute && ! session.stems[(size_t) i].notes.isArray()) pendingStems->push_back (i);
                auto doExport = [this, out, bends] {
                    SafePointer<XtrakerStudio> sp (this);
                    const int id = Engine::get().call ("export.midi", obj ({ { "tracks", session.midiTracks() }, { "out", out.getFullPathName() },
                                                                             { "bpm", session.bpm() > 0 ? session.bpm() : 120.0 }, { "pitchBends", bends } }),
                        [sp] (const var& r, const String& err) { if (sp != nullptr) sp->done (err.isEmpty() ? "MIDI exportado: " + r["path"].toString() : err, err.isNotEmpty()); });
                    busy ("Exportando MIDI", id);
                };
                auto step = std::make_shared<std::function<void()>>();
                *step = [this, pendingStems, doExport, step] {
                    if (pendingStems->empty()) { doExport(); return; }
                    const int i = pendingStems->front();
                    pendingStems->erase (pendingStems->begin());
                    detectNotes (i, [step] { (*step)(); });
                };
                (*step)();
            });
        });
    m.addItem ("MIDI de la bateria por piezas (una pista por pieza)...", session.dir.getChildFile ("bateria_por_piezas.mid").existsAsFile(), false, [this, pickSave] {
        pickSave ("MIDI de bateria", session.songName + " - bateria", ".mid", [this] (const File& out) { done (exportDrumMidi (out) ? "MIDI de bateria exportado" : "No se pudo exportar", false); });
    });
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (exportBtn));
}

bool XtrakerStudio::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::spaceKey) { playBtn.setToggleState (! playBtn.getToggleState(), sendNotification); return true; }
    if (k == KeyPress::homeKey) { player.setPositionSeconds (0); return true; }
    return false;
}

void XtrakerStudio::timerCallback()
{
    if (playBtn.getToggleState() != player.isPlaying()) playBtn.setToggleState (player.isPlaying(), dontSendNotification);
    if (player.isPlaying() || busyCall != -1)
    {
        lanes->repaint();
        if (notes->isVisible()) notes->repaint();
        repaint (headerArea);
        repaint (statusArea);
    }
    // los medidores solo se redibujan cuando hay audio (antes: 24 veces por segundo siempre, aunque todo estuviera parado)
    const bool audible = player.isPlaying() || player.masterMeter (0) > 0.0005f || player.masterMeter (1) > 0.0005f;
    if (audible || meterTail > 0)
    {
        for (auto& s : strips) s->repaint();
        if (masterStrip != nullptr) masterStrip->repaint();
        meterTail = audible ? 24 : meterTail - 1;   // un segundo mas para que caigan los medidores
    }
    if (player.isLoading() || loadingMsg.isNotEmpty()) repaint (statusArea);
    applyBtn.setEnabled (dirtyNotes.count (selected) > 0);
    if (consoleDirty && Time::getMillisecondCounter() - consoleDirtyAt > 600) saveConsole();
}

void XtrakerStudio::paint (Graphics& g)
{
    g.fillAll (bg);
    // cabecera
    theme::drawPanelTop (g, headerArea);
    g.setColour (accent);
    g.setFont (Font (FontOptions (24.0f, Font::bold)).withExtraKerningFactor (0.12f));
    g.drawText ("XTRAKER", headerArea.withWidth (150).withTrimmedLeft (12), Justification::centredLeft);
    g.setFont (theme::uiFont (10.0f));
    g.setColour (Colours::white.withAlpha (0.55f));
    g.drawText ("stems con IA dentro de XStudio", headerArea.withWidth (190).withTrimmedLeft (12).withTrimmedTop (34), Justification::topLeft);
    // estado / progreso
    g.setColour (theme::waveBg);
    g.fillRect (statusArea);
    const bool working = busyCall != -1;
    if (working)
    {
        auto bar = statusArea.reduced (6, 5).toFloat();
        g.setColour (Colour (0xff1d2530));
        g.fillRoundedRectangle (bar, 4.0f);
        g.setColour (accent.withAlpha (0.65f));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * jlimit (0.0f, 1.0f, busyPct / 100.0f)), 4.0f);
        g.setColour (Colours::white);
        g.setFont (theme::uiFont (12.5f, true));
        g.drawText (busyMsg + (busyPct > 0 ? "   " + String (busyPct, 0) + " %" : String()), bar.reduced (10, 0), Justification::centredLeft, true);
    }
    else
    {
        g.setColour (engineOk ? good : warn);
        g.fillEllipse ((float) statusArea.getX() + 8, (float) statusArea.getCentreY() - 5, 10, 10);
        g.setColour (Colours::white.withAlpha (0.85f));
        g.setFont (theme::uiFont (12.0f));
        const String st = loadingMsg.isNotEmpty() ? loadingMsg : statusText;
        g.drawText (engineState + (st.isNotEmpty() ? "     " + st : String()), statusArea.withTrimmedLeft (26), Justification::centredLeft, true);
    }
    // inspector
    g.setColour (panelC);
    g.fillRect (inspectorArea);
    g.setColour (Colours::white);
    g.setFont (theme::uiFont (12.5f, true));
    auto ins = inspectorArea.reduced (10, 6);
    g.drawText ("CANCION", ins.removeFromTop (16), Justification::centredLeft);
    String info;
    if (session.isEmpty()) info = "Sin cancion";
    else
    {
        info << session.songName << "\n" << String ((int) session.duration / 60) << ":" << String ((int) session.duration % 60).paddedLeft ('0', 2)
             << "   |   " << (int) session.stems.size() << " stems\n";
        info << (session.bpm() > 0 ? String (session.bpm(), 1) + " BPM" : String ("BPM: analizando...")) << "   |   " << (session.keyName().isNotEmpty() ? session.keyName() : String ("tonalidad: -"));
    }
    infoLabel.setText (info, dontSendNotification);
    auto drawTitle = [&g] (Rectangle<int> r, const String& t) {
        g.setColour (accent);
        g.setFont (theme::uiFont (11.5f, true));
        g.drawText (t, r, Justification::centredLeft);
        g.setColour (line);
        g.drawHorizontalLine (r.getBottom(), (float) r.getX(), (float) r.getRight());
    };
    drawTitle (titleProduce, "PRODUCIR (un clic)");
    drawTitle (titleNotes, isPositiveAndBelow (selected, (int) session.stems.size()) ? "NOTAS: " + session.stems[(size_t) selected].name : String ("NOTAS"));
}

void XtrakerStudio::resized()
{
    auto r = getLocalBounds();
    headerArea = r.removeFromTop (52);
    auto h = headerArea.reduced (8, 10).withTrimmedLeft (190);
    openBtn.setBounds (h.removeFromLeft (136)); h.removeFromLeft (4);
    sessionsBtn.setBounds (h.removeFromLeft (80)); h.removeFromLeft (10);
    presetBox.setBounds (h.removeFromLeft (290)); h.removeFromLeft (4);
    dereverbBtn.setBounds (h.removeFromLeft (110)); denoiseBtn.setBounds (h.removeFromLeft (104)); h.removeFromLeft (4);
    separateBtn.setBounds (h.removeFromLeft (100)); h.removeFromLeft (4);
    cancelBtn.setBounds (h.removeFromLeft (76)); h.removeFromLeft (14);
    engineBtn.setBounds (h.removeFromRight (70)); h.removeFromRight (8);
    exportBtn.setBounds (h.removeFromRight (100)); h.removeFromRight (14);
    viewBtn.setBounds (h.removeFromRight (70)); h.removeFromRight (8);
    loopBtn.setBounds (h.removeFromRight (56)); stopBtn.setBounds (h.removeFromRight (56)); playBtn.setBounds (h.removeFromRight (64));
    fromWaveBtn.setVisible (false);
    statusArea = r.removeFromBottom (28);
    inspectorArea = r.removeFromRight (310);
    {
        auto ins = inspectorArea.reduced (10, 6);
        ins.removeFromTop (16);
        infoLabel.setBounds (ins.removeFromTop (52));
        auto row = ins.removeFromTop (26);
        analyzeBtn.setBounds (row.removeFromLeft (90)); row.removeFromLeft (4);
        tempoBtn.setBounds (row);
        ins.removeFromTop (6);
        titleProduce = ins.removeFromTop (18);
        ins.removeFromTop (4);
        for (auto* b : { &cloneBtn, &drumChansBtn, &instToMtBtn, &acapellaBtn, &stemsRackBtn, &stemsMtBtn, &stemsPadsBtn, &drumsClonerBtn, &notesPrBtn })
        {
            b->setBounds (ins.removeFromTop (28));
            ins.removeFromTop (3);
        }
        ins.removeFromTop (6);
        titleNotes = ins.removeFromTop (18);
        ins.removeFromTop (4);
        auto r2 = ins.removeFromTop (26);
        detectBtn.setBounds (r2.removeFromLeft (r2.getWidth() / 2).reduced (1, 0));
        harmonyBtn.setBounds (r2.reduced (1, 0));
        ins.removeFromTop (4);
        for (auto [s, l] : { std::pair<Slider*, Label*> { &pitchS, &pitchL }, { &formantS, &formantL }, { &gainS, &gainL }, { &vibratoS, &vibratoL },
                             { &strengthS, &strengthL }, { &speedS, &speedL } })
        {
            auto rr = ins.removeFromTop (24);
            l->setBounds (rr.removeFromLeft (80));
            s->setBounds (rr);
        }
        ins.removeFromTop (4);
        auto r3 = ins.removeFromTop (26);
        snapBtn.setBounds (r3.removeFromLeft (r3.getWidth() * 3 / 5).reduced (1, 0));
        resetNotesBtn.setBounds (r3.reduced (1, 0));
        ins.removeFromTop (4);
        applyBtn.setBounds (ins.removeFromTop (32));
    }
    tabArea = r.removeFromTop (28);
    {
        auto t = tabArea.reduced (8, 2);
        tabTracks.setBounds (t.removeFromLeft (90)); t.removeFromLeft (2);
        tabConsole.setBounds (t.removeFromLeft (170));
    }
    lanes->setBounds (r);
    notes->setBounds (r);
    if (consoleView != nullptr) { consoleView->setBounds (r); consoleView->setVisible (consoleTab); }
    lanes->setVisible (! notesView && ! consoleTab);
    notes->setVisible (notesView && ! consoleTab);
    viewBtn.setToggleState (notesView, dontSendNotification);
}

// ============================================================================================ consola RETRACKER
void XtrakerStudio::showConsoleTab (bool on)
{
    consoleTab = on;
    tabTracks.setToggleState (! on, dontSendNotification);
    tabConsole.setToggleState (on, dontSendNotification);
    resized();
    repaint();
}

void XtrakerStudio::attachInserts()
{
    player.clearInserts();
    if (! insertFor) return;
    for (int i = 0; i < jmin ((int) session.stems.size(), xtk::StemPlayer::maxStems); ++i)
        player.setInsert (i, insertFor (session.dir, session.stems[(size_t) i].id, session.stems[(size_t) i].name, false));
}

void XtrakerStudio::setConsoleMode (int mode, bool announce)
{
    consoleMode = jlimit (0, 2, mode);
    UiPrefs::set ("xtrakerDesk", consoleMode);
    // mesa simple: los stems se mezclan sin consola; si no, RETRACKER con su vista analogica o la RT-16D
    player.setConsole (consoleMode == 0 ? nullptr : &console);
    if (consoleMode > 0)
    {
        consoleModel.desk = consoleMode == 2 ? "digital" : "analog";
        if (consoleView) consoleView->showDesk (consoleModel.desk);
        consoleDirty = true; consoleDirtyAt = Time::getMillisecondCounter();
    }
    if (announce) statusText = consoleMode == 0 ? "Mesa: simple (sin consola)" : consoleMode == 1 ? "Mesa: RETRACKER analogica" : "Mesa: RT-16D digital";
    repaint();
}

void XtrakerStudio::buildConsole()
{
    consoleModel = rtui::ConsoleModel();
    const int n = player.numChannels();
    for (int i = 0; i < n; ++i)
    {
        rtui::ConsoleChannel c;
        if (i < (int) session.stems.size())
        {
            const auto& st = session.stems[(size_t) i];
            c.role = st.id;
            c.name = rtui::roleName (st.id) != st.id ? rtui::roleName (st.id) : st.name;
            c.colour = rtui::roleColour (st.id) == Colour (0xff9aa5b8) && st.id != "other" ? st.colour : rtui::roleColour (st.id);
            c.tip = st.name;
        }
        else
        {
            c.role = "original"; c.name = "Original"; c.colour = rtui::roleColour ("original");
            c.tip = "La cancion original completa (para comparar, silenciada por defecto)";
        }
        c.s = rtc::ChannelSettings::defaultsFor (c.role);
        consoleModel.ch.push_back (c);
    }
    consoleModel.bpm = session.bpm() > 0 ? session.bpm() : 120.0;
    if (auto f = session.dir.getChildFile ("console.json"); f.existsAsFile()) consoleModel.fromVar (JSON::parse (f));
    consoleModel.referenceName = consoleModel.m.matchRef;
    if (auto rf = session.dir.getChildFile ("reference.txt"); rf.existsAsFile())
    {
        referenceFile = File (rf.loadFileAsString().trim());
        if (referenceFile.existsAsFile()) consoleModel.referenceName = referenceFile.getFileName();
    }
    consoleModel.pushTo (console);
    if (consoleView == nullptr)
    {
        consoleView = std::make_unique<rtui::ConsoleView> (console, consoleModel);
        addChildComponent (*consoleView);
        auto& v = *consoleView;
        v.showTransport = [] { return true; };
        v.onPlay = [this] { playBtn.setToggleState (! player.isPlaying(), sendNotification); };
        v.onStop = [this] { stopBtn.triggerClick(); };
        v.onLoop = [this] { loopBtn.setToggleState (! loopBtn.getToggleState(), sendNotification); };
        v.isPlaying = [this] { return player.isPlaying(); };
        v.isLooping = [this] { return player.loop.load(); };
        v.position = [this] { return player.getPositionSeconds(); };
        v.timeText = [this] {
            auto f = [] (double t) { const int m = (int) (t / 60); return String (m) + ":" + String (t - m * 60, 1).paddedLeft ('0', 4); };
            return f (player.getPositionSeconds()) + " / " + f (player.lengthSeconds());
        };
        v.onChanged = [this] { consoleDirty = true; consoleDirtyAt = Time::getMillisecondCounter(); };
        v.onAud = [this] (int i) {
            if (! onEditInWave) return;
            if (i < (int) session.stems.size()) onEditInWave (session.stems[(size_t) i].playing());
            else if (session.source.existsAsFile()) onEditInWave (session.source);
        };
        v.onMidi = [this] (int i) {
            if (i >= (int) session.stems.size()) return;
            selectStem (i);
            notesView = true;
            showConsoleTab (false);
            if (! session.stems[(size_t) i].notes.isArray()) detectNotes (i);
        };
        v.onInst = [this] (int i) {
            if (i >= (int) session.stems.size()) return;
            PopupMenu m;
            m.addSectionHeader ("Instrumento que toca las notas de " + session.stems[(size_t) i].name);
            const std::pair<const char*, const char*> opts[] = { { "analog", "Sintetizador analogico (SubSynth)" }, { "ws", "Workstation (pianos, cuerdas, pads)" },
                                                                 { "latinws", "Latin Workstation" }, { "ob8", "Polisintetizador OB" }, { "pluck", "Cuerdas pulsadas" },
                                                                 { "stem", "El propio stem afinado (sampler)" } };
            for (auto& [id, name] : opts)
                m.addItem (name, [this, i, idS = String (id)] {
                    const int k = notesToPianoRoll (i, idS);
                    if (k > 0) done (String (k) + " notas al Channel Rack");
                });
            m.showMenuAsync (PopupMenu::Options());
        };
        v.onReference = [this] { pickReference(); };
        v.onAB = [this] { toggleReferenceAB(); };
        v.isAB = [this] { return player.refOn.load(); };
        v.onMatch = [this] { matchReference(); };
    }
    else consoleView->rebuild();
    setupTape();
    resized();
}

// ============================================================================ grabadora RT-8
int XtrakerStudio::stemIndexOf (const String& id) const
{
    for (int i = 0; i < (int) session.stems.size(); ++i) if (session.stems[(size_t) i].id == id) return i;
    return -1;
}

void XtrakerStudio::setupTape()
{
    tapeSettings = rtc::TapeSettings::fromVar (consoleModel.tape);
    const double r = player.getRate() > 0 ? player.getRate() : 44100.0;
    console.tape = nullptr;
    tape.prepare (r, 2048);
    tape.setLength ((int64) std::ceil (player.lengthSeconds() * r));
    for (int i = 0; i < rtc::TapeMachine::numTracks; ++i)
    {
        tape.eraseTrack (i);
        const int si = stemIndexOf ("tape_" + String (i + 1));
        if (si < 0) continue;
        if (auto buf = xtk::StemPlayer::loadForRate (session.stems[(size_t) si].original, r))
        {
            std::vector<float> d ((size_t) buf->getNumSamples());
            for (int k = 0; k < buf->getNumSamples(); ++k) d[(size_t) k] = buf->getSample (0, k);
            tape.setTrack (i, std::move (d));
        }
    }
    console.tape = &tape;
    rtui::TapeHooks h;
    h.play = [this] { if (! player.isPlaying()) playBtn.setToggleState (true, sendNotification); };
    h.pause = [this] { if (player.isPlaying()) playBtn.setToggleState (false, sendNotification); };
    h.seek = [this] (double s) { player.setPositionSeconds (s); repaint(); };
    h.position = [this] { return player.getPositionSeconds(); };
    h.length = [this] { return player.lengthSeconds(); };
    h.isPlaying = [this] { return player.isPlaying(); };
    h.sourceValues = [this] {
        StringArray v { "", "stL", "stR", "g1", "g2", "g3", "g4", "dub" };
        for (auto& c : consoleModel.ch) if (c.role != "original" && ! c.role.startsWith ("tape_")) v.add ("ch:" + c.role);
        return v; };
    h.sourceNames = [this] {
        StringArray v { String (CharPointer_UTF8 ("\xe2\x80\x94")), String (CharPointer_UTF8 ("Est\xc3\xa9reo L")), String (CharPointer_UTF8 ("Est\xc3\xa9reo R")), "Grupo 1", "Grupo 2", "Grupo 3", "Grupo 4", "DUB FX" };
        for (auto& c : consoleModel.ch) if (c.role != "original" && ! c.role.startsWith ("tape_")) v.add (c.name);
        return v; };
    h.hold = [this] (uint64 mask) {
        uint64 bits = 0;
        for (int i = 0; i < rtc::TapeMachine::numTracks; ++i)
            if ((mask >> i) & 1) if (const int si = stemIndexOf ("tape_" + String (i + 1)); si >= 0 && si < 64) bits |= (uint64) 1 << si;
        player.hold = bits; };
    h.tracksRecorded = [this] (const std::set<int>& t) { tapeTracksRecorded (t); };
    h.toConsole = [this] { std::set<int> all; for (int i = 0; i < rtc::TapeMachine::numTracks; ++i) if (tape.hasTrack (i)) all.insert (i); tapeTracksRecorded (all); };
    h.mixdown = [this] { tapeMixdown(); };
    h.toDaw = [this] { tapeToDaw(); };
    h.erase = [this] (const std::set<int>& t) { tapeErase (t); };
    h.changed = [this] { consoleModel.tape = tapeSettings.toVar(); consoleDirty = true; consoleDirtyAt = Time::getMillisecondCounter(); };
    h.message = [this] (const String& m, bool err) { done (m, err); };
    if (consoleView != nullptr) consoleView->setTopUnit (nullptr, 0);
    tapeUnit = std::make_unique<rtui::TapeUnit> (tape, tapeSettings, std::move (h));
    if (consoleView != nullptr) consoleView->setTopUnit (tapeUnit.get(), rtui::TapeUnit::preferredHeight);
}

void XtrakerStudio::tapeTracksRecorded (const std::set<int>& tracks)
{
    if (tracks.empty() || session.dir == File()) return;
    const double r = tape.getSampleRate();
    for (int i : tracks)
    {
        if (! tape.hasTrack (i)) continue;
        AudioBuffer<float> b;
        {
            const SpinLock::ScopedLockType sl (tape.getLock());
            const auto& d = tape.track (i);
            b.setSize (1, (int) d.size());
            for (size_t k = 0; k < d.size(); ++k) b.setSample (0, (int) k, d[k]);
        }
        const auto id = "tape_" + String (i + 1);
        const auto f = session.dir.getChildFile (id + ".wav");
        if (! rtui::writeWav24 (b, r, f)) { done ("No se pudo guardar la pista " + String (i + 1) + " de la cinta", true); continue; }
        int si = stemIndexOf (id);
        if (si < 0)
        {
            xtk::Stem st;
            st.id = id; st.name = "RT-8 cinta " + String (i + 1); st.kind = "mono";
            st.colour = rtui::roleColour (id);
            session.stems.push_back (st);
            si = (int) session.stems.size() - 1;
        }
        auto& st = session.stems[(size_t) si];
        st.original = f; st.current = File(); st.printed = File();
    }
    consoleModel.tape = tapeSettings.toVar();
    saveConsole();
    session.save();
    afterSessionLoaded();
    showConsoleTab (true);
    done ("RT-8: " + String ((int) tracks.size()) + " pista(s) grabadas, guardadas en la sesion y en la consola como canales CINTA.");
}

void XtrakerStudio::tapeMixdown()
{
    const double r = tape.getSampleRate();
    AudioBuffer<float> mix (2, (int) jmax ((int64) 1, tape.getLength()));
    mix.clear();
    {
        const SpinLock::ScopedLockType sl (tape.getLock());
        for (int i = 0; i < rtc::TapeMachine::numTracks; ++i)
        {
            if (! tape.hasTrack (i)) continue;
            const auto& d = tape.track (i);
            const float v = tapeSettings.vol[(size_t) i] <= -39.9f ? 0.0f : Decibels::decibelsToGain (tapeSettings.vol[(size_t) i]);
            const float p = tapeSettings.pan[(size_t) i];
            const float gl = v * std::cos ((p + 1.0f) * 0.25f * MathConstants<float>::pi), gr = v * std::sin ((p + 1.0f) * 0.25f * MathConstants<float>::pi);
            for (int k = 0; k < (int) jmin ((int64) mix.getNumSamples(), (int64) d.size()); ++k) { mix.addSample (0, k, d[(size_t) k] * gl); mix.addSample (1, k, d[(size_t) k] * gr); }
        }
    }
    const auto f = projects::dir ("Exportaciones").getNonexistentChildFile (File::createLegalFileName ((session.songName.isNotEmpty() ? session.songName : String ("Cancion")) + " - RT-8 mezcla"), ".wav");
    if (rtui::writeWav24 (mix, r, f)) { done ("Mezcla de la cinta en " + f.getFullPathName()); f.revealToUser(); }
    else done ("No se pudo escribir la mezcla de la cinta", true);
}

void XtrakerStudio::tapeToDaw()
{
    const double r = tape.getSampleRate();
    const String title = (session.songName.isNotEmpty() ? session.songName : String ("Cancion")) + " - RT-8";
    auto folder = projects::dir ("Exportaciones").getNonexistentChildFile (File::createLegalFileName (title + " para DAW"), {}, true);
    folder.getChildFile ("Audio").createDirectory();
    seq::DawProjectInfo info;
    info.title = title; info.bpm = session.bpm() > 0 ? session.bpm() : 120.0; info.sampleRate = r;
    info.lengthBeats = tape.getLength() / r * info.bpm / 60.0;
    for (int i = 0; i < rtc::TapeMachine::numTracks; ++i)
    {
        if (! tape.hasTrack (i)) continue;
        AudioBuffer<float> b;
        {
            const SpinLock::ScopedLockType sl (tape.getLock());
            const auto& d = tape.track (i);
            b.setSize (2, (int) d.size());
            for (size_t k = 0; k < d.size(); ++k) { b.setSample (0, (int) k, d[k]); b.setSample (1, (int) k, d[k]); }
        }
        seq::DawStem st;
        st.name = "Cinta " + String (i + 1);
        st.audioFile = "Audio/Cinta " + String (i + 1) + ".wav";
        st.seconds = b.getNumSamples() / r;
        st.volume = tapeSettings.vol[(size_t) i] <= -39.9f ? 0.0f : Decibels::decibelsToGain (tapeSettings.vol[(size_t) i]);
        st.pan = tapeSettings.pan[(size_t) i];
        st.colour = Colour (0xff33ffaa);
        if (rtui::writeWav24 (b, r, folder.getChildFile (st.audioFile))) info.stems.push_back (st);
    }
    String err;
    folder.getChildFile (File::createLegalFileName (title) + ".rpp").replaceWithText (seq::makeReaperProject (info));
    seq::writeDawProject (folder.getChildFile (File::createLegalFileName (title) + ".dawproject"), folder, info, err);
    folder.getChildFile ("LEEME - como abrirlo en tu DAW.txt").replaceWithText (seq::makeReadme (info, folder.getFileName()));
    done ("Cinta para tu DAW en " + folder.getFullPathName() + (err.isNotEmpty() ? " (" + err + ")" : String()));
    folder.startAsProcess();
}

void XtrakerStudio::tapeErase (const std::set<int>& tracks)
{
    for (int i : tracks)
    {
        tape.eraseTrack (i);
        const int si = stemIndexOf ("tape_" + String (i + 1));
        if (si >= 0)
        {
            session.stems[(size_t) si].original.deleteFile();
            session.stems.erase (session.stems.begin() + si);
        }
    }
    consoleModel.tape = tapeSettings.toVar();
    saveConsole();
    session.save();
    afterSessionLoaded();
    showConsoleTab (true);
    done ("Cinta borrada (" + String ((int) tracks.size()) + " pista(s))");
}

void XtrakerStudio::saveConsole()
{
    if (session.dir == File() || consoleModel.ch.empty()) return;
    session.dir.getChildFile ("console.json").replaceWithText (JSON::toString (consoleModel.toVar()));
    consoleDirty = false;
}

void XtrakerStudio::pickReference()
{
    chooser = std::make_unique<FileChooser> ("Cancion de referencia", File::getSpecialLocation (File::userMusicDirectory), formats.getWildcardForAllFormats());
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c) {
        const auto f = c.getResult();
        if (! f.existsAsFile()) return;
        statusText = "Cargando referencia...";
        repaint();
        SafePointer<XtrakerStudio> sp (this);
        const double r = player.getRate();
        Thread::launch ([sp, f, r] {
            auto buf = xtk::StemPlayer::loadForRate (f, r);
            MessageManager::callAsync ([sp, f, buf] {
                if (sp == nullptr) return;
                if (buf == nullptr) { sp->done ("No se pudo leer la referencia", true); return; }
                sp->referenceFile = f;
                sp->player.setReference (buf, 1.0f);
                if (sp->session.dir != File()) sp->session.dir.getChildFile ("reference.txt").replaceWithText (f.getFullPathName());
                sp->consoleModel.referenceName = f.getFileName();
                if (sp->consoleView) sp->consoleView->rebuild();
                sp->done ("Referencia lista: " + f.getFileName() + ". Usa A/B para compararla y MATCH para acercar el sonido de tu mezcla.");
            });
        });
    });
}

void XtrakerStudio::toggleReferenceAB()
{
    if (! player.hasReference())
    {
        if (referenceFile.existsAsFile())
        {
            // se carga en segundo plano y la comparacion se activa al terminar
            statusText = "Cargando referencia...";
            repaint();
            SafePointer<XtrakerStudio> sp (this);
            const auto f = referenceFile; const double r = player.getRate();
            Thread::launch ([sp, f, r] {
                auto buf = xtk::StemPlayer::loadForRate (f, r);
                MessageManager::callAsync ([sp, buf] {
                    if (sp == nullptr) return;
                    if (buf == nullptr) { sp->pickReference(); return; }
                    sp->player.setReference (buf, 1.0f);
                    sp->toggleReferenceAB();
                });
            });
            return;
        }
        pickReference();
        return;
    }
    player.refOn = ! player.refOn.load();
    if (! player.isPlaying()) playBtn.setToggleState (true, sendNotification);
    MessageManager::callAsync ([sp = SafePointer<XtrakerStudio> (this)] { if (sp != nullptr && sp->consoleView) sp->consoleView->rebuild(); });
}

void XtrakerStudio::matchReference()
{
    if (! referenceFile.existsAsFile()) { pickReference(); return; }
    if (busyCall != -1) return;
    busy ("MATCH: renderizando la mezcla para compararla con la referencia", -2);
    auto model = std::make_shared<rtui::ConsoleModel> (consoleModel);
    model->m.matchOn = false;   // se mide la mezcla sin la correccion anterior
    auto stems = std::make_shared<std::vector<std::shared_ptr<AudioBuffer<float>>>> (player.channelAudio());
    std::vector<bool> mono;
    for (int i = 0; i < player.numChannels(); ++i) mono.push_back (player.isMono (i));
    const double sr = player.getRate();
    const auto ref = referenceFile;
    SafePointer<XtrakerStudio> sp (this);
    Thread::launch ([sp, model, stems, mono, sr, ref] {
        auto mix = rtui::renderMix (*model, *stems, mono, sr);
        AudioBuffer<float> rb; double rr = 44100.0;
        const bool ok = xtk::readAudio (ref, rb, rr);
        rtui::MatchResult res;
        if (ok && mix.getNumSamples() > 0) res = rtui::matchReference (mix, sr, rb, rr, 0.7f);
        auto refBuf = ok ? xtk::StemPlayer::loadForRate (ref, sr) : nullptr;
        MessageManager::callAsync ([sp, res, ok, refBuf, refName = ref.getFileName()] {
            if (sp == nullptr) return;
            sp->busyCall = -1;
            if (! ok || res.bands.empty()) { sp->done ("No se pudo comparar con la referencia", true); return; }
            auto& m = sp->consoleModel.m;
            m.matchOn = true; m.matchBands = res.bands; m.matchGain = jlimit (-12.0f, 12.0f, res.gainDb); m.matchRef = refName;
            if (refBuf != nullptr)
                sp->player.setReference (refBuf, Decibels::decibelsToGain (-(res.refLoud - res.mixLoud)));   // A/B al mismo volumen
            sp->console.setMaster (m);
            sp->consoleDirty = true; sp->consoleDirtyAt = 0;
            if (sp->consoleView) sp->consoleView->rebuild();
            sp->done ("MATCH: EQ de 10 bandas y " + String (res.gainDb > 0 ? "+" : "") + String (res.gainDb, 1) + " dB para acercarte a " + refName);
        });
    });
}

void XtrakerStudio::renderConsoleTo (const File& out, int onlyChannel, std::function<void (bool)> then)
{
    auto model = std::make_shared<rtui::ConsoleModel> (consoleModel);
    auto stems = std::make_shared<std::vector<std::shared_ptr<AudioBuffer<float>>>> (player.channelAudio());
    std::vector<bool> mono;
    for (int i = 0; i < player.numChannels(); ++i) mono.push_back (player.isMono (i));
    const double sr = player.getRate();
    SafePointer<XtrakerStudio> sp (this);
    Thread::launch ([sp, model, stems, mono, sr, out, onlyChannel, then] {
        const auto mix = rtui::renderMix (*model, *stems, mono, sr, onlyChannel);
        const bool ok = mix.getNumSamples() > 1 && rtui::writeWav24 (mix, sr, out);
        MessageManager::callAsync ([sp, ok, then] { if (sp != nullptr && then) then (ok); });
    });
}
}
