#pragma once
#include "rings/resources.h"
#include "stmlib/dsp/dsp.h"
namespace groove {
// The modal stiffness and damping tables contain both inclusive endpoints.
inline float resonator_table_lookup(const float* table, float value) {
 return value >= 1.0f ? table[256] : stmlib::Interpolate(table, value, 256.0f);
}
}
