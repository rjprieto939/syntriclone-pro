#include "ui/SampleRecorder.h"
#include "ui/CreateView.h"
#include "core/AudioEngine.h"
#include "seq/Chop.h"

namespace syntri
{
using namespace juce;
using namespace seq;

SampleRecorder::SampleRecorder (SequencerEngine& e, CreateView& o) : engine (e), owner (o)
{
    for (Component* c : { (Component*) &sourceBox, (Component*) &padBox, (Component*) &maxBox, (Component*) &threshold, (Component*) &autoStart,
                          (Component*) &trimBtn, (Component*) &normBtn, (Component*) &recBtn, (Component*) &listenBtn, (Component*) &saveBtn, (Component*) &status })
        addAndMakeVisible (c);
    sourceBox.addItem ("Lo que suena en la computadora (YouTube, otro programa...)", 1);
    sourceBox.addItem ("Salida de XStudio (lo que suena en la app)", 2);
    sourceBox.addItem ("Entradas 1-2 de la tarjeta de sonido", 3);
    sourceBox.setSelectedId (LoopbackCapture::isAvailable() ? 1 : 2, dontSendNotification);
    if (! LoopbackCapture::isAvailable()) sourceBox.setItemEnabled (1, false);
    for (int p = 0; p < PadSampler::numPads; ++p)
        padBox.addItem ("Pad " + padLabel (p) + "  " + engine.getDrumSampler().getPad (p).name, p + 1);
    padBox.setSelectedId (jlimit (0, 63, engine.sixteenLevelsPad.load()) + 1, dontSendNotification);
    for (int sec : { 2, 5, 10, 20, 30, 60 }) maxBox.addItem ("Maximo " + String (sec) + " s", sec);
    maxBox.setSelectedId (10, dontSendNotification);
    threshold.setRange (-60.0, -10.0, 1.0);
    threshold.setValue (-40.0, dontSendNotification);
    threshold.setTextValueSuffix (" dB umbral");
    threshold.setTextBoxStyle (Slider::TextBoxLeft, false, 0, 0);
    autoStart.setToggleState (true, dontSendNotification);
    trimBtn.setToggleState (true, dontSendNotification);
    normBtn.setToggleState (true, dontSendNotification);
    recBtn.setColour (TextButton::buttonColourId, Colour (0xff8a1e1e));
    recBtn.onClick = [this] { if (armed || capturing) stopRec(); else startRec(); };
    listenBtn.onClick = [this] {
        auto b = processed();
        if (b.getNumSamples() > 0) engine.previewAudio (std::make_shared<const AudioBuffer<float>> (std::move (b)), rate);
    };
    saveBtn.setColour (TextButton::buttonColourId, Colour (0xff1e5a2a));
    saveBtn.onClick = [this] {
        auto b = processed();
        if (b.getNumSamples() == 0) { status.setText ("No hay nada grabado.", dontSendNotification); return; }
        const int pad = padBox.getSelectedId() - 1;
        engine.getDrumSampler().setPadSample (pad, std::move (b), rate, "Sample " + Time::getCurrentTime().formatted ("%H%M%S"));
        owner.refreshAll();
        owner.notify ("SAMPLE EN " + padLabel (pad));
        status.setText ("Guardado en el pad " + padLabel (pad) + ". Clic en el pad del rack para editar inicio y final.", dontSendNotification);
    };
    status.setFont (theme::monoFont (12.0f, true));
    status.setColour (Label::textColourId, Colour (0xff7dff9a));
    status.setText ("Elige la fuente y pulsa GRABAR.", dontSendNotification);
    setSize (720, 360);
    startTimerHz (30);
}

SampleRecorder::~SampleRecorder()
{
    stopTimer();
    loopback.stop();
    if (owner.audioEngine != nullptr) owner.audioEngine->tapMode = 0;
}

void SampleRecorder::startRec()
{
    recorded.setSize (2, (int) (maxBox.getSelectedId() * 96000.0) + 1, false, true, false);
    recorded.clear();
    recordedLen = 0;
    const int src = sourceBox.getSelectedId();
    if (src == 1)
    {
        String err;
        if (! loopback.start (err)) { status.setText (err, dontSendNotification); return; }
        rate = loopback.getSampleRate();
    }
    else
    {
        if (owner.audioEngine == nullptr) return;
        AudioBuffer<float> drain;
        owner.audioEngine->readTap (drain, 1 << 30);   // vacia lo anterior
        owner.audioEngine->tapMode = src == 2 ? 1 : 2;
        rate = owner.audioEngine->getDeviceSampleRate();
    }
    recorded.setSize (2, (int) (maxBox.getSelectedId() * rate) + 1, false, true, false);
    recorded.clear();
    armed = autoStart.getToggleState();
    capturing = ! armed;
    recBtn.setButtonText ("PARAR");
    status.setText (armed ? "Esperando sonido..." : "Grabando...", dontSendNotification);
}

void SampleRecorder::stopRec()
{
    armed = capturing = false;
    loopback.stop();
    if (owner.audioEngine != nullptr) owner.audioEngine->tapMode = 0;
    recBtn.setButtonText ("GRABAR");
    status.setText ("Grabado: " + String ((double) recordedLen / rate, 2) + " s. Escucha y guarda en el pad.", dontSendNotification);
    repaint();
}

void SampleRecorder::timerCallback()
{
    if (! armed && ! capturing) return;
    AudioBuffer<float> chunk;
    const int src = sourceBox.getSelectedId();
    const int n = src == 1 ? loopback.read (chunk, 1 << 20) : (owner.audioEngine != nullptr ? owner.audioEngine->readTap (chunk, 1 << 20) : 0);
    if (n <= 0) { repaint(); return; }
    level = jmax (chunk.getMagnitude (0, 0, n), chunk.getMagnitude (1, 0, n));
    int from = 0;
    if (armed)
    {
        // arranque por umbral: desde la primera muestra que lo supera (con 10 ms de margen)
        const float thr = Decibels::decibelsToGain ((float) threshold.getValue());
        int hit = -1;
        for (int i = 0; i < n && hit < 0; ++i)
            if (std::abs (chunk.getSample (0, i)) >= thr || std::abs (chunk.getSample (1, i)) >= thr) hit = i;
        if (hit < 0) { repaint(); return; }
        from = jmax (0, hit - (int) (rate * 0.01));
        armed = false;
        capturing = true;
        status.setText ("Grabando...", dontSendNotification);
    }
    const int room = recorded.getNumSamples() - recordedLen;
    const int take = jmin (room, n - from);
    for (int c = 0; c < 2; ++c) recorded.copyFrom (c, recordedLen, chunk, c, from, take);
    recordedLen += take;
    if (recordedLen >= recorded.getNumSamples()) stopRec();
    repaint();
}

AudioBuffer<float> SampleRecorder::processed() const
{
    if (recordedLen <= 0) return {};
    AudioBuffer<float> b (2, recordedLen);
    for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, recorded, c, 0, recordedLen);
    if (trimBtn.getToggleState())
    {
        const float thr = Decibels::decibelsToGain (-50.0f);
        auto pk = [&b] (int i) { return jmax (std::abs (b.getSample (0, i)), std::abs (b.getSample (1, i))); };
        int s = 0, e = b.getNumSamples();
        while (s < e - 1 && pk (s) < thr) ++s;
        while (e > s + 1 && pk (e - 1) < thr) --e;
        if (e - s > 64) b = chop::truncate (b, s, jmin (b.getNumSamples(), e + (int) (rate * 0.01)), rate, 2.0f);
    }
    if (normBtn.getToggleState())
    {
        const float m = b.getMagnitude (0, b.getNumSamples());
        if (m > 0.0f) b.applyGain (0.98f / m);
    }
    return b;
}

