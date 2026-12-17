# Mix Box modular architecture and interface redesign

**Design plan for evolving MiBoX from a single-purpose tape simulator into a modular 20+ FX Mix Box with clean extension seams for a future Serum 2-style instrument target.**

| Field | Value |
| --- | --- |
| **Status** | Implemented & Verified (`Stage 0`, `P1–P11` — legacy 23-tab UI & legacy harnesses removed; pure V4 Mix Box UI shell with `MixBoxLookAndFeel` & `EngineBlockContext`, drag-and-drop & keyboard-navigable Rack Strip with 2 px focus rings + inline bypass dot, multi-row `ALL` grid, searchable `PRE`/`MID`/`POST` insert picker, Shift-fine/double-click Graph EQ, Preset Browser with tag chips + `[+]`/`[ORDER]` badges, flat 270° gauges, bar-pair I/O meters + mobile `I/O` sheet, `REDUCED MOTION` setting, newer-build chain compatibility status banner, WCAG 2.2 AA contrast verified across all 5 stock palettes, `317` APVTS params, `nonlinStateFormat = 7`, `mibox_core` alias, `581/581` `uk.txt` 100%, `128` themed widgets, `5/5` CTest (`123/123` `header_render`), `eq_graph_test`, `v4_layout_test`, `17/17` Python gates, `0` warnings; `MiBoX Synth` voices deferred per §13b) |
| **Scope** | `Source/` refactor into `mibox_core`, 2-tier Rack UI, `PRE`/`MID`/`POST` insert zones (`P6–P10`), free chain (`P11`), and zero-cost `Synth` hooks (`§13b`) |
| **Explicitly Out of Scope** | Changing host plugin IDs (`Manu`/`Zy59`/`com.mcsmes.mibox`), splitting `TAPE` before `P12`, active synth voices/mod-matrix UI in Release 1, binary distribution |
| **Grounded Baseline** | `155` registered parameters (`ParameterTable.cpp`), `102` `controlSpecs`, `35` factory presets (`144` set / `16` excluded), `470` UI strings (`100 %` `uk.txt`), `124` theme widgets, `nonlinStateFormat = 5` |
| **Related Docs** | [architecture.md](architecture.md), [signal-path.md](signal-path.md), [tests/README.md](../tests/README.md), [release-checklist.md](release-checklist.md) |

A plan to evolve **MiBoX** from a single-purpose tape simulator (`FirstAudioProcessor`,
`TapeBlockState`, `processTapeEngine`) into a modular **20+ FX Mix Box** where the
tape engine is one slot module among many rather than the root of the system —
and with clean extension hooks reserved for a future Serum 2-style instrument/synth
layer without breaking FX-track host workflows.

This plan ships in clean releases:
- **Prerequisite (`Baseline`)**: Fix pre-existing `j37_reference_render` and `j37_processor_boundary_tests` failures in `build-tests/` so the audio baseline is green before touching structure.
- **Stage 0 (`Foundation Overhaul`)**: Review and refactor the 4 core architectural pillars (DSP graph contract, scalable IDs/presets/state, 2-tier rack UI shell, and de-taping internal naming while keeping host ABI/IDs immutable).
- **Release 1A (`P0–P5`, `P8–P9`)**: UI shell, 10 core containers (demoting `TapeScene` into `02 · TAPE`), and preset browser with tags/search and **zero parameter or DSP changes** (stays on state format 5 and `155` parameters).
- **Release 1B (`P6`, `P6b`, `P6c`, `P7`, `P10`)**: Three insert zones (`PRE`, `MID`, `POST`), `ParametricEq`, 20+ FX slot compatibility, and per-container `MIX` (`317` parameters, state format 6).
- **Release 2 (`P11`)**: Free chain order of atomic core blocks (`ChainNode`, state format 7).
- **Future Extension (Deferred — Design Hooks Only Now)**: Serum 2-style Sound Source / Synth target sharing `mibox_core` (`ModulationRouter`, `ProcessContext` with MIDI/Audio, dual CMake target vs hybrid analysis).

## 0. Architecture evolution snapshot

| Pillar | Was (Tape Simulator) | Target (Modular Mix Box, NOW) | Headroom for Future Instruments (LATER) |
| --- | --- | --- | --- |
| **DSP Topology** | Monolithic `processTapeEngine` + `processOneSample` + `processPostMachineStages`; 26 fixed rack stages | Slot-based `ChainGraph` (`PRE`/`MID`/`POST` zones now, atomic `ChainNode`s in P11); shared oversampling envelope & active-node PDC | `SlotKind::Generator` / `ISoundSource` slots at head of graph; `ProcessContext` carries `MidiBufferView` + `AudioBuffer` + modulation spans |
| **Tape Role** | Root abstraction (`TapeBlockState`, `FirstAudioProcessor`, deck dominates 30-36% of UI) | One `TapeModule` (`TapeNode`) in the rack; metallic 3D deck lives inside `TAPE`; Master strip keeps compact transport controls | `TAPE` becomes one colour/saturation processor downstream of synth voices or live audio |
| **Parameters & State** | Flat `155`-param `ParameterTable.cpp` + `102` `controlSpecs`; `nonlinStateFormat = 5` | Prefix-scoped slot parameter blocks (`ins_<type><idx>_*`, `core_*_mix`, `317` params); JSON/ValueTree chain serialization (`v6`/`v7`) | Pre-reserved `MacroBank` (4-8 macros) & `ModulationRouter` parameter/route offsets without breaking `v5/v6` presets |
| **UI Architecture** | 4 families × 23 hidden tabs; 105+ knobs hidden at once | 2-tier Rack: unified scrollable `Rack Strip` (+ single pinned `+` + `☰ ALL` grid) + expanded active Slot Editor + fixed Master & I/O | Generator rack/oscillator slot cards reuse the exact 2-tier card + expanded canvas pattern |
| **Targets & Buses** | Single `first` target (`IS_SYNTH=FALSE`, `NEEDS_MIDI_INPUT=TRUE`, `VST3_CATEGORIES Fx Instrument`, `CLAP audio-effect`) | Same `Zy59`/`com.mcsmes.mibox` FX identity preserved; core extracted to static `mibox_core` library | Add second `MiBoX Synth` CMake target (`IS_SYNTH=TRUE`, new IDs, optional sidechain in) over `mibox_core` for Cubase/CLAP |
| **Code Naming** | Internal `J37*` / `j37*`, `FirstAudioProcessor`, `TapeBlockState` across all layers | Host IDs stay immutable; internal code moves to `mibox::*`, `MixBoxProcessor`, `EngineBlockContext`, `DeckScene` | Clean multi-product naming (`mibox_core` shared between FX and Synth targets) |

Early dual-bar HTML explorations (`01-standard.html` and `02-free-chain.html`) live in `docs/mockups/`; they are **superseded** by the V3 single-row `Rack Strip` + pinned `[+]` + `[☰ ALL]` layout in `§3.2` (with `3D / DECK` removed).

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
| Almost everything is hidden | 114 knobs (`102` in `controlSpecs` plus `6` on `COMP` and `6` on `AUTOTUNE`), 23 pages, at most 9 knobs on a page | At least 105 knobs are invisible at any moment |
| One stage is split across pages | The tape machine alone spans BASIC, MACHINE, SATURATION, CHARACTER, NOISE and SUBFUND; vinyl spans NOISE, VINYL and RECORD | The user must learn the page map, not the signal path |
| The page map is not the signal path | IN EQ sits in SETUP, OUT EQ in FX, VINYL in BOX, SPACE in FX; in the real chain IR, SPACE and VINYL are last (stages 36-38) | Two identical EQs live in different families |
| The navigation is two levels deep | 4 family keys + 23 page keys in an 84 px header | The user must guess the family before seeing the page name |
| The deck owns the window | 236 px at the 664 px floor (36 %) and 278 px at the 916 px default (30 %) | The working area is the smallest band |
| The meters own the width | 26 % of the width, four dials and twenty numeric rows | A quarter of the panel repeats numbers |
| No state overview | No surface shows which of the 26 rack stages or 9 sources is active | "What is doing something?" is a page-by-page answer |
| The page tables can drift | `controlSpecs` declares INPUT, BRIGHT, TONE, MIX, WIDTH, OUTPUT and ST LINK as MACHINE; `tabSpecs` shows all seven on BASIC | The debug cross-check in `setUpControlStrip()` asserts on this today |
| Nothing can be added | The 26 rack stages are fixed in order; there is no second EQ, compressor or delay inside the plugin | The user must leave the plugin and use the DAW chain |
| Settings are mixed with sound | SETTINGS holds oversampling, language, renderer, UI scale, theme, anti-phase and help | A machine setting and an app preference look the same |
| No way to search | None | Finding one knob among 114 is memory work |
| Translation & preset contracts | `155` registered parameters (`ParameterTable.cpp`), `35` factory presets, `470` UI strings gated at 100 % Ukrainian coverage | Any new module/control must keep preset exclusion, dirty-tracking, and `uk.txt` 100 % green |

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
| TOP BAR  preset(tags/search/USER) | A/B RND undo | DELTA BYPASS ENGINE ⚙ | 52
+---------------------------------------------------------------+
| RACK STRIP  [01 INPUT][02 TAPE][03 SAT]..◄► | [+][☰ ALL]      |  84
+---------------------------------------------------------------+
|                                            |                  |
| MODULE CANVAS                              | I/O PANEL        | flex
| one module open (3D metallic deck in TAPE; | IN / OUT bars    |
| EQ curve strictly in EQ/IN-OUT EQ; gauges) | GR + metrics     |
+---------------------------------------------------------------+
| MASTER   INPUT  MIX  OUTPUT  WIDTH  | transport: Stop Play Start Spindown |  56
+---------------------------------------------------------------+
```

```mermaid
flowchart LR
    In["Host Audio + MIDI"] --> OvsUp["Oversampler Up (1x-8x)"]
    OvsUp --> PRE["PRE Zone (Inserts)"]
    PRE --> CoreIn["01 INPUT (stages 1-5)"]
    CoreIn --> Tape["02-04 TAPE / SAT / DELAY (6-21 + AutoGain)"]
    Tape --> MID["MID Zone (Inserts)"]
    MID --> MidCore["OUT EQ (22) -> NEURAL (23) -> TR (24) -> RACK (24.5) -> TUNE (25) -> COMP (26) -> BLEED/WIDTH/OUT (27-30)"]
    MidCore --> Prot["Safety Limiter + SoftClip + Polarity + LoFi + Bypass/Delta (31-35)"]
    Prot --> Tail["IR (36) -> SPACE (37) -> VINYL (38)"]
    Tail --> POST["POST Zone (Inserts)"]
    POST --> PostLim["PostEffectsSafetyLimiter"]
    PostLim --> OvsDn["Oversampler Down"]
    OvsDn --> Out["Host Out"]
