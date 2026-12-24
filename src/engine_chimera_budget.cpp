#include "drum_gm.h"
#include "engine.h"
#include "live_arp.h"
#include "alloc_policy.h"
#include "hardware_profile.h"
#include "pcm_output.h"
#include "note_transform.h"
#include "voice_seed.h"
#include "instrument_math.h"
#include <math.h>
namespace groove {
// Reserve complete 24-frame Pi 5 blocks from DSPTEST 10004. The measured
// one-tract peak was 385 us. TALK's 16-track sweep peaked at 334 us;
// charging 22 us per slot includes its share of the test carrier and mixer.
unsigned Engine::chimera_talk_slots(uint32_t victims, ChimeraMix* detail) const {
  unsigned talk = 0;
  for (unsigned t = 0; t < kTracks; ++t) {
    const auto& r = runtime_[t];
    if (track_views_.at(r.pattern, t).frozen_asset < kSampleAssets) continue;
    for (unsigned s = 0; s < 2; ++s) {
      const unsigned type =
          (project_->tracks[t].insert_disabled & (1u << s)) ? 0 : unsigned(r.insert_target[4 * s]);
      if (track_inserts_[t][s].reserves_talk(type)) {
        ++talk;
        if (detail) detail->track_slots |= uint32_t(1) << (2 * t + s);
      }
    }
  }
  for (unsigned g = 0; g < 8; ++g)
    for (unsigned s = 0; s < 2; ++s)
      if (group_inserts_[g][s].reserves_talk(unsigned(group_fx_target_[g][4 * s]))) {
        ++talk;
        if (detail) detail->group_slots |= uint16_t(1u << (2 * g + s));
      }
  for (unsigned i = 0; i < kPolyVoiceCapacity; ++i) {
    const auto& p = poly_voices_[i];
    if (p.owner >= kTracks || (victims & (uint32_t(1) << i))) continue;
    const auto& v = p.voice;
    if (detail && v.instrument == unsigned(Instrument::Chimera)) {
      detail->layer = v.composite;
      detail->owner = p.owner;
      detail->tracts += v.tract_count;
    }
    if (v.kit_pad < 16) {
      if (v.kit_insert.reserves_talk(unsigned(v.kit_insert_target[0])))
        ++talk;
      else if (detail && !v.sound_locked && v.kit_hit_locks[0] == 255 &&
               v.sampler_source_epoch == sampler_source_epoch_[p.owner])
        ++detail->pad_extra[p.owner][v.kit_pad];
    }
    if (v.composite) talk += layer_talk_slots(v.leaf->fx);
  }
  return talk;
}
void Engine::publish_talk_guard(const ChimeraMix& mix) {
  const bool active = mix.owner < kTracks && mix.tracts;
  if (!active && !talk_guard_active_) return;
  talk_guard_active_ = active;
  const bool one_more = active && mix.tracts > chimera_capacity(mix.talk + 1);
  for (unsigned t = 0; t < kTracks; ++t) {
    uint32_t word = 0;
    if (active) {
      word = mix.owner + 1u + (mix.layer ? 32u : 0u);
      if (one_more) {
        word |= ((~mix.track_slots >> (2 * t)) & 3u) << 6;
        if (t < 8) word |= ((~uint32_t(mix.group_slots) >> (2 * t)) & 3u) << 8;
      }
      for (unsigned pad = 0; pad < 16; ++pad)
        if (mix.pad_extra[t][pad] && mix.tracts > chimera_capacity(mix.talk + mix.pad_extra[t][pad]))
          word |= 1u << (10 + pad);
    }
    __atomic_store_n(&talk_guard_[t], word, __ATOMIC_RELEASE);
  }
}
void Engine::reconcile_chimera_load() {
  chimera_load_dirty_ = false;
  // TALK can be enabled by a lock or a pad after note-on. Preserve its
  // processing and retire the whole affected Layer before mixing this sample.
  ChimeraMix mix{};
  if (!active_tracts()) {
    publish_talk_guard(mix);
    return;
  }
  const unsigned talk = chimera_talk_slots(0, &mix);
  mix.talk = uint8_t(talk);
  if (chimera_capacity(talk)) {
    publish_talk_guard(mix);
    return;
  }
  publish_talk_guard(ChimeraMix{});
  for (auto& p : poly_voices_) {
    if (p.owner >= kTracks || p.voice.instrument != unsigned(Instrument::Chimera)) continue;
    chimera_last_stopped_ = p.owner;
    chimera_last_stop_talk_ = uint8_t(talk);
    auto* head = &p.voice;
    if (head->composite) {
      for (;;) {
        auto* before = head;
        for (auto& peer : poly_voices_)
          if (peer.owner == p.owner && peer.voice.composite && peer.voice.layer_peer == head)
            head = &peer.voice;
        if (before == head) break;
      }
    }
    while (head) {
      auto* next = head->layer_peer;
      for (auto& peer : poly_voices_)
        if (&peer.voice == head) {
          release_poly(peer, true);
          break;
        }
      head = next;
    }
    __atomic_add_fetch(&probe_budget_releases_, 1, __ATOMIC_RELAXED);
  }
}
} // namespace groove
