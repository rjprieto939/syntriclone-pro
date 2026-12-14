#include "fx/DubUnit.h"
#include "ui/Theme.h"

namespace syntri::fx
{
using namespace juce;

// ============================================================================
// Entrada en vivo para el microfono
// ============================================================================
std::atomic<int> LiveInput::users { 0 };
std::atomic<int> LiveInput::historyUsers { 0 }, LiveInput::historyChannel { 0 };
std::atomic<double> LiveInput::rate { 44100.0 };
namespace
{
    float liveBuf[LiveInput::capacity] {};
    std::atomic<int> liveCount { 0 };
    float histBuf[LiveInput::historySize] {};
    std::atomic<long long> histPos { 0 };
}

long long LiveInput::readHistory (float* dest, int n)
{
    n = jmin (n, historySize);
    const long long end = histPos.load();
    for (int i = 0; i < n; ++i)
    {
        const long long p = end - n + i;
        dest[i] = p >= 0 ? histBuf[(size_t) (p & (historySize - 1))] : 0.0f;
    }
    return end;
}

void LiveInput::write (const float* const* inputs, int numInputs, int numSamples)
{
    if (historyUsers.load() > 0)
    {
        const int ch = historyChannel.load();
        long long p = histPos.load();
        if (inputs != nullptr && ch >= 0 && ch < numInputs && inputs[ch] != nullptr)
            for (int i = 0; i < numSamples; ++i) histBuf[(size_t) ((p + i) & (historySize - 1))] = inputs[ch][i];
        else
            for (int i = 0; i < numSamples; ++i) histBuf[(size_t) ((p + i) & (historySize - 1))] = 0.0f;
        histPos = p + numSamples;
    }
    if (users.load() <= 0) return;
    const int n = jmin (numSamples, capacity);
    if (numInputs <= 0 || inputs == nullptr || inputs[0] == nullptr) { liveCount = 0; return; }
    std::memcpy (liveBuf, inputs[0], sizeof (float) * (size_t) n);
    liveCount = n;
}

int LiveInput::read (float* dest, int n)
{
    const int have = jmin (n, liveCount.load());
    if (have > 0) std::memcpy (dest, liveBuf, sizeof (float) * (size_t) have);
    for (int i = jmax (0, have); i < n; ++i) dest[i] = 0.0f;
    return have;
}

// ============================================================================
DubUnit::DubUnit() : NativeInsert ("dubunit", "DUBWISE U-1 (unidad de dub en vivo, estilo FX-ONE)", "Espacio")
{
    const char* names[4] = { "FX-A Dub siren", "FX-B FM square", "FX-C Lickshot", "FX-D Sonar" };
    const float tuneDef[4] = { 5.0f, 4.0f, 6.0f, 5.0f }, rateDef[4] = { 3.0f, 4.0f, 5.0f, 0 }, sweepDef[4] = { 0.0f, 0.0f, 2.0f, 0 };
    for (int i = 0; i < 4; ++i)
    {
        const String p (gen[i]);
        addFloat (p + "_gain", String (names[i]) + " gain", -12.0f, 6.0f, 0.0f, 0.0f, "dB");
        addFloat (p + "_tune", String (names[i]) + " tune", 0.0f, 10.0f, tuneDef[i]);
        if (i < 3)
        {
            addFloat (p + "_rate", String (names[i]) + " rate", 0.0f, 10.0f, rateDef[i]);
            addFloat (p + "_sweep", String (names[i]) + " sweep", 0.0f, 10.0f, sweepDef[i]);
        }
    }
    addFloat ("fxvol", "FX volume", 0.0f, 10.0f, 6.0f);
    addFloat ("aux_vol", "Aux volume", 0.0f, 10.0f, 7.0f);
    addFloat ("aux_echo", "Aux echo", 0.0f, 10.0f, 0.0f);
    addChoice ("aux_mode", "Aux mode", { "LINE", "SPRING" }, 0);
    addFloat ("mic_gain", "Mic gain", 0.0f, 10.0f, 5.0f);
    addFloat ("mic_echo", "Mic echo", 0.0f, 10.0f, 3.0f);
    addChoice ("mic_mute", "Mic mute", { "ABIERTO", "MUTE" }, 1);
    addFloat ("echo_vol", "Echo volume", 0.0f, 10.0f, 6.0f);
    addFloat ("echo_fb", "Echo feedback", 0.0f, 10.0f, 5.0f);
    addFloat ("echo_filter", "Echo filter", 0.0f, 10.0f, 5.0f);
    addFloat ("echo_delay", "Echo delay", 0.0f, 10.0f, 5.0f);
    addFloat ("out_vol", "Output volume", 0.0f, 10.0f, 7.0f);
    tail = 4.0;
}

DubUnit::~DubUnit()
{
    if (micRegistered) --LiveInput::users;
}

void DubUnit::prepare()
{
    echo.assign ((size_t) (rate * 2.2) + 8, 0.0f);
    springBuf.assign ((size_t) (rate * 0.06) + 8, 0.0f);
    micBuf.assign ((size_t) jmax (block, 4096), 0.0f);
    const int apLen[6] = { 113, 167, 233, 307, 401, 523 };
    for (int i = 0; i < 6; ++i) { apBuf[(size_t) i].assign ((size_t) apLen[i], 0.0f); apPos[(size_t) i] = 0; }
    echoPos = springPos = 0;
    delaySmooth = 0.03 + 1.4 * std::pow (v ("echo_delay") / 10.0, 2.0);
    for (auto& x : g) x = Gen();
}

float DubUnit::genSample (int i, bool on)
{
    auto& s = g[(size_t) i];
    const float tune = tuneK[(size_t) i];
    const float inv = 1.0f / (float) rate;
    if (on && ! s.wasOn) { s.sweep = 0.0f; s.pingT = 10.0; s.pingNext = 0.0f; }
    s.wasOn = on;
    // envolvente de puerta (con un poco de liberacion para que no haga clic)
    s.env += ((on ? 1.0f : 0.0f) - s.env) * (on ? 0.004f : 0.0012f);
    if (i == 3)
    {
        // SONAR: pings senoidales que se repiten mientras se mantiene el disparador
        const double f = 300.0 * std::pow (10.0, (double) tune);
        if (on)
        {
            s.pingNext -= inv;
            if (s.pingNext <= 0.0f) { s.pingT = 0.0; s.pingNext = 0.75f; s.ph = 0.0; }
        }
        s.pingT += inv;
        const float amp = s.pingT < 3.0 ? std::exp ((float) -s.pingT / 0.35f) * jmin (1.0f, (float) s.pingT * 400.0f) : 0.0f;
        s.ph += f * (1.0 - 0.06 * std::exp (-s.pingT / 0.05)) / rate;
        s.ph -= std::floor (s.ph);
        return (float) std::sin (s.ph * MathConstants<double>::twoPi) * amp * 0.8f;
    }
    if (s.env < 1.0e-4f && ! on) return 0.0f;
    // SWEEP: el tono y la velocidad arrancan mas bajos/lentos y suben hasta lo ajustado
    const float swKnob = sweepK[(size_t) i];
    const float swTime = 0.05f + 6.0f * swKnob * swKnob;
    if (swKnob > 0.01f) s.sweep = jmin (1.0f, s.sweep + inv / swTime);
    else s.sweep = 1.0f;
    const float pitchScale = 0.25f + 0.75f * s.sweep, rateScale = 0.15f + 0.85f * s.sweep;
    const double base = 60.0 * std::pow (30.0, (double) tune) * pitchScale;           // 60 Hz .. 1.8 kHz
    const double lfoHz = 0.1 * std::pow (250.0, (double) rateK[(size_t) i]) * rateScale;   // 0.1 .. 25 Hz
    s.lfo += lfoHz / rate;
    s.lfo -= std::floor (s.lfo);
    double f;
    float out;
    if (i == 0)
    {
        // DUB SIREN: oscilador de pulso redondeado con LFO senoidal (el ulular clasico)
        const double l = std::sin (s.lfo * MathConstants<double>::twoPi);
        f = base * std::pow (2.0, l * 0.9);
        s.ph += f / rate; s.ph -= std::floor (s.ph);
        out = std::tanh ((float) std::sin (s.ph * MathConstants<double>::twoPi) * 3.5f) * 0.6f;
    }
    else if (i == 1)
    {
        // FM SQUARE: LFO cuadrado que salta entre dos tonos, oscilador cuadrado
        const double l = s.lfo < 0.5 ? 1.0 : 0.0;
        f = base * (1.0 + l * 0.5);
        s.ph += f / rate; s.ph -= std::floor (s.ph);
        const float sq = s.ph < 0.5 ? 1.0f : -1.0f;
        out = (sq * 0.7f + (float) std::sin (s.ph * MathConstants<double>::twoPi) * 0.3f) * 0.45f;
    }
    else
    {
        // LICKSHOT: LFO en diente de sierra descendente -> disparos de laser
        const double l = 1.0 - s.lfo;
        f = base * std::pow (2.0, l * 3.0 - 0.5);
        s.ph += f / rate; s.ph -= std::floor (s.ph);
        const float saw = (float) (2.0 * s.ph - 1.0), sq = s.ph < 0.5 ? 1.0f : -1.0f;
        out = (saw * 0.5f + sq * 0.3f) * 0.5f;
    }
    return out * s.env;
}

void DubUnit::process (AudioBuffer<float>& b)
{
    const int n = b.getNumSamples();
    const bool micOn = v ("mic_mute") < 0.5f;
    if (micOn != micRegistered) { micRegistered = micOn; micOn ? ++LiveInput::users : --LiveInput::users; }
    if ((int) micBuf.size() < n) micBuf.assign ((size_t) n, 0.0f);   // nunca deberia pasar (bloque mayor que el preparado)
    if (micOn) LiveInput::read (micBuf.data(), n);
    float* L = b.getWritePointer (0);
    float* R = b.getNumChannels() > 1 ? b.getWritePointer (1) : nullptr;

    std::array<float, 4> gg;
    for (int i = 0; i < 4; ++i)
    {
        const String p (gen[i]);
        gg[(size_t) i] = dbToGain (v (p + "_gain"));
        tuneK[(size_t) i] = v (p + "_tune") / 10.0f;
        rateK[(size_t) i] = i < 3 ? v (p + "_rate") / 10.0f : 0.0f;
        sweepK[(size_t) i] = i < 3 ? v (p + "_sweep") / 10.0f : 0.0f;
    }
    const float fxVol = std::pow (v ("fxvol") / 10.0f, 1.5f) * 1.6f;
    const float auxVol = v ("aux_vol") / 7.0f, auxEcho = v ("aux_echo") / 10.0f;
    const bool spring = v ("aux_mode") > 0.5f;
    const float micGain = Decibels::decibelsToGain (-12.0f + v ("mic_gain") * 4.0f), micEcho = v ("mic_echo") / 10.0f;
    const float echoVol = std::pow (v ("echo_vol") / 10.0f, 1.5f) * 1.5f;
    const float fbK = v ("echo_fb") / 10.0f;
    const float fb = fbK * 1.12f;   // por encima de ~9: autooscilacion controlada (soft clip)
    const float filt = v ("echo_filter") / 10.0f;
    const double targetDelay = 0.03 + 1.4 * std::pow (v ("echo_delay") / 10.0, 2.0);
    const float outVol = std::pow (v ("out_vol") / 7.0f, 1.5f);
    const bool isLoop = loop.load(), isCut = cut.load();
    // filtro del eco: paso bajo a la izquierda, plano al centro, paso alto a la derecha
    const float lpHz = filt < 0.48f ? 250.0f * std::pow (80.0f, filt / 0.48f) : 20000.0f;
    const float hpHz = filt > 0.52f ? 20.0f * std::pow (150.0f, (filt - 0.52f) / 0.48f) : 10.0f;
    const float lpA = 1.0f - std::exp (-MathConstants<float>::twoPi * jmin (lpHz, (float) rate * 0.45f) / (float) rate);
    const float hpA = std::exp (-MathConstants<float>::twoPi * hpHz / (float) rate);
    const float micHpA = std::exp (-MathConstants<float>::twoPi * 90.0f / (float) rate);
    std::array<bool, 4> trig;
    for (int i = 0; i < 4; ++i) trig[(size_t) i] = trigger[(size_t) i].load() || (i == 0 && latchA.load());
    std::array<float, 4> gpk {};
    const int es = (int) echo.size();

    for (int k = 0; k < n; ++k)
    {
        // ---- AUX (la senal de la pista)
        float aux = R != nullptr ? 0.5f * (L[k] + R[k]) : L[k];
        if (spring)
        {
            // tanque de muelle emulado: difusores dispersivos + realimentacion corta y oscura ("boing")
            float x = aux * 0.6f + springBuf[(size_t) springPos] * 0.72f;
            for (int a = 0; a < 6; ++a)
            {
                auto& buf = apBuf[(size_t) a];
                int& pos = apPos[(size_t) a];
                const float d = buf[(size_t) pos];
                const float y = -0.62f * x + d;
                buf[(size_t) pos] = x + 0.62f * y;
                pos = (pos + 1) % (int) buf.size();
                x = y;
            }
            springLp += (x - springLp) * 0.35f;
            springBuf[(size_t) springPos] = std::tanh (springLp);
            springPos = (springPos + 1) % (int) springBuf.size();
            aux = aux * 0.55f + springLp * 0.9f;
        }
        // ---- MICROFONO: filtro anti-pop (2 polos a 90 Hz), previo y compresion de rodilla suave
        float mic = 0.0f;
        if (micOn)
        {
            float x = micBuf[(size_t) k];
            micHp1 = micHpA * (micHp1 + x - micPrev1); micPrev1 = x; x = micHp1;
            micHp2 = micHpA * (micHp2 + x - micPrev2); micPrev2 = x; x = micHp2;
            x *= micGain;
            const float lvl = std::abs (x);
            micEnv = lvl > micEnv ? micEnv + (lvl - micEnv) * 0.02f : micEnv * 0.9997f;
            const float envDb = Decibels::gainToDecibels (micEnv + 1.0e-9f), thr = -18.0f, knee = 10.0f;
            float grDb = 0.0f;
            if (envDb > thr - knee * 0.5f)
            {
                const float over = envDb - (thr - knee * 0.5f);
                grDb = envDb < thr + knee * 0.5f ? -(1.0f - 1.0f / 3.0f) * over * over / (2.0f * knee) : -(1.0f - 1.0f / 3.0f) * (envDb - thr);
            }
            mic = x * Decibels::decibelsToGain (grDb + 4.0f);
        }
        // ---- generadores
        float fx = 0.0f;
        for (int i = 0; i < 4; ++i)
        {
            const float s = genSample (i, trig[(size_t) i]) * gg[(size_t) i];
            gpk[(size_t) i] = jmax (gpk[(size_t) i], std::abs (s));
            fx += s;
        }
        fx *= fxVol;
        // ---- ECO de cinta: el tiempo se desliza (cambia el tono como una cinta)
        delaySmooth += (targetDelay - delaySmooth) * (1.0 / (rate * 0.25));
        double rp = echoPos - delaySmooth * rate;
        while (rp < 0) rp += es;
        const int i0 = (int) rp, i1 = (i0 + 1) % es;
        const float frac = (float) (rp - i0);
        float wet = echo[(size_t) i0] + (echo[(size_t) i1] - echo[(size_t) i0]) * frac;
        float send = fx + aux * auxEcho + mic * micEcho;
        float loopIn;
        if (isCut) { loopIn = 0.0f; wet = 0.0f; }
        else if (isLoop) loopIn = wet;   // LOOP: congela lo que hay en el eco
        else
        {
            // camino de realimentacion: filtro LP/HP, cinta (agudos suaves) y saturacion
            float y = wet;
            fbLp += (y - fbLp) * lpA; y = fbLp;
            fbHp = hpA * (fbHp + y - fbHpIn); fbHpIn = y; y = fbHp;
            tapeLp += (y - tapeLp) * 0.55f; y = tapeLp;
            loopIn = std::tanh ((send + y * fb) * 0.9f) / 0.9f;
        }
        echo[(size_t) echoPos] = loopIn;
        if (++echoPos >= es) echoPos = 0;
        const float out = std::tanh ((aux * auxVol + mic + fx + wet * echoVol) * outVol * 0.9f);
        outPeak = jmax (outPeak * 0.99985f, std::abs (out));
        L[k] = out;
        if (R != nullptr) R[k] = out;   // salida mono, como el original
    }
    outMeter = outPeak;
    for (int i = 0; i < 4; ++i) genMeter[(size_t) i] = jmax (gpk[(size_t) i], genMeter[(size_t) i].load() * 0.8f);
    for (int c = 2; c < b.getNumChannels(); ++c) b.clear (c, 0, n);
}

// ============================================================================
// Panel: frontal negro con zonas gris y blanca, mandos con anillo dentado y escala 0-10
// ============================================================================
namespace
{
    const Colour black (0xff0d0d0d), white (0xfff5f5f2), grey (0xff4a4a4a), yellow (0xffffd21f);

