#include "ui/ParamDialog.h"

namespace syntri
{
using namespace juce;

ParamDialog::ParamDialog (const std::vector<ParamSpec>& specs, const ParamValues& initial, Callbacks cb,
                          std::unique_ptr<Component> ex, int exH, bool showPreview)
    : extra (std::move (ex)), extraH (exH), callbacks (std::move (cb))
{
    for (auto& s : specs)
    {
        auto row = std::make_unique<Row>();
        row->spec = s;
        auto it = initial.find (s.id);
        const double v = it != initial.end() ? it->second : s.def;

        if (! s.toggle && ! s.hidden)
        {
            row->label = std::make_unique<Label> (String(), s.label);
            row->label->setFont (theme::uiFont (13.0f));
            row->label->setJustificationType (Justification::centredRight);
            addAndMakeVisible (*row->label);
        }

        if (s.toggle)
        {
            row->toggle = std::make_unique<ToggleButton> (s.label);
            row->toggle->setToggleState (v > 0.5, dontSendNotification);
            row->toggle->onClick = [this] { notifyChanged(); };
            addAndMakeVisible (*row->toggle);
        }
        else if (! s.choices.isEmpty())
        {
            row->combo = std::make_unique<ComboBox>();
            row->combo->addItemList (s.choices, 1);
            row->combo->setSelectedItemIndex (jlimit (0, s.choices.size() - 1, (int) v), dontSendNotification);
            row->combo->onChange = [this] { notifyChanged(); };
            addAndMakeVisible (*row->combo);
        }
        else
        {
            row->slider = std::make_unique<Slider> (Slider::LinearHorizontal, Slider::TextBoxRight);
            row->slider->setRange (s.min, s.max, s.step);
            if (s.skewMid > s.min && s.skewMid < s.max)
                row->slider->setSkewFactorFromMidPoint (s.skewMid);
            row->slider->setNumDecimalPlacesToDisplay (s.decimals);
            row->slider->setTextValueSuffix (s.unit.isNotEmpty() ? " " + s.unit : String());
            row->slider->setTextBoxStyle (Slider::TextBoxRight, false, 96, 20);
            row->slider->setValue (v, dontSendNotification);
            row->slider->setDoubleClickReturnValue (true, s.def);
            row->slider->onValueChange = [this] { notifyChanged(); };
            if (! s.hidden)
                addAndMakeVisible (*row->slider);
        }
        rows.push_back (std::move (row));
    }

    if (extra != nullptr)
        addAndMakeVisible (*extra);

    addAndMakeVisible (okBtn);
    addAndMakeVisible (cancelBtn);
    addAndMakeVisible (resetBtn);
    addChildComponent (previewBtn);
    addChildComponent (bypassBtn);
    const bool canPreview = showPreview && callbacks.onPreviewStart != nullptr;
    previewBtn.setVisible (canPreview);
    bypassBtn.setVisible (canPreview && callbacks.onBypass != nullptr);
    previewBtn.setTooltip ("Escuchar en vivo la seleccion procesada (Espacio). Los cambios se oyen mientras suena.");
    bypassBtn.setTooltip ("Comparar con el audio original sin procesar");
    bypassBtn.onClick = [this] { if (callbacks.onBypass) callbacks.onBypass (bypassBtn.getToggleState()); };
    setPreviewing (false);
    setWantsKeyboardFocus (true);

    addChildComponent (presetLabel);
    addChildComponent (presetBox);
    addChildComponent (savePresetBtn);
    addChildComponent (deletePresetBtn);
    presetLabel.setFont (theme::uiFont (13.0f, true));
    presetBox.setTextWhenNothingSelected ("(personalizado)");
    presetBox.onChange = [this] {
        const int id = presetBox.getSelectedId();
        if (id >= 1 && id <= (int) factoryPresets.size())
            applyPreset (factoryPresets[(size_t) id - 1].values);
        else if (id >= 1000 && id - 1000 < (int) userPresets.size())
            applyPreset (userPresets[(size_t) id - 1000].values);
        deletePresetBtn.setEnabled (id >= 1000);
    };
    savePresetBtn.onClick = [this] {
        auto* aw = new AlertWindow ("Guardar preajuste", "Nombre del preajuste:", MessageBoxIconType::NoIcon, this);
        aw->addTextEditor ("name", presetBox.getSelectedId() >= 1000 ? presetBox.getText() : String(), "Nombre");
        aw->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
        aw->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        aw->enterModalState (true, ModalCallbackFunction::create ([this, aw] (int r) {
            const auto name = aw->getTextEditorContents ("name").trim();
            if (r == 1 && name.isNotEmpty() && presetStore.save)
            {
                presetStore.save ({ name, getValues() });
                refreshPresetBox (name);
            }
        }), true);
    };
    deletePresetBtn.onClick = [this] {
        if (presetBox.getSelectedId() >= 1000 && presetStore.remove)
        {
            presetStore.remove (presetBox.getText());
            refreshPresetBox();
        }
    };

    okBtn.onClick = [this] {
        if (previewing && callbacks.onPreviewStop)
            callbacks.onPreviewStop();
        previewing = false;
        auto values = getValues();
        auto apply = callbacks.onApply;
        close();
        if (apply)
            apply (values);
    };
    cancelBtn.onClick = [this] { close(); };
    resetBtn.onClick = [this] {
        presetBox.setSelectedId (0, dontSendNotification);
        applyPreset ({});
    };
    previewBtn.onClick = [this] {
        setPreviewing (! previewing);
        if (previewing && callbacks.onPreviewStart)
            callbacks.onPreviewStart (getValues());
        else if (! previewing && callbacks.onPreviewStop)
            callbacks.onPreviewStop();
    };

    updateSize();
}

void ParamDialog::updateSize()
{
    int visibleRows = 0;
    for (auto& r : rows)
        if (! r->spec.hidden)
            ++visibleRows;
    rowH = visibleRows > 14 ? 24 : 30;
    const int rowsH = visibleRows * rowH + 20 + (hasPresets ? 38 : 0);
    if (extra != nullptr && extraLeft)
        setSize (980, jmax (rowsH, extraH) + 60);
    else
        setSize (580, rowsH + (extra != nullptr ? extraH + 10 : 0) + 60);
}

ParamDialog::~ParamDialog()
{
    if (previewing && callbacks.onPreviewStop)
        callbacks.onPreviewStop();
}

void ParamDialog::close()
{
    if (auto* dw = findParentComponentOfClass<DialogWindow>())
        dw->exitModalState (0);
}

ParamDialog::Row* ParamDialog::find (const String& id) const
{
    for (auto& r : rows)
        if (r->spec.id == id)
            return r.get();
    return nullptr;
}

ParamValues ParamDialog::getValues() const
{
    ParamValues v;
    for (auto& r : rows)
        v[r->spec.id] = get (r->spec.id);
    return v;
}

double ParamDialog::get (const String& id) const
{
    if (auto* r = find (id))
    {
        if (r->toggle) return r->toggle->getToggleState() ? 1.0 : 0.0;
        if (r->combo)  return (double) r->combo->getSelectedItemIndex();
        if (r->slider) return r->slider->getValue();
    }
    return 0.0;
}

void ParamDialog::setValue (const String& id, double v, bool notify)
{
    if (auto* r = find (id))
    {
        const auto n = notify ? sendNotificationSync : dontSendNotification;
        if (r->toggle) r->toggle->setToggleState (v > 0.5, n);
        if (r->combo)  r->combo->setSelectedItemIndex ((int) v, n);
        if (r->slider) r->slider->setValue (v, n);
    }
}

void ParamDialog::notifyChanged()
{
    const auto v = getValues();
    if (callbacks.onChange)
        callbacks.onChange (v);
    if (autoPreview && ! previewing && callbacks.onPreviewStart)
    {
        // escucha en tiempo real: el primer cambio enciende la escucha
        setPreviewing (true);
        callbacks.onPreviewStart (getValues());
        return;
    }
    if (previewing)
        startTimer (50); // agrupa los cambios rapidos de un arrastre
}

void ParamDialog::timerCallback()
{
    stopTimer();
    if (previewing)
    {
        if (callbacks.onPreviewUpdate)
            callbacks.onPreviewUpdate (getValues());
        else if (callbacks.onPreviewStart)
            callbacks.onPreviewStart (getValues());
    }
}

void ParamDialog::setPreviewing (bool p)
{
    previewing = p;
    previewBtn.setButtonText (String (CharPointer_UTF8 (p ? "\xe2\x96\xa0  Detener" : "\xe2\x96\xb6  Reproducir")));
    previewBtn.setColour (TextButton::textColourOffId, p ? theme::meterRed : theme::wave);
}

bool ParamDialog::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::spaceKey && previewBtn.isVisible())
    {
        previewBtn.triggerClick();
        return true;
    }
    return false;
}

