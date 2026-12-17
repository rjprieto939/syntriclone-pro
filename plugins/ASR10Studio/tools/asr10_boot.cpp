#include <tuple>
#include <cmath>
#include <algorithm>
#include <vector>
// Arranque del ASR-10 sin interfaz (ingenieria inversa del mapa): asr10_boot <hi.bin> <lo.bin> [millones de ciclos]
#include "core/Asr10Machine.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
extern "C" {
#include "m68k.h"
}

static asr10::Asr10Machine* gM = nullptr;
static unsigned long long asr10_cycles() { return gM ? gM->totalCycles() : 0; }
static std::vector<uint8_t> slurp (const char* p)
{
    std::ifstream f (p, std::ios::binary);
    return { std::istreambuf_iterator<char> (f), {} };
}

int main (int argc, char** argv)
{
    if (argc < 3) { std::printf ("uso: asr10_boot hi.bin lo.bin [Mciclos] [disco.img]\n"); return 1; }
    asr10::Asr10Machine m;
    std::string err;
    if (! m.loadRoms (slurp (argv[1]), slurp (argv[2]), err)) { std::printf ("%s\n", err.c_str()); return 1; }
    m.imp.onSerialOut = [] (int ch, uint8_t b) { std::printf ("[SCC%d] %02x '%c'\n", ch + 1, b, b >= 32 && b < 127 ? b : '.'); };
    m.reset();
    gM = &m;
    if (getenv ("ESPOFF")) m.espEnabled = false;
    bool diskPending = argc > 4;
    static int traceLeft = 0;
    static uint32_t traceAt = getenv ("TRACEAT") ? (uint32_t) strtoul (getenv ("TRACEAT"), nullptr, 16) : 0;
    static int traceSkip = getenv ("TRACESKIP") ? atoi (getenv ("TRACESKIP")) : 0;
    if (traceAt)
        m.onInstruction = [] (uint32_t pc) {
            pc &= 0xFFFFFF;
            if (traceLeft == 0 && pc == traceAt) { if (traceSkip-- <= 0) traceLeft = 400; }
            if (traceLeft > 0) { --traceLeft; std::printf ("T %06x\n", pc); }
        };
    static std::map<uint32_t, int> devReads;
    if (getenv ("DEVREADS"))
        m.onDeviceAccess = [&m] (uint32_t a, bool w, uint8_t v) { if (m.totalCycles() > 300000000) devReads[a * 2 + (w ? 1 : 0)]++; (void) v; };
    if (getenv ("ESPLOG"))
        m.onDeviceAccess = [&m] (uint32_t a, bool w, uint8_t v) {
            static int n = 0;
            static unsigned long long from = getenv ("ESPFROM") ? strtoull (getenv ("ESPFROM"), nullptr, 10) * 1000000ull : 176000000ull;
            if ((a & 0xFFFE00) != 0xFC3000 || m.totalCycles() < from) return;
            if (n++ < 400000) std::printf ("ESP %s %02x %02x pc %06x c%llu\n", w ? "W" : "R", (unsigned) ((a - 0xFC3001) >> 1), v, m68k_get_reg (nullptr, M68K_REG_PPC) & 0xFFFFFF, (unsigned long long) m.totalCycles());
        };
    if (const char* sc = getenv ("SCSI"))   // SCSI=imagen:id[,imagen:id]
    {
        std::string spec = sc; size_t st = 0;
        while (st < spec.size())
        {
            size_t e = spec.find (',', st); if (e == std::string::npos) e = spec.size();
            std::string one = spec.substr (st, e - st); st = e + 1;
            const auto c = one.rfind (':'); std::string err;
            const int id = atoi (one.c_str() + c + 1);
            m.scsi.target[(size_t) id] = asr10::ScsiTarget::open (one.substr (0, c), asr10::ScsiTarget::Disk, err);
            std::printf ("SCSI ID %d: %s %s\n", id, one.substr (0, c).c_str(), err.c_str());
        }
    }
    if (getenv ("SCSICMD"))
        m.scsi.log = [&m] (const std::string& t) { std::printf ("SCSICMD %s  @%.3fM\n", t.c_str(), m.totalCycles() / 1e6); };
    if (getenv ("SCSILOG"))
        m.onDeviceAccess = [&m] (uint32_t a, bool w, uint8_t v) {
            if (a < 0xFC5000 || a >= 0xFC5800) return;
            static long n = 0; if (n++ < 3000000) std::printf ("SCSI %s %06x %02x pc %06x c %llu\n", w ? "W" : "R", a, v, m68k_get_reg (nullptr, M68K_REG_PPC) & 0xFFFFFF, (unsigned long long) m.totalCycles());
        };
    if (getenv ("DUARTLOG"))
        m.onDeviceAccess = [&m] (uint32_t a, bool w, uint8_t v) {
            static unsigned long long from = getenv ("DUARTFROM") ? strtoull (getenv ("DUARTFROM"), nullptr, 10) * 1000000ull : 0;
            if ((a & 0xFFFFE0) != 0xFC4800 || m.totalCycles() < from) return;
            const int reg = (int) ((a - 0xFC4801) >> 1);
            if (reg == 3 || reg == 11 || reg == 1 || reg == 9) return;   // datos y estado de los canales
            static int n = 0; if (n++ < 2000) std::printf ("DUART %s r%02d %02x pc %06x c %llu\n", w ? "W" : "R", reg, v, m68k_get_reg (nullptr, M68K_REG_PPC) & 0xFFFFFF, (unsigned long long) m.totalCycles());
        };
    if (getenv ("OTTOLOG"))
        m.onDeviceAccess = [&m] (uint32_t a, bool w, uint8_t v) {
            static uint8_t page = 0; static uint32_t latch = 0; static int n = 0;
            static unsigned long long from = getenv ("OTTOFROM") ? strtoull (getenv ("OTTOFROM"), nullptr, 10) * 1000000ull : 176000000ull;
            if (! w || (a & 0xFFFF00) != 0xFC2000 || m.totalCycles() < from) return;
            const int off = (int) ((a - 0xFC2001) >> 1);
            latch = (latch << 8) | v;
            if ((off & 3) != 3) return;
            const int reg = off >> 2;
            if (reg == 15) page = (uint8_t) latch;
            if (n++ < 3000 && (! getenv ("OTTOREG") || reg == atoi (getenv ("OTTOREG")))) std::printf ("OTTO pag %02x reg %2d = %08x\n", page, reg, latch);
        };
    if (getenv ("E0PC"))
        m.onDeviceAccess = [&m] (uint32_t a, bool w, uint8_t v) {
            static int n = 0;
            if (w && (a & 0xFFFFF0) == 0xFC4810 && m.totalCycles() > 170000000 && n++ < 40) std::printf ("DUART W %06x %02x pc %06x\n", a, v, m68k_get_reg (nullptr, M68K_REG_PPC) & 0xFFFFFF);
            if (false)
            {
                std::printf ("E0 escrito por:");
                for (int k = 40; k >= 1; --k) std::printf (" %06x", m.pcRing[(m.pcRingPos - (uint32_t) k) & 4095] & 0xFFFFFF);
                std::printf ("\n");
            }
        };
    if (getenv ("FDCLOG"))
        m.onDeviceAccess = [] (uint32_t a, bool w, uint8_t v) {
            static int n = 0;
            if ((n++ < 400 || getenv ("FDCALL")) && (w || (a & 2))) std::printf ("FDC %s %06x %02x c%llu\n", w ? "W" : "R", a, v, (unsigned long long) asr10_cycles());
        };
    static std::map<int, int> seen;
    if (const char* wa = getenv ("WATCH"))
    {
        m.watchAddr = (uint32_t) strtoul (wa, nullptr, 16);
        m.onWatch = [&m] (uint32_t a, uint8_t v) {
            static int n = 0;
            static int wv = getenv ("WATCHVAL") ? (int) strtoul (getenv ("WATCHVAL"), nullptr, 16) : -1;
            if (wv >= 0 && v != wv) return;
            if (n++ < 3000) std::printf ("WATCH %06x <- %02x  pc %06x ciclo %llu\n", a, v, m68k_get_reg (nullptr, M68K_REG_PPC) & 0xFFFFFF, (unsigned long long) m.totalCycles());
            if (wv >= 0 && n == 1) { uint32_t last = 0; for (int k = 4000; k >= 1; --k) { uint32_t p = m.pcRing[(m.pcRingPos - (uint32_t) k) & 4095] & 0xFFFFFF; if (p < last || p > last + 8) std::printf ("  ~%06x\n", p); last = p; } }
        };
    }
    if (getenv ("INTLOG"))
        m.onInterrupt = [&m] (int l, int v) {
            if (l == 6 && getenv ("ISRSTAT")) { static unsigned long long from = strtoull (getenv ("ISRSTAT"), nullptr, 10) * 1000000ull; static int hist[256]; static unsigned long long last = 0;
                if (m.totalCycles() >= from) { hist[m.duart.getIsr() & m.duart.getImr()]++; if (m.totalCycles() - last > 16000000ull) { last = m.totalCycles(); std::printf ("ISR6 @%lluM:", last / 1000000); for (int k = 0; k < 256; ++k) if (hist[k]) std::printf (" %02x:%d", k, hist[k]); std::printf ("\n"); } } }
            if (l == 6 && getenv ("INT6TIME")) { static int c6 = 0; if ((++c6 % 50) == 0) std::printf ("int6 #%d ciclo %llu\n", c6, (unsigned long long) m.totalCycles()); }
            if (seen[l * 256 + v]++ == 0) std::printf ("INT nivel %d vector %d (0x%02x) ciclo %llu GIMR %04x DUART imr %02x isr %02x acr %02x ivr %02x\n", l, v, v, (unsigned long long) m.totalCycles(),
                                                        m.imp.getGimr(), m.duart.getImr(), m.duart.getIsr(), m.duart.getAcr(), m.duart.vector());
        };
    if (const char* pt = getenv ("PCTRACE"))   // PCTRACE=desde:hasta (millones): PCs nuevos en orden de primera ejecucion
    {
        static unsigned long long a0 = (unsigned long long) (atof (pt) * 1e6), a1 = (unsigned long long) (atof (strchr (pt, ':') + 1) * 1e6);
        static std::vector<uint8_t> seenPc (1 << 24, 0);
        static auto prev = m.onInstruction;
        m.onInstruction = [&m] (uint32_t pc) {
            if (prev) prev (pc);
            const auto c = m.totalCycles();
            if (c < a0 || c > a1) return;
            pc &= 0xFFFFFF;
            if (! seenPc[pc]) { seenPc[pc] = 1; std::printf ("PCT %06x %llu\n", pc, (unsigned long long) c); }
        };
    }
    if (getenv ("IMPLOG")) m.imp.log = [] (const std::string& s) { std::printf ("IMP %s\n", s.c_str()); };
    m.kpc.onUnknownByte = [] (uint8_t b) { std::printf ("[KPC?] %02x\n", b); };
    static std::string kpcLog;
    if (getenv ("DMALOG"))
    {
        static auto orig = m.fdc.dmaTransfer;
        m.fdc.dmaTransfer = [&m] (uint8_t* d, int len, bool toMem) {
            std::printf ("DMA %s cmr %04x dapr %06x sapr %06x bcr %04x  C%d R%d  a %lluM\n", toMem ? "->mem" : "<-mem", m.imp.idma.cmr, m.imp.idma.dapr, m.imp.idma.sapr, m.imp.idma.bcr, 0, 0, (unsigned long long) (m.totalCycles() / 1000000));
            std::printf ("    datos %02x %02x %02x %02x ... %02x\n", d[0], d[1], d[2], d[3], d[511]);
            const bool rr = orig (d, len, toMem);
            std::printf ("    tras: dapr %06x bcr %04x  mem %02x %02x\n", m.imp.idma.dapr, m.imp.idma.bcr, m.dram[0x944], m.dram[0x945]);
            return rr;
        };
    }
    if (getenv ("LEDLOG")) m.kpc.onLight = [&m] (int i, int st) { std::printf ("   luz %2d (b%d #%2d) = %d  a %lluM\n", i, i / 16, i % 16, st, (unsigned long long) (m.totalCycles() / 1000000)); };
    if (getenv ("KPCLOG"))
        m.duart.onTransmit = [&m] (int ch, uint8_t b) {
            char t[8]; std::snprintf (t, sizeof t, "%02x ", b); kpcLog += t;
            if (b == 0xE0 && getenv ("KPCPC"))
            {
                std::printf ("E0 enviado; ultimas instrucciones:");
                for (int k = 60; k >= 1; --k) std::printf (" %06x", m.pcRing[(m.pcRingPos - (uint32_t) k) & 4095] & 0xFFFFFF);
                std::printf ("\n");
            }
            if (ch == 1) m.kpc.fromBoard (b);
            else std::printf ("MIDI %02x  c %llu\n", b, (unsigned long long) m.totalCycles());
        };
    if (const char* b = getenv ("BREAK"))
    {
        const uint32_t bp = (uint32_t) strtoul (b, nullptr, 16);
        static int hits = 0;
        static int skip = getenv ("BREAKSKIP") ? atoi (getenv ("BREAKSKIP")) : 0;
        m.onInstruction = [&m, bp] (uint32_t pc) {
            if (const char* anyA = getenv ("BREAKANYA"))   // para en cualquier pc si algun registro a0-a6 vale esto
            {
                static uint32_t want = (uint32_t) strtoul (anyA, nullptr, 16); static bool done = false;
                if (! done) for (int r = 0; r < 7; ++r) if ((m68k_get_reg (nullptr, (m68k_register_t) (M68K_REG_A0 + r)) & 0xFFFFFF) == (want & 0xFFFFFF))
                { done = true; std::printf ("ANYA a%d = %06x en pc %06x a %.1fM\n", r, want, pc & 0xFFFFFF, m.totalCycles() / 1e6);
                  uint32_t last = 0; for (int k = 300; k >= 1; --k) { uint32_t p = m.pcRing[(m.pcRingPos - (uint32_t) k) & 4095] & 0xFFFFFF; if (p < last || p > last + 8) std::printf ("  ~%06x\n", p); last = p; } }
            }
            static unsigned long long after = getenv ("BREAKAFTER") ? strtoull (getenv ("BREAKAFTER"), nullptr, 10) * 1000000ull : 0;
            if ((pc & 0xFFFFFF) != bp || m.totalCycles() < after || hits++ != skip) return;
            { const uint32_t sp = m68k_get_reg (nullptr, M68K_REG_SP) & 0xFFFFFF; std::printf ("BREAK pila %06x: ret %02x%02x%02x%02x %02x%02x%02x%02x %02x%02x%02x%02x  a %.1fM\n", sp, m.dram[sp+2], m.dram[sp+3], m.dram[sp+4], m.dram[sp+5], m.dram[sp+6], m.dram[sp+7], m.dram[sp+8], m.dram[sp+9], m.dram[sp+10], m.dram[sp+11], m.dram[sp+12], m.dram[sp+13], m.totalCycles() / 1e6); }
            if (getenv ("BREAKQUIET")) { hits = skip; ++skip; return; }
            std::printf ("BREAK %06x: ultimas instrucciones:\n", bp);
            if (const char* bm = getenv ("BREAKMEM"))
            {
                std::string str (bm); size_t p = 0;
                while (p < str.size()) { size_t c = str.find (',', p); if (c == std::string::npos) c = str.size(); uint32_t a = (uint32_t) strtoul (str.substr (p, c - p).c_str(), nullptr, 16);
                    std::printf ("  mem %06x = %02x%02x%02x%02x\n", a, m.dram[a], m.dram[a + 1], m.dram[a + 2], m.dram[a + 3]); p = c + 1; }
                for (int r = 0; r < 8; ++r) std::printf ("  d%d=%08x a%d=%08x\n", r, m68k_get_reg (nullptr, (m68k_register_t) (M68K_REG_D0 + r)), r, m68k_get_reg (nullptr, (m68k_register_t) (M68K_REG_A0 + r)));
            }
            for (int k = 40; k >= 1; --k) std::printf ("  %06x\n", m.pcRing[(m.pcRingPos - (uint32_t) k) & 4095] & 0xFFFFFF);
        };
    }
    const double mc = argc > 3 ? std::atof (argv[3]) : 20.0;
    std::map<uint32_t, int> pcs;
    const long long total = (long long) (mc * 1.0e6);
    if (const char* ls = getenv ("LOADSTATE"))
    {
        FILE* f = std::fopen (ls, "rb"); std::vector<uint8_t> st;
        if (f) { std::fseek (f, 0, SEEK_END); st.resize ((size_t) std::ftell (f)); std::fseek (f, 0, SEEK_SET); std::fread (st.data(), 1, st.size(), f); std::fclose (f); }
        std::printf ("ESTADO cargado: %s a %.0fM [%s]\n", m.loadState (st) ? "ok" : "FALLO", m.totalCycles() / 1e6, m.kpc.screenText().c_str());
    }
    for (long long done = 0; done < total; done += 2000)
    {
        m.run (2000);
        pcs[m.pc()]++;
        if (const char* is = getenv ("INPUTSINE"))   // seno de 440 Hz en la entrada de sampleo (amplitud)
        {
            static double ph = 0, acc = 0; const float amp = (float) atof (is);
            acc += 2000.0 * m.adcRate() / 16000000.0;
            float l[64], r[64]; int n = 0;
            while (acc >= 1.0 && n < 64) { acc -= 1.0; l[n] = r[n] = amp * (float) std::sin (ph); ph += 2 * 3.14159265358979 * 440.0 / m.adcRate(); ++n; }
            m.pushInput (l, r, n);
        }
        if (const char* ps = getenv ("PCSAMPLE"))   // PC cada 0,5 M ciclos a partir de PCSAMPLE millones
        {
            static long long np = atoll (ps) * 1000000ll;
            if ((long long) m.totalCycles() > np) { np += (long long) (getenv ("PCSTEP") ? atof (getenv ("PCSTEP")) : 500000); std::printf ("espPC %d halted %d ", (int) m.esp.host_r (0x16), (int) m.esp.isHalted()); std::printf ("PC %06x sr %04x b7e %02x b7f %02x d04 %02x%02x a %.1fM\n", m68k_get_reg (nullptr, M68K_REG_PC) & 0xFFFFFF, m68k_get_reg (nullptr, M68K_REG_SR), m.dram[0xb7e], m.dram[0xb7f], m.dram[0xd04], m.dram[0xd05], m.totalCycles() / 1e6); }
        }
        if (getenv ("PORTLOG"))
        {
            static uint16_t pa = 0xFFFF, pb = 0xFFFF; static uint8_t op = 0xFF; static int act = -1;
            if (m.imp.padat != pa || (m.imp.pbdat & ~0x000F) != (pb & ~0x000F) || m.duart.opBits() != op || m.otto.sampleRate() != act)
            {
                std::printf ("PUERTOS PA %04x PB %04x OP %02x otto %d Hz  a %.1fM\n", m.imp.padat, m.imp.pbdat, m.duart.opBits(), m.otto.sampleRate(), m.totalCycles() / 1e6);
                pa = m.imp.padat; pb = m.imp.pbdat; op = m.duart.opBits(); act = m.otto.sampleRate();
            }
        }
        if (const char* ss = getenv ("SAVESTATE"))   // ruta@millones
        {
            static bool done = false; std::string str (ss); auto at = str.find ('@');
            if (! done && m.totalCycles() >= (uint64_t) (atof (str.substr (at + 1).c_str()) * 1e6))
            {
                done = true; auto st = m.saveState();
                FILE* f = std::fopen (str.substr (0, at).c_str(), "wb"); std::fwrite (st.data(), 1, st.size(), f); std::fclose (f);
                std::printf ("ESTADO guardado (%zu bytes) a %.0fM: [%s]\n", st.size(), m.totalCycles() / 1e6, m.kpc.screenText().c_str());
            }
        }
        if (getenv ("VOICES"))
        {
            static long long nv = 0;
            if ((long long) m.totalCycles() > nv)
            {
                nv = (long long) m.totalCycles() + 20000000;
                m.otto.forEachVoice ([&] (int v, unsigned c, unsigned long long st, unsigned long long en, unsigned long long ac, unsigned lv, unsigned rv, unsigned long long fr, unsigned k1, unsigned k2) {
                    if ((c & 3) == 0) std::printf ("  voz %2d ctl %04x st %llx en %llx ac %llx lv %x rv %x fr %llx k1 %x k2 %x  a %lluM\n", v, c, st, en, ac, lv, rv, fr, k1, k2, (unsigned long long) (m.totalCycles() / 1000000));
                });
            }
        }
        if (getenv ("AUDIOSTAT"))
        {
            static float buf[2][8192]; static float peak = 0; static long long nextT = 0;
            static FILE* wf = getenv ("AUDIOWAV") ? std::fopen (getenv ("AUDIOWAV"), "wb") : nullptr;
            int got; while ((got = m.readAudio (buf[0], buf[1], 8192)) > 0) for (int q = 0; q < got; ++q) { peak = std::max (peak, std::max (std::abs (buf[0][q]), std::abs (buf[1][q]))); if (wf && m.totalCycles() > 1150000000ull) { float fr[2] = { buf[0][q], buf[1][q] }; std::fwrite (fr, 4, 2, wf); } }
            if ((long long) m.totalCycles() > nextT) { if (peak > 0.0005f) std::printf ("audio pico %.4f a %lluM rate %.1f\n", peak, (unsigned long long) (m.totalCycles() / 1000000), (double) m.audioRate()); peak = 0; nextT = (long long) m.totalCycles() + 10000000; }
        }
        if (const char* es = getenv ("EVSEQ"))   // eventos exactos: k18+@1268.5 (tecla), b03+@1200 (boton), n3c+@... (MIDI); '-' suelta; s@t = mostrar pantalla
        {
            struct Ev { char type; int code; bool down; double t; };
            static std::vector<Ev> evs; static size_t ei = 0;
            if (evs.empty()) { std::string str (es); size_t p = 0; while (p < str.size()) { size_t c = str.find (',', p); if (c == std::string::npos) c = str.size(); auto it = str.substr (p, c - p); auto at = it.find ('@');
                Ev e { it[0], 0, true, atof (it.substr (at + 1).c_str()) };
                if (it[0] != 's') { e.code = (int) strtol (it.substr (1, at - 2).c_str(), nullptr, 16); e.down = it[at - 1] == '+'; }
                evs.push_back (e); p = c + 1; }
                std::sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.t < b.t; }); }
            const double now = m.totalCycles() / 1.0e6;
            while (ei < evs.size() && now >= evs[ei].t)
            {
                auto& e = evs[ei++];
                if (e.type == 'k') { if (e.down) m.kpc.keyRaw (e.code, 100); else m.kpc.keyRaw (e.code, 0); }
                else if (e.type == 'b') m.kpc.button (e.code, e.down);
                else if (e.type == 'n') { uint8_t mm[3] = { (uint8_t) (e.down ? 0x90 : 0x80), (uint8_t) e.code, (uint8_t) (e.down ? 100 : 0) }; m.midiIn (mm, 3); }
                else if (e.type == 's') { auto L = m.kpc.lights(); std::string ls; for (int q = 0; q < 48; ++q) if (L[(size_t) q]) { char b[16]; std::snprintf (b, sizeof b, " %d:%d", q, L[(size_t) q]); ls += b; } std::printf ("   [%.1fM] pantalla: [%s] luces:%s\n", now, m.kpc.screenText().substr (0, 22).c_str(), ls.c_str()); }
                if (e.type != 's') std::printf ("EV %c%02x%c en c %llu\n", e.type, e.code, e.down ? '+' : '-', (unsigned long long) m.totalCycles());
            }
        }
        if (const char* ps = getenv ("PRESSSEQ"))   // "1a@1000,21@1100": boton (hex) en el millon de ciclos indicado
        {
            static std::vector<std::pair<int, double>> seq;
            static size_t si = 0; static int phase = 0; static double t0 = 0;
            if (seq.empty()) { std::string str (ps); size_t p = 0; while (p < str.size()) { size_t c = str.find (',', p); if (c == std::string::npos) c = str.size(); auto it = str.substr (p, c - p); auto at = it.find ('@'); seq.push_back ({ it[0] == 'k' ? 0x100 + (int) strtol (it.substr (1, at - 1).c_str(), nullptr, 16) : it[0] == 'n' ? 0x200 + (int) strtol (it.substr (1, at - 1).c_str(), nullptr, 16) : (int) strtol (it.substr (0, at).c_str(), nullptr, 16), atof (it.substr (at + 1).c_str()) }); p = c + 1; } }
            const double now = m.totalCycles() / 1.0e6;
            if (si < seq.size())
            {
                if (phase == 0 && now >= seq[si].second) { if (seq[si].first >= 0x200) { uint8_t mm[3] = { 0x90, (uint8_t) (seq[si].first & 0x7F), 100 }; m.midiIn (mm, 3); } else if (seq[si].first >= 0x100) m.kpc.keyRaw (seq[si].first & 0x7F, 100); else m.kpc.button (seq[si].first, true); std::printf ("== pulso %02x a %.0fM\n", seq[si].first, now); phase = 1; t0 = now; }
                else if (phase == 1 && now >= t0 + (getenv ("HOLD") ? atof (getenv ("HOLD")) : 3.0)) { if (seq[si].first >= 0x200) { uint8_t mm[3] = { 0x80, (uint8_t) (seq[si].first & 0x7F), 0 }; m.midiIn (mm, 3); } else if (seq[si].first >= 0x100) m.kpc.keyRaw (seq[si].first & 0x7F, 0); else m.kpc.button (seq[si].first, false); phase = 2; }
                else if (phase == 2 && now >= t0 + 25) { auto t = m.kpc.screenText(); auto L = m.kpc.lights(); std::string ls; for (int q = 0; q < 48; ++q) if (L[(size_t) q]) { char b[16]; std::snprintf (b, sizeof b, " %d:%d", q, L[(size_t) q]); ls += b; } std::printf ("   pantalla: [%s]  luces:%s\n", t.substr (0, 22).c_str(), ls.c_str()); phase = 0; ++si; }
            }
        }
        if (const char* an = getenv ("ANALOG"))   // ANALOG=idx:val10@M,... (valor de 10 bits)
        {
            static std::vector<std::tuple<int,int,double>> ev; static size_t ai = 0;
            if (ev.empty()) { std::string str (an); size_t p = 0; while (p < str.size()) { size_t c = str.find (',', p); if (c == std::string::npos) c = str.size(); auto it = str.substr (p, c - p); int i2, v; double t; if (std::sscanf (it.c_str(), "%d:%d@%lf", &i2, &v, &t) == 3) ev.emplace_back (i2, v, t); p = c + 1; } }
            while (ai < ev.size() && m.totalCycles() >= (uint64_t) (std::get<2> (ev[ai]) * 1e6)) { m.analog[(size_t) std::get<0> (ev[ai])] = (uint16_t) (std::get<1> (ev[ai]) << 6); ++ai; }
        }
        if (const char* pr = getenv ("PRESS"))
        {
            static int stage = 0;
            const int code = (int) strtol (pr, nullptr, 16);
            if (stage == 0 && m.totalCycles() > 400000000) { m.kpc.button (code, true); stage = 1; std::printf ("pulso boton %02x\n", code); }
            if (stage == 1 && m.totalCycles() > 403000000) { m.kpc.button (code, false); stage = 2; }
        }
        if (getenv ("CLEARUNK") && m.totalCycles() > 170000000 && m.totalCycles() < 170002100) m.unknown.clear();
        if (diskPending && m.totalCycles() > 40000000)   // se mete el disco cuando ya pide "INSERT DISK"
        {
            diskPending = false;
            std::string e2;
            if (! m.fdc.disk.load (argv[4], e2)) std::printf ("disco: %s\n", e2.c_str());
            else std::printf ("disco metido: %s\n", argv[4]);
        }
        if (m.pc() < 0xF80000 && m.pc() > 0x1000 && getenv ("STOPRUN"))
        {
            std::printf ("PC fuera de la ROM: ultimas instrucciones\n");
            uint32_t last = 0xFFFFFFFF; int shown = 0;
            for (int k = 4095; k >= 0 && shown < 60; --k)
            {
                const uint32_t p = m.pcRing[(m.pcRingPos + (uint32_t) k) & 4095];
                if (p >= 0xF80000 && p != last) { std::printf ("  %06x\n", p); ++shown; }
                last = p;
                if (p >= 0xF80000 && shown == 1) {}
            }
            break;
        }
    }
    if (! kpcLog.empty()) std::printf ("--- bytes al KPC ---\n%s\n", kpcLog.c_str());
    std::printf ("--- VFD ---\n%s", m.kpc.screenText().c_str());
    if (const char* da = getenv ("DISASM"))
    {
        std::string spec = da; size_t st = 0;
        while (st < spec.size())
        {
            size_t e = spec.find (',', st); if (e == std::string::npos) e = spec.size();
            std::string one = spec.substr (st, e - st); st = e + 1;
            unsigned a = (unsigned) strtoul (one.c_str(), nullptr, 16); int n = 40;
            if (auto c = one.find (':'); c != std::string::npos) n = atoi (one.c_str() + c + 1);
            std::printf ("--- disasm %06x ---\n", a);
            for (int k = 0; k < n; ++k) { char buf[128]; unsigned l = m68k_disassemble (buf, a, M68K_CPU_TYPE_68000); std::printf ("%06x  %s\n", a, buf); a += l; }
        }
    }
    if (getenv ("DUMPRAM")) { FILE* f = std::fopen ("/tmp/ram.bin", "wb"); for (uint32_t k = 0; k < 0x80000; ++k) { uint8_t b = m.read8 (k); std::fwrite (&b, 1, 1, f); } std::fclose (f); }
    if (getenv ("DUMPDPR")) { FILE* f = std::fopen ("/tmp/dpr.bin", "wb"); for (uint32_t k = 0; k < 0x800; ++k) { uint8_t b = m.imp.read8 (m.imp.getBase() + k); std::fwrite (&b, 1, 1, f); } std::fclose (f); }
    if (const char* dr = getenv ("DUMPRAM")) { FILE* f = std::fopen (dr, "wb"); std::fwrite (m.dram.data(), 1, m.dram.size(), f); std::fclose (f); }
    for (auto& [k, n] : seen) std::printf ("interrupcion nivel %d vector %d: %d veces\n", k / 256, k % 256, n);
    for (auto& [k, n] : devReads) std::printf ("dev %06x %s x%d\n", k / 2, (k & 1) ? "W" : "R", n);
    std::printf ("OTTO irq %u  muestra %d Hz\n", m.ottoIrqCount, m.audioRate());
    std::printf ("DUART imr %02x isr %02x acr %02x op %02x\n", m.duart.getImr(), m.duart.getIsr(), m.duart.getAcr(), m.duart.opBits());
    std::printf ("68302 IMR %04x IPR %04x GIMR %04x  SR %04x\n", m.imp.read16 (m.imp.getBase() + 0x816), m.imp.read16 (m.imp.getBase() + 0x814), m.imp.getGimr(), m68k_get_reg (nullptr, M68K_REG_SR));
    for (int sc = 0; sc < 2; ++sc)
    {
        const uint32_t pr = m.imp.getBase() + 0x400 + (uint32_t) sc * 0x100;
        std::printf ("SCC%d: SCON %04x SCM %04x DSR %04x MRBLR %04x RFCR %02x\n", sc + 1, m.imp.read16 (m.imp.getBase() + 0x882 + sc * 0x10), m.imp.read16 (m.imp.getBase() + 0x884 + sc * 0x10),
                     m.imp.read16 (m.imp.getBase() + 0x886 + sc * 0x10), m.imp.read16 (pr + 0x82), m.imp.read8 (pr + 0x80));
        for (int b = 0; b < 16; ++b)
            std::printf ("   %s%d st %04x len %04x ptr %04x%04x\n", b < 8 ? "RX" : "TX", b & 7, m.imp.read16 (pr + b * 8), m.imp.read16 (pr + b * 8 + 2), m.imp.read16 (pr + b * 8 + 4), m.imp.read16 (pr + b * 8 + 6));
        std::printf ("   param 0x80..0xA0:");
        for (int k = 0x80; k < 0xA0; k += 2) std::printf (" %04x", m.imp.read16 (pr + k));
        std::printf ("\n");
    }
    std::printf ("PC final %06x  ciclos %llu\n", m.pc(), (unsigned long long) m.totalCycles());
    std::printf ("CS: ");
    for (int i = 0; i < 4; ++i) std::printf ("CS%d base %06x br %04x or %04x  ", i, m.imp.csBase (i), m.imp.cs[(size_t) i].br, m.imp.cs[(size_t) i].orr);
    std::printf ("\nIMP base %06x\n--- accesos desconocidos ---\n", m.imp.getBase());
    for (auto& [a, u] : m.unknown)
        std::printf ("%06x  pc %06x  R%u W%u last %02x\n", a, u.firstPc, u.reads, u.writes, u.lastWrite);
    std::printf ("--- PCs mas frecuentes ---\n");
    std::vector<std::pair<int, uint32_t>> v;
    for (auto& [p, n] : pcs) v.push_back ({ n, p });
    std::sort (v.rbegin(), v.rend());
    for (size_t i = 0; i < v.size() && i < 12; ++i) std::printf ("%06x  %d\n", v[i].second, v[i].first);
    if (getenv ("ESPDUMP")) for (int pc = 0; pc < 160; ++pc) std::printf ("ESPI %3d %012llx\n", pc, (unsigned long long) m.esp.instrAt (pc));
    return 0;
}
