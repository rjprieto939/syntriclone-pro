// Pruebas de funciones del ASR-10 con el sistema real: asr10_functest hi lo os escenario [args]
#include "core/PanelScript.h"
#include "core/FunctionScenarios.h"
#include "m68k.h"
#include <map>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
using namespace asr10;
static std::vector<uint8_t> rd (const char* p) { std::ifstream f (p, std::ios::binary); return { std::istreambuf_iterator<char> (f), {} }; }
static int fails = 0;
static void check (bool ok, const std::string& t) { std::printf ("[%s] %s\n", ok ? " OK " : "FALLO", t.c_str()); if (! ok) ++fails; }

int main (int argc, char** argv)
{
    if (argc < 5) { std::puts ("uso: hi lo os escenario"); return 1; }
    Asr10Machine m; std::string err;
    m.loadRoms (rd (argv[1]), rd (argv[2]), err); m.reset();
    const std::string sc = argv[4];
    if (const char* hd = std::getenv ("HD0")) m.scsi.target[0] = ScsiTarget::open (hd, ScsiTarget::Disk, err);
    if (const char* cd = std::getenv ("CD2")) m.scsi.target[2] = ScsiTarget::open (cd, ScsiTarget::CdRom, err);
    PanelDriver d { m, [] (const std::string& t) { std::printf ("   %s\n", t.c_str()); std::fflush (stdout); } };
    if (const char* si = std::getenv ("STATEIN")) { if (! m.loadState (rd (si))) { std::puts ("estado no valido"); return 2; } d.runMs (50); }
    else if (std::getenv ("NOFLOPPY"))
    {
        for (int k = 0; k < 150 && d.screen().find ("FILE") == std::string::npos; ++k) { d.runMs (1000); if (k % 10 == 0) d.note ("sin disquete"); }
    }
    else if (! d.boot (rd (argv[3]), err)) { std::printf ("no arranca [%s]\n", d.screen().c_str()); return 2; }
    d.note ("arrancado");
    PanelScript script { d, [] (bool ok, const std::string& t) { check (ok, t); }, std::getenv ("MIDILOOP") != nullptr };
    if (sc == "run") script.run (argv[5]);
    if (sc == "scenario")
        for (auto& f : functionScenarios())
            if (f.name == std::string (argv[5])) { std::printf ("== %s\n", f.title); script.run (f.script); }
    if (sc == "sweep")   // sweep PAGINA INDICE: ejecuta el comando con ENTER a todo y apunta las pantallas
    {
        const int page = (int) std::strtol (argv[5], nullptr, 16), idx = std::atoi (argv[6]);
        d.press (0x06); d.press (page);
        for (int i = 0; i < idx; ++i) d.press (0x0a);
        const std::string name = d.screen();
        std::string trail = name;
        d.press (0x23);
        std::string last = d.screen(); trail += " > " + last;
        int same = 0;
        for (int round = 0; round < 200; ++round)
        {
            d.runMs (1500);
            const auto s2 = d.screen();
            if (s2 != last) { trail += " > " + s2; last = s2; same = 0; }
            else ++same;
            const bool prompt = s2.find ('?') != std::string::npos || s2.find ('=') != std::string::npos || s2.find ("ENTER") != std::string::npos || s2.find ("PICK") != std::string::npos || s2.find ("SELECT") != std::string::npos;
            if (s2.find ("PICK") != std::string::npos) { d.press (0x08); trail += " [inst 2]"; last = d.screen(); trail += " > " + last; continue; }
            if (prompt && same >= 0) { d.press (0x23); const auto s3 = d.screen(); if (s3 != last) { trail += " > " + s3; last = s3; } same = 0; continue; }
            const bool working = s2.find ("PROCESS") != std::string::npos || s2.find ("SHUFFL") != std::string::npos || s2.find ("SAVING") != std::string::npos || s2.find ("LOADING") != std::string::npos || s2.find ("*") != std::string::npos;
            if (working && same < 80) continue;   // trabajando: hasta 2 minutos sin cambios
            if (same >= 3) break;
        }
        std::printf ("SWEEP %s\n", trail.c_str());
    }
    if (const char* so = std::getenv ("STATEOUT")) { auto st = m.saveState(); std::ofstream o (so, std::ios::binary); o.write ((const char*) st.data(), (std::streamsize) st.size()); }
    return fails ? 3 : 0;
}
