// Banco propio del XS-50: 64 patches disenados para este sintetizador (no son los de fabrica del D-50;
// esos u otros se cargan desde un archivo .syx).
#include "D50Synth.h"

#include <string>

namespace xs50
{
namespace
{
    struct Env5 { int t1, t2, t3, t4, t5, l1, l2, l3, sus; };

    void initPartial (Patch& p, int b)
    {
        auto s = [&] (int off, int v) { p.at (b, off) = (uint8_t) v; };
        s (pp::coarse, 36); s (pp::fine, 50); s (pp::pitchKF, 11); s (pp::lfoMode, 1); s (pp::penvMode, 0); s (pp::bendMode, 2);
        s (pp::waveform, 1); s (pp::pcmWave, 0); s (pp::pw, 0); s (pp::pwVelo, 7); s (pp::pwLfoSel, 0); s (pp::pwLfoDepth, 0); s (pp::pwAfter, 7);
        s (pp::tvfFreq, 60); s (pp::tvfReso, 0); s (pp::tvfKF, 9); s (pp::tvfBiasPoint, 64); s (pp::tvfBiasLevel, 7);
        s (pp::tvfEnvDepth, 40); s (pp::tvfEnvVelo, 30); s (pp::tvfEnvDepthKF, 0); s (pp::tvfEnvTimeKF, 1);
        s (pp::tvfT1, 10); s (pp::tvfT2, 40); s (pp::tvfT3, 50); s (pp::tvfT4, 60); s (pp::tvfT5, 50);
        s (pp::tvfL1, 100); s (pp::tvfL2, 70); s (pp::tvfL3, 50); s (pp::tvfSus, 40); s (pp::tvfEnd, 0);
        s (pp::tvfLfoSel, 0); s (pp::tvfLfoDepth, 0); s (pp::tvfAfter, 7);
        s (pp::tvaLevel, 100); s (pp::tvaVelo, 70); s (pp::tvaBiasPoint, 64); s (pp::tvaBiasLevel, 12);
        s (pp::tvaT1, 2); s (pp::tvaT2, 40); s (pp::tvaT3, 50); s (pp::tvaT4, 60); s (pp::tvaT5, 50);
        s (pp::tvaL1, 100); s (pp::tvaL2, 90); s (pp::tvaL3, 85); s (pp::tvaSus, 80); s (pp::tvaEnd, 0);
        s (pp::tvaVeloFollow, 1); s (pp::tvaTimeKF, 1); s (pp::tvaLfoSel, 0); s (pp::tvaLfoDepth, 0); s (pp::tvaAfter, 7);
    }
    void initCommon (Patch& p, int b)
    {
        auto s = [&] (int off, int v) { p.at (b, off) = (uint8_t) v; };
        s (tc::structure, 0); s (tc::penvVelo, 0); s (tc::penvTimeKF, 0);
        s (tc::penvT1, 0); s (tc::penvT2, 0); s (tc::penvT3, 0); s (tc::penvT4, 0);
        s (tc::penvL0, 50); s (tc::penvL1, 50); s (tc::penvL2, 50); s (tc::penvSus, 50); s (tc::penvEnd, 50);
        s (tc::pitchLfoDepth, 0); s (tc::leverMod, 25); s (tc::afterMod, 10);
        s (tc::lfo1Wave, 0); s (tc::lfo1Rate, 62); s (tc::lfo1Delay, 45); s (tc::lfo1Sync, 0);
        s (tc::lfo2Wave, 0); s (tc::lfo2Rate, 40); s (tc::lfo2Delay, 0); s (tc::lfo2Sync, 0);
        s (tc::lfo3Wave, 0); s (tc::lfo3Rate, 70); s (tc::lfo3Delay, 0); s (tc::lfo3Sync, 0);
        s (tc::eqLowFreq, 5); s (tc::eqLowGain, 12); s (tc::eqHighFreq, 14); s (tc::eqHighQ, 3); s (tc::eqHighGain, 12);
        s (tc::chorusType, 0); s (tc::chorusRate, 40); s (tc::chorusDepth, 50); s (tc::chorusBalance, 0);
        s (tc::partialMute, 3); s (tc::partialBalance, 50);
    }
    Patch initPatch (const std::string& name)
    {
        Patch p;
        for (int b : { UP1, UP2, LP1, LP2 }) initPartial (p, b);
        initCommon (p, UCOM);
        initCommon (p, LCOM);
        auto s = [&] (int off, int v) { p.at (PATCH, off) = (uint8_t) v; };
        s (pc::keyMode, 0); s (pc::splitPoint, 24); s (pc::portaMode, 2); s (pc::holdMode, 2);
        s (pc::uKeyShift, 24); s (pc::lKeyShift, 24); s (pc::uFine, 50); s (pc::lFine, 50);
        s (pc::benderRange, 2); s (pc::afterBend, 12); s (pc::portaTime, 30); s (pc::outputMode, 0);
        s (pc::reverbType, 1); s (pc::reverbBalance, 30); s (pc::totalVolume, 80); s (pc::toneBalance, 50);
        s (pc::chaseMode, 0); s (pc::chaseLevel, 70); s (pc::chaseTime, 40);
        p.setName (name);
        p.setToneName (true, name.substr (0, 10));
        p.setToneName (false, name.substr (0, 10));
        return p;
    }
    void tva (Patch& p, int b, Env5 e, int end = 0)
    {
        p.at (b, pp::tvaT1) = (uint8_t) e.t1; p.at (b, pp::tvaT2) = (uint8_t) e.t2; p.at (b, pp::tvaT3) = (uint8_t) e.t3;
        p.at (b, pp::tvaT4) = (uint8_t) e.t4; p.at (b, pp::tvaT5) = (uint8_t) e.t5;
        p.at (b, pp::tvaL1) = (uint8_t) e.l1; p.at (b, pp::tvaL2) = (uint8_t) e.l2; p.at (b, pp::tvaL3) = (uint8_t) e.l3;
        p.at (b, pp::tvaSus) = (uint8_t) e.sus; p.at (b, pp::tvaEnd) = (uint8_t) end;
    }
    void tvf (Patch& p, int b, int freq, int reso, int depth, Env5 e)
    {
        p.at (b, pp::tvfFreq) = (uint8_t) freq; p.at (b, pp::tvfReso) = (uint8_t) reso; p.at (b, pp::tvfEnvDepth) = (uint8_t) depth;
        p.at (b, pp::tvfT1) = (uint8_t) e.t1; p.at (b, pp::tvfT2) = (uint8_t) e.t2; p.at (b, pp::tvfT3) = (uint8_t) e.t3;
        p.at (b, pp::tvfT4) = (uint8_t) e.t4; p.at (b, pp::tvfT5) = (uint8_t) e.t5;
        p.at (b, pp::tvfL1) = (uint8_t) e.l1; p.at (b, pp::tvfL2) = (uint8_t) e.l2; p.at (b, pp::tvfL3) = (uint8_t) e.l3;
        p.at (b, pp::tvfSus) = (uint8_t) e.sus;
    }
    void pcm (Patch& p, int b, int wave1based, int coarse = 36, int fine = 50)
    {
        p.at (b, pp::pcmWave) = (uint8_t) (wave1based - 1);
        p.at (b, pp::coarse) = (uint8_t) coarse;
        p.at (b, pp::fine) = (uint8_t) fine;
    }
    void synth (Patch& p, int b, bool saw, int pw = 0, int coarse = 36, int fine = 50)
    {
        p.at (b, pp::waveform) = saw ? 1 : 0;
        p.at (b, pp::pw) = (uint8_t) pw;
        p.at (b, pp::coarse) = (uint8_t) coarse;
        p.at (b, pp::fine) = (uint8_t) fine;
    }
    void structure (Patch& p, int com, int st1based) { p.at (com, tc::structure) = (uint8_t) (st1based - 1); }
    void chorus (Patch& p, int com, int type1, int rate, int depth, int bal)
    {
        p.at (com, tc::chorusType) = (uint8_t) (type1 - 1); p.at (com, tc::chorusRate) = (uint8_t) rate;
        p.at (com, tc::chorusDepth) = (uint8_t) depth; p.at (com, tc::chorusBalance) = (uint8_t) bal;
    }
    void reverb (Patch& p, int type1, int bal) { p.at (PATCH, pc::reverbType) = (uint8_t) (type1 - 1); p.at (PATCH, pc::reverbBalance) = (uint8_t) bal; }
    void penv (Patch& p, int com, int l0, int t1, int l1, int t2, int sus)
    {
        p.at (com, tc::penvL0) = (uint8_t) (50 + l0); p.at (com, tc::penvT1) = (uint8_t) t1; p.at (com, tc::penvL1) = (uint8_t) (50 + l1);
        p.at (com, tc::penvT2) = (uint8_t) t2; p.at (com, tc::penvL2) = (uint8_t) (50 + sus); p.at (com, tc::penvSus) = (uint8_t) (50 + sus);
    }

