#include "core/SoundPack.h"
#include <cmath>
#include "core/RealSounds.h"
#include <cstring>
#include <filesystem>

namespace kingston
{
namespace
{
    template <class T> T get (const uint8_t* p) { T v; std::memcpy (&v, p, sizeof (T)); return v; }
    bool seek (std::FILE* f, uint64_t at)
    {
       #if defined(_WIN32)
        return _fseeki64 (f, (long long) at, SEEK_SET) == 0;
       #else
        return fseeko (f, (off_t) at, SEEK_SET) == 0;
       #endif
    }
    constexpr size_t kZone = 34, kGap = 640;
}
SoundPack::~SoundPack() { if (f) std::fclose (f); }
std::shared_ptr<SoundPack> SoundPack::open (const std::string& path)
{
    auto p = std::make_shared<SoundPack>(); const auto w = std::filesystem::path (std::u8string (path.begin(), path.end())); std::error_code e; p->size = std::filesystem::file_size (w, e); if (e) return {};
   #if defined(_WIN32)
    p->f = _wfopen (w.c_str(), L"rb");
   #else
    p->f = std::fopen (path.c_str(), "rb");
   #endif
    uint8_t h[12]; if (p->f == nullptr || p->size < 64) return {};
    if (seek (p->f, p->size - 12) && std::fread (h, 1, 12, p->f) == 12 && std::memcmp (h + 8, "K9PX", 4) == 0) { const auto n = get<uint64_t> (h); if (n > p->size - 12) return {}; p->base = p->size - 12 - n; p->size = n; }
    if (! seek (p->f, p->base) || std::fread (h, 1, 9, p->f) != 9 || std::memcmp (h, "K9P1\n", 5) != 0) return {};
    const auto n = get<uint32_t> (h + 5); if (n > 20000) return {};
    for (uint32_t i = 0; i < n; ++i)
    {
        uint8_t b[15]; if (std::fread (b, 1, 2, p->f) != 2) return {}; const auto len = get<uint16_t> (b); if (len == 0 || len > 1000) return {}; std::string s (len, ' ');
        if (std::fread (s.data(), 1, len, p->f) != len || std::fread (b, 1, 15, p->f) != 15) return {};
        Entry q; q.oneShot = b[0] != 0; q.zones = get<uint16_t> (b + 1); q.at = get<uint64_t> (b + 3); q.bytes = get<uint32_t> (b + 11); if (q.at > p->size || q.bytes > p->size - q.at) return {};      // a medio copiar
        p->list[s] = q;
    }
    return p->list.empty() ? nullptr : p;
}
bool SoundPack::load (const std::string& name, Sample& out) const
{
    const auto it = list.find (name); if (it == list.end()) return false; const auto& e = it->second; const size_t head = (size_t) e.zones * kZone; if (e.bytes <= head) return false;
    std::vector<uint8_t> d (e.bytes); if (! seek (f, base + e.at) || std::fread (d.data(), 1, d.size(), f) != d.size()) return false;
    const auto all = decodeOgg (d.data() + head, d.size() - head); out = Sample(); out.user = true; size_t at = 0;
    for (int i = 0; i < e.zones; ++i)
    {
        const uint8_t* q = &d[(size_t) i * kZone]; const size_t n = get<uint32_t> (q); if (n < 8 || at + n > all.size()) return false;
        Zone z; z.rate = get<float> (q + 4); z.root = get<float> (q + 8); z.loop = q[12] != 0; z.loopStart = get<int32_t> (q + 13); z.velLo = get<int32_t> (q + 17); z.velHi = get<int32_t> (q + 21); z.keyLo = get<int32_t> (q + 25); z.keyHi = get<int32_t> (q + 29); z.fixed = q[33] != 0;
        if (! (z.rate > 1000 && z.rate < 200000) || z.loopStart < 0 || (size_t) z.loopStart + 4 > n) { z.loop = false; z.loopStart = 0; if (! (z.rate > 1000 && z.rate < 200000)) return false; }
        z.data.assign (all.begin() + (long) at, all.begin() + (long) (at + n)); out.zones.push_back (std::move (z)); at += n + kGap;
    }
    // los paquetes hechos antes de corregir la afinacion de los discos de Akai: cada zona a su tono (solo si aun trae el de entonces)
    struct Fix { const char* name; float root; std::vector<float> add; }; static const std::vector<Fix> fixes {
       #include "PackTuning.inc"
    };
    for (auto& x : fixes) if (name == x.name && x.add.size() == out.zones.size() && std::abs (out.zones[0].root - x.root) < 0.02f) for (size_t i = 0; i < x.add.size(); ++i) out.zones[i].root += x.add[i];
    return ! out.zones.empty();
}
}
