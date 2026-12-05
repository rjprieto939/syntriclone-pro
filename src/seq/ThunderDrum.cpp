#include "seq/ThunderDrum.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    const float NaNf = std::numeric_limits<float>::quiet_NaN();
    constexpr double rateFactor[] = { 1.0 / 8.0, 1.0 / 4.0, 1.0 / 2.0, 3.0 / 4.0, 1.0, 2.0, 1.5, 4.0 };
    const float voiceFmin[] = { 25.0f, 30.0f, 60.0f, 120.0f };
    const float voiceFmax[] = { 400.0f, 800.0f, 1500.0f, 4000.0f };
    inline float fastTanh (float x) { return std::tanh (x); }
    SynthParamInfo P (const String& id, const String& name, float mn, float mx, float def, const String& group, StringArray ch = {})
    {
        SynthParamInfo p;
        p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = def; p.unit = {}; p.skewMid = 0; p.decimals = ch.isEmpty() ? 2 : 0; p.group = group; p.choices = ch;
        return p;
    }
}

const StringArray& ThunderDrum::vpIds()
{
    static const StringArray ids { "tune", "decay", "p1", "p2", "cutoff", "drive", "fx", "level", "algo", "mode", "vcf" };
    return ids;
}

String ThunderDrum::algoName (int v, int a)
{
    static const char* n[4][3] = { { "FOLD DRUM 1", "WAVETABLE DRUM", "SIMPLE DRUM" }, { "FOLD DRUM 2", "WAVETABLE DRUM", "COMPLEX DRUM" },
                                   { "RESONANT DRUMS", "SLAP", "KARPLUS" }, { "NOISE HAT", "NOISE/TONE", "ACOUSTIC HATS" } };
    return n[jlimit (0, 3, v)][jlimit (0, 2, a)];
}

String ThunderDrum::modeName (int v, int a, int m)
{
    m = jlimit (0, 2, m);
    if (v <= 1 && a == 0) { const char* t[] = { "sin transitorio", "transitorio de ruido", "transitorio de pulso" }; return t[m]; }
    if (v <= 1 && a == 1) return "wavetable " + String (m + 1);
    if (v <= 1 && a == 2) return "forma de onda " + String (m + 1);
    if (v == 2 && a == 0) { const char* t[] = { "caja resonante", "bombo resonante", "ruido / tono" }; return t[m]; }
    if (v == 3 && a == 0) { const char* t[] = { "ruido blanco", "ruido metalico", "pila de pulsos" }; return t[m]; }
    if (v == 3 && a == 1) { const char* t[] = { "ruido digital", "ruido / tono", "tono metalico" }; return t[m]; }
    if (v == 3 && a == 2) { const char* t[] = { "charles cerrado", "charles abierto", "ride" }; return t[m]; }
    return "modo " + String (m + 1);
}

String ThunderDrum::p1Name (int v, int a)
{
    static const char* n[4][3] = { { "fold", "surf", "decay env. tono" }, { "fold", "surf", "frec. osc. mod" },
                                   { "tono del ruido", "reverb", "edge" }, { "cantidad env.", "cantidad env.", "sample rate" } };
    return n[jlimit (0, 3, v)][jlimit (0, 2, a)];
}

String ThunderDrum::p2Name (int v, int a)
{
    static const char* n[4][3] = { { "env. de tono", "env. de tono", "env. de tono" }, { "env. de tono", "env. de tono", "env. de tono" },
                                   { "decay del ruido", "crunch", "twang" }, { "ataque", "mezcla ruido/tono", "ataque" } };
    return n[jlimit (0, 3, v)][jlimit (0, 2, a)];
}

ThunderDrum::ThunderDrum()
{
    initParams();
    presetName = "Init";
    for (auto& k : kits) k.clear();
    buildTables();
    // patron inicial: bombo en negras, caja en 5 y 13, charles en corcheas
    for (int s : { 0, 4, 8, 12 }) pat.tracks[0].steps[(size_t) s].on = true;
    for (int s : { 4, 12 }) pat.tracks[2].steps[(size_t) s].on = true;
    for (int s = 2; s < 16; s += 4) pat.tracks[3].steps[(size_t) s].on = true;
}

const std::vector<SynthParamInfo>& ThunderDrum::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info = [] {
        std::vector<SynthParamInfo> v;
        const StringArray algos { "1", "2", "3" }, vcfNames { "HP", "BP", "LP" };
        const float defs[4][8] = { { 0.25f, 0.45f, 0.2f, 0.55f, 1.0f, 0.1f, 0.0f, 0.8f },     // tune decay p1 p2 cutoff drive fx level
                                   { 0.45f, 0.35f, 0.3f, 0.45f, 0.85f, 0.15f, 0.1f, 0.7f },
                                   { 0.5f, 0.3f, 0.5f, 0.4f, 0.9f, 0.1f, 0.15f, 0.7f },
                                   { 0.6f, 0.15f, 0.5f, 0.1f, 0.9f, 0.0f, 0.1f, 0.55f } };
        const int algoDef[] = { 0, 2, 0, 0 }, modeDef[] = { 2, 0, 0, 1 };
        for (int vc = 0; vc < 4; ++vc)
        {
            const String g = "VOICE " + String (vc + 1);
            const char* names[] = { "Tune", "Decay", "Param 1", "Param 2", "Cutoff", "Drive", "FX send", "Level" };
            for (int k = 0; k < 8; ++k) v.push_back (P (paramId (vc, k), names[k], 0, 1, defs[vc][k], g));
            v.push_back (P (paramId (vc, algo), "Algo", 0, 2, (float) algoDef[vc], g, algos));
            v.push_back (P (paramId (vc, mode), "Mode", 0, 2, (float) modeDef[vc], g, algos));
            v.push_back (P (paramId (vc, VP::vcf), "VCF", 0, 2, 2, g, vcfNames));
        }
        v.push_back (P ("bbdTime", "Time", 0, 1, 0.4f, "BBD"));
        v.push_back (P ("bbdFb", "Feedback", 0, 1, 0.35f, "BBD"));
        v.push_back (P ("bbdLfo", "LFO rate", 0, 1, 0.2f, "BBD"));
        v.push_back (P ("bbdDepth", "Mod. depth", 0, 1, 0.1f, "BBD"));
        v.push_back (P ("bbdMode", "Mode", 0, 1, 0, "BBD", { "Short", "Long" }));
        v.push_back (P ("bbdColour", "Colour", 0, 1, 0, "BBD", { "Limpio", "Vintage" }));
        v.push_back (P ("volume", "Volume", 0, 1, 0.75f, "MASTER"));
        v.push_back (P ("masterSend", "Master send", 0, 1, 0.5f, "MASTER"));
        v.push_back (P ("compThr", "Comp. thrshld", 0, 1, 0.3f, "MASTER"));
        v.push_back (P ("compAmt", "Comp. amt", 0, 1, 0.3f, "MASTER"));
        v.push_back (P ("modRate", "Rate", 0, 1, 0.4f, "MODULATION"));
        v.push_back (P ("modWave", "Wave", 0, 6, 0, "MODULATION", { "Seno", "Rampa", "Triangulo", "Pulso", "Doble caida", "Sierra", "Aleatorio" }));
        v.push_back (P ("modLvl", "Mod lvl", 0, 1, 0.7f, "MODULATION"));
        v.push_back (P ("modSync", "Sync", 0, 1, 0, "MODULATION", { "Libre", "Sincronizado" }));
        return v;
    }();
    return info;
}

