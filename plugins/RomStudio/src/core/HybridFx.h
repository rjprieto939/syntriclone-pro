// Los efectos de la MPC HYBRID: los 15 de serie de la ASR-10 (sus mismas paginas, nombres y variaciones, leidos de su sistema 3.53), los tres retardos de la MPC3000
// y los modulos de la placa EB16 de la MPC2000XL. El sonido de cada efecto es codigo propio; los buses 1, 2 y 3 reparten como en la ASR.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace hybrid
{
struct FxParam { const char* name; int lo, hi; const char* unit; int field = 0; };      // field: que numero de la pagina de la ASR es
struct FxAlgo { const char* name; const char* group; std::vector<FxParam> params; std::vector<const char*> variations; std::vector<std::vector<int>> values; int rom = 0; int find (const char*) const; };
const std::vector<FxAlgo>& fxAlgos(); int fxByName (const std::string&);
std::string fxText (const FxAlgo&, int param, const std::vector<int>& values); int fxAim (const FxAlgo&, int param, const std::vector<int>& values);      // fxAim: los MIN y MAX de la ASR (unidad %, en milesimas) van en la escala del valor que elige su DST; -1 si no es uno de ellos
std::string fxText (const FxAlgo&, int param, int value);      // el valor como lo escribe la maquina

// quien ejecuta los efectos de la ASR-10 con sus propios programas (HybridBrain.cpp). Sin los archivos de la ASR no hay, y FxUnit usa las versiones de HybridFx.cpp
struct FxChip
{
    virtual ~FxChip() = default; virtual void want (const FxAlgo&, int variation, const std::vector<int>& values) = 0; virtual void controls (float wheel, float pressure, float bend) = 0; virtual void midi (int status, int a, int b) = 0;      // notas y controles, para las fuentes de modulacion de la maquina
    virtual bool process (const float* bus, float* out) = 0;      // hilo de audio; false: todavia carga
    virtual void clear() = 0; virtual bool wait (double seconds) = 0; virtual int late() const = 0;
};
std::function<std::unique_ptr<FxChip>()>& fxChips();      // vacio si no hay
constexpr int kAsrLate = 64;      // muestras que tarda el sonido en ir y volver del chip (conversores de frecuencia incluidos)

class FxUnit
{
public:
    FxUnit(); ~FxUnit();
    void choose (int algo, int variation); void set (int param, int value); int algo() const { return now; } int variation() const { return var; } const std::vector<int>& values() const { return v; } void restore (int algo, int variation, const std::vector<int>&);
    bool on = true, insert = false, external = false; float wheel = 0;      // insert: el sonido pasa por el efecto en vez de sumarse; wheel: rueda de modulacion (0-1); external: lo procesa un VST, fuera
    void process (const float* bus, float* out);      // bus: 1L 1R 2L 2R 3L 3R
    void live (std::unique_ptr<FxChip>); bool has() const { return chip != nullptr; } bool asAsr() const { return chip != nullptr && onChip && ! external; } FxChip* asr() const { return asAsr() ? chip.get() : nullptr; } bool whole() const { return insert || asAsr(); } int late() const; float pressure = 0, bend = 0;      // live: desde ahora, los efectos de la ASR van en su chip. Como en ella, el sonido entero pasa por el efecto (whole), y llega late() muestras despues
    void clear(); void drop();      // drop: corta las colas
private:
    struct Dsp; std::unique_ptr<Dsp> d; int now = 0, var = 0; std::vector<int> v; std::unique_ptr<FxChip> chip; bool onChip = false; void tell(); int told = 0; std::array<float, 2 * 192> line {}; int lineAt = 0; bool used = false;
};

// ecualizador de tres bandas del mezclador: graves y agudos de estante, medios de campana
struct Biquad { float c[5] { 1, 0, 0, 0, 0 }, z[2][2] {}; void shape (float hz, float q, float db, int type, float rate); float run (float x, int ch) { const float y = c[0] * x + z[ch][0]; z[ch][0] = c[1] * x - c[3] * y + z[ch][1]; z[ch][1] = c[2] * x - c[4] * y; return y; } float gainAt (float hz, float rate) const; };      // type: -1 graves, 0 campana, 1 agudos
struct Eq3 { bool on = false; float low = 0, lowHz = 100, mid = 0, midHz = 1000, midQ = 0.8f, high = 0, highHz = 8000; Biquad b[3]; void update (float rate); void process (float* l, float* r, int n); bool flat() const { return low == 0 && mid == 0 && high == 0; } float dbAt (float hz, float rate) const; };
// dinamica de la salida general
struct MasterComp { bool on = false; float threshold = -12, ratio = 4, attack = 5, release = 120, makeup = 0; float gain = 1, env = 0; void process (float* lr); float reduction() const { return gain; } };
}