```

> **Why & What - Three Fixed Zones Before Free Chain**
>
> **What:** Release 1B keeps the 10 calibrated core containers anchored and adds three reorderable insert zones (`PRE`, `MID`, `POST`), deferring full core reordering to Release 2 (`P11`).
>
> **Why:** Every existing preset (`35` factory presets) assumes MiBoX's calibrated stage order; making every core block reorderable on day one requires splitting interleaved DSP stages (`processTapeEngine` + `processPostMachineStages`) and invalidates sound identity before inserts even ship. Does *not* solve reordering `TAPE` relative to `SPACE` in Release 1B (`P11` solves that via atomic `ChainNode` boundaries).
>
> **Alternatives considered:**
> - *Ship full free-chain ordering in Release 1:* cleaner conceptually, but couples UI redesign with high-risk DSP engine decomposition and doubles time-to-ship.
>
> **Fallback:** `PRE`/`MID`/`POST` already covers 90 % of mixing workflows (pre-saturation EQ, mid character delay, post-vinyl polish) cleanly behind `nonlinStateFormat = 6`.

### 3.1 Why the machine stays fixed

A preset is a list of values for a known order of stages. The order is part of
the product. If the tape could move after the reverb, the preset "British Valve"
would no longer describe the same sound, and two users with the same preset
would hear different things.

So, in the first release, the ten core containers keep their order and cannot be
removed. What the user can change is what goes **around** them:

- **PRE zone**: right before stage 1 (input trim), inside the oversampled engine rate. For a pre-EQ, a boost, a filter, a comp.
- **MID zone**: immediately after stage 21 (sub-fundamental join — i.e., after tape `MIX`, repitch, output glue and `AUTO GAIN`), and **before** stage 22 (`OUT EQ` & protection). This keeps `AutoGainCompensator` locked strictly to the tape machine's own input/output reference while ensuring MID boosts remain caught by the safety limiter and soft clipper.
- **POST zone**: right after stage 38 (`VINYL`), followed by `PostEffectsSafetyLimiter` so post-stage boosts cannot overshoot clipping limits.

Each zone is a list of inserted modules. The user can add, remove, reorder and
bypass them. The machine itself stays put until P11.

This is the answer to "fixed path = product": the fixed path is the anchor, not
a ban on new modules. Presets gain one new field (the zone lists); they do not
lose their meaning.

P11 removes the anchors. Because the real DSP interleaves `OUT EQ` (22),
`Neural` (23), `Transient` (24), `FX Rack` (24.5), `Autotune` (25), `Comp` (26),
`OUTPUT trim` (30) and `IR` (36) across [signal-path.md](signal-path.md), P11 uses
**atomic `ChainNode` boundaries** (splitting those interleaved stages rather than
fusing non-adjacent stages) so the default order stays **bit-exact** against
stages 1-38. The protection tail (`Limiter + SoftClipper + Polarity`) and
`Bypass/Delta` wrapper stay fixed last. An old preset gets the default order and
sounds identical.

> **Why & What - Unified Rack Strip + One Pinned `+` vs. Double Navigation Bars**
>
> **What:** Merge `CHAIN` and `RIBBON` into one scrollable 84 px `Rack Strip` with **one permanently docked `[+]` button** and **`[☰ ALL]`** expand overlay on the far right edge.
>
> **Why:** Two stacked navigation bars waste ~168 px of vertical height, while multiple inline `+ PRE` / `+ MID` / `+ POST` buttons add visual clutter and disappear during horizontal scroll. Does *not* eliminate drag-and-drop placement: users add via the single pinned `+` and drag cards freely within or across `PRE` / `MID` / `POST`.
>
> **Alternatives considered:**
> - *Per-zone `+` seams inside the scrollable ribbon:* quick zone targeting, but creates noisy gaps between cards and forces users to scroll horizontally to add modules.
>
> **Fallback:** Keyboard focus + `[☰ ALL]` grid drawer always shows every zone boundary explicitly for long 20+ module chains.

### 3.2 The chain has two tiers (merged strip + on-demand full list)

Stacking a chip bar (`CHAIN`) above a card bar (`RIBBON`) duplicates navigation
and consumes ~168 px of height. MiBoX merges them into **one unified Rack Strip**
plus an expandable **List view**:

1. **Unified Rack Strip (Tier 1, always visible):** One scrollable horizontal row
   of compact module cards in signal order, paired with **one single `+` add
   button permanently docked/pinned at the far right end** next to `☰ ALL`
   (outside the scroll viewport, so adding a module never requires scrolling to
   the end). Clicking `+` adds a module, and the user freely drags cards into the
   desired position (`PRE` / `MID` / `POST`). Each card carries its stage badge,
   state dot (`IN PATH` / `OUT`), mini curve/icon, drag handle, and inline
   `MIX %` readout. A `☰ ALL` toggle on the right opens an expandable multi-row /
   vertical list overlay (like Serum 2's expand mode) for 15-20+ module chains
   without sacrificing canvas height at rest.
2. **Module Canvas (Tier 2):** The expanded editor for the selected module, with its
   modern controls and visualizers.

Every card shows its `MIX`; the global `MIX` stays in the master strip.

"All parameters fit" was never true and does not need to be. What must fit is
one clean scrollable **Rack Strip** at rest, with one-click expansion when chains grow.

### 3.3 Container view

- Header: breadcrumb, title, true stage number, state, RESET, sub-view chips.
- Content: gauges, selectors and a read-only visual.
- Sub-views are limited to four and never nest.
- Insert modules reuse the same header with an insert badge, a MIX value and a
  REMOVE key. Core headers show their module MIX next to RESET.

### 3.4 Master strip

Four compact modern gauges: `INPUT`, `MIX`, `OUTPUT`, `WIDTH`. Right side: clean
vector transport controls (`Stop` / `Play` / `Start` / `SPINDOWN` buttons — keeping the `SPINDOWN` label rather than renaming it to `BRAKE` — plus compact
status indicator). There is **no** `3D / DECK` drawer button — the Master
transport controls cover everyday transport on every tab, while the full metallic
3D deck lives directly inside `02 · TAPE`. BPM and harmonics live inside `TAPE`.

### 3.5 I/O panel

- `IN` and `OUT`: clean smooth stereo bar pairs with RMS fill and peak-hold line.
- `PEAK`, `RMS`, `LUFS`, `GR` in crisp aligned tabular rows (no heavy boxed chrome).
- `COMP`: one unified gain-reduction meter bar rather than legacy `COMP IN`/`COMP OUT` text boxes.
- 196 px standard, 160 px compact.

### 3.6 Tape visualizer (`02 · TAPE`)

- Inside `02 · TAPE`, the **metallic 3D reel-to-reel deck** (`DeckScene`: brushed
  metallic reels, tape path ribbon, heads, and reactive drive telemetry) stays the
  signature centerpiece, framed cleanly inside the modern flat card **without**
  corner screws or heavy industrial bezels.
- `TAPE`'s readout shows **transport + tape harmonic / hysteresis drive telemetry
  (`Even / Odd` THD)** — **never an EQ frequency curve** (spectrum/Bode EQ graphs
  belong strictly to `EQ` inserts and `IN EQ` / `OUT EQ`).
- No separate `3D / DECK` toggle or extra pop-out deck drawer is needed above the
  Master bar: the compact transport buttons in `MASTER` handle Start/Stop/Play/SPINDOWN
  from any module tab.

### 3.7 Top Bar, Engine Drawer & Settings Mapping

Every existing header switch and utility control stays accounted for without cluttering the rack:

- **Top Bar (`52 px`):** Unified Preset selector (`FACTORY` + `USER` presets,
  categories, tag chips, search), `A/B`, `COPY`, `UNDO`/`REDO`, **`RND`**
  (randomize sonic controls), monitoring toggles **`BYPASS`** and **`DELTA`**,
  `LEVELS` (show/hide right I/O meter rail), quick **`ENGINE`** drawer key, and
  **`⚙ SETTINGS`** gear key.
- **`ENGINE` quick drawer:** Whole-machine switches **`POLARITY`**, **`AUTO GAIN`**,
  **`OSCRING`** (`osc_on`), and **`GLUE COMP`** (`glue_on`), alongside `OVERSAMPLING`
  (`Off / 2x / 4x / 8x`), `ANTI-PHASE`, and `UI SOUNDS`.
- **`⚙ SETTINGS` sheet (`INTERFACE` & tools):** Theme switcher (`IVORY` / `CHARCOAL`
  / `METAL` / `DARK METAL` / `WHITE MONSTER` / `USER`), **`USER THEME`** custom
  palette editor, `LANGUAGE` (`en` / `uk`), `UI SCALE` (`75-150 %`), **`PARAMETERS`**
  full parameter sheet, and **`GUIDE`** manual.

---

## 4. The 10 core containers

Every one of the **102** knob parameters (`controlSpecs`, indices `0..101`) belongs to
exactly one container. `COMP`'s `6` own sliders and `AUTOTUNE`'s `6` controls sit
outside `controlSpecs` and are marked with an asterisk (`102 + 12 = 114` knobs).

| # | Container | Controls (`controlSpecs` index) | Count | Primary | Sub-views | P11 atomic nodes |
| --- | --- | --- | ---: | --- | --- | --- |
| 1 | INPUT | 0, 28, 29, 45-47, 51-56 | 12 | INPUT | GAIN / IN EQ | `InputNode` (stages 1-5) |
| 2 | TAPE | 3, 4, 5, 6, 30, 31, 32 | 7 | TONE | none | `TapeNode` (stages 6-21, with SATURATION & DELAY) |
| 3 | SATURATION | 1, 2, 10-22, 27, 64, 65 | 18 | DRIVE | CORE / AMP / MODELS | Inside `TapeNode`, except `NeuralNode` (23) & `IrNode` (36) |
| 4 | DELAY | 23, 24, 25, 60, 69, 70, 71 | 7 | DLY LVL | none | Inside `TapeNode` (P12 splits) |
| 5 | SPACE | 33, 34, 66, 67, 68, 72 | 6 | REVERB | none | `SpaceNode` (stage 37) |
| 6 | VINYL | 26, 35-38, 40-44 | 10 | VINYL | NOISE / VINYL / FAULTS | `VinylNode` (stage 38) |
| 7 | DYNAMICS | 61, 62, 63, 98, 100, 101 + comp x6 | 6 + 6* | TR MIX | TRANSIENT / COMP | `TransientNode` (24) & `CompNode` (26) |
| 8 | RACK | 73-97, 99 | 26 | none (four groups) | DRIVE / SHAPE / MOTION / PITCH | `RackNode` (stage 24.5) |
| 9 | AUTOTUNE | autotune x6 | 6* | TUNE AMOUNT | none | `AutotuneNode` (stage 25) |
| 10 | OUTPUT | 7, 8, 9, 39, 48-50, 57-59 | 10 | OUTPUT | MASTER / OUT EQ | `OutEqNode` (22) & `OutputStageNode` (27-30) |

Coverage for `controlSpecs`: `12+7+18+7+6+10+6+26+10 = 102`. The ten module
`core_*_mix` parameters arrive in P6c outside `controlSpecs` and do not change this count.

**UI display order vs. DSP audio order (important distinction):**
In the Rack Strip (building conceptually on the module sequence tested in `docs/mockups/01-standard.html`),
containers display in intuitive mixing order:
`INPUT → TAPE → SATURATION → DELAY → SPACE → VINYL → DYNAMICS → RACK → AUTOTUNE → OUTPUT`.
In **real audio execution** ([signal-path.md](signal-path.md) & `Source/ProcessorSignalPath.cpp`), stages run as:
`INPUT (1-5) → TAPE/SAT/DELAY (6-21) → OUT EQ (22) → NEURAL (23) → TRANSIENT (24) → RACK (24.5) → AUTOTUNE (25) → COMP (26) → BLEED/WIDTH/ANTI-PHASE/OUTPUT TRIM (27-30) → PROTECTION (31-35) → IR (36) → SPACE (37) → VINYL (38) → PostEffectsSafetyLimiter`.
Each container header prints its true audio stage number(s) from [signal-path.md](signal-path.md),
so UI grouping never misleads the user about audio order. Note that in Release 1 (`P0–P10`)
the fixed audio order is preserved **bit-for-bit**, while P11 makes the atomic
`ChainNode`s explicitly movable in audio order.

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
| PRE | before stage 1 (input trim) | none | EQ, COMP, DRIVE, FILTER |
| MID | after stage 21 (sub-fund join / auto-gain), before stage 22 (OUT EQ) | none | EQ, COMP, DELAY, SPACE, DRIVE, FILTER |
| POST | after stage 38 (VINYL), before final safety limiter | none | EQ, COMP, SPACE, FILTER |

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

- **One single `+` key pinned permanently on the far right end** of the Rack Strip
  (always visible without scrolling, beside `☰ ALL`) opens the module picker. The
  picker lists the six insert types, searches by name, and lets the user choose a
  target zone (`PRE` / `MID` / `POST`, defaulting to the active cursor zone or `POST`).
- A module card has a drag handle, a bypass key, a REMOVE key and a MIX value.
  Every insert type and every core container has a MIX. The module MIX is the
  outer dry/wet; internal controls keep their names (TAPE MIX, TR MIX, IR MIX).
- **Drag reorder works both inside a zone and across `PRE` ↔ `MID` ↔ `POST` zone
  boundaries** in the Rack Strip or `☰ ALL` list. The core containers remain
  anchors until P11.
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

- Existing **155** parameters (`ParameterTable.cpp`) keep their ids, ranges, defaults and automation.
- Each insert type has its own block: EQ 50, COMP 6, DRIVE 3, FILTER 4, DELAY 7,
  SPACE 6. Ids start `ins_eq1_b1_freq`, ... `ins_space4_mix`.
- The ten core containers add one MIX each: `core_input_mix` ... `core_output_mix`.
- Two instances of each insert type is **152 new parameters** (100 EQ, 52 others).
  Add the 10 core MIX: **162 new**. Four insert instances would be 304, plus 10
  core MIX = 314, appended in later builds.
- The existing **155** parameters plus 162 is **317** at modular launch (and **469**
  when 4 insert instances are active).
- Every added parameter must declare explicit factory-preset coverage or
  excluded-from-preset status (`tests/presets/check_presets.py`) and dirty-badge
  tracking (`tests/parameters/check_dirty_tracking.py`); all new UI captions, insert
  names, and hints must ship with 100 % `uk.txt` coverage (`check_translations.py`).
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
- P11 adds **format 7**: one ordered list of the atomic core blocks and the
  inserts. It stores the order only; values stay in the APVTS tree. An old
  session gets the default order and sounds identical.

### 6.3 Presets

- Factory and user presets store the zone lists, `"category"`, and an array of
  searchable `"tags"` alongside parameter values (validated by
  `tests/presets/check_presets.py`).
- Existing presets have no zone field (and optional empty tags); loading them
  writes empty zones.
- The Preset Browser exposes **category groups, clickable tag filter chips, and
  instant full-text search** matching preset name, category, and tags across both
  `FACTORY` and `USER` presets.
- A preset that uses inserts is not backward-compatible with older builds: the
  older build ignores the inserts and plays the core only. The preset browser
  marks such presets with a small `+` badge and a tooltip.

### 6.4 DSP

- Three serial insert chains: PRE before stage 1, MID between stages 21 and 22,
  POST after stage 38 (`VINYL`), inside `processTapeEngine` / `processPostMachineStages`
  so all stages sit inside the existing oversampled engine region and share one
  oversampling and latency boundary (note: benchmark worst-case 2x-8x CPU for
  24 `ParametricEq` biquads at 384-768 kHz engine rate).
- Each insert is a node with `prepare(sr, blockSize, numChannels)`, `process`,
  `reset`, `bypass`, and `latencySamples()`.
- The EQ insert is a `ParametricEq` node: 12 pre-allocated bands, five active,
  biquads, coefficients per block, zero latency, flat bypass. The curve reads the
  same coefficients, so it cannot drift from the sound.
- Every insert node and independent core block is wrapped in a `MixNode` stage:
  linear dry/wet blend smoothed per sample via `juce::LinearSmoothedValue<float>`
  (zero zipper noise on automation), with a pre-allocated dry-path delay ring sized
  to `maxNodeLatency` at the engine rate so latency-bearing nodes align phase.
  Inserts are zero latency today (`dryDelay` is zero-cost bypass), while `Autotune`
  and `IR` nodes use real delay alignment when wrapped in P6c/P11.
- SATURATION and DELAY blend at their taps inside the tape engine (using the same
  per-sample smoothed law); TAPE is wrapped as a whole and keeps its internal MIX.
- Bypass is a true pass-through: the node is not called and the buffer is untouched.
- **Zero-reset off-thread graph swap:** Node instances are pre-allocated in a
  keyed pool (`(ModuleKind, instance)`), so rebuilding `ChainGraph` on the message
  thread only rewires active pointers without clearing unrelated Delay/Reverb/Neural
  tails; old graphs retire onto a lock-free retirement slot/queue for message-thread
  cleanup (never destroyed under locks or on the audio thread), and an active topology
  change crossfades over one block via a pre-allocated `fadeScratch` buffer.

```mermaid
sequenceDiagram
    participant UI as Message Thread
    participant Pool as Persistent NodePool
    participant Swap as readyToSwap + retireSlot
    participant Audio as Audio Thread (processBlock)

    UI->>Pool: Look up keyed nodes (ModuleKind, instance)
    UI->>Swap: Reclaim retired ChainGraph off audio thread
    UI->>Swap: Build next ChainGraph (non-owning ptrs) & store release
    Audio->>Swap: exchange(nullptr, acquire) at block boundary
    alt New graph present
        Audio->>Audio: Run old & new 1 block, crossfade via fadeScratch
        Audio->>Swap: Publish retired old graph pointer
    end
    Audio->>Audio: Update active-only PDC via publishReportedLatency()
