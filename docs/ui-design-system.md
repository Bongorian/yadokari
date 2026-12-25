# UI design system

The product UI is English only. The shared [theme / widgets / motion / semantic LED](../src/ui) code is used on Desktop and Circle. Labels, headings, body text and numbers are all unified on Barlow Semi Condensed, with tnum outlines and advances baked in for every role. Smooch Sans / Archivo are not included in the current atlas. See the [font materials and OFL notices](../assets/README.md), the [pins and SHA256](../third_party/fonts/sources.json), the [atlas metadata](../assets/fonts/atlas.json), and `make fonts`.

Text uses the native-size A4 coverage and integer pixel origins. Small 12/14, Body/Bold 14/18, Heading/Knob 20/24, Number 24/28 (size/line height). Only Small labels use 1px tracking; everything else uses 0px plus the pinned kerning within the same typeface. Strips, badges, Top and legends place the line box at the vertical center of the strip, and the cap height at the center of that. Both LCDs use the same formula for the same role. Numeric fields are right-aligned in a fixed width, so a digit change such as 9→10 does not move the adjacent unit or label. Mixed text uses the same typeface, and kerning between digits is suppressed to preserve the monospace feel. All line endpoints also snap to integer pixels.

The two 480×272 LCDs use the [same geometry](../src/ui/layout.h). Every Top key and knob has a 112px face in a 120px column. The two rows of header information occupy the area above the page. Time-critical messages take priority over the right LCD's 4-D prompt.

| Native rows | Contents |
|---|---|
| 2–19 | One Top label per assigned key. Active tabs have a solid accent face and a short tab beneath. Unavailable actions have dim text with no face. |
| 23–63 | Page, transport, tempo and sound status followed by the current editing context, pad role and meters. |
| 64–219 | Page content, including the full nine-row tracker. Dialogs, help and transitions stay within the page. |
| 220–223 | Clear background across both LCDs, including during knob operation. |
| 224–271 | Two lines per assigned knob. Unassigned cells and gaps between cells use the background. |

At rest, the name sits above the effective value and a bottom-edge bar. The value uses Knob, Body or Small according to the available width. Touch or turn replaces the bar with an arc inside the same cell. The name band and arc use the accent on touch and the motion colour while turning. An active modulation source displays SET and the applied value in place of the arc. Each knob returns to its resting display independently 1.2 seconds after release. Changes from automation alone leave it closed.

During name entry the surface switches to CURSOR and CHARACTER. Confirmation dialogs suppress the underlying knobs. A progress dialog shows only its available actions. The [page definitions](../src/page_descriptors.h) and [renderer](../src/ui_renderer.h) own the control layout.

Soft keys use one slot per physical button. An unassigned slot stays blank. LIVE FX uses the physical 4 × 4 pad order with pad 1 at the bottom left. Its two banks share the performance input mapping and pad feedback, including the three A/B morph positions. CLIP shows event positions in sixteen equal time intervals. SCENE uses the same strip for its sixteen track mute states.

Body panels and list rows use a subdued one-pixel edge. STEP uses a filled cell for an event, a velocity bar in the 16-step view and a corner marker for a lock. Its selection underline and playback edge can appear simultaneously. PAD uses one category label per slot and highlights the selected number. Page Map uses a leading marker for the current page and a solid face for the pending destination. The 4-D arrows move within the grid, with the available directions shown on the controller.

ROUTING draws cables between module endpoints. The selected track, group or direct path, and hardware output occupy successive planes. The looper shows cycle position on an elliptical dial; its front wall has fixed thickness, and its inner ring indicates an available undo layer. An empty loop has tick marks and no recorded arc. Sample views project the upper edge of the measured peak envelope while keeping the time and amplitude of each foreground column aligned with its markers.

A scope carries a zero reference and a response curve uses a quiet reference axis. The compressor shows its transfer model against unity gain, with a detector marker and a separate gain-reduction reading in dB when measurement is available. Mixer strips give level and pan separate rails. BLOCK EDIT shows the current source and destination contents over the selected track range, up to the first sixteen steps, and shows the full numerical range above each grid. CLEAR displays its source only.


## Meaning of the diagrams

