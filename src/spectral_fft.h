#pragma once
#include "../third_party/pffft/include/pffft/pffft.h"
#include <math.h>
namespace groove {
// The plan and window are immutable after control-side construction. Each
// transform receives its own aligned data and scratch, including on hosts
// that render several engines concurrently.
class SpectralFft256 {
 static constexpr unsigned size=256;
 PFFFT_Setup* plan_;
 float window_[size];
 SpectralFft256():plan_(pffft_new_setup(size,PFFFT_REAL)){
  for(unsigned i=0;i<size;++i)window_[i]=.5f-.5f*cosf(6.283185307f*i/size);
 }
 ~SpectralFft256(){pffft_destroy_setup(plan_);}
public:
 SpectralFft256(const SpectralFft256&)=delete;
 SpectralFft256& operator=(const SpectralFft256&)=delete;
 static const SpectralFft256& prepared(){static const SpectralFft256 plan;return plan;}
 bool ready()const{return plan_!=nullptr;}
 const float* window()const{return window_;}
 void transform(float* bins,float* work,pffft_direction_t direction)const{
  pffft_transform_ordered(plan_,bins,bins,work,direction);
 }
};
}
