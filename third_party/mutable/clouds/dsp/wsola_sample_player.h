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
// WSOLA playback.

#ifndef CLOUDS_DSP_WSOLA_SAMPLE_PLAYER_H_
#define CLOUDS_DSP_WSOLA_SAMPLE_PLAYER_H_

#include <algorithm>

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "stmlib/stmlib.h"
#include "stmlib/dsp/units.h"

#include "clouds/dsp/audio_buffer.h"
#include "clouds/dsp/correlator.h"
#include "clouds/dsp/frame.h"
#include "clouds/dsp/window.h"
#include "clouds/dsp/parameters.h"
#include "clouds/resources.h"

namespace clouds {

const int32_t kMaxWSOLASize = 4096;

using namespace stmlib;

class WSOLASamplePlayer {
 public:
  WSOLASamplePlayer() { }
  ~WSOLASamplePlayer() { }
  
  void Init(
      Correlator* correlator,
      int32_t num_channels) {
    correlator_ = correlator;
    num_channels_ = num_channels;

    pitch_ = 0.0f;
    position_ = 0.0f;
    smoothed_pitch_ = 0.0f;

    windows_[0].Init();
    windows_[1].Init();

    next_pitch_ratio_ = 1.0f;
    correlator_loaded_ = true;
    staged_words_ = 0;
    search_source_ = 0;
    search_target_ = 0;
    
    window_size_ = kMaxWSOLASize / 2;
    env_phase_ = 0.0f;
    env_phase_increment_ = 0.5f;
    elapsed_ = 0;
  }
  
  template<Resolution resolution>
  void Play(
      const AudioBuffer<resolution>* buffer,
      const Parameters& parameters,
      float* out,
      size_t size) {
    elapsed_++;
    if (parameters.trigger) {
      env_phase_ = 0.0f;
      env_phase_increment_ = 1.0f / static_cast<float>(elapsed_);
      CONSTRAIN(env_phase_increment_, 0.0001f, 0.1f);
      elapsed_ = 0;
    }
    env_phase_ += env_phase_increment_;
    if (env_phase_ >= 1.0f) {
      env_phase_ = 1.0;
    }
    position_ = parameters.position;
    position_ += (1.0f - env_phase_) * (1.0f - position_);
    
    pitch_ = parameters.pitch;
    size_factor_ = parameters.size;
    
    if (windows_[0].done() && windows_[1].done()) {
      windows_[1].MarkAsRegenerated();
      ScheduleAlignedWindow(buffer, &windows_[0]);
    }
    
    while (size--) {
      // Sum the two windows.
      std::fill(&out[0], &out[kMaxNumChannels], 0);
      for (int32_t i = 0; i < 2; ++i) {
        windows_[i].OverlapAdd(buffer, out, num_channels_);
      }

      // Regenerate expired windows.
      for (int32_t i = 0; i < 2; ++i) {
        if (windows_[i].needs_regeneration()) {
          windows_[i].MarkAsRegenerated();
          ScheduleAlignedWindow(buffer, &windows_[1 - i]);
          windows_[1 - i].OverlapAdd(buffer, out, num_channels_);
        }
      }
      out += 2;
    }
  }
  
  void DiscardStagedSearch() { staged_words_ = 0; }

  // After Play the next search geometry and recorded input are both final.
  // In split rendering half the sign-packing work can run in the other USB
  // quantum. Keep it private until Prepare commits to the same layout.
  template<Resolution resolution>
  void StageSearch(const AudioBuffer<resolution>* buffer) {
    if (correlator_loaded_ || staged_words_) return;
    const int32_t increment = SearchIncrement();
    const int32_t target_samples = SampleCount(window_size_ * 2, increment);
    staged_words_ = (target_samples * 3 / 4) / 32;
    PackChannels(buffer, increment, search_target_ - window_size_, 0,
                 staged_words_ * 32, staged_target_);
  }

  template<Resolution resolution>
  void LoadCorrelator(const AudioBuffer<resolution>* buffer) {
    if (correlator_loaded_) return;
    const int32_t increment = SearchIncrement();
    const int32_t samples = SampleCount(window_size_, increment);
    const int32_t target_samples = SampleCount(window_size_ * 2, increment);
    PackChannels(buffer, increment, search_source_, 0, samples, correlator_->source());
    uint32_t* target = correlator_->destination();
    for (int32_t w = 0; w < staged_words_; ++w) target[w] = staged_target_[w];
    PackChannels(buffer, increment, search_target_ - window_size_, staged_words_ * 32,
                 target_samples, target + staged_words_);
    correlator_->StartSearch((samples + 31) & ~31,
        search_target_ - window_size_ + (window_size_ >> 1), increment);
    staged_words_ = 0;
    correlator_loaded_ = true;
  }

