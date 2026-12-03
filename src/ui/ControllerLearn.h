#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    /** Asistente MIDI Learn: aprende canal y notas de los pads, canal del teclado y los CC de las 8 perillas
        de cualquier controlador (MPK mini con programa propio, MPK mini Plus, Launchkey, etc.). */
    class ControllerLearn : public juce::Component, private juce::Timer
    {
    public:
        ControllerLearn (seq::SequencerEngine& e, std::function<void (const seq::ControllerMap&)> onDone)
            : engine (e), done (std::move (onDone))
        {
            map = engine.getControllerMap();
            map.name = "Personalizado (aprendido)";
            for (juce::Component* c : { (juce::Component*) &title, (juce::Component*) &instr, (juce::Component*) &last,
                                        (juce::Component*) &summary, (juce::Component*) &skip, (juce::Component*) &back,
                                        (juce::Component*) &save, (juce::Component*) &cancel })
                addAndMakeVisible (c);
            title.setFont (theme::uiFont (15.0f, true));
            title.setText ("MIDI Learn del controlador", juce::dontSendNotification);
            instr.setFont (theme::uiFont (20.0f, true));
            instr.setColour (juce::Label::textColourId, juce::Colour (0xff00ff66));
            instr.setJustificationType (juce::Justification::centred);
            last.setFont (theme::monoFont (13.0f));
            last.setJustificationType (juce::Justification::centred);
            summary.setFont (theme::monoFont (12.0f));
            summary.setJustificationType (juce::Justification::topLeft);
            summary.setColour (juce::Label::textColourId, theme::textDim);
            skip.onClick = [this] { next(); };
            back.onClick = [this] { step = juce::jmax (0, step - 1); refresh(); };
            save.onClick = [this] { finish (true); };
            cancel.onClick = [this] { finish (false); };
            seenCount = engine.learnCount.load();
            engine.learning = true;
            refresh();
            startTimerHz (30);
            setSize (560, 330);
        }
        ~ControllerLearn() override { engine.learning = false; }

        void paint (juce::Graphics& g) override { g.fillAll (theme::background); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            title.setBounds (r.removeFromTop (24));
            instr.setBounds (r.removeFromTop (60));
            last.setBounds (r.removeFromTop (24));
            auto bottom = r.removeFromBottom (32);
            cancel.setBounds (bottom.removeFromRight (100));
            bottom.removeFromRight (8);
            save.setBounds (bottom.removeFromRight (120));
            back.setBounds (bottom.removeFromLeft (90));
            bottom.removeFromLeft (8);
            skip.setBounds (bottom.removeFromLeft (90));
            r.removeFromTop (10);
            summary.setBounds (r);
        }

    private:
        seq::SequencerEngine& engine;
        std::function<void (const seq::ControllerMap&)> done;
        seq::ControllerMap map;
        int step = 0, seenCount = 0;
        static constexpr int numSteps = 11; // pad 1, ultimo pad, tecla, K1..K8
        juce::Label title, instr, last, summary;
        juce::TextButton skip { "Saltar" }, back { "< Atras" }, save { "Guardar mapa" }, cancel { "Cancelar" };
        bool finished = false;

        void timerCallback() override
        {
            const int c = engine.learnCount.load();
            if (c == seenCount) return;
            seenCount = c;
            const auto raw = engine.learnedMsg.load();
            const int status = (int) (raw & 0xFF), d1 = (int) ((raw >> 8) & 0x7F), d2 = (int) ((raw >> 16) & 0x7F);
            const int type = status & 0xF0, ch = (status & 0x0F) + 1;
            last.setText ("Recibido: " + juce::String (type == 0x90 ? "Nota " + juce::MidiMessage::getMidiNoteName (d1, true, true, 3) + " (" + juce::String (d1) + ")"
                                                       : type == 0xB0 ? "CC " + juce::String (d1) + " = " + juce::String (d2)
                                                                      : juce::String ("Pitch bend"))
                              + "  canal " + juce::String (ch), juce::dontSendNotification);
            if (step == 0 && type == 0x90) { map.padChannel = ch; map.padBaseNote = d1; next(); }
            else if (step == 1 && type == 0x90 && ch == map.padChannel && d1 > map.padBaseNote)
            {
                map.padCount = juce::jlimit (1, 64, d1 - map.padBaseNote + 1);
                next();
            }
            else if (step == 2 && type == 0x90 && ! (ch == map.padChannel && d1 >= map.padBaseNote && d1 < map.padBaseNote + map.padCount))
            {
                map.keyChannel = ch;
                next();
            }
            else if (step >= 3 && type == 0xB0 && d1 != 64 && d1 != 1)
            {
                const int k = step - 3;
                for (int j = 0; j < k; ++j)
                    if (map.knobCC[(size_t) j] == d1) return; // todavia se esta girando la perilla anterior
                map.knobCC[(size_t) k] = d1;
                map.knobChannel = ch;
                next();
            }
        }

        void next()
        {
            ++step;
            if (step >= numSteps) { step = numSteps; }
            refresh();
        }

        void refresh()
        {
            static const char* knobFn[] = { "volumen", "paneo", "afinacion", "filtro", "swing", "Note Repeat", "tempo", "maestro" };
            juce::String t;
            if (step == 0) t = "Golpea el PAD 1 del banco A";
            else if (step == 1) t = "Golpea el ULTIMO pad (8 o 16)";
            else if (step == 2) t = "Toca una tecla del teclado";
            else if (step < numSteps) t = "Gira la perilla K" + juce::String (step - 2) + "  (" + knobFn[step - 3] + ")";
            else t = "Listo: pulsa Guardar mapa";
            instr.setText (t, juce::dontSendNotification);
            juce::StringArray cc;
            for (int c : map.knobCC) cc.add (juce::String (c));
            summary.setText ("Pads:    canal " + juce::String (map.padChannel) + ", notas " + juce::String (map.padBaseNote) + "-"
                                 + juce::String (map.padBaseNote + map.padCount - 1) + " (" + juce::String (map.padCount) + " pads)\n"
                             "Teclado: canal " + (map.keyChannel == 0 ? juce::String ("cualquiera (excepto pads)") : juce::String (map.keyChannel)) + "\n"
                             "Perillas: CC " + cc.joinIntoString (", ") + " canal " + juce::String (map.knobChannel) + "\n\n"
                             "El joystick (pitch bend y CC1) y el pedal de sustain (CC64) funcionan siempre en el canal del teclado.\n"
                             "Mientras este asistente esta abierto el controlador no suena.",
                             juce::dontSendNotification);
            back.setEnabled (step > 0);
            skip.setEnabled (step < numSteps);
        }

        void finish (bool ok)
        {
            if (finished) return;
            finished = true;
            engine.learning = false;
            if (ok && done) done (map);
            if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
                juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<juce::DocumentWindow> (w)] { if (sp != nullptr) sp->closeButtonPressed(); });
        }
    };
}
