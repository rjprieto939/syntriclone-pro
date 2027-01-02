#include "HybridEsp.h"
#include "../../../ASR10Studio/Source/dsp_es5510/Es5510.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace hybrid
{
namespace
{
// una voz de la ASR a su volumen de serie entra en el chip a 0xdef0 (-12,3 dB del maximo); aqui, un pad a su nivel de serie llega con 0,7
constexpr float kLevel = 32768 * 0.2417f / 0.7f;
struct Reader { const std::vector<uint8_t>& d; size_t at = 0; bool ok = true; uint32_t u (int n) { uint32_t v = 0; if (at + (size_t) n > d.size()) { ok = false; return 0; } for (int i = 0; i < n; ++i) v |= (uint32_t) d[at++] << (8 * i); return v; } int s (int n) { const uint32_t v = u (n); return n == 4 ? (int) v : (int) (v << (32 - 8 * n)) >> (32 - 8 * n); } std::string text() { const auto n = u (1); std::string t; for (uint32_t i = 0; i < n; ++i) t += (char) u (1); return t; } };
}
bool EspBank::load (const std::vector<uint8_t>& d)
{
    effects.clear(); Reader r { d }; if (d.size() < 16 || std::memcmp (d.data(), "ASRFX2", 6) != 0) return false; r.at = 6; const auto n = r.u (2);
    const auto regs = [&r] { std::vector<uint8_t> v (r.u (1)); for (auto& x : v) x = (uint8_t) r.u (1); return v; }; const auto table = [&r] (size_t n) { std::vector<int32_t> v; if (n > 4000000 || r.at + n * 3 > r.d.size()) { r.ok = false; return v; } v.resize (n); for (auto& x : v) x = (int32_t) r.u (3); return v; };
    for (uint32_t i = 0; i < n && r.ok; ++i)
    {
        Effect e; e.name = r.text(); e.rate = (int) r.u (4); e.state.resize (std::min<size_t> (r.u (4), 65536)); for (auto& x : e.state) x = (uint8_t) r.u (1);
        const auto np = r.u (1); for (uint32_t k = 0; k < np && r.ok; ++k) { Param p; p.lo = r.s (2); p.hi = r.s (2); p.home = r.s (2); p.reg = regs(); if (p.hi < p.lo) return false; p.value = table ((size_t) (p.hi - p.lo + 1) * p.reg.size()); e.params.push_back (std::move (p)); }
        const auto nj = r.u (1); for (uint32_t k = 0; k < nj && r.ok; ++k) { Joint j; j.a = (int) r.u (1); j.b = (int) r.u (1); j.loA = r.s (2); j.hiA = r.s (2); j.loB = r.s (2); j.hiB = r.s (2); j.reg = regs(); if (j.hiA < j.loA || j.hiB < j.loB || j.a >= (int) np || j.b >= (int) np) return false; j.value = table ((size_t) (j.hiA - j.loA + 1) * (size_t) (j.hiB - j.loB + 1) * j.reg.size()); e.joints.push_back (std::move (j)); }
        if (r.ok) effects[e.name] = std::move (e);
    }
    return r.ok && ! effects.empty();
}
std::shared_ptr<const EspBank>& espBank() { static std::shared_ptr<const EspBank> b; return b; }

EspUnit::EspUnit() = default; EspUnit::~EspUnit() = default;
void EspUnit::write (int reg, int32_t v) { chip->setGpr (reg, v); }
void EspUnit::choose (const EspBank::Effect* e)
{
    fx = e; now.clear(); if (fx == nullptr) return; keep = espBank(); if (chip == nullptr) chip = std::make_unique<asr10::Es5510>(); same = fx->rate == 44100; if (! same) { down.prepare (44100, fx->rate, 0.97, 16); up.prepare (fx->rate, 44100, 0.97, 16); } clear();
}
void EspUnit::clear()
{
    if (fx == nullptr) return; if (fx->state.size() < 160 * 6 + 0xc0 * 3 + 28) { fx = nullptr; return; } { auto q = std::make_unique<asr10::Es5510::Program>(); const uint8_t* s = fx->state.data(); const auto u = [&s] (int n) { uint64_t v = 0; for (int i = 0; i < n; ++i) v |= (uint64_t) *s++ << (8 * i); return v; }; for (auto& x : q->instr) x = u (6); for (auto& x : q->gpr) x = (int32_t) u (3); for (auto* x : { &q->shift, &q->dlength, &q->abase, &q->bbase, &q->sigreg, &q->ccr, &q->cmr }) *x = (int32_t) u (4); chip->program (*q); } for (auto& f : fifo) f.fill (0); have = 4; in = 4; late.fill (0); lateAt = 0; if (! same) { down.reset(); up.reset(); } const auto v = now; now.clear(); if (! v.empty()) set (v);
}
void EspUnit::set (const std::vector<int>& x, int)
{
    if (fx == nullptr) return; const bool all = now.size() != x.size(); const auto changed = [&] (int i) { return i < (int) x.size() && (all || now[(size_t) i] != x[(size_t) i]); };
    for (size_t i = 0; i < fx->params.size() && i < x.size(); ++i) { const auto& p = fx->params[i]; if (p.reg.empty() || ! changed ((int) i)) continue; const size_t row = (size_t) (std::clamp (x[i], p.lo, p.hi) - p.lo) * p.reg.size(); for (size_t k = 0; k < p.reg.size(); ++k) write (p.reg[k], p.value[row + k]); }
    for (const auto& j : fx->joints) { if ((size_t) j.a >= x.size() || (size_t) j.b >= x.size() || ! (changed (j.a) || changed (j.b))) continue; const size_t row = ((size_t) (std::clamp (x[(size_t) j.a], j.loA, j.hiA) - j.loA) * (size_t) (j.hiB - j.loB + 1) + (size_t) (std::clamp (x[(size_t) j.b], j.loB, j.hiB) - j.loB)) * j.reg.size(); for (size_t k = 0; k < j.reg.size(); ++k) write (j.reg[k], j.value[row + k]); }
    now = x;
}
// una muestra del chip: entran los tres buses por su puerto serie y sale la mezcla
void EspUnit::frame (float* o)
{
    float x[6]; const auto pull = [this] (float* c) { if (have > 0) { const auto& f = fifo[(size_t) ((in - have) & 15)]; std::copy (f.begin(), f.end(), c); --have; } else std::fill (c, c + 6, 0.0f); }; if (same) pull (x); else down.next (x, pull);
    static constexpr int port[6] = { 0, 1, 4, 5, 6, 7 }; for (int i = 0; i < 6; ++i) chip->ser_w (port[i], (int16_t) std::clamp ((int) std::lround (x[i] * kLevel), -32768, 32767));
    chip->startFrame(); chip->finishFrame(); o[0] = (float) chip->ser_r (2) / kLevel; o[1] = (float) chip->ser_r (3) / kLevel;
}
void EspUnit::process (const float* bus, float* out)
{
    auto& f = fifo[(size_t) (in & 15)]; std::copy (bus, bus + 6, f.begin()); ++in; if (have < 15) ++have; float y[2]; if (same) frame (y); else up.next (y, [this] (float* c) { frame (c); });
    auto* l = &late[(size_t) lateAt * 2]; if (lateBy == 0) { out[0] = y[0]; out[1] = y[1]; } else { out[0] = l[0]; out[1] = l[1]; l[0] = y[0]; l[1] = y[1]; lateAt = (lateAt + 1) % lateBy; }
}
}
