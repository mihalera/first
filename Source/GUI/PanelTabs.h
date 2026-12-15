// =============================================================================
//  The panel's page table: what each tab is called, which control ids it holds
//  and which of the FOUR families hosts it - the table, and the three lookups
//  built on it (controlIsInTab, index_of_tab_named, tabsCoverAllControls).
//
//  Moved out of PluginEditor.cpp with the paint kit and split from it on purpose:
//  this is the panel's LAYOUT, Source/GUI/PanelPaint.h is what draws the panel,
//  and nothing in either header needs the other.
//
//  Two things are load-bearing and must not be "tidied":
//
//    * `tabSpecs` stays a constexpr array defined HERE rather than a declaration
//      in a .cpp. setCurrentTab() static_asserts against it - its size, both
//      counts, the family of every page - and a static_assert needs the
//      definition, not a promise of one.
//    * The definitions are `inline` for the reason stated in PanelPaint.h: these
//      used to be one copy per translation unit with internal linkage.
// =============================================================================
#pragma once

#include <array>
#include <cstddef>
#include <cstring>

namespace j37panel
{
    // The three tabs the knob grid is split across. Each entry names a tab and lists the
    // controlIds indices it holds, in the order they are drawn: left to right, then down.
    //
    // The order is SIGNAL FLOW, not the order the parameters happen to be declared in,
    // and that is the whole point of the table. It used to group controls by where they
    // sat in one five-row block, so MACHINE ended with SUBFUND (a low-frequency weight,
    // read as if it were a modulation control) and the head/transport tab opened with
    // PRESENCE before WOW and FLUTTER, which put the playback EQ in front of the tape
    // speed controls it acts on. Now:
    //
    //   MACHINE           what goes in, the machine's tone, what comes out
    //   SATURATION CORE   the level into the saturator, then everything that bends it
    //   HEAD / TRANSPORT  the head, then the transport, then echo, then hiss
    //
    // Each tab reads in the order its own name states, and the three of them are
    // consecutive slices of the same chain, so scanning left to right across the panel
    // walks the signal from the input trim to the tape hiss.
    //
    // This table - not the order of controlIds - decides what the grid shows, and
    // setCurrentTab() static_asserts it against controlCount, so a control no tab lists
    // cannot slip through to sit in the panel where it can never be seen or reached.
    struct TabSpec
    {
        const char* name;
        const char* hint;
        std::size_t count;
        int family;                 // which of the three families hosts the page
        std::size_t controls[16];
    };