- [Performance views](../src/ui_renderer_phrase.cpp) distinguish programmed events from measured audio. CLIP RHYTHM reads the assigned clip for each track in the selected bank of eight. Each row has its own playhead. NOTE ROLL reads the edited pattern on the visible 16 or 64 steps. The rectangle begins at the programmed offset, each repeat divides the gate and velocity changes the fill. The shaded column marks selection. The thin line marks playback. The roll precedes probability, groove, mutation and voice allocation.
- White and black keys follow MIDI pitch. Numbers identify mapped pads. A mark on the key identifies the highlighted tones even in MONO. CHORDS previews pad 1 while idle. HELD PADS shows the union of the pressed pad voicings. The step chord editor reads the stored chord. CHIMERA retains its cutaway. PAD and STEP retain dedicated kit and sample views.
- [Effect views](../src/ui_renderer_response.cpp) use the delay period and project tempo to place echoes on a beat grid. Reverb plots two slopes down to −60 dB from the mean comb duration and the damping filter response at DC and 8 kHz. These are analytical estimates before the diffusers. The compressor detector and gain reduction are live meters. The static knee curve precedes makeup and wet mix.
- The cutoff plot spans one LFO cycle. The band covers zero to full pressure. The cursor uses fresh phase data for the edited pattern. MACRO MAP plots the selected route before combining it with other layers. The [shared unit formatter](../src/ui/route_display.h) keeps mapped values, automation and knob legends in the same units. The envelope preview uses a 300 ms sustain segment.

- Routing draws the fixed paths of Track/Group, Send/Return and Main/Cue. It is not a freely connectable patcher.
- FX chooses a diagram that fits the effect: Filter response, Compressor input/output, Delay repeats, Reverb decay, and so on. The computational model and the measured meter are distinguished.
- Synth displays ENGINE → TONE → OUTPUT plus FM / ADSR / LPG / Fold and similar, corresponding to the sound engine. A symbolic wavy line is not called a measured waveform.
- The Sampler waveform is an analysis cache of the real material. Analysis proceeds from Preview/Load, and a non-resident sample is not read from disk by the DSP.

## Redrawing and USB

The body viewport is always fixed; overlays, toasts and hints are layered on top as a temporary layer. On open/close, the covered region is redrawn, but the body coordinates and the TRACKER's 9 rows do not change. The static bodies of SETTINGS / PROJECT / ENGINE are reused during playback and invalidated by changes to the target, values, material names or dialogs. Screens that need meters or a playhead are updated. LCD differences are batched in 16-line units, up to 64 raw lines, or up to 256 lines under reversible compression, honoring 4px alignment, the 64 KiB packet limit and shadow retention on failure. Updates run on 30 Hz slots of a monotonic clock; late slots are not accumulated, and static pixels are not resent. FPS is judged by the count of completed full differences and the maximum interval, per screen. Ownership of the measurement window, the input pump and SD waits is specified in the F-fix design; measured values and the limits of full-screen transitions are in the Final test.

The RGB/BGR565 profile and Strip calibration are stated explicitly. Colors and LED behavior that are uncalibrated on the real device are not guaranteed from the diagrams. See the scope of on-device verification.

Screen generation follows the documentation rules and uses the actual shared renderer.

LEDs take the [lighting rules](led-behavior.md) as canonical. State priority does not depend on enum numbers; in Reduced mode, automatic note flashes, afterglow and the PLAY beat blink are omitted, and record standby / warnings vary their brightness slowly. Operability and recording start are never left to be inferred from color alone.

Pad base colors use the fixed set of 7 in [PadPalette](../src/ui/pad_feedback.h) (Synth=10, Sampler=7, Kit=4, Layer=14, Audio=8, MIDI=15, Empty=17). Over the base color, the state colors take precedence: selected=17, playing back=7, standby / warning=4, recording=1; Off / Idle are unlit. The numbers are logical indices of the MK3 indexed colors and do not guarantee the uncalibrated physical color. A short press in Full ensures 120ms of visual feedback, but Note Off is not delayed. SETTINGS → LIGHTS shows the legend and the current output, and the Pad / Step / Clip / Scene displays on the LCD use the same state colors. Only the Pad display regions whose LEDs changed are added to the redraw set, and knob context and easing are not reset.

A frame is counted complete at the successful ACK of the last differential rectangle (or at a scan where all pixels match). The worker inspects differences remaining outside rectangles and does not update the shadow before an ACK. A success from an old snapshot that straddles a new slot is counted, but does not close the new slot's unsent gate. Transfer failures and epoch invalidation are not counted as completions.

Each screen holds exactly one immutable snapshot in flight. Even when a new 30Hz slot arrives, the rectangle sequence in progress is not switched; after a successful ACK it advances to the latest renderer. Untouched intermediate slots are discarded, not accumulated. This prevents mixing strips from different frames and prevents completion from starving through mid-cycle discards every period.

