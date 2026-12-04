#include "ui/SynthEditor.h"
#include "ui/ToolWindow.h"

namespace syntri
{
using namespace juce;

SynthEditor::SynthEditor (seq::SequencerEngine& e, int ch) : engine (e), channel (ch)
{
    synth = dynamic_cast<seq::ParamInstrument*> (engine.getInstrument (channel));
    jassert (synth != nullptr);
    const auto& info = synth->getParamInfo();
    for (int i = 0; i < (int) info.size(); ++i)
    {
        const auto& pi = info[(size_t) i];
        auto c = std::make_unique<Ctl>();
        c->index = i;
        c->label = std::make_unique<Label> (String(), pi.name);
        c->label->setJustificationType (Justification::centred);
        c->label->setFont (theme::uiFont (11.0f));
        c->label->setMinimumHorizontalScale (0.6f);
        addAndMakeVisible (*c->label);
        if (! pi.choices.isEmpty())
        {
            c->combo = std::make_unique<ComboBox>();
            c->combo->addItemList (pi.choices, 1);
            c->combo->onChange = [this, i, cb = c->combo.get()] {
                synth->set (i, (float) cb->getSelectedItemIndex());
                if (onChanged) onChanged();
                if (! engine.isPlaying())
                {
                    const int note = noteBox.getSelectedId() - 1;
                    engine.selectedChannel = channel;
                    engine.keyInput (note, 100);
                    SafePointer<SynthEditor> safe (this);
                    Timer::callAfterDelay (500, [safe, note] { if (safe != nullptr) safe->engine.keyInput (note, 0); });
                }
            };
            addAndMakeVisible (*c->combo);
        }
        else
        {
            c->knob = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
            c->knob->setRange (pi.min, pi.max, 0.0);
            if (pi.skewMid > pi.min && pi.skewMid < pi.max)
                c->knob->setSkewFactorFromMidPoint (pi.skewMid);
            c->knob->setNumDecimalPlacesToDisplay (pi.decimals);
            c->knob->setTextValueSuffix (pi.unit.isEmpty() ? String() : " " + pi.unit);
            c->knob->setTextBoxStyle (Slider::TextBoxBelow, false, knobW - 6, 16);
            c->knob->setDoubleClickReturnValue (true, pi.def);
            c->knob->setTooltip (pi.name + " (doble clic = valor por defecto)");
            c->knob->onValueChange = [this, i, k = c->knob.get()] {
                synth->set (i, (float) k->getValue());
                if (onChanged) onChanged();
                if (onParamMoved && k->isMouseButtonDown())
                {
                    const auto& info = synth->getParamInfo()[(size_t) i];
                    onParamMoved (i, (float) ((k->getValue() - info.min) / jmax (1.0e-6f, info.max - info.min)));
                }
            };
            c->knob->onDragStart = [this] { if (channel < seq::SequencerEngine::maxChannels) engine.autoTouched[(size_t) channel] = 4; };
            c->knob->onDragEnd = [this] {
                if (channel < seq::SequencerEngine::maxChannels) engine.autoTouched[(size_t) channel] = 0;
                // escucha en tiempo real: al soltar el mando suena una nota con el sonido nuevo
                if (! engine.isPlaying())
                {
                    const int note = noteBox.getSelectedId() - 1;
                    engine.selectedChannel = channel;
                    engine.keyInput (note, 100);
                    SafePointer<SynthEditor> safe (this);
                    Timer::callAfterDelay (500, [safe, note] { if (safe != nullptr) safe->engine.keyInput (note, 0); });
                }
            };
            addAndMakeVisible (*c->knob);
        }
        // agrupar por seccion
        const String g = pi.group.isEmpty() ? String ("Controles") : pi.group;
        auto it = std::find_if (groups.begin(), groups.end(), [&] (const Group& x) { return x.name == g; });
        if (it == groups.end()) { groups.push_back ({ g, {}, {} }); it = groups.end() - 1; }
        it->ctls.push_back ((int) ctls.size());
        ctls.push_back (std::move (c));
    }

    rebuildPresetList();
    presetBox.setTextWhenNothingSelected ("(personalizado)");
    presetBox.onChange = [this] { selectPreset (presetBox.getSelectedItemIndex()); };
    prevBtn.onClick = [this] { selectPreset (jmax (0, presetBox.getSelectedItemIndex() - 1)); };
    nextBtn.onClick = [this] { selectPreset (jmin (presetBox.getNumItems() - 1, presetBox.getSelectedItemIndex() + 1)); };
    initBtn.onClick = [this] { synth->resetToDefaults(); synth->presetName = "Init"; refreshFromSynth(); if (onChanged) onChanged(); };
    saveBtn.setTooltip ("Guarda el sonido actual como preset propio (aparece como 'Mio: ...' en todos los proyectos)");
    saveBtn.onClick = [this] {
        auto* w = new AlertWindow ("Guardar preset", "Nombre del preset:", MessageBoxIconType::NoIcon);
        const auto cur = synth->presetName;
        w->addTextEditor ("name", seq::ParamInstrument::isUserPreset (cur) ? cur.substring (seq::ParamInstrument::userPrefix().length()) : cur + " (mio)");
        w->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int r) {
            if (r != 1) return;
            const auto saved = synth->saveUserPreset (w->getTextEditorContents ("name"));
            if (saved.isEmpty())
            {
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Guardar preset", "No se pudo guardar el preset.", {}, this);
                return;
            }
            rebuildPresetList();
            refreshFromSynth();
            if (onChanged) onChanged();
        }), true);
    };
    deleteBtn.setTooltip ("Borra el preset propio seleccionado");
    deleteBtn.onClick = [this] {
        if (! seq::ParamInstrument::isUserPreset (synth->presetName)) return;
        synth->deleteUserPreset (synth->presetName);
        synth->presetName = synth->presetName.substring (seq::ParamInstrument::userPrefix().length());
        rebuildPresetList();
        refreshFromSynth();
    };
    addAndMakeVisible (saveBtn);
    addAndMakeVisible (deleteBtn);
    for (Component* c : { (Component*) &presetBox, (Component*) &prevBtn, (Component*) &nextBtn, (Component*) &initBtn,
                          (Component*) &playBtn, (Component*) &noteBox })
        addAndMakeVisible (c);
    for (int oct = 1; oct <= 6; ++oct)
        for (int n : { 0, 7 })
            noteBox.addItem ((n == 0 ? "Do" : "Sol") + String (oct), 12 * (oct + 1) + n + 1);
    noteBox.setSelectedId (dynamic_cast<seq::Bass303*> (synth) != nullptr || synth->presetName.containsIgnoreCase ("bajo")
                               || synth->presetName.containsIgnoreCase ("sub") ? 36 + 1 : 60 + 1, dontSendNotification);
    playBtn.onPress = [this] (bool down) {
        engine.selectedChannel = channel;
        engine.keyInput (noteBox.getSelectedId() - 1, down ? 100 : 0);
    };
    refreshFromSynth();

    // tamano segun el numero de grupos y controles
    int w = 0, h = 0;
    const bool many = groups.size() > 2;
    if (many)
    {
        // FM: secciones de operadores en columnas
        w = 0; int colH = 0;
        for (auto& g : groups) { const int rows = slotRows (g); w += 2 * knobW + 16; colH = jmax (colH, rows * knobH + 30); }
        h = colH;
    }
    else
    {
        const int perRow = jmin (8, (int) ctls.size());
        w = perRow * knobW + 20;
        h = (((int) ctls.size() + perRow - 1) / perRow) * knobH + 40;
    }
    setSize (jmax (620, w + 20), h + 70);
    startTimerHz (15);
}

