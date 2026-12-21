// Shared UI implementation: ordinary translation-unit boundaries, uniform -O3.
#include "ui_renderer.h"
#include "wavetable_warp.h"
namespace groove {
auto UiRenderer::sampler(ConstTrackView t, const Performance& perf, WavView sample,
                         const char* name) -> void {
  sampler_body(t, perf, sample, name);
  if (!perf.shifted() && !perf.live_recording() && !perf.recording_request_pending() &&
      !perf.recording_file_busy()) {
    return;
  }
  const auto target = perf.recording_target();
  unsigned source = perf.recording_source(), track = capture_track(source);
  rounded(1, 14, 178, 452, 28, 0, theme.surface);
  label(1, 24, 181, perf.sampler_recording_status(), perf.live_recording() ? theme.red : theme.secondary,
        Font::Small, 430);
  label_band(1, 24, 193, 50, 16, "TAKE T", theme.secondary, Font::Small);
  number_band(1, 78, 193, 25, 16, target.track + 1, theme.teal, Font::Small, 0);
  label_band(1, 112, 193, 12, 16, "P", theme.secondary, Font::Small);
  number_band(1, 128, 193, 25, 16, target.pattern + 1, theme.teal, Font::Small, 0);
  if (target.kit_pad < 16) {
    label(1, 166, 196, "PAD", theme.secondary, Font::Small, 33);
    value(1, 186, 192, 25, target.kit_pad + 1, theme.teal, Font::Small, 0);
  }
  label(1, 244, 196, capture_name(source), theme.teal, Font::Small, 82);
  if (track < 16 || source >= 53) {
    value(1, 334, 192, 25, source >= 53 ? source - 52 : track + 1, theme.teal, Font::Small, 0);
  }
  label(1, 376, 196,
        perf.resampling()            ? resample_bar_label(perf.resample_view().bars)
        : perf.recording_quantized() ? "BAR"
                                     : "FREE",
        theme.secondary, Font::Small, 76);
}
auto UiRenderer::sample_wave(unsigned side, int x, int y, int w, int h, const Performance& perf,
                             const SampleEdit& edit, bool point, float position, float first, float last,
                             bool markers) -> void {
  const auto* peaks = wave_cache_.peaks();
  float span = fmaxf(.000001f, last - first);
  auto at = [&](float pos) { return x + int(ui::clamp01((pos - first) / span) * (w - 1)); };
  int start = at(edit.start), end = at(edit.end);
  fill(side, x, y, w, h, theme.inset);
  if (end > start) {
    fill(side, start, y, end - start + 1, h, theme.raised);
  }
  plot_axis(side, x, y, w, h, true);
  if (peaks) {
    const uint32_t outside = ui::mix(theme.inset, theme.accent, 70);
    const uint32_t back = ui::mix(theme.raised, theme.accent, 100);
    // Four previous extrema form the slanted upper surface of this same waveform.
    int ridge[4] = {y + h, y + h, y + h, y + h};
    for (int px = 0; px < w; ++px) {
      float a = first + span * float(px) / w, b = first + span * float(px + 1) / w;
      unsigned lo = unsigned(ui::clamp01(a) * kSampleWaveBins),
               hi = unsigned(ceilf(ui::clamp01(b) * kSampleWaveBins));
      if (lo >= kSampleWaveBins) {
        lo = kSampleWaveBins - 1;
      }
      if (hi > kSampleWaveBins) {
        hi = kSampleWaveBins;
      }
      if (hi <= lo) {
        hi = lo + 1;
      }
      float low = 1, high = -1;
      for (unsigned n = lo; n < hi; ++n) {
        low = fminf(low, peaks->low[n]);
        high = fmaxf(high, peaks->high[n]);
      }
      int top = y + int(ui::clamp01(.5f - high * .5f) * (h - 1)),
          bottom = y + int(ui::clamp01(.5f - low * .5f) * (h - 1));
      uint32_t ink = x + px >= start && x + px <= end ? theme.accent : outside;
      int rear = top;
      for (unsigned offset = 1; offset <= 4; ++offset) {
        int py = ridge[(unsigned(px) - offset) & 3] - int(offset);
        if (py < rear) {
          rear = py;
        }
      }
      if (rear < y) {
        rear = y;
      }
      if (rear < top) {
        fill(side, x + px, rear, 1, top - rear, back);
      }
      ridge[unsigned(px) & 3] = bottom - top > 2 ? top : y + h + 4;
      fill(side, x + px, top, 1, bottom - top + 1, ink);
      if (bottom - top > 3) {
        fill(side, x + px, top, 1, 1, ui::mix(ink, theme.text, 110));
      }
    }
  } else {
    label(side, x + 6, y + h / 2 - 6,
          perf.browser().analysis_pending || wave_cache_.pending() ? "ANALYZING WAVEFORM"
                                                                   : "WAVEFORM NOT AVAILABLE",
          theme.secondary, Font::Small, w - 12);
  }
  if (markers) {
    bool start_edit = false, end_edit = false;
    for (unsigned i = 0; i < 8; ++i) {
      if (perf.knob_touched(i) || (perf.knob_overlay_mask() & (1u << i))) {
        uint16_t active = perf.knob_parameter(i);
        if (engine_target(active)) {
          const auto* d = engine_parameter(target_engine(active), target_local(active));
          if (d && d->target == EngineValueTarget::Sample) {
            active = uint16_t(80 + d->offset);
          }
        }
        start_edit |= active == 81;
        end_edit |= active == 82;
      }
    }
    uint32_t start_ink = start_edit ? theme.accent : theme.secondary,
             end_ink = end_edit ? theme.accent : theme.secondary;
    line(side, start, y - 3, start, y + h, start_ink, start_edit ? 2 : 1);
    line(side, end, y - 3, end, y + h, end_ink, end_edit ? 2 : 1);
    int sx = bounded(start, x, x + w - 90), ex = bounded(end - 32, sx + 48, x + w - 36);
    label(side, sx, y - 15, "START", start_ink, Font::Small, 44);
    label(side, ex, y - 15, "END", end_ink, Font::Small, 36);
  }
  if (point && position >= first && position <= last) {
    fill(side, at(position), y, 1, h, theme.text);
  }
}
auto UiRenderer::sampler_body(ConstTrackView t, const Performance& perf, WavView sample,
                              const char* name) -> void {
  bool kit = t.instrument == Instrument::DrumKit;
  const auto& pad = t.kit.pads[perf.selected_kit_pad()];
  const auto& edit = kit ? pad.edit : t.sample_edit;
  unsigned sample_slice = kit ? 0 : t.sample_slice;
  unsigned sample_slices = kit ? (edit.slice_count ? edit.slice_count : 1) : t.sample_slices;
  bool sample_loop = kit ? edit.mode == SampleMode::Loop : t.sample_loop;
  bool sample_reverse = kit ? pad.reverse : t.sample_reverse;
  unsigned sample_slot = kit ? pad.sample[0] : t.sample_slot;
  unsigned root_note = kit ? 60 : t.root_note;
  panel(0, 10, 79, 460, 128);
  scrolling_label(0, 23, 84, (sample.data || sample.reader) ? name : "No sample loaded", theme.secondary,
                  Font::Small, 300);
  badge(0, 368, 83, 88,
        perf.live_recording()                          ? (perf.record_state() == 4   ? "ARMED"
                                                          : perf.record_state() == 5 ? "STOP ARMED"
                                                                                     : "REC")
        : sample_loop || edit.mode == SampleMode::Loop ? "Loop"
        : edit.mode == SampleMode::Gate                ? "Gate"
        : edit.mode == SampleMode::PingPong            ? "Ping-pong"
        : edit.mode == SampleMode::Stretch             ? "Stretch"
                                                       : "One-shot",
        perf.live_recording() ? theme.red : theme.teal);
  if (perf.live_recording()) {
    const auto& vis = perf.visual();
    auto signal = ui::pcm_visual(perf, VisualSource::CapturePcm);
    draw_visual(0, kCaptureVisual, signal, perf, perf.analysis() ? perf.analysis()->sample : vis.sample, 24,
                109, 430, 66);
    char elapsed[16];
    unsigned secs10 = unsigned(vis.record_columns * 1024 * 10 / (vis.rate ? vis.rate : 48000));
    unsigned mm = secs10 / 600, ss = (secs10 / 10) % 60, tt = secs10 % 10;
    elapsed[0] = char('0' + mm / 10);
    elapsed[1] = char('0' + mm % 10);
    elapsed[2] = ':';
    elapsed[3] = char('0' + ss / 10);
    elapsed[4] = char('0' + ss % 10);
    elapsed[5] = '.';
    elapsed[6] = char('0' + tt);
    elapsed[7] = 0;
    label(0, 24, 186, "TAKE", theme.secondary, Font::Small, 34);
    label(0, 58, 186, elapsed, theme.text, Font::Small, 60);
  } else if ((sample.data || sample.reader) && sample.frames) {
    const auto& e = edit;
    unsigned count = e.slice_count ? e.slice_count : sample_slices, index = sample_slice % count;
    float a = e.slice_count ? e.markers[index] : float(index) / count,
          b = e.slice_count ? e.markers[index + 1] : float(index + 1) / count;
    bool playing = perf.visual_fresh() && perf.visual().sample_active[perf.selected_track()] &&
                   perf.visual().sample_slot[perf.selected_track()] == sample_slot &&
                   perf.visual().instrument[perf.selected_track()] == unsigned(t.instrument) &&
                   perf.visual().pattern[perf.selected_track()] == perf.editing_pattern();
    sample_wave(0, 20, 119, 440, 44, perf, e, playing, perf.visual().sample_position[perf.selected_track()]);
    progress(0, 20 + int(440 * (e.start + (e.end - e.start) * a)), 165,
             int(440 * (e.end - e.start) * (b - a)), 2, 1, theme.mod);
    for (unsigned i = 0; i <= count; ++i) {
      float marker = e.start + (e.end - e.start) * (e.slice_count ? e.markers[i] : float(i) / count);
      int x = 20 + int(440 * marker);
      if (i && i < count) {
        line(0, float(x), 121, float(x), 162, theme.border);
      }
    }
    if (count > 1) {
      int first = 20 + int(439 * (e.start + (e.end - e.start) * a)),
          last = 20 + int(439 * (e.start + (e.end - e.start) * b));
      if (last <= first) {
        last = first + 1;
      }
      if (last > 459) {
        last = 459;
      }
      line(0, first, 121, first, 162, theme.mod, 1.5f);
      line(0, last, 121, last, 162, theme.mod, 1.5f);
    }
  }
  if (!perf.live_recording() && !sample.frames) {
    auto input = ui::pcm_visual(perf, VisualSource::CapturePcm);
    draw_visual(0, kCaptureVisual, input, perf,
                perf.analysis() ? perf.analysis()->sample : perf.visual().sample, 24, 108, 430, 66);
  }
  if (!wave_cache_.ready() && (sample.data || sample.reader) && perf.browser().analysis_pending) {
    label(0, 24, 185, "ANALYZING / source overview pending", theme.secondary, Font::Small, 430);
  }
  if (sample.reader && sample.reader->underruns()) {
    label_band(0, 300, 109, 80, 16, "UNDERRUN", theme.amber, Font::Small);
    number_band(0, 390, 109, 60, 16, sample.reader->underruns(), theme.amber, Font::Body, 0);
  }
  label(0, 23, 169, sample_reverse ? "Reverse" : "Forward", theme.secondary, Font::Small, 100);
  label_band(0, 128, 166, 40, 16, "Slice", theme.secondary, Font::Small);
  number_band(0, 172, 166, 29, 16, sample_slice + 1, theme.amber, Font::Body, 0);
  if (sample.data || sample.reader) {
    char format[48];
    format_value(format, float(sample.rate) / 1000, 1);
    unsigned fn = 0;
    while (format[fn]) {
      ++fn;
    }
    copy_text(format + fn, sizeof format - fn,
              sample.reader        ? "k / SD stream"
              : sample.format == 3 ? "k / Float32"
              : sample.bits == 32  ? "k / PCM32"
              : sample.bits == 24  ? "k / PCM24"
              : sample.bits == 8   ? "k / PCM8"
                                   : "k / PCM16");
    label(0, 291, 169, format, theme.secondary, Font::Small, 163);
  }
  if (perf.live_recording()) {
    advice("REC: STOP RECORDING");
  } else {
    unsigned source = perf.capture_source(), track = capture_track(source);
    label(0, 23, 190, "REC SOURCE:", theme.secondary, Font::Small, 95);
    label(0, 122, 190, capture_name(source), theme.teal, Font::Small, 70);
    if (track < 16) {
      value(0, 198, 190, 24, track + 1, theme.teal, Font::Small, 0);
    }
    advice("REC: SOURCE / SHIFT + REC: INPUT");
  }
  if (perf.sampler_page() == 1) {
    panel(1, 10, 79, 460, 128);
    label(1, 24, 85, "Attack / hold / release", theme.secondary, Font::Small, 420);
    float duration = sample.frames && sample.rate
                         ? float(sample.frames) * 1000 / sample.rate * (edit.end - edit.start) / edit.speed
                         : 1000;
    float total = duration + edit.release_ms;
    float attack = fminf(0.8f, edit.attack_ms / fmaxf(total, 1));
    float release = fminf(0.8f, edit.release_ms / fmaxf(total, 1));
    graph_grid(1, 24, 112, 420, 58);
    envelope(1, 24, 112, 420, 58, attack, 0, 1, release, theme.teal);
    label_band(1, 24, 181, 92, 16, "Duration", theme.secondary, Font::Small);
    number_band(1, 118, 181, 94, 16, duration, theme.text, Font::Body, 1);
    label(1, 218, 184, "ms", theme.secondary, Font::Small, 28);
    badge(1, 304, 180, 142,
          edit.mode == SampleMode::Loop       ? "LOOP"
          : edit.mode == SampleMode::Gate     ? "GATE"
          : edit.mode == SampleMode::PingPong ? "PING-PONG"
          : edit.mode == SampleMode::Stretch  ? "STRETCH"
                                              : "ONE-SHOT",
          theme.teal);
    return;
  }
  if (perf.sampler_page() == 2) {
    static const char* layer_names[] = {"LAYER: SINGLE", "LAYER: VELOCITY", "LAYER: ROUND ROBIN",
                                        "LAYER: STACK"};
    panel(1, 10, 79, 460, 128);
    label(1, 24, 85, kit ? layer_names[pad.layer_mode] : "16 pads / slice mapping", theme.secondary,
          Font::Small, 420);
    for (unsigned i = 0; i < 16; ++i) {
      int x = 24 + int(i % 8) * 53, y = 110 + int(i / 8) * 35;
      rounded(1, x, y, 46, 29, 4, kit && i == perf.selected_kit_pad() ? theme.raised : theme.surface);
      unsigned slot = kit ? t.kit.pads[i].sample[0] : edit.pads[i];
      value(1, x + 4, y + 2, 37, kit ? (slot < kSampleAssets ? slot + 1 : 0) : slot + 1, theme.teal,
            Font::Body, 0);
    }
    advice(kit ? "SELECT + PAD: SELECT   SHIFT + SELECT + PAD: SWAP"
               : "Map Pads replaces tracks / Undo available");
    return;
  }
  if (perf.sampler_page() == 3) {
    panel(1, 10, 79, 460, 128);
    label(1, 24, 85, "Zoom / current slice", theme.secondary, Font::Small, 240);
    value(1, 330, 79, 60, sample_slice + 1, theme.text, Font::Number, 0);
    unsigned count = edit.slice_count ? edit.slice_count : sample_slices, index = sample_slice % count;
    float a = edit.slice_count ? edit.markers[index] : float(index) / count,
          b = edit.slice_count ? edit.markers[index + 1] : float(index + 1) / count;
    graph_grid(1, 24, 104, 420, 52);
    sample_wave(1, 24, 104, 420, 52, perf, edit, false, 0, edit.start + (edit.end - edit.start) * a,
                edit.start + (edit.end - edit.start) * b, false);
    float duration = sample.frames && sample.rate
                         ? float(sample.frames) * 1000 / sample.rate * (edit.end - edit.start) / edit.speed
                         : 1000;
    float total = duration * (b - a) + edit.release_ms;
    float attack = fminf(0.8f, edit.attack_ms / fmaxf(total, 1));
    float release = fminf(0.8f, edit.release_ms / fmaxf(total, 1));
    graph_grid(1, 24, 164, 420, 26);
    envelope(1, 24, 164, 420, 26, attack, 0, 1, release, theme.amber);
    label(1, 24, 196, "SPEED: LIVE   START/END/ATTACK/RELEASE: NEXT TRIGGER", theme.secondary, Font::Small,
          425);
    return;
  }
  if (perf.sampler_page() == 4) {
    panel(0, 10, 79, 460, 128);
    label(0, 24, 85, "Slices / pad assignment", theme.secondary, Font::Small, 300);
    unsigned lcount = edit.slice_count ? edit.slice_count : sample_slices;
    for (unsigned i = 0; i < lcount && i < 6; ++i) {
      int y = 104 + int(i) * 15;
      bool cur = i == perf.slice_cursor();
      float sa = edit.slice_count ? edit.markers[i] : float(i) / lcount,
            sb = edit.slice_count ? edit.markers[i + 1] : float(i + 1) / lcount;
      value(0, 24, y - 6, 30, i + 1, cur ? theme.amber : theme.text, Font::Body, 0);
      value(0, 60, y - 6, 52, sa * 100, theme.secondary, Font::Body, 1);
      label(0, 116, y, "-", theme.secondary, Font::Small, 10);
      value(0, 128, y - 6, 52, sb * 100, theme.secondary, Font::Body, 1);
      label(0, 184, y, "%", theme.secondary, Font::Small, 12);
      int pad = -1;
      for (unsigned q = 0; q < 16; ++q) {
        if (edit.pads[q] == i) {
          pad = int(q);
          break;
        }
      }
      if (pad >= 0) {
        label(0, 230, y, "PAD", theme.secondary, Font::Small, 34);
        value(0, 268, y - 6, 40, pad + 1, theme.teal, Font::Body, 0);
      } else {
        label(0, 230, y, "-", theme.secondary, Font::Small, 20);
      }
      if (edit.slice_warp[i]) {
        label(0, 330, y, "WARP", theme.amber, Font::Small, 44);
      }
    }
    if (lcount > 6) {
      label(0, 330, 196, "...", theme.secondary, Font::Small, 30);
    }
    panel(1, 10, 79, 460, 128);
    label(1, 24, 85, edit.zone_count ? "Zones / nearest zone wins" : "Zones", theme.secondary, Font::Small,
          300);
    if (edit.slice_warp[lcount ? perf.slice_cursor() % lcount : 0]) {
      label(1, 338, 85, "WARP SYNC", theme.amber, Font::Small, 120);
    }
    if (!edit.zone_count) {
      label(1, 24, 118, "Single sample / root only", theme.text, Font::Body, 300);
      label(1, 24, 140, "Turn KEY LOW, KEY HIGH or ROOT to create one zone per slice.", theme.secondary,
            Font::Small, 420);
    } else {
      for (unsigned i = 0; i < edit.zone_count; ++i) {
        const auto& z = edit.zones[i];
        int x0 = 24 + int(z.key_low) * 432 / 128, x1 = 24 + (int(z.key_high) + 1) * 432 / 128,
            y0 = 188 - (int(z.velocity_high) + 1) * 88 / 128, y1 = 188 - int(z.velocity_low) * 88 / 128;
        fill(1, x0, y0, x1 - x0, y1 - y0, i == perf.slice_cursor() ? theme.raised : theme.surface);
        if (i == perf.slice_cursor()) {
          selected_mark(1, x0, y0, x1 - x0, y1 - y0);
        }
        int rx = 24 + int(z.root) * 432 / 128, ry = (y0 + y1) / 2;
        rounded(1, rx - 2, ry - 2, 5, 5, 2, i == perf.slice_cursor() ? theme.amber : theme.teal);
      }
    }
    advice(perf.zone_vel() ? "Push: KEY range   K6/K7: VELOCITY" : "Push: VELOCITY range   K6/K7: KEY");
    return;
  }
  panel(1, 10, 79, 460, 128);
  label(1, 24, 85,
        perf.sampler_page() == 1   ? "Trim / envelope"
        : perf.sampler_page() == 2 ? "Slices / pad assignment"
                                   : "Playback region",
        theme.secondary, Font::Small, 240);
  number_band(1, 24, 104, 64, 28, sample_slice + 1, theme.text, Font::Number);
  centered_label(1, 91, 104, 30, 28, "of", theme.secondary, Font::Body);
  number_band(1, 122, 104, 44, 28, edit.slice_count ? edit.slice_count : sample_slices, theme.text,
              Font::Number);
  label_band(1, 24, 147, 115, 26, "Pitch ratio", theme.secondary, Font::Body);
  number_band(1, 144, 147, 96, 26, edit.speed * powf(2, float(int(root_note) - 60) / 12), theme.teal,
              Font::Number, 2);
  badge(1, 296, 116, 150, sample_reverse ? "REVERSE" : "FORWARD", theme.blue);
  badge(1, 296, 153, 150,
        sample_loop || edit.mode == SampleMode::Loop ? "LOOP"
        : edit.mode == SampleMode::Gate              ? "GATE"
        : edit.mode == SampleMode::PingPong          ? "PING-PONG"
        : edit.mode == SampleMode::Stretch           ? "STRETCH"
                                                     : "ONE-SHOT",
        theme.teal);
}

} // namespace groove
