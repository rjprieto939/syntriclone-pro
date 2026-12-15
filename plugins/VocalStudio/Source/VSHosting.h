#pragma once
#include "VSEngine.h"

namespace vs
{
    /** Dos ranuras de insercion para plugins VST3 externos dentro de la cadena (Auto-Tune externo, compresores,
        reverbs...). Se escanean las carpetas VST3 del sistema; la carga se hace en el hilo de mensajes y el
        cambio al hilo de audio es sin bloqueo (try-lock). */
    class SlotHost : public ExternalSlot
    {
    public:
        SlotHost();
        ~SlotHost() override;
        void prepare (double sampleRate, int maxBlock);
        void processSlot (int slot, juce::AudioBuffer<float>&, int n) override;

        juce::KnownPluginList& known() { return list; }
        /** Escanea las carpetas VST3 (hilo de mensajes). Devuelve cuantos plugins hay en la lista. */
        int scan (std::function<void (const juce::String&)> progress = {});
        bool load (int slot, const juce::PluginDescription&, juce::String& error);
        void unload (int slot);
        juce::String slotName (int slot) const;
        juce::AudioPluginInstance* instance (int slot) const { return inst[(size_t) juce::jlimit (0, 1, slot)].get(); }
        void showEditor (int slot);
        /** Estado (que plugin y su estado interno) para guardar en el proyecto. */
        juce::String getState() const;
        void setState (const juce::String&);

    private:
        juce::AudioPluginFormatManager formats;
        juce::KnownPluginList list;
        std::array<std::unique_ptr<juce::AudioPluginInstance>, 2> inst;
        std::array<juce::AudioBuffer<float>, 2> scratch;
        juce::MidiBuffer midi;
        juce::SpinLock lock;
        double sr = 44100; int block = 512;
        std::array<std::unique_ptr<juce::DocumentWindow>, 2> windows;
        juce::File listFile() const;
    };
}
