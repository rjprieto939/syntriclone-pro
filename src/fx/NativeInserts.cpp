#include "fx/NativeInserts.h"

namespace syntri::fx
{
using namespace juce;

namespace
{
    /** Parametro de un insert nativo (flotante o lista), compatible con AudioPluginInstance. */
    class NParam : public AudioPluginInstance::HostedParameter
    {
    public:
        NParam (String i, String n, NormalisableRange<float> r, float def, String unit, StringArray ch = {})
            : id (std::move (i)), name (std::move (n)), range (r), label (std::move (unit)), choices (std::move (ch))
        {
            defNorm = choices.isEmpty() ? range.convertTo0to1 (def) : def;
            value = defNorm;
        }
        String getParameterID() const override { return id; }
        float getValue() const override { return value.load(); }
        void setValue (float v) override { value = jlimit (0.0f, 1.0f, v); }
        float getDefaultValue() const override { return defNorm; }
        String getName (int maxLen) const override { return name.substring (0, maxLen); }
        String getLabel() const override { return label; }
        int getNumSteps() const override { return choices.isEmpty() ? AudioProcessor::getDefaultNumParameterSteps() : choices.size(); }
        bool isDiscrete() const override { return ! choices.isEmpty(); }
        StringArray getAllValueStrings() const override { return choices; }
        String getText (float v, int) const override
        {
            if (! choices.isEmpty())
                return choices[jlimit (0, choices.size() - 1, roundToInt (v * (choices.size() - 1)))];
            const float x = range.convertFrom0to1 (v);
            return String (x, std::abs (x) < 10.0f ? 2 : 1);
        }
        float getValueForText (const String& t) const override
        {
            if (! choices.isEmpty())
                return choices.size() > 1 ? (float) jmax (0, choices.indexOf (t)) / (choices.size() - 1) : 0.0f;
            return range.convertTo0to1 (jlimit (range.start, range.end, t.getFloatValue()));
        }
        float real() const
        {
            if (! choices.isEmpty())
                return (float) jlimit (0, choices.size() - 1, roundToInt (value.load() * (choices.size() - 1)));
            return range.convertFrom0to1 (value.load());
        }
        float toNorm (float r) const
        {
            if (! choices.isEmpty())
                return choices.size() > 1 ? jlimit (0.0f, 1.0f, r / (choices.size() - 1)) : 0.0f;
            return range.convertTo0to1 (jlimit (range.start, range.end, r));
        }

    private:
        String id, name;
        NormalisableRange<float> range;
        String label;
        StringArray choices;
        float defNorm = 0.0f;
        std::atomic<float> value { 0.0f };
    };

    // ======================================================================
    // Base: insert nativo como AudioPluginInstance (va en los mismos racks que los VST3)
    // ======================================================================
    class NativeInsert : public AudioPluginInstance
    {
    public:
        NativeInsert (String id, String nm, String cat)
            : AudioPluginInstance (BusesProperties().withInput ("Entrada", AudioChannelSet::stereo(), true)
                                                    .withOutput ("Salida", AudioChannelSet::stereo(), true)),
              insertId (std::move (id)), displayName (std::move (nm)), category (std::move (cat)) {}

