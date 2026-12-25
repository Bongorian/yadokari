#pragma once
namespace groove { namespace ui {
// A knob owns the same rectangle at rest, during a turn and on release.
// Reserve a background gutter even on pages with no assigned knobs.
struct Layout {
 static constexpr int width=480,height=272,body_y=64,legend_h=48;
 static constexpr int legend_y=height-legend_h,body_h=legend_y-body_y;
 static constexpr int gutter=4,content_end=legend_y-gutter,content_h=content_end-body_y;
 static constexpr int cell_pitch=width/4,cell_w=cell_pitch-2*gutter;
 static constexpr int overlay_y=legend_y,overlay_h=legend_h-2;
 static constexpr int tracker_y=85,tracker_pitch=15;
 static constexpr int tracker_rows=(content_end-tracker_y)/tracker_pitch;
 static_assert(tracker_rows==9);
};
}}
