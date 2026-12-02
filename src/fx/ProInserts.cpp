#include "fx/ProInserts.h"
#include "ui/Theme.h"

namespace syntri::fx
{
using namespace juce;

// ============================================================================
void RbjBiquad::design (int type, double sr, double f, double q, double gainDb)
{
    f = jlimit (5.0, sr * 0.49, f);
    q = jmax (0.05, q);
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w = MathConstants<double>::twoPi * f / sr, cw = std::cos (w), sw = std::sin (w), al = sw / (2.0 * q);
    double B0, B1, B2, A0, A1, A2;
    switch (type)
    {
        case 1: { const double s = 2.0 * std::sqrt (A) * al;
                  B0 = A * ((A + 1) - (A - 1) * cw + s); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - s);
                  A0 = (A + 1) + (A - 1) * cw + s; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - s; break; }
        case 2: { const double s = 2.0 * std::sqrt (A) * al;
                  B0 = A * ((A + 1) + (A - 1) * cw + s); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - s);
                  A0 = (A + 1) - (A - 1) * cw + s; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - s; break; }
        case 3: B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = B0; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break;
        case 4: B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = B0; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break;
        case 5: B0 = 1; B1 = -2 * cw; B2 = 1; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break;
        case 6: B0 = al; B1 = 0; B2 = -al; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break;
        case 7: { // inclinacion: shelf grave y agudo opuestos alrededor de f (aproximado con un shelf agudo de pendiente suave)
                  const double At = std::pow (10.0, gainDb / 40.0), s = 2.0 * std::sqrt (At) * std::sin (w) / (2.0 * 0.5);
                  B0 = At * ((At + 1) + (At - 1) * cw + s); B1 = -2 * At * ((At - 1) + (At + 1) * cw); B2 = At * ((At + 1) + (At - 1) * cw - s);
                  A0 = (At + 1) - (At - 1) * cw + s; A1 = 2 * ((At - 1) - (At + 1) * cw); A2 = (At + 1) - (At - 1) * cw - s;
                  const double comp = std::pow (10.0, -gainDb / 40.0); B0 *= comp; B1 *= comp; B2 *= comp; break; }
        default: B0 = 1 + al * A; B1 = -2 * cw; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * cw; A2 = 1 - al / A; break;
    }
    b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
}

double RbjBiquad::magnitudeDb (double sr, double f) const
{
    const double w = MathConstants<double>::twoPi * f / sr;
    const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
    const double m = std::abs ((b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2));
    return 20.0 * std::log10 (jmax (1.0e-12, m));
}

// ============================================================================
// EQ Pro
// ============================================================================
StringArray ProEq::typeNames() { return { "Campana", "Shelf grave", "Shelf agudo", "Paso alto", "Paso bajo", "Muesca", "Paso banda", "Inclinacion" }; }
StringArray ProEq::slopeNames() { return { "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" }; }

ProEq::ProEq() : NativeInsert ("proeq", "EQ Pro (8 bandas, estilo Pro-Q)", "Ecualizador")
{
    static const float defF[numBands] = { 30, 80, 250, 800, 2000, 5000, 10000, 18000 };
    static const int defT[numBands] = { 3, 1, 0, 0, 0, 0, 2, 4 };
    for (int b = 0; b < numBands; ++b)
    {
        const String n ("Banda " + String (b + 1));
        addChoice (bandId (b, "on"), n + ": activa", { "No", "Si" }, 0);
        addChoice (bandId (b, "type"), n + ": tipo", typeNames(), defT[b]);
        addFloat (bandId (b, "freq"), n + ": frecuencia", 10, 22000, defF[b], 1000, "Hz");
        addFloat (bandId (b, "gain"), n + ": ganancia", -30, 30, 0, 0, "dB");
        addFloat (bandId (b, "q"), n + ": Q", 0.1f, 40, 0.707f, 1.5f);
        addChoice (bandId (b, "slope"), n + ": pendiente", slopeNames(), 1);
    }
    addFloat ("out", "Ganancia de salida", -24, 24, 0, 0, "dB");
    addChoice ("analyzer", "Analizador", { "Apagado", "Post EQ" }, 1);
    smoothDb.assign (fftSize / 2 + 1, -120.0f);
}

