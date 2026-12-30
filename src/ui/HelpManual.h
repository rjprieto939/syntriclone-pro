#pragma once
#include "ui/Theme.h"

namespace syntri
{
    /** Manual integrado (Ayuda > Manual, F1): indice, buscador y capitulos. El texto esta en resources/manual.txt. */
    class HelpManual : public juce::Component
    {
    public:
        struct Data
        {
            std::function<juce::Image (int)> picture;                  // foto del panel de la maquina n
            std::function<const char* const* (int)> knobs;             // lo que mueve cada perilla de la MPK en la maquina n
            juce::String shortcuts;                                    // "nombre|tecla" por linea
        };
        explicit HelpManual (Data);
        ~HelpManual() override;
        void open (const juce::String& chapter);
        /** Abre el capitulo de la maquina n. */
        void openMachine (int n);
        void resized() override;
        void paint (juce::Graphics&) override;
        void search (const juce::String& text) { find.setText (text, juce::sendNotificationSync); }
    private:
        struct Block { enum Kind { title, heading, text, bullet, step, tip, warning, table, picture, knobs } kind; juce::String body; int number = 0; juce::StringArray cells; bool head = false; };
        struct Chapter { juce::String name; std::vector<Block> blocks; int machine = -1; juce::String plain; };
        struct Page; struct Index;
        Data data;
        std::vector<Chapter> chapters;
        int current = 0;
        juce::TextEditor find;
        juce::TextButton previous { "Anterior" }, next { "Siguiente" };
        std::unique_ptr<Index> index;
        std::unique_ptr<Page> page;
        juce::Viewport indexPort, pagePort;
        void parse (const juce::String&);
        void show (int chapter);
        static juce::String fold (const juce::String&);
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HelpManual)
    };
}
