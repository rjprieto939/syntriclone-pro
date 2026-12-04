#include "seq/PluginSafety.h"
#if JUCE_WINDOWS
 #include <windows.h>
#endif

namespace syntri::pluginsafety
{
using namespace juce;

#if JUCE_WINDOWS && defined (_MSC_VER)
// Sin objetos con destructor en esta funcion: requisito de __try/__except.
bool call (void (*fn) (void*), void* ctx) noexcept
{
    __try { fn (ctx); return true; }
    __except (GetExceptionCode() == EXCEPTION_STACK_OVERFLOW ? EXCEPTION_CONTINUE_SEARCH : EXCEPTION_EXECUTE_HANDLER) { return false; }
}
#else
bool call (void (*fn) (void*), void* ctx) noexcept { fn (ctx); return true; }
#endif

namespace
{
    File& marker() { static File f; return f; }
    CriticalSection& markerLock() { static CriticalSection c; return c; }
    int& depth() { static int d = 0; return d; }
}

void setMarkerFile (const File& f) { marker() = f; }

Marker::Marker (const String& action, const PluginDescription& d)
{
    if (! MessageManager::existsAndIsCurrentThread()) return;   // solo en el hilo de mensajes (no en el de audio)
    const ScopedLock sl (markerLock());
    if (marker() == File()) return;
    active = true;
    if (depth()++ == 0)
        marker().replaceWithText (action + "|" + d.name + "|" + d.fileOrIdentifier + "|" + d.pluginFormatName);
}

Marker::~Marker()
{
    if (! active) return;
    const ScopedLock sl (markerLock());
    if (--depth() == 0) marker().deleteFile();
}

String takeLastCrash()
{
    const ScopedLock sl (markerLock());
    if (marker() == File() || ! marker().existsAsFile()) return {};
    auto s = marker().loadFileAsString();
    marker().deleteFile();
    return s;
}
}