    class DubLook : public LookAndFeel_V4
    {
    public:
        void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
        {
            auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
            const float d = jmin (r.getWidth(), r.getHeight());
            const auto c = r.getCentre();
            const bool onLight = s.getProperties().contains ("light"), small = s.getProperties().contains ("small");
            const Colour ink = onLight ? black : white;
            if (small)
            {
                // mando de GAIN pequeno: negro con aro blanco
                const float rr = d * 0.36f;
                g.setColour (white); g.fillEllipse (c.x - rr - 2.5f, c.y - rr - 2.5f, (rr + 2.5f) * 2, (rr + 2.5f) * 2);
                g.setColour (black); g.fillEllipse (c.x - rr, c.y - rr, rr * 2, rr * 2);
                const float ang = a0 + pos * (a1 - a0);
                g.setColour (white);
                g.drawLine (c.x + std::sin (ang) * rr * 0.2f, c.y - std::cos (ang) * rr * 0.2f, c.x + std::sin (ang) * rr * 0.9f, c.y - std::cos (ang) * rr * 0.9f, 2.0f);
                return;
            }
            // escala de rayas
            const float rOut = d * 0.5f - 1.0f, rIn = d * 0.41f;
            for (int i = 0; i <= 30; ++i)
            {
                const float a = a0 + (a1 - a0) * i / 30.0f;
                const bool major = i % 3 == 0;
                g.setColour (ink);
                g.drawLine (c.x + std::sin (a) * rIn, c.y - std::cos (a) * rIn, c.x + std::sin (a) * (major ? rOut : rOut - 4.0f), c.y - std::cos (a) * (major ? rOut : rOut - 4.0f), major ? 3.0f : 2.0f);
            }
            // anillo dentado negro
            const float rg = d * 0.36f;
            Path gear;
            for (int i = 0; i < 48; ++i)
            {
                const float a = MathConstants<float>::twoPi * i / 48.0f;
                const float rad = (i % 2 == 0) ? rg : rg - 3.0f;
                const auto pt = Point<float> (c.x + std::sin (a) * rad, c.y - std::cos (a) * rad);
                if (i == 0) gear.startNewSubPath (pt); else gear.lineTo (pt);
            }
            gear.closeSubPath();
            g.setColour (black);
            g.fillPath (gear);
            g.setColour (onLight ? black : white.withAlpha (0.9f));
            g.strokePath (gear, PathStrokeType (1.5f));
            g.setColour (white);
            g.drawEllipse (c.x - rg * 0.86f, c.y - rg * 0.86f, rg * 1.72f, rg * 1.72f, 2.0f);
            // tapa blanca
            const float rc = rg * 0.7f;
            g.setColour (white);
            g.fillEllipse (c.x - rc, c.y - rc, rc * 2, rc * 2);
            const float ang = a0 + pos * (a1 - a0);
            g.setColour (black);
            g.drawLine (c.x + std::sin (ang) * rc * 0.15f, c.y - std::cos (ang) * rc * 0.15f, c.x + std::sin (ang) * rg * 0.98f, c.y - std::cos (ang) * rg * 0.98f, 3.5f);
            g.setColour (white);
            g.drawLine (c.x + std::sin (ang) * rc * 1.02f, c.y - std::cos (ang) * rc * 1.02f, c.x + std::sin (ang) * rg * 0.98f, c.y - std::cos (ang) * rg * 0.98f, 2.0f);
        }
    };
    DubLook& dubLook() { static DubLook l; return l; }

