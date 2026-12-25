// Nucleo 80186 / NEC V50 en 16 bits, escrito para la MPC60 (80186) y la M1 (V50). Sin perifericos: la maquina pone memoria, puertos e interrupciones. Cada instancia es independiente.
#pragma once
#include <array>
#include <cstdint>
#include <functional>

namespace rom90
{
class X86
{
public:
    enum Reg { AX = 0, CX, DX, BX, SP, BP, SI, DI }; enum Seg { ES = 0, CS, SS, DS }; enum : uint16_t { CF = 1, PF = 4, AF = 16, ZF = 64, SF = 128, TF = 256, IF = 512, DF = 1024, OF = 2048 };
    explicit X86 (bool necV50) : nec (necV50) {}
    // memoria: paginas de 4 KB directas; lo que no tenga pagina va a las funciones
    std::array<uint8_t*, 256> readPage {}, writePage {}; std::function<uint8_t (uint32_t)> readOther; std::function<void (uint32_t, uint8_t)> writeOther;
    std::function<uint16_t (uint16_t port, bool wide)> in; std::function<void (uint16_t port, uint16_t value, bool wide)> out;
    std::function<bool()> testPin; std::function<int()> acknowledge;                            // con irq = true: devuelve el vector
    bool irq = false, nmi = false, halted = false;
    void map (uint32_t from, uint32_t size, uint8_t* p, bool writable) { for (uint32_t a = 0; a < size; a += 4096) { readPage[(from + a) >> 12 & 255] = p + a; writePage[(from + a) >> 12 & 255] = writable ? p + a : nullptr; } }
    void reset(); int step();                                    // una instruccion; devuelve sus ciclos
    uint64_t clock = 0; std::array<uint16_t, 8> r {}; std::array<uint16_t, 4> s {}; uint16_t ip = 0, flags = 0xf002; uint32_t unknown = 0; uint32_t at() const { return (uint32_t (s[CS]) << 4) + start; }
    uint8_t rb (uint32_t a) { a &= 0xfffff; if (const auto* p = readPage[a >> 12]) return p[a & 4095]; return readOther ? readOther (a) : 0xff; } uint16_t rw (uint32_t a) { return uint16_t (rb (a) | rb (a + 1) << 8); }
    void wb (uint32_t a, uint8_t v) { a &= 0xfffff; if (auto* p = writePage[a >> 12]) p[a & 4095] = v; else if (writeOther) writeOther (a, v); } void ww (uint32_t a, uint16_t v) { wb (a, uint8_t (v)); wb (a + 1, uint8_t (v >> 8)); }
    void interrupt (int vector); template <typename A> void state (A& a) { a (irq); a (nmi); a (halted); a (clock); a (r); a (s); a (ip); a (flags); a (shadow); }
private:
    const bool nec; uint16_t start = 0; int over = -1, rep = 0, cycles = 0; uint8_t mod = 0; uint16_t ea = 0; int eaSeg = 0; bool shadow = false;
    uint8_t fetch() { return rb ((uint32_t (s[CS]) << 4) + ip++); } uint16_t fetch16() { const uint8_t l = fetch(); return uint16_t (l | fetch() << 8); }
    uint32_t lin (int seg, uint16_t o) const { return (uint32_t (s[size_t (seg)]) << 4) + o; } uint8_t& b (int i) { return reinterpret_cast<uint8_t*> (&r[size_t (i & 3)])[i >> 2]; }
    void modrm(); uint8_t getB() { return mod >= 0xc0 ? b (mod & 7) : rb (lin (eaSeg, ea)); } void putB (uint8_t v) { if (mod >= 0xc0) b (mod & 7) = v; else wb (lin (eaSeg, ea), v); }
    uint16_t memW (uint16_t o) { return uint16_t (rb (lin (eaSeg, o)) | rb (lin (eaSeg, uint16_t (o + 1))) << 8); } uint16_t getW() { return mod >= 0xc0 ? r[mod & 7] : memW (ea); } void putW (uint16_t v) { if (mod >= 0xc0) r[mod & 7] = v; else { wb (lin (eaSeg, ea), uint8_t (v)); wb (lin (eaSeg, uint16_t (ea + 1)), uint8_t (v >> 8)); } }
    void push (uint16_t v) { r[SP] -= 2; ww (lin (SS, r[SP]), v); } uint16_t pop() { const uint16_t v = rw (lin (SS, r[SP])); r[SP] += 2; return v; }
    void set (uint16_t f, bool on) { flags = on ? flags | f : flags & uint16_t (~f); } void zspB (uint8_t v); void zspW (uint16_t v);
    uint16_t alu (int op, uint16_t a, uint16_t c, bool w); uint16_t shift (int op, uint16_t a, int n, bool w); void strings (uint8_t op); void divide (bool w, bool sign); void extra(); bool cond (int c) const; void jump (bool take) { const auto d = int8_t (fetch()); if (take) { ip = uint16_t (ip + d); cycles += 9; } }
};
}
