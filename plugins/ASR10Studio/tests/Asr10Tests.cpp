// Pruebas del emulador ASR10-Studio. Sin EPROM (CI): 68302, DUART, protocolo del panel y un programa 68000
// propio de punta a punta. Con ASR10_ROMS=<carpeta> (local): arranque real hasta "PLEASE INSERT DISK".
#include <JuceHeader.h>
#include "gui/Asr10Host.h"
#include "gui/Asr10Studio.h"
#include <iostream>

using namespace juce;
using namespace asr10;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::cout << (ok ? "[ OK ] " : "[FALLO] ") << what << std::endl;
    if (! ok) ++failures;
}

int main (int, char**)
{
    ScopedJuceInitialiser_GUI gui;

    {   // MC68302: BAR, selectores de chip, temporizador e interrupcion vectorizada
        Mc68302 imp;
        imp.reset();
        imp.writeSys8 (0xF2, 0x0F); imp.writeSys8 (0xF3, 0xC6);
        check (imp.inRange (0xFC6812) && imp.getBase() == 0xFC6000, "68302: BAR coloca los registros en 0xFC6000");
        imp.write16 (0xFC6832, 0x3F82); imp.write16 (0xFC6830, 0x1F01);
        imp.write16 (0xFC683E, 0x7FFC); imp.write16 (0xFC683C, 0x1F89);
        check (imp.chipSelectFor (0xF80000) == 0 && imp.chipSelectFor (0xFBFFFE) == 0 && imp.chipSelectFor (0xFC4801) == 3 && imp.chipSelectFor (0x001000) == -1,
               "68302: CS0 = EPROM en 0xF80000 (256 KB), CS3 = perifericos en 0xFC4000, el resto DRAM");
        imp.write16 (0xFC6812, 0x8040);   // vectores desde 0x40
        imp.write16 (0xFC6816, 1 << Mc68302::Timer1);
        imp.write16 (0xFC6842, 999);      // referencia
        imp.write16 (0xFC6840, 0x0F1B);   // prescaler 16, reloj maestro, interrupcion en referencia, reinicio, activo
        imp.tick (16 * 1000 + 100);
        const int lvl = imp.pendingLevel();
        const int vec = imp.acknowledge (lvl);
        check (lvl == 4 && vec == 0x40 + Mc68302::Timer1, "68302: temporizador 1 interrumpe en nivel 4 con vector " + String::toHexString (vec));
    }

    {   // DUART: transmision al ritmo de 31250 baudios y recepcion
        Duart2681 d;
        d.reset();
        std::vector<uint8_t> sent;
        d.onTransmit = [&] (int ch, uint8_t b) { if (ch == 1) sent.push_back (b); };
        d.write (10, 0x05);
        check ((d.read (9) & 0x04) != 0, "DUART: TxRDY tras activar el canal B");
        d.write (11, 0x41);
        d.tick (1000);
        const bool notYet = sent.empty();
        d.tick (5200);
        d.receive (1, 0x99);
        d.tick (5200);
        check (notYet && sent.size() == 1 && sent[0] == 0x41 && (d.read (9) & 1) && d.read (11) == 0x99, "DUART: byte enviado tras un caracter de tiempo y byte recibido");
    }

    {   // Panel (KPC): pantalla, respuestas y eventos
        Kpc k;
        k.reset();
        for (uint8_t b : { (uint8_t) 0x66, (uint8_t) 'A', (uint8_t) 'S', (uint8_t) 'R' }) k.fromBoard (b);
        int replies = 0;
        while (k.hasOutput()) { k.popOutput(); ++replies; }
        k.fromBoard (0xFB); k.fromBoard (0xFD);
        k.popOutput();
        const uint8_t cal = k.popOutput();
        k.button (12, true);
        const uint8_t b1 = k.popOutput(), b2 = k.popOutput();
        k.fromBoard (0x75); k.fromBoard (0x03);   // luz 3 encendida
        k.fromBoard (0x7A); k.fromBoard (0x0B);   // banco 2, luz 11 encendida (orden 0 = encender)
        const auto L = k.lights();
        check (String (k.screenText()).startsWith ("ASR") && replies == 4 && cal == 0xFF && b1 == (0x80 | 12) && b2 == 0
                   && L[3] == 1 && L[43] == 1,
               "Panel: borra y escribe, responde 0xFF a cada byte, boton pulsado y luces por bancos");
    }

    {   // Placa completa con un programa 68000 propio: configura el 68302 y escribe en la pantalla por la DUART
        const uint8_t prog[] = { 0x31, 0xfc, 0x0f, 0xc6, 0x00, 0xf2, 0x33, 0xfc, 0x3f, 0x82, 0x00, 0xfc, 0x68, 0x32, 0x33, 0xfc, 0x7f, 0xfc, 0x00, 0xfc, 0x68, 0x3e,
                                 0x33, 0xfc, 0x1f, 0x89, 0x00, 0xfc, 0x68, 0x3c, 0x20, 0x7c, 0x00, 0xfc, 0x48, 0x15, 0x10, 0xbc, 0x00, 0x05, 0x24, 0x7c, 0x00, 0xfc,
                                 0x48, 0x17, 0x26, 0x7c, 0x00, 0xfc, 0x48, 0x13, 0x43, 0xfa, 0x00, 0x14, 0x10, 0x19, 0x67, 0x00, 0x00, 0x0c, 0x08, 0x13, 0x00, 0x02,
                                 0x67, 0xfa, 0x14, 0x80, 0x60, 0xf0, 0x60, 0xfe, 0x66, 0x48, 0x4f, 0x4c, 0x41, 0x20, 0x58, 0x53, 0x2d, 0x31, 0x30, 0x00 };
        std::vector<uint8_t> rom (0x2000, 0);
        rom[2] = 0x10; rom[7] = 0x00; rom[6] = 0x01;   // SSP 0x1000, PC 0x100
        std::copy (std::begin (prog), std::end (prog), rom.begin() + 0x100);
        std::vector<uint8_t> hi (rom.size() / 2), lo (rom.size() / 2);
        for (size_t i = 0; i < hi.size(); ++i) { hi[i] = rom[i * 2]; lo[i] = rom[i * 2 + 1]; }
        Asr10Machine m;
        std::string err;
        m.loadRoms (hi, lo, err);
        m.reset();
        m.run (2000000);
        check (String (m.kpc.screenText()).startsWith ("HOLA XS-10"), "Placa: el 68000 configura el 68302 y escribe en la pantalla por la DUART (" + String (m.kpc.screenText()).substring (0, 12) + ")");
    }

    const auto romDir = SystemStats::getEnvironmentVariable ("ASR10_ROMS", {});
    if (romDir.isNotEmpty())
    {
        const auto set = Asr10Host::scanFolder (File (romDir));
        check (set.complete() && set.osImages.size() > 0, "Carpeta del usuario: EPROM alta/baja y " + String (set.osImages.size()) + " discos del sistema");
        MemoryBlock hb, lb;
        set.hi.loadFileAsData (hb); set.lo.loadFileAsData (lb);
        Asr10Machine m;
        std::string err;
        m.loadRoms ({ (const uint8_t*) hb.getData(), (const uint8_t*) hb.getData() + hb.getSize() },
                    { (const uint8_t*) lb.getData(), (const uint8_t*) lb.getData() + lb.getSize() }, err);
        m.traceUnknown = false;
        m.reset();
        bool sawLogo = false;
        for (int t = 0; t < 120; ++t)
        {
            m.run (1000000);
            if (String (m.kpc.screenText()).contains ("ENSONIQ  ASR-10")) sawLogo = true;
        }
        const String text (m.kpc.screenText());
        check (sawLogo && text.contains ("PLEASE INSERT DISK"), "Arranque real con tus EPROM: logo y \"" + String (text.upToFirstOccurrenceOf ("\n", false, false).trim()) + "\"");

        // disquetera: se mete el disco del sistema 3.53 y la maquina lo lee (comandos reales del uPD72069)
        File osImg;
        for (auto& f : set.osImages) if (f.getFileName().contains ("3.53") && f.hasFileExtension ("img")) osImg = f;
        if (osImg.existsAsFile())
        {
            MemoryBlock db;
            osImg.loadFileAsData (db);
            std::string e2;
            m.fdc.disk.loadBytes ({ (const uint8_t*) db.getData(), (const uint8_t*) db.getData() + db.getSize() }, e2, "os");
            bool loading = false;
            for (int t = 0; t < 200 && ! loading; ++t)
            {
                m.run (1000000);
                loading = String (m.kpc.screenText()).contains ("LOADING SYSTEM");
            }
            check (loading, "Disquetera: el sistema 3.53 se lee del disco (\"" + String (m.kpc.screenText()).trim() + "\")");

            // el sistema termina de cargar, afina el teclado, descarga el microcodigo al ESP y lo verifica
            // (si el ESP siguiera corriendo con /HALT bajo saldria "EFFECT DOWNLOAD FAILED") y abre el banco del disco
            bool ready = false, fxFail = false;
            for (int t = 0; t < 1100 && ! ready && ! fxFail; ++t)
            {
                m.run (1000000);
                const String sc (m.kpc.screenText());
                ready = sc.contains ("TUTORIAL BNK");
                fxFail = sc.contains ("FAILED");
            }
            check (ready && ! fxFail, "Sistema 3.53 en marcha: efectos descargados y pantalla principal (\"" + String (m.kpc.screenText()).trim() + "\")");
            if (ready)
            {
                // boton COMMAND (codigo 0x06 del enlace): el sistema cambia de modo y enciende su indicador
                m.kpc.button (0x06, true); m.run (3000000); m.kpc.button (0x06, false);
                for (int t = 0; t < 60; ++t) m.run (1000000);
                const auto L = m.kpc.lights();
                check (String (m.kpc.screenText()).contains ("CREATE NEW") && L[16 + 0x0d] == 1 && L[16 + 0x07] == 0,
                       "Panel real: COMMAND lleva a \"" + String (m.kpc.screenText()).trim() + "\" con su indicador encendido");

                // cargar un instrumento del disco del OS (LOAD, flecha arriba = archivo 2 "JM DIGI SYN", ENTER,
                // boton de instrumento 1), seleccionarlo y tocar el Do central: tiene que sonar una octava
                // por debajo (asi esta afinado ese instrumento) a 29.762 Hz
                auto press = [&] (int code) { m.kpc.button (code, true); m.run (3000000); m.kpc.button (code, false); for (int t = 0; t < 40; ++t) m.run (1000000); };
                press (0x1a); press (0x0a); press (0x23); press (0x02);
                const bool loaded = String (m.kpc.screenText()).contains ("FILE LOADED") && m.kpc.lights()[0] == 1;
                press (0x02);
                { std::vector<float> l (8192), r (8192); while (m.readAudio (l.data(), r.data(), 8192) > 0) {} }
                m.kpc.key (60, 100);
                for (int t = 0; t < 4; ++t) m.run (1000000);
                std::vector<float> buf;
                for (int t = 0; t < 10; ++t)
                {
                    m.run (1000000);
                    std::vector<float> l (8192), r (8192);
                    const int got = m.readAudio (l.data(), r.data(), 8192);
                    buf.insert (buf.end(), l.begin(), l.begin() + got);
                }
                m.kpc.key (60, 0);
                // cola del efecto del banco (HALL REVERB en el ESP): entre 1,2 y 1,8 s despues de soltar la tecla
                // la voz ya termino, pero la reverb sigue sonando
                float tail = 0;
                for (int t = 0; t < 30; ++t)
                {
                    m.run (1000000);
                    std::vector<float> l (8192), r (8192);
                    const int got = m.readAudio (l.data(), r.data(), 8192);
                    if (t >= 19) for (int q = 0; q < got; ++q) tail = jmax (tail, std::abs (l[(size_t) q]), std::abs (r[(size_t) q]));
                }
                check (tail > 0.0008f, "Efectos: la reverb del ESP deja cola al soltar la tecla (pico " + String (tail, 4) + ")");
                float peak = 0; for (float v : buf) peak = jmax (peak, std::abs (v));
                // frecuencia fundamental por autocorrelacion
                double best = 0; int lag = 0;
                const int n = jmin ((int) buf.size() - 400, 4096);
                for (int L2 = 20; L2 < 400 && n > 0; ++L2)
                {
                    double acc = 0; for (int i = 0; i < n; ++i) acc += buf[(size_t) i] * buf[(size_t) (i + L2)];
                    if (acc > best) { best = acc; lag = L2; }
                }
                const double f0 = lag > 0 ? m.audioRate() / (double) lag : 0;
                check (loaded && peak > 0.01f && f0 > 125 && f0 < 137,
                       "Instrumento del disco cargado por DMA y tocado: pico " + String (peak, 3) + ", " + String (f0, 1) + " Hz (Do3 = 130,8)");

                // sampleo: un La 440 entra por los SCC (como el conversor A/D), SAMPLE -> instrumento 1 -> ENTER
                // graba (el OS copia cada bufer con el IDMA a la memoria de muestras) -> ENTER para -> tecla raiz
                // Do4 -> tocar Do4: tiene que sonar a 440 Hz
                double ph = 0;
                auto runFeed = [&] (int mcycles) {
                    for (int t = 0; t < mcycles; ++t)
                    {
                        const int nIn = (int) (Asr10Machine::adcRate / 16.0);
                        std::vector<float> in ((size_t) nIn);
                        for (auto& v : in) { v = 0.5f * (float) std::sin (ph); ph += MathConstants<double>::twoPi * 440.0 / Asr10Machine::adcRate; }
                        m.pushInput (in.data(), in.data(), nIn);
                        m.run (1000000);
                        std::vector<float> l (8192), r (8192); while (m.readAudio (l.data(), r.data(), 8192) > 0) {}
                    }
                };
                auto pressFeed = [&] (int code) { m.kpc.button (code, true); runFeed (3); m.kpc.button (code, false); runFeed (40); };
                pressFeed (0x20); pressFeed (0x08); pressFeed (0x23);   // instrumento 2 (el 1 tiene JM DIGI SYN)
                const bool recording = String (m.kpc.screenText()).contains ("RECORDING");
                runFeed (20);
                pressFeed (0x23);
                const bool askRoot = String (m.kpc.screenText()).contains ("ROOT KEY");
                m.kpc.key (60, 100); runFeed (3); m.kpc.key (60, 0); runFeed (40);
                m.kpc.key (60, 100);
                runFeed (3);
                std::vector<float> sb;
                for (int t = 0; t < 6; ++t)
                {
                    m.run (1000000);
                    std::vector<float> l (8192), r (8192);
                    const int got = m.readAudio (l.data(), r.data(), 8192);
                    sb.insert (sb.end(), l.begin(), l.begin() + got);
                }
                m.kpc.key (60, 0);
                double best2 = 0; int lag2 = 0;
                const int n2 = jmin ((int) sb.size() - 200, 4096);
                for (int L2 = 30; L2 < 200 && n2 > 0; ++L2)
                {
                    double acc = 0; for (int i = 0; i < n2; ++i) acc += sb[(size_t) i] * sb[(size_t) (i + L2)];
                    if (acc > best2) { best2 = acc; lag2 = L2; }
                }
                const double fs = lag2 > 0 ? m.audioRate() / (double) lag2 : 0;
                check (recording && askRoot && fs > 425 && fs < 455,
                       "Sampleo por la entrada: grabado y tocado en la raiz a " + String (fs, 1) + " Hz (La = 440)");
            }
        }

        if (auto snap = SystemStats::getEnvironmentVariable ("ASR10_SNAP", {}); snap.isNotEmpty())
        {
            Asr10Host host;
            String msg;
            host.loadFolder (File (romDir), msg);
            Thread::sleep (SystemStats::getEnvironmentVariable ("ASR10_SNAPWAIT", "9000").getIntValue());
            Asr10Studio studio (host);
            studio.setSize (1500, 560);
            Thread::sleep (300);
            auto img = studio.createComponentSnapshot (studio.getLocalBounds());
            File (snap).deleteFile();
            FileOutputStream os { File (snap) };
            PNGImageFormat().writeImageToStream (img, os);
        }
    }

    std::cout << std::endl << (failures == 0 ? "TODAS LAS PRUEBAS DEL ASR10 PASARON" : String (failures) + " PRUEBAS FALLARON") << std::endl;
    return failures == 0 ? 0 : 1;
}
