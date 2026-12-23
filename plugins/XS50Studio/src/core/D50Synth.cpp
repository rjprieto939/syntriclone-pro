#include "D50Synth.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace xs50
{
namespace
{
    constexpr int kCtl = 16;                     // muestras por paso de control
    constexpr float kPi = 3.14159265358979f;

    // tiempos 0-100 -> segundos (0 = instantaneo, 50 ~ 0,2 s, 70 ~ 1 s, 100 ~ 12 s)
    float envSeconds (float v) { return v <= 0.0f ? 0.0f : 0.004f * (std::exp2 (v / 8.7f) - 1.0f); }
    float lfoHz (int rate) { return 0.05f * std::exp2 ((float) rate * 0.09f); }
    float levelToAmp (float l) { l = std::clamp (l, 0.0f, 100.0f) / 100.0f; return l * l; }
    float noteHz (float n) { return 440.0f * std::exp2 ((n - 69.0f) / 12.0f); }

    const float kKF[] = { -1.0f, -0.5f, -0.25f, 0.0f, 0.125f, 0.25f, 0.375f, 0.5f, 0.625f, 0.75f, 0.875f, 1.0f, 1.25f, 1.5f, 2.0f, 1.0f, 1.0f };

    float polyBlep (double t, double dt)
    {
        if (t < dt) { t /= dt; return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }
}

void Synth::prepare (double sr)
{
    rate = sr > 0 ? sr : 44100.0;
    for (auto& t : tones)
    {
        t.cbuf.assign ((size_t) (rate * 0.06) * 2 + 8, 0.0f);
        t.cpos = 0;
        t.eqKey = -1;
    }
    reverbTypeBuilt = -1;
    panic();
}

void Synth::panic()
{
    for (auto& v : voices) v = ToneVoice {};
    monoCount[0] = monoCount[1] = 0;
    for (auto& c : fdn) std::fill (c.b.begin(), c.b.end(), 0.0f);
    std::fill (preL.begin(), preL.end(), 0.0f);
    std::fill (preR.begin(), preR.end(), 0.0f);
    std::fill (dl.begin(), dl.end(), 0.0f);
    std::fill (dr.begin(), dr.end(), 0.0f);
    for (auto& t : tones) std::fill (t.cbuf.begin(), t.cbuf.end(), 0.0f);
}

int Synth::activeNotes() const
{
    int n = 0;
    for (auto& v : voices) if (v.active) ++n;
    return n;
}

//==============================================================================
void Synth::triggerEnv (Env& e, const float levels[], const float times[], int nSeg)
{
    e.stage = 0;
    const int n = (int) (envSeconds (times[0]) * (float) rate / kCtl);
    e.target = levels[0];
    if (n <= 0) { e.level = e.target; e.remaining = 0; e.step = 0; }
    else { e.remaining = n; e.step = (e.target - e.level) / (float) n; }
    (void) nSeg;
}

void Synth::releaseEnv (Env& e, float endLevel, float time)
{
    if (e.stage >= 5) return;
    e.stage = 5;
    e.target = endLevel;
    const int n = (int) (envSeconds (time) * (float) rate / kCtl);
    if (n <= 0) { e.level = endLevel; e.remaining = 0; e.step = 0; }
    else { e.remaining = n; e.step = (endLevel - e.level) / (float) n; }
}

// un paso de control; los niveles y tiempos son los del parametro (0-100) ya ajustados
float Synth::tickEnv (Env& e, const float levels[], const float times[], int nSeg, int)
{
    if (e.stage == 4 || e.stage == 6) return e.level;
    if (e.remaining > 0)
    {
        e.level += e.step;
        if (--e.remaining == 0) e.level = e.target;
        return e.level;
    }
    // segmento terminado
    if (e.stage == 5) { e.stage = 6; return e.level; }
    ++e.stage;
    if (e.stage >= nSeg) { e.stage = 4; return e.level; }
    e.target = levels[e.stage];
    const int n = (int) (envSeconds (times[e.stage]) * (float) rate / kCtl);
    if (n <= 0) { e.level = e.target; e.remaining = 0; }
    else { e.remaining = n; e.step = (e.target - e.level) / (float) n; }
    return e.level;
}

//==============================================================================
Synth::ToneVoice* Synth::allocate (bool upper)
{
    (void) upper;
    for (auto& v : voices) if (! v.active) return &v;
    // robar: la mas antigua soltada; si no hay, la mas antigua
    ToneVoice* best = nullptr;
    for (auto& v : voices) if (v.releasing && (best == nullptr || v.age < best->age)) best = &v;
    if (best == nullptr) for (auto& v : voices) if (best == nullptr || v.age < best->age) best = &v;
    return best;
}

void Synth::startPartial (ToneVoice& v, int idx, int block, int commonBlock, bool pcm)
{
    auto& p = v.p[idx];
    const Patch& P = current;
    p = Partial {};
    p.on = true;
    p.pcm = pcm;
    p.phase = 0.0;
    p.tva.level = 0.0f;
    p.tvf.level = 0.0f;
    if (pcm && rom != nullptr && rom->ready())
    {
        const auto& w = rom->wave (std::clamp ((int) P.get (block, pp::pcmWave), 0, 99));
        p.pos = w.start;
    }
    const float vel = (float) v.velocity / 127.0f;
    const float keyOct = ((float) v.key - 60.0f) / 12.0f;
    // TVA
    {
        float times[4] = { (float) P.get (block, pp::tvaT1), (float) P.get (block, pp::tvaT2), (float) P.get (block, pp::tvaT3), (float) P.get (block, pp::tvaT4) };
        const float tkf = (float) P.get (block, pp::tvaTimeKF);
        const float vf = (float) P.get (block, pp::tvaVeloFollow);
        for (auto& t : times) t = std::max (0.0f, t - keyOct * tkf * 3.0f);
        times[0] = std::max (0.0f, times[0] - (vel - 0.5f) * vf * 8.0f);
        const float levels[4] = { (float) P.get (block, pp::tvaL1), (float) P.get (block, pp::tvaL2), (float) P.get (block, pp::tvaL3), (float) P.get (block, pp::tvaSus) };
        triggerEnv (p.tva, levels, times, 4);
    }
    // TVF
    {
        float times[4] = { (float) P.get (block, pp::tvfT1), (float) P.get (block, pp::tvfT2), (float) P.get (block, pp::tvfT3), (float) P.get (block, pp::tvfT4) };
        const float tkf = (float) P.get (block, pp::tvfEnvTimeKF);
        for (auto& t : times) t = std::max (0.0f, t - keyOct * tkf * 3.0f);
        const float levels[4] = { (float) P.get (block, pp::tvfL1), (float) P.get (block, pp::tvfL2), (float) P.get (block, pp::tvfL3), (float) P.get (block, pp::tvfSus) };
        triggerEnv (p.tvf, levels, times, 4);
    }
    (void) commonBlock;
}

void Synth::startNote (bool upper, int channel, int key, int velocity, int delay)
{
    const Patch& P = current;
    const int com = upper ? UCOM : LCOM;
    const int partBlock[2] = { upper ? UP1 : LP1, upper ? UP2 : LP2 };
    const int keyMode = P.get (PATCH, pc::keyMode);
    const bool mono = keyMode == 4 || keyMode == 5 || keyMode == 8 || (keyMode == 6 && upper) || (keyMode == 7 && ! upper);
    const int shift = (int) P.get (PATCH, upper ? pc::uKeyShift : pc::lKeyShift) - 24;

    ToneVoice* v = nullptr;
    float startPitch = (float) (key + shift);
    if (mono)
    {
        for (auto& x : voices) if (x.active && x.upper == upper && ! x.releasing) { v = &x; break; }
        if (v != nullptr)
        {
            // legato: cambia la nota sin volver a disparar
            v->key = key; v->pitchTarget = (float) (key + shift);
            const int porta = P.get (PATCH, pc::portaMode);
            const bool portaHere = portamentoOn && (porta == 2 || (porta == 0) == upper);
            if (! portaHere) v->pitch = v->pitchTarget;
            v->held = true;
            return;
        }
    }
    // portamento desde la ultima nota del tono
    float lastPitch = -1.0f;
    uint64_t lastAge = 0;
    for (auto& x : voices) if (x.active && x.upper == upper && x.age >= lastAge) { lastAge = x.age; lastPitch = x.pitch; }

    v = allocate (upper);
    *v = ToneVoice {};
    v->active = true;
    v->upper = upper;
    v->held = true;
    v->key = key;
    v->channel = channel;
    v->velocity = std::max (1, velocity);
    v->age = ++ageCounter;
    v->pitchTarget = startPitch;
    const int porta = P.get (PATCH, pc::portaMode);
    const bool portaHere = portamentoOn && (porta == 2 || (porta == 0) == upper);
    v->pitch = (portaHere && lastPitch > 0.0f) ? lastPitch : startPitch;
    v->chaseDelay = delay;
    v->lfoPhase = 0.0;
    // estructura: que parciales son PCM
    const int st = P.get (com, tc::structure);
    static const bool kPcm[7][2] = { { false, false }, { false, false }, { true, false }, { true, false }, { false, true }, { true, true }, { true, true } };
    const int mute = P.get (com, tc::partialMute);   // bit 0 = parcial 2, bit 1 = parcial 1 (12 = los dos)
    for (int i = 0; i < 2; ++i)
    {
        startPartial (*v, i, partBlock[i], com, kPcm[std::clamp (st, 0, 6)][i]);
        const bool on = i == 0 ? (mute & 2) != 0 : (mute & 1) != 0;
        v->p[i].on = on;
    }
    // P-ENV
    {
        const float vel = (float) v->velocity / 127.0f;
        const float keyOct = ((float) key - 60.0f) / 12.0f;
        float times[3] = { (float) P.get (com, tc::penvT1) * 2.0f, (float) P.get (com, tc::penvT2) * 2.0f, (float) P.get (com, tc::penvT3) * 2.0f };
        const float tkf = (float) P.get (com, tc::penvTimeKF);
        for (auto& t : times) t = std::max (0.0f, t - keyOct * tkf * 3.0f);
        const float vr = (float) P.get (com, tc::penvVelo);
        const float scale = 1.0f - vr * 0.35f * (1.0f - vel);
        v->penv.level = ((float) P.get (com, tc::penvL0) - 50.0f) * scale;
        const float levels[3] = { ((float) P.get (com, tc::penvL1) - 50.0f) * scale, ((float) P.get (com, tc::penvL2) - 50.0f) * scale, ((float) P.get (com, tc::penvSus) - 50.0f) * scale };
        triggerEnv (v->penv, levels, times, 3);
    }
}

void Synth::noteOn (int channel, int key, int velocity)
{
    if (velocity <= 0) { noteOff (channel, key); return; }
    const Patch& P = current;
    const int keyMode = P.get (PATCH, pc::keyMode);
    const int split = (int) P.get (PATCH, pc::splitPoint) + 36;
    bool useU = true, useL = false;
    switch (keyMode)
    {
        case 0: case 4: useU = true; useL = false; break;                 // Whole: solo el superior
        case 1: case 5: useU = useL = true; break;                       // Dual
        case 2: case 6: case 7: useU = key >= split; useL = key < split; break;
        case 3: case 8:                                                  // Separate: superior por su canal
            if (separateChannel > 0 && channel == separateChannel) { useU = true; useL = false; }
            else { useU = false; useL = true; if (separateChannel <= 0) useU = true; }
            break;
        default: break;
    }
    const int chaseT = (int) (envSeconds ((float) P.get (PATCH, pc::chaseTime)) * (float) rate);
    if (chaseOn && (keyMode == 1 || keyMode == 5 || keyMode == 0 || keyMode == 4))
    {
        // Chase: el superior suena ya; el inferior (y repeticiones) despues
        const int mode = P.get (PATCH, pc::chaseMode);
        startNote (true, channel, key, velocity, 0);
        const int vel2 = std::max (1, velocity * (int) P.get (PATCH, pc::chaseLevel) / 100);
        startNote (false, channel, key, vel2, chaseT);
        if (mode == 1) startNote (false, channel, key, std::max (1, vel2 * 3 / 4), chaseT * 2);
        if (mode == 2) startNote (true, channel, key, std::max (1, vel2 * 3 / 4), chaseT * 2);
        return;
    }
    if (useU) startNote (true, channel, key, velocity, 0);
    if (useL) startNote (false, channel, key, velocity, 0);
}

void Synth::noteOff (int channel, int key)
{
    (void) channel;
    const int hold = current.get (PATCH, pc::holdMode);
    for (auto& v : voices)
    {
        if (! v.active || v.key != key || ! v.held) continue;
        v.held = false;
        const bool holdHere = sustainDown && (hold == 2 || (hold == 0) == v.upper);
        if (holdHere) { v.sustained = true; continue; }
        v.releasing = true;
    }
}

void Synth::sustain (bool down)
{
    sustainDown = down;
    if (down) return;
    for (auto& v : voices) if (v.active && v.sustained) { v.sustained = false; v.releasing = true; }
}

void Synth::allNotesOff()
{
    sustainDown = false;
    for (auto& v : voices) if (v.active) { v.held = false; v.sustained = false; v.releasing = true; }
}

//==============================================================================
void Synth::updateTone (Tone& t, int com, int samples)
{
    const Patch& P = current;
    static const int waveOff[3] = { tc::lfo1Wave, tc::lfo2Wave, tc::lfo3Wave };
    for (int i = 0; i < 3; ++i)
    {
        const int base = waveOff[i];
        const double f = lfoHz (P.get (com, base + 1));
        t.lfoPhase[i] += f * samples / rate;
        bool wrapped = false;
        while (t.lfoPhase[i] >= 1.0) { t.lfoPhase[i] -= 1.0; wrapped = true; }
        if (wrapped) t.rnd[i] = std::uniform_real_distribution<double> (-1.0, 1.0) (rng);
        const double ph = t.lfoPhase[i];
        switch (P.get (com, base))
        {
            case 0: t.lfoValue[i] = ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph; break;
            case 1: t.lfoValue[i] = 1.0 - 2.0 * ph; break;
            case 2: t.lfoValue[i] = ph < 0.5 ? 1.0 : -1.0; break;
            default: t.lfoValue[i] = t.rnd[i]; break;
        }
    }
}

// paso de control de una voz: envolventes, tono, filtro y nivel de los dos parciales
void Synth::controlVoice (ToneVoice& v, int samples)
{
    const Patch& P = current;
    const int com = v.upper ? UCOM : LCOM;
    const int partBlock[2] = { v.upper ? UP1 : LP1, v.upper ? UP2 : LP2 };
    const Tone& T = tones[v.upper ? 0 : 1];
    const float vel = (float) v.velocity / 127.0f;
    const float keyOct = ((float) v.key - 60.0f) / 12.0f;

    if (v.releasing && v.penv.stage < 5) releaseEnv (v.penv, (float) P.get (com, tc::penvEnd) - 50.0f, (float) P.get (com, tc::penvT4) * 2.0f);
    {
        const float levels[3] = { (float) P.get (com, tc::penvL1) - 50.0f, (float) P.get (com, tc::penvL2) - 50.0f, (float) P.get (com, tc::penvSus) - 50.0f };
        const float times[3] = { (float) P.get (com, tc::penvT1) * 2.0f, (float) P.get (com, tc::penvT2) * 2.0f, (float) P.get (com, tc::penvT3) * 2.0f };
        tickEnv (v.penv, levels, times, 3, samples);
    }
    // portamento
    if (v.pitch != v.pitchTarget)
    {
        const float secs = envSeconds ((float) P.get (PATCH, pc::portaTime)) + 0.001f;
        const float stepSemis = std::abs (v.pitchTarget - v.pitch) > 0.0f ? (float) samples / (float) rate * 12.0f / secs : 0.0f;
        if (std::abs (v.pitchTarget - v.pitch) <= stepSemis) v.pitch = v.pitchTarget;
        else v.pitch += v.pitch < v.pitchTarget ? stepSemis : -stepSemis;
    }
    // LFO-1 con sincronia KEY: fase propia de la voz
    float lfo1 = lfo (T, 0);
    if (P.get (com, tc::lfo1Sync) == 2)
    {
        v.lfoPhase += lfoHz (P.get (com, tc::lfo1Rate)) * samples / rate;
        v.lfoPhase -= std::floor (v.lfoPhase);
        const double ph = v.lfoPhase;
        switch (P.get (com, tc::lfo1Wave))
        {
            case 0: lfo1 = (float) (ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph); break;
            case 1: lfo1 = (float) (1.0 - 2.0 * ph); break;
            case 2: lfo1 = ph < 0.5 ? 1.0f : -1.0f; break;
            default: break;
        }
    }
    const float elapsed = (float) v.samplesSinceOn / (float) rate;
    auto lfoDelayGain = [&] (int lfoIdx)
    {
        static const int delayOff[3] = { tc::lfo1Delay, tc::lfo2Delay, tc::lfo3Delay };
        const float d = envSeconds ((float) P.get (com, delayOff[lfoIdx]));
        if (d <= 0.0f) return 1.0f;
        return std::clamp ((elapsed - d) / (0.25f * d + 0.05f), 0.0f, 1.0f);
    };
    auto lfoSel = [&] (int sel)
    {
        const int idx = std::clamp (sel / 2, 0, 2);
        const float sign = (sel & 1) ? -1.0f : 1.0f;
        const float val = idx == 0 ? lfo1 : lfo (T, idx);
        return sign * val * lfoDelayGain (idx);
    };

    // modulacion de tono comun (LFO-1)
    const float pitchLfoDepth = (float) P.get (com, tc::pitchLfoDepth) / 100.0f;
    const float leverDepth = (float) P.get (com, tc::leverMod) / 100.0f * modWheel;
    const float afterDepth = (float) P.get (com, tc::afterMod) / 100.0f * after;
    const float pitchModAuto = lfo1 * lfoDelayGain (0) * pitchLfoDepth * 1.0f;          // semitonos
    const float pitchModAL = lfo1 * (leverDepth + afterDepth) * 1.0f;
    const float bendRange = (float) P.get (PATCH, pc::benderRange);
    const float afterBend = ((float) P.get (PATCH, pc::afterBend) - 12.0f) * after;
    const float toneFine = ((float) P.get (PATCH, v.upper ? pc::uFine : pc::lFine) - 50.0f) / 100.0f;
    const bool releasing = v.releasing;

    for (int i = 0; i < 2; ++i)
    {
        auto& p = v.p[i];
        if (! p.on) continue;
        const int b = partBlock[i];
        // --- tono
        const float kf = kKF[std::clamp ((int) P.get (b, pp::pitchKF), 0, 16)];
        float semis = 60.0f + (v.pitch - 60.0f) * kf + ((float) P.get (b, pp::coarse) - 36.0f) + ((float) P.get (b, pp::fine) - 50.0f) / 100.0f
                      + toneFine + masterTune;
        const int lfoMode = P.get (b, pp::lfoMode);
        if (lfoMode == 1) semis += pitchModAuto + pitchModAL;
        else if (lfoMode == 2) semis -= pitchModAuto + pitchModAL;
        else if (lfoMode == 3) semis += pitchModAL;
        const int penvMode = P.get (b, pp::penvMode);
        if (penvMode == 1) semis += v.penv.level / 50.0f * 12.0f;
        else if (penvMode == 2) semis -= v.penv.level / 50.0f * 12.0f;
        const int bendMode = P.get (b, pp::bendMode);
        if (bendMode == 2) semis += bend * bendRange + afterBend;
        else if (bendMode == 1) semis += (bend * bendRange + afterBend) * kf;
        const float hz = noteHz (semis);
        if (p.pcm) p.inc = (float) (hz / PcmRom::kRootHz * PcmRom::kNativeRate / rate);
        else p.inc = (float) (hz / rate);
        // --- ancho de pulso
        {
            float pw = (float) P.get (b, pp::pw) / 100.0f;
            pw += ((float) P.get (b, pp::pwVelo) - 7.0f) / 7.0f * (vel - 0.5f) * 0.6f;
            pw += ((float) P.get (b, pp::pwAfter) - 7.0f) / 7.0f * after * 0.6f;
            pw += lfoSel (P.get (b, pp::pwLfoSel)) * (float) P.get (b, pp::pwLfoDepth) / 100.0f * 0.5f;
            p.pw = std::clamp (pw, 0.0f, 0.98f);
        }
        // --- TVF (solo parciales de sintesis)
        if (! p.pcm)
        {
            if (releasing && p.tvf.stage < 5) releaseEnv (p.tvf, P.get (b, pp::tvfEnd) ? 100.0f : 0.0f, (float) P.get (b, pp::tvfT5));
            const float levels[4] = { (float) P.get (b, pp::tvfL1), (float) P.get (b, pp::tvfL2), (float) P.get (b, pp::tvfL3), (float) P.get (b, pp::tvfSus) };
            const float times[4] = { (float) P.get (b, pp::tvfT1), (float) P.get (b, pp::tvfT2), (float) P.get (b, pp::tvfT3), (float) P.get (b, pp::tvfT4) };
            const float env = tickEnv (p.tvf, levels, times, 4, samples) / 100.0f;
            float note = 24.0f + (float) P.get (b, pp::tvfFreq) * 1.1f;
            note += ((float) v.key - 60.0f) * kKF[std::clamp ((int) P.get (b, pp::tvfKF), 0, 14)];
            {
                const int bp = P.get (b, pp::tvfBiasPoint);
                const int point = (bp & 63) + 33;
                const float lvl = (float) P.get (b, pp::tvfBiasLevel) - 7.0f;
                const float oct = (bp < 64 ? (float) (point - v.key) : (float) (v.key - point)) / 12.0f;
                if (oct > 0.0f) note += lvl * oct * 3.0f;
            }
            float depth = (float) P.get (b, pp::tvfEnvDepth) / 100.0f;
            depth *= 1.0f - (float) P.get (b, pp::tvfEnvVelo) / 100.0f * (1.0f - vel);
            depth *= std::exp2 (-std::max (0.0f, keyOct) * (float) P.get (b, pp::tvfEnvDepthKF) * 0.25f);
            note += env * depth * 72.0f;
            note += lfoSel (P.get (b, pp::tvfLfoSel)) * (float) P.get (b, pp::tvfLfoDepth) / 100.0f * 24.0f;
            note += ((float) P.get (b, pp::tvfAfter) - 7.0f) / 7.0f * after * 24.0f;
            const float fc = std::min (noteHz (note), (float) rate * 0.45f);
            p.cutoff = std::tan (kPi * std::max (fc, 20.0f) / (float) rate);
            const float r = (float) P.get (b, pp::tvfReso) / 30.0f;
            p.reso = 1.0f / (0.5f + r * r * 14.0f + r * 1.5f);   // 1/Q
        }
        // --- TVA
        {
            if (releasing && p.tva.stage < 5) releaseEnv (p.tva, P.get (b, pp::tvaEnd) ? 100.0f : 0.0f, (float) P.get (b, pp::tvaT5));
            const float levels[4] = { (float) P.get (b, pp::tvaL1), (float) P.get (b, pp::tvaL2), (float) P.get (b, pp::tvaL3), (float) P.get (b, pp::tvaSus) };
            const float times[4] = { (float) P.get (b, pp::tvaT1), (float) P.get (b, pp::tvaT2), (float) P.get (b, pp::tvaT3), (float) P.get (b, pp::tvaT4) };
            const float env = tickEnv (p.tva, levels, times, 4, samples);
            float a = levelToAmp (env) * levelToAmp ((float) P.get (b, pp::tvaLevel));
            const float vr = ((float) P.get (b, pp::tvaVelo) - 50.0f) / 50.0f;
            a *= vr >= 0.0f ? (1.0f - vr * (1.0f - vel)) : (1.0f + vr * vel);
            {
                const int bp = P.get (b, pp::tvaBiasPoint);
                const int point = (bp & 63) + 33;
                const float lvl = (float) P.get (b, pp::tvaBiasLevel) - 12.0f;   // -12..0
                const float oct = (bp < 64 ? (float) (point - v.key) : (float) (v.key - point)) / 12.0f;
                if (oct > 0.0f) a *= std::pow (10.0f, lvl * oct * 1.5f / 20.0f);
            }
            const float trem = lfoSel (P.get (b, pp::tvaLfoSel)) * (float) P.get (b, pp::tvaLfoDepth) / 100.0f;
            a *= std::max (0.0f, 1.0f + trem * 0.5f);
            a *= std::max (0.0f, 1.0f + ((float) P.get (b, pp::tvaAfter) - 7.0f) / 7.0f * after * 0.5f);
            p.ampTarget = std::max (0.0f, a);
            if (p.tva.stage == 6 && env <= 0.001f) p.finished = true;
            if (p.finished) p.ampTarget = 0.0f;
        }
    }
    // la voz termina cuando sus parciales encendidos terminaron
    bool alive = false;
    for (auto& p : v.p) if (p.on && ! p.finished) alive = true;
    if (! alive) v.active = false;
}

//==============================================================================
void Synth::render (float* outL, float* outR, int n)
{
    for (int t = 0; t < 2; ++t)
        for (int c = 0; c < 2; ++c)
        {
            if ((int) toneBuf[t][c].size() < n) toneBuf[t][c].assign ((size_t) n, 0.0f);
            std::fill (toneBuf[t][c].begin(), toneBuf[t][c].begin() + n, 0.0f);
        }
    const Patch& P = current;
    const bool haveRom = rom != nullptr && rom->ready();
    const float* pcmData = haveRom ? rom->data().data() : nullptr;

    for (int start = 0; start < n; start += kCtl)
    {
        const int len = std::min (kCtl, n - start);
        updateTone (tones[0], UCOM, len);
        updateTone (tones[1], LCOM, len);
        for (auto& v : voices)
        {
            if (! v.active) continue;
            if (v.chaseDelay > 0) { v.chaseDelay -= len; continue; }
            const float prevAmp[2] = { v.p[0].ampTarget, v.p[1].ampTarget };
            controlVoice (v, len);
            if (! v.active) continue;
            v.samplesSinceOn += len;
            const int com = v.upper ? UCOM : LCOM;
            const int st = std::clamp ((int) P.get (com, tc::structure), 0, 6);
            const bool ring = st == 1 || st == 3 || st == 4 || st == 6;
            const float bal = (float) P.get (com, tc::partialBalance) / 100.0f;
            const float g1 = std::min (1.0f, 2.0f * (1.0f - bal)), g2 = std::min (1.0f, 2.0f * bal);
            float* dl = toneBuf[v.upper ? 0 : 1][0].data() + start;
            const int partBlock[2] = { v.upper ? UP1 : LP1, v.upper ? UP2 : LP2 };
            float tmp[2][kCtl] {};
            for (int i = 0; i < 2; ++i)
            {
                auto& p = v.p[i];
                if (! p.on || p.finished) continue;
                float a = prevAmp[i];
                const float da = (p.ampTarget - a) / (float) len;
                if (p.pcm)
                {
                    if (! haveRom) continue;
                    const auto& w = rom->wave (std::clamp ((int) P.get (partBlock[i], pp::pcmWave), 0, 99));
                    const double end = (double) (w.start + w.length);
                    for (int k = 0; k < len; ++k)
                    {
                        if (p.pos >= end)
                        {
                            if (w.loop) p.pos -= (double) w.length;
                            else { p.finished = true; break; }
                        }
                        const auto i0 = (size_t) p.pos;
                        const float fr = (float) (p.pos - (double) i0);
                        const float s0 = pcmData[i0];
                        const float s1 = (i0 + 1 < (size_t) end) ? pcmData[i0 + 1] : (w.loop ? pcmData[w.start] : 0.0f);
                        a += da;
                        tmp[i][k] = (s0 + (s1 - s0) * fr) * a;
                        p.pos += p.inc;
                    }
                }
                else
                {
                    const bool saw = P.get (partBlock[i], pp::waveform) != 0;
                    const double dt = std::min (0.45, (double) p.inc);
                    const float g = p.cutoff, kres = p.reso;
                    const float a1 = 1.0f / (1.0f + g * (g + kres));
                    for (int k = 0; k < len; ++k)
                    {
                        float s;
                        if (saw)
                        {
                            // diente de sierra; con ancho de pulso la rampa se comprime (como el LA)
                            const double span = 1.0 - (double) p.pw * 0.9;
                            const double ph = p.phase;
                            s = ph < span ? (float) (2.0 * ph / span - 1.0) : 1.0f;
                            s -= polyBlep (ph, dt) ;
                        }
                        else
                        {
                            const double duty = 0.5 - (double) p.pw * 0.49;
                            s = p.phase < duty ? 1.0f : -1.0f;
                            s += polyBlep (p.phase, dt);
                            double t2 = p.phase - duty;
                            if (t2 < 0.0) t2 += 1.0;
                            s -= polyBlep (t2, dt);
                        }
                        p.phase += dt;
                        if (p.phase >= 1.0) p.phase -= 1.0;
                        // filtro de estado variable (pasa bajos resonante de 2 polos)
                        const float v3 = s - p.ic2;
                        const float v1 = a1 * p.ic1 + g * a1 * v3;
                        const float v2 = p.ic2 + g * v1;
                        p.ic1 = 2.0f * v1 - p.ic1;
                        p.ic2 = 2.0f * v2 - p.ic2;
                        a += da;
                        tmp[i][k] = v2 * a * 0.7f;
                    }
                }
            }
            for (int k = 0; k < len; ++k)
            {
                float out = tmp[0][k] * g1;
                if (ring) out += tmp[0][k] * tmp[1][k] * 4.0f * g2;
                else out += tmp[1][k] * g2;
                dl[k] += out;
            }
        }
    }
    // efectos por tono (EQ + chorus) y mezcla
    const float toneBal = (float) P.get (PATCH, pc::toneBalance) / 100.0f;   // 0 = solo inferior, 100 = solo superior
    const float gU = std::min (1.0f, 2.0f * toneBal), gL = std::min (1.0f, 2.0f * (1.0f - toneBal));
    std::fill (outL, outL + n, 0.0f);
    std::fill (outR, outR + n, 0.0f);
    for (int t = 0; t < 2; ++t)
    {
        float* l = toneBuf[t][0].data();
        float* r = toneBuf[t][1].data();
        std::copy (l, l + n, r);
        processEffects (t, l, r, n);
        const float g = t == 0 ? gU : gL;
        float peak = 0.0f;
        for (int k = 0; k < n; ++k) { outL[k] += l[k] * g; outR[k] += r[k] * g; peak = std::max (peak, std::abs (l[k])); }
        meter[t] = std::max (peak, meter[t] * 0.9f);
    }
    reverbProcess (outL, outR, n);
    const float vol = levelToAmp ((float) P.get (PATCH, pc::totalVolume)) * masterVolume * 0.35f;
    for (int k = 0; k < n; ++k) { outL[k] *= vol; outR[k] *= vol; }
}

//==============================================================================
void Synth::processEffects (int t, float* l, float* r, int n)
{
    Tone& T = tones[t];
    const Patch& P = current;
    const int com = t == 0 ? UCOM : LCOM;
    // --- EQ: graves (repisa) y agudos (campana)
    const int key = P.get (com, tc::eqLowFreq) | (P.get (com, tc::eqLowGain) << 4) | (P.get (com, tc::eqHighFreq) << 9)
                    | (P.get (com, tc::eqHighQ) << 14) | (P.get (com, tc::eqHighGain) << 18);
    if (key != T.eqKey)
    {
        T.eqKey = key;
        static const float lowF[] = { 63, 74, 88, 105, 125, 150, 175, 210, 250, 300, 350, 420, 500, 600, 700, 840 };
        static const float hiF[] = { 250, 300, 350, 420, 500, 600, 700, 840, 1000, 1200, 1400, 1700, 2000, 2400, 2800, 3400, 4000, 4800, 5700, 6700, 8000, 9500 };
        static const float hiQ[] = { 0.3f, 0.5f, 0.7f, 1.0f, 1.4f, 2.0f, 3.0f, 4.2f, 6.0f };
        {   // repisa de graves (RBJ)
            const float A = std::pow (10.0f, ((float) P.get (com, tc::eqLowGain) - 12.0f) / 40.0f);
            const float w0 = 2.0f * kPi * lowF[std::clamp ((int) P.get (com, tc::eqLowFreq), 0, 15)] / (float) rate;
            const float cs = std::cos (w0), sn = std::sin (w0), alpha = sn / 2.0f * std::sqrt (2.0f);
            const float sa = 2.0f * std::sqrt (A) * alpha;
            const float a0 = (A + 1) + (A - 1) * cs + sa;
            T.b0[0] = A * ((A + 1) - (A - 1) * cs + sa) / a0;
            T.b1[0] = 2 * A * ((A - 1) - (A + 1) * cs) / a0;
            T.b2[0] = A * ((A + 1) - (A - 1) * cs - sa) / a0;
            T.a1[0] = -2 * ((A - 1) + (A + 1) * cs) / a0;
            T.a2[0] = ((A + 1) + (A - 1) * cs - sa) / a0;
        }
        {   // campana de agudos
            const float A = std::pow (10.0f, ((float) P.get (com, tc::eqHighGain) - 12.0f) / 40.0f);
            const float f = std::min (hiF[std::clamp ((int) P.get (com, tc::eqHighFreq), 0, 21)], (float) rate * 0.45f);
            const float w0 = 2.0f * kPi * f / (float) rate;
            const float alpha = std::sin (w0) / (2.0f * hiQ[std::clamp ((int) P.get (com, tc::eqHighQ), 0, 8)]);
            const float cs = std::cos (w0);
            const float a0 = 1 + alpha / A;
            T.b0[1] = (1 + alpha * A) / a0;
            T.b1[1] = -2 * cs / a0;
            T.b2[1] = (1 - alpha * A) / a0;
            T.a1[1] = -2 * cs / a0;
            T.a2[1] = (1 - alpha / A) / a0;
        }
    }
    for (int k = 0; k < n; ++k)
    {
        float x = l[k];
        for (int s = 0; s < 2; ++s)
        {
            float* z = T.eqL[s];
            const float y = T.b0[s] * x + T.b1[s] * z[0] + T.b2[s] * z[1] - T.a1[s] * z[2] - T.a2[s] * z[3];
            z[1] = z[0]; z[0] = x; z[3] = z[2]; z[2] = y;
            x = y;
        }
        l[k] = r[k] = x;
    }
    // --- chorus
    const int type = P.get (com, tc::chorusType);
    const float crate = 0.08f * std::exp2 ((float) P.get (com, tc::chorusRate) * 0.075f);   // ~0,08-15 Hz
    const float depth = (float) P.get (com, tc::chorusDepth) / 100.0f;
    const float bal = (float) P.get (com, tc::chorusBalance) / 100.0f;
    if (bal <= 0.0f || T.cbuf.empty()) return;
    const int size = (int) T.cbuf.size() / 2;
    float baseMs = 7.0f, modMs = 4.0f * depth, fb = 0.0f;
    bool trem = false, flanger = false;
    switch (type)
    {
        case 0: baseMs = 6.0f; modMs = 3.0f * depth; break;
        case 1: baseMs = 10.0f; modMs = 5.0f * depth; break;
        case 2: baseMs = 1.5f; modMs = 1.4f * depth; fb = 0.55f; flanger = true; break;
        case 3: baseMs = 2.5f; modMs = 2.2f * depth; fb = 0.75f; flanger = true; break;
        case 4: baseMs = 8.0f; modMs = 4.0f * depth; fb = 0.5f; break;
        case 5: trem = true; break;
        case 6: trem = true; baseMs = 7.0f; modMs = 3.0f * depth; break;
        case 7: baseMs = 12.0f; modMs = 1.0f * depth; break;
        default: break;
    }
    (void) flanger;
    const double inc = crate / rate;
    for (int k = 0; k < n; ++k)
    {
        T.cphase += inc;
        if (T.cphase >= 1.0) T.cphase -= 1.0;
        const float lfoL = std::sin (2.0f * kPi * (float) T.cphase);
        const float lfoR = std::sin (2.0f * kPi * (float) T.cphase + kPi * 0.5f);
        const float dry = l[k];
        float wetL = dry, wetR = dry;
        if (type != 5)
        {
            T.cbuf[(size_t) T.cpos] = dry + T.cfb * fb;
            auto tap = [&] (float ms)
            {
                float d = ms * 0.001f * (float) rate;
                d = std::clamp (d, 1.0f, (float) size - 2.0f);
                float rp = (float) T.cpos - d;
                if (rp < 0) rp += (float) size;
                const int i0 = (int) rp;
                const float fr = rp - (float) i0;
                const float a = T.cbuf[(size_t) i0], b = T.cbuf[(size_t) ((i0 + 1) % size)];
                return a + (b - a) * fr;
            };
            wetL = tap (baseMs + modMs * (0.5f + 0.5f * lfoL));
            wetR = tap (baseMs + modMs * (0.5f + 0.5f * lfoR) + (type == 7 ? 3.0f : 0.0f));
            T.cfb = wetL;
            T.cpos = (T.cpos + 1) % size;
        }
        if (trem)
        {
            const float g = 1.0f - depth * 0.5f * (1.0f + lfoL);
            wetL *= g; wetR *= 1.0f - depth * 0.5f * (1.0f + lfoR);
        }
        l[k] = dry * (1.0f - bal * 0.5f) + wetL * bal;
        r[k] = dry * (1.0f - bal * 0.5f) + wetR * bal;
        if (trem && type == 5) { l[k] = wetL; r[k] = wetR; }
    }
}

//==============================================================================
// Reverb: 32 tipos aproximados (salas, habitaciones, ecos, puertas)
void Synth::setupReverb()
{
    const int type = current.get (PATCH, pc::reverbType);
    reverbTypeBuilt = type;
    struct R { int kind; float size, decay, damp, pre, dL, dR, fb, gate; };
    static const R kTypes[32] = {
        { 0, 0.55f, 0.80f, 0.35f, 15, 0, 0, 0, 0 },   // 1 Small Hall
        { 0, 0.70f, 0.85f, 0.35f, 20, 0, 0, 0, 0 },   // 2 Medium Hall
        { 0, 0.90f, 0.89f, 0.30f, 25, 0, 0, 0, 0 },   // 3 Large Hall
        { 0, 1.00f, 0.92f, 0.25f, 30, 0, 0, 0, 0 },   // 4 Chapel
        { 0, 0.25f, 0.55f, 0.50f, 2, 0, 0, 0, 0 },    // 5 Box
        { 0, 0.35f, 0.75f, 0.10f, 5, 0, 0, 0, 0 },    // 6 Small Metal Room
        { 0, 0.35f, 0.65f, 0.45f, 5, 0, 0, 0, 0 },    // 7 Small Room
        { 0, 0.45f, 0.70f, 0.40f, 8, 0, 0, 0, 0 },    // 8 Room
        { 0, 0.55f, 0.74f, 0.40f, 10, 0, 0, 0, 0 },   // 9 Medium Room
        { 0, 0.65f, 0.77f, 0.40f, 12, 0, 0, 0, 0 },   // 10 Medium Large Room
        { 0, 0.75f, 0.80f, 0.40f, 15, 0, 0, 0, 0 },   // 11 Large Room
        { 1, 0, 0, 0, 0, 102, 102, 0.30f, 0 },        // 12 Single Delay (102 ms)
        { 2, 0, 0, 0, 0, 180, 180, 0.40f, 0 },        // 13 Cross Delay (180 ms)
        { 2, 0, 0, 0, 0, 224, 224, 0.40f, 0 },        // 14 Cross Delay (224 ms)
        { 2, 0, 0, 0, 0, 148, 296, 0.40f, 0 },        // 15 Cross Delay (148-296 ms)
        { 3, 0.60f, 0.90f, 0.30f, 5, 0, 0, 0, 200 },  // 16 Short Gate (200 ms)
        { 3, 0.70f, 0.92f, 0.30f, 5, 0, 0, 0, 480 },  // 17 Long Gate (480 ms)
        { 0, 0.80f, 0.88f, 0.10f, 20, 0, 0, 0, 0 },   // 18 Bright Hall
        { 0, 1.00f, 0.95f, 0.30f, 40, 0, 0, 0, 0 },   // 19 Large Cave
        { 0, 0.40f, 0.85f, 0.05f, 10, 0, 0, 0, 0 },   // 20 Steel Pan
        { 1, 0, 0, 0, 0, 248, 248, 0.35f, 0 },        // 21 Delay (248 ms)
        { 1, 0, 0, 0, 0, 338, 338, 0.35f, 0 },        // 22 Delay (338 ms)
        { 2, 0, 0, 0, 0, 157, 157, 0.45f, 0 },        // 23 Cross Delay (157 ms)
        { 2, 0, 0, 0, 0, 252, 252, 0.45f, 0 },        // 24 Cross Delay (252 ms)
        { 2, 0, 0, 0, 0, 274, 137, 0.45f, 0 },        // 25 Cross Delay (274-137 ms)
        { 3, 0.65f, 0.92f, 0.20f, 10, 0, 0, 0, 300 }, // 26 Gate Reverb
        { 4, 0.65f, 0.92f, 0.20f, 10, 0, 0, 0, 360 }, // 27 Reverse Gate (360 ms)
        { 4, 0.70f, 0.92f, 0.20f, 10, 0, 0, 0, 480 }, // 28 Reverse Gate (480 ms)
        { 1, 0, 0, 0, 0, 60, 60, 0.0f, 0 },           // 29 Slap Back
        { 1, 0, 0, 0, 0, 90, 90, 0.10f, 0 },          // 30 Slap Back
        { 1, 0, 0, 0, 0, 130, 130, 0.15f, 0 },        // 31 Slap Back
        { 0, 0.95f, 0.93f, 0.15f, 60, 0, 0, 0, 0 },   // 32 Twisted Space
    };
    const R& r = kTypes[std::clamp (type, 0, 31)];
    reverbKind = r.kind;
    static const int lens[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
    const float sc = (float) (rate / 44100.0) * (0.5f + r.size);
    for (int i = 0; i < 8; ++i)
    {
        fdn[i].b.assign ((size_t) std::max (16, (int) (lens[i] * sc)), 0.0f);
        fdn[i].pos = 0; fdn[i].store = 0.0f;
    }
    fdnGain = r.decay;
    fdnDamp = r.damp;
    preDelay = (int) (r.pre * 0.001f * (float) rate);
    preL.assign ((size_t) preDelay + 2, 0.0f);
    preR.assign ((size_t) preDelay + 2, 0.0f);
    prePos = 0;
    delayL = std::max (1, (int) (r.dL * 0.001f * (float) rate));
    delayR = std::max (1, (int) (r.dR * 0.001f * (float) rate));
    dl.assign ((size_t) delayL + 2, 0.0f);
    dr.assign ((size_t) delayR + 2, 0.0f);
    dPos = 0;
    delayFb = r.fb;
    gateLen = r.gate * 0.001f * (float) rate;
    gateEnv = 0.0f;
}

void Synth::reverbProcess (float* l, float* r, int n)
{
    if (reverbTypeBuilt != current.get (PATCH, pc::reverbType)) setupReverb();
    const float bal = (float) current.get (PATCH, pc::reverbBalance) / 100.0f;
    if (bal <= 0.0f) return;
    const int outMode = current.get (PATCH, pc::outputMode);
    (void) outMode;
    for (int k = 0; k < n; ++k)
    {
        const float inL = l[k], inR = r[k];
        float wl = 0.0f, wr = 0.0f;
        if (reverbKind == 1 || reverbKind == 2)
        {
            const int il = dPos % delayL, ir = dPos % delayR;
            const float ol = dl[(size_t) il], orr = dr[(size_t) ir];
            if (reverbKind == 1) { dl[(size_t) il] = inL + ol * delayFb; dr[(size_t) ir] = inR + orr * delayFb; }
            else { dl[(size_t) il] = inL + orr * delayFb; dr[(size_t) ir] = inR + ol * delayFb; }
            wl = ol; wr = orr;
            ++dPos;
            if (dPos >= delayL * delayR) dPos = 0;
        }
        else
        {
            // retardo previo
            const float pl = preL[(size_t) prePos], pr = preR[(size_t) prePos];
            preL[(size_t) prePos] = inL; preR[(size_t) prePos] = inR;
            prePos = (prePos + 1) % (int) preL.size();
            float in = (pl + pr) * 0.5f;
            if (reverbKind >= 3)
            {
                // puerta: la cola se corta; al reves, crece y se corta
                const float lvl = std::abs (in);
                if (lvl > 0.02f) gateEnv = gateLen;
                else gateEnv = std::max (0.0f, gateEnv - 1.0f);
            }
            float acc[8];
            for (int i = 0; i < 8; ++i)
            {
                auto& c = fdn[i];
                acc[i] = c.b[(size_t) c.pos];
            }
            // matriz de Householder
            float sum = 0.0f;
            for (float a : acc) sum += a;
            sum *= 0.25f;
            for (int i = 0; i < 8; ++i)
            {
                auto& c = fdn[i];
                float y = acc[i] - sum;
                c.store = y * (1.0f - fdnDamp) + c.store * fdnDamp;
                c.b[(size_t) c.pos] = in * 0.35f + c.store * fdnGain;
                if (++c.pos >= (int) c.b.size()) c.pos = 0;
            }
            wl = (acc[0] - acc[2] + acc[4] - acc[6]) * 0.5f;
            wr = (acc[1] - acc[3] + acc[5] - acc[7]) * 0.5f;
            if (reverbKind == 3) { const float g = gateEnv > 0.0f ? 1.0f : 0.0f; wl *= g; wr *= g; }
            if (reverbKind == 4) { const float g = gateEnv > 0.0f ? (1.0f - gateEnv / std::max (1.0f, gateLen)) * 1.5f : 0.0f; wl *= g; wr *= g; }
        }
        l[k] = inL * (1.0f - bal * 0.4f) + wl * bal;
        r[k] = inR * (1.0f - bal * 0.4f) + wr * bal;
    }
}
} // namespace xs50
