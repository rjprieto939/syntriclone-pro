#include "seq/SFXSynth.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    SfxRecipe R (const String& cat, const String& name, std::function<void (SfxRecipe&)> f)
    {
        SfxRecipe r;
        r.category = cat;
        r.name = name;
        f (r);
        return r;
    }
    // formantes (Hz) de vocales sinteticas: a, e, i, o, u
    const float formants[5][3] = { { 800, 1150, 2900 }, { 450, 1900, 2600 }, { 300, 2250, 3000 }, { 500, 850, 2600 }, { 330, 700, 2400 } };
}

const std::vector<SfxRecipe>& sfxRecipes()
{
    static const std::vector<SfxRecipe> list = [] {
        std::vector<SfxRecipe> v;
        // ---------------- ARMAS
        v.push_back (R ("ARMAS", "Pistola", [] (auto& r) { r.wave = 4; r.noise = 1; r.filter = 1; r.cut0 = 9000; r.cut1 = 700; r.length = 0.4f; r.curve = 4; r.thump = 0.9f; r.thumpHz = 70; r.attack = 0.0005f; }));
        v.push_back (R ("ARMAS", "Escopeta", [] (auto& r) { r.wave = 4; r.noise = 1; r.filter = 1; r.cut0 = 6000; r.cut1 = 300; r.length = 0.8f; r.curve = 3; r.thump = 1; r.thumpHz = 55; r.attack = 0.0005f; }));
        v.push_back (R ("ARMAS", "Ametralladora", [] (auto& r) { r.wave = 4; r.noise = 1; r.filter = 1; r.cut0 = 7000; r.cut1 = 1500; r.gateRate = 14; r.gateCount = 10; r.gateDuty = 0.5f; r.retrig = true; r.curve = 3; r.thump = 0.6f; r.length = 1.0f; r.attack = 0.0005f; }));
        v.push_back (R ("ARMAS", "Recarga (clic-clac)", [] (auto& r) { r.wave = 4; r.noise = 1; r.filter = 2; r.cut0 = 3200; r.cut1 = 2200; r.q = 4; r.gateRate = 5; r.gateCount = 2; r.gateDuty = 0.12f; r.retrig = true; r.length = 0.45f; r.gain = 1.6f; }));
        v.push_back (R ("ARMAS", "Silenciador", [] (auto& r) { r.wave = 4; r.noise = 1; r.filter = 1; r.cut0 = 2500; r.cut1 = 500; r.length = 0.18f; r.curve = 5; r.thump = 0.4f; r.thumpHz = 120; }));
        // ---------------- LASER
        v.push_back (R ("LASER", "Laser pew", [] (auto& r) { r.wave = 1; r.f0 = 2200; r.f1 = 180; r.pitchTime = 0.18f; r.pitchCurve = 2; r.length = 0.22f; r.filter = 1; r.cut0 = r.cut1 = 6000; r.gain = 0.6f; }));
        v.push_back (R ("LASER", "Laser zap", [] (auto& r) { r.wave = 2; r.f0 = 1500; r.f1 = 90; r.pitchTime = 0.25f; r.fmRatio = 1.5f; r.fmIndex = 3; r.fmDecay = 0.1f; r.length = 0.3f; r.gain = 0.6f; }));
        v.push_back (R ("LASER", "Rayo largo", [] (auto& r) { r.wave = 1; r.f0 = 900; r.f1 = 700; r.pitchTime = 1.2f; r.vibRate = 18; r.vibDepth = 2; r.length = 1.2f; r.curve = 0.6f; r.filter = 1; r.cut0 = r.cut1 = 5000; r.gain = 0.5f; }));
        v.push_back (R ("LASER", "Laser subida", [] (auto& r) { r.wave = 0; r.f0 = 200; r.f1 = 3000; r.pitchTime = 0.4f; r.pitchCurve = 0.6f; r.fmRatio = 2; r.fmIndex = 1; r.fmDecay = 1; r.length = 0.45f; r.curve = 1; }));
        v.push_back (R ("LASER", "Disparo de nave", [] (auto& r) { r.wave = 1; r.f0 = 1200; r.f1 = 300; r.pitchTime = 0.12f; r.crushHz = 11025; r.bits = 6; r.length = 0.15f; r.gain = 0.6f; }));
        // ---------------- CARTOON / RESORTES
        v.push_back (R ("CARTOON", "Resorte boing", [] (auto& r) { r.wave = 3; r.f0 = 150; r.f1 = 260; r.pitchTime = 0.8f; r.pitchCurve = 0.7f; r.vibRate = 14; r.vibDepth = 5; r.fmRatio = 1; r.fmIndex = 1.5f; r.fmDecay = 0.3f; r.length = 0.8f; r.curve = 1.5f; }));
        v.push_back (R ("CARTOON", "Resorte grave", [] (auto& r) { r.wave = 3; r.f0 = 80; r.f1 = 120; r.pitchTime = 1; r.vibRate = 9; r.vibDepth = 7; r.length = 1.0f; r.curve = 1.5f; r.sub = 0.3f; }));
        v.push_back (R ("CARTOON", "Silbato subida", [] (auto& r) { r.wave = 0; r.f0 = 400; r.f1 = 1800; r.pitchTime = 0.6f; r.pitchCurve = 0.8f; r.vibRate = 6; r.vibDepth = 0.3f; r.noise = 0.05f; r.length = 0.7f; r.curve = 0.5f; r.attack = 0.02f; }));
        v.push_back (R ("CARTOON", "Silbato bajada", [] (auto& r) { r.wave = 0; r.f0 = 1800; r.f1 = 300; r.pitchTime = 0.7f; r.pitchCurve = 0.8f; r.vibRate = 6; r.vibDepth = 0.3f; r.noise = 0.05f; r.length = 0.8f; r.curve = 0.5f; r.attack = 0.02f; }));
        v.push_back (R ("CARTOON", "Pop (burbuja)", [] (auto& r) { r.wave = 0; r.f0 = 300; r.f1 = 1200; r.pitchTime = 0.03f; r.length = 0.07f; r.curve = 2; }));
        v.push_back (R ("CARTOON", "Golpe (bonk)", [] (auto& r) { r.wave = 3; r.f0 = 600; r.f1 = 150; r.pitchTime = 0.08f; r.pitchCurve = 3; r.length = 0.3f; r.curve = 3; r.thump = 0.7f; r.thumpHz = 150; r.noise = 0.1f; }));
        v.push_back (R ("CARTOON", "Bocina de payaso", [] (auto& r) { r.wave = 1; r.f0 = r.f1 = 330; r.gateRate = 3.5f; r.gateCount = 2; r.gateDuty = 0.7f; r.filter = 1; r.cut0 = r.cut1 = 1800; r.q = 3; r.vibRate = 25; r.vibDepth = 0.3f; r.length = 0.6f; r.curve = 0.3f; r.gain = 0.6f; }));
        // ---------------- VIDEOJUEGO
        v.push_back (R ("VIDEOJUEGO", "Moneda", [] (auto& r) { r.wave = 1; r.f0 = r.f1 = 988; r.arp = { 0, 5, 0, 0 }; r.arpSteps = 2; r.arpTime = 0.07f; r.length = 0.45f; r.curve = 1.5f; r.gain = 0.5f; }));
        v.push_back (R ("VIDEOJUEGO", "Salto", [] (auto& r) { r.wave = 1; r.f0 = 250; r.f1 = 800; r.pitchTime = 0.15f; r.pitchCurve = 0.7f; r.length = 0.2f; r.bits = 8; r.gain = 0.5f; }));
        v.push_back (R ("VIDEOJUEGO", "Power-up", [] (auto& r) { r.wave = 1; r.f0 = 400; r.f1 = 800; r.pitchTime = 0.6f; r.arp = { 0, 4, 7, 12 }; r.arpSteps = 4; r.arpTime = 0.05f; r.vibRate = 20; r.vibDepth = 0.5f; r.length = 0.6f; r.curve = 0.7f; r.gain = 0.5f; }));
        v.push_back (R ("VIDEOJUEGO", "Golpe (hit)", [] (auto& r) { r.wave = 1; r.f0 = 400; r.f1 = 80; r.pitchTime = 0.08f; r.noise = 0.6f; r.length = 0.15f; r.crushHz = 8000; r.bits = 5; r.gain = 0.7f; }));
        v.push_back (R ("VIDEOJUEGO", "Explosion 8-bit", [] (auto& r) { r.wave = 4; r.noise = 1; r.crushHz = 3000; r.bits = 4; r.filter = 1; r.cut0 = 4000; r.cut1 = 200; r.length = 1.2f; r.curve = 1.5f; r.thump = 0.6f; r.thumpHz = 40; }));
        v.push_back (R ("VIDEOJUEGO", "Vida extra", [] (auto& r) { r.wave = 1; r.f0 = r.f1 = 660; r.arp = { 0, 3, 7, 12 }; r.arpSteps = 4; r.arpTime = 0.08f; r.length = 0.5f; r.curve = 0.5f; r.gain = 0.5f; }));
        v.push_back (R ("VIDEOJUEGO", "Game over", [] (auto& r) { r.wave = 3; r.f0 = r.f1 = 440; r.arp = { 0, -3, -6, -12 }; r.arpSteps = 4; r.arpTime = 0.22f; r.vibRate = 5; r.vibDepth = 0.2f; r.length = 1.1f; r.curve = 0.6f; }));
        v.push_back (R ("VIDEOJUEGO", "Menu (blip)", [] (auto& r) { r.wave = 1; r.f0 = r.f1 = 1300; r.length = 0.05f; r.curve = 1; r.gain = 0.5f; }));
        // ---------------- EDICION / TRANSICIONES
        v.push_back (R ("EDICION", "Whoosh", [] (auto& r) { r.wave = 4; r.noise = 1; r.filter = 2; r.cut0 = 300; r.cut1 = 4000; r.q = 2; r.attack = 0.25f; r.length = 0.6f; r.curve = 2; r.gain = 1.6f; }));
        v.push_back (R ("EDICION", "Swoosh inverso", [] (auto& r) { r.wave = 4; r.noise = 1; r.filter = 2; r.cut0 = 4000; r.cut1 = 300; r.q = 2; r.attack = 0.45f; r.length = 0.5f; r.curve = 4; r.gain = 1.6f; }));
        v.push_back (R ("EDICION", "Riser", [] (auto& r) { r.wave = 2; r.f0 = 200; r.f1 = 1600; r.pitchTime = 3.2f; r.pitchCurve = 0.6f; r.noise = 0.4f; r.filter = 1; r.cut0 = 800; r.cut1 = 9000; r.attack = 3.0f; r.length = 3.3f; r.curve = 2; r.gain = 0.6f; }));
        v.push_back (R ("EDICION", "Downlifter", [] (auto& r) { r.wave = 2; r.f0 = 1200; r.f1 = 60; r.pitchTime = 2; r.pitchCurve = 0.8f; r.noise = 0.4f; r.filter = 1; r.cut0 = 9000; r.cut1 = 300; r.length = 2.2f; r.curve = 1; r.gain = 0.6f; }));
        v.push_back (R ("EDICION", "Impacto (boom)", [] (auto& r) { r.wave = 4; r.noise = 0.5f; r.filter = 1; r.cut0 = 3000; r.cut1 = 100; r.thump = 1; r.thumpHz = 45; r.length = 2.0f; r.curve = 3; r.attack = 0.001f; }));
        v.push_back (R ("EDICION", "Tape stop", [] (auto& r) { r.wave = 2; r.f0 = 220; r.f1 = 8; r.pitchTime = 0.9f; r.pitchCurve = 0.5f; r.sub = 0.5f; r.filter = 1; r.cut0 = 3000; r.cut1 = 200; r.length = 1.0f; r.curve = 0.5f; r.gain = 0.6f; }));
        v.push_back (R ("EDICION", "Rebobinado", [] (auto& r) { r.wave = 2; r.f0 = 600; r.f1 = 1400; r.pitchTime = 1.2f; r.vibRate = 14; r.vibDepth = 7; r.noise = 0.3f; r.filter = 2; r.cut0 = r.cut1 = 2000; r.q = 1; r.length = 1.2f; r.curve = 1; r.gain = 0.9f; }));
        v.push_back (R ("EDICION", "Glitch", [] (auto& r) { r.wave = 1; r.f0 = r.f1 = 800; r.arp = { 0, 12, -7, 19 }; r.arpSteps = 4; r.arpTime = 0.03f; r.gateRate = 30; r.gateCount = 10; r.gateDuty = 0.5f; r.crushHz = 6000; r.bits = 5; r.length = 0.4f; r.curve = 0.5f; r.gain = 0.5f; }));
        v.push_back (R ("EDICION", "Pitido de censura", [] (auto& r) { r.wave = 0; r.f0 = r.f1 = 1000; r.length = 0.6f; r.curve = 0.05f; r.attack = 0.005f; r.gain = 0.7f; }));
        v.push_back (R ("EDICION", "Obturador de camara", [] (auto& r) { r.wave = 4; r.noise = 1; r.filter = 2; r.cut0 = r.cut1 = 5000; r.q = 2; r.gateRate = 12; r.gateCount = 2; r.gateDuty = 0.2f; r.retrig = true; r.length = 0.25f; r.gain = 1.8f; }));
        v.push_back (R ("EDICION", "Ding", [] (auto& r) { r.wave = 0; r.f0 = r.f1 = 1760; r.fmRatio = 3.5f; r.fmIndex = 2; r.fmDecay = 0.5f; r.length = 1.5f; r.curve = 2; }));
        v.push_back (R ("EDICION", "Notificacion", [] (auto& r) { r.wave = 0; r.f0 = r.f1 = 880; r.arp = { 0, 7, 0, 0 }; r.arpSteps = 2; r.arpTime = 0.09f; r.fmRatio = 2; r.fmIndex = 0.5f; r.fmDecay = 0.2f; r.length = 0.45f; r.curve = 1; }));
        // ---------------- VOCES SINTETICAS (formantes; ninguna grabacion)
        v.push_back (R ("VOCES", "Risa ja ja ja", [] (auto& r) { r.wave = 5; r.f0 = r.f1 = 260; r.vowel0 = r.vowel1 = 0; r.gateRate = 7; r.gateCount = 6; r.gateDuty = 0.55f; r.pulseDrop = 0.8f; r.breath = 0.5f; r.vibRate = 6; r.vibDepth = 0.2f; r.length = 0.95f; r.curve = 0.6f; }));
        v.push_back (R ("VOCES", "Risa malvada", [] (auto& r) { r.wave = 5; r.f0 = 120; r.f1 = 95; r.pitchTime = 1.3f; r.vowel0 = 0; r.vowel1 = 3; r.gateRate = 5; r.gateCount = 6; r.gateDuty = 0.6f; r.pulseDrop = 0.3f; r.breath = 0.4f; r.length = 1.3f; r.curve = 0.5f; r.sub = 0.2f; }));
        v.push_back (R ("VOCES", "Risita aguda", [] (auto& r) { r.wave = 5; r.f0 = r.f1 = 420; r.vowel0 = 2; r.vowel1 = 1; r.gateRate = 9; r.gateCount = 7; r.gateDuty = 0.5f; r.pulseDrop = 1.0f; r.breath = 0.6f; r.length = 0.85f; r.curve = 0.6f; }));
        v.push_back (R ("VOCES", "Voz sintetica: yeah", [] (auto& r) { r.wave = 5; r.f0 = 200; r.f1 = 140; r.pitchTime = 0.5f; r.vowel0 = 2; r.vowel1 = 0; r.length = 0.55f; r.attack = 0.02f; r.curve = 1.2f; }));
        v.push_back (R ("VOCES", "Voz sintetica: hey", [] (auto& r) { r.wave = 5; r.f0 = 230; r.f1 = 260; r.pitchTime = 0.3f; r.vowel0 = 1; r.vowel1 = 2; r.breath = 0.8f; r.length = 0.4f; r.curve = 1.2f; }));
        v.push_back (R ("VOCES", "Voz sintetica: oh!", [] (auto& r) { r.wave = 5; r.f0 = 180; r.f1 = 150; r.pitchTime = 0.6f; r.vowel0 = 3; r.vowel1 = 4; r.length = 0.6f; r.attack = 0.03f; r.curve = 1.2f; }));
        v.push_back (R ("VOCES", "Coro sintetico: aah", [] (auto& r) { r.wave = 5; r.f0 = r.f1 = 220; r.vowel0 = r.vowel1 = 0; r.vibRate = 5.5f; r.vibDepth = 0.25f; r.attack = 0.2f; r.length = 1.5f; r.curve = 1; }));
        // ---------------- SCRATCH (movimiento de disco sobre una voz sintetica)
        v.push_back (R ("SCRATCH", "Scratch baby", [] (auto& r) { r.wave = 5; r.f0 = r.f1 = 180; r.vowel0 = 0; r.vowel1 = 3; r.scratchRate = 3; r.scratchDepth = 2.2f; r.noise = 0.15f; r.length = 0.66f; r.curve = 0.2f; r.gain = 1.2f; }));
        v.push_back (R ("SCRATCH", "Scratch rapido", [] (auto& r) { r.wave = 5; r.f0 = r.f1 = 200; r.vowel0 = r.vowel1 = 1; r.scratchRate = 7; r.scratchDepth = 2.5f; r.noise = 0.2f; r.length = 0.57f; r.curve = 0.2f; r.gain = 1.2f; }));
        v.push_back (R ("SCRATCH", "Scratch transformer", [] (auto& r) { r.wave = 5; r.f0 = r.f1 = 190; r.vowel0 = r.vowel1 = 0; r.scratchRate = 2; r.scratchDepth = 1.8f; r.gateRate = 16; r.gateCount = 10; r.gateDuty = 0.5f; r.length = 0.62f; r.curve = 0.2f; r.gain = 1.2f; }));
        v.push_back (R ("SCRATCH", "Chirp", [] (auto& r) { r.wave = 2; r.f0 = r.f1 = 300; r.scratchRate = 4; r.scratchDepth = 2.5f; r.filter = 1; r.cut0 = r.cut1 = 3000; r.noise = 0.1f; r.length = 0.25f; r.curve = 0.3f; r.gain = 0.7f; }));
        // ---------------- OTROS
        v.push_back (R ("OTROS", "Sirena", [] (auto& r) { r.wave = 1; r.f0 = r.f1 = 600; r.vibRate = 0.8f; r.vibDepth = 5; r.filter = 1; r.cut0 = r.cut1 = 3000; r.attack = 0.05f; r.length = 3.0f; r.curve = 0.3f; r.gain = 0.5f; }));
        v.push_back (R ("OTROS", "Bocina de aire", [] (auto& r) { r.wave = 2; r.f0 = 440; r.f1 = 430; r.pitchTime = 1; r.sub = 0.6f; r.filter = 1; r.cut0 = r.cut1 = 2500; r.q = 2; r.gateRate = 3.5f; r.gateCount = 3; r.gateDuty = 0.8f; r.vibRate = 30; r.vibDepth = 0.1f; r.length = 0.9f; r.curve = 0.3f; r.gain = 0.5f; }));
        v.push_back (R ("OTROS", "Alarma", [] (auto& r) { r.wave = 0; r.f0 = r.f1 = 900; r.vibRate = 4; r.vibDepth = 4; r.length = 2.0f; r.curve = 0.3f; r.gain = 0.7f; }));
        return v;
    }();
    return list;
}

