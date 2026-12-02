#include "seq/Synth.h"

namespace syntri::seq
{
using namespace juce;

std::vector<SynthPreset> synthPresets()
{
    std::vector<SynthPreset> v;
    auto add = [&] (const char* name, std::function<void (SynthParams&)> f) { SynthParams p; f (p); v.push_back ({ name, p }); };
    add ("Init (sierra)", [] (SynthParams&) {});
    add ("Bajo sub", [] (SynthParams& p) { p.wave1 = 0; p.wave2 = 3; p.octave2 = -1; p.mix2 = 0.3f; p.cutoff = 600; p.filterEnvAmt = 0.2f; p.attack = 0.002f; p.decay = 0.4f; p.sustain = 0.8f; p.release = 0.1f; p.mono = true; p.glide = 0.03f; p.drive = 0.3f; });
    add ("Bajo acido", [] (SynthParams& p) { p.wave1 = 1; p.mix2 = 0.0f; p.cutoff = 400; p.resonance = 0.8f; p.filterEnvAmt = 0.9f; p.fDecay = 0.18f; p.fSustain = 0.0f; p.sustain = 0.9f; p.mono = true; p.glide = 0.06f; p.drive = 0.4f; });
    add ("Lead cuadrado", [] (SynthParams& p) { p.wave1 = 2; p.wave2 = 2; p.detune2 = 12; p.cutoff = 4000; p.resonance = 0.3f; p.lfoPitch = 0.15f; p.lfoRate = 5.5f; p.mono = true; p.glide = 0.05f; });
    add ("Pad calido", [] (SynthParams& p) { p.wave1 = 1; p.wave2 = 1; p.detune2 = 14; p.cutoff = 1800; p.filterEnvAmt = 0.2f; p.attack = 0.6f; p.decay = 1.0f; p.sustain = 0.8f; p.release = 1.5f; p.lfoFilter = 0.2f; p.lfoRate = 0.3f; p.level = 0.45f; });
    add ("Cuerdas analogicas", [] (SynthParams& p) { p.wave1 = 1; p.wave2 = 1; p.detune2 = 9; p.cutoff = 3500; p.attack = 0.3f; p.release = 0.8f; p.lfoPitch = 0.05f; p.lfoRate = 4.5f; p.level = 0.45f; });
    add ("Pluck", [] (SynthParams& p) { p.wave1 = 1; p.wave2 = 2; p.cutoff = 900; p.filterEnvAmt = 0.8f; p.fDecay = 0.15f; p.fSustain = 0; p.decay = 0.35f; p.sustain = 0.0f; p.release = 0.2f; });
    add ("Organo", [] (SynthParams& p) { p.wave1 = 0; p.wave2 = 0; p.octave2 = 1; p.detune2 = 0; p.mix2 = 0.5f; p.cutoff = 8000; p.attack = 0.003f; p.sustain = 1.0f; p.release = 0.05f; p.lfoPitch = 0.04f; p.lfoRate = 6.5f; });
    add ("Campana", [] (SynthParams& p) { p.wave1 = 0; p.wave2 = 3; p.octave2 = 2; p.detune2 = 3; p.mix2 = 0.4f; p.cutoff = 9000; p.decay = 1.5f; p.sustain = 0.0f; p.release = 1.2f; });
    add ("Brass", [] (SynthParams& p) { p.wave1 = 1; p.wave2 = 1; p.detune2 = 6; p.cutoff = 1200; p.filterEnvAmt = 0.6f; p.fAttack = 0.08f; p.fDecay = 0.4f; p.fSustain = 0.4f; p.attack = 0.05f; p.release = 0.2f; });
    add ("Bajo 808 sinte", [] (SynthParams& p) { p.wave1 = 0; p.mix2 = 0.0f; p.cutoff = 2000; p.attack = 0.001f; p.decay = 1.2f; p.sustain = 0.0f; p.release = 0.3f; p.drive = 0.5f; p.mono = true; p.glide = 0.08f; });
    return v;
}

float SubSynth::Env::process (float a, float d, float s, float r, double sr)
{
    switch (stage)
    {
        case att: v += 1.0f / (float) jmax (1.0, a * sr); if (v >= 1.0f) { v = 1.0f; stage = dec; } break;
        case dec: v += (s - v) * (1.0f - (float) std::exp (-1.0 / jmax (1.0, d * sr * 0.3))); if (std::abs (v - s) < 1e-4f) stage = sus; break;
        case sus: v = s; break;
        case rel: v *= (float) std::exp (-6.9 / jmax (1.0, r * sr)); if (v < 1e-5f) { v = 0; stage = idle; } break;
        default: break;
    }
    return v;
}

SubSynth::SubSynth() { setParams (SynthParams()); }

void SubSynth::prepare (double sr, int) { rate = sr; allNotesOff(); }

void SubSynth::setParams (const SynthParams& p)
{
    const SpinLock::ScopedLockType sl (paramLock);
    params = p;
}

SynthParams SubSynth::getParams() const
{
    const SpinLock::ScopedLockType sl (const_cast<SpinLock&> (paramLock));
    return params;
}

float SubSynth::osc (int wave, double ph, Random& r)
{
    const double p = ph - std::floor (ph);
    switch (wave)
    {
        case 0:  return (float) std::sin (MathConstants<double>::twoPi * p);
        case 1:  return (float) (2.0 * p - 1.0);
        case 2:  return p < 0.5 ? 1.0f : -1.0f;
        case 3:  return (float) (1.0 - 4.0 * std::abs (p - 0.5));
        default: return r.nextFloat() * 2.0f - 1.0f;
    }
}

void SubSynth::noteOn (int note, int velocity, int tuneSemis)
{
    const double f = 440.0 * std::pow (2.0, (note + tuneSemis - 69) / 12.0);
    if (audioParams.mono)
    {
        auto& v = voices[0];
        const bool legato = v.on && v.held;
        v.on = v.held = true;
        v.note = note;
        v.vel = velocity / 127.0f;
        v.target = f;
        if (! legato || audioParams.glide <= 0.0f) v.freq = f;
        if (! legato) { v.amp.stage = Env::att; v.filt.stage = Env::att; v.amp.v = v.filt.v = 0; }
        return;
    }
    Voice* t = nullptr;
    for (auto& v : voices) if (! v.on) { t = &v; break; }
    if (t == nullptr) { t = &voices[0]; for (auto& v : voices) if (v.age < t->age) t = &v; }
    t->on = t->held = true;
    t->note = note;
    t->vel = velocity / 127.0f;
    t->freq = t->target = f;
    t->p1 = t->p2 = 0;
    t->amp.stage = Env::att; t->amp.v = 0;
    t->filt.stage = Env::att; t->filt.v = 0;
    t->f[0].reset();
    t->age = ++counter;
}

void SubSynth::noteOff (int note)
{
    for (auto& v : voices)
        if (v.on && v.held && v.note == note)
        {
            v.held = false;
            v.amp.stage = Env::rel;
            v.filt.stage = Env::rel;
        }
}

void SubSynth::allNotesOff()
{
    for (auto& v : voices) { v.on = false; v.amp.stage = Env::idle; v.amp.v = 0; }
}

void SubSynth::render (AudioBuffer<float>& out, int start, int n)
{
    {
        const SpinLock::ScopedTryLockType sl (paramLock);
        if (sl.isLocked()) audioParams = params;
    }
    const auto& p = audioParams;
    int count = 0;
    const double lfoInc = p.lfoRate / rate;
    const float glideCoef = p.glide > 0 ? (float) std::exp (-1.0 / (p.glide * rate)) : 0.0f;
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (out.getNumChannels() > 1 ? 1 : 0) + start;
    double lfo0 = lfoPhase;
    for (auto& v : voices)
    {
        if (! v.on) continue;
        ++count;
        double lph = lfo0;
        for (int i = 0; i < n; ++i)
        {
            const float lfo = (float) std::sin (MathConstants<double>::twoPi * lph);
            lph += lfoInc;
            v.freq = v.target + (v.freq - v.target) * glideCoef;
            const double fm = v.freq * std::pow (2.0, p.lfoPitch * lfo / 12.0);
            const double f2 = fm * std::pow (2.0, p.octave2 + p.detune2 / 1200.0);
            v.p1 += fm / rate;
            v.p2 += f2 / rate;
            float s = osc (p.wave1, v.p1, rng) * (1.0f - p.mix2 * 0.5f) + osc (p.wave2, v.p2, rng) * p.mix2;
            const float fe = v.filt.process (p.fAttack, p.fDecay, p.fSustain, p.fRelease, rate);
            const float a = v.amp.process (p.attack, p.decay, p.sustain, p.release, rate);
            if (v.amp.stage == Env::idle) { v.on = false; break; }
            const float key = std::pow ((float) (fm / 261.6), p.keyTrack);
            const float fc = p.cutoff * key * std::pow (2.0f, p.filterEnvAmt * fe * 6.0f + p.lfoFilter * lfo * 2.0f);
            if ((i & 15) == 0) v.f[0].setup (rate, fc, p.resonance);
            s = v.f[0].process (s);
            if (p.drive > 0) s = std::tanh (s * (1.0f + p.drive * 4.0f)) / (1.0f + p.drive);
            const float y = s * a * v.vel * p.level;
            L[i] += y;
            R[i] += y;
        }
    }
    lfoPhase = std::fmod (lfoPhase + lfoInc * n, 1.0);
    active = count;
}
}