        const String getName() const override { return displayName; }
        void fillInPluginDescription (PluginDescription& d) const override
        {
            d.name = d.descriptiveName = displayName;
            d.pluginFormatName = nativeFormatName;
            d.category = category;
            d.manufacturerName = "SyntriClone";
            d.version = "1.0";
            d.fileOrIdentifier = "native:" + insertId;
            d.uniqueId = d.deprecatedUid = insertId.hashCode();
            d.isInstrument = false;
            d.numInputChannels = d.numOutputChannels = 2;
        }
        void prepareToPlay (double sr, int bs) override { rate = sr; block = jmax (16, bs); prepare(); }
        void releaseResources() override {}
        void processBlock (AudioBuffer<float>& b, MidiBuffer&) override
        {
            ScopedNoDenormals nd;
            if (b.getNumChannels() == 0 || b.getNumSamples() == 0) return;
            process (b);
        }
        bool isBusesLayoutSupported (const BusesLayout& l) const override
        {
            const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
            return in == out && (out == AudioChannelSet::stereo() || out == AudioChannelSet::mono());
        }
        double getTailLengthSeconds() const override { return tail; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        AudioProcessorEditor* createEditor() override { return new GenericAudioProcessorEditor (*this); }
        bool hasEditor() const override { return true; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const String getProgramName (int) override { return {}; }
        void changeProgramName (int, const String&) override {}
        void getStateInformation (MemoryBlock& mb) override
        {
            XmlElement x ("NATIVE");
            for (auto& [id, p] : params)
                x.setAttribute (id, (double) p->getValue());
            copyXmlToBinary (x, mb);
        }
        void setStateInformation (const void* d, int n) override
        {
            if (auto x = getXmlFromBinary (d, n))
                for (auto& [id, p] : params)
                    if (x->hasAttribute (id))
                        p->setValueNotifyingHost ((float) x->getDoubleAttribute (id));
        }

    protected:
        String insertId, displayName, category;
        double rate = 44100.0, tail = 0.0;
        int block = 512;
        std::map<String, NParam*> params;

        void addFloat (const String& id, const String& name, float mn, float mx, float def, float skewMid = 0.0f, const String& unit = {})
        {
            NormalisableRange<float> r (mn, mx);
            if (skewMid > mn && skewMid < mx) r.setSkewForCentre (skewMid);
            auto p = std::make_unique<NParam> (id, name, r, def, unit);
            params[id] = p.get();
            addHostedParameter (std::move (p));
        }
        void addChoice (const String& id, const String& name, const StringArray& items, int def)
        {
            auto p = std::make_unique<NParam> (id, name, NormalisableRange<float> (0.0f, 1.0f),
                                               items.size() > 1 ? (float) def / (items.size() - 1) : 0.0f, String(), items);
            params[id] = p.get();
            addHostedParameter (std::move (p));
        }
        float v (const String& id) const
        {
            auto it = params.find (id);
            return it == params.end() ? 0.0f : it->second->real();
        }
        virtual void prepare() = 0;
        virtual void process (AudioBuffer<float>&) = 0;
    };

    float dbToGain (float db) { return Decibels::decibelsToGain (db, -120.0f); }

    // ======================================================================
    class ChannelEq : public NativeInsert
    {
    public:
        ChannelEq() : NativeInsert ("eq", "EQ de canal (4 bandas + HPF)", "Ecualizador")
        {
            addFloat ("hpf", "Paso alto", 20, 1000, 20, 100, "Hz");
            addFloat ("lowFreq", "Graves: frecuencia", 30, 500, 100, 120, "Hz");
            addFloat ("lowGain", "Graves: ganancia", -15, 15, 0, 0, "dB");
            addFloat ("m1Freq", "Medios bajos: frecuencia", 100, 8000, 400, 800, "Hz");
            addFloat ("m1Gain", "Medios bajos: ganancia", -15, 15, 0, 0, "dB");
            addFloat ("m1Q", "Medios bajos: Q", 0.3f, 8, 1, 1.5f);
            addFloat ("m2Freq", "Medios altos: frecuencia", 500, 16000, 3000, 3000, "Hz");
            addFloat ("m2Gain", "Medios altos: ganancia", -15, 15, 0, 0, "dB");
            addFloat ("m2Q", "Medios altos: Q", 0.3f, 8, 1, 1.5f);
            addFloat ("highFreq", "Agudos: frecuencia", 2000, 16000, 10000, 8000, "Hz");
            addFloat ("highGain", "Agudos: ganancia", -15, 15, 0, 0, "dB");
            addFloat ("out", "Salida", -12, 12, 0, 0, "dB");
        }

    private:
        std::array<std::array<dsp::IIR::Filter<float>, 5>, 2> f;
        std::array<float, 11> last {};
        void prepare() override { for (auto& ch : f) for (auto& x : ch) x.reset(); last.fill (-999); }
        void process (AudioBuffer<float>& b) override
        {
            const std::array<float, 11> now { v ("hpf"), v ("lowFreq"), v ("lowGain"), v ("m1Freq"), v ("m1Gain"), v ("m1Q"),
                                              v ("m2Freq"), v ("m2Gain"), v ("m2Q"), v ("highFreq"), v ("highGain") };
            if (now != last)
            {
                last = now;
                using C = dsp::IIR::Coefficients<float>;
                const float ny = (float) rate * 0.45f;
                std::array<C::Ptr, 5> c { C::makeHighPass (rate, jmin (ny, now[0]), 0.707f),
                                          C::makeLowShelf (rate, jmin (ny, now[1]), 0.707f, dbToGain (now[2])),
                                          C::makePeakFilter (rate, jmin (ny, now[3]), now[5], dbToGain (now[4])),
                                          C::makePeakFilter (rate, jmin (ny, now[6]), now[8], dbToGain (now[7])),
                                          C::makeHighShelf (rate, jmin (ny, now[9]), 0.707f, dbToGain (now[10])) };
                for (auto& ch : f)
                    for (size_t i = 0; i < 5; ++i)
                        *ch[i].coefficients = *c[i];
            }
            const bool hp = now[0] > 20.5f;
            const float g = dbToGain (v ("out"));
            for (int ch = 0; ch < jmin (2, b.getNumChannels()); ++ch)
            {
                float* d = b.getWritePointer (ch);
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    float x = d[i];
                    if (hp) x = f[(size_t) ch][0].processSample (x);
                    for (size_t k = 1; k < 5; ++k) x = f[(size_t) ch][k].processSample (x);
                    d[i] = x * g;
                }
            }
        }
    };

