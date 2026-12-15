#pragma once
#include "PMEngine.h"

namespace pm
{
    /** Lo que el panel necesita del procesador (VST3/Standalone o instrumento de XStudio). */
    class Host
    {
    public:
        virtual ~Host() = default;
        virtual float getReal (int index) const = 0;
        virtual void setReal (int index, float value) = 0;
        virtual void beginEdit (int) {}
        virtual void endEdit (int) {}
        virtual ProgramBank& bank() = 0;
        /** Teclado virtual y ruedas del panel (hilo de mensajes). */
        virtual void keyboardNote (int note, bool on) = 0;
        virtual void wheels (float pitch, float mod) = 0;
        virtual int activeVoices() const = 0;
        virtual float voiceLevel (int) const { return 0.0f; }
        virtual void captureChord() {}

        int program = 0;
        juce::String programName = "Memory Brass";
        bool edited = false;

        void applyProgram (const Program& p)
        {
            const auto& s = paramSpecs();
            const int keepMaster = paramIndex ("master"), keepOs = paramIndex ("oversampling");
            for (int i = 0; i < (int) s.size(); ++i)
            {
                if (i == keepMaster || i == keepOs) continue;   // volumen general y calidad no son parte del programa
                auto it = p.values.find (s[(size_t) i].id);
                setReal (i, it != p.values.end() ? it->second : s[(size_t) i].def);
            }
            programName = p.name;
            edited = false;
        }
        void loadProgram (int index)
        {
            program = juce::jlimit (0, ProgramBank::size - 1, index);
            applyProgram (bank().get (program));
        }
        Program snapshot (const juce::String& name) const
        {
            Program p; p.name = name;
            const auto& s = paramSpecs();
            for (int i = 0; i < (int) s.size(); ++i) p.values[s[(size_t) i].id] = getReal (i);
            return p;
        }
        void storeProgram (int index, const juce::String& name)
        {
            program = juce::jlimit (0, ProgramBank::size - 1, index);
            bank().set (program, snapshot (name));
            bank().save();
            programName = name;
            edited = false;
        }
    };
}