void ProEq::designBand (int b, Band& band, double sr) const
{
    const int type = (int) v (bandId (b, "type"));
    const double f = v (bandId (b, "freq")), g = v (bandId (b, "gain")), q = v (bandId (b, "q"));
    const bool isPass = type == 3 || type == 4;
    band.numSec = isPass ? (int) v (bandId (b, "slope")) + 1 : 1;
    // Butterworth en cascada: Q de cada seccion para 2N polos
    for (int ch = 0; ch < 2; ++ch)
        for (int s = 0; s < band.numSec; ++s)
        {
            double qs = q;
            if (isPass && band.numSec > 1)
            {
                const int n = band.numSec * 2;
                qs = 1.0 / (2.0 * std::cos (MathConstants<double>::pi * (2.0 * s + 1.0) / (2.0 * n))) * (q / 0.707);
            }
            RbjBiquad tmp;
            tmp.design (type, sr, f, qs, g);
            band.sec[ch][(size_t) s].copyCoeffs (tmp);
        }
}

double ProEq::responseDb (double f) const
{
    double db = v ("out");
    for (int b = 0; b < numBands; ++b)
    {
        if (v (bandId (b, "on")) < 0.5f) continue;
        Band tmp;
        designBand (b, tmp, rate);
        for (int s = 0; s < tmp.numSec; ++s) db += tmp.sec[0][(size_t) s].magnitudeDb (rate, f);
    }
    return db;
}

void ProEq::prepare()
{
    for (auto& b : bands) { for (auto& ch : b.sec) for (auto& s : ch) s.reset(); b.last.fill (-1); }
}

void ProEq::process (AudioBuffer<float>& buf)
{
    const int n = buf.getNumSamples(), nch = jmin (2, buf.getNumChannels());
    for (int b = 0; b < numBands; ++b)
    {
        if (v (bandId (b, "on")) < 0.5f) continue;
        auto& band = bands[(size_t) b];
        const std::array<float, 6> now { v (bandId (b, "type")), v (bandId (b, "freq")), v (bandId (b, "gain")), v (bandId (b, "q")), v (bandId (b, "slope")), (float) rate };
        if (now != band.last) { band.last = now; designBand (b, band, rate); }
        for (int ch = 0; ch < nch; ++ch)
        {
            float* d = buf.getWritePointer (ch);
            for (int s = 0; s < band.numSec; ++s)
            {
                auto& bq = band.sec[ch][(size_t) s];
                for (int i = 0; i < n; ++i) d[i] = bq.process (d[i]);
            }
        }
    }
    buf.applyGain (dbToGain (v ("out")));
    if (v ("analyzer") > 0.5f)
    {
        int p = ringPos.load();
        for (int i = 0; i < n; ++i)
        {
            float m = buf.getSample (0, i);
            if (nch > 1) m = 0.5f * (m + buf.getSample (1, i));
            ring[(size_t) p] = m;
            p = (p + 1) % fftSize;
        }
        ringPos = p;
    }
}

void ProEq::getSpectrum (std::vector<float>& out)
{
    static dsp::FFT fft (fftOrder);
    std::vector<float> data ((size_t) fftSize * 2, 0.0f);
    const int p = ringPos.load();
    for (int i = 0; i < fftSize; ++i)
    {
        const float w = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * i / (fftSize - 1));
        data[(size_t) i] = ring[(size_t) ((p + i) % fftSize)] * w;
    }
    fft.performFrequencyOnlyForwardTransform (data.data());
    for (int k = 0; k <= fftSize / 2; ++k)
    {
        const float db = Decibels::gainToDecibels (data[(size_t) k] * 4.0f / fftSize, -120.0f);
        auto& sm = smoothDb[(size_t) k];
        sm = db > sm ? db : sm * 0.8f + db * 0.2f;   // ataque rapido, caida suave
    }
    out = smoothDb;
}

