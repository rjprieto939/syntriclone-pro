#include "gui/Asr10Host.h"

namespace asr10
{
using namespace juce;

Asr10Host::Asr10Host() : Thread ("ASR10 CPU") {}

Asr10Host::~Asr10Host()
{
    stopThread (3000);
}

File Asr10Host::settingsFile()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("ASR10-Studio").getChildFile ("settings.xml");
}

File Asr10Host::savedFolder()
{
    if (auto x = parseXML (settingsFile()))
        return File (x->getStringAttribute ("romFolder"));
    return {};
}

void Asr10Host::saveFolder (const File& f)
{
    XmlElement x ("ASR10STUDIO");
    if (auto old = parseXML (settingsFile())) x = *old;
    x.setAttribute ("romFolder", f.getFullPathName());
    settingsFile().getParentDirectory().createDirectory();
    x.writeTo (settingsFile());
}

RomSet Asr10Host::scanFolder (const File& folder)
{
    RomSet r;
    if (! folder.isDirectory()) return r;
    for (const auto& e : RangedDirectoryIterator (folder, true, "*", File::findFiles))
    {
        const auto f = e.getFile();
        const auto n = f.getFileName().toLowerCase();
        const auto ext = f.getFileExtension().toLowerCase();
        if ((ext == ".bin" || ext == ".rom") && f.getSize() > 0 && f.getSize() <= 0x80000)
        {
            const bool isHi = n.contains ("hi") || n.contains ("upper") || n.contains ("_u") || n.contains ("even");
            const bool isLo = n.contains ("lo") || n.contains ("lower") || n.contains ("_l") || n.contains ("odd");
            if (isHi && ! r.hi.existsAsFile()) r.hi = f;
            else if (isLo && ! r.lo.existsAsFile()) r.lo = f;
            if (n.contains ("1.5")) r.romVersion = "1.5";
            else if (n.contains ("1.0")) r.romVersion = "1.0";
        }
        else if (ext == ".img" || ext == ".hfe" || ext == ".eda" || ext == ".efe" || ext == ".ede")
            r.osImages.add (f);
    }
    // si los nombres no lo dicen: dos .bin del mismo tamano
    if (! r.complete())
    {
        Array<File> bins;
        for (const auto& e : RangedDirectoryIterator (folder, true, "*.bin", File::findFiles)) bins.add (e.getFile());
        if (bins.size() == 2 && bins[0].getSize() == bins[1].getSize()) { r.hi = bins[0]; r.lo = bins[1]; }
    }
    return r;
}

bool Asr10Host::insertDisk (const File& image, String& message)
{
    MemoryBlock mb;
    if (! image.loadFileAsData (mb)) { message = "No se pudo leer " + image.getFullPathName(); return false; }
    std::vector<uint8_t> d ((const uint8_t*) mb.getData(), (const uint8_t*) mb.getData() + mb.getSize());
    std::string err;
    const ScopedLock sl (machineLock);
    if (! m.fdc.disk.loadBytes (std::move (d), err, image.getFileName().toStdString()))
    {
        message = String (err) + (image.hasFileExtension ("hfe") ? "\nLas imagenes .hfe llegan mas adelante: usa la .img del mismo disco." : String());
        return false;
    }
    message = "Disco: " + image.getFileName();
    return true;
}

void Asr10Host::ejectDisk()
{
    const ScopedLock sl (machineLock);
    m.fdc.disk.eject();
}

String Asr10Host::diskName() const
{
    return m.fdc.disk.inserted() ? String (m.fdc.disk.name) : String();
}

bool Asr10Host::loadFolder (const File& folder, String& message)
{
    auto set = scanFolder (folder);
    if (! set.complete())
    {
        message = "No encontre las dos EPROM (alta y baja) en " + folder.getFullPathName()
                + ".\nNombres esperados como asr-65e0-hi-1.5b.bin y asr-648c-lo-1.5b.bin.";
        return false;
    }
    MemoryBlock hb, lb;
    set.hi.loadFileAsData (hb);
    set.lo.loadFileAsData (lb);
    std::vector<uint8_t> hi ((const uint8_t*) hb.getData(), (const uint8_t*) hb.getData() + hb.getSize());
    std::vector<uint8_t> lo ((const uint8_t*) lb.getData(), (const uint8_t*) lb.getData() + lb.getSize());
    stopThread (3000);
    {
        const ScopedLock sl (machineLock);
        std::string err;
        if (! m.loadRoms (hi, lo, err))
        {
            message = String (err);
            return false;
        }
        m.traceUnknown = false;
        m.reset();
    }
    romSet = set;
    saveFolder (folder);
    if (! bootDisk.existsAsFile())
        for (auto& f : set.osImages)
            if (f.hasFileExtension ("img") && (f.getFileName().contains ("3.5") || bootDisk == File())) bootDisk = f;
    bootInsertAt = 2600.0;   // ms de maquina: el disco entra cuando ya pide "INSERT DISK"
    message = "EPROM " + set.hi.getFileName() + " + " + set.lo.getFileName()
            + (set.osImages.isEmpty() ? String() : "  ·  " + String (set.osImages.size()) + " discos del sistema");
    running = true;
    startThread (Priority::high);
    return true;
}

