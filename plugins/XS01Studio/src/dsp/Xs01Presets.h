// Presets de fabrica del XS-01: banco A (valores del usuario) y banco B (disenos propios).
#pragma once
#include "dsp/Xs01Engine.h"
#include <vector>

namespace xs01
{
struct Preset { const char* name; Params p; };
inline constexpr int kBankSize = 12;
const char* bankName (int bank);
const std::vector<Preset>& presets();   // 24: 0-11 banco A, 12-23 banco B
}
