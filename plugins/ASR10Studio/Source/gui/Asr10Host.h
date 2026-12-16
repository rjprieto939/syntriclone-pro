#pragma once
// Anfitrion del emulador: carpeta de EPROM/OS del usuario (guardada en AppData), hilo que ejecuta la
// placa a tiempo real y puente con la interfaz. Lo usan la sala ASR de XStudio y el VST3/Standalone.
#include <JuceHeader.h>
#include "core/Asr10Machine.h"

namespace asr10
{
    struct RomSet
    {
        juce::File hi, lo;
        juce::Array<juce::File> osImages;   // .img / .hfe / .eda / .efe
        juce::String romVersion;            // "1.5b" segun el nombre
        bool complete() const { return hi.existsAsFile() && lo.existsAsFile(); }
    };

    class Asr10Host : private juce::Thread
    {
    public:
        Asr10Host();
        ~Asr10Host() override;

        /** Busca las EPROM (alta/baja, 128 KB) y los discos del sistema en la carpeta (y subcarpetas). */
        static RomSet scanFolder (const juce::File& folder);
        static juce::File settingsFile();
        static juce::File savedFolder();
        static void saveFolder (const juce::File&);

        /** Carga la carpeta y arranca la maquina. */
        bool loadFolder (const juce::File& folder, juce::String& message);
        void powerCycle();
        /** Mete una imagen de disco en la disquetera (como el usuario al meter el disquete). */
        bool insertDisk (const juce::File& image, juce::String& message);
        void ejectDisk();
        juce::String diskName() const;
        bool driveActive() { return m.fdc.activity > 0; }
        /** Disco del sistema que se mete solo al encender (el que pide "PLEASE INSERT DISK"). */
        void setBootDisk (const juce::File& f) { bootDisk = f; }
        bool isRunning() const { return running.load(); }
        const RomSet& roms() const { return romSet; }

        Asr10Machine& machine() { return m; }
        /** Saca audio de la maquina remuestreado a la frecuencia del anfitrion (un solo lector). */
        void renderAudio (float* left, float* right, int numFrames, double hostRate);
        /** Audio para samplear (del DAW o de la entrada del PC), remuestreado a la frecuencia del A/D (Asr10Machine::adcRate). */
        void feedInput (const float* left, const float* right, int numFrames, double hostRate);
        Kpc& panel() { return m.kpc; }
        juce::String status() const;
        /** Velocidad conseguida respecto al hardware (1.0 = tiempo real). */
        double speed() const { return speedRatio.load(); }

    private:
        Asr10Machine m;
        RomSet romSet;
        std::atomic<bool> running { false };
        std::atomic<double> speedRatio { 0.0 };
        juce::CriticalSection machineLock;
        juce::String lastError;
        juce::File bootDisk;
        double bootInsertAt = -1.0;
        double resPos = 1.0, inPos = 0.0;
        float inPrevL = 0, inPrevR = 0;
        std::vector<float> inTmpL, inTmpR;
        float prevL = 0, prevR = 0, curL = 0, curR = 0;
        void run() override;
    };
}