SFXSynth::SFXSynth() { initParams(); presetName = "Kit completo"; }

const std::vector<SynthParamInfo>& SFXSynth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info = [] {
        auto P = [] (const String& id, const String& name, float mn, float mx, float def, const String& unit, float skew, int dec, const String& group, StringArray ch = {}) {
            SynthParamInfo p;
            p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.skewMid = skew; p.decimals = dec; p.group = group; p.choices = ch;
            return p;
        };
        StringArray names;
        for (auto& r : sfxRecipes()) names.add (r.category + " - " + r.name);
        std::vector<SynthParamInfo> v;
        v.push_back (P ("mode", "Modo", 0, 1, 0, "", 0, 0, "Efecto", { "Kit (un efecto por tecla desde C2)", "Melodico (un efecto en todas las teclas)" }));
        v.push_back (P ("sound", "Efecto (modo melodico)", 0, (float) names.size() - 1, 0, "", 0, 0, "Efecto", names));
        v.push_back (P ("tune", "Tono", -24, 24, 0, "st", 0, 0, "Efecto"));
        v.push_back (P ("len", "Duracion", 0.25f, 4, 1, "x", 1, 2, "Efecto"));
        v.push_back (P ("bright", "Brillo", -1, 1, 0, "", 0, 2, "Color"));
        v.push_back (P ("lofi", "Lo-fi", 0, 1, 0, "", 0, 2, "Color"));
        v.push_back (P ("echo", "Eco", 0, 1, 0, "", 0, 2, "Color"));
        v.push_back (P ("etime", "Tiempo de eco", 0.05f, 0.8f, 0.25f, "s", 0, 2, "Color"));
        v.push_back (P ("velsens", "Sensibilidad a velocidad", 0, 1, 0.6f, "", 0, 2, "Salida"));
        v.push_back (P ("vol", "Volumen", 0, 1, 0.7f, "", 0, 2, "Salida"));
        return v;
    }();
    return info;
}