void ParamDialog::setPresets (std::vector<Preset> factory, PresetStore store)
{
    factoryPresets = std::move (factory);
    presetStore = std::move (store);
    hasPresets = true;
    for (auto* c : { (Component*) &presetLabel, (Component*) &presetBox, (Component*) &savePresetBtn, (Component*) &deletePresetBtn })
        c->setVisible (true);
    refreshPresetBox();
    updateSize();
    resized();
}

void ParamDialog::refreshPresetBox (const String& select)
{
    userPresets = presetStore.load ? presetStore.load() : std::vector<Preset>();
    presetBox.clear (dontSendNotification);
    if (! factoryPresets.empty())
        presetBox.addSectionHeading ("De fabrica");
    for (size_t i = 0; i < factoryPresets.size(); ++i)
        presetBox.addItem (factoryPresets[i].name, (int) i + 1);
    if (! userPresets.empty())
        presetBox.addSectionHeading ("Mis preajustes");
    for (size_t i = 0; i < userPresets.size(); ++i)
    {
        presetBox.addItem (userPresets[i].name, 1000 + (int) i);
        if (userPresets[i].name == select)
            presetBox.setSelectedId (1000 + (int) i, dontSendNotification);
    }
    deletePresetBtn.setEnabled (presetBox.getSelectedId() >= 1000);
}

