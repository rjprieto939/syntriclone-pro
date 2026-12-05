#pragma once
#include "seq/Sequencer.h"
#include "seq/LoopCloner.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Clonador de loops de bateria: analiza un loop, muestra cada golpe clasificado sobre la onda
        (se puede corregir), deja elegir el sonido nuevo de cada parte y recrea el loop en canales del
        rack (uno por sonido) o en los pads, con el tiempo y la dinamica originales. El loop original
        se conserva en su propio canal (silenciado) para compararlo. */
    class DrumCloner : public juce::Component, public juce::DragAndDropTarget, public juce::FileDragAndDropTarget
    {
    public:
        DrumCloner (seq::SequencerEngine&, CreateView&, juce::AudioFormatManager&);
        void setLoop (const juce::AudioBuffer<float>&, double rate, const juce::String& name);
        bool loadFile (const juce::File&);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("sample:"); }
        void itemDropped (const SourceDetails& d) override { loadFile (juce::File (d.description.toString().substring (7))); }
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void filesDropped (const juce::StringArray& f, int, int) override { if (! f.isEmpty()) loadFile (juce::File (f[0])); }

        /** Crea el clon (tambien lo usan las pruebas). Devuelve el numero de canales o pads usados. */
        int createClone();

    private:
        static constexpr int numRoles = (int) seq::CloneRole::numRoles;
        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::AudioFormatManager& formats;
        juce::AudioBuffer<float> loop;
        double rate = 44100.0;
        juce::String loopName;
        std::vector<seq::ClonedHit> hits;
        std::array<juce::File, numRoles> roleFiles;
        std::unique_ptr<juce::FileChooser> chooser;

        juce::TextButton loadBtn { "Cargar loop..." }, playOrigBtn { "Escuchar original" }, playCloneBtn { "ESCUCHAR CLON" }, stopBtn { "Parar" }, createBtn { "CREAR CLON" };
        juce::ComboBox barsBox, quantBox, destBox;
        juce::Slider sens { juce::Slider::LinearBar, juce::Slider::NoTextBox }, strength { juce::Slider::LinearBar, juce::Slider::NoTextBox };
        juce::ToggleButton layered { "Charles encima de bombo / caja" }, keepOrig { "Conservar el loop original (canal silenciado)" },
                           setTempo { "Ajustar el BPM al loop" };
        juce::OwnedArray<juce::ComboBox> sourceBoxes;
        juce::OwnedArray<juce::TextButton> listenBtns;
        juce::OwnedArray<juce::Label> roleLabels;
        juce::Label info;
        juce::Slider bpmSlider { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft };
        juce::TextButton bpmAutoBtn { "BPM auto" }, bpmHalfBtn { "/2" }, bpmDoubleBtn { "x2" };
        seq::LoopTempo tempo;
        double manualBpm = 0.0;   // 0 = el detectado
        int curBars() const;
        double curBpm() const;
        double samplesPerTick() const { return rate * 60.0 / (curBpm() * seq::PPQ); }
        /** El loop recortado al primer tiempo y a los compases (para el canal "original" del rack). */
        juce::AudioBuffer<float> alignedLoop() const;

        juce::Rectangle<int> waveArea() const;
        void analyse();
        juce::AudioBuffer<float> replacementFor (int role, double& outRate);
        juce::AudioBuffer<float> hitSlice (const seq::ClonedHit&) const;
        void updateInfo();
        /** Mezcla el clon (los sonidos elegidos en cada golpe) para escucharlo antes de crearlo. */
        juce::AudioBuffer<float> renderClone();
        int noteLengthFor (size_t hitIndex) const;
    };
}
