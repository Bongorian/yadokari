#pragma once
#include "alloc_policy.h"
#include "spsc_queue.h"
#include "wav_sampler.h"

namespace groove {
// Single audio consumer, single storage producer. No file handles, waiting,
// allocation or decoding on the reader side. A WavView exposes only this object.
class SamplePageCache final : public ISampleReader {
  friend class SampleStream;
  static constexpr unsigned Frames = 2048, Small = 8, Medium = 64, Large = 128, Pages = 192;
  // Keep the opening usable even when the recorder is reserving the
  // file and the first storage turn cannot run for several seconds.
  static constexpr unsigned Prefix = 96, Ahead = 72;
  static_assert(Prefix + Ahead + 3 < Pages, "leave space for reverse playback");
  static_assert(32 + Ahead + 3 < Large && 32 + 24 + 3 < Medium);
  // A frame index is 32 bits. Its page number fits in 21 bits, so we
  // can atomically check identity and ownership with a single compare.
  enum : unsigned { Empty = 0, Writing = 1, Ready = 2, Reading = 3 };
  static constexpr unsigned tag(unsigned number) { return (number << 2) | Ready; }
  struct Page {
    unsigned state = Empty;
    unsigned frames = 0;
    float* pcm = nullptr;
    uint8_t prefetch = 0;
  };
  Page pages_[Pages]{};
  // Storage always decodes into the extra slot. No published page is
  // withdrawn while the SD card is busy, even on a short or failed read.
  struct StereoPage { float pcm[Frames * 2]; };
  StereoPage local_[Small + 1]{};
  StereoPage* extra_ = nullptr;
  float* spare_ = local_[Small].pcm;
  unsigned capacity_ = Small, next_ = 0;
  // Only the storage owner changes capacity, before publishing the WavView.
  // The prefix survives the rotating window, including transport restarts.
  void extend(unsigned frames) {
    constexpr unsigned sizes[] = {Pages, Large, Medium};
    for (unsigned size : sizes) {
      if (frames < size * Frames || !allocation_admitted(sizeof(StereoPage) * (size - Small))) continue;
      extra_ = alloc_array<StereoPage>(size - Small);
      if (!extra_) continue;
      for (unsigned i = Small; i < size; ++i) pages_[i].pcm = extra_[i - Small].pcm;
      capacity_ = size;
      return;
    }
  }
  unsigned ahead() const { return capacity_ >= Large ? Ahead : 24; }
  unsigned prefix() const { return capacity_ == Pages ? Prefix : extra_ ? 32 : 0; }
  // A single latest position cancels obsolete long read-ahead after a seek.
  // The audio owner never enqueues a full window of speculative requests.
  unsigned position_ = ~0u, last_ = ~0u;
  void position(unsigned number) {
    if (extra_ && last_ != number) {
      last_ = number;
      __atomic_store_n(&position_, number, __ATOMIC_RELEASE);
    }
  }
  SpscQueue<uint32_t, 65> requests_;
  SpscQueue<uint32_t, 17> demand_;
  unsigned stale_ = 0, misses_ = 0;
  uint32_t request_page_ = ~0u, retries_ = 0;
  unsigned hint_ = 0;

  bool stale() const { return __atomic_load_n(&stale_, __ATOMIC_ACQUIRE); }
  bool resident(unsigned number) const {
    for (unsigned i = 0; i < capacity_; ++i) {
      const auto& p = pages_[i];
      if ((__atomic_load_n(&p.state, __ATOMIC_ACQUIRE) & ~1u) == tag(number)) {
        return true;
      }
    }
    return false;
  }
  // Storage only. The audio callback can pin at most one page at a time.
  bool publish(unsigned number, unsigned frames) {
    for (unsigned n = 0; n < capacity_; ++n) {
      unsigned index = next_++;
      if (next_ == capacity_) {
        next_ = prefix();
      }
      Page& p = pages_[index];
      unsigned state = __atomic_load_n(&p.state, __ATOMIC_ACQUIRE);
      if ((state & 1) || !__atomic_compare_exchange_n(&p.state, &state, Writing, false, __ATOMIC_ACQ_REL,
                                                      __ATOMIC_RELAXED)) {
        continue;
      }
      float* retired = p.pcm;
      p.pcm = spare_;
      spare_ = retired;
      p.frames = frames;
      p.prefetch = 0;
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
      position(number);
      unsigned first = number < prefix() ? number : hint_;
      for (unsigned n = 0; n < capacity_; ++n) {
        unsigned index = first + n;
        if (index >= capacity_) index -= capacity_;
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
          copy(p.pcm + 2 * offset, p.frames - offset);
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
    for (unsigned i = 0; i < Small; ++i) {
      pages_[i].pcm = local_[i].pcm;
    }
  }
  ~SamplePageCache() override { delete[] extra_; }
  SamplePageCache(const SamplePageCache&) = delete;
  SamplePageCache& operator=(const SamplePageCache&) = delete;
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
