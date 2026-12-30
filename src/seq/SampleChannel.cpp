#include "seq/SampleChannel.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    const double arpBeats[] = { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    const double echoBeats[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };

    inline float hermite (const float* d, int len, double pos)
    {
        const int i = (int) pos;
        const float f = (float) (pos - i);
        auto at = [d, len] (int k) { return d[jlimit (0, len - 1, k)]; };
        const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
        const float c = (x1 - xm1) * 0.5f, v = x0 - x1, w = c + v, a = w + v + (x2 - x0) * 0.5f, b = w + a;
        return ((a * f - b) * f + c) * f + x0;
    }
}

SampleChannel::SampleChannel() { initParams(); }

const std::vector<SynthParamInfo>& SampleChannel::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info = [] {
        std::vector<SynthParamInfo> v;
        auto add = [&v] (String id, String name, String unit, float mn, float mx, float def, String group, int dec = 2, float skew = 0, StringArray ch = {}) {
            SynthParamInfo p;
            p.id = id; p.name = name; p.unit = unit; p.min = mn; p.max = mx; p.def = def; p.group = group;
            p.decimals = dec; p.skewMid = skew; p.choices = ch;
            v.push_back (p);
        };
        add ("vol", "Volumen", "", 0, 1.5f, 0.8f, "Canal");
        add ("pan", "Paneo", "", -1, 1, 0, "Canal");
        add ("root", "Nota raiz", "", 0, 127, 60, "Canal", 0);
        add ("tune", "Afinacion", "st", -24, 24, 0, "Canal", 0);
        add ("fine", "Afinacion fina", "ct", -100, 100, 0, "Canal", 0);
        add ("poly", "Polifonia (1 = mono)", "", 1, 32, 16, "Canal", 0);
        add ("keytrack", "Seguir el teclado", "", 0, 1, 1, "Canal", 0, 0, { "No (misma altura)", "Si" });
        add ("attack", "Ataque", "ms", 0, 5000, 1, "Envolvente", 0, 200);
        add ("hold", "Mantener", "ms", 0, 5000, 0, "Envolvente", 0, 200);
        add ("decay", "Caida", "ms", 1, 10000, 500, "Envolvente", 0, 500);
        add ("sustain", "Sostenido", "", 0, 1, 1, "Envolvente");
        add ("release", "Liberacion", "ms", 1, 10000, 60, "Envolvente", 0, 300);
        add ("start", "Inicio", "%", 0, 99, 0, "Muestra", 1);
        add ("end", "Final", "%", 1, 100, 100, "Muestra", 1);
        add ("loop", "Bucle", "", 0, 1, 0, "Muestra", 0, 0, { "No", "Si" });
        add ("reverse", "Reverse", "", 0, 1, 0, "Muestra", 0, 0, { "No", "Si" });
        add ("ftype", "Filtro", "", 0, 3, 0, "Filtro", 0, 0, { "Apagado", "Paso bajo", "Paso alto", "Paso banda" });
        add ("cutoff", "Corte", "Hz", 20, 20000, 20000, "Filtro", 0, 1000);
        add ("reso", "Resonancia", "", 0, 1, 0.1f, "Filtro");
        add ("fenv", "Envolvente del filtro", "oct", -4, 4, 0, "Filtro", 1);
        add ("arp", "Arpegiador", "", 0, 5, 0, "Arpegiador", 0, 0, { "Apagado", "Arriba", "Abajo", "Arriba/abajo", "Aleatorio", "Como se toca" });
        add ("arprate", "Velocidad", "", 0, 5, 3, "Arpegiador", 0, 0, { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" });
        add ("arpoct", "Octavas", "", 1, 4, 1, "Arpegiador", 0);
        add ("arpgate", "Duracion (gate)", "%", 5, 100, 50, "Arpegiador", 0);
        add ("echomix", "Eco: mezcla", "", 0, 1, 0, "Eco");
        add ("echotime", "Eco: tiempo", "", 0, 5, 2, "Eco", 0, 0, { "1/16", "1/8", "1/8 con puntillo", "1/4", "1/4 con puntillo", "1/2" });
        add ("echofb", "Eco: realimentacion", "", 0, 0.95f, 0.4f, "Eco");
        add ("echoping", "Eco: ping-pong", "", 0, 1, 1, "Eco", 0, 0, { "No", "Si" });
        return v;
    }();
    return info;
}

std::vector<SynthPresetValues> SampleChannel::getPresets() const
{
    return {
        { "Init", {} },
        { "One-shot (golpe)", { { "sustain", 0.0f }, { "decay", 3000.0f }, { "release", 30.0f } } },
        { "Sostenido con bucle", { { "loop", 1.0f }, { "attack", 20.0f }, { "release", 400.0f } } },
        { "Pad suave", { { "attack", 600.0f }, { "release", 1500.0f }, { "ftype", 1.0f }, { "cutoff", 3500.0f }, { "loop", 1.0f } } },
        { "Reverse", { { "reverse", 1.0f } } },
        { "Arpegio 1/16 con eco", { { "arp", 1.0f }, { "arpoct", 2.0f }, { "echomix", 0.3f }, { "echotime", 2.0f } } },
        { "Lo-fi filtrado", { { "ftype", 1.0f }, { "cutoff", 1800.0f }, { "reso", 0.35f } } },
        { "Chop mono (corta la anterior)", { { "poly", 1.0f }, { "release", 15.0f } } },
    };
}

void SampleChannel::prepare (double rate, int)
{
    sr = rate;
    echoBuf.setSize (2, (int) (rate * 4.0) + 8);
    echoBuf.clear();
    echoWrite = 0;
    echoTail = 0;
    allNotesOff();
}

void SampleChannel::setSample (AudioBuffer<float> data, double rate, const String& name, const String& path)
{
    auto s = std::make_shared<const AudioBuffer<float>> (std::move (data));
    {
        const SpinLock::ScopedLockType sl (sampleLock);
        sample = std::move (s);
        sampleRate = rate;
    }
    sampleName = name;
    samplePath = path;
}

std::shared_ptr<const AudioBuffer<float>> SampleChannel::getSample() const
{
    const SpinLock::ScopedLockType sl (sampleLock);
    return sample;
}

bool SampleChannel::isIdle() const
{
    return active.load() == 0 && echoTail <= 0.0f && held.empty();
}

void SampleChannel::noteOn (int note, int velocity, int tuneSemis)
{
    note = jlimit (0, 127, note + tuneSemis);
    if ((int) get (arpMode) != 0)
    {
        for (auto& h : held) if (h.first == note) return;
        if (held.empty()) { arpPhase = 1.0; arpIndex = 0; arpDir = 1; } // el primer paso suena ya
        held.push_back ({ note, velocity });
        return;
    }
    startVoice (note, velocity, note);
}

void SampleChannel::noteOff (int note)
{
    for (size_t i = 0; i < held.size(); ++i)
        if (held[i].first == note) { held.erase (held.begin() + (long) i); break; }
    if ((int) get (arpMode) != 0)
    {
        if (held.empty() && arpNote >= 0) { releaseNote (arpNote); arpNote = -1; }
        return;
    }
    releaseNote (note);
}

void SampleChannel::releaseNote (int note)
{
    for (auto& v : voices)
        if (v.on && ! v.released && v.src == note)
        {
            v.released = true;
            v.envStage = 4;
        }
}

void SampleChannel::allNotesOff()
{
    for (auto& v : voices) v.on = false;
    held.clear();
    arpNote = -1;
    active = 0;
}

void SampleChannel::startVoice (int note, int velocity, int srcNote)
{
    auto smp = getSample();
    if (smp == nullptr || smp->getNumSamples() < 4) return;
    const int poly = jlimit (1, (int) voices.size(), (int) get (P::poly));
    // voces activas: si se supera la polifonia se libera la mas antigua (como el "Max" de FL)
    std::vector<Voice*> on;
    for (auto& v : voices) if (v.on) on.push_back (&v);
    while ((int) on.size() >= poly)
    {
        auto it = std::min_element (on.begin(), on.end(), [] (Voice* a, Voice* b) { return a->age < b->age; });
        (*it)->on = false; // corte rapido (en mono, como un chop que corta al anterior)
        on.erase (it);
    }
    Voice* slot = nullptr;
    for (auto& v : voices) if (! v.on) { slot = &v; break; }
    if (slot == nullptr) return;
    auto& v = *slot;
    v = Voice();
    v.on = true;
    v.note = note;
    v.src = srcNote;
    v.vel = jlimit (0.0f, 1.0f, (float) velocity / 127.0f);
    v.age = ++counter;
    const int len = smp->getNumSamples();
    const int s0 = jlimit (0, len - 2, (int) (len * get (startPct) / 100.0f));
    const int s1 = jlimit (s0 + 2, len, (int) (len * get (endPct) / 100.0f));
    v.pos = get (P::reverse) > 0.5f ? (double) (s1 - 1) : (double) s0;
    if (skipSeconds > 0)
    {
        const double semis = (get (keyTrack) > 0.5f ? (double) note - get (P::root) : 0.0) + get (P::tune) + get (P::fine) / 100.0;
        const double by = skipSeconds * sampleRate.load() * std::pow (2.0, semis / 12.0), room = (double) (s1 - s0);
        if (by >= room && get (loopOn) <= 0.5f) { v.on = false; return; }
        v.pos += (get (P::reverse) > 0.5f ? -1.0 : 1.0) * std::fmod (by, room);
    }
    v.holdLeft = get (P::hold) * 0.001f * (float) sr;
    v.envStage = get (P::attack) <= 0.5f ? 1.0f : 0.0f;
    v.env = v.envStage >= 1.0f ? 1.0f : 0.0f;
}

void SampleChannel::render (AudioBuffer<float>& out, int start, int n)
{
    const int mode = (int) get (arpMode);
    if (mode == 0 || held.empty())
    {
        if (mode != 0 && arpNote >= 0) { releaseNote (arpNote); arpNote = -1; }
        renderVoices (out, start, n);
    }
    else
    {
        // Arpegiador sincronizado al tempo: se renderiza por tramos entre pasos y finales de gate
        const double stepLen = sr * 60.0 / jmax (20.0, tempo) * arpBeats[jlimit (0, 5, (int) get (arpRate))];
        int i = 0;
        while (i < n)
        {
            const double toStep = (1.0 - arpPhase) * stepLen;
            int chunk = n - i;
            chunk = jmin (chunk, jmax (1, (int) std::ceil (toStep)));
            if (arpNote >= 0 && arpGateLeft > 0) chunk = jmin (chunk, jmax (1, (int) std::ceil (arpGateLeft)));
            if (arpPhase >= 1.0) chunk = 0;
            if (chunk > 0)
            {
                renderVoices (out, start + i, chunk);
                arpPhase += chunk / stepLen;
                if (arpNote >= 0)
                {
                    arpGateLeft -= chunk;
                    if (arpGateLeft <= 0) { releaseNote (arpNote); arpNote = -1; }
                }
                i += chunk;
            }
            if (arpPhase >= 1.0 - 1e-9)
            {
                arpPhase = 0.0;
                arpStep (n, i, start, out);
                arpGateLeft = stepLen * get (arpGate) / 100.0;
            }
        }
    }
    // Eco (delay estereo sincronizado al tempo)
    const float mix = get (echoMix);
    bool any = active.load() > 0;
    if (mix > 0.0f)
    {
        const int dl = jlimit (1, echoBuf.getNumSamples() - 1,
                               (int) (sr * 60.0 / jmax (20.0, tempo) * echoBeats[jlimit (0, 5, (int) get (echoTime))]));
        const float fb = get (echoFb);
        const bool ping = get (echoPing) > 0.5f;
        auto* L = out.getWritePointer (0, start);
        auto* R = out.getWritePointer (jmin (1, out.getNumChannels() - 1), start);
        auto* bl = echoBuf.getWritePointer (0);
        auto* br = echoBuf.getWritePointer (1);
        const int len = echoBuf.getNumSamples();
        for (int k = 0; k < n; ++k)
        {
            int rd = echoWrite - dl;
            if (rd < 0) rd += len;
            const float dL = bl[rd], dR = br[rd];
            const float inL = L[k], inR = R[k];
            if (ping) { bl[echoWrite] = (inL + inR) * 0.5f + dR * fb; br[echoWrite] = dL * fb; }
            else { bl[echoWrite] = inL + dL * fb; br[echoWrite] = inR + dR * fb; }
            L[k] = inL + dL * mix;
            R[k] = inR + dR * mix;
            if (++echoWrite >= len) echoWrite = 0;
        }
        if (any) echoTail = (float) (dl * (1.0 + std::log (0.001) / std::log (jmax (0.01, (double) fb))));
        else echoTail -= (float) n;
    }
    else
        echoTail = 0;
}

void SampleChannel::arpStep (int, int&, int, AudioBuffer<float>&)
{
    if (held.empty()) return;
    std::vector<std::pair<int, int>> notes;
    const int oct = jlimit (1, 4, (int) get (arpOct));
    auto sorted = held;
    const int mode = (int) get (arpMode);
    if (mode != 5)
        std::sort (sorted.begin(), sorted.end());
    for (int o = 0; o < oct; ++o)
        for (auto& h : sorted)
            if (h.first + o * 12 < 128) notes.push_back ({ h.first + o * 12, h.second });
    if (notes.empty()) return;
    const int cnt = (int) notes.size();
    int idx = 0;
    switch (mode)
    {
        case 2: idx = cnt - 1 - (arpIndex % cnt); ++arpIndex; break;
        case 3:
        {
            const int period = jmax (1, cnt * 2 - 2);
            const int p = arpIndex % period;
            idx = cnt == 1 ? 0 : (p < cnt ? p : period - p);
            ++arpIndex;
            break;
        }
        case 4: idx = rng.nextInt (cnt); break;
        default: idx = arpIndex % cnt; ++arpIndex; break;
    }
    if (arpNote >= 0) releaseNote (arpNote);
    arpNote = notes[(size_t) idx].first;
    startVoice (arpNote, notes[(size_t) idx].second, arpNote);
}

void SampleChannel::renderVoices (AudioBuffer<float>& out, int start, int n)
{
    auto smp = getSample();
    if (smp == nullptr) { active = 0; return; }
    const int len = smp->getNumSamples();
    const int chans = smp->getNumChannels();
    const int s0 = jlimit (0, len - 2, (int) (len * get (startPct) / 100.0f));
    const int s1 = jlimit (s0 + 2, len, (int) (len * get (endPct) / 100.0f));
    const bool rev = get (P::reverse) > 0.5f, loop = get (loopOn) > 0.5f;
    const double baseStep = sampleRate.load() / sr;
    const bool track = get (keyTrack) > 0.5f;
    const float rootN = get (P::root), tuneS = get (P::tune) + get (P::fine) / 100.0f;
    const double bend = bendRatio();
    const float atk = jmax (1.0f, get (P::attack) * 0.001f * (float) sr);
    const float dk = 1.0f - std::exp (-1.0f / jmax (1.0f, get (P::decay) * 0.001f * (float) sr * 0.3f));
    const float rk = std::exp (-1.0f / jmax (1.0f, get (P::release) * 0.001f * (float) sr * 0.3f));
    const float sus = get (P::sustain);
    const float g = get (vol), pn = get (P::pan);
    const float gl = g * jmin (1.0f, 1.0f - pn), gr = g * jmin (1.0f, 1.0f + pn);
    const int ft = (int) get (fType);
    const float fc = get (P::cutoff), rs = get (reso), fe = get (fEnv);
    auto* L = out.getWritePointer (0, start);
    auto* R = out.getWritePointer (jmin (1, out.getNumChannels() - 1), start);
    const float* dL = smp->getReadPointer (0);
    const float* dR = smp->getReadPointer (jmin (1, chans - 1));
    int count = 0;
    for (auto& v : voices)
    {
        if (! v.on) continue;
        const double semis = (track ? (double) v.note - rootN : 0.0) + tuneS;
        const double step = baseStep * std::pow (2.0, semis / 12.0) * bend * (rev ? -1.0 : 1.0);
        // Coeficientes del filtro (SVF TPT) por bloque, con la envolvente al inicio del bloque
        float a1 = 0, a2 = 0, a3 = 0, k = 0;
        if (ft != 0)
        {
            const float cut = jlimit (20.0f, (float) sr * 0.45f, fc * std::pow (2.0f, fe * v.env));
            const float gg = std::tan (MathConstants<float>::pi * cut / (float) sr);
            k = 2.0f - 1.9f * rs;
            a1 = 1.0f / (1.0f + gg * (gg + k));
            a2 = gg * a1;
            a3 = gg * a2;
        }
        for (int i = 0; i < n && v.on; ++i)
        {
            // envolvente AHDSR
            switch ((int) v.envStage)
            {
                case 0: v.env += 1.0f / atk; if (v.env >= 1.0f) { v.env = 1.0f; v.envStage = 1; } break;
                case 1: if ((v.holdLeft -= 1.0f) <= 0.0f) v.envStage = 2; break;
                case 2: v.env += (sus - v.env) * dk; if (std::abs (v.env - sus) < 1.0e-4f) { v.env = sus; v.envStage = 3; } break;
                case 3: break;
                default: v.env *= rk; if (v.env < 1.0e-4f) v.on = false; break;
            }
            if (! v.on) break;
            if (v.envStage == 3 && sus <= 0.0f) { v.on = false; break; }
            float xl = hermite (dL, len, v.pos), xr = hermite (dR, len, v.pos);
            if (ft != 0)
            {
                float* x[2] = { &xl, &xr };
                for (int c = 0; c < 2; ++c)
                {
                    const float v3 = *x[c] - v.ic2[c];
                    const float v1 = a1 * v.ic1[c] + a2 * v3;
                    const float v2 = v.ic2[c] + a2 * v.ic1[c] + a3 * v3;
                    v.ic1[c] = 2.0f * v1 - v.ic1[c];
                    v.ic2[c] = 2.0f * v2 - v.ic2[c];
                    *x[c] = ft == 1 ? v2 : ft == 2 ? *x[c] - k * v1 - v2 : v1;
                }
            }
            const float amp = v.env * v.vel;
            L[i] += xl * amp * gl;
            R[i] += xr * amp * gr;
            v.pos += step;
            if (! rev && v.pos >= s1 - 1)
            {
                if (loop) v.pos -= (s1 - 1 - s0);
                else v.on = false;
            }
            else if (rev && v.pos <= s0)
            {
                if (loop) v.pos += (s1 - 1 - s0);
                else v.on = false;
            }
        }
        if (v.on) ++count;
    }
    active = count;
}
}
