#pragma once
// Base de los inserts nativos (parametros y AudioPluginInstance). Compartida por NativeInserts.cpp y ProInserts.cpp.
#include "fx/NativeInserts.h"

namespace syntri::fx
{
using namespace juce;

/** Parametro de un insert nativo (flotante o lista), compatible con AudioPluginInstance. */
class NParam : public AudioPluginInstance::HostedParameter
{
public:
    NParam (String i, String n, NormalisableRange<float> r, float def, String unit, StringArray ch = {})
        : id (std::move (i)), name (std::move (n)), range (r), label (std::move (unit)), choices (std::move (ch))
    {
        defNorm = choices.isEmpty() ? range.convertTo0to1 (def) : def;
        value = defNorm;
    }
    String getParameterID() const override { return id; }
    float getValue() const override { return value.load(); }
    void setValue (float v) override { value = jlimit (0.0f, 1.0f, v); }
    float getDefaultValue() const override { return defNorm; }
    String getName (int maxLen) const override { return name.substring (0, maxLen); }
    String getLabel() const override { return label; }
    int getNumSteps() const override { return choices.isEmpty() ? AudioProcessor::getDefaultNumParameterSteps() : choices.size(); }
    bool isDiscrete() const override { return ! choices.isEmpty(); }
    StringArray getAllValueStrings() const override { return choices; }
    String getText (float v, int) const override
    {
        if (! choices.isEmpty())
            return choices[jlimit (0, choices.size() - 1, roundToInt (v * (choices.size() - 1)))];
        const float x = range.convertFrom0to1 (v);
        return String (x, std::abs (x) < 10.0f ? 2 : 1);
    }
    float getValueForText (const String& t) const override
    {
        if (! choices.isEmpty())
            return choices.size() > 1 ? (float) jmax (0, choices.indexOf (t)) / (choices.size() - 1) : 0.0f;
        return range.convertTo0to1 (jlimit (range.start, range.end, t.getFloatValue()));
    }
    float real() const
    {
        if (! choices.isEmpty())
            return (float) jlimit (0, choices.size() - 1, roundToInt (value.load() * (choices.size() - 1)));
        return range.convertFrom0to1 (value.load());
    }
    float toNorm (float r) const
    {
        if (! choices.isEmpty())
            return choices.size() > 1 ? jlimit (0.0f, 1.0f, r / (choices.size() - 1)) : 0.0f;
        return range.convertTo0to1 (jlimit (range.start, range.end, r));
    }

private:
    String id, name;
    NormalisableRange<float> range;
    String label;
    StringArray choices;
    float defNorm = 0.0f;
    std::atomic<float> value { 0.0f };
};

// ======================================================================
// Base: insert nativo como AudioPluginInstance (va en los mismos racks que los VST3)
// ======================================================================
class NativeInsert : public AudioPluginInstance
{
public:
    NativeInsert (String id, String nm, String cat)
        : AudioPluginInstance (BusesProperties().withInput ("Entrada", AudioChannelSet::stereo(), true)
                                                .withOutput ("Salida", AudioChannelSet::stereo(), true)),
          insertId (std::move (id)), displayName (std::move (nm)), category (std::move (cat)) {}

    const String getName() const override { return displayName; }
    void fillInPluginDescription (PluginDescription& d) const override
    {
        d.name = d.descriptiveName = displayName;
        d.pluginFormatName = nativeFormatName;
        d.category = category;
        d.manufacturerName = "SyntriClone";
        d.version = "1.0";
        d.fileOrIdentifier = "native:" + insertId;
        d.uniqueId = d.deprecatedUid = insertId.hashCode();
        d.isInstrument = false;
        d.numInputChannels = d.numOutputChannels = 2;
    }
    void prepareToPlay (double sr, int bs) override { rate = sr; block = jmax (16, bs); prepare(); }
    void releaseResources() override {}
    void processBlock (AudioBuffer<float>& b, MidiBuffer&) override
    {
        ScopedNoDenormals nd;
        if (b.getNumChannels() == 0 || b.getNumSamples() == 0) return;
        const float pi = b.getMagnitude (0, b.getNumSamples());
        if (pi > inPeak.load()) inPeak = pi;
        process (b);
        const float po = b.getMagnitude (0, b.getNumSamples());
        if (po > outPeak.load()) outPeak = po;
    }
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
        return in == out && (out == AudioChannelSet::stereo() || out == AudioChannelSet::mono());
    }
    double getTailLengthSeconds() const override { return tail; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    /** Frontal de equipo real (InsertEditor.cpp). */
    AudioProcessorEditor* createEditor() override;
    const String& getCategory() const noexcept { return category; }
    const String& getInsertId() const noexcept { return insertId; }
    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f };   // medidores del frontal
    bool hasEditor() const override { return true; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return {}; }
    void changeProgramName (int, const String&) override {}
    void getStateInformation (MemoryBlock& mb) override
    {
        XmlElement x ("NATIVE");
        for (auto& [id, p] : params)
            x.setAttribute (id, (double) p->getValue());
        copyXmlToBinary (x, mb);
    }
    void setStateInformation (const void* d, int n) override
    {
        if (auto x = getXmlFromBinary (d, n))
            for (auto& [id, p] : params)
                if (x->hasAttribute (id))
                    p->setValueNotifyingHost ((float) x->getDoubleAttribute (id));
    }

    /** Valor real de un parametro (para editores propios). */
    float realValue (const String& pid) const { return v (pid); }
    NParam* param (const String& pid) const { auto it = params.find (pid); return it == params.end() ? nullptr : it->second; }
    double getRate() const noexcept { return rate; }

protected:
    String insertId, displayName, category;
    double rate = 44100.0, tail = 0.0;
    int block = 512;
    std::map<String, NParam*> params;

    void addFloat (const String& id, const String& name, float mn, float mx, float def, float skewMid = 0.0f, const String& unit = {})
    {
        NormalisableRange<float> r (mn, mx);
        if (skewMid > mn && skewMid < mx) r.setSkewForCentre (skewMid);
        auto p = std::make_unique<NParam> (id, name, r, def, unit);
        params[id] = p.get();
        addHostedParameter (std::move (p));
    }
    void addChoice (const String& id, const String& name, const StringArray& items, int def)
    {
        auto p = std::make_unique<NParam> (id, name, NormalisableRange<float> (0.0f, 1.0f),
                                           items.size() > 1 ? (float) def / (items.size() - 1) : 0.0f, String(), items);
        params[id] = p.get();
        addHostedParameter (std::move (p));
    }
    float v (const String& id) const
    {
        auto it = params.find (id);
        return it == params.end() ? 0.0f : it->second->real();
    }
    virtual void prepare() = 0;
    virtual void process (AudioBuffer<float>&) = 0;
};


inline float dbToGain (float db) { return Decibels::decibelsToGain (db, -120.0f); }
}
