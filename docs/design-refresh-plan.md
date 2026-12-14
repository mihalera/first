# Interface and module-chain redesign

A plan to rebuild how the editor is used, and to let the user add processing
modules inside the plugin. The panel works, but it makes the user hunt: 112 knobs
live on 23 pages, one page shows at a time, and the largest band in the window is
a decorative deck.

This plan keeps the machine's calibrated order for the first release, adds three
insert zones around it, and builds a chain interface that scales to many modules.
A later phase (P11) removes the anchors and lets the user reorder the core stages
themselves. It changes parameters, state and DSP where the module system needs
it, and it prices each change.

References:

- **XLN Audio RC-20 Retro Color v2** - six character containers in one row. Each
  container holds one large primary control and several secondary controls or
  modes (type, tone, size, rate). Echo is a seventh strip; Master is fixed.
- **iZotope Nectar / Ozone / Neutron** - a chain of modules across the top, one
  module open in the centre, a fixed I/O panel, ring "Gauge" controls, and a "+"
  that adds a module to the chain.
- **Xfer Serum 2** - a modular FX rack with 13 effect types, any order, multiple
  instances, bypass and per-module mix; a rack view plus a compact list view of
  every module; an expand key that shows more modules without scrolling; add via
  "+" or right-click; chain presets saved as a whole.

Serum 2 is the reference for the hard part: how to keep a growing chain usable.
It does not show every control at once. It shows the **list of modules** at once,
one module's controls in detail, and a rack that can expand.

---

## 1. Why the current panel is hard to use

These are measured facts from the tree, not impressions.

| Problem | Evidence | Cost to the user |
| --- | --- | --- |
| Almost everything is hidden | 112 knobs (100 in the control table plus 6 on COMP and 6 on AUTOTUNE), 23 pages, at most 9 knobs on a page | At least 103 knobs are invisible at any moment |
| One stage is split across pages | The tape machine alone spans BASIC, MACHINE, SATURATION, CHARACTER, NOISE and SUBFUND; vinyl spans NOISE, VINYL and RECORD | The user must learn the page map, not the signal path |
| The page map is not the signal path | IN EQ sits in SETUP, OUT EQ in FX, VINYL in BOX, SPACE in FX; in the real chain the reverb and vinyl are last (stages 37-38) | Two identical EQs live in different families |
| The navigation is two levels deep | 4 family keys + 23 page keys in an 84 px header | The user must guess the family before seeing the page name |
| The deck owns the window | 236 px at the 664 px floor (36 %) and 278 px at the 916 px default (30 %) | The working area is the smallest band |
| The meters own the width | 26 % of the width, four dials and twenty numeric rows | A quarter of the panel repeats numbers |
| No state overview | No surface shows which of the 26 rack stages or 9 sources is active | "What is doing something?" is a page-by-page answer |
| The page tables can drift | `controlSpecs` declares INPUT, BRIGHT, TONE, MIX, WIDTH, OUTPUT and ST LINK as MACHINE; `tabSpecs` shows all seven on BASIC | The debug cross-check in `setUpControlStrip()` asserts on this today |
| Nothing can be added | The 26 rack stages are fixed in order; there is no second EQ, compressor or delay inside the plugin | The user must leave the plugin and use the DAW chain |
| Settings are mixed with sound | SETTINGS holds oversampling, language, renderer, UI scale, theme, anti-phase and help | A machine setting and an app preference look the same |
| No way to search | None | Finding one knob among 112 is memory work |

---

## 2. What the references really do

| Reference | Mechanism | Why it works | What not to copy |
| --- | --- | --- | --- |
| RC-20 v2 | **Six** containers in one row; each has one large control and several secondary controls inside; Echo is a seventh strip; Master is fixed | The whole character chain is one glance, and each container is a small instrument | Its six-effect scope; its exact count |
| Neutron | Module chain, one module open, I/O fixed, "+" adds a module | The chain is the map and the navigation | Its dynamic engine and unbounded chains |
| Serum 2 | 13 FX types, any order, duplicates, bypass, mix per module; rack view + list view; expand key; add via "+" | A long chain stays usable because the **list** shows every module and the rack shows the working set | Its buses and modulation matrix (not in this pass) |
| Ozone | Large analyser, module chain, fixed meters | The eye stays in one place | Its mastering layout |
| iZotope Gauge | Ring shows value and range; centre fills; label and unit on interaction | Readable at a glance | Hiding the label until click |

Corrections to the earlier draft:

1. **A container is not a knob.** RC-20's containers hold several controls. The
   convenience comes from showing the containers, not every control.
2. **RC-20 has fewer containers than MiBoX.** Six against ten. MiBoX cannot copy
   the count without hiding stages. It copies the containment.
3. **Serum 2 answers the "more modules" question.** It has 13 types and multiple
   instances, and stays usable through a list view, an expand key and search.
   That is the scaling model this plan uses.

Five principles:

1. **Show the module list, always.** The list is the map; the rack is the
   working set.
2. **Open one module, not one page of a hidden set.**
3. **Keep the master controls fixed.**
4. **One primary control per container.**
5. **State is visible.** On, off, active and neutral read without opening.

---

## 3. The model: a fixed machine first, a free chain later

The first release keeps the machine's calibrated order. New modules go into
three zones around it. This is the compromise between "the sound is the product" and "I want to add
more".

```
+---------------------------------------------------------------+
| TOP BAR   preset / A-B / undo / redo / bypass / engine         |  56
+---------------------------------------------------------------+
| CHAIN LIST  all modules, compact, drag to reorder inserts      |  72
| RIBBON      10 containers + insert cards, scroll + minimap     |  96
+---------------------------------------------------------------+
|                                            |                  |
| MODULE CANVAS                              | I/O PANEL        | flex
| one container or insert open               | meters           |
|                                            |                  |
+---------------------------------------------------------------+
| MASTER   INPUT  MIX  OUTPUT  WIDTH  | transport | DECK        |  64
+---------------------------------------------------------------+
```

### 3.1 Why the machine stays fixed

A preset is a list of values for a known order of stages. The order is part of
the product. If the tape could move after the reverb, the preset "British Valve"
would no longer describe the same sound, and two users with the same preset
would hear different things.

So, in the first release, the ten core containers keep their order and cannot be
removed. What the user can change is what goes **around** them:

- **PRE zone**: before the machine. For a pre-EQ, a boost, a filter, a comp.
- **MID zone**: after the machine's mix, before the output trim and OUT EQ. For
  a second EQ, a character comp, a delay, a reverb.
- **POST zone**: after the core chain (after VINYL), at the plugin output. For a
  final EQ, a limiter, a second reverb, a width tool.

Each zone is a list of inserted modules. The user can add, remove, reorder and
bypass them. The machine itself stays put until P11.

This is the answer to "fixed path = product": the fixed path is the anchor, not
a ban on new modules. Presets gain one new field (the zone lists); they do not
lose their meaning.

P11 removes the anchors. It turns the eight core blocks into movable entries and
keeps one invariant: the safety limiter and soft clipper always run last. The
default order is the current order, so an old preset sounds the same.

