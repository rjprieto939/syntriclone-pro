#include <juce_core/juce_core.h>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <psapi.h>
 #pragma comment (lib, "psapi.lib")
#elif JUCE_LINUX
 #include <unistd.h>
#endif
#include "core/AudioEngine.h"
#include "fx/LiveInput.h"

namespace syntri
{
using namespace juce;

AudioEngine::AudioEngine()
{
    for (int i = 0; i < 2; ++i)
    {
        peak[i] = 0.0f;
        rms[i] = 0.0f;
        clip[i] = false;
    }
    recPtrs.allocate (64, true);
    for (auto& m : monitorInputs) m = -1;
    for (auto& p : monitorPan) p = 0.0f;
    writerThread.startThread (Thread::Priority::high);
    deviceManager.addAudioCallback (this);
}

AudioEngine::~AudioEngine()
{
    stopRecording();
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();
    writerThread.stopThread (2000);
}

void AudioEngine::requestSampleRate (double sr)
{
    auto* dev = deviceManager.getCurrentAudioDevice();
    if (dev == nullptr || std::abs (dev->getCurrentSampleRate() - sr) < 0.5 || isRecording())
        return;
    if (! dev->getAvailableSampleRates().contains (sr))
        return; // el motor remuestrea en tiempo real

    auto setup = deviceManager.getAudioDeviceSetup();
    setup.sampleRate = sr;
    deviceManager.setAudioDeviceSetup (setup, true);
}

// ============================================================================
void AudioEngine::setSource (PlaybackSource* src)
{
    if (source.load() != src)
    {
        stop();
        source = src;
    }
}

void AudioEngine::play (int64 from, int64 to, bool loop)
{
    auto* src = source.load();
    if (src == nullptr)
        return;
    const auto len = src->getSourceLength();
    if (to <= from || to > len)
        to = len;
    if (from >= to)
        return;
    {
        const ScopedLock sl (transportLock);
        playStart = from;
        playEnd = to;
        position = (double) from;
        looping = loop;
    }
    playing = true;
    sendChangeMessage();
}

void AudioEngine::stop()
{
    if (playing.exchange (false))
        sendChangeMessage();
}

// ============================================================================
bool AudioEngine::startRecording (const std::vector<std::vector<int>>& channelMap, String& error)
{
    if (isRecording())
        return true;
    auto* dev = deviceManager.getCurrentAudioDevice();
    if (dev == nullptr)
    {
        error = "No hay dispositivo de audio abierto.";
        return false;
    }
    const int numIns = dev->getActiveInputChannels().countNumberOfSetBits();
    if (numIns == 0)
    {
        error = "El dispositivo no tiene entradas activas. Revisa Opciones > Dispositivos de audio.";
        return false;
    }

    recordSampleRate = dev->getCurrentSampleRate();
    auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("SyntriClonePro").getChildFile ("rec");
    dir.createDirectory();

    std::vector<std::unique_ptr<RecTarget>> targets;
    for (auto& inputs : channelMap)
    {
        auto t = std::make_unique<RecTarget>();
        for (int in : inputs)
            t->inputs.push_back (jlimit (0, numIns - 1, in));
        if (t->inputs.empty())
            t->inputs.push_back (0);
        t->file = dir.getNonexistentChildFile ("take", ".wav", false);

        std::unique_ptr<OutputStream> out = std::make_unique<FileOutputStream> (t->file);
        WavAudioFormat wav;
        auto writer = wav.createWriterFor (out, AudioFormatWriterOptions{}
                                                    .withSampleRate (recordSampleRate)
                                                    .withNumChannels ((int) t->inputs.size())
                                                    .withBitsPerSample (32)
                                                    .withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint));
        if (writer == nullptr)
        {
            error = "No se pudo crear el archivo de grabacion.";
            return false;
        }
        t->writer = std::make_unique<AudioFormatWriter::ThreadedWriter> (writer.release(), writerThread, 1 << 17);
        targets.push_back (std::move (t));
    }

    {
        const ScopedLock sl (writerLock);
        recTargets = std::move (targets);
        recordedSamples = 0;
    }
    recording = true;
    sendChangeMessage();
    return true;
}