std::vector<SynthPresetValues> ThunderDrum::getPresets() const
{
    using V = std::vector<std::pair<String, float>>;
    auto kit = [] (std::initializer_list<std::array<float, 11>> vs, V master = {}) {
        V out;
        int vc = 0;
        for (auto& a : vs)
        {
            for (int k = 0; k < 11; ++k) out.push_back ({ paramId (vc, k), a[(size_t) k] });
            ++vc;
        }
        for (auto& m : master) out.push_back (m);
        return out;
    };
    return {
        { "Init", {} },
        { "TECHNO - Bombo plegado", kit ({ { 0.22f, 0.5f, 0.45f, 0.6f, 1.0f, 0.3f, 0.0f, 0.85f, 0, 1, 2 }, { 0.5f, 0.3f, 0.6f, 0.3f, 0.7f, 0.2f, 0.2f, 0.6f, 2, 1, 1 },
                                           { 0.55f, 0.28f, 0.6f, 0.5f, 0.85f, 0.2f, 0.25f, 0.7f, 0, 0, 2 }, { 0.65f, 0.12f, 0.6f, 0.05f, 0.85f, 0.0f, 0.15f, 0.55f, 0, 1, 0 } },
                                         { { "bbdTime", 0.45f }, { "bbdFb", 0.45f } }) },
        { "INDUSTRIAL - Golpes metalicos", kit ({ { 0.2f, 0.6f, 0.85f, 0.7f, 0.9f, 0.7f, 0.1f, 0.85f, 0, 2, 2 }, { 0.6f, 0.35f, 0.8f, 0.4f, 0.6f, 0.6f, 0.3f, 0.6f, 1, 2, 1 },
                                                  { 0.4f, 0.3f, 0.7f, 0.6f, 0.8f, 0.5f, 0.3f, 0.7f, 1, 1, 2 }, { 0.7f, 0.25f, 0.8f, 0.1f, 0.9f, 0.4f, 0.2f, 0.55f, 0, 2, 0 } },
                                                { { "bbdColour", 1.0f }, { "bbdFb", 0.6f } }) },
        { "ELECTRO - Clasico", kit ({ { 0.18f, 0.55f, 0.1f, 0.5f, 1.0f, 0.1f, 0.0f, 0.85f, 2, 0, 2 }, { 0.42f, 0.25f, 0.25f, 0.5f, 0.9f, 0.1f, 0.0f, 0.6f, 2, 1, 2 },
                                          { 0.5f, 0.25f, 0.55f, 0.35f, 0.9f, 0.1f, 0.1f, 0.7f, 0, 0, 2 }, { 0.6f, 0.1f, 0.5f, 0.05f, 0.9f, 0.0f, 0.0f, 0.55f, 2, 0, 2 } }) },
        { "AMBIENT - Drones", kit ({ { 0.3f, 1.0f, 0.3f, 0.0f, 0.4f, 0.1f, 0.5f, 0.45f, 1, 0, 2 }, { 0.45f, 1.0f, 0.6f, 0.0f, 0.5f, 0.1f, 0.6f, 0.35f, 1, 2, 1 },
                                         { 0.5f, 0.7f, 0.3f, 0.5f, 0.6f, 0.0f, 0.6f, 0.5f, 2, 2, 2 }, { 0.5f, 0.3f, 0.5f, 0.5f, 0.6f, 0.0f, 0.5f, 0.4f, 1, 1, 1 } },
                                       { { "bbdTime", 0.8f }, { "bbdFb", 0.7f }, { "bbdMode", 1.0f }, { "bbdDepth", 0.4f } }) },
        { "PERCUSION - Karplus y slaps", kit ({ { 0.28f, 0.4f, 0.3f, 0.4f, 1.0f, 0.1f, 0.1f, 0.8f, 0, 1, 2 }, { 0.55f, 0.35f, 0.4f, 0.4f, 0.8f, 0.1f, 0.2f, 0.6f, 2, 0, 2 },
                                                { 0.45f, 0.5f, 0.6f, 0.3f, 0.9f, 0.1f, 0.3f, 0.7f, 2, 0, 2 }, { 0.55f, 0.2f, 0.5f, 0.2f, 0.9f, 0.0f, 0.2f, 0.55f, 1, 1, 1 } }) },
        { "MINIMAL - Clicks", kit ({ { 0.25f, 0.3f, 0.1f, 0.3f, 1.0f, 0.0f, 0.0f, 0.8f, 2, 0, 2 }, { 0.7f, 0.1f, 0.2f, 0.6f, 0.7f, 0.0f, 0.3f, 0.5f, 2, 2, 0 },
                                         { 0.6f, 0.15f, 0.7f, 0.2f, 0.9f, 0.0f, 0.3f, 0.6f, 1, 2, 1 }, { 0.75f, 0.06f, 0.4f, 0.0f, 0.95f, 0.0f, 0.2f, 0.5f, 0, 0, 0 } }) },
    };
}

void ThunderDrum::buildTables()
{
    // 3 tablas x 8 cuadros: seno->sierra, formante vocal, metalica (impares inarmonicas)
    wavetables.assign (24, {});
    for (int t = 0; t < 3; ++t)
        for (int f = 0; f < 8; ++f)
        {
            auto& w = wavetables[(size_t) (t * 8 + f)];
            const float x = f / 7.0f;
            for (int i = 0; i < 2048; ++i)
            {
                const double ph = MathConstants<double>::twoPi * i / 2048.0;
                double s = 0;
                for (int h = 1; h <= 32; ++h)
                {
                    double a = 0;
                    if (t == 0) a = (h == 1 ? 1.0 - x : 0.0) + x * 0.6 / h;
                    else if (t == 1) { const double fc = 3.0 + 9.0 * x; a = std::exp (-std::pow ((h - fc) / 2.0, 2.0)) + (h == 1 ? 0.6 : 0.0); }
                    else a = (h % 2 == 1 ? 1.0 / std::sqrt ((double) h) : 0.0) * (h <= 3 + (int) (28 * x) ? 1.0 : 0.0);
                    s += a * std::sin (ph * h);
                }
                w[(size_t) i] = (float) s;
            }
            float pk = 0;
            for (float v : w) pk = jmax (pk, std::abs (v));
            if (pk > 0) for (auto& v : w) v /= pk;
        }
}