    // Twenty-three pages under four large families - BOX, FX, RACK, SETUP - because
    // the panel carries ninety-seven knobs and no single subject should own a crowded
    // page. Walking the bar left to right inside a family still walks the signal:
    //
    // Index map, for reading the table below:
    //   0 input  1 drive  2 bias  3 tone  4 character  5 wow  6 flutter  7 mix
    //   8 output  9 stereo_width
    //   10 tape_source  11 valve_source  12 pentode_source  13 triode_source
    //   14 transistor_source  15 fold_source  16 glass_source
    //   17 transformer_source  18 digital_source
    //   19 amp_bias  20 sag  21 presence  22 cabinet
    //   21 delay_time  22 delay_feedback  23 st_offset
    //   24 noise  25 subfund  26 preamp  27 distortion  28 flux  29 wear
    //   30 mechanics  31 reverb  32 reverb_size
    //   33 vinyl  34 vinyl_crackle  35 vinyl_rumble  36 noise_lvl  37 st_link
    //   38 vinyl_dust  39 vinyl_scratch  40 vinyl_warp  41 vinyl_electrical
    //   42 vinyl_clicks
    //   43 in_low  44 in_mid  45 in_high
    //   46 out_low  47 out_mid  48 out_high
    //   49 di  50 di_load  51 di_transformer
    //   52 in_hp_freq  53 in_lp_freq  54 in_eq_q
    //   55 out_hp_freq  56 out_lp_freq  57 out_eq_q
    //   58 delay_pingpong
    //   59 transient_attack  60 transient_sustain  61 transient_mix
    //   62 neural_mix  63 ir_mix
    //   64 reverb_predelay  65 reverb_damp  66 reverb_width
    //   67 delay_tone  68 delay_lowcut  69 delay_damp  70 reverb_lowcut
    //
    // (The live indices are the controlSpecs positions; the map above is kept by
    // hand and the static_assert below proves every tab entry is in range.)
    //
    // The map above is the controlIds list's own order (the one place the indices
    // are defined), kept in step with it by hand and checked by the static_assert
    // further down that every index is inside the array. It was written when the
    // panel carried thirty-seven knobs and stopped there, while the list below
    // the table has since grown to fifty-four - so four of the tab rows above
    // referred to indices that had silently been re-used for the EQ and DI
    // controls. The indices are now all listed.
    //
    // The deck's non-knob switches follow the tabs too: OVERSAMPLING shows on
    // SETTINGS, and the delay TYPE / RATE / SYNC trio shows on DELAY. They are
    // not knobs - the grid below cannot place them - so their visibility is
    // managed in setCurrentTab beside the knobs'.
    // The twenty-three pages are grouped into FOUR FAMILIES - BOX, FX, RACK,
    // SETUP - and no page carries more than one subject, or more than one row of
    // knobs. The families are the four large buttons ABOVE this bar (see
    // setTabFamily); the column in each row below is the page's family, and it
    // is the single source the strip reads. AUTOTUNE and COMP are part of FX,
    // the effects RACK is a family of its own, and SETUP is the last one.
    //
    // TABLE ORDER IS NOT BAR ORDER: the bar FILTERS this table, so a family's
    // pages show in the order they appear here, and SETUP stays the last button
    // however the rows are arranged. The rows are deliberately left as they
    // were - SETTINGS above AUTOTUNE, COMP and the rack - because the ui_icons
    // atlas pairs a glyph with every page BY POSITION
    // (tests/assets/check_assets.py), so moving a row puts another page's icon
    // on that tab. The phone's page list, which does walk the table, is sorted
    // by family when it is built.
    //
    //  The page count is written ONCE, here, ABOVE the first array that needs
    //  it: the table below, the subtitle list and the coverage check further
    //  down all size themselves from this constant, so adding a page cannot
    //  leave one of them behind.
    inline constexpr std::size_t numTabPages = 23;
    inline constexpr std::array<TabSpec, numTabPages> tabSpecs { {
        // ---- BOX family (10 pages): the machine and everything feeding it ---
        //  input, tone (BRIGHT), character (TONE), mix, stereo_width, output
        { "BASIC", "What goes in, how the machine colours it, and what comes out.",
                     7, 0, { 0, 3, 4, 7, 9, 8, 39 } },
        //  The machine's own IDENTITY, on a page of its own: every TYPE list
        //  (the tape stock, the valve, the transformer, the converter and the
        //  record) and the two transport speeds - the deck's and the record's.
        //  They are COMBO BOXES rather than knobs, so the page carries no knob
        //  row: resized() lays the selectors across the grid the page would
        //  otherwise leave empty, and setCurrentTab shows them only here.
        { "MACHINE", "What this machine is: the tape stock and the three circuit "
                     "types that voice the saturation, the record's own type, "
                     "and the two speeds - the deck's and the turntable's.",
                     0, 0, {} },
        //  di, di_load, di_transformer, preamp, distortion - the gain stages
        //  IN FRONT of the tape. The DI pad/load combo rides this page beside
        //  the knob row in resized(), with the DI it belongs to.
        { "FRONT END", "The gain stages in front of the tape: DISTORT and PREAMP "
                       "push the front end, the DI loads, pads and colours the "
                       "instrument before any of it, and the machine's own TRACKS "
                       "layout decides how wide a track all of it is recorded on - "
                       "the DI PAD and TRACKS selectors ride the band under the row.",
                     5, 0, { 51, 52, 53, 28, 29 } },
        //  drive, bias - the head's magnetic saturation itself.
        { "SATURATION", "The magnetic saturation the head applies: DRIVE sets how "
                        "hard the tape is pushed and BIAS where its operating "
                        "point sits - the two classic recorder controls, on a "
                        "page of their own.",
                     2, 0, { 1, 2 } },
        //  flux, cabinet, presence. The vinyl stage's three voicing selectors
        //  - GENERATION / TURNTABLE / CARTRIDGE - are COMBO BOXES rather than
        //  knobs (the grid only places knobs), so like OVERSAMPLING they are
        //  tab members whose visibility setCurrentTab asserts and resized()
        //  lays out, under the knobs here; the NEURAL model picker takes the
        //  band's fourth column.
        { "CHARACTER", "The head and the medium's tone: FLUX drives the head, "
                       "CABINET and PRESENCE place the machine's voice, and the "
                       "NEURAL model picker takes the band's last column. The "
                       "record's own three voicing selectors moved to VINYL, the "
                       "page whose stage they re-voice.",
                     3, 0, { 30, 21, 22 } },
        //  noise, noise_lvl, wow, flutter, wear, mechanics - the MACHINE's own
        //  departures from a clean signal. The record's five FAULTS are on the
        //  RECORD page: each is a mechanism of the RECORD's noise, not the
        //  machine's.
        { "NOISE", "The machine's own departures from a clean signal. NOISE MIX "
                   "sets how much of it is in the output and NOISE LVL how loud "
                   "the sources run; WOW and FLUTTER are the transport's noise, "
                   "WEAR and MECHANICS the medium's and the mechanism's. The "
                   "record's five FAULTS are on the RECORD page.",
                     6, 0, { 26, 38, 5, 6, 31, 32 } },
        //  The record's five FAULTS, on a page of their own because each IS a
        //  mechanism of the record's own noise: surface texture, a repeating
        //  wound, the platter's warp, the cartridge's earthing, the pressing's
        //  clicks.
        { "RECORD", "The record's five FAULTS: DUST the surface's fine texture, "
                    "SCRATCH a wound crossed once per revolution, WARP the level "
                    "breathing at the platter rate, ELECTRICAL the cartridge's "
                    "earthing, CLICKS the pressing's sharp faults.",
                     5, 0, { 40, 41, 42, 43, 44 } },
        //  The vinyl stage's own three knobs. These are here and NOT also on
        //  NOISE: they are the record's CHARACTER, while the faults are its
        //  noise - listing them on both pages would put the same knob on two
        //  tabs, and the grid can only place one of them.
        { "VINYL", "The record-playing stage: VINYL MIX is how much of it is in "
                   "the output, CRACKLE the surface's granular texture and RUMBLE "
                   "the platter's own low thump. GENERATION / TURNTABLE / "
                   "CARTRIDGE re-voice it all, and LOAD PRINT replaces the surface "
                   "it plays; the FAULTS are on RECORD.",
                     3, 0, { 35, 36, 37 } },
        //  The nine SOURCE knobs alone: the saturation mix IS the page, so the
        //  user dialling TAPE up against VALVE is looking at the whole mix and
        //  nothing else. The mix bar in the band under the row shows the same
        //  nine shares the core is actually running.
        { "MIX", "The saturation mix: nine SOURCE knobs, one per machine. TAPE, "
                 "VALVE, PENTODE, TRIODE, TRANSISTOR, FOLD, GLASS, TRANSFORMER "
                 "and DIGITAL each set that machine's share of the character, and "
                 "the shares are normalised to sum to 100 percent - so what is "
                 "dialled is what is heard, and the bar under the row shows the "
                 "running mix. A machine whose own TYPE is OFF contributes "
                 "nothing and its share is redistributed among the rest.",
                     9, 0, { 10, 11, 12, 13, 14, 15, 16, 17, 18 } },
        //  amp_bias, sag, subfund - everything that BENDS the curve once the
        //  gain stages have pushed it. Three knobs that share one idea (the
        //  curve after the mix), so they are a page of three rather than three
        //  more rows on the mix's.
        { "SUBFUND", "The curve-benders: AMP BIAS moves the amp stage's operating "
                     "point, SAG lets its supply yield under load, and SUBFUND "
                     "generates the octave below what plays.",
                     3, 0, { 19, 20, 27 } },
        // ---- FX family (the first four of its ten pages): the second head,
        //  the room, the envelope, the output equaliser. AUTOTUNE and COMP are
        //  FX too and sit at the END of the table, where they were appended;
        //  the bar filters the table, so that order is the order they show in.
        // --------------------------------------------------------------------
        //  delay_time, delay_feedback, st_offset, ping_pong, delay_tone,
        //  delay_lowcut, delay_damp. The deck's TYPE / SYNC DELAY / RATE switches
        //  belong to this page and ride the band under the knobs.
        { "DELAY", "The second head: DELAY and DLY LVL set the echo, ST OFFSET "
                   "skews the sides against each other, PING-PONG bounces it "
                   "between them. DLY TONE colours the repeats, LOW CUT keeps "
                   "the feedback from collecting sub-bass and DLY DAMP takes the "
                   "edge off each pass. The deck's TYPE / SYNC DELAY / RATE "
                   "switches sit under the row.",
                     7, 1, { 23, 24, 25, 60, 69, 70, 71 } },
        { "REVERB", "The room: REVERB is how much of it is in the output, RVB "
                    "SIZE how long the tail runs, PRE-RVB how far behind the note "
                    "it starts, DAMP how dark it is, RVB WIDTH how wide the wet "
                    "pair stands and RVB LOW where the room stops hearing the "
                    "sub-bass.",
                     6, 1, { 33, 34, 66, 67, 68, 72 } },
        //  transient_attack (61), transient_sustain (62), transient_mix (63),
        //  transient_attack_time (100), transient_release_time (101).
        //  The stage that acts on the finished signal's envelope rather than on
        //  the waveform - it changes how the sound MOVES without adding a
        //  harmonic. ATK TIME/REL TIME set the detector windows in ms.
        { "DYN", "The stage that shapes the FINISHED signal's envelope. ATK "
                 "sharpens (positive) or softens (negative) the attack of each "
                 "event; SUS lengthens (positive) or shortens (negative) what "
                 "follows the attack, its body and ring; TR MIX is how much of "
                 "the shaped signal reaches the output. ATK TIME and REL TIME "
                 "set the detector's own windows in milliseconds.",
                     5, 1, { 61, 62, 63, 100, 101 } },
        //  out_low, out_mid, out_high and their three corners.
        { "OUT EQ", "The output equaliser, after the machine and before the output "
                    "trim. Nothing downstream responds to what it does, so it "
                    "corrects the RESULT rather than the input - the neutral, "
                    "predictable EQ you use to place the finished sound. Same "
                    "three bands as the input EQ, same transparency at 0 dB; the "
                    "ORDER and corner switches ride the row below.",
                     6, 1, { 48, 49, 50, 57, 58, 59 } },
        // ---- SETUP family (3 pages): what the machine hears, its file-fed
        //  models, the engine switches ------------------------------------------
        //  in_low, in_mid, in_high and their three corners.
        { "IN EQ", "The input equaliser, in front of the machine. What it shapes "
                   "is what the tape HEARS, so lifting the low end here drives "
                   "the saturation curve and the glue compressors harder - it "
                   "changes the character of the processing, not merely the "
                   "balance. LOW is a shelf at 200 Hz, MID a bell at 1 kHz, HIGH "
                   "a shelf above 4 kHz; all three are transparent at 0 dB, and "
                   "the ORDER and corner switches ride the row below.",
                     6, 3, { 45, 46, 47, 54, 55, 56 } },
        //  neural_mix, ir_mix - the two file-fed stages, each with its own
        //  loader in the band under the row.
        { "MODELS", "The two file-fed stages: NEURAL blends in a learned model "
                     "and IR MIX an impulse response - a cabinet or a room - "
                     "each loaded from a file through the loader under its own "
                     "knob.",
                     2, 3, { 64, 65 } },
        //  No knobs of its own: SETTINGS holds the engine and interface
        //  preferences, shown by setCurrentTab rather than by the knob grid.
             { "SETTINGS", "The engine-level switches and interface preferences: rate, language, renderer and UI sounds.",
                               0, 3, {} },
             { "AUTOTUNE", "Pitch correction with safe realtime tracking, RANGE-limited scale quantisation and OCTAVE transposition.",
                               0, 1, {} },
        //  The multiband compressor: the six controls it has always had are laid
        //  out beside UPWARD on the page's own strip, and UPWARD is the one knob
        //  this table entry names - the band split's addition is the seventh.
             { "COMP", "Three-band compressor with an upward stage: threshold, ratio, attack, release, makeup and mix are shared by the bands, and UPWARD lifts the quiet end toward the ceiling.",
                               1, 1, { 98 } },

        // ---- FX family: the creative effects rack, appended where the family's
        //  bar ends. One knob per stage and one stage per pedal, grouped by what
        //  they do rather than by the order the rack runs them: DRIVE is the
        //  harmonics, SHAPE is the filters, MOTION is the modulators, PITCH is the
        //  time-and-pitch stages. The rack's own order is in Source/DSP/FxRack.h.
        // ---- RACK family (4 pages): the creative effects rack ----------------
        //  Twenty-five pedals behind one switch each, which shared the FX family
        //  with the echo, the room, the envelope, the equaliser, the tuner and the
        //  compressor: ten names on one 22 px row, and that is where "AUTOT..." and
        //  a squeezed COMP came from. A pedalboard in front of the machine's own
        //  time stages is a different subject, so it gets its own family: RACK,
        //  four pages, seven knobs each.
        //
        //  One knob per stage and one stage per pedal, grouped by what they do
        //  rather than by the order the rack runs them: DRIVE is the harmonics,
        //  SHAPE the filters, MOTION the modulators, PITCH the time-and-pitch
        //  stages. The rack's own order is in Source/DSP/FxRack.h.
             { "DRIVE", "The rack's harmonics: SPIKE removes guitar clicks, GATE silences what is below its threshold, DRIVE and FUZZ are the two amplifier curves, FOLD is the wavefolder, BITS quantises and RATE holds samples. Each knob is how much of that stage is in the path; 0 is out.",
                               7, 2, { 74, 75, 76, 77, 78, 79, 80 } },
             { "SHAPE", "The rack's filters: WAH follows the envelope, COMB is a resonant delay, FORMNT walks the vowels, DYN EQ cuts its band only when it is loud, DE-ESS reduces the sibilance band, RING multiplies by a carrier and SPECTRL gates quiet bands. Each knob is how much of that stage is in the path.",
                               7, 2, { 73, 84, 85, 86, 87, 81, 96 } },
             { "MOTION", "The rack's modulators: CHORUS, FLANGER, PHASER, TREM, VIBRATO and ROTARY are the classic sweeps, each at its own rate and depth, and VOCODER imposes the bands of the input on a synthesised carrier. Each knob is how much of that stage is in the path.",
                               7, 2, { 88, 89, 90, 91, 92, 93, 94 } },
             { "PITCH", "The rack's time and pitch stages: PITCH shifts up to an octave, OCTAVE adds the octave below, GRAIN scatters the signal into grains, STUTTER holds a slice of what just played and repeats it, and SPEED is the tape's own three-position switch - half below a quarter, 1x in the middle, double above three quarters.",
                               5, 2, { 83, 82, 95, 99, 97 } }
        } };

