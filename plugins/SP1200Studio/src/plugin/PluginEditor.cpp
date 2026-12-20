#include "plugin/PluginEditor.h"

Sp1200Editor::Sp1200Editor (Sp1200Processor& p) : AudioProcessorEditor (p), proc (p)
{
    folderButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Carpeta con la EPROM (.bin) y el disco del sistema (.img/.hfe)",
                                                       proc.romFolder().isDirectory() ? proc.romFolder()
                                                                                      : juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult().isDirectory()) { proc.setRomFolder (fc.getResult()); refresh(); }
                              });
    };
    addAndMakeVisible (folderButton);
    report.setMultiLine (true);
    report.setReadOnly (true);
    report.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
    addAndMakeVisible (report);
    setSize (720, 420);
    refresh();
}

void Sp1200Editor::refresh()
{
    const auto set = proc.scanRoms();
    juce::String t;
    t << "Carpeta: " << (proc.romFolder().isDirectory() ? proc.romFolder().getFullPathName() : juce::String ("(sin elegir)")) << "\n\n";
    t << juce::String (set.summary()) << "\n";
    for (const auto& r : set.roms)
        t << juce::String (r.path.filename().string()) << "  " << (int) r.size << " bytes  CRC32 "
          << juce::String::toHexString ((int) r.crc32).paddedLeft ('0', 8) << "  SHA1 " << juce::String (r.sha1)
          << (r.identified.empty() ? juce::String() : "\n    = " + juce::String (r.identified)) << "\n";
    report.setText (t, false);
}

void Sp1200Editor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff3a3d40));
    g.setColour (juce::Colour (0xffe8e4da));
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("SP1200-Studio", 16, 10, 400, 28, juce::Justification::left);
}

void Sp1200Editor::resized()
{
    folderButton.setBounds (16, 44, 300, 30);
    report.setBounds (16, 84, getWidth() - 32, getHeight() - 100);
}