    // ======================================================================
    class Compressor : public NativeInsert
    {
    public:
        Compressor() : NativeInsert ("comp", "Compresor", "Dinamica")
        {
            addFloat ("thresh", "Umbral", -60, 0, -18, 0, "dB");
            addFloat ("ratio", "Ratio", 1, 20, 4, 4, ":1");
            addFloat ("attack", "Ataque", 0.1f, 200, 10, 15, "ms");
            addFloat ("release", "Liberacion", 5, 2000, 120, 150, "ms");
            addFloat ("knee", "Codo", 0, 12, 6, 0, "dB");
            addFloat ("makeup", "Ganancia", 0, 24, 0, 0, "dB");
            addFloat ("mix", "Mezcla (paralelo)", 0, 100, 100, 0, "%");
        }
        float gainReductionDb = 0.0f;

    private:
        float env = 0.0f, gdb = 0.0f;
        void prepare() override { env = 0.0f; gdb = 0.0f; }
        void process (AudioBuffer<float>& b) override
        {
            const float T = v ("thresh"), R = v ("ratio"), K = v ("knee"), mk = dbToGain (v ("makeup")), mix = v ("mix") / 100.0f;
            const float att = std::exp (-1.0f / (float) (rate * v ("attack") * 0.001));
            const float rel = std::exp (-1.0f / (float) (rate * v ("release") * 0.001));
            const float det = std::exp (-1.0f / (float) (rate * 0.03));
            const int chans = jmin (2, b.getNumChannels());
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                float lvl = 0.0f;
                for (int ch = 0; ch < chans; ++ch) lvl = jmax (lvl, std::abs (b.getSample (ch, i)));
                env = lvl > env ? lvl : env * det;
                const float in = Decibels::gainToDecibels (env, -120.0f);
                const float d = in - T;
                float out = in;
                if (2 * d >= -K)
                    out = (2 * std::abs (d) <= K && K > 0) ? in + (1 / R - 1) * (d + K / 2) * (d + K / 2) / (2 * K) : T + d / R;
                const float target = out - in;
                gdb = target + (gdb - target) * (target < gdb ? att : rel);
                const float g = dbToGain (gdb) * mk;
                for (int ch = 0; ch < chans; ++ch)
                {
                    const float x = b.getSample (ch, i);
                    b.setSample (ch, i, x * (1 - mix) + x * g * mix);
                }
            }
            gainReductionDb = gdb;
        }
    };

    // ======================================================================
    class Gate : public NativeInsert
    {
    public:
        Gate() : NativeInsert ("gate", "Puerta de ruido", "Dinamica")
        {
            addFloat ("thresh", "Umbral", -80, 0, -45, 0, "dB");
            addFloat ("range", "Atenuacion", 0, 80, 60, 0, "dB");
            addFloat ("attack", "Ataque", 0.1f, 50, 1, 5, "ms");
            addFloat ("hold", "Retencion", 0, 500, 30, 50, "ms");
            addFloat ("release", "Liberacion", 5, 2000, 150, 200, "ms");
        }

    private:
        float g = 0.0f, env = 0.0f;
        int holdLeft = 0;
        void prepare() override { g = 0; env = 0; holdLeft = 0; }
        void process (AudioBuffer<float>& b) override
        {
            const float thr = dbToGain (v ("thresh")), floorG = dbToGain (-v ("range"));
            const float att = 1.0f / jmax (1.0f, (float) (rate * v ("attack") * 0.001));
            const float rel = std::exp (-1.0f / (float) (rate * v ("release") * 0.001));
            const int hold = (int) (rate * v ("hold") * 0.001);
            const float det = std::exp (-1.0f / (float) (rate * 0.005));
            const int chans = jmin (2, b.getNumChannels());
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                float lvl = 0;
                for (int ch = 0; ch < chans; ++ch) lvl = jmax (lvl, std::abs (b.getSample (ch, i)));
                env = lvl > env ? lvl : env * det;
                if (env > thr) { holdLeft = hold; g = jmin (1.0f, g + att); }
                else if (holdLeft > 0) --holdLeft;
                else g = jmax (0.0f, g * rel);
                const float gain = floorG + (1.0f - floorG) * g;
                for (int ch = 0; ch < chans; ++ch) b.setSample (ch, i, b.getSample (ch, i) * gain);
            }
        }
    };

