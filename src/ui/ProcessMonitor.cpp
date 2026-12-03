#include "ui/ProcessMonitor.h"

namespace syntri
{
using namespace juce;

ProcessMonitor::ProcessMonitor (AudioEngine& e, seq::SequencerEngine& s, std::function<String (int)> n)
    : engine (e), seq (s), nameOf (std::move (n))
{
    addAndMakeVisible (resetBtn);
    addAndMakeVisible (optimiseBtn);
    resetBtn.onClick = [this] { engine.resetOverruns(); peakHold = 0; history.clear(); peaks.clear(); repaint(); };
    optimiseBtn.onClick = [this] {
        const auto r = engine.optimiseLatency (true);
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Baja latencia", r, {}, this);
    };
    startMB = memMB = AudioEngine::getProcessMemoryMB();
    lastCallbacks = engine.getCallbackCount();
    startTimerHz (20);
    setSize (720, 560);
}

void ProcessMonitor::timerCallback()
{
    lastLoad = engine.getCallbackLoad();
    const float pk = engine.takeCallbackPeak();
    peakHold = jmax (peakHold * 0.995f, pk);
    history.push_back (lastLoad);
    peaks.push_back (pk);
    while (history.size() > 400) history.pop_front();
    while (peaks.size() > 400) peaks.pop_front();
    if (++tick % 20 == 0)
    {
        memMB = AudioEngine::getProcessMemoryMB();
        const auto c = engine.getCallbackCount();
        callbacksPerSec = (int) (c - lastCallbacks);
        lastCallbacks = c;
    }
    repaint();
}

void ProcessMonitor::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto r = getLocalBounds().reduced (12);
    r.removeFromBottom (36);
    const auto li = engine.getLatencyInfo();
    auto colourFor = [] (float l) { return l < 0.5f ? Colour (0xff00ff66) : l < 0.8f ? Colour (0xffffd040) : Colour (0xffff4040); };

