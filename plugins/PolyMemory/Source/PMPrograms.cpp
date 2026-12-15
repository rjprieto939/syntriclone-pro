#include "PMEngine.h"

/** 100 programas de fabrica (00-99), programados para este motor con los tipos de sonido clasicos del
    polifonico de 6 voces / 18 osciladores: metales, cuerdas, leads con sync, bajos en unisono, pads,
    teclados, campanas, arpegios y efectos. Nombres y valores propios. */
namespace pm
{
using namespace juce;

namespace
{
    // base comun de todos los sonidos (sobre los valores por defecto del panel)
    const char* kBase = "o1Saw=1 o2Saw=1 o2Freq=0.07 mix1=8 mix2=8 cutoff=5.5 emphasis=1 fContour=4 fA=0 fD=6 fS=5 fR=5 aA=0 aD=6 aS=10 aR=5 drift=3";

    // familias (se suman a la base)
    const char* kBrass = "o3Saw=1 o3Freq=-0.06 mix3=6 cutoff=4.2 emphasis=1.5 fContour=6 fA=5.8 fD=6.5 fS=5 fR=6 aA=4.5 aD=6 aS=9 aR=6";
    const char* kStr = "o2Freq=0.12 o3Pulse=1 o3Pw=4 o3Freq=-0.1 mix3=6 cutoff=5.6 emphasis=0.5 fContour=2 fA=6 fD=7 fS=8 fR=7 aA=6.5 aD=7 aS=9 aR=7.5 lfoAmount=2.5 lfoWheel=0 lfoRate=4 lfoOsc1=0 lfoOsc2=0 lfoOsc3=0 lfoPw3=1";
    const char* kLead = "kbMode=1 monoVoices=1 priority=2 trigger=0 glideOn=1 glide=3 o2Freq=0.1 o3Saw=1 o3Oct=2 mix3=4 cutoff=5 emphasis=3 fContour=5 fA=2 fD=6 fS=6 fR=5 aA=1 aD=6 aS=9 aR=5 lfoWheel=1 lfoAmount=1.2 lfoRate=5.3";
    const char* kBass = "kbMode=1 monoVoices=3 priority=0 trigger=1 o1Oct=0 o2Oct=0 o3Saw=1 o3Oct=1 o3Freq=-0.08 mix3=6 cutoff=3.2 emphasis=2.5 fContour=6 fA=0 fD=5.5 fS=2 fR=3 aA=0 aD=6 aS=8 aR=3.5 unisonDetune=2";
    const char* kPad = "o2Freq=0.15 o3Tri=1 o3Oct=0 mix3=5 cutoff=4.8 emphasis=1 fContour=3 fA=7.5 fD=8 fS=6 fR=8 aA=7.5 aD=8 aS=9 aR=8.5 lfoAmount=1.5 lfoWheel=0 lfoRate=2.5 lfoOsc1=0 lfoOsc2=0 lfoOsc3=0 lfoFilter=1";
    const char* kKeys = "o1Saw=0 o1Pulse=1 o1Pw=4 o2Saw=0 o2Pulse=1 o2Pw=6 o2Freq=0.05 cutoff=4.5 emphasis=1.5 fContour=5 fA=0 fD=5.5 fS=3 fR=4.5 aA=0 aD=6.5 aS=6 aR=4.5 kbFollow=1";
    const char* kBell = "o1Saw=0 o1Tri=1 o2Saw=0 o2Tri=1 o2Oct=2 o2Freq=0.02 mix2=4 o3Tri=1 o3Freq=7.4 vmOsc3=4 vmOsc1=1 cutoff=7 emphasis=0 fContour=2 fA=0 fD=7 fS=0 fR=7 aA=0 aD=8 aS=0 aR=7.5 kbFollow=1 returnZero=1";
    const char* kUni = "kbMode=1 monoVoices=6 priority=2 trigger=0 unisonDetune=3 o3Saw=1 o3Freq=-0.1 mix3=7 cutoff=4.5 emphasis=2 fContour=5 fA=1 fD=6 fS=5 fR=5 aA=0 aD=6 aS=9 aR=5 glideOn=1 glide=2";
    const char* kArp = "arpMode=1 arpSync=1 arpRate=6 arpLatch=1 o3Pulse=1 o3Oct=2 mix3=4 cutoff=4.2 emphasis=3 fContour=5 fA=0 fD=4.5 fS=1 fR=4 aA=0 aD=5 aS=2 aR=4 returnZero=1";
    const char* kFx = "cutoff=5 emphasis=4 fContour=3 aA=2 aD=8 aS=8 aR=7";