Array<File> AudioEngine::stopRecording()
{
    Array<File> files;
    if (! recording.exchange (false))
        return files;

    std::vector<std::unique_ptr<RecTarget>> old;
    {
        const ScopedLock sl (writerLock);
        old = std::move (recTargets);
        recTargets.clear();
    }
    for (auto& t : old)
    {
        t->writer.reset(); // vacia el FIFO y cierra el archivo
        files.add (t->file);
    }
    sendChangeMessage();
    return files;
}

// ============================================================================
AudioEngine::MeterValues AudioEngine::getMeters() const
{
    MeterValues v;
    auto& self = const_cast<AudioEngine&> (*this);
    for (int i = 0; i < 2; ++i)
    {
        v.peak[i] = self.peak[i].exchange (0.0f);
        v.rms[i] = self.rms[i].exchange (0.0f);
        v.clipped[i] = clip[i].load();
    }
    return v;
}

void AudioEngine::resetClip()
{
    clip[0] = clip[1] = false;
}

void AudioEngine::updateMeters (const float* const* data, int numChans, int numSamples)
{
    if (numChans <= 0 || numSamples <= 0)
        return;
    for (int i = 0; i < 2; ++i)
    {
        const float* d = data[jmin (i, numChans - 1)];
        if (d == nullptr)
            continue;
        float pk = 0.0f;
        double sum = 0.0;
        for (int n = 0; n < numSamples; ++n)
        {
            const float a = std::abs (d[n]);
            pk = jmax (pk, a);
            sum += (double) d[n] * d[n];
        }
        const float r = (float) std::sqrt (sum / numSamples);
        if (pk > peak[i].load())
            peak[i] = pk;
        if (r > rms[i].load())
            rms[i] = r;
        if (pk >= 0.9999f)
            clip[i] = true;
    }
}

void AudioEngine::audioDeviceAboutToStart (AudioIODevice* dev)
{
    deviceSampleRate = dev->getCurrentSampleRate();
    fx::LiveInput::rate = deviceSampleRate.load();
    blockSize = dev->getCurrentBufferSizeSamples();
    const int bs = jmax (512, dev->getCurrentBufferSizeSamples());
    const int outs = jmax (2, dev->getActiveOutputChannels().countNumberOfSetBits());
    scratch.setSize (jmax (2, outs), bs * 32 + 16);
    outBuffer.setSize (outs, bs * 2);
    sendChangeMessage();
}

void AudioEngine::audioDeviceStopped() {}