### 3.2 The chain has three views

A growing chain cannot fit on one screen. Serum 2 solves this with a rack and a
list. MiBoX uses the same three levels:

1. **List** (always available): every module in order, 24 px rows, drag handles,
   state dots, `+` at each zone boundary. This is the "all at once" view. A
   20-module chain is 480 px and scrolls.
2. **Ribbon** (always visible): compact cards for the working set, horizontal
   scroll, a minimap above it, an expand key that shows two rows instead of one.
3. **Module canvas**: the open module, with all its controls.

Every card and row shows its MIX; the global MIX stays in the master strip.

"All parameters fit" was never true and does not need to be. What must fit is
the **list of modules**, and it does.

### 3.3 Container view

- Header: breadcrumb, title, true stage number, state, RESET, sub-view chips.
- Content: gauges, selectors and a read-only visual.
- Sub-views are limited to four and never nest.
- Insert modules reuse the same header with an insert badge, a MIX value and a
  REMOVE key. Core headers show their module MIX next to RESET.

### 3.4 Master strip

Four compact gauges: INPUT, MIX, OUTPUT, WIDTH. Right side: STOP / PLAY / START,
SPIN DOWN, transport state and a DECK key. BPM and harmonics move into TAPE.

### 3.5 I/O panel

- INPUT and OUTPUT: stereo bar pairs, RMS fill, peak hold, clip latch.
- PEAK, RMS, LUFS, VU, AVG in one compact row each.
- GLUE COMP: one gain-reduction bar, centre-zero.
- COMP IN / COMP OUT: two thin bars with values.
- 200 px standard, 168 px compact.

### 3.6 Deck

- TAPE holds the 3D scene at 148 px.
- The TAPE card holds a 2D mini-reel.
- The DECK key opens the full scene as a 148 px strip above the master bar.
- Dust is off by default; reels follow transport.

### 3.7 Settings

A gear key opens a sheet with ENGINE (oversampling, renderer, UI sounds,
anti-phase) and INTERFACE (language, UI scale, theme, USER THEME, PARAMETERS,
GUIDE). The five engine switches move into an ENGINE drawer; BYPASS stays in the
top bar.

---

## 4. The 10 core containers

Every one of the 100 knob parameters (`controlSpecs`) belongs to exactly one
container. COMP's and AUTOTUNE's own controls sit outside that table and are
marked with an asterisk.

| # | Container | Controls (controlSpecs index) | Count | Primary | Sub-views | Moves in P11 |
| --- | --- | --- | ---: | --- | --- | --- |
| 1 | INPUT | 0, 28, 29, 45-47, 51-56 | 12 | INPUT | GAIN / IN EQ | yes |
| 2 | TAPE | 3, 4, 5, 6, 30, 31, 32 | 7 | TONE | none | yes (with SATURATION and DELAY) |
| 3 | SATURATION | 1, 2, 10-22, 27, 64, 65 | 18 | DRIVE | CORE / AMP / MODELS | inside TAPE |
| 4 | DELAY | 23, 24, 25, 60, 69, 70, 71 | 7 | DLY LVL | none | inside TAPE |
| 5 | SPACE | 33, 34, 66, 67, 68, 72 | 6 | REVERB | none | yes |
| 6 | VINYL | 26, 35-38, 40-44 | 10 | VINYL | NOISE / VINYL / FAULTS | yes |
| 7 | DYNAMICS | 61, 62, 63, 98 + comp x6 | 4 + 6* | TR MIX | TRANSIENT / COMP | yes |
| 8 | RACK | 73-97, 99 | 26 | none (four groups) | DRIVE / SHAPE / MOTION / PITCH | yes |
| 9 | AUTOTUNE | autotune x6 | 6* | TUNE AMOUNT | none | yes |
| 10 | OUTPUT | 7, 8, 9, 39, 48-50, 57-59 | 10 | OUTPUT | MASTER / OUT EQ | yes |

Coverage for `controlSpecs`: 12+7+18+7+6+10+4+26+10 = 100. The ten module MIX
are new host parameters outside `controlSpecs`; they do not change this count.

The 10 containers are the default chain:
`INPUT → TAPE → SATURATION → DELAY → SPACE → VINYL → DYNAMICS → RACK →
AUTOTUNE → OUTPUT`.

The functional order is deliberate. SATURATION is the tape engine's own curve
and sits beside TAPE. SPACE and VINYL run after the output trim in the audio
(stages 37-38) but sit before OUTPUT in the UI. The stage number is printed in
each header; [signal-path.md](signal-path.md) is the exact list.

### 4.1 One container table

Today the partition is written twice: `controlSpecs[i].tab` in
`Source/GUI/PanelText.h` and `tabSpecs` in `Source/GUI/PanelTabs.h`. The two
already disagree for seven rows.

The redesign replaces both with one `containerSpecs` table:

```cpp
struct ContainerSpec {
    const char* id;
    const char* name;
    const char* hint;
    int accent;
    int subViewCount;
    int p11Block;              // -1 when it moves with TAPE
    std::size_t count;
    std::size_t controls[32];
};
```

`controlSpecs` keeps its order, ids, captions and defaults. `containerSpecs`
owns placement, order and sub-view membership. A check proves every control
index appears exactly once. `check_tabs.py` becomes `check_containers.py`.

---

## 5. The insert zones and the modules that can be added

### 5.1 Zones

| Zone | Position | Default contents | Addable |
| --- | --- | --- | --- |
| PRE | before INPUT | none | EQ, COMP, DRIVE, FILTER |
| MID | after the machine mix, before the output trim | none | EQ, COMP, DELAY, SPACE, DRIVE, FILTER |
| POST | after the core chain (after VINYL) | none | EQ, COMP, SPACE, FILTER |

The zones are empty by default. Every old preset and session therefore loads
with the same sound it has today.

### 5.2 Addable types

| Type | Controls | Reuses |
| --- | --- | --- |
| EQ (graph) | 5-12 bands (FREQ/GAIN/Q/TYPE), MIX, OUT | new `ParametricEq` |
| COMP | THRESH, RATIO, ATTACK, RELEASE, MAKEUP, MIX | `StandardCompressor` |
| DRIVE | DRIVE, TONE, MIX | the saturation core, low drive range |
| FILTER | CUTOFF, RESONANCE, MODE, MIX | the rack's filter stages |
| DELAY | TIME, FEEDBACK, TONE, LOW CUT, DAMP, PING-PONG, MIX | `StereoDelayFeedback` |
| SPACE | SIZE, PRE-DELAY, DAMP, WIDTH, LOW CUT, MIX | `DattorroRoom` |

Five types reuse a stage that ships today. The EQ is the one new DSP stage:
`ThreeBandEq` has fixed 200 Hz and 4 kHz splits, so it cannot move.

Every insert type has its own **MIX**. The global MIX stays in the master strip;
the two are independent.

#### 5.2.1 The EQ is a real graph EQ