```
- Latency is the sum of **active (non-bypassed)** nodes; it is reported to the host
  and updated when the chain or bypass state changes.
- P11 reuses the same `ChainNode` interface across the **atomic** core blocks
  (`InputNode`, `TapeNode`, `OutEqNode`, `NeuralNode`, `TransientNode`, `RackNode`,
  `AutotuneNode`, `CompNode`, `OutputStageNode`, `IrNode`, `SpaceNode`, `VinylNode`),
  with `Protection` (`Limiter + SoftClipper + Polarity`) and `Bypass/Delta` fixed at
  the tail. The tape block wraps `processTapeEngine`'s core engine without rewriting
  it, and `AutoGainCompensator`'s reference tap stays locked across `Input -> Tape`
  or explicitly tracks the measured machine boundaries.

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

## 7. Multi-form-factor architecture & Layout

Desktop plug-in windows and handheld touchscreens (`JUCE_ANDROID` / `JUCE_IOS` Standalone)
cannot share one shrunk desktop layout: shrinking a 52 px header + 84 px strip +
canvas + 56 px master onto a `390 x 844` portrait or `800 x 360` landscape phone
leaves unusable touch targets and clips the canvas. Instead, `EditorLayout` resolves one
explicit `UiFormFactor` from platform + viewport dimensions (preserving
`Source/GUI/PhoneLayout.h`'s `phoneLayoutRenderOverride` seam so desktop render
harnesses still test phone geometry headlessly):

| Form Factor | Breakpoint / Trigger | Primary Navigation | Module Canvas | I/O & Master |
| --- | --- | --- | --- | --- |
| **`desktopLarge`** | Desktop, `w >= 1440`, `h >= 1000` | `Rack Strip` (10–12 cards + pinned `+` + `☰ ALL`) | 88 px gauges, wide visuals | `220 px` I/O panel, `56 px` Master |
| **`desktopStandard`** | Desktop, `w >= 1100`, `h >= 720` | `Rack Strip` (`84 px`, pinned `+` + `☰ ALL`) | Standard gauges (`56–72 px`) | `196 px` I/O panel, `56 px` Master |
| **`desktopCompact`** | Desktop floor down to `780 x 664` | `Rack Strip` (`74 px`, 3+ cards + pinned `+` + `☰ ALL`) | Compact `56 px` cells | `40 px` rail + `LEVELS` overlay, `52 px` Master |
| **`phoneLandscape`** | Handheld (or override), `w > h`, `h <= 720`, `w <= 1440` (e.g. `800 x 360`, `915 x 412`) | **Two-Column Split:** Left scrollable chain rail (`180–220 px`) + pinned `+ ADD` footer | Right `flex` canvas (paged touch grid / EQ) | Slim `40 px` top mini-bar; `44 px` bottom Master; `I/O` overlay sheet |
| **`phonePortrait`** | Handheld (or override), `w <= 600` (or `w <= 800`, `h > w`) (e.g. `390 x 844`) | **Master–Detail Drill-Down:** Full-screen vertical chain (`56–64 px` rows) + sticky `+ ADD` bar above Master | Pushes full-screen **Module Sheet** with `← Back`, sub-view pills & 2-col `48 px+` touch grid | `48 px` top bar (+ safe-area); `56 px` bottom Master + mini peak pill (tap for full `I/O` sheet) |

```mermaid
flowchart TD
    VP["Viewport (w, h, platform, safeArea, renderOverride)"] --> Resolve{"Resolve UiFormFactor"}
    Resolve -->|"Desktop >= 780x664"| Desk["Desktop Shell: Top Bar + Rack Strip (+ / ALL) + Canvas + I/O + Master"]
    Resolve -->|"Handheld Landscape (h <= 720)"| Land["Split Shell: Left Chain Rail (+ footer) | Right Mini-Bar + Canvas + Slim Master"]
    Resolve -->|"Handheld Portrait (w <= 800)"| Port["Master-Detail Shell: Screen A Chain List (+ dock) -> Screen B Module Sheet"]
