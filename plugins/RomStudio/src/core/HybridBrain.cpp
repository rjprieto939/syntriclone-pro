#include "HybridBrain.h"
#include "../../../ASR10Studio/Source/core/PanelDriver.h"
#include "../../../common/Resample.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>

namespace hybrid
{
namespace
{
using namespace asr10; using Clock = std::chrono::steady_clock;
// una voz de la ASR a su volumen de serie entra en el chip a 0xdef0 (-12,3 dB); un pad de la HYBRID a su nivel de serie llega con 0,7
constexpr float kLevel = 32768 * 0.2417f / 0.7f;
enum Button { Fx = 0x07, Up = 0x0a, Down = 0x0b, Left = 0x10, Right = 0x11, Edit = 0x05, Effects = 0x09 };
struct Desk      // el panel, a ritmo de la maquina
{
    Asr10Machine& m; PanelDriver d; explicit Desk (Asr10Machine& q) : m (q), d { q, {} } {} std::string screen() const { return d.screen(); } void run (double ms) { d.runMs (ms); } void tap (int b, double hold = 40, double after = 90) { m.kpc.button (b, true); run (hold); m.kpc.button (b, false); run (after); }
};
std::shared_ptr<const AsrFiles> theFiles;
// la maquina arrancada, con un instrumento minimo en la pista 1 (sin instrumento, el sistema no atiende a la rueda ni a la presion)
std::shared_ptr<const std::vector<uint8_t>> started()
{
    static std::mutex lock; static std::shared_ptr<const std::vector<uint8_t>> ready; const std::lock_guard<std::mutex> g (lock); if (ready != nullptr) return ready; const auto f = theFiles; if (f == nullptr) return {};
    auto mp = std::make_unique<Asr10Machine>(); auto& m = *mp; std::string err; if (! m.loadRoms (f->hi, f->lo, err)) return {}; m.reset(); if (f->recall) { auto b = f->recall(); if (! b.empty() && m.loadState (b)) { Desk k (m); k.run (50); if (! k.screen().empty()) return ready = std::make_shared<const std::vector<uint8_t>> (std::move (b)); } m.reset(); }
    Desk k (m); if (! k.d.boot (f->os, err)) return {}; k.run (500); const auto plain = m.saveState();
    DiskBuilder::Sound x; x.rate = 29761; for (int i = 0; i < 6000; ++i) x.mono.push_back (i < 300 ? 0.0f : 0.3f * std::sin ((float) i * 0.1f)); x.mono.insert (x.mono.end(), 1500, 0.0f); const auto has = [&k] (const char* s) { return k.screen().find (s) != std::string::npos; };
    k.tap (0x21, 80, 300); k.tap (0x20, 120, 400); k.tap (0x02, 120, 700); for (int i = 0; i < 4 && ! has ("WAIT"); ++i) k.tap (0x23, 120, 700); k.run (200); k.d.feed = &x; for (int i = 0; i < 400 && ! k.d.feedDone; ++i) k.run (10); k.tap (0x23, 100, 300); k.d.feed = nullptr; const bool made = k.d.waitFor ({ "ROOT" }, 8000); if (made) { k.tap (0x23, 120, 700); k.tap (0x21, 80, 500); k.tap (0x02, 80, 300); }
    auto b = made ? m.saveState() : plain; if (f->keep) f->keep (b); return ready = std::make_shared<const std::vector<uint8_t>> (std::move (b));
}
// los numeros de una pagina: "DETUNE RATE=26 AMT=9", "POSITN BAL=+99 +19 +0", "<ENV LEV> 0  82 74 0"
std::vector<int> numbers (const std::string& s)
{
    std::vector<int> v; const auto eq = s.find ('='); const bool many = std::count (s.begin(), s.end(), '=') >= 2; size_t i = eq != std::string::npos ? eq : s.find ('>'); if (i == std::string::npos) return v;
    const auto digit = [&s] (size_t k) { return k < s.size() && s[k] >= '0' && s[k] <= '9'; }; const auto part = [&s, &digit] (size_t k) { return digit (k) || (k < s.size() && (s[k] == '.' || (s[k] >= 'A' && s[k] <= 'Z'))); };
    while (i < s.size()) { if (many) { i = s.find ('=', i); if (i == std::string::npos) break; ++i; while (i < s.size() && s[i] == ' ') ++i; } else ++i; size_t k = i; if (k < s.size() && (s[k] == '+' || s[k] == '-')) ++k; if (digit (k) && (i == 0 || ! part (i - 1))) { size_t e = k; while (digit (e)) ++e; if (! part (e)) v.push_back (std::atoi (s.substr (s[i] == '+' ? i + 1 : i, e - i).c_str())); i = e - 1; if (many) i = e; } } return v;
}
std::string clean (const std::string& s) { std::string o; for (char c : s) if (c != ' ' || (! o.empty() && o.back() != ' ')) o += c; while (! o.empty() && o.back() == ' ') o.pop_back(); return o; }
std::vector<std::string> split (const std::string& u) { std::vector<std::string> v; size_t a = 1; while (a <= u.size()) { const auto b = u.find ('|', a); v.push_back (u.substr (a, b == std::string::npos ? b : b - a)); if (b == std::string::npos) break; a = b + 1; } return v; }

class Brain final : public FxChip
{
public:
    Brain() { down.prepare (44100, 29762, 0.97, 16); up.prepare (29762, 44100, 0.97, 16); worker = std::thread ([this] { work(); }); }
    ~Brain() override { { const std::lock_guard<std::mutex> g (lock); quit = true; } wake.notify_all(); worker.join(); }
    void want (const FxAlgo& a, int variation, const std::vector<int>& v) override { { const std::lock_guard<std::mutex> g (lock); if (wish.algo != &a || wish.variation != variation) { ++wish.load; ready = false; } wish.algo = &a; wish.variation = variation; wish.values = v; ++wish.serial; settled = false; bool any = false; for (size_t i = 0; i < a.params.size() && i < v.size(); ++i) any = any || (v[i] > 0 && std::strstr (a.params[i].unit, "WHEEL") != nullptr); listens = any; if (any) moved = true; } wake.notify_all(); }
    void controls (float w, float p, float b) override { if (std::abs (w - wheel.load()) > 0.003f || std::abs (p - press.load()) > 0.003f || std::abs (b - bend.load()) > 0.003f) { wheel = w; press = p; bend = b; if (listens.load()) moved = true; } }
    void midi (int s, int a, int b) override { if (! listens.load()) return; const auto h = midiHead.load (std::memory_order_relaxed); if (h - midiTail.load (std::memory_order_acquire) >= 256) return; midiRing[h & 255] = { (uint8_t) s, (uint8_t) a, (uint8_t) b }; midiHead.store (h + 1, std::memory_order_release); moved = true; }      // el hilo de la maquina mira cada 10 ms
    bool wait (double s) override { std::unique_lock<std::mutex> g (lock); return done.wait_for (g, std::chrono::duration<double> (s), [this] { return settled || failed; }) && ! failed; }
    int late() const override { return kAsrLate; }
    void clear() override { wipe = true; }
    bool process (const float* bus, float* out) override
    {
        if (fresh.load (std::memory_order_acquire) && swap.try_lock()) { chip.program (*program); chip.memory (memory); same = nextSame; has = true; restart(); drained = head.load (std::memory_order_acquire) >= from ? from : tail.load (std::memory_order_relaxed); tail.store (drained, std::memory_order_release); fresh = false; swap.unlock(); ready = true; }
        if (! has || ! ready.load (std::memory_order_relaxed)) return false; if (wipe.exchange (false)) { chip.wipe(); restart(); }
        for (auto t = tail.load (std::memory_order_relaxed), h = head.load (std::memory_order_acquire); t != h; ++t) { chip.host_w (ring[t & (kRing - 1)].at, ring[t & (kRing - 1)].value); tail.store (t + 1, std::memory_order_release); }
        auto& f = fifo[(size_t) (in & 15)]; std::copy (bus, bus + 6, f.begin()); ++in; if (have < 15) ++have; float y[2]; if (same) frame (y); else up.next (y, [this] (float* c) { frame (c); });
        const int by = same ? kAsrLate - kOwn44 : kAsrLate - kOwn30; auto* l = &line[(size_t) lineAt * 2]; out[0] = l[0]; out[1] = l[1]; l[0] = y[0]; l[1] = y[1]; lineAt = (lineAt + 1) % by; return true;
    }
private:
    static constexpr int kOwn30 = 54, kOwn44 = 4;      // medido con un impulso (HybridTests)
    void restart() { for (auto& f : fifo) f.fill (0); have = 4; in = 4; line.fill (0); lineAt = 0; down.reset(); up.reset(); }
    void frame (float* o)
    {
        float x[6]; const auto pull = [this] (float* c) { if (have > 0) { const auto& f = fifo[(size_t) ((in - have) & 15)]; std::copy (f.begin(), f.end(), c); --have; } else std::fill (c, c + 6, 0.0f); }; if (same) pull (x); else down.next (x, pull);
        static constexpr int port[6] = { 0, 1, 4, 5, 6, 7 }; for (int i = 0; i < 6; ++i) chip.ser_w (port[i], (int16_t) std::clamp ((int) std::lround (x[i] * kLevel), -32768, 32767)); chip.startFrame(); chip.finishFrame(); o[0] = (float) chip.ser_r (2) / kLevel; o[1] = (float) chip.ser_r (3) / kLevel;
    }
    //--- el hilo de la maquina
    struct Wish { const FxAlgo* algo = nullptr; int variation = 0, load = 0, serial = 0; std::vector<int> values; };
    void work()
    {
        const auto state = started(); if (state != nullptr) { box = std::make_unique<Asr10Machine>(); std::string e; const auto f = theFiles; if (! box->loadRoms (f->hi, f->lo, e)) box.reset(); else box->reset(); } if (box == nullptr) { const std::lock_guard<std::mutex> g (lock); failed = true; done.notify_all(); return; }
        box->onDeviceAccess = [this] (uint32_t a, bool w, uint8_t v) { host (a, w, v); }; Desk k (*box); int loaded = 0, seen = 0; Wish w; auto quiet = Clock::now(); auto next = Clock::now(); float w0 = -1, p0 = -1, b0 = 0;
        for (;;)
        {
            { std::unique_lock<std::mutex> g (lock); if (quit) return; const bool busy = Clock::now() < quiet; if (wish.serial == seen && ! moved.load()) { if (busy) wake.wait_until (g, next); else wake.wait_for (g, std::chrono::milliseconds (10)); } if (quit) return; if (wish.serial != seen) { w = wish; seen = wish.serial; } else if (! moved.load() && ! busy) continue; }
            if (w.algo == nullptr) { moved = false; continue; }
            if (w.load != loaded) { load (k, *w.algo, w.variation, *state); loaded = w.load; cur = w.algo->values[(size_t) std::clamp (w.variation, 0, (int) w.algo->values.size() - 1)]; w0 = p0 = -1; b0 = 0; moved = true; }
            bool again = false; for (size_t i = 0; i < w.algo->params.size() && i < w.values.size() && ! again; ++i) if (w.values[i] != cur[i]) { turn (k, *w.algo, (int) i, w.values); cur[i] = w.values[i]; if (std::strncmp (w.algo->params[i].name, "DST", 3) == 0) for (size_t q = i + 1; q < cur.size() && q < i + 3; ++q) cur[q] = -1; const std::lock_guard<std::mutex> g (lock); again = quit || wish.serial != seen; } if (again) continue;
            if (moved.exchange (false)) { const bool rotor = rotorFast (w); const float a = rotor ? 1.0f : wheel.load(), p = press.load(), b = bend.load(); const auto send = [this] (uint8_t x, uint8_t y, uint8_t z) { const uint8_t q[3] = { x, y, z }; box->midiIn (q, 3); }; if (a != w0) { send (0xb0, 1, (uint8_t) std::lround (a * 127)); w0 = a; } if (p != p0) { const uint8_t q[2] = { 0xd0, (uint8_t) std::lround (p * 127) }; box->midiIn (q, 2); p0 = p; } if (b != b0) { const int z = std::clamp ((int) std::lround (b * 8191) + 8192, 0, 16383); send (0xe0, (uint8_t) (z & 127), (uint8_t) (z >> 7)); b0 = b; } for (auto t = midiTail.load (std::memory_order_relaxed); t != midiHead.load (std::memory_order_acquire); ++t) { const auto x = midiRing[t & 255]; midiTail.store (t + 1, std::memory_order_release); const bool two = (x[0] & 0xe0) == 0xc0; box->midiIn (x.data(), two ? 2 : 3); } quiet = Clock::now() + std::chrono::seconds (4); k.run (10); }
            if (shown != w.load) { publish(); shown = w.load; }
            { const std::lock_guard<std::mutex> g (lock); if (wish.serial == seen) { settled = true; done.notify_all(); } }
            // despues de un cambio la maquina sigue andando a su hora: el rotor acelera con su inercia y los valores se mueven como en ella
            if (Clock::now() < quiet) { next = std::max (next, Clock::now() - std::chrono::milliseconds (40)) + std::chrono::milliseconds (6); k.run (6); }
        }
    }
    bool rotorFast (const Wish& w) const { if (w.algo->rom != 9) return false; for (size_t i = 0; i < w.algo->params.size(); ++i) if (std::strcmp (w.algo->params[i].name, "FAST-SLOW") == 0) return i < w.values.size() && w.values[i] == 1; return false; }
    void load (Desk& k, const FxAlgo& a, int variation, const std::vector<uint8_t>& state)
    {
        loading = true; auto s = state; box->loadState (s); k.tap (Fx, 80, 400); for (int i = 0; i <= a.rom; ++i) k.tap (Up, 40, 160); k.run (1500); k.tap (Edit, 80, 300); k.tap (Effects, 80, 400); page = -1; count = (int) a.params.size(); for (int i = 0; i < variation; ++i) k.tap (Up, 60, 700); k.run (300); loading = false;
    }
    void publish() { { const std::lock_guard<std::mutex> g (swap); *program = box->esp.program(); memory = box->esp.memory(); nextSame = box->otto.sampleRate() > 35000; from = head.load (std::memory_order_relaxed); } fresh.store (true, std::memory_order_release); }
    void go (Desk& k, int to) { const int n = count + 1, a = (to - page + n) % n; if (a <= n - a) for (int i = 0; i < a; ++i) k.tap (Right, 40, 90); else for (int i = 0; i < n - a; ++i) k.tap (Left, 40, 90); page = to; k.run (40); }
    void turn (Desk& k, const FxAlgo& a, int i, const std::vector<int>& values)
    {
        int v = values[(size_t) i]; auto p = a.params[(size_t) i]; go (k, i); const bool aim = fxAim (a, i, values) >= 0; if (const int to = fxAim (a, i, values); to >= 0) { p = a.params[(size_t) to]; p.field = 0; v = p.lo + (int) std::lround ((double) v * (p.hi - p.lo) / 1000); } const std::string u = p.unit; const bool list = ! u.empty() && u[0] == '='; std::vector<std::string> names; if (list) names = split (u);
        const auto slide = [&] (double x) { const int at = (int) std::clamp (x * 65535, 400.0, 65100.0); if (std::abs (at - (int) box->analog[5]) < 4000) { box->analog[5] = (uint16_t) (at > 32768 ? at - 12000 : at + 12000); k.run (90); } box->analog[5] = (uint16_t) at;      // si el mando no se mueve, el sistema no lo lee
            auto s = k.screen(); k.run (90); for (int n = 0; n < 8; ++n) { k.run (40); const auto z = k.screen(); if (z == s && n > 1) break; s = z; } };
        // OFF va primero en nuestras listas y ultimo en las suyas
        const auto bare = [aim] (std::string s) { if (! aim) return s; s.erase (std::remove (s.begin(), s.end(), ' '), s.end()); if (s.size() > 2 && s.compare (s.size() - 2, 2, "/1") == 0) s.resize (s.size() - 2); if (s.size() > 2 && s.compare (0, 2, "1/") == 0) s.erase (0, 2); return s; };      // en MIN y MAX una razon 1/4 se lee solo 4
        const auto rank = [&names, &bare] (const std::string& t) { for (size_t n = 0; n < names.size(); ++n) if (bare (names[n]) == bare (t)) return (int) n; return -1; }; const bool source = list && rank ("WHEEL") >= 0; const auto order = [&] (int n) { if (! source) return n; const int w = rank ("WHEEL"); return n < w ? (int) names.size() : n - w; };
        const auto read = [&] () -> int { const auto s = k.screen(); if (! list) { const auto x = numbers (s); return p.field < (int) x.size() ? x[(size_t) p.field] : -99999; } auto t = clean (s.substr (std::min (s.size(), s.find ('=') + 1))); if (source) t = t.substr (0, t.find (' ')); if (t == "OUT-OF-PHASE") t = "OPUESTOS"; else if (t == "IN-PHASE") t = "A LA PAR"; else if (t == "LONG/SMOOTHER") t = "SUAVE"; else if (t == "SHORT/COARSER") t = "RAPIDA"; if (source && t == "OFF") return (int) names.size(); const int n = rank (t); return n < 0 ? -99999 : order (n); };
        const int want = list ? (source && v < rank ("WHEEL") ? (v == 1 ? 0 : (int) names.size()) : order (v)) : v; const int lo = list ? 0 : p.lo, hi = list ? (source ? (int) names.size() : (int) names.size() - 1) : p.hi;
        for (int attempt = 0, now = read(); attempt < 3 && now != want; ++attempt)
        {
            if (std::abs (now - want) > 10 && hi > lo)      // el mando no es lineal en las frecuencias ni en los tiempos largos: se busca
        { double x0 = 0, x1 = 1, x = (double) (want - lo) / (hi - lo); int v0 = lo, v1 = hi; for (int n = 0; n < 14; ++n) { slide (x); now = read(); if (std::abs (now - want) <= 8) break; if (now < want) { x0 = x; v0 = now; } else { x1 = x; v1 = now; } if (x1 - x0 < 0.0012 || v1 <= v0) break; x = x0 + (x1 - x0) * (n % 3 == 2 ? 0.5 : std::clamp ((double) (want - v0) / (v1 - v0), 0.05, 0.95)); } }
        for (int n = 0, stuck = 0; n < 150 && now != want && stuck < 3; ++n) { const int b = now < want ? Up : Down; k.tap (b, 35, 60); int z = read(); if (z == now) { k.run (60); z = read(); } if (z == now) { ++stuck; continue; } stuck = 0; if ((now < want) != (z < want) && z != want) { if (std::abs (z - want) > std::abs (now - want)) k.tap (b == Up ? Down : Up, 35, 60); return; } now = z; }      // hay paginas que van a saltos: se queda en lo mas cercano
            k.run (60); now = read();
        }
    }
    // lo que el sistema escribe en el chip, tal cual y en su orden
    void host (uint32_t a, bool w, uint8_t v)
    {
        if (! w || a < 0xFC3001 || a > 0xFC31FF || ! (a & 1) || loading) return; const auto h = head.load (std::memory_order_relaxed); if (h - tail.load (std::memory_order_acquire) >= kRing) return; ring[h & (kRing - 1)] = { (uint8_t) ((a - 0xFC3001) >> 1), v }; head.store (h + 1, std::memory_order_release);
    }
    std::thread worker; std::mutex lock; std::condition_variable wake, done; bool quit = false, settled = false, failed = false; Wish wish; std::atomic<float> wheel { 0 }, press { 0 }, bend { 0 }; std::array<std::array<uint8_t, 3>, 256> midiRing {}; std::atomic<uint32_t> midiHead { 0 }, midiTail { 0 }; std::atomic<bool> listens { false }, moved { false }, ready { false }, wipe { false }, fresh { false };
    std::unique_ptr<Asr10Machine> box; std::vector<int> cur; int page = -1, count = 0, shown = 0; bool loading = false;
    std::mutex swap; std::vector<int16_t> memory; std::unique_ptr<Es5510::Program> program = std::make_unique<Es5510::Program>(); bool nextSame = false; uint32_t from = 0, drained = 0;
    static constexpr uint32_t kRing = 65536; struct Put { uint8_t at, value; }; std::vector<Put> ring = std::vector<Put> (kRing); std::atomic<uint32_t> head { 0 }, tail { 0 };
    Es5510 chip; bool has = false, same = false; xstudio::Resample<6> down; xstudio::Resample<2> up; std::array<std::array<float, 6>, 16> fifo {}; int in = 0, have = 0; std::array<float, 2 * kAsrLate> line {}; int lineAt = 0;
};
}
bool useAsr (AsrFiles f) { if (f.hi.empty() || f.lo.empty() || f.os.empty()) return false; theFiles = std::make_shared<const AsrFiles> (std::move (f)); fxChips() = [] { return std::unique_ptr<FxChip> (new Brain()); }; return true; }
}
