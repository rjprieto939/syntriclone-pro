#include "plugin/MixerProcessor.h"
using namespace desk;
juce::AudioProcessorValueTreeState::ParameterLayout MixerProcessor::layout() { juce::AudioProcessorValueTreeState::ParameterLayout l; addParameters (l); for (int t = 1; t <= 16; ++t) l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID ("src" + juce::String (t), 1), "Pista " + juce::String (t) + " de cinta graba de", sources(), 0)); return l; }
juce::AudioProcessor::BusesProperties MixerProcessor::buses (bool all)
{
    BusesProperties b; for (int i = 0; i < 8; ++i) b = b.withInput ("Canales " + juce::String (i * 2 + 1) + "-" + juce::String (i * 2 + 2), juce::AudioChannelSet::stereo(), all || i == 0); const auto s = juce::AudioChannelSet::stereo(); return b.withOutput ("MAIN MIX", s, true).withOutput ("SUB 1-2", s, false).withOutput ("SUB 3-4", s, false).withOutput ("CONTROL ROOM", s, false);
}
MixerProcessor::MixerProcessor (bool inside, std::shared_ptr<xstudio::CableData> own) : AudioProcessor (buses (juce::PluginHostType::getPluginLoadedAs() == wrapperType_Standalone && ! inside)), apvts (*this, nullptr, "MIX1604", layout()), embedded (inside), line (false, std::move (own)) { reader.attach (apvts); for (int t = 0; t < 16; ++t) source[t] = apvts.getRawParameterValue ("src" + juce::String (t + 1)); }
bool MixerProcessor::isBusesLayoutSupported (const BusesLayout& l) const { for (const auto* list : { &l.inputBuses, &l.outputBuses }) for (int i = 0; i < list->size(); ++i) { const auto& s = list->getReference (i); if (s != juce::AudioChannelSet::stereo() && ! (s.isDisabled() && (i > 0 || list == &l.inputBuses))) return false; } return true; }
void MixerProcessor::prepareToPlay (double sr, int n) { const juce::ScopedLock l (audioLock); block = juce::jmax (64, n); mix.prepare (sr, block); for (auto* b : { &ins, &back, &directs, &card }) b->setSize (16, block); subs.setSize (6, block); room.setSize (2, block); cardReady = 0; recorder.prepare (sr); }
void MixerProcessor::hostInput (const float* const* in, int channels, int n) { const bool fits = n <= card.getNumSamples(); for (int c = 0; c < 16; ++c) { cardOn[c] = fits && c < channels && in[c] != nullptr; if (cardOn[c]) card.copyFrom (c, 0, in[c], n); } cardReady = n; }
void MixerProcessor::processBlock (juce::AudioBuffer<float>& io, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd; midi.clear(); const int total = io.getNumSamples(); const juce::ScopedTryLock l (audioLock); if (! l.isLocked() || ! power.load() || total == 0) { io.clear(); return; }
    const bool wire = line.ready (getSampleRate()); mix.set (reader.read());
    for (int at = 0; at < total; at += block)
    {
        const int n = juce::jmin (block, total - at); const float *in[16] {}, *feed[16]; float *tmp[16], *direct[16]; bool on[16] {}; for (int c = 0; c < 16; ++c) { tmp[c] = back.getWritePointer (c); direct[c] = directs.getWritePointer (c); } const auto from = wire ? line.read (tmp, on, n) : -1;
        for (int c = 0; c < 16; ++c)
        {
            const float* s = nullptr; if (embedded) { if (cardOn[c] && at + n <= cardReady) s = card.getReadPointer (c, at); } else if (c / 2 < getBusCount (true)) if (const auto* b = getBus (true, c / 2); b != nullptr && b->isEnabled()) if (const int ch = getChannelIndexInProcessBlockBuffer (true, c / 2, c % 2); ch < io.getNumChannels()) s = io.getReadPointer (ch, at);
            if (s != nullptr) { ins.copyFrom (c, 0, s, n); in[c] = ins.getReadPointer (c); } feed[c] = reader.tape (c) ? (from >= 0 && on[c] ? tmp[c] : nullptr) : in[c];
        }
        Outs o; for (int k = 0; k < 2; ++k) { o.main[k] = subs.getWritePointer (4 + k); o.room[k] = room.getWritePointer (k); } for (int k = 0; k < 4; ++k) o.sub[k] = subs.getWritePointer (k); mix.process (feed, direct, o, nullptr, nullptr, n);
        if (wire) { const float* send[16]; for (int t = 0; t < 16; ++t) { const int s = (int) source[t]->load(); send[t] = s == 0 ? direct[t] : s < 7 ? subs.getReadPointer (s - 1) : nullptr; } if (from >= 0) line.data()->mixedFrom = from - (juce::int64) line.written(); line.write (send, n); }
        for (int ch = 0; ch < io.getNumChannels(); ++ch) io.clear (ch, at, n); auto give = [&] (int bus, const juce::AudioBuffer<float>& b, int first) { if (bus >= getBusCount (false)) return; if (const auto* q = getBus (false, bus); q == nullptr || ! q->isEnabled()) return; for (int k = 0; k < 2; ++k) if (const int ch = getChannelIndexInProcessBlockBuffer (false, bus, k); ch < io.getNumChannels()) io.copyFrom (ch, at, b, first + k, 0, n); };
        if (embedded || wrapperType == wrapperType_Standalone || mix.anySolo()) give (0, room, 0); else give (0, subs, 4); give (1, subs, 0); give (2, subs, 2); give (3, room, 0);      // en el DAW sale MAIN; suelta o en XStudio, lo que oye la sala
    }
    cardReady = 0; recorder.process (io); if (wire) { const auto t = line.data()->takes.load(); if (! takesKnown) { takeSeen = t; takesKnown = true; } else if (t != takeSeen.load()) triggerAsyncUpdate(); }
}
// la grabadora acabo una toma o cargo sonidos: esos canales pasan a escuchar la cinta
void MixerProcessor::handleAsyncUpdate()
{
    auto* d = line.data(); if (d == nullptr) return; const auto t = d->takes.load(); if (t == takeSeen.load()) return; takeSeen = t; const auto m = d->takeMask.load(); for (int c = 0; c < 16; ++c) if (m >> c & 1) { const juce::String n (c + 1); put ("tape" + n, 1); if (m & 0x10000u) put ("pan" + n, d->takePan[c].load()); }
}
void MixerProcessor::allToZero() { for (auto* p : getParameters()) if (auto* q = dynamic_cast<juce::AudioProcessorParameterWithID*> (p); q != nullptr && ! q->paramID.startsWith ("tape") && ! q->paramID.startsWith ("src")) q->setValueNotifyingHost (q->getDefaultValue()); }
void MixerProcessor::getStateInformation (juce::MemoryBlock& d) { if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, d); }
void MixerProcessor::setStateInformation (const void* d, int n) { if (auto x = getXmlFromBinary (d, n); x != nullptr && x->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*x)); }
juce::AudioProcessorEditor* MixerProcessor::createEditor() { return makeMixerEditor (*this); }
#if ! defined (B16_EMBEDDED)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MixerProcessor(); }
#endif
