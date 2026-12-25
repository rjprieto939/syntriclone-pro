#include "core/AkaiDisk.h"
#include "core/Listen.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cctype>
#include <filesystem>
#include <map>

namespace kingston
{
namespace
{
    constexpr uint32_t B = 0x2000;      // bloques de 8 KB
    int u16 (const uint8_t* p) { return p[0] | p[1] << 8; }
    uint32_t u32 (const uint8_t* p) { return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24; }
    int s8 (uint8_t v) { return v < 128 ? v : (int) v - 256; }
    // juego de caracteres de Akai: 0-9, espacio, A-Z, # + - .
    bool text (const uint8_t* p, std::string& s)
    {
        s.clear(); for (int i = 0; i < 12; ++i) { const int c = p[i]; if (c > 40) return false; s += c < 10 ? (char) ('0' + c) : c == 10 ? ' ' : c < 37 ? (char) ('A' + c - 11) : "#+-."[c - 37]; }
        while (! s.empty() && s.back() == ' ') s.pop_back(); return ! s.empty();
    }
    // cuantas octavas suena por encima o por debajo de lo que dice su raiz: peine de armonicos en las cinco octavas posibles
    int octaveOff (const Zone& z)
    {
        const int from = (int) std::min ((double) z.data.size() * 0.2, z.rate * 0.05), n = std::min ((int) (z.rate * 0.3f), (int) z.data.size() - from); if (n < 1500) return 99;
        auto level = [&] (double hz) { const double w = 6.283185307 * hz / z.rate; double a = 0, b = 0; for (int i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (6.283185307 * i / n), x = z.data[(size_t) (from + i)] * h; a += x * std::cos (w * i); b += x * std::sin (w * i); } return std::sqrt (std::sqrt (a * a + b * b)); };
        double best = -1e9, all = 0; int at = 0;
        for (int o = -2; o <= 2; ++o)
        {
            const double f = 440 * std::pow (2.0, (z.root - 69) / 12.0 + o); double s = 0, m = 0, w = 1, t = 0; if (f < 24 || f > z.rate * 0.4) continue;
            for (int k = 1; k <= 8 && f * k < z.rate * 0.46; ++k, w *= 0.84) { s += w * level (f * k); m += w * level (f * (k - 0.5)); t += w; }
            all = std::max (all, s / t); if (const double q = (s - 0.5 * m) / t; q > best) { best = q; at = o; }
        }
        return all < 1e-4 ? 99 : at;
    }
    bool seek (std::FILE* f, uint64_t at)
    {
       #if defined(_WIN32)
        return _fseeki64 (f, (long long) at, SEEK_SET) == 0;
       #else
        return fseeko (f, (off_t) at, SEEK_SET) == 0;
       #endif
    }
}
AkaiDisk::~AkaiDisk() { if (f) std::fclose (f); }
bool AkaiDisk::block (uint64_t at, uint8_t* to) { return seek (f, at) && std::fread (to, 1, B, f) == B; }
std::shared_ptr<AkaiDisk> AkaiDisk::open (const std::string& path, const std::string& label)
{
    auto d = std::make_shared<AkaiDisk>(); d->name = label; 
   #if defined(_WIN32)
    { std::wstring w; const auto u = std::filesystem::path (std::u8string (path.begin(), path.end())); w = u.wstring(); d->f = _wfopen (w.c_str(), L"rb"); }      // rutas con acentos
   #else
    d->f = std::fopen (path.c_str(), "rb");
   #endif
    if (d->f == nullptr) return {};
    if (d->wavDisc()) return d;
    uint64_t at = 0; std::vector<uint8_t> h (B * 3);
    for (int p = 0; p < 64; ++p)
    {
        bool ok = true; for (uint32_t k = 0; k < 3 && ok; ++k) ok = d->block (at + k * B, h.data() + k * B); if (! ok) break;
        const int n = u16 (h.data()); if (n < 4 || n > 0x7fff) break;
        Part q; q.at = at; const int m = std::min (n, (int) (B * 3 - 0x70a) / 2); for (int i = 0; i < m; ++i) q.fat.push_back ((uint16_t) u16 (h.data() + 0x70a + i * 2)); d->parts.push_back (q);
        for (int i = 0; i < 100; ++i)
        {
            const uint8_t* e = h.data() + 0xca + i * 16; const int type = u16 (e + 12), start = u16 (e + 14); std::string vol; if (type == 0 || start < 3 || start >= m || ! text (e, vol)) continue;
            std::vector<uint8_t> dir (B * 2, 0); if (! d->block (at + (uint64_t) start * B, dir.data())) continue;
            if (const int next = q.fat[(size_t) start]; next > 2 && next < m) d->block (at + (uint64_t) next * B, dir.data() + B);
            for (size_t k = 0; k + 24 <= dir.size(); k += 24)
            {
                const uint8_t* s = dir.data() + k; const int t = s[16]; if (t != 0x70 && t != 0x73 && t != 0xf0 && t != 0xf3) continue;
                Entry x; if (! text (s, x.name)) continue; x.volume = vol; x.part = p; x.program = (t & 0x7f) == 0x70; x.s3000 = t >= 0x80; x.size = (uint32_t) s[17] | (uint32_t) s[18] << 8 | (uint32_t) s[19] << 16; x.block = (uint16_t) u16 (s + 20);
                if (x.size < 150 || x.size > 12000000 || x.block < 3 || x.block >= m) continue;
                d->list.push_back (x);
            }
        }
        if (p == 2 && d->list.empty()) return {};
        at += (uint64_t) n * B;
    }
    return d->list.empty() ? nullptr : d;
}
// CD-ROM corriente (ISO 9660) con archivos WAV: cada carpeta es un volumen. Las carpetas repetidas (mismo archivo dos veces) cuentan una
bool AkaiDisk::wavDisc()
{
    std::vector<uint8_t> v (2048); if (! seek (f, 16 * 2048) || std::fread (v.data(), 1, 2048, f) != 2048 || v[0] != 1 || std::string (v.begin() + 1, v.begin() + 6) != "CD001") return false;
    struct Dir { uint32_t at, size; std::string name; int deep; }; std::vector<Dir> todo { { u32 (&v[158]), u32 (&v[166]), "", 0 } }; std::map<std::string, bool> have; const std::string tag = name.substr (0, 12);
    for (size_t q = 0; q < todo.size() && q < 400; ++q)
    {
        const auto d = todo[q]; if (d.size > (1u << 21) || ! seek (f, (uint64_t) d.at * 2048)) continue; std::vector<uint8_t> b (d.size); if (std::fread (b.data(), 1, b.size(), f) != b.size()) continue;
        for (size_t i = 0; i + 33 < b.size();)
        {
            const size_t n = b[i]; if (n == 0) { i = (i / 2048 + 1) * 2048; continue; } if (i + n > b.size() || n < 34 || (size_t) 33 + b[i + 32] > n) break;
            const uint32_t at = u32 (&b[i + 2]), size = u32 (&b[i + 10]); std::string s (b.begin() + (long) i + 33, b.begin() + (long) i + 33 + b[i + 32]); const bool dir = (b[i + 25] & 2) != 0; i += n; if (s.size() < 2) continue; s = s.substr (0, s.find (';'));
            if (dir) { if (d.deep < 7) todo.push_back ({ at, size, s, d.deep + 1 }); continue; }
            const auto dot = s.rfind ('.'); std::string ext = dot == std::string::npos ? "" : s.substr (dot); for (char& c : ext) c = (char) std::toupper ((unsigned char) c); if (ext != ".WAV" || size < 400 || size > 40000000) continue;
            Entry e; e.volume = tag + " " + d.name; e.name = s.substr (0, dot); e.size = size; e.sector = at; if (have[e.volume + "/" + e.name + "/" + std::to_string (size)]) continue; have[e.volume + "/" + e.name + "/" + std::to_string (size)] = true; list.push_back (e); if (list.size() > 6000) return true;
        }
    }
    return ! list.empty();
}
bool AkaiDisk::wav (const Entry& e, Raw& r)
{
    std::vector<uint8_t> d (std::min<uint32_t> (e.size, 12000000)); if (! seek (f, (uint64_t) e.sector * 2048) || std::fread (d.data(), 1, d.size(), f) != d.size() || std::string (d.begin(), d.begin() + 4) != "RIFF") return false;
    int ch = 1, bits = 16; for (size_t i = 12; i + 8 <= d.size();)
    {
        const std::string id (d.begin() + (long) i, d.begin() + (long) i + 4); const size_t n = u32 (&d[i + 4]), at = i + 8;
        if (id == "fmt " && at + 16 <= d.size()) { if (const int kind = u16 (&d[at]); kind != 1 && kind != 0xfffe) return false; ch = std::clamp (u16 (&d[at + 2]), 1, 8); r.rate = (float) std::clamp (u32 (&d[at + 4]), 4000u, 192000u); bits = u16 (&d[at + 14]); if (bits != 8 && bits != 16 && bits != 24) return false; }
        if (id == "data") { const size_t w = (size_t) bits / 8, step = w * (size_t) ch, len = std::min (n, d.size() - at) / step; r.x.resize (len); for (size_t k = 0; k < len; ++k) { float s = 0; for (int c = 0; c < ch; ++c) { const uint8_t* p = &d[at + k * step + (size_t) c * w]; s += w == 1 ? ((float) p[0] - 128) / 128 : w == 2 ? (float) (int16_t) u16 (p) / 32768 : (float) (int32_t) ((uint32_t) p[0] << 8 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 24) / 2147483648.0f; } r.x[k] = s / (float) ch; } r.root = 60; return len > 16; }
        i = at + n + (n & 1);
    }
    return false;
}
std::vector<uint8_t> AkaiDisk::read (const Entry& e)
{
    std::vector<uint8_t> v; const auto& q = parts[(size_t) e.part]; int b = e.block;
    while (v.size() < e.size && b >= 3 && b < (int) q.fat.size()) { v.resize (v.size() + B); if (! block (q.at + (uint64_t) b * B, v.data() + v.size() - B)) break; const int n = q.fat[(size_t) b]; if (n >= (int) q.fat.size()) break; b = n; }
    if (v.size() > e.size) v.resize (e.size); return v;
}
const AkaiDisk::Entry* AkaiDisk::find (const std::string& v, const std::string& n, bool prog) const { for (auto& e : list) if (e.program == prog && e.volume == v && e.name == n) return &e; return nullptr; }
bool AkaiDisk::raw (const std::string& v, const std::string& n, Raw& r)
{
    const auto* e = find (v, n, false); if (e == nullptr) return false; if (e->sector) { const bool good = wav (*e, r); r.base = r.rate; return good; } const auto d = read (*e); const size_t head = e->s3000 ? 192 : 150; if (d.size() < head + 32 || d[0] != 3) return false;
    const size_t len = std::min<size_t> (u32 (&d[26]), (d.size() - head) / 2); if (len < 16) return false;
    const int hz = u16 (&d[138]); r.rate = hz >= 4000 && hz <= 48000 ? (float) hz : d[1] ? 44100.0f : 22050.0f; r.base = d[1] ? 44100.0f : 22050.0f; r.root = (float) d[2] - ((float) s8 (d[21]) + (float) d[20] / 256.0f);
    r.x.resize (len); for (size_t i = 0; i < len; ++i) r.x[i] = (float) (int16_t) u16 (&d[head + i * 2]) / 32768.0f;
    const size_t first = u32 (&d[30]), last = u32 (&d[34]); if (last > 16 && last < len) r.x.resize (last + 1); r.start = first < r.x.size() - 16 ? (int) first : 0;
    if (d[16] > 0 && d[19] < 2) { const size_t end = u32 (&d[38]), size = u32 (&d[44]); if (size > 8 && end < r.x.size() && end >= size) { r.loopEnd = (int) end + 1; r.loopStart = (int) (end + 1 - size); if (r.loopStart <= r.start) r.loopStart = -1; } }
    return true;
}
bool AkaiDisk::sample (const std::string& v, const std::string& n, Sample& out)
{
    Raw r; if (! raw (v, n, r)) return false; if (n.size() > 2 && n.compare (n.size() - 2, 2, "-L") == 0) { Raw o; if (raw (v, n.substr (0, n.size() - 2) + "-R", o) && o.x.size() == r.x.size()) for (size_t i = 0; i < r.x.size(); ++i) r.x[i] = (r.x[i] + o.x[i]) * 0.5f; }
    // un golpe suelto: entero, sin bucle, empieza donde empieza el sonido y suena a su tono en Do central
    Zone z; z.rate = r.rate; z.root = 60; float m = 0; for (float x : r.x) m = std::max (m, std::abs (x)); if (m < 1e-4f) return false; size_t a = (size_t) r.start; while (a < r.x.size() && std::abs (r.x[a]) < m * 0.03f) ++a; a = a > 40 ? a - 40 : 0;
    z.data.assign (r.x.begin() + (long) a, r.x.end()); for (float& x : z.data) x *= 0.92f / m; out = Sample(); out.user = true; out.zones.push_back (std::move (z)); return true;
}
bool AkaiDisk::program (const std::string& v, const std::string& n, AkaiProgram& out)
{
    const auto* e = find (v, n, true); if (e == nullptr) return false; const auto d = read (*e); const size_t rec = e->s3000 ? 192 : 150; if (d.size() < rec * 2 || d[0] != 1) return false;
    out = AkaiProgram(); out.sound.user = true; std::map<std::string, Raw> cache; const int groups = std::min<int> (d[42], (int) (d.size() / rec) - 1); int narrow = 0, fixed = 0, zones = 0; bool head = false; float peak = 0;
    for (int g = 0; g < groups; ++g)
    {
        const uint8_t* k = &d[rec * (size_t) (g + 1)]; if (k[0] != 2) continue; const int lo = k[3], hi = k[4]; if (lo > hi || hi > 127) continue; const float tune = (float) s8 (k[6]) + (float) k[5] / 256.0f;
        if (! head) { head = true; out.filter = k[7]; out.attack = k[12]; out.decay = k[13]; out.sustain = k[14]; out.release = k[15]; }
        std::vector<Zone> here;
        for (int z = 0; z < 4; ++z)
        {
            const uint8_t* q = k + 34 + z * 24; std::string s; if (! text (q, s)) continue; int vl = q[12], vh = q[13]; if (vh == 0 || vl > vh || vl > 127) continue;
            if (s.size() > 2 && s.compare (s.size() - 2, 2, "-R") == 0 && find (v, s.substr (0, s.size() - 2) + "-L", false)) s = s.substr (0, s.size() - 2) + "-L";
            auto it = cache.find (s);
            if (it == cache.end())
            {
                Raw r; if (! raw (v, s, r)) r.x.clear();
                else if (s.size() > 2 && s.compare (s.size() - 2, 2, "-L") == 0) { Raw o; if (raw (v, s.substr (0, s.size() - 2) + "-R", o) && o.x.size() == r.x.size()) for (size_t i = 0; i < r.x.size(); ++i) r.x[i] = (r.x[i] + o.x[i]) * 0.5f; }
                it = cache.emplace (s, std::move (r)).first;
            }
            const auto& r = it->second; if (r.x.empty()) continue;
            Zone a; a.rate = r.base; a.keyLo = lo; a.keyHi = hi; a.velLo = vl; a.velHi = std::min (127, vh); const float gain = std::pow (10.0f, (float) s8 (q[16]) * 0.375f / 20.0f);
            const float zt = (float) s8 (q[15]) + (float) q[14] / 256.0f; const bool constant = k[130 + z] == 1 && e->size > 0; a.fixed = constant; a.root = r.root - tune - zt; if (constant) { a.root = 60 - tune - zt; ++fixed; }
            const int play = q[19]; const bool loop = r.loopStart >= 0 && play != 3 && play != 4; a.loop = loop; a.loopStart = loop ? r.loopStart - r.start : 0; const int end = loop ? r.loopEnd : (int) r.x.size(); a.data.assign (r.x.begin() + r.start, r.x.begin() + end); for (float& x : a.data) { x *= gain; peak = std::max (peak, std::abs (x)); }
            // dos muestras iguales en la misma tecla (izquierda y derecha): una basta
            bool twin = false; for (auto& o : here) if (o.velLo == a.velLo && o.velHi == a.velHi && o.data.size() == a.data.size() && o.root == a.root) twin = true;
            if (! twin) here.push_back (std::move (a));
        }
        // capas a la vez en la misma tecla y fuerza: la primera, con las demas sumadas si van a la misma velocidad
        std::vector<Zone> kept; for (auto& a : here) { bool mixed = false; for (auto& o : kept) if (o.velLo == a.velLo && o.velHi == a.velHi) { if (std::abs (o.root - a.root) < 0.2f && o.rate == a.rate && ! o.loop && ! a.loop) { if (o.data.size() < a.data.size()) o.data.resize (a.data.size(), 0); for (size_t i = 0; i < a.data.size(); ++i) o.data[i] = (o.data[i] + a.data[i]) * 0.7f; } mixed = true; } if (! mixed) kept.push_back (std::move (a)); }
        for (auto& a : kept) { narrow += hi - lo < 2; ++zones; out.sound.zones.push_back (std::move (a)); }
    }
    if (zones == 0 || peak < 1e-4f) return false; for (auto& z : out.sound.zones) for (float& x : z.data) x *= 0.92f / peak;
    out.drums = zones >= 6 && narrow * 3 >= zones * 2; bool loops = false; for (auto& z : out.sound.zones) loops = loops || z.loop; out.oneShot = out.drums || (fixed == zones && ! loops);
    if (! out.drums && fixed == 0)      // la tecla suena en su octava de verdad: muchos programas de estos discos vienen una o dos por debajo
    {
        std::vector<double> off; const size_t step = std::max<size_t> (1, out.sound.zones.size() / 7); for (size_t i = 0; i < out.sound.zones.size(); i += step) { const auto& z = out.sound.zones[i]; const auto at = (size_t) (z.rate * 0.08); if (z.data.size() < at + 9000) continue; const double want = 440 * std::pow (2.0, (z.root - 69) / 12.0); if (const double p = pitchOf (z.data.data() + at, 9000, z.rate, std::max (28.0, want / 5), want * 5); p > 0) off.push_back (12 * std::log2 (p / want)); }
        if (off.empty()) { for (size_t i = 0; i < out.sound.zones.size(); i += step) if (const int o = octaveOff (out.sound.zones[i]); o >= -2 && o <= 2) off.push_back (12 * o); }
        if (! off.empty()) { std::sort (off.begin(), off.end()); const double m = off[off.size() / 2]; const int o = (int) std::lround (m / 12); if (std::abs (m - 12 * o) < 0.6) for (auto& z : out.sound.zones) z.root += (float) (12 * o); }
    }
    return true;
}
namespace
{
    double number (const std::string& t)      // con punto decimal en cualquier idioma del sistema
    {
        double v = 0, d = 1; bool neg = false, frac = false; for (char c : t) { if (c == '-') neg = true; else if (c == '.') frac = true; else if (c >= '0' && c <= '9') { v = v * 10 + (c - '0'); if (frac) d *= 10; } } return (neg ? -v : v) / d;
    }
    // ecualizador de tres bandas del canal (220 y 3200 Hz), aplicado al golpe
    void equalise (std::vector<float>& x, float rate, float lo, float mid, float hi)
    {
        const float c1 = 1 - std::exp (-6.2831853f * 220 / rate), c2 = 1 - std::exp (-6.2831853f * 3200 / rate), a = std::pow (10.0f, lo / 20), b = std::pow (10.0f, mid / 20), c = std::pow (10.0f, hi / 20); float z1 = 0, z2 = 0;
        for (float& v : x) { z1 += (v - z1) * c1; z2 += (v - z2) * c2; const float h = v - z2; v = z1 * a + (v - z1 - h) * b + h * c; }
    }
}
bool AkaiLibrary::load (const std::string& source, Sample& out, AkaiProgram* info) const
{
    if (! isAkai (source)) return false;
    if (source.find ('|') != std::string::npos)      // varios golpes juntos en uno: se mezclan a 44,1 kHz
    {
        Zone m; m.rate = 44100; m.root = 60; size_t at = 5;
        while (at < source.size())
        {
            const auto end = std::min (source.find ('|', at), source.size()); Sample s; if (! load ("AKAI/" + source.substr (at, end - at), s) || s.zones.empty()) return false; at = end + 1;
            const auto& z = s.zones[0]; const double step = std::pow (2.0, (60 - z.root) / 12.0) * z.rate / 44100; const size_t n = (size_t) ((double) z.data.size() / step); if (m.data.size() < n) m.data.resize (n, 0);
            for (size_t i = 0; i < n; ++i) { const double p = (double) i * step; const size_t k = (size_t) p; const float f = (float) (p - (double) k); m.data[i] += z.data[k] * (1 - f) + (k + 1 < z.data.size() ? z.data[k + 1] : 0) * f; }
        }
        float peak = 0; for (float v : m.data) peak = std::max (peak, std::abs (v)); if (peak < 1e-4f) return false; for (float& v : m.data) v *= 0.92f / peak; out = Sample(); out.user = true; out.zones.push_back (std::move (m)); return true;
    }
    // VOLUMEN/NOMBRE@tono;graves;medios;agudos;nivel  (semitonos y decibelios)
    auto s = source.substr (5); float set[5] { 0, 0, 0, 0, 1 };
    if (const auto a = s.rfind ('@'); a != std::string::npos) { std::string t; int k = 0; for (char c : s.substr (a + 1) + ";") { if (c != ';') { t += c; continue; } if (k < 5) set[k++] = (float) number (t); t.clear(); } s = s.substr (0, a); }
    const auto cut = s.rfind ('/'); if (cut == std::string::npos) return false; const auto v = s.substr (0, cut); auto n = s.substr (cut + 1); const bool loose = ! n.empty() && n[0] == '~'; if (loose) n = n.substr (1);
    for (auto& d : disks)
    {
        if (loose) { if (! d->sample (v, n, out)) continue; }
        else { AkaiProgram p; if (! d->program (v, n, p)) continue; out = p.sound; if (info) { *info = p; info->sound = {}; } }
        for (auto& z : out.zones)
        {
            z.root -= set[0]; if (set[1] != 0 || set[2] != 0 || set[3] != 0) { equalise (z.data, z.rate, set[1], set[2], set[3]); float m = 1e-5f; for (float x : z.data) m = std::max (m, std::abs (x)); if (m > 0.98f) for (float& x : z.data) x *= 0.98f / m; }
            if (set[4] != 1) for (float& x : z.data) x *= set[4];
        }
        return true;
    }
    return false;
}
}
