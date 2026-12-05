#pragma once
#include "seq/Sequencer.h"
#include "seq/LoopResynth.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Clonador de loops completos (resintesis): carga un loop mezclado, lo separa en bateria, bajo,
        acordes y melodia, transcribe las notas, propone el instrumento parecido para cada parte
        (o usa el propio sonido del loop en un Sampler), deja escuchar cada parte original y recreada,
        y crea un canal del rack por parte con sus notas, volumen igualado y reverb si la habia. */
    class LoopResynthWindow : public juce::Component, public juce::FileDragAndDropTarget, public juce::DragAndDropTarget, private juce::Timer
    {
    public:
        LoopResynthWindow (seq::SequencerEngine&, CreateView&, juce::AudioFormatManager&);
        ~LoopResynthWindow() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void filesDropped (const juce::StringArray& f, int, int) override { if (! f.isEmpty()) loadFile (juce::File (f[0])); }
        bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("sample:"); }
        void itemDropped (const SourceDetails& d) override { loadFile (juce::File (d.description.toString().substring (7))); }
        bool loadFile (const juce::File&);
        /** Crea los canales (tambien lo usan las pruebas). */
        int createInRack();
        /** Mezcla offline de lo recreado: una parte (indice) o todas (-1). */
        juce::AudioBuffer<float> renderRecreated (int partIndex, float* gainOut = nullptr);

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::AudioFormatManager& formats;
        juce::AudioBuffer<float> loop;
        double rate = 44100.0;
        juce::String loopName;
        seq::ResynthResult result;
        class Analyser;
        std::unique_ptr<Analyser> analyser;

        struct Row
        {
            juce::ToggleButton use;
            juce::ComboBox instrument;
            juce::TextButton origBtn { "Original" }, recBtn { "Recreado" };
            juce::Label info;
        };
        juce::OwnedArray<Row> rows;
        juce::TextButton loadBtn { "Cargar loop..." }, analyseBtn { "ANALIZAR" }, playOrig { "Escuchar loop" }, playAll { "ESCUCHAR RECREADO" },
                         stopBtn { "Parar" }, createBtn { "CREAR EN EL RACK" };
        juce::ComboBox barsBox;
        juce::Slider sens { juce::Slider::LinearBar, juce::Slider::NoTextBox };
        juce::ToggleButton keepOrig { "Conservar el loop original (silenciado)" }, setTempo { "Ajustar el BPM" }, addReverb { "Reverb si el loop la tiene" };
        juce::Label status;
        std::unique_ptr<juce::FileChooser> chooser;

        void analyse();
        void rebuildRows();
        std::unique_ptr<seq::Instrument> makeInstrument (int partIndex) const;
        void timerCallback() override;
    };
}
