#pragma once
#include "core/Processing.h"

namespace syntri
{
    /** Todos los efectos nativos con dialogo, indexados por su CommandID. */
    const std::map<int, EffectDef>& getEffectRegistry();
}
