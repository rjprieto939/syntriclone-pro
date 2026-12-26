// El cable entre la consola 1604 y la grabadora B-16: 16 idas y 16 vueltas de audio, y el mando a distancia. Son dos programas
// distintos; se encuentran en una memoria compartida, asi que vale entre plugins del mismo DAW, entre dos programas sueltos y dentro
// de XStudio (ahi con una memoria propia). La grabadora sabe cuanto tarda la vuelta entera y corrige al grabar encima.
#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <memory>

namespace xstudio
{
struct CableData
{
    static constexpr int kWays = 16, kRing = 32768; static constexpr juce::uint32 kMagic = 0xb1616042;
    std::atomic<juce::uint32> magic; std::atomic<juce::int64> tapeAlive, tapeId, deskAlive, deskId; std::atomic<double> tapeRate, deskRate;
    std::atomic<juce::uint64> sendW, backW; std::atomic<juce::int64> mixedFrom; std::atomic<juce::uint32> sendMask, backMask;
    std::atomic<double> counter; std::atomic<int> mode, flags; std::atomic<juce::uint32> armed, has, takes, takeMask; std::atomic<float> meter[kWays], takePan[kWays];      // flags: 1 graba o lista, 2 cinta virgen, 4 espera el primer golpe
    struct Order { std::atomic<int> kind; std::atomic<double> value; } order[32]; std::atomic<juce::uint32> orderW;
    float send[kWays][kRing], back[kWays][kRing];
};
class TapeCable
{
public:
    enum Order { stop = 1, play, forward, rewind, pause, record, zero, arm };      // arm: valor = pista
    TapeCable (bool isTape, std::shared_ptr<CableData> own = {}) : tape (isTape), id (juce::Random::getSystemRandom().nextInt64() | 1), mine (std::move (own))
    {
        if (mine != nullptr) { d = mine.get(); d->magic = CableData::kMagic; return; }
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("XStudio cable B-16.mem"); constexpr auto size = (juce::int64) sizeof (CableData);
        if (f.getSize() < size) { juce::FileOutputStream o (f); if (! o.openedOk()) return; o.setPosition (size - 1); o.writeByte (0); }
        map = std::make_unique<juce::MemoryMappedFile> (f, juce::MemoryMappedFile::readWrite); if (map->getData() == nullptr || map->getSize() < (size_t) size) { map.reset(); return; } d = static_cast<CableData*> (map->getData()); d->magic = CableData::kMagic;
    }
    ~TapeCable() { if (d != nullptr && who().load() == id) { alive().store (0); who().store (0); } }
    // hilo de audio, cada bloque: true si las dos puntas estan puestas y van a la misma frecuencia
    bool ready (double rate)
    {
        if (d == nullptr) return false; const auto now = juce::Time::currentTimeMillis(); if (who().load() != id) { if (now - alive().load() < 1500) return linked = false; who() = id; first = true; } alive() = now; (tape ? d->tapeRate : d->deskRate) = rate;
        const bool other = now - (tape ? d->deskAlive : d->tapeAlive).load() < 1500 && std::abs ((tape ? d->deskRate : d->tapeRate).load() - rate) < 1; if (other && ! linked) first = true; return linked = other;
    }
    bool connected() const { return linked.load(); } CableData* data() const { return d; }
    void command (Order k, double v = 0) { if (d == nullptr) return; const auto w = d->orderW.load(); auto& o = d->order[w % 32]; o.kind = (int) k; o.value = v; d->orderW = w + 1; }
    // lado de la cinta: ordenes que llegan
    template <typename F> void orders (F&& f) { if (d == nullptr) return; const auto w = d->orderW.load(); if (! heard) { orderR = w; heard = true; } for (; orderR != w; ++orderR) { auto& o = d->order[orderR % 32]; f ((Order) o.kind.load(), o.value.load()); } }
    void write (const float* const* from, int n) { auto& W = tape ? d->backW : d->sendW; auto* ring = tape ? d->back : d->send; const auto w = W.load (std::memory_order_relaxed); juce::uint32 m = 0; for (int c = 0; c < CableData::kWays; ++c) { if (from[c] == nullptr) continue; m |= 1u << c; for (int i = 0; i < n; ++i) ring[c][(w + (juce::uint64) i) % CableData::kRing] = from[c][i]; } (tape ? d->backMask : d->sendMask) = m; W.store (w + (juce::uint64) n, std::memory_order_release); }
    juce::uint64 written() const { return (tape ? d->backW : d->sendW).load(); }
    // lee n muestras de la otra punta; devuelve su numero de orden, o -1 si aun no hay
    juce::int64 read (float* const* to, bool* on, int n)
    {
        auto& W = tape ? d->sendW : d->backW; auto* ring = tape ? d->send : d->back; const auto w = (juce::int64) W.load (std::memory_order_acquire); if (first) { spare = 0; first = false; r = w - n; }
        if (w < r + n) { spare = juce::jmin (spare + n, CableData::kRing / 4); r = w - n - spare; } else if (w - r > n * 3 + spare + CableData::kRing / 8) r = w - n - spare; if (r < 0) { r = w - n; for (int c = 0; c < CableData::kWays; ++c) on[c] = false; if (r < 0) return -1; }
        const auto m = (tape ? d->sendMask : d->backMask).load(); for (int c = 0; c < CableData::kWays; ++c) { on[c] = m >> c & 1; if (on[c]) for (int i = 0; i < n; ++i) to[c][i] = ring[c][(juce::uint64) (r + i) % CableData::kRing]; } const auto was = r; r += n; return was;
    }
private:
    std::atomic<juce::int64>& alive() { return tape ? d->tapeAlive : d->deskAlive; } std::atomic<juce::int64>& who() { return tape ? d->tapeId : d->deskId; }
    const bool tape; const juce::int64 id; std::shared_ptr<CableData> mine; std::unique_ptr<juce::MemoryMappedFile> map; CableData* d = nullptr; std::atomic<bool> linked { false }; bool first = true, heard = false; juce::int64 r = 0; int spare = 0; juce::uint32 orderR = 0;
};
}
