#include "ProteusWaves.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace rom90
{
namespace
{
struct Wave { uint32_t start = 0, end = 0, loopStart = 0, loopEnd = 0, next = 0; float note = 60, key = 60; bool used = false; };
struct Range { int from, to; const char* name; bool tone; };
const Range kRanges[] = {
    { 1, 10, "REAL/Cuerdas", true }, { 11, 23, "REAL/Piano de Cola", true }, { 24, 31, "REAL/Voz Aah", true }, { 32, 35, "REAL/Trombon", true }, { 36, 39, "REAL/Trombon Caida", true }, { 40, 52, "REAL/Trompeta", true }, { 53, 55, "REAL/Trombon Caida", true }, { 56, 59, "REAL/Saxo Tenor", true }, { 60, 63, "REAL/Saxo Alto", true },
    { 64, 66, "REAL/Trombon", true }, { 67, 71, "REAL/Flauta", true }, { 72, 73, "MODELO/Guitarra Acustica", true }, { 74, 79, "REAL/Bajo Electrico", true }, { 80, 83, "REAL/Bajo Electrico Corto", true }, { 84, 84, "PROTEUS/Synth Bass", true }, { 85, 85, "REAL/Guitarra Limpia", true }, { 86, 86, "PROTEUS/Synth Bass", true }, { 87, 93, "U110/Slap Bass", true },
    { 94, 99, "REAL/Guitarra Limpia", true }, { 100, 105, "REAL/Guitarra Tapada", true }, { 106, 107, "MODELO/Arpa", true }, { 108, 112, "MODELO/Guitarra Acustica", true }, { 113, 113, "REAL/Agogo Bajo", false }, { 114, 114, "REAL/Agogo Alto", false }, { 115, 116, "MODELO/Marimba", true }, { 117, 118, "MODELO/Vibrafono", true }, { 119, 121, "MODELO/Colchon", true }, { 122, 124, "M1/Organ 2", true },
    { 125, 125, "REAL/Timbal Alto", false }, { 126, 126, "REAL/Conga Abierta", false }, { 127, 127, "REAL/Tumba", false }, { 128, 128, "REAL/Conga Tapada", false }, { 129, 130, "REAL/Timbal Bajo", false }, { 131, 131, "REAL/Caja China", false }, { 132, 132, "REAL/Claves Reales", false }, { 133, 133, "REAL/Shaker Real", false }, { 134, 134, "REAL/Cabasa", false }, { 135, 136, "REAL/Guiro", false }, { 137, 137, "REAL/Agogo Alto", false },
    { 138, 138, "REAL/Bombo Yard Largo", false }, { 139, 139, "REAL/Bombo Real", false }, { 140, 141, "REAL/Caja Yard Timbal", false }, { 142, 142, "REAL/Caja Real", false }, { 143, 143, "REAL/Hat Real", false }, { 144, 144, "REAL/Hat Yard Abierto", false }, { 145, 145, "REAL/Hat Yard", false }, { 146, 146, "REAL/Hat Abierto Real", false }, { 147, 147, "REAL/Ride Real", false }, { 148, 148, "REAL/Platillo Real", false }, { 149, 149, "REAL/Aro Real", false },
    { 150, 150, "REAL/Palmas Yard", false }, { 151, 151, "REAL/Tom Bajo Real", false }, { 152, 152, "REAL/Caja Yard Seca", false }, { 153, 153, "REAL/Bombo Yard Duro", false }, { 154, 154, "REAL/Tom Alto Real", false }, { 155, 155, "REAL/Triangulo", false } };
uint32_t be32 (const uint8_t* p) { return uint32_t (p[0]) << 24 | uint32_t (p[1]) << 16 | uint32_t (p[2]) << 8 | p[3]; }
// armonicos de cada ciclo (peso de cada uno)
std::vector<std::pair<int, float>> partials (size_t i)
{
    std::vector<std::pair<int, float>> h; auto run = [&] (int a, int b, int step) { for (int k = a; k <= b; k += step) h.push_back ({ k, 1.0f }); }; auto shape = [&] (int top, auto f) { for (int k = 1; k <= top; ++k) if (const float v = f ((float) k); v > 0.002f) h.push_back ({ k, v }); }; auto bump = [] (float k, float c, float w) { const float d = (k - c) / w; return std::exp (-d * d); };
    switch (i)
    {
        case 156: run (1, 1, 1); break; case 160: run (2, 3, 1); break; case 161: run (4, 7, 1); break; case 164: run (8, 15, 1); break; case 162: run (16, 31, 1); break; case 167: run (32, 63, 1); break; case 169: run (64, 127, 1); break;
        case 163: run (5, 7, 2); break; case 165: run (9, 15, 2); break; case 166: run (17, 31, 2); break; case 168: run (33, 63, 2); break; case 170: run (65, 127, 2); break; case 157: run (2, 8, 2); break; case 158: run (1, 7, 2); break; case 159: h = { { 1, 1 }, { 2, 1 }, { 4, 1 }, { 8, 1 } }; break;
        case 171: h = { { 1, 1 }, { 2, 0.8f }, { 3, 0.7f }, { 4, 0.5f }, { 6, 0.4f }, { 8, 0.35f } }; break; case 191: h = { { 1, 1 }, { 2, 0.9f }, { 3, 0.35f }, { 4, 0.2f } }; break;
        case 173: shape (31, [] (float k) { return 1 / k; }); break; case 174: shape (31, [] (float k) { return int (k) & 1 ? 1 / k : 0; }); break; case 183: shape (31, [] (float k) { return std::abs (std::sin (k * 0.79f)) / k; }); break; case 172: shape (31, [] (float k) { return 1 / std::sqrt (k); }); break;
        case 182: shape (31, [&] (float k) { return 0.5f / k + 0.6f * bump (k, 7, 3); }); break; case 176: shape (31, [] (float) { return 0.5f; }); break; case 188: h = { { 1, 0.6f }, { 5, 0.5f }, { 9, 0.7f }, { 14, 0.5f }, { 21, 0.4f } }; break; case 180: h = { { 1, 0.7f }, { 4, 0.6f }, { 11, 0.6f }, { 17, 0.4f } }; break; case 184: h = { { 1, 0.4f }, { 3, 0.4f }, { 7, 0.6f }, { 13, 0.6f }, { 19, 0.5f }, { 27, 0.3f } }; break; case 179: h = { { 2, 0.6f }, { 7, 0.7f }, { 16, 0.6f }, { 23, 0.4f } }; break;
        case 186: shape (24, [&] (float k) { return 0.3f / k + bump (k, 4, 1.5f); }); break; case 187: shape (24, [&] (float k) { return 0.3f / k + bump (k, 6, 2); }); break; case 178: shape (24, [&] (float k) { return 0.4f / k + 0.8f * bump (k, 9, 2.5f); }); break;
        case 181: shape (16, [] (float k) { return int (k) & 1 ? 1 / k : 0.25f / k; }); break; case 177: shape (20, [&] (float k) { return 0.6f / k + 0.5f * bump (k, 3, 1.2f); }); break; case 185: shape (12, [] (float k) { return 1 / (k * k); }); break; case 175: shape (24, [&] (float k) { return 0.5f / k + 0.4f * bump (k, 5, 2); }); break;
        case 189: shape (31, [] (float k) { return k < 2 ? 0 : 1 / k; }); break; case 190: shape (31, [] (float k) { return k < 3 ? 0 : 1 / k; }); break; default: run (1, 1, 1);
    }
    return h;
}
}
bool makeProteusWaves (const std::vector<uint8_t>& os, const ProteusSource& source, std::vector<int16_t>& out, const std::function<bool()>& cancelled)
{
    if (os.size() != 0x20000) return false; static const char probe[] = "Strings     "; const auto it = std::search (os.begin() + 0x12000, os.begin() + 0x13000, probe, probe + 12); const auto pn = std::search (os.begin() + 0x12000, os.begin() + 0x13000, "Piano       ", "Piano       " + 12); if (it == os.end() || pn - os.begin() != 0x1267c) return false;      // solo la version 2.05
    // 195 ondas de 16 bytes: fin, principio y fin de bucle, principio de la siguiente
    std::vector<Wave> w; uint32_t from = 0; for (size_t a = 0x11a60; a + 16 <= 0x12678 && w.size() < 194; a += 16) { Wave v; v.start = from; v.end = be32 (&os[a]); v.loopStart = be32 (&os[a + 4]); v.loopEnd = be32 (&os[a + 8]); v.next = from = std::min<uint32_t> (be32 (&os[a + 12]), 1u << 21); w.push_back (v); }
    // instrumentos: nombre y zonas de 12 bytes (onda, nota en 1/64 de semitono, tecla mas alta)
    auto named = [&] (size_t a) { for (size_t i = 0; i < 12; ++i) if (os[a + i] < 32 || os[a + i] > 126) return false; return true; }; std::string name; int low = 0;
    for (size_t a = 0x1267c; a + 12 < 0x15a40; a += 12)
    {
        if (named (a)) { name.assign (os.begin() + long (a), os.begin() + long (a) + 12); low = 21; continue; } const size_t n = os[a + 1]; if (n >= w.size()) continue; const int hi = std::min<int> (os[a + 4], 108); auto& v = w[n];
        const bool drum = n >= 113 && n <= 114 || n >= 125 && n <= 155; const bool want = drum ? name.rfind ("Standard 1", 0) == 0 || name.rfind ("Latin", 0) == 0 || name.rfind ("Metal", 0) == 0 : true; if (! v.used && want && hi >= low) { v.used = true; v.note = float (os[a + 2] << 8 | os[a + 3]) / 64; v.key = drum ? float (hi) : float (std::min (low + 10, (low + hi) / 2)); } low = hi + 1;
    }
    out.assign (1u << 21, 0);
    for (size_t i = 0; i < w.size(); ++i)
    {
        if (cancelled && cancelled()) return false; const auto& v = w[i]; if (v.next <= v.start + 8) continue; const size_t len = v.next - v.start; std::vector<float> x (len, 0.0f); const long ls = long (v.loopStart) - long (v.start), le = long (v.loopEnd) - long (v.start), L = le - ls + 1; const bool loops = v.end >= v.loopEnd - 4 && v.loopStart < v.end && L > 4; float peak = 0.7f;
        if (i >= 156 && i <= 191)
        {
            const auto h = partials (i); int k = 0; for (auto [n, g] : h) { const double ph = h.size() > 1 ? 0.7 * k * k : 0; ++k; for (size_t s = 0; s < len; ++s) x[s] += g * float (std::sin (2 * 3.14159265358979 * n * double (long (s) - ls) / double (L) + ph)); }
        }
        else if (i == 193) { uint32_t r = 0x1234567; for (auto& s : x) { r = r * 1664525 + 1013904223; s = float (int32_t (r)) / 2147483648.0f; } peak = 0.6f; }
        else
        {
            const Range* q = nullptr; for (auto& r : kRanges) if (int (i) >= r.from && int (i) <= r.to) q = &r; if (q == nullptr) continue; if (! source (q->name, v.key, q->tone ? v.note : v.note - v.key, q->tone, x)) continue; x.resize (len);
            if (! loops) { const size_t e = std::min<size_t> (len, v.end - v.start + 1), f = std::min<size_t> (e, 400); for (size_t s = 0; s < f; ++s) x[e - 1 - s] *= float (s) / float (f); for (size_t s = e; s < len; ++s) x[s] = 0; }
        }
        // el bucle encaja: lo que hay antes de su final se funde con lo que hay antes de su principio, y detras sigue igual que al principio
        if (loops && i < 156 && ls > 0) { const long W = std::min ({ ls, L > 4000 ? L / 2 : L, 9000L }); auto y = x; for (long n = le - W + 1; n <= le; ++n) if (n >= 0 && n < long (len)) { const float g = float (n - (le - W)) / float (W); y[size_t (n)] = (1 - g) * x[size_t (n)] + g * x[size_t (n - L)]; } x = std::move (y); }
        if (loops) for (long n = std::max (le + 1, 0L); n < long (len); ++n) x[size_t (n)] = x[size_t (n - L)];
        float m = 1e-6f; for (float s : x) m = std::max (m, std::abs (s)); for (size_t s = 0; s < len; ++s) out[v.start + s] = int16_t (std::lround (x[s] / m * peak * 32767));
    }
    return true;
}
}
