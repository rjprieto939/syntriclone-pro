#pragma once
#include "ChromaEngine.h"

namespace chroma
{
    /** Lo que la interfaz necesita del procesador (VST3 o efecto nativo de XStudio). */
    class Host
    {
    public:
        virtual ~Host() = default;
        virtual Engine& engine() = 0;
        virtual Presets& presets() = 0;
        virtual float getReal (int index) const = 0;
        virtual void setReal (int index, float value) = 0;     // avisa al host (automatizacion)
        virtual void beginEdit (int) {}
        virtual void endEdit (int) {}
        int currentPreset = 0;
        juce::String currentPresetName = "Init (limpio)";

        // ---- presets (comun a los dos formatos)
        void applyPreset (const Preset& p)
        {
            const auto& s = paramSpecs();
            for (int i = 0; i < (int) s.size(); ++i)
            {
                auto it = p.values.find (s[(size_t) i].id);
                setReal (i, it != p.values.end() ? it->second : s[(size_t) i].def);
            }
            if (p.gesture.isObject()) engine().gestureFromVar (p.gesture); else engine().gestureClear();
            currentPresetName = p.name;
        }
        Preset snapshot (const juce::String& name) const
        {
            Preset p; p.name = name;
            const auto& s = paramSpecs();
            for (int i = 0; i < (int) s.size(); ++i) p.values[s[(size_t) i].id] = getReal (i);
            if (const_cast<Host*> (this)->engine().gestureState() == Engine::gPlaying) p.gesture = const_cast<Host*> (this)->engine().gestureToVar();
            return p;
        }
        bool loadSlot (int index)
        {
            const auto& p = presets().get (index);
            if (! p.has_value()) return false;
            currentPreset = index;
            applyPreset (*p);
            return true;
        }
        void saveSlot (int index, const juce::String& name)
        {
            presets().set (index, snapshot (name));
            presets().save();
            currentPreset = index;
            currentPresetName = name;
        }
    };
}