std::vector<SynthPresetValues> SFXSynth::getPresets() const
{
    std::vector<SynthPresetValues> p;
    p.push_back ({ "Kit completo", {} });
    p.push_back ({ "Kit lo-fi con eco", { { "lofi", 0.6f }, { "echo", 0.35f }, { "etime", 0.3f } } });
    p.push_back ({ "Kit oscuro y largo", { { "bright", -0.6f }, { "len", 1.8f } } });
    p.push_back ({ "Kit corto y brillante", { { "bright", 0.5f }, { "len", 0.6f } } });
    // un preset melodico por efecto de cada categoria mas util para tocar
    int i = 0;
    for (auto& r : sfxRecipes())
    {
        if (r.category == "LASER" || r.category == "VIDEOJUEGO" || r.category == "VOCES" || r.category == "SCRATCH")
            p.push_back ({ "Melodico: " + r.name, { { "mode", 1.0f }, { "sound", (float) i } } });
        ++i;
    }
    return p;
}

void SFXSynth::prepare (double rate, int)
{
    sr = rate;
    echoBuf.assign ((size_t) (sr * 1.0) + 8, 0.0f);
    echoPos = 0;
    allNotesOff();
}

int SFXSynth::recipeForNote (int note) const
{
    const int n = (int) sfxRecipes().size();
    if (get ("mode") > 0.5f) return jlimit (0, n - 1, (int) get ("sound"));
    return ((note - baseNote) % n + n) % n;
}