```

### 7.1 Standard desktop, 1180 x 760

| Band | Height |
| --- | ---: |
| Top bar | 52 |
| Merged Rack Strip (scrollable cards + pinned `+` + `☰ ALL`) | 84 |
| Module canvas + I/O | flex (about 520) |
| Master strip | 56 |
| Margins and gaps | 48 |

The `☰ ALL` toggle expands a full multi-row / vertical chain drawer over the
canvas when managing long chains, instead of keeping two stacked navigation bars
permanently open.

### 7.2 Compact desktop floor, 780 x 664

- Top bar 46, merged Rack Strip 74 (3 visible cards + pinned `+` + `☰ ALL`), canvas flex, master 52.
- I/O panel becomes a 40 px rail with a LEVELS key; it opens as an overlay.
- Gauges go to the compact 56 px cell.

### 7.3 Large desktop, 1440 x 1000 and above

- I/O panel 220 px; merged Rack Strip shows 10-12 cards without scrolling; `☰ ALL` opens a full two-column chain overview.
- Gauge cells 88 px.

### 7.4 Smartphones & Tablets (`phonePortrait` / `phoneLandscape`)

Mobile UX is designed **touch-first and thumb-reachable**, not as a scaled-down desktop window:

- **Safe Areas & Touch Floor:** Respect OS notch/navigation-bar `SafeAreaInsets`; every tappable control meets a **44–48 px** minimum hit target (`>= 32 px` invisible hit radius on Parametric EQ frequency nodes).
- **Smartphone Portrait (`phonePortrait`):**
  - **Screen A (Rack Overview):** Full-screen vertical signal chain (`PRE` / `CORE` / `MID` / `POST`) with `56–64 px` rows, inline bypass toggle, `MIX` readout, left drag-grip (or long-press) reorder that never fights vertical scroll, and a pinned `+ ADD MODULE` bar right in the thumb zone above `MASTER`.
  - **Screen B (Module Editor Sheet):** Tapping a row pushes a full-screen editor (`← Back` + `MIX` + `RESET` + scrollable sub-view pills) with a responsive **2-column touch control grid** (plus compact ~135 px metallic 3D `DeckScene` in `02 · TAPE` with battery/FPS throttle).
  - **Overlay Sheets:** Preset browser (categories + tag chips + search + `USER`/`RND`), `ENGINE`, `SETTINGS`, and full `I/O` meters each open as full-screen sheets rather than clipped popovers.
- **Smartphone Landscape (`phoneLandscape`, `360–430 px` height):**
  - Horizontal `Rack Strip` is hidden in favor of a **Left Chain Rail (`180–220 px`)** with pinned `+ ADD`, paired beside the active **Module Canvas**, slim `40 px` top actions, and `44 px` bottom Master strip.
- **Native Adaptation & Split-View:** Drive layout strictly from window size-classes (`UiFormFactor`), never device-model checks; tablet split-screen / multi-window narrows cleanly into `phonePortrait`/`phoneLandscape`, and mobile uses bottom sheets + edge/predictive back instead of desktop popovers.
- **Zero Hover / Wheel Dependencies on Touch:**
  - Replace desktop `Shift`-fine & mouse-wheel `Q` with **slow-drag / double-tap numeric entry**, explicit selected-band EQ controls (`FREQ`, `GAIN`, `Q`, `TYPE`, `+ BAND`, `REMOVE`) docked below the graph, and an optional `?` hint bar instead of hover tooltips.
  - Lock gesture axes (`touch-slop` threshold) so vertical rotary dragging does not accidentally scroll the outer module sheet.

---

## 8. Workflows

| Task | Today | After |
| --- | --- | --- |
| Change the reverb | Guess FX, find REVERB | Click SPACE in Rack Strip or `☰ ALL` |
| Add a second EQ before the tape | Impossible inside the plugin | Click pinned `+`, pick EQ, drag before `INPUT` (`PRE`) |
| Reorder two inserts | Impossible | Drag across/within zones in the Rack Strip or `☰ ALL` |
| Compare tape drive and valve share | Two pages | SATURATION, CORE view |
| Set input and output trim | BASIC page | Master strip |
| Find an active rack stage | Four pages, 26 knobs | RACK card shows the active count |
| Check the chain | Pages one by one | List shows every module and state |
| Load a preset | Two combos | Unified browser with categories, tag chips, search, `USER` & `RND` |
| Reach any control | 2 clicks if you know the family | 1 click for the module, 0-1 for a sub-view |

---

## 9. Controls, type and colour

### 9.1 Gauge & Touch Controls

- 270 degree ring, flat disc, pointer, caption above, value below.
- 56 px standard, 44 px compact, 72 px hero; minimum `48 px` hit box on touch devices.
- Desktop: drag, Shift-fine, wheel, double-click reset, arrow keys, hover tooltip.
- Touch (`phonePortrait` / `phoneLandscape`): vertical drag with gesture-lock against outer scroll, slow-drag precision / double-tap numeric keypad, tap-`?` hint bar (no hover or mouse-wheel reliance).
- Focus ring 2 px at 2 px offset.

### 9.2 Typography & i18n Budget

- **Single sans family (`Inter`)** across labels, buttons, captions, and controls; `Georgia` stays exclusively on the `MiBoX` wordmark (`operate` restraint).
- **Tabular monospace numbers** (`font-variant-numeric: tabular-nums` / fixed-width value box) so live gain, frequency, and meter readouts never jitter while turning a knob.
- **Type scale & mobile legibility floor:**
  - Desktop: `9 px` passive metadata badges only (`stage #`, `IN PATH`), `10 px` micro-captions, `13 px` numeric values & body labels, `15 px` module titles, `28 px` wordmark.
  - Handheld (`phonePortrait` / `phoneLandscape`): minimum readable floor is **`11 px` (`11 pt/sp`)** for captions and **`14–16 px`** for primary labels & numeric readouts; avoid Ultralight/Thin weights at small sizes.
- **Ukrainian (`uk.txt`) `+30–40 %` expansion budget:** buttons, pill tabs, and sub-view chips grow horizontally from label width + padding (with graceful single-line ellipsis + accessible full caption where bounded) — never hard-coded pixel widths tuned only for English.

### 9.3 Colour & Contrast (WCAG 2.2 AA across all 6 themes)

- The nine principle colours remain the saturation accent system (`SATURATION` and `MIX`).
- Container accents: INPUT amber, TAPE brass, SATURATION orange, DELAY teal,
  SPACE blue, VINYL rose, DYNAMICS olive, RACK burnt orange, AUTOTUNE violet,
  OUTPUT neutral.
- **Restrained accent discipline (`Operate` mode):** full-saturation accents highlight active selection, primary CTAs, and `IN PATH` state indicators only. Inactive or `OUT` (bypassed) cards drop to desaturated neutral ink — never rainbow button chrome everywhere.
- **Contrast floors across all 6 themes (`IVORY`, `CHARCOAL`, `METAL`, `DARK METAL`, `WHITE MONSTER`, `USER`):**
  - Body text & numeric values: **`>= 4.5:1`** (aim **`>= 7:1`** on small dark-surface gauge readouts).
  - Interactive borders, active gauge arcs, focus rings, EQ nodes, and dashed insert edges: **`>= 3.0:1`**.
- Insert cards use their type's accent colour + dashed edge, distinct from solid core cards.
- State is never colour alone: `IN PATH` / `OUT` text + icon contrast always pair with colour.

### 9.4 Surfaces, Elevation, Spacing & Concentric Radii

- **Spacing rhythm (`4 px` base):** strict `4 / 8 / 12 / 16 / 20 / 24 px` grid across margins, card gaps, and gauge cells.
- **Surface elevation layers (four neutral steps, no random shadows):**
  - `Surface-0`: window/shell canvas.
  - `Surface-1`: Rack Strip container & inactive module cards (`1 px` hairline border).
  - `Surface-2`: active Module Canvas, selected Rack card, and `I/O` meters.
  - `Surface-3`: elevated overlays (`☰ ALL`, `ENGINE`, Preset Browser, `SETTINGS`, mobile bottom sheets).
- **Concentric corner radii:** `10 px` outer module canvas → `8 px` inner cards/panels → `6 px` pills/chips/buttons so nested corners never pinch visually.
- **Retire legacy chassis clutter:** no corner chassis screws/rivets, no thick
  industrial plate frames around every sub-panel, and no clunky status plates like
  `PLAY / AT SPEED` (the momentary platter-hold button itself keeps its `SPINDOWN`
  caption — do not rename it to `BRAKE`).
- **Keep the metallic 3D tape deck:** `DeckScene` stays rendered in clean dark
  metal inside `02 · TAPE` inside a clean flat card border; custom
  textures/palettes remain editable via `USER THEME`.

### 9.5 Component States, Empty & Error UX

Every interactive control (gauge, pill, Rack card, preset row, button) specifies all states upfront:
- **Interactive states:** `Default`, `Hover` (desktop cursor tint), `Focus-visible` (`2 px` high-contrast ring at `2 px` offset), `Active / Dragging`, `Bypassed / OUT` (muted contrast + `OUT` tag), `Disabled` (explicit muted state with tooltip/hint explaining why, e.g. missing `foleys_gui_magic` or unavailable GPU backend), and `Error`.
- **Teaching empty states:**
  - Empty `PRE`/`MID`/`POST` zone or empty search (`0` matching presets): inline message + one-click action (`Reset search / filters` or `Add first insert (+)`), never a blank box.
  - Empty `MODELS` / `IR` slot: dropzone card with direct `"Load .nam / .wav..."` action and drag-over border highlight.
- **Loading & non-blocking errors:** `.nam` / `.wav` / user-preset parsing shows subtle inline loading state without freezing UI or audio; invalid files show a dismissible inline status banner (`"Cannot load file: <reason>"`) instead of intrusive modal error popups.

### 9.6 Motion & Micro-interactions

- **Fast, state-driven transitions (`150–200 ms`, ease-out):** drawer reveals (`☰ ALL`, `ENGINE`), active card switches, and mobile sheet navigation animate swiftly; **zero orchestrated startup/open choreography** (editor opens instantly ready for DAW workflow).
- **Physics-grounded feedback:** `DeckScene` reel speed strictly tracks `TransportRig` speed & wow/flutter physics; meters follow true RMS/peak-hold ballistics.
- **Reduced Motion parity:** respect OS / preference reduced motion by snapping UI transitions to `0 ms` and freezing purely decorative dust particles (`DeckDust`) while keeping audio meters and transport status live.

---

## 10. Implementation phases (GitHub-Issue-ready)

Estimates are for one developer, structured into clear milestones distinguishing **NOW (Foundation + Mix Box)** from **LATER (Free Chain + Instruments)**:
- **NOW — Prerequisite (`Baseline`)**: Fix green test gates before structural work.
- **NOW — Stage 0 (`Foundation Overhaul`)**: Core principles refactor (`DSP graph contract`, `Parameter/State versioning`, `2-tier UI architecture`, `Internal de-taping`) + minimal instrument extension hooks (`ProcessContext` MIDI/modulation readiness, `mibox_core` library split).
- **NOW — Release 1A (`P0–P5`, `P8–P9`)**: Two-tier UI navigation & 10 core containers (zero parameter/DSP/format-5 changes).
- **NOW — Release 1B (`P6`, `P6b`, `P6c`, `P7`, `P10`)**: 20+ FX modular insert zones, `ParametricEq`, Core MIX, format 6.
- **LATER — Release 2 (`P11`)**: Free chain order of atomic core blocks, format 7.
- **LATER — Release 3 (`P12` & `Instrument Target`)**: Standalone `TapeNode` split + Serum 2-style generator section and `MiBoX Synth` target.

