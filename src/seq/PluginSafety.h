#pragma once
#include <JuceHeader.h>

/** Proteccion frente a plugins de terceros que se caen: en Windows cada llamada arriesgada (cargar,
    escanear, abrir la ventana, preparar, procesar) se hace dentro de un manejador de excepciones
    estructuradas, asi un fallo del plugin no cierra la aplicacion. Ademas una "marca" en disco
    registra que plugin se estaba usando: si la aplicacion se cierra igualmente, al volver a abrirla
    se sabe cual fue y se desactiva. */
namespace syntri::pluginsafety
{
    /** Ejecuta fn protegido. false si el plugin provoco un fallo (excepcion o acceso invalido). */
    bool call (void (*fn) (void*), void* ctx) noexcept;

    template <typename F>
    bool guarded (F&& f) noexcept
    {
        struct Ctx { F* f; bool ok; } ctx { &f, true };
        const bool ok = call ([] (void* p) {
            auto* c = static_cast<Ctx*> (p);
            try { (*c->f)(); }
            catch (...) { c->ok = false; }
        }, &ctx);
        return ok && ctx.ok;
    }

    /** Archivo de marca (se fija al arrancar). */
    void setMarkerFile (const juce::File&);
    /** Marca RAII: "estoy haciendo <accion> con <plugin>"; se borra al terminar bien. */
    class Marker
    {
    public:
        Marker (const juce::String& action, const juce::PluginDescription&);
        ~Marker();
    private:
        bool active = false;
    };
    /** Si la ultima sesion se cerro durante una llamada a un plugin, devuelve "accion|nombre|archivo" y borra la marca. */
    juce::String takeLastCrash();
}
