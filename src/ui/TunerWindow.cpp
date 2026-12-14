#include "ui/TunerWindow.h"
#include "ui/Theme.h"
#include "fx/LiveInput.h"

namespace syntri
{
using namespace juce;

namespace
{
    const char* noteNamesEs[12] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
    String noteName (int midi) { return String (noteNamesEs[((midi % 12) + 12) % 12]) + String (midi / 12 - 1); }
}

TunerComponent::TunerComponent (StringArray inputNames)
{
    if (inputNames.isEmpty()) inputNames.add ("(sin entradas activas: actívalas en Opciones > Configuracion de audio)");
    for (int i = 0; i < inputNames.size(); ++i) input.addItem (inputNames[i], i + 1);
    input.setSelectedItemIndex (jlimit (0, inputNames.size() - 1, fx::LiveInput::historyChannel.load()), dontSendNotification);
    input.onChange = [this] { fx::LiveInput::historyChannel = jmax (0, input.getSelectedItemIndex()); recent.clear(); };
    addAndMakeVisible (input);

    instrument.addItemList ({ "Cromatico (cualquier nota)", "Guitarra (Mi La Re Sol Si Mi)", "Bajo de 4 (Mi La Re Sol)", "Bajo de 5 (Si Mi La Re Sol)",
                              "Cuatro puertorriqueno (Si Mi La Re Sol)", "Tres cubano (Sol Do Mi)", "Ukelele (Sol Do Mi La)", "Violin (Sol Re La Mi)" }, 1);
    instrument.setSelectedId (1, dontSendNotification);
    instrument.onChange = [this] { repaint(); };
    addAndMakeVisible (instrument);

    refA.setSliderStyle (Slider::IncDecButtons);
    refA.setRange (415, 466, 1);
    refA.setValue (440, dontSendNotification);
    refA.setTextValueSuffix (" Hz");
    refA.setTextBoxStyle (Slider::TextBoxLeft, false, 70, 24);
    addAndMakeVisible (refA);
    refLabel.setColour (Label::textColourId, theme::textDim);
    addAndMakeVisible (refLabel);

    buf.resize (4096);
    ++fx::LiveInput::historyUsers;
    fx::LiveInput::historyChannel = jmax (0, input.getSelectedItemIndex());
    startTimerHz (25);
    setSize (620, 380);
}

TunerComponent::~TunerComponent() { --fx::LiveInput::historyUsers; }

Array<int> TunerComponent::stringsFor (int idx) const
{
    switch (idx)
    {
        case 1: return { 40, 45, 50, 55, 59, 64 };
        case 2: return { 28, 33, 38, 43 };
        case 3: return { 23, 28, 33, 38, 43 };
        case 4: return { 47, 52, 57, 62, 67 };   // cuatro: Si Mi La Re Sol (ordenes dobles; las graves en octava)
        case 5: return { 55, 60, 64 };
        case 6: return { 67, 60, 64, 69 };
        case 7: return { 55, 62, 69, 76 };
        default: return {};
    }
}

void TunerComponent::analyse (const float* x, int n, double sr)
{
    const auto r = detectPitch (x, n, sr);
    level = r.level;
    clarity = r.clarity;
    if (r.hz > 0 && r.clarity > 0.7)
    {
        recent.push_back (r.hz);
        if (recent.size() > 5) recent.erase (recent.begin());
        auto sorted = recent;
        std::sort (sorted.begin(), sorted.end());
        const double hz = sorted[sorted.size() / 2];   // mediana: aguja estable
        int midi; double cents;
        nearestNote (hz, refA.getValue(), midi, cents);
        // con instrumento elegido: la cuerda mas cercana
        const auto strs = stringsFor (instrument.getSelectedItemIndex());
        if (! strs.isEmpty())
        {
            const double m = 69.0 + 12.0 * std::log2 (hz / refA.getValue());
            int bestS = strs[0];
            for (int s : strs) if (std::abs (m - s) < std::abs (m - bestS)) bestS = s;
            midi = bestS;
            cents = (m - bestS) * 100.0;
        }
        shownHz = hz; shownMidi = midi;
        shownCents = shownMidi == midi && holdFrames > 0 ? shownCents * 0.5 + cents * 0.5 : cents;
        holdFrames = 12;
    }
    else if (holdFrames > 0 && --holdFrames == 0) { shownMidi = -1; recent.clear(); }
}

void TunerComponent::timerCallback()
{
    const long long pos = fx::LiveInput::readHistory (buf.data(), (int) buf.size());
    if (pos != lastPos)
    {
        lastPos = pos;
        analyse (buf.data(), (int) buf.size(), fx::LiveInput::rate.load());
    }
    else level = 0;
    repaint();
}

void TunerComponent::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto r = getLocalBounds().reduced (14).withTrimmedTop (74);
    auto dial = r.removeFromTop (r.getHeight() - 40);
    // escala de -50 a +50 cents
    const float cx = (float) dial.getCentreX(), cy = (float) dial.getBottom() - 62.0f;
    const float rad = jmin ((float) dial.getWidth() * 0.45f, (float) dial.getHeight() - 76.0f);
    for (int c = -50; c <= 50; c += 5)
    {
        const float a = (float) c / 50.0f * 1.05f;
        const float len = c % 25 == 0 ? 18.0f : c % 10 == 0 ? 12.0f : 7.0f;
        g.setColour (c == 0 ? Colour (0xff3fdc6a) : std::abs (c) <= 5 ? Colour (0xff3fdc6a).withAlpha (0.6f) : theme::textDim);
        g.drawLine (cx + std::sin (a) * rad, cy - std::cos (a) * rad, cx + std::sin (a) * (rad - len), cy - std::cos (a) * (rad - len), c % 25 == 0 ? 2.0f : 1.0f);
        if (c % 25 == 0)
        {
            g.setFont (theme::uiFont (11.0f));
            g.drawText ((c > 0 ? "+" : "") + String (c), (int) (cx + std::sin (a) * (rad + 14) - 20), (int) (cy - std::cos (a) * (rad + 14) - 8), 40, 16, Justification::centred);
        }
    }
    const bool has = shownMidi >= 0;
    const bool inTune = has && std::abs (shownCents) < 3.0;
    const Colour needle = ! has ? theme::textDim : inTune ? Colour (0xff3fdc6a) : std::abs (shownCents) < 10 ? Colour (0xffffd23a) : Colour (0xffff5a3a);
    if (has)
    {
        const float a = (float) jlimit (-50.0, 50.0, shownCents) / 50.0f * 1.05f;
        g.setColour (needle);
        g.drawLine (cx, cy, cx + std::sin (a) * (rad - 4), cy - std::cos (a) * (rad - 4), 3.0f);
    }
    g.setColour (theme::panelLight);
    g.fillEllipse (cx - 7, cy - 7, 14, 14);
    // nota grande
    g.setColour (needle);
    // nota debajo del eje de la aguja; a los lados, hacia donde girar la clavija
    const auto noteBox = Rectangle<int> ((int) cx - 90, (int) cy + 8, 180, 50);
    g.setFont (theme::uiFont (44.0f, true));
    g.drawText (has ? noteName (shownMidi) : String ("--"), noteBox, Justification::centred);
    g.setFont (theme::uiFont (14.0f, true));
    if (has && ! inTune)
        g.drawText (shownCents < 0 ? "<< SUBE (esta bajo)" : "BAJA (esta alto) >>", shownCents < 0 ? noteBox.translated (-190, 0) : noteBox.translated (190, 0), Justification::centred);
    else if (inTune)
        g.drawText ("AFINADO", noteBox.translated (190, 0), Justification::centred);
    // pie: frecuencia, cents y nivel
    g.setFont (theme::uiFont (14.0f));
    g.setColour (theme::text);
    g.drawText (has ? String (shownHz, 2) + " Hz    " + (shownCents >= 0 ? "+" : "") + String (shownCents, 1) + " cents" : String ("Toca una nota..."),
                r.removeFromLeft (r.getWidth() - 170), Justification::centredLeft);
    auto meter = r.reduced (0, 12);
    g.setColour (Colour (0xff0d1014));
    g.fillRect (meter);
    const float db = Decibels::gainToDecibels ((float) level, -60.0f);
    g.setColour (db > -6 ? Colour (0xffff4a3a) : Colour (0xff3fdc6a));
    g.fillRect (meter.withWidth ((int) (meter.getWidth() * jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f))));
    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (10.0f));
    g.drawText ("NIVEL DE ENTRADA", meter.translated (0, -14).withHeight (12), Justification::centredLeft);
}

void TunerComponent::resized()
{
    auto r = getLocalBounds().reduced (14);
    auto top = r.removeFromTop (26);
    input.setBounds (top.removeFromLeft (300));
    top.removeFromLeft (10);
    refLabel.setBounds (top.removeFromLeft (46));
    refA.setBounds (top.removeFromLeft (140));
    r.removeFromTop (8);
    instrument.setBounds (r.removeFromTop (26).withWidth (300));
}
}