// ============================================================================
// Editor grafico del EQ Pro
// ============================================================================
class ProEqEditor : public AudioProcessorEditor, private Timer
{
public:
    explicit ProEqEditor (ProEq& e) : AudioProcessorEditor (e), eq (e)
    {
        addAndMakeVisible (outSlider);
        outSlider.setRange (-24, 24, 0.1);
        outSlider.setTextValueSuffix (" dB");
        outSlider.setValue (eq.realValue ("out"), dontSendNotification);
        outSlider.onValueChange = [this] { setReal ("out", (float) outSlider.getValue()); };
        addAndMakeVisible (outLbl);
        addAndMakeVisible (analyzerBtn);
        analyzerBtn.setClickingTogglesState (true);
        analyzerBtn.setToggleState (eq.realValue ("analyzer") > 0.5f, dontSendNotification);
        analyzerBtn.onClick = [this] { setReal ("analyzer", analyzerBtn.getToggleState() ? 1.0f : 0.0f); };
        setSize (900, 460);
        startTimerHz (30);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff15191d));
        auto r = plot();
        g.setColour (Colours::black);
        g.fillRect (r);
        // rejilla
        g.setFont (theme::monoFont (10.0f));
        for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
        {
            const float x = fToX (f);
            g.setColour (Colour (0xff1f2a24));
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            g.setColour (theme::textDim);
            g.drawText (f >= 1000 ? String (f / 1000.0, 0) + "k" : String ((int) f), (int) x - 15, (int) r.getBottom() + 2, 30, 12, Justification::centred);
        }
        for (int db = -24; db <= 24; db += 6)
        {
            const float y = dbToY (db);
            g.setColour (db == 0 ? Colour (0xff2f4a3a) : Colour (0xff1f2a24));
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
            g.setColour (theme::textDim);
            g.drawText (String (db), (int) r.getX() - 30, (int) y - 6, 26, 12, Justification::centredRight);
        }
        // espectro
        if (! spectrum.empty() && analyzerBtn.getToggleState())
        {
            Path sp;
            const double sr = eq.getRate();
            const int bins = (int) spectrum.size();
            sp.startNewSubPath (r.getX(), r.getBottom());
            for (int x = 0; x < (int) r.getWidth(); x += 2)
            {
                const double f = xToF (r.getX() + x);
                const int k = jlimit (1, bins - 1, (int) (f / (sr * 0.5) * (bins - 1)));
                const float db = spectrum[(size_t) k] + 4.5f * (float) std::log2 (jmax (1.0, f / 1000.0)) ; // inclinacion +4.5 dB/oct
                sp.lineTo (r.getX() + x, jlimit (r.getY(), r.getBottom(), jmap (db, -90.0f, 0.0f, r.getBottom(), r.getY())));
            }
            sp.lineTo (r.getRight(), r.getBottom());
            sp.closeSubPath();
            g.setColour (Colour (0x3366aaff));
            g.fillPath (sp);
        }
        // curva total
        Path curve;
        for (int x = 0; x <= (int) r.getWidth(); ++x)
        {
            const float y = jlimit (r.getY() - 2, r.getBottom() + 2, dbToY ((float) eq.responseDb (xToF (r.getX() + x))));
            if (x == 0) curve.startNewSubPath (r.getX(), y); else curve.lineTo (r.getX() + x, y);
        }
        g.setColour (Colour (0xffffe14d));
        g.strokePath (curve, PathStrokeType (2.2f));
        // nodos
        static const Colour cols[8] = { Colour (0xffff5a5a), Colour (0xffffa640), Colour (0xfff5e050), Colour (0xff70e070),
                                        Colour (0xff50d0e0), Colour (0xff5a8aff), Colour (0xffb070ff), Colour (0xffff70c0) };
        for (int b = 0; b < ProEq::numBands; ++b)
        {
            if (eq.realValue (ProEq::bandId (b, "on")) < 0.5f) continue;
            auto p = nodePos (b);
            g.setColour (cols[b].withAlpha (b == selected ? 1.0f : 0.8f));
            g.fillEllipse (p.x - 7, p.y - 7, 14, 14);
            g.setColour (Colours::black);
            g.setFont (theme::uiFont (10.0f, true));
            g.drawText (String (b + 1), (int) p.x - 7, (int) p.y - 7, 14, 14, Justification::centred);
            if (b == selected)
            {
                g.setColour (Colours::white);
                g.drawEllipse (p.x - 9, p.y - 9, 18, 18, 1.5f);
            }
        }
        // informacion de la banda seleccionada
        g.setColour (theme::text);
        g.setFont (theme::uiFont (12.0f));
        String info = "Doble clic: nueva banda  |  Arrastrar: frecuencia/ganancia  |  Rueda: Q  |  Clic derecho: tipo, pendiente, borrar";
        if (selected >= 0)
            info = "Banda " + String (selected + 1) + ": " + ProEq::typeNames()[(int) eq.realValue (ProEq::bandId (selected, "type"))]
                   + "   " + String (eq.realValue (ProEq::bandId (selected, "freq")), 0) + " Hz   "
                   + String (eq.realValue (ProEq::bandId (selected, "gain")), 1) + " dB   Q " + String (eq.realValue (ProEq::bandId (selected, "q")), 2);
        g.drawText (info, 10, getHeight() - 32, getWidth() - 340, 24, Justification::centredLeft);
    }

    void resized() override
    {
        auto b = getLocalBounds().removeFromBottom (36).reduced (8, 6);
        outSlider.setBounds (b.removeFromRight (200));
        outLbl.setBounds (b.removeFromRight (60));
        b.removeFromRight (8);
        analyzerBtn.setBounds (b.removeFromRight (100));
    }

    void mouseDown (const MouseEvent& e) override
    {
        if (e.getNumberOfClicks() >= 2 && nodeAt (e.position) < 0 && ! e.mods.isPopupMenu())
        {
            addBandAt (e.position);
            return;
        }
        selected = nodeAt (e.position);
        if (e.mods.isPopupMenu() && selected >= 0)
        {
            PopupMenu m, types, slopes;
            const int b = selected;
            for (int i = 0; i < ProEq::typeNames().size(); ++i)
                types.addItem (ProEq::typeNames()[i], true, (int) eq.realValue (ProEq::bandId (b, "type")) == i, [this, b, i] { setReal (ProEq::bandId (b, "type"), (float) i); });
            for (int i = 0; i < ProEq::slopeNames().size(); ++i)
                slopes.addItem (ProEq::slopeNames()[i], true, (int) eq.realValue (ProEq::bandId (b, "slope")) == i, [this, b, i] { setReal (ProEq::bandId (b, "slope"), (float) i); });
            m.addSubMenu ("Tipo", types);
            m.addSubMenu ("Pendiente (paso alto / bajo)", slopes);
            m.addItem ("Ganancia a 0 dB", [this, b] { setReal (ProEq::bandId (b, "gain"), 0.0f); });
            m.addItem ("Borrar banda", [this, b] { setReal (ProEq::bandId (b, "on"), 0.0f); selected = -1; });
            m.showMenuAsync ({});
            return;
        }
        if (selected >= 0)
            for (auto* id : { "freq", "gain", "q" })
                if (auto* p = eq.param (ProEq::bandId (selected, id))) p->beginChangeGesture();
        repaint();
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (selected < 0) return;
        auto r = plot();
        setReal (ProEq::bandId (selected, "freq"), (float) xToF (jlimit (r.getX(), r.getRight(), e.position.x)));
        const int type = (int) eq.realValue (ProEq::bandId (selected, "type"));
        if (type != 3 && type != 4 && type != 5)
            setReal (ProEq::bandId (selected, "gain"), jlimit (-30.0f, 30.0f, yToDb (e.position.y)));
    }

    void mouseUp (const MouseEvent&) override
    {
        if (selected >= 0)
            for (auto* id : { "freq", "gain", "q" })
                if (auto* p = eq.param (ProEq::bandId (selected, id))) p->endChangeGesture();
    }

    void mouseDoubleClick (const MouseEvent&) override {}

    void addBandAt (Point<float> pos)
    {
        struct E { Point<float> position; } e { pos };
        for (int b = 0; b < ProEq::numBands; ++b)
            if (eq.realValue (ProEq::bandId (b, "on")) < 0.5f)
            {
                const double f = xToF (e.position.x);
                setReal (ProEq::bandId (b, "on"), 1.0f);
                setReal (ProEq::bandId (b, "type"), f < 40 ? 3.0f : f > 15000 ? 4.0f : 0.0f);
                setReal (ProEq::bandId (b, "freq"), (float) f);
                setReal (ProEq::bandId (b, "gain"), jlimit (-30.0f, 30.0f, yToDb (e.position.y)));
                setReal (ProEq::bandId (b, "q"), 1.0f);
                selected = b;
                break;
            }
    }

    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        const int b = nodeAt (e.position) >= 0 ? nodeAt (e.position) : selected;
        if (b < 0) return;
        const float q = eq.realValue (ProEq::bandId (b, "q"));
        setReal (ProEq::bandId (b, "q"), jlimit (0.1f, 40.0f, q * (w.deltaY > 0 ? 1.15f : 1.0f / 1.15f)));
    }