`ThreeBandEq` stays in INPUT and OUTPUT. The insert EQ gets a new `ParametricEq`
stage with **five permanent bands** and room for **twelve**. The user can add up
to seven more, like Pro-Q 4.

| # | Default type | FREQ | GAIN | Q |
| --- | --- | --- | --- | --- |
| 1 | HP | 30 Hz | - | 0.7 |
| 2 | LOW SHELF | 80 Hz | +3.5 dB | 0.7 |
| 3 | MID BELL | 1.2 kHz | -1.2 dB | 1.4 |
| 4 | HIGH SHELF | 8 kHz | +2.0 dB | 0.7 |
| 5 | LP | 18 kHz | - | 0.7 |

- Each band has FREQ, GAIN, Q and TYPE. Types: BELL, LOW SHELF, HIGH SHELF,
  HP, LP, NOTCH. GAIN is ignored by HP, LP and NOTCH.
- FREQ 20 Hz-20 kHz, GAIN -18..+18 dB, Q 0.1-18, TYPE one of six.
- The five default bands cannot be removed; they can be retyped, moved and
  reset. Added bands 6-12 can be removed. This keeps the minimum of five.
- `+` adds a band at the clicked frequency and opens the type picker.
  REMOVE BAND appears on added bands only.
- Twelve bands are pre-allocated, so host automation gets stable ids:
  `ins_eq1_b1_freq` ... `ins_eq2_b12_q`. Only the active five to twelve are shown.
- The curve uses the same biquad coefficients as the audio, 256 points,
  20 Hz-20 kHz, plus or minus 18 dB. It shows 5 to 12 nodes.
- Drag: X is frequency on a log scale, Y is gain. Wheel changes Q. Shift is fine.
  Double-click resets a band. The selected band has a halo and a value readout.
- The module has its own MIX and OUT GAIN. MIX is a dry/wet blend; OUT is a
  final trim. The global MIX stays in the master strip.
- A later version can raise the 12-band maximum with a new parameter block.

#### 5.2.2 Every core container gets a MIX

All ten core containers get a module MIX, default 100%. It is an outer dry/wet
around the container, separate from the controls inside it. The global MIX stays
in the master strip.

- INPUT, TAPE, DYNAMICS, RACK, AUTOTUNE, SPACE, VINYL, OUTPUT: a wrapper at the
  container boundary.
- SATURATION and DELAY live inside the tape engine. Their MIX blends the
  sub-stage input and output inside the engine, so TAPE does not have to split
  for this. P12 still splits TAPE for the free chain.
- MIX 0% is the container input; 100% is its output; 50% is linear. The dry path
  is delayed by the container's latency.
- Ten new parameters: `core_input_mix`, `core_tape_mix`, `core_saturation_mix`,
  `core_delay_mix`, `core_dynamics_mix`, `core_rack_mix`, `core_autotune_mix`,
  `core_space_mix`, `core_vinyl_mix`, `core_output_mix`. They are ordinary APVTS
  parameters; the state format does not change.
- Every core card and header shows MIX. Internal controls keep their names
  (TAPE MIX, TR MIX, IR MIX) so the two are not confused.

### 5.3 Instances

- At launch: **two instances of each type**, so an EQ can sit in PRE and another
  in POST, and a delay can sit in MID and another in POST.
- The design allows **four instances per type**. A later build appends the third
  and fourth, so host automation never sees a parameter that changes meaning.
  This is how "even more" works.
- A full chain can therefore grow from 10 core containers to 10 + 24 inserts
  (six types × four instances), spread across the zones. The list UI is designed
  for that.

### 5.4 Add, remove, reorder, bypass

- `+` at a zone boundary opens a picker. The picker lists the six types and
  searches by name.
- A module card has a drag handle, a bypass key, a REMOVE key and a MIX value.
  Every insert type and every core container has a MIX. The module MIX is the
  outer dry/wet; internal controls keep their names (TAPE MIX, TR MIX, IR MIX).
- Reorder is allowed **inside a zone** only. The core containers are anchors and
  do not move.
- Adding a module writes its parameters to their defaults, so it starts neutral
  or silent. Removing it clears its bypass and leaves its values; a re-add
  restores the last values (per session, not per preset).
- Every add, remove, reorder and bypass is one undo step.

### 5.5 Chain presets

A whole preset stores the zones as part of the state. A later phase can add
chain-only presets ("add these inserts"), like Serum 2's rack presets. Not in
this pass.

---

## 6. Parameters, state, DSP and migration

This is the price of the "+". It is written down so it is not discovered late.

### 6.1 Parameters

- Existing 147 parameters keep their ids, ranges, defaults and automation.
- Each insert type has its own block: EQ 50, COMP 6, DRIVE 3, FILTER 4, DELAY 7,
  SPACE 6. Ids start `ins_eq1_b1_freq`, ... `ins_space4_mix`.
- The ten core containers add one MIX each: `core_input_mix` ... `core_output_mix`.
- Two instances of each insert type is **152 new parameters** (100 EQ, 52 others).
  Add the 10 core MIX: **162 new**. Four insert instances would be 304, plus 10
  core MIX = 314, appended in later builds.
- The existing 147 parameters plus 162 is **309** at launch.
- The type is chosen when the slot is created and stored in the state, not as a
  parameter: it changes the meaning of the block. Each type has a fixed block
  size; labels and units come from the type.
- Host automation sees stable ids and stable ranges. A slot that is empty is
  bypassed; its parameters are ignored.

### 6.2 State

- Current format is 5 (`ProcessorStateFormat.h`). The next is **format 6**.
- Format 6 adds: the ordered zone lists (type, instance, bypass) and nothing
  else. Parameter values stay in the APVTS tree as they do today.
- Migration 5 → 6 writes three empty zones, so an old session is bit-identical
  in sound.
- A session from a newer build with more instances loads the known ones and
  leaves the rest empty, with one warning line in the status bar.
- P11 adds **format 7**: one ordered list of the eight core blocks and the
  inserts. It stores the order only; values stay in the APVTS tree. An old
  session gets the default order and sounds identical.

### 6.3 Presets

- Factory and user presets store the zone lists with the values.
- Existing presets have no zone field; loading them writes empty zones.
- A preset that uses inserts is not backward-compatible with older builds: the
  older build ignores the inserts and plays the core only. The preset browser
  marks such presets with a small `+` badge and a tooltip.

### 6.4 DSP

- Three serial insert chains: PRE before the machine, MID after the machine
  mix, POST after the output.
- Each insert is a node with `prepare`, `process`, `reset` and `bypass`.
- The EQ insert is a `ParametricEq` node: 12 pre-allocated bands, five active,
  biquads, coefficients per block, zero latency, flat bypass. The curve reads the
  same coefficients, so it cannot drift from the sound.
- Every insert node is wrapped in a MIX stage: dry and wet blend linearly, and
  the dry path is delayed by the node's latency. Inserts are zero latency today,
  so that delay is zero.