void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs,
                                                    int numOutputs, int numSamples,
                                                    const AudioIODeviceCallbackContext&)
{
    const auto cbStart = Time::getHighResolutionTicks();
    struct LoadMeter
    {
        AudioEngine& e; int64 start; int n;
        ~LoadMeter()
        {
            const double sec = (double) (Time::getHighResolutionTicks() - start) / (double) Time::getHighResolutionTicksPerSecond();
            const double budget = n / jmax (1.0, e.deviceSampleRate.load());
            const float l = (float) (sec / budget);
            e.cbLoad = e.cbLoad.load() * 0.95f + l * 0.05f;
            if (l > e.cbPeak.load()) e.cbPeak = l;
            if (l > 1.0f) e.overruns = e.overruns.load() + 1; // el bloque tardo mas que su tiempo real
            e.callbacks = e.callbacks.load() + 1;
        }
    } meter { *this, cbStart, numSamples };
    // entrada en vivo para el microfono de la unidad de dub (solo si alguna la usa)
    fx::LiveInput::write (inputs, numInputs, numSamples);
    // ---------------- Grabacion
    if (recording.load())
    {
        const ScopedTryLock sl (writerLock);
        if (sl.isLocked())
        {
            for (auto& t : recTargets)
            {
                const int n = jmin ((int) t->inputs.size(), 64);
                for (int c = 0; c < n; ++c)
                {
                    const int in = t->inputs[(size_t) c];
                    recPtrs[c] = in < numInputs ? inputs[in] : nullptr;
                }
                bool ok = true;
                for (int c = 0; c < n; ++c)
                    ok = ok && recPtrs[c] != nullptr;
                if (ok)
                    t->writer->write (recPtrs.get(), numSamples);
            }
            recordedSamples += numSamples;
        }
        updateMeters (inputs, numInputs, numSamples);
    }

    // ---------------- Reproduccion
    if (outBuffer.getNumChannels() < jmax (2, numOutputs) || outBuffer.getNumSamples() < numSamples)
        outBuffer.setSize (jmax (2, numOutputs), numSamples, false, false, true);
    outBuffer.clear();

    auto* src = source.load();
    if (playing.load() && src != nullptr)
    {
        const ScopedTryLock tl (transportLock);
        if (tl.isLocked())
        {
            const double ratio = src->getSourceSampleRate() / jmax (1.0, deviceSampleRate.load());
            double pos = position.load();
            const int nch = jmin (outBuffer.getNumChannels(), scratch.getNumChannels());

            if (std::abs (ratio - 1.0) < 1.0e-9)
            {
                auto p = (int64) pos;
                int done = 0;
                while (done < numSamples)
                {
                    auto avail = playEnd - p;
                    if (avail <= 0)
                    {
                        if (looping.load())
                        {
                            p = playStart;
                            continue;
                        }
                        playing = false;
                        break;
                    }
                    const int chunk = (int) std::min<int64> (avail, numSamples - done);
                    AudioBuffer<float> view (scratch.getArrayOfWritePointers(), nch, chunk);
                    src->renderBlock (view, chunk, p);
                    for (int ch = 0; ch < nch; ++ch)
                        outBuffer.copyFrom (ch, done, view, ch, 0, chunk);
                    done += chunk;
                    p += chunk;
                }
                position = (double) p;
            }
            else
            {
                const int needed = (int) std::ceil (numSamples * ratio) + 3;
                if (needed <= scratch.getNumSamples())
                {
                    const auto base = (int64) std::floor (pos);
                    AudioBuffer<float> view (scratch.getArrayOfWritePointers(), nch, needed);
                    src->renderBlock (view, needed, base);
                    for (int ch = 0; ch < nch; ++ch)
                    {
                        const float* s = view.getReadPointer (ch);
                        float* d = outBuffer.getWritePointer (ch);
                        for (int i = 0; i < numSamples; ++i)
                        {
                            const double sp = pos - (double) base + i * ratio;
                            const int idx = (int) sp;
                            const float frac = (float) (sp - idx);
                            d[i] = s[idx] + frac * (s[idx + 1] - s[idx]);
                        }
                    }
                }
                pos += numSamples * ratio;
                if (pos >= (double) playEnd)
                {
                    if (looping.load())
                        pos = (double) playStart + std::fmod (pos - (double) playEnd, (double) std::max<int64> (1, playEnd - playStart));
                    else
                        playing = false;
                }
                position = pos;
            }
        }
    }

    else if (src != nullptr && ! playing.load())
    {
        AudioBuffer<float> view (outBuffer.getArrayOfWritePointers(), outBuffer.getNumChannels(), numSamples);
        src->renderIdle (view, numSamples);
    }

    if (auto* ins = outputInsert.load())
        if (! ins->isEmpty())
        {
            AudioBuffer<float> view (outBuffer.getArrayOfWritePointers(), outBuffer.getNumChannels(), numSamples);
            ins->process (view, numSamples);
        }

    // Fuente auxiliar (mesa de Xtraker): se suma despues de los inserts de salida
    {
        const SpinLock::ScopedTryLockType sl (auxLock);
        if (sl.isLocked() && aux != nullptr)
        {
            AudioBuffer<float> view (outBuffer.getArrayOfWritePointers(), jmin (2, outBuffer.getNumChannels()), numSamples);
            aux->takeInput (inputs, numInputs, numSamples, deviceSampleRate.load());
            aux->addTo (view, numSamples, deviceSampleRate.load());
        }
    }

    // Sonido del sistema (bienvenida)
    {
        const SpinLock::ScopedTryLockType sl (sysLock);
        if (sl.isLocked() && sysSound != nullptr && sysPos < sysSound->getNumSamples())
        {
            const int m = jmin (numSamples, sysSound->getNumSamples() - sysPos);
            for (int c = 0; c < jmin (2, outBuffer.getNumChannels()); ++c)
                outBuffer.addFrom (c, 0, *sysSound, jmin (c, sysSound->getNumChannels() - 1), sysPos, m);
            sysPos += m;
        }
    }

    // Monitoreo de entradas por software (se suma a la mezcla)
    if (! monitorOnlyWhileRecording.load() || recording.load())
    {
        const float mg = monitorGain.load();
        for (int m = 0; m < maxMonitors; ++m)
        {
            const int in = monitorInputs[(size_t) m].load();
            if (in < 0 || in >= numInputs || inputs[in] == nullptr) continue;
            const float pn = jlimit (-1.0f, 1.0f, monitorPan[(size_t) m].load());
            outBuffer.addFrom (0, 0, inputs[in], numSamples, mg * jmin (1.0f, 1.0f - pn));
            outBuffer.addFrom (1, 0, inputs[in], numSamples, mg * jmin (1.0f, 1.0f + pn));
        }
    }

    // Salidas: la mezcla estereo va al par principal elegido; el resto en silencio (o espejo)
    const int pair = jmax (0, mainOutPair.load());
    const bool mirror = mirrorToAllOutputs.load();
    for (int ch = 0; ch < numOutputs; ++ch)
    {
        if (outputs[ch] == nullptr) continue;
        const int rel = ch - pair * 2;
        if (rel == 0 || rel == 1)
            FloatVectorOperations::copy (outputs[ch], outBuffer.getReadPointer (rel), numSamples);
        else if (mirror)
            FloatVectorOperations::copy (outputs[ch], outBuffer.getReadPointer (ch & 1), numSamples);
        else
            FloatVectorOperations::clear (outputs[ch], numSamples);
    }
    // si el par elegido no existe (p. ej. se desactivaron salidas), se usan las salidas 1-2
    if (pair * 2 + 1 >= numOutputs)
        for (int ch = 0; ch < jmin (2, numOutputs); ++ch)
            if (outputs[ch] != nullptr)
                FloatVectorOperations::copy (outputs[ch], outBuffer.getReadPointer (ch), numSamples);

    if (! recording.load())
        updateMeters (outBuffer.getArrayOfReadPointers(), outBuffer.getNumChannels(), numSamples);
    // toma para SAMPLEAR (salida de la aplicacion o entradas 1-2)
    if (const int tm = tapMode.load(); tm == 1)
        writeTap (outBuffer.getArrayOfReadPointers(), outBuffer.getNumChannels(), numSamples);
    else if (tm == 2 && numInputs > 0)
        writeTap (inputs, numInputs, numSamples);
}

