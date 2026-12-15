#include "VSEngine.h"

/** 25+ presets de cadenas vocales por estilo de produccion (nombres por estilo, sin marcas ni artistas). */
namespace vs
{
using namespace juce;

namespace
{
    const char* kBase = "gateOn=1 gateThresh=-55 gateRange=20 hpfOn=1 hpfFreq=85 preOn=1 preDrive=3 desOn=1 desThresh=-28 desRange=7 fetOn=1 fetInput=10 optoOn=1 optoPeak=35 eqOn=1";

    struct Def { const char* cat; const char* name; const char* vals; };
    const Def defs[] = {
        // ---- Urbano moderno / Trap latino: afinacion rapida, graves limpios, aire, delay 1/8 con ducking
        { "Urbano / Trap Latino", "Trap Latino - Afinacion dura", "tuneOn=1 tuneSpeed=0 tuneHumanize=0 tuneScale=2 hpfFreq=120 hpfSlope=1 preType=1 preDrive=2.5 fetInput=14 fetRatio=1 optoPeak=40 eq2Freq=300 eq2Gain=-3 eq4Freq=3500 eq4Gain=2.5 airGain=5 airFreq=12000 dlyOn=1 dlySync=1 dlyDiv=1 dlyFeedback=28 dlyDuck=75 dlyMix=18 dlyLowCut=300 dlyHighCut=7000 revOn=1 revType=0 revDecay=1.2 revMix=10 revDuck=60 dblOn=1 dblWidth=40 dblMix=35" },
        { "Urbano / Trap Latino", "Trap Melodico - Afinacion suave", "tuneOn=1 tuneSpeed=12 tuneHumanize=30 tuneScale=2 hpfFreq=110 preType=2 preDrive=3 fetInput=12 optoPeak=38 eq2Gain=-2 eq4Gain=2 airGain=4 dlyOn=1 dlyDiv=2 dlyFeedback=35 dlyDuck=70 dlyMix=16 revOn=1 revType=1 revDecay=2.2 revMix=14 revDuck=55" },
        { "Urbano / Trap Latino", "Drill - Voz al frente", "tuneOn=1 tuneSpeed=5 hpfFreq=130 hpfSlope=1 preType=1 preDrive=4 fetInput=17 fetRatio=2 fetAttack=0.05 optoPeak=45 eq3Freq=2200 eq3Gain=2 eq2Gain=-3 airGain=3 dlyOn=1 dlyDiv=3 dlyFeedback=20 dlyDuck=80 dlyMix=12 revOn=1 revType=2 revDecay=0.7 revMix=8" },
        { "Urbano / Trap Latino", "Ad-libs con eco", "tuneOn=1 tuneSpeed=3 hpfFreq=180 hpfSlope=1 preDrive=4 fetInput=15 eq1Gain=-4 eq4Gain=3 airGain=4 dlyOn=1 dlyDiv=2 dlyPing=1 dlyFeedback=45 dlyDuck=40 dlyMix=30 revOn=1 revType=1 revDecay=2.8 revMix=22 dblOn=1 dblWidth=80 dblMix=60" },
        { "Urbano / Trap Latino", "R&B Urbano - Sedoso", "tuneOn=1 tuneSpeed=25 tuneHumanize=50 tuneScale=1 preType=2 preDrive=2.5 fetInput=8 optoPeak=42 eq2Gain=-2 eq5Gain=2 airGain=5 dblOn=1 dblWidth=50 dblMix=30 dlyOn=1 dlyDiv=4 dlyFeedback=30 dlyDuck=60 dlyMix=12 revOn=1 revType=0 revDecay=1.8 revMix=16 revDuck=45" },
        // ---- Reggaeton clasico y punchy
        { "Reggaeton", "Reggaeton Clasico - Punchy", "tuneOn=1 tuneSpeed=8 hpfFreq=110 preType=1 preDrive=5 fetInput=18 fetRatio=2 fetAttack=0.08 optoPeak=50 eq3Freq=1800 eq3Gain=2.5 eq2Gain=-2 airGain=3 revOn=1 revType=0 revDecay=0.9 revPre=15 revMix=12 revDuck=40" },
        { "Reggaeton", "Perreo al frente", "tuneOn=1 tuneSpeed=2 hpfFreq=120 hpfSlope=1 preType=1 preDrive=6 fetInput=20 fetRatio=3 optoPeak=55 eq4Freq=3200 eq4Gain=3 airGain=4 revOn=1 revType=0 revDecay=0.8 revMix=10 dlyOn=1 dlyDiv=1 dlyFeedback=15 dlyDuck=85 dlyMix=10" },
        { "Reggaeton", "Romantico - Plate brillante", "tuneOn=1 tuneSpeed=18 tuneHumanize=40 preType=2 preDrive=3 fetInput=12 optoPeak=40 eq5Gain=2 airGain=5 revOn=1 revType=0 revDecay=2.0 revMix=18 revDuck=50 dlyOn=1 dlyDiv=2 dlyFeedback=30 dlyMix=14 dlyDuck=65" },
        { "Reggaeton", "Old School 2004", "tuneOn=0 hpfFreq=100 preType=1 preDrive=6 fetInput=19 fetRatio=1 optoPeak=50 eq1Freq=200 eq1Gain=1.5 eq4Gain=2 airGain=2 revOn=1 revType=3 revDecay=1.1 revMix=14 dlyOn=1 dlyDiv=1 dlyFeedback=25 dlyMix=12 dlyTape=40" },
        // ---- Pop clasico brillante (80s / 90s)
        { "Pop Clasico", "Pop 80s - Brillante", "tuneOn=0 preType=0 preDrive=4 fetInput=10 optoPeak=45 mix=100 eq2Gain=-1.5 eq4Gain=2 eq5Gain=3 airGain=6 airFreq=12000 revOn=1 revType=0 revDecay=2.4 revPre=40 revMix=22 revDuck=30 dlyOn=1 dlyDiv=4 dlyFeedback=25 dlyMix=12 dblOn=1 dblWidth=55 dblMix=40" },
        { "Pop Clasico", "Pop 90s - Radio", "tuneOn=1 tuneSpeed=40 tuneHumanize=60 preType=0 preDrive=3.5 fetInput=13 optoPeak=48 eq3Freq=2500 eq3Gain=1.5 airGain=5 revOn=1 revType=0 revDecay=1.8 revMix=16 dlyOn=1 dlyDiv=1 dlyFeedback=20 dlyMix=10 dlyDuck=50" },
        { "Pop Clasico", "Balada - Hall grande", "tuneOn=1 tuneSpeed=50 tuneHumanize=70 preType=2 preDrive=2.5 fetInput=8 optoPeak=40 eq2Gain=-1 airGain=4 revOn=1 revType=1 revDecay=3.5 revPre=60 revMix=26 revDuck=35 dlyOn=1 dlyDiv=0 dlyFeedback=30 dlyMix=10" },
        { "Pop Clasico", "Compresion paralela", "mix=65 preType=0 preDrive=5 fetInput=24 fetRatio=4 optoPeak=60 optoGain=6 eq4Gain=2 airGain=4 revOn=1 revType=0 revDecay=1.5 revMix=12" },
        { "Pop Clasico", "Pop actual - Aire", "tuneOn=1 tuneSpeed=15 tuneHumanize=40 hpfFreq=100 preType=2 preDrive=2 fetInput=12 optoPeak=42 eq2Freq=350 eq2Gain=-2.5 eq4Gain=1.5 airGain=7 airFreq=14000 dblOn=1 dblWidth=45 dblMix=30 revOn=1 revType=0 revDecay=1.6 revMix=14 revDuck=50 dlyOn=1 dlyDiv=2 dlyMix=10 dlyDuck=70" },
        // ---- Hip-hop / rap crudo y directo
        { "Hip-Hop / Rap", "Rap Crudo - Seco", "tuneOn=0 hpfFreq=90 preType=1 preDrive=4.5 fetInput=18 fetRatio=1 fetAttack=0.03 optoPeak=40 eq3Freq=2000 eq3Gain=3 eq2Gain=-2 airGain=2 revOn=1 revType=2 revDecay=0.5 revMix=6" },
        { "Hip-Hop / Rap", "Boom Bap - Calido", "tuneOn=0 preType=0 preDrive=5.5 fetInput=16 optoPeak=45 eq1Freq=180 eq1Gain=1.5 eq4Gain=1.5 eq5Gain=-1.5 airGain=1 revOn=1 revType=2 revDecay=0.6 revMix=8 dlyOn=1 dlyDiv=1 dlyFeedback=15 dlyMix=8 dlyTape=50 dlyHighCut=3500" },
        { "Hip-Hop / Rap", "Rap Moderno - Afinacion minima", "tuneOn=1 tuneSpeed=35 tuneHumanize=60 tuneAmount=60 hpfFreq=110 preType=1 preDrive=4 fetInput=17 fetRatio=1 optoPeak=45 eq3Gain=2 airGain=3 revOn=1 revType=2 revDecay=0.7 revMix=8 dlyOn=1 dlyDiv=3 dlyMix=8 dlyDuck=80" },
        { "Hip-Hop / Rap", "Telefono / Lo-fi", "hpfFreq=250 hpfSlope=1 preType=1 preDrive=8 fetInput=22 fetRatio=4 eq1Gain=-12 eq3Freq=1500 eq3Gain=8 eq3Q=1.5 eq5Gain=-12 airGain=0 revOn=1 revType=2 revDecay=0.4 revMix=6" },
        // ---- Reggae / dancehall vintage y moderno
        { "Reggae / Dancehall", "Reggae Roots - Dub", "tuneOn=0 preType=0 preDrive=5 fetInput=12 optoPeak=45 eq1Freq=220 eq1Gain=2 eq5Gain=-2 airGain=1 dlyOn=1 dlySync=1 dlyDiv=2 dlyFeedback=60 dlyLowCut=350 dlyHighCut=2800 dlyTape=70 dlyDuck=30 dlyMix=28 revOn=1 revType=4 revDecay=2.2 revMix=18" },
        { "Reggae / Dancehall", "Dancehall Moderno", "tuneOn=1 tuneSpeed=6 hpfFreq=110 preType=1 preDrive=4.5 fetInput=16 fetRatio=1 optoPeak=48 eq3Gain=2 airGain=4 dlyOn=1 dlyDiv=1 dlyFeedback=30 dlyDuck=70 dlyMix=16 revOn=1 revType=0 revDecay=1.1 revMix=12" },
        { "Reggae / Dancehall", "Lovers Rock - Muelle", "tuneOn=1 tuneSpeed=40 tuneHumanize=60 preType=2 preDrive=3 fetInput=9 optoPeak=40 eq1Freq=250 eq1Gain=1.5 airGain=3 revOn=1 revType=4 revDecay=1.8 revMix=20 dlyOn=1 dlyDiv=4 dlyFeedback=35 dlyTape=50 dlyMix=14" },
        { "Reggae / Dancehall", "Sound System - Eco largo", "tuneOn=0 hpfFreq=120 preType=0 preDrive=6 fetInput=15 optoPeak=50 eq2Freq=800 eq2Gain=2 dlyOn=1 dlyDiv=4 dlyFeedback=72 dlyPing=1 dlyLowCut=400 dlyHighCut=2500 dlyTape=80 dlyDuck=20 dlyMix=32 revOn=1 revType=4 revDecay=3 revMix=16" },
        // ---- Rock alternativo / voz texturizada
        { "Rock Alternativo", "Rock Alt - Saturado", "tuneOn=0 preType=1 preDrive=8 fetInput=18 fetRatio=2 optoPeak=45 eq3Freq=1200 eq3Gain=2.5 eq5Gain=1.5 airGain=2 dlyOn=1 dlySync=0 dlyTime=110 dlyFeedback=10 dlyMix=18 dlyTape=40 revOn=1 revType=3 revDecay=1.4 revMix=14" },
        { "Rock Alternativo", "Grunge - Slapback", "tuneOn=0 preType=2 preDrive=9 fetInput=20 fetRatio=4 optoPeak=55 eq2Freq=600 eq2Gain=2 eq5Gain=-2 dlyOn=1 dlySync=0 dlyTime=95 dlyFeedback=5 dlyMix=22 dlyHighCut=4000 revOn=1 revType=3 revDecay=1.1 revMix=12" },
        { "Rock Alternativo", "Indie - Doble y camara", "tuneOn=0 preType=0 preDrive=5 fetInput=12 optoPeak=40 eq4Gain=2 airGain=3 dblOn=1 dblWidth=70 dblDetune=12 dblMix=55 revOn=1 revType=3 revDecay=1.8 revMix=18 dlyOn=1 dlyDiv=2 dlyMix=10" },
        // ---- basicos
        { "Basicos", "Limpieza natural", "tuneOn=0 preDrive=1.5 fetInput=6 optoPeak=25 airGain=2" },
        { "Basicos", "Podcast / Locucion", "gateThresh=-48 hpfFreq=90 preType=0 preDrive=3 fetInput=14 optoPeak=50 eq2Freq=250 eq2Gain=-2 eq3Freq=3000 eq3Gain=2 desThresh=-32 airGain=2" },
        { "Basicos", "Init (todo plano)", "" },
    };

