#include "PMEngine.h"

namespace pm
{
using namespace juce;

// ============================================================================ parametros
const std::vector<ParamSpec>& paramSpecs()
{
    static const std::vector<ParamSpec> s = [] {
        std::vector<ParamSpec> v;
        String sec;
        auto f = [&] (const char* id, const char* name, float mn, float mx, float def, const char* unit = "", float skew = 0) {
            ParamSpec p; p.id = id; p.name = name; p.section = sec; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.skewMid = skew; v.push_back (p); };
        auto c = [&] (const char* id, const char* name, StringArray items, int def) {
            ParamSpec p; p.id = id; p.name = name; p.section = sec; p.min = 0; p.max = (float) items.size() - 1; p.def = (float) def; p.choices = items; v.push_back (p); };
        const StringArray onOff { "Off", "On" }, oct { "16'", "8'", "4'", "2'" };
        sec = "CONTROLLERS";
        f ("glide", "Glide", 0, 10, 3);
        c ("glideOn", "Glide On", onOff, 0);
        f ("bendRange", "Pitch Bend Range", 1, 12, 2, "st");
        c ("kbMode", "KB Mode", { "Poly", "Mono" }, 0);
        f ("monoVoices", "Mono Voices", 1, 6, 1);
        c ("priority", "Mono Priority", { "Low", "High", "Last" }, 0);
        c ("trigger", "Mono Trigger", { "Single", "Multi" }, 1);
        f ("unisonDetune", "Unison Detune", 0, 10, 2);
        c ("hold", "Hold", onOff, 0);
        c ("arpMode", "Arpeggiator", { "Off", "Up", "Down", "Up/Down", "Random" }, 0);
        f ("arpRate", "Arp Rate", 0, 10, 5);
        c ("arpSync", "Arp Sync", { "Free", "Sync" }, 0);
        c ("arpLatch", "Arp Auto Hold", onOff, 0);
        c ("arpOctaves", "Arp Octaves", { "1", "2", "3" }, 0);
        f ("drift", "Analog Drift", 0, 10, 3);
        c ("oversampling", "Oversampling", { "2x", "4x" }, 0);
        sec = "LFO MODULATION";
        f ("lfoRate", "LFO Rate", 0, 10, 5);
        c ("lfoWave", "LFO Waveform", { "Triangle", "Sawtooth", "Ramp", "Square", "Sample & Hold" }, 0);
        f ("lfoAmount", "LFO Amount", 0, 10, 0);
        c ("lfoWheel", "LFO via Mod Wheel", onOff, 1);
        c ("lfoSync", "LFO Sync", { "Free", "Sync" }, 0);
        f ("lfoDelay", "LFO Delay", 0, 10, 0);
        c ("lfoOsc1", "LFO > Osc 1", onOff, 1);
        c ("lfoOsc2", "LFO > Osc 2", onOff, 1);
        c ("lfoOsc3", "LFO > Osc 3", onOff, 1);
        c ("lfoPw1", "LFO > PW 1", onOff, 0);
        c ("lfoPw2", "LFO > PW 2", onOff, 0);
        c ("lfoPw3", "LFO > PW 3", onOff, 0);
        c ("lfoFilter", "LFO > Filter", onOff, 0);
        sec = "VOICE MODULATION";
        f ("vmOsc3", "Osc 3 Amount", 0, 10, 0);
        f ("vmFenv", "Filter Contour Amount", 0, 10, 0);
        c ("vmOsc1", "VM > Osc 1 Freq", onOff, 0);
        c ("vmOsc2", "VM > Osc 2 Freq", onOff, 0);
        c ("vmPw1", "VM > PW 1", onOff, 0);
        c ("vmPw2", "VM > PW 2", onOff, 0);
        c ("vmFilter", "VM > Filter", onOff, 0);
        c ("vmInvert", "VM Invert", onOff, 0);
        sec = "OSCILLATOR 1";
        c ("o1Oct", "Osc 1 Octave", oct, 1);
        c ("o1Saw", "Osc 1 Sawtooth", onOff, 1);
        c ("o1Tri", "Osc 1 Triangle", onOff, 0);
        c ("o1Pulse", "Osc 1 Pulse", onOff, 0);
        f ("o1Pw", "Osc 1 Pulse Width", 0, 10, 0);
        sec = "OSCILLATOR 2";
        c ("o2Oct", "Osc 2 Octave", oct, 1);
        f ("o2Freq", "Osc 2 Frequency", -12, 12, 0, "st");
        c ("o2Saw", "Osc 2 Sawtooth", onOff, 0);
        c ("o2Tri", "Osc 2 Triangle", onOff, 0);
        c ("o2Pulse", "Osc 2 Pulse", onOff, 0);
        f ("o2Pw", "Osc 2 Pulse Width", 0, 10, 0);
        c ("o2Sync", "Sync 2 > 1", onOff, 0);
        sec = "OSCILLATOR 3";
        c ("o3Oct", "Osc 3 Octave", oct, 1);
        f ("o3Freq", "Osc 3 Frequency", -12, 12, 0, "st");
        c ("o3Saw", "Osc 3 Sawtooth", onOff, 0);
        c ("o3Tri", "Osc 3 Triangle", onOff, 0);
        c ("o3Pulse", "Osc 3 Pulse", onOff, 0);
        f ("o3Pw", "Osc 3 Pulse Width", 0, 10, 0);
        c ("o3Low", "Osc 3 Low Freq", onOff, 0);
        c ("o3KbOff", "Osc 3 KB Control Off", onOff, 0);
        sec = "MIXER";
        f ("mix1", "Osc 1 Level", 0, 10, 8);
        f ("mix2", "Osc 2 Level", 0, 10, 0);
        f ("mix3", "Osc 3 Level", 0, 10, 0);
        f ("mixNoise", "Noise Level", 0, 10, 0);
        c ("noiseColor", "Noise", { "White", "Pink" }, 0);
        sec = "FILTER";
        f ("cutoff", "Cutoff", 0, 10, 7);
        f ("emphasis", "Emphasis", 0, 10, 0);
        f ("fContour", "Contour Amount", 0, 10, 0);
        c ("kbTrack", "Keyboard Track", { "Off", "1/3", "2/3", "Full" }, 2);
        c ("bassComp", "Bass Compensation", onOff, 0);
        f ("fA", "Filter Attack", 0, 10, 0);
        f ("fD", "Filter Decay", 0, 10, 5);
        f ("fS", "Filter Sustain", 0, 10, 10);
        f ("fR", "Filter Release", 0, 10, 4);
        sec = "AMPLIFIER";
        f ("aA", "Loudness Attack", 0, 10, 0);
        f ("aD", "Loudness Decay", 0, 10, 5);
        f ("aS", "Loudness Sustain", 0, 10, 10);
        f ("aR", "Loudness Release", 0, 10, 4);
        c ("kbFollow", "Keyboard Follow", onOff, 0);
        c ("returnZero", "Return to Zero", onOff, 0);
        c ("unconditional", "Unconditional Contour", onOff, 0);
        c ("release", "Release", onOff, 1);
        sec = "OUTPUTS";
        f ("progVolume", "Programmable Volume", 0, 10, 8);
        f ("master", "Master Volume", 0, 10, 7);
        return v;
    }();
    return s;
}

int numParams() { return (int) paramSpecs().size(); }

int paramIndex (const String& id)
{
    static const std::map<String, int> m = [] {
        std::map<String, int> r;
        const auto& s = paramSpecs();
        for (int i = 0; i < (int) s.size(); ++i) r[s[(size_t) i].id] = i;
        return r;
    }();
    auto it = m.find (id);
    return it == m.end() ? -1 : it->second;
}

struct Synth::Ix
{
    int glide = paramIndex ("glide"), glideOn = paramIndex ("glideOn"), bendRange = paramIndex ("bendRange"), kbMode = paramIndex ("kbMode"),
        monoVoices = paramIndex ("monoVoices"), priority = paramIndex ("priority"), trig = paramIndex ("trigger"), unisonDetune = paramIndex ("unisonDetune"),
        hold = paramIndex ("hold"), arpMode = paramIndex ("arpMode"), arpRate = paramIndex ("arpRate"), arpSync = paramIndex ("arpSync"),
        arpLatch = paramIndex ("arpLatch"), arpOctaves = paramIndex ("arpOctaves"), drift = paramIndex ("drift"), oversampling = paramIndex ("oversampling"),
        lfoRate = paramIndex ("lfoRate"), lfoWave = paramIndex ("lfoWave"), lfoAmount = paramIndex ("lfoAmount"), lfoWheel = paramIndex ("lfoWheel"),
        lfoSync = paramIndex ("lfoSync"), lfoDelay = paramIndex ("lfoDelay"), lfoOsc1 = paramIndex ("lfoOsc1"), lfoOsc2 = paramIndex ("lfoOsc2"),
        lfoOsc3 = paramIndex ("lfoOsc3"), lfoPw1 = paramIndex ("lfoPw1"), lfoPw2 = paramIndex ("lfoPw2"), lfoPw3 = paramIndex ("lfoPw3"),
        lfoFilter = paramIndex ("lfoFilter"), vmOsc3 = paramIndex ("vmOsc3"), vmFenv = paramIndex ("vmFenv"), vmOsc1 = paramIndex ("vmOsc1"),
        vmOsc2 = paramIndex ("vmOsc2"), vmPw1 = paramIndex ("vmPw1"), vmPw2 = paramIndex ("vmPw2"), vmFilter = paramIndex ("vmFilter"),
        vmInvert = paramIndex ("vmInvert"), o1Oct = paramIndex ("o1Oct"), o1Saw = paramIndex ("o1Saw"), o1Tri = paramIndex ("o1Tri"),
        o1Pulse = paramIndex ("o1Pulse"), o1Pw = paramIndex ("o1Pw"), o2Oct = paramIndex ("o2Oct"), o2Freq = paramIndex ("o2Freq"),
        o2Saw = paramIndex ("o2Saw"), o2Tri = paramIndex ("o2Tri"), o2Pulse = paramIndex ("o2Pulse"), o2Pw = paramIndex ("o2Pw"),
        o2Sync = paramIndex ("o2Sync"), o3Oct = paramIndex ("o3Oct"), o3Freq = paramIndex ("o3Freq"), o3Saw = paramIndex ("o3Saw"),
        o3Tri = paramIndex ("o3Tri"), o3Pulse = paramIndex ("o3Pulse"), o3Pw = paramIndex ("o3Pw"), o3Low = paramIndex ("o3Low"),
        o3KbOff = paramIndex ("o3KbOff"), mix1 = paramIndex ("mix1"), mix2 = paramIndex ("mix2"), mix3 = paramIndex ("mix3"),
        mixNoise = paramIndex ("mixNoise"), noiseColor = paramIndex ("noiseColor"), cutoff = paramIndex ("cutoff"), emphasis = paramIndex ("emphasis"),
        fContour = paramIndex ("fContour"), kbTrack = paramIndex ("kbTrack"), bassComp = paramIndex ("bassComp"), fA = paramIndex ("fA"),
        fD = paramIndex ("fD"), fS = paramIndex ("fS"), fR = paramIndex ("fR"), aA = paramIndex ("aA"), aD = paramIndex ("aD"),
        aS = paramIndex ("aS"), aR = paramIndex ("aR"), kbFollow = paramIndex ("kbFollow"), returnZero = paramIndex ("returnZero"),
        unconditional = paramIndex ("unconditional"), release = paramIndex ("release"), progVolume = paramIndex ("progVolume"), master = paramIndex ("master");
};

namespace
{
    inline float polyBlep (double t, double dt) noexcept
    {
        if (t < dt) { t /= dt; return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }
    inline double timeOf (float knob) { return 0.001 * std::pow (10000.0, juce::jlimit (0.0, 10.0, (double) knob) / 10.0); }   // 1 ms .. 10 s
    const double octShift[4] = { -12, 0, 12, 24 };
    const double arpBeats[] = { 1.0, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125 };   // 1/4 1/8 1/8T 1/16 1/16T 1/32
    const double lfoBeats[] = { 4, 2, 1, 0.5, 1.0 / 3, 0.25, 0.125 };
}

// ============================================================================ motor
Synth::~Synth() = default;

Synth::Synth() : ix (std::make_unique<Ix>())
{
    v.resize (paramSpecs().size());
    for (size_t i = 0; i < v.size(); ++i) v[i] = paramSpecs()[i].def;
    for (int i = 0; i < numVoices; ++i) voices[(size_t) i].rng.setSeed (1234 + i * 77);
}

void Synth::prepare (double sampleRate, int block)
{
    sr = sampleRate;
    maxBlock = jmax (32, block);
    os2 = std::make_unique<dsp::Oversampling<float>> (1, 1, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    os4 = std::make_unique<dsp::Oversampling<float>> (1, 2, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    os2->initProcessing (32);
    os4->initProcessing (32);
    silent.setSize (1, 32);
    silent.clear();
    work.setSize (1, 32);
    reset();
}

void Synth::reset()
{
    for (auto& vc : voices) { vc.gate = vc.sounding = false; vc.fenv = {}; vc.aenv = {}; std::fill (std::begin (vc.s), std::end (vc.s), 0.0f); vc.key = -1; }
    if (os2) os2->reset();
    if (os4) os4->reset();
    held.clear(); sustained.clear(); monoNotes.clear(); arpNotes.clear(); arpPlaying = -1; arpIndex = -1;
    active = 0;
}

void Synth::setValues (const float* values)
{
    for (size_t i = 0; i < v.size(); ++i) v[i] = values[i];
    // HOLD: al activarlo se memoriza el acorde que esta pulsado
    const bool h = P (ix->hold) > 0.5f;
    if (h && ! prevHold)
    {
        std::vector<int> keys = held;
        std::sort (keys.begin(), keys.end());
        keys.erase (std::unique (keys.begin(), keys.end()), keys.end());
        if (keys.size() >= 2) { chord.clear(); for (int k : keys) chord.push_back (k - keys.front()); }
    }
    prevHold = h;
    const bool arpOn = P (ix->arpMode) > 0.5f;
    if (arpOn != prevArpOn)
    {
        // al cambiar de modo, nada queda colgado
        for (auto& vc : voices) if (vc.gate) gateOff (vc, false);
        monoNotes.clear(); arpPlaying = -1; arpIndex = -1;
        arpNotes.clear();
        if (arpOn) { arpNotes = held; std::sort (arpNotes.begin(), arpNotes.end()); }
        else for (int k : held) trigger (k);
    }
    prevArpOn = arpOn;
}

// ---------------------------------------------------------------------------- teclado
void Synth::noteOn (int note, float)
{
    lastNote = note;
    if (held.empty()) lfoDelayT = 0;
    keyDown (note);
}

void Synth::noteOff (int note)
{
    if (sustainDown) { sustained.push_back (note); held.erase (std::remove (held.begin(), held.end(), note), held.end()); return; }
    keyUp (note);
}

void Synth::sustain (bool down)
{
    sustainDown = down;
    if (! down)
    {
        auto s = sustained; sustained.clear();
        for (int k : s) if (std::find (held.begin(), held.end(), k) == held.end()) release (k);
        if (P (ix->arpMode) > 0.5f && P (ix->arpLatch) < 0.5f) { arpNotes = held; std::sort (arpNotes.begin(), arpNotes.end()); }
    }
}

void Synth::allNotesOff()
{
    held.clear(); sustained.clear(); monoNotes.clear(); arpNotes.clear(); arpPlaying = -1; arpIndex = -1;
    for (auto& vc : voices) gateOff (vc, false);
}

void Synth::gateOff (Voice& vc, bool allowUnconditional)
{
    vc.gate = false;
    const bool unc = allowUnconditional && P (ix->unconditional) > 0.5f;
    for (auto* e : { &vc.fenv, &vc.aenv })
        if (e->stage == 1 && unc) e->releaseAfterAttack = true; else if (e->stage != 0) e->stage = 4;
}

void Synth::keyDown (int note)
{
    const bool wasEmpty = held.empty();
    held.erase (std::remove (held.begin(), held.end(), note), held.end());
    held.push_back (note);
    if (P (ix->arpMode) > 0.5f)
    {
        if (P (ix->arpLatch) > 0.5f && wasEmpty) arpNotes.clear();   // AUTO HOLD: un acorde nuevo reemplaza al anterior
        if (std::find (arpNotes.begin(), arpNotes.end(), note) == arpNotes.end()) arpNotes.push_back (note);
        std::sort (arpNotes.begin(), arpNotes.end());
        if (arpPlaying < 0) { arpCount = 1.0e9; }   // primer paso inmediato
        return;
    }
    trigger (note);
}

void Synth::keyUp (int note)
{
    held.erase (std::remove (held.begin(), held.end(), note), held.end());
    if (P (ix->arpMode) > 0.5f)
    {
        if (P (ix->arpLatch) < 0.5f) arpNotes.erase (std::remove (arpNotes.begin(), arpNotes.end(), note), arpNotes.end());
        return;
    }
    release (note);
}

void Synth::trigger (int note)
{
    std::vector<int> notes { note };
    if (P (ix->hold) > 0.5f && chord.size() >= 2) { notes.clear(); for (int iv : chord) notes.push_back (note + iv); }
    const bool mono = P (ix->kbMode) > 0.5f;
    for (int n : notes)
    {
        if (n < 0 || n > 127) continue;
        if (mono)
        {
            monoNotes.erase (std::remove (monoNotes.begin(), monoNotes.end(), n), monoNotes.end());
            const bool wasEmpty = monoNotes.empty();
            monoNotes.push_back (n);
            monoUpdate (wasEmpty || P (ix->trig) > 0.5f);
            continue;
        }
        // poly: misma tecla -> la misma voz; si no, la voz libre mas antigua; si no, la mas antigua
        Voice* best = nullptr;
        for (auto& vc : voices) if (vc.gate && vc.key == n) best = &vc;
        if (! best) for (auto& vc : voices) if (! vc.sounding && (! best || vc.age < best->age)) best = &vc;
        if (! best) for (auto& vc : voices) if (! vc.gate && (! best || vc.age < best->age)) best = &vc;
        if (! best) for (auto& vc : voices) if (! best || vc.age < best->age) best = &vc;
        best->detune = 0;
        voiceOn (*best, n, n, true);
    }
}

void Synth::release (int note)
{
    std::vector<int> notes { note };
    if (P (ix->hold) > 0.5f && chord.size() >= 2) { notes.clear(); for (int iv : chord) notes.push_back (note + iv); }
    const bool mono = P (ix->kbMode) > 0.5f;
    for (int n : notes)
    {
        if (mono)
        {
            const bool had = std::find (monoNotes.begin(), monoNotes.end(), n) != monoNotes.end();
            monoNotes.erase (std::remove (monoNotes.begin(), monoNotes.end(), n), monoNotes.end());
            if (had) monoUpdate (P (ix->trig) > 0.5f && ! monoNotes.empty());
            continue;
        }
        for (auto& vc : voices)
            if (vc.gate && vc.key == n) gateOff (vc, true);
    }
}

void Synth::monoUpdate (bool retrig)
{
    const int nv = jlimit (1, numVoices, (int) std::round (P (ix->monoVoices)));
    if (monoNotes.empty())
    {
        for (auto& vc : voices) if (vc.gate) gateOff (vc, true);
        return;
    }
    int n = monoNotes.back();
    const int pr = (int) std::round (P (ix->priority));
    if (pr == 0) n = *std::min_element (monoNotes.begin(), monoNotes.end());
    else if (pr == 1) n = *std::max_element (monoNotes.begin(), monoNotes.end());
    const float spread = P (ix->unisonDetune) / 10.0f * 0.35f;   // hasta +-35 centesimas
    for (int i = 0; i < numVoices; ++i)
    {
        auto& vc = voices[(size_t) i];
        if (i >= nv) { if (vc.gate) gateOff (vc, false); continue; }
        vc.detune = nv > 1 ? spread * ((float) i - (nv - 1) * 0.5f) / ((nv - 1) * 0.5f) : 0.0f;
        voiceOn (vc, n, n, retrig || ! vc.gate);
    }
}

void Synth::envStart (Env& e, bool returnToZero)
{
    if (returnToZero) e.v = 0;
    e.stage = 1;
    e.releaseAfterAttack = false;
}

void Synth::voiceOn (Voice& vc, int note, int key, bool retrig)
{
    const bool glide = P (ix->glideOn) > 0.5f;
    if (! vc.sounding || ! glide) vc.pitch = note;
    vc.target = note;
    vc.note = note;
    vc.key = key;
    if (retrig || ! vc.gate)
    {
        const bool rz = P (ix->returnZero) > 0.5f;
        envStart (vc.fenv, rz || ! vc.sounding);
        envStart (vc.aenv, rz || ! vc.sounding);
        if (! vc.sounding) { std::fill (std::begin (vc.s), std::end (vc.s), 0.0f); for (auto& p : vc.ph) p = vc.rng.nextDouble(); }
    }
    // deriva analogica de esta voz (tolerancias de los componentes)
    const float dr = P (ix->drift) / 10.0f;
    vc.envDrift = 1.0f + (vc.rng.nextFloat() - 0.5f) * 0.12f * dr;
    vc.cutDrift = (vc.rng.nextFloat() - 0.5f) * 0.08f * dr;
    vc.gate = true;
    vc.sounding = true;
    vc.age = ++counter;
}

// ---------------------------------------------------------------------------- arpegiador
void Synth::stepArp()
{
    // nota anterior fuera
    if (arpPlaying >= 0) { release (arpPlaying); arpPlaying = -1; }
    if (arpNotes.empty()) { arpIndex = -1; return; }
    std::vector<int> seq;
    const int octs = 1 + (int) std::round (P (ix->arpOctaves));
    for (int o = 0; o < octs; ++o) for (int nn : arpNotes) seq.push_back (nn + 12 * o);
    const int mode = (int) std::round (P (ix->arpMode));
    const int N = (int) seq.size();
    if (mode == 1) arpIndex = (arpIndex + 1) % N;
    else if (mode == 2) arpIndex = arpIndex <= 0 ? N - 1 : arpIndex - 1;
    else if (mode == 3)
    {
        if (N == 1) arpIndex = 0;
        else
        {
            if (arpIndex < 0) { arpIndex = 0; arpDir = 1; }
            else
            {
                arpIndex += arpDir;
                if (arpIndex >= N) { arpIndex = N - 2; arpDir = -1; }
                if (arpIndex < 0) { arpIndex = 1; arpDir = 1; }
            }
        }
    }
    else arpIndex = rng.nextInt (N);
    arpIndex = jlimit (0, N - 1, arpIndex);
    arpPlaying = seq[(size_t) arpIndex];
    trigger (arpPlaying);
}

// ---------------------------------------------------------------------------- envolventes
float Synth::envTick (Env& e, float ca, float cd, float s, float cr, bool)
{
    switch (e.stage)
    {
        case 1:
            e.v += (1.3f - e.v) * ca;
            if (e.v >= 1.0f) { e.v = 1.0f; e.stage = e.releaseAfterAttack ? 4 : 2; }
            break;
        case 2: e.v += (s - e.v) * cd; break;
        case 4:
            e.v += (0.0f - e.v) * cr;
            if (e.v < 1.0e-5f) { e.v = 0; e.stage = 0; }
            break;
        default: break;
    }
    return e.v;
}

// ---------------------------------------------------------------------------- audio
void Synth::render (float* L, float* R, int n)
{
    ScopedNoDenormals nd;
    int done = 0;
    while (done < n)
    {
        const int m = jmin (32, n - done);
        // reloj del arpegiador
        if (P (ix->arpMode) > 0.5f)
        {
            double stepSec;
            if (P (ix->arpSync) > 0.5f)
            {
                const double bpm = hostBpm > 0 ? hostBpm : 120.0;
                stepSec = arpBeats[jlimit (0, 5, (int) std::round (P (ix->arpRate) / 10.0f * 5.0f))] * 60.0 / bpm;
            }
            else stepSec = 1.0 / (1.0 * std::pow (24.0, P (ix->arpRate) / 10.0));   // 1 .. 24 pasos/s
            arpCount += m / sr;
            if (arpCount >= stepSec) { arpCount = std::fmod (arpCount, stepSec); if (arpCount > stepSec) arpCount = 0; stepArp(); arpGateOff = stepSec * 0.6; }
            else if (arpPlaying >= 0 && arpCount >= arpGateOff) { release (arpPlaying); arpPlaying = -1; }
        }
        else if (arpPlaying >= 0) { release (arpPlaying); arpPlaying = -1; }

        const int factor = P (ix->oversampling) > 0.5f ? 4 : 2;
        auto& os = factor == 4 ? *os4 : *os2;
        dsp::AudioBlock<float> sb (silent);
        auto up = os.processSamplesUp (sb.getSubBlock (0, (size_t) m));
        float* o = up.getChannelPointer (0);
        std::fill (o, o + m * factor, 0.0f);
        renderVoices (o, nullptr, m, factor);
        float* w = work.getWritePointer (0);
        dsp::AudioBlock<float> wb (&w, 1, (size_t) m);
        os.processSamplesDown (wb);
        const float gain = (P (ix->master) / 10.0f) * (P (ix->master) / 10.0f) * 1.6f;
        for (int i = 0; i < m; ++i)
        {
            // bloqueo de continua (salida de un unico VCA, como el original: mono)
            const float x = w[i] * gain;
            const float y = x - dcXL + 0.9995f * dcL; dcXL = x; dcL = y;
            L[done + i] += y;
            if (R != nullptr) R[done + i] += y;
        }
        done += m;
    }
    int a = 0;
    for (int i = 0; i < numVoices; ++i)
    {
        auto& vc = voices[(size_t) i];
        if (vc.sounding && vc.aenv.stage == 0) vc.sounding = false;
        a += vc.sounding ? 1 : 0;
        voiceLevel[(size_t) i] = vc.sounding ? vc.aenv.v : 0.0f;
    }
    active = a;
}

void Synth::renderVoices (float* out, float*, int n, int factor)
{
    const Ix& I = *ix;
    const double fsOS = sr * factor;
    // ---- LFO (global, una vez por muestra base)
    float lfo[32];
    {
        double hz;
        if (P (I.lfoSync) > 0.5f)
        {
            const double bpm = hostBpm > 0 ? hostBpm : 120.0;
            hz = (bpm / 60.0) / lfoBeats[jlimit (0, 6, (int) std::round (P (I.lfoRate) / 10.0f * 6.0f))];
        }
        else hz = 0.05 * std::pow (1000.0, P (I.lfoRate) / 10.0);
        const int wave = (int) std::round (P (I.lfoWave));
        const double delay = P (I.lfoDelay) > 0.01f ? timeOf (P (I.lfoDelay)) * 0.5 : 0.0;
        float depth = P (I.lfoAmount) / 10.0f;
        if (P (I.lfoWheel) > 0.5f) depth *= wheel;
        for (int j = 0; j < n; ++j)
        {
            const double prev = lfoPh;
            lfoPh += hz / sr;
            if (lfoPh >= 1.0) { lfoPh -= 1.0; lfoSH = rng.nextFloat() * 2.0f - 1.0f; }
            (void) prev;
            float x;
            switch (wave)
            {
                case 0: x = 1.0f - 4.0f * std::abs ((float) lfoPh - 0.5f); break;
                case 1: x = 2.0f * (float) lfoPh - 1.0f; break;
                case 2: x = 1.0f - 2.0f * (float) lfoPh; break;
                case 3: x = lfoPh < 0.5 ? 1.0f : -1.0f; break;
                default: x = lfoSH; break;
            }
            lfoOut += (x - lfoOut) * (wave >= 3 ? 0.05f : 1.0f);   // suaviza los saltos (sin clics)
            lfoDelayT += 1.0 / sr;
            const float dEnv = delay > 0 ? (float) jmin (1.0, lfoDelayT / delay) : 1.0f;
            lfo[j] = lfoOut * depth * dEnv;
        }
    }
    // ---- ruido (una fuente, como el original) a la frecuencia interna
    float noise[128];
    const bool pink = P (I.noiseColor) > 0.5f;
    for (int i = 0; i < n * factor; ++i)
    {
        float w = rng.nextFloat() * 2.0f - 1.0f;
        if (pink)
        {
            pinkB[0] = 0.99765f * pinkB[0] + w * 0.0990460f;
            pinkB[1] = 0.96300f * pinkB[1] + w * 0.2965164f;
            pinkB[2] = 0.57000f * pinkB[2] + w * 1.0526913f;
            w = (pinkB[0] + pinkB[1] + pinkB[2] + w * 0.1848f) * 0.25f;
        }
        noise[i] = w;
    }

    // ---- valores del bloque
    const float bendSemis = bend * P (I.bendRange);
    const double glideTau = timeOf (P (I.glide) * 0.8f) * 0.3;
    const float glideCoef = P (I.glideOn) > 0.5f ? (float) (1.0 - std::exp (-1.0 / (glideTau * sr))) : 1.0f;
    const float driftAmt = P (I.drift) / 10.0f;
    const bool w1s = P (I.o1Saw) > 0.5f, w1t = P (I.o1Tri) > 0.5f, w1p = P (I.o1Pulse) > 0.5f;
    const bool w2s = P (I.o2Saw) > 0.5f, w2t = P (I.o2Tri) > 0.5f, w2p = P (I.o2Pulse) > 0.5f;
    const bool w3s = P (I.o3Saw) > 0.5f, w3t = P (I.o3Tri) > 0.5f, w3p = P (I.o3Pulse) > 0.5f;
    const double sh1 = octShift[jlimit (0, 3, (int) std::round (P (I.o1Oct)))];
    const double sh2 = octShift[jlimit (0, 3, (int) std::round (P (I.o2Oct)))] + P (I.o2Freq);
    const double sh3 = octShift[jlimit (0, 3, (int) std::round (P (I.o3Oct)))] + P (I.o3Freq) - (P (I.o3Low) > 0.5f ? 84.0 : 0.0);
    const bool o3kbOff = P (I.o3KbOff) > 0.5f, sync = P (I.o2Sync) > 0.5f;
    const float pwBase[3] = { 0.5f - 0.46f * P (I.o1Pw) / 10.0f, 0.5f - 0.46f * P (I.o2Pw) / 10.0f, 0.5f - 0.46f * P (I.o3Pw) / 10.0f };
    // mezclador: niveles con la curva del potenciometro de audio
    auto lev = [] (float k) { const float x = k / 10.0f; return x * x * 1.0f; };
    const float m1 = lev (P (I.mix1)), m2 = lev (P (I.mix2)), m3 = lev (P (I.mix3)), mN = lev (P (I.mixNoise)) * 0.9f;
    const float baseCut = P (I.cutoff) / 10.0f;           // 0..1 -> 20 Hz .. 20 kHz
    const float k = P (I.emphasis) / 10.0f * 4.6f;        // auto-oscila desde ~8.7
    const float trackAmt = (float) std::round (P (I.kbTrack)) / 3.0f;
    const float contourOct = P (I.fContour) / 10.0f * 6.0f;
    const bool bassComp = P (I.bassComp) > 0.5f;
    const float lfoSemis = 12.0f, lfoPwAmt = 0.44f, lfoFiltOct = 4.0f;
    const bool lO1 = P (I.lfoOsc1) > 0.5f, lO2 = P (I.lfoOsc2) > 0.5f, lO3 = P (I.lfoOsc3) > 0.5f;
    const bool lP1 = P (I.lfoPw1) > 0.5f, lP2 = P (I.lfoPw2) > 0.5f, lP3 = P (I.lfoPw3) > 0.5f, lF = P (I.lfoFilter) > 0.5f;
    const float inv = P (I.vmInvert) > 0.5f ? -1.0f : 1.0f;
    const float vm3 = std::pow (P (I.vmOsc3) / 10.0f, 2.0f) * inv, vmE = std::pow (P (I.vmFenv) / 10.0f, 1.5f) * inv;
    const bool vO1 = P (I.vmOsc1) > 0.5f, vO2 = P (I.vmOsc2) > 0.5f, vP1 = P (I.vmPw1) > 0.5f, vP2 = P (I.vmPw2) > 0.5f, vF = P (I.vmFilter) > 0.5f;
    const float vmSemis = 48.0f, vmPw = 0.45f, vmFiltOct = 6.0f;
    const float amp = P (I.progVolume) / 10.0f * 0.30f;
    const bool kbFollow = P (I.kbFollow) > 0.5f, relOn = P (I.release) > 0.5f;
    const double invOs = 1.0 / fsOS;

    for (auto& vc : voices)
    {
        if (! vc.sounding) continue;
        // tiempos de las envolventes (Keyboard Follow acorta las notas agudas)
        const double follow = kbFollow ? std::pow (2.0, -(vc.note - 48) / 24.0) : 1.0;
        auto coef = [&] (float knob, double ratio) { return (float) (1.0 - std::exp (-ratio / jmax (1.0e-4, timeOf (knob) * follow * vc.envDrift * sr))); };
        const float fca = coef (P (I.fA), 1.466), fcd = coef (P (I.fD), 4.6), fcr = coef (relOn ? P (I.fR) : 1.0f, 4.6);
        const float aca = coef (P (I.aA), 1.466), acd = coef (P (I.aD), 4.6), acr = coef (relOn ? P (I.aR) : 1.0f, 4.6);
        const float fs = P (I.fS) / 10.0f, as = P (I.aS) / 10.0f;

        for (int j = 0; j < n; ++j)
        {
            // deriva analogica: paseo aleatorio lento por oscilador, corte y envolventes
            if ((counter + (juce::uint64) j) % 64 == 0)
                for (int q = 0; q < 3; ++q)
                {
                    if (vc.rng.nextInt (400) == 0) vc.driftT[q] = (vc.rng.nextFloat() * 2.0f - 1.0f);
                    vc.drift[q] += (vc.driftT[q] - vc.drift[q]) * 0.002f;
                }
            vc.pitch += (vc.target - vc.pitch) * glideCoef;
            const float fe = envTick (vc.fenv, fca, fcd, fs, fcr, vc.gate);
            const float ae = envTick (vc.aenv, aca, acd, as, acr, vc.gate);
            const float l = lfo[j];
            const double base = vc.pitch + vc.detune + bendSemis;
            const float dc = driftAmt * 0.09f;   // hasta +-9 centesimas
            const double p1 = base + sh1 + vc.drift[0] * dc + (lO1 ? l * lfoSemis : 0.0f) + (vO1 ? vmE * fe * vmSemis : 0.0f);
            const double p2 = base + sh2 + vc.drift[1] * dc + (lO2 ? l * lfoSemis : 0.0f) + (vO2 ? vmE * fe * vmSemis : 0.0f);
            const double p3 = (o3kbOff ? 60.0 + bendSemis : base) + sh3 + vc.drift[2] * dc + (lO3 ? l * lfoSemis : 0.0f);
            double dt1 = 440.0 * std::exp2 ((p1 - 69.0) / 12.0) * invOs;
            double dt2 = 440.0 * std::exp2 ((p2 - 69.0) / 12.0) * invOs;
            const double dt3 = jmin (0.45, 440.0 * std::exp2 ((p3 - 69.0) / 12.0) * invOs);
            dt1 = jmin (0.45, dt1); dt2 = jmin (0.45, dt2);
            float pw1 = pwBase[0] + (lP1 ? l * lfoPwAmt : 0.0f) + (vP1 ? vmE * fe * vmPw : 0.0f);
            float pw2 = pwBase[1] + (lP2 ? l * lfoPwAmt : 0.0f) + (vP2 ? vmE * fe * vmPw : 0.0f);
            float pw3 = pwBase[2] + (lP3 ? l * lfoPwAmt : 0.0f);
            // filtro: corte con seguimiento de teclado, contorno, LFO, Voice Mod y deriva
            float octs = (float) (trackAmt * (vc.note - 60) / 12.0) + contourOct * fe + (lF ? l * lfoFiltOct : 0.0f) + (vF ? vmE * fe * vmFiltOct : 0.0f)
                         + vc.drift[2] * driftAmt * 0.06f;
            const float vmFiltO3 = vF ? vm3 * vmFiltOct : 0.0f;   // VCO 3 al filtro: por muestra interna
            const float cutBase = 20.0f * std::pow (1000.0f, baseCut);
            for (int q = 0; q < factor; ++q)
            {
                // VCO 3 primero (fuente de Voice Modulation)
                double& ph3 = vc.ph[2];
                float o3 = 0; int cnt3 = 0;
                const float w3 = jlimit (0.04f, 0.96f, pw3 + (0.0f));
                if (w3s) { o3 += 2.0f * (float) ph3 - 1.0f - polyBlep (ph3, dt3); ++cnt3; }
                if (w3t) { o3 += 1.0f - 4.0f * std::abs ((float) ph3 - 0.5f); ++cnt3; }
                if (w3p) { double t2 = ph3 + 1.0 - w3; if (t2 >= 1.0) t2 -= 1.0; o3 += (ph3 < w3 ? 1.0f : -1.0f) + polyBlep (ph3, dt3) - polyBlep (t2, dt3); ++cnt3; }
                ph3 += dt3; if (ph3 >= 1.0) ph3 -= 1.0;
                const float mod3 = cnt3 > 0 ? o3 / (float) cnt3 : 0.0f;

                double d1 = dt1, d2 = dt2;
                if (vO1 && vm3 != 0.0f) d1 = jmin (0.45, dt1 * std::exp2 ((double) (vm3 * mod3 * vmSemis) / 12.0));
                if (vO2 && vm3 != 0.0f) d2 = jmin (0.45, dt2 * std::exp2 ((double) (vm3 * mod3 * vmSemis) / 12.0));
                const float w1 = jlimit (0.04f, 0.96f, pw1 + (vP1 ? vm3 * mod3 * vmPw : 0.0f));
                const float w2 = jlimit (0.04f, 0.96f, pw2 + (vP2 ? vm3 * mod3 * vmPw : 0.0f));

                // VCO 1
                double& ph1 = vc.ph[0];
                float o1 = 0;
                if (w1s) o1 += 2.0f * (float) ph1 - 1.0f - polyBlep (ph1, d1);
                if (w1t) o1 += 1.0f - 4.0f * std::abs ((float) ph1 - 0.5f);
                if (w1p) { double t2 = ph1 + 1.0 - w1; if (t2 >= 1.0) t2 -= 1.0; o1 += (ph1 < w1 ? 1.0f : -1.0f) + polyBlep (ph1, d1) - polyBlep (t2, d1); }
                ph1 += d1;
                bool wrapped = false; double frac = 0;
                if (ph1 >= 1.0) { ph1 -= 1.0; wrapped = true; frac = ph1 / d1; }
                // VCO 2 (sync: se reinicia con el VCO 1)
                double& ph2 = vc.ph[1];
                float o2 = 0;
                if (w2s) o2 += 2.0f * (float) ph2 - 1.0f - polyBlep (ph2, d2);
                if (w2t) o2 += 1.0f - 4.0f * std::abs ((float) ph2 - 0.5f);
                if (w2p) { double t2 = ph2 + 1.0 - w2; if (t2 >= 1.0) t2 -= 1.0; o2 += (ph2 < w2 ? 1.0f : -1.0f) + polyBlep (ph2, d2) - polyBlep (t2, d2); }
                ph2 += d2; if (ph2 >= 1.0) ph2 -= 1.0;
                if (sync && wrapped) ph2 = frac * d2;

                // mezclador con saturacion suave (el "overdrive" del mezclador)
                // ruido de fondo del circuito (~-100 dB): permite que el filtro auto-oscile sin senal
                float mix = (o1 * m1 + o2 * m2 + o3 * m3) * 0.5f + noise[j * factor + q] * (mN + 1.0e-5f);
                mix = std::tanh (mix * 1.4f) / 1.4f;

                // filtro escalera ZDF de 4 polos con saturacion
                float fc = cutBase * std::exp2 (octs + vmFiltO3 * mod3) * (1.0f + vc.cutDrift);
                fc = jlimit (8.0f, (float) (fsOS * 0.45), fc);
                const float g = (float) std::tan (MathConstants<double>::pi * fc / fsOS);
                const float G = g / (1.0f + g);
                const float G2 = G * G, G4 = G2 * G2;
                const float S = (G2 * G * vc.s[0] + G2 * vc.s[1] + G * vc.s[2] + vc.s[3]) / (1.0f + g);
                const float inGain = bassComp ? (1.0f + k * 0.5f) : 1.0f;
                const float u = mix * inGain;
                float y4 = (G4 * u + S) / (1.0f + k * G4);
                float x = std::tanh (u - k * y4);   // saturacion de la entrada del par diferencial
                for (int st = 0; st < 4; ++st)
                {
                    const float vv = (x - vc.s[st]) * G;
                    const float y = vv + vc.s[st];
                    vc.s[st] = y + vv;
                    x = st < 3 ? y : y;
                    if (st < 3) x = std::tanh (x * 1.05f) / 1.05f;   // saturacion por etapa
                }
                y4 = x;
                out[j * factor + q] += y4 * ae * amp;
            }
        }
    }
    counter += (juce::uint64) n;
}

// ============================================================================ programas
var Program::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("name", name);
    auto* vals = new DynamicObject();
    for (auto& [k, x] : values) vals->setProperty (k, x);
    o->setProperty ("values", var (vals));
    return var (o);
}

Program Program::fromVar (const var& v)
{
    Program p;
    p.name = v["name"].toString();
    for (auto& s : paramSpecs()) p.values[s.id] = s.def;
    if (auto* o = v["values"].getDynamicObject())
        for (auto& e : o->getProperties()) p.values[e.name.toString()] = (float) e.value;
    return p;
}

File ProgramBank::defaultFile()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("PolyMemory").getChildFile ("programs.json");
}

void ProgramBank::restoreFactory()
{
    const auto& f = factoryPrograms();
    for (int i = 0; i < size && i < (int) f.size(); ++i) progs[(size_t) i] = f[(size_t) i];
}

void ProgramBank::load (const File& f)
{
    restoreFactory();
    if (! f.existsAsFile()) return;
    const auto v = JSON::parse (f);
    if (auto* a = v["programs"].getArray())
        for (int i = 0; i < a->size() && i < size; ++i)
            if ((*a)[i].isObject()) progs[(size_t) i] = Program::fromVar ((*a)[i]);
}

bool ProgramBank::importBank (const File& f)
{
    const auto v = JSON::parse (f);
    auto* a = v["programs"].getArray();
    if (a == nullptr) return false;
    for (int i = 0; i < a->size() && i < size; ++i)
        if ((*a)[i].isObject()) progs[(size_t) i] = Program::fromVar ((*a)[i]);
    return true;
}

bool ProgramBank::save (const File& f) const
{
    f.getParentDirectory().createDirectory();
    Array<var> a;
    for (auto& p : progs) a.add (p.toVar());
    auto* o = new DynamicObject();
    o->setProperty ("format", "PolyMemory programs 1");
    o->setProperty ("programs", a);
    return f.replaceWithText (JSON::toString (var (o)));
}
}
