#pragma once
#include "fm6_state.h"
namespace groove {
// Fixed storage: all vendor tables are initialized before the DSP owner runs.
class Fm6Voice {
public:
 // Includes padding to the engine SIMD alignment. Verified against Fm6Dsp at compile time.
 static constexpr unsigned storage_bytes=1776;
private:
 alignas(16) unsigned char storage_[storage_bytes]{};
public:
 Fm6Voice();~Fm6Voice();
 Fm6Voice(const Fm6Voice&)=delete;Fm6Voice& operator=(const Fm6Voice&)=delete;
 static void prepare_tables();
 void init(unsigned rate);
 void trigger(float hz,unsigned velocity,const Fm6State& state);
 void parameters(const float* values);
 float next(float hz,bool gate);
 bool active()const;
};
}
