#include "core/Json.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace kingston
{
namespace
{
    std::string quote (const std::string& s)
    {
        std::string r = "\"";
        for (char c : s)
        {
            if (c == '"' || c == '\\') { r += '\\'; r += c; }
            else if (c == '\n') r += "\\n";
            else if ((unsigned char) c < 32) { char b[8]; std::snprintf (b, sizeof b, "\\u%04x", c); r += b; }
            else r += c;
        }
        return r + "\"";
    }
    // siempre con punto decimal, sea cual sea el idioma del sistema
    std::string number (double v)
    {
        if (! std::isfinite (v)) return "0";
        const bool neg = v < 0; v = std::abs (v);
        double whole = std::floor (v); long frac = std::lround ((v - whole) * 1e6);
        if (frac >= 1000000) { whole += 1; frac = 0; }
        char b[64]; std::snprintf (b, sizeof b, "%s%.0f", neg && (whole > 0 || frac > 0) ? "-" : "", whole);
        std::string r = b;
        if (frac > 0) { std::snprintf (b, sizeof b, "%06ld", frac); std::string f = b; while (f.back() == '0') f.pop_back(); r += "." + f; }
        return r;
    }

    struct Parser
    {
        const char *p, *e; std::string err; int depth = 0;
        void ws() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p; }
        bool fail (const char* m) { if (err.empty()) err = m; return false; }
        bool text (std::string& s)
        {
            ++p;
            while (p < e && *p != '"')
            {
                if (*p != '\\') { s += *p++; continue; }
                if (++p >= e) break;
                const char c = *p++;
                if (c == 'n') s += '\n'; else if (c == 't') s += '\t'; else if (c == 'r') s += '\r'; else if (c == 'b' || c == 'f') {}
                else if (c == 'u')
                {
                    if (e - p < 4) return fail ("texto cortado");
                    const unsigned u = (unsigned) std::strtoul (std::string (p, 4).c_str(), nullptr, 16); p += 4;
                    if (u < 0x80) s += (char) u;
                    else if (u < 0x800) { s += (char) (0xc0 | u >> 6); s += (char) (0x80 | (u & 63)); }
                    else { s += (char) (0xe0 | u >> 12); s += (char) (0x80 | (u >> 6 & 63)); s += (char) (0x80 | (u & 63)); }
                }
                else s += c;
            }
            if (p >= e) return fail ("falta una comilla");
            ++p; return true;
        }
        bool value (Json& j)
        {
            ws();
            if (p >= e) return fail ("el archivo esta cortado");
            if (++depth > 64) return fail ("demasiados niveles");
            bool ok = true;
            if (*p == '{')
            {
                j = Json::object(); ++p; ws();
                if (p < e && *p == '}') ++p;
                else for (;;)
                {
                    ws(); if (p >= e || *p != '"') { ok = fail ("falta el nombre de un campo"); break; }
                    std::string k; if (! text (k)) { ok = false; break; }
                    ws(); if (p >= e || *p != ':') { ok = fail ("faltan los dos puntos"); break; }
                    ++p; j.o.emplace_back (std::move (k), Json()); if (! value (j.o.back().second)) { ok = false; break; }
                    ws(); if (p < e && *p == ',') { ++p; continue; }
                    if (p < e && *p == '}') { ++p; break; }
                    ok = fail ("falta una llave de cierre"); break;
                }
            }
            else if (*p == '[')
            {
                j = Json::array(); ++p; ws();
                if (p < e && *p == ']') ++p;
                else for (;;)
                {
                    j.a.emplace_back(); if (! value (j.a.back())) { ok = false; break; }
                    ws(); if (p < e && *p == ',') { ++p; continue; }
                    if (p < e && *p == ']') { ++p; break; }
                    ok = fail ("falta un corchete de cierre"); break;
                }
            }
            else if (*p == '"') { j.type = Json::String; ok = text (j.s); }
            else if (e - p >= 4 && ! std::strncmp (p, "true", 4)) { j = Json (true); p += 4; }
            else if (e - p >= 5 && ! std::strncmp (p, "false", 5)) { j = Json (false); p += 5; }
            else if (e - p >= 4 && ! std::strncmp (p, "null", 4)) { j = Json(); p += 4; }
            else
            {
                double sign = 1, v = 0; const char* start = p;
                if (*p == '-') { sign = -1; ++p; }
                while (p < e && *p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
                if (p < e && *p == '.') { ++p; double k = 0.1; while (p < e && *p >= '0' && *p <= '9') { v += (*p++ - '0') * k; k *= 0.1; } }
                if (p < e && (*p == 'e' || *p == 'E'))
                {
                    ++p; int es = 1, x = 0; if (p < e && (*p == '-' || *p == '+')) es = *p++ == '-' ? -1 : 1;
                    while (p < e && *p >= '0' && *p <= '9') x = std::min (400, x * 10 + (*p++ - '0'));
                    v *= std::pow (10.0, es * x);
                }
                if (p == start || (p == start + 1 && sign < 0)) ok = fail ("hay algo que no se entiende"); else j = Json (sign * v);
            }
            --depth; return ok;
        }
    };
    template <typename T> T clampTo (double v, T a, T b) { return (T) std::clamp (std::isfinite (v) ? v : 0.0, (double) a, (double) b); }
    const char* const kEngines[3] = { "fm", "analog", "rompler" };
    const char* const kColors[kNumColors] = { "clean", "mpc60", "sp1200", "hr16", "dmx", "tr707", "asr10" };
    const char* const kFilters[kNumFilters] = { "lp24", "lp12", "bp", "hp", "notch" };
    const char* const kLfos[4] = { "triangle", "square", "saw", "random" };
    template <size_t N> int index (const char* const (&t)[N], const std::string& s, int d) { for (size_t i = 0; i < N; ++i) if (s == t[i]) return (int) i; return d; }

    struct FxField { const char* id; float Effects::* f; };
    const FxField kFx[] = { { "delayFeedback", &Effects::delayFeedback }, { "delayTone", &Effects::delayTone }, { "delayMix", &Effects::delayMix }, { "springDecay", &Effects::springDecay },
        { "springTone", &Effects::springTone }, { "springMix", &Effects::springMix }, { "consoleHp", &Effects::consoleHp }, { "drive", &Effects::drive }, { "limiter", &Effects::limiter },
        { "master", &Effects::master }, { "sirenPitch", &Effects::sirenPitch }, { "sirenRate", &Effects::sirenRate }, { "sirenDepth", &Effects::sirenDepth }, { "sirenLevel", &Effects::sirenLevel } };
    struct PatchField { const char* id; float Patch::* f; };
    const PatchField kPf[] = { { "clock", &Patch::clock }, { "insRate", &Patch::insRate }, { "insDepth", &Patch::insDepth }, { "insMix", &Patch::insMix }, { "eqLow", &Patch::eqLow }, { "eqMid", &Patch::eqMid },
        { "eqHigh", &Patch::eqHigh }, { "volume", &Patch::volume }, { "pan", &Patch::pan }, { "delaySend", &Patch::delaySend }, { "reverbSend", &Patch::reverbSend } };
}

const char* const kKnobIds[kNumKnobs] = { "cutoff", "reso", "envAmt", "fAttack", "fDecay", "fSustain", "fRelease", "attack", "decay", "sustain", "release", "tune", "fine", "glide",
    "velocity", "lfoRate", "lfoPitch", "lfoFilter", "lfoAmp", "drive", "x1", "x2", "x3", "noise" };

bool Json::parse (const std::string& t, Json& out, std::string& error)
{
    Parser q { t.data(), t.data() + t.size(), {}, 0 };
    if (t.size() >= 3 && ! std::strncmp (q.p, "\xef\xbb\xbf", 3)) q.p += 3;
    if (q.value (out)) { q.ws(); if (q.p == q.e) return true; q.fail ("sobra texto al final"); }
    error = q.err; return false;
}
std::string Json::dump (int depth) const
{
    const std::string pad ((size_t) depth * 1 + 1, ' ');
    switch (type)
    {
        case Null: return "null";
        case Bool: return n != 0 ? "true" : "false";
        case Number: return number (n);
        case String: return quote (s);
        case Array:
        {
            const bool deep = ! a.empty() && a[0].type == Object;
            std::string r = "[";
            for (size_t i = 0; i < a.size(); ++i) r += (i ? "," : "") + (deep ? "\n" + pad : std::string()) + a[i].dump (depth + 1);
            return r + (deep ? "\n" + pad.substr (1) : "") + "]";
        }
        case Object:
        {
            std::string r = "{";
            for (size_t i = 0; i < o.size(); ++i) r += (i ? "," : "") + (depth < 2 ? "\n" + pad : std::string (i ? " " : "")) + quote (o[i].first) + ": " + o[i].second.dump (depth + 1);
            return r + (depth < 2 ? "\n" + pad.substr (1) : "") + "}";
        }
    }
    return "null";
}

Json patchToJson (const Patch& p)
{
    const Patch def = [&] { Patch d; d.engine = p.engine; d.engineDefaults(); return d; }();
    auto j = Json::object();
    j.set ("name", p.name); j.set ("engine", kEngines[(int) p.engine]);
    if (! p.source.empty()) j.set ("source", p.source);
    if (! p.source2.empty()) j.set ("source2", p.source2);
    if (! p.rom.empty()) j.set ("rom", p.rom);
    if (p.touch > 0) j.set ("touch", (double) p.touch);
    if (p.human > 0) j.set ("human", (double) p.human);
    if (p.engine == Engine::FM)
    {
        auto f = Json::object();
        f.set ("name", p.fm.name); f.set ("ops", p.fm.ops); f.set ("algorithm", p.fm.algorithm + 1); f.set ("feedback", p.fm.feedback); f.set ("transpose", p.fm.transpose);
        auto l = Json::array();
        for (int i = 0; i < p.fm.ops; ++i)      // [ratio, fijo, desafinacion, nivel, r1-r4, l1-l4, velocidad, escala, onda]
        {
            const auto& q = p.fm.op[(size_t) i]; auto r = Json::array();
            r.a = { Json ((double) q.ratio), Json (q.fixed ? 1 : 0), Json ((double) q.detune), Json (q.level) };
            for (int v : q.rate) r.a.emplace_back (v);
            for (int v : q.env) r.a.emplace_back (v);
            r.a.emplace_back (q.velSens); r.a.emplace_back (q.rateScale); r.a.emplace_back (q.wave);
            l.a.push_back (std::move (r));
        }
        f.set ("operators", l); j.set ("fm", f);
    }
    auto k = Json::object();
    for (int i = 0; i < kNumKnobs; ++i) if (std::abs (p.k[(size_t) i] - def.k[(size_t) i]) > 1e-5f) k.set (kKnobIds[i], (double) p.k[(size_t) i]);
    if (! k.o.empty()) j.set ("knobs", k);
    if (p.filter != Filter::LP24) j.set ("filter", kFilters[(int) p.filter]);
    if (p.lfoWave != LfoWave::Triangle) j.set ("lfoWave", kLfos[(int) p.lfoWave]);
    if (p.mono) j.set ("mono", true);
    if (p.oneShot) j.set ("oneShot", true);
    if (p.choke) j.set ("choke", p.choke);
    if (p.padNote != 60) j.set ("padNote", p.padNote);
    if (p.color != Color::Clean) j.set ("color", kColors[(int) p.color]);
    if (p.shift) j.set ("shift", p.shift);
    if (p.insert) j.set ("insert", p.insert);
    for (auto& f : kPf) if (std::abs (p.*f.f - def.*f.f) > 1e-5f) j.set (f.id, (double) (p.*f.f));
    if (p.mute) j.set ("mute", true);
    if (p.solo) j.set ("solo", true);
    return j;
}

Patch patchFromJson (const Json& j)
{
    Patch p;
    p.name = j.str ("name", p.name).substr (0, 40);
    p.engine = (Engine) index (kEngines, j.str ("engine"), 2);
    p.engineDefaults();
    p.source = j.str ("source"); p.source2 = j.str ("source2"); p.rom = j.str ("rom"); p.touch = (float) std::clamp (j.num ("touch", 0), 0.0, 1.0); p.human = (float) std::clamp (j.num ("human", 0), 0.0, 1.0);
    if (auto* f = j.get ("fm"))
    {
        if (f->type == Json::String) { if (auto* v = findFm (f->s)) p.fm = *v; }
        else
        {
            p.fm.name = f->str ("name", "FM").substr (0, 24); p.fm.ops = f->num ("ops", 4) > 4 ? 6 : 4;
            p.fm.algorithm = clampTo (f->num ("algorithm", 1) - 1, 0, p.fm.ops == 6 ? 31 : 7); p.fm.feedback = clampTo (f->num ("feedback", 0), 0, 7); p.fm.transpose = clampTo (f->num ("transpose", 0), -48, 48);
            if (auto* l = f->get ("operators"))
                for (size_t i = 0; i < l->a.size() && i < 6; ++i)
                {
                    const auto& r = l->a[i].a; auto& q = p.fm.op[i]; if (r.size() < 15) continue;
                    q.ratio = clampTo (r[0].n, 0.0f, 12000.0f); q.fixed = r[1].n != 0; q.detune = clampTo (r[2].n, -100.0f, 100.0f); q.level = clampTo (r[3].n, 0, 99);
                    for (size_t s = 0; s < 4; ++s) { q.rate[s] = clampTo (r[4 + s].n, 0, 99); q.env[s] = clampTo (r[8 + s].n, 0, 99); }
                    q.velSens = clampTo (r[12].n, 0, 7); q.rateScale = clampTo (r[13].n, 0, 7); q.wave = clampTo (r[14].n, 0, 7);
                }
        }
    }
    if (auto* k = j.get ("knobs")) for (int i = 0; i < kNumKnobs; ++i) p.k[(size_t) i] = clampTo (k->num (kKnobIds[i], (double) p.k[(size_t) i]), 0.0f, 1.0f);
    p.filter = (Filter) index (kFilters, j.str ("filter"), 0); p.lfoWave = (LfoWave) index (kLfos, j.str ("lfoWave"), 0); p.color = (Color) index (kColors, j.str ("color"), 0);
    p.mono = j.num ("mono", 0) != 0; p.oneShot = j.num ("oneShot", 0) != 0; p.mute = j.num ("mute", 0) != 0; p.solo = j.num ("solo", 0) != 0;
    p.choke = clampTo (j.num ("choke", 0), 0, 8); p.padNote = clampTo (j.num ("padNote", 60), 0, 127); p.shift = clampTo (j.num ("shift", 0), -11, 11); p.insert = clampTo (j.num ("insert", 0), 0, 6);
    for (auto& f : kPf) p.*f.f = clampTo (j.num (f.id, (double) (p.*f.f)), 0.0f, 1.0f);
    return p;
}

Json projectToJson (const Project& p)
{
    auto j = Json::object();
    j.set ("format", "kingston-1"); j.set ("name", p.name); j.set ("style", p.style); j.set ("bpm", p.bpm); j.set ("clock", p.clock); j.set ("swing", (double) p.swing); j.set ("swing8", p.swing8);
    auto fx = Json::object();
    fx.set ("delayDiv", p.fx.delayDiv); fx.set ("reverb", p.fx.reverb); fx.set ("sirenWave", p.fx.sirenWave);
    for (auto& f : kFx) fx.set (f.id, (double) (p.fx.*f.f));
    j.set ("effects", fx);
    auto ch = Json::array(); for (auto& c : p.ch) ch.a.push_back (patchToJson (c));
    j.set ("channels", ch);
    auto pats = Json::array();
    for (auto& q : p.pats)
    {
        auto o = Json::object(); o.set ("name", q.name); o.set ("bars", q.bars);
        auto notes = Json::object();                // canal: [tick, duracion, nota, velocidad]
        for (size_t i = 0; i < kChannels; ++i)
        {
            if (q.notes[i].empty()) continue;
            auto l = Json::array();
            for (auto& n : q.notes[i]) { auto r = Json::array(); r.a = { Json (n.tick), Json (n.length), Json (n.note), Json (n.vel) }; l.a.push_back (std::move (r)); }
            notes.set (std::to_string (i + 1), l);
        }
        o.set ("notes", notes); pats.a.push_back (std::move (o));
    }
    j.set ("patterns", pats);
    auto song = Json::array(); for (auto& s : p.song) { auto r = Json::array(); r.a = { Json (s.pattern), Json (s.repeats) }; song.a.push_back (std::move (r)); }
    j.set ("song", song);
    return j;
}

bool projectFromJson (const Json& j, Project& out, std::string& error)
{
    auto* ch = j.get ("channels"); auto* pats = j.get ("patterns");
    if (j.type != Json::Object || ! ch || ! pats || ch->type != Json::Array || pats->type != Json::Array || pats->a.empty()) { error = "no es un proyecto de la Kingston"; return false; }
    Project p;
    p.name = j.str ("name", "Proyecto").substr (0, 48); p.style = j.str ("style").substr (0, 80);
    p.bpm = std::clamp (j.num ("bpm", 96), 30.0, 300.0); p.clock = clampTo (j.num ("clock", 0), 0, 2); p.swing = clampTo (j.num ("swing", 50), 50.0f, 75.0f); p.swing8 = j.num ("swing8", 0) != 0;
    if (auto* f = j.get ("effects"))
    {
        p.fx.delayDiv = clampTo (f->num ("delayDiv", 3), 1, 8); p.fx.reverb = clampTo (f->num ("reverb", 0), 0, 4); p.fx.sirenWave = clampTo (f->num ("sirenWave", 0), 0, 3);
        for (auto& x : kFx) p.fx.*x.f = clampTo (f->num (x.id, (double) (p.fx.*x.f)), 0.0f, 1.0f);
    }
    for (size_t i = 0; i < kChannels && i < ch->a.size(); ++i) p.ch[i] = patchFromJson (ch->a[i]);
    p.pats.clear();
    for (auto& q : pats->a)
    {
        if (p.pats.size() >= 99) break;
        Pattern t; t.name = q.str ("name", "Secuencia").substr (0, 24); t.bars = clampTo (q.num ("bars", 4), 1, 64);
        if (auto* notes = q.get ("notes"))
            for (auto& [k, l] : notes->o)
            {
                const int c = std::atoi (k.c_str()) - 1; if (c < 0 || c >= kChannels) continue;
                for (auto& r : l.a) if (r.a.size() >= 4 && r.a[0].n >= 0 && r.a[0].n < t.length() && t.notes[(size_t) c].size() < 20000)
                    t.notes[(size_t) c].push_back ({ (int) r.a[0].n, clampTo (r.a[1].n, 1, 64 * kTicksBar), clampTo (r.a[2].n, 0, 127), clampTo (r.a[3].n, 1, 127) });
            }
        p.pats.push_back (std::move (t));
    }
    if (auto* s = j.get ("song")) for (auto& r : s->a) if (r.a.size() >= 2 && p.song.size() < 200) p.song.push_back ({ clampTo (r.a[0].n, 0, (int) p.pats.size() - 1), clampTo (r.a[1].n, 1, 99) });
    out = std::move (p); return true;
}
}