USB packets reversibly compress runs of identical RGB565 pairs into command 01 and send everything else as command 00. If compression would not be shorter than raw, the conventional format is used. Characters, line counts, scrolling and pixel values are unchanged; compression happens only in the display worker. After a successful ACK, the shadow is updated from the retained snapshot. The protocol's sources and verification are in the F-fix design.

Current images are collected into a [screen gallery](manual/screens.html). The 20 main page types plus the registered sound-engine editors, sub-pages, confirmations and temporary-layer fixtures are drawn with the same shared renderer, and cap centering, integer origins, left/right headers, and placement under numeric digit changes are recorded with image comparisons. Old images are kept distinct from current ones under archive/screens/pre-wave6, pre-wave7, pre-wave8 and pre-wave8-followup. A hint appears only while the physical button that opens the page is held for 400ms; results are a temporary toast. Note editing by long-pressing STEP is retained, and Modal ownership takes precedence. Transitions take at most 3 drawn frames, do not stop input, and are replaced by movement in progress.

## Icons

The [original 14×14 line art](../src/ui/icons.h) uses a 1px stroke, integer pixels and theme tokens, and does not scale native shapes. Top is icon + text; the header has 6 states: transport / Follow / Lock editing / metronome / external Clock setting / Strip. The record arm is an outline; transport is filled only while active. Marks are also attached to the right header and to ENGINE families. They are obtained from the [descriptors](../src/ui/control_descriptor.h) for action / category / status, and IDs are not written directly into the renderer. Parameter names, values and file names are text. See the [overview](manual/icons.png) and the design and verification.

The comparison rectangles and time conditions for verification, their separation from notifications, and the minimal physical-operation checks are collected in the canonical UI verification. Initial guidance is shown as guidance on that page, not as a result toast.

## Content components

[ContentValue / ContentRow](../src/ui/content.h) is drawn by the [shared widgets](../src/ui/content_widgets.h). A value row unifies the name, a fixed-width tnum value field, and the shape at its bottom edge: continuous values = bar, signed values = bar with a center mark, stepped values = segments, enumerated values = chip. Stepped values with more than 24 divisions are shown with the divisions bundled, and the exact value is read from the number. A section is a heading + divider; key/value is a pair of information; a list is ordered main information, sub information, state mark; empty carries a heading and the next action. The Mixer strip unifies meter, level, pan and state in the same hierarchy. The level body uses the shared Track-kind color; MASTER / input / Group use the existing teal token; the hold mark is motion; warnings are warn; excess / clip is danger. See the color division of Plan A. No bevels or shadows are used.

On the Synth left side, the existing knob assignments are projected onto a 2-column × 4-row grid; the declared tiers and the operable targets are not changed. Settings places each category's values into the same value rows, FILES into the same list, and Mixer into the shared strip. The Step / Tracker / Kit matrix / Song timeline — the operation targets themselves — keep their dedicated layouts.

## Visualization declarations and vocabulary

[VisualDeclaration](../src/visual_model.h) specifies the data source, element, update cadence and fallback for each engine and effect. The [adapters](../src/ui/visual_adapters.h) resolve snapshots and parameters. The [shared elements](../src/ui/visual_widgets.h) draw measured scopes and spectra. [Instrument views](../src/ui_renderer_sound.cpp) and [response views](../src/ui_renderer_response.cpp) combine these with the pad grid, scales, curves and captions.

While a scope has no signal, PLAITS shows the adjacent models and their relative voice costs. WEST COAST shows the transfer function and low-pass gate decay. ACID BASS compares the first 500 ms of the normal and accented filter envelopes. TAPE / MICRO marks the read window on its reel and shows the two overlapping window weights before normalization. The drum engines show the selected voice and map programmed step velocity to accent drive. With an empty page they use a velocity sweep. Other control-only scope fallbacks summarize channel gain and sends. A new PCM signal restores the scope.

Scope = silhouette of peak / real PCM; Spectrum = surface of a real FFT; Bars = N values; Ring = real phase, intervals and takes; Curve = the declared shape and the real current point; Response = the computed response and measured points. PARAMETER MODEL / RECIPE / LIVE PCM / MEASURED FFT / not-acquired is stated explicitly, and an explanatory diagram is not called a measurement. Spectrum analyzes 3-point mono `(L+R)/2` with 512 samples / Hann. It is a mono display in which opposite phases cancel, and is separate from the stereo-wide peak meter.