    // cifras principales
    auto top = r.removeFromTop (92);
    struct Box { String title, value, sub; Colour c; };
    const int xr = engine.getDeviceManager().getXRunCount();
    const double outMs = (li.outputSamples + li.bufferSamples) * 1000.0 / jmax (1.0, li.sampleRate);
    std::vector<Box> boxes {
        { "CPU DEL AUDIO", String (lastLoad * 100.0f, 1) + " %", "pico " + String (roundToInt (peakHold * 100.0f)) + " %", colourFor (lastLoad) },
        { "BLOQUES TARDE", String (engine.getOverruns()), xr >= 0 ? "cortes del driver: " + String (xr) : String ("(cortes del driver: n/d)"),
          engine.getOverruns() == 0 && xr <= 0 ? Colour (0xff00ff66) : Colour (0xffff4040) },
        { "LATENCIA SALIDA", String (outMs, 1) + " ms", String (li.bufferSamples) + " muestras / " + String ((int) li.sampleRate) + " Hz",
          outMs < 12 ? Colour (0xff00ff66) : outMs < 25 ? Colour (0xffffd040) : Colour (0xffff4040) },
        { "MEMORIA", memMB >= 0 ? String (roundToInt (memMB)) + " MB" : String ("n/d"), memMB >= 0 && startMB >= 0 ? "al abrir: " + String (roundToInt (startMB)) + " MB" : String(),
          Colour (0xff7dd3ff) },
    };
    const int bw = top.getWidth() / (int) boxes.size();
    for (auto& b : boxes)
    {
        auto br = top.removeFromLeft (bw).reduced (4, 0);
        g.setColour (Colours::black);
        g.fillRect (br);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (11.0f, true));
        g.drawText (b.title, br.reduced (8, 4).removeFromTop (16), Justification::centredLeft);
        g.setColour (b.c);
        g.setFont (theme::monoFont (24.0f, true));
        g.drawText (b.value, br.reduced (8, 0).withTrimmedTop (22).removeFromTop (34), Justification::centredLeft);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (11.0f));
        g.drawText (b.sub, br.reduced (8, 4).removeFromBottom (16), Justification::centredLeft);
    }
    r.removeFromTop (10);

    // grafica de carga
    auto graph = r.removeFromTop (150);
    g.setColour (Colours::black);
    g.fillRect (graph);
    g.setColour (Colour (0xff2a323b));
    for (int p : { 25, 50, 75, 100 })
    {
        const int y = graph.getBottom() - graph.getHeight() * p / 100;
        g.drawHorizontalLine (y, (float) graph.getX(), (float) graph.getRight());
        g.setFont (theme::monoFont (9.0f));
        g.drawText (String (p) + "%", graph.getX() + 2, y, 30, 11, Justification::left);
    }
    if (history.size() > 1)
    {
        Path pl, pp;
        const float dx = (float) graph.getWidth() / 399.0f;
        for (size_t i = 0; i < history.size(); ++i)
        {
            const float x = graph.getX() + (float) (400 - history.size() + i) * dx;
            const float y = graph.getBottom() - jmin (1.0f, history[i]) * graph.getHeight();
            const float yp = graph.getBottom() - jmin (1.0f, peaks[i]) * graph.getHeight();
            if (i == 0) { pl.startNewSubPath (x, y); pp.startNewSubPath (x, yp); }
            else { pl.lineTo (x, y); pp.lineTo (x, yp); }
        }
        g.setColour (Colour (0x55ffd040));
        g.strokePath (pp, PathStrokeType (1.0f));
        g.setColour (Colour (0xff00ff66));
        g.strokePath (pl, PathStrokeType (1.8f));
    }
    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (11.0f));
    g.drawText ("Carga del audio (verde: media, amarillo: pico por bloque). Por encima del 100 % el bloque llega tarde y se oye un corte.",
                graph.reduced (6, 2), Justification::topRight);
    r.removeFromTop (10);

    // carga por canal
    g.setColour (theme::text);
    g.setFont (theme::uiFont (12.0f, true));
    int voices = 0;
    for (int c = 0; c < seq.getNumInstruments(); ++c)
        if (auto* in = seq.getInstrument (c)) voices += in->getActiveVoices();
    g.drawText ("Secuenciador: " + String (seq.seqLoad.load() * 100.0f, 1) + " %   Voces: " + String (voices)
                    + "   Driver: " + li.driver + "   Bloques/s: " + String (callbacksPerSec),
                r.removeFromTop (20), Justification::centredLeft);
    const int n = jmin (seq.getNumInstruments(), (int) seq::SequencerEngine::maxChannels);
    const int rowH = 18;
    for (int c = 0; c < n && r.getHeight() >= rowH; ++c)
    {
        auto row = r.removeFromTop (rowH);
        const float l = seq.channelLoad[(size_t) c].load();
        auto* inst = seq.getInstrument (c);
        const bool idle = inst != nullptr && inst->isIdle();
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (11.0f));
        g.drawText (nameOf ? nameOf (c) : String (c), row.removeFromLeft (260), Justification::centredLeft, true);
        auto bar = row.removeFromLeft (300).reduced (0, 4);
        g.setColour (Colour (0xff1a1f25));
        g.fillRect (bar);
        g.setColour (colourFor (l));
        g.fillRect (bar.withWidth ((int) (bar.getWidth() * jmin (1.0f, l * 4.0f)))); // escala x4: un canal rara vez pasa del 25 %
        g.setColour (theme::text);
        g.drawText (String (l * 100.0f, 2) + " %" + (idle ? "   en reposo (sin CPU)" : ""), row.reduced (8, 0), Justification::centredLeft);
    }
}

void ProcessMonitor::resized()
{
    auto b = getLocalBounds().reduced (12).removeFromBottom (30);
    resetBtn.setBounds (b.removeFromLeft (180));
    b.removeFromLeft (8);
    optimiseBtn.setBounds (b.removeFromLeft (180));
}
}