  // Sample ordinals are relative to the same fixed-point phase origin in
  // both quanta. Start at a whole output word; zero-pad only the final word.
  template<int32_t channels, Resolution resolution>
  static void PackSigns(const AudioBuffer<resolution>* buffer, int32_t increment,
                        int32_t source, int32_t begin, int32_t end, uint32_t* dest) {
    if (source < 0) source += buffer->size();
    int32_t phase = begin * increment;
    while (begin < end) {
      const int32_t n = std::min(end - begin, 32);
      const int32_t first = source + (phase >> 16);
      const int32_t last = source + ((phase + (n - 1) * increment) >> 16);
      const int32_t span = last - first + 2;
      const bool positive = buffer[0].ReadZOH(first, 0) > 0.0f;
      uint32_t word = 0;
      if (span <= 128 && buffer[0].HasOneSign(first, span, positive)
          && (channels == 1 || buffer[1].HasOneSign(first, span, positive))) {
        word = positive ? UINT32_MAX : 0;
        phase += n * increment;
      } else {
        for (int32_t i = 0; i < n; ++i, phase += increment) {
          const int32_t index = source + (phase >> 16);
          const uint16_t frac = static_cast<uint16_t>(phase);
          float sample = buffer[0].ReadLinear(index, frac);
          if (channels == 2) sample += buffer[1].ReadLinear(index, frac);
          word = (word << 1) | uint32_t(sample > 0.0f);
        }
      }
      *dest++ = word << (32 - n);
      begin += n;
    }
  }

 private:
  static int32_t SampleCount(int32_t size, int32_t increment) {
    return ((size << 16) + increment - 1) / increment;
  }
  int32_t SearchIncrement() const {
    float stride = window_size_ / 2048.0f;
    CONSTRAIN(stride, 1.0f, 2.0f);
    return static_cast<int32_t>((stride * 65536.0f)
        * (next_pitch_ratio_ < 1.25f ? 1.25f : next_pitch_ratio_));
  }
  template<Resolution resolution>
  void PackChannels(const AudioBuffer<resolution>* buffer, int32_t increment,
                    int32_t source, int32_t begin, int32_t end, uint32_t* dest) {
    if (num_channels_ == 1) PackSigns<1>(buffer, increment, source, begin, end, dest);
    else PackSigns<2>(buffer, increment, source, begin, end, dest);
  }

  template<Resolution resolution>
  void ScheduleAlignedWindow(
      const AudioBuffer<resolution>* buffer,
      Window* window) {
    int32_t next_window_position = correlator_->best_match();
    correlator_loaded_ = false;
    staged_words_ = 0;
    window->Start(
        buffer->size(),
        next_window_position - (window_size_ >> 1),
        window_size_,
        static_cast<uint32_t>(next_pitch_ratio_ * 65536.0f));
    
    float pitch_error = pitch_ - smoothed_pitch_;
    float pitch_error_sign = pitch_error < 0.0f ? -1.0 : 1.0;
    pitch_error *= pitch_error_sign;
    if (pitch_error >= 12.0f) {
      pitch_error = 12.0f;
    }
    smoothed_pitch_ += pitch_error * pitch_error_sign;
    float pitch_ratio = SemitonesToRatio(smoothed_pitch_);
    float inv_pitch_ratio = SemitonesToRatio(-smoothed_pitch_);
    next_pitch_ratio_ = pitch_ratio;
    
    float size_factor = SemitonesToRatio((size_factor_ - 1.0f) * 60.0f);
    int32_t new_window_size = static_cast<int32_t>(size_factor * kMaxWSOLASize);
    if (abs(new_window_size - window_size_) > 64) {
      int32_t error = (new_window_size - window_size_) >> 5;
      new_window_size = window_size_ + error;
      window_size_ = new_window_size - (new_window_size % 4);
    }
    
    // The center offset of the window we want to mix in.
    int32_t limit = buffer->size();
    limit -= static_cast<int32_t>(2.0f * window_size_ * inv_pitch_ratio);
    limit -= 2 * window_size_;
    if (limit < 0) {
      limit = 0;
    }
    
    float position = position_;
    int32_t target_position = buffer->head();
    target_position -= static_cast<int32_t>(limit * position);
    target_position -= window_size_;
    
    search_source_ = next_window_position;
    search_target_ = target_position;
  }
  
  Correlator* correlator_;

  Window windows_[2];

  int32_t window_size_;
  int32_t num_channels_;
  
  float pitch_;
  float smoothed_pitch_;
  float position_;
  float size_factor_;
  
  float next_pitch_ratio_;
  bool correlator_loaded_;
  int32_t staged_words_;
  // Target span <= 2 * kMaxWSOLASize and the sampling step is at least 1.
  uint32_t staged_target_[kMaxWSOLASize * 3 / (2 * 32)];
  int32_t search_source_;
  int32_t search_target_;
  
  float env_phase_;
  float env_phase_increment_;
  int32_t elapsed_;
  
  DISALLOW_COPY_AND_ASSIGN(WSOLASamplePlayer);
};

}  // namespace clouds

#endif  // CLOUDS_DSP_WSOLA_SAMPLE_PLAYER_H_
