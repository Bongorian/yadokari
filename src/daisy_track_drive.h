#pragma once
#include "Effects/overdrive.h"

namespace groove {
// The exposed DRIVE control keeps an exact dry bypass at zero. DaisySP's
// Overdrive is the wet processor, shared by left and right (it is stateless).
class DaisyTrackDrive {
 public:
  DaisyTrackDrive() { dsp_.Init(); }
  float process(float input, float amount) {
    if (amount <= 0.0f) return input;
    prepare(amount);
    return mix(input, amount);
  }
  void process_stereo(float& left, float& right, float amount) {
    if (amount <= 0.0f) return;
    prepare(amount);
    // Centred mono voices feed both sides equally. Overdrive has no
    // channel history, so one transfer evaluation is sufficient.
    const bool mono = __builtin_memcmp(&left, &right, sizeof(float)) == 0;
    left = mix(left, amount);
    right = mono ? left : mix(right, amount);
  }
 private:
  void prepare(float amount) {
    if (amount - cached_ > 0.001f || cached_ - amount > 0.001f) {
      // Upstream 1.0 drives its output compensation to a loud endpoint.
      dsp_.SetDrive(0.5f + amount * 0.45f);
      cached_ = amount;
    }
  }
  float mix(float input, float amount) {
    return input + (dsp_.ProcessInline(input) - input) * amount;
  }
  daisysp::Overdrive dsp_;
  float cached_ = -1.0f;
};
}
