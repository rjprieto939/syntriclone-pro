#include "plugin/PluginProcessor.h"
#include "plugin/PluginEditor.h"

juce::AudioProcessor::BusesProperties Sp1200Processor::makeBuses()
{
    {
        auto b = BusesProperties()
                     .withInput ("Sample In", juce::AudioChannelSet::stereo(), true)
                     .withOutput ("Mix Out", juce::AudioChannelSet::stereo(), true);
        for (int ch = 1; ch <= 8; ++ch)
            b = b.withOutput ("Channel " + juce::String (ch), juce::AudioChannelSet::mono(), false);
        return b;
    }
}

Sp1200Processor::Sp1200Processor() : AudioProcessor (makeBuses())
{
    juce::PropertiesFile::Options o;
    o.applicationName = "SP1200-Studio";
    o.filenameSuffix = ".settings";
    o.folderName = "SP1200-Studio";
    o.osxLibrarySubFolder = "Application Support";
    settings = std::make_unique<juce::PropertiesFile> (o);
}

bool Sp1200Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < l.outputBuses.size(); ++i)
        if (! l.outputBuses[i].isDisabled() && l.outputBuses[i] != juce::AudioChannelSet::mono()) return false;
    return l.inputBuses.isEmpty() || l.getMainInputChannelSet().isDisabled() || l.getMainInputChannelSet().size() <= 2;
}

void Sp1200Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    buffer.clear();   // el motor de sonido de la SP-1200 se conecta en la fase 3
    midi.clear();
}

juce::File Sp1200Processor::romFolder() const { return juce::File (settings->getValue ("romFolder")); }

void Sp1200Processor::setRomFolder (const juce::File& f)
{
    settings->setValue ("romFolder", f.getFullPathName());
    settings->saveIfNeeded();
}

sp1200::RomSet Sp1200Processor::scanRoms() const
{
    const auto f = romFolder();
    if (! f.isDirectory()) return {};
    return sp1200::RomSet::scan (std::filesystem::path (f.getFullPathName().toStdString()));
}

juce::AudioProcessorEditor* Sp1200Processor::createEditor() { return new Sp1200Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Sp1200Processor(); }
