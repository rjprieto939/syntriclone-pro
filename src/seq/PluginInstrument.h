#pragma once
#include "seq/Instruments.h"
#include "seq/PluginSafety.h"
#include "ui/InAppWindow.h"

namespace syntri::seq
{
    /** Instrumento VST3 (VSTi) como canal del secuenciador. Los eventos llegan entre tramos de render,
        asi que se entregan en la muestra 0 del siguiente tramo: exactos a la muestra. */
    class PluginInstrument : public Instrument
    {
    public:
        explicit PluginInstrument (std::unique_ptr<juce::AudioPluginInstance> p) : plugin (std::move (p)) {}
        ~PluginInstrument() override { editor.reset(); }

        juce::String getTypeName() const override { return "VSTi: " + plugin->getName(); }
        void prepare (double rate, int maxBlock) override
        {
            const juce::ScopedLock sl (lock);
            if (faulted) return;
            juce::PluginDescription d; plugin->fillInPluginDescription (d);
            pluginsafety::Marker mk ("preparar", d);
            if (! pluginsafety::guarded ([&] {
                    plugin->releaseResources();
                    plugin->setRateAndBufferSizeDetails (rate, maxBlock);
                    plugin->prepareToPlay (rate, maxBlock);
                }))
                markFaulted();
            work.setSize (juce::jmax (2, plugin->getTotalNumOutputChannels(), plugin->getTotalNumInputChannels()), maxBlock);
            blockSize = maxBlock;
        }
        void noteOn (int note, int velocity, int) override { pending.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) juce::jlimit (1, 127, velocity)), 0); }
        void noteOff (int note) override { pending.addEvent (juce::MidiMessage::noteOff (1, note), 0); }
        void allNotesOff() override { pending.addEvent (juce::MidiMessage::allNotesOff (1), 0); }
        void pitchBend (float semis) override
        {
            pending.addEvent (juce::MidiMessage::pitchWheel (1, juce::jlimit (0, 16383, 8192 + juce::roundToInt (semis / 2.0f * 8192.0f))), 0);
        }
        void controller (int cc, int value) override { pending.addEvent (juce::MidiMessage::controllerEvent (1, cc, value), 0); }
        void render (juce::AudioBuffer<float>& out, int start, int n) override
        {
            const juce::ScopedTryLock sl (lock);
            if (! sl.isLocked() || faulted) { pending.clear(); return; }
            for (int pos = 0; pos < n; pos += blockSize)
            {
                const int len = juce::jmin (blockSize, n - pos);
                juce::AudioBuffer<float> buf (work.getArrayOfWritePointers(), work.getNumChannels(), len);
                buf.clear();
                if (! pluginsafety::guarded ([&] { plugin->processBlock (buf, pending); }))
                {
                    // el plugin fallo procesando: se silencia en lugar de cerrar la aplicacion
                    markFaulted();
                    pending.clear();
                    return;
                }
                pending.clear();
                const int outs = plugin->getTotalNumOutputChannels();
                for (int ch = 0; ch < 2 && outs > 0; ++ch)
                    out.addFrom (juce::jmin (ch, out.getNumChannels() - 1), start + pos, buf, juce::jmin (ch, outs - 1), 0, len);
            }
        }
        juce::AudioPluginInstance& getPlugin() { return *plugin; }
        /** El plugin fallo (se silencio para no cerrar la aplicacion). */
        bool hasFaulted() const { return faulted.load(); }
        static juce::StringArray& faultLog() { static juce::StringArray s; return s; }
        static juce::SpinLock& faultLock() { static juce::SpinLock l; return l; }
        void showEditor()
        {
            if (editor == nullptr)
            {
                struct W : InAppWindow
                {
                    W (juce::AudioPluginInstance& p) : InAppWindow (p.getName(), nullptr, true, nullptr, false)
                    {
                        juce::AudioProcessorEditor* ed = nullptr;
                        juce::PluginDescription d; p.fillInPluginDescription (d);
                        pluginsafety::Marker mk ("abrir la ventana de", d);
                        if (! pluginsafety::guarded ([&] { ed = p.hasEditor() ? p.createEditorIfNeeded() : nullptr; }))
                            ed = nullptr;
                        setContent (ed != nullptr ? ed : new juce::GenericAudioProcessorEditor (p));
                        if (auto* par = getParentComponent()) setCentrePosition (par->getLocalBounds().getCentre());
                    }
                    void closeButtonPressed() override { setVisible (false); }
                };
                editor = std::make_unique<W> (*plugin);
            }
            editor->setVisible (true);
            editor->toFront (true);
        }

    private:
        void markFaulted()
        {
            if (faulted.exchange (true)) return;
            const juce::SpinLock::ScopedLockType l (faultLock());
            faultLog().add (plugin->getName());
        }
        std::atomic<bool> faulted { false };
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        std::unique_ptr<juce::Component> editor;   // ventana interna del VSTi
        juce::AudioBuffer<float> work;
        juce::MidiBuffer pending;
        juce::CriticalSection lock;
        int blockSize = 512;
    };
}
