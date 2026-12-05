#include "core/PluginPresets.h"
#include "ui/InAppWindow.h"

namespace syntri::PluginPresets
{
using namespace juce;

File& rootOverride() { static File f; return f; }

File dirFor (const AudioPluginInstance& p)
{
    auto root = rootOverride() != File() ? rootOverride()
                                         : File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("SyntriClonePro").getChildFile ("Presets").getChildFile ("Plugins");
    return root.getChildFile (File::createLegalFileName (p.getPluginDescription().manufacturerName + " - " + p.getName()));
}

StringArray list (const AudioPluginInstance& p)
{
    StringArray names;
    for (auto& f : dirFor (p).findChildFiles (File::findFiles, false, "*.scfxp"))
        names.add (f.getFileNameWithoutExtension());
    names.sort (true);
    return names;
}

bool save (AudioPluginInstance& p, const String& name)
{
    MemoryBlock mb;
    p.getStateInformation (mb);
    auto dir = dirFor (p);
    dir.createDirectory();
    return dir.getChildFile (File::createLegalFileName (name.trim().isEmpty() ? String ("Preset") : name.trim()) + ".scfxp").replaceWithData (mb.getData(), mb.getSize());
}

bool load (AudioPluginInstance& p, const String& name)
{
    MemoryBlock mb;
    if (! dirFor (p).getChildFile (File::createLegalFileName (name) + ".scfxp").loadFileAsData (mb) || mb.isEmpty())
        return false;
    p.setStateInformation (mb.getData(), (int) mb.getSize());
    return true;
}

bool remove (const AudioPluginInstance& p, const String& name)
{
    return dirFor (p).getChildFile (File::createLegalFileName (name) + ".scfxp").deleteFile();
}

void addToMenu (PopupMenu& m, AudioPluginInstance& p, Component* parent, std::function<void()> onChanged)
{
    const auto names = list (p);
    m.addSectionHeader ("Mis presets");
    if (names.isEmpty())
        m.addItem ("(todavia no hay presets propios)", false, false, [] {});
    for (auto& n : names)
        m.addItem (n, [&p, n, onChanged] { if (load (p, n) && onChanged) onChanged(); });
    m.addSeparator();
    juce::ignoreUnused (parent);
    m.addItem ("Guardar preset actual...", [&p, onChanged] {
        auto* w = new InAppAlert ("Guardar preset de " + p.getName(), "Nombre del preset:", MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", "Mi preset");
        w->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([&p, w, onChanged] (int r) {
            if (r != 1) return;
            if (! save (p, w->getTextEditorContents ("name")))
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Guardar preset", "No se pudo guardar el preset.");
            else if (onChanged) onChanged();
        }), true);
    });
    if (! names.isEmpty())
    {
        PopupMenu del;
        for (auto& n : names)
            del.addItem (n, [&p, n] { remove (p, n); });
        m.addSubMenu ("Borrar preset propio", del);
    }
}
}