- Every core container has a MIX. The eight independent blocks use the wrapper;
  SATURATION and DELAY blend at their taps inside the tape engine; TAPE is
  wrapped as a whole and keeps its internal MIX.
- Bypass is a true pass-through: the node is not called and the buffer is
  untouched.
- The graph is rebuilt on the message thread and swapped at a block boundary,
  the same pattern the IR loader uses. No allocation, lock or file I/O on the
  audio thread.
- Latency is the sum of active nodes; it is reported to the host and updated
  when the chain changes.
- Inserts run at the engine rate, inside the existing oversampled region, so
  the machine's rate domain does not change.
- P11 reuses the same node interface for the eight core blocks. The tape block
  wraps the existing engine, and the safety limiter is not a block: it always
  runs last.

### 6.5 Why this is not "just use the DAW"

A DAW chain can host two EQs. It cannot put an EQ **inside** MiBoX's calibrated
path, store it in a MiBoX preset, undo it with MiBoX's undo, or share MiBoX's
oversampling and latency report. Those are the reasons to build inserts here.
If the modules only ran in a serial row after the plugin, the DAW would be the
better tool, and this plan would not add them.

Free ordering is the same argument one step further: a DAW can reorder separate
plugins, but it cannot reorder MiBoX's own blocks inside one preset, one undo
history and one latency report.

---

## 7. Layout

### 7.1 Standard, 1180 x 760

| Band | Height |
| --- | ---: |
| Top bar | 56 |
| Chain list | 72 (3 rows, scroll) |
| Ribbon | 96 (one row, scroll + minimap) |
| Module canvas + I/O | flex (about 420) |
| Master strip | 64 |
| Margins and gaps | 48 |

The list and the ribbon can trade places: a LIST key collapses the ribbon and
expands the list to the full canvas height, the way Serum 2 expands its rack.
The choice is remembered per machine.

### 7.2 Floor, 780 x 664

- Top bar 48, chain list 64 (2 rows), ribbon 80, canvas flex, master 56.
- I/O panel becomes a 40 px rail with a LEVELS key; it opens as an overlay.
- Gauges go to the compact 56 px cell.
- The list is the primary navigation at this size; the ribbon shows three cards.

### 7.3 Large, 1440 x 1000 and above

- I/O panel 264 px; ribbon shows 12 cards; list shows 8 rows without scrolling.
- Gauge cells 88 px.

### 7.4 Phone

- Top bar 48, list as the full screen (rows 56 px), ribbon hidden.
- A module opens as a full-screen sheet; back returns to the list.
- Master fixed at the bottom; touch targets 44 px.

---

## 8. Workflows

| Task | Today | After |
| --- | --- | --- |
| Change the reverb | Guess FX, find REVERB | Click SPACE in the list or ribbon |
| Add a second EQ before the tape | Impossible inside the plugin | `+` in PRE, pick EQ |
| Reorder two inserts | Impossible | Drag in the zone, or in the list |
| Compare tape drive and valve share | Two pages | SATURATION, CORE view |
| Set input and output trim | BASIC page | Master strip |
| Find an active rack stage | Four pages, 26 knobs | RACK card shows the active count |
| Check the chain | Pages one by one | List shows every module and state |
| Load a preset | Two combos | One browser with search |
| Reach any control | 2 clicks if you know the family | 1 click for the module, 0-1 for a sub-view |

---

## 9. Controls, type and colour

### 9.1 Gauge

- 270 degree ring, flat disc, pointer, caption above, value below.
- 56 px standard, 44 px compact, 72 px hero.
- Drag, Shift-fine, wheel, double-click reset, arrow keys.
- Focus ring 2 px at 2 px offset.

### 9.2 Typography

- One family (Inter); Georgia leaves the wordmark.
- Values in a mono stack in a fixed-width box.
- 9 micro, 10 caption, 13 value, 15 title, 28 wordmark.

### 9.3 Colour

- The nine principle colours stay the accent system for SATURATION and MIX.
- Container accents: INPUT amber, TAPE brass, SATURATION orange, DELAY teal,
  SPACE blue, VINYL rose, DYNAMICS olive, RACK burnt orange, AUTOTUNE violet,
  OUTPUT neutral.
- Insert cards use their type's colour and a dashed left edge, so an insert is
  never confused with a core container.
- State is never colour alone: `IN PATH` / `OUT` is written.

### 9.4 Surfaces

- Flat card, 1 px hairline, 8 px radius, one soft shadow.
- No bevels, screws, domes or perspective squash in the default path.
- Grain and patina stay available in USER THEME.

---

## 10. Implementation phases

Estimates are for one developer. The core UI ships before the module engine, so
the navigation win does not wait for the insert work.

### P0 - Spec and baseline (3 days)

- Record the workflows and time them on the current panel.
- Draw the chain list, ribbon, module canvas, master and I/O at 780 x 664,
  1180 x 760 and 1440 x 1000.
- Confirm the container table and the insert type table.

**Done when:** every control index has one container, every insert type has a
parameter block, and the baseline is stored.

### P1 - One container table (4 days)

- Add `Source/GUI/PanelContainers.h` with `containerSpecs`.
- Remove `ControlSpec::tab` and `tabSpecs`; build visibility from the new table.
- Replace `check_tabs.py` with `check_containers.py`.
- No visual change: the old pages render from the new table.
- Code: 15.2 and 15.10.

**Done when:** the panel looks the same and the check proves all 100 controls
are covered once.

### P2 - Shell and scalable chain UI (6 days)

- Top bar, chain list, ribbon, minimap, module canvas, master, I/O, status.
- Remove the permanent deck band; add the DECK key.
- Implement scroll, expand/collapse, list/ribbon toggle and jump field.
- Rewrite `EditorLayout` and the `place*` bands; keep the 780 x 664 floor.
- Update `tests/header_render.cpp` and the layout harness.

**Done when:** the shell paints at three sizes with no overlap, the list shows
20 placeholder modules and scrolls, and the ribbon shows the visible window.

### P3 - Core container views (5 days)

- Move all 112 existing controls into the ten containers and their sub-views.
  The 10 core MIX controls arrive in P6c.
- Header, breadcrumb, stage number, RESET, sub-view chips.
- Verify each container at the floor size in en and uk.

**Done when:** every container paints without clipping and every control is
reachable.

### P4 - Control kit (4 days)

- Gauge, pill, combo, button, value box, focus ring.
- Remove the perspective/squash path from the default rotary drawing.
- Mono value stack; caption hierarchy.
- Code: 15.8.

**Done when:** mouse, wheel, keyboard and Shift-fine work on every control type.

### P5 - Meters (2 days)

- Bar pairs, peak hold, clip latch, GR bars, numeric rows.
- Bounded invalidation; no whole-panel repaint.

**Done when:** a known signal produces the expected bars and numbers.

### P6 - Insert engine (15 days)

- Parameters: five type blocks, 52 new parameters; the EQ block (100 more)
  arrives in P6b.