### Stage 0 - Architectural Foundation Overhaul (Mix Box Principles)

Before adding 20+ FX modules, refactor the four foundational assumptions built for
a single tape simulator:

1. **DSP Graph (Fixed Pipeline → Dynamic Slot Chain):**
   - Extract `FirstAudioProcessor::processTapeEngine()` + `processPostMachineStages()`
     into a host-agnostic `mibox_core` library where `TapeEngine` (`stages 6-21`) is
     one `SlotNode` rather than the root pipeline.
   - Define `ChainNode` / `ChainGraph` with deterministic `prepare(sr, blockSize, numChannels)`,
     per-slot `bypass`, per-slot smoothed `MixNode` wet/dry (`LinearSmoothedValue`), and
     keyed node-pool reuse so topology changes never wipe active Reverb/Delay/Neural tails
     and crossfade over 1 block off-lock.
   - **Shared Oversampling, PDC & CPU Budget:** Keep one shared `Oversampler` boundary
     (`1x–8x`) enclosing the active `ChainGraph` so rate changes stay unified; compute
     active-only PDC latency (`sum(!node->bypass ? latency : 0)`); enforce a worst-case
     8x CPU budget benchmark in `j37_process_block_profile` (`tests/processor_profile.cpp`,
     e.g., 20+ active FX slots / 24-band EQ at 384-768 kHz engine rate).
2. **Parameters, Serialization & Preset Versioning:**
   - Move from flat single-machine `ParameterTable.cpp` indexing (`155` flat IDs +
     `102` `controlSpecs`) to prefix-grouped slot blocks (`ins_<type><instance>_<param>`,
     `core_<block>_mix`), preserving all 155 legacy IDs verbatim for host automation.
   - Separate serialized **topology state** (`chain` ValueTree/JSON listing `(kind, instance, bypass)`)
     from **parameter state** (APVTS raw values), advancing `nonlinStateFormat` cleanly
     (`5 → 6 → 7`) with deterministic, bit-exact migration of legacy sessions/presets
     and `check_presets.py` / `check_dirty_tracking.py` verification.
3. **UI Architecture (Single-Instrument Deck → Two-Tier Rack):**
   - Replace the 4-family × 23-page tab bar and permanent 30-36% 3D deck with:
     - **Tier 1 (Unified Rack Strip + `☰ ALL`):** Always-visible scrollable horizontal
       `Rack Strip` showing module order, state (`IN PATH`/`OUT`), module `MIX`, quick
       bypass/drag-reorder, one pinned `+` button on the far right, and `☰ ALL` drawer.
     - **Tier 2 (Expanded Slot Editor):** Dedicated canvas displaying only the selected
       module's gauges, curve graphs (`ParametricEq`), selectors, or the metallic 3D
       `DeckScene` inside `02 · TAPE`.
   - Enforce 100 % `uk.txt` localization (`check_translations.py`) and widget palette parity
     (`check_theme_wiring.py`).
4. **Code Structure & De-Taping Cleanup:**
   - **Keep immutable for host compatibility:** `PLUGIN_MANUFACTURER_CODE` (`Manu`),
     `PLUGIN_CODE` (`Zy59`), `J37_CLAP_ID` (`com.mcsmes.mibox`), `stateFormatProperty`
     (`nonlinStateFormat`), and existing APVTS parameter IDs (`tape_type`, `drive`, etc.).
   - **Refactor internal codebase:**
     - Split `Source/` into `mibox_core` (`DSP/`, `Graph/`, `State/`, `UI/`) + thin plugin wrapper.
     - Rename internal tape-centric root types: `FirstAudioProcessor` → `MixBoxProcessor`,
       `TapeBlockState` → `EngineBlockContext`, `processTapeEngine()` → `processAudioGraph()`,
       `J37LookAndFeel` → `MixBoxLookAndFeel`, `j37*` namespaces → `mibox::*` (keeping `j37`
       only inside the dedicated `Tape` DSP/UI module), `TapeScene*` → `DeckScene*`, and split
       `TapeSmootherTargets.h` into per-module snapshots.
     - Rename build/CMake options `J37_*` gradually via CMake compatibility aliases (`MIBOX_*`).

### Prerequisite - Baseline stabilization (2-3 days)

- Resolve the pre-existing `j37_reference_render --check` and
  `j37_processor_boundary_tests` (`44.1 kHz` vibrato corrector) failures so the
  current tree has a green bit-exact/tolerance baseline before refactoring UI
  tables or audio graphs.

**Done when:** configuring and running the opt-in test tree
`cmake -S . -B build-tests -DJ37_BUILD_TESTS=ON && cmake --build build-tests --target j37_reference_render j37_processor_boundary_tests && ctest --test-dir build-tests --output-on-failure`
passes cleanly.

### P0 - Spec and baseline (3 days)

- Record the workflows and time them on the current panel.
- Specify both desktop shells (`780 x 664`, `1180 x 760`, `1440 x 1000`) and
  touch form-factor shells (`phonePortrait` `390 x 844`, `phoneLandscape` `800 x 360` /
  `915 x 412`), unifying `PhoneLayout.h` into `UiFormFactor` (superseding the
  early `docs/mockups/` explorations).
- Confirm the 102-control container table (`controlSpecs`) and insert type table.

**Done when:** every control index (`0..101`) has one container, every insert type has a
parameter block, and the baseline is stored.

### P1 - One container table (4 days)

- Add `Source/GUI/PanelContainers.h` with `containerSpecs`.
- Remove `ControlSpec::tab` and `tabSpecs`; build visibility from the new table,
  fixing the existing 7-row `BASIC` vs `MACHINE` debug assert drift in `EditorSetup.cpp`.
- Replace `check_tabs.py` with `check_containers.py` (verifying `0..101`).
- No visual change: the old pages render from the new table.
- Code: 15.2 and 15.10.

**Done when:** the panel looks the same and the check proves all 102 controls
are covered once without debug `jassert` failures.

### P2 - Shell and scalable chain UI (6 days)

- Top bar, unified `Rack Strip` (horizontal cards + single pinned `+` + `☰ ALL` expand grid),
  module canvas, fixed master, I/O panel, status readout.
- Remove the permanent deck band (moving `DeckScene` into `02 · TAPE`, while Master keeps the compact transport buttons).
- Implement smooth strip scroll, `☰ ALL` full-chain expand/collapse, and instant module jump/search.
- Rewrite `EditorLayout` and the `place*` bands around `UiFormFactor` (preserving
  the `780 x 664` desktop floor and `PhoneLayout.h`'s `phoneLayoutRenderOverride`
  for `phonePortrait` / `phoneLandscape` rendering).
- Update `tests/header_render.cpp` and the layout harness.

**Done when:** the shell paints at three sizes with no overlap, the `Rack Strip` + `☰ ALL` grid
handles 20+ placeholder modules smoothly, and `+` stays pinned regardless of scroll position.

### P3 - Core container views (5 days)

- Move all **114** existing rotary controls (`102` `controlSpecs` + `6` COMP +
  `6` AUTOTUNE) and existing switches/selectors into the ten containers and their
  sub-views. Each container header shows its real DSP stage numbers from
  [signal-path.md](signal-path.md). The 10 core MIX controls arrive in P6c.
- Header, breadcrumb, stage number, RESET, sub-view chips.
- Update `Source/Translations/uk.txt` and `tests/theme/check_theme_wiring.py`
  for the new UI labels/widgets.
- Verify each container at the floor size in `en` and `uk`.

**Done when:** every container paints without clipping, `check_translations.py`
reports 100 % `uk.txt` coverage, and every control is reachable.

### P4 - Control kit (4 days)

- Gauge, pill, combo, button, value box, focus ring, inline error/empty banner.
- Enforce full state matrix (`default / hover / focus / active / bypassed / disabled / error`), `4 px` spacing rhythm, concentric radii (`10 / 8 / 6 px`), and `>= 4.5:1` contrast across all 6 themes.
- Remove the perspective/squash path from the default rotary drawing.
- Tabular mono value stack; caption hierarchy (`>= 11 px` mobile floor, `+30–40 %` `uk.txt` expansion room).
- Code: 15.8.

**Done when:** mouse, wheel, keyboard, Shift-fine (desktop) and touch-drag + numeric entry (phone) work on every control type without scroll-gesture conflicts, and every widget passes theme contrast & focus-ring checks.

### P5 - Meters (2 days)

- Bar pairs, peak hold, clip latch, GR bars, numeric rows.
- Bounded invalidation; no whole-panel repaint.

**Done when:** a known signal produces the expected bars and numbers.

### P6 - Insert engine (15 days)

- Parameters: five type blocks, 52 new parameters; the EQ block (100 more)
  arrives in P6b. Wire preset/excluded rules and dirty-badge watch list.
- State format 6: zone lists, migration 5 → 6, preset capture.
- DSP: serial PRE/MID/POST chains (`MID` between stages 21 and 22; `POST` after
  stage 38 `VINYL`), pooled `ChainNode` instances, per-sample smoothed `MixNode`
  with latency delay ring, off-thread graph swap with 1-block crossfade.
- Null & latency tests: bypass is bit-exact; active-only latency calculation;
  empty zones are bit-exact against baseline; old sessions are bit-exact after
  migration; swapping chains preserves unrelated Reverb/Delay tails.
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
- UI: drag nodes (32 px touch hit radius on handhelds); wheel Q + docked touch
  selected-band bar (`FREQ` / `GAIN` / `Q` / `TYPE`); `+` / `+ BAND` add;
  `REMOVE BAND` for added bands; `FLAT`; `MIX` and `OUT`.
- Tests: flat bit-exact; response within 0.5 dB; type changes; 12 bands at
  48/96/192 kHz; MIX 0/100; preset round-trip; 5-band minimum.
- Code: 15.11, 15.12, 15.13 and 15.14.

**Done when:** the drawn curve matches the measured response, flat is bit-exact,
and a preset restores every node.

### P6c - Core MIX (12 days)

- Ten module MIX parameters, default 100%: `core_input_mix` ...
  `core_output_mix`.
- Wrapper around the independent core stages (or sub-blocks mapped cleanly in
  P11); SATURATION and DELAY blend at their taps inside the tape engine, while
  TAPE is wrapped as a whole. Note: for non-contiguous containers (`DYNAMICS` =
  Transient + MultibandComp, `OUTPUT` = OUT EQ + Output Trim, `SATURATION/MODELS`
  = Neural + IR), `P6c` applies the container's `core_*_mix` smoothly at each
  corresponding audio stage boundary (so dry captures the local stage input).
- UI: MIX on every core card and header; internal MIX controls keep their names.
- Tests: 100% is bit-exact against P6b; 0% is dry; 50% linear; latency; preset.
- Code: 15.14 and 15.15.

**Done when:** every core container has a working MIX, 100% is bit-exact, and a
preset restores all ten.

### P7 - Add, remove, reorder UI (7 days)

- Single permanently pinned `+` button at the right end of the Rack Strip (beside
  `☰ ALL`, outside horizontal scroll); searchable picker; drag handles; REMOVE
  and bypass keys.