void ThunderDrum::prepare (double rate, int)
{
    sr = rate;
    bbdL.assign ((size_t) (sr * 1.6) + 4, 0.0f);
    bbdR.assign ((size_t) (sr * 1.6) + 4, 0.0f);
    bbdPos = 0;
    for (auto& v : voices) { v.ks.assign ((size_t) (sr / 20.0) + 4, 0.0f); v.ksPos = 0; v.p.fill (NaNf); }
    pending.reserve (512);
    // "muestras" de charles acusticos sintetizadas (cerrado, abierto, ride)
    for (int k = 0; k < 3; ++k)
    {
        const int len = (int) (sr * (k == 0 ? 0.15 : k == 1 ? 0.9 : 1.6));
        auto& s = hatSamples[(size_t) k];
        s.assign ((size_t) len, 0.0f);
        Random r ((int64) (k * 77 + 5));
        const double fr[] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
        double ph[6] {};
        float hp = 0, prev = 0;
        for (int i = 0; i < len; ++i)
        {
            const double t = i / sr;
            float m = 0;
            for (int j = 0; j < 6; ++j) { ph[j] += fr[j] * (k == 2 ? 1.7 : 1.0) / sr; m += (ph[j] - std::floor (ph[j])) < 0.5 ? 1.0f : -1.0f; }
            const float x = m / 6.0f * 0.6f + (r.nextFloat() * 2 - 1) * 0.5f;
            hp = 0.93f * (hp + x - prev); prev = x;
            const double dec = k == 0 ? 0.035 : k == 1 ? 0.3 : 0.7;
            s[(size_t) i] = hp * (float) std::exp (-t / dec) * (k == 2 ? 0.7f : 1.0f);
        }
    }
    allNotesOff();
}

void ThunderDrum::allNotesOff()
{
    for (auto& v : voices) { v.amp = 0; v.active = false; v.s1 = v.s2 = 0; }
    pending.clear();
}

int ThunderDrum::getActiveVoices() const
{
    int c = 0;
    for (auto& v : voices) if (v.active) ++c;
    return c;
}

float ThunderDrum::paramFor (int v, int vp) const { return get (v * numVoiceParams + vp); }

void ThunderDrum::noteOn (int note, int velocity, int)
{
    // Do, Do#, Re, Re# (en cualquier octava) = voces 1-4, como la implementacion MIDI del original
    const int v = ((note % 12) + 12) % 12;
    if (v < numVoices && velocity > 0) triggerVoice (v, velocity / 127.0f);
}

void ThunderDrum::triggerVoice (int v, float vel)
{
    const SpinLock::ScopedLockType sl (patLock);
    pending.push_back ({ v, -1.0, vel, -1 });
}

void ThunderDrum::setStandalonePlay (bool on)
{
    standalone = on;
    if (on) resetRequest = true;
}

void ThunderDrum::setTransport (bool playing, double beat)
{
    hostPlaying = playing;
    hostBeat = beat;
    hostBeatNew = true;
}

ThunderDrum::Pattern ThunderDrum::getPattern() const { const SpinLock::ScopedLockType sl (patLock); return pat; }
void ThunderDrum::setPattern (const Pattern& p) { const SpinLock::ScopedLockType sl (patLock); pat = p; }
void ThunderDrum::editTrack (int v, const std::function<void (Track&)>& f) { const SpinLock::ScopedLockType sl (patLock); f (pat.tracks[(size_t) jlimit (0, 3, v)]); }

void ThunderDrum::recordMove (int v, int vp, float value)
{
    if (! recordMoves.load() || ! running.load()) return;
    const int s = playStep[(size_t) v].load();
    if (s < 0) return;
    editTrack (v, [s, vp, value] (Track& t) { t.steps[(size_t) s].lock[(size_t) vp] = value; });
}

void ThunderDrum::savePatternSlot (int slot) { const SpinLock::ScopedLockType sl (patLock); patterns[(size_t) slot] = pat; patterns[(size_t) slot].used = true; currentPatternSlot = slot; }
bool ThunderDrum::loadPatternSlot (int slot)
{
    const SpinLock::ScopedLockType sl (patLock);
    if (! patterns[(size_t) slot].used) return false;
    pat = patterns[(size_t) slot];
    currentPatternSlot = slot;
    return true;
}
void ThunderDrum::clearPatternSlot (int slot) { const SpinLock::ScopedLockType sl (patLock); patterns[(size_t) slot] = Pattern(); }
bool ThunderDrum::patternSlotUsed (int slot) const { return patterns[(size_t) slot].used; }
void ThunderDrum::saveKitSlot (int slot)
{
    auto& k = kits[(size_t) slot];
    k.clear();
    for (int i = 0; i < numParams(); ++i) k.push_back (get (i));
    currentKitSlot = slot;
}
bool ThunderDrum::loadKitSlot (int slot)
{
    const auto& k = kits[(size_t) slot];
    if (k.empty()) return false;
    for (int i = 0; i < jmin ((int) k.size(), numParams()); ++i) set (i, k[(size_t) i]);
    currentKitSlot = slot;
    return true;
}
void ThunderDrum::clearKitSlot (int slot) { kits[(size_t) slot].clear(); }
bool ThunderDrum::kitSlotUsed (int slot) const { return ! kits[(size_t) slot].empty(); }