    // ======================================================================
    class Limiter : public NativeInsert
    {
    public:
        Limiter() : NativeInsert ("limiter", "Limitador (look-ahead)", "Dinamica")
        {
            addFloat ("input", "Ganancia de entrada", 0, 24, 0, 0, "dB");
            addFloat ("ceiling", "Techo", -12, 0, -0.3f, 0, "dB");
            addFloat ("release", "Liberacion", 1, 1000, 80, 100, "ms");
        }

    private:
        std::vector<float> dl[2], req;
        int pos = 0, L = 64;
        float g = 1.0f;
        void prepare() override
        {
            L = jmax (8, (int) (rate * 0.0015));
            for (auto& d : dl) d.assign ((size_t) L, 0.0f);
            req.assign ((size_t) L, 1.0f);
            pos = 0; g = 1.0f;
        }
        void process (AudioBuffer<float>& b) override
        {
            const float in = dbToGain (v ("input")), ceil = dbToGain (v ("ceiling"));
            const float relStep = 1.0f - std::exp (-1.0f / (float) (rate * v ("release") * 0.001));
            const int chans = jmin (2, b.getNumChannels());
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                float pk = 0;
                float x[2] {};
                for (int ch = 0; ch < chans; ++ch) { x[ch] = b.getSample (ch, i) * in; pk = jmax (pk, std::abs (x[ch])); }
                req[(size_t) pos] = pk > ceil ? ceil / pk : 1.0f;
                float mn = 1.0f;
                for (float r : req) mn = jmin (mn, r);       // minimo en la ventana de anticipacion
                g = jmin (mn, g + (1.0f - g) * relStep);
                for (int ch = 0; ch < chans; ++ch)
                {
                    const float delayed = dl[ch][(size_t) pos];
                    dl[ch][(size_t) pos] = x[ch];
                    b.setSample (ch, i, jlimit (-ceil, ceil, delayed * g));
                }
                pos = (pos + 1) % L;
            }
        }
    };

    // ======================================================================
    // Saturacion con sobremuestreo x2 (menos aliasing)
    float shape (int type, float x)
    {
        switch (type)
        {
            case 0: { const float y = std::tanh (x * 0.9f + 0.05f * x * x); return y - 0.045f; }      // cinta: suave y algo asimetrica
            case 1: { const float y = x + 0.25f * x * x; return std::tanh (y) - 0.1f * std::tanh (0.25f); } // valvula: armonicos pares
            case 2: return x / std::pow (1.0f + std::pow (std::abs (x), 2.5f), 0.4f);              // transistor: mas duro
            default: return x / (1.0f + std::abs (x));                                              // suave
        }
    }

    class Saturator : public NativeInsert
    {
    public:
        Saturator (bool preampModel)
            : NativeInsert (preampModel ? "preamp" : "saturation", preampModel ? "Previo analogico" : "Saturacion / Cinta",
                            preampModel ? "Calidez" : "Calidez"), preamp (preampModel)
        {
            if (preamp)
            {
                addChoice ("model", "Modelo", { "Valvula clase A (calido)", "Consola de transistores", "Transformador (graves gordos)", "Previo de cinta" }, 0);
                addFloat ("drive", "Ganancia del previo", 0, 40, 12, 12, "dB");
                addFloat ("low", "Graves (100 Hz)", -6, 6, 0, 0, "dB");
                addFloat ("high", "Agudos (10 kHz)", -6, 6, 0, 0, "dB");
                addFloat ("out", "Salida", -36, 12, -6, 0, "dB");
                addFloat ("mix", "Mezcla", 0, 100, 100, 0, "%");
            }
            else
            {
                addChoice ("model", "Tipo", { "Cinta", "Valvula", "Transistor", "Suave" }, 0);
                addFloat ("drive", "Saturacion", 0, 24, 6, 6, "dB");
                addFloat ("tone", "Tono (oscuro / brillante)", -1, 1, 0, 0);
                addFloat ("out", "Salida", -24, 12, 0, 0, "dB");
                addFloat ("mix", "Mezcla", 0, 100, 100, 0, "%");
            }
        }

    private:
        bool preamp;
        dsp::Oversampling<float> os { 2, 1, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR };
        std::array<dsp::IIR::Filter<float>, 2> lowF, highF, hfLoss;
        AudioBuffer<float> dry;
        float lastLow = 99, lastHigh = 99, lastTone = 99;
        int lastModel = -1;
        void prepare() override
        {
            os.reset();
            os.initProcessing ((size_t) block);
            dry.setSize (2, block);
            lastLow = lastHigh = lastTone = 99;
            lastModel = -1;
        }
        void updateFilters()
        {
            using C = dsp::IIR::Coefficients<float>;
            const int model = (int) v ("model");
            const float low = preamp ? v ("low") + (model == 2 ? 2.5f : 0.0f) : 0.0f;
            const float high = preamp ? v ("high") + (model == 3 ? -1.5f : 0.0f) : v ("tone") * 6.0f;
            if (low == lastLow && high == lastHigh && model == lastModel) return;
            lastLow = low; lastHigh = high; lastModel = model;
            for (int ch = 0; ch < 2; ++ch)
            {
                *lowF[(size_t) ch].coefficients = *C::makeLowShelf (rate, 100.0f, 0.7f, dbToGain (low));
                *highF[(size_t) ch].coefficients = *C::makeHighShelf (rate, preamp ? 10000.0f : 4000.0f, 0.7f, dbToGain (high));
                *hfLoss[(size_t) ch].coefficients = *C::makeLowPass (rate, (model == 0 || model == 3) ? 16000.0f : 20000.0f, 0.6f);
            }
        }
        void process (AudioBuffer<float>& b) override
        {
            const int n = b.getNumSamples(), chans = jmin (2, b.getNumChannels());
            if (n > dry.getNumSamples() || n > block) { block = n; prepare(); }
            updateFilters();
            for (int ch = 0; ch < chans; ++ch) dry.copyFrom (ch, 0, b, ch, 0, n);
            const int model = (int) v ("model");
            const int type = preamp ? (model == 0 ? 1 : model == 1 ? 2 : model == 2 ? 0 : 0) : model;
            const float drive = dbToGain (v ("drive"));
            // compensacion: la salida baja con la ganancia para no saltar de nivel
            const float comp = preamp ? 1.0f : 1.0f / jmax (1.0f, std::sqrt (drive));
            AudioBuffer<float> io (b.getArrayOfWritePointers(), chans, n);
            dsp::AudioBlock<float> blockView (io);
            auto up = os.processSamplesUp (blockView);
            for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
            {
                float* d = up.getChannelPointer (ch);
                for (size_t i = 0; i < up.getNumSamples(); ++i)
                    d[i] = shape (type, d[i] * drive) * comp;
            }
            os.processSamplesDown (blockView);
            const float out = dbToGain (v ("out")), mix = v ("mix") / 100.0f;
            for (int ch = 0; ch < chans; ++ch)
            {
                float* d = b.getWritePointer (ch);
                const float* dr = dry.getReadPointer (ch);
                for (int i = 0; i < n; ++i)
                {
                    float x = hfLoss[(size_t) ch].processSample (highF[(size_t) ch].processSample (lowF[(size_t) ch].processSample (d[i])));
                    d[i] = (dr[i] * (1 - mix) + x * mix) * out;
                }
            }
        }
    };

    // ======================================================================
    class ReverbInsert : public NativeInsert
    {
    public:
        ReverbInsert() : NativeInsert ("reverb", "Reverb", "Espacio")
        {
            addFloat ("room", "Tamano", 0, 100, 60, 0, "%");
            addFloat ("damp", "Absorcion", 0, 100, 40, 0, "%");
            addFloat ("width", "Amplitud", 0, 100, 100, 0, "%");
            addFloat ("wet", "Procesada", 0, 100, 25, 0, "%");
            addFloat ("dry", "Original", 0, 100, 100, 0, "%");
            tail = 5.0;
        }

    private:
        Reverb rv;
        void prepare() override { rv.setSampleRate (rate); rv.reset(); }
        void process (AudioBuffer<float>& b) override
        {
            Reverb::Parameters p;
            p.roomSize = v ("room") / 100.0f; p.damping = v ("damp") / 100.0f; p.width = v ("width") / 100.0f;
            p.wetLevel = v ("wet") / 100.0f * 0.6f; p.dryLevel = v ("dry") / 100.0f;
            rv.setParameters (p);
            if (b.getNumChannels() >= 2) rv.processStereo (b.getWritePointer (0), b.getWritePointer (1), b.getNumSamples());
            else rv.processMono (b.getWritePointer (0), b.getNumSamples());
        }
    };

    // ======================================================================
    class DelayInsert : public NativeInsert
    {
    public:
        DelayInsert() : NativeInsert ("delay", "Delay estereo", "Espacio")
        {
            addFloat ("timeL", "Tiempo izquierdo", 1, 2000, 375, 400, "ms");
            addFloat ("timeR", "Tiempo derecho", 1, 2000, 500, 400, "ms");
            addFloat ("fb", "Realimentacion", 0, 95, 35, 0, "%");
            addFloat ("mix", "Mezcla", 0, 100, 25, 0, "%");
            addFloat ("hicut", "Corte de agudos", 1000, 20000, 7000, 5000, "Hz");
            addChoice ("pp", "Ping-pong", { "No", "Si" }, 0);
            tail = 4.0;
        }

    private:
        std::vector<float> line[2];
        int wp = 0;
        float lp[2] {};
        void prepare() override { for (auto& l : line) l.assign ((size_t) (rate * 2.1) + 4, 0.0f); wp = 0; lp[0] = lp[1] = 0; }
        void process (AudioBuffer<float>& b) override
        {
            const int size = (int) line[0].size();
            const int dL = jlimit (1, size - 2, (int) (rate * v ("timeL") * 0.001)), dR = jlimit (1, size - 2, (int) (rate * v ("timeR") * 0.001));
            const float fb = v ("fb") / 100.0f, mix = v ("mix") / 100.0f;
            const float a = 1.0f - std::exp (-MathConstants<float>::twoPi * v ("hicut") / (float) rate);
            const bool pp = v ("pp") > 0.5f && b.getNumChannels() > 1;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float inL = b.getSample (0, i), inR = b.getSample (jmin (1, b.getNumChannels() - 1), i);
                const float oL = line[0][(size_t) ((wp - dL + size) % size)], oR = line[1][(size_t) ((wp - dR + size) % size)];
                lp[0] += a * (oL - lp[0]); lp[1] += a * (oR - lp[1]);
                line[0][(size_t) wp] = (pp ? 0.5f * (inL + inR) : inL) + (pp ? lp[1] : lp[0]) * fb;
                line[1][(size_t) wp] = (pp ? 0.0f : inR) + (pp ? lp[0] : lp[1]) * fb;
                wp = (wp + 1) % size;
                b.setSample (0, i, inL + oL * mix);
                if (b.getNumChannels() > 1) b.setSample (1, i, inR + oR * mix);
            }
        }
    };

    // ======================================================================
    class ChorusInsert : public NativeInsert
    {
    public:
        ChorusInsert() : NativeInsert ("chorus", "Chorus", "Modulacion")
        {
            addFloat ("rate", "Velocidad", 0.05f, 10, 0.8f, 1.5f, "Hz");
            addFloat ("depth", "Profundidad", 0, 100, 30, 0, "%");
            addFloat ("delay", "Retardo central", 1, 30, 7, 0, "ms");
            addFloat ("fb", "Realimentacion", -90, 90, 0, 0, "%");
            addFloat ("mix", "Mezcla", 0, 100, 50, 0, "%");
        }

    private:
        dsp::Chorus<float> ch;
        void prepare() override { ch.prepare ({ rate, (uint32) block, 2 }); ch.reset(); }
        void process (AudioBuffer<float>& b) override
        {
            ch.setRate (v ("rate")); ch.setDepth (v ("depth") / 100.0f); ch.setCentreDelay (v ("delay"));
            ch.setFeedback (v ("fb") / 100.0f); ch.setMix (v ("mix") / 100.0f);
            dsp::AudioBlock<float> blk (b);
            ch.process (dsp::ProcessContextReplacing<float> (blk));
        }
    };

    // ======================================================================
    class FilterInsert : public NativeInsert
    {
    public:
        FilterInsert() : NativeInsert ("filter", "Filtro (paso bajo / alto / banda)", "Filtro")
        {
            addChoice ("type", "Tipo", { "Paso bajo", "Paso alto", "Paso banda" }, 0);
            addFloat ("freq", "Frecuencia", 20, 20000, 2000, 1000, "Hz");
            addFloat ("res", "Resonancia", 0.5f, 10, 0.707f, 1.5f);
            addChoice ("slope", "Pendiente", { "12 dB/oct", "24 dB/oct" }, 0);
        }

    private:
        dsp::StateVariableTPTFilter<float> f1, f2;
        void prepare() override
        {
            for (auto* f : { &f1, &f2 }) { f->prepare ({ rate, (uint32) block, 2 }); f->reset(); }
        }
        void process (AudioBuffer<float>& b) override
        {
            const int t = (int) v ("type");
            const auto type = t == 0 ? dsp::StateVariableTPTFilterType::lowpass : t == 1 ? dsp::StateVariableTPTFilterType::highpass : dsp::StateVariableTPTFilterType::bandpass;
            for (auto* f : { &f1, &f2 })
            {
                f->setType (type);
                f->setCutoffFrequency (jmin (v ("freq"), (float) rate * 0.45f));
                f->setResonance (v ("res"));
            }
            dsp::AudioBlock<float> blk (b);
            dsp::ProcessContextReplacing<float> ctx (blk);
            f1.process (ctx);
            if (v ("slope") > 0.5f) f2.process (ctx);
        }
    };

    struct Entry { const char* id; const char* name; const char* category; std::function<std::unique_ptr<AudioPluginInstance>()> make; };
    const std::vector<Entry>& registry()
    {
        static const std::vector<Entry> r {
            { "eq", "EQ de canal (4 bandas + HPF)", "Ecualizador", [] { return std::make_unique<ChannelEq>(); } },
            { "comp", "Compresor", "Dinamica", [] { return std::make_unique<Compressor>(); } },
            { "gate", "Puerta de ruido", "Dinamica", [] { return std::make_unique<Gate>(); } },
            { "limiter", "Limitador (look-ahead)", "Dinamica", [] { return std::make_unique<Limiter>(); } },
            { "saturation", "Saturacion / Cinta", "Calidez", [] { return std::make_unique<Saturator> (false); } },
            { "preamp", "Previo analogico", "Calidez", [] { return std::make_unique<Saturator> (true); } },
            { "reverb", "Reverb", "Espacio", [] { return std::make_unique<ReverbInsert>(); } },
            { "delay", "Delay estereo", "Espacio", [] { return std::make_unique<DelayInsert>(); } },
            { "chorus", "Chorus", "Modulacion", [] { return std::make_unique<ChorusInsert>(); } },
            { "filter", "Filtro (paso bajo / alto / banda)", "Filtro", [] { return std::make_unique<FilterInsert>(); } },
        };
        return r;
    }
}