private:
    ProEq& eq;
    int selected = -1;
    std::vector<float> spectrum;
    Slider outSlider { Slider::LinearHorizontal, Slider::TextBoxRight };
    Label outLbl { {}, "Salida" };
    TextButton analyzerBtn { "Analizador" };

    Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (36, 12).withTrimmedBottom (40); }
    float fToX (double f) const { auto r = plot(); return r.getX() + r.getWidth() * (float) ((std::log10 (jlimit (10.0, 22000.0, f)) - std::log10 (10.0)) / (std::log10 (22000.0) - std::log10 (10.0))); }
    double xToF (float x) const { auto r = plot(); return std::pow (10.0, std::log10 (10.0) + (x - r.getX()) / r.getWidth() * (std::log10 (22000.0) - std::log10 (10.0))); }
    float dbToY (float db) const { auto r = plot(); return r.getCentreY() - db / 30.0f * r.getHeight() * 0.5f; }
    float yToDb (float y) const { auto r = plot(); return (r.getCentreY() - y) / (r.getHeight() * 0.5f) * 30.0f; }
    Point<float> nodePos (int b) const
    {
        const int type = (int) eq.realValue (ProEq::bandId (b, "type"));
        const float g = (type == 3 || type == 4 || type == 5 || type == 6) ? 0.0f : eq.realValue (ProEq::bandId (b, "gain"));
        return { fToX (eq.realValue (ProEq::bandId (b, "freq"))), dbToY (g) };
    }
    int nodeAt (Point<float> p) const
    {
        for (int b = ProEq::numBands - 1; b >= 0; --b)
            if (eq.realValue (ProEq::bandId (b, "on")) > 0.5f && nodePos (b).getDistanceFrom (p) < 10.0f)
                return b;
        return -1;
    }
    void setReal (const String& id, float value)
    {
        if (auto* p = eq.param (id)) p->setValueNotifyingHost (p->toNorm (value));
        repaint();
    }
    void timerCallback() override
    {
        if (analyzerBtn.getToggleState()) eq.getSpectrum (spectrum);
        repaint();
    }
};