void SFXSynth::noteOn (int note, int velocity, int tuneSemis)
{
    if (velocity <= 0) return;   // efectos de un disparo: suenan enteros
    Voice* v = nullptr;
    for (auto& x : voices) if (! x.on) { v = &x; break; }
    if (v == nullptr) { v = &voices[0]; for (auto& x : voices) if (x.age < v->age) v = &x; }
    const bool melodic = get ("mode") > 0.5f;
    *v = Voice();
    v->on = true;
    v->note = note;
    v->recipe = recipeForNote (note);
    const float vs = get ("velsens");
    v->vel = 1.0f - vs + vs * velocity / 127.0f;
    v->semis = get ("tune") + tuneSemis + (melodic ? (float) (note - 60) : 0.0f);
    v->age = ++counter;
    v->rng.setSeed ((int64) counter * 7919);
    ++active;   // para que el motor no lo considere en silencio antes del primer bloque
}

void SFXSynth::noteOff (int) {}

void SFXSynth::allNotesOff()
{
    for (auto& v : voices) v.on = false;
    tail = 0;
    std::fill (echoBuf.begin(), echoBuf.end(), 0.0f);
    active = 0;
}

float SFXSynth::Svf::process (float x, float g, float k, int mode)
{
    const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
    const float v3 = x - b;
    const float v1 = a1 * a + a2 * v3;
    const float v2 = b + a2 * a + a3 * v3;
    a = 2.0f * v1 - a;
    b = 2.0f * v2 - b;
    if (mode == 1) return v2;
    if (mode == 2) return v1;
    return x - k * v1 - v2;
}