void Asr10Host::powerCycle()
{
    if (! romSet.complete()) return;
    stopThread (3000);
    {
        const ScopedLock sl (machineLock);
        m.fdc.disk.eject();
        m.reset();
    }
    bootInsertAt = 2600.0;
    running = true;
    startThread (Priority::high);
}

String Asr10Host::status() const
{
    if (! romSet.complete()) return "Sin EPROM: elige la carpeta con tus EPROM y discos del sistema";
    return String (CharPointer_UTF8 ("ROM ")) + (romSet.romVersion.isNotEmpty() ? romSet.romVersion : String ("?"))
         + "  ·  CPU 68302 a " + String (speed() * 100.0, 0) + " %";
}

void Asr10Host::run()
{
    // la placa corre a 16 MHz: se ejecutan trozos de 2 ms y se espera al reloj real
    constexpr int sliceMs = 2;
    constexpr int cyclesPerSlice = (int) (Mc68302::clockHz / 1000 * sliceMs);
    auto next = Time::getMillisecondCounterHiRes();
    double windowStart = next, emulated = 0.0;
    while (! threadShouldExit())
    {
        {
            const ScopedLock sl (machineLock);
            m.run (cyclesPerSlice);
        }
        emulated += sliceMs;
        if (bootInsertAt >= 0.0 && (double) m.totalCycles() / (Mc68302::clockHz / 1000.0) >= bootInsertAt)
        {
            bootInsertAt = -1.0;
            String msg;
            if (bootDisk.existsAsFile() && ! m.fdc.disk.inserted()) insertDisk (bootDisk, msg);
        }
        next += sliceMs;
        const double now = Time::getMillisecondCounterHiRes();
        const double wait = next - now;
        if (wait >= 1.0) Thread::sleep ((int) wait);
        else if (wait < -100.0) next = now;   // si se atrasa mucho no intenta recuperar
        if (now - windowStart >= 500.0)
        {
            speedRatio = jmin (1.0, emulated / (now - windowStart));   // 1.0 = tiempo real
            windowStart = now;
            emulated = 0.0;
        }
    }
    running = false;
}

void Asr10Host::renderAudio (float* left, float* right, int numFrames, double hostRate)
{
    if (! running.load() || hostRate <= 0)
    {
        std::fill (left, left + numFrames, 0.0f);
        std::fill (right, right + numFrames, 0.0f);
        return;
    }
    // interpolacion lineal entre muestras del OTTO (su frecuencia depende de las voces activas)
    const double step = (double) m.audioRate() / hostRate;
    for (int i = 0; i < numFrames; ++i)
    {
        while (resPos >= 1.0)
        {
            prevL = curL; prevR = curR;
            float l, r;
            if (m.readAudio (&l, &r, 1) == 1) { curL = l; curR = r; }
            resPos -= 1.0;
        }
        const float t = (float) resPos;
        left[i] = prevL + (curL - prevL) * t;
        right[i] = prevR + (curR - prevR) * t;
        resPos += step;
    }
}

void Asr10Host::feedInput (const float* left, const float* right, int numFrames, double hostRate)
{
    if (! running.load() || hostRate <= 0 || numFrames <= 0) return;
    const double step = hostRate / Asr10Machine::adcRate;
    inTmpL.clear(); inTmpR.clear();
    // interpolacion lineal: inPos recorre el bloque de entrada en pasos de 1/adcRate s
    while (inPos < (double) numFrames)
    {
        const int i = (int) inPos;
        const float t = (float) (inPos - i);
        const float l0 = i == 0 ? inPrevL : left[i - 1], r0 = i == 0 ? inPrevR : right[i - 1];
        inTmpL.push_back (l0 + (left[i] - l0) * t);
        inTmpR.push_back (r0 + (right[i] - r0) * t);
        inPos += step;
    }
    inPos -= numFrames;
    inPrevL = left[numFrames - 1]; inPrevR = right[numFrames - 1];
    m.pushInput (inTmpL.data(), inTmpR.data(), (int) inTmpL.size());
}
}