    // One SHORT subtitle per page, in tabSpecs' order: the sentence the section
    // caption under the tab bar shows. tabSpecs' own description is the long form
    // for the tooltip, and a paragraph of it above a row of knobs is a paragraph
    // nobody reads; this is the one line that says what the page is FOR, which is
    // what fifteen pages of bare knobs were missing.
    //
    // A second array rather than a seventh field on TabSpec, because TabSpec is
    // brace-initialised sixteen times and a field that has to be retyped on every
    // edit is a field that will be forgotten. The static_assert beside
    // tabsCoverAllControls in setCurrentTab keeps the two the same length, so
    // adding a page without a caption is a build error rather than a blank line.
    inline constexpr std::array<const char*, numTabPages> tabSubtitles { {
        "in, out and the stereo field of the whole machine",
        "what this machine is: every TYPE list and both speeds",
        "the gain stages in front of the tape: DI, preamp, distortion, tracks",
        "the head's own saturation: DRIVE and where BIAS sits",
        "the head's drive and the machine's two voicing controls",
        "the machine's own departures from a clean signal",
        "the record's five faults, one page each of its own",
        "the record-playing stage: how much, how rough, how low",
        "nine machines, nine shares, one character",
        "the curve-benders: bias, supply sag, and the octave below",
        "the second head: time, repeats, tone, low cut, damping and where they land",
        "the room: level, size, pre-delay, damping, width and low cut",
        "the finished signal's envelope, not its waveform",
        "the equaliser after the machine: it corrects the RESULT",
        "the equaliser before the machine: it changes the CHARACTER",
        "the neural model and impulse response, each loaded beside its control",
        "the engine-level switches and interface preferences",
        "pitch correction and scale quantisation",
        "the multiband compressor and its upward stage",
        "the rack's harmonics: spike, gate, drive, fuzz, fold, bits, rate",
        "the rack's filters: wah, comb, formant, dynamic EQ, de-esser, ring, spectral",
        "the rack's modulators: chorus, flanger, phaser, trem, vibrato, rotary, vocoder",
        "the rack's pitch stages: pitch, octave, grain, speed"
    } };