    Font stencil (float h) { return Font (FontOptions (h, Font::bold)).withHorizontalScale (0.82f); }
}

class DubUnitEditor : public AudioProcessorEditor, private Timer
{
public:
    explicit DubUnitEditor (DubUnit& d) : AudioProcessorEditor (d), unit (d)
    {
        setLookAndFeel (&dubLook());
        setWantsKeyboardFocus (true);
        // posiciones en coordenadas de la foto del frontal (se escalan en tx/ty)
        for (int i = 0; i < 3; ++i)
        {
            const float x = 228.0f + i * 157.0f;
            const String p (DubUnit::gen[i]);
            knob (p + "_tune", "TUNE", x, 308, false, true);
            knob (p + "_rate", "RATE", x, 465, false, true);
            knob (p + "_sweep", "SWEEP", x, 622, false, true);
            knob (p + "_gain", "GAIN", x + 69, 212, true, true);
        }
        knob ("fxvol", "FX\nVOLUME", 698, 387, false, true);
        knob ("d_tune", "TUNE", 698, 622, false, true);
        knob ("d_gain", "GAIN", 768, 535, true, true);
        knob ("aux_vol", "VOLUME", 855, 308, false, true);
        knob ("aux_echo", "ECHO", 855, 465, false, true);
        knob ("mic_gain", "GAIN", 1013, 308, false, true);
        knob ("mic_echo", "ECHO", 1013, 465, false, true);
        knob ("out_vol", "VOLUME", 1170, 465, false, true);
        knob ("echo_vol", "VOLUME", 855, 622, false, false);
        knob ("echo_fb", "FEEDBACK", 1013, 622, false, false);
        knob ("echo_filter", "FILTER", 855, 780, false, false);
        knob ("echo_delay", "DELAY", 1013, 780, false, false);
        setSize (1120, 740);
        startTimerHz (30);
    }
    ~DubUnitEditor() override { setLookAndFeel (nullptr); }

