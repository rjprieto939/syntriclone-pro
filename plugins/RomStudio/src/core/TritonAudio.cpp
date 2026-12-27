#include "TritonMachine.h"
namespace rom90
{
// los 103 objetos de efecto del sistema: +0 nombre, +16 rutina que prepara la ranura
void TritonMachine::findEffects()
{
    fxEntry.clear(); callLo = 1; callHi = 0; uint32_t at = 0; static const char probe[] = "St. Graphic 7EQ"; const auto it = std::search (flash.begin(), flash.end(), probe, probe + sizeof probe); if (it == flash.end()) return; const uint32_t name = 0x400000 + (uint32_t) (it - flash.begin());
    auto find32 = [&] (uint32_t v) { for (uint32_t a = 0x500000; a < 0x6c0000; a += 2) if (rd32 (a & ~3u) == v && (a & 3) == 0) return a; return 0u; }; const uint32_t obj = find32 (name); if (obj == 0) return; at = find32 (obj); if (at == 0) return; at -= 8 * 4;
    for (uint32_t k = 0; k < 103; ++k) { const uint32_t o = rd32 (at + k * 4); if (o < 0x400000 || o >= 0x700000) { fxEntry.clear(); return; } fxEntry.push_back (rd32 (o + 16)); } callLo = *std::min_element (fxEntry.begin(), fxEntry.end()); callHi = *std::max_element (fxEntry.begin(), fxEntry.end());
}
void TritonMachine::called (uint32_t t) { const auto it = std::find (fxEntry.begin(), fxEntry.end(), t); if (it == fxEntry.end()) return; if (const uint32_t s = r[5]; s < 8 && r[6] >= 0x1000000 && r[6] < 0x2000000) { slot[s].table = r[6] - 0xd0 + 8; slot[s].none = it == fxEntry.begin(); slot[s].entry = t; fxWait = 2; } }
void TritonMachine::refreshFx()
{
    // los siete bloques van seguidos: IFX1-5 de 24 bytes y MFX1-2 de 20; cualquiera con parametros da la posicion de todos
    static constexpr uint32_t kOff[8] = { 120, 140, 0, 0, 24, 48, 72, 96 }; auto ok = [] (uint32_t p, uint32_t d) { return p >= 0x1000000 && p < 0x2000000 && d >= 0x400000 && d < 0x700000; };
    for (size_t i = 0; i < 8; ++i) if (const auto& s = slot[i]; s.table && ! s.none) if (const uint32_t a0 = rd32 (s.table), d0 = rd32 (s.table + 4); ok (a0, d0)) { fxBase = a0 - rd8 (d0 + 36) - kOff[i]; break; }
    if (fxBase == 0) return; const uint32_t mfx = fxBase + 120;
    for (size_t i = 0; i < 8; ++i)
    {
        auto& s = slot[i]; if (s.table == 0) continue; const uint32_t base = fxBase + kOff[i]; const int type = s.none ? 0 : rd8 (base + 16); if (type > 102 || (size_t) type >= fxEntry.size()) continue; if (! s.none && fxEntry[(size_t) type] != s.entry) continue;      // el bloque ya es del sonido nuevo pero su tabla todavia no
        std::vector<uint8_t> now (24); for (uint32_t k = 0; k < 24; ++k) now[k] = rd8 (base + k); const uint8_t f = now[17]; s.on = (f & 0x40) != 0; s.chain = i >= 3 && (f & 0x80) != 0; if (i >= 3) { s.pan = std::clamp ((now[20] - 1) / 126.0f, 0.0f, 1.0f); s.bus = now[21]; s.s1 = now[22] / 127.0f; s.s2 = now[23] / 127.0f; }
        for (uint32_t k = 0; type != 0 && k < 44 * 8; k += 8) { const uint32_t a = rd32 (s.table + k), d = rd32 (s.table + k + 4); if (! ok (a, d)) break; for (int b = 0; b < 32; b += 8) { now.push_back ((uint8_t) (a >> b)); now.push_back ((uint8_t) (d >> b)); } } if (type == s.type && now == s.last) continue; s.last = now; FxParams p; p.bpm = tempo; char part = 0;
        if (type != 0) for (uint32_t k = 0; k < 44; ++k)
        {
            const uint32_t a = rd32 (s.table + k * 8), d = rd32 (s.table + k * 8 + 4); if (! ok (a, d)) break; FxParam q; q.label = text (rd32 (d + 32)); if (q.label.empty()) break; if (q.label.size() > 3 && q.label[0] == '[' && q.label[2] == ']') { part = q.label[1]; q.label.erase (0, 3); } q.part = part;
            const int kind = rd8 (d), bits = rd8 (d + 2), pos = rd8 (d + 3); const int size = 1 << (kind % 3); uint32_t raw = 0; for (int b = 0; b < size; ++b) raw = raw << 8 | rd8 (a + (uint32_t) b); const int n = bits ? bits : size * 8; raw = (raw >> (bits ? pos : 0)) & (n >= 32 ? 0xffffffffu : (1u << n) - 1); const int lo = (int) rd32 (d + 8), hi = (int) rd32 (d + 12); q.value = kind < 3 && n < 32 && (raw >> (n - 1) & 1) ? (int) raw - (1 << n) : (int) raw; if (lo < hi) q.value = std::clamp (q.value, lo, hi); p.p.push_back (std::move (q));
        }
        if (type != s.type || ! s.unit) { s.unit = FxUnit::make (type); s.type = type; } s.unit->set (p);
    }
    { ret[0] = rd8 (mfx + 40) / 127.0f; ret[1] = rd8 (mfx + 41) / 127.0f; auto g = [&] (uint32_t k) { return (int8_t) rd8 (mfx + k); }; meq[0].set (EqBand::Low, 100 * std::pow (2.0, (g (50) - 5) / 8.0), 0.7, g (44) * 0.5); meq[1].set (EqBand::Peak, 1000 * std::pow (2.0, (g (48) - 29) / 10.0), 0.6 + g (47) * 0.2, g (45) * 0.5); meq[2].set (EqBand::High, std::min (14000.0, 8000 * std::pow (2.0, (g (49) - 75) / 12.0)), 0.7, g (46) * 0.5); }
}
// un efecto nunca puede dejar la maquina muda ni disparada: si se desborda, empieza de cero
void TritonMachine::runFx (FxSlot& s, size_t n)
{
    float in = 0, out = 0; for (size_t k = 0; k < n; ++k) in = std::max (in, std::max (std::abs (bl[k]), std::abs (br[k]))); s.unit->run (bl.data(), br.data(), (int) n); bool bad = false; for (size_t k = 0; k < n; ++k) { bad |= ! std::isfinite (bl[k]) || ! std::isfinite (br[k]); out = std::max (out, std::max (std::abs (bl[k]), std::abs (br[k]))); }
    s.level = std::max (in, s.level * 0.99995f); if (bad || out > 24 + 12 * s.level) { std::fill (bl.begin(), bl.end(), 0.0f); std::fill (br.begin(), br.end(), 0.0f); s.unit = FxUnit::make (s.type); s.last.clear(); s.level = 0; ++fxResets; }
}
void TritonMachine::audio (float* six, int n)
{
    const auto N = (size_t) n; if (--fxWait <= 0) { fxWait = std::max (1, 960 / std::max (1, n)); refreshFx(); } mixBuf.assign (N * (size_t) kMix, 0.0f); renderVoices (mixBuf.data(), n); auto ch = [&] (int b, size_t k) -> float& { return mixBuf[k * (size_t) kMix + (size_t) b]; }; constexpr int S = TglChip::kBuses * 2;
    // buses: 0 principal, 4-8 IFX1-5, 10-11 las cuatro individuales, 15 sin salida (solo envios)
    bl.resize (N); br.resize (N);
    for (int i = 0; i < 5; ++i)
    {
        auto& s = slot[(size_t) (3 + i)]; const int b = (4 + i) * 2; for (size_t k = 0; k < N; ++k) { bl[k] = ch (b, k); br[k] = ch (b + 1, k); } if (s.on && s.unit) runFx (s, N);
        if (s.chain && i < 4) { for (size_t k = 0; k < N; ++k) { ch (b + 2, k) += bl[k]; ch (b + 3, k) += br[k]; } continue; } const float gl = std::min (1.0f, 2 * (1 - s.pan)), gr = std::min (1.0f, 2 * s.pan);
        for (size_t k = 0; k < N; ++k) { const float x = bl[k] * gl, y = br[k] * gr; if (s.bus == 0) { ch (0, k) += x; ch (1, k) += y; } else if (s.bus <= 4) ch (19 + s.bus, k) += 0.5f * (x + y); else if (s.bus <= 6) { ch (s.bus == 5 ? 20 : 22, k) += x; ch (s.bus == 5 ? 21 : 23, k) += y; } ch (S, k) += x * s.s1; ch (S + 1, k) += y * s.s1; ch (S + 2, k) += x * s.s2; ch (S + 3, k) += y * s.s2; }
    }
    for (int m = 0; m < 2; ++m) { auto& s = slot[(size_t) m]; if (! s.on || ! s.unit || s.type == 0) continue; for (size_t k = 0; k < N; ++k) { bl[k] = ch (S + m * 2, k); br[k] = ch (S + m * 2 + 1, k); } runFx (s, N); for (size_t k = 0; k < N; ++k) { ch (0, k) += bl[k] * ret[m]; ch (1, k) += br[k] * ret[m]; } }
    for (size_t k = 0; k < N; ++k) { float x = ch (0, k), y = ch (1, k); for (auto& e : meq) { x = e.run (0, x); y = e.run (1, y); } float* o = six + k * 6; o[0] = std::isfinite (x) ? x : 0; o[1] = std::isfinite (y) ? y : 0; for (int b = 0; b < 4; ++b) o[2 + b] = ch (20 + b, k); }
}
}
