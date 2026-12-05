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
// Search for stretch/shift splicing points by maximizing correlation.
// Correlation is computed by XOR-ing the bit sign of samples - this allows
// 32 samples to be matched in one single XOR operation.

#ifndef CLOUDS_DSP_CORRELATOR_H_
#define CLOUDS_DSP_CORRELATOR_H_

#include "stmlib/stmlib.h"
#if defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace clouds {
  
class Correlator {
 public:
  Correlator() { }
  ~Correlator() { }
  
  void Init(uint32_t* source, uint32_t* destination);

  void StartSearch(int32_t size, int32_t offset, int32_t increment);
  
  inline int32_t best_match() const {
    return offset_ + (best_match_ * (increment_ >> 4) >> 12);
  }

  inline void EvaluateSomeCandidates() {
    if (done_) return;
    const int32_t available = size_ - candidate_;
    const int32_t quota = (size_ >> 2) + 16;
    int32_t remaining = available < quota ? available : quota;
    const int32_t end = candidate_ + remaining;
    const int32_t bits = size_ & ~31;
    if (bits && best_score_ < uint32_t(bits)) {
      EvaluateUniformReference(end, bits);
    }
    // No later candidate can improve a perfect match. Still expose exactly
    // the original number of candidates at this Prepare boundary.
    if (best_score_ == uint32_t(bits)) candidate_ = end;
    remaining = end - candidate_;
#if defined(__aarch64__)
    // Four neighbouring bit shifts share every input load. Keep a lane per
    // candidate and visit the candidates in order to preserve tie breaking.
    while (remaining >= 4) {
      const int32_t shift = candidate_ & 31;
      if (shift > 28) {
        EvaluateNextCandidate();
        --remaining;
        continue;
      }
      const uint32_t* target = destination_ + (candidate_ >> 5);
      const int32x4_t shifts = {shift, shift + 1, shift + 2, shift + 3};
      const int32x4_t right = vsubq_s32(shifts, vdupq_n_s32(32));
      uint32x4_t scores = vdupq_n_u32(0);
      for (int32_t i = 0; i < (size_ >> 5); ++i) {
        const uint32x4_t aligned = vorrq_u32(
            vshlq_u32(vdupq_n_u32(target[i]), shifts),
            vshlq_u32(vdupq_n_u32(target[i + 1]), right));
        const uint32x4_t equal = vmvnq_u32(veorq_u32(vdupq_n_u32(source_[i]), aligned));
        const uint8x16_t bits = vcntq_u8(vreinterpretq_u8_u32(equal));
        scores = vpadalq_u16(scores, vpaddlq_u8(bits));
      }
      uint32_t score[4];
      vst1q_u32(score, scores);
      for (int32_t j = 0; j < 4; ++j) {
        if (score[j] > best_score_) {
          best_match_ = candidate_ + j;
          best_score_ = score[j];
        }
      }
      candidate_ += 4;
      remaining -= 4;
    }
#endif
    while (remaining-- > 0) EvaluateNextCandidate();
    done_ = candidate_ >= size_;
  }

  void EvaluateNextCandidate();

  inline uint32_t* source() { return source_; }
  inline uint32_t* destination() { return destination_; }
  inline int32_t candidate() { return candidate_; }

  inline bool done() { return done_; }
  
 private:
  void EvaluateUniformReference(int32_t end, int32_t bits) {
    const uint32_t reference = source_[0];
    if (reference != 0 && reference != UINT32_MAX) return;
    const int32_t words = bits / 32;
    for (int32_t i = 1; i < words; ++i)
      if (source_[i] != reference) return;

    // Every offset matches a sliding count of one sign. Compute the first
    // score, then replace only the departing and arriving bits.
    const uint32_t* window = destination_ + candidate_ / 32;
    const unsigned shift = unsigned(candidate_) & 31;
    uint32_t score = 0;
    for (int32_t i = 0; i < words; ++i) {
      uint32_t aligned = window[i] << shift;
      if (shift) aligned |= window[i + 1] >> (32 - shift);
      score += __builtin_popcount(~(reference ^ aligned));
    }
    while (candidate_ < end) {
      if (score > best_score_) {
        best_score_ = score;
        best_match_ = candidate_;
        if (score == uint32_t(bits)) break;
      }
      const int32_t word = candidate_ / 32;
      const unsigned bit = 31 - (unsigned(candidate_) & 31);
      // Matching a zero subtracts a one when a one enters the window.
      const uint32_t remove = (destination_[word] ^ ~reference) >> bit;
      const uint32_t add = (destination_[word + words] ^ ~reference) >> bit;
      score += (add & 1u) - (remove & 1u);
      ++candidate_;
    }
  }

  uint32_t* source_;
  uint32_t* destination_;
  
  int32_t offset_;
  int32_t increment_;
  int32_t size_;
  int32_t candidate_;

  uint32_t best_score_;
  int32_t best_match_;
  
  int32_t trace_;
  
  bool done_;
  
  DISALLOW_COPY_AND_ASSIGN(Correlator);
};

}  // namespace clouds

#endif  // CLOUDS_DSP_CORRELATOR_H_