    struct Def { const char* name; const char* family; const char* extra; };
    const Def defs[] = {
        // 00-09 metales
        { "Memory Brass", kBrass, "" },
        { "Brass Section 82", kBrass, "o3Oct=0 mix3=5 cutoff=3.8 fContour=7 fA=6.2" },
        { "Stab Brass", kBrass, "fA=3.5 fD=5.5 fS=3 aA=2 aD=5.5 aS=6 aR=4.5 fContour=7.5 cutoff=3.5" },
        { "Sync Brass", kBrass, "o2Sync=1 o2Freq=7 vmFenv=3.5 vmOsc2=1 cutoff=4.5" },
        { "Soft Horns", kBrass, "o2Saw=0 o2Pulse=1 o2Pw=3 cutoff=3.6 emphasis=1 fContour=5 fA=6.5 aA=5.5" },
        { "Brass Swell", kBrass, "fA=8 aA=7.5 fContour=6.5 aR=7" },
        { "Bright Brass", kBrass, "cutoff=5 emphasis=2.5 fContour=5.5" },
        { "Low Brass", kBrass, "o1Oct=0 o2Oct=0 o3Oct=1 cutoff=3" },
        { "Synth Trumpet", kBrass, "kbMode=1 monoVoices=2 unisonDetune=1.5 glideOn=1 glide=1.5 lfoWheel=1 lfoAmount=1.2 lfoRate=5.4 fA=4.5 aA=3.5" },
        { "Brass & Fifths", kBrass, "o3Freq=7 mix3=5" },
        // 10-19 cuerdas
        { "Memory Strings", kStr, "" },
        { "String Ensemble", kStr, "o1Pulse=1 o1Pw=3 lfoPw1=1 lfoAmount=3 cutoff=6 aA=6" },
        { "Slow Strings", kStr, "aA=8 fA=8 aR=8.5" },
        { "Violins", kStr, "o1Oct=2 o2Oct=2 o3Oct=2 cutoff=6.5 lfoOsc1=1 lfoOsc2=1 lfoOsc3=1 lfoAmount=0.5 lfoRate=5.2 lfoDelay=6" },
        { "Cellos", kStr, "o1Oct=0 o2Oct=0 o3Oct=0 cutoff=4.6" },
        { "Dark Strings", kStr, "cutoff=4.2 emphasis=1.5" },
        { "Bright Strings", kStr, "cutoff=6.8 emphasis=0 fContour=1" },
        { "String Machine", kStr, "o1Saw=0 o1Pulse=1 o1Pw=5 o2Saw=0 o2Pulse=1 o2Pw=5 lfoPw1=1 lfoPw2=1 lfoAmount=3.5 lfoRate=4.8" },
        { "Octave Strings", kStr, "o2Oct=2 mix2=6" },
        { "Pizzicato", kStr, "aA=0 aD=4.5 aS=0 aR=4 fA=0 fD=4.5 fS=0 fContour=4 kbFollow=1" },
        // 20-29 leads
        { "Sync Lead", kLead, "o2Sync=1 o2Freq=5 vmFenv=5 vmOsc2=1 mix1=0 mix2=9 cutoff=6" },
        { "Sync Sweep", kLead, "o2Sync=1 o2Freq=0 vmFenv=8 vmOsc2=1 fA=6 fD=8 mix1=2 mix2=9 cutoff=6.5" },
        { "Classic Lead", kLead, "" },
        { "Square Lead", kLead, "o1Saw=0 o1Pulse=1 o2Saw=0 o2Pulse=1 o2Pw=3 cutoff=4.8" },
        { "Solo Fat", kLead, "monoVoices=3 unisonDetune=2.5 o3Oct=1 cutoff=4.6 emphasis=2" },
        { "Whistle Lead", kLead, "o1Saw=0 o1Tri=1 o2Saw=0 o2Tri=1 mix3=0 cutoff=7 emphasis=0 fContour=0 lfoAmount=1.5" },
        { "Screaming Lead", kLead, "emphasis=7 cutoff=4.5 fContour=6 monoVoices=2" },
        { "Portamento Lead", kLead, "glide=5.5 trigger=0" },
        { "Hollow Lead", kLead, "o1Saw=0 o1Pulse=1 o1Pw=0 o2Saw=0 o2Tri=1 o2Oct=2 mix3=0 cutoff=5" },
        { "Thin Pulse Lead", kLead, "o1Saw=0 o1Pulse=1 o1Pw=8.5 o2Saw=0 o2Pulse=1 o2Pw=7 lfoPw1=1 lfoPw2=1 lfoOsc1=0 lfoOsc2=0 lfoOsc3=0 lfoWheel=0 lfoAmount=2 lfoRate=3" },
        // 30-39 bajos
        { "Unison Bass", kBass, "" },
        { "Big Bass", kBass, "monoVoices=6 unisonDetune=2.5 cutoff=3" },
        { "Pluck Bass", kBass, "fD=4.5 fS=0 aD=5 aS=0 aR=3 emphasis=3" },
        { "Sub Bass", kBass, "o1Saw=0 o1Tri=1 o2Saw=0 o2Tri=1 o3Saw=0 o3Tri=1 o3Oct=0 cutoff=3 emphasis=0 fContour=2" },
        { "Funk Bass", kBass, "o2Saw=0 o2Pulse=1 o2Pw=3 emphasis=4 fContour=6.5 fD=4.8 fS=1" },
        { "Resonant Bass", kBass, "emphasis=6 cutoff=2.6 fContour=7 fD=5" },
        { "Rubber Bass", kBass, "glideOn=1 glide=2 trigger=0 emphasis=4.5 fD=5.2 fS=3" },
        { "Pulse Bass", kBass, "o1Saw=0 o1Pulse=1 o1Pw=2 o2Saw=0 o2Pulse=1 o2Pw=5 o3Saw=0 o3Pulse=1 monoVoices=2" },
        { "Mono Bass 1", kBass, "monoVoices=1 priority=2 o3Saw=0 mix3=0 cutoff=3.5" },
        { "Octave Bass", kBass, "o3Oct=0 o3Freq=0 o2Oct=1 mix2=6" },
        // 40-49 pads
        { "Space Pad", kPad, "" },
        { "Warm Pad", kPad, "cutoff=4.2 emphasis=0.5" },
        { "Sweep Pad", kPad, "fContour=6 fA=8.5 fD=8.5 fS=2 emphasis=3" },
        { "Choir Pad", kPad, "o1Saw=0 o1Pulse=1 o1Pw=6 o2Saw=0 o2Pulse=1 o2Pw=4 lfoPw1=1 lfoPw2=1 lfoAmount=2.5 lfoFilter=0 emphasis=3 cutoff=4.4" },
        { "Glass Pad", kPad, "o1Oct=2 o3Freq=7 mix3=4 cutoff=6.2" },
        { "Dark Pad", kPad, "o1Oct=0 cutoff=3.5" },
        { "Fifths Pad", kPad, "o3Saw=1 o3Freq=7 mix3=6" },
        { "Evolving Pad", kPad, "lfoWave=4 lfoRate=3 lfoAmount=2 emphasis=3" },
        { "Pulse Pad", kPad, "o1Saw=0 o1Pulse=1 o2Saw=0 o2Pulse=1 lfoPw1=1 lfoPw2=1 lfoAmount=3" },
        { "Analog Haze", kPad, "drift=9 o2Freq=0.25 mixNoise=1.5 noiseColor=1" },
        // 50-59 teclados
        { "Poly Keys", kKeys, "" },
        { "Clavi", kKeys, "o1Pw=8 o2Pw=8.5 emphasis=4 fContour=6 fD=4.5 aD=5 aS=2 cutoff=4" },
        { "Electric Piano", kKeys, "o1Pulse=0 o1Tri=1 o2Pulse=0 o2Tri=1 o2Oct=2 mix2=4 cutoff=5 emphasis=0 fContour=3 aD=7 aS=3" },
        { "Harpsichord", kKeys, "o1Pw=7 o2Pw=9 o2Oct=2 cutoff=6 fContour=3 fD=5 aD=6 aS=0 aR=5" },
        { "Organ", kKeys, "o1Pulse=1 o1Pw=0 o2Pulse=0 o2Tri=1 o2Oct=2 o3Tri=1 o3Oct=0 mix3=6 cutoff=6 fContour=0 aD=5 aS=10 aR=2.5 kbFollow=0" },
        { "Rock Organ", kKeys, "o1Pulse=0 o1Saw=1 o2Pulse=1 o2Pw=0 o2Oct=2 o3Pulse=1 o3Oct=0 mix3=6 cutoff=6.2 emphasis=2 fContour=0 aS=10 aR=2.5 lfoAmount=1 lfoWheel=1" },
        { "Synth Piano", kKeys, "o1Pulse=0 o1Saw=1 o2Pulse=0 o2Saw=1 cutoff=4 fContour=6 fD=6.5 aD=7.5 aS=0 aR=5.5" },
        { "Funky Keys", kKeys, "emphasis=5 fContour=7 fD=4.5 fS=1" },
        { "Plucked Keys", kKeys, "aD=5 aS=0 fD=4 fS=0 emphasis=3" },
        { "Hard Sync Keys", kKeys, "o2Sync=1 o2Freq=9 vmFenv=4 vmOsc2=1 mix1=3" },
        // 60-69 campanas y metales percutidos
        { "Memory Bells", kBell, "" },
        { "Tubular Bells", kBell, "o3Freq=3.4 vmOsc3=5 o1Oct=0 aD=9 aR=8.5" },
        { "Glockenspiel", kBell, "o1Oct=3 o2Oct=3 o3Freq=12 vmOsc3=3 aD=6.5 aR=6.5" },
        { "Marimba", kBell, "vmOsc3=0 o2Oct=3 mix2=3 aD=5.2 aR=5 fContour=3 cutoff=5.5" },
        { "Steel Drum", kBell, "o3Freq=5 vmOsc3=3.5 aD=6.2 aR=6 emphasis=2" },
        { "Clang", kBell, "o3Freq=-5.3 o3Saw=1 vmOsc3=7 vmOsc2=1" },
        { "Music Box", kBell, "o1Oct=3 o2Oct=3 vmOsc3=2 aD=7 aR=7" },
        { "Vibraphone", kBell, "vmOsc3=0 lfoAmount=2.5 lfoWheel=0 lfoRate=5.3 lfoOsc1=0 lfoOsc2=0 lfoOsc3=0 lfoFilter=0 aD=8 aR=7.5" },
        { "Gong", kBell, "o1Oct=0 o3Freq=-7.7 vmOsc3=6 aD=10 aR=9 mixNoise=1" },
        { "Crystal", kBell, "o3Freq=11.3 vmOsc3=4.5 vmPw1=1 o1Pulse=1" },
        // 70-79 monstruos en unisono (18 osciladores)
        { "18 Osc Monster", kUni, "" },
        { "Unison Brass Lead", kUni, "fA=4 aA=2.5 cutoff=4 fContour=6" },
        { "Wall of Saws", kUni, "unisonDetune=5 cutoff=6 emphasis=1" },
        { "Unison Sync", kUni, "o2Sync=1 o2Freq=7 vmFenv=4 vmOsc2=1" },
        { "Massive Bass", kUni, "o1Oct=0 o2Oct=0 o3Oct=0 cutoff=3 emphasis=3 glideOn=0 priority=0 trigger=1" },
        { "Detuned Lead", kUni, "unisonDetune=7 monoVoices=4" },
        { "Unison Square", kUni, "o1Saw=0 o1Pulse=1 o2Saw=0 o2Pulse=1 o3Saw=0 o3Pulse=1 o3Pw=4" },
        { "Mono Fifths", kUni, "o3Freq=7 monoVoices=4" },
        { "Unison Glide", kUni, "glide=6" },
        { "Thunder Lead", kUni, "emphasis=5 fContour=7 fD=6.5 mixNoise=2" },
        // 80-89 arpegios
        { "Arp Up 16ths", kArp, "arpRate=6" },
        { "Arp Down", kArp, "arpMode=2" },
        { "Arp Up/Down 2 Oct", kArp, "arpMode=3 arpOctaves=1" },
        { "Random Arp", kArp, "arpMode=4 arpOctaves=2" },
        { "Arp Bass", kArp, "o1Oct=0 o2Oct=0 arpRate=4 kbMode=1 monoVoices=2 arpOctaves=0" },
        { "Arp Sync", kArp, "o2Sync=1 o2Freq=6 vmFenv=4 vmOsc2=1" },
        { "Arp Bells", kArp, "o1Saw=0 o1Tri=1 o2Saw=0 o2Tri=1 o3Freq=7.4 vmOsc3=3.5 vmOsc1=1 aD=6 arpOctaves=2" },
        { "Arp Triplets", kArp, "arpRate=8 arpMode=3" },
        { "Arp Pluck", kArp, "emphasis=5 fD=4 cutoff=3.5" },
        { "Arp Free Run", kArp, "arpSync=0 arpRate=6 arpMode=3" },
        // 90-99 efectos
        { "Sample & Hold", kFx, "lfoWave=4 lfoRate=6.5 lfoAmount=6 lfoWheel=0 lfoOsc1=0 lfoOsc2=0 lfoOsc3=0 lfoFilter=1 emphasis=7" },
        { "Siren", kFx, "lfoWave=0 lfoRate=3.5 lfoAmount=5 lfoWheel=0 kbMode=1" },
        { "Wind", kFx, "mix1=0 mix2=0 mixNoise=9 noiseColor=1 emphasis=8 lfoWave=4 lfoRate=2 lfoAmount=3 lfoWheel=0 lfoFilter=1 lfoOsc1=0 lfoOsc2=0 lfoOsc3=0 aA=7 aR=8" },
        { "Laser", kFx, "o2Sync=1 vmFenv=10 vmOsc2=1 vmOsc1=1 vmInvert=1 fA=0 fD=5 fS=0 aD=5.5 aS=0" },
        { "Sci-Fi Computer", kFx, "lfoWave=4 lfoRate=8 lfoAmount=5 lfoWheel=0 lfoOsc1=1 lfoOsc2=1 lfoOsc3=1 o3Pulse=1 mix3=3" },
        { "Ring Clang FX", kFx, "o3Saw=1 o3Freq=-11 o3Low=0 vmOsc3=9 vmOsc1=1 vmOsc2=1 mix3=0" },
        { "Surf", kFx, "mix1=0 mix2=0 mixNoise=8 cutoff=4 lfoWave=0 lfoRate=1.5 lfoAmount=5 lfoWheel=0 lfoFilter=1 lfoOsc1=0 lfoOsc2=0 lfoOsc3=0 aA=6" },
        { "Wobble Drone", kFx, "o3Low=1 o3Tri=1 o3KbOff=1 o3Freq=0 vmOsc3=4 vmFilter=1 mix3=0 cutoff=3 emphasis=5" },
        { "Alien Talk", kFx, "o3Low=1 o3Saw=1 o3KbOff=1 o3Freq=5 vmOsc3=6 vmOsc1=1 vmOsc2=1 vmFilter=1 mix3=0" },
        { "Init Program", "", "" },
    };

    void applyText (Program& p, const char* text)
    {
        for (auto& tok : StringArray::fromTokens (text, " ", ""))
        {
            if (! tok.containsChar ('=')) continue;
            const String id = tok.upToFirstOccurrenceOf ("=", false, false);
            jassert (paramIndex (id) >= 0);
            if (paramIndex (id) >= 0) p.values[id] = tok.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        }
    }
}

const std::vector<Program>& factoryPrograms()
{
    static const std::vector<Program> list = [] {
        std::vector<Program> out;
        for (auto& d : defs)
        {
            Program p;
            p.name = d.name;
            for (auto& s : paramSpecs()) p.values[s.id] = s.def;
            if (String (d.family).isNotEmpty()) { applyText (p, kBase); applyText (p, d.family); }
            applyText (p, d.extra);
            out.push_back (p);
        }
        return out;
    }();
    return list;
}
}
