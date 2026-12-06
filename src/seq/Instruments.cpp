#include "seq/Instruments.h"
#include "seq/DrumKit.h"

namespace syntri::seq
{
using namespace juce;

PadSampler::PadSampler()
{
    voices.resize (64);
    for (int i = 0; i < numPads; ++i)
        pads[(size_t) i].name = String::charToString ((juce_wchar) ('A' + i / 16)) + String (i % 16 + 1).paddedLeft ('0', 2);
}

void PadSampler::prepare (double rate, int maxBlock)
{
    deviceRate = rate;
    reverb.setSampleRate (rate);
    reverb.reset();
    sendBuf.setSize (2, jmax (4096, maxBlock));
    allNotesOff();
}

void PadSampler::setEngine (const EngineSpec& s)
{
    spec = s;
    // Reconvertir todas las muestras con la cadena del nuevo motor
    for (int i = 0; i < numPads; ++i)
    {
        Pad p = getPad (i);
        if (p.original == nullptr)
            continue;
        auto conv = std::make_shared<AudioBuffer<float>> (convertForEngine (*p.original, p.originalRate, spec));
        const SpinLock::ScopedLockType sl (padLock);
        pads[(size_t) i].engineData = conv;
        pads[(size_t) i].engineRate = spec.sampleRate > 0 ? spec.sampleRate : p.originalRate;
    }
    allNotesOff();
}

void PadSampler::setPadSample (int pad, AudioBuffer<float> data, double rate, const String& name)
{
    if (! isPositiveAndBelow (pad, numPads))
        return;
    auto orig = std::make_shared<AudioBuffer<float>> (std::move (data));
    auto conv = std::make_shared<AudioBuffer<float>> (convertForEngine (*orig, rate, spec));
    const SpinLock::ScopedLockType sl (padLock);
    auto& p = pads[(size_t) pad];
    p.original = orig;
    p.originalRate = rate;
    p.engineData = conv;
    p.engineRate = spec.sampleRate > 0 ? spec.sampleRate : rate;
    p.name = name;
    p.sourcePath = {};   // muestra nueva: el que la carga desde archivo pone la ruta despues
    p.startSample = p.endSample = 0;
}

Pad PadSampler::getPad (int pad) const
{
    const SpinLock::ScopedLockType sl (padLock);
    return pads[(size_t) jlimit (0, numPads - 1, pad)];
}

void PadSampler::setPad (int pad, const Pad& p)
{
    if (! isPositiveAndBelow (pad, numPads))
        return;
    const SpinLock::ScopedLockType sl (padLock);
    pads[(size_t) pad] = p;
}

void PadSampler::loadDefaultKit()
{
    for (auto& s : makeDefaultKit (44100.0))
    {
        const int pad = s.pad;
        setPadSample (pad, std::move (s.data), 44100.0, s.name);
        auto pd = getPad (pad);
        pd.sourcePath = "kit:default";   // se regenera al abrir el proyecto (no hace falta guardar el audio)
        setPad (pad, pd);
    }
    // Charles cerrado/abierto en el mismo grupo de silencio (como en la MPC)
    for (int p : { 2, 3 })
    {
        auto pd = getPad (p);
        pd.muteGroup = 1;
        setPad (p, pd);
    }
}

void PadSampler::startVoice (Voice& v, int pad, int note, int velocity, int tuneSemis)
{
    const auto& p = pads[(size_t) pad];
    v.active = true;
    v.pad = pad;
    v.note = note;
    v.data = p.engineData;
    v.reverse = p.reverse;
    {
        // region de reproduccion (inicio / final del pad), convertida a las muestras del motor
        const int elen = p.engineData != nullptr ? p.engineData->getNumSamples() : 0;
        const int olen = p.original != nullptr ? p.original->getNumSamples() : elen;
        const double k = olen > 0 ? (double) elen / olen : 1.0;
        v.startPos = jlimit (0.0, (double) jmax (0, elen - 2), p.startSample * k);
        v.endPos = p.endSample > p.startSample ? jlimit (v.startPos + 1.0, (double) elen, p.endSample * k) : (double) elen;
        v.pos = p.reverse ? jmax (v.startPos, v.endPos - 2.0) : v.startPos;
    }
    v.inc = p.engineRate / deviceRate * std::pow (2.0, (p.tune + tuneSemis + (isPositiveAndBelow (pad, numPads) ? liveTune[(size_t) pad].load() : 0.0f)) / 12.0);
    v.holdStep = p.sampleRateHz > 0.0f && p.sampleRateHz < deviceRate ? p.sampleRateHz / deviceRate : 1.0;
    v.holdPh = 1.0;
    v.quant = p.bits > 0 && p.bits < 24 ? (float) (1 << (jlimit (2, 16, p.bits) - 1)) : 0.0f;
    v.send = jlimit (0.0f, 1.0f, p.reverbSend);
    const float vel = jlimit (1, 127, velocity) / 127.0f;
    const float lvl = p.level * (1.0f - p.velToLevel + p.velToLevel * vel);
    v.gainL = lvl * jmin (1.0f, 1.0f - p.pan);
    v.gainR = lvl * jmin (1.0f, 1.0f + p.pan);
    v.attacking = p.attackMs > 0.0f;
    v.env = v.attacking ? 0.0f : 1.0f;
    v.attackStep = p.attackMs > 0.0f ? 1.0f / (float) (p.attackMs * 0.001 * deviceRate) : 1.0f;
    v.decayMul = p.decayMs > 0.0f ? (float) std::exp (-6.9 / (p.decayMs * 0.001 * deviceRate)) : 1.0f;
    v.releasing = false;
    v.releaseMul = (float) std::exp (-6.9 / (0.03 * deviceRate)); // 30 ms al soltar en modo NOTE ON
    v.useFilter = spec.voiceFilter && (p.cutoff < 19000.0f || p.filterEnv != 0.0f || p.velToFilter != 0.0f);
    if (v.useFilter)
    {
        const float fc = p.cutoff * std::pow (2.0f, (p.filterEnv + p.velToFilter * (vel - 0.5f)) * 4.0f);
        for (auto& f : v.filter)
        {
            f.reset();
            f.setup (deviceRate, fc, p.resonance);
        }
    }
    v.age = ++counter;
}

void PadSampler::noteOn (int note, int velocity, int tuneSemis)
{
    const int pad = note - baseNote;
    if (! isPositiveAndBelow (pad, numPads))
        return;
    {
        bool anyPadSolo = false;
        for (auto& x : padSolo) anyPadSolo = anyPadSolo || x.load();
        if (padMute[(size_t) pad].load() || (anyPadSolo && ! padSolo[(size_t) pad].load()))
            return; // pad silenciado en el mixer
    }
    const SpinLock::ScopedTryLockType sl (padLock);
    if (! sl.isLocked() || ! pads[(size_t) pad].hasSound())
        return;
    const auto& p = pads[(size_t) pad];

    // Grupos de silencio y modo MONO
    for (auto& v : voices)
        if (v.active && (v.pad == pad ? ! p.poly : (p.muteGroup > 0 && pads[(size_t) v.pad].muteGroup == p.muteGroup)))
            v.releasing = true;

    // Polifonia limitada al motor (16 voces en el 60, 32 en el 3000); se roba la voz mas antigua
    const int maxVoices = jmin ((int) voices.size(), spec.voices);
    Voice* target = nullptr;
    for (int i = 0; i < maxVoices && target == nullptr; ++i)
        if (! voices[(size_t) i].active)
            target = &voices[(size_t) i];
    if (target == nullptr)
    {
        target = &voices[0];
        for (int i = 1; i < maxVoices; ++i)
            if (voices[(size_t) i].age < target->age)
                target = &voices[(size_t) i];
    }
    startVoice (*target, pad, note, velocity, tuneSemis);
}

void PadSampler::noteOff (int note)
{
    const int pad = note - baseNote;
    if (! isPositiveAndBelow (pad, numPads) || pads[(size_t) pad].oneShot)
        return;
    for (auto& v : voices)
        if (v.active && v.note == note)
            v.releasing = true;
}

void PadSampler::allNotesOff()
{
    for (auto& v : voices)
        v.active = false;
    activeVoices = 0;
}

void PadSampler::render (AudioBuffer<float>& out, int start, int n)
{
    int count = 0;
    const bool linear = spec.model != EngineModel::modern;
    bool anySend = false;
    if (sendBuf.getNumSamples() < n) sendBuf.setSize (2, n, false, false, true);
    sendBuf.clear (0, n);
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (out.getNumChannels() > 1 ? 1 : 0) + start;
    for (auto& v : voices)
    {
        if (! v.active)
            continue;
        ++count;
        const auto& d = *v.data;
        const int len = d.getNumSamples();
        const float* s0 = d.getReadPointer (0);
        const float* s1 = d.getReadPointer (jmin (1, d.getNumChannels() - 1));
        float* sl = sendBuf.getWritePointer (0);
        float* sr = sendBuf.getWritePointer (1);
        if (v.send > 0.0f) anySend = true;
        float vpeak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const int idx = (int) v.pos;
            if (idx >= len - 1 || idx < 0 || v.pos >= v.endPos - 1.0 || v.pos < v.startPos)
            {
                v.active = false;
                break;
            }
            const float f = (float) (v.pos - idx);
            float a, b;
            if (linear || idx < 1 || idx >= len - 2)
            {
                // Interpolacion lineal (caracter de los muestreadores clasicos)
                a = s0[idx] + f * (s0[idx + 1] - s0[idx]);
                b = s1[idx] + f * (s1[idx + 1] - s1[idx]);
            }
            else
            {
                auto herm = [f] (const float* s, int k) {
                    const float c0 = s[k], c1 = 0.5f * (s[k + 1] - s[k - 1]);
                    const float c2 = s[k - 1] - 2.5f * s[k] + 2.0f * s[k + 1] - 0.5f * s[k + 2];
                    const float c3 = 0.5f * (s[k + 2] - s[k - 1]) + 1.5f * (s[k] - s[k + 1]);
                    return ((c3 * f + c2) * f + c1) * f + c0;
                };
                a = herm (s0, idx);
                b = herm (s1, idx);
            }
            if (v.holdStep < 1.0)
            {
                // reduccion de frecuencia de muestreo por pad (retencion, sin filtro: el "crunch" lo-fi)
                v.holdPh += v.holdStep;
                if (v.holdPh >= 1.0) { v.holdPh -= 1.0; v.heldA = a; v.heldB = b; }
                a = v.heldA; b = v.heldB;
            }
            if (v.quant > 0.0f)
            {
                a = std::round (a * v.quant) / v.quant;
                b = std::round (b * v.quant) / v.quant;
            }
            if (v.useFilter)
            {
                a = v.filter[0].process (a);
                b = v.filter[1].process (b);
            }
            // Envolvente: ataque lineal, decaimiento exponencial, liberacion rapida
            if (v.attacking && ! v.releasing)
            {
                v.env += v.attackStep;
                if (v.env >= 1.0f) { v.env = 1.0f; v.attacking = false; }
            }
            else
                v.env *= v.decayMul;
            if (v.releasing)
            {
                v.attacking = false;
                v.env *= v.releaseMul;
            }
            if (! v.attacking && v.env < 1.0e-4f && (v.releasing || v.decayMul < 1.0f))
            {
                v.active = false;
                break;
            }
            const float oa = a * v.env * v.gainL, ob = b * v.env * v.gainR;
            L[i] += oa;
            R[i] += ob;
            vpeak = jmax (vpeak, std::abs (oa), std::abs (ob));
            if (v.send > 0.0f) { sl[i] += a * v.env * v.gainL * v.send; sr[i] += b * v.env * v.gainR * v.send; }
            v.pos += v.reverse ? -v.inc : v.inc;
        }
        if (isPositiveAndBelow (v.pad, numPads))
        {
            auto& pp = padPeak[(size_t) v.pad];
            if (vpeak > pp.load()) pp = vpeak;
            auto& pr = padPeakRack[(size_t) v.pad];
            if (vpeak > pr.load()) pr = vpeak;
        }
    }
    activeVoices = count;
    if (anySend || reverbTail > 0)
    {
        Reverb::Parameters rp;
        rp.roomSize = reverbSize.load();
        rp.damping = reverbDamp.load();
        rp.wetLevel = 1.0f;
        rp.dryLevel = 0.0f;
        rp.width = 1.0f;
        reverb.setParameters (rp);
        reverb.processStereo (sendBuf.getWritePointer (0), sendBuf.getWritePointer (1), n);
        out.addFrom (0, start, sendBuf, 0, 0, n);
        out.addFrom (out.getNumChannels() > 1 ? 1 : 0, start, sendBuf, 1, 0, n);
        reverbTail = anySend ? (int) (deviceRate * 4.0) : reverbTail - n;
    }
}
}
