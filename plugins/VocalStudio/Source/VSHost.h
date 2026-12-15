#pragma once
#include "VSHosting.h"

namespace vs
{
    /** Funciones del modo Standalone: reproductor de pista (beat) y grabador de la voz procesada. */
    struct Studio
    {
        virtual ~Studio() = default;
        virtual bool loadBeat (const juce::File&, juce::String& error) = 0;
        virtual juce::String beatName() const = 0;
        virtual void setPlaying (bool) = 0;
        virtual bool isPlaying() const = 0;
        virtual double beatPosition() const = 0;   // segundos
        virtual double beatLength() const = 0;
        virtual void setBeatGain (float) = 0;
        virtual float getBeatGain() const = 0;
        virtual bool startRecording (juce::String& error) = 0;
        virtual void stopRecording() = 0;
        virtual bool isRecording() const = 0;
        virtual double recordedSeconds() const = 0;
        virtual juce::File lastRecording() const = 0;
        virtual void showAudioSettings() = 0;
    };

    /** Lo que el panel necesita del procesador (VST3/Standalone o efecto nativo de XStudio). */
    class Host
    {
    public:
        virtual ~Host() = default;
        virtual float getReal (int index) const = 0;
        virtual void setReal (int index, float value) = 0;
        virtual void beginEdit (int) {}
        virtual void endEdit (int) {}
        virtual Engine& engine() = 0;
        virtual SlotHost& slots() = 0;
        virtual Studio* studio() { return nullptr; }

        juce::String presetName = "Init (todo plano)";
        ReferenceProfile reference, voice;

        void applyPreset (const Preset& p)
        {
            const auto& s = paramSpecs();
            const int keepOs = paramIndex ("oversampling");
            for (int i = 0; i < (int) s.size(); ++i)
            {
                if (i == keepOs) continue;
                auto it = p.values.find (s[(size_t) i].id);
                setReal (i, it != p.values.end() ? it->second : s[(size_t) i].def);
            }
            presetName = p.name;
        }
        Preset snapshot (const juce::String& name) const
        {
            Preset p; p.name = name; p.category = "Mis presets";
            const auto& s = paramSpecs();
            for (int i = 0; i < (int) s.size(); ++i) p.values[s[(size_t) i].id] = getReal (i);
            return p;
        }
        /** Estado no automatizable: orden, curva de igualacion, ranuras externas, preset. */
        juce::String extraState()
        {
            juce::StringArray o, m;
            for (int x : engine().getOrder()) o.add (juce::String (x));
            for (float d : engine().getMatchCurve()) m.add (juce::String (d, 2));
            auto* obj = new juce::DynamicObject();
            obj->setProperty ("order", o.joinIntoString (","));
            obj->setProperty ("match", m.joinIntoString (","));
            obj->setProperty ("preset", presetName);
            obj->setProperty ("slots", slots().getState());
            obj->setProperty ("reference", reference.name);
            return juce::JSON::toString (juce::var (obj), true);
        }
        void setExtraState (const juce::String& s)
        {
            const auto v = juce::JSON::parse (s);
            if (! v.isObject()) return;
            const auto o = juce::StringArray::fromTokens (v["order"].toString(), ",", "");
            if (o.size() == numChain) { std::array<int, numChain> a {}; for (int i = 0; i < numChain; ++i) a[(size_t) i] = o[i].getIntValue(); engine().setOrder (a); }
            const auto m = juce::StringArray::fromTokens (v["match"].toString(), ",", "");
            if (m.size() == MatchEq::bands) { std::array<float, MatchEq::bands> a {}; for (int i = 0; i < MatchEq::bands; ++i) a[(size_t) i] = m[i].getFloatValue(); engine().setMatchCurve (a); }
            presetName = v.getProperty ("preset", presetName).toString();
            reference.name = v["reference"].toString();
            const auto sl = v["slots"].toString();
            if (sl.isNotEmpty() && juce::MessageManager::existsAndIsCurrentThread()) slots().setState (sl);
        }
    };
}