- Rack Strip and `☰ ALL` drag-reorder within and across `PRE` / `MID` / `POST`
  zones; undo grouping.
- Insert card dashed-border styling (no per-zone inline `+` cards cluttering the strip).
- Code: 15.7.

**Done when:** a user can add inserts from the always-visible pinned `+`, drag them freely across `PRE`/`MID`/`POST`, bypass them, and undo each action.

### P8 - Preset browser (4 days)

- Unified browser with categories, **clickable tag filter chips** (`"tags"` JSON field),
  and **instant text search** across names, categories, and tags; `+` badge for
  presets that use inserts.
- `FACTORY` + `USER` tabs/filters, `SAVE`, `DEL`, `RND`, `A/B`, `COPY`, `UNDO`, `REDO`.

**Done when:** every preset action (including filtering by tag and instant search) is one click from the top bar.

### P9 - Tape deck, phone form factors, accessibility, polish (5 days)

- Metallic 3D `DeckScene` inside `02 · TAPE` + mini-reel icon on the `TAPE` card (with adaptive compact height & FPS cap on mobile).
- `phonePortrait` drill-down shell (vertical chain list + full-screen module/preset/I/O sheets + sticky thumb-zone `+ ADD` + safe-area insets) and `phoneLandscape` split-rail shell.
- Touch gesture isolation (drag-handle/long-press reorder, no wheel/hover dependency).
- Keyboard order, focus visibility (`2 px` ring), WCAG 2.2 AA contrast (`>= 4.5:1` text, `>= 3.0:1` UI controls across all 6 themes), `Reduced Motion` parity, UI scale 75-150 %.
- Teaching empty states (`0` preset matches, empty `IR`/`MODELS`), non-blocking inline error banners, async file-load progress.

**Done when:** `tests/layout/run.sh` and `tests/layout/render.sh` (via `phoneLayoutRenderOverride`) pass at desktop (`780 x 664`, `1180 x 760`, `1440 x 1000`) and phone (`390 x 844`, `800 x 360`, `915 x 412`) with the longest Ukrainian caption (`+40 %` room, zero clipping), theme contrast passes across light/dark palettes, and both touch and keyboard passes reach every container and insert.

### P10 - Validation and docs (3 days)

- Windows Release build with zero warnings.
- Run the matrix in section 11.
- Update [architecture.md](architecture.md), `README.md` and
  [signal-path.md](signal-path.md) where the chain changed.
- Review [release-checklist.md](release-checklist.md).

**Done when:** the matrix is green or every gap is written down.

### P11 - Free chain: move the core stages (8-12 weeks, second release)

- Split the interleaved audio path into **atomic `ChainNode` blocks** so the
  default order matches stages `1-38` ([signal-path.md](signal-path.md))
  bit-for-bit: `InputNode` (1-5), `TapeNode` (6-21: `TAPE`, `SATURATION`,
  `DELAY`, `AUTO GAIN`), `OutEqNode` (22), `NeuralNode` (23), `TransientNode` (24),
  `RackNode` (24.5), `AutotuneNode` (25), `CompNode` (26), `OutputStageNode`
  (27-30), `IrNode` (36), `SpaceNode` (37), `VinylNode` (38).
- Protection (`Limiter + SoftClipper + Polarity`, 31-33) and `Bypass/Delta` (35)
  remain fixed at the end. Define the `AutoGainCompensator` reference boundary and
  oversampling behavior explicitly before reordering `TapeNode`.
- State format 7: one ordered list of atomic core blocks and inserts. No new
  parameters.
- UI: every card gets a drag handle (or group lock for split containers like
  `DYNAMICS` / `OUTPUT` / `MODELS`); the zones dissolve into one list; RESET
  ORDER restores the default.
- Presets store the order. A preset with a non-default order gets an ORDER
  badge.
- Null tests: default order is bit-exact against P10; every order keeps protection
  last; 32 seeded permutations stay finite and under the clip ceiling; active
  latency excludes bypassed nodes and updates `Autotune`/`IR` dry-delay rings.
- Code: 15.5, 15.6 and 15.9.

**Done when:** the user can move the atomic core blocks, the default order is
bit-exact against P10, and a preset round-trip keeps the order.

**Not in P11:** splitting `TapeNode` (stages 6-21) into separate standalone
SATURATION and DELAY nodes. That is a tape-engine rewrite (`P12`) with its own
null tests.

Total: P0-P10 about 88 developer-days (4-4.5 months with buffer); P11 adds 8-12
weeks. The full plan is about 7-8 months.

---

## 11. Validation

| Axis | Values |
| --- | --- |
| Size | Desktop (`780 x 664`, `1180 x 760`, `1440 x 1000`); Handheld (`390 x 844` portrait, `800 x 360` / `915 x 412` landscape via `phoneLayoutRenderOverride`) |
| Theme | all six (`IVORY`, `CHARCOAL`, `METAL`, `DARK METAL`, `WHITE MONSTER`, `USER`) |
| Language | en, uk |
| Renderer | CPU software, Sokol, and native scene backends where compiled |
| Scale | 75 %, 100 %, 125 %, 150 % |
| Chain | 10 core, 10 + 3 inserts (one per zone), 10 + 12 inserts |
| Layout | `desktopLarge`, `desktopStandard`, `desktopCompact`, `phoneLandscape`, `phonePortrait`, `☰ ALL` expanded |

### 11.1 Milestone-to-check matrix (`tests/README.md` & `mibox-validation`)

| Phase | Required Verification Commands |
| --- | --- |
| **Prerequisite** | `cmake -S . -B build-tests -DJ37_BUILD_TESTS=ON && cmake --build build-tests --target j37_reference_render j37_processor_boundary_tests && ctest --test-dir build-tests --output-on-failure` |
| **Stage 0 & P1** | `python tests/parameters/check_containers.py` (replaces `check_tabs.py`), `python tests/parameters/check_parameters.py`, `python tests/definitions/check_definitions.py`, `python tests/linkline/check_linkline.py` |
| **P2–P5, P9** | `bash tests/editor/check_editor_juce.sh`, `bash tests/layout/run.sh`, `bash tests/tooltip/run.sh`, `python tests/theme/check_theme_wiring.py`, `python tests/translations/check_translations.py`, `python tests/render_backend/check_render_backend.py` |
| **P6–P6c, P7–P8** | `bash tests/dsp/run.sh`, `bash tests/dsp/check_headers_juce.sh`, `bash tests/state/run.sh`, `bash tests/eq/run.sh` (new), `python tests/presets/check_presets.py`, `python tests/parameters/check_dirty_tracking.py`, `python tests/parameters/check_mix_wiring.py` |
| **P10 & Release Gate** | `cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release --parallel` (zero warnings in `Source/**` & `tests/**`), `python tests/dependencies/check_markdown_links.py`, `j37_process_block_profile` (`8x` budget check) |

Checks:

