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
    previewBtn.setVisible (showPreview && callbacks.onPreviewStart != nullptr);
    previewBtn.setClickingTogglesState (true);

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
        for (auto& r : rows)
            setValue (r->spec.id, r->spec.def, false);
        notifyChanged();
    };
    previewBtn.onClick = [this] {
        previewing = previewBtn.getToggleState();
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
    const int rowsH = visibleRows * rowH + 20;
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
    if (previewing && callbacks.onPreviewStart)
        callbacks.onPreviewStart (v); // reinicia la vista previa con los nuevos valores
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
    previewBtn.setBounds (buttons.removeFromLeft (110));
    buttons.removeFromLeft (6);
    resetBtn.setBounds (buttons.removeFromLeft (150));
    r.removeFromBottom (10);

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
