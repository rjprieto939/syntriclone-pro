#include "core/AsrDisk.h"
#include "core/PanelDriver.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace kingston
{
namespace
{
    using Bytes = std::vector<uint8_t>;
    std::string trimmed (std::string s) { while (! s.empty() && (s.back() == ' ' || s.back() == 0)) s.pop_back(); while (! s.empty() && s[0] == ' ') s.erase (0, 1); return s; }
    std::string noteText (int n) { static const char* const t[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return t[n % 12] + std::to_string (n / 12 - 1); }
}
// Formato de la familia EPS (sacado mirando los discos): directorio en el bloque 3 (39 entradas de 26 bytes, tipo 3 = instrumento),
// FAT de 3 bytes desde el bloque 5; dentro, palabras de 16 bits con el byte bajo primero y punteros en parrafos de 16 bytes
std::vector<AsrInstrument> asrDirectory (const Bytes& d)
{
    std::vector<AsrInstrument> out; if (d.size() < 512 * 1600) return out;
    auto be = [&] (size_t a, int n) { uint32_t v = 0; for (int i = 0; i < n; ++i) v = v << 8 | (a + (size_t) i < d.size() ? d[a + (size_t) i] : 0); return v; };
    for (size_t e = 0; e < 39; ++e)
    {
        const size_t at = 3 * 512 + e * 26; if (d[at + 1] != 3) continue;
        AsrInstrument ins; for (size_t i = 0; i < 12; ++i) ins.name += (char) (d[at + 2 + i] >= 32 && d[at + 2 + i] < 127 ? d[at + 2 + i] : ' ');
        ins.name = trimmed (ins.name); const uint32_t blocks = be (at + 14, 2); uint32_t b = be (at + 18, 4); if (ins.name.empty() || blocks < 2 || blocks > 6000) continue;
        Bytes x; for (uint32_t k = 0; k < blocks && b > 4 && (size_t) (b + 1) * 512 <= d.size(); ++k) { x.insert (x.end(), d.begin() + (long) b * 512, d.begin() + (long) (b + 1) * 512); b = be (5 * 512 + b / 170 * 512 + b % 170 * 3, 3); }
        auto w = [&] (size_t a) -> uint32_t { return a + 1 < x.size() ? (uint32_t) x[a] | (uint32_t) x[a + 1] << 8 : 0; };
        auto ptr = [&] (size_t a) -> size_t { return (size_t) (w (a) * 256 + w (a + 2)) * 16; };
        // mapa de teclas (88, desde La 0) de las capas que suenan sin pulsar botones: las dos primeras
        for (size_t l = 0; l < 2; ++l)
        {
            const size_t p = ptr (0x64 + 4 * l); if (p == 0 || p + 0x30 + 176 > x.size()) continue;
            for (int k = 0; k < 88;)
            {
                const uint32_t ws = w (p + 0x30 + (size_t) k * 2); int e2 = k; while (e2 < 88 && w (p + 0x30 + (size_t) e2 * 2) == ws) ++e2;
                if (ws > 0 && ws < 128)
                {
                    AsrRegion r; r.lo = 21 + k; r.hi = 20 + e2; const size_t s = ptr (0x88 + 4 * (size_t) (ws - 1));
                    for (size_t i = 0; i < 12; ++i) { const uint32_t c = w (s + 10 + 2 * i) & 127; r.name += c >= 32 && c < 127 ? (char) c : ' '; } r.name = trimmed (r.name);
                    const int lo = std::max (r.lo, 36), hi = std::min (r.hi, 96); if (hi >= lo) { r.key = (lo + hi) / 2; if (std::none_of (ins.regions.begin(), ins.regions.end(), [&] (auto& q) { return q.lo <= r.lo && q.hi >= r.hi; })) ins.regions.push_back (r); }
                }
                k = e2;
            }
        }
        std::sort (ins.regions.begin(), ins.regions.end(), [] (auto& a, auto& c) { return a.key < c.key; });
        ins.kit = ins.regions.size() >= 5; if (! ins.kit) ins.regions.clear();
        // nombres repetidos o de relleno: la tecla
        for (size_t i = 0; i < ins.regions.size(); ++i) { auto& r = ins.regions[i]; int same = 0; const auto own = r.name; for (auto& q : ins.regions) same += q.name == own; if (r.name.size() < 3 || r.name.rfind ("UNNAMED", 0) == 0 || same > 2 || r.name == "JASON MILES") r.name = noteText (r.key); }
        for (size_t i = 0; i < ins.regions.size(); ++i) for (size_t j = 0; j < i; ++j) if (ins.regions[i].name == ins.regions[j].name) { ins.regions[i].name += " " + noteText (ins.regions[i].key); break; }
        out.push_back (std::move (ins));
    }
    return out;
}

bool bakeAsr (const Bytes& hi, const Bytes& lo, const std::vector<Bytes>& disks, const std::vector<std::string>& skip, const std::function<bool (const std::string&, double)>& step,
              const std::function<void (AsrInstrument&&)>& ready, std::string& error)
{
    if (disks.empty()) return false;
    auto done = skip; std::vector<std::vector<AsrInstrument>> lists; size_t total = 0, made = 0;
    for (auto& d : disks) { lists.push_back ({}); for (auto& i : asrDirectory (d)) if (std::find (done.begin(), done.end(), i.name) == done.end()) { done.push_back (i.name); lists.back().push_back (std::move (i)); ++total; } }
    if (total == 0) return true;
    auto mp = std::make_unique<asr10::Asr10Machine>(); auto& m = *mp; if (! m.loadRoms (hi, lo, error)) return false;
    m.reset(); asr10::PanelDriver d { m, {} }; if (! step ("arrancando su sistema", 0)) return false;
    if (! d.boot (disks[0], error)) { if (error.empty()) error = "el sistema no arranco (" + d.screen() + ")"; return false; }
    for (size_t k = 0; k < disks.size(); ++k)
    {
        if (lists[k].empty()) continue;
        if (k > 0) { m.fdc.disk.eject(); d.runMs (800); if (! m.fdc.disk.loadBytes (disks[k], error, "DISCO")) continue; d.runMs (1500); }
        for (auto& ins : lists[k])
        {
            if (! step (ins.name, (double) made / (double) total)) return false; ++made;
            d.press (0x21); d.press (0x1a); if (! d.scrollTo (ins.name, 60)) continue;
            d.press (0x23); d.waitFor ({ "PICK" }, 4000); d.press (0x02); if (! d.waitFor ({ "LOADED" }, 90000)) continue;
            d.press (0x02); d.runMs (600);
            const int R = m.audioRate(); std::vector<int> keys; if (ins.kit) { for (auto& r : ins.regions) for (int n = std::max (36, r.lo); n <= std::min (96, r.hi); ++n) keys.push_back (n); std::sort (keys.begin(), keys.end()); keys.erase (std::unique (keys.begin(), keys.end()), keys.end()); } else for (int n = 36; n <= 96; n += 6) keys.push_back (n);
            float peak = 0;
            for (int n : keys)
            {
                if (! step (ins.name, (double) (made - 1) / (double) total)) return false;
                std::vector<float> cap; d.captureMix = &cap; m.kpc.key (n, 108); d.runMs (ins.kit ? 1900 : 4200); d.captureMix = nullptr; m.kpc.key (n, 0); d.runMs (ins.kit ? 250 : 900);
                // desde el ataque (el sistema tarda unos ms en atender la tecla)
                float pk = 0; for (float v : cap) pk = std::max (pk, std::abs (v)); if (pk < 0.004f) continue;
                size_t a = 0; while (a < cap.size() && std::abs (cap[a]) < pk * 0.012f) ++a; a = a > 24 ? a - 24 : 0; cap.erase (cap.begin(), cap.begin() + (long) a);
                Zone z; z.rate = (float) R; z.root = (float) n; const auto len = (size_t) (1.2 * R);
                double tail = 0; for (size_t i = cap.size() - (size_t) R / 5; i < cap.size(); ++i) tail += cap[i] * cap[i]; tail = std::sqrt (tail / (R / 5));
                if (! ins.kit && tail > pk * 0.03 && cap.size() > len * 2)
                {
                    const size_t e = cap.size(), fade = len / 2; z.loop = true; z.loopStart = (int) (e - len);
                    for (size_t i = 0; i < fade; ++i) { const float t = (float) i / (float) fade; auto& v = cap[e - fade + i]; v = v * std::sqrt (1 - t) + cap[e - len - fade + i] * std::sqrt (t); }
                }
                else { size_t e = cap.size(); while (e > 400 && std::abs (cap[e - 1]) < pk * 0.002f) --e; cap.resize (e); const size_t f = std::min<size_t> (e, (size_t) R / 40); for (size_t i = 0; i < f; ++i) cap[e - 1 - i] *= (float) i / (float) f; }
                peak = std::max (peak, pk); z.data = std::move (cap); ins.sample.zones.push_back (std::move (z));
            }
            if (ins.sample.zones.empty()) continue;
            for (auto& z : ins.sample.zones) for (auto& v : z.data) v *= 0.9f / peak; ins.sample.user = true; ready (std::move (ins));
        }
    }
    step ("listo", 1); return true;
}
}
