// Los mandos de la consola 1604 como parametros (los comparten la B-16 y la consola suelta)
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "core/Mixer.h"

namespace desk
{
struct Knob { const char *id, *name; float def; bool sw; };
inline const std::vector<Knob>& channelKnobs()
{
    static const std::vector<Knob> k { { "gain", "Gain", 0.5f, false }, { "auxa", "Aux 1", 0, false }, { "auxb", "Aux 2", 0, false }, { "auxc", "Aux 3-5", 0, false }, { "auxd", "Aux 4-6", 0, false }, { "pre", "Aux 1-2 Pre", 0, true }, { "shift", "Aux Shift 5-6", 0, true }, { "hi", "EQ Hi 12k", 0.5f, false }, { "mid", "EQ Mid", 0.5f, false }, { "freq", "EQ Mid Freq", 0.5f, false }, { "lo", "EQ Low 80", 0.5f, false }, { "cut", "Low Cut 75", 0, true },
        { "pan", "Pan", 0.5f, false }, { "mute", "Mute", 0, true }, { "solo", "Solo", 0, true }, { "b12", "Asignar 1-2", 0, true }, { "b34", "Asignar 3-4", 0, true }, { "lr", "Asignar L-R", 1, true }, { "fad", "Fader", kUnityFader, false }, { "tape", "Entrada de cinta", 0, true } }; return k;
}
inline const std::vector<Knob>& masterKnobs()
{
    static const std::vector<Knob> k { { "am1", "Aux Master 1", 0.5f, false }, { "am2", "Aux Master 2", 0.5f, false }, { "as1", "Aux 1 Solo", 0, true }, { "as2", "Aux 2 Solo", 0, true }, { "rt1", "Return 1 (eco)", 0.5f, false }, { "rt2", "Return 2 (placa)", 0.5f, false }, { "rt3", "Return 3 (chorus)", 0.5f, false }, { "rt4", "Return 4 (sala)", 0.5f, false }, { "em1", "Eco a la placa", 0, false }, { "em2", "Chorus a la placa", 0, false }, { "rsub", "Return 3 a Subs", 0, true }, { "r34", "Return 3 a 3-4", 0, true }, { "rroom", "Return 4 solo a sala", 0, true }, { "rsolo", "Returns Solo", 0, true },
        { "room", "Control Room / Phones", 0.5f, false }, { "rtape", "Sala: Tape", 0, true }, { "r12", "Sala: Subs 1-2", 0, true }, { "r3x", "Sala: Subs 3-4", 0, true }, { "rmain", "Sala: Main Mix", 1, true }, { "tin", "Tape In", 0.5f, false }, { "tmain", "Tape a Main Mix", 0, true }, { "slev", "Solo Level", 0.5f, false }, { "afl", "Solo AFL", 0, true }, { "sf1", "Sub 1", kUnityFader, false }, { "sf2", "Sub 2", kUnityFader, false }, { "sf3", "Sub 3", kUnityFader, false }, { "sf4", "Sub 4", kUnityFader, false },
        { "sl1", "Sub 1 a L", 0, true }, { "sl2", "Sub 2 a L", 0, true }, { "sl3", "Sub 3 a L", 0, true }, { "sl4", "Sub 4 a L", 0, true }, { "sr1", "Sub 1 a R", 0, true }, { "sr2", "Sub 2 a R", 0, true }, { "sr3", "Sub 3 a R", 0, true }, { "sr4", "Sub 4 a R", 0, true }, { "mfad", "Main Mix", kUnityFader, false }, { "plaT", "Placa: duracion", 0.5f, false }, { "plaB", "Placa: brillo", 0.5f, false }, { "choR", "Chorus: velocidad", 0.3f, false }, { "choD", "Chorus: profundidad", 0.5f, false }, { "salT", "Sala: duracion", 0.4f, false }, { "ecoF", "Eco: repeticiones", 0.4f, false }, { "ecoB", "Eco: tono", 0.5f, false } }; return k;
}
inline void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& l)
{
    auto one = [&] (const Knob& k, const juce::String& id, const juce::String& name) { if (k.sw) l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID (id, 1), name, k.def > 0.5f)); else l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID (id, 1), name, juce::NormalisableRange<float> (0, 1), k.def)); };
    for (int c = 1; c <= kChannels; ++c) for (auto& k : channelKnobs()) one (k, k.id + juce::String (c), "Canal " + juce::String (c) + " " + k.name); for (auto& k : masterKnobs()) one (k, k.id, k.name); l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID ("ecoT", 1), "Eco: tiempo", juce::NormalisableRange<float> (0.05f, 1.2f), 0.375f));
}
class Reader      // lectura rapida desde el hilo de audio
{
public:
    void attach (juce::AudioProcessorValueTreeState& s) { size_t i = 0; for (int c = 1; c <= kChannels; ++c) for (auto& k : channelKnobs()) ch[i++] = s.getRawParameterValue (k.id + juce::String (c)); i = 0; for (auto& k : masterKnobs()) ms[i++] = s.getRawParameterValue (k.id); echo = s.getRawParameterValue ("ecoT"); }
    bool tape (int c) const { return ch[(size_t) c * 20 + 19]->load() > 0.5f; }
    Setup read() const
    {
        Setup s; for (size_t c = 0; c < kChannels; ++c) { auto& o = s.ch[c]; auto v = [this, c] (size_t k) { return ch[c * 20 + k]->load(); }; auto b = [&v] (size_t k) { return v (k) > 0.5f; }; o.gain = v (0); for (size_t a = 0; a < 4; ++a) o.aux[a] = v (1 + a); o.pre = b (5); o.shift = b (6); o.high = v (7); o.mid = v (8); o.freq = v (9); o.low = v (10); o.cut = b (11); o.pan = v (12); o.mute = b (13); o.solo = b (14); o.to12 = b (15); o.to34 = b (16); o.toMain = b (17); o.fader = v (18); }
        auto v = [this] (size_t k) { return ms[k]->load(); }; auto b = [&v] (size_t k) { return v (k) > 0.5f; }; s.auxMaster[0] = v (0); s.auxMaster[1] = v (1); s.auxSolo[0] = b (2); s.auxSolo[1] = b (3); for (size_t i = 0; i < 4; ++i) { s.ret[i] = v (4 + i); s.sub[i] = v (23 + i); s.subL[i] = b (27 + i); s.subR[i] = b (31 + i); } s.toMonitor[0] = v (8); s.toMonitor[1] = v (9); s.retToSubs = b (10); s.ret34 = b (11); s.retRoomOnly = b (12); s.retSolo = b (13); s.room = v (14); s.roomTape = b (15); s.room12 = b (16); s.room34 = b (17); s.roomMain = b (18); s.tapeIn = v (19); s.tapeToMain = b (20); s.soloLevel = v (21); s.afl = b (22); s.main = v (35); s.plateTime = v (36); s.plateTone = v (37); s.chorusRate = v (38); s.chorusDepth = v (39); s.roomTime = v (40); s.echoRepeat = v (41); s.echoTone = v (42); s.echoTime = echo->load(); return s;
    }
private:
    std::array<std::atomic<float>*, kChannels * 20> ch {}; std::array<std::atomic<float>*, 43> ms {}; std::atomic<float>* echo = nullptr;
};
}