- State format 6: zone lists, migration 5 → 6, preset capture.
- DSP: serial PRE/MID/POST chains, node interface, bypass, latency, graph swap.
- Null tests: bypass is bit-exact; empty zones are bit-exact; old sessions are
  bit-exact after migration.
- Code: 15.3, 15.4, 15.5, 15.6 and 15.14.

**Done when:** adding an insert to a zone changes the sound only when it is not
bypassed, and the state harness proves the migration.

### P6b - Graph EQ (18 days)

- Parameters: 50 per EQ instance (12 bands x 4, MIX, OUT), two instances.
- Five permanent bands; add up to 12; types BELL, LOW/HIGH SHELF, HP, LP, NOTCH.
- DSP: new `ParametricEq`; biquads; 12 pre-allocated bands; inactive bands skip;
  flat is bypass; module MIX in the node wrapper.
- Curve: 256 points from the same coefficients; 5-12 nodes; add, remove, retype;
  no allocation in paint.
- UI: drag nodes; wheel Q; type picker; `+` add; REMOVE BAND for added bands;
  FLAT; MIX and OUT.
- Tests: flat bit-exact; response within 0.5 dB; type changes; 12 bands at
  48/96/192 kHz; MIX 0/100; preset round-trip; 5-band minimum.
- Code: 15.11, 15.12, 15.13 and 15.14.

**Done when:** the drawn curve matches the measured response, flat is bit-exact,
and a preset restores every node.

### P6c - Core MIX (12 days)

- Ten module MIX parameters, default 100%: `core_input_mix` ...
  `core_output_mix`.
- Wrapper around the eight independent core blocks. SATURATION and DELAY blend
  at their taps inside the tape engine; TAPE is wrapped as a whole.
- UI: MIX on every core card and header; internal MIX controls keep their names.
- Tests: 100% is bit-exact against P6b; 0% is dry; 50% linear; latency; preset.
- Code: 15.14 and 15.15.

**Done when:** every core container has a working MIX, 100% is bit-exact, and a
preset restores all ten.

### P7 - Add, remove, reorder UI (7 days)

- Picker with search; drag handles; REMOVE and bypass keys.
- List drag-reorder inside a zone; ribbon drag-reorder; undo grouping.
- Insert card styling and the `+` card at each zone boundary.
- Code: 15.7.

**Done when:** a user can build PRE + MID + POST chains with duplicates, reorder
them, bypass them, and undo each action.

### P8 - Preset browser (4 days)

- Browser with categories and search; footer actions; `+` badge for presets
  that use inserts.
- A/B, COPY, UNDO, REDO in the footer.

**Done when:** every preset action is one click from the top bar.

### P9 - Deck, phone, accessibility, polish (5 days)

- 3D scene inside TAPE, mini-reel, DECK strip.
- Phone list layout.
- Keyboard order, focus visibility, contrast, UI scale 75-150 %.
- Empty, loading and error states.

**Done when:** the layout harness passes at the floor with the longest Ukrainian
caption, and a keyboard-only pass reaches every container and insert.

### P10 - Validation and docs (3 days)

- Windows Release build with zero warnings.
- Run the matrix in section 11.
- Update [architecture.md](architecture.md), [asset-plan.md](asset-plan.md),
  `README.md` and [signal-path.md](signal-path.md) where the chain changed.
- Review [release-checklist.md](release-checklist.md).

**Done when:** the matrix is green or every gap is written down.

### P11 - Free chain: move the core stages (8-12 weeks, second release)

- Split the machine into eight blocks: INPUT, TAPE (with SATURATION, DELAY and
  MODELS), DYNAMICS, RACK, AUTOTUNE, SPACE, VINYL, OUTPUT.
- Turn each block into a `ChainNode` like an insert. The tape block wraps the
  existing engine; it is not rewritten.
- The safety limiter and soft clipper are not blocks. They always run last.
- State format 7: one ordered list of core blocks and inserts. No new
  parameters.
- UI: every card gets a drag handle; the zones dissolve into one list; RESET
  ORDER restores the default.
- Presets store the order. A preset with a non-default order gets an ORDER
  badge.
- Null tests: default order is bit-exact against P10; every order keeps the
  limiter last; 32 seeded permutations stay finite and under the clip ceiling.
- Latency is recomputed after every order change.
- Code: 15.5, 15.6 and 15.9.

**Done when:** the user can move any of the eight blocks, the default order is
bit-exact, and a preset round-trip keeps the order.

**Not in P11:** splitting TAPE into separate SATURATION and DELAY nodes. That is
a tape-engine rewrite (P12) with its own null tests.

Total: P0-P10 about 88 developer-days (4-4.5 months with buffer); P11 adds 8-12
weeks. The full plan is about 7-8 months.

---

## 11. Validation

| Axis | Values |
| --- | --- |
| Size | 780 x 664, 1180 x 760, 1440 x 1000 |
| Theme | all six, unchanged |
| Language | en, uk |
| Renderer | CPU software, one native scene backend |
| Scale | 75 %, 100 %, 125 %, 150 % |
| Chain | 10 core, 10 + 3 inserts (one per zone), 10 + 12 inserts |
| Layout | desktop, phone portrait, phone landscape, list expanded |

Checks:

```sh
python tests/parameters/check_containers.py
python tests/parameters/check_parameters.py
python tests/presets/check_presets.py
bash tests/state/run.sh
bash tests/eq/run.sh
python tests/theme/check_theme_wiring.py
python tests/translations/check_translations.py
python tests/shaders/check_shaders.py
python tests/dependencies/check_markdown_links.py
bash tests/editor/check_editor_juce.sh
bash tests/layout/run.sh
bash tests/layout/render.sh
cmake --build build --config Release --parallel
```

New checks:

- Bypass is bit-exact: an insert that is bypassed leaves the buffer untouched.
- Empty zones are bit-exact against the current build.
- Every core MIX at 100% is bit-exact against P6b.
- Format 5 → 6 migration is bit-exact in sound.
- A chain of 10 + 12 inserts serialises and restores.
- Latency matches the sum of active inserts.
- The EQ curve and the audio use the same biquad coefficients.
- A graph EQ with five neutral bands, MIX 100 and OUT 0 is bit-exact.
- The audio thread takes no allocation when the chain changes (graph swap test).

Manual checks:

- Build a PRE EQ + MID comp + POST EQ chain, reorder, bypass, remove, undo.
- Set each core MIX to 0% and 100%; confirm the sound and the labels.
- Load an old preset and confirm the zones are empty.
- Load a preset with inserts on an older build and confirm the warning.
- Theme switch with inserts open and the picker open.
- Native scene on a real GPU and the CPU fallback.

### Graph EQ (P6b)

- Flat (five default bands neutral, OUT 0, MIX 100) is bit-exact.
- Each band at +12 / -12 dB: measured response within 0.5 dB at its centre.
- The five default bands cannot be removed; added bands can; 12 is the max.
- Type changes: bell, shelves, HP, LP, notch; HP/LP 12 dB/oct; notch depth.
- Q 0.1..18 at 48/96/192 kHz: finite, no NaN.
- Drag mapping; add at click; type picker; preset restores 5-12 bands.
- MIX 0% is bit-exact for every insert type; 100% full; 50% linear.
- Host automation has 50 parameters per EQ instance.

