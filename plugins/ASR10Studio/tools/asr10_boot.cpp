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
    if (getenv ("FDCLOG"))
        m.onDeviceAccess = [] (uint32_t a, bool w, uint8_t v) {
            static int n = 0;
            if ((n++ < 400 || getenv ("FDCALL")) && (w || (a & 2))) std::printf ("FDC %s %06x %02x\n", w ? "W" : "R", a, v);
        };
    static std::map<int, int> seen;
    if (getenv ("INTLOG"))
        m.onInterrupt = [&m] (int l, int v) {
            if (seen[l * 256 + v]++ == 0) std::printf ("INT nivel %d vector %d (0x%02x) ciclo %llu GIMR %04x DUART imr %02x isr %02x acr %02x ivr %02x\n", l, v, v, (unsigned long long) m.totalCycles(),
                                                        m.imp.getGimr(), m.duart.getImr(), m.duart.getIsr(), m.duart.getAcr(), m.duart.vector());
        };
    if (getenv ("IMPLOG")) m.imp.log = [] (const std::string& s) { std::printf ("IMP %s\n", s.c_str()); };
    m.kpc.onUnknownByte = [] (uint8_t b) { std::printf ("[KPC?] %02x\n", b); };
    static std::string kpcLog;
    if (getenv ("KPCLOG"))
        m.duart.onTransmit = [&m] (int ch, uint8_t b) {
            char t[8]; std::snprintf (t, sizeof t, "%02x ", b); kpcLog += t;
            if (ch == 1) m.kpc.fromBoard (b);
        };
    if (const char* b = getenv ("BREAK"))
    {
        const uint32_t bp = (uint32_t) strtoul (b, nullptr, 16);
        static int hits = 0;
        static int skip = getenv ("BREAKSKIP") ? atoi (getenv ("BREAKSKIP")) : 0;
        m.onInstruction = [&m, bp] (uint32_t pc) {
            if ((pc & 0xFFFFFF) != bp || hits++ != skip) return;
            std::printf ("BREAK %06x: ultimas instrucciones:\n", bp);
            for (int k = 40; k >= 1; --k) std::printf ("  %06x\n", m.pcRing[(m.pcRingPos - (uint32_t) k) & 4095] & 0xFFFFFF);
        };
    }
    const double mc = argc > 3 ? std::atof (argv[3]) : 20.0;
    std::map<uint32_t, int> pcs;
    const int total = (int) (mc * 1.0e6);
    for (int done = 0; done < total; done += 2000)
    {
        m.run (2000);
        pcs[m.pc()]++;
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
    if (const char* dr = getenv ("DUMPRAM")) { FILE* f = std::fopen (dr, "wb"); std::fwrite (m.dram.data(), 1, m.dram.size(), f); std::fclose (f); }
    for (auto& [k, n] : seen) std::printf ("interrupcion nivel %d vector %d: %d veces\n", k / 256, k % 256, n);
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
    return 0;
}