void SampleRecorder::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto r = getLocalBounds().reduced (10).withTrimmedTop (112).withTrimmedBottom (80);
    g.setColour (Colour (0xff0b1014));
    g.fillRect (r);
    if (recordedLen > 0)
    {
        const float mid = (float) r.getCentreY(), h = r.getHeight() * 0.46f;
        g.setColour (capturing ? Colour (0xffff5a4a) : Colour (0xff5fe39a));
        const int total = jmax (recordedLen, capturing ? recorded.getNumSamples() : recordedLen);
        for (int x = 0; x < r.getWidth(); ++x)
        {
            const int s0 = (int) ((int64) x * total / r.getWidth());
            const int s1 = jmin (recordedLen, (int) ((int64) (x + 1) * total / r.getWidth()));
            if (s0 >= recordedLen) break;
            const float m = recorded.getMagnitude (0, s0, jmax (1, s1 - s0));
            g.drawVerticalLine (r.getX() + x, mid - m * h, mid + m * h);
        }
    }
    // medidor de entrada
    auto meter = getLocalBounds().reduced (10).removeFromTop (106).removeFromBottom (12);
    g.setColour (Colours::black);
    g.fillRect (meter);
    const float db = Decibels::gainToDecibels (level, -60.0f);
    g.setColour (db > -3.0f ? Colours::red : db > -12.0f ? Colours::yellow : Colour (0xff2fe35a));
    g.fillRect (meter.withWidth ((int) (meter.getWidth() * jmap (db, -60.0f, 0.0f, 0.0f, 1.0f))));
    const float thx = meter.getX() + meter.getWidth() * jmap ((float) threshold.getValue(), -60.0f, 0.0f, 0.0f, 1.0f);
    g.setColour (Colours::white);
    g.drawVerticalLine ((int) thx, (float) meter.getY() - 3, (float) meter.getBottom() + 3);
}

void SampleRecorder::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto row1 = r.removeFromTop (28);
    sourceBox.setBounds (row1.removeFromLeft (row1.getWidth() * 2 / 3)); row1.removeFromLeft (6);
    padBox.setBounds (row1);
    r.removeFromTop (6);
    auto row2 = r.removeFromTop (28);
    maxBox.setBounds (row2.removeFromLeft (130)); row2.removeFromLeft (6);
    threshold.setBounds (row2.removeFromLeft (200)); row2.removeFromLeft (6);
    autoStart.setBounds (row2.removeFromLeft (220));
    trimBtn.setBounds (row2);
    r.removeFromTop (6);
    auto row3 = r.removeFromTop (28);
    normBtn.setBounds (row3.removeFromLeft (140));
    auto bottom = r.removeFromBottom (34);
    recBtn.setBounds (bottom.removeFromLeft (140)); bottom.removeFromLeft (6);
    listenBtn.setBounds (bottom.removeFromLeft (110)); bottom.removeFromLeft (6);
    saveBtn.setBounds (bottom.removeFromRight (190));
    r.removeFromBottom (6);
    status.setBounds (r.removeFromBottom (24));
}
}
