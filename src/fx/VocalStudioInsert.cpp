#include "fx/VocalStudioInsert.h"
#include "fx/NativeInsertBase.h"
#include "VSPanel.h"

namespace syntri::fx
{
using namespace juce;

namespace
{
class VocalStudioInsert final : public NativeInsert, public vs::Host
{
public:
    VocalStudioInsert() : NativeInsert ("vocalstudio", "VocalStudio Pro (cadena vocal completa)", "Voz")
    {
        for (auto& s : vs::paramSpecs())
        {
            if (s.isChoice()) addChoice (s.id, s.name, s.choices, (int) s.def);
            else addFloat (s.id, s.name, s.min, s.max, s.def, s.skewMid, s.unit);
            ordered.push_back (params[s.id]);
        }
        values.resize (ordered.size());
        tail = 10.0;
        eng.slots = &slotHost;
    }

    float getReal (int i) const override { return i >= 0 && i < (int) ordered.size() ? ordered[(size_t) i]->real() : 0.0f; }
    void setReal (int i, float v) override { if (i >= 0 && i < (int) ordered.size()) ordered[(size_t) i]->setValueNotifyingHost (ordered[(size_t) i]->toNorm (v)); }
    void beginEdit (int i) override { if (i >= 0 && i < (int) ordered.size()) ordered[(size_t) i]->beginChangeGesture(); }
    void endEdit (int i) override { if (i >= 0 && i < (int) ordered.size()) ordered[(size_t) i]->endChangeGesture(); }
    vs::Engine& engine() override { return eng; }
    vs::SlotHost& slots() override { return slotHost; }

    AudioProcessorEditor* createEditor() override { return new vs::Editor (*this, *this); }

    void getStateInformation (MemoryBlock& mb) override
    {
        XmlElement x ("NATIVE");
        for (auto& [id, p] : params) x.setAttribute (id, (double) p->getValue());
        x.setAttribute ("extra", extraState());
        copyXmlToBinary (x, mb);
    }
    void setStateInformation (const void* d, int n) override
    {
        if (auto x = getXmlFromBinary (d, n))
        {
            for (auto& [id, p] : params) if (x->hasAttribute (id)) p->setValueNotifyingHost ((float) x->getDoubleAttribute (id));
            setExtraState (x->getStringAttribute ("extra"));
        }
    }

protected:
    void prepare() override
    {
        eng.prepare (rate, block);
        slotHost.prepare (rate, block);
        setLatencySamples (eng.latencySamples());
    }
    void process (AudioBuffer<float>& b) override
    {
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto t = pos->getBpm()) eng.setTempo (*t);
        for (size_t i = 0; i < ordered.size(); ++i) values[i] = ordered[i]->real();
        eng.process (b, values.data());
    }

private:
    vs::Engine eng;
    vs::SlotHost slotHost;
    std::vector<NParam*> ordered;
    std::vector<float> values;
};
}

std::unique_ptr<AudioPluginInstance> makeVocalStudio() { return std::make_unique<VocalStudioInsert>(); }
}