    // ---- recetas
    Patch padSpectrum (const std::string& n, int spect, int cutoff, int chorusType)
    {
        auto p = initPatch (n);
        structure (p, UCOM, 3);
        pcm (p, UP1, spect);
        tva (p, UP1, { 60, 50, 60, 70, 65, 80, 90, 85, 80 });
        synth (p, UP2, true, 0, 36, 56);
        tvf (p, UP2, cutoff, 6, 30, { 70, 70, 80, 60, 70, 100, 80, 60, 50 });
        tva (p, UP2, { 55, 60, 60, 60, 68, 90, 85, 80, 78 });
        p.at (UCOM, tc::pitchLfoDepth) = 6;
        chorus (p, UCOM, chorusType, 30, 60, 60);
        reverb (p, 3, 45);
        return p;
    }
    Patch digitalBell (const std::string& n, int wave, int ringPartner)
    {
        auto p = initPatch (n);
        structure (p, UCOM, 4);
        pcm (p, UP1, wave, 48);
        tva (p, UP1, { 0, 40, 60, 75, 60, 100, 70, 40, 0 });
        synth (p, UP2, false, 0, ringPartner);
        tvf (p, UP2, 85, 0, 0, { 0, 0, 0, 0, 0, 100, 100, 100, 100 });
        tva (p, UP2, { 0, 50, 70, 80, 70, 100, 60, 30, 10 });
        p.at (UCOM, tc::partialBalance) = 60;
        chorus (p, UCOM, 2, 35, 40, 40);
        reverb (p, 3, 50);
        return p;
    }
    Patch pianoLA (const std::string& n, int pianoWave, int brightness)
    {
        auto p = initPatch (n);
        structure (p, UCOM, 3);
        pcm (p, UP1, pianoWave);
        tva (p, UP1, { 0, 30, 60, 70, 40, 100, 60, 30, 0 });
        synth (p, UP2, false, 30);
        tvf (p, UP2, brightness, 2, 50, { 0, 40, 70, 80, 40, 100, 60, 40, 30 });
        tva (p, UP2, { 2, 50, 75, 85, 45, 90, 60, 40, 0 });
        p.at (UP2, pp::tvaVelo) = 85;
        p.at (UP1, pp::tvaVelo) = 85;
        chorus (p, UCOM, 1, 30, 30, 25);
        reverb (p, 8, 30);
        return p;
    }
    Patch bassSynth (const std::string& n, bool saw, int reso, int cutoff, int pcmAttack)
    {
        auto p = initPatch (n);
        structure (p, UCOM, pcmAttack > 0 ? 3 : 1);
        if (pcmAttack > 0) { pcm (p, UP1, pcmAttack, 24); tva (p, UP1, { 0, 30, 50, 60, 30, 100, 50, 20, 0 }); }
        else { synth (p, UP1, saw, 20, 24); tvf (p, UP1, cutoff + 10, reso / 2, 50, { 0, 35, 50, 60, 30, 100, 50, 30, 20 }); tva (p, UP1, { 0, 40, 60, 60, 25, 100, 85, 75, 70 }); }
        synth (p, UP2, saw, 0, 24);
        tvf (p, UP2, cutoff, reso, 55, { 0, 38, 55, 60, 30, 100, 45, 25, 15 });
        tva (p, UP2, { 0, 45, 60, 60, 25, 100, 85, 75, 70 });
        p.at (UP2, pp::tvfKF) = 11;
        reverb (p, 7, 10);
        return p;
    }
    Patch strings (const std::string& n, int loop, int attack, int cutoff)
    {
        auto p = initPatch (n);
        structure (p, UCOM, 3);
        pcm (p, UP1, loop);
        tva (p, UP1, { attack, 60, 60, 60, 62, 85, 90, 88, 85 });
        synth (p, UP2, true, 10, 36, 54);
        tvf (p, UP2, cutoff, 3, 25, { attack, 60, 60, 60, 62, 100, 80, 70, 65 });
        tva (p, UP2, { attack + 3, 60, 60, 60, 64, 88, 85, 82, 80 });
        p.at (UCOM, tc::pitchLfoDepth) = 10;
        p.at (UCOM, tc::lfo1Rate) = 58;
        chorus (p, UCOM, 8, 30, 60, 55);
        reverb (p, 3, 45);
        return p;
    }
    Patch brass (const std::string& n, int pcmWave, int cutoff)
    {
        auto p = initPatch (n);
        structure (p, UCOM, 3);
        pcm (p, UP1, pcmWave);
        tva (p, UP1, { 0, 40, 60, 60, 30, 100, 60, 30, 0 });
        synth (p, UP2, true, 0);
        tvf (p, UP2, cutoff, 4, 60, { 25, 45, 55, 60, 35, 100, 75, 65, 60 });
        tva (p, UP2, { 15, 50, 60, 60, 38, 100, 90, 88, 85 });
        penv (p, UCOM, -6, 18, 0, 0, 0);
        p.at (UP2, pp::penvMode) = 1;
        p.at (UP1, pp::penvMode) = 1;
        chorus (p, UCOM, 1, 35, 30, 30);
        reverb (p, 9, 30);
        return p;
    }
    Patch organ (const std::string& n, int loop, int perc)
    {
        auto p = initPatch (n);
        structure (p, UCOM, perc > 0 ? 3 : 6);
        if (perc > 0) { pcm (p, UP1, perc, 48); tva (p, UP1, { 0, 30, 45, 50, 20, 100, 40, 10, 0 }); }
        else { pcm (p, UP1, loop, 48); tva (p, UP1, { 0, 0, 0, 0, 15, 100, 100, 100, 100 }); }
        if (perc > 0) { synth (p, UP2, false, 40, 36); tvf (p, UP2, 70, 0, 0, { 0, 0, 0, 0, 0, 100, 100, 100, 100 }); tva (p, UP2, { 0, 0, 0, 0, 15, 90, 90, 90, 90 }); }
        else { pcm (p, UP2, loop); tva (p, UP2, { 0, 0, 0, 0, 15, 95, 95, 95, 95 }); }
        p.at (UP1, pp::tvaVelo) = 50; p.at (UP2, pp::tvaVelo) = 50;
        chorus (p, UCOM, 6, 62, 50, 70);
        reverb (p, 8, 25);
        return p;
    }
    Patch choir (const std::string& n, int loop1, int loop2, int attack)
    {
        auto p = initPatch (n);
        structure (p, UCOM, 6);
        pcm (p, UP1, loop1);
        tva (p, UP1, { attack, 60, 60, 60, 62, 90, 88, 86, 85 });
        pcm (p, UP2, loop2, 36, 55);
        tva (p, UP2, { attack + 4, 60, 60, 60, 64, 85, 84, 82, 80 });
        p.at (UCOM, tc::pitchLfoDepth) = 8;
        chorus (p, UCOM, 2, 28, 70, 65);
        reverb (p, 4, 50);
        return p;
    }
    Patch pluck (const std::string& n, int wave, bool synthBody)
    {
        auto p = initPatch (n);
        structure (p, UCOM, synthBody ? 3 : 6);
        pcm (p, UP1, wave);
        tva (p, UP1, { 0, 30, 50, 60, 30, 100, 50, 20, 0 });
        if (synthBody) { synth (p, UP2, false, 50); tvf (p, UP2, 50, 8, 60, { 0, 30, 55, 60, 30, 100, 40, 20, 10 }); tva (p, UP2, { 0, 40, 60, 70, 35, 90, 50, 25, 0 }); }
        else { pcm (p, UP2, wave, 48); tva (p, UP2, { 0, 25, 45, 50, 25, 80, 40, 10, 0 }); }
        reverb (p, 8, 35);
        return p;
    }
    Patch lead (const std::string& n, bool saw, int cutoff, int reso, bool mono)
    {
        auto p = initPatch (n);
        structure (p, UCOM, 1);
        synth (p, UP1, saw, 30);
        tvf (p, UP1, cutoff, reso, 45, { 5, 40, 55, 60, 35, 100, 70, 60, 55 });
        tva (p, UP1, { 2, 50, 60, 60, 35, 100, 95, 92, 90 });
        synth (p, UP2, ! saw, 60, 36, 57);
        tvf (p, UP2, cutoff - 5, reso / 2, 40, { 5, 40, 55, 60, 35, 100, 70, 60, 55 });
        tva (p, UP2, { 2, 50, 60, 60, 35, 90, 88, 85, 85 });
        p.at (UCOM, tc::pitchLfoDepth) = 0;
        p.at (UCOM, tc::leverMod) = 40;
        p.at (UP1, pp::pwLfoSel) = 2; p.at (UP1, pp::pwLfoDepth) = 30;
        if (mono) p.at (PATCH, pc::keyMode) = 4;
        p.at (PATCH, pc::portaTime) = 25;
        chorus (p, UCOM, 1, 40, 40, 30);
        reverb (p, 13, 30);
        return p;
    }
    Patch fx (const std::string& n, int loop, int st, int reverbType)
    {
        auto p = initPatch (n);
        structure (p, UCOM, st);
        pcm (p, UP1, loop);
        tva (p, UP1, { 70, 70, 70, 70, 75, 90, 70, 90, 80 });
        if (st == 7 || st == 6) pcm (p, UP2, loop == 100 ? 76 : loop + 1, 43);
        else synth (p, UP2, true, 50, 43);
        tvf (p, UP2, 50, 20, 40, { 80, 60, 70, 80, 70, 100, 30, 70, 60 });
        tva (p, UP2, { 75, 70, 70, 70, 75, 80, 80, 80, 75 });
        p.at (UP2, pp::tvfLfoSel) = 2; p.at (UP2, pp::tvfLfoDepth) = 40;
        p.at (UCOM, tc::lfo2Rate) = 25;
        chorus (p, UCOM, 3, 15, 70, 60);
        reverb (p, reverbType, 60);
        return p;
    }
    // dos tonos (Dual o Split) con dos recetas
    Patch dual (const std::string& n, Patch upper, const Patch& lower, int keyMode, int split = 24)
    {
        for (int k = 0; k < 64; ++k)
        {
            upper.at (LP1, k) = lower.get (UP1, k);
            upper.at (LP2, k) = lower.get (UP2, k);
            upper.at (LCOM, k) = lower.get (UCOM, k);
        }
        upper.at (PATCH, pc::keyMode) = (uint8_t) keyMode;
        upper.at (PATCH, pc::splitPoint) = (uint8_t) split;
        upper.setName (n);
        upper.setToneName (false, lower.toneName (true));
        return upper;
    }
}

// campanas y metales de la Kingston: como se hacian en un sintetizador lineal, con los cuatro parciales. Arriba, el golpe grabado (PCM)
// modulado en anillo por un parcial sintetizado; abajo, dos parciales en anillo a un intervalo inarmonico que dejan la cola; chorus y sala
struct Bell { const char* name; int wave, waveAt, body, ringA, ringB, decay, tail, bright, lower; bool ring; };
Patch bellLA (const Bell& b)
{
    auto p = initPatch (b.name); structure (p, UCOM, b.ring ? 4 : 3);
    pcm (p, UP1, b.wave, b.waveAt); tva (p, UP1, { 0, 34, 52, b.decay, 55, 100, 72, 34, 0 }); p.at (UP1, pp::tvaVelo) = 88;
    synth (p, UP2, false, 0, b.body, 53); tvf (p, UP2, b.bright, 2, 34, { 0, 34, 58, b.decay, 60, 100, 52, 26, 12 }); tva (p, UP2, { 0, 44, b.decay, b.decay + 6, 62, 100, 62, 26, 0 });
    p.at (UP2, pp::tvfEnvVelo) = 62; p.at (UP2, pp::tvaVelo) = 78; p.at (UCOM, tc::partialBalance) = 56; p.at (UCOM, tc::eqHighGain) = 16; chorus (p, UCOM, 2, 34, 46, 46);
    Patch lo = initPatch (b.name); structure (lo, UCOM, 2);
    synth (lo, UP1, false, 0, b.ringA, 47); tvf (lo, UP1, 78, 0, 20, { 0, 40, 60, b.tail, 62, 100, 60, 36, 20 }); tva (lo, UP1, { 1, 48, b.tail, b.tail + 8, 66, 92, 60, 28, 0 });
    synth (lo, UP2, false, 0, b.ringB, 55); tvf (lo, UP2, 82, 0, 20, { 0, 40, 60, b.tail, 62, 100, 60, 36, 20 }); tva (lo, UP2, { 0, 46, b.tail - 4, b.tail + 4, 64, 96, 58, 24, 0 });
    lo.at (UCOM, tc::pitchLfoDepth) = 3; chorus (lo, UCOM, 8, 28, 56, 58);
    auto d = dual (b.name, p, lo, 1); d.at (PATCH, pc::toneBalance) = (uint8_t) b.lower; reverb (d, 3, 40); return d;
}
std::vector<Patch> kingstonBells()
{
    std::vector<Patch> v;
    for (const Bell& b : { Bell { "Campana de Cristal", 13, 36, 48, 36, 57, 66, 72, 84, 54, true }, Bell { "Arpa Metalica", 12, 36, 36, 36, 55, 56, 64, 80, 58, false }, Bell { "Agogo LA", 11, 36, 55, 48, 66, 44, 46, 86, 68, true },
                           Bell { "Marimba LA", 1, 36, 36, 36, 64, 44, 46, 62, 66, false }, Bell { "Vibrafono Vidrio", 2, 36, 48, 36, 60, 62, 70, 74, 60, false }, Bell { "Muelle Metalico", 10, 36, 43, 36, 53, 48, 56, 88, 50, true } }) v.push_back (bellLA (b));
    return v;
}

std::vector<Patch> factoryBank()
{
    std::vector<Patch> b;
    // 1-8: pads y atmosferas
    b.push_back (padSpectrum ("Cristal Digital", 68, 55, 1));
    b.push_back (padSpectrum ("Nube de Espectro", 70, 45, 8));
    b.push_back (padSpectrum ("Amanecer LA", 72, 60, 2));
    b.push_back (padSpectrum ("Vidrio Lejano", 74, 40, 5));
    b.push_back (dual ("Cielo Doble", padSpectrum ("Cielo", 69, 50, 1), choir ("Coro", 65, 66, 40), 1));
    b.push_back (fx ("Viento de Loops", 98, 6, 19));
    b.push_back (padSpectrum ("Pad Calido 87", 71, 35, 8));
    b.push_back (dual ("Pad y Campana", padSpectrum ("Pad", 73, 45, 1), digitalBell ("Campana", 13, 55), 1));
    // 9-16: pianos y teclados
    b.push_back (pianoLA ("Piano Lineal", 17, 55));
    b.push_back (pianoLA ("Piano Brillante", 18, 70));
    b.push_back (pianoLA ("Piano Grave", 16, 45));
    b.push_back (organ ("Piano Electrico", 51, 0));
    b.push_back (dual ("EP y Cuerdas", organ ("EP", 52, 0), strings ("Cuerdas", 60, 55, 50), 1));
    b.push_back (pluck ("Clavecin XS", 19, true));
    b.push_back (organ ("Clavi Funk", 53, 0));
    b.push_back (pianoLA ("Piano Suave", 17, 40));
    // 17-24: bajos
    b.push_back (bassSynth ("Bajo Sintetico", true, 18, 35, 0));
    b.push_back (bassSynth ("Bajo Resonante", true, 26, 30, 0));
    b.push_back (bassSynth ("Bajo Pulsado", false, 10, 40, 0));
    b.push_back (bassSynth ("Bajo Slap LA", true, 8, 45, 28));
    b.push_back (bassSynth ("Bajo de Pua", true, 6, 40, 27));
    b.push_back (bassSynth ("Contrabajo", false, 0, 30, 30));
    b.push_back (bassSynth ("Bajo Fretless", false, 4, 28, 29));
    b.push_back (dual ("Bajo y Piano", pianoLA ("Piano", 17, 55), bassSynth ("Bajo", true, 12, 35, 27), 2, 24));
    // 25-32: cuerdas y coros
    b.push_back (strings ("Cuerdas Calidas", 60, 55, 55));
    b.push_back (strings ("Violines LA", 61, 45, 65));
    b.push_back (strings ("Cello Lento", 60, 65, 40));
    b.push_back (choir ("Coro Aah", 65, 65, 45));
    b.push_back (choir ("Coro Ooh", 66, 66, 50));
    b.push_back (choir ("Voces Masculinas", 67, 75, 40));
    b.push_back (dual ("Cuerdas y Coro", strings ("Cuerdas", 61, 55, 55), choir ("Coro", 65, 66, 50), 1));
    b.push_back (pluck ("Pizzicato", 47, false));
    // 33-40: metales y vientos
    b.push_back (brass ("Metales LA", 41, 55));
    b.push_back (brass ("Trombones", 42, 45));
    b.push_back (brass ("Metales Brillantes", 41, 70));
    b.push_back (pluck ("Flauta Soplada", 34, true));
    b.push_back (pluck ("Flauta Hindu", 37, true));
    b.push_back (organ ("Saxo Respirado", 63, 0));
    b.push_back (pluck ("Clarinete", 31, true));
    b.push_back (dual ("Seccion de Viento", brass ("Metales", 41, 60), organ ("Saxo", 64, 0), 1));
    // 41-48: campanas y percusion
    b.push_back (digitalBell ("Campana Digital", 13, 55));
    b.push_back (digitalBell ("Marimba Anillo", 1, 48));
    b.push_back (digitalBell ("Vibrafono LA", 2, 43));
    b.push_back (pluck ("Kalimba", 8, true));
    b.push_back (digitalBell ("Triangulo Metal", 12, 60));
    b.push_back (pluck ("Xilofono", 3, false));
    b.push_back (digitalBell ("Gotas", 9, 67));
    b.push_back (pluck ("Tambor Japones", 7, true));
    // 49-56: guitarras y punteados
    b.push_back (pluck ("Guitarra Acero", 22, true));
    b.push_back (pluck ("Guitarra Nylon", 23, true));
    b.push_back (pluck ("Guitarra Electrica", 24, true));
    b.push_back (pluck ("Arpa", 20, true));
    b.push_back (pluck ("Guitarra Sucia", 26, true));
    b.push_back (organ ("Guitarra en Bucle", 59, 0));
    b.push_back (pluck ("Martillo", 6, true));
    b.push_back (pluck ("Pua Brillante", 15, true));
    // 57-64: sintes, organos y efectos
    b.push_back (lead ("Lider Sierra", true, 55, 15, true));
    b.push_back (lead ("Lider Cuadrado", false, 50, 10, true));
    b.push_back (organ ("Organo Barras", 48, 0));
    b.push_back (organ ("Organo Percusivo", 49, 21));
    b.push_back (fx ("Ruido de Mar", 76, 3, 19));
    b.push_back (fx ("Maquina Loop", 85, 7, 13));
    b.push_back (fx ("Espacio Torcido", 99, 6, 32));
    b.push_back (dual ("Lider y Pad", lead ("Lider", true, 55, 12, false), padSpectrum ("Pad", 70, 45, 1), 2, 24));
    return b;
}
} // namespace xs50
