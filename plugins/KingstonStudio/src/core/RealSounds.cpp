#include "core/RealSounds.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
// todo lo que incluye stb_vorbis, antes: el archivo va dentro de un espacio de nombres
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#if defined(_MSC_VER) || defined(__MINGW32__)
 #include <malloc.h>
#elif defined(__linux__) || defined(__APPLE__)
 #include <alloca.h>
#endif
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#if defined(_MSC_VER)
 #pragma warning (push, 0)
#elif defined(__clang__)
 #pragma clang diagnostic push
 #pragma clang diagnostic ignored "-Weverything"
#elif defined(__GNUC__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
 #pragma GCC diagnostic ignored "-Wconversion"
 #pragma GCC diagnostic ignored "-Wsign-conversion"
 #pragma GCC diagnostic ignored "-Wshadow"
#endif
namespace {
#include "../../third_party/stb_vorbis.c"
}
#undef L
#undef C
#undef R
#if defined(_MSC_VER)
 #pragma warning (pop)
#elif defined(__clang__)
 #pragma clang diagnostic pop
#elif defined(__GNUC__)
 #pragma GCC diagnostic pop
#endif

namespace kingston
{
std::vector<float> decodeOgg (const uint8_t* data, size_t bytes)
{
    int err = 0; auto* v = stb_vorbis_open_memory (data, (int) bytes, &err, nullptr); if (v == nullptr) return {};
    std::vector<float> all (stb_vorbis_stream_length_in_samples (v) + 4096u, 0.0f); size_t pos = 0;
    for (;;) { float* to = all.data() + pos; const int n = stb_vorbis_get_samples_float (v, 1, &to, (int) std::min<size_t> (4096, all.size() - pos)); if (n <= 0) break; pos += (size_t) n; if (pos >= all.size()) break; }
    stb_vorbis_close (v); return all;
}
namespace
{
    struct Store { std::recursive_mutex m; RealSource src; std::map<std::string, std::shared_ptr<const Sample>> done; };
    Store& store() { static Store s; return s; }

