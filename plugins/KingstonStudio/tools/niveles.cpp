// Mide los canales de los riddims (y los presets) para que riddims.py ponga los volumenes, y comprueba la mezcla.
//   niveles medir riddims/*.json > medidas.json      niveles mezcla riddims/*.json
#include "core/Engine.h"
#include "core/D50Patches.h"
#include "core/Json.h"
#include "core/RealSounds.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
using namespace kingston;
int main (int argc, char** argv)
{
    if (const char* r = std::getenv ("KINGSTON_REALES")) setRealSource (realFolder (r));
    const bool measure = argc > 1 && ! std::strcmp (argv[1], "medir"); bool first = true;
    if (measure) std::printf ("{");
    for (int a = 2; a < argc; ++a)
    {
        std::string path = argv[a], name = path.substr (path.find_last_of ('/') + 1);
        std::stringstream ss; ss << std::ifstream (path).rdbuf(); Json j; std::string err; if (! Json::parse (ss.str(), j, err)) { std::fprintf (stderr, "%s: %s\n", name.c_str(), err.c_str()); return 1; }
        const int n = 48000;
        auto env = [&] (const std::vector<float>& l, const std::vector<float>& r, double& peak, double& rms)
        { peak = rms = 0; for (size_t i = 0; i + 4800 <= l.size(); i += 2400) { double e = 0; for (size_t k = i; k < i + 4800; ++k) { peak = std::max (peak, (double) std::max (std::abs (l[k]), std::abs (r[k]))); e += l[k] * l[k] + r[k] * r[k]; } rms = std::max (rms, std::sqrt (e / 9600)); } };
        if (j.type == Json::Array)        // presets
        {
            if (! measure) continue;
            std::printf ("%s\"presets\":{", first ? "" : ","); first = false; bool f2 = true;
            for (auto& e : j.a)
            {
                Project p; p.ch[0] = patchFromJson (*e.get ("patch")); p.ch[0].volume = 0.7f; auto k = compile (p, bankWithD50 (p)); Workstation w; w.prepare (n); w.setProject (k.get());
                std::vector<float> l (n), r (n), sl (n), sr (n); StemOut so; so.ch[0][0] = sl.data(); so.ch[0][1] = sr.data(); w.noteOn (0, p.ch[0].oneShot ? 60 : e.str ("cat") == "Bajos" ? 36 : 64, 110); w.render (l.data(), r.data(), n, &so);
                double pk, rm; env (sl, sr, pk, rm); std::printf ("%s\"%s\":[%.5f,%.5f]", f2 ? "" : ",", p.ch[0].name.c_str(), pk, rm); f2 = false;
            }
            std::printf ("}"); continue;
        }
        Project p; if (! projectFromJson (j, p, err)) { std::fprintf (stderr, "%s: %s\n", name.c_str(), err.c_str()); return 1; }
        if (measure) for (auto& c : p.ch) c.volume = 0.7f;
        auto k = compile (p, bankWithD50 (p)); Workstation w; w.prepare (n); w.setProject (k.get()); w.play();
        const size_t total = (size_t) (p.pats[0].length() / 96.0 * 60 / p.bpm * n);
        std::vector<float> l (total), r (total); std::vector<std::vector<float>> s (32, std::vector<float> (total)); StemOut so;
        for (size_t c = 0; c < 16; ++c) { so.ch[c][0] = s[c * 2].data(); so.ch[c][1] = s[c * 2 + 1].data(); }
        w.render (l.data(), r.data(), (int) total, &so);
        double pk, rm;
        if (measure)
        {
            std::printf ("%s\"%s\":{", first ? "" : ",", name.c_str()); first = false;
            for (size_t c = 0; c < 16; ++c) { env (s[c * 2], s[c * 2 + 1], pk, rm); std::printf ("%s\"%zu\":[%.5f,%.5f]", c ? "," : "", c + 1, pk, rm); }
            std::printf ("}");
        }
        else
        {
            if (const char* d = std::getenv ("WAV")) { std::ofstream o (std::string (d) + "/" + name + ".f32", std::ios::binary); for (size_t i = 0; i < total; ++i) { o.write ((const char*) &l[i], 4); o.write ((const char*) &r[i], 4); } }
            env (l, r, pk, rm); double e = 0, lo = 0, z = 0; for (size_t i = 0; i < total; ++i) { const double m = (l[i] + r[i]) * 0.5; e += m * m; z += (m - z) * 0.02; lo += z * z; }
            std::printf ("%-28s pico %5.1f dB  medio %5.1f dB  graves %4.1f dB bajo el total  reduccion %.1f dB\n", name.c_str(), 20 * std::log10 (pk), 10 * std::log10 (e / total), 10 * std::log10 (lo / e), 20 * std::log10 (w.gainReduction()));
        }
    }
    if (measure) std::printf ("}\n");
}
