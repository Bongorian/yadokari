# Track kind colours and pad spatial mapping

The [engine kind](../src/ui/engine_kind.h) selects the chip above the track name, the mixer strip colour and the basic pad hue. Track number and name distinguish two tracks of the same kind. Audio and Looper share one kind. The [LED guide](led-behavior.md) lists the hardware indices and state overrides.

Pad 1 is at the bottom left. Pad 16 is at the top right. The four rows, read from the top, start at 13, 9, 5 and 1. MIXER and TRACKER use list order.

## Surfaces

| Surface | Treatment of colour and arrangement |
|---|---|
| Pad Track 4×4 | Already bottom-left-1. Numbers stay as they are; chips are unified to the current Track kind colour |
| SYNTH / FX / PAD / ROUTING / AUDIO / Modulation while SELECT is TrackSelect | Only the left screen temporarily shows the same 4×4. The right-hand details are kept, and the display returns on release |
| Normal diagrams of Routing / Audio / Modulation | They are diagrams of wiring, timelines, LFOs and the like, not position diagrams of the 16 Tracks, so they are kept. The common map can be shown with SELECT |
| Mixer 8 strips, Tracker columns, Scene composition summary, MIDI Ch table | Reading order is kept. They are lists for reading bank/channel/time, not diagrams of the same shape as the physical 4×4 |
| Macro MAP target mask | A mask in reading order. Colours are per Track kind, and SHIFT selection shows the common map even while SELECT is held |
| Kit / Notes / Steps / Clip / Scene | The meanings of logical Pads and performance are invariant. The existing 4×4 row inversion is kept, and the LED ground is the selected Track's kind |
| Files / Settings / Assets / Cells and the like | Neutral colours and operations are kept |

The MONO display projects each kind chip to grey using `(54R + 183G + 19B + 128) >> 8`. The hardware retains the indexed track hues. A kit pad identifies its parent KIT track.
