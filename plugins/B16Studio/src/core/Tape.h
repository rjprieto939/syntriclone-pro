// B-16: la cinta. 16 pistas de flujo magnetico (lo que queda grabado, ya con su saturacion y su Dolby), en trozos que se
// reservan fuera del hilo de audio. 2400 pies a 15 ips = 32 minutos.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

namespace b16
{
constexpr int kTracks = 16;
constexpr double kReelSeconds = 1920.0;

class Tape
{
public:
    static constexpr int kChunk = 1 << 16, kMaxChunks = 2900;      // 32 min a 96 kHz
    static constexpr float kScale = 16383.0f;                        // 1,0 de flujo; llega a 2,0
    ~Tape() { erase(); }

    double rate() const { return sr.load(); }
    void setRate (double r) { if (empty()) sr = r > 96000 ? r / 2 : r; }      // solo con la cinta virgen: lo grabado manda
    int64_t length() const { return (int64_t) (kReelSeconds * rate()); }
    bool empty() const { for (auto& u : used) if (u.load() > 0) return false; return true; }
    bool has (int t) const { return used[(size_t) t].load() > 0; }
    int64_t end (int t) const { return used[(size_t) t].load(); }        // ultima muestra grabada de la pista
    int64_t end() const { int64_t e = 0; for (auto& u : used) e = std::max (e, u.load()); return e; }

    float at (int t, int64_t i) const
    {
        if (i < 0 || i >= (int64_t) kChunk * kMaxChunks) return 0; const auto* c = data[(size_t) t][(size_t) (i / kChunk)].load (std::memory_order_acquire); return c != nullptr ? (float) c[i % kChunk] * (1.0f / kScale) : 0.0f;
    }
    // hilo de audio: false si ese trozo aun no esta reservado
    bool put (int t, int64_t i, float v)
    {
        if (i < 0 || i >= length()) return false; auto* c = data[(size_t) t][(size_t) (i / kChunk)].load (std::memory_order_acquire); if (c == nullptr) return false;
        c[i % kChunk] = (int16_t) std::lrint (std::clamp (v * kScale, -32767.0f, 32767.0f)); if (i >= used[(size_t) t].load (std::memory_order_relaxed)) used[(size_t) t].store (i + 1, std::memory_order_relaxed); changed.store (true, std::memory_order_relaxed); return true;
    }
    // fuera del hilo de audio
    bool reserve (int t, int64_t from, int64_t to)
    {
        from = std::max<int64_t> (0, from); to = std::min (to, length()); for (int64_t c = from / kChunk; c * kChunk < to; ++c) { auto& p = data[(size_t) t][(size_t) c]; if (p.load() != nullptr) continue; auto* n = new (std::nothrow) int16_t[kChunk] {}; if (n == nullptr) return false; p.store (n, std::memory_order_release); } return true;
    }
    // borrar libera memoria: solo con el hilo de audio parado o bloqueado
    void erase (int t) { for (auto& p : data[(size_t) t]) delete[] p.exchange (nullptr); used[(size_t) t] = 0; changed = true; }
    void erase() { for (int t = 0; t < kTracks; ++t) erase (t); }
    std::atomic<bool> changed { false };

private:
    std::atomic<double> sr { 48000 }; std::array<std::array<std::atomic<int16_t*>, kMaxChunks>, kTracks> data {}; std::array<std::atomic<int64_t>, kTracks> used {};
};
}