Interpolation uses only the two acquired endpoints of the same source, generation and target, and never extrapolates into the future. If core2 is busy, analysis is thinned from 50→100→200ms and never makes the audio wait. The source sound, audio quality and voice count are unchanged, and analysis is limited to memory only.


When adding a sound engine, register EngineDescriptor.visual (including the default from the existing page.hero); when adding an FX, register FxDescriptor.visual. Choose Empty or a labeled parameter view for a source without measurements. Reuse the signal path definitions and control mappings when drawing the response. Cyclic phase interpolates toward the shorter side; the Morph linear position interpolates linearly. At identical endpoints, animation is not restarted, and silent PCM / idle recipes stay still. A Loop's inner ring is the current / Undo take, not the number of independent overdub layers before flattening.


## Alignment discipline

- The fixed regions and physical assignments of Header / Top / the always-on K1–K8 legend are maintained. The body's main heading is placed on a common leading band, and both sides use the same cap center.
- Text inside a cell aligns the glyph cap center and the cell's vertical center within ±1 native pixel. y is not changed by string length. Labels use the field's left edge, numbers the field's right edge, and center captions align the field center on integer pixels.
- A value row places label/value on the same cap center, and rows of the same role share the same baseline. Different roles align their glyph cap centers. Each column uses a fixed label left edge / value right edge.
- A single scope caption is centered. In split views the subject aligns left and the status or value aligns right. A control recipe during silence is labeled as a model and is not treated as if it had generated PCM.
- The bounds/align of semantic fields are recorded in TextPlacement and audited. The final pack, covering all 20 pages, mechanically checks cap centers, left/right edges, caption centers and the heading band, and does not include the header marquee / clock in image differences.


The canonical audit sources are [alignment_errors](../src/ui/text_alignment.h) and [TextPlacement](../src/software_canvas.h). They check the left/right edges and center of fields against the native cap center, and align the main heading band's cap center to native y=84px. Editing matrices such as the Tracker keep their independent cell geometry. The renderer audit covers all 20 main modes, transfer states, and temporary controls in all five themes. The screen index identifies the mode and engine for each captured state.

Surface drawing rules: Scope = real PCM filled from the center line; Curve = the declared waveform / ADSR filled; Bars = relative components / declared controls shown on a fixed rail. Wavetable shows the waveform model interpolated from the bundled table plus the scan range / real position; Additive shows partials normalized by the largest recipe component × the real envelope; an idle generator shows the declared control recipe. Model vs. measurement captions are maintained, and no fictitious idle spectrum is added to Spectrum. Numeric formatters preserve the declared 0–6 digits and do not abbreviate values such as an ADSR 0.005 seconds.


## Screen meaning and grammar (canonical)

Types are defined by the work, not by the entrance. The [machine-readable types and left/right meanings](../src/ui/screen_grammar.h) and the [correspondence with screens](../src/page_descriptors.h) are emitted to the generated controls.tsv and screens.json.

| Type | Screens | Left LCD | Right LCD |
|---|---|---|---|
| Instrument | PAD / KEYBOARD / CHORDS | Performance pads | Clip rhythm, key map or dedicated instrument |
| Writing | STEP / TRACKER | Time axis on both LCDs | Time axis on both LCDs |
| Sound design | SYNTH / MODULATION / INSERT / GENERATE | Parameter values | The shape of the parameters |
| Material editing | All SAMPLER pages | Material waveform / work surface | The shape and values of playback |
| Signal | ROUTING / MIXER / SEND / COMP | Whole path | Diagram and values of the selected part |
| Structure | CLIP / SCENE / SONG / AUDIO | Arrangement | The shape and state of the selected element |
| Performance | PERFORM / LOOPER | Transformation values | The shape of the transformation |
| Selection | LIBRARY / FILES / ENGINE / PROJECT | List / hierarchy | Selection / audition |
| Settings | SETTINGS | Items and values | Preview of the selected item |
| Diagnostics | DIAGNOSTICS | USB / HID / AUDIO | MIDI / LOG |
| Temporary layer | Confirmation, name entry, hint, toast, overlay | Common components, not a page | Same |

The skeleton is fixed in this order: permanent Top legend → header → body → permanent two-line knob legend; "identity → global state → main subject → details → operation". Left Top T1–4 selects the surface, range or category of the same subject; right Top T5–8 is execution and exit. The same verb uses the same slot. No entrance to a different subject is placed here. For selection types only, left Top is open / up / audition / load, and right Top is management and exit. Confirmation is T1 confirm / T2 cancel; name entry is a common type. Sub-page movement via Top/4-D and the duplication of confirm/cancel are intended redundancy.

