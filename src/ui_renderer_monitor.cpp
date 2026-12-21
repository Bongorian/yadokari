// Shared UI implementation: ordinary translation-unit boundaries, uniform -O3.
#include "ui_renderer.h"
#include "wavetable_warp.h"
namespace groove {
auto UiRenderer::layer_picture(ConstTrackView t, const Performance& perf) -> void {
  label(0, 24, 82, "ONE NOTE / PARALLEL CHILD VOICES", theme.secondary, Font::Small, 430);
  unsigned cost = 0;
  layer_status(t.layer, &cost);
  auto reason = perf.layer_warning();
  if (reason == LayerReason::Ready && perf.visual().layer_failure[perf.selected_track()]) {
    reason = LayerReason(perf.visual().layer_failure[perf.selected_track()]);
  }
  for (unsigned i = 0; i < 4; ++i) {
    int y = 109 + int(i) * 23;
    bool used = i < t.layer.count;
    relief(0, 20, y - 4, 258, 19, i == perf.layer_cursor() ? theme.raised : theme.surface, 2);
    auto color = i == perf.layer_cursor() ? theme.teal : theme.secondary;
    value(0, 24, y, 18, float(i + 1), color, Font::Small, 0);
    const char* name =
        used ? (t.layer.parts[i].sound.preset_name[0] ? t.layer.parts[i].sound.preset_name
                                                      : layer_engine_name(t.layer.parts[i].sound.instrument))
             : "EMPTY / USE CHILD";
    scrolling_label(0, 50, y, name, color, Font::Small, 224);
    line(0, 282, y + 6, 312, y + 6, color, 1);
    progress(0, 320, y + 4, 55, 4, used ? t.layer.parts[i].level : 0, color);
    line(0, 380, y + 6, 408, y + 6, color, 1);
    line(0, 408, y + 6, 408, 154, color, 1);
  }
  line(0, 408, 154, 453, 154, theme.teal, 2);
  label(0, 417, 167, "SUM", theme.teal, Font::Small, 40);
  if (perf.synth_monitor() != Performance::SynthMonitor::Engine) {
    return;
  }
  char text[64];
  unsigned talks = 0;
  const auto ch = perf.layer_chimera_warning(&talks);
  if (ch != VoiceRefusal::None) {
    voice_refusal_text(text, ch, talks);
  }
  label(1, 24, 82, ch != VoiceRefusal::None ? text : layer_reason(reason),
        reason == LayerReason::Ready ? theme.teal : theme.warn, Font::Small, 430);
  advice("POOL SLOT / TOP 3: USE CHILD");
  const auto& candidate = perf.layer_candidate();
  scrolling_label(1, 24, 125,
                  candidate.preset_name[0] ? candidate.preset_name : layer_engine_name(candidate.instrument),
                  theme.text, Font::Body, 430);
  if (perf.layer_cursor() < t.layer.count) {
    const auto& part = t.layer.parts[perf.layer_cursor()];
    char ranges[96];
    unsigned n = 0;
    auto append = [&](const char* text) {
      while (*text && n + 1 < sizeof ranges) {
        ranges[n++] = *text++;
      }
      ranges[n] = 0;
    };
    auto number = [&](unsigned v) {
      char text[16];
      format_value(text, float(v), 0);
      append(text);
    };
    append("KEY ");
    number(part.key_low);
    append("-");
    number(part.key_high);
    append("   VEL ");
    number(part.velocity_low);
    append("-");
    number(part.velocity_high);
    append(part.fx.present ? "   FX ON" : "   FX OFF");
    label(1, 24, 153, ranges, theme.secondary, Font::Small, 430);
  }
  label(1, 24, 172, "LEAF FX > SUM > TRACK FX > SENDS", theme.secondary, Font::Small, 430);
  label_band(1, 24, 184, 100, 16, "NOTE COST", theme.secondary, Font::Small);
  number_band(1, 132, 184, 38, 16, float(cost), theme.teal, Font::Small, 0);
  label(1, 174, 187, "/ 12   POOL IS NOT EXPANDED", theme.secondary, Font::Small, 275);
}
auto UiRenderer::sample_picture(ConstTrackView t, const Performance& perf) -> void {
  label(1, 24, 82, "SAMPLE WAVEFORM / TRIM & POSITION", theme.secondary, Font::Small, 430);
  bool playing = perf.visual_fresh() && perf.visual().sample_active[perf.selected_track()] &&
                 perf.visual().sample_slot[perf.selected_track()] == t.sample_slot &&
                 perf.visual().instrument[perf.selected_track()] == unsigned(Instrument::Sampler) &&
                 perf.visual().pattern[perf.selected_track()] == perf.editing_pattern();
  sample_wave(1, 24, 119, 430, 64, perf, t.sample_edit, playing,
              perf.visual().sample_position[perf.selected_track()]);
  relief(1, 76, 189, 93, 16, theme.raised);
  char speed[24];
  format_value(speed, t.sample_edit.speed, 2);
  label(1, 24, 192, "SPEED", theme.secondary, Font::Small, 50);
  label(1, 80, 192, speed, theme.text, Font::Small, 70);
  label(1, 151, 192, "x", theme.secondary, Font::Small, 16);
  return;
}
void UiRenderer::synth_monitor_picture(const Performance& perf) {
  const bool scope = perf.synth_monitor() == Performance::SynthMonitor::Scope;
  const auto& frame = perf.visual();
  const auto& tap = frame.taps;
  const auto* fft = scope ? nullptr : perf.analysis();
  const bool current = scope ? (perf.visual_fresh() && tap.sample && tap.generation == frame.generation &&
                                tap.track == perf.selected_track() && tap.source == 255)
                             : fft != nullptr;
  panel(1, 10, 79, 460, 128);
  label(1, 24, 84, scope ? "OUTPUT WAVEFORM" : "OUTPUT SPECTRUM", theme.text, Font::Body, 212);
  aligned_band(1, 240, 83, 214, 16, "TRACK  /  POST FADER", theme.secondary, Font::Small,
               ui::TextAlign::Right);
  if (!current) {
    label(1, 24, 140, scope ? "WAITING FOR TRACK PCM" : "WAITING FOR TRACK FFT", theme.secondary, Font::Small,
          400);
    return;
  }
  constexpr int left = 52, top = 110, width = 400, height = 65;
  const unsigned rate = scope ? tap.rate : fft->rate;
  for (int i = 0; i <= 4; ++i) {
    int px = left + i * (width - 1) / 4;
    line(1, px, top, px, top + height - 1, theme.border);
  }
  char unit[24];
  if (scope) {
    // Start at a rising zero crossing when the buffer contains one. A fixed
    // time window makes the period comparable between notes.
    constexpr unsigned samples = kVisualPcm / 2;
    unsigned first = 0;
    for (unsigned i = 1; i <= kVisualPcm - samples; ++i) {
      if (tap.pcm[1][i - 1] < 0 && tap.pcm[1][i] >= 0) {
        first = i;
        break;
      }
    }
    VisualData wave;
    wave.count = samples / 2;
    float peak = 0;
    for (unsigned i = 0; i < wave.count; ++i) {
      const float a = tap.pcm[1][first + 2 * i], b = tap.pcm[1][first + 2 * i + 1];
      wave.low[i] = fminf(a, b);
      wave.values[i] = fmaxf(a, b);
      peak = fmaxf(peak, fmaxf(fabsf(a), fabsf(b)));
    }
    unsigned gain = 1;
    if (peak > 0) {
      while (gain < 16 && peak * gain <= .45f) {
        gain *= 2;
      }
    }
    for (unsigned i = 0; i < wave.count; ++i) {
      wave.low[i] *= gain;
      wave.values[i] *= gain;
    }
    const char* span = gain == 16 ? "1/16" : gain == 8 ? "1/8" : gain == 4 ? "1/4" : gain == 2 ? "1/2" : "1";
    char scale[8] = {'+', 0};
    copy_text(scale + 1, sizeof scale - 1, span);
    label(1, 12, top - 3, scale, theme.secondary, Font::Small, 38);
    label(1, 24, top + height / 2 - 4, "0", theme.secondary, Font::Small, 25);
    scale[0] = '-';
    label(1, 12, top + height - 8, scale, theme.secondary, Font::Small, 38);
    visual_scope(1, left, top, width, height, wave, theme.teal);
    label(1, left, 184, "0 ms", theme.secondary, Font::Small, 51);
    if (peak > 0) {
      format_value(unit, 20 * log10f(peak), 1);
      label(1, 187, 184, "PEAK", theme.secondary, Font::Small, 40);
      aligned_band(1, 226, 181, 51, 15, unit, theme.text, Font::Small, ui::TextAlign::Right);
      label(1, 281, 184, "dBFS", theme.secondary, Font::Small, 42);
    } else {
      label(1, 211, 184, "SILENCE", theme.secondary, Font::Small, 85);
    }
    format_value(unit, 1000.f * samples / (rate ? rate : 48000), 2);
    aligned_band(1, 364, 181, 65, 15, unit, theme.secondary, Font::Small, ui::TextAlign::Right);
    label(1, 434, 184, "ms", theme.secondary, Font::Small, 24);
  } else {
    VisualData bands;
    bands.count = kVisualBands;
    for (unsigned i = 0; i < bands.count; ++i) {
      bands.values[i] = fft->spectrum[1][i];
    }
    visual_spectrum(1, left, top, width, height, bands, theme.accent);
    label(1, 18, top - 4, "0 dB", theme.secondary, Font::Small, 34);
    label(1, 18, top + height - 8, "-80", theme.secondary, Font::Small, 32);
    for (unsigned i = 0; i < 3; ++i) {
      const float hz = float(rate) * (1u << (4 * i)) / kVisualPcm;
      format_value(unit, hz >= 1000 ? hz / 1000 : hz, hz >= 1000 && hz < 10000 ? 1 : 0);
      unsigned n = unsigned(__builtin_strlen(unit));
      copy_text(unit + n, sizeof unit - n, hz >= 1000 ? " kHz" : " Hz");
      aligned_band(1, left + int(i) * (width - 80) / 2, 181, 80, 15, unit, theme.secondary, Font::Small,
                   i == 0   ? ui::TextAlign::Left
                   : i == 1 ? ui::TextAlign::Center
                            : ui::TextAlign::Right);
    }
  }
}

} // namespace groove
