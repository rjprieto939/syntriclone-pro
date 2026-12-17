#include "storage/DiskImage.h"
#include <algorithm>
#include <fstream>
#include <iterator>

namespace asr10
{
bool DiskImage::loadBytes (std::vector<uint8_t> d, std::string& error, const std::string& n)
{
    ++changeSerial;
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
    const std::string n = slash == std::string::npos ? path : path.substr (slash + 1);
    if (d.size() >= 512 && std::equal (d.begin(), d.begin() + 8, "HXCPICFE")) return loadHfe (d, error, n);
    fromHfe = false;
    return loadBytes (std::move (d), error, n);
}

bool DiskImage::save (const std::string& path) const
{
    std::ofstream f (path, std::ios::binary | std::ios::trunc);
    f.write ((const char*) data.data(), (std::streamsize) data.size());
    return (bool) f;
}

bool DiskImage::loadHfe (const std::vector<uint8_t>& file, std::string& error, const std::string& n)
{
    ++changeSerial;
    // cabecera HFE v1: pistas en [9], caras en [10], codificacion en [11] (0 = MFM ISO/IBM), lista de pistas en el
    // bloque indicado por [18..19]; cada pista son bloques de 512 bytes con 256 de la cara 0 y 256 de la cara 1;
    // los bits de cada byte van del menos significativo al mas
    if (file.size() < 1024 || file[8] != 0) { error = "Imagen .hfe no compatible (solo HFE v1)."; return false; }
    const int tracks = file[9], sides = file[10];
    const size_t listOff = (size_t) (file[18] | (file[19] << 8)) * 512;
    if (tracks < 40 || sides < 1 || listOff + (size_t) tracks * 4 > file.size()) { error = "Cabecera .hfe danada."; return false; }
    struct Sec { int c, h, r; std::vector<uint8_t> d; };
    std::vector<Sec> secs;
    int maxR = 0;
    for (int t = 0; t < tracks && t < 80; ++t)
    {
        const size_t off = (size_t) (file[listOff + (size_t) t * 4] | (file[listOff + (size_t) t * 4 + 1] << 8)) * 512;
        const size_t len = (size_t) (file[listOff + (size_t) t * 4 + 2] | (file[listOff + (size_t) t * 4 + 3] << 8));
        for (int side = 0; side < sides && side < 2; ++side)
        {
            std::vector<uint8_t> bits;
            bits.reserve (len * 4);
            for (size_t i = 0; i < len / 2; ++i)
            {
                const size_t pos = off + (i / 256) * 512 + (size_t) side * 256 + (i % 256);
                if (pos >= file.size()) break;
                for (int b = 0; b < 8; ++b) bits.push_back ((uint8_t) ((file[pos] >> b) & 1));
            }
            auto byteAt = [&] (size_t cell) {   // cell = primera celda (reloj) del byte
                int v = 0;
                for (int b = 0; b < 8; ++b) v = (v << 1) | (cell + (size_t) b * 2 + 1 < bits.size() ? bits[cell + (size_t) b * 2 + 1] : 0);
                return v;
            };
            uint16_t sr = 0;
            int syncs = 0;
            int idC = -1, idH = 0, idR = 0, idN = 2;
            for (size_t i = 0; i < bits.size(); ++i)
            {
                sr = (uint16_t) ((sr << 1) | bits[i]);
                if (sr != 0x4489) { if (syncs > 0 && sr == 0) syncs = 0; continue; }
                ++syncs;
                // tres A1 seguidas: lo siguiente es la marca
                if (i + 16 < bits.size() && ((bits.size() > i + 1) ))
                {
                    uint16_t look = 0; for (int k = 1; k <= 16 && i + (size_t) k < bits.size(); ++k) look = (uint16_t) ((look << 1) | bits[i + (size_t) k]);
                    if (look == 0x4489) continue;   // viene otra A1
                }
                if (syncs < 3) { syncs = 0; continue; }
                syncs = 0;
                const size_t p = i + 1;
                const int mark = byteAt (p);
                if (mark == 0xFE)
                {
                    idC = byteAt (p + 16); idH = byteAt (p + 32); idR = byteAt (p + 48); idN = byteAt (p + 64) & 3;
                }
                else if ((mark == 0xFB || mark == 0xF8) && idC >= 0)
                {
                    const int size = 128 << idN;
                    Sec sc { idC, idH & 1, idR, std::vector<uint8_t> ((size_t) size) };
                    for (int k = 0; k < size; ++k) sc.d[(size_t) k] = (uint8_t) byteAt (p + 16 + (size_t) k * 16);
                    if (size == 512) { maxR = std::max (maxR, idR); secs.push_back (std::move (sc)); }
                    idC = -1;
                    i = p + 16 + (size_t) size * 16;
                }
            }
        }
    }
    const int sptFound = maxR >= 10 ? 20 : 10;
    std::vector<uint8_t> img ((size_t) 80 * 2 * (size_t) sptFound * 512, 0);
    int placed = 0;
    for (auto& sc : secs)
        if (sc.c < 80 && sc.r < sptFound)
        {
            std::copy (sc.d.begin(), sc.d.end(), img.begin() + (std::ptrdiff_t) ((((size_t) sc.c * 2 + (size_t) sc.h) * (size_t) sptFound + (size_t) sc.r) * 512));
            ++placed;
        }
    if (placed < 80 * 2 * sptFound / 2) { error = "No pude leer suficientes sectores del .hfe (" + std::to_string (placed) + ")."; return false; }
    if (! loadBytes (std::move (img), error, n)) return false;
    fromHfe = true;
    hfeTemplate = file;
    return true;
}

namespace
{
    uint16_t crcCcitt (uint16_t crc, uint8_t b)
    {
        crc ^= (uint16_t) (b << 8);
        for (int i = 0; i < 8; ++i) crc = (uint16_t) ((crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1);
        return crc;
    }
}

bool DiskImage::saveHfe (const std::string& path) const
{
    if (hfeTemplate.size() < 1024 || data.empty()) return false;
    std::vector<uint8_t> out = hfeTemplate;
    const int tracks = out[9], sides = out[10];
    const size_t listOff = (size_t) (out[18] | (out[19] << 8)) * 512;
    for (int t = 0; t < tracks && t < 80; ++t)
    {
        const size_t off = (size_t) (out[listOff + (size_t) t * 4] | (out[listOff + (size_t) t * 4 + 1] << 8)) * 512;
        const size_t len = (size_t) (out[listOff + (size_t) t * 4 + 2] | (out[listOff + (size_t) t * 4 + 3] << 8));
        for (int side = 0; side < sides && side < 2; ++side)
        {
            // celdas MFM de la pista (formato IBM: hueco, sincronia, A1 x3 + marca, datos, CRC)
            std::vector<uint8_t> cells;
            int prev = 0;
            auto putByte = [&] (uint8_t v) {
                for (int b = 7; b >= 0; --b)
                {
                    const int d = (v >> b) & 1;
                    cells.push_back ((uint8_t) ((prev == 0 && d == 0) ? 1 : 0));
                    cells.push_back ((uint8_t) d);
                    prev = d;
                }
            };
            auto putSync = [&] () {   // A1 con un reloj ausente: 0x4489
                for (int b = 15; b >= 0; --b) cells.push_back ((uint8_t) ((0x4489 >> b) & 1));
                prev = 1;
            };
            for (int i = 0; i < 80; ++i) putByte (0x4E);
            for (int r = 0; r < spt; ++r)
            {
                const uint8_t* sd = data.data() + ((((size_t) t * 2 + (size_t) side) * (size_t) spt + (size_t) r) * 512);
                for (int i = 0; i < 12; ++i) putByte (0x00);
                uint16_t crc = 0xFFFF;
                for (int i = 0; i < 3; ++i) { putSync(); crc = crcCcitt (crc, 0xA1); }
                const uint8_t idf[5] = { 0xFE, (uint8_t) t, (uint8_t) side, (uint8_t) r, 2 };
                for (auto v : idf) { putByte (v); crc = crcCcitt (crc, v); }
                putByte ((uint8_t) (crc >> 8)); putByte ((uint8_t) crc);
                for (int i = 0; i < 22; ++i) putByte (0x4E);
                for (int i = 0; i < 12; ++i) putByte (0x00);
                crc = 0xFFFF;
                for (int i = 0; i < 3; ++i) { putSync(); crc = crcCcitt (crc, 0xA1); }
                putByte (0xFB); crc = crcCcitt (crc, 0xFB);
                for (int i = 0; i < 512; ++i) { putByte (sd[i]); crc = crcCcitt (crc, sd[i]); }
                putByte ((uint8_t) (crc >> 8)); putByte ((uint8_t) crc);
                for (int i = 0; i < (spt == 20 ? 30 : 54); ++i) putByte (0x4E);
            }
            const size_t cellsPerSide = len / 2 * 8;
            while (cells.size() < cellsPerSide) putByte (0x4E);
            for (size_t i = 0; i < len / 2; ++i)
            {
                uint8_t v = 0;
                for (int b = 0; b < 8; ++b) if (i * 8 + (size_t) b < cells.size() && cells[i * 8 + (size_t) b]) v |= (uint8_t) (1 << b);
                const size_t pos = off + (i / 256) * 512 + (size_t) side * 256 + (i % 256);
                if (pos < out.size()) out[pos] = v;
            }
        }
    }
    std::ofstream f (path, std::ios::binary | std::ios::trunc);
    f.write ((const char*) out.data(), (std::streamsize) out.size());
    return (bool) f;
}

uint8_t* DiskImage::sector (int c, int h, int r)
{
    if (data.empty() || c < 0 || c >= 80 || h < 0 || h > 1 || r < 0 || r >= spt) return nullptr;
    return data.data() + (((size_t) c * 2 + (size_t) h) * (size_t) spt + (size_t) r) * 512;
}
}
