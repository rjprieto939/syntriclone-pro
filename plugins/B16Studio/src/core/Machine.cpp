#include "core/Machine.h"

namespace b16
{
static constexpr double kTwoPi = 6.283185307179586, kFast = 19.5, kMid = 6.25, kLow = 1.56;      // 0,8 / 2,5 / 10 ms por pulso
Machine::Machine (std::shared_ptr<Tape> t) : tape (std::move (t)) { for (size_t i = 0; i < kTracks; ++i) plays[i].seed = 1234567u * (unsigned) (i + 1); for (auto& m : meters) m = -60; }
void Machine::prepare (double rate, int block)
{
    sr = rate; tape->setRate (rate); base = (int) std::lround (rate * 0.005); size_t size = 1; while (size < (size_t) (base * 2 + block + 8)) size *= 2; mask = (int) size - 1; linePos = 0;
    for (size_t t = 0; t < kTracks; ++t) { recs[t].nr.prepare (rate); recs[t].reset(); plays[t].nr.prepare (rate); plays[t].reset(); flux[t].assign ((size_t) block, 0); line[t].assign (size, 0); dry[t].assign (size, 0); vu[t] = 0; }
    at.assign ((size_t) block, 0); delays.assign ((size_t) block, 0); zeros.assign ((size_t) block, 0); dirty = true;
}
void Machine::set (const Controls& n)
{
    const auto &a = n.tape, &b = c.tape; dirty = dirty || a.drive != b.drive || a.saturation != b.saturation || a.wow != b.wow || a.flutter != b.flutter || a.wear != b.wear || a.hiss != b.hiss || a.nr != b.nr || a.calibrate != b.calibrate || a.formula != b.formula || a.slow != b.slow || a.bias != b.bias;
    c = n; if (dirty) { sh.set (sr, c.tape); dirty = false; } for (size_t t = 0; t < kTracks; ++t) armedNow[t] = c.track[t].armed;
}
void Machine::host (bool playing, double seconds)
{
    if (! c.follow) { hosted = false; return; }
    const double p = seconds * tape->rate(); if (playing) { if (! hosted || std::abs (p - pos) > 64) pos = p; vel = 1; now = next = Mode::play; } else if (hosted) { now = next = Mode::stop; vel = 0; rec = false; pos = p; } hosted = playing;
}
void Machine::obey (const Command& k)
{
    target = k.kind == Command::zero || k.kind == Command::locate ? target : -1;
    switch (k.kind)
    {
        case Command::stop: next = Mode::stop; rec = standby = playAfter = false; break;
        case Command::play: if (now == Mode::play && next == Mode::play) { rec = false; } next = Mode::play; if (standby) { rec = true; standby = false; } break;
        case Command::forward: next = Mode::forward; rec = standby = false; break;
        case Command::rewind: next = Mode::rewind; rec = standby = false; break;
        case Command::pause: next = next == Mode::pause ? Mode::play : Mode::pause; break;
        case Command::record: if (next == Mode::play || next == Mode::pause) rec = ! rec; else standby = ! standby; break;      // entrar y salir al vuelo
        case Command::zero: case Command::locate: target = k.kind == Command::zero ? zeroAt.load() : k.value; playAfter = k.kind == Command::locate && next == Mode::play; rec = standby = false; next = target * tape->rate() < pos ? Mode::rewind : Mode::forward; break;
        case Command::resetCounter: zeroAt = pos / tape->rate(); break;
        default: break;
    }
}
// velocidad de la cinta en este bloque: aceleracion y freno de los carretes
void Machine::motor (int n)
{
    const double dt = n / sr, tr = tape->rate(), len = (double) tape->length(); if (hosted) return;
    if (now != next)
    {
        // para enganchar el capstan los carretes tienen que haber frenado
        const bool fast = now == Mode::forward || now == Mode::rewind; if (! fast || std::abs (vel) < 0.25 || next == Mode::forward || next == Mode::rewind) now = next;
    }
    double want = 0; const double pitch = (c.tape.pitchOn ? 1 + c.tape.pitch : 1) * (c.tape.slow ? 0.5 : 1); double tau = 0.05;
    if (now == next && now == Mode::play) { want = pitch; tau = 0.09; }
    else if (now == next && (now == Mode::forward || now == Mode::rewind))
    {
        double v = kFast; if (target >= 0) { const double left = std::abs (pos / tr - target); v = left < 10 ? kLow + (kMid - kLow) * left / 10 : left < 60 ? kMid + (kFast - kMid) * (left - 10) / 50 : kFast; if (left < 0.5) v = std::max (0.12, left * 2 * kLow); }
        want = now == Mode::forward ? v : -v; tau = 0.45;
    }
    else tau = now == Mode::play || now == Mode::pause ? 0.05 : 0.22;
    vel += (want - vel) * (1 - std::exp (-dt / tau)); vel += std::clamp (want - vel, -0.8 * dt, 0.8 * dt); if (std::abs (vel - want) < 1e-4) vel = want;
    if (target >= 0 && now == next && std::abs (pos / tr - target) < 0.02 + std::abs (vel) * dt) { pos = target * tr; target = -1; vel = 0; next = playAfter || c.autoPlay ? Mode::play : Mode::stop; now = next; playAfter = false; }
    if (pos <= 0 && vel < 0) { pos = 0; vel = 0; next = now = target < 0 && c.autoPlay ? Mode::play : Mode::stop; target = -1; } if (pos >= len && vel > 0) { pos = len; vel = 0; next = now = Mode::stop; rec = false; }
}
void Machine::startAt (double s, bool record) { qr = qw.load(); pos = std::clamp (s, 0.0, kReelSeconds) * tape->rate(); target = -1; now = next = Mode::play; vel = (c.tape.pitchOn ? 1 + c.tape.pitch : 1) * (c.tape.slow ? 0.5 : 1); rec = record; standby = playAfter = false; if (record) for (size_t t = 0; t < kTracks; ++t) if (c.track[t].armed) { punch[t] = 1; recs[t].reset(); } }
void Machine::jump (double s) { pos = std::clamp (s, 0.0, kReelSeconds) * tape->rate(); shownPos = s; }
void Machine::feed() { const double r = tape->rate(); const auto p = (int64_t) (seconds() * r); for (int t = 0; t < kTracks; ++t) if (armedNow[(size_t) t].load()) tape->reserve (t, p - (int64_t) r, p + (int64_t) (r * 6)); }

static float cubic (float a, float b, float d, float e, float f) { const float c1 = 0.5f * (d - a), c2 = a - 2.5f * b + 2 * d - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - d); return ((c3 * f + c2) * f + c1) * f + b; }

