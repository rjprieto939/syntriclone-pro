// Prueba de extremo a extremo del host VST3: escanear, cargar, procesar, latencia y estado.
#include <JuceHeader.h>
#include "core/PluginHost.h"

using namespace juce;
using namespace syntri;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::cout << (ok ? "[ OK ] " : "[FAIL] ") << what << std::endl;
    if (! ok) ++failures;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    if (argc < 2) { std::cout << "uso: SyntriHostTests <ruta al .vst3>" << std::endl; return 2; }
    const File pluginFile (File::getCurrentWorkingDirectory().getChildFile (String (CharPointer_UTF8 (argv[1]))));

    PropertiesFile::Options o;
    o.applicationName = "SyntriHostTests";
    o.filenameSuffix = ".settings";
    o.folderName = "SyntriHostTests";
    PropertiesFile props (o);
    PluginHost host (props);
    check (host.getFormatNames().contains ("VST3"), "Formato VST3 disponible");

    OwnedArray<PluginDescription> found;
    for (auto* f : host.formats.getFormats())
        if (f->getName() == "VST3")
            host.known.scanAndAddFile (pluginFile.getFullPathName(), true, found, *f);
    check (found.size() == 1, "Escaneo encuentra el plugin (" + String (found.size()) + ") en " + pluginFile.getFullPathName());
    if (found.isEmpty()) return 1;

    PluginRack rack (host, "test");
    rack.prepare (44100.0, 512);
    String err;
    check (rack.add (*found[0], err), "Cargar el plugin en el rack " + err);
    check (! rack.isEmpty() && rack.getSlotName (0) == "SyntriTestGain", "Nombre del plugin en el rack");

    // Proceso fuera de linea: ganancia 0.5 y latencia de 64 muestras compensada
    AudioBuffer<float> b (2, 44100);
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int ch = 0; ch < 2; ++ch)
            b.setSample (ch, i, (float) std::sin (0.01 * i));
    AudioBuffer<float> orig (b);
    check (rack.processOffline (b, 44100.0, nullptr), "Proceso fuera de linea");
    float maxErr = 0.0f;
    for (int i = 0; i < b.getNumSamples(); ++i)
        maxErr = jmax (maxErr, std::abs (b.getSample (0, i) - orig.getSample (0, i) * 0.5f));
    check (maxErr < 1.0e-5f, "Ganancia aplicada y latencia compensada (error " + String (maxErr, 8) + ")");

    // Proceso en tiempo real (bloques del dispositivo)
    AudioBuffer<float> rt (2, 512);
    rt.clear();
    rt.setSample (0, 0, 1.0f);
    rack.process (rt, 512);
    check (std::abs (rt.getSample (0, 64) - 0.5f) < 1.0e-6f, "Proceso en tiempo real (impulso retrasado 64 muestras a -6 dB)");

    // Bypass
    rack.setBypassed (0, true);
    check (rack.isEmpty(), "Bypass desactiva el rack");
    rack.setBypassed (0, false);

    // Estado serializado -> nuevo rack
    const auto state = rack.toString();
    PluginRack rack2 (host, "copia");
    rack2.prepare (44100.0, 512);
    StringArray errors;
    rack2.fromString (state, errors);
    check (errors.isEmpty() && rack2.size() == 1, "Restaurar rack desde su estado " + errors.joinIntoString (";"));
    AudioBuffer<float> rt2 (2, 512);
    rt2.clear();
    rt2.setSample (0, 0, 1.0f);
    rack2.process (rt2, 512);
    check (std::abs (rt2.getSample (0, 64) - 0.5f) < 1.0e-6f, "El rack restaurado procesa igual (estado del parametro conservado)");

    rack.closeEditors();
    std::cout << std::endl << (failures == 0 ? "TODAS LAS PRUEBAS DEL HOST PASARON" : String (failures) + " PRUEBAS FALLARON") << std::endl;
    return failures == 0 ? 0 : 1;
}
