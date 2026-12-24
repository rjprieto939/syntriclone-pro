#include "core/D50Patches.h"
#include "../../../XS50Studio/src/core/D50Synth.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <thread>
#include <cmath>

namespace kingston
{
struct D50Patches::Impl { xs50::PcmRom rom; bool haveRom = false; std::vector<xs50::Patch> list; std::vector<std::string> names, group; };

namespace
{
    std::string clean (std::string s) { while (! s.empty() && s.back() == ' ') s.pop_back(); for (auto& c : s) if (c == '/') c = '-'; return s; }
}
D50Patches::D50Patches() : d (std::make_shared<Impl>()) { for (auto& v : { xs50::factoryBank(), xs50::kingstonBells() }) for (auto& p : v) { d->names.push_back (clean (p.name())); d->list.push_back (p); d->group.push_back ("ROLAND D-50"); } }
int D50Patches::ownCount() { static const int n = (int) (xs50::factoryBank().size() + xs50::kingstonBells().size()); return n; }
std::vector<std::string> D50Patches::names() const { return d->names; }
std::string D50Patches::group (size_t i) const { return i < d->group.size() ? d->group[i] : std::string(); }
int D50Patches::addSysex (const std::vector<uint8_t>& syx)
{
    if (syx.size() < 12 || syx[0] != 0xf0 || syx[1] != 0x41) return 0;
    std::string info; auto v = xs50::parseSysex (syx, info); int n = 0; bool factory = false; for (auto& p : v) factory = factory || clean (p.name()) == "Fantasia";
    for (auto& p : v)
    {
        auto name = clean (p.name()); if (name.empty()) continue; const auto base = name;
        for (int i = 2; std::find (d->names.begin(), d->names.end(), name) != d->names.end(); ++i) name = base + " " + std::to_string (i);
        d->names.push_back (name); d->list.push_back (p); d->group.push_back (factory ? "ROLAND D-50 (patches de fabrica)" : "ROLAND D-50 (tu banco .syx)"); ++n;
    }
    return n;
}
bool D50Patches::setRoms (const std::vector<std::vector<uint8_t>>& files)
{
    std::string err; std::vector<const std::vector<uint8_t>*> pcm; bool prog = false;
    for (auto& f : files) { if (f.size() == 65536 && ! prog) prog = d->rom.loadProgram (f, err); else if (f.size() == 524288 || f.size() == 262144) pcm.push_back (&f); }
    if (! prog) return false;
    // el orden de A y B: el que hace que mas sonidos empiecen en silencio
    int best = -1; const std::vector<uint8_t>*A = nullptr, *B = nullptr;
    for (auto* a : pcm) for (auto* b : pcm)
    {
        if (a == b) continue; int n = 0;
        for (int i = 0; i < 100; ++i) { const uint32_t s = d->rom.wave (i).start; const auto& r = s < 131072 ? *a : *b; const size_t o = (size_t) (s % 131072) * 2; n += (r[o] & 0x7f) == 0 && (r[o + 1] & 0x7f) == 0; }
        if (n > best) { best = n; A = a; B = b; }
    }
    return d->haveRom = A && best > 40 && d->rom.loadPcm (*A, *B, err);
}
bool D50Patches::render (const std::string& source, Sample& out) const
{
    const auto k = SampleBank::key (source.substr (5)); size_t at = d->names.size();
    for (size_t i = 0; i < d->names.size(); ++i) if (SampleBank::key (d->names[i]) == k) { at = i; break; }
    if (at == d->names.size()) return false;
    constexpr int R = 44100, kNotes = 11; constexpr size_t len0 = (size_t) (R * 4.2); out = Sample(); out.user = true; out.zones.resize (kNotes); std::array<float, kNotes> peak {};
    // cada tres tonos, en estereo: el chorus y la sala del D-50 viven en la diferencia entre los dos lados y al sumarlos se apagaban
    auto one = [&] (int k)
    {
        auto s = std::make_unique<xs50::Synth>(); if (d->haveRom) s->setRom (&d->rom); s->prepare (R); s->setPatch (d->list[at]);
        const int note = 36 + k * 6; std::vector<float> l (len0), r (len0); s->noteOn (0, note, 105);
        for (size_t i = 0; i < len0; i += 256) s->render (&l[i], &r[i], (int) std::min<size_t> (256, len0 - i));
        Zone z; z.rate = R; z.root = (float) note; z.data.resize (len0); z.side.resize (len0); float m = 0; for (size_t i = 0; i < len0; ++i) { z.data[i] = (l[i] + r[i]) * 0.5f; z.side[i] = (l[i] - r[i]) * 0.5f; m = std::max ({ m, std::abs (l[i]), std::abs (r[i]) }); }
        peak[(size_t) k] = m; if (m < 1e-5f) return; for (auto* v : { &z.data, &z.side }) for (auto& x : *v) x *= 0.9f / m;
        double tail = 0; for (size_t i = len0 - 9000; i < len0; ++i) tail += z.data[i] * z.data[i];
        if (std::sqrt (tail / 9000) > 0.01)      // sigue sonando: bucle con fundido cruzado
        {
            const int n = (int) len0, len = (int) (1.8 * R), fade = len / 2; z.loopStart = n - len; z.loop = true;
            for (int i = 0; i < fade; ++i) { const float t = (float) i / (float) fade; for (auto* q : { &z.data, &z.side }) { auto& v = (*q)[(size_t) (n - fade + i)]; v = v * std::sqrt (1 - t) + (*q)[(size_t) (z.loopStart - fade + i)] * std::sqrt (t); } }
        }
        else for (auto* q : { &z.data, &z.side }) for (size_t i = 0; i < 4000; ++i) (*q)[len0 - 1 - i] *= (float) i / 4000;
        out.zones[(size_t) k] = std::move (z);
    };
    std::vector<std::thread> pool; std::atomic<int> next { 0 }; for (unsigned t = 0; t < std::clamp (std::thread::hardware_concurrency(), 1u, 8u); ++t) pool.emplace_back ([&] { for (int k; (k = next++) < kNotes;) one (k); }); for (auto& t : pool) t.join();
    if (*std::min_element (peak.begin(), peak.end()) < 1e-5f) { out = Sample(); return false; }
    return true;
}
std::shared_ptr<const SampleBank> bankWithD50 (const Project& p)
{
    static const auto bank = std::make_shared<SampleBank> (modeledBank()); static const D50Patches d;
    for (auto& c : p.ch) if (D50Patches::isPatch (c.source) && ! bank->find (c.source)) { Sample s; if (d.render (c.source, s)) bank->add (c.source, std::move (s)); }
    return bank;
}
}
