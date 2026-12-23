#include "core/D50Patches.h"
#include "../../../XS50Studio/src/core/D50Synth.h"

#include <algorithm>
#include <cmath>

namespace kingston
{
struct D50Patches::Impl { xs50::PcmRom rom; bool haveRom = false; std::vector<xs50::Patch> list; std::vector<std::string> names; };

namespace
{
    std::string clean (std::string s) { while (! s.empty() && s.back() == ' ') s.pop_back(); for (auto& c : s) if (c == '/') c = '-'; return s; }
}
D50Patches::D50Patches() : d (std::make_shared<Impl>()) { for (auto& p : xs50::factoryBank()) { d->names.push_back (clean (p.name())); d->list.push_back (p); } }
std::vector<std::string> D50Patches::names() const { return d->names; }
int D50Patches::addSysex (const std::vector<uint8_t>& syx)
{
    if (syx.size() < 12 || syx[0] != 0xf0 || syx[1] != 0x41) return 0;
    std::string info; auto v = xs50::parseSysex (syx, info); int n = 0;
    for (auto& p : v)
    {
        auto name = clean (p.name()); if (name.empty()) continue; const auto base = name;
        for (int i = 2; std::find (d->names.begin(), d->names.end(), name) != d->names.end(); ++i) name = base + " " + std::to_string (i);
        d->names.push_back (name); d->list.push_back (p); ++n;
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
    constexpr int R = 44100; out = Sample(); out.user = true;
    for (int note : { 40, 52, 64, 76 })
    {
        auto s = std::make_unique<xs50::Synth>(); if (d->haveRom) s->setRom (&d->rom); s->prepare (R); s->setPatch (d->list[at]);
        std::vector<float> l ((size_t) (R * 3.6)), r (l.size()); s->noteOn (0, note, 105);
        for (size_t i = 0; i < l.size(); i += 256) s->render (&l[i], &r[i], (int) std::min<size_t> (256, l.size() - i));
        Zone z; z.rate = R; z.root = (float) note; z.data.resize (l.size()); float m = 0; for (size_t i = 0; i < l.size(); ++i) { z.data[i] = (l[i] + r[i]) * 0.5f; m = std::max (m, std::abs (z.data[i])); }
        if (m < 1e-5f) return false; for (auto& v : z.data) v *= 0.9f / m;
        double tail = 0; for (size_t i = l.size() - 9000; i < l.size(); ++i) tail += z.data[i] * z.data[i];
        if (std::sqrt (tail / 9000) > 0.01)      // sigue sonando: bucle con fundido cruzado
        {
            const int n = (int) z.data.size(), len = (int) (1.4 * R), fade = len / 2; z.loopStart = n - len; z.loop = true;
            for (int i = 0; i < fade; ++i) { const float t = (float) i / (float) fade; auto& v = z.data[(size_t) (n - fade + i)]; v = v * std::sqrt (1 - t) + z.data[(size_t) (z.loopStart - fade + i)] * std::sqrt (t); }
        }
        out.zones.push_back (std::move (z));
    }
    return true;
}
}