AudioProcessorEditor* ProEq::createEditor() { return new ProEqEditor (*this); }

// ============================================================================
// Compresor multibanda
// ============================================================================
MultibandComp::MultibandComp() : NativeInsert ("mbcomp", "Compresor multibanda (3 bandas)", "Dinamica")
{
    addFloat ("x1", "Cruce graves/medios", 40, 1000, 200, 200, "Hz");
    addFloat ("x2", "Cruce medios/agudos", 1000, 12000, 3000, 3000, "Hz");
    const char* names[] = { "Graves", "Medios", "Agudos" };
    for (int b = 0; b < 3; ++b)
    {
        const String p ("m" + String (b + 1)), n (names[b]);
        addFloat (p + "thr", n + ": umbral", -60, 0, -20, 0, "dB");
        addFloat (p + "ratio", n + ": relacion", 1, 20, 3, 4, ":1");
        addFloat (p + "att", n + ": ataque", 0.1f, 200, b == 0 ? 20.0f : 8.0f, 20, "ms");
        addFloat (p + "rel", n + ": liberacion", 10, 2000, b == 0 ? 200.0f : 120.0f, 200, "ms");
        addFloat (p + "gain", n + ": ganancia", -24, 24, 0, 0, "dB");
        addChoice (p + "mode", n + ": estado", { "Activa", "Bypass", "Solo", "Silencio" }, 0);
    }
    addFloat ("out", "Salida", -24, 24, 0, 0, "dB");
    addFloat ("mix", "Mezcla", 0, 100, 100, 0, "%");
}