    // "K9R1 ritmo zonas\n", una linea por zona "raiz velMin velMax inicio largo bucle\n" y un OGG mono con todas seguidas
    std::shared_ptr<const Sample> decode (const std::vector<uint8_t>& d)
    {
        size_t at = 0;
        auto line = [&] { std::string s; while (at < d.size() && d[at] != '\n') s += (char) d[at++]; ++at; return s; };
        int rate = 0, count = 0;
        if (std::sscanf (line().c_str(), "K9R1 %d %d", &rate, &count) != 2 || rate < 8000 || count < 1 || count > 512) return {};
        struct Head { double root; int lo, hi, start, length, loop; };
        std::vector<Head> h;
        for (int i = 0; i < count; ++i)
        {
            // sin sscanf para la raiz: el punto decimal no debe depender del idioma del sistema
            const auto s = line(); Head q {}; int whole = 0; char frac[8] {};
            if (std::sscanf (s.c_str(), "%d.%7[0-9] %d %d %d %d %d", &whole, frac, &q.lo, &q.hi, &q.start, &q.length, &q.loop) != 7) return {};
            q.root = whole + std::atoi (frac) / std::pow (10.0, (double) std::strlen (frac)); h.push_back (q);
        }
        if (at >= d.size()) return {};
        const auto all = decodeOgg (d.data() + at, d.size() - at); if (all.empty()) return {};
        auto out = std::make_shared<Sample>();
        for (auto& q : h)
        {
            if (q.start < 0 || q.length < 8 || (size_t) (q.start + q.length) > all.size()) continue;
            Zone z; z.rate = (float) rate; z.root = (float) q.root; z.velLo = q.lo; z.velHi = q.hi; z.loop = q.loop > 0 && q.loop < q.length - 8; z.loopStart = z.loop ? q.loop : 0;
            z.data.assign (all.begin() + q.start, all.begin() + q.start + q.length); out->zones.push_back (std::move (z));
        }
        return out->zones.empty() ? nullptr : out;
    }
    std::shared_ptr<const Sample> kit (bool percussion)
    {
        auto out = std::make_shared<Sample>();
        for (auto& hit : kitHits (percussion))
            if (auto s = realSound (std::string ("REAL/") + hit.sound))
                for (auto z : s->zones) { z.key = (float) hit.note; z.root = (float) hit.note - hit.tune; for (float& x : z.data) x *= hit.gain; out->zones.push_back (std::move (z)); }
        return out->zones.empty() ? nullptr : out;
    }
}

const std::vector<KitHit>& kitHits (bool percussion)
{
    static const std::vector<KitHit> perc {
        { 54, "Pandereta Real", 0, .6f }, { 56, "Cencerro Real", 0, .55f }, { 58, "Vibraslap", 0, .6f }, { 60, "Bongo Alto", 0, .8f }, { 61, "Bongo Bajo", 0, .85f }, { 62, "Conga Tapada", 0, .8f }, { 63, "Conga Abierta", 0, .95f }, { 64, "Tumba", 0, 1 },
        { 65, "Timbal Alto", 0, .9f }, { 66, "Timbal Bajo", 0, .9f }, { 67, "Agogo Alto", 0, .5f }, { 68, "Agogo Bajo", 0, .5f }, { 69, "Cabasa", 0, .5f }, { 70, "Shaker Real", 0, .5f }, { 71, "Silbato", 0, .4f }, { 73, "Guiro", 0, .5f }, { 75, "Claves Reales", 0, .5f },
        { 76, "Caja China", 0, .5f }, { 77, "Caja China", -4, .5f }, { 81, "Triangulo", 0, .4f } };
    static const std::vector<KitHit> drums {
        { 36, "Bombo Real", 0, 1 }, { 37, "Aro Real", 0, .8f }, { 38, "Caja Real", 0, 1 }, { 39, "Flam Real", 0, .9f }, { 40, "Rimshot Real", 0, .9f }, { 41, "Tom Bajo Real", -4, 1 }, { 42, "Hat Real", 0, .5f }, { 43, "Tom Bajo Real", 0, 1 }, { 45, "Tom Bajo Real", 3, 1 }, { 46, "Hat Abierto Real", 0, .5f },
        { 47, "Tom Alto Real", -2, 1 }, { 48, "Tom Alto Real", 1, 1 }, { 49, "Platillo Real", 0, .7f }, { 50, "Tom Alto Real", 4, 1 }, { 51, "Ride Real", 0, .5f }, { 53, "Campana de Ride", 0, .5f }, { 65, "Timbal Alto", 0, .9f }, { 66, "Timbal Bajo", 0, .9f } };
    return percussion ? perc : drums;
}
bool kitHas (bool percussion, int note) { for (auto& h : kitHits (percussion)) if (h.note == note) return true; return false; }

void setRealSource (RealSource s) { auto& t = store(); std::lock_guard<std::recursive_mutex> g (t.m); if (! t.src.names.empty()) return; t.src = std::move (s); t.done.clear(); }
RealSource realFolder (const std::string& path)
{
    RealSource s; std::error_code ec;
    for (auto& f : std::filesystem::directory_iterator (path, ec)) if (f.path().extension() == ".k9r") s.names.push_back (f.path().stem().string());
    std::sort (s.names.begin(), s.names.end());
    s.read = [path] (const std::string& n) { std::ifstream in (path + "/" + n + ".k9r", std::ios::binary); return std::vector<uint8_t> (std::istreambuf_iterator<char> (in), {}); };
    return s;
}
std::vector<std::string> realNames()
{
    auto& t = store(); std::lock_guard<std::recursive_mutex> g (t.m); std::vector<std::string> v;
    if (t.src.names.empty()) return v;
    for (auto& n : t.src.names) v.push_back ("REAL/" + n);
    v.push_back ("REAL/Kit Percusion"); v.push_back ("REAL/Kit Bateria"); return v;
}
std::shared_ptr<const Sample> realSound (const std::string& name)
{
    if (name.rfind ("REAL/", 0) != 0) return {};
    auto& t = store(); std::lock_guard<std::recursive_mutex> g (t.m);
    if (const auto f = t.done.find (name); f != t.done.end()) return f->second;
    std::shared_ptr<const Sample> s; const auto n = name.substr (5);
    if (n == "Kit Percusion" || n == "Kit Bateria") s = kit (n == "Kit Percusion");
    else if (std::find (t.src.names.begin(), t.src.names.end(), n) != t.src.names.end()) s = decode (t.src.read (n));
    t.done[name] = s; return s;
}
}