### Core MIX (P6c)

- Every core MIX at 100% is bit-exact against P6b.
- 0% is the container input; 100% is its output; 50% is linear.
- SATURATION and DELAY blend inside TAPE; TAPE, INPUT, DYNAMICS, RACK,
  AUTOTUNE, SPACE, VINYL and OUTPUT use the wrapper.
- A preset and host automation restore all ten values.

### Free chain (P11)

- Default order is bit-exact against the P10 build.
- Every order contains all eight blocks once; the limiter is always last.
- 32 seeded permutations stay finite, free of NaN and under the clip ceiling.
- The order round-trips through state and through a preset.
- Latency equals the sum of the active block latencies.

---

## 12. Risks

| Risk | Impact | Mitigation |
| --- | --- | --- |
| The user expects to split TAPE into SATURATION and DELAY | Disappointment | P11 moves TAPE as one block; P12 splits it with a tape-engine rewrite |
| Core reorder changes the sound | Presets no longer match | Default order is bit-exact; the order is stored in the preset; RESET ORDER |
| Block refactor breaks the machine | Tape regression | Null test the default order against P10 on every run |
| Parameter table grows too far | UI clutter and host automation | Two instances per type at launch; append later; the list and search scale |
| The drawn EQ curve disagrees with the sound | The user trusts a wrong picture | Curve and DSP use the same biquad coefficients; a response test compares them |
| High-Q biquads go unstable at low rates | Clicks or NaN | Double coefficients, clamp Q and frequency, test 48/96/192 kHz |
| EQ drag floods the host | GUI stalls | Begin/end gestures; repaint on change; one undo step |
| 12 bands x 2 EQ instances cost CPU | Dropouts | Flat bands skip; profile a 24-band worst case |
| Per-module MIX causes phase or latency | Blurred sound | Linear blend; delay the dry path by the node latency; MIX 0 test |
| Core MIX at 100% changes the calibrated sound | Presets no longer match | 100% is bit-exact against P6b; null test every core container |
| Two MIX controls on TAPE confuse | Users turn the wrong one | Module MIX in the header; internal controls keep names (TAPE MIX, TR MIX) |
| The 309-parameter table overwhelms users | UI clutter | 12 bands pre-allocated, five shown; host automation stays stable |
| The user expects Pro-Q 4 per-band dynamics | Unmet expectation | Per-band dynamics is an explicit non-goal for this pass |
| State format breaks old sessions | Lost work | Format 6 migration plus a bit-exact state test on every run |
| Graph swap clicks | Audio glitch | Rebuild off-thread, swap at a block boundary, crossfade one block |
| Latency jumps | Host misalignment | Report the sum; update on chain change; keep inserts zero-latency where possible |
| The chain list becomes another tab bar | Users still hunt | The list is always visible; search is one key; the ribbon shows the working set |
| Presets with inserts load on older builds | Silent missing processing | `+` badge, tooltip, status warning |
| Deck removal weakens identity | Panel feels generic | 3D scene in TAPE; mini-reel in the card; DECK key |
| Scope grows into buses and modulation | Endless project | Buses and modulation are explicit non-goals |

---

## 13. Non-goals

- No splitting TAPE into separate SATURATION and DELAY nodes in P11; the tape
  engine stays one block until P12.
- No buses, sends or parallel split paths in this pass.
- No per-module modulation matrix.
- No new DSP algorithms except `ParametricEq`; the other five types reuse
  stages that ship today.
- No per-band dynamics or per-band compressor (Pro-Q 4 style) in this pass.
- No more than 12 EQ bands in this pass.
- No new renderer, dependency, font file or UI library.
- No theme or palette rewrite in this pass.
- No binary distribution.

---

## 14. Decisions chosen as defaults

1. **Fixed machine, modular edges**: ten core containers in their calibrated
   order, plus PRE / MID / POST insert zones.
2. **The "+" is in the plan**: six addable types, two instances each at launch,
   four designed per type for later growth.
3. **State format 6** with a migration; old sessions and presets load with empty
   zones and the same sound.
4. **The chain has three views**: list (all modules), ribbon (working set),
   canvas (one module). The list is the "all at once" view.
5. **Serum 2 is the scaling reference**: list + expand + add + duplicates.
6. **The 23 pages become 10 containers**, six with sub-views.
7. **The master strip is always visible**: INPUT, MIX, OUTPUT, WIDTH.
8. **The deck is no longer a permanent band**; the 3D scene lives in TAPE.
9. **Themes do not change in this pass**; they are allowed later with the
   palette and atlas checks updated.
10. **The 780 x 664 floor stays**; the standard size stays 1060 x 916 for now.
11. **P11 removes the anchors**: the eight core blocks can move in any order,
    and the safety limiter always runs last.
12. **TAPE stays one block in P11**; splitting it into SATURATION and DELAY is
    P12.
13. **The insert EQ is a real graph EQ**: five permanent bands, up to twelve,
    per-band FREQ/GAIN/Q/TYPE, MIX and OUT, new `ParametricEq`. The core IN/OUT
    EQs stay `ThreeBandEq`.
14. **Every insert and every core container has its own MIX**; the global MIX
    stays in the master strip. The core MIX is an outer dry/wet; internal
    controls keep their names.
15. **Core MIX ships in P6c**: 10 parameters, 100% is bit-exact.

---

## 15. Reference implementation sketches

These snippets show the shape of each decision. They are sketches, not compiled
code: names such as `eqSpecs` and `defaultOrderTree()` stand for the real tables.
Each phase owns its real implementation and its checks.

### 15.1 Chain model (P6, P11)

```cpp
enum class ModuleKind {
    input, tape, saturation, delay, space, vinyl, dynamics,
    rack, autotune, output,
    insertEq, insertComp, insertDrive, insertFilter, insertDelay, insertSpace
};

struct ChainEntry {
    ModuleKind kind = ModuleKind::tape;
    int instance = 1;      // insert instance, 1..4; 0 for a core block
    bool bypass = false;
};

struct ChainState {
    std::vector<ChainEntry> pre;    // format 6
    std::vector<ChainEntry> mid;
    std::vector<ChainEntry> post;
    std::vector<ChainEntry> order;  // format 7: the whole chain
};
```

### 15.2 One container table (P1)

```cpp
struct ContainerSpec {
    const char* id;
    const char* name;
    int accent;
    int subViewCount;
    int p11Block;                 // P11 block index; -1 when it moves with TAPE
    std::size_t count;
    std::array<std::size_t, 32> controls;
};

inline constexpr std::array<ContainerSpec, 10> containerSpecs {{ /* ... */ }};

static_assert ([] {
    std::array<int, controlCount> seen {};
    for (const auto& c : containerSpecs)
        for (std::size_t i = 0; i < c.count; ++i)
            ++seen[c.controls[i]];
    return std::all_of (seen.begin(), seen.end(), [] (int n) { return n == 1; });
}(), "every control belongs to exactly one container");
```

