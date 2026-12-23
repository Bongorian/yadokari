// Shared UI implementation: ordinary translation-unit boundaries, uniform -O3.
#include "ui_renderer.h"
#include "wavetable_warp.h"
namespace groove {
void UiRenderer::vowel_map(unsigned side,float x,float y,bool animal,int left,int width){
  x=ui::clamp01(x);y=ui::clamp01(y);
  auto px=[&](float u,float v){
    float margin=animal?0.f:width*.10f*(1-v);
    return int(left+margin+u*(width-2*margin)+.5f);
  };
  auto py=[](float v){return int(181.5f-72*v);};
  for(unsigned i=0;i<4;++i){
    const float v=float(i)/3;
    line(side,px(0,v),py(v),px(1,v),py(v),theme.border);
    line(side,px(v,0),py(0),px(v,1),py(1),theme.border);
  }
  const int cx=px(x,y),cy=py(y);
  line(side,px(0,y),cy,px(1,y),cy,theme.accent);
  line(side,px(x,0),py(0),px(x,1),py(1),theme.accent);
  for(unsigned row=0;row<4;++row)for(unsigned col=0;col<4;++col){
    const float v=float(row)/3;
    rounded(side,px(float(col)/3,v)-2,py(v)-2,5,5,2,theme.secondary);
  }
  if(!animal){
    label(side,left-23,101,"U",theme.text,Font::Body,20);
    label(side,left+width+10,101,"I",theme.text,Font::Body,20);
    label(side,px(0,0)-23,175,"O",theme.text,Font::Body,20);
    label(side,px(1,0)+10,175,"A",theme.text,Font::Body,20);
    label(side,px(1,.5f)+10,139,"E",theme.secondary,Font::Body,20);
  }
  rounded(side,cx-6,cy-6,13,13,6,theme.teal);
  rounded(side,cx-3,cy-3,7,7,3,theme.surface);
  rounded(side,cx-1,cy-1,3,3,1,theme.text);
}

void UiRenderer::talk_picture(unsigned side,unsigned type,float x,float y,float wet,bool bypass,bool following){
  x=ui::clamp01(x);y=ui::clamp01(y);
  const auto ink=bypass?theme.dim:theme.teal;
  const unsigned model=talk_model(type);
  label(side,24,83,talk_body_name(model),bypass?theme.dim:theme.text,Font::Body,100);
  label(side,127,85,bypass?"BYPASSED":following?"FOLLOW":talk_external(type)?"INPUT L+R":"TRACK FX",ink,Font::Small,110);
  vowel_map(side,x,y,false,48,154);
  label(side,250,85,"TRACT SHAPE",theme.secondary,Font::Small,120);
  KnobValue mix;mix.append("MIX");mix.number(100*wet,0);mix.append("%");
  aligned_band(side,364,82,90,16,mix.text,wet>0?ink:theme.warn,Font::Small,ui::TextAlign::Right);
  // The display uses the same 16 target areas as the scattering junctions.
  // Radius is proportional to sqrt(area), with one scale for every vowel.
  float area[16];TalkShape::areas(x,y,area,model);
  int previous=0;
  for(int i=0;i<16;++i){
    const int x0=250+i*13,r=bounded(int(10*sqrtf(area[i])+.5f),1,34);
    fill(side,x0,143-r,12,2*r+1,ui::mix(theme.surface,ink,142));
    if(i){
      line(side,x0-7,143-previous,x0+6,143-r,ink,2);
      line(side,x0-7,143+previous,x0+6,143+r,ink,2);
    }
    previous=r;
  }
  label(side,250,181,"THROAT",theme.secondary,Font::Small,76);
  aligned_band(side,373,179,81,14,model==3?"BEAK":model==6?"TRUNK":"LIPS",theme.secondary,Font::Small,ui::TextAlign::Right);
}

auto UiRenderer::chimera_picture(const Performance& perf) -> void {
  panel(1, 10, 79, 460, 128);
  label(1, 24, 86, "VOCAL TRACT", theme.secondary, Font::Small, 130);
  const auto& frame = perf.visual();
  if (!perf.visual_fresh() || frame.taps.track != perf.selected_track()) {
    label(1, 24, 139, "WAITING FOR TRACT DATA", theme.secondary, Font::Small, 400);
    return;
  }
  const auto& mix = frame.chimera_mix;
  auto reason = chimera_refusal(perf.selected_chimera_unison(), mix.talk, frame.chimera_available,
                                1u << perf.selected_chimera_model());
  // Layer leaves are protected from single-note voice stealing.
  if (reason == VoiceRefusal::None && mix.layer && mix.tracts >= chimera_capacity(mix.talk)) {
    reason = VoiceRefusal::Busy;
  }
  if (reason != VoiceRefusal::None) {
    char text[64];
    voice_refusal_text(text, reason, mix.talk);
    label(1, 24, 114, text, theme.warn, Font::Body, 430);
    const char* help = "CHECK AUDIO SETTINGS";
    KnobValue location;
    switch (reason) {
    case VoiceRefusal::Talk: {
      // The mix includes fading slots. A kit voice may be the only owner.
      const bool track = mix.track_slots != 0;
      const unsigned slots = track ? mix.track_slots : mix.group_slots;
      if (slots) {
        const unsigned first = unsigned(__builtin_ctz(slots));
        location.append(track ? "TRACK" : "GROUP");
        location.number(first / 2 + 1, 0);
        location.append(first % 2 ? "/ INSERT 2" : "/ INSERT 1");
      } else location.append("KIT PAD INSERT");
      help = track ? "FX > INSERTS: BYPASS TALK" : slots ? "ROUTING > GROUP FX: REMOVE TALK" : "CHECK KIT PAD FX";
      break;
    }
    case VoiceRefusal::Unison: help = "SYNTH > TOP 3 TWICE > K7: SET TO 1"; break;
    case VoiceRefusal::Busy: help = "RELEASE THE LAYER AND RETRY"; break;
    case VoiceRefusal::Board: help = "CHECK BOARD, CLOCK AND POWER"; break;
    case VoiceRefusal::Model: help = "TOP 4: CHECK BODY AND SPECIES"; break;
    default: break;
    }
    if (location.text[0]) label(1, 24, 141, location.text, theme.text, Font::Body, 430);
    label(1, 24, 178, help, theme.secondary, Font::Small, 430);
    return;
  }
  const auto& tract = frame.chimera;
  const unsigned next = perf.selected_chimera_model();
  const bool pending = frame.chimera_live && next != tract.model && next < 7;
  const auto* name = tract.model < 3 ? kChimeraBodies[tract.model] :
                     tract.model < 7 ? kChimeraSpecies[tract.model - 3] : "";
  label(1, 142, 86, name, theme.text, Font::Small, 97);
  label(1, 244, 86, frame.chimera_live ? "LIVE" : "REST SHAPE",
        frame.chimera_live ? theme.teal : theme.secondary, Font::Small, 93);
  if (pending) {
    KnobValue target;
    target.append("NEXT");
    target.append(next < 3 ? kChimeraBodies[next] : kChimeraSpecies[next - 3]);
    aligned_band(1, 333, 83, 122, 15, target.text, theme.amber, Font::Small, ui::TextAlign::Right);
  }
  if (tract.model >= 3 && tract.model < 7) {
    if (!pending) aligned_band(1, 333, 83, 122, 15, "REL. SIZE", theme.secondary, Font::Small, ui::TextAlign::Right);
    float max_length = 0, max_radius = 0;
    for (const auto& tube : tract.animal) {
      if (!tube.name[0]) {
        break;
      }
      max_length = fmaxf(max_length, tube.length);
      for (float radius : tube.radius) {
        max_radius = fmaxf(max_radius, radius);
      }
    }
    const float length_scale = max_length > 0 ? 326 / max_length : 0;
    const float radius_scale = max_radius > 0 ? 8 / max_radius : 0;
    for (unsigned i = 0; i < 5 && tract.animal[i].name[0]; ++i) {
      const auto& tube = tract.animal[i];
      int y = 111 + int(i) * 20;
      label(1, 24, y - 5, tube.name, theme.secondary, Font::Small, 94);
      const int width = bounded(int(tube.length * length_scale + .5f), 2, 326);
      int previous = 0;
      for (unsigned j = 0; j < ChimeraGeometry::sections; ++j) {
        int x = 120 + int(j) * width / int(ChimeraGeometry::sections - 1);
        int radius = bounded(int(tube.radius[j] * radius_scale + .5f), 1, 8);
        unsigned strength = unsigned(ui::clamp01(fabsf(tube.pressure[j])) * 255);
        auto ink = ui::mix(theme.border, tube.pressure[j] < 0 ? theme.teal : theme.warn, strength);
        line(1, x, y - radius, x, y + radius, ink, 2);
        if (j) {
          int back = 120 + int(j - 1) * width / int(ChimeraGeometry::sections - 1);
          const int interior = radius < previous ? radius : previous;
          fill(1, back, y - interior, x - back, 2 * interior + 1, ink);
          line(1, back, y - previous, x, y - radius, theme.text, 1);
          line(1, back, y + previous, x, y + radius, theme.text, 1);
        }
        previous = radius;
      }
    }
    return;
  }
  // Face to the right. Frame coordinates are centimetres; normalize the
  // diagram to the selected body so the outline fits all three human models.
  using Point = ChimeraGeometry::Point;
  const float scale = tract.model == 1 ? .90f : tract.model == 2 ? .74f : 1.f;
  auto x = [&](Point p) { return bounded(int(117 + 14 * p.x / scale), 20, 245); };
  auto y = [&](Point p) { return bounded(int(194 - 6.7f * p.y / scale), 95, 204); };
  auto model_point = [&](float a, float b) { return Point{a * scale, b * scale}; };
  auto stroke = [&](const Point* pts, unsigned n, uint32_t ink, int width) {
    for (unsigned i = 1; i < n; ++i) {
      line(1, x(pts[i - 1]), y(pts[i - 1]), x(pts[i]), y(pts[i]), ink, width);
    }
  };
  // Fill a closed sagittal contour with an even/odd scan. Use native LCD
  // rows to avoid gaps under the vertical layout transform.
  auto solid = [&](const Point* pts, unsigned n, uint32_t ink) {
    constexpr unsigned limit = ChimeraGeometry::points;
    int xs[limit], ys[limit], top = 272, bottom = 0;
    for (unsigned i = 0; i < n; ++i) {
      xs[i] = x(pts[i]);
      ys[i] = native_y(y(pts[i]));
      top = ys[i] < top ? ys[i] : top;
      bottom = ys[i] > bottom ? ys[i] : bottom;
    }
    for (int row = top; row < bottom; ++row) {
      int hits[limit];
      unsigned count = 0;
      for (unsigned i = 0, j = n - 1; i < n; j = i++) {
        if ((ys[i] > row) == (ys[j] > row)) {
          continue;
        }
        const int hit = xs[i] + (xs[j] - xs[i]) * (row - ys[i]) / (ys[j] - ys[i]);
        unsigned k = count++;
        while (k && hits[k - 1] > hit) {
          hits[k] = hits[k - 1];
          --k;
        }
        hits[k] = hit;
      }
      for (unsigned k = 1; k < count; k += 2) {
        line_pixels(1, hits[k - 1], row, hits[k], row, ink, 1);
      }
    }
  };
  constexpr unsigned n = ChimeraGeometry::points;
  const Point upper = tract.outer[n - 1], lower = tract.inner[n - 1];
  Point head[] = {{-3.6f, -1.1f}, {-3.7f, 2.2f},  {-4.2f, 4.0f},  {-5.6f, 6.1f},  {-6.1f, 8.6f},
                  {-5.7f, 11.1f}, {-4.4f, 12.9f}, {-2.5f, 14.0f}, {.1f, 14.5f},   {2.7f, 14.1f},
                  {4.8f, 13.1f},  {6.1f, 11.9f},  {6.5f, 11.0f},  {6.35f, 10.6f}, {6.7f, 10.0f},
                  {8.2f, 9.0f},   {8.25f, 8.7f},  {7.75f, 8.55f}, {7.15f, 8.62f}, {7.0f, 8.2f}};
  for (auto& p : head) {
    p = model_point(p.x, p.y);
  }
  const Point chin[] = {lower,
                        {lower.x + .12f * scale, lower.y - .30f * scale},
                        {lower.x - .32f * scale, lower.y - .72f * scale},
                        {lower.x - .13f * scale, lower.y - 1.27f * scale},
                        {lower.x - .55f * scale, lower.y - 1.65f * scale},
                        model_point(4.9f, 4.2f),
                        model_point(2.6f, 3.2f),
                        model_point(1.8f, 1.3f),
                        model_point(1.8f, -1.1f)};
  static_assert(sizeof head / sizeof *head + 1 + sizeof chin / sizeof *chin <= n, "head contour capacity");
  Point silhouette[n];
  unsigned count = 0;
  for (auto p : head) {
    silhouette[count++] = p;
  }
  silhouette[count++] = upper;
  for (auto p : chin) {
    silhouette[count++] = p;
  }
  solid(silhouette, count, ui::mix(theme.surface, theme.secondary, 42));
  stroke(head, sizeof head / sizeof *head, theme.secondary, 2);
  stroke(chin, sizeof chin / sizeof *chin, theme.secondary, 2);
  const Point nose_to_lip[] = {head[19], upper};
  stroke(nose_to_lip, 2, theme.secondary, 2);
  const Point brow[] = {model_point(4.0f, 11.75f), model_point(4.9f, 12.0f), model_point(5.8f, 11.8f)};
  const Point eye[] = {model_point(4.35f, 11.52f), model_point(5.1f, 11.40f), model_point(5.55f, 11.53f)};
  stroke(brow, 3, theme.secondary, 1);
  stroke(eye, 3, theme.text, 1);
  const auto nostril = model_point(7.65f, 8.85f);
  rounded(1, x(nostril) - 2, y(nostril) - 1, 5, 2, 1, theme.background);
  // The air column, tongue, palate and lips follow the audio model.
  for (unsigned i = 0; i < ChimeraGeometry::sections - 1; ++i) {
    const Point cell[] = {tract.section_outer[i], tract.section_outer[i + 1], tract.section_inner[i + 1],
                          tract.section_inner[i]};
    const float pressure = tract.pressure[i];
    const auto ink = ui::mix(theme.background, pressure < 0 ? theme.teal : theme.warn,
                             unsigned(ui::clamp01(fabsf(pressure)) * 210));
    solid(cell, 4, ink);
  }
  solid(tract.tongue, n, ui::mix(theme.surface, theme.teal, 140));
  stroke(tract.inner, n, theme.secondary, 1);
  stroke(tract.outer, n, theme.text, 1);
  const auto nasal_ink = ui::mix(theme.blue, theme.text, 90);
  stroke(tract.nasal, n, nasal_ink, 2);
  stroke(tract.velum, n, nasal_ink, 1);
  stroke(tract.tongue, n, theme.teal, 2);
  stroke(tract.outer + n - 3, 3, theme.warn, 2);
  stroke(tract.inner + n - 3, 3, theme.warn, 2);
  // Link the focused physical knob to the structure it directly controls.
  enum class Landmark { None, Nasal, Tongue, Lips, Glottis };
  Landmark focus = Landmark::None;
  const unsigned knobs = perf.mode() == UiMode::Synth ? synth_edit_knobs(perf) : 0;
  if (knobs && !(knobs & (knobs - 1))) {
    const auto id = perf.knob_parameter(unsigned(__builtin_ctz(knobs)));
    if (engine_target(id) && target_engine(id) == Instrument::Chimera) {
      switch (target_local(id)) {
      case ChimeraVelum:
        focus = Landmark::Nasal;
        break;
      case ChimeraTongueX:
      case ChimeraTongueY:
      case ChimeraTipX:
      case ChimeraTipY:
      case ChimeraTipCurl:
      case ChimeraRoot:
      case ChimeraDorsum:
        focus = Landmark::Tongue;
        break;
      case ChimeraLipRound:
      case ChimeraLipAperture:
      case ChimeraLipProtrusion:
      case ChimeraLipWidth:
      case ChimeraLabiodental:
        focus = Landmark::Lips;
        break;
      case ChimeraBreath:
      case ChimeraPressure:
      case ChimeraBreathiness:
      case ChimeraEpilarynx:
      case ChimeraVentricular:
      case ChimeraLarynx:
        focus = Landmark::Glottis;
        break;
      }
    }
  }
  auto tag = [&](Point p, int row, const char* name, uint32_t color, Landmark landmark) {
    int px = x(p), py = y(p);
    const bool focused = landmark == focus;
    if (focused) {
      rounded(1, px - 5, py - 5, 11, 10, 5, theme.accent);
    }
    line(1, px, py, 242, row, focused ? theme.accent : theme.border, 1);
    line(1, 242, row, 249, row, color, 1);
    rounded(1, px - 2, py - 2, 5, 4, 2, color);
    label(1, 254, row - 4, name, color, Font::Small, 85);
  };
  tag(tract.nasal[21], 105, "NASAL", nasal_ink, Landmark::Nasal);
  tag(tract.tongue[17], 129, "TONGUE", theme.teal, Landmark::Tongue);
  tag(upper, 151, "LIPS", theme.warn, Landmark::Lips);
  tag(tract.glottis, 184, "GLOTTIS", theme.text, Landmark::Glottis);
  label(1, 347, 101, "AIRWAY GAP", theme.secondary, Font::Small, 110);
  label(1, 347, 140, "AIR PRESSURE", theme.secondary, Font::Small, 110);
  constexpr int left = 349, right = 451, gap_base = 133, pressure_axis = 164;
  line(1, left, gap_base, right, gap_base, theme.border, 1);
  line(1, left, pressure_axis, right, pressure_axis, theme.border, 1);
  bool contact = false;
  int previous_x = left, previous_y = gap_base;
  for (unsigned i = 0; i < ChimeraGeometry::sections; ++i) {
    const Point a = tract.section_inner[i], b = tract.section_outer[i];
    const float dx = a.x - b.x, dy = a.y - b.y, gap = sqrtf(dx * dx + dy * dy);
    const int px = left + int(i) * (right - left) / int(ChimeraGeometry::sections - 1);
    const int gap_y = gap_base - bounded(int(5 * gap), 0, 18);
    if (i) {
      line(1, previous_x, previous_y, px, gap_y, theme.teal, 2);
    }
    previous_x = px;
    previous_y = gap_y;
    const int h = bounded(int(13 * tract.pressure[i]), -13, 13);
    if (h) {
      line(1, px, pressure_axis, px, pressure_axis - h, h > 0 ? theme.warn : theme.teal, 3);
    }
    if (gap <= .02f) {
      fill(1, px - 1, gap_base - 1, 3, 3, theme.warn);
      if (!contact) {
        fill(1, x(a) - 2, y(a) - 2, 5, 5, theme.warn);
      }
      contact = true;
    }
  }
  label(1, 347, 178, "THROAT > LIPS", theme.secondary, Font::Small, 108);
  if (contact) {
    label(1, 347, 192, "CONTACT", theme.warn, Font::Small, 108);
  }
}

} // namespace groove