    void apply (Preset& p, const char* text)
    {
        for (auto& tok : StringArray::fromTokens (text, " ", ""))
        {
            const String id = tok.upToFirstOccurrenceOf ("=", false, false);
            jassert (paramIndex (id) >= 0);
            if (paramIndex (id) >= 0) p.values[id] = tok.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        }
    }
}

var Preset::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("name", name);
    o->setProperty ("category", category);
    auto* vals = new DynamicObject();
    for (auto& [k, x] : values) vals->setProperty (k, x);
    o->setProperty ("values", var (vals));
    return var (o);
}

Preset Preset::fromVar (const var& v)
{
    Preset p;
    p.name = v["name"].toString();
    p.category = v["category"].toString();
    for (auto& s : paramSpecs()) p.values[s.id] = s.def;
    if (auto* o = v["values"].getDynamicObject())
        for (auto& e : o->getProperties()) p.values[e.name.toString()] = (float) e.value;
    return p;
}

const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> list = [] {
        std::vector<Preset> out;
        for (auto& d : defs)
        {
            Preset p; p.name = d.name; p.category = d.cat;
            for (auto& s : paramSpecs()) p.values[s.id] = s.def;
            if (String (d.vals).isNotEmpty()) { apply (p, kBase); apply (p, d.vals); }
            else for (auto id : { "gateOn", "preOn", "desOn", "fetOn", "optoOn", "eqOn" }) p.values[id] = 0;
            out.push_back (p);
        }
        return out;
    }();
    return list;
}

StringArray presetCategories()
{
    StringArray c;
    for (auto& p : factoryPresets()) c.addIfNotAlreadyThere (p.category);
    c.add ("Mis presets");
    return c;
}

File userPresetDir()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("VocalStudio").getChildFile ("Presets");
}

std::vector<Preset> userPresets()
{
    std::vector<Preset> out;
    for (auto& f : userPresetDir().findChildFiles (File::findFiles, false, "*.json"))
    {
        auto p = Preset::fromVar (JSON::parse (f));
        if (p.name.isNotEmpty()) { p.category = "Mis presets"; out.push_back (p); }
    }
    std::sort (out.begin(), out.end(), [] (const Preset& a, const Preset& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    return out;
}

bool saveUserPreset (const Preset& p)
{
    userPresetDir().createDirectory();
    return userPresetDir().getChildFile (File::createLegalFileName (p.name) + ".json").replaceWithText (JSON::toString (p.toVar()));
}
}