    float tx (float px) const { return 20.0f + (px - 120.0f) * sc; }
    float ty (float py) const { return 20.0f + (py - 140.0f) * sc; }

    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff202022));
        // conectores de la parte de arriba
        for (float jx : { 297.0f, 610.0f, 855.0f, 1013.0f, 1170.0f })
        {
            g.setColour (Colour (0xff9a9a9a));
            g.fillRoundedRectangle (tx (jx) - 26, ty (128), 52, 16, 4);
            g.setColour (Colour (0xff3a3a3a));
            g.drawRoundedRectangle (tx (jx) - 26, ty (128), 52, 16, 4, 1.5f);
        }
        // caja negra redondeada
        auto body = Rectangle<float> (tx (120), ty (140), 1160 * sc, 760 * sc);
        g.setColour (black);
        g.fillRoundedRectangle (body, 40 * sc);
        g.setColour (Colour (0xff3a3a3a));
        g.drawRoundedRectangle (body, 40 * sc, 2.0f);
        // zona gris (AUX / MIC) y zona blanca (ECO / SALIDA)
        g.setColour (grey);
        g.fillRect (Rectangle<float>::leftTopRightBottom (tx (778), ty (160), tx (1092), ty (552)));
        Path wz;
        wz.addRoundedRectangle (tx (778), ty (552), tx (1258) - tx (778), ty (880) - ty (552), 4.0f * sc, 4.0f * sc, false, false, false, true);
        g.setColour (white);
        g.fillPath (wz);
        g.fillRect (Rectangle<float>::leftTopRightBottom (tx (1092), ty (552), tx (1258), ty (560)));
        // esquinas blancas diagonales (decoracion del frontal)
        g.setColour (white);
        Path c1; c1.addTriangle (tx (140), ty (160), tx (215), ty (160), tx (140), ty (300)); g.fillPath (c1);
        Path c2; c2.addTriangle (tx (140), ty (720), tx (140), ty (880), tx (210), ty (880)); g.fillPath (c2);
        Path c3; c3.addTriangle (tx (1180), ty (160), tx (1258), ty (160), tx (1258), ty (290)); g.fillPath (c3);
        // divisores
        g.setColour (white);
        for (float x : { 306.0f, 463.0f, 620.0f }) g.drawLine (tx (x), ty (290), tx (x), ty (850), 2.0f);
        g.drawLine (tx (620), ty (490), tx (778), ty (490), 2.0f);
        g.drawLine (tx (935), ty (290), tx (935), ty (540), 2.0f);
        // cabeceras de los generadores
        const char* fxTag[4] = { "FX-A", "FX-B", "FX-C", "FX-D" };
        const char* fxName[4] = { "DUB SIREN", "FM SQUARE", "LICKSHOT", "SONAR" };
        for (int i = 0; i < 4; ++i)
        {
            const float x = i < 3 ? 228.0f + i * 157.0f : 698.0f;
            const float y = i < 3 ? 198.0f : 512.0f;
            auto tag = Rectangle<float> (tx (x) - 16, ty (y) - 7, 32, 13);
            g.setColour (white); g.fillRect (tag);
            g.setColour (black); g.setFont (stencil (11.0f)); g.drawText (fxTag[i], tag, Justification::centred);
            g.setColour (white); g.setFont (stencil (15.0f));
            g.drawText (fxName[i], Rectangle<float> (tx (x) - 82, ty (y + 26) - 10, 140, 20), Justification::centred);
            // actividad del generador (punto amarillo junto al nombre)
            const float m = jlimit (0.0f, 1.0f, unit.genMeter[(size_t) i].load() * 4.0f);
            if (m > 0.02f) { g.setColour (yellow.withAlpha (m)); g.fillEllipse (tx (x) + 56, ty (y + 26) - 4, 8, 8); }
        }
        // etiquetas de los mandos y "0" / "10"
        for (auto& k : knobs)
        {
            auto bnd = k.s->getBounds().toFloat();
            const Colour ink = k.light ? black : white;
            if (k.small)
            {
                g.setColour (white); g.setFont (stencil (9.5f));
                g.drawText ("-12dB", bnd.getX() - 26, bnd.getBottom() - 16, 30, 10, Justification::centredRight);
                g.drawText ("+6dB", bnd.getRight() - 4, bnd.getBottom() - 16, 30, 10, Justification::centredLeft);
                auto gb = Rectangle<float> (bnd.getCentreX() - 15, bnd.getBottom() - 2, 30, 13);
                g.drawRect (gb, 1.0f); g.drawText ("GAIN", gb, Justification::centred);
                continue;
            }
            for (int side = 0; side < 2; ++side)
            {
                auto box = Rectangle<float> (side == 0 ? bnd.getX() + 2 : bnd.getRight() - 18, bnd.getBottom() - 14, side == 0 ? 11.0f : 17.0f, 12);
                g.setColour (ink); g.fillRect (box);
                g.setColour (k.light ? white : black); g.setFont (stencil (10.0f));
                g.drawText (side == 0 ? "0" : "10", box, Justification::centred);
            }
            g.setColour (ink);
            g.setFont (stencil (k.label.contains ("\n") ? 15.0f : 16.5f));
            if (k.id == "echo_filter")
            {
                g.setFont (stencil (11.0f));
                g.drawText ("LOW\nPASS", bnd.getX() - 34, bnd.getBottom() - 26, 34, 24, Justification::centredRight);
                g.drawText ("HIGH\nPASS", bnd.getRight() + 2, bnd.getBottom() - 26, 36, 24, Justification::centredLeft);
                g.fillEllipse (bnd.getCentreX() - 4, bnd.getY() - 6, 8, 8);
                g.setFont (stencil (16.5f));
            }
            g.drawFittedText (k.label, Rectangle<int> ((int) bnd.getX() - 10, (int) bnd.getBottom() - 2, (int) bnd.getWidth() + 20, k.label.contains ("\n") ? 32 : 18), Justification::centredTop, 2);
        }
        // disparadores
        for (int i = 0; i < 4; ++i)
        {
            auto r = trigRect (i);
            const bool on = unit.trigger[(size_t) i].load() || (i == 0 && unit.latchA.load());
            if (i == 0)
            {
                // FX-A: interruptor basculante (arriba = enganchado, abajo = momentaneo)
                g.setColour (white); g.drawRoundedRectangle (r, 6, 2.0f);
                auto in = r.reduced (10, 8);
                g.setColour (unit.latchA.load() ? yellow : white);
                g.fillRect (in.withHeight (in.getHeight() * 0.5f - 2));
                g.setColour (unit.trigger[0].load() ? yellow : white);
                g.fillRect (in.withTrimmedTop (in.getHeight() * 0.5f + 2));
                g.setColour (black);
                g.drawLine (in.getX(), in.getCentreY(), in.getRight(), in.getCentreY(), 3.0f);
            }
            else
            {
                g.setColour (white); g.drawRect (r, 3.0f);
                auto in = r.reduced (12);
                if (on) { g.setColour (yellow); g.fillRect (in); }
                g.setColour (white); g.drawRect (in, 3.0f);
            }
            // simbolos bajo los disparadores
            Path sym;
            const float cx = r.getCentreX(), cy = ty (855);
            switch (i)
            {
                case 0: sym.startNewSubPath (cx - 16, cy); sym.cubicTo (cx - 8, cy - 12, cx, cy - 12, cx, cy); sym.cubicTo (cx, cy + 12, cx + 8, cy + 12, cx + 16, cy); break;
                case 1: sym.startNewSubPath (cx - 22, cy - 6); sym.lineTo (cx - 4, cy - 6); sym.lineTo (cx - 4, cy + 6); sym.lineTo (cx + 14, cy + 6); sym.lineTo (cx + 14, cy - 2); break;
                case 2: sym.startNewSubPath (cx - 20, cy - 8); sym.lineTo (cx + 20, cy + 6); sym.startNewSubPath (cx - 20, cy - 8); sym.lineTo (cx - 20, cy + 6); sym.lineTo (cx + 20, cy + 6); break;
                default: for (int j = 0; j < 5; ++j) { sym.startNewSubPath (cx - 18 + j * 9, cy - 8); sym.lineTo (cx - 18 + j * 9, cy + 8); }
                         sym.startNewSubPath (cx - 22, cy); sym.lineTo (cx + 22, cy); break;
            }
            g.setColour (white);
            g.strokePath (sym, PathStrokeType (3.0f));
        }
        // logotipo propio en el lugar del de la marca
        g.setColour (white);
        g.setFont (stencil (22.0f));
        g.drawText ("DUB", Rectangle<float> (tx (698) - 50, ty (250), 100, 22), Justification::centred);
        g.drawText ("WISE", Rectangle<float> (tx (698) - 50, ty (276), 100, 22), Justification::centred);
        // AUX INPUT / MICROPHONE / OUTPUT
        auto headerBox = [&g, this] (float x0, float x1, float y, const String& t, bool inverted) {
            auto r = Rectangle<float>::leftTopRightBottom (tx (x0), ty (y) - 9, tx (x1), ty (y) + 9);
            g.setColour (inverted ? white : grey);
            g.fillRect (r);
            g.setColour (inverted ? black : white);
            g.drawRect (r, 1.5f);
            g.setFont (stencil (15.0f));
            g.drawText (t, r, Justification::centred);
        };
        headerBox (785, 925, 182, "AUX INPUT", false);
        headerBox (945, 1083, 182, "MICROPHONE", false);
        headerBox (1100, 1240, 182, "OUTPUT", true);
        // LINE / SPRING + boton MODE, MUTE
        g.setColour (white);
        g.setFont (stencil (10.0f));
        g.drawText ("LINE", tx (775), ty (222), 40, 12, Justification::centred);
        g.drawText ("SPRING", tx (870), ty (222), 50, 12, Justification::centred);
        const bool spring = unit.realValue ("aux_mode") > 0.5f, muted = unit.realValue ("mic_mute") > 0.5f;
        g.setColour (spring ? white.withAlpha (0.25f) : white); g.fillEllipse (tx (855) - 7, ty (218) - 7, 14, 14);   // LED de modo
        drawRoundButton (g, modeRect(), spring);
        g.setColour (white); g.drawRect (modeRect().withY (modeRect().getBottom() + 6).withHeight (13).expanded (8, 0), 1.0f);
        g.drawText ("MODE", modeRect().withY (modeRect().getBottom() + 6).withHeight (13).expanded (8, 0), Justification::centred);
        g.setColour (muted ? Colour (0xffff3b2f) : white.withAlpha (0.25f)); g.fillEllipse (tx (1013) - 7, ty (218) - 7, 14, 14);
        drawRoundButton (g, muteRect(), muted);
        g.setColour (white); g.drawRect (muteRect().withY (muteRect().getBottom() + 6).withHeight (13).expanded (8, 0), 1.0f);
        g.drawText ("MUTE", muteRect().withY (muteRect().getBottom() + 6).withHeight (13).expanded (8, 0), Justification::centred);
        // medidor de LED de la salida
        const char* ledLbl[] = { "0dB", "-1", "-2", "-3", "-4", "-6", "-9", "-13", "-18", "-24" };
        const float ledDb[] = { 0, -1, -2, -3, -4, -6, -9, -13, -18, -24 };
        const float peakDb = Decibels::gainToDecibels (unit.outMeter.load() + 1.0e-9f);
        for (int i = 0; i < 10; ++i)
        {
            const float y = ty (208 + i * 19.4f);
            const bool lit = peakDb >= ledDb[i];
            const Colour lc = i == 0 ? Colour (0xffff3b2f) : i < 3 ? yellow : Colour (0xff36e05a);
            g.setColour (white);
            g.drawLine (tx (1155), y, tx (1185), y, 2.0f);
            g.setColour (lit ? lc : Colour (0xff2a2a2a));
            g.fillEllipse (tx (1170) - 6, y - 6, 12, 12);
            g.setColour (white); g.drawEllipse (tx (1170) - 6, y - 6, 12, 12, 1.2f);
            g.setFont (stencil (11.0f));
            g.drawText (ledLbl[i], tx (1188), y - 6, 40, 12, Justification::centredLeft);
        }
        // ECO: LOOP / CUT
        auto eb = Rectangle<float>::leftTopRightBottom (tx (1100), ty (562), tx (1240), ty (580));
        g.setColour (black); g.fillRect (eb);
        g.setColour (white); g.setFont (stencil (15.0f)); g.drawText ("ECHO", eb, Justification::centred);
        auto sw = loopRect();
        g.setColour (black); g.drawRoundedRectangle (sw, 6, 3.0f);
        auto inner = sw.reduced (10, 8);
        g.drawRect (inner, 2.5f);
        const int pos = unit.loop.load() ? 0 : unit.cut.load() ? 2 : 1;
        const float lx = inner.getX() + inner.getWidth() * (0.2f + 0.3f * pos);
        g.setColour (pos == 1 ? black : yellow);
        g.fillRect (lx - 5, inner.getY() + 3, 10.0f, inner.getHeight() - 6);
        g.setColour (black);
        g.drawRect (lx - 5, inner.getY() + 3, 10.0f, inner.getHeight() - 6, 1.5f);
        g.setFont (stencil (11.0f));
        Path arr;
        const float ay = ty (688);
        arr.addArrow ({ tx (1150), ay, tx (1112), ay }, 6, 14, 8);
        arr.addArrow ({ tx (1190), ay, tx (1228), ay }, 6, 14, 8);
        g.fillPath (arr);
        g.setColour (white);
        g.drawText ("LOOP", tx (1112), ay - 6, tx (1150) - tx (1112), 12, Justification::centred);
        g.drawText ("CUT", tx (1190), ay - 6, tx (1228) - tx (1190), 12, Justification::centred);
        g.setColour (black); g.drawEllipse (tx (1170) - 5, ay - 5, 10, 10, 2.0f);
        // nombre propio del modelo (sin el logotipo de la marca)
        auto logo = Rectangle<float>::leftTopRightBottom (tx (1108), ty (725), tx (1232), ty (830));
        g.setColour (black);
        g.drawRect (logo, 3.0f);
        g.setFont (stencil (38.0f));
        g.drawText ("U-1", logo.withTrimmedBottom (logo.getHeight() * 0.45f), Justification::centred);
        g.setFont (stencil (17.0f));
        g.drawText ("DUBWISE", logo.withTrimmedTop (logo.getHeight() * 0.5f).withTrimmedBottom (8), Justification::centred);
        g.setFont (stencil (12.5f));
        g.drawText ("LIVE DUB UNIT", Rectangle<float> (logo.getX() - 10, logo.getBottom() + 2, logo.getWidth() + 20, 14), Justification::centred);
        // ayuda
        g.setColour (Colours::white.withAlpha (0.5f));
        g.setFont (theme::uiFont (10.5f));
        g.drawText ("Disparadores: clic (o teclas 1-4) - FX-A: mitad de arriba = enganchar - LOOP enclava, CUT mientras se mantiene - MIC = entrada 1 de la tarjeta",
                    10, getHeight() - 18, getWidth() - 20, 14, Justification::centred);
    }

    void resized() override
    {
        for (auto& k : knobs)
        {
            const float d = (k.small ? 46.0f : 128.0f) * sc;
            k.s->setBounds (Rectangle<float> (tx (k.px) - d / 2, ty (k.py) - d / 2, d, d).toNearestInt());
        }
    }

    void mouseDown (const MouseEvent& e) override
    {
        grabKeyboardFocus();
        const auto p = e.position;
        for (int i = 0; i < 4; ++i)
            if (trigRect (i).contains (p))
            {
                if (i == 0 && p.y < trigRect (0).getCentreY()) unit.latchA = ! unit.latchA.load();
                else { unit.trigger[(size_t) i] = true; held = i; }
                repaint();
                return;
            }
        if (modeRect().expanded (6).contains (p)) { toggle ("aux_mode"); return; }
        if (muteRect().expanded (6).contains (p)) { toggle ("mic_mute"); return; }
        auto sw = loopRect();
        if (sw.contains (p))
        {
            if (p.x < sw.getCentreX() - sw.getWidth() * 0.12f) { unit.loop = ! unit.loop.load(); unit.cut = false; }
            else if (p.x > sw.getCentreX() + sw.getWidth() * 0.12f) { unit.cut = true; cutHeld = true; }
            else { unit.loop = false; unit.cut = false; }
            repaint();
        }
    }
    void mouseUp (const MouseEvent&) override
    {
        if (held >= 0) unit.trigger[(size_t) held] = false;
        held = -1;
        if (cutHeld) { unit.cut = false; cutHeld = false; }
        repaint();
    }
    bool keyPressed (const KeyPress& k) override
    {
        const int i = k.getTextCharacter() - '1';
        if (isPositiveAndBelow (i, 4)) { unit.trigger[(size_t) i] = true; keyHeld[(size_t) i] = true; return true; }
        return false;
    }
    bool keyStateChanged (bool) override
    {
        for (int i = 0; i < 4; ++i)
            if (keyHeld[(size_t) i] && ! KeyPress::isKeyCurrentlyDown ('1' + i)) { keyHeld[(size_t) i] = false; unit.trigger[(size_t) i] = false; }
        return false;
    }