The assert turns the current debug failure (seven controls in two pages) into a
compile error.

### 15.3 Insert parameter blocks (P6)

```cpp
struct ParamSpec {
    const char* id;
    const char* name;
    float min, max, step, def;
};

static void addInsertBlock (juce::AudioProcessorValueTreeState::ParameterLayout& layout,
                            const juce::String& prefix,
                            const ParamSpec* specs, std::size_t count)
{
    for (std::size_t i = 0; i < count; ++i) {
        const auto& s = specs[i];
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { prefix + s.id, 1 },
            prefix + s.name,
            juce::NormalisableRange<float> { s.min, s.max, s.step },
            s.def));
    }
}

// Two EQ instances: ins_eq1_low ... ins_eq2_q
for (int instance = 1; instance <= 2; ++instance)
    addInsertBlock (layout, "ins_eq" + juce::String (instance) + "_",
                    eqSpecs, std::size (eqSpecs));
```

### 15.4 State tree and migration (P6, P11)

```cpp
juce::ValueTree chainToTree (const std::vector<ChainEntry>& order)
{
    juce::ValueTree tree { "chain" };
    for (const auto& entry : order) {
        juce::ValueTree node { "module" };
        node.setProperty ("kind", moduleKindName (entry.kind), nullptr);
        node.setProperty ("instance", entry.instance, nullptr);
        node.setProperty ("bypass", entry.bypass, nullptr);
        tree.addChild (node, -1, nullptr);
    }
    return tree;
}

void migrate (juce::ValueTree& tree, int fromFormat)
{
    if (fromFormat < 6) tree.addChild (defaultZoneTree(), -1, nullptr);
    if (fromFormat < 7) tree.addChild (defaultOrderTree(), -1, nullptr);
}
```

### 15.5 DSP nodes and the serial graph (P6, P11)

```cpp
struct ChainNode {
    virtual ~ChainNode() = default;
    virtual void prepare (double sampleRate, int blockSize) = 0;
    virtual void reset() = 0;
    virtual void process (juce::AudioBuffer<float>& buffer) = 0;
    virtual int latencySamples() const noexcept { return 0; }
    bool bypass = false;
};

class ChainGraph {
public:
    void prepare (double sampleRate, int blockSize)
    {
        for (auto& node : nodes)
            node->prepare (sampleRate, blockSize);
    }

    void process (juce::AudioBuffer<float>& buffer)
    {
        for (auto& node : nodes)
            if (! node->bypass)
                node->process (buffer);
    }

    int latency() const
    {
        int total = 0;
        for (const auto& node : nodes)
            total += node->latencySamples();
        return total;
    }

private:
    std::vector<std::unique_ptr<ChainNode>> nodes;
};
```

### 15.6 Off-thread graph swap (P6)

```cpp
std::unique_ptr<ChainGraph> active, pending;
juce::SpinLock pendingLock;
std::atomic<bool> swapRequested { false };

// Message thread: build and prepare a new graph.
void Processor::requestChain (const ChainState& next)
{
    auto built = std::make_unique<ChainGraph> (next, ...); // build from the state
    built->prepare (getSampleRate(), getBlockSize());

    const juce::SpinLock::ScopedLockType lock (pendingLock);
    pending = std::move (built);
    swapRequested.store (true, std::memory_order_release);
}

// Audio thread: swap at a block boundary. No allocation, no blocking lock.
if (swapRequested.load (std::memory_order_acquire)) {
    const juce::SpinLock::ScopedTryLockType lock (pendingLock);
    if (lock.isLocked() && pending != nullptr) {
        active.swap (pending);
        swapRequested.store (false, std::memory_order_release);
    }
}
// The old graph lands back in `pending` and is freed on the message thread.
```

### 15.7 Chain list and drag reorder (P7)

```cpp
class ChainListModel final : public juce::ListBoxModel
{
public:
    int getNumRows() override { return static_cast<int> (entries.size()); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height,
                           bool selected) override
    {
        const auto& entry = entries[static_cast<std::size_t> (row)];
        g.fillAll (selected ? accent.withAlpha (0.18f) : colours.surface);
        g.setColour (entry.bypass ? colours.textDim : colours.text);
        g.drawText (nameOf (entry), 12, 0, width - 12, height,
                    juce::Justification::centredLeft);
    }

    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override
    {
        return rows.isEmpty() ? juce::var() : juce::var (rows[0]);
    }

    void move (int from, int to)
    {
        auto entry = entries[static_cast<std::size_t> (from)];
        entries.erase (entries.begin() + from);
        entries.insert (entries.begin() + to, entry);
        if (onChange) onChange();
    }

    std::function<void()> onChange;

private:
    std::vector<ChainEntry> entries;
    UiPalette colours;   // PanelPaint.h
    juce::Colour accent;
};
```

`move()` is one undo step. The list paints only visible rows; it never touches
the audio thread.

### 15.8 Gauge drawing (P4)

```cpp
void drawGauge (juce::Graphics& g, juce::Rectangle<float> area, float value,
                juce::Colour accent, juce::Colour track)
{
    const auto centre = area.getCentre();
    const auto radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 4.0f;
    constexpr float start = -2.356194f;   // -135 degrees
    constexpr float end   =  2.356194f;   // +135 degrees

    juce::Path full;
    full.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, start, end, true);
    g.setColour (track);
    g.strokePath (full, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));

    juce::Path live;
    live.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, start,
                        juce::jmap (value, 0.0f, 1.0f, start, end), true);
    g.setColour (accent);
    g.strokePath (live, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
}
```

### 15.9 Free order and the limiter guard (P11)

```cpp
bool isValidOrder (const std::vector<ChainEntry>& order)
{
    std::array<int, blockCount> seen {};
    for (const auto& entry : order)
        if (isCoreBlock (entry.kind))
            ++seen[static_cast<std::size_t> (blockOf (entry.kind))];

    return std::all_of (seen.begin(), seen.end(), [] (int n) { return n == 1; });
}

void moveBlock (std::vector<ChainEntry>& order, int from, int to)
{
    if (from == to) return;
    auto entry = order[static_cast<std::size_t> (from)];
    order.erase (order.begin() + from);
    order.insert (order.begin() + to, entry);
}
```

The limiter is not in `order`. `isValidOrder` is the guard; `moveBlock` is the
drag handler. The audio path is always `order -> limiter -> host`.

### 15.10 Container coverage check (P1)

```python
# tests/parameters/check_containers.py (sketch)
import collections

seen = collections.Counter()
for spec in container_specs:
    for index in spec.controls:
        seen[index] += 1

assert sorted(seen) == list(range(100)), "every control once"
assert all(count == 1 for count in seen.values()), "no control twice"
```

15.5, 15.6 and 15.9 are the same code for inserts and for the P11 blocks. That is
the point of the node interface: the engine does not care whether a node is a
core stage or an insert.

### 15.11 Graph EQ parameters (P6b)

