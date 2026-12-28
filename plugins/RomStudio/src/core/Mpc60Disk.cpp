#include "Mpc60Disk.h"
#include <algorithm>
#include <cmath>

namespace rom90
{
std::vector<float> mpc60Emphasis (const std::vector<float>& y)      // inverso exacto del filtro del L4003
{
    std::vector<float> x (y.size()); constexpr float a = float (0x9e227) / (1 << 20), b0 = float (0x5b708) / (1 << 20), b1 = float (0x645d) / (1 << 20), k = 19.0f / 16; float yp = 0, xp = 0;
    for (size_t i = 0; i < y.size(); ++i) { xp = ((y[i] - a * yp) / k - b1 * xp) / b0; yp = y[i]; x[i] = xp; } return x;
}
namespace
{
    // a 12 bits, con el realce, un final suave y numero par de muestras
    std::vector<int16_t> convert (const std::vector<float>& in, size_t room)
    {
        auto x = mpc60Emphasis (in); x.resize (std::min (x.size(), room) & ~size_t (1)); float pk = 1e-6f; for (float v : x) pk = std::max (pk, std::abs (v)); const float g = pk > 0.99f ? 0.99f / pk : 1.0f;
        const size_t n = x.size(), fade = std::min<size_t> (n / 8, 400); for (size_t i = 0; i < fade; ++i) x[n - 1 - i] *= float (i) / float (fade);
        std::vector<int16_t> o (n); for (size_t i = 0; i < n; ++i) o[i] = int16_t (std::clamp<long> (std::lround (x[i] * g * 2047), -2048, 2047)); return o;
    }
    // dos muestras de 12 bits en tres bytes
    void pack (std::vector<uint8_t>& o, const std::vector<int16_t>& pcm) { o.reserve (o.size() + pcm.size() * 3 / 2); for (size_t i = 0; i + 1 < pcm.size(); i += 2) { const int a = pcm[i] & 0xfff, b = pcm[i + 1] & 0xfff; o.push_back (uint8_t (a >> 4)); o.push_back (uint8_t ((a & 15) | (b & 15) << 4)); o.push_back (uint8_t (b >> 4)); } }
    void put (std::vector<uint8_t>& o, size_t at, uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) o[at + size_t (i)] = uint8_t (v >> (8 * i)); }
    void write (std::vector<uint8_t>& o, size_t at, const std::string& name) { for (size_t i = 0; i < 16; ++i) o[at + i] = uint8_t (i < name.size() ? name[i] : ' '); }
}
std::vector<uint8_t> mpc60Sound (const std::string& name, const std::vector<float>& data)
{
    const auto pcm = convert (data, kMpc60Samples); std::vector<uint8_t> o (31, 0); o[0] = 1; write (o, 2, name); const auto n = uint32_t (pcm.size()); put (o, 19, n, 4); put (o, 24, std::max (20u, n / 40), 2); o[28] = 20; pack (o, pcm); return o;
}
std::vector<uint8_t> mpc60SoundSet (const std::vector<Mpc60Sound>& sounds, bool flat, const std::vector<int>* level)
{
    std::vector<uint8_t> o (0xc00, 0); o[0] = 2; std::fill (o.begin() + 0x7db, o.begin() + 0x7fd, uint8_t (0xff)); uint32_t start = 0; size_t slot = 0; std::vector<int16_t> all;
    for (auto& s : sounds)
    {
        if (slot >= Mpc60Drums || s.drum < 0 || s.drum >= Mpc60Drums || s.data.size() < 32) continue;
        const auto pcm = convert (s.data, kMpc60Samples - start); if (pcm.size() < 32) break;
        all.insert (all.end(), pcm.begin(), pcm.end()); const auto n = uint32_t (pcm.size()), ms = std::max (20u, n / 40), tens = ms / 10; const size_t e = 5 + slot * 59; write (o, e, s.name);
        put (o, e + 17, uint32_t (slot), 1); put (o, e + 18, start, 4); put (o, e + 22, n, 4); put (o, e + 26, start + n, 4); put (o, e + 30, start, 4); put (o, e + 36, ms, 2); put (o, e + 40, 20, 2);
        static constexpr uint8_t env[5] = { 0x10, 0xff, 0x7f, 0x70, 0xfd }; for (size_t i = 0; i < 5; ++i) o[e + 43 + i] = env[i]; put (o, e + 48, tens > 10 ? tens - 5 : tens / 2, 2); put (o, e + 50, tens, 2); o[e + 52] = 9; o[size_t (0x7db + s.drum)] = uint8_t (slot); ++slot; start += n;
    }
    put (o, 2, start, 3); o[0x7fd] = 1;
    // mezclador de serie: volumen, panorama, eco y afinacion de 32 canales
    static constexpr uint8_t vol[16] = { 0x7f, 0x73, 0x73, 0x7f, 0x5a, 0x5a, 0x5a, 0x5a, 0x4c, 0x4c, 0x5a, 0x5a, 0x5a, 0x5a, 0x5a, 0x5a }, pan[16] = { 0x25, 0x40, 0x40, 0x40, 0, 0x25, 0x5b, 0x7f, 0, 0x25, 0x5b, 0x7f, 0, 0x25, 0x5b, 0x7f }, echo[16] = { 0x26, 0x7f, 0x7f, 0x26, 0x66, 0x66, 0x66, 0x66, 0x33, 0x33, 0x26, 0x26, 0x33, 0x33, 0x33, 0x33 };
    for (size_t i = 0; i < 32; ++i) { o[0x7fe + i] = level != nullptr && i < level->size() ? (uint8_t) (*level)[i] : flat ? 0x66 : i < 16 ? vol[i] : 0x66; o[0x81e + i] = flat ? 0x40 : i < 16 ? pan[i] : 0x40; o[0x83e + i] = i < 16 ? echo[i] : 0x4d; put (o, 0x85e + i * 2, 0x2000, 2); }
    pack (o, all); return o;
}
std::vector<uint8_t> mpc60Blank()
{
    std::vector<uint8_t> d (kMpc60Disk, 0xf6); std::fill (d.begin(), d.begin() + 14 * 512, uint8_t (0)); static constexpr uint8_t boot[32] = { 0xeb, 0x34, 0x90, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 2, 1, 0, 2, 0x70, 0, 0x40, 6, 0xf9, 3, 0, 10, 0, 2, 0, 0, 0, 0, 0 };
    std::copy (std::begin (boot), std::end (boot), d.begin()); for (size_t i = 7 * 512; i < 14 * 512; ++i) d[i] = i & 31 ? 0xf6 : 0;
    // (arriba) las entradas libres del directorio quedan como las deja su FORMAT
    for (size_t f : { 0x200u, 0x800u }) { d[f] = 0xf9; d[f + 1] = d[f + 2] = 0xff; } return d;
}
std::vector<uint8_t> mpc60Disk (const std::string& name, const std::string& ext, const std::vector<uint8_t>& file)
{
    auto d = mpc60Blank(); const size_t clusters = (file.size() + 1023) / 1024; if (clusters > (1600 - 14) / 2) return {}; std::copy (file.begin(), file.end(), d.begin() + 14 * 512);
    for (size_t f : { 0x200u, 0x800u }) for (size_t c = 0; c < clusters; ++c) { const size_t n = c + 2, v = c + 1 == clusters ? 0xfff : n + 1, at = f + n * 3 / 2; if (n & 1) { d[at] = uint8_t ((d[at] & 15) | (v & 15) << 4); d[at + 1] = uint8_t (v >> 4); } else { d[at] = uint8_t (v); d[at + 1] = uint8_t ((d[at + 1] & 0xf0) | v >> 8); } }
    const size_t e = 7 * 512; std::fill_n (d.begin() + long (e), 32, uint8_t (0)); for (size_t i = 0; i < 11; ++i) d[e + i] = uint8_t (i < 8 ? (i < name.size() ? name[i] : ' ') : (i - 8 < ext.size() ? ext[i - 8] : ' ')); d[e + 26] = 2; for (size_t i = 0; i < 4; ++i) d[e + 28 + i] = uint8_t (file.size() >> (8 * i)); return d;
}
}