```sh
python tests/parameters/check_containers.py     # replaces check_tabs.py in P1
python tests/parameters/check_parameters.py
python tests/parameters/check_mix_wiring.py
python tests/parameters/check_dirty_tracking.py
python tests/presets/check_presets.py
bash tests/parameters/run.sh
bash tests/dsp/run.sh
bash tests/dsp/check_headers_juce.sh
bash tests/state/run.sh
bash tests/eq/run.sh                            # new harness in P6b
python tests/theme/check_theme_wiring.py
python tests/translations/check_translations.py # 100 % uk.txt UI coverage
python tests/shaders/check_shaders.py
python tests/render_backend/check_render_backend.py
python tests/linkline/check_linkline.py
python tests/dependencies/check_markdown_links.py
bash tests/editor/check_editor_juce.sh
bash tests/layout/run.sh
bash tests/layout/render.sh                     # requires -DJ37_BUILD_TESTS=ON (build-tests)
cmake --build build --config Release --parallel
ctest --test-dir build-tests --output-on-failure # reference_render + processor_boundaries + parameter_audio + header_render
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
- Theme switch with inserts open and the picker open; verify `>= 4.5:1` text contrast and `>= 3:1` focus/control contrast on both dark (`DARK METAL`) and light (`IVORY` / `WHITE MONSTER`) themes.
- Empty/error state check: empty preset search (`0 matches`), load invalid `.nam`/`.wav` file (inline banner, audio uninterrupted), and `Reduced Motion` mode (transitions snap cleanly, meters remain live).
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

### 11.4 Free chain (P11)

- Default order is bit-exact against the P10 build.
- Every order contains all atomic core blocks once; protection (`Limiter + SoftClip + Polarity`) is always last.
- 32 seeded permutations stay finite, free of NaN and under the clip ceiling.
- The order round-trips through state and through a preset.
- Latency equals the sum of the active (non-bypassed) block latencies.

---

## 12. Risks

| Risk | Impact | Mitigation |
| --- | --- | --- |
| The user expects to split TAPE into SATURATION and DELAY | Disappointment | P11 moves TAPE as one block; P12 splits it with a tape-engine rewrite |
| Core reorder changes the sound | Presets no longer match | Default order is bit-exact; the order is stored in the preset; RESET ORDER |
| Block refactor breaks the machine | Tape regression | Null test the default order against P10 on every run |
| Parameter table grows too far (317 total) | UI clutter and host automation friction | Two instances per type at launch; 12 EQ bands pre-allocated, 5 shown by default; append 3rd/4th instances later; `Rack Strip` + `☰ ALL` + search scale cleanly |
| New parameters break preset/translation checks | CI fails on `check_presets`, `check_dirty_tracking`, or `check_translations` | Explicitly classify every parameter (preset vs excluded, dirty-watched) and keep `uk.txt` at 100 % in each PR |
| The drawn EQ curve disagrees with the sound | The user trusts a wrong picture | Curve and DSP use the same biquad coefficients; a response test compares them |
| High-Q biquads go unstable or click when dragged | Clicks or NaN at high `Q` | Double precision coefficients, clamp `Q` and frequency, smooth coefficient/parameter transitions across block/samples, test 48/96/192 kHz |
| EQ drag floods the host | GUI stalls | Begin/end gestures; repaint on change; one undo step |
| 12 bands x 2 EQ instances at 8x oversampling cost CPU | Dropouts at 384-768 kHz engine rate | Flat bands skip; profile 24-band worst case at 8x oversampling in `j37_process_block_profile` |
| Per-module MIX causes zipper noise, phase issues, or latency skew | Stepped automation or comb filtering | Per-sample `LinearSmoothedValue` (including `TapeEngine` sub-mix taps); pump dry latency ring while `lat > 0`; zero-bypass only when `lat == 0` and settled at `100 %` |
| Core reorder breaks interleaved stages (`DYNAMICS`, `OUTPUT`, `MODELS`) or `AutoGain` | Changed default sound or broken compensation | P11 splits into atomic nodes matching 1-38 on default order and pins `AutoGain` reference rules |
| Baseline render gates already red before refactoring | Regressions indistinguishable from pre-existing drift | Stabilize `j37_reference_render --check` and `j37_processor_boundary_tests` in `build-tests/` as Prerequisite before P0 |
| Core MIX at 100% changes the calibrated sound | Presets no longer match | 100% is bit-exact against P6b; null test every core container |
| Two MIX controls on TAPE confuse | Users turn the wrong one | Module MIX in the header; internal controls keep names (TAPE MIX, TR MIX) |
| The user expects Pro-Q 4 per-band dynamics | Unmet expectation | Per-band dynamics is an explicit non-goal for this pass |
| State format breaks old sessions | Lost work | Format 6 migration plus a bit-exact state test on every run |
| Graph swap clicks or resets Reverb/Delay tails | Audio glitch on chain edit | Reuse persistent keyed node instances, crossfade over 1 block, reclaim old graphs off the audio thread |
| Latency jumps | Host misalignment | Report the sum; update on chain change; keep inserts zero-latency where possible |
| The `☰ ALL` chain drawer becomes another tab bar | Users still hunt | Unified `Rack Strip` is always visible; pinned `+` stays docked; search and `☰ ALL` jump directly to any slot |
| Presets with inserts load on older builds | Silent missing processing | `+` badge, tooltip, status warning |
| Deck removal weakens identity | Panel feels generic | Sleek metallic 3D deck inside `TAPE` + mini-reel in its card; transport stays in Master |
| Scope grows into buses and modulation | Endless project | Buses and synth voice rendering stay out of Release 1; only zero-cost `ProcessContext` / `ModulationRouter` seams are laid |
| Dual-category `Fx|Instrument` breaks Cubase Instrument Tracks | Hosts filter out audio input or refuse synth routing | Keep `Zy59` as pure FX (`IS_SYNTH=FALSE`) and introduce a dedicated `MiBoX Synth` target (`IS_SYNTH=TRUE`) over shared `mibox_core` in the Instrument phase |

---

## 13. Non-goals (for Release 1 / Mix Box phase)

- **No synth voice / oscillator sound-source implementation yet** (deferred to the Instrument phase; only `ProcessContext`, `ModulationFrame` hook, and `ISoundSource` interface are reserved).
- No splitting TAPE into separate SATURATION and DELAY nodes in P11; the tape
  engine stays one block until P12.
- No buses, sends or parallel split paths in Release 1.
- No active modulation matrix UI or LFO/envelope modulation routing yet.
- No new DSP algorithms except `ParametricEq`; the other five types reuse
  stages that ship today.
- No per-band dynamics or per-band compressor (Pro-Q 4 style) in this pass.
- No more than 12 EQ bands in this pass.
- No new renderer, dependency, font file or UI library.
- No theme or palette rewrite in this pass.
- No binary distribution.

---

## 13b. Long-Term Extension: Serum 2-Style Instruments & DAW Architecture (Design Hooks Only)

**Goal:** Enable adding a full generator/synth rack inside MiBoX later without
breaking the ability to insert MiBoX on an audio/bus track as an audio effect.

### Current Target Reality (`CMakeLists.txt` & `PluginProcessor.cpp`)

- `CMakeLists.txt` builds target `first` (`PLUGIN_CODE Zy59`, `J37_CLAP_ID com.mcsmes.mibox`)
  with `IS_SYNTH FALSE`, `NEEDS_MIDI_INPUT TRUE`, `VST3_CATEGORIES Fx Instrument`, and
  `CLAP_FEATURES audio-effect distortion stereo`.
- `FirstAudioProcessor` defines `BusesProperties` with a mandatory stereo main `Input` +
  stereo main `Output` whenever `!JucePlugin_IsSynth`.

### DAW & Format Constraints (Cubase / VST3 / CLAP)

1. **Cubase (VST3):** Cubase's Instrument Track and Rack loader expects `IS_SYNTH=TRUE`
   (`kVstInstrument`) with `0` required main audio inputs (only main Audio Output +
   optional disabled-by-default Sidechain audio input). A plugin configured as
   `IS_SYNTH=FALSE` with `VST3_CATEGORIES Fx Instrument` and a mandatory stereo audio
   input still behaves primarily as an **Insert FX** (requiring a separate MIDI track
   routed into the FX instance to receive notes) and cannot act as a clean primary
   Instrument Track plug-in in Cubase without awkward routing or silent input buses.
2. **CLAP:** CLAP strictly separates `audio-effect` and `instrument` features for browser
   filtering (`CMakeLists.txt` intentionally omits `instrument` from `CLAP_FEATURES`).
   Combining both features on one `CLAP_ID` causes inconsistent track-type classification
   across Bitwig, Reaper, and Studio One, and changing `IS_SYNTH` or `PLUGIN_CODE` on
   `Zy59` would break every existing FX session.

### Dual CMake Target vs. Single Hybrid Comparison

| Criterion | Two CMake Targets (`MiBoX` FX + `MiBoX Synth`) sharing `mibox_core` **(Recommended)** | Single Hybrid Binary (`IS_SYNTH=FALSE` + `Fx|Instrument` + MIDI In) |
| --- | --- | --- |
| **FX track workflow** | `MiBoX` (`Zy59` / `com.mcsmes.mibox`) stays 100 % unchanged FX (`IS_SYNTH=FALSE`, stereo in/out, zero session breakage) | Works on FX tracks, though some hosts show confusing dual categorization |
| **Cubase / Instrument Track** | `MiBoX Synth` (`IS_SYNTH=TRUE`, new `PLUGIN_CODE` + `CLAP_ID`) loads natively as VSTi/CLAP Instrument with zero audio-input workaround | Fails clean Cubase Instrument Track expectations; users must route auxiliary MIDI tracks to FX slots |
| **Audio + Synth Hybrid ("Audio In into Mix Box + Synth")** | Both targets run the exact same engine: `MiBoX` FX accepts optional MIDI (for AutoTune/MIDI-triggered modules); `MiBoX Synth` accepts optional Sidechain Audio In into `PRE`/Mix Box rack | Native single-slot audio+MIDI inside Bitwig/Reaper, crippled in Cubase/Logic |
| **Maintenance & Code Cost** | Near zero duplication: `CMake` links the single static `mibox_core` library into two thin wrappers (`CMake` option/target flags only) | Avoids a second wrapper target, at the cost of permanent DAW compatibility hacks |

> **Why & What - Dual CMake Targets (`MiBoX` FX + `MiBoX Synth`) Over Shared `mibox_core`**
>
> **What:** Keep `MiBoX` (`Zy59` / `IS_SYNTH=FALSE` / `NEEDS_MIDI_INPUT=TRUE`) as an FX plug-in, extract DSP + UI into `mibox_core`, and add a second `MiBoX Synth` (`IS_SYNTH=TRUE` + optional Sidechain) CMake target later.
>
> **Why:** Cubase and CLAP browsers separate Instrument Tracks from Insert FX tracks; converting `Zy59` into `IS_SYNTH=TRUE` breaks every existing FX session, while leaving one `IS_SYNTH=FALSE` binary forces Cubase users into auxiliary MIDI-track routing. Does *not* prevent FX-side MIDI features (AutoTune / MIDI-triggered FX keep receiving MIDI).
>
> **Alternatives considered:**
> - *Single hybrid `Fx|Instrument` binary (`IS_SYNTH=FALSE` + `NEEDS_MIDI_INPUT=TRUE`):* simpler build, works acceptably in Reaper/Bitwig, fails clean Cubase Instrument Track expectations.
>
> **Fallback:** Until `MiBoX Synth` ships, `mibox_core`'s `ProcessContext` already carries optional MIDI & modulation offsets for both targets.

```mermaid
flowchart TD
    Core["mibox_core Static Library (ChainGraph, DSP, MixNode, Slots, UI Kit)"]
    Core --> FX["CMake Target: MiBoX FX (Zy59 / com.mcsmes.mibox / IS_SYNTH=FALSE / NEEDS_MIDI_INPUT=TRUE)"]
    Core --> Synth["Future CMake Target: MiBoX Synth (New ID / IS_SYNTH=TRUE / Optional Sidechain In)"]
    FX --> FxTrack["Audio & Bus Insert FX Tracks (VST3 Fx / CLAP audio-effect)"]
    Synth --> InstTrack["DAW Instrument Tracks: Cubase, Logic, Bitwig (VST3 Instrument / CLAP instrument)"]
