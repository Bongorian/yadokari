#include "wav_sampler.h"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <vector>

// Use a reader to force the general interpolation path over the same PCM.
struct MonoReader final : groove::ISampleReader {
  groove::WavView source{};
  bool read_frame(uint32_t frame, unsigned channel, float& out) override {
    assert(frame < source.frames && channel == 0);
    out = groove::wav_sample(source, frame, channel);
    return true;
  }
  uint32_t underruns() const override { return 0; }
};

static void compare_one_shots() {
  std::vector<uint8_t> pcm(2048 * 2);
  for (unsigned i = 0; i < pcm.size(); ++i) pcm[i] = uint8_t(i * 113 + i / 5);
  MonoReader reader;
  reader.source = {pcm.data(), 2048, 48000, 1, 16, 1};
  auto stream = reader.source;
  stream.data = nullptr;
  stream.reader = &reader;
  groove::WavVoice direct, reference;
  groove::SampleEdit edit;
  edit.start = .125f;
  edit.end = .875f;
  edit.attack_ms = 3;
  for (unsigned mode = 0; mode < 4; ++mode) {
    assert(direct.start_edit(reader.source, 48000, 1, false, false, edit));
    assert(reference.start_edit(stream, 48000, 1, false, false, edit));
    for (unsigned i = 0; i < 2200; ++i) {
      if (i == 43 && mode == 1) { direct.release(); reference.release(); }
      if (i == 75 && mode >= 2) {
        float speed = mode == 2 ? .75f : 1.5f;
        direct.speed(speed);
        reference.speed(speed);
      }
      if (i == 375) { direct.speed(1); reference.speed(1); }
      float l, r, a, b;
      direct.next(l, r);
      reference.next(a, b);
      assert(l == a && r == b);
      assert(direct.normalized_position() == reference.normalized_position());
      assert(direct.active() == reference.active());
    }
    assert(!direct.active());
  }
}

int main() {
  compare_one_shots();
  groove::SampleEdit metadata{};
  for (auto& pad : metadata.pads) {
    pad = 64;
    assert(!groove::valid_sample_edit(metadata));
    pad = 63;
    assert(groove::valid_sample_edit(metadata));
  }
  for (auto& flag : metadata.slice_warp) {
    flag = 2;
    assert(!groove::valid_sample_edit(metadata));
    flag = 1;
    assert(groove::valid_sample_edit(metadata));
  }
  std::vector<uint8_t> pcm(8192 * 2);
  for (unsigned i = 0; i < 8192; ++i) {
    pcm[2 * i] = 0xff;
    pcm[2 * i + 1] = 0x7f;
  }
  groove::WavView sample{pcm.data(), 8192, 48000, 1, 16, 1, nullptr};
  groove::SampleEdit edit;
  edit.fade_ms = 10;
  edit.attack_ms = 0;
  for (float pitch : {0.5f, 1.0f, 2.0f}) {
    groove::WavVoice voice;
    assert(voice.start_edit(sample, 48000, pitch, false, false, edit));
    float left = 0, right = 0;
    for (unsigned i = 0; i <= 240; ++i) voice.next(left, right);
    assert(std::fabs(left - 0.5f) < 0.03f);
    assert(std::fabs(right - left) < 0.00001f);
  }
}
