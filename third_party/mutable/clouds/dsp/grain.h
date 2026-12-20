// Copyright 2014 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// 
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// 
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
// 
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// -----------------------------------------------------------------------------
//
// Single grain synthesis.

#ifndef CLOUDS_DSP_GRAIN_H_
#define CLOUDS_DSP_GRAIN_H_

#include "stmlib/stmlib.h"

#include "stmlib/dsp/dsp.h"

#include "clouds/dsp/audio_buffer.h"

#include "clouds/resources.h"

namespace clouds {

enum GrainQuality {
  GRAIN_QUALITY_LOW,
  GRAIN_QUALITY_MEDIUM,
  GRAIN_QUALITY_HIGH
};

class Grain {
 public:
  Grain() { }
  ~Grain() { }

  void Init() {
    active_ = false;
    envelope_phase_ = 2.0f;
  }

  void Start(
      int32_t pre_delay,
      int32_t buffer_size,
      int32_t start,
      int32_t width,
      int32_t phase_increment,
      float window_shape,
      float gain_l,
      float gain_r,
      GrainQuality recommended_quality) {
    pre_delay_ = pre_delay;
    width_ = width;
    first_sample_ = (start + buffer_size) % buffer_size;
    phase_increment_ = phase_increment;
    phase_ = 0;
    envelope_phase_ = 0.0f;
    envelope_phase_increment_ = 2.0f / static_cast<float>(width);
    if (window_shape >= 0.5f) {
      envelope_smoothness_ = (window_shape - 0.5f) * 2.0f;
      envelope_slope_ = 0.0f;
    } else {
      envelope_smoothness_ = 0.0f;
      envelope_slope_ = 0.5f / (window_shape + 0.01f);
    }
    active_ = true;
    gain_l_ = gain_l;
    gain_r_ = gain_r;
    recommended_quality_ = recommended_quality;
  }
  
  template<bool use_lut_for_envelope, GrainQuality quality>
  inline size_t RenderEnvelope(float* destination, size_t size) {
    const float increment = envelope_phase_increment_;
    const float smoothness = envelope_smoothness_;
    const float slope = envelope_slope_;

    float* const first = destination;
    float phase = envelope_phase_;
    while (size--) {
      float gain = phase;
      gain = gain >= 1.0f ? 2.0f - gain : gain;
      if (use_lut_for_envelope) {
        if (quality == GRAIN_QUALITY_HIGH) {
          const float window = stmlib::Interpolate(lut_window, gain, 4096.0f);
          gain += smoothness * (window - gain);
        }
      } else {
        if (quality >= GRAIN_QUALITY_MEDIUM) {
          gain *= slope;
          if (gain >= 1.0f) gain = 1.0f;
        }
      }
      phase += increment;
      if (phase >= 2.0f) {
        active_ = false;
        break;
      }
      *destination++ = gain;
    }
    envelope_phase_ = phase;
    return size_t(destination - first);
  }
  
