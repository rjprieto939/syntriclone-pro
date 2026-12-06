#pragma once
#include <JuceHeader.h>

/** Carpeta unica de proyectos de XStudio: todos los proyectos (Crear, Multipista, exportaciones y
    copias automaticas) quedan en el mismo sitio.
    - Version instalada: Documentos\XStudio\Proyectos (el instalador la crea y pone un acceso
      directo "Proyectos de XStudio" en el menu Inicio; Archivos de programa no se puede escribir).
    - Version portable (el .zip trae la carpeta Proyectos junto al .exe): <carpeta del .exe>\Proyectos,
      asi los proyectos viajan con el programa. */
namespace syntri::projects
{
    inline bool isWritableDir (const juce::File& d)
    {
        if (! d.isDirectory()) return false;
        auto probe = d.getChildFile (".xstudio_write_test");
        const bool ok = probe.replaceWithText ("ok");
        probe.deleteFile();
        return ok;
    }

    inline juce::File root()
    {
        static const juce::File r = [] {
            const auto exeDir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
            const auto pf = exeDir.getFullPathName().toLowerCase();
            const bool underProgramFiles = pf.contains ("program files") || pf.contains ("programdata");
            juce::File d;
           #if JUCE_WINDOWS
            // la version portable trae su carpeta Proyectos junto al .exe
            if (! underProgramFiles && exeDir.getChildFile ("Proyectos").isDirectory() && isWritableDir (exeDir.getChildFile ("Proyectos")))
                d = exeDir.getChildFile ("Proyectos");
           #else
            juce::ignoreUnused (underProgramFiles);
           #endif
            if (d == juce::File())
                d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("XStudio").getChildFile ("Proyectos");
            d.createDirectory();
            return d;
        }();
        return r;
    }

    /** Subcarpeta por modo: "Crear", "Multipista", "Exportaciones", "Autoguardado". */
    inline juce::File dir (const juce::String& kind)
    {
        auto d = root().getChildFile (kind);
        d.createDirectory();
        return d;
    }

    /** Nombre libre (Beat 1, Beat 2...) dentro de la carpeta. */
    inline juce::File freshName (const juce::File& folder, const juce::String& base, const juce::String& ext)
    {
        for (int i = 1; i < 10000; ++i)
        {
            auto f = folder.getChildFile (base + " " + juce::String (i) + ext);
            if (! f.exists()) return f;
        }
        return folder.getNonexistentChildFile (base, ext);
    }
}
