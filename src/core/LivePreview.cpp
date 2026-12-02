#include "core/LivePreview.h"

namespace syntri
{
using namespace juce;

LivePreview::LivePreview() : Thread ("SyntriClone Live Preview")
{
    startThread (Thread::Priority::normal);
}

LivePreview::~LivePreview()
{
    signalThreadShouldExit();
    wake.signal();
    stopThread (4000);
}

std::shared_ptr<AudioBuffer<float>> LivePreview::renderNow (const Render& r, uint32 gen)
{
    auto out = std::make_shared<AudioBuffer<float>> (original);
    r (*out, rate, [this, gen] { return generation.load() != gen || threadShouldExit(); });
    return out;
}

void LivePreview::start (AudioBuffer<float>&& o, double sr, int64 offset, Render render)
{
    const uint32 gen = ++generation;
    original = std::move (o);
    rate = sr;
    docOffset = offset;
    auto p = renderNow (render, gen);
    const SpinLock::ScopedLockType sl (swapLock);
    processed = std::move (p);
}

void LivePreview::update (Render render)
{
    {
        const ScopedLock sl (requestLock);
        nextRender = std::move (render);
        ++generation; // cancela el procesado en curso
        pending = true;
    }
    wake.signal();
}

void LivePreview::stop()
{
    ++generation;
    const ScopedLock sl (requestLock);
    nextRender = nullptr;
    pending = false;
}

void LivePreview::run()
{
    while (! threadShouldExit())
    {
        wake.wait (200);
        Render r;
        uint32 gen;
        {
            const ScopedLock sl (requestLock);
            if (! pending.load() || nextRender == nullptr)
                continue;
            r = nextRender;
            gen = generation.load();
            pending = false;
        }
        busy = true;
        auto p = renderNow (r, gen);
        if (generation.load() == gen)
        {
            const SpinLock::ScopedLockType sl (swapLock);
            processed = std::move (p);
        }
        busy = false;
    }
}

void LivePreview::renderBlock (AudioBuffer<float>& dest, int n, int64 start)
{
    dest.clear (0, n);
    std::shared_ptr<AudioBuffer<float>> proc;
    {
        const SpinLock::ScopedTryLockType sl (swapLock);
        if (! sl.isLocked())
            return;
        proc = processed;
    }
    const auto* src = (bypass.load() || proc == nullptr) ? &original : proc.get();
    const int len = src->getNumSamples();
    processedLength = len;
    if (len == 0 || src->getNumChannels() == 0)
        return;
    // Bucle propio sobre la duracion procesada (los efectos de tiempo cambian la longitud)
    for (int ch = 0; ch < dest.getNumChannels(); ++ch)
    {
        const float* s = src->getReadPointer (jmin (ch, src->getNumChannels() - 1));
        float* d = dest.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
            d[i] = s[(start + i) % len];
    }
}

int64 LivePreview::mapToDoc (int64 enginePos) const
{
    const auto len = std::max<int64> (1, processedLength.load());
    const auto origLen = (int64) original.getNumSamples();
    const auto within = enginePos % len;
    return docOffset + (len == origLen ? within : (int64) ((double) within * origLen / len));
}
}