Array<PluginDescription> nativeInsertDescriptions()
{
    Array<PluginDescription> out;
    for (auto& e : registry())
    {
        auto p = e.make();
        PluginDescription d;
        p->fillInPluginDescription (d);
        out.add (d);
    }
    return out;
}

std::unique_ptr<AudioPluginInstance> createNativeInsert (const PluginDescription& d)
{
    const auto id = d.fileOrIdentifier.fromFirstOccurrenceOf ("native:", false, false);
    for (auto& e : registry())
        if (id == e.id)
            return e.make();
    return nullptr;
}

std::vector<InsertPreset> insertPresets (const String& id)
{
    if (id == "comp")
        return { { "Voz (4:1, rapido)", { { "thresh", -20 }, { "ratio", 4 }, { "attack", 5 }, { "release", 100 }, { "knee", 6 }, { "makeup", 6 }, { "mix", 100 } } },
                 { "Bateria con pegada", { { "thresh", -18 }, { "ratio", 4 }, { "attack", 25 }, { "release", 80 }, { "knee", 3 }, { "makeup", 5 }, { "mix", 100 } } },
                 { "Compresion paralela (NY)", { { "thresh", -35 }, { "ratio", 10 }, { "attack", 1 }, { "release", 120 }, { "knee", 0 }, { "makeup", 12 }, { "mix", 40 } } },
                 { "Bus de mezcla (glue 2:1)", { { "thresh", -14 }, { "ratio", 2 }, { "attack", 30 }, { "release", 300 }, { "knee", 8 }, { "makeup", 2 }, { "mix", 100 } } },
                 { "Bajo controlado", { { "thresh", -22 }, { "ratio", 6 }, { "attack", 15 }, { "release", 150 }, { "knee", 4 }, { "makeup", 6 }, { "mix", 100 } } } };
    if (id == "eq")
        return { { "Plano", {} },
                 { "Voz: claridad", { { "hpf", 90 }, { "m1Freq", 300 }, { "m1Gain", -3 }, { "m2Freq", 3500 }, { "m2Gain", 3 }, { "highGain", 2 } } },
                 { "Bombo: golpe y cuerpo", { { "lowFreq", 60 }, { "lowGain", 4 }, { "m1Freq", 350 }, { "m1Gain", -5 }, { "m2Freq", 4000 }, { "m2Gain", 4 } } },
                 { "Caja: cuerpo y chasquido", { { "hpf", 80 }, { "m1Freq", 200 }, { "m1Gain", 3 }, { "m2Freq", 5000 }, { "m2Gain", 3 } } },
                 { "Bajo: definicion", { { "hpf", 30 }, { "lowFreq", 80 }, { "lowGain", 3 }, { "m1Freq", 250 }, { "m1Gain", -3 }, { "m2Freq", 800 }, { "m2Gain", 2 } } },
                 { "Guitarra acustica", { { "hpf", 100 }, { "m1Freq", 200 }, { "m1Gain", -2 }, { "highFreq", 10000 }, { "highGain", 3 } } } };
    if (id == "preamp")
        return { { "Valvula calida suave", { { "model", 0 }, { "drive", 10 }, { "out", -5 }, { "mix", 100 } } },
                 { "Valvula empujada", { { "model", 0 }, { "drive", 28 }, { "out", -14 }, { "mix", 100 } } },
                 { "Consola de transistores", { { "model", 1 }, { "drive", 14 }, { "high", 1 }, { "out", -7 }, { "mix", 100 } } },
                 { "Transformador: graves gordos", { { "model", 2 }, { "drive", 16 }, { "low", 2 }, { "out", -8 }, { "mix", 100 } } },
                 { "Previo de cinta", { { "model", 3 }, { "drive", 12 }, { "high", -1 }, { "out", -6 }, { "mix", 100 } } } };
    if (id == "saturation")
        return { { "Cinta sutil", { { "model", 0 }, { "drive", 4 }, { "tone", -0.2f }, { "mix", 100 } } },
                 { "Cinta caliente", { { "model", 0 }, { "drive", 12 }, { "tone", -0.4f }, { "mix", 100 } } },
                 { "Valvula", { { "model", 1 }, { "drive", 9 }, { "mix", 100 } } },
                 { "Distorsion de transistor", { { "model", 2 }, { "drive", 20 }, { "tone", 0.3f }, { "mix", 80 } } },
                 { "Calidez paralela", { { "model", 3 }, { "drive", 18 }, { "mix", 35 } } } };
    if (id == "gate")
        return { { "Bateria (toms)", { { "thresh", -35 }, { "range", 40 }, { "attack", 0.5f }, { "hold", 60 }, { "release", 120 } } },
                 { "Voz (ruido de fondo)", { { "thresh", -50 }, { "range", 20 }, { "attack", 2 }, { "hold", 100 }, { "release", 250 } } } };
    if (id == "limiter")
        return { { "Master -0.3 dB", { { "input", 0 }, { "ceiling", -0.3f }, { "release", 80 } } },
                 { "Master fuerte (+6 dB)", { { "input", 6 }, { "ceiling", -0.3f }, { "release", 150 } } },
                 { "Streaming -1 dB", { { "input", 3 }, { "ceiling", -1 }, { "release", 120 } } } };
    if (id == "reverb")
        return { { "Sala pequena", { { "room", 35 }, { "damp", 60 }, { "wet", 20 } } }, { "Sala grande", { { "room", 85 }, { "damp", 30 }, { "wet", 30 } } },
                 { "Placa vocal", { { "room", 60 }, { "damp", 25 }, { "wet", 25 } } } };
    if (id == "delay")
        return { { "Corchea (120 BPM)", { { "timeL", 250 }, { "timeR", 250 }, { "fb", 35 }, { "mix", 25 } } },
                 { "Ping-pong", { { "timeL", 375 }, { "timeR", 375 }, { "fb", 45 }, { "mix", 30 }, { "pp", 1 } } },
                 { "Slapback", { { "timeL", 90 }, { "timeR", 110 }, { "fb", 5 }, { "mix", 30 } } } };
    if (id == "filter")
        return { { "Telefono (paso banda)", { { "type", 2 }, { "freq", 1500 }, { "res", 1.5f } } },
                 { "Quitar graves (HPF 100)", { { "type", 1 }, { "freq", 100 }, { "res", 0.707f }, { "slope", 1 } } },
                 { "Lo-fi (LPF 3 kHz)", { { "type", 0 }, { "freq", 3000 }, { "res", 1.2f } } } };
    return {};
}

void applyInsertPreset (AudioProcessor& proc, const InsertPreset& p)
{
    for (auto* prm : proc.getParameters())
        if (auto* np = dynamic_cast<NParam*> (prm))
        {
            float norm = np->getDefaultValue();
            for (auto& [id, x] : p.values)
                if (id == np->getParameterID()) norm = np->toNorm (x);
            np->setValueNotifyingHost (norm);
        }
}
}
