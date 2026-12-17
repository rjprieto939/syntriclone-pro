#include "core/DiskBuilder.h"
#include "core/Asr10Machine.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace asr10
{
namespace
{
    constexpr double cyclesPerMs = 16000.0;

    struct Driver
    {
        Asr10Machine& m;
        const std::function<void (const std::string&)>& log;
        const DiskBuilder::Sound* feed = nullptr;   // sonido que entra por la entrada de sampleo
        double feedPos = 0.0, feedAcc = 0.0;
        bool feedDone = false;

        std::string screen() const
        {
            auto s = m.kpc.screenText();
            if (auto nl = s.find ('\n'); nl != std::string::npos) s.resize (nl);
            while (! s.empty() && s.back() == ' ') s.pop_back();
            return s;
        }
        void note (const std::string& what) { if (log) log (what + "  [" + screen() + "]"); }

        void runMs (double ms)
        {
            const int slices = std::max (1, (int) (ms / 1.0));
            for (int i = 0; i < slices; ++i)
            {
                m.run ((int) cyclesPerMs);
                pump (1.0);
                float l[256], r[256];
                while (m.readAudio (l, r, 256) > 0) {}   // nadie escucha: se vacia la salida
            }
        }
        void pump (double ms)
        {
            if (feed == nullptr) return;
            const double adc = m.adcRate();
            feedAcc += adc * ms / 1000.0;
            const int n = (int) feedAcc;
            feedAcc -= n;
            if (n <= 0) return;
            std::vector<float> l ((size_t) n);
            const double step = feed->rate / adc;
            const auto len = (double) feed->mono.size();
            for (int i = 0; i < n; ++i)
            {
                float v = 0.0f;
                if (feedPos + 1.0 < len)
                {
                    const auto i0 = (size_t) feedPos;
                    const float t = (float) (feedPos - (double) i0);
                    v = feed->mono[i0] + (feed->mono[i0 + 1] - feed->mono[i0]) * t;
                    feedPos += step;
                }
                else feedDone = true;
                l[(size_t) i] = v;
            }
            m.pushInput (l.data(), l.data(), n);
        }
        void press (int code, const char* label = nullptr)
        {
            m.kpc.button (code, true); runMs (150); m.kpc.button (code, false); runMs (700);
            if (label != nullptr) note (label);
        }
        bool waitFor (const std::vector<std::string>& any, double timeoutMs, std::string* which = nullptr)
        {
            for (double t = 0; t < timeoutMs; t += 50)
            {
                const auto s = screen();
                for (auto& a : any) if (s.find (a) != std::string::npos) { if (which) *which = a; return true; }
                runMs (50);
            }
            return false;
        }
        /** En una lista de comandos: baja con la flecha arriba hasta que la pantalla muestre `item`. */
        bool scrollTo (const std::string& item, int maxSteps = 16)
        {
            for (int i = 0; i <= maxSteps; ++i)
            {
                if (screen().find (item) != std::string::npos) return true;
                press (0x0a);
            }
            return false;
        }
    };

    /** Nombre del instrumento (12 caracteres del juego del ASR) sacado del nombre del archivo. */
    std::string nameFor (const std::string& file, int index)
    {
        std::string base = file;
        if (auto sl = base.find_last_of ("/\\"); sl != std::string::npos) base = base.substr (sl + 1);
        if (auto dot = base.find_last_of ('.'); dot != std::string::npos) base.resize (dot);
        std::string n;
        for (char c : base)
        {
            if (c >= 'a' && c <= 'z') c = (char) (c - 32);
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-') n += c;
            else if (c == '_') n += ' ';
            if (n.size() >= 12) break;
        }
        if (n.empty()) n = "SOUND " + std::to_string (index + 1);
        n.resize (12, ' ');
        return n;
    }

    /** Escribe el nombre en "NAME=xxxxxxxxxxxx": en cada posicion la flecha arriba/abajo cambia la letra
        (se comprueba en la pantalla, sin suponer el orden del juego de caracteres) y la derecha avanza. */
    void typeName (Driver& d, const std::string& name)
    {
        for (size_t k = 0; k < name.size(); ++k)
        {
            const size_t col = 5 + k;
            auto cur = [&] { const auto s = d.screen(); return col < s.size() ? s[col] : ' '; };
            const char want = name[k];
            int dir = (want == ' ' || cur() > want) ? 0x0b : 0x0a;
            for (int tries = 0; cur() != want && tries < 2; ++tries)
            {
                for (int n = 0; n < 70 && cur() != want; ++n) { d.m.kpc.button (dir, true); d.runMs (40); d.m.kpc.button (dir, false); d.runMs (60); if (k == 0 && n < 12) d.note (dir == 0x0a ? "arriba" : "abajo"); }
                dir = dir == 0x0a ? 0x0b : 0x0a;
            }
            d.m.kpc.button (0x11, true); d.runMs (150); d.m.kpc.button (0x11, false); d.runMs (300);   // siguiente letra
            if (k < 2) d.note ("derecha");
        }
    }
}

bool DiskBuilder::build (const std::vector<uint8_t>& romHi, const std::vector<uint8_t>& romLo,
                         const std::vector<uint8_t>& osDisk, const std::vector<Sound>& sounds,
                         std::vector<uint8_t>& image, std::string& report,
                         const std::function<bool (const std::string&, double)>& progress,
                         const std::function<void (const std::string&)>& log)
{
    if (sounds.empty()) { report = "No hay sonidos."; return false; }
    auto mp = std::make_unique<Asr10Machine>();
    Asr10Machine& m = *mp;
    std::string err;
    if (! m.loadRoms (romHi, romLo, err)) { report = err; return false; }
    m.reset();
    Driver d { m, log };
    auto step = [&] (const std::string& t, double f) { return ! progress || progress (t, f); };
    const int total = (int) std::min (sounds.size(), (size_t) maxSounds);

    // 1) arranque con el disco del sistema (entra cuando las EPROM piden "PLEASE INSERT DISK")
    if (! step ("Arrancando el sistema...", 0.0)) { report = "Cancelado."; return false; }
    d.runMs (2600);
    {
        const bool hfe = osDisk.size() >= 8 && std::equal (osDisk.begin(), osDisk.begin() + 8, "HXCPICFE");
        const bool ok = hfe ? m.fdc.disk.loadHfe (osDisk, err, "OS") : m.fdc.disk.loadBytes (osDisk, err, "OS");
        if (! ok) { report = "Disco del sistema: " + err; return false; }
    }
    for (int s = 0; s < 120 && d.screen().find ("FILE") == std::string::npos; ++s)
    {
        d.runMs (1000);
        if (d.screen().find ("FAILED") != std::string::npos) break;
        if (! step ("Arrancando el sistema...", 0.1 * s / 120.0)) { report = "Cancelado."; return false; }
    }
    d.note ("sistema");
    if (d.screen().find ("FILE") == std::string::npos) { report = "El sistema no arranco (" + d.screen() + ")."; return false; }

    // 2) disquete HD en blanco y FORMAT FLOPPY DISK (COMMAND + SYSTEM)
    if (! step ("Formateando el disquete...", 0.12)) { report = "Cancelado."; return false; }
    m.fdc.disk.eject();
    d.runMs (500);
    if (! m.fdc.disk.loadBytes (std::vector<uint8_t> ((size_t) 80 * 2 * 20 * 512, 0), err, "XS10 DISK")) { report = err; return false; }
    d.runMs (800);
    d.press (0x06, "COMMAND");
    d.press (0x1b, "SYSTEM");
    if (! d.scrollTo ("FORMAT FLOPPY")) { report = "No encontre FORMAT FLOPPY DISK (" + d.screen() + ")."; return false; }
    d.press (0x23, "format: ENTER");
    for (int k = 0; k < 6; ++k)   // preguntas de confirmacion hasta que empieza a formatear
    {
        const auto s = d.screen();
        if (s.find ("FORMAT") != std::string::npos && (s.find ("ING") != std::string::npos || s.find ("COMPLETE") != std::string::npos)) break;
        d.press (0x23, "format: confirmar");
    }
    if (! d.waitFor ({ "COMPLETE", "FORMATTED", "DONE" }, 240000)) { report = "El formateo no termino (" + d.screen() + ")."; return false; }
    d.note ("formateado");
    d.runMs (1500);

    // 3) cada sonido: SAMPLE -> instrumento n -> ENTER (espera la senal) -> entra el sonido -> ENTER para ->
    //    ENTER (tecla raiz Do4)
    int saved = 0;
    std::string skipped;
    for (int i = 0; i < total; ++i)
    {
        const auto& snd = sounds[(size_t) i];
        if (! step ("Sampleando " + snd.name + "...", 0.2 + 0.7 * i / total)) { report = "Cancelado."; return false; }
        static const int trackCode[] = { 0x02, 0x08, 0x0e, 0x14, 0x04, 0x22, 0x1c, 0x16 };
        d.press (0x21);   // CANCEL: fuera de cualquier pregunta
        d.press (0x20, "SAMPLE");
        d.press (trackCode[i], "instrumento");
        d.runMs (800);
        d.note ("instrumento elegido");
        if (d.screen().find ("WAIT") == std::string::npos && d.screen().find ("RECORDING") == std::string::npos)
            d.press (0x23, "armar");
        if (! d.waitFor ({ "WAIT", "RECORDING" }, 3000)) { d.note ("no se armo"); skipped += snd.name + " "; continue; }
        Sound clip = snd;
        const size_t maxLen = (size_t) (maxSecondsPerSound * snd.rate);
        if (clip.mono.size() > maxLen) clip.mono.resize (maxLen);
        // un poco de silencio delante (el umbral del sampleo arranca con la senal) y detras
        clip.mono.insert (clip.mono.begin(), (size_t) (0.05 * snd.rate), 0.0f);
        clip.mono.insert (clip.mono.end(), (size_t) (0.25 * snd.rate), 0.0f);
        d.feed = &clip; d.feedPos = 0.0; d.feedAcc = 0.0; d.feedDone = false;
        while (! d.feedDone) d.runMs (20);
        d.note ("sonido entregado");
        d.press (0x23, "parar");
        d.feed = nullptr;
        if (d.waitFor ({ "ROOT KEY" }, 4000)) d.press (0x23, "raiz");
        d.runMs (800);
        ++saved;
    }
    if (saved == 0) { report = "No se pudo samplear ningun sonido (" + d.screen() + ")."; return false; }

    // 4) SAVE BANK (COMMAND + INSTRUMENT): guarda los instrumentos y un banco que los carga todos
    if (! step ("Guardando en el disquete...", 0.92)) { report = "Cancelado."; return false; }
    for (int i = 0; i < total; ++i)
    {
        static const int trackCode[] = { 0x02, 0x08, 0x0e, 0x14, 0x04, 0x22, 0x1c, 0x16 };
        d.press (0x21);
        d.press (trackCode[i], "seleccionar instrumento");   // SAVE INSTRUMENT guarda el seleccionado
        d.press (0x06, "COMMAND");
        d.press (0x0f, "INSTRUMENT");
        if (! d.scrollTo ("SAVE INSTRUMENT")) { report = "No encontre SAVE INSTRUMENT (" + d.screen() + ")."; return false; }
        d.press (0x23, "save: ENTER");
        if (d.screen().find ("NAME=") != std::string::npos) typeName (d, nameFor (sounds[(size_t) i].name, i));
        d.note ("save: nombre");
        for (int k = 0; k < 6; ++k)
        {
            const auto s = d.screen();
            if (s.find ("COMPLETED") != std::string::npos || s.find ("SAVED") != std::string::npos) break;
            if (s.find ("SAVING") != std::string::npos) { d.waitFor ({ "COMPLETED", "SAVED" }, 60000); break; }
            d.press (0x23, "save: confirmar");
        }
        d.waitFor ({ "COMPLETED", "SAVED" }, 60000);
        d.note ("guardado");
    }
    d.runMs (1500);
    image = m.fdc.disk.bytes();
    report = std::to_string (saved) + " instrumento(s) en el disquete" + (skipped.empty() ? std::string() : " (sin samplear: " + skipped + ")");
    if (progress) progress ("Listo", 1.0);
    return true;
}
}
