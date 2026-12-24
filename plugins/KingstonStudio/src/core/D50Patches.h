// Patches de la D-50: los toca el motor de sintesis LA del XS-50 (con las ondas de tu ROM si estan) y se guardan como muestra de tres zonas
#pragma once
#include "core/Samples.h"

namespace kingston
{
class D50Patches
{
public:
    D50Patches();                                                    // los 64 disenados para el XS-50 y las campanas de la Kingston
    static int ownCount();
    bool setRoms (const std::vector<std::vector<uint8_t>>& files);   // sistema + dos PCM
    int addSysex (const std::vector<uint8_t>& syx);                  // bancos .syx de una D-50: los de fabrica u otros
    std::string group (size_t i) const;              // en que lista sale
    std::vector<std::string> names() const;
    static bool isPatch (const std::string& source) { return source.rfind ("D50P/", 0) == 0; }
    bool render (const std::string& source, Sample& out) const;      // "D50P/Nombre"
private:
    struct Impl; std::shared_ptr<Impl> d;
};
// el banco de siempre mas los sonidos "D50P/" que pide el proyecto (para herramientas y pruebas)
std::shared_ptr<const SampleBank> bankWithD50 (const Project& p);
}
