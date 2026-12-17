#include "storage/ScsiBus.h"
#include <algorithm>
#include <cstring>

#if defined(_WIN32)
 #define xs_fseek _fseeki64
 #define xs_ftell _ftelli64
#else
 #define xs_fseek fseeko
 #define xs_ftell ftello
#endif

namespace asr10
{
// rutas UTF-8 tambien en Windows (fopen de la CRT usa la pagina de codigos local)
static std::FILE* openUtf8 (const std::string& path, const char* mode)
{
   #if defined(_WIN32)
    std::wstring w;
    for (size_t i = 0; i < path.size();)
    {
        uint32_t c = (uint8_t) path[i++];
        int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        if (extra) c &= (0x3F >> extra);
        while (extra-- > 0 && i < path.size()) c = (c << 6) | ((uint8_t) path[i++] & 0x3F);
        if (c >= 0x10000) { c -= 0x10000; w += (wchar_t) (0xD800 + (c >> 10)); w += (wchar_t) (0xDC00 + (c & 0x3FF)); }
        else w += (wchar_t) c;
    }
    std::wstring m (mode, mode + std::strlen (mode));
    return _wfopen (w.c_str(), m.c_str());
   #else
    return std::fopen (path.c_str(), mode);
   #endif
}

// ===================================================================== disco (imagen)
std::unique_ptr<ScsiTarget> ScsiTarget::open (const std::string& path, Kind kind, std::string& err)
{
    std::FILE* f = nullptr;
    bool ro = kind == CdRom;
    if (! ro) f = openUtf8 (path, "r+b");
    if (f == nullptr) { f = openUtf8 (path, "rb"); ro = true; }
    if (f == nullptr) { err = "no se puede abrir " + path; return nullptr; }
    auto t = std::unique_ptr<ScsiTarget> (new ScsiTarget());
    t->f = f; t->path = path; t->kind = kind; t->readOnly = ro;
    t->blockSize = kind == CdRom ? 2048 : 512;
    xs_fseek (f, 0, SEEK_END);
    t->bytes = (uint64_t) xs_ftell (f);
    return t;
}

ScsiTarget::~ScsiTarget() { if (f != nullptr) std::fclose (f); }

static void be24 (uint8_t* p, uint32_t v) { p[0] = (uint8_t) (v >> 16); p[1] = (uint8_t) (v >> 8); p[2] = (uint8_t) v; }
static void be32 (uint8_t* p, uint32_t v) { p[0] = (uint8_t) (v >> 24); be24 (p + 1, v); }

uint8_t ScsiTarget::execute (const uint8_t* c, const std::vector<uint8_t>* out, std::vector<uint8_t>& in, uint32_t& needOut)
{
    in.clear(); needOut = 0;
    const uint8_t op = c[0];
    if (op != 0x03) { senseKey = 0; asc = 0; }
    auto trim = [&in] (size_t n) { if (in.size() > n) in.resize (n); };
    auto lba6 = [&] { return (uint64_t) (((c[1] & 0x1F) << 16) | (c[2] << 8) | c[3]); };
    auto lba10 = [&] { return (uint64_t) (((uint32_t) c[2] << 24) | ((uint32_t) c[3] << 16) | ((uint32_t) c[4] << 8) | c[5]); };
    switch (op)
    {
        case 0x00: case 0x01: case 0x0B: case 0x2B: case 0x16: case 0x17: case 0x1B: case 0x1D: case 0x1E: case 0x2F: case 0x35:
            return 0;   // TEST UNIT READY, REZERO, SEEK, RESERVE/RELEASE, START/STOP, DIAGNOSTIC, PREVENT, VERIFY, SYNC
        case 0x03:      // REQUEST SENSE
            in.assign (18, 0); in[0] = 0x70; in[2] = senseKey; in[7] = 10; in[12] = asc;
            trim (c[4] ? c[4] : 4); senseKey = asc = 0;
            return 0;
        case 0x04:      // FORMAT UNIT: la imagen ya es el medio
            return readOnly ? fail (0x07, 0x27) : 0;
        case 0x12:      // INQUIRY
        {
            in.assign (36, ' ');
            in[0] = kind == CdRom ? 0x05 : 0x00;
            in[1] = kind == CdRom ? 0x80 : 0x00;
            in[2] = 2; in[3] = 2; in[4] = 31; in[5] = in[6] = in[7] = 0;
            std::memcpy (&in[8], "XSTUDIO ", 8);
            std::memcpy (&in[16], kind == CdRom ? "XS10 CD-ROM     " : "XS10 HARD DISK  ", 16);
            std::memcpy (&in[32], "1.0 ", 4);
            trim (c[4]);
            return 0;
        }
        case 0x25:      // READ CAPACITY
            in.assign (8, 0);
            be32 (&in[0], blocks() ? (uint32_t) std::min<uint64_t> (blocks() - 1, 0xFFFFFFFFu) : 0);
            be32 (&in[4], blockSize);
            return 0;
        case 0x1A:      // MODE SENSE(6): cabecera + descriptor de bloque (+ paginas 1, 3, 4)
        {
            const int page = c[2] & 0x3F;
            in.assign (12, 0);
            in[2] = readOnly ? 0x80 : 0x00; in[3] = 8;
            be24 (&in[5], (uint32_t) std::min<uint64_t> (blocks(), 0xFFFFFF));
            be24 (&in[9], blockSize);
            auto add = [&] (int code) {
                std::vector<uint8_t> p;
                if (code == 1) { p.assign (12, 0); p[0] = 1; p[1] = 10; }
                else if (code == 3) { p.assign (24, 0); p[0] = 3; p[1] = 22; p[11] = 63; p[12] = (uint8_t) (blockSize >> 8); p[13] = (uint8_t) blockSize; }
                else if (code == 4) { p.assign (24, 0); p[0] = 4; p[1] = 22; be24 (&p[2], (uint32_t) (blocks() / (16 * 63) + 1)); p[5] = 16; }
                in.insert (in.end(), p.begin(), p.end());
            };
            if (page == 0x3F) { add (1); add (3); add (4); }
            else if (page == 1 || page == 3 || page == 4) add (page);
            else if (page != 0) return fail (0x05, 0x24);
            in[0] = (uint8_t) (in.size() - 1);
            trim (c[4]);
            return 0;
        }
        case 0x15:      // MODE SELECT(6): solo la longitud de bloque
            if (out == nullptr) { needOut = c[4]; return 0; }
            if (out->size() >= 12 && (*out)[3] >= 8)
            {
                const uint32_t bl = ((uint32_t) (*out)[9] << 16) | ((uint32_t) (*out)[10] << 8) | (*out)[11];
                if (bl == 256 || bl == 512 || bl == 1024 || bl == 2048) blockSize = bl;
            }
            return 0;
        case 0x08: case 0x28:   // READ(6) / READ(10)
        {
            const uint64_t lba = op == 0x08 ? lba6() : lba10();
            const uint32_t n = op == 0x08 ? (c[4] ? c[4] : 256u) : (uint32_t) ((c[7] << 8) | c[8]);
            if (lba + n > blocks()) return fail (0x05, 0x21);
            in.resize ((size_t) n * blockSize);
            xs_fseek (f, (long long) (lba * blockSize), SEEK_SET);
            if (n && std::fread (in.data(), 1, in.size(), f) != in.size()) { in.clear(); return fail (0x03, 0x11); }
            reads += n;
            return 0;
        }
        case 0x0A: case 0x2A: case 0x2E:   // WRITE(6) / WRITE(10) / WRITE AND VERIFY
        {
            const uint64_t lba = op == 0x0A ? lba6() : lba10();
            const uint32_t n = op == 0x0A ? (c[4] ? c[4] : 256u) : (uint32_t) ((c[7] << 8) | c[8]);
            if (readOnly) return fail (0x07, 0x27);
            if (lba + n > blocks()) return fail (0x05, 0x21);
            if (out == nullptr) { needOut = n * blockSize; return 0; }
            xs_fseek (f, (long long) (lba * blockSize), SEEK_SET);
            if (n && std::fwrite (out->data(), 1, (size_t) n * blockSize, f) != (size_t) n * blockSize) return fail (0x03, 0x0C);
            std::fflush (f);
            writes += n;
            return 0;
        }
        case 0x43:      // READ TOC: una pista de datos
            if (kind != CdRom) return fail (0x05, 0x20);
            in.assign (20, 0); in[1] = 18; in[2] = 1; in[3] = 1; in[5] = 0x14; in[6] = 1; in[13] = 0x14; in[14] = 0xAA;
            be32 (&in[16], (uint32_t) (bytes / 2048));
            trim ((size_t) ((c[7] << 8) | c[8]));
            return 0;
        default:
            return fail (0x05, 0x20);   // ILLEGAL REQUEST
    }
}

// ===================================================================== WD33C93
void Wd33c93::reset()
{
    regs.fill (0); addr = 0; aux = 0; pending.clear(); buf.clear(); pos = 0; count = 0; sel = -1; phase = Idle; statusByte = 0;
}

void Wd33c93::interrupt (uint8_t code)
{
    pending.push_back (code);
    if ((aux & auxInt) == 0) nextInterrupt();
}

void Wd33c93::nextInterrupt()
{
    if (pending.empty()) return;
    regs[0x17] = pending.front();
    pending.pop_front();
    aux |= auxInt;
}

void Wd33c93::updateDbr()
{
    aux &= (uint8_t) ~auxDbr;
    if (! dmaMode() && (phase == DataIn || phase == DataOut) && pos < buf.size()) aux |= auxDbr;
}

uint8_t Wd33c93::read (int reg)
{
    if (reg == 0) return aux;
    switch (addr)
    {
        case 0x19: return dataRead();                  // DATA (sin autoincremento)
        case 0x18: return regs[0x18];                  // COMMAND
        case 0x17:                                     // SCSI STATUS: leerlo baja INTRQ
        {
            const uint8_t v = regs[0x17];
            aux &= (uint8_t) ~auxInt;
            nextInterrupt();
            addr = (uint8_t) ((addr + 1) & 0x1F);
            return v;
        }
        default:
        {
            const uint8_t v = regs[addr];
            addr = (uint8_t) ((addr + 1) & 0x1F);
            return v;
        }
    }
}

void Wd33c93::write (int reg, uint8_t v)
{
    if (reg == 0) { addr = (uint8_t) (v & 0x1F); return; }
    switch (addr)
    {
        case 0x18: regs[0x18] = v; command (v); return;    // COMMAND (sin autoincremento)
        case 0x19: dataWrite (v); return;
        case 0x17: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F: break;   // solo lectura
        default: regs[addr] = v; break;
    }
    if (addr == 0x12 || addr == 0x13 || addr == 0x14)
        count = ((uint32_t) regs[0x12] << 16) | ((uint32_t) regs[0x13] << 8) | regs[0x14];
    addr = (uint8_t) ((addr + 1) & 0x1F);
}

uint8_t Wd33c93::dataRead()
{
    ++activity;
    if (phase != DataIn || pos >= buf.size()) return 0;
    const uint8_t v = buf[pos++];
    if (log && ((pos % 65536) == 0 || (pos > 589824 && (pos % 512) == 0))) log ("  leidos " + std::to_string (pos));
    if (count) setCount (count - 1);
    if (pos >= buf.size()) complete (statusByte); else updateDbr();
    return v;
}

void Wd33c93::dataWrite (uint8_t v)
{
    ++activity;
    if (phase != DataOut || pos >= buf.size()) return;
    buf[pos++] = v;
    if (count) setCount (count - 1);
    if (pos >= buf.size()) dataOutComplete(); else updateDbr();
}

void Wd33c93::pumpDma (const std::function<bool (uint8_t*, int, bool)>& idma, const std::function<bool()>& armed)
{
    if (! dmaMode() || (phase != DataIn && phase != DataOut) || pos >= buf.size() || ! armed()) return;
    // a la velocidad del bus no importa: un bloque cada vez que el IDMA esta listo (como la disquetera)
    const int n = (int) std::min<size_t> (512, buf.size() - pos);
    if (! idma (buf.data() + pos, n, phase == DataIn)) return;
    pos += (uint32_t) n;
    activity += (uint32_t) n;
    setCount (count > (uint32_t) n ? count - (uint32_t) n : 0);
    if (pos >= buf.size()) { if (phase == DataIn) complete (statusByte); else dataOutComplete(); }
}

void Wd33c93::dataOutComplete()
{
    std::vector<uint8_t> in; uint32_t need = 0;
    const uint8_t st = target[(size_t) sel]->execute (cdb.data(), &buf, in, need);
    complete (st);
}

void Wd33c93::complete (uint8_t status)
{
    if (log) log ("  completo st " + std::to_string (status));
    phase = Idle; buf.clear(); pos = 0;
    aux &= (uint8_t) ~(auxBsy | auxCip | auxDbr);
    regs[0x0F] = status;   // tras Select-and-Transfer, TARGET LUN guarda el byte de estado
    regs[0x10] = 0x60;     // COMMAND PHASE: comando completo
    interrupt (0x16);      // Select-and-Transfer terminado con exito
    interrupt (0x85);      // y la desconexion del destino
}

void Wd33c93::command (uint8_t c)
{
    if (log && (c & 0x7F) != 0x08 && (c & 0x7F) != 0x09) log ("comando " + std::to_string (c));
    switch (c & 0x7F)
    {
        case 0x00:   // RESET: interrupcion 0x00 (o 0x01 con el modo avanzado, OWN ID bit 3)
            pending.clear(); phase = Idle; buf.clear(); pos = 0; aux = 0;
            interrupt ((regs[0x00] & 0x08) ? 0x01 : 0x00);
            break;
        case 0x01:   // ABORT
            if (log) log ("  ABORT en " + std::to_string (pos) + " de " + std::to_string (buf.size()));
            phase = Idle; buf.clear(); pos = 0; aux &= (uint8_t) ~(auxBsy | auxCip | auxDbr);
            interrupt (0x22);
            break;
        case 0x02: case 0x03: break;   // ASSERT ATN / NEGATE ACK
        case 0x04:   // DISCONNECT
            phase = Idle; buf.clear(); pos = 0; aux &= (uint8_t) ~(auxBsy | auxCip | auxDbr);
            interrupt (0x85);
            break;
        case 0x06: case 0x07:   // SELECT con/sin ATN: exito (0x11) o tiempo agotado (0x42)
        {
            const int id = regs[0x15] & 7;
            interrupt (target[(size_t) id] && id != (regs[0x00] & 7) ? 0x11 : 0x42);
            break;
        }
        case 0x08: case 0x09: selectAndTransfer(); break;
        default: interrupt (0x40); break;   // comando no valido
    }
}

void Wd33c93::selectAndTransfer()
{
    ++activity;
    sel = regs[0x15] & 7;   // DESTINATION ID
    count = ((uint32_t) regs[0x12] << 16) | ((uint32_t) regs[0x13] << 8) | regs[0x14];
    if (! target[(size_t) sel] || sel == (regs[0x00] & 7)) { regs[0x10] = 0; interrupt (0x42); return; }
    std::memcpy (cdb.data(), &regs[0x03], 12);   // CDB1..CDB12
    std::vector<uint8_t> in; uint32_t need = 0;
    const uint8_t st = target[(size_t) sel]->execute (cdb.data(), nullptr, in, need);
    if (log)
    {
        char b[160]; std::snprintf (b, sizeof b, "id%d cdb %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x -> st %02x in %zu out %u count %u %s",
                                    sel, cdb[0], cdb[1], cdb[2], cdb[3], cdb[4], cdb[5], cdb[6], cdb[7], cdb[8], cdb[9], st, in.size(), need, count, dmaMode() ? "DMA" : "pio");
        log (b);
    }
    aux |= auxBsy | auxCip;
    pos = 0;
    if (st == 0 && need > 0) { phase = DataOut; buf.assign (need, 0); statusByte = 0; updateDbr(); return; }
    if (! in.empty())
    {
        if (count && in.size() > count) in.resize (count);
        phase = DataIn; buf.swap (in); statusByte = st; updateDbr(); return;
    }
    complete (st);
}
}