void ParamDialog::applyPreset (const ParamValues& values)
{
    for (auto& r : rows)
    {
        auto it = values.find (r->spec.id);
        setValue (r->spec.id, it != values.end() ? it->second : r->spec.def, false);
    }
    notifyChanged();
}

void ParamDialog::paint (Graphics& g)
{
    g.fillAll (theme::background);
}

void ParamDialog::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto buttons = r.removeFromBottom (30);
    okBtn.setBounds (buttons.removeFromRight (100));
    buttons.removeFromRight (6);
    cancelBtn.setBounds (buttons.removeFromRight (100));
    previewBtn.setBounds (buttons.removeFromLeft (120));
    buttons.removeFromLeft (6);
    if (bypassBtn.isVisible())
    {
        bypassBtn.setBounds (buttons.removeFromLeft (140));
        buttons.removeFromLeft (6);
    }
    resetBtn.setBounds (buttons.removeFromLeft (100));
    r.removeFromBottom (10);

    if (hasPresets)
    {
        auto bar = r.removeFromTop (28);
        presetLabel.setBounds (bar.removeFromLeft (80));
        deletePresetBtn.setBounds (bar.removeFromRight (70));
        bar.removeFromRight (4);
        savePresetBtn.setBounds (bar.removeFromRight (90));
        bar.removeFromRight (6);
        presetBox.setBounds (bar);
        r.removeFromTop (10);
    }

    if (extra != nullptr)
    {
        if (extraLeft)
            extra->setBounds (r.removeFromLeft (r.getWidth() / 2).reduced (0, 0));
        else
            extra->setBounds (r.removeFromTop (extraH));
        r.removeFromTop (10);
    }

    for (auto& row : rows)
    {
        if (row->spec.hidden)
            continue;
        auto line = r.removeFromTop (rowH).reduced (0, 2);
        if (row->toggle)
        {
            line.removeFromLeft (150);
            row->toggle->setBounds (line);
            continue;
        }
        row->label->setBounds (line.removeFromLeft (150));
        line.removeFromLeft (8);
        if (row->combo)  row->combo->setBounds (line.withWidth (jmin (260, line.getWidth())));
        if (row->slider) row->slider->setBounds (line);
    }
}

void ParamDialog::launch (Component* parent, const String& title, std::unique_ptr<ParamDialog> dlg)
{
    DialogWindow::LaunchOptions o;
    o.content.setOwned (dlg.release());
    o.dialogTitle = title;
    o.dialogBackgroundColour = theme::background;
    o.componentToCentreAround = parent;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.escapeKeyTriggersCloseButton = true;
    o.launchAsync();
}
}