// pinchado sin chasquidos: lo nuevo entra (y sale) en 6 ms sobre lo que habia; el borrado deja 70 dB
void Machine::capture (size_t t, const float* f, bool punching, int n, double shift)
{
    const float ramp = (float) (1 / (0.006 * sr)), before = lastFlux[t]; const auto off = (int64_t) std::lround (shift);
    for (int i = 0; i < n; ++i)
    {
        punch[t] = std::clamp (punch[t] + (punching ? ramp : -ramp), 0.0f, 1.0f); const float g = punch[t], prev = i > 0 ? f[i - 1] : before; const double p1 = at[(size_t) i], p0 = p1 - step; if (g <= 0) continue;
        if (whole) { const auto k = (int64_t) p1 - off; const float old = tape->at ((int) t, k); tape->put ((int) t, k, f[i] * g + old * (1 - g + 0.0003f * g)); }
        else for (auto k = (int64_t) std::floor (p0) + 1; k <= (int64_t) std::floor (p1); ++k) { const float x = prev + (f[i] - prev) * (float) ((k - p0) / std::max (1e-9, p1 - p0)), old = tape->at ((int) t, k - off); tape->put ((int) t, k - off, x * g + old * (1 - g + 0.0003f * g)); }
    }
    lastFlux[t] = f[n - 1];
}
void Machine::record (const float* const* in, int n, double late)
{
    const float fall = (float) std::exp (-n / (sr * 0.65)); for (size_t t = 0; t < kTracks; ++t)
    {
        const bool armed = c.track[t].armed, punching = writing && armed; if (! armed && punch[t] <= 0) { lastFlux[t] = 0; continue; } const float* src = in[t] != nullptr ? in[t] : zeros.data();
        if (armed) { float top = 0; for (int i = 0; i < n; ++i) top = std::max (top, std::abs (src[i])); vu[t] = std::max (top * sh.in, vu[t] * fall); meters[t] = 20 * std::log10 (std::max (1e-3f, vu[t] / kVu)); }
        if (punching || punch[t] > 0) { recs[t].run (src, flux[t].data(), n, sh); capture (t, flux[t].data(), punching, n, (base + late) * step); } else lastFlux[t] = 0;
    }
}
void Machine::process (const float* const* in, float* const* out, int n)
{
    while (qr != qw.load()) obey (q[qr++ % q.size()]); motor (n);
    const double ratio = tape->rate() / sr, inc = vel * ratio; const bool roll = now == Mode::play && vel > 0.02, lifted = ! roll, listen = c.cue && lifted && std::abs (vel) > 0.05; writing = rec && roll && inc > 0.05; step = inc; const size_t N = (size_t) n;
    for (size_t i = 0; i < N; ++i) { at[i] = pos; pos += inc; }
    whole = std::abs (inc - 1) < 1e-9; if (whole) { const double f = pos - std::floor (pos); if (f != 0) { for (auto& p : at) p -= f; pos -= f; } }
    std::array<bool, kTracks> on {}, live {};
    for (size_t t = 0; t < kTracks; ++t)
    {
        const bool punching = writing && c.track[t].armed; if (c.desk) { live[t] = punching; on[t] = ! punching && tape->has ((int) t) && (roll || listen); liveNow[t] = c.track[t].armed; if (punching) { auto& z = flux[t]; std::fill (z.begin(), z.begin() + n, 0.0f); auto& d0 = dry[t]; for (size_t i = 0; i < N; ++i) d0[((size_t) linePos + i) & (size_t) mask] = 0; continue; } }
        else live[t] = punching || (c.input && in[t] != nullptr && (c.monitorAll || c.track[t].armed)); if (! c.desk) on[t] = live[t] || punch[t] > 0 || (tape->has ((int) t) && (roll || listen)); if (! c.desk) liveNow[t] = live[t];
        const float* src = in[t] != nullptr ? in[t] : zeros.data(); auto& d = dry[t]; for (size_t i = 0; i < N; ++i) { d[((size_t) linePos + i) & (size_t) mask] = src[i]; }
        auto& f = flux[t]; if (! on[t]) { std::fill (f.begin(), f.begin() + n, 0.0f); continue; }
        const bool fading = ! c.desk && (punch[t] > 0 || (punching && punch[t] < 1)); const float began = punch[t]; if (! c.desk && (live[t] || punch[t] > 0)) recs[t].run (src, f.data(), n, sh);
        if (! c.desk && (punching || punch[t] > 0)) capture (t, f.data(), punching, n, 0);
        else if (! c.desk) lastFlux[t] = 0;
        if (! live[t] || (fading && began < 1 && tape->has ((int) t)))      // durante el pinchado se oye lo que va quedando en la cinta
        {
            const float level = listen ? 0.18f : (float) std::min (1.0, vel * vel * 4);
            if (whole) for (size_t i = 0; i < N; ++i) f[i] = tape->at ((int) t, (int64_t) at[i]);
            else for (size_t i = 0; i < N; ++i) { const double p = at[i]; const auto k = (int64_t) std::floor (p); f[i] = level * cubic (tape->at ((int) t, k - 1), tape->at ((int) t, k), tape->at ((int) t, k + 1), tape->at ((int) t, k + 2), (float) (p - (double) k)); }
            if (roll && tape->has ((int) t)) { const double turn = tape->rate() * (0.75 + 0.9 * std::sqrt (1 - std::min (1.0, pos / (double) tape->length()))); for (size_t i = 0; i < N; ++i) { const auto k = (int64_t) at[i]; f[i] += sh.print * (0.7f * tape->at ((int) t, k + (int64_t) turn) + tape->at ((int) t, k - (int64_t) turn)); } }      // eco magnetico de la vuelta de al lado
        }
    }
    // fluctuacion: la misma para las 16, es un solo capstan
    const float wd = 0.0168f * std::pow (c.tape.wow, 1.75f) * (1 + c.tape.wear * 0.6f), fd = 0.0168f * std::pow (c.tape.flutter, 1.75f) * (1 + c.tape.wear * 0.6f); const bool steady = wd + fd < 1e-7f;
    for (size_t i = 0; i < N; ++i)
    {
        if (steady) { delays[i] = (float) base; continue; }
        seed = seed * 1664525u + 1013904223u; const float r = (float) (int) seed * 4.6566e-10f; drift += (r - drift) * 0.00004f; scrape += (r - scrape) * 0.012f;
        wowPh += 0.72 / sr; flPh += 8.6 / sr; capPh += 27.0 / sr; wowPh -= std::floor (wowPh); flPh -= std::floor (flPh); capPh -= std::floor (capPh);
        const double s = wd * (std::sin (kTwoPi * wowPh) / (kTwoPi * 0.72) + drift * 0.9) + fd * (0.7 * std::sin (kTwoPi * flPh) / (kTwoPi * 8.6) + 0.4 * std::sin (kTwoPi * capPh) / (kTwoPi * 27) + 0.0012 * scrape); delays[i] = (float) std::clamp ((double) base + s * sr, 2.0, 2.0 * base);
    }
    const size_t M = (size_t) mask;
    const float trim = db (c.tape.trim), wet = c.tape.mix, fall = (float) std::exp (-n / (sr * 0.65));
    for (size_t t = 0; t < kTracks; ++t)
    {
        const bool near = (t > 0 && on[t - 1]) || (t < kTracks - 1 && on[t + 1]); auto& L = line[t]; float* o = out[t]; const auto& own = flux[t]; const float* a = t > 0 && on[t - 1] ? flux[t - 1].data() : zeros.data(); const float* b = t < kTracks - 1 && on[t + 1] ? flux[t + 1].data() : zeros.data(); float xl = plays[t].xl;
        const bool sound = on[t]; for (size_t i = 0; i < N; ++i) { float x = own[i]; if (sound && near) { const float e = a[i] + b[i]; xl += (e - xl) * sh.xlK; x += sh.crossHi * e + sh.crossLo * xl; } L[((size_t) linePos + i) & M] = x; } plays[t].xl = xl;
        if (c.desk && c.track[t].armed) { for (size_t i = 0; i < N; ++i) L[((size_t) linePos + i) & M] = own[i]; if (! sound) { std::fill_n (o, n, 0.0f); continue; } }      // armada: su medidor lo lleva record()
        if (! sound && vu[t] < 1e-5f) { std::fill_n (o, n, 0.0f); vu[t] = 0; meters[t] = -60; continue; }
        for (size_t i = 0; i < N; ++i) { const float d = delays[i]; const auto w = (int) d; const float f = d - (float) w; const size_t k = (size_t) linePos + i + M + 1 - (size_t) w; o[i] = f == 0 ? L[k & M] : cubic (L[(k + 1) & M], L[k & M], L[(k - 1) & M], L[(k - 2) & M], f); }
        plays[t].run (o, n, sh, sound); float top = 0; for (size_t i = 0; i < N; ++i) top = std::max (top, std::abs (o[i])); vu[t] = std::max (top, vu[t] * fall); meters[t] = 20 * std::log10 (std::max (1e-3f, vu[t] / kVu));
        const auto& d = dry[t]; const bool blend = c.bypass || wet < 0.9999f; if (blend && live[t]) { const float w = c.bypass ? 0 : wet, q = c.bypass ? 1 : trim; for (size_t i = 0; i < N; ++i) o[i] = q * (o[i] * w + d[((size_t) linePos + i + M + 1 - (size_t) base) & M] * (1 - w)); } else for (size_t i = 0; i < N; ++i) o[i] *= trim;
    }
    linePos = (int) (((size_t) linePos + N) & M);
    shownPos = std::clamp (pos / tape->rate(), 0.0, kReelSeconds); shownSpeed = (float) vel; shownMode = (int) (next == Mode::pause ? Mode::pause : now); shownRec = rec || standby; shownReturn = target >= 0;
}
bool Machine::lay (Tape& tape, int t, const float* x, int64_t n, double seconds, const Shared& sh)
{
    const auto from = (int64_t) (seconds * tape.rate()); if (! tape.reserve (t, from, from + n)) return false; RecordPath r; r.nr.prepare (tape.rate()); r.reset(); float f[512];
    for (int64_t i = 0; i < n; i += 512) { const int m = (int) std::min<int64_t> (512, n - i); r.run (x + i, f, m, sh); for (int k = 0; k < m; ++k) if (! tape.put (t, from + i + k, f[k])) return true; } return true;
}
}
