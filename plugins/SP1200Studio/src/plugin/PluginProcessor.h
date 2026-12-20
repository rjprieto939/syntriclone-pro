// SP1200-Studio - procesador (VST3 / Standalone).
// Buses como la maquina: Mix Out estereo + 8 salidas individuales (Channel 1-8) + entrada para samplear.
// Fase 1: carpeta del usuario y validacion de la EPROM / disco del sistema; el audio llega con el
// motor de sonido (fase 3), cuando el sistema operativo real ya corra en el Z80.
#pragma once

#include "hardware/RomSet.h"

#include <JuceHeader.h>

class Sp1200Processor final : public juce::AudioProcessor
{
public:
    Sp1200Processor();

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "SP1200-Studio"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    // Carpeta del usuario con la EPROM y el disco del sistema (se recuerda entre sesiones).
    juce::File romFolder() const;
    void setRomFolder (const juce::File& f);
    sp1200::RomSet scanRoms() const;

private:
    static BusesProperties makeBuses();
    std::unique_ptr<juce::PropertiesFile> settings;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Sp1200Processor)
};