int SynthEditor::slotRows (const Group& g) const
{
    int k = 0;
    for (int idx : g.ctls)
    {
        if (ctls[(size_t) idx]->combo) { if (k % 2 == 1) ++k; k += 2; }
        else ++k;
    }
    return (k + 1) / 2;
}

void SynthEditor::rebuildPresetList()
{
    presetBox.clear (dontSendNotification);
    const auto presets = synth->allPresets();
    for (size_t i = 0; i < presets.size(); ++i)
        presetBox.addItem (presets[i].name, (int) i + 1);
}

void SynthEditor::refreshFromSynth()
{
    for (auto& c : ctls)
    {
        const float v = synth->get (c->index);
        if (c->knob) c->knob->setValue (v, dontSendNotification);
        if (c->combo) c->combo->setSelectedItemIndex ((int) v, dontSendNotification);
    }
    const auto presets = synth->allPresets();
    int sel = -1;
    for (size_t i = 0; i < presets.size(); ++i) if (presets[i].name == synth->presetName) sel = (int) i;
    presetBox.setSelectedItemIndex (sel, dontSendNotification);
    deleteBtn.setEnabled (seq::ParamInstrument::isUserPreset (synth->presetName));
}

void SynthEditor::selectPreset (int idx)
{
    const auto presets = synth->allPresets();
    if (! isPositiveAndBelow (idx, (int) presets.size())) return;
    synth->applyPreset (presets[(size_t) idx].name);
    refreshFromSynth();
    if (onChanged) onChanged();
}

