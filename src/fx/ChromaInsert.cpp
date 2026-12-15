#include "fx/ChromaInsert.h"
#include "fx/NativeInsertBase.h"
#include "ChromaEditor.h"

namespace syntri::fx
{
using namespace juce;

namespace
{
class ChromaInsert final : public NativeInsert, public chroma::Host
{
public:
    ChromaInsert() : NativeInsert ("chroma", "ChromaSuite (multiefecto de 4 modulos)", "Multiefecto")
    {
        for (auto& s : chroma::paramSpecs())
        {
            if (s.isChoice()) addChoice (s.id, s.name, s.choices, (int) s.def);
            else addFloat (s.id, s.name, s.min, s.max, s.def, 0.0f, s.unit);
            ordered.push_back (params[s.id]);
        }
        values.resize (ordered.size());
        tail = 12.0;
        store.load();
        eng.requestParam = [this] (int i, float v) { setReal (i, v); };
    }

    chroma::Engine& engine() override { return eng; }
    chroma::Presets& presets() override { return store; }
    float getReal (int i) const override { return i >= 0 && i < (int) ordered.size() ? ordered[(size_t) i]->real() : 0.0f; }
    void setReal (int i, float v) override
    {
        if (i < 0 || i >= (int) ordered.size()) return;
        ordered[(size_t) i]->setValueNotifyingHost (ordered[(size_t) i]->toNorm (v));
    }
    void beginEdit (int i) override { if (i >= 0 && i < (int) ordered.size()) ordered[(size_t) i]->beginChangeGesture(); }
    void endEdit (int i) override { if (i >= 0 && i < (int) ordered.size()) ordered[(size_t) i]->endChangeGesture(); }

    AudioProcessorEditor* createEditor() override { return new chroma::Editor (*this, *this); }

    void getStateInformation (MemoryBlock& mb) override
    {
        XmlElement x ("NATIVE");
        for (auto& [id, p] : params) x.setAttribute (id, (double) p->getValue());
        x.setAttribute ("presetSlot", currentPreset);
        x.setAttribute ("presetName", currentPresetName);
        if (eng.gestureState() == chroma::Engine::gPlaying) x.setAttribute ("gesture", JSON::toString (eng.gestureToVar(), true));
        copyXmlToBinary (x, mb);
    }
    void setStateInformation (const void* d, int n) override
    {
        if (auto x = getXmlFromBinary (d, n))
        {
            for (auto& [id, p] : params)
                if (x->hasAttribute (id)) p->setValueNotifyingHost ((float) x->getDoubleAttribute (id));
            currentPreset = x->getIntAttribute ("presetSlot", 0);
            currentPresetName = x->getStringAttribute ("presetName", currentPresetName);
            if (x->hasAttribute ("gesture")) eng.gestureFromVar (JSON::parse (x->getStringAttribute ("gesture")));
            else eng.gestureClear();
        }
    }

protected:
    void prepare() override { eng.prepare (rate, block); }
    void process (AudioBuffer<float>& b) override
    {
        double bpm = 0, ppq = 0; bool playing = false;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                if (auto t = pos->getBpm()) bpm = *t;
                if (auto p = pos->getPpqPosition()) ppq = *p;
                playing = pos->getIsPlaying();
            }
        eng.setHostInfo (bpm, playing, ppq);
        for (size_t i = 0; i < ordered.size(); ++i) values[i] = ordered[i]->real();
        eng.process (b, values.data());
    }

private:
    chroma::Engine eng;
    chroma::Presets store;
    std::vector<NParam*> ordered;
    std::vector<float> values;
};
}

std::unique_ptr<AudioPluginInstance> makeChromaSuite() { return std::make_unique<ChromaInsert>(); }
}
