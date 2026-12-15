#include "ui/PolyMemoryEditor.h"

namespace syntri
{
using namespace juce;

PolyMemoryEditor::PolyMemoryEditor (seq::SequencerEngine& e, int ch) : engine (e), channel (ch)
{
    syn = dynamic_cast<seq::PolyMemorySynth*> (engine.getInstrument (channel));
    if (syn != nullptr)
    {
        program = syn->program;
        programName = syn->presetName.fromFirstOccurrenceOf (" ", false, false);
        if (programName.isEmpty()) programName = syn->bank().get (program).name;
        panel = std::make_unique<pm::Panel> (static_cast<pm::Host&> (*this));
        addAndMakeVisible (*panel);
    }
    setSize (1200, (int) (1200.0 * pm::Panel::baseH / pm::Panel::baseW));
    startTimerHz (4);
}

PolyMemoryEditor::~PolyMemoryEditor() { stopTimer(); }

void PolyMemoryEditor::resized()
{
    if (panel == nullptr) return;
    const float s = jmin ((float) getWidth() / pm::Panel::baseW, (float) getHeight() / pm::Panel::baseH);
    panel->setBounds (0, 0, pm::Panel::baseW, pm::Panel::baseH);
    panel->setTransform (AffineTransform::scale (s).translated ((getWidth() - pm::Panel::baseW * s) * 0.5f, 0.0f));
}

void PolyMemoryEditor::setReal (int i, float v)
{
    if (syn == nullptr) return;
    syn->set (i, v);
    const auto& inf = syn->getParamInfo()[(size_t) i];
    if (onParamMoved) onParamMoved (i, (v - inf.min) / jmax (1.0e-6f, inf.max - inf.min));
    if (onChanged) onChanged();
}

void PolyMemoryEditor::keyboardNote (int note, bool on)
{
    engine.selectedChannel = channel;
    engine.keyInput (note, on ? 100 : 0);
}

void PolyMemoryEditor::timerCallback()
{
    if (syn == nullptr) return;
    if (program != lastProgram)
    {
        lastProgram = program;
        syn->program = program;
        syn->presetName = String (program).paddedLeft ('0', 2) + " " + programName;
        if (onChanged) onChanged();
    }
}
}
