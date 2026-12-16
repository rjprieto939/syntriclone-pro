#pragma once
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
        bool save (const std::string& path) const;
        bool inserted() const { return ! data.empty(); }
        void eject() { data.clear(); }
        int cylinders() const { return 80; }
        int heads() const { return 2; }
        int sectorsPerTrack() const { return spt; }
        bool highDensity() const { return spt == 20; }
        uint8_t* sector (int c, int h, int r);   // nullptr si no existe
        bool writeProtected = false;
        bool dirty = false;
        std::string name;
        const std::vector<uint8_t>& bytes() const { return data; }

    private:
        std::vector<uint8_t> data;
        int spt = 20;
    };
}