  template<int32_t num_channels, GrainQuality quality, Resolution resolution>
  inline void OverlapAdd(
      const AudioBuffer<resolution>* buffer,
      float* destination,
      float* envelope,
      size_t size) {
    if (!active_) {
      return;
    }
    // Rendering is done on 32-sample long blocks. The pre-delay allows grains
    // to start at arbitrary samples within a block, rather than at block
    // boundaries.
    const size_t skipped = std::min(size_t(pre_delay_), size);
    pre_delay_ -= int32_t(skipped);
    destination += 2 * skipped;
    size -= skipped;
#if defined(__aarch64__)
    // Keep a complete mono half-block in registers. The last phase is
    // checked before writing anything so the scalar tail still owns the
    // exact sample at which the grain stops.
    if constexpr (num_channels == 1 && resolution == RESOLUTION_16_BIT) {
      if (size == 16 && phase_increment_ == 65536 &&
          (quality != GRAIN_QUALITY_HIGH || envelope_smoothness_ == 0.0f)) {
        int32_t index = first_sample_ + (phase_ >> 16) + (quality == GRAIN_QUALITY_HIGH);
        const int32_t ring = buffer[0].size();
        if (index >= ring) index -= ring;
        if (index + 16 <= ring) {
          const float step = envelope_phase_increment_;
          float phase = envelope_phase_;
          float32x4_t phases[4];
          if ((width_ & (width_ - 1)) == 0) {
            // For power-of-two widths every phase is an exact binary fraction.
            const float32x4_t offsets = {0.f, 1.f, 2.f, 3.f};
            phases[0] = offsets * step + phase;
            for (int i = 1; i < 4; ++i) phases[i] = phases[i-1] + 4.f * step;
            phase += 16.f * step;
          } else {
            // Preserve all intermediate float roundings for arbitrary widths.
            for (int i = 0; i < 4; ++i) {
              const float a = phase, b = a + step, c = b + step, d = c + step;
              phases[i] = float32x4_t{a, b, c, d};
              phase = d + step;
            }
          }
          if (phase < 2.f) {
            for (int i = 0; i < 4; ++i) {
              float32x4_t gain = vminq_f32(phases[i], 2.f - phases[i]);
              if (quality >= GRAIN_QUALITY_MEDIUM && envelope_smoothness_ == 0.f)
                gain = vminq_f32(gain * envelope_slope_, vdupq_n_f32(1.f));
              const float32x4_t x = buffer[0].ReadFour16(index + 4*i) * gain;
              auto out = vld2q_f32(destination + 8*i);
              out.val[0] += x * gain_l_;
              out.val[1] += x * gain_r_;
              vst2q_f32(destination + 8*i, out);
            }
            envelope_phase_ = phase;
            phase_ += 16 * 65536;
            return;
          }
        }
      }
    }
#endif
    const size_t count = envelope_smoothness_ == 0.0f
        ? RenderEnvelope<false, quality>(envelope, size)
        : RenderEnvelope<true, quality>(envelope, size);

    auto mix = [&](float l, float r, float* out) {
      if (num_channels == 1) {
        out[0] += l * gain_l_;
        out[1] += l * gain_r_;
      } else {
        out[0] += l * gain_l_ + r * (1.0f - gain_r_);
        out[1] += r * gain_r_ + l * (1.0f - gain_l_);
      }
    };
    if (phase_increment_ == 65536) {
      // A grain starts at phase zero and keeps its increment until it ends.
      // At integer phase Hermite returns its second tap; linear/ZOH the first.
      int32_t index = first_sample_ + (phase_ >> 16) + (quality == GRAIN_QUALITY_HIGH);
      const int32_t ring = buffer[0].size();
      if (index >= ring) index -= ring;
      size_t remaining = count;
      while (remaining) {
        const size_t run = std::min(remaining, size_t(ring - index));
        size_t i = 0;
#if defined(__aarch64__)
        // Lanes are successive frames of one grain. Keep the summation
        // order across grains and never load across the ring boundary.
        if constexpr (num_channels == 1 && resolution == RESOLUTION_16_BIT) {
          for (; i + 4 <= run; i += 4) {
            const float32x4_t x = buffer[0].ReadFour16(index + i) *
                vld1q_f32(envelope + i);
            float32x4x2_t out = vld2q_f32(destination + 2 * i);
            out.val[0] += x * gain_l_;
            out.val[1] += x * gain_r_;
            vst2q_f32(destination + 2 * i, out);
          }
        }
#endif
        for (; i < run; ++i) {
          const float l = buffer[0].ReadStored(index + i) * envelope[i];
          const float r = num_channels == 2 ? buffer[1].ReadStored(index + i) * envelope[i] : 0.0f;
          mix(l, r, destination + 2 * i);
        }
        index = 0;
        destination += 2 * run;
        envelope += run;
        remaining -= run;
      }
      phase_ += int32_t(count) * 65536;
    } else {
      int32_t phase = phase_;
      for (size_t i = 0; i < count; ++i) {
        const int32_t index = first_sample_ + (phase >> 16);
        const auto read = [&](unsigned channel) {
          return buffer[channel].template Read<InterpolationMethod(quality)>(
              index, phase & 65535) * envelope[i];
        };
        mix(read(0), num_channels == 2 ? read(1) : 0.0f, destination + 2 * i);
        phase += phase_increment_;
      }
      phase_ = phase;
    }
  }
  
  inline bool active() { return active_; }
  
  inline GrainQuality recommended_quality() const {
    return recommended_quality_;
  }

 private:
  int32_t first_sample_;
  int32_t width_;
  int32_t phase_;
  int32_t phase_increment_;
  int32_t pre_delay_;

  float envelope_smoothness_;
  float envelope_slope_;
  float envelope_phase_;
  float envelope_phase_increment_;

  float gain_l_;
  float gain_r_;

  bool active_;
  
  GrainQuality recommended_quality_;

  DISALLOW_COPY_AND_ASSIGN(Grain);
};

}  // namespace clouds

#endif  // CLOUDS_DSP_GRAIN_H_