```

**Confirmed architectural decision:** Keep `MiBoX` FX (`Zy59` / `IS_SYNTH=FALSE` / `NEEDS_MIDI_INPUT=TRUE`) as an
audio effect that already receives MIDI, factor DSP + UI into one static `mibox_core`
library now (Stage 0), and ship a second `MiBoX Synth` CMake target (`IS_SYNTH=TRUE`,
with an optional disabled-by-default stereo Sidechain input bus) when the synth phase starts.

### Minimal Start-Time Abstractions (Reserved Now, Zero DSP Implemented Yet)

1. **`ProcessContext` carries MIDI, Audio & Transport together (`P6`):**
   Every `ChainNode::process(ProcessContext& ctx)` receives `juce::AudioBuffer<float>& audio`,
   `const juce::MidiBuffer& midi` (plus `sampleRate`, `hostTempoBpm`, `isPlaying`), instead of
   audio-only buffers — zero runtime cost today, immediately ready for MIDI-triggered FX or
   future generator nodes.
2. **Source / Voice Contract (`ISoundSource` & `SlotKind::Generator`):**
   Reserve `enum class SlotKind { Effect, Generator };` in `ChainNode` metadata (`ModuleKind`)
   plus an inactive header-only `SynthVoiceContract` (`noteOn`, `noteOff`, `renderNextBlock`),
   allowing future synth modules to sit before `PRE`/`TAPE`/Mix Box FX without redesigning
   `ChainGraph`.
3. **Allocation-Free Modulation & Macro Seam (`ModulationFrame`):**
   Pass a fixed-size per-block/per-sample `ModulationFrame` (`std::span<const float> offsets`
   + 4–8 reserved macro slots) inside `ProcessContext` so `ParametricEq`, `MixNode`, and
   future 20+ FX slots read `baseValue + modOffset` natively without changing parameter
   handling when LFOs/Envelopes/MPE arrive later.

---

## 14. Decisions chosen as defaults

1. **Fixed machine, modular edges**: ten core containers in their calibrated
   order, plus PRE / MID / POST insert zones.
2. **The "+" is in the plan**: six addable types, two instances each at launch,
   four designed per type for later growth.
3. **State format 6** with a migration; old sessions and presets load with empty
   zones and the same sound.
4. **Merged single-row Rack Strip (`CHAIN + RIBBON`) + expandable `☰ ALL` drawer**
   instead of two stacked navigation bars, plus flat modern surfaces free of corner
   screws and heavy hardware skeuomorphism.
5. **Serum 2 is the scaling reference**: list + expand + add + duplicates.
6. **The 23 pages become 10 containers**, six with sub-views.
7. **The master strip is always visible**: INPUT, MIX, OUTPUT, WIDTH.
8. **The deck is no longer permanently glued to 30-36% of every tab**; the sleek metallic 3D deck lives inside `02 · TAPE`, while Master keeps compact transport controls (`Stop` / `Play` / `Start` / `SPINDOWN` — keeping the `SPINDOWN` caption rather than `BRAKE`) without an extra `3D / DECK` drawer.
9. **Themes do not change in this pass**; they are allowed later with the
   palette and atlas checks updated.
10. **Multi-form-factor UI (`UiFormFactor`)**: desktop keeps the unified `Rack Strip` (`780 x 664` floor, `1180 x 760` standard); smartphones switch to touch-native architectures (`phonePortrait` master–detail drill-down + sticky `+ ADD` + full-screen module/preset/I/O sheets, `phoneLandscape` split left-chain rail), removing hover/wheel-only assumptions.
11. **P11 removes the anchors safely**: the interleaved path is exposed as atomic
    `ChainNode` blocks so the default order matches stages 1-38 bit-for-bit,
    and protection (`Limiter + SoftClip + Polarity`) always runs last.
12. **TAPE stays one block in P11**; splitting it into SATURATION and DELAY is
    P12.
13. **The insert EQ is a real graph EQ**: five permanent bands, up to twelve,
    per-band FREQ/GAIN/Q/TYPE, MIX and OUT, new `ParametricEq`. The core IN/OUT
    EQs stay `ThreeBandEq`.
14. **Every insert and every core container has its own MIX**; the global MIX
    stays in the master strip. The core MIX is an outer dry/wet; internal
    controls keep their names.
15. **Core MIX ships in P6c**: 10 parameters, 100% is bit-exact.
16. **Dual binaries over a shared `mibox_core` library (confirmed)**: keep `MiBoX` (`Zy59`) as an FX binary and add a separate `MiBoX Synth` (`IS_SYNTH=TRUE` + optional sidechain) target later so Cubase/CLAP track workflows never break.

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
static_assert (controlCount == 102, "expected 102 controls in controlSpecs");

struct ContainerSpec {
    const char* id;
    const char* name;
    int accent;
    int subViewCount;
    int p11Block;                 // P11 atomic block index; -1 when grouped in TAPE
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
enum class SlotKind { effect, generator };

struct ProcessContext {
    juce::AudioBuffer<float>& audio;
    const juce::MidiBuffer* midi = nullptr;     // future Generator / MIDI-FX hook
    const float* modOffsets = nullptr;          // reserved per-block modulation offsets
    double engineSampleRate = 48000.0;
    double hostTempoBpm = 120.0;
    bool hostRolling = true;
};

struct ChainNode {
    virtual ~ChainNode() = default;
    virtual SlotKind slotKind() const noexcept { return SlotKind::effect; }
    virtual void prepare (double sampleRate, int blockSize, int numChannels) = 0;
    virtual void reset() = 0;
    virtual void process (ProcessContext& ctx) = 0;
    virtual int latencySamples() const noexcept { return 0; }
    bool bypass = false;
};

class ChainGraph {
public:
    void prepare (double sampleRate, int blockSize, int numChannels)
    {
        for (auto* node : nodes)
            node->prepare (sampleRate, blockSize, numChannels);
    }

    void process (ProcessContext& ctx)
    {
        for (auto* node : nodes)
            if (! node->bypass)
                node->process (ctx);
    }

    int latency() const noexcept
    {
        int total = 0;
        for (const auto* node : nodes)
            if (! node->bypass)
                total += node->latencySamples();
        return total;
    }

private:
    // Non-owning execution list referencing persistent nodes from the node pool.
    std::vector<ChainNode*> nodes;
};
```

### 15.6 Off-thread graph swap (P6)

```cpp
// All ChainNode instances live in a pre-allocated pool keyed by (ModuleKind, instance)
// so changing one zone never resets untouched Reverb/Delay/Neural tails.
std::unique_ptr<ChainGraph> active, staged;
std::atomic<ChainGraph*> readyToSwap { nullptr };
std::atomic<ChainGraph*> retiredFromAudio { nullptr };

// Message thread: reclaim retired graphs, wait-free update next order list, publish atomically.
void Processor::requestChain (const ChainState& next)
{
    if (auto* done = retiredFromAudio.exchange (nullptr, std::memory_order_acquire))
        delete done; // reclaimed strictly on the message thread

    // If audio has not consumed the last readyToSwap yet, discard unconsumed staged safely:
    if (readyToSwap.exchange (nullptr, std::memory_order_acq_rel) != nullptr)
        staged.reset();

    staged = buildOrderListFromNodePool (next);
    readyToSwap.store (staged.get(), std::memory_order_release);
}

// Audio thread (processBlock): wait-free pointer exchange + 1-block crossfade via fadeScratch.
if (auto* next = readyToSwap.exchange (nullptr, std::memory_order_acquire)) {
    crossfadeOneBlockPending = true;
    auto* previous = activeGraphPtr;
    activeGraphPtr = next;
    // Publish old graph pointer for message-thread deletion (SPSC ring in production).
    retiredFromAudio.store (previous, std::memory_order_release);
}
```

In production, `retiredFromAudio` uses a pre-allocated SPSC lock-free ring (`readerwriterqueue`
already vendored in `ThirdParty/`) so rapid consecutive edits never drop an uncollected pointer.

### 15.7 Rack Strip / `☰ ALL` list and drag reorder (P7)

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

assert sorted(seen) == list(range(102)), "every control once"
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

RBJ cookbook coefficients in double (with per-sample parameter smoothing or
1-block coefficient crossfade on drag so high-`Q` sweeps up to `Q = 18` never click).
Only `activeBands` run; HP and LP are 12 dB per octave. When the five default bands are neutral, no added band is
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
    explicit MixNode (std::unique_ptr<ChainNode> innerNode, int maxLatencySamplesIn = 0)
        : inner (std::move (innerNode)), maxLatency (maxLatencySamplesIn) {}

    void prepare (double sr, int blockSize, int numChannels) override
    {
        inner->prepare (sr, blockSize, numChannels);
        const auto ch = juce::jmax (1, numChannels);
        dry.setSize (ch, blockSize, false, true, true);
        if (maxLatency > 0)
            dryDelayRing.setSize (ch, maxLatency + 1, false, true, true);
        dryDelayWritePos = 0;
        mixSmoothed.reset (sr, 0.02);   // 20 ms ramp, zero zipper noise
        mixSmoothed.setCurrentAndTargetValue (mixTarget.load (std::memory_order_relaxed));
    }

    void reset() override
    {
        inner->reset();
        dryDelayRing.clear();
        dryDelayWritePos = 0;
    }

    void process (juce::AudioBuffer<float>& buffer) override
    {
        const int numSamples = juce::jmin (buffer.getNumSamples(), dry.getNumSamples());
        const int numChannels = juce::jmin (dry.getNumChannels(), buffer.getNumChannels());
        const int lat = juce::jlimit (0, maxLatency, inner->latencySamples());

        mixSmoothed.setTargetValue (mixTarget.load (std::memory_order_relaxed));
        // Only bypass dry capture when zero-latency AND settled at 100 % wet.
        // When lat > 0 (Autotune/IR), dryDelayRing must keep advancing every block
        // so automating MIX down from 100 % never exposes unprimed zero samples.
        if (lat == 0 && mixSmoothed.getTargetValue() >= 1.0f && ! mixSmoothed.isSmoothing()) {
            inner->process (buffer);
            return;
        }

        // Capture dry (aligned by inner node latency when lat > 0).
        for (int ch = 0; ch < numChannels; ++ch) {
            if (lat == 0) {
                dry.copyFrom (ch, 0, buffer, ch, 0, numSamples);
            } else {
                const int ringLen = dryDelayRing.getNumSamples();
                auto* ring = dryDelayRing.getWritePointer (ch);
                auto* dst = dry.getWritePointer (ch);
                const auto* src = buffer.getReadPointer (ch);
                int w = dryDelayWritePos;
                for (int i = 0; i < numSamples; ++i) {
                    ring[w] = src[i];
                    const int r = (w - lat + ringLen) % ringLen;
                    dst[i] = ring[r];
                    w = (w + 1) % ringLen;
                }
            }
        }
        if (lat > 0)
            dryDelayWritePos = (dryDelayWritePos + numSamples) % dryDelayRing.getNumSamples();

        inner->process (buffer);

        for (int i = 0; i < numSamples; ++i) {
            const float m = mixSmoothed.getNextValue();
            for (int ch = 0; ch < numChannels; ++ch) {
                auto* wet = buffer.getWritePointer (ch);
                const float d = dry.getSample (ch, i);
                wet[i] = d * (1.0f - m) + wet[i] * m;
            }
        }
    }

    int latencySamples() const noexcept override { return inner->latencySamples(); }

    std::unique_ptr<ChainNode> inner;
    std::atomic<float> mixTarget { 1.0f };
    juce::LinearSmoothedValue<float> mixSmoothed;
    juce::AudioBuffer<float> dry;
    juce::AudioBuffer<float> dryDelayRing;
    int maxLatency = 0;
    int dryDelayWritePos = 0;
};
```

Buffers and smoothers are sized in `prepare`, so `process` stays allocation-free and
zipper-free. Bypassing dry capture when settled at 100 % keeps `core_*_mix = 100 %`
bit-exact; nonzero inner latencies (`Autotune`, `IR`) align the dry leg through
`dryDelayRing`.

### 15.15 Core MIX (P6c)

```cpp
// Independent core blocks use MixNode (for split containers like Transient + Comp,
// OutEq + OutputTrim, or Neural + Ir, their sub-blocks share the container's core_*_mix target).
node = std::make_unique<MixNode> (std::move (stage), maxNodeLatency);

// TAPE keeps its internal MIX. SATURATION and DELAY blend at their taps using smoothed ramps.
class TapeEngine {
public:
    void prepareSubMix (double engineSampleRate) noexcept
    {
        satMixSmoothed.reset (engineSampleRate, 0.02);
        dlyMixSmoothed.reset (engineSampleRate, 0.02);
        satMixSmoothed.setCurrentAndTargetValue (saturationMix.load (std::memory_order_relaxed));
        dlyMixSmoothed.setCurrentAndTargetValue (delayMix.load (std::memory_order_relaxed));
    }

    void setSubMix (float saturation, float delay) noexcept
    {
        saturationMix.store (saturation, std::memory_order_relaxed);
        delayMix.store (delay, std::memory_order_relaxed);
    }

private:
    std::atomic<float> saturationMix { 1.0f };
    std::atomic<float> delayMix { 1.0f };
    juce::LinearSmoothedValue<float> satMixSmoothed;
    juce::LinearSmoothedValue<float> dlyMixSmoothed;
};
```

Inside `TapeEngine::process` (once per sample inside the oversampled loop):

```cpp
satMixSmoothed.setTargetValue (saturationMix.load (std::memory_order_relaxed));
dlyMixSmoothed.setTargetValue (delayMix.load (std::memory_order_relaxed));

const auto sMix = satMixSmoothed.getNextValue();
const auto dMix = dlyMixSmoothed.getNextValue();
out = drySat * (1.0f - sMix) + wetSat * sMix;   // saturation tap (bit-exact when settled at 1.0)
out = dryDly * (1.0f - dMix) + wetDly * dMix;   // delay tap (bit-exact when settled at 1.0)
```

The core MIX is an outer wrapper. TAPE's own MIX stays a separate control with
its own name. `MixNode` is the same class as 15.14; no second mixer is needed.