    // Where the divider under the knob-grid heading sits, in pixels from the top of the
    // panel. The tab bar lives between the heading and this line, so paint() and
    // resized() both read it from here: it used to be a literal 42 px in paint(), which
    // is precisely where the first tab button now is.
    inline constexpr int controlsDividerOffset = 92;

    // Does control `index` belong to `tab`?
    inline bool controlIsInTab (std::size_t index, int tab)
    {
        const auto& spec = tabSpecs[static_cast<std::size_t> (tab)];

        for (std::size_t i = 0; i < spec.count; ++i)
            if (spec.controls[i] == index)
                return true;

        return false;
    }

    // Compile-time proof that the tabs partition the grid: every control index appears
    // in exactly one tab, so no knob is orphaned (invisible and unreachable) or shown
    // twice, and none of them is silently dropped. The page count this is sized from
    // is declared above the tab table, where the first array that needs it lives.

// The control count is a TEMPLATE parameter, not an argument, and that is the
// whole fix. It used to be a literal 54 inside the function - the current
// control count, written down a second time. The day a control was added the
// array was still 54 long, so a tab row naming index 54 or 55 would have
// returned false for the wrong reason, and growing the array would have meant
// remembering to grow the literal too. Passing the count as a template argument
// means the caller (which already has it, as controlCount) and the checker can
// never disagree, and a static_assert can still evaluate it: a function
// ARGUMENT is not a constant expression, which is why this could not simply be
// passed in as a parameter.
template <std::size_t total>
constexpr bool tabsCoverAllControls (const std::array<TabSpec, numTabPages>& tabs)
    {
        std::array<int, total> seen {};

        for (const auto& tab : tabs)
            for (std::size_t i = 0; i < tab.count; ++i)
            {
                if (tab.controls[i] >= seen.size())
                    return false;

                ++seen[tab.controls[i]];
            }

        std::size_t counted = 0;

        for (const auto times : seen)
        {
            if (times > 1)
                return false;

            counted += static_cast<std::size_t> (times);
        }

        return counted == total;
    }

    // The tabSpecs table is the single source of truth for what a tab is called and
    // where it sits, so code that needs "the SETTINGS tab" looks it up here instead of
    // carrying a number that drifts the moment a tab is added or reordered. Returns
    // numTabPages when the name is not in the table, which never compares equal to a
    // currentTab in range - the caller's switches simply stay hidden. (numTabPages
    // rather than the editor's own numTabs: this is a free function, and the
    // static_assert in setCurrentTab keeps the two counts identical.)
    inline int index_of_tab_named (const char* name)
    {
        // tab is std::size_t because numTabPages is, and the table is indexed by
        // it. It was an int, and the comparison against the size_t bound warned
        // on every build that has -Wsign-compare on (Clang always, GCC in the
        // debug job) - a signed int that can never reach an unsigned bound is
        // the shape of a real bug even when this particular loop cannot trip it.
        for (std::size_t tab = 0; tab < numTabPages; ++tab)
            if (std::strcmp (tabSpecs[tab].name, name) == 0)
                return static_cast<int> (tab);

        return static_cast<int> (numTabPages);
    }

}
