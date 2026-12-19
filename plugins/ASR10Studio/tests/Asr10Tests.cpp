#include <thread>
// Pruebas del emulador ASR10-Studio. Sin EPROM (CI): 68302, DUART, protocolo del panel y un programa 68000
// propio de punta a punta. Con ASR10_ROMS=<carpeta> (local): arranque real hasta "PLEASE INSERT DISK".
#include <JuceHeader.h>
#include "gui/Asr10Host.h"
#include "gui/Asr10Studio.h"
#include "core/DiskBuilder.h"
#include "core/PanelScript.h"
#include "core/FunctionScenarios.h"
#include <iostream>

using namespace juce;
using namespace asr10;

static int failures = 0;
// Altura por autocorrelacion normalizada: el PRIMER maximo que llega al 90 % del mayor (una senal periodica
// correlaciona igual a 2, 3... periodos; quedarse con el mayor daba octavas de mas), con ajuste parabolico.
static double pitchHz (const std::vector<float>& b, int start, int n, double rate, double fmin, double fmax)
{
    const int minLag = (int) (rate / fmax), maxLag = (int) (rate / fmin) + 1;
    if (start < 0 || (size_t) (start + n + maxLag + 2) > b.size() || minLag < 2) return 0.0;
    auto ac = [&] (int L) { double c = 0, e0 = 0, e1 = 0; for (int i = 0; i < n; ++i) { const double x = b[(size_t) (start + i)], y = b[(size_t) (start + i + L)]; c += x * y; e0 += x * x; e1 += y * y; } return c / std::sqrt (e0 * e1 + 1e-30); };
    std::vector<double> r ((size_t) (maxLag + 2), 0.0);
    double mx = -1;
    for (int L = minLag - 1; L <= maxLag + 1; ++L) { r[(size_t) L] = ac (L); if (L >= minLag && L <= maxLag) mx = std::max (mx, r[(size_t) L]); }
    for (int L = minLag; L <= maxLag; ++L)
        if (r[(size_t) L] >= 0.9 * mx && r[(size_t) L] >= r[(size_t) L - 1] && r[(size_t) L] >= r[(size_t) L + 1])
        {
            const double y0 = r[(size_t) L - 1], y1 = r[(size_t) L], y2 = r[(size_t) L + 1];
            const double den = y0 - 2 * y1 + y2;
            const double d = std::abs (den) > 1e-12 ? 0.5 * (y0 - y2) / den : 0.0;
            return rate / (L + d);
        }
    return 0.0;
}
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

    // Perillas del controlador: K1/K2 del MPK mini (CC 70/71) mueven DATA ENTRY y VOLUME; aprender otra perilla
    {
        Asr10Host host;
        const int oldData = host.knobCc (Asr10Host::knobDataEntry), oldVol = host.knobCc (Asr10Host::knobVolume);
        host.setKnobCc (Asr10Host::knobDataEntry, 70);
        host.setKnobCc (Asr10Host::knobVolume, 71);
        host.midiFromHost (MidiMessage::controllerEvent (1, 70, 127), 1);
        host.midiFromHost (MidiMessage::controllerEvent (1, 71, 0), 1);
        const float d1 = host.takeKnobValue (Asr10Host::knobDataEntry), v1 = host.takeKnobValue (Asr10Host::knobVolume);
        const float none = host.takeKnobValue (Asr10Host::knobDataEntry);
        host.learnKnob (Asr10Host::knobVolume);
        host.midiFromHost (MidiMessage::controllerEvent (1, 74, 10), 1);     // la perilla que se mueve queda asignada
        host.midiFromHost (MidiMessage::controllerEvent (1, 74, 64), 1);
        const float v2 = host.takeKnobValue (Asr10Host::knobVolume);
        const bool learned = host.knobCc (Asr10Host::knobVolume) == 74 && host.learningKnob() < 0;
        host.setKnobCc (Asr10Host::knobDataEntry, oldData); host.setKnobCc (Asr10Host::knobVolume, oldVol);
        check (d1 > 0.99f && v1 == 0.0f && none < 0.0f && learned && std::abs (v2 - 64.0f / 127.0f) < 0.01f,
               "Perillas MIDI: CC 70 -> DATA ENTRY, CC 71 -> VOLUME y aprender otra perilla (CC 74)");
    }

    // SCSI del Studio Bridge: crear un disco, conectarlo en un ID y quitarlo (el ID 3 es la propia maquina)
    {
        Asr10Host host;
        const auto img = File::getSpecialLocation (File::tempDirectory).getChildFile ("xs10_scsi_host_test.img");
        String msg, msg3;
        const bool made = Asr10Host::createScsiImage (img, 2, msg);
        const bool on0 = host.attachScsi (0, img, false, msg);
        const bool fitted = host.machine().scsiFitted() && host.machine().scsi.target[0] != nullptr && host.machine().scsi.target[0]->bytes == 2u * 1048576u;
        const bool refused3 = ! host.attachScsi (3, img, false, msg3);
        const bool cd = host.attachScsi (2, img, true, msg) && host.scsiIsCd (2);
        host.detachScsi (0); host.detachScsi (2);
        const bool gone = ! host.machine().scsiFitted();
        img.deleteFile();
        check (made && on0 && fitted && refused3 && cd && gone, "SCSI del Studio Bridge: disco nuevo de 2 MB en el ID 0, CD-ROM en el 2, el ID 3 rechazado y quitar (" + msg3 + ")");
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
            {
                // imagen HxC (.hfe): las pistas MFM decodificadas son el mismo disco que la .img, y al guardar en
                // .hfe y volver a leer no cambia ni un byte
                const File hfeF = osImg.withFileExtension ("hfe");
                if (hfeF.existsAsFile())
                {
                    DiskImage a, b, c; std::string e1, e2, e3;
                    const bool la = a.load (osImg.getFullPathName().toStdString(), e1), lb = b.load (hfeF.getFullPathName().toStdString(), e2);
                    const File tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("xs10_test.hfe");
                    const bool sv = lb && b.saveHfe (tmp.getFullPathName().toStdString());
                    const bool lc = sv && c.load (tmp.getFullPathName().toStdString(), e3);
                    check (la && lb && lc && a.bytes() == b.bytes() && b.bytes() == c.bytes(),
                           "Discos .hfe: leido igual que la .img y guardado sin perder nada");
                    tmp.deleteFile();
                }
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
                (void) lag;
                const double f0 = pitchHz (buf, 0, 4096, m.audioRate(), 60, 1200);
                check (loaded && peak > 0.01f && f0 > 125 && f0 < 137,
                       "Instrumento del disco cargado por DMA y tocado: pico " + String (peak, 3) + ", " + String (f0, 1) + " Hz (Do3 = 130,8)");

                // rueda de pitch (entrada analogica 0 del A/D del OTTO): arriba del todo sube el tono (rango
                // del instrumento) y en el centro vuelve a Do3
                {
                    auto measure = [&] {
                        { std::vector<float> l (8192), r (8192); while (m.readAudio (l.data(), r.data(), 8192) > 0) {} }
                        m.kpc.key (60, 100);
                        for (int t = 0; t < 6; ++t) m.run (1000000);
                        std::vector<float> b2;
                        for (int t = 0; t < 10; ++t) { m.run (1000000); std::vector<float> l (8192), r (8192); const int got = m.readAudio (l.data(), r.data(), 8192); b2.insert (b2.end(), l.begin(), l.begin() + got); }
                        m.kpc.key (60, 0);
                        for (int t = 0; t < 30; ++t) m.run (1000000);
                        double bb = 0; int lg = 0; const int nn = jmin ((int) b2.size() - 400, 4096);
                        for (int L2 = 20; L2 < 400 && nn > 0; ++L2) { double acc = 0; for (int i = 0; i < nn; ++i) acc += b2[(size_t) i] * b2[(size_t) (i + L2)]; if (acc > bb) { bb = acc; lg = L2; } }
                        (void) lg; return pitchHz (b2, 0, 4096, m.audioRate(), 60, 1200);
                    };
                    m.analog[0] = (uint16_t) (1023 << 6);
                    for (int t = 0; t < 20; ++t) m.run (1000000);
                    const double up = measure();
                    m.analog[0] = (uint16_t) (512 << 6);
                    for (int t = 0; t < 20; ++t) m.run (1000000);
                    const double mid = measure();
                    check (up > mid * 1.04 && mid > 125 && mid < 137,
                           "Rueda de pitch: arriba " + String (up, 1) + " Hz, centro " + String (mid, 1) + " Hz");
                }

                // sampleo: un La 440 entra por los SCC (como el conversor A/D), SAMPLE -> instrumento 1 -> ENTER
                // graba (el OS copia cada bufer con el IDMA a la memoria de muestras) -> ENTER para -> tecla raiz
                // Do4 -> tocar Do4: tiene que sonar a 440 Hz
                double ph = 0;
                auto runFeed = [&] (int mcycles) {
                    for (int t = 0; t < mcycles; ++t)
                    {
                        const int nIn = (int) (m.adcRate() / 16.0);
                        std::vector<float> in ((size_t) nIn);
                        for (auto& v : in) { v = 0.5f * (float) std::sin (ph); ph += MathConstants<double>::twoPi * 440.0 / m.adcRate(); }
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
                (void) lag2;
                const double fs = pitchHz (sb, 0, 4096, m.audioRate(), 100, 2000);
                check (recording && askRoot && fs > 425 && fs < 455,
                       "Sampleo por la entrada: grabado y tocado en la raiz a " + String (fs, 1) + " Hz (La = 440)");

                // los 50 efectos de la ROM: el OS descarga cada microcodigo al ESP y lo verifica (incluye los
                // bits sin uso que se leen a uno); ninguno puede dar "EFFECT DOWNLOAD FAILED"
                {
                    auto pr = [&] (int code) { m.kpc.button (code, true); m.run (3000000); m.kpc.button (code, false); for (int t = 0; t < 42; ++t) m.run (1000000); };
                    pr (0x06); pr (0x07);
                    int failedAt = -1; String last;
                    for (int k = 0; k < 52 && failedAt < 0; ++k)
                    {
                        pr (0x0a);
                        const String sc (m.kpc.screenText());
                        if (sc.contains ("FAILED")) failedAt = k;
                        last = sc.trim();
                    }
                    check (failedAt < 0 && last.contains ("ROM-50"), "Efectos: los 50 de la ROM se descargan al ESP (ultimo \"" + last + "\")");
                    pr (0x1a);
                }

                // MIDI IN real (canal A del DUART a 31250 baudios) y MIDI OUT
                std::vector<uint8_t> outBytes;
                m.onMidiOut = [&outBytes] (uint8_t b, uint64_t) { if (b < 0xF8) outBytes.push_back (b); };
                { std::vector<float> l (8192), r (8192); while (m.readAudio (l.data(), r.data(), 8192) > 0) {} }
                const uint8_t on[3] = { 0x90, 60, 100 }, off[3] = { 0x80, 60, 0 };
                m.midiIn (on, 3);
                float mpk = 0;
                for (int t = 0; t < 8; ++t)
                {
                    m.run (1000000);
                    std::vector<float> l (8192), r (8192);
                    const int got = m.readAudio (l.data(), r.data(), 8192);
                    for (int q = 0; q < got; ++q) mpk = jmax (mpk, std::abs (l[(size_t) q]));
                }
                m.midiIn (off, 3);
                m.kpc.key (64, 90); m.run (3000000); m.kpc.key (64, 0); m.run (5000000);
                bool sawNote = false;
                for (size_t q = 0; q + 1 < outBytes.size(); ++q) if ((outBytes[q] & 0xF0) == 0x90 && outBytes[q + 1] == 64) sawNote = true;
                m.onMidiOut = nullptr;
                check (mpk > 0.01f && sawNote, "MIDI: una nota por el MIDI IN suena (pico " + String (mpk, 3) + ") y el teclado sale por el MIDI OUT");

                // SECUENCIADOR del OS real: grabar (RECORD mantenido + PLAY, un compas de cuenta atras a 100 BPM),
                // 8 negras tocadas fuera de tiempo, STOP, guardar la pista, QUANTIZE TRACK a 1/4 y reproducir.
                // El reloj MIDI tiene que salir cada 25,000 ms (24 por negra a 100 BPM) y las notas
                // cuantizadas cada 600 ms exactos: la base de tiempo es el temporizador del 2681 a 1 kHz.
                {
                    std::vector<std::pair<uint8_t, uint64_t>> mo;
                    m.onMidiOut = [&mo] (uint8_t b, uint64_t c) { if (b != 0xFE) mo.push_back ({ b, c }); };
                    auto runTo = [&] (uint64_t c) { while (m.totalCycles() < c) m.run (10000); };
                    press (0x02);                       // pista 1 (JM DIGI SYN)
                    press (0x05); press (0x15);         // EDIT + SEQ
                    mo.clear();
                    m.kpc.button (0x03, true); m.run (3000000);
                    m.kpc.button (0x1d, true); m.run (2000000); m.kpc.button (0x1d, false); m.run (3000000);
                    m.kpc.button (0x03, false);
                    uint64_t t0 = 0;
                    for (int t = 0; t < 400 && t0 == 0; ++t)
                    {
                        m.run (100000);
                        for (auto& e : mo) if (e.first == 0xF8) { t0 = e.second; break; }
                    }
                    const uint64_t beat = 9600000, bar1 = t0 + 4 * beat;   // 600 ms a 16 MHz
                    const int64_t offs[8] = { 400000, -300000, 500000, -450000, 200000, -600000, 350000, 100000 };
                    for (int i = 0; i < 8; ++i)
                    {
                        runTo ((uint64_t) ((int64_t) (bar1 + (uint64_t) i * beat) + offs[i]));
                        m.kpc.key (60 + (i % 3) * 2, 100); m.run (2000000); m.kpc.key (60 + (i % 3) * 2, 0);
                    }
                    runTo (bar1 + 8 * beat + 2000000);
                    const uint64_t stopAt = m.totalCycles();
                    press (0x17);
                    const bool askKeep = String (m.kpc.screenText()).contains ("KEEP TRACK");
                    press (0x23);
                    std::vector<uint64_t> clk;
                    for (auto& e : mo) if (e.first == 0xF8 && e.second < stopAt) clk.push_back (e.second);
                    const double clkMs = clk.size() > 10 ? (double) (clk.back() - clk.front()) / (double) (clk.size() - 1) / 16000.0 : 0.0;

                    press (0x06); press (0x0c);
                    const bool qPage = String (m.kpc.screenText()).contains ("QUANTIZE TRACK");
                    String qSteps;
                    bool qKeep = false;
                    for (int k = 0; k < 5 && ! qKeep; ++k)   // TRACK=1 -> QUANTIZE TO 1/4 -> RANGE -> KEEP = OLD NEW
                    {
                        press (0x23);
                        qSteps << String (m.kpc.screenText()).trim() << " | ";
                        qKeep = String (m.kpc.screenText()).contains ("KEEP");
                    }
                    press (0x23);

                    mo.clear();
                    m.kpc.button (0x1d, true); m.run (2000000); m.kpc.button (0x1d, false);
                    for (int t = 0; t < 90; ++t) m.run (1000000);
                    press (0x17);
                    std::vector<uint64_t> on;
                    uint8_t st = 0; int nd = 0; uint8_t d0 = 0; uint64_t tc = 0;
                    for (auto& e : mo)
                    {
                        if (e.first >= 0xF8) continue;
                        if (e.first & 0x80) { st = e.first; nd = 0; continue; }
                        if (nd == 0) { d0 = e.first; tc = e.second; nd = 1; continue; }
                        nd = 0;
                        if ((st & 0xF0) == 0x90 && e.first > 0) on.push_back (tc);
                        (void) d0;
                    }
                    double worst = 1e9; int good = 0;
                    for (size_t q = 1; q < on.size(); ++q)
                    {
                        const double ms = (double) (on[q] - on[q - 1]) / 16000.0;
                        if (std::abs (ms - 600.0) < 1.5) ++good;
                        worst = jmin (worst, 1.5 - std::abs (ms - 600.0));
                    }
                    m.onMidiOut = nullptr;
                    check (t0 > 0 && askKeep && std::abs (clkMs - 25.0) < 0.01,
                           "Secuenciador: graba con RECORD+PLAY y el reloj MIDI sale cada " + String (clkMs, 4) + " ms (100 BPM = 25,000)");
                    check (qPage && qKeep && on.size() >= 8 && good == (int) on.size() - 1,
                           "Secuenciador: QUANTIZE TRACK 1/4 y reproduccion con " + String ((int) on.size()) + " notas cada 600 ms (" + String (good) + " intervalos exactos +-1,5 ms)" + (qPage && qKeep ? String() : " pasos: " + qSteps));
                }
            }
        }

        // FUNCIONES DEL ASR-10 con el sistema real, recorridas desde el panel en maquinas nuevas: Audio Tracks,
        // modo cancion, edicion de muestras, SCSI y CD-ROM (core/FunctionScenarios.h). Cada comprobacion del
        // recorrido (pantallas, luces, notas MIDI, altura, nivel, duracion y forma del sonido) tiene que pasar.
        if (osImg.existsAsFile())
        {
            MemoryBlock db;
            osImg.loadFileAsData (db);
            const std::vector<uint8_t> osBytes ((const uint8_t*) db.getData(), (const uint8_t*) db.getData() + db.getSize());
            const std::vector<uint8_t> hiBytes ((const uint8_t*) hb.getData(), (const uint8_t*) hb.getData() + hb.getSize());
            const std::vector<uint8_t> loBytes ((const uint8_t*) lb.getData(), (const uint8_t*) lb.getData() + lb.getSize());
            const auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("xs10_function_tests");
            tmp.createDirectory();
            const auto hdFile = tmp.getChildFile ("hd0.img"), cdFile = tmp.getChildFile ("cd.iso");
            const auto only = SystemStats::getEnvironmentVariable ("ASR10_ONLY", {});
            if (auto probe = SystemStats::getEnvironmentVariable ("ASR10_PROBE", {}); probe.isNotEmpty())
            {
                Asr10Machine pm; std::string perr;
                pm.loadRoms (hiBytes, loBytes, perr); pm.traceUnknown = false; pm.reset();
                PanelDriver pd { pm, nullptr };
                if (pd.boot (osBytes, perr))
                {
                    PanelScript ps { pd, [] (bool ok, const std::string& t) { std::printf ("%s %s\n", ok ? "ok" : "FALLO", t.c_str()); } };
                    ps.verbose = true; ps.osImage = osBytes;
                    for (auto& step : StringArray::fromTokens (probe, "|", {}))
                    {
                        if (step == "XS10_SAMPLE_SINE") ps.run (XS10_SAMPLE_SINE); else ps.run (step.toStdString());
                        std::printf ("[%s] => %s\n", step.toRawUTF8(), pd.screen().c_str());
                    }
                }
                return 0;
            }
            for (auto& sc : functionScenarios())
            {
                if (only.isNotEmpty() && ! StringArray::fromTokens (only, ",", {}).contains (sc.name)) continue;
                Asr10Machine fm;
                std::string ferr;
                fm.loadRoms (hiBytes, loBytes, ferr);
                fm.traceUnknown = false;
                fm.reset();
                if (sc.bootFromHd)
                    fm.scsi.target[0] = ScsiTarget::open (hdFile.getFullPathName().toStdString(), ScsiTarget::Disk, ferr);
                if (sc.needsHd)
                {
                    hdFile.deleteFile();
                    { FileOutputStream o (hdFile); o.setPosition (50 * 1024 * 1024 - 1); o.writeByte (0); }
                    fm.scsi.target[0] = ScsiTarget::open (hdFile.getFullPathName().toStdString(), ScsiTarget::Disk, ferr);
                }
                if (sc.needsCd)
                {
                    cdFile.deleteFile();
                    hdFile.copyFileTo (cdFile);
                    fm.scsi.target[2] = ScsiTarget::open (cdFile.getFullPathName().toStdString(), ScsiTarget::CdRom, ferr);
                }
                PanelDriver fd { fm, nullptr };
                int bad = 0, total = 0;
                String firstBad;
                bool booted = false;
                if (sc.bootFromHd)
                {
                    for (int k = 0; k < 150 && ! booted; ++k) { fd.runMs (1000); booted = fd.screen().find ("FILE") != std::string::npos; }
                }
                else booted = fd.boot (osBytes, ferr);
                if (booted)
                {
                    PanelScript ps { fd, [&] (bool ok, const std::string& t) { ++total; if (! ok) { if (bad++ == 0) firstBad = t; } } };
                    ps.verbose = false;
                    ps.osImage = osBytes;
                    ps.run (sc.script);
                }
                fm.scsi.target[0].reset(); fm.scsi.target[2].reset();
                check (booted && bad == 0, "Funcion: " + String (sc.title) + " (" + String (total - bad) + "/" + String (total) + " comprobaciones)"
                                                        + (booted ? (bad ? " - falla: " + firstBad : String()) : " - no arranca"));
            }
            tmp.deleteRecursively();
        }

        // Tiempo real con tarjeta de sonido simulada (bloques de 256 a 48 kHz a su ritmo exacto): el banco
        // TUTORIAL del disco 3.53 se carga y JM CLAV (C4 -> Do3, 130,81 Hz) tiene que sonar afinado y limpio
        if (SystemStats::getEnvironmentVariable ("ASR10_RT", {}).isNotEmpty())
        {
            Asr10Host host;
            String msg;
            host.loadFolder (File (romDir), msg);
            std::atomic<bool> pulling { true };
            std::vector<float> outL; std::mutex outLock; std::atomic<bool> capture { false };
            std::thread card ([&] {
                std::vector<float> l (256), r (256);
                double next = Time::getMillisecondCounterHiRes();
                while (pulling)
                {
                    host.renderAudio (l.data(), r.data(), 256, 48000.0);
                    if (capture) { std::lock_guard<std::mutex> g (outLock); outL.insert (outL.end(), l.begin(), l.end()); }
                    next += 256.0 * 1000.0 / 48000.0;
                    const double w = next - Time::getMillisecondCounterHiRes();
                    if (w > 0) Thread::sleep ((int) w); 
                    while (Time::getMillisecondCounterHiRes() < next) {}
                }
            });
            bool ready = false;
            for (int t = 0; t < 1200 && ! ready; ++t) { Thread::sleep (100); ready = String (host.panel().screenText()).contains ("TUTORIAL"); }
            auto press = [&] (int code) { host.button (code, true); Thread::sleep (150); host.button (code, false); Thread::sleep (800); };
            press (0x23);
            for (int t = 0; t < 400; ++t) { Thread::sleep (100); if (String (host.panel().screenText()).contains ("COMPLETED")) break; }
            press (0x04);   // pista 5 = JM CLAV
            const String inst = String (host.panel().screenText()).trim();
            host.underruns = 0; host.dropped = 0;
            capture = true;
            host.key (60, 100); Thread::sleep (1500); host.key (60, 0); Thread::sleep (200);
            capture = false;
            pulling = false; card.join();
            // f0 por autocorrelacion en 0,3-1,3 s
            double f0 = 0, hf = 0;
            {
                std::lock_guard<std::mutex> g (outLock);
                int lo = -1; for (size_t i = 0; i < outL.size(); ++i) if (std::abs (outL[i]) > 0.01f) { lo = (int) i; break; }
                if (lo >= 0 && (size_t) lo + 48000 + 2000 < outL.size())
                {
                    const int a = lo + 14400, n = 24000;
                    double best = -1e9; int bl = 0;
                    for (int lag = 180; lag < 800; ++lag)   // 60-266 Hz
                    {
                        double c = 0; for (int i = 0; i < n; ++i) c += outL[(size_t) (a + i)] * outL[(size_t) (a + i + lag)];
                        if (c > best) { best = c; bl = lag; }
                    }
                    // refinamiento parabolico
                    auto ac = [&] (int lag) { double c = 0; for (int i = 0; i < n; ++i) c += outL[(size_t) (a + i)] * outL[(size_t) (a + i + lag)]; return c; };
                    const double y0 = ac (bl - 1), y1 = best, y2 = ac (bl + 1);
                    const double d = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2);
                    (void) d;
                    f0 = pitchHz (outL, a, n, 48000.0, 40, 1000);
                    double e = 0, eh = 0;   // energia de la diferencia de 2o orden (ruido/chasquidos) frente a la total
                    for (int i = 1; i < n; ++i) { const double v = outL[(size_t) (a + i)]; const double dd = outL[(size_t) (a + i + 1)] - 2 * v + outL[(size_t) (a + i - 1)]; e += v * v; eh += dd * dd; }
                    hf = e > 0 ? eh / e : 1;
                }
            }
            const double cents = f0 > 0 ? 1200.0 * std::log2 (f0 / 130.81) : 9999;
            check (std::abs (cents) < 8 && host.underruns.load() == 0 && host.dropped.load() == 0,
                   "Tiempo real: " + inst + " a " + String (f0, 2) + " Hz (" + String (cents, 1) + " cents de Do3), huecos " + String (host.underruns.load())
                   + ", descartadas " + String (host.dropped.load()) + ", ruido " + String (hf, 5) + ", CPU " + String (host.speed() * 100.0, 0) + " %");
        }

        if (SystemStats::getEnvironmentVariable ("ASR10_BRIDGE", {}).isNotEmpty())
        {
            // Studio Bridge de punta a punta, con el anfitrion real (hilo a tiempo real): samplear un WAV, grabar la
            // salida en WAV y el MIDI OUT en .mid
            Asr10Host host;
            String msg;
            host.loadFolder (File (romDir), msg);
            bool ready = false;
            for (int t = 0; t < 1200 && ! ready; ++t) { Thread::sleep (100); ready = String (host.panel().screenText()).contains ("TUTORIAL"); }
            Thread::sleep (3000);
            const File dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("xs10_bridge");
            dir.createDirectory();
            const File src = dir.getChildFile ("la440.wav"), outWav = dir.getChildFile ("salida.wav"), outMid = dir.getChildFile ("salida.mid");
            {
                // 2 s de La 440 a 48 kHz (frecuencia distinta a la del A/D: el puente remuestrea)
                AudioBuffer<float> b (2, 96000);
                for (int i = 0; i < 96000; ++i) b.setSample (0, i, 0.5f * (float) std::sin (MathConstants<double>::twoPi * 440.0 * i / 48000.0)), b.setSample (1, i, b.getSample (0, i));
                src.deleteFile();
                WavAudioFormat wf;
                std::unique_ptr<AudioFormatWriter> w (wf.createWriterFor (src.createOutputStream().release(), 48000.0, 2, 16, {}, 0));
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
            const bool loaded = host.loadFileForInput (src, msg);
            auto press = [&] (int code) { host.panel().button (code, true); Thread::sleep (150); host.panel().button (code, false); Thread::sleep (1500); };
            // la salida hay que consumirla (como haria la tarjeta de sonido) para que el WAV se grabe
            std::atomic<bool> pulling { true };
            std::thread puller ([&] { std::vector<float> l (512), r (512); while (pulling) { host.renderAudio (l.data(), r.data(), 512, 48000.0); Thread::sleep (10); } });
            press (0x20); press (0x02); press (0x23);
            const String recScreen (host.panel().screenText());
            const bool rec = recScreen.contains ("RECORDING") || recScreen.contains ("WAITING");   // espera la senal (umbral) como la real
            host.playFileToInput (true);
            for (int t = 0; t < 60 && host.fileInputPlaying(); ++t) Thread::sleep (100);
            std::cout << "   tras el archivo: " << host.panel().screenText() << std::endl;
            press (0x23);
            std::cout << "   tras ENTER: " << host.panel().screenText() << std::endl;
            host.panel().key (60, 100); Thread::sleep (200); host.panel().key (60, 0); Thread::sleep (1500);   // tecla raiz
            std::cout << "   tras la raiz: " << host.panel().screenText() << std::endl;
            host.underruns = 0; host.dropped = 0;
            host.startWavRecording (outWav, msg);
            host.startMidiRecording();
            host.panel().key (60, 100); Thread::sleep (1000); host.panel().key (60, 0); Thread::sleep (500);
            host.stopWavRecording();
            const bool midOk = host.stopMidiRecording (outMid, msg);
            pulling = false; puller.join();
            std::cout << "   bufer de salida: huecos " << host.underruns.load() << ", descartadas " << host.dropped.load() << std::endl;
            // altura en el WAV grabado
            double f0 = 0;
            {
                AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (outWav));
                if (r != nullptr)
                {
                    AudioBuffer<float> b (2, (int) r->lengthInSamples);
                    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                    std::cout << "   pico del WAV " << b.getMagnitude (0, b.getNumSamples()) << std::endl;
                    int lo = -1, hi = -1;
                    for (int i = 0; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > 0.05f) { if (lo < 0) lo = i; hi = i; }
                    std::vector<float> wv (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
                    if (hi - lo > 6000) f0 = pitchHz (wv, lo + 1000, jmin (8000, hi - lo - 3000), r->sampleRate, 100, 2000);
                }
            }
            int notes = 0;
            {
                MidiFile mf; FileInputStream in (outMid);
                if (in.openedOk() && mf.readFrom (in)) for (int t = 0; t < mf.getNumTracks(); ++t) for (auto* e : *mf.getTrack (t)) if (e->message.isNoteOn()) ++notes;
            }
            // proyecto: se guarda la maquina con el sonido sampleado en memoria, se apaga y se reinicia, y al abrir
            // el proyecto vuelve a sonar sin cargar nada del disco
            const File proj = dir.getChildFile ("prueba.xs10");
            String pm;
            const bool saved = host.saveProjectFile (proj, pm);
            host.powerCycle();
            Thread::sleep (2000);
            const bool opened = host.loadProjectFile (proj, pm);
            Thread::sleep (500);
            const String afterOpen (host.panel().screenText());
            std::atomic<float> projPeak { 0.0f };
            {
                std::atomic<bool> pull2 { true };
                std::thread p2 ([&] { std::vector<float> l (512), r (512); while (pull2) { host.renderAudio (l.data(), r.data(), 512, 48000.0); for (float v : l) projPeak = jmax (projPeak.load(), std::abs (v)); Thread::sleep (10); } });
                Thread::sleep (300);
                host.panel().key (60, 100); Thread::sleep (600); host.panel().key (60, 0); Thread::sleep (300);
                pull2 = false; p2.join();
            }
            check (saved && opened && projPeak > 0.05f && proj.getSize() > 100000,
                   "Proyecto .xs10 (" + String ((double) proj.getSize() / 1048576.0, 1) + " MB): tras reiniciar, al abrirlo el sonido sampleado vuelve a sonar (pico "
                   + String (projPeak.load(), 3) + ", pantalla \"" + afterOpen.trim() + "\")");
            check (ready && loaded && rec && f0 > 430 && f0 < 450 && midOk && notes >= 1,
                   String ("Studio Bridge [listo ") + (ready ? "si" : "no") + ", archivo " + (loaded ? "si" : "no") + ", grabando " + (rec ? "si" : recScreen.trim()) + ", " + String (outWav.getSize()) + " bytes]: WAV de 48 kHz sampleado, salida grabada en WAV a " + String (f0, 1) + " Hz y " + String (notes) + " nota(s) en el .mid");
            dir.deleteRecursively();
        }

        // Disquete con WAV: el sistema del ASR (en una maquina aparte) samplea un La 440 y lo guarda como
        // instrumento "PRUEBA LA" en un disquete que el mismo OS formatea; en otra maquina se carga y suena
        {
            MemoryBlock hb, lb, ob;
            const auto set = Asr10Host::scanFolder (File (romDir));
            File osF; for (auto& f : set.osImages) if (f.getFileName().contains ("3.53") && f.hasFileExtension ("img")) osF = f;
            set.hi.loadFileAsData (hb); set.lo.loadFileAsData (lb); osF.loadFileAsData (ob);
            auto vec = [] (const MemoryBlock& b) { return std::vector<uint8_t> ((const uint8_t*) b.getData(), (const uint8_t*) b.getData() + b.getSize()); };
            DiskBuilder::Sound snd; snd.name = "prueba_la.wav"; snd.rate = 44100;
            for (int i = 0; i < 44100; ++i) snd.mono.push_back (0.6f * std::sin (6.2831853f * 440.0f * (float) i / 44100.0f) * std::exp (-1.5f * (float) i / 44100.0f));
            std::vector<uint8_t> img; std::string rep;
            const bool built = DiskBuilder::build (vec (hb), vec (lb), vec (ob), { snd }, img, rep);
            String listed, loadedScr; double f0 = 0;
            if (built)
            {
                Asr10Machine v; std::string e;
                v.loadRoms (vec (hb), vec (lb), e); v.reset();
                auto run = [&] (int ms) { for (int i = 0; i < ms; ++i) { v.run (16000); float l[256], r[256]; while (v.readAudio (l, r, 256) > 0) {} } };
                auto scr = [&] { return String (v.kpc.screenText()).upToFirstOccurrenceOf ("\n", false, false).trim(); };
                auto pr = [&] (int c) { v.kpc.button (c, true); run (150); v.kpc.button (c, false); run (900); };
                run (2600); v.fdc.disk.loadBytes (vec (ob), e, "OS");
                for (int t = 0; t < 120 && ! scr().contains ("FILE"); ++t) run (1000);
                v.fdc.disk.eject(); run (500); v.fdc.disk.loadBytes (img, e, "XS10"); run (1500);   // cambio de disco (linea DISK CHANGE)
                pr (0x1a); pr (0x1a); listed = scr();
                pr (0x23); pr (0x02); run (3000); loadedScr = scr(); pr (0x02);
                v.kpc.key (60, 100); run (200);
                std::vector<float> buf;
                for (int t = 0; t < 400; ++t) { v.run (16000); float l[512], r[512]; const int g = v.readAudio (l, r, 512); buf.insert (buf.end(), l, l + g); }
                v.kpc.key (60, 0);
                double best = 0; int lag = 0; const int n = jmin ((int) buf.size() - 400, 8000);
                for (int L = 20; L < 400 && n > 0; ++L) { double a = 0; for (int i = 0; i < n; ++i) a += buf[(size_t) i] * buf[(size_t) (i + L)]; if (a > best) { best = a; lag = L; } }
                (void) lag; f0 = pitchHz (buf, 0, 8000, v.audioRate(), 100, 2000);
            }
            check (built && listed.contains ("PRUEBA LA") && loadedScr.contains ("LOADED") && f0 > 430 && f0 < 450,
                   "Disquete con WAV: " + String (rep) + "; en otra maquina \"" + listed + "\", \"" + loadedScr + "\" y suena a " + String (f0, 1) + " Hz");
        }

        // interruptor POWER y menu de arranque: la carpeta se carga con la maquina apagada, POWER muestra el
        // menu en la pantalla del XS-10, las flechas cambian de sistema y ENTER arranca con el elegido
        {
            Asr10Host host;
            String msg;
            const bool prep = host.prepareFolder (File (romDir), msg);
            const bool offOk = prep && ! host.isPoweredOn() && String (host.panel().screenText()).trim().isEmpty();
            host.button (0x23, true); host.button (0x23, false);   // apagada: no hace nada
            const bool stillOff = ! host.isPoweredOn();
            host.powerOn();
            const String s0 = String (host.panel().screenText()).trim();
            host.button (0x0b, true); host.button (0x0b, false);
            const String s1 = String (host.panel().screenText()).trim();
            host.button (0x0a, true); host.button (0x0a, false);
            const String s2 = String (host.panel().screenText()).trim();
            const auto choices = host.bootChoices();
            check (offOk && stillOff && host.inBootMenu() && s0.startsWith ("BOOT OS=3.53") && s1 != s0 && s2 == s0 && choices.size() == 3,
                   "POWER: apagada con las EPROM cargadas; al encender el menu \"" + s0 + "\" / \"" + s1 + "\" elige entre " + String (choices.size()) + " sistemas");
            host.button (0x23, true); host.button (0x23, false);
            bool booted = false;
            for (int t = 0; t < 900 && ! booted; ++t)
            {
                Thread::sleep (100);
                booted = String (host.panel().screenText()).contains ("TUTORIAL");
            }
            const bool runOk = host.isRunning() && booted && host.diskName().contains ("3.53");
            host.powerOff();
            check (runOk && ! host.isPoweredOn() && String (host.panel().screenText()).trim().isEmpty(),
                   "POWER: ENTER arranca el 3.53 elegido hasta la pantalla principal y POWER la vuelve a apagar");
        }

        if (auto snap = SystemStats::getEnvironmentVariable ("ASR10_SNAP", {}); snap.isNotEmpty())
        {
            Asr10Host host;
            String msg;
            if (SystemStats::getEnvironmentVariable ("ASR10_SNAPMENU", {}).isNotEmpty()) { host.prepareFolder (File (romDir), msg); host.powerOn(); }
            else host.loadFolder (File (romDir), msg);
            Thread::sleep (SystemStats::getEnvironmentVariable ("ASR10_SNAPWAIT", "9000").getIntValue());
            Asr10Studio studio (host);
            studio.setSize (1500, 560);
            Thread::sleep (300);
            if (SystemStats::getEnvironmentVariable ("ASR10_SNAPMIDI", {}).isNotEmpty())   // teclas del controlador marcadas
                for (int n : { 48, 60, 64, 67, 70 }) host.midiFromHost (MidiMessage::noteOn (1, n, (uint8) 100), 1);
            const float snapScale = SystemStats::getEnvironmentVariable ("ASR10_SNAPSCALE", "1").getFloatValue();
            auto img = studio.createComponentSnapshot (studio.getLocalBounds(), true, snapScale > 0 ? snapScale : 1.0f);
            File (snap).deleteFile();
            FileOutputStream os { File (snap) };
            PNGImageFormat().writeImageToStream (img, os);
        }
    }

    std::cout << std::endl << (failures == 0 ? "TODAS LAS PRUEBAS DEL ASR10 PASARON" : String (failures) + " PRUEBAS FALLARON") << std::endl;
    return failures == 0 ? 0 : 1;
}