// ---------------------------------------------------------------------------
void ThunderDrum::fireStep (int v, int stepIndex, double atBeat)
{
    auto& tr = pat.tracks[(size_t) v];
    const auto& st = tr.steps[(size_t) stepIndex];
    playStep[(size_t) v] = stepIndex;
    if (! st.on || tr.muted) return;
    // ODDS (cada n pasadas) y probabilidad
    const int pass = passCount[(size_t) v];
    if (st.odds >= 1 && st.odds <= 4) { const int n[] = { 2, 3, 4, 8 }; if (pass % n[st.odds - 1] != 0) return; }
    if (st.odds >= 5 && st.odds <= 8) { const int n[] = { 3, 4, 5, 8 }; if (pass % n[st.odds - 5] == n[st.odds - 5] - 1) return; }
    if (st.prob < 100 && rng.nextInt (100) >= st.prob) return;
    // GROOVE: variacion de volumen segun la posicion
    float vel = st.accent ? 1.0f : 0.78f;
    switch (tr.groove)
    {
        case 1: vel *= (stepIndex % 4 == 0) ? 1.0f : (stepIndex % 2 == 0 ? 0.88f : 0.76f); break;           // A: tiempos fuertes
        case 2: vel *= (stepIndex % 4 == 2) ? 1.0f : 0.82f; break;                                           // B: contratiempos
        case 3: vel *= (stepIndex % 8 == 3 || stepIndex % 8 == 6) ? 1.0f : 0.8f; break;                     // C: empujado
        case 4: vel *= 0.75f + 0.25f * rng.nextFloat(); break;                                               // RND
        default: break;
    }
    // RATCHET: repeticiones repartidas dentro del paso
    const double stepBeats = 0.25 / rateFactor[jlimit (0, 7, tr.rate)];
    for (int r = 0; r < jlimit (1, 5, st.ratchet); ++r)
        pending.push_back ({ v, atBeat + r * stepBeats / st.ratchet, vel * (r == 0 ? 1.0f : 0.85f), stepIndex });
}

void ThunderDrum::startVoice (int v, float vel, const std::array<float, numVoiceParams>* locks)
{
    auto& vc = voices[(size_t) v];
    for (int k = 0; k < numVoiceParams; ++k)
    {
        const float lk = locks != nullptr ? (*locks)[(size_t) k] : NaNf;
        vc.p[(size_t) k] = std::isnan (lk) ? NaNf : lk;   // NaN = sigue al mando
    }
    vc.vel = vel;
    vc.amp = 1.0f;
    vc.pitchEnv = 1.0f;
    vc.transient = 1.0f;
    vc.attackEnv = 0.0f;
    vc.slapT = 0.0f;
    vc.sampPos = 0;
    vc.active = true;
    ++vc.trig;
    const int algo = (int) std::round (std::isnan (vc.p[(size_t) VP::algo]) ? paramFor (v, VP::algo) : vc.p[(size_t) VP::algo]);
    if (v == 2 && algo == 2)
    {
        // karplus: excitacion en la linea de retardo
        const float tn = std::isnan (vc.p[(size_t) VP::tune]) ? paramFor (v, VP::tune) : vc.p[(size_t) VP::tune];
        const float edge = std::isnan (vc.p[(size_t) VP::p1]) ? paramFor (v, VP::p1) : vc.p[(size_t) VP::p1];
        const double f = voiceFmin[2] * std::pow (voiceFmax[2] / voiceFmin[2], tn);
        const int len = jlimit (2, (int) vc.ks.size() - 1, (int) (sr / f));
        const int modeK = (int) std::round (std::isnan (vc.p[(size_t) VP::mode]) ? paramFor (v, VP::mode) : vc.p[(size_t) VP::mode]);
        float lp = 0;
        for (int i = 0; i < len; ++i)
        {
            float x = modeK == 1 ? (i < len / 2 ? 1.0f : -1.0f) : rng.nextFloat() * 2.0f - 1.0f;
            lp += (x - lp) * (0.1f + 0.9f * edge);
            vc.ks[(size_t) i] = lp * vel;
        }
        vc.ksPos = 0;
    }
}

