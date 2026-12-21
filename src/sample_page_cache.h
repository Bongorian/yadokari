#pragma once
#include "spsc_queue.h"
#include "wav_sampler.h"

namespace groove {
// Single audio consumer, single storage producer. No file handles, waiting,
// allocation or decoding on the reader side. A WavView exposes only this object.
class SamplePageCache final : public ISampleReader {
  friend class SampleStream;
  static constexpr unsigned Frames = 2048, Pages = 8;
  // A frame index is 32 bits. Its page number fits in 21 bits, so we
  // can atomically check identity and ownership with a single compare.
  enum : unsigned { Empty = 0, Writing = 1, Ready = 2, Reading = 3 };
  static constexpr unsigned tag(unsigned number) { return (number << 2) | Ready; }
  struct Page {
    unsigned state = Empty;
    unsigned frames = 0;
    unsigned slot = 0;
    uint8_t prefetch = 0;
  };
  Page pages_[Pages]{};
  // Storage always decodes into the extra slot. No published page is
  // withdrawn while the SD card is busy, even on a short or failed read.
  float pcm_[Pages + 1][Frames * 2]{};
  unsigned spare_ = Pages, next_ = 0;
  SpscQueue<uint32_t, 65> requests_;
  SpscQueue<uint32_t, 17> demand_;
  unsigned stale_ = 0, misses_ = 0;
  uint32_t request_page_ = ~0u, retries_ = 0;
  unsigned hint_ = 0;

  bool stale() const { return __atomic_load_n(&stale_, __ATOMIC_ACQUIRE); }
  bool resident(unsigned number) const {
    for (const auto& p : pages_) {
      if ((__atomic_load_n(&p.state, __ATOMIC_ACQUIRE) & ~1u) == tag(number)) {
        return true;
      }
    }
    return false;
  }
  // Storage only. The audio callback can pin at most one page at a time.
  bool publish(unsigned number, unsigned frames) {
    for (unsigned n = 0; n < Pages; ++n) {
      unsigned index = (next_ + n) % Pages;
      Page& p = pages_[index];
      unsigned state = __atomic_load_n(&p.state, __ATOMIC_ACQUIRE);
      if ((state & 1) || !__atomic_compare_exchange_n(&p.state, &state, Writing, false, __ATOMIC_ACQ_REL,
                                                      __ATOMIC_RELAXED)) {
        continue;
      }
      unsigned retired = p.slot;
      p.slot = spare_;
      spare_ = retired;
      p.frames = frames;
      p.prefetch = 0;
      next_ = (index + 1) % Pages;
      __atomic_store_n(&p.state, tag(number), __ATOMIC_RELEASE);
      return true;
    }
    return false;
  }
  // Audio only. Repeated misses must not flood the demand queue.
  void miss(unsigned number) {
    __atomic_add_fetch(&misses_, 1, __ATOMIC_RELAXED);
    if (stale() || (request_page_ == number && (++retries_ % 512) != 0)) {
      return;
    }
    if (!demand_.push(number)) {
      return;
    }
    request_page_ = number;
    requests_.push(number + 1);
    if (number) {
      requests_.push(number - 1);
    }
  }
  void prefetch(Page& p, unsigned number, unsigned offset) {
    if (!(p.prefetch & 1) && requests_.free_space() >= 3) {
      p.prefetch |= 1;
      for (unsigned delta = 1; delta <= 3; ++delta) {
        requests_.push(number + delta);
      }
    }
    if (!(p.prefetch & 2) && offset < 128 && requests_.free_space() >= 3) {
      p.prefetch |= 2;
      for (unsigned delta = 1; delta <= 3 && number >= delta; ++delta) {
        requests_.push(number - delta);
      }
    }
  }
  template <class Copy> bool read(unsigned frame, Copy copy) {
    unsigned number = frame / Frames, offset = frame % Frames;
    if (!stale()) {
      for (unsigned n = 0; n < Pages; ++n) {
        unsigned index = (hint_ + n) % Pages;
        auto& p = pages_[index];
        unsigned expected = tag(number);
        if (__atomic_load_n(&p.state, __ATOMIC_RELAXED) != expected) {
          continue;
        }
        if (!__atomic_compare_exchange_n(&p.state, &expected, expected | 1u, false, __ATOMIC_ACQUIRE,
                                         __ATOMIC_RELAXED)) {
          continue;
        }
        bool valid = offset < p.frames;
        if (valid) {
          hint_ = index;
          copy(pcm_[p.slot] + 2 * offset, p.frames - offset);
          prefetch(p, number, offset);
        }
        __atomic_store_n(&p.state, tag(number), __ATOMIC_RELEASE);
        if (valid) {
          return true;
        }
        break;
      }
    }
    miss(number);
    return false;
  }

public:
  SamplePageCache() {
    for (unsigned i = 0; i < Pages; ++i) {
      pages_[i].slot = i;
    }
  }
  bool read_frame(uint32_t frame, unsigned ch, float& value) override {
    value = 0;
    return read(frame, [&](const float* p, unsigned) { value = p[ch ? 1 : 0]; });
  }
  bool read_stereo(uint32_t frame, float& l, float& r) override {
    l = r = 0;
    return read(frame, [&](const float* p, unsigned) {
      l = p[0];
      r = p[1];
    });
  }
  unsigned read_block(uint32_t frame, unsigned ch, float* out, unsigned count) override {
    unsigned done = 0;
    while (done < count && done <= ~frame) {
      if (!read(frame + done, [&](const float* p, unsigned available) {
            unsigned n = available < count - done ? available : count - done;
            for (unsigned i = 0; i < n; ++i) {
              out[done + i] = p[2 * i + (ch ? 1 : 0)];
            }
            done += n;
          })) {
        break;
      }
    }
    return done;
  }
  uint32_t underruns() const override { return __atomic_load_n(&misses_, __ATOMIC_RELAXED); }
};
} // namespace groove
