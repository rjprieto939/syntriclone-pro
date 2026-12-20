#include "hardware/RomSet.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>

namespace sp1200
{
namespace
{
    struct Known { const char* sha1; const char* name; bool boot; bool other; };
    // Volcados conocidos (solo sus huellas: los archivos los pone el usuario).
    constexpr Known kKnown[] = {
        { "a538c7a14948f308739a1e5658bcec7cad052095", "SP-1200 EPROM de arranque REV B (IP362B, 8 KB)", true, false },
    };

    std::string lower (std::string s)
    {
        std::transform (s.begin(), s.end(), s.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
        return s;
    }
}

uint32_t RomSet::crc32 (const uint8_t* d, size_t n)
{
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < n; ++i)
    {
        c ^= d[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return ~c;
}

std::string RomSet::sha1 (const uint8_t* data, size_t len)
{
    uint32_t h[5] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 };
    std::vector<uint8_t> m (data, data + len);
    const uint64_t bits = (uint64_t) len * 8;
    m.push_back (0x80);
    while (m.size() % 64 != 56) m.push_back (0);
    for (int i = 7; i >= 0; --i) m.push_back (uint8_t (bits >> (i * 8)));
    auto rol = [] (uint32_t x, int s) { return (x << s) | (x >> (32 - s)); };
    for (size_t off = 0; off < m.size(); off += 64)
    {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i)
            w[i] = uint32_t (m[off + i * 4]) << 24 | uint32_t (m[off + i * 4 + 1]) << 16 | uint32_t (m[off + i * 4 + 2]) << 8 | m[off + i * 4 + 3];
        for (int i = 16; i < 80; ++i) w[i] = rol (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i)
        {
            uint32_t f, k;
            if (i < 20)      { f = (b & c) | (~b & d);           k = 0x5a827999; }
            else if (i < 40) { f = b ^ c ^ d;                    k = 0x6ed9eba1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d);  k = 0x8f1bbcdc; }
            else             { f = b ^ c ^ d;                    k = 0xca62c1d6; }
            const uint32_t t = rol (a, 5) + f + e + k + w[i];
            e = d; d = c; c = rol (b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    char out[41];
    for (int i = 0; i < 5; ++i) std::snprintf (out + i * 8, 9, "%08x", h[i]);
    return std::string (out, 40);
}

const RomInfo* RomSet::boot() const
{
    for (auto& r : roms) if (r.isSp1200Boot) return &r;
    return nullptr;
}

RomSet RomSet::scan (const std::filesystem::path& folder)
{
    RomSet set;
    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator (folder, ec); ! ec && it != std::filesystem::recursive_directory_iterator(); it.increment (ec))
    {
        if (! it->is_regular_file (ec)) continue;
        const auto ext = lower (it->path().extension().string());
        if (ext == ".img" || ext == ".hfe")
        {
            set.diskImages.push_back (it->path());
            continue;
        }
        if (ext != ".bin" && ext != ".rom" && ext != ".epm") continue;
        const auto size = it->file_size (ec);
        if (ec || size == 0 || size > 1024 * 1024) continue;
        std::ifstream f (it->path(), std::ios::binary);
        std::vector<uint8_t> d ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
        RomInfo r;
        r.path = it->path();
        r.size = d.size();
        r.crc32 = crc32 (d.data(), d.size());
        r.sha1 = sha1 (d.data(), d.size());
        for (const auto& k : kKnown)
            if (r.sha1 == k.sha1) { r.identified = k.name; r.isSp1200Boot = k.boot; r.isOtherMachine = k.other; }
        const auto name = lower (r.path.filename().string());
        if (r.identified.empty() && name.rfind ("sp12", 0) == 0 && name.find ("sp1200") == std::string::npos)
        {
            r.identified = "SP-12 (otra maquina: no sirve para la SP-1200)";
            r.isOtherMachine = true;
        }
        set.roms.push_back (r);
    }
    std::sort (set.diskImages.begin(), set.diskImages.end());
    return set;
}

std::string RomSet::summary() const
{
    std::string s;
    if (auto* b = boot()) s += "EPROM: " + b->identified + "\n";
    else s += "EPROM de la SP-1200: no encontrada\n";
    s += hasOsDisk() ? "Discos: " + std::to_string (diskImages.size()) + " imagen(es) (.img/.hfe)\n"
                     : "Disco del sistema operativo: no encontrado (hace falta para arrancar)\n";
    for (auto& r : roms)
        if (r.isOtherMachine) s += "Ignorado: " + r.path.filename().string() + " - " + r.identified + "\n";
    return s;
}

} // namespace sp1200
