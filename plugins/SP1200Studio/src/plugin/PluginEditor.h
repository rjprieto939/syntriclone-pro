// SP1200-Studio - ventana. Fase 1: elegir la carpeta con la EPROM y el disco del sistema y validarlos
// (SHA1/CRC32). La interfaz fotorrealista de la maquina llega en la fase 4 (carpeta src/gui).
#pragma once

#include "plugin/PluginProcessor.h"

class Sp1200Editor final : public juce::AudioProcessorEditor
{
public:
    explicit Sp1200Editor (Sp1200Processor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void refresh();
    Sp1200Processor& proc;
    juce::TextButton folderButton { "Elegir la carpeta de la SP-1200..." };
    juce::TextEditor report;
    std::unique_ptr<juce::FileChooser> chooser;
};
