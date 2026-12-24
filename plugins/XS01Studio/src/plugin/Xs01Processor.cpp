#include "plugin/Xs01Processor.h"
#include "plugin/Xs01Editor.h"

namespace
{
    enum Idx { iMode, iPrio, iFeet, iWave, iTune, iGlissOn, iGliss, iCut, iRes, iEg, iSlope, iVcaEg, iA, iD, iS, iR, iLs, iLp, iLv, iModDest,
               iBvcf, iBvca, iBpit, iVol, iSpk, iCho, iChoMix, iDly, iDlyT, iDlyF, iDlyM, iPwm, iCount };
    const char* const kIds[iCount] = { "mode", "prio", "feet", "wave", "tune", "glissOn", "gliss", "cutoff", "reso", "vcfEg", "slope", "vcaEg",
                                       "attack", "decay", "sustain", "release", "lfoSpeed", "lfoPitch", "lfoVcf", "modDest",
                                       "brVcf", "brVca", "brPitch", "volume", "speaker", "chorus", "chorusMix", "delay", "delayTime", "delayFb", "delayMix", "pwmSpeed" };
    // perillas de la MPK mini (CC 70-77)
    const char* const kKnobs[8] = { "cutoff", "reso", "vcfEg", "attack", "decay", "sustain", "release", "lfoSpeed" };
}

juce::AudioProcessorValueTreeState::ParameterLayout Xs01Processor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    const xs01::Params d;
    auto f = [&] (const char* id, const char* name, float def, std::function<juce::String (float)> text = {})
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID (id, 1), name, juce::NormalisableRange<float> (0.0f, 1.0f), def,
               juce::AudioParameterFloatAttributes().withStringFromValueFunction ([text] (float v, int) { return text ? text (v) : juce::String (v, 2); })));
    };
    auto b = [&] (const char* id, const char* name, bool def, const char* off, const char* on)
    {
        const juce::String so (off), sn (on);
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID (id, 1), name, def,
               juce::AudioParameterBoolAttributes().withStringFromValueFunction ([so, sn] (bool v, int) { return v ? sn : so; })));
    };
    auto c = [&] (const char* id, const char* name, juce::StringArray o, int def)
    { l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID (id, 1), name, o, def)); };
    auto secs = [] (float s) { return s < 1.0f ? juce::String (juce::roundToInt (s * 1000)) + " ms" : juce::String (s, 2) + " s"; };
    auto hz = [] (float h) { return h < 1000.0f ? juce::String (h, h < 30 ? 1 : 0) + " Hz" : juce::String (h / 1000, 2) + " kHz"; };

    b ("mode", "Voice Mode", d.poly, "MONO", "POLY 4");
    b ("prio", "Prioridad mono", d.lowPriority, "ULTIMA", "BAJA");
    c ("feet", "Feet", { "32'", "16'", "8'", "4'", "WN" }, d.feet);
    c ("wave", "Wave", { "Triangle", "Sawtooth", "Square", "Narrow Pulse", "PWM" }, d.wave);
    f ("tune", "Pitch", d.tune, [] (float v) { return juce::String ((v - 0.5f) * 200, 0) + " cents"; });
    b ("glissOn", "Glissando", d.glissOn, "OFF", "ON");
    f ("gliss", "Gliss Time", d.gliss);
    f ("cutoff", "Cutoff", d.cutoff, [hz] (float v) { return hz (xs01::cutoffHz (v)); });
    f ("reso", "Resonance", d.reso);
    f ("vcfEg", "VCF EG Depth", d.vcfEg);
    b ("slope", "Filtro", d.slope24, "12 dB", "24 dB");
    f ("vcaEg", "VCA EG Depth", d.vcaEg);
    f ("attack", "Attack", d.a, [secs] (float v) { return secs (xs01::attackSeconds (v)); });
    f ("decay", "Decay", d.d, [secs] (float v) { return secs (xs01::decaySeconds (v)); });
    f ("sustain", "Sustain", d.s);
    f ("release", "Release", d.r, [secs] (float v) { return secs (xs01::decaySeconds (v)); });
    f ("lfoSpeed", "LFO Speed", d.lfoSpeed, [hz] (float v) { return hz (xs01::lfoHz (v)); });
    f ("pwmSpeed", "PWM Speed", d.lfoSpeed, [hz] (float v) { return hz (xs01::lfoHz (v)); });
    f ("lfoPitch", "LFO Pitch Mod", d.lfoPitch);
    f ("lfoVcf", "LFO VCF Mod", d.lfoVcf);
    b ("modDest", "Mod Wheel", d.modToVcf, "VCO", "VCF");
    b ("brVcf", "Breath > VCF", d.breathVcf, "OFF", "ON");
    b ("brVca", "Breath > VCA", d.breathVca, "OFF", "ON");
    b ("brPitch", "Breath > Pitch", d.breathPitch, "OFF", "ON");
    f ("volume", "Volume", d.volume);
    b ("speaker", "Salida", d.speaker, "LINE OUT", "SPEAKER");
    b ("chorus", "Chorus", d.chorus, "OFF", "ON");
    f ("chorusMix", "Chorus Mix", d.chorusMix);
    b ("delay", "Tape Delay", d.delay, "OFF", "ON");
    f ("delayTime", "Delay Time", d.delayTime, [secs] (float v) { return secs (0.06f + 0.74f * v); });
    f ("delayFb", "Delay Feedback", d.delayFeedback);
    f ("delayMix", "Delay Mix", d.delayMix);
    return l;
}

