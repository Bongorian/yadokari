#pragma once
#include "sample_page_cache.h"
#include "project.h"
#include "file_access.h"
namespace groove {
// Only the file-service owner can open a stream, refresh its revision or
// publish decoded pages. DSP receives a pointer to the separate PCM reader.
class SampleStream {
  static constexpr unsigned Frames = SamplePageCache::Frames;
  IFileAccess& files_;
  char path_[160]{};
  FileRevision revision_{};
  bool revision_available_ = false;
  WavView format_{};
  uint64_t offset_ = 0;
  SamplePageCache cache_;
  // At most three adjacent pages per physical transfer. Keep the same
  // page budget for fair sharing between recording and the readers.
  static constexpr unsigned Batch = 3;
  uint8_t bytes_[Batch * Frames * 8]{};
  unsigned service_checks_ = 0;
  unsigned window_ = ~0u, ahead_ = 0;
  bool lookahead(unsigned& number) {
    const auto page = __atomic_load_n(&cache_.position_, __ATOMIC_ACQUIRE);
    if (page == ~0u) {
      return false;
    }
    if (page != window_) {
      // Continue from the next unexamined page during forward playback.
      // Seeking or restarting invalidates the previous window.
      ahead_ = page > window_ && page - window_ < ahead_ ? ahead_ - (page - window_) : 1;
      window_ = page;
    }
    if (ahead_ > cache_.ahead()) {
      return false;
    }
    number = page + ahead_++;
    return true;
  }
  uint64_t page_reads_ = 0, page_bytes_ = 0, page_failures_ = 0, transfers_ = 0;
  bool fetch(uint32_t number, FileReadSession* session = nullptr, unsigned limit = 1) {
    uint64_t first = uint64_t(number) * Frames;
    if (first >= format_.frames) {
      return false;
    }
    if (cache_.resident(number)) {
      return true;
    }
    if (!current()) {
      return false;
    }
    unsigned pages = 1;
    while (cache_.prefix() && pages < Batch && pages < limit &&
           first + pages * Frames < format_.frames && !cache_.resident(number + pages))
      ++pages;
    unsigned count = unsigned(format_.frames - first);
    if (count > pages * Frames) count = pages * Frames;
    unsigned stride = wav_frame_bytes(format_), got = 0;
    if (session) {
      session->begin(path_);
    }
    bool ok = files_.read(path_, offset_ + first * stride, bytes_, count * stride, got) &&
              got == count * stride && current();
    if (ok) {
      WavView v = format_;
      v.data = bytes_;
      v.frames = count;
      v.reader = nullptr;
      for (unsigned n = 0; n < pages && ok; ++n) {
        auto* output = cache_.spare_;
        const unsigned start = n * Frames;
        const unsigned length = count - start < Frames ? count - start : Frames;
        for (unsigned i = 0; i < length; ++i) {
          output[2 * i] = wav_sample(v, start + i, 0);
          output[2 * i + 1] = v.channels == 2 ? wav_sample(v, start + i, 1) : output[2 * i];
        }
        ok = cache_.publish(number + n, length);
      }
    }
    page_reads_ += pages;
    ++transfers_;
    page_bytes_ += got;
    page_failures_ += !ok;
    return ok;
  }

public:
  struct Counters {
    uint64_t reads = 0, bytes = 0, failures = 0;
    unsigned misses = 0;
  };
  Counters counters() const { return {page_reads_, page_bytes_, page_failures_, underruns()}; }
  uint64_t transfers() const { return transfers_; }
  explicit SampleStream(IFileAccess& f) : files_(f) {}
  bool open(const char* path, WavView& view) {
    if (path_[0] || !copy_text(path_, sizeof path_, path)) {
      return false;
    }
    revision_available_ = files_.revision(path, revision_);
    if (!sample_file_header(files_, path, format_, offset_) || !current()) {
      return false;
    }
    if (format_.frames >= SamplePageCache::Medium * Frames) {
      cache_.extend(format_.frames);
    }
    {
      FileReadSession session(files_);
      const unsigned count = cache_.prefix() ? cache_.prefix() : 4;
      for (unsigned i = 0; i < count && i * Frames < format_.frames;) {
        const unsigned batch = cache_.prefix() ? (count - i < Batch ? count - i : Batch) : 1;
        if (!fetch(i, cache_.prefix() ? &session : nullptr, batch)) {
          return false;
        }
        i += batch;
      }
    }
    if (!fetch((format_.frames - 1) / Frames) || !current()) {
      return false;
    }
    view = format_;
    view.reader = &cache_;
    return true;
  }
  bool current() {
    if (cache_.stale()) {
      return false;
    }
    if (!revision_available_) {
      return true;
    }
    FileRevision now;
    if (files_.revision(path_, now) && same_file_revision(revision_, now)) {
      return true;
    }
    __atomic_store_n(&cache_.stale_, 1, __ATOMIC_RELEASE);
    return false;
  }
  uint32_t underruns() const { return cache_.underruns(); }
  enum class Work { Demand, All };
  template <class Expired> unsigned service(unsigned max_reads, Work work, Expired expired) {
    if (!max_reads || cache_.stale()) {
      return 0;
    }
    if (work == Work::All && (++service_checks_ & 63u) == 0 && !current()) {
      return 0;
    }
    FileReadSession session(files_);
    const auto before = page_reads_;
    for (unsigned budget = 0; budget < 8 && page_reads_ - before < max_reads; ++budget) {
      if (expired()) {
        break;
      }
      uint32_t n;
      if (!cache_.demand_.pop(n) &&
          (work == Work::Demand || (!cache_.requests_.pop(n) && !lookahead(n)))) {
        break;
      }
      const unsigned remaining = max_reads - unsigned(page_reads_ - before);
      fetch(n, &session, work == Work::Demand ? 1 : remaining);
    }
    return unsigned(page_reads_ - before);
  }
  unsigned service(unsigned max_reads = 8) {
    return service(max_reads, Work::All, [] { return false; });
  }
};

// Arbitration across streams precedes speculation. Maintain independent
// cursors so an overrun in read-ahead cannot starve a seek in another track.
class SampleStreamPump {
  unsigned demand_ = 0, prefetch_ = 0;

public:
  template <class Lookup, class Expired> unsigned run(unsigned count, Lookup stream, Expired expired) {
    unsigned budget = 8;
    for (unsigned phase = 0; phase < 2; ++phase) {
      unsigned& cursor = phase ? prefetch_ : demand_;
      for (unsigned visited = 0; visited < count && budget; ++visited) {
        if (expired()) {
          return 8 - budget;
        }
        if (cursor >= count) {
          cursor = 0;
        }
        auto* s = stream(cursor++);
        if (!s) {
          continue;
        }
        unsigned limit = phase ? 3 : 1;
        budget -= s->service(budget < limit ? budget : limit,
                             phase ? SampleStream::Work::All : SampleStream::Work::Demand, expired);
      }
    }
    return 8 - budget;
  }
};
} // namespace groove