private:
    DubUnit& unit;
    const float sc = 1080.0f / 1160.0f;
    struct K { String id, label; float px, py; bool small, dark, light; std::unique_ptr<Slider> s; };
    std::vector<K> knobs;
    int held = -1;
    bool cutHeld = false;
    std::array<bool, 4> keyHeld {};

    void knob (const String& id, const String& label, float px, float py, bool small, bool onDark)
    {
        auto* prm = unit.param (id);
        if (prm == nullptr) return;
        K k { id, label, px, py, small, onDark, ! onDark, std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::NoTextBox) };
        if (small) k.s->getProperties().set ("small", true);
        if (! onDark) k.s->getProperties().set ("light", true);
        k.s->setRange (0.0, 1.0);
        k.s->setValue (prm->getValue(), dontSendNotification);
        k.s->setDoubleClickReturnValue (true, prm->getDefaultValue());
        k.s->setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
        k.s->setPopupDisplayEnabled (true, true, this);
        k.s->textFromValueFunction = [prm] (double v) { return prm->getText ((float) v, 12) + (prm->getLabel().isNotEmpty() ? " " + prm->getLabel() : String()); };
        k.s->onValueChange = [prm, s = k.s.get()] { prm->setValueNotifyingHost ((float) s->getValue()); };
        k.s->setTooltip (prm->getName (60));
        addAndMakeVisible (*k.s);
        knobs.push_back (std::move (k));
    }
    void toggle (const String& id)
    {
        if (auto* prm = unit.param (id)) prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
        repaint();
    }
    Rectangle<float> trigRect (int i) const
    {
        const float x = i < 3 ? 228.0f + i * 157.0f : 698.0f;
        return i == 0 ? Rectangle<float> (tx (x) - 38, ty (727), 76, 104) : Rectangle<float> (tx (x) - 40, ty (740), 80, 80);
    }
    Rectangle<float> modeRect() const { return { tx (927) - 13, ty (220) - 13, 26, 26 }; }
    Rectangle<float> muteRect() const { return { tx (1083) - 13, ty (220) - 13, 26, 26 }; }
    Rectangle<float> loopRect() const { return Rectangle<float> (tx (1170) - 52, ty (628) - 34, 104, 68); }
    static void drawRoundButton (Graphics& g, Rectangle<float> r, bool on)
    {
        g.setColour (white); g.fillEllipse (r.expanded (3));
        g.setColour (black); g.fillEllipse (r);
        g.setColour (on ? yellow : Colour (0xff6a6a6a)); g.fillEllipse (r.reduced (6));
    }
    void timerCallback() override
    {
        for (auto& k : knobs)
            if (! k.s->isMouseButtonDown())
                if (auto* prm = unit.param (k.id); prm != nullptr && std::abs (prm->getValue() - k.s->getValue()) > 1.0e-4)
                    k.s->setValue (prm->getValue(), dontSendNotification);
        repaint();
    }
};

