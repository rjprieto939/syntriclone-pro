#pragma once
#include "seq/Sequencer.h"

/** Importar kits a los pads de la MPC:
    - programas de MPC (.xpm: XML de MPC 2.x y JSON de MPC 3.9+) de expansiones instaladas,
    - carpetas de samples (expansiones de Native Instruments / packs gratuitos) con mapeo automatico
      por nombre (kick, snare, clap, hat, tom, crash...),
    - kits "estilo" de cajas de ritmos clasicas sintetizados (sin samples con derechos). */
namespace syntri::seq
{
    struct KitImportResult { int loaded = 0; juce::StringArray missing; juce::String name; };

    /** Papel de un sample por su nombre (-1 = desconocido): 0 bombo, 1 caja, 2 charles cerrado,
        3 charles abierto, 4 palmada, 5 aro, 6 tom grave, 7 tom medio, 8 tom agudo, 9 crash, 10 ride,
        11 percusion, 12 shaker, 13 cencerro, 14 bajo 808, 15 fx / vox. */
    int roleFromName (const juce::String& fileName);

    /** Carga un programa de MPC (.xpm) en los pads desde firstPad. */
    KitImportResult importMpcProgram (SequencerEngine&, const juce::File& xpm, juce::AudioFormatManager&, int firstPad = 0);
    /** Carga una carpeta de samples en 16 pads (desde firstPad) ordenados por papel (bombo en A01...). */
    KitImportResult importFolderKit (SequencerEngine&, const juce::File& folder, juce::AudioFormatManager&, int firstPad = 0);

    /** Kits "estilo" de cajas de ritmos clasicas (sintetizados con el color de cada maquina). */
    juce::StringArray classicKitNames();
    void loadClassicKit (SequencerEngine&, int index, int firstPad);

    /** Carpetas donde suelen instalarse las expansiones (Akai MPC, Native Instruments...) + las del usuario. */
    juce::Array<juce::File> expansionFolders();
    juce::File expansionFoldersFile();
    /** Programas .xpm encontrados en las carpetas de expansiones (hasta 'limit'). */
    juce::Array<juce::File> findMpcPrograms (int limit = 2000);

    /** Carpeta donde se instalan los paquetes .xpn (Documentos/XStudio/Expansiones). */
    juce::File userExpansionsDir();
    /** Nombre de la expansion a la que pertenece un archivo (lee Expansion.xml si lo hay; si no, la carpeta). */
    juce::String expansionNameFor (const juce::File&);
    /** Busqueda profunda en todos los discos (como el escaner de plugins): carpetas "Expansions",
        carpetas con Expansion.xml o con programas .xpm, y paquetes .xpn. Devuelve las carpetas raiz. */
    juce::Array<juce::File> discoverExpansionRoots (std::atomic<bool>* cancel = nullptr, std::atomic<int>* progress = nullptr,
                                                    const juce::Array<juce::File>& roots = {}, int maxDepth = 5);
    /** Instala un paquete de expansion .xpn (es un zip) en userExpansionsDir(). */
    bool installXpn (const juce::File& xpn, juce::File& installedTo, juce::String& error);
    /** Agrega carpetas a la lista guardada de carpetas de expansiones (sin repetir). */
    void addExpansionFolders (const juce::Array<juce::File>&);
}
