#pragma once
#include "core/StateIO.h"
// Disquete virtual: imagen de sectores (.img de 1.6 MB HD = 80 x 2 x 20 x 512, o 800 KB DD = 80 x 2 x 10 x 512).
// Los sectores de los discos de la familia EPS se numeran desde 0.
#include <cstdint>
#include <string>
#include <vector>

namespace asr10
{
    class DiskImage
    {
    public:
        bool load (const std::string& path, std::string& error);
        bool loadBytes (std::vector<uint8_t> data, std::string& error, const std::string& name = {});
        /** Imagen HxC (.hfe v1, MFM): se decodifican las pistas a sectores. Se reconoce por la cabecera "HXCPICFE". */
        bool loadHfe (const std::vector<uint8_t>& file, std::string& error, const std::string& name = {});
        bool fromHfe = false;   // vino de un .hfe
        /** Guarda en .hfe: se usa el archivo original como plantilla (cabecera y lista de pistas) y se vuelven a
            codificar en MFM todas las pistas con los sectores actuales. */
        bool saveHfe (const std::string& path) const;
        bool save (const std::string& path) const;
        bool inserted() const { return ! data.empty(); }
        void eject() { data.clear(); ++changeSerial; }
        /** Cuenta cada disco metido o sacado: la placa lo convierte en la linea DISK CHANGE (IP1 del DUART). */
        uint32_t changeSerial = 0;
        int cylinders() const { return 80; }
        int heads() const { return 2; }
        int sectorsPerTrack() const { return spt; }
        bool highDensity() const { return spt == 20; }
        uint8_t* sector (int c, int h, int r);   // nullptr si no existe
        bool writeProtected = false;
        bool dirty = false;
        std::string name;
        const std::vector<uint8_t>& bytes() const { return data; }

        void serialize (StateIO& s)
        {
            s.tag (0x4449534B);
            s.vec (data); s.vec (hfeTemplate); s.str (name);
            s.all (spt, writeProtected, dirty, fromHfe);
        }
    private:
        std::vector<uint8_t> data;
        std::vector<uint8_t> hfeTemplate;   // archivo .hfe original
        int spt = 20;
    };
}
