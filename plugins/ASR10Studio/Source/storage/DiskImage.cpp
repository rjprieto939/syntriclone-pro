#include "storage/DiskImage.h"
#include <fstream>
#include <iterator>

namespace asr10
{
bool DiskImage::loadBytes (std::vector<uint8_t> d, std::string& error, const std::string& n)
{
    if (d.size() == 80u * 2 * 20 * 512) spt = 20;
    else if (d.size() == 80u * 2 * 10 * 512) spt = 10;
    else
    {
        error = "Imagen de disco de tamano desconocido (" + std::to_string (d.size()) + " bytes). Se esperan 1.638.400 (HD) u 819.200 (DD).";
        return false;
    }
    data = std::move (d);
    name = n;
    dirty = false;
    return true;
}

bool DiskImage::load (const std::string& path, std::string& error)
{
    std::ifstream f (path, std::ios::binary);
    if (! f) { error = "No se pudo abrir " + path; return false; }
    std::vector<uint8_t> d { std::istreambuf_iterator<char> (f), {} };
    const auto slash = path.find_last_of ("/\\");
    return loadBytes (std::move (d), error, slash == std::string::npos ? path : path.substr (slash + 1));
}

bool DiskImage::save (const std::string& path) const
{
    std::ofstream f (path, std::ios::binary | std::ios::trunc);
    f.write ((const char*) data.data(), (std::streamsize) data.size());
    return (bool) f;
}

uint8_t* DiskImage::sector (int c, int h, int r)
{
    if (data.empty() || c < 0 || c >= 80 || h < 0 || h > 1 || r < 0 || r >= spt) return nullptr;
    return data.data() + (((size_t) c * 2 + (size_t) h) * (size_t) spt + (size_t) r) * 512;
}
}