float SFXSynth::renderVoice (Voice& v, const SfxRecipe& r, float timeScale, float bright)
{
    const double dt = 1.0 / (sr * timeScale);
    const double tt = v.t;
    v.t += dt;
    // duracion y compuerta (pulsos: risas, rafagas, stutter)
    const double period = r.gateRate > 0 ? 1.0 / r.gateRate : 0.0;
    const double total = r.gateCount > 0 ? jmin ((double) r.length, period * r.gateCount) : (double) r.length;
    if (tt >= total) { v.on = false; return 0.0f; }
    int pulse = 0;
    double pulseT = tt;
    float gate = 1.0f;
    if (r.gateCount > 0)
    {
        pulse = (int) (tt / period);
        pulseT = tt - pulse * period;
        const double on = period * r.gateDuty;
        if (r.retrig)
            gate = pulseT < on ? (float) std::pow (1.0 - pulseT / on, (double) r.curve) * (float) jmin (1.0, pulseT / 0.0008) : 0.0f;
        else
            gate = (float) (jlimit (0.0, 1.0, (on - pulseT) / 0.004) * jlimit (0.0, 1.0, pulseT / 0.004));
    }
    // envolvente general: ataque y luego caida con curva
    float env;
    if (tt < r.attack) env = (float) (tt / jmax (1.0e-5f, r.attack));
    else
    {
        const double d = (tt - r.attack) / jmax (1.0e-5, total - r.attack);
        env = (float) std::pow (jmax (0.0, 1.0 - d), r.retrig ? 0.6 : (double) r.curve);
    }
    // tono
    const double p = jlimit (0.0, 1.0, tt / jmax (1.0e-4f, r.pitchTime));
    const double shaped = 1.0 - std::pow (1.0 - p, (double) r.pitchCurve);
    double semis = v.semis;
    if (r.arpSteps > 0) semis += r.arp[(size_t) jmin (r.arpSteps - 1, (int) (tt / r.arpTime))];
    semis -= pulse * r.pulseDrop;
    if (r.vibDepth > 0) semis += r.vibDepth * std::sin (MathConstants<double>::twoPi * r.vibRate * tt);
    double freq = r.f0 * std::pow ((double) r.f1 / r.f0, shaped) * std::pow (2.0, semis / 12.0);
    // scratch: la velocidad del disco sigue un vaiven; el sonido se calla en los cambios de sentido
    float formScale = 1.0f;
    if (r.scratchRate > 0)
    {
        const double speed = std::cos (MathConstants<double>::twoPi * r.scratchRate * tt);
        const double s = std::abs (speed) * r.scratchDepth;
        freq *= jmax (0.05, s);
        formScale = (float) jlimit (0.3, 2.5, s);
        gate *= (float) jlimit (0.0, 1.0, std::abs (speed) * 4.0);
    }
    freq = jlimit (1.0, sr * 0.45, freq);
    // oscilador (con FM opcional)
    const double inc = freq / sr;
    float fm = 0.0f;
    if (r.fmIndex > 0)
    {
        v.fmPh += inc * r.fmRatio;
        if (v.fmPh >= 1.0) v.fmPh -= std::floor (v.fmPh);
        fm = (float) (r.fmIndex * std::exp (-tt / jmax (1.0e-3f, r.fmDecay)) * std::sin (MathConstants<double>::twoPi * v.fmPh));
    }
    v.ph += inc;
    if (v.ph >= 1.0) v.ph -= std::floor (v.ph);
    double ph = v.ph + fm / MathConstants<double>::twoPi;
    ph -= std::floor (ph);
    const float white = v.rng.nextFloat() * 2.0f - 1.0f;
    float x = 0.0f;
    switch (r.wave)
    {
        case 0: x = (float) std::sin (MathConstants<double>::twoPi * ph); break;
        case 1: x = ph < 0.5 ? 0.8f : -0.8f; break;
        case 2: x = (float) (2.0 * ph - 1.0) * 0.8f; break;
        case 3: x = (float) (ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph); break;
        case 4: x = white; break;
        default:
        {
            // pulso glotal suave (estilo Rosenberg): abre en el 40 % del ciclo y cierra rapido
            const double o = 0.4, c = 0.16;
            x = (float) (ph < o ? 0.5 * (1.0 - std::cos (MathConstants<double>::pi * ph / o))
                        : ph < o + c ? std::cos (MathConstants<double>::halfPi * (ph - o) / c) : 0.0) * 2.0f - 0.6f;
            break;
        }
    }
    if (r.wave != 4 && r.noise > 0) x = x * (1.0f - r.noise) + white * r.noise;
    if (r.breath > 0 && pulseT < 0.03) x += white * r.breath * (float) (1.0 - pulseT / 0.03) * 1.5f;
    if (r.sub > 0)
    {
        v.subPh += inc * 0.5;
        if (v.subPh >= 1.0) v.subPh -= 1.0;
        x += (v.subPh < 0.5 ? 0.6f : -0.6f) * r.sub;
    }
    // formantes (voz sintetica)
    if (r.vowel0 >= 0)
    {
        const float m = (float) jlimit (0.0, 1.0, tt / total);
        float y = 0.0f;
        const float gains[3] = { 1.0f, 0.55f, 0.3f };
        for (int k = 0; k < 3; ++k)
        {
            const float f = (formants[r.vowel0][k] + (formants[jmax (0, r.vowel1)][k] - formants[r.vowel0][k]) * m) * formScale;
            const float g = std::tan (MathConstants<float>::pi * jlimit (60.0f, (float) sr * 0.45f, f) / (float) sr);
            y += v.form[k].process (x, g, 0.12f + 0.04f * k, 2) * gains[k];
        }
        x = y * 0.9f;
    }
    // filtro con barrido
    if (r.filter > 0)
    {
        const double m = jlimit (0.0, 1.0, tt / total);
        const float fc = jlimit (30.0f, (float) sr * 0.45f, (float) (r.cut0 * std::pow ((double) r.cut1 / r.cut0, m)) * std::exp2 (bright * 1.5f));
        const float g = std::tan (MathConstants<float>::pi * fc / (float) sr);
        x = v.filt.process (x, g, 1.0f / jmax (0.3f, r.q), r.filter);
    }
    else if (bright < 0.0f)
    {
        const float fc = 16000.0f * std::exp2 (bright * 5.0f);
        x = v.filt.process (x, std::tan (MathConstants<float>::pi * jmin (fc, (float) sr * 0.45f) / (float) sr), 1.4f, 1);
    }
    // golpe grave
    if (r.thump > 0)
    {
        const double tf = r.thumpHz * (1.0 + 3.0 * std::exp (-tt * 40.0));
        v.thumpPh += tf / sr;
        x += (float) (std::sin (MathConstants<double>::twoPi * v.thumpPh) * std::exp (-tt * 14.0)) * r.thump * 1.4f;
    }
    // degradacion (8 bits / baja frecuencia de muestreo)
    if (r.crushHz > 0 || r.bits > 0)
    {
        if (r.crushHz > 0)
        {
            v.crushCount += (float) (r.crushHz / sr);
            if (v.crushCount >= 1.0f) { v.crushCount -= 1.0f; v.held = x; }
            x = v.held;
        }
        if (r.bits > 0) { const float q = (float) (1 << r.bits); x = std::round (x * q * 0.5f) / (q * 0.5f); }
    }
    return x * env * gate * r.gain;
}