void SynthEditor::timerCallback()
{
    // los controles siguen a la automatizacion
    for (auto& c : ctls)
        if (c->knob && ! c->knob->isMouseButtonDown())
            c->knob->setValue (synth->get (c->index), dontSendNotification);
    // si el canal desaparece (proyecto nuevo), cierra el editor
    if (engine.getInstrument (channel) != synth)
    {
        stopTimer();
        if (auto* dw = findParentComponentOfClass<ToolWindow>())
            MessageManager::callAsync ([sp = Component::SafePointer<ToolWindow> (dw)] { if (sp != nullptr) delete sp.getComponent(); });
    }
}

void SynthEditor::paint (Graphics& g)
{
    g.fillAll (theme::background);
    g.setColour (theme::panel);
    g.fillRect (0, 0, getWidth(), 40);
    g.setColour (Colour (0xff00ff66));
    g.setFont (theme::uiFont (15.0f, true));
    g.drawText (synth->getTypeName(), 10, 0, 150, 40, Justification::centredLeft);
    for (auto& grp : groups)
    {
        g.setColour (theme::panel.darker (0.2f));
        g.fillRoundedRectangle (grp.area.toFloat(), 4.0f);
        theme::drawBevel (g, grp.area, true);
        g.setColour (theme::meterYellow);
        g.setFont (theme::uiFont (12.0f, true));
        g.drawText (grp.name.toUpperCase(), grp.area.getX() + 6, grp.area.getY() + 2, grp.area.getWidth() - 12, 16, Justification::centredLeft);
    }
}

void SynthEditor::resized()
{
    auto top = getLocalBounds().removeFromTop (40).reduced (6, 7);
    top.removeFromLeft (150);
    playBtn.setBounds (top.removeFromRight (150));
    top.removeFromRight (4);
    noteBox.setBounds (top.removeFromRight (70));
    top.removeFromRight (10);
    initBtn.setBounds (top.removeFromRight (50));
    top.removeFromRight (4);
    deleteBtn.setBounds (top.removeFromRight (64));
    saveBtn.setBounds (top.removeFromRight (120));
    top.removeFromRight (6);
    nextBtn.setBounds (top.removeFromRight (26));
    prevBtn.setBounds (top.removeFromRight (26));
    presetBox.setBounds (top.reduced (2, 0));

    auto area = getLocalBounds().withTrimmedTop (46).reduced (8, 4);
    auto place = [this] (Ctl& c, Rectangle<int> cell) {
        c.label->setBounds (cell.removeFromTop (16));
        if (c.knob) c.knob->setBounds (cell.reduced (4, 0));
        if (c.combo) c.combo->setBounds (cell.withSizeKeepingCentre (cell.getWidth() - 4, 24));
    };
    if (groups.size() > 2)
    {
        // columnas: cada grupo con 2 perillas por fila; los combos ocupan la fila entera
        for (auto& grp : groups)
        {
            auto col = area.removeFromLeft (2 * knobW + 10);
            area.removeFromLeft (6);
            grp.area = col.withHeight (slotRows (grp) * knobH + 24);
            auto inner = grp.area.reduced (5).withTrimmedTop (18);
            int k = 0;
            for (int idx : grp.ctls)
            {
                auto& c = *ctls[(size_t) idx];
                if (c.combo)
                {
                    if (k % 2 == 1) ++k;
                    place (c, Rectangle<int> (inner.getX(), inner.getY() + (k / 2) * knobH, 2 * knobW, 46));
                    k += 2;
                    continue;
                }
                place (c, Rectangle<int> (inner.getX() + (k % 2) * knobW, inner.getY() + (k / 2) * knobH, knobW, knobH));
                ++k;
            }
        }
    }
    else
    {
        for (auto& grp : groups)
        {
            const int perRow = jmax (1, area.getWidth() / knobW);
            const int rows = ((int) grp.ctls.size() + perRow - 1) / perRow;
            grp.area = area.removeFromTop (rows * knobH + 24);
            auto inner = grp.area.reduced (5).withTrimmedTop (18);
            int k = 0;
            for (int idx : grp.ctls)
            {
                place (*ctls[(size_t) idx], Rectangle<int> (inner.getX() + (k % perRow) * knobW, inner.getY() + (k / perRow) * knobH, knobW, knobH));
                ++k;
            }
            area.removeFromTop (6);
        }
    }
}
}