float ThunderDrum::voiceSample (int v, float mTune, float mDecay, float mP1, float mP2)
{
    auto& vc = voices[(size_t) v];
    auto pv = [&] (int k) { return std::isnan (vc.p[(size_t) k]) ? paramFor (v, k) : vc.p[(size_t) k]; };
    const int algo = (int) std::round (pv (VP::algo)), mode = (int) std::round (pv (VP::mode));
    const float tuneK = jlimit (0.0f, 1.0f, pv (VP::tune) + mTune);
    const float decayK = jlimit (0.0f, 1.0f, pv (VP::decay) + mDecay);
    const float P1 = jlimit (0.0f, 1.0f, pv (VP::p1) + mP1), P2 = jlimit (0.0f, 1.0f, pv (VP::p2) + mP2);
    const bool drone = decayK >= 0.985f;
    if (! vc.active && ! drone) return 0.0f;
    if (drone && ! vc.active) { vc.active = true; vc.amp = 1.0f; vc.vel = 0.8f; }
    const double f0 = voiceFmin[v] * std::pow ((double) voiceFmax[v] / voiceFmin[v], (double) tuneK);
    const float decSec = 0.01f * std::pow (400.0f, decayK);
    const float decMul = drone ? 1.0f : std::exp (-1.0f / (decSec * (float) sr));
    float out = 0;
    const double inv = 1.0 / sr;
    auto noise = [&] { return rng.nextFloat() * 2.0f - 1.0f; };
    auto pitchEnvStep = [&] (float decayS) { vc.pitchEnv *= std::exp (-1.0f / (jmax (0.002f, decayS) * (float) sr)); };

    if (v <= 1 && algo == 0)
    {
        // FOLD DRUM: seno con envolvente de tono y plegador de onda; transitorio de ruido o de pulso
        pitchEnvStep (0.035f);
        const double f = f0 * (1.0 + P2 * 6.0 * vc.pitchEnv);
        vc.ph += f * inv; vc.ph -= std::floor (vc.ph);
        float x = (float) std::sin (vc.ph * MathConstants<double>::twoPi);
        if (v == 1) x = (float) (2.0 * std::abs (2.0 * vc.ph - 1.0) - 1.0);   // fold drum 2: nucleo triangular, mas aspero
        const float g = 1.0f + P1 * 9.0f * (0.4f + 0.6f * vc.amp);
        x = std::sin (x * g * (v == 1 ? 1.3f : 1.0f));
        if (mode == 1) { x += noise() * vc.transient * 0.8f; vc.transient *= 0.996f; }
        else if (mode == 2) { x += (vc.transient > 0.3f ? 1.0f : 0.0f) * vc.transient; vc.transient *= 0.97f; }
        out = x;
    }
    else if (v <= 1 && algo == 1)
    {
        // WAVETABLE DRUM: "surf" recorre los cuadros de la tabla
        pitchEnvStep (0.03f);
        const double f = f0 * (1.0 + P2 * 5.0 * vc.pitchEnv);
        vc.ph += f * inv; vc.ph -= std::floor (vc.ph);
        const float pos = jlimit (0.0f, 6.999f, P1 * 7.0f);
        const int fr = (int) pos;
        const float k = pos - fr;
        const auto& a = wavetables[(size_t) (mode * 8 + fr)];
        const auto& b = wavetables[(size_t) (mode * 8 + fr + 1)];
        const int idx = (int) (vc.ph * 2048) & 2047;
        out = a[(size_t) idx] + (b[(size_t) idx] - a[(size_t) idx]) * k;
    }
    else if (v == 0 && algo == 2)
    {
        // SIMPLE DRUM: forma de onda 1/2/3 con envolvente de tono (decay = PARAM 1, cantidad = PARAM 2)
        pitchEnvStep (0.004f + P1 * 0.3f);
        const double f = f0 * (1.0 + P2 * 6.0 * vc.pitchEnv);
        vc.ph += f * inv; vc.ph -= std::floor (vc.ph);
        const float s = (float) std::sin (vc.ph * MathConstants<double>::twoPi);
        out = mode == 0 ? s : mode == 1 ? (float) (2.0 * std::abs (2.0 * vc.ph - 1.0) - 1.0) : std::tanh (s * 4.0f);
    }
    else if (v == 1 && algo == 2)
    {
        // COMPLEX DRUM: FM con oscilador modulador (PARAM 1) y envolvente de tono
        pitchEnvStep (0.04f);
        const double f = f0 * (1.0 + P2 * 5.0 * vc.pitchEnv);
        vc.ph2 += f * (0.5 + P1 * 7.5) * inv; vc.ph2 -= std::floor (vc.ph2);
        const float m = (float) std::sin (vc.ph2 * MathConstants<double>::twoPi) * (1.0f + 4.0f * vc.amp);
        vc.ph += f * inv; vc.ph -= std::floor (vc.ph);
        const double ph = vc.ph + m / MathConstants<float>::twoPi;
        const float s = (float) std::sin (ph * MathConstants<double>::twoPi);
        out = mode == 0 ? s : mode == 1 ? (float) (2.0 * std::abs (2.0 * (ph - std::floor (ph)) - 1.0) - 1.0) : std::tanh (s * 3.0f);
    }
    else if (v == 2 && algo == 0)
    {
        // RESONANT DRUMS: resonadores excitados + ruido con tono y decay propios
        const float exc = vc.transient > 0.99f ? 1.0f : 0.0f;
        vc.transient *= 0.5f;
        auto reson = [&] (float in, double f, float q, float& a, float& b) {
            const float w = (float) (2.0 * std::sin (MathConstants<double>::pi * jmin (f, sr * 0.45) / sr));
            a += w * b; b -= w * (a + q * b); b += in;
            return a;
        };
        const double fA = mode == 1 ? f0 * 0.5 : f0, fB = fA * (mode == 1 ? 1.5 : 1.62);
        const float tone = reson (exc, fA, 0.02f, vc.res1a, vc.res1b) * 0.08f + reson (exc, fB, 0.03f, vc.res2a, vc.res2b) * 0.05f;
        // ruido filtrado (tono = PARAM 1) con caida propia (PARAM 2)
        const float nz = noise();
        const float cf = 0.05f + P1 * 0.9f;
        vc.held += (nz - vc.held) * cf;
        vc.slapT += 1.0f / (float) sr;
        const float nenv = std::exp (-vc.slapT / (0.01f + P2 * 0.4f));
        const float nmix = mode == 0 ? 0.8f : mode == 1 ? 0.15f : 0.5f;
        out = tone * (1.0f - nmix * 0.5f) + (cf > 0.5f ? nz - vc.held : vc.held) * nenv * nmix * 1.5f;
    }
    else if (v == 2 && algo == 1)
    {
        // SLAP: rafagas de ruido (palmada / bofetada / chasquido) con reverb corta y crunch
        vc.slapT += 1.0f / (float) sr;
        const float t = vc.slapT;
        float e = 0;
        if (mode == 0) { for (float b : { 0.0f, 0.009f, 0.018f, 0.03f }) if (t >= b) e = jmax (e, std::exp (-(t - b) / 0.006f)); }
        else if (mode == 1) e = std::exp (-t / 0.012f);
        else e = std::exp (-t / 0.004f);
        const float nz = noise();
        vc.held += (nz - vc.held) * (float) (MathConstants<double>::twoPi * jmin (12000.0, f0 * 4.0) / sr);
        float x = (nz - vc.held * 0.6f) * e;
        // reverb corta: realimentacion difusa
        vc.verb = vc.verb * (0.9f + P1 * 0.095f) + x * 0.1f;
        x += vc.verb * P1 * 2.0f;
        // crunch: reduccion de muestras y bits
        if (P2 > 0.02f)
        {
            vc.crushPh += 1.0f - P2 * 0.95f;
            if (vc.crushPh >= 1.0f) { vc.crushPh -= 1.0f; vc.crush = x; }
            const float q = std::pow (2.0f, 12.0f - P2 * 9.0f);
            x = std::round (vc.crush * q) / q;
        }
        out = x * 2.0f;
        vc.amp = jmax (vc.amp, 0.0f);
    }
    else if (v == 2 && algo == 2)
    {
        // KARPLUS: cuerda pulsada; EDGE = brillo de la excitacion, TWANG = caida de tono inicial
        const double f = f0 * (1.0 + P2 * 0.5 * vc.pitchEnv);
        pitchEnvStep (0.05f);
        const int len = jlimit (2, (int) vc.ks.size() - 1, (int) (sr / f));
        const int rd = (vc.ksPos + 1) % len;
        const float y = 0.5f * (vc.ks[(size_t) vc.ksPos] + vc.ks[(size_t) rd]);
        const float fb = drone ? 0.9995f : 0.985f + 0.0149f * decayK;
        vc.ks[(size_t) vc.ksPos] = (mode == 2 ? y + noise() * 0.002f : y) * fb;
        vc.ksPos = rd;
        out = y * 1.6f;
        vc.amp = 1.0f;   // la caida la hace la cuerda
    }
    else if (v == 3 && algo == 0)
    {
        // NOISE HAT: blanco / metalico / pila de pulsos; ataque (PARAM 2) y envolvente al filtro (PARAM 1)
        float src;
        if (mode == 0) src = noise();
        else if (mode == 1)
        {
            const double fr[] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
            src = 0;
            for (int j = 0; j < 6; ++j) { vc.mph[(size_t) j] += fr[j] * (f0 / 200.0) * inv; src += (vc.mph[(size_t) j] - std::floor (vc.mph[(size_t) j])) < 0.5 ? 1.0f : -1.0f; }
            src /= 6.0f;
        }
        else
        {
            src = 0;
            for (int j = 0; j < 6; ++j) { vc.mph[(size_t) j] += f0 * (1.0 + j * 0.37) * inv * 3.0; src += (vc.mph[(size_t) j] - std::floor (vc.mph[(size_t) j])) < 0.3 ? 1.0f : 0.0f; }
            src = src / 3.0f - 1.0f;
        }
        vc.attackEnv = jmin (1.0f, vc.attackEnv + 1.0f / (float) (sr * (0.0005 + P2 * 0.05)));
        vc.held = 0.6f * vc.held + 0.4f * src;
        out = (src - vc.held * (0.3f + 0.7f * P1 * vc.amp)) * vc.attackEnv * 1.5f;
    }
    else if (v == 3 && algo == 1)
    {
        vc.attackEnv = jmin (1.0f, vc.attackEnv + 1.0f / (float) (sr * (0.0005 + P2 * 0.05)));
        if (mode == 0)
        {
            // ruido digital (PCM): TUNE = frecuencia, PARAM 1 = timbre (longitud del registro)
            vc.holdPh += f0 * 8.0 * inv;
            if (vc.holdPh >= 1.0)
            {
                vc.holdPh -= std::floor (vc.holdPh);
                const int bits = 4 + (int) (P1 * 11);
                const juce::uint32 bit = ((vc.lfsr >> 0) ^ (vc.lfsr >> 2) ^ (vc.lfsr >> 3) ^ (vc.lfsr >> 5)) & 1u;
                vc.lfsr = ((vc.lfsr >> 1) | (bit << 15)) & ((1u << bits) - 1u);
                if (vc.lfsr == 0) vc.lfsr = 1;
                vc.held = (vc.lfsr & 1u) ? 1.0f : -1.0f;
            }
            out = vc.held * vc.attackEnv;
        }
        else
        {
            // ruido / tono: mezcla con PARAM 2 (modo 3: tono metalico)
            vc.ph += f0 * (mode == 2 ? 2.3 : 1.0) * inv; vc.ph -= std::floor (vc.ph);
            const float tone = mode == 2 ? ((vc.ph < 0.5 ? 1.0f : -1.0f) * 0.5f + (float) std::sin (vc.ph * 7.13 * MathConstants<double>::twoPi) * 0.5f)
                                         : (float) std::sin (vc.ph * MathConstants<double>::twoPi);
            out = (tone * (1.0f - P2) + noise() * P2) * (0.5f + 0.5f * P1 * vc.amp);
        }
    }
    else
    {
        // ACOUSTIC HATS: cerrado / abierto / ride (sintetizados), SAMPLE RATE = PARAM 1, ataque = PARAM 2
        const auto& smp = hatSamples[(size_t) jlimit (0, 2, mode)];
        vc.holdPh += (0.15 + P1 * 0.85) * (0.6 + tuneK * 0.8);
        while (vc.holdPh >= 1.0 && vc.sampPos < (int) smp.size()) { vc.holdPh -= 1.0; vc.held = smp[(size_t) vc.sampPos++]; }
        vc.attackEnv = jmin (1.0f, vc.attackEnv + 1.0f / (float) (sr * (0.0005 + P2 * 0.05)));
        out = vc.sampPos < (int) smp.size() ? vc.held * vc.attackEnv * 1.4f : 0.0f;
    }
    out *= vc.amp * vc.vel;
    if (! (v == 2 && algo == 2)) vc.amp *= decMul;
    else if (! drone) { vc.amp = 1.0f; }
    if (! drone && vc.amp < 1.0e-4f && ! (v == 2 && algo == 2)) vc.active = false;
    return out;
}