AudioProcessorEditor* DubUnit::createEditor() { return new DubUnitEditor (*this); }

std::unique_ptr<AudioPluginInstance> makeDubUnit() { return std::make_unique<DubUnit>(); }

std::vector<InsertPreset> dubUnitPresets (const String& id)
{
    if (id != "dubunit") return {};
    return { { "Sirena clasica + eco", { { "a_tune", 5 }, { "a_rate", 3 }, { "echo_fb", 6 }, { "echo_delay", 5 }, { "echo_vol", 6 }, { "fxvol", 6 } } },
             { "Sirena con barrido largo", { { "a_tune", 6 }, { "a_rate", 5 }, { "a_sweep", 7 }, { "echo_fb", 6.5f }, { "echo_delay", 6 } } },
             { "Lickshot laser", { { "c_tune", 7 }, { "c_rate", 6 }, { "c_sweep", 1 }, { "echo_fb", 5 }, { "echo_delay", 3.5f }, { "echo_filter", 6.5f } } },
             { "Dub de pista: eco oscuro", { { "aux_echo", 4 }, { "echo_fb", 6.5f }, { "echo_filter", 2.5f }, { "echo_delay", 5.5f }, { "echo_vol", 6 } } },
             { "Muelle (spring) + eco", { { "aux_mode", 1 }, { "aux_echo", 3 }, { "echo_fb", 5 }, { "echo_delay", 4.5f } } },
             { "Toaster (microfono)", { { "mic_mute", 0 }, { "mic_gain", 5 }, { "mic_echo", 5 }, { "echo_fb", 5.5f }, { "echo_delay", 4 } } },
             { "Autooscilacion", { { "echo_fb", 9.6f }, { "echo_filter", 4 }, { "echo_delay", 3 } } } };
}
}