void AudioEngine::writeTap (const float* const* chans, int numChans, int numSamples)
{
    int s1, n1, s2, n2;
    tapFifo.prepareToWrite (numSamples, s1, n1, s2, n2);
    for (int c = 0; c < 2; ++c)
    {
        const float* src = chans[jmin (c, numChans - 1)];
        if (src == nullptr) continue;
        if (n1 > 0) tapBuffer.copyFrom (c, s1, src, n1);
        if (n2 > 0) tapBuffer.copyFrom (c, s2, src + n1, n2);
    }
    tapFifo.finishedWrite (n1 + n2);
}

int AudioEngine::readTap (AudioBuffer<float>& dest, int maxSamples)
{
    int s1, n1, s2, n2;
    tapFifo.prepareToRead (jmin (maxSamples, tapFifo.getNumReady()), s1, n1, s2, n2);
    dest.setSize (2, n1 + n2, false, false, true);
    for (int c = 0; c < 2; ++c)
    {
        if (n1 > 0) dest.copyFrom (c, 0, tapBuffer, c, s1, n1);
        if (n2 > 0) dest.copyFrom (c, n1, tapBuffer, c, s2, n2);
    }
    tapFifo.finishedRead (n1 + n2);
    return n1 + n2;
}
}

namespace syntri
{
using namespace juce;

StringArray AudioEngine::getActiveInputNames() const
{
    StringArray out;
    if (auto* dev = const_cast<AudioDeviceManager&> (deviceManager).getCurrentAudioDevice())
    {
        const auto names = dev->getInputChannelNames();
        const auto bits = dev->getActiveInputChannels();
        for (int i = 0; i < names.size(); ++i)
            if (bits[i]) out.add (names[i].isNotEmpty() ? names[i] : "Entrada " + String (i + 1));
    }
    return out;
}

StringArray AudioEngine::getActiveOutputNames() const
{
    StringArray out;
    if (auto* dev = const_cast<AudioDeviceManager&> (deviceManager).getCurrentAudioDevice())
    {
        const auto names = dev->getOutputChannelNames();
        const auto bits = dev->getActiveOutputChannels();
        for (int i = 0; i < names.size(); ++i)
            if (bits[i]) out.add (names[i].isNotEmpty() ? names[i] : "Salida " + String (i + 1));
    }
    return out;
}

double AudioEngine::getProcessMemoryMB()
{
   #if JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS pmc {};
    if (GetProcessMemoryInfo (GetCurrentProcess(), &pmc, sizeof (pmc)))
        return (double) pmc.WorkingSetSize / (1024.0 * 1024.0);
    return -1.0;
   #elif JUCE_LINUX
    juce::File f ("/proc/self/statm");
    juce::StringArray t;
    t.addTokens (f.loadFileAsString(), " ", {});
    if (t.size() >= 2)
        return t[1].getDoubleValue() * (double) sysconf (_SC_PAGESIZE) / (1024.0 * 1024.0);
    return -1.0;
   #else
    return -1.0;
   #endif
}

String AudioEngine::optimiseLatency (bool allowAsio, int minBuffer)
{
    auto& dm = deviceManager;
    const auto before = getLatencyInfo();
    auto setup = dm.getAudioDeviceSetup();
    const String curType = dm.getCurrentAudioDeviceType();
    String target;
    for (auto* t : dm.getAvailableDeviceTypes())
    {
        t->scanForDevices();
        const auto name = t->getTypeName();
        if (allowAsio && name == "ASIO" && ! t->getDeviceNames().isEmpty()) { target = name; break; }
        if (name.containsIgnoreCase ("Low Latency") && ! t->getDeviceNames().isEmpty()
            && (curType == "Windows Audio" || curType == "DirectSound" || curType.isEmpty()))
            target = name;
    }
    if (target.isNotEmpty() && target != curType)
    {
        dm.setCurrentAudioDeviceType (target, true);
        auto* type = dm.getCurrentDeviceTypeObject();
        auto ns = dm.getAudioDeviceSetup();
        // mismos puntos finales si existen en el nuevo tipo (WASAPI comparte nombres)
        if (type != nullptr)
        {
            if (type->getDeviceNames (false).contains (setup.outputDeviceName)) ns.outputDeviceName = setup.outputDeviceName;
            if (type->getDeviceNames (true).contains (setup.inputDeviceName)) ns.inputDeviceName = setup.inputDeviceName;
        }
        ns.useDefaultInputChannels = ns.useDefaultOutputChannels = true;
        ns.sampleRate = setup.sampleRate;
        const auto err = dm.setAudioDeviceSetup (ns, true);
        if (err.isNotEmpty() || dm.getCurrentAudioDevice() == nullptr)
        {
            // no funciono: se vuelve a lo anterior
            dm.setCurrentAudioDeviceType (curType, true);
            dm.setAudioDeviceSetup (setup, true);
            target = {};
        }
    }
    if (auto* dev = dm.getCurrentAudioDevice())
    {
        auto sizes = dev->getAvailableBufferSizes();
        int best = dev->getCurrentBufferSizeSamples();
        for (int b : sizes)
            if (b >= minBuffer) { best = b; break; } // la lista viene ordenada de menor a mayor
        if (! sizes.isEmpty() && best < dev->getCurrentBufferSizeSamples())
        {
            auto ns = dm.getAudioDeviceSetup();
            ns.bufferSize = best;
            dm.setAudioDeviceSetup (ns, true);
        }
    }
    const auto after = getLatencyInfo();
    auto ms = [] (const LatencyInfo& li, int s) { return String (s * 1000.0 / jmax (1.0, li.sampleRate), 1) + " ms"; };
    return "Driver: " + before.driver + " -> " + after.driver + "\nBuffer: " + String (before.bufferSamples) + " -> " + String (after.bufferSamples)
         + " muestras\nLatencia de salida: " + ms (before, before.outputSamples + before.bufferSamples) + " -> " + ms (after, after.outputSamples + after.bufferSamples);
}

AudioEngine::LatencyInfo AudioEngine::getLatencyInfo() const
{
    LatencyInfo li;
    if (auto* dev = const_cast<AudioDeviceManager&> (deviceManager).getCurrentAudioDevice())
    {
        li.bufferSamples = dev->getCurrentBufferSizeSamples();
        li.inputSamples = dev->getInputLatencyInSamples();
        li.outputSamples = dev->getOutputLatencyInSamples();
        li.sampleRate = dev->getCurrentSampleRate();
        li.device = dev->getName();
        li.driver = dev->getTypeName();
    }
    return li;
}
}
