#include "core/LoopbackCapture.h"

#if JUCE_WINDOWS
 #include <windows.h>
 #include <mmdeviceapi.h>
 #include <audioclient.h>
 #include <ksmedia.h>
 #pragma comment (lib, "ole32.lib")
#endif

namespace syntri
{
using namespace juce;

LoopbackCapture::LoopbackCapture() : Thread ("Captura de lo que suena") {}
LoopbackCapture::~LoopbackCapture() { stop(); }

bool LoopbackCapture::isAvailable()
{
   #if JUCE_WINDOWS
    return true;
   #else
    return false;
   #endif
}

bool LoopbackCapture::start (String& error)
{
    if (! isAvailable()) { error = "La captura de lo que suena en la computadora solo esta disponible en Windows."; return false; }
    if (isThreadRunning()) return true;
    fifo.reset();
    ok = false;
    lastError = {};
    started.reset();
    startThread (Thread::Priority::high);
    started.wait (3000);
    if (! ok.load())
    {
        error = lastError.isNotEmpty() ? lastError : String ("No se pudo iniciar la captura.");
        stop();
        return false;
    }
    return true;
}

void LoopbackCapture::stop()
{
    signalThreadShouldExit();
    stopThread (3000);
}

void LoopbackCapture::push (const float* l, const float* r, int n)
{
    int s1, n1, s2, n2;
    fifo.prepareToWrite (n, s1, n1, s2, n2);
    if (n1 > 0) { buffer.copyFrom (0, s1, l, n1); buffer.copyFrom (1, s1, r, n1); }
    if (n2 > 0) { buffer.copyFrom (0, s2, l + n1, n2); buffer.copyFrom (1, s2, r + n1, n2); }
    fifo.finishedWrite (n1 + n2);
}

int LoopbackCapture::read (AudioBuffer<float>& dest, int maxSamples)
{
    int s1, n1, s2, n2;
    fifo.prepareToRead (jmin (maxSamples, fifo.getNumReady()), s1, n1, s2, n2);
    dest.setSize (2, n1 + n2, false, false, true);
    for (int c = 0; c < 2; ++c)
    {
        if (n1 > 0) dest.copyFrom (c, 0, buffer, c, s1, n1);
        if (n2 > 0) dest.copyFrom (c, n1, buffer, c, s2, n2);
    }
    fifo.finishedRead (n1 + n2);
    return n1 + n2;
}

void LoopbackCapture::run()
{
   #if JUCE_WINDOWS
    const HRESULT co = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* enumerator = nullptr;
    IMMDevice* device = nullptr;
    IAudioClient* client = nullptr;
    IAudioCaptureClient* capture = nullptr;
    WAVEFORMATEX* fmt = nullptr;
    auto fail = [this] (const char* what, HRESULT hr) {
        lastError = String (what) + " (error 0x" + String::toHexString ((int) hr) + ")";
        started.signal();
    };
    HRESULT hr = CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof (IMMDeviceEnumerator), (void**) &enumerator);
    if (FAILED (hr)) { fail ("No se pudo abrir el sistema de audio de Windows", hr); goto done; }
    hr = enumerator->GetDefaultAudioEndpoint (eRender, eConsole, &device);
    if (FAILED (hr)) { fail ("No hay salida de audio por defecto en Windows", hr); goto done; }
    hr = device->Activate (__uuidof (IAudioClient), CLSCTX_ALL, nullptr, (void**) &client);
    if (FAILED (hr)) { fail ("No se pudo activar la salida de audio", hr); goto done; }
    hr = client->GetMixFormat (&fmt);
    if (FAILED (hr) || fmt == nullptr) { fail ("No se pudo leer el formato de la salida", hr); goto done; }
    hr = client->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 2000000 /* 200 ms */, 0, fmt, nullptr);
    if (FAILED (hr)) { fail ("No se pudo iniciar la captura (loopback)", hr); goto done; }
    hr = client->GetService (__uuidof (IAudioCaptureClient), (void**) &capture);
    if (FAILED (hr)) { fail ("No se pudo crear el capturador", hr); goto done; }
    {
        rate = (double) fmt->nSamplesPerSec;
        const int chans = jmax (1, (int) fmt->nChannels);
        bool isFloat = fmt->wFormatTag == WAVE_FORMAT_IEEE_FLOAT;
        int bits = fmt->wBitsPerSample;
        if (fmt->wFormatTag == WAVE_FORMAT_EXTENSIBLE)
        {
            auto* ext = reinterpret_cast<WAVEFORMATEXTENSIBLE*> (fmt);
            isFloat = IsEqualGUID (ext->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT) != 0;
            bits = fmt->wBitsPerSample;
        }
        hr = client->Start();
        if (FAILED (hr)) { fail ("No se pudo arrancar la captura", hr); goto done; }
        ok = true;
        started.signal();
        std::vector<float> l, r;
        while (! threadShouldExit())
        {
            UINT32 packet = 0;
            if (FAILED (capture->GetNextPacketSize (&packet))) break;
            if (packet == 0) { Thread::sleep (5); continue; }
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            if (FAILED (capture->GetBuffer (&data, &frames, &flags, nullptr, nullptr))) break;
            l.assign (frames, 0.0f);
            r.assign (frames, 0.0f);
            if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) == 0 && data != nullptr)
            {
                for (UINT32 i = 0; i < frames; ++i)
                {
                    auto sampleAt = [&] (int ch) -> float {
                        const int c = jmin (ch, chans - 1);
                        if (isFloat && bits == 32) return reinterpret_cast<const float*> (data)[i * chans + c];
                        if (bits == 16) return reinterpret_cast<const int16*> (data)[i * chans + c] / 32768.0f;
                        if (bits == 32) return (float) (reinterpret_cast<const int32*> (data)[i * chans + c] / 2147483648.0);
                        if (bits == 24)
                        {
                            const uint8* p = data + (i * chans + c) * 3;
                            const int v = (int) ((uint32) p[0] << 8 | (uint32) p[1] << 16 | (uint32) p[2] << 24) >> 8;
                            return v / 8388608.0f;
                        }
                        return 0.0f;
                    };
                    l[i] = sampleAt (0);
                    r[i] = sampleAt (1);
                }
            }
            capture->ReleaseBuffer (frames);
            push (l.data(), r.data(), (int) frames);
        }
        client->Stop();
    }
done:
    if (! ok.load()) started.signal();
    if (capture != nullptr) capture->Release();
    if (client != nullptr) client->Release();
    if (fmt != nullptr) CoTaskMemFree (fmt);
    if (device != nullptr) device->Release();
    if (enumerator != nullptr) enumerator->Release();
    if (SUCCEEDED (co)) CoUninitialize();
   #endif
}
}