void SFXSynth::render (AudioBuffer<float>& out, int start, int n)
{
    const auto& list = sfxRecipes();
    const float timeScale = get ("len"), bright = get ("bright"), lofi = get ("lofi"), echo = get ("echo"), vol = get ("vol");
    const int echoLen = jlimit (1, (int) echoBuf.size() - 1, (int) (get ("etime") * sr));
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (jmin (1, out.getNumChannels() - 1)) + start;
    const float lofiStep = lofi > 0 ? (float) (std::exp2 (-lofi * 3.0f)) : 1.0f;   // 1 -> 1/8 de la frecuencia
    const float lofiQ = lofi > 0 ? std::exp2 (12.0f - lofi * 8.0f) : 0.0f;
    int count = 0;
    for (int i = 0; i < n; ++i)
    {
        float s = 0.0f;
        for (auto& v : voices)
            if (v.on) s += renderVoice (v, list[(size_t) v.recipe], timeScale, bright) * v.vel;
        if (lofi > 0)
        {
            lofiCount += lofiStep;
            if (lofiCount >= 1.0f) { lofiCount -= 1.0f; lofiHeld = std::round (s * lofiQ) / lofiQ; }
            s = lofiHeld;
        }
        if (! echoBuf.empty())
        {
            int rp = echoPos - echoLen;
            if (rp < 0) rp += (int) echoBuf.size();
            const float d = echoBuf[(size_t) rp];
            echoBuf[(size_t) echoPos] = s + d * 0.4f * (echo > 0 ? 1.0f : 0.0f);
            if (++echoPos >= (int) echoBuf.size()) echoPos = 0;
            s += d * echo;
        }
        s = std::tanh (s * vol);
        L[i] += s;
        R[i] += s;
    }
    for (auto& v : voices) if (v.on) ++count;
    // deja sonar la cola del eco cuando ya no quedan voces
    if (count > 0) tail = echo > 0 ? echoLen * 8 : 0;
    else tail = jmax (0, tail - n);
    active = count + (tail > 0 ? 1 : 0);
}
}