void MultibandComp::prepare()
{
    dsp::ProcessSpec spec { rate, (uint32) jmax (block, 16), 2 };
    for (auto* f : { &lp1, &hp1, &lp2, &hp2, &ap })
    {
        f->prepare (spec);
        f->reset();
    }
    lp1.setType (dsp::LinkwitzRileyFilterType::lowpass);
    hp1.setType (dsp::LinkwitzRileyFilterType::highpass);
    lp2.setType (dsp::LinkwitzRileyFilterType::lowpass);
    hp2.setType (dsp::LinkwitzRileyFilterType::highpass);
    ap.setType (dsp::LinkwitzRileyFilterType::allpass);
    env.fill (0.0f);
}

void MultibandComp::process (AudioBuffer<float>& b)
{
    const int n = b.getNumSamples(), nch = jmin (2, b.getNumChannels());
    if (low.getNumSamples() < n) { low.setSize (2, n, false, false, true); mid.setSize (2, n, false, false, true); high.setSize (2, n, false, false, true); }
    const float x1 = v ("x1"), x2 = jmax (v ("x2"), x1 * 1.5f);
    lp1.setCutoffFrequency (x1); hp1.setCutoffFrequency (x1);
    lp2.setCutoffFrequency (x2); hp2.setCutoffFrequency (x2); ap.setCutoffFrequency (x2);
    for (int ch = 0; ch < nch; ++ch)
    {
        const float* in = b.getReadPointer (ch);
        float* l = low.getWritePointer (ch); float* m = mid.getWritePointer (ch); float* h = high.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
        {
            // graves = LP1 + paso todo en x2 (para alinear fases); resto = HP1 dividido en x2
            const float lo = ap.processSample (ch, lp1.processSample (ch, in[i]));
            const float rest = hp1.processSample (ch, in[i]);
            l[i] = lo;
            m[i] = lp2.processSample (ch, rest);
            h[i] = hp2.processSample (ch, rest);
        }
    }
    bool anySolo = false;
    for (int k = 0; k < 3; ++k) anySolo = anySolo || (int) v ("m" + String (k + 1) + "mode") == 2;
    AudioBuffer<float>* bandsBuf[3] = { &low, &mid, &high };
    const float mixAmt = v ("mix") * 0.01f;
    auto& dry = dryBuf;
    if (mixAmt < 0.999f)
    {
        if (dry.getNumSamples() < n || dry.getNumChannels() < nch) dry.setSize (2, n, false, false, true);
        for (int ch = 0; ch < nch; ++ch) dry.copyFrom (ch, 0, b, ch, 0, n);
    }
    b.clear();
    for (int k = 0; k < 3; ++k)
    {
        const String p ("m" + String (k + 1));
        const int mode = (int) v (p + "mode");
        if (mode == 3 || (anySolo && mode != 2)) continue;
        auto& buf = *bandsBuf[k];
        if (mode != 1)
        {
            const float thr = v (p + "thr"), ratio = v (p + "ratio");
            const float att = (float) std::exp (-1.0 / (jmax (0.05f, v (p + "att")) * 0.001 * rate));
            const float rel = (float) std::exp (-1.0 / (jmax (1.0f, v (p + "rel")) * 0.001 * rate));
            const float makeup = dbToGain (v (p + "gain"));
            float e = env[(size_t) k];
            for (int i = 0; i < n; ++i)
            {
                float x = std::abs (buf.getSample (0, i));
                if (nch > 1) x = jmax (x, std::abs (buf.getSample (1, i)));
                e = x > e ? x + att * (e - x) : x + rel * (e - x);
                const float lvl = Decibels::gainToDecibels (e, -120.0f);
                const float over = lvl - thr;
                const float gr = over > 0 ? -over * (1.0f - 1.0f / jmax (1.0f, ratio)) : 0.0f;
                const float g = dbToGain (gr) * makeup;
                for (int ch = 0; ch < nch; ++ch) buf.setSample (ch, i, buf.getSample (ch, i) * g);
            }
            env[(size_t) k] = e;
        }
        for (int ch = 0; ch < nch; ++ch) b.addFrom (ch, 0, buf, ch, 0, n);
    }
    const float og = dbToGain (v ("out"));
    for (int ch = 0; ch < nch; ++ch)
    {
        b.applyGain (ch, 0, n, og * mixAmt);
        if (mixAmt < 0.999f) b.addFrom (ch, 0, dry, ch, 0, n, 1.0f - mixAmt);
    }
}