Xs01Processor::Xs01Processor()
    : AudioProcessor (BusesProperties().withOutput ("Salida", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "XS01", layout())
{
    for (int i = 0; i < iCount; ++i) raw.v[i] = apvts.getRawParameterValue (kIds[i]);
    for (auto& k : pendingKnob) k = -1;
    loadPreset (0);
}

Xs01Processor::~Xs01Processor() { cancelPendingUpdate(); }

bool Xs01Processor::isBusesLayoutSupported (const BusesLayout& l) const { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }

void Xs01Processor::prepareToPlay (double sr, int)
{
    engine.setParams (readParams());
    engine.prepare (sr);
    recorder.prepare (sr);
}

xs01::Params Xs01Processor::readParams() const
{
    auto f = [this] (int i) { return raw.v[i]->load(); };
    auto b = [&f] (int i) { return f (i) > 0.5f; };
    xs01::Params p;
    p.poly = b (iMode); p.lowPriority = b (iPrio); p.feet = (int) f (iFeet); p.wave = (int) f (iWave); p.tune = f (iTune);
    p.glissOn = b (iGlissOn); p.gliss = f (iGliss); p.cutoff = f (iCut); p.reso = f (iRes); p.vcfEg = f (iEg); p.slope24 = b (iSlope);
    p.vcaEg = f (iVcaEg); p.a = f (iA); p.d = f (iD); p.s = f (iS); p.r = f (iR);
    p.lfoSpeed = f (iLs); p.pwmSpeed = f (iPwm); p.lfoPitch = f (iLp); p.lfoVcf = f (iLv); p.modToVcf = b (iModDest);
    p.breathVcf = b (iBvcf); p.breathVca = b (iBvca); p.breathPitch = b (iBpit); p.volume = f (iVol); p.speaker = b (iSpk);
    p.chorus = b (iCho); p.chorusMix = f (iChoMix); p.delay = b (iDly); p.delayTime = f (iDlyT); p.delayFeedback = f (iDlyF); p.delayMix = f (iDlyM);
    return p;
}

void Xs01Processor::setParam (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

const juce::String Xs01Processor::getProgramName (int i)
{
    return juce::isPositiveAndBelow (i, getNumPrograms()) ? juce::String (i < xs01::kBankSize ? "A" : "B") + " " + xs01::presets()[(size_t) i].name : juce::String();
}

void Xs01Processor::loadPreset (int index)
{
    index = juce::jlimit (0, getNumPrograms() - 1, index);
    currentPreset = index;
    const auto& p = xs01::presets()[(size_t) index].p;
    // un preset pone todos los mandos en su sitio; el volumen, la salida y la prioridad son del usuario
    const std::pair<int, float> all[] = {
        { iMode, p.poly }, { iFeet, (float) p.feet }, { iWave, (float) p.wave }, { iTune, p.tune }, { iGlissOn, p.glissOn }, { iGliss, p.gliss },
        { iCut, p.cutoff }, { iRes, p.reso }, { iEg, p.vcfEg }, { iSlope, p.slope24 }, { iVcaEg, p.vcaEg }, { iA, p.a }, { iD, p.d }, { iS, p.s }, { iR, p.r },
        { iLs, p.lfoSpeed }, { iPwm, p.lfoSpeed }, { iLp, p.lfoPitch }, { iLv, p.lfoVcf }, { iModDest, p.modToVcf }, { iBvcf, p.breathVcf }, { iBvca, p.breathVca }, { iBpit, p.breathPitch },
        { iCho, p.chorus }, { iChoMix, p.chorusMix }, { iDly, p.delay }, { iDlyT, p.delayTime }, { iDlyF, p.delayFeedback }, { iDlyM, p.delayMix } };
    for (auto& [i, v] : all) setParam (kIds[i], v);
}

// cambio de programa y perillas MIDI: los parametros se mueven desde el hilo de mensajes
void Xs01Processor::handleAsyncUpdate()
{
    if (const int p = pendingProgram.exchange (-1); p >= 0) loadPreset (p);
    for (size_t i = 0; i < pendingKnob.size(); ++i)
        if (const int v = pendingKnob[i].exchange (-1); v >= 0) setParam (kKnobs[i], (float) v / 127.0f);
}

void Xs01Processor::applyMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn()) engine.noteOn (m.getNoteNumber());
    else if (m.isNoteOff()) engine.noteOff (m.getNoteNumber());
    else if (m.isPitchWheel()) bend = juce::jlimit (-1.0f, 1.0f, (float) (m.getPitchWheelValue() - 8192) / 8191.0f);
    else if (m.isChannelPressure()) { breath = (float) m.getChannelPressureValue() / 127.0f; breathSeen = true; }
    else if (m.isAftertouch()) { breath = (float) m.getAfterTouchValue() / 127.0f; breathSeen = true; }
    else if (m.isProgramChange()) { if (m.getProgramChangeNumber() < getNumPrograms()) { pendingProgram = m.getProgramChangeNumber(); triggerAsyncUpdate(); } }
    else if (m.isController())
    {
        const int cc = m.getControllerNumber(), v = m.getControllerValue();
        if (cc == 1) mod = (float) v / 127.0f;
        else if (cc == 2) { breath = (float) v / 127.0f; breathSeen = true; }
        else if (cc == 64) engine.sustain (v >= 64);
        else if (cc == 120 || cc == 123) engine.allNotesOff();
        else if (cc >= 70 && cc <= 77) { pendingKnob[(size_t) (cc - 70)] = v; triggerAsyncUpdate(); }
    }
    engine.setBend (bend.load());
    engine.setMod (mod.load());
    engine.setBreath (breath.load());
}