Knobs edit values and carry no execution verbs. The names and values of all K1–K8 are always displayed directly above. Effective values from locks / automation are tracked, but that alone does not open an overlay. Instrument / Writing types use K1 TEMPO. Sound design places the declared parameters first; SYNTH body values may be consolidated on the left (the physical correspondence is guaranteed by the legend directly above). STEP details may also consolidate onto the selected Step, including the right-side knobs. SAMPLER's left and right are fixed as the material-editing type, distinct from sound design. Assignments are never changed only while playing. Performance-oriented access goes through PERFORM, Peek and history; destructive operations pass through confirmation.

LEVEL / PAN / CUTOFF / DRIVE / DELAY SEND / CRUSH / LFO DEPTH / LFO HZ are called the "channel configuration" and use the same order and units in MIXER, Morph/Gesture and SYNTH TONE. A sub-page is another surface of the same subject; switching changes the body. Ordering is fixed per type. GENERATE is the place that generates the rhythm / note material of the edit target (physical VARIATION: HID byte5 bit1). Mutation is a surface inside PERFORM that handles the variation amount, seed and freeze/commit of existing notes while playing; it is not another name for generation.

Drawing uses the existing Scope/Spectrum/Bars/Ring/Curve/Response, hierarchized by the main subject's surface, thick lines for the sound's path, and thin lines for control / guides. The theme palette is not extended. A token of a distant hue is dedicated to filling the value bar of the value being selected / operated, and is not used on text or on the surfaces of main diagrams. Existing data-source labeling is kept, and an unmeasured parameter model is not called PCM.


Placement decisions: GENERATE is a sound-design type that edits the note-generation recipe of the selected Track, not direct writing on the time axis. The left side is recipe values; the right side is the transformation diagram of those values. K1 is that declared value — a different type from the fixed TEMPO of STEP/TRACKER. PAT PREV/NEXT and AUTO PAGE are related entrances that open the neighboring phrase / range of the same Track/automation subject, and are declared as exits on the right Top. SETTINGS is a fixed-order bank of 3 categories + MORE; only K1 is the value of the selected row; 4-D up/down is row selection, left/right is category. SYSTEM's SPACE UNIT is an in-session value that selects GiB/MiB for the DATA capacity display; it is not an execution command.

Sound snapshots are placed only on the free T7/T8 of surfaces whose subject is a sound, and RECALL POOL is not shown for an empty pool. PERFORM T8 is always AUDIO. The SAMPLER right Top prioritizes material processing / recording, and sound snapshots are reached from the PROJECT list's STORE POOL / RECALL POOL. PROJECT K4 is POOL SLOT; items are selected and executed with the 4-D's rotation and press. BROWSER's COLLECT is abolished; PROJECT T5 is the only COLLECT. Browser K7 is AUDITION LEVEL, K8 is FAV FILTER (a value); starting/stopping audition and changing FAVORITE are Top only.


DrumKit's SYNTH CORE is declared as a selection type that selects a child Pad (left: Pad list; right: the selected Pad). K1 is PAD; the following knobs are the attached material and the Pad's mix values; sound snapshots are unified into the PROJECT list. TONE returns to the sound-design type: left is the channel-configuration values, right is the shape of the filter and so on. For the instrument-type PAD, the Kit's K1 is TEMPO, and Pad selection is by SELECT + PAD / 4-D. ENGINE is right T5 DEFAULT SOUND / T8 BACK; a 4-D press is the entrance to the sound list. Turning a knob alone does not attach anything. Layer's CORE and TONE are on left T1/T2; the child's USE/REMOVE are on CORE's left T3/T4 (an exception present in the shared declarations). The exit of a MIDI private profile is also placed on right T8.

## Color and lines

The [five palettes](reference/themes.json) share one set of roles. OCEAN is the default. [LIGHTS](led-behavior.md) previews the final indexed pad colours.

| Meaning | Screen cue | Pad cue |
|---|---|---|
| Selection or editing | Solid Top tab, inverted number or underlined cell | Theme colour at the highest configured level |
| Playback or trigger | Green play symbol or top edge | Green |
| Pending or warning | Amber text and state label | Amber pulse |
| Recording | Red record symbol and transport label | Red, pulsing when armed |
| Track type | [Kind chip](track-kind-colour.md) and meter body | Medium brightness, dimmed on mute |

A selected step can also be playing. Its underline and playback edge occupy opposite sides of the cell. With motion off, the pending and armed states are steady. MONO uses grey surfaces and track chips while retaining event colours.