// ============================================================================
std::vector<InsertPreset> proInsertPresets (const String& id)
{
    auto band = [] (int b, int type, float f, float g, float q, int slope = 1) {
        const String p ("b" + String (b));
        return std::vector<std::pair<String, float>> { { p + "on", 1 }, { p + "type", (float) type }, { p + "freq", f }, { p + "gain", g }, { p + "q", q }, { p + "slope", (float) slope } };
    };
    auto mk = [] (const char* name, std::initializer_list<std::vector<std::pair<String, float>>> bands) {
        InsertPreset p { name, { { "analyzer", 1 } } };
        for (auto& b : bands) p.values.insert (p.values.end(), b.begin(), b.end());
        return p;
    };
    if (id == "proeq")
        return { mk ("Plano", {}),
                 mk ("Limpieza de voz", { band (1, 3, 90, 0, 0.707f, 2), band (2, 0, 300, -3, 1.2f), band (3, 0, 3200, 2.5f, 0.9f), band (4, 2, 11000, 2, 0.707f) }),
                 mk ("Bombo moderno", { band (1, 3, 30, 0, 0.707f, 3), band (2, 0, 60, 4, 1.0f), band (3, 0, 380, -6, 2.0f), band (4, 0, 4000, 3, 1.5f) }),
                 mk ("Bajo 808 limpio", { band (1, 3, 28, 0, 0.707f, 3), band (2, 0, 55, 3, 1.2f), band (3, 0, 250, -4, 1.5f), band (4, 4, 6000, 0, 0.707f, 1) }),
                 mk ("Corte de graves 24 dB (HPF 100)", { band (1, 3, 100, 0, 0.707f, 1) }),
                 mk ("Corte de agudos 48 dB (LPF 8k)", { band (1, 4, 8000, 0, 0.707f, 3) }),
                 mk ("Banda telefonica (HP+LP 48 dB)", { band (1, 3, 400, 0, 0.707f, 3), band (2, 4, 3400, 0, 0.707f, 3), band (3, 0, 1500, 4, 1.0f) }),
                 mk ("Master: brillo y cuerpo", { band (1, 3, 25, 0, 0.707f, 2), band (2, 1, 100, 1.5f, 0.707f), band (3, 0, 350, -1, 0.8f), band (4, 2, 12000, 2, 0.707f) }),
                 mk ("Quitar zumbido 60 Hz", { band (1, 5, 60, 0, 12), band (2, 5, 120, 0, 12), band (3, 5, 180, 0, 12) }),
                 mk ("Sonrisa (V)", { band (1, 1, 120, 4, 0.707f), band (2, 0, 1000, -3, 0.6f), band (3, 2, 9000, 4, 0.707f) }) };
    if (id == "mbcomp")
        return { { "Master suave (glue)", { { "x1", 150 }, { "x2", 4000 }, { "m1thr", -18 }, { "m1ratio", 2 }, { "m2thr", -20 }, { "m2ratio", 1.8f }, { "m3thr", -22 }, { "m3ratio", 2 } } },
                 { "Controlar graves", { { "x1", 180 }, { "m1thr", -24 }, { "m1ratio", 5 }, { "m1att", 30 }, { "m2ratio", 1 }, { "m3ratio", 1 } } },
                 { "De-esser de banda ancha", { { "x2", 5000 }, { "m3thr", -30 }, { "m3ratio", 6 }, { "m3att", 1 }, { "m3rel", 60 }, { "m1ratio", 1 }, { "m2ratio", 1 } } },
                 { "Voz al frente", { { "x1", 250 }, { "x2", 3500 }, { "m1thr", -25 }, { "m1ratio", 3 }, { "m2thr", -22 }, { "m2ratio", 3 }, { "m2gain", 2 }, { "m3thr", -26 }, { "m3ratio", 3 } } },
                 { "Bateria contundente", { { "x1", 120 }, { "x2", 5000 }, { "m1thr", -20 }, { "m1ratio", 4 }, { "m1att", 25 }, { "m2thr", -18 }, { "m2ratio", 3 }, { "m2att", 15 }, { "m3thr", -24 }, { "m3ratio", 2 } } } };
    return {};
}
}