void Xs01Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    buffer.clear();
    keyboard.processNextMidiBuffer (midi, 0, n, true);
    if (! poweredOn.load())
    {
        if (wasOn) { engine.reset(); wasOn = false; }
        midi.clear();
        return;
    }
    wasOn = true;
    engine.setParams (readParams());
    engine.setBend (bend.load());
    engine.setMod (mod.load());
    engine.setBreath (breath.load());
    float* l = buffer.getWritePointer (0);
    float* r = buffer.getWritePointer (juce::jmin (1, buffer.getNumChannels() - 1));
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (pos, n, meta.samplePosition);
        if (at > pos) { engine.render (l + pos, r + pos, at - pos); pos = at; }
        const auto m = meta.getMessage();
        if (m.isNoteOn()) recorder.note (m.getNoteNumber(), m.getVelocity(), at);
        applyMidi (m);
    }
    if (pos < n) engine.render (l + pos, r + pos, n - pos);
    midi.clear();
    recorder.process (buffer);
}

void Xs01Processor::getStateInformation (juce::MemoryBlock& dest)
{
    auto t = apvts.copyState();
    t.setProperty ("preset", currentPreset.load(), nullptr);
    if (auto xml = t.createXml()) copyXmlToBinary (*xml, dest);
}

void Xs01Processor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto t = juce::ValueTree::fromXml (*xml);
        currentPreset = juce::jlimit (0, getNumPrograms() - 1, (int) t.getProperty ("preset", 0));
        apvts.replaceState (t);
    }
}

juce::AudioProcessorEditor* Xs01Processor::createEditor() { return makeXs01Editor (*this); }

#if ! defined (XS01_EMBEDDED)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Xs01Processor(); }
#endif