```cpp
for (int instance = 1; instance <= 2; ++instance) {
    const auto p = "ins_eq" + juce::String (instance) + "_";

    for (int band = 1; band <= 12; ++band) {
        const auto b = p + "b" + juce::String (band) + "_";

        add (b + "freq", "FREQ",  20.0f, 20000.0f, 1.0f, defaultHz (band));
        add (b + "gain", "GAIN", -18.0f,    18.0f, 0.1f, defaultGain (band));
        add (b + "q",    "Q",      0.1f,    18.0f, 0.01f, defaultQ (band));

        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { b + "type", 1 }, "TYPE",
            juce::StringArray { "BELL", "LOW SHELF", "HIGH SHELF",
                                "HP", "LP", "NOTCH" },
            defaultType (band)));
    }

    add (p + "mix",      "MIX",       0.0f, 100.0f, 0.1f, 100.0f);
    add (p + "out_gain", "OUT GAIN", -12.0f,  12.0f, 0.1f,   0.0f);
}
```

`add()` is a local float helper with the same shape as `addInsertBlock()` in
15.3. Bands 1-5 use the defaults from 5.2.1; bands 6-12 default to a bell at
1 kHz, 0 dB, Q 1. The block is 36 floats, 12 choices, MIX and OUT: 50 per
instance, 100 for the two EQ instances.

### 15.12 `ParametricEq` node (P6b)

```cpp
enum class BandType { bell, lowShelf, highShelf, highPass, lowPass, notch };

struct BandParams {
    float freq = 1000.0f;
    float gain = 0.0f;
    float q = 0.707f;
    BandType type = BandType::bell;
};

struct Params {
    std::array<BandParams, 12> bands;
    int activeBands = 5;
    float outGain = 0.0f;
};

struct Biquad {
    void set (BandType type, double sr, double hz, double q, double gainDb) noexcept;
    float process (float input) noexcept;
    double magnitude (double hz, double sr) const noexcept;

    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;
};

struct ParametricEq {
    void prepare (double sampleRate) noexcept;
    void setParams (const Params& next) noexcept;
    void process (juce::AudioBuffer<float>& buffer) noexcept;
    double magnitudeDb (double hz) const noexcept;

private:
    std::array<std::array<Biquad, 2>, 12> bands;   // band x L / R
    double rate = 48000.0;
    Params params {};
    bool active = false;
};
```

RBJ cookbook coefficients in double. Only `activeBands` run; HP and LP are
12 dB per octave. When the five default bands are neutral, no added band is
active and OUT is 0 dB, `active` is false and the buffer is untouched. That is
the bit-exact flat path. MIX is applied by the node wrapper, not by this stage.
The curve shows the bands and OUT, not MIX; MIX is a dry/wet blend and does not
change the shape.

### 15.13 EQ node drag (P6b)

```cpp
float xToHz (float x, juce::Rectangle<float> area) noexcept
{
    const auto t = juce::jlimit (0.0f, 1.0f,
                                 (x - area.getX()) / area.getWidth());
    return 20.0f * std::pow (1000.0f, t);   // 20 Hz .. 20 kHz
}

float yToDb (float y, juce::Rectangle<float> area) noexcept
{
    const auto t = juce::jlimit (0.0f, 1.0f,
                                 (area.getBottom() - y) / area.getHeight());
    return juce::jmap (t, -18.0f, 18.0f);
}

int addBand (float x, const juce::Rectangle<float>& area, Params& p) noexcept
{
    if (p.activeBands >= 12)
        return -1;

    auto& band = p.bands[static_cast<std::size_t> (p.activeBands++)];
    band.freq = xToHz (x, area);
    band.gain = 0.0f;
    band.q = 1.0f;
    band.type = BandType::bell;
    return p.activeBands - 1;
}
```

Click empty space to add a band at that frequency. Click a node to select it;
drag for frequency and gain; wheel for Q; double-click to reset. REMOVE is shown
only for bands 6-12. On drag start, call `beginChangeGesture`; on each move, set
the parameter through `setValueNotifyingHost`; on mouse up, call
`endChangeGesture`. One drag is one undo step. The curve repaints from the same
parameter values, not from the audio node.

### 15.14 Per-module MIX (P6)

```cpp
class MixNode final : public ChainNode {
public:
    explicit MixNode (std::unique_ptr<ChainNode> innerNode)
        : inner (std::move (innerNode)) {}

    void prepare (double sr, int blockSize) override
    {
        inner->prepare (sr, blockSize);
        dry.setSize (2, blockSize, false, true, true);
    }

    void process (juce::AudioBuffer<float>& buffer) override
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            dry.copyFrom (ch, 0, buffer, ch, 0, buffer.getNumSamples());

        inner->process (buffer);

        const auto m = mix.load (std::memory_order_relaxed);
        if (m >= 1.0f)
            return;   // wet only; the inner output is untouched

        if (m <= 0.0f) {
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                buffer.copyFrom (ch, 0, dry, ch, 0, buffer.getNumSamples());
            return;
        }

        for (int ch = 0; ch < buffer.getNumChannels(); ++ch) {
            auto* wet = buffer.getWritePointer (ch);
            const auto* d = dry.getReadPointer (ch);
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                wet[i] = d[i] * (1.0f - m) + wet[i] * m;
        }
    }

    std::unique_ptr<ChainNode> inner;
    std::atomic<float> mix { 1.0f };
    juce::AudioBuffer<float> dry;
};
```

The dry buffer is sized in `prepare`, so `process` does not allocate. MIX 0% is
dry, 100% is wet; both ends skip the blend, so they are bit-exact. Every insert
and the eight independent core blocks are wrapped in one of these; the global
MIX stays in the master strip. Inserts are zero latency today; a future
latency-bearing node delays the dry path by its latency before the blend.

### 15.15 Core MIX (P6c)

```cpp
// Eight independent core containers.
node = std::make_unique<MixNode> (std::move (stage));

// TAPE keeps its internal MIX. SATURATION and DELAY blend at their taps.
class TapeEngine {
public:
    void setSubMix (float saturation, float delay) noexcept
    {
        saturationMix.store (saturation, std::memory_order_relaxed);
        delayMix.store (delay, std::memory_order_relaxed);
    }

private:
    std::atomic<float> saturationMix { 1.0f };
    std::atomic<float> delayMix { 1.0f };
};
```

Inside `TapeEngine::process`, at the saturation tap and at the delay tap:

```cpp
static float blend (float dry, float wet, float m) noexcept
{
    if (m >= 1.0f) return wet;
    if (m <= 0.0f) return dry;
    return dry * (1.0f - m) + wet * m;
}

const auto sMix = saturationMix.load (std::memory_order_relaxed);
const auto dMix = delayMix.load (std::memory_order_relaxed);
out = blend (dry, wet, sMix);   // saturation tap
out = blend (dry, wet, dMix);   // delay tap
```

The core MIX is an outer wrapper. TAPE's own MIX stays a separate control with
its own name. `MixNode` is the same class as 15.14; no second mixer is needed.