void ThunderDrum::render (AudioBuffer<float>& out, int start, int n)
{
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (jmin (1, out.getNumChannels() - 1)) + start;
    // transporte: sigue al DAW o corre solo (PLAY/STOP propio)
    const bool want = hostPlaying.load() || standalone.load();
    if (want && ! running.load())
    {
        running = true;
        beatPos = hostPlaying.load() ? hostBeat : 0.0;
        resetRequest = true;
    }
    else if (! want && running.load())
    {
        running = false;
        for (auto& p : playStep) p = -1;
    }
    if (running.load() && hostPlaying.load() && hostBeatNew)
    {
        hostBeatNew = false;
        if (std::abs (hostBeat - beatPos) > 0.06) { beatPos = hostBeat; resetRequest = true; }   // salto de posicion (bucle)
    }
    const double beatInc = bpm / 60.0 / sr;
    if (resetRequest.exchange (false))
    {
        for (int v = 0; v < numVoices; ++v)
        {
            const double f = rateFactor[jlimit (0, 7, pat.tracks[(size_t) v].rate)] * 4.0;
            trackPhase[(size_t) v] = beatPos * f;
            trackStep[(size_t) v] = (int) std::ceil (trackPhase[(size_t) v] - 1.0e-9);
            passCount[(size_t) v] = 0;
            ppDir[(size_t) v] = 1;
        }
    }
    // parametros globales
    const float volume = get ("volume"), mSend = get ("masterSend");
    const float thr = Decibels::decibelsToGain (-30.0f * get ("compThr")), amt = get ("compAmt");
    const bool longMode = get ("bbdMode") > 0.5f, vintage = get ("bbdColour") > 0.5f;
    const float tKnob = get ("bbdTime");
    const float timeSec = longMode ? 0.1f + 1.3f * tKnob * tKnob : 0.015f + 0.3f * tKnob;
    const float fb = get ("bbdFb") * 1.05f;
    const float bbdLfoHz = 0.05f + 8.0f * get ("bbdLfo") * get ("bbdLfo"), bbdDepth = get ("bbdDepth");
    const float modLvl = get ("modLvl");
    const int modWave = (int) get ("modWave");
    const bool modSync = get ("modSync") > 0.5f;
    const float mr = get ("modRate");
    const double modHz = modSync ? bpm / 60.0 * std::pow (2.0, std::round ((mr - 0.5f) * 6.0f)) : 0.1 * std::pow (200.0, (double) mr);
    const SpinLock::ScopedTryLockType sl (patLock);
    const bool canSeq = sl.isLocked();
    std::array<std::array<float, 8>, numVoices> depth {};
    if (canSeq) for (int v = 0; v < numVoices; ++v) depth[(size_t) v] = pat.tracks[(size_t) v].modDepth;
    std::array<float, numVoices> vpk {};
    for (int i = 0; i < n; ++i)
    {
        // ---- secuenciador (a la muestra)
        if (canSeq && running.load())
        {
            beatPos += beatInc;
            for (int v = 0; v < numVoices; ++v)
            {
                auto& tr = pat.tracks[(size_t) v];
                const double f = rateFactor[jlimit (0, 7, tr.rate)] * 4.0;
                trackPhase[(size_t) v] += beatInc * f;
                const int s = trackStep[(size_t) v];
                const double swingOff = (s % 2 == 1) ? tr.shuffle / 15.0 * 0.5 : 0.0;
                if (trackPhase[(size_t) v] >= s + swingOff)
                {
                    const int last = jlimit (1, numSteps, tr.last);
                    int idx;
                    switch (tr.playMode)
                    {
                        case 1: idx = last - 1 - (s % last); break;
                        case 2: { const int period = jmax (1, 2 * (last - 1)); const int q = s % period; idx = q < last ? q : period - q; break; }
                        case 3: idx = rng.nextInt (last); break;
                        default: idx = s % last; break;
                    }
                    if (s % last == 0 && s > 0) ++passCount[(size_t) v];
                    fireStep (v, idx, beatPos);
                    ++trackStep[(size_t) v];
                }
                // FILL: la voz se repite mientras se mantiene su tecla
                if (const int fd = fill[(size_t) v].load(); fd > 0)
                {
                    fillPhase[(size_t) v] += beatInc * 4.0 * fd;
                    if (fillPhase[(size_t) v] >= 1.0) { fillPhase[(size_t) v] -= 1.0; pending.push_back ({ v, -1.0, 0.8f, -1 }); }
                }
            }
        }
        if (canSeq && ! pending.empty())
            for (size_t k = 0; k < pending.size();)
            {
                if (pending[k].atBeat < 0 || pending[k].atBeat <= beatPos)
                {
                    const auto pd = pending[k];
                    const std::array<float, numVoiceParams>* locks = pd.stepIndex >= 0 ? &pat.tracks[(size_t) pd.voice].steps[(size_t) pd.stepIndex].lock : nullptr;
                    startVoice (pd.voice, pd.vel, locks);
                    pending.erase (pending.begin() + (long) k);
                }
                else ++k;
            }
        // ---- LFO de modulacion (7 formas)
        if ((i & 15) == 0)
        {
            const double prev = lfoPh;
            lfoPh += modHz * 16.0 / sr;
            if (lfoPh >= 1.0) lfoPh -= std::floor (lfoPh);
            float o;
            switch (modWave)
            {
                case 1: o = (float) (lfoPh * 2.0 - 1.0); break;                                        // rampa
                case 2: o = (float) (lfoPh < 0.5 ? lfoPh * 4.0 - 1.0 : 3.0 - lfoPh * 4.0); break;      // triangulo
                case 3: o = lfoPh < 0.5 ? 1.0f : -1.0f; break;                                         // pulso
                case 4: o = (float) (std::exp (-(std::fmod (lfoPh * 2.0, 1.0)) * 4.0) * 2.0 - 1.0); break;   // doble caida
                case 5: o = (float) (1.0 - lfoPh * 2.0); break;                                        // sierra
                case 6: if (lfoPh < prev) lfoHold = rng.nextFloat() * 2.0f - 1.0f; o = lfoHold; break; // aleatorio
                default: o = (float) std::sin (lfoPh * MathConstants<double>::twoPi); break;
            }
            lfoOut = o;
        }
        const float lfo = lfoOut.load() * modLvl;
        // ---- voces
        float dryL = 0, dryR = 0, send = 0;
        for (int v = 0; v < numVoices; ++v)
        {
            const auto& d = depth[(size_t) v];
            auto& vc = voices[(size_t) v];
            auto pv = [&] (int k) { return std::isnan (vc.p[(size_t) k]) ? paramFor (v, k) : vc.p[(size_t) k]; };
            float x = voiceSample (v, lfo * d[0] * 0.5f, lfo * d[1] * 0.5f, lfo * d[2] * 0.5f, lfo * d[3] * 0.5f);
            if (x == 0.0f && ! vc.active) continue;
            // filtro HP/BP/LP (con su respuesta de mando: LP abierto a la derecha, HP abierto a la izquierda)
            const float ck = jlimit (0.0f, 1.0f, pv (VP::cutoff) + lfo * d[4] * 0.5f);
            const int fm = (int) std::round (pv (VP::vcf));
            const float fc = 20.0f * std::pow (1000.0f, ck);
            const float g = std::tan (MathConstants<float>::pi * jmin (fc, (float) sr * 0.45f) / (float) sr);
            const float kq = 1.4f;
            const float a1 = 1.0f / (1.0f + g * (g + kq)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - vc.s2, v1 = a1 * vc.s1 + a2 * v3, v2 = vc.s2 + a2 * vc.s1 + a3 * v3;
            vc.s1 = 2 * v1 - vc.s1; vc.s2 = 2 * v2 - vc.s2;
            x = fm == 0 ? x - kq * v1 - v2 : fm == 1 ? v1 * kq : v2;
            // overdrive analogico (seco/mojado)
            const float dr = jlimit (0.0f, 1.0f, pv (VP::drive) + lfo * d[5] * 0.5f);
            if (dr > 0.0f) x = x * (1.0f - dr) + fastTanh (x * (1.0f + dr * 12.0f)) * 0.7f * dr;
            const float lvl = jlimit (0.0f, 1.0f, pv (VP::level) + lfo * d[7] * 0.5f);
            const float fx = jlimit (0.0f, 1.0f, pv (VP::fxSend) + lfo * d[6] * 0.5f);
            x *= lvl;
            vpk[(size_t) v] = jmax (vpk[(size_t) v], std::abs (x));
            dryL += x; dryR += x;
            send += x * fx;
        }
        // ---- BBD (delay de cubeta emulado)
        bbdTimeSmooth += (timeSec - bbdTimeSmooth) * 0.0005f;
        bbdLfo += bbdLfoHz / sr;
        if (bbdLfo >= 1.0) bbdLfo -= 1.0;
        const float dSamples = jlimit (2.0f, (float) bbdL.size() - 3.0f,
                                       (float) (bbdTimeSmooth * sr * (1.0 + bbdDepth * 0.08 * std::sin (bbdLfo * MathConstants<double>::twoPi))));
        auto readAt = [&] (std::vector<float>& buf) {
            double rp = bbdPos - dSamples;
            while (rp < 0) rp += (double) buf.size();
            const int i0 = (int) rp, i1 = (i0 + 1) % (int) buf.size();
            const float fr = (float) (rp - i0);
            return buf[(size_t) i0] + (buf[(size_t) i1] - buf[(size_t) i0]) * fr;
        };
        float wl = readAt (bbdL), wr = readAt (bbdR);
        // color: los BBD pierden agudos (vintage: mas oscuro, saturado y con ruido)
        const float lpK = vintage ? 0.18f : 0.45f;
        bbdLp += (wl - bbdLp) * lpK; bbdLpR += (wr - bbdLpR) * lpK;
        wl = bbdLp; wr = bbdLpR;
        if (vintage) { wl = fastTanh (wl * 1.3f) + (rng.nextFloat() - 0.5f) * 0.0015f; wr = fastTanh (wr * 1.3f) + (rng.nextFloat() - 0.5f) * 0.0015f; }
        bbdL[(size_t) bbdPos] = fastTanh (send + wr * fb);   // ping-pong suave
        bbdR[(size_t) bbdPos] = fastTanh (send * 0.7f + wl * fb);
        if (++bbdPos >= (int) bbdL.size()) bbdPos = 0;
        float l = dryL + wl * mSend * 1.2f, r = dryR + wr * mSend * 1.2f;
        // ---- compresor de la suma
        const float lvl = jmax (std::abs (l), std::abs (r));
        compEnv = lvl > compEnv ? compEnv + (lvl - compEnv) * 0.01f : compEnv * 0.9995f;
        float gr = 1.0f;
        if (compEnv > thr && amt > 0) { const float over = compEnv / thr; gr = std::pow (over, -amt * 0.8f); }
        const float makeup = 1.0f + amt * 0.8f;
        L[i] += fastTanh (l * gr * makeup * volume * 0.8f);
        R[i] += fastTanh (r * gr * makeup * volume * 0.8f);
    }
    for (int v = 0; v < numVoices; ++v) meters[(size_t) v] = jmax (vpk[(size_t) v], meters[(size_t) v].load() * 0.85f);
}

// ---------------------------------------------------------------------------
String ThunderDrum::getExtraState() const
{
    XmlElement root ("THUNDER");
    auto writePat = [] (XmlElement& x, const Pattern& p) {
        for (int v = 0; v < numVoices; ++v)
        {
            const auto& t = p.tracks[(size_t) v];
            auto* tx = x.createNewChildElement ("T");
            tx->setAttribute ("last", t.last); tx->setAttribute ("rate", t.rate); tx->setAttribute ("groove", t.groove);
            tx->setAttribute ("play", t.playMode); tx->setAttribute ("shuffle", t.shuffle); tx->setAttribute ("muted", t.muted);
            String md;
            for (float d : t.modDepth) md << String (d, 2) << " ";
            tx->setAttribute ("mod", md.trim());
            for (int s = 0; s < numSteps; ++s)
            {
                const auto& st = t.steps[(size_t) s];
                bool anyLock = false;
                for (float lk : st.lock) anyLock = anyLock || ! std::isnan (lk);
                if (! st.on && ! anyLock && st.ratchet == 1 && st.odds == 0 && st.prob == 100) continue;
                auto* sx = tx->createNewChildElement ("S");
                sx->setAttribute ("i", s); sx->setAttribute ("on", st.on); sx->setAttribute ("acc", st.accent);
                if (st.ratchet != 1) sx->setAttribute ("rat", st.ratchet);
                if (st.odds != 0) sx->setAttribute ("odds", st.odds);
                if (st.prob != 100) sx->setAttribute ("prob", st.prob);
                if (anyLock)
                {
                    String lk;
                    for (float f : st.lock) lk << (std::isnan (f) ? String ("-") : String (f, 4)) << " ";
                    sx->setAttribute ("lock", lk.trim());
                }
            }
        }
    };
    {
        const SpinLock::ScopedLockType sl (patLock);
        writePat (*root.createNewChildElement ("CUR"), pat);
        for (int i = 0; i < numSlots; ++i)
            if (patterns[(size_t) i].used) { auto* x = root.createNewChildElement ("PAT"); x->setAttribute ("slot", i); writePat (*x, patterns[(size_t) i]); }
    }
    for (int i = 0; i < numSlots; ++i)
        if (! kits[(size_t) i].empty())
        {
            auto* x = root.createNewChildElement ("KIT");
            x->setAttribute ("slot", i);
            String vs;
            for (float f : kits[(size_t) i]) vs << String (f, 4) << " ";
            x->setAttribute ("v", vs.trim());
        }
    return root.toString (XmlElement::TextFormat().singleLine().withoutHeader());
}

void ThunderDrum::setExtraState (const String& s)
{
    auto root = parseXML (s);
    if (root == nullptr) return;
    auto readPat = [] (const XmlElement& x, Pattern& p) {
        p = Pattern();
        int v = 0;
        for (auto* tx : x.getChildWithTagNameIterator ("T"))
        {
            if (v >= numVoices) break;
            auto& t = p.tracks[(size_t) v++];
            t.last = tx->getIntAttribute ("last", 16); t.rate = tx->getIntAttribute ("rate", 4); t.groove = tx->getIntAttribute ("groove");
            t.playMode = tx->getIntAttribute ("play"); t.shuffle = tx->getIntAttribute ("shuffle"); t.muted = tx->getBoolAttribute ("muted");
            const auto md = StringArray::fromTokens (tx->getStringAttribute ("mod"), " ", "");
            for (int k = 0; k < jmin (8, md.size()); ++k) t.modDepth[(size_t) k] = md[k].getFloatValue();
            for (auto* sx : tx->getChildWithTagNameIterator ("S"))
            {
                auto& st = t.steps[(size_t) jlimit (0, numSteps - 1, sx->getIntAttribute ("i"))];
                st.on = sx->getBoolAttribute ("on"); st.accent = sx->getBoolAttribute ("acc");
                st.ratchet = sx->getIntAttribute ("rat", 1); st.odds = sx->getIntAttribute ("odds"); st.prob = sx->getIntAttribute ("prob", 100);
                const auto lk = StringArray::fromTokens (sx->getStringAttribute ("lock"), " ", "");
                for (int k = 0; k < jmin (numVoiceParams, lk.size()); ++k) st.lock[(size_t) k] = lk[k] == "-" ? NaNf : lk[k].getFloatValue();
            }
        }
        p.used = true;
    };
    const SpinLock::ScopedLockType sl (patLock);
    if (auto* c = root->getChildByName ("CUR")) readPat (*c, pat);
    for (auto* x : root->getChildWithTagNameIterator ("PAT")) readPat (*x, patterns[(size_t) jlimit (0, numSlots - 1, x->getIntAttribute ("slot"))]);
    for (auto* x : root->getChildWithTagNameIterator ("KIT"))
    {
        auto& k = kits[(size_t) jlimit (0, numSlots - 1, x->getIntAttribute ("slot"))];
        k.clear();
        for (auto& t : StringArray::fromTokens (x->getStringAttribute ("v"), " ", "")) k.push_back (t.getFloatValue());
    }
}
}
