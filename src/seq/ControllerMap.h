#pragma once
#include <JuceHeader.h>

namespace syntri::seq
{
    /** Que hace un mensaje MIDI de un controlador USB. */
    struct MappedEvent
    {
        enum Type { none, pad, key, knob, bend, cc } type = none;
        int index = 0;     // pad 0..63, nota 0..127 o mando 0..7
        int value = 0;     // velocidad (pads/teclas, 0 = soltar), valor del CC o del pitch bend (0..16383)
    };

    /** Mapa de un controlador MIDI USB (pads, teclado y mandos). */
    struct ControllerMap
    {
        juce::String name;
        int padChannel = 10;           // 1..16 (0 = cualquiera)
        int padBaseNote = 36;          // nota del pad 1 del banco A
        int padCount = 16;             // pads consecutivos que envia el controlador
        int keyChannel = 1;            // canal del teclado (0 = cualquiera que no sea el de pads)
        std::array<int, 8> knobCC { 70, 71, 72, 73, 74, 75, 76, 77 };
        int knobChannel = 1;

        MappedEvent map (const juce::MidiMessage& m, int currentBank) const
        {
            MappedEvent e;
            const int ch = m.getChannel();
            if (m.isController())
            {
                if (knobChannel == 0 || ch == knobChannel)
                    for (int k = 0; k < 8; ++k)
                        if (m.getControllerNumber() == knobCC[(size_t) k])
                            return { MappedEvent::knob, k, m.getControllerValue() };
                if (isKeyChannel (ch)) // joystick Y (CC1), pedal de sustain (CC64), etc.
                    return { MappedEvent::cc, m.getControllerNumber(), m.getControllerValue() };
                return e;
            }
            if (m.isPitchWheel())
                return isKeyChannel (ch) ? MappedEvent { MappedEvent::bend, 0, m.getPitchWheelValue() } : e;
            if (! m.isNoteOnOrOff())
                return e;
            const int vel = m.isNoteOn() ? m.getVelocity() : 0;
            const int n = m.getNoteNumber();
            if ((padChannel == 0 || ch == padChannel) && n >= padBaseNote && n < padBaseNote + padCount)
            {
                int pad = n - padBaseNote;
                if (padCount <= 16)
                    pad += currentBank * 16; // el controlador toca el banco activo (A-D)
                return { MappedEvent::pad, juce::jlimit (0, 63, pad), vel };
            }
            if (isKeyChannel (ch))
                return { MappedEvent::key, n, vel };
            return e;
        }

        bool isKeyChannel (int ch) const { return keyChannel == 0 ? ch != padChannel : ch == keyChannel; }

        juce::String toString() const
        {
            juce::StringArray cc;
            for (int c : knobCC) cc.add (juce::String (c));
            return name + "|" + juce::String (padChannel) + "|" + juce::String (padBaseNote) + "|" + juce::String (padCount) + "|"
                   + juce::String (keyChannel) + "|" + cc.joinIntoString (",") + "|" + juce::String (knobChannel);
        }

        static ControllerMap fromString (const juce::String& s)
        {
            juce::StringArray p;
            p.addTokens (s, "|", {});
            ControllerMap m = mpkMini();
            if (p.size() < 7) return m;
            m.name = p[0];
            m.padChannel = p[1].getIntValue();
            m.padBaseNote = p[2].getIntValue();
            m.padCount = p[3].getIntValue();
            m.keyChannel = p[4].getIntValue();
            juce::StringArray cc;
            cc.addTokens (p[5], ",", {});
            for (int k = 0; k < 8 && k < cc.size(); ++k) m.knobCC[(size_t) k] = cc[k].getIntValue();
            m.knobChannel = p[6].getIntValue();
            return m;
        }

        /** Akai MPK mini (mk2/mk3/Plus) con su programa por defecto: pads en el canal 10 desde la nota 36
            (banco A 36-43, banco B 44-51), teclado y mandos K1-K8 (CC 70-77) en el canal 1. */
        static ControllerMap mpkMini() { return { "Akai MPK mini", 10, 36, 16, 1, { 70, 71, 72, 73, 74, 75, 76, 77 }, 1 }; }

        /** Generico: pads en el canal 10 (notas 36-99 = bancos A-D), teclado en cualquier otro canal. */
        static ControllerMap generic() { return { "Generico (pads canal 10, teclado resto)", 10, 36, 64, 0, { 1, 7, 10, 74, 71, 73, 72, 91 }, 0 }; }

        /** Todo el teclado toca los pads (sin controlador de pads). */
        static ControllerMap keyboardAsPads() { return { "Teclado como pads (C1 = A01)", 0, 36, 64, -1, { 1, 7, 10, 74, 71, 73, 72, 91 }, 0 }; }

        static std::vector<ControllerMap> presets() { return { mpkMini(), generic(), keyboardAsPads() }; }
    };

    /** Funcion por defecto de los 8 mandos (como los Q-Link). */
    inline juce::StringArray knobFunctionNames()
    {
        return { "Volumen del pad/canal", "Paneo", "Afinacion", "Filtro (corte)", "Swing", "Division de Note Repeat", "Tempo", "Volumen maestro" };
    }
}
