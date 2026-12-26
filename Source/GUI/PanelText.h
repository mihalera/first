// =============================================================================
//  The panel's text: the knob table, and the sentence each parameter shows.
//
//  ControlSpec is the checksum of the whole panel - an id that is not the
//  parameter's, a caption that disagrees with the host's, a default that is not
//  the parameter's default - and parameterTooltipText() is the sentence pair
//  behind every knob, switch and list on it. Both are data, so both are a
//  header: the editor reads them and nothing in them reads the editor.
//
//  Moved out of PluginEditor.cpp whole, prose and all, by matching its exact
//  text. `controlSpecs` and `parameterTooltipText` are `inline` for the reason
//  stated in PanelPaint.h: here they were one copy per translation unit with
//  internal linkage, and a table read by the panel has to be one table.
// =============================================================================
#pragma once

#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_graphics/juce_graphics.h>

// JUCE's module headers, the same modules the generated JuceHeader.h carried,
// narrowed to the ones this file uses. `using namespace juce` comes with them,
// which is what the unqualified names below relied on.
#if ! DONT_SET_USING_JUCE_NAMESPACE
using namespace juce;
#endif
#include <array>

// The panel's knob strip as ONE number: ninety-seven controls. Declared here,
// above BOTH of its users, because they no longer live in the same scope: the
// class below sizes its sliders, labels and attachments from it, and the control
// table that NAMES those knobs is at file scope in this header (THE CONTROL
// TABLE, below) - a constant inside the class is not visible there,
// which is a build error rather than a warning, and was one.
//
// The count grew from 64 when the room gained PRE-RVB, DAMP and WIDTH and the
// second head gained DLY TONE and LOW CUT, then from 69 when the second head
// gained DLY DAMP and the room gained RVB LOW. They are appended to the table so
// every existing index keeps its meaning.
//
// The count, the controlIds / controlNames lists, the defaultValues array and the
// tabSpecs table are all views of ONE list and must agree. Sizing the arrays from
// this name rather than from a literal is what turns a mismatch into a compile
// error (C2078) instead of a silent out-of-bounds read at run time, and the tab
// table is checked against this count by a static_assert in setCurrentTab, so a
// knob that no tab lists is a build error too.
inline constexpr std::size_t controlCount = 178;

namespace j37panel
{
    // These two lists are the grid's vocabulary, not its layout: their order no longer
    // decides which row anything sits on, or even whether it is on screen. tabSpecs
    // above says which tab each control belongs to and in which order it is drawn, and
    // resized() lays out the active tab alone. What the list order still has to agree
    // with is the defaultValues array below and controlCount in the header.
    //
    // BRIGHT and TONE are deliberately not swapped to line up with their ids: the
    // parameter called "tone" is registered as Brightness and the one called
    // "character" as Tone (see createParameterLayout), so each cell carries the name
    // the HOST shows for that parameter.
    // -----------------------------------------------------------------------
    //  THE CONTROL TABLE - one row per knob.
    //
    //  This used to be three parallel arrays (controlIds, controlNames,
    //  defaultValues) that had to be kept in step by hand, plus a tabSpecs table
    //  below that referred to them by INDEX. Adding a single knob meant editing
    //  four places and renumbering every index after the insertion point in
    //  tabSpecs - and because an index cannot be checked by the compiler against
    //  a name, the failure mode was a knob that silently showed another knob's
    //  value, or a range applied to the wrong control.
    //
    //  Now there is one row per control: its parameter id, its panel caption, its
    //  double-click reset value and the tab it belongs to. The arrays the rest of
    //  the constructor uses are BUILT from this table, so they cannot disagree
    //  with it, and the tab table below refers to controls by ID rather than by
    //  index. Adding a knob is one row here (plus its parameter and its tooltip);
    //  nothing needs renumbering.
    //
    //  `defaultValue` is the double-click reset, and it is the SAME number
    //  createParameterLayout() registers as the parameter's default - the two are
    //  two views of one fact and the row is where they meet.
    // -----------------------------------------------------------------------
    struct ControlSpec
    {
        const char* id;            // the parameter id
        const char* caption;       // the panel's short label
        double defaultValue;       // double-click reset (matches the parameter)
    };

    // BRIGHT and TONE are deliberately not swapped to line up with their ids: the
    // parameter called "tone" is registered as Brightness and the one called
    // "character" as Tone (see createParameterLayout), so each row carries the
    // name the HOST shows for that parameter.
    //
    // Order here is the vocabulary, not the layout: PanelContainers.h (`containerSpecs`)
    // and PanelTabs.h (`tabSpecs`) decide placement, verified by static_assert. What
    // this order still has to agree with is the parameter defaults and glyph atlas.
    inline const std::array<ControlSpec, controlCount> controlSpecs { {
        { "input",           "INPUT",      0.0 },
        { "drive",           "DRIVE",      0.30 },
        { "bias",            "BIAS",       0.42 },
        { "tone",            "BRIGHT",     0.50 },
        { "character",       "TONE",       0.5 },
        { "wow",             "WOW",        0.14 },
        { "flutter",         "FLUTTER",    0.18 },
        // MIX's default is 0.5, NOT 50.0: this column is stated in the units the
        // SLIDER works in (see the id-based range block below), every control on
        // this row is a 0..1 proportion whose readout is a percentage ("50 %"),
        // and 50.0 is not a value in that range at all - juce::Slider::setValue
        // clamps it, so a double-click on MIX behaved like a double-click on a
        // different knob: it jumped to 100 %, not to the parameter's own 50 %
        // default, which is the one thing a double-click is supposed to restore.
        { "mix",             "MIX",        50.0 },
        { "output",          "OUTPUT",     0.0 },
        { "stereo_width",    "WIDTH",      0.5 },
        // The nine SOURCE knobs, where the old BLEND/SHAPE pair sat: each is
        // its own machine's share of the saturation mix, dialled by name.
        { "sat_valve_drive", "DRIVE", 0.35 },
        { "sat_valve_bias", "BIAS", 0.5 },
        { "sat_valve_tone", "TONE", 0.5 },
        { "sat_pentode_drive", "DRIVE", 0.35 },
        { "sat_pentode_bias", "BIAS", 0.5 },
        { "sat_pentode_tone", "TONE", 0.5 },
        { "sat_triode_drive", "DRIVE", 0.35 },
        { "sat_triode_bias", "BIAS", 0.5 },
        { "sat_triode_tone", "TONE", 0.5 },
        { "amp_bias",        "AMP BIAS",   0.50 },
        { "sag",             "SAG",        0.0 },
        { "presence",        "PRESENCE",   0.50 },
        { "cabinet",         "CABINET",    0.0 },
        { "delay_time",      "DELAY",      0.0 },
        { "delay_feedback",  "DLY LVL",    0.0 },
        { "st_offset",       "ST OFFSET",  0.0 },
        { "noise",           "NOISE",      0.50 },
        { "subfund",         "SUBFUND",    0.0 },
        { "preamp",          "PREAMP",     0.0 },
        { "distortion",      "DISTORT",    0.0 },
        { "flux",            "FLUX",       0.50 },
        { "wear",            "WEAR",       0.0 },
        { "mechanics",       "MECHANICS",  0.0 },
        { "reverb",          "REVERB",     0.0 },
        { "reverb_size",     "RVB SIZE",   0.40 },
        { "vinyl",           "VINYL",      0.0 },
        { "vinyl_crackle",   "CRACKLE",    0.50 },
        { "vinyl_rumble",    "RUMBLE",     0.35 },
        { "noise_lvl",       "NOISE LVL",  1.0 },
        { "st_link",         "ST LINK",    1.0 },
        { "vinyl_dust",      "DUST",       0.0 },
        { "vinyl_scratch",   "SCRATCH",    0.0 },
        { "vinyl_warp",      "WARP",       0.0 },
        { "vinyl_electrical","ELECTRICAL", 0.0 },
        { "vinyl_clicks",    "CLICKS",     0.0 },
        { "di",              "DI",         0.0 },
        { "di_load",         "DI LOAD",    0.0 },
        { "di_transformer",  "DI XFMR",    0.0 },
        { "delay_pingpong",  "PING-PONG",  0.0 },
        { "transient_attack","ATK",        0.0 },
        { "transient_sustain","SUS",       0.0 },
        { "transient_mix",   "TR MIX",     0.0 },
        { "neural_mix",      "NEURAL",     0.0 },
        { "ir_mix",          "IR MIX",     0.0 },
        // The room and the second head grew independent voicing controls. They
        // are appended rather than inserted so every existing tab index and every
        // stored default keeps its meaning; tabSpecs names them by index below.
        { "reverb_predelay", "PRE-RVB",   20.0 },
        { "reverb_damp",     "DAMP",       0.45 },
        { "reverb_width",    "RVB WIDTH",  1.0 },
        { "delay_tone",      "DLY TONE",   0.5 },
        { "delay_lowcut",    "LOW CUT",    80.0 },
        // The second head's feedback damper and the room's low cut. Both are
        // appended, like the controls above, so no tab index moves.
        { "delay_damp",      "DLY DAMP",   0.0 },
        { "reverb_lowcut",   "RVB LOW",   120.0 },

        // -------------------------------------------------------------------
        //  THE EFFECTS RACK - one row per stage, appended so every existing
        //  index keeps its meaning (the tab table below refers to controls by
        //  index, and the array is sized from controlCount).
        //
        //  One knob per stage, with SPEED the only non-zero default: it is a
        //  three-position control (half / 1x / double) spread across a continuous
        //  knob, so 0.5 is its neutral. Every other row resets to 0, which is out
        //  of the path - see the note on addEffectsRackControls in
        //  Source/ParameterTable.cpp.
        // -------------------------------------------------------------------
        { "fx_wah",          "WAH",       0.0 },
        { "gate_threshold",  "THRESH",    -80.0 },
        { "fx_bitcrusher",   "BITS",      0.0 },
        { "fx_rate_crusher", "RATE",      0.0 },
        { "fx_ring_mod",     "RING",      0.0 },
        { "fx_octaver",      "OCTAVE",    0.0 },
        { "fx_pitch",        "PITCH",     0.0 },
        { "fx_comb",         "COMB",      0.0 },
        { "fx_formant",      "FORMNT",    0.0 },
        { "fx_de_harsh",     "DE-HARSH",  0.0 },
        { "fx_de_esser",     "DE-ESS",    0.0 },
        { "fx_chorus",       "CHORUS",    0.0 },
        { "fx_flanger",      "FLANGER",   0.0 },
        { "fx_phaser",       "PHASER",    0.0 },
        { "fx_tremolo",      "TREM",      0.0 },
        { "fx_vibrato",      "VIBRATO",   0.0 },
        { "fx_rotary",       "ROTARY",    0.0 },
        { "fx_vocoder",      "VOCODER",   0.0 },
        { "fx_granular",     "GRAIN",     0.0 },
        { "fx_spectral",     "BLUR",      0.0 },
        { "fx_speed",        "SPEED",     0.5 },
        // The stutter, appended for the same reason as every row above: the tab
        // table refers to controls by index, so a new stage takes the next one.
        { "fx_stutter",      "STUTTER",   0.0 },
        // The transient detector's time constants, appended so no tab index
        // moves. Defaults are the shipping detector (2 ms / 120 ms), matching
        // the parameter defaults two views away.
        { "transient_attack_time", "ATK TIME", 2.0 },
        { "transient_release_time", "REL TIME", 120.0 },
        { "sat_transistor_drive", "DRIVE", 0.35 },
        { "sat_transistor_bias", "BIAS", 0.5 },
        { "sat_transistor_tone", "TONE", 0.5 },
        { "sat_transformer_drive", "DRIVE", 0.35 },
        { "sat_transformer_bias", "BIAS", 0.5 },
        { "sat_transformer_tone", "TONE", 0.5 },
        { "sat_fold_drive", "DRIVE", 0.35 },
        { "sat_fold_bias", "BIAS", 0.5 },
        { "sat_fold_tone", "TONE", 0.5 },
        { "sat_glass_drive", "DRIVE", 0.35 },
        { "sat_glass_bias", "BIAS", 0.5 },
        { "sat_glass_tone", "TONE", 0.5 },
        { "sat_digital_drive", "DRIVE", 0.35 },
        { "sat_digital_bias", "BIAS", 0.5 },
        { "sat_digital_tone", "TONE", 0.5 },
        { "rider_gain", "GAIN", 0.0 },
        { "rider_target", "TARGET", -18.0 },
        { "rider_speed", "SPEED", 0.5 },
        { "rider_range", "RANGE", 12.0 },
        { "fx_de_box", "DE-BOX", 0.0 },
        { "fx_mouth_declick", "DE-CLICK", 0.0 },
        { "fx_anti_spike", "ANTI-SPIKE", 0.0 },
        { "limiter_gain", "INPUT", 0.0 },
        { "limiter_ceiling", "CEILING", -0.3 },
        { "limiter_release", "RELEASE", 80.0 },
        { "limiter_lookahead", "LOOKAHEAD", 1.5 },
        { "clipper_drive", "DRIVE", 0.0 },
        { "clipper_ceiling", "CEILING", 0.0 },
        { "clipper_knee", "SOFTNESS", 0.5 },
        { "clipper_out", "OUTPUT", 0.0 },
        { "anti_res_depth", "DEPTH", 0.0 },
        { "anti_res_sharpness", "SHARPNESS", 0.55 },
        { "anti_res_selectivity", "SELECT", 0.50 },
        { "anti_res_low_freq", "LOW HZ", 200.0 },
        { "anti_res_high_freq", "HIGH HZ", 12000.0 },
        { "anti_res_attack", "ATTACK", 12.0 },
        { "anti_res_release", "RELEASE", 120.0 },
        { "gate_range", "RANGE", -60.0 },
        { "gate_hysteresis", "HYSTER", 4.0 },
        { "gate_attack", "ATTACK", 0.5 },
        { "gate_hold", "HOLD", 20.0 },
        { "gate_release", "RELEASE", 80.0 },
        { "gate_sc_hpf", "SC HPF", 20.0 },
        { "gate_sc_lpf", "SC LPF", 20000.0 },
        { "gate_lookahead", "LOOKAHD", 0.0 },
        { "util_trim", "TRIM", 0.0 },
        { "util_pan", "PAN", 0.0 },
        { "util_balance", "BALANCE", 0.0 },
        { "stereo_low_width", "LOW WIDTH", 100.0 },
        { "stereo_mid_width", "MID WIDTH", 100.0 },
        { "stereo_high_width", "HIGH WIDTH", 100.0 },
        { "stereo_low_split", "LOW SPLIT", 250.0 },
        { "stereo_high_split", "HIGH SPLIT", 3500.0 },
        { "stereo_bass_mono", "BASS MONO", 0.0 },
        { "stereo_min_corr", "MIN CORR", -1.0 },
        { "dehum_freq", "FREQ", 50.0 },
        { "dehum_harmonics", "HARM", 6.0 },
        { "dehum_amount", "AMOUNT", 0.0 },
        { "dehum_depth", "DEPTH", 24.0 },
        { "dehum_q", "Q", 28.0 },
        { "denoise_reduction", "REDUCE", 0.0 },
        { "denoise_sensitivity", "SENS", 1.0 },
        { "denoise_smooth", "SMOOTH", 85.0 },
        { "exciter_freq", "FREQ", 3500.0 },
        { "exciter_drive", "DRIVE", 0.0 },
        { "exciter_harmonics", "EVEN/ODD", 0.50 },
        { "exciter_trim", "TRIM", 0.0 },
        { "unmask_amount", "AMOUNT", 0.0 },
        { "unmask_max_cut", "MAX CUT", 12.0 },
        { "unmask_sensitivity", "SENS", -24.0 },
        { "unmask_attack", "ATTACK", 5.0 },
        { "unmask_release", "RELEASE", 120.0 },
        { "unmask_low_freq", "LOW HZ", 80.0 },
        { "unmask_high_freq", "HIGH HZ", 12000.0 },
        { "voices_doubler_mix", "DOUBLER", 0.0 },
        { "voices_doubler_detune", "DETUNE", 11.0 },
        { "voices_doubler_delay", "DELAY", 15.0 },
        { "voices_harm_mix", "HARMONY", 0.0 },
        { "voices_harm_interval", "INTERVAL", 4.0 },
        { "voices_harm_spread", "SPREAD", 0.65 },
        { "voices_dim_amount", "DIMENS", 0.0 },
        { "voices_dim_air", "AIR", 2.0 },
        { "reverb_duck", "DUCK", 0.0 },
        { "reverb_duck_thresh", "DUCK THR", -24.0 },
        { "spectral_tilt", "TILT", 0.0 },
        { "spectral_lowcut", "LOW CUT", 80.0 },
        { "spectral_highcut", "HIGH CUT", 16000.0 },
        { "spectral_width", "WIDTH", 0.75 },
        { "autoeq_amount", "AMOUNT", 0.0 },
        { "autoeq_smooth", "SMOOTH", 0.45 },
        { "autoeq_range", "MAX DB", 6.0 },
        { "autoeq_speed", "SPEED", 0.35 },
        { "autoeq_tilt", "TILT", 0.0 }
    } };

    // A tooltip for EVERY parameter - this is what shows when the user hovers.
    // The per-name text explains what the control does and its default, and the
    // generic interaction hints ride along on every knob.
    //
    // The function returns the ENGLISH sentence, untranslated on purpose:
    // setTip stores this exact string for the language switch and shows the
    // translation. It used to return xlat (...) + translated hints, so the
    // stored English was already Ukrainian on a Ukrainian panel - and the
    // replay's translate(already-translated) could never hit the table,
    // which is why the knob tooltips stayed English (or half-switched) after
    // a language change.
    // The tooltip for every parameter id, in the order the old if-chain
    // checked them. A table, not a chain of ifs: the chain was one branch
    // per knob, which is cyclomatic complexity with no decision in it.
    // An id with no row is the empty sentence, as the chain returned.
    struct ParameterTooltip
    {
        const char* id;
        const char* text;
    };

    inline constexpr std::array<ParameterTooltip, 250> parameterTooltips
    {
        ParameterTooltip{ "input", "INPUT - output-stages the signal into the machine before "
          "the tape. Positive pushes the tape harder for more saturation, "
          "negative cleans up. Range -32 to +32 dB, default 0 dB." },
        ParameterTooltip{ "drive", "DRIVE - the amount of magnetic saturation. At 0 percent "
          "the machine is clean; higher settings bend the signal like tape "
          "and add harmonics. Default 30 percent." },
        ParameterTooltip{ "bias", "BIAS - the record head's ultra-sonic offset. It shapes the "
          "even harmonics: low bias is edgy and thin, higher bias is warmer "
          "and fuller. Default 42 percent." },
        ParameterTooltip{ "tone", "BRIGHTNESS - a true tilt around the 1.6 kHz pivot: low "
          "settings darken the machine (highs dip, lows lift), high settings "
          "open it up (highs lift, lows pull back), +/-12 dB at the "
          "extremes. 50 percent is the neutral pivot, so the spectral "
          "balance passes through untouched. Default 50 percent." },
        ParameterTooltip{ "character", "TONE - the machine-state macro. It crossfades the "
          "whole deck between the classic slow machine (soft head gap, "
          "relaxed flutter) and the fast hot machine (open top end, tight "
          "flutter). Default 50 percent." },
        ParameterTooltip{ "wow", "WOW - slow pitch wander of the transport, like a slightly "
          "loose capstan. 0 percent is a perfectly steady machine. Default "
          "14 percent." },
        ParameterTooltip{ "flutter", "FLUTTER - fast shimmer of the transport, like the tape "
          "brushing the heads. 0 percent is perfectly steady. Default 18 "
          "percent." },
        ParameterTooltip{ "mix", "MIX - dry/wet crossfade. 0 percent is the untouched signal, "
          "100 percent is fully through the tape. Default 50 percent." },
        ParameterTooltip{ "output", "OUTPUT - calibrated output trim after the whole chain. "
          "Range -32 to +32 dB, default 0 dB." },
        ParameterTooltip{ "stereo_width", "WIDTH - stereo image after the tape. 0 percent is "
          "mono, 50 percent is the natural stereo width, 100 percent is "
          "extra wide. Default 50 percent." },
        ParameterTooltip{ "subfund", "SUBFUND - subharmonics. Generates up to 8 undertones "
          "(1/2 through 1/9) below the note when signal frequency permits, "
          "adding deep multi-layered weight and warmth that regular "
          "saturation cannot reach. They fall away in a staircase as they "
          "divide further, so the octave below is the strongest and 1/9 is "
          "42 dB under it. Stages falling below audible sub-bass (< 14-22 "
          "Hz) are smoothly attenuated to prevent DC rumble, and the whole "
          "series stops with the note rather than continuing to sound under "
          "it. They are added to the signal after the tape's own saturation, "
          "so they stay clean partials instead of feeding it and coming back "
          "out as a harmonic series. Default 0 percent - it is a colour, not "
          "a correction." },
        ParameterTooltip{ "delay_time", "DELAY - the spacing of a second playback head, in "
          "milliseconds (0 to 1000 ms). The repeat is taken AFTER the tape, "
          "so it inherits the machine's own bandwidth and saturation. "
          "Default 0 ms - no second head engaged." },
        ParameterTooltip{ "delay_feedback", "DLY LVL - how loud the second head's output is. "
          "At 0 percent the delay is inaudible even with a time set, so TIME "
          "says where the head is and DLY LVL says how much of it you hear. "
          "Each pass round the tape loses top end, the way a real repeat "
          "does. Default 0 percent." },
        ParameterTooltip{ "st_offset", "ST OFFSET - the time offset between the two channels, "
          "in microseconds. On a real stereo deck the two tracks are "
          "recorded by separate head gaps a fraction of a millimetre apart "
          "and the tape skews slightly across them, so the channels are "
          "never perfectly aligned. Positive lags the right channel, "
          "negative the left. This is a large part of why a tape bounce "
          "sounds wide rather than merely equalised wide. Default 0 us." },
        ParameterTooltip{ "noise", "NOISE MIX - how much of the noise SECTION is in the "
          "output, exactly as MIX is how much of the tape section is. The "
          "section it governs is every noise source at once: the tape hiss "
          "floor, the vinyl crackle, the rumble and the groove surface. The "
          "loaded tape formula's own character is untouched - the formula "
          "sets the floor's shape, this sets how much of it you hear. It is "
          "gated by the transport, so a machine at rest is silent. Default "
          "50 percent - the neutral position, not a change." },
        ParameterTooltip{ "noise_lvl", "NOISE LVL - the level of the noise SOURCES "
          "themselves, tape and vinyl together. NOISE MIX is how much of the "
          "noise section sits in the output; this is how loud what is in "
          "that section actually runs, so it answers for every noise source "
          "the machine makes, including the vinyl ones the old NOISE control "
          "never reached. 100 percent is the calibrated level the formulas "
          "and the record types were voiced at. Default 100 percent." },
        ParameterTooltip{ "sat_valve_drive", "VALVE DRIVE - how hard the VALVE module is driven (a thermionic valve stage: soft asymmetric compression and even-harmonic warmth). Default 35 percent." },
        ParameterTooltip{ "sat_valve_bias", "VALVE BIAS - the operating-point offset of the VALVE module: centre is symmetric, away from centre adds even harmonics. Default 50 percent." },
        ParameterTooltip{ "sat_valve_tone", "VALVE TONE - tilts the highs of the VALVE module after saturation: down darkens, up brightens. Default 50 percent." },
        ParameterTooltip{ "sat_pentode_drive", "PENTODE DRIVE - how hard the PENTODE module is driven (a sharp-cutoff pentode: an early knee and an odd-dominant edge). Default 35 percent." },
        ParameterTooltip{ "sat_pentode_bias", "PENTODE BIAS - the operating-point offset of the PENTODE module: centre is symmetric, away from centre adds even harmonics. Default 50 percent." },
        ParameterTooltip{ "sat_pentode_tone", "PENTODE TONE - tilts the highs of the PENTODE module after saturation: down darkens, up brightens. Default 50 percent." },
        ParameterTooltip{ "sat_triode_drive", "TRIODE DRIVE - how hard the TRIODE module is driven (a low-mu triode: the softest knee, even-harmonic warmth at any level). Default 35 percent." },
        ParameterTooltip{ "sat_triode_bias", "TRIODE BIAS - the operating-point offset of the TRIODE module: centre is symmetric, away from centre adds even harmonics. Default 50 percent." },
        ParameterTooltip{ "sat_triode_tone", "TRIODE TONE - tilts the highs of the TRIODE module after saturation: down darkens, up brightens. Default 50 percent." },
        ParameterTooltip{ "sat_transistor_drive", "TRANSISTOR DRIVE - how hard the TRANSISTOR module is driven (a germanium transistor: asymmetric conduction with a crossover grain). Default 35 percent." },
        ParameterTooltip{ "sat_transistor_bias", "TRANSISTOR BIAS - the operating-point offset of the TRANSISTOR module: centre is symmetric, away from centre adds even harmonics. Default 50 percent." },
        ParameterTooltip{ "sat_transistor_tone", "TRANSISTOR TONE - tilts the highs of the TRANSISTOR module after saturation: down darkens, up brightens. Default 50 percent." },
        ParameterTooltip{ "sat_transformer_drive", "TRANSFORMER DRIVE - how hard the TRANSFORMER module is driven (a passive transformer: the low end bends first). Default 35 percent." },
        ParameterTooltip{ "sat_transformer_bias", "TRANSFORMER BIAS - the operating-point offset of the TRANSFORMER module: centre is symmetric, away from centre adds even harmonics. Default 50 percent." },
        ParameterTooltip{ "sat_transformer_tone", "TRANSFORMER TONE - tilts the highs of the TRANSFORMER module after saturation: down darkens, up brightens. Default 50 percent." },
        ParameterTooltip{ "sat_fold_drive", "FOLD DRIVE - how hard the FOLD module is driven (a wavefolder: the curve turns back instead of flattening). Default 35 percent." },
        ParameterTooltip{ "sat_fold_bias", "FOLD BIAS - the operating-point offset of the FOLD module: centre is symmetric, away from centre adds even harmonics. Default 50 percent." },
        ParameterTooltip{ "sat_fold_tone", "FOLD TONE - tilts the highs of the FOLD module after saturation: down darkens, up brightens. Default 50 percent." },
        ParameterTooltip{ "sat_glass_drive", "GLASS DRIVE - how hard the GLASS module is driven (pure second-order glass: thickens with the second harmonic only). Default 35 percent." },
        ParameterTooltip{ "sat_glass_bias", "GLASS BIAS - the operating-point offset of the GLASS module: centre is symmetric, away from centre adds even harmonics. Default 50 percent." },
        ParameterTooltip{ "sat_glass_tone", "GLASS TONE - tilts the highs of the GLASS module after saturation: down darkens, up brightens. Default 50 percent." },
        ParameterTooltip{ "sat_digital_drive", "DIGITAL DRIVE - how hard the DIGITAL module is driven (a converter: a hard ceiling with a held code). Default 35 percent." },
        ParameterTooltip{ "sat_digital_bias", "DIGITAL BIAS - the operating-point offset of the DIGITAL module: centre is symmetric, away from centre adds even harmonics. Default 50 percent." },
        ParameterTooltip{ "sat_digital_tone", "DIGITAL TONE - tilts the highs of the DIGITAL module after saturation: down darkens, up brightens. Default 50 percent." },
        ParameterTooltip{ "rider_gain", "RIDER GAIN - manual output trim fader in dB, summed with any active auto-loudness ride. Range -24 to +24 dB, default 0 dB." },
        ParameterTooltip{ "rider_target", "RIDER TARGET - target loudness level in dB that AUTO RIDE chases. Range -48 to 0 dB, default -18 dB." },
        ParameterTooltip{ "rider_speed", "RIDER SPEED - how quickly AUTO RIDE moves to match the target loudness (slow smooth riding to fast levelling). Default 50 percent." },
        ParameterTooltip{ "rider_range", "RIDER RANGE - maximum auto-gain boost or cut in dB that AUTO RIDE is allowed to apply. Range 0 to 24 dB, default 12 dB." },
        ParameterTooltip{ "rider_auto", "AUTO RIDE - enables automatic loudness riding toward TARGET using the selected measurement mode. Below -55 dB the ride relaxes cleanly to 0 dB." },
        ParameterTooltip{ "rider_mode", "MEASURE - detector ballistics for AUTO RIDE: RMS, LUFS (ITU-R BS.1770 K-weighted), Peak (fast attack/smooth release), or VU (300 ms)." },
        ParameterTooltip{ "limiter_gain", "LIMITER INPUT - pre-limiter drive gain pushing signal into the ceiling for loudness maximization. Range 0 to +24 dB, default 0 dB." },
        ParameterTooltip{ "limiter_ceiling", "LIMITER CEILING - maximum output peak level guaranteed by the brickwall limiter. Range -12 to 0 dB, default -0.3 dB." },
        ParameterTooltip{ "limiter_release", "LIMITER RELEASE - program-dependent recovery time after gain reduction. Range 10 to 500 ms, default 80 ms." },
        ParameterTooltip{ "limiter_lookahead", "LIMITER LOOKAHEAD - phase-aligned lookahead window allowing smooth pre-transient gain reduction. Range 0 to 5 ms, default 1.5 ms." },
        ParameterTooltip{ "limiter_mode", "LIMITER MODE - detector and ballistics character: Transparent (clean), Punch (faster release + subtle pre-knee), or True Peak (4x ISP detection with -0.1 dB margin)." },
        ParameterTooltip{ "clipper_drive", "CLIPPER DRIVE - input boost driving peaks into the clipper threshold. Range 0 to +24 dB, default 0 dB." },
        ParameterTooltip{ "clipper_ceiling", "CLIPPER CEILING - clipping threshold level where peaks are capped or rounded. Range -18 to 0 dB, default 0 dB." },
        ParameterTooltip{ "clipper_knee", "CLIPPER SOFTNESS - rounds the knee transition in Soft Mode (0 percent hard knee, 100 percent wide smooth bend). Default 50 percent." },
        ParameterTooltip{ "clipper_out", "CLIPPER OUTPUT - post-clipper makeup/trim gain in dB. Range -18 to +18 dB, default 0 dB." },
        ParameterTooltip{ "clipper_soft_mode", "SOFT MODE - switches from hard brickwall clipping to smooth C1-continuous soft-knee saturation using the selected curve." },
        ParameterTooltip{ "clipper_curve", "CLIPPER CURVE - waveshaper transfer curve used in Soft Mode: Tanh, Cubic, Arctan, or Quintic." },
        ParameterTooltip{ "amp_bias", "AMP BIAS - the input valve's DC operating point, which "
          "is the single most effective control on a real amp's character. "
          "Cold (low) is tight and slightly crossover-distorted; hot (high) "
          "is fat, compressed and soft. 50 percent is the neutral centre, so "
          "it is a character sweep rather than a one-way effect. Only "
          "audible in proportion to how much AMP is in the blend." },
        ParameterTooltip{ "sag", "SAG - how much the amplifier's power supply droops under "
          "sustained demand. This is why a real amp 'gives' under a held "
          "chord and why the attack feels spongy: the supply sags, the gain "
          "falls a little, and then it recovers. 0 percent is a stiff, "
          "regulated supply with no give at all; high settings are a small "
          "amp being leaned on hard. Short transients never move it - only "
          "sustained programme does. Default 0 percent." },
        ParameterTooltip{ "presence", "PRESENCE - the negative-feedback network's top-end "
          "lift, the upper-mid bite that makes an amp cut through. It sits "
          "AFTER the clipping, so it sharpens harmonics already present "
          "rather than generating new ones. 50 percent is the flat, neutral "
          "position; above it sharpens, below it darkens the way a low "
          "presence setting does. Default 50 percent." },
        ParameterTooltip{ "cabinet", "CABINET - the speaker and its box. A resonant low-pass, "
          "not a plain one: a peak around 110 Hz from the cabinet's tuning "
          "and a roll-off from the cone's mass. Without it a clipped signal "
          "is fizzy; with it, it reads as a speaker rather than a circuit. "
          "The voicing fades in with however much AMP is in the blend, so a "
          "pure tape setting is untouched. Default 0 percent - a DI, the raw "
          "amp output." },
        ParameterTooltip{ "preamp", "PREAMP - a valve input stage in FRONT of the machine, "
          "the way a real chain has a microphone preamp before the recorder. "
          "It is a STAGE, not a gain: driving it adds a gentle soft clip, a "
          "transformer's low-cut and a slight top-end lift, so it changes "
          "the colour as much as the level. It is level-matched internally, "
          "so INPUT remains the control that sets the operating level. "
          "Default 0 percent - no preamp." },
        ParameterTooltip{ "distortion", "DISTORT - a diode clipper in front of the tape. "
          "Where the saturation core BENDS, this BREAKS: a hard knee with a "
          "pre-gain, deliberately abrupt. It sits ahead of the machine on "
          "purpose - a distorted signal recorded to tape sounds like a "
          "record rather than a pedal precisely because the tape smooths "
          "what the pedal produced. Default 0 percent - off." },
        ParameterTooltip{ "flux", "FLUX - how deep into the oxide the record head magnetises. "
          "More flux is more low end, a stronger hysteresis memory and a "
          "quieter floor; less is thin and bright. It is a different axis "
          "from DRIVE: DRIVE is how hard the signal is pushed into the "
          "curve, FLUX is how much of the medium's depth is used. 50 percent "
          "is the calibrated, neutral flux." },
        ParameterTooltip{ "wear", "WEAR - the state of the heads and the tape. A used machine "
          "is not a broken one: the head gap has rounded slightly and the "
          "oxide has lost some of its edge, so the top end softens and the "
          "contact adds a little noise. It should read as an old machine, "
          "not as a fault. Default 0 percent - a fresh head and new tape." },
        ParameterTooltip{ "mechanics", "MECHANICS - the state of the transport's moving "
          "parts. WOW and FLUTTER set how much pitch modulation there is; "
          "this sets how WELL the mechanism holds it. At 0 the capstan, "
          "pinch roller and reel motors are in good order, so the modulation "
          "is smooth and periodic. Higher settings are dry bearings and a "
          "slack belt: irregular drift and the occasional slip. Default 0 "
          "percent." },
        ParameterTooltip{ "reverb", "REVERB - the room the machine is in. Tape machines lived "
          "in rooms, and the room is part of the sound of a recording made "
          "on one. This is a plate/room hybrid placed AFTER the machine, so "
          "the reverb is of the processed signal rather than feeding back "
          "into the saturation - which keeps it clean and predictable. "
          "Default 0 percent - dry." },
        ParameterTooltip{ "reverb_size", "RVB SIZE - how long the reverb's tail runs. Decay "
          "and level are separate decisions on a real reverb, which is why "
          "this is not folded into REVERB. DAMP is the separate colour "
          "control, so a long tail does not have to be a dark one. Default "
          "40 percent." },
        ParameterTooltip{ "reverb_predelay", "PRE-RVB - how long after the dry note the room "
          "starts, in milliseconds. A pre-delay separates the source from "
          "its tail, which is what makes a vocal sit in front of a plate "
          "instead of inside it. It is applied at the session rate, so 20 ms "
          "is 20 ms at every sample rate. Default 20 ms." },
        ParameterTooltip{ "reverb_damp", "DAMP - how dark the room is, independent of its "
          "size. At 0 the tail keeps its top end; at 100 the high "
          "frequencies are absorbed on every pass, which is a soft, dark "
          "plate. It is the library's one-pole damping coefficient, inverted "
          "so that more DAMP means less top end. Default 45 percent." },
        ParameterTooltip{ "reverb_width", "RVB WIDTH - the stereo image of the wet pair. 0 "
          "collapses the room to mono, 100 is the tank's own two taps, and "
          "200 doubles the side signal for a wider tail. It is a mid/side "
          "trim, not a second room. Default 100 percent." },
        ParameterTooltip{ "reverb_lowcut", "RVB LOW - the high-pass at the room's input, in "
          "Hz. Below this the room hears nothing, which is what stops a full "
          "mix turning into low-end cloud. 120 Hz is the default; lower it "
          "for a bass or a cello you want placed in the space, raise it for "
          "a thin, bright plate. Default 120 Hz." },
        ParameterTooltip{ "vinyl", "VINYL - the record-playing end of the chain. A turntable "
          "adds three things nothing else here does: surface crackle, "
          "bearing rumble and the RIAA playback curve's low-end lift and "
          "top-end softness. This is the overall amount; at 0 the whole "
          "stage is bypassed. Default 0 percent." },
        ParameterTooltip{ "vinyl_crackle", "CRACKLE - surface noise, and specifically "
          "IMPULSES rather than hiss. A record surface is ticks, caused by "
          "dust and by the stylus crossing the groove's imperfections, so "
          "the generator produces sparse impulses with a fast decay instead "
          "of continuous noise. That is the difference between a record and "
          "a noisy tape. Default 50 percent." },
        ParameterTooltip{ "vinyl_rumble", "RUMBLE - the turntable's low-frequency thump, from "
          "the bearing and the motor. It is why vinyl has a bottom-end floor "
          "that a CD does not. It is a different noise from the crackle and "
          "is scaled separately, because a worn bearing and a dusty record "
          "are independent faults. Default 35 percent." },
        ParameterTooltip{ "vinyl_speed", "VINYL SPEED - the speed of the turntable's motor, "
          "not of the record: the VINYL TYPE describes the disc, this "
          "describes what drives it. Each speed carries its own wow rate and "
          "depth, so the same record wanders differently at 33 and 45, and a "
          "78's wind-up motor wobbles hardest. OFF models no rotation at "
          "all: the disc's own faults are heard without the motor's wander "
          "on top of them. 33 RPM is the default." },
        ParameterTooltip{ "vinyl_dust", "DUST - fine particulate in the groove. Unlike "
          "CRACKLE's random ticks, dust is a CONTINUOUS granular texture, "
          "band-limited high so it sits on top of the music as grit. It "
          "follows the programme: a loud passage sounds dirtier than a quiet "
          "one, because dust only makes a sound when there is modulation in "
          "the groove to disturb it. A little dust is a worn record; a lot "
          "is a record that has been left out of its sleeve. Default 0 "
          "percent." },
        ParameterTooltip{ "vinyl_scratch", "SCRATCH - a deep groove wound, not dust. Where a "
          "dust tick is random, a scratch is PERIODIC: the stylus crosses "
          "the same damage every turn, so it arrives at the platter rate and "
          "is heard as a repeating thud rather than as a hiss. The rate "
          "follows VINYL SPEED, so the same scratch repeats faster on a 45 "
          "than on a 33. Default 0 percent." },
        ParameterTooltip{ "vinyl_warp", "WARP - the record is not flat. A warped disc makes "
          "the stylus ride up and down once per revolution, so the tracking "
          "force - and therefore the output level - breathes at the platter "
          "rate. It is a slow, cyclic throb, which is what makes a warped "
          "record sound like it is struggling rather than merely noisy. It "
          "modulates what the stage passes rather than what it adds, so at 0 "
          "percent it is exactly unity. Default 0 percent." },
        ParameterTooltip{ "vinyl_electrical", "ELECTRICAL - the cartridge, the cable and the "
          "earth loop. Two faults at once: MAINS HUM at the supply frequency "
          "plus its second harmonic, which is what an unearthed cartridge "
          "picks up from the motor and the transformer; and EARTH STATIC, "
          "the broadband crackle of a bad ground. The hum's two sides are "
          "deliberately not identical - the second harmonic is in anti-phase "
          "across the pair - which is exactly how a real earth loop behaves. "
          "Default 0 percent." },
        ParameterTooltip{ "vinyl_clicks", "CLICKS - the sharp, discrete groove faults. "
          "CRACKLE is fine surface texture and DUST is grit in the groove; a "
          "CLICK is an actual ridge or pit that the stylus hits as a single "
          "hard transient - a fast bipolar impact with almost no ring, which "
          "is why it reads as a click rather than as more crackle. Above "
          "half the travel a fraction of the clicks becomes PERIODIC, locked "
          "to the platter, so a badly pressed record ticks in time rather "
          "than at random. Default 0 percent." },
        ParameterTooltip{ "transient_attack", "ATK - the leading edge of each event. The "
          "transient shaper looks at the signal's ENVELOPE rather than its "
          "waveform, so it can make a hit sharper without adding a harmonic: "
          "positive sharpens the attack (punch, snap, click), negative "
          "softens it (rounder, less percussive). Range -100 to +100 "
          "percent, neutral at 0." },
        ParameterTooltip{ "transient_sustain", "SUS - what follows the attack: the body, the "
          "ring, the room. Positive lengthens it (fuller, more sustain), "
          "negative shortens it (tighter, more staccato). Like ATK it moves "
          "the envelope's level rather than the waveform, so the harmonics "
          "the machine produced are untouched. Range -100 to +100 percent, "
          "neutral at 0." },
        ParameterTooltip{ "transient_mix", "TR MIX - how much of the transient-shaped signal "
          "reaches the output. At 0 the stage is absent and the signal "
          "passes untouched; at 100 it is the fully shaped one. In between "
          "the two are crossfaded, so the amount of shaping can be dialled "
          "in rather than switched. Default 0 percent." },
        ParameterTooltip{ "transient_attack_time", "ATK TIME - how fast the transient detector "
          "climbs onto an edge, in milliseconds. Short catches the sharpest "
          "click; long averages the edge away and softens the punch. "
          "Default 2 ms - the detector the stage shipped with." },
        ParameterTooltip{ "transient_release_time", "REL TIME - how long a hit counts as "
          "programme for the slow reference follower, in milliseconds. Short "
          "re-arms the detector quickly, so dense material gets shaped note "
          "by note; long keeps the reference high, so only a real edge "
          "stands out. Default 120 ms - the shipping reference." },
        ParameterTooltip{ "neural_mix", "NEURAL - the wet/dry position of the optional "
          "learned model. The model is not a knob: it is a file loaded with "
          "LOAD MODEL in AMP / NEURAL, and the network itself (a Dense "
          "net, an LSTM, a GRU) is whatever the file describes. This control "
          "blends the model's output with the untouched signal, so it is "
          "always a crossfade. At 0, or with no model loaded, the stage is "
          "transparent. Default 0 percent." },
        ParameterTooltip{ "ir_mix", "IR MIX - how much of the convolved signal is blended "
          "into the finished one. The impulse response itself is not a knob: "
          "it is a file loaded with LOAD IR in AMP / NEURAL, and it can be "
          "a cabinet, a room or any other space. At 0, or with no IR loaded, "
          "the stage is transparent. Default 0 percent." },
        ParameterTooltip{ "di", "DI - the instrument input's direct-injection stage in FRONT "
          "of the machine: a high-impedance buffer that keeps a guitar or "
          "synth pickup from loading down, plus the pad, load and "
          "transformer that follow it. Default 0 percent - the plain input "
          "path." },
        ParameterTooltip{ "di_load", "DI LOAD - the input impedance the instrument sees in "
          "the DI stage. A pickup is a reactive source: 1 M keeps a guitar "
          "bright and open, 220 k tames a hot active bass, and lower still "
          "tightens a synth's output stage. Default 0 percent." },
        ParameterTooltip{ "di_transformer", "DI XFMR - the DI's output transformer. OFF is a "
          "clean electronic path; the transformer adds its iron colour, a "
          "gentle low cut and the slight phase smear a real direct box "
          "gives. Default 0 percent - off." },
        ParameterTooltip{ "di_pad", "DI PAD - a fixed attenuator in front of the DI stage "
          "(0 dB, -10 dB, -20 dB, or -30 dB), for a hot instrument or a loud "
          "pickup that would otherwise clip the input before the machine ever "
          "sees it. Default 0 dB - no pad." },
        ParameterTooltip{ "st_link", "ST LINK - gangs the stereo pair's shared controls so "
          "one knob sets both channels. Off splits the machine into two "
          "independent sides for separate left/right settings. Default "
          "linked." },
        ParameterTooltip{ "delay_pingpong", "PING-PONG - bounces the second head's repeats "
          "between the left and right output instead of doubling them in "
          "both channels. Off, every repeat lands centred. Default 0 percent "
          "- off." },
        ParameterTooltip{ "delay_tone", "DLY TONE - the colour of the repeats. It is a tilt "
          "around 2.5 kHz: 50 percent is neutral, above it the repeats "
          "darken, below they brighten. Unlike the machine's damping it "
          "works on TAPE, BBD and MODERN alike. Default 50 percent." },
        ParameterTooltip{ "delay_lowcut", "LOW CUT - a high-pass at the head of the repeat "
          "path, in Hz. Feedback collects low end, and a long delay turns a "
          "bass note into a rising cloud; this removes it before the first "
          "repeat. 80 Hz is below most programme, 1000 Hz is a deliberately "
          "thin echo. Default 80 Hz." },
        ParameterTooltip{ "delay_damp", "DLY DAMP - a low-pass in the feedback path only. "
          "Each pass loses a little more top end, so a long MODERN or BBD "
          "repeat settles instead of stacking into a metallic ring, while "
          "the first repeat keeps the tone DLY TONE set. 0 is fully open; "
          "100 is a dark, tape-like decay. Default 0 percent." },
        ParameterTooltip{ "bypass", "BYPASS - hard bypass: the tape engine and both glue "
          "compressors are switched out of the path. The switch is ramped, "
          "so toggling it never clicks." },
        ParameterTooltip{ "delta", "DELTA - listen to the difference: the output becomes the "
          "finished signal minus the machine's own dry signal, so you hear "
          "only what the machine adds - harmonics, glue, transport wander. "
          "Turn it off before you print." },
        ParameterTooltip{ "polarity", "POLARITY - inverts the output polarity (a 180-degree "
          "phase flip), after the protection chain and the meters' magnitude "
          "path. Use it to correct an inverted source or to align two "
          "machines feeding one bus." },
        ParameterTooltip{ "auto_gain", "AUTO GAIN - lets the slow programme compensator "
          "restore the level the INPUT trim dialled in. Off keeps the output "
          "exactly at the level the chain produced." },
        ParameterTooltip{ "anti_phase_guard", "ANTI-PHASE GUARD - watches the stereo pair for "
          "content that will cancel when the host folds the mix to mono, and "
          "corrects it before the output. Off, the panel only reports the "
          "risk in the ANTI-PHASE readout." },
        ParameterTooltip{ "tape_type", "TAPE TYPE - the formula the machine's saturation is "
          "built from: how hard the tape bends, how much top end survives "
          "and how the glue compressors time. J37 is soft and classic, Ampex "
          "and Studer are hotter, Chrome and Type 111 are cleaner, GP9 and "
          "499 are dense modern formulas." },
        ParameterTooltip{ "speed", "SPEED - the transport speed: 7.5 ips is dark and loose, "
          "15 ips is the classic studio speed, 30 ips keeps the most top end "
          "and the tightest glue. It also shapes the glue timing and how "
          "long the deck's own gestures take. OFF models no speed at all: "
          "the machine keeps its reference response whatever the capstan is "
          "doing." },
        ParameterTooltip{ "oversampling", "OVERSAMPLING - the engine's internal rate: 2x, 4x "
          "and 8x reduce the aliasing of the magnetic shaper. The added filter "
          "delay is reported to the host, so the DAW's delay compensation "
          "covers it. Off runs at the session rate." },
        ParameterTooltip{ "tracks", "TRACKS - how many tape tracks the deck is modelled as: "
          "two, the 2+3 pair, or three. It sets how many heads' worth of "
          "wander and gap loss the transport has, and the default is two." },
        ParameterTooltip{ "transport", "TRANSPORT - the deck's state: STOP parks the capstan, "
          "PLAY is normal running and START is the engagement gesture that "
          "settles into PLAY. It is written by the transport keys and by the "
          "host's own transport." },
        ParameterTooltip{ "spindown", "SPINDOWN - the momentary platter hold: while it is on, "
          "the machine winds down as if the power were cut, and it comes "
          "back up when it is released." },
        ParameterTooltip{ "ui_sounds", "UI SOUNDS - the panel's own clicks and ticks. They "
          "play through a separate audio device, so they can never reach the "
          "plugin's output, be recorded or be bounced. Off is silent." },
        ParameterTooltip{ "tuning_tonic", "TONIC - the root the pitch correction quantises "
          "to. With TUNE AMOUNT above zero, the corrected pitch is pulled "
          "toward the scale that starts on this note, up to RANGE semitones." },
        ParameterTooltip{ "tuning_mode", "MODE - the scale the pitch correction quantises to: "
          "major or minor on the TONIC, or chromatic, which snaps to "
          "semitones only. RANGE caps how far a reading may travel to reach "
          "that scale. It has no effect while TUNE AMOUNT is zero." },
        ParameterTooltip{ "autotune_amount", "TUNE AMOUNT - the depth of the correction and "
          "the only on/off: 0 is the untouched signal and takes the whole "
          "stage, detector included, out of the path; 100 is the full pull "
          "the current RANGE allows. It does not change the retune speed - "
          "SPEED owns that - so a deep, natural correction is possible "
          "without the snap. Default 0 percent (off)." },
        ParameterTooltip{ "autotune_speed", "SPEED - how quickly the correction glides to its "
          "new pitch, independent of TUNE AMOUNT. 0 percent is a slow, "
          "transparent 100 ms glide; 50 percent is about 13 ms; 100 percent "
          "is a 1 ms snap. Slower settings are what keep consonants and "
          "vibrato from being smeared. Default 50 percent." },
        ParameterTooltip{ "autotune_range", "RANGE - how far, in semitones, the corrector may "
          "pull a reading toward the note the key asks for. 1 is the classic "
          "grip: a note is moved onto the grid, never transposed. Larger "
          "values let a scale's nearest note (or a deliberately heavy "
          "correction) be reached; 12 is the whole octave. Default 1 "
          "semitone." },
        ParameterTooltip{ "autotune_octave", "OCTAVE - transposes the corrected result by "
          "whole octaves, after RANGE has taken its grip. 0 leaves the note "
          "where the scale puts it; +1 and -1 move it one octave up or down. "
          "TUNE AMOUNT scales the transposition like every other pull. "
          "Default 0." },
        ParameterTooltip{ "autotune_tolerance", "TOLERANCE - the dead zone around the target "
          "note, in cents. A reading inside it is left bit-for-bit alone, "
          "which keeps the human part of the performance. 0 corrects every "
          "reading, 10 is the default and 50 lets a wide vibrato through. "
          "Default 10 cents." },
        ParameterTooltip{ "autotune_gate", "GATE - how confident the pitch detector must be "
          "before the corrector trusts a reading. Higher settings leave "
          "breath, noise and ambiguous chords alone; lower settings follow "
          "quiet or noisy notes but can chase a reading that is not a pitch. "
          "Default 50 percent." },
        ParameterTooltip{ "language", "LANGUAGE - the interface language of the panel and its "
          "sheet. It is an editor setting, saved with the session so a "
          "collaborator opens what the sender saw; it never changes the "
          "sound." },
        ParameterTooltip{ "delay_type", "DELAY TYPE - which machine the second head behaves "
          "as: Tape (loses highs each pass), BBD (bucket-brigade warmth with "
          "clock noise), or Modern (clean full-bandwidth digital repeat)." },
        ParameterTooltip{ "delay_sync", "DELAY SYNC - locks the delay time to the host tempo "
          "instead of to milliseconds, so the repeats stay in time when the "
          "session's tempo changes. With sync on, DELAY snaps to fixed musical "
          "note divisions (1/32 to 1/1)." },
        ParameterTooltip{ "modern_mode", "MODERN - the modern-voicing switch: opens the top "
          "end and tightens the glue, the way a freshly aligned deck with "
          "new tape does. Off is the older, rounder calibration." },
        ParameterTooltip{ "lofi_mode", "LO-FI - the deliberately compromised voicing: "
          "narrower bandwidth, more noise and a looser transport, the sound "
          "of a well-used machine rather than a serviced one." },
        ParameterTooltip{ "vinyl_generation", "GENERATION - which pressing the record is: an "
          "original pressing, a reissue or a later, worn copy. Each "
          "generation carries its own surface noise and its own amount of "
          "wear." },
        ParameterTooltip{ "vinyl_turntable", "TURNTABLE - the deck the record is played on. "
          "It sets the mechanical character: rumble, platter stability and "
          "how much the arm picks up from the motor." },
        ParameterTooltip{ "vinyl_cartridge", "CARTRIDGE - the pickup fitted to the arm: how "
          "much surface and how much of the groove's own body it hands to "
          "the preamp." },
        ParameterTooltip{ "valve_type", "VALVE TYPE - the voice of the VALVE principle. Only "
          "audible in proportion to how much VALVE is in the BLEND: a 12AX7 "
          "runs cold and tight, an EL34 or 6L6 is fatter and more "
          "compressed, a 300B is the softest and most even, a KT88 has the "
          "widest drift." },
        ParameterTooltip{ "pentode_type", "PENTODE TYPE - the voice of the PENTODE principle: "
          "how early its knee arrives and how much even content it leaves. "
          "An EF86 is the tightest and most odd-dominant, a 6SJ7 the "
          "softest, a 6AU6 the sharpest. OFF removes the principle." },
        ParameterTooltip{ "triode_type", "TRIODE TYPE - the voice of the TRIODE principle: "
          "how late it bends, how coldly it runs and how much even content "
          "it carries. A 12AT7 bends earliest, a 2A3 latest of all. OFF "
          "removes the principle." },
        ParameterTooltip{ "transistor_type", "TRANSISTOR TYPE - the voice of the TRANSISTOR "
          "principle: the crossover notch's width, the two halves' slopes "
          "and the even content. The germanium types cross the notch late "
          "and gritty, the silicon 2N3906 cleanly. OFF removes the principle." },
        ParameterTooltip{ "transformer_type", "TRANSFORMER TYPE - the voice of the "
          "TRANSFORMER principle. Only audible in proportion to how much "
          "TRANSFORMER is in the BLEND: the types set how fast the core "
          "tracks and how early it starts to saturate - a nickel core bends "
          "earlier, steel later and harder." },
        ParameterTooltip{ "digital_type", "DIGITAL TYPE - the voice of the DIGITAL principle. "
          "Only audible in proportion to how much DIGITAL is in the BLEND: "
          "the types shorten the word length and deepen the sample-and-hold, "
          "from a 16-bit ceiling to full bit-crush." },
        ParameterTooltip{ "vinyl_type", "VINYL TYPE - the record itself, not the machine: how "
          "it was pressed and how worn it is. Audible whenever VINYL is up, "
          "and independent of the BLEND. Shellac 78 plays with loud surface "
          "between every note, a dubplate is a fresh loud lacquer, a "
          "half-speed master is nearly silent between the grooves. The speed "
          "of the motor is VINYL SPEED." },
        ParameterTooltip{ "fx_wah", "WAH - an envelope filter: a resonant band whose centre "
          "is pushed up by the signal's own level, so quiet playing stays "
          "dark and a harder note opens it. 0 takes it out of the path." },
        ParameterTooltip{ "gate_threshold", "THRESH - signal level where the gate opens (or ducks in Duck mode). At -80 dB with no lookahead or FLIP the gate is bit-exact bypassed." },
        ParameterTooltip{ "fx_bitcrusher", "BITS - quantisation against the signal's own peak "
          "rather than against full scale, so the crunch is the same at any "
          "level: quiet material is crushed instead of rounded to silence. "
          "The grid is held for about three milliseconds at a time, because "
          "a grid that chases the signal quantises nothing, and full travel "
          "is 4 bits of that signal while the bottom of the knob is 16 and "
          "transparent enough to leave in the path. 0 takes it out of the "
          "path." },
        ParameterTooltip{ "fx_rate_crusher", "RATE - sample-and-hold at a fraction of the "
          "engine rate: the alias-generating half of a bit-crush, kept "
          "separate because it is a different control. 0 takes it out of the "
          "path." },
        ParameterTooltip{ "fx_ring_mod", "RING - a ring modulator. The carrier is mapped from "
          "30 Hz to just under a kilohertz by this knob, and the knob also "
          "sets how much of the product is heard, so the stage fades in as a "
          "tremolo and arrives as a ring mod. 0 takes it out of the path." },
        ParameterTooltip{ "fx_octaver", "OCTAVE - the octave below: the shifter at -12 "
          "semitones with its top taken off, so the sub is felt rather than "
          "heard as grain. It tracks polyphonically, which the classic "
          "divider does not. 0 takes it out of the path." },
        ParameterTooltip{ "fx_pitch", "PITCH - a two-tap granular shifter, from unison at the "
          "bottom of the knob to an octave up at the top, crossfaded so the "
          "taps' travel is hidden. 0 takes it out of the path." },
        ParameterTooltip{ "fx_comb", "COMB - a resonant comb at a fixed 4 ms delay (a 250 Hz "
          "fundamental) with a damping pole in its feedback. The knob is the "
          "RESONANCE, not the tuning. 0 takes it out of the path." },
        ParameterTooltip{ "fx_formant", "FORMNT - three resonant peaks walked through the "
          "five cardinal vowels, a at the bottom of its travel and u at the "
          "top, with F2 and F3 carrying the vowel's identity. 0 takes it out "
          "of the path." },
        ParameterTooltip{ "fx_de_harsh", "DE-HARSH - dynamic 2.2-5.5 kHz harshness suppressor "
          "that compares upper-mid energy against the broadband level and dips only harsh peaks. "
          "0 takes it out of the path." },
        ParameterTooltip{ "fx_de_box", "DE-BOX - dynamic 200-550 Hz boxiness and mud tamer "
          "that gently ducks resonant low-mid buildup while keeping clean body intact. "
          "0 takes it out of the path." },
        ParameterTooltip{ "fx_mouth_declick", "DE-CLICK - real-time HF (>1.8 kHz) mouth-click "
          "suppressor using fast/slow crest ratio with a 10 ms burst cap so sustained sibilance "
          "passes untouched. 0 takes it out of the path." },
        ParameterTooltip{ "fx_anti_spike", "ANTI-SPIKE - 3-sample median and sample-rate-scaled "
          "slew limiter that catches pick clicks, cable pops, and single-sample impulses faster "
          "than a compressor can react. 0 takes it out of the path." },
        ParameterTooltip{ "fx_de_esser", "DE-ESS - a split-band compressor that only ever "
          "acts on the band above 5 kHz. Splitting first is what keeps the "
          "body of the word intact, which is what a broadband de-esser "
          "ruins. 0 takes it out of the path." },
        ParameterTooltip{ "fx_chorus", "CHORUS - two taps around 12 ms, a quarter cycle apart "
          "across the sides, at 0.35 Hz. Depth and wet mix are both this "
          "knob. 0 takes it out of the path." },
        ParameterTooltip{ "fx_flanger", "FLANGER - the chorus at a tenth of the delay with "
          "feedback, which is what turns a comb into the jet. 0 takes it out "
          "of the path." },
        ParameterTooltip{ "fx_phaser", "PHASER - six first-order allpass sections per side "
          "swept across the presence band, with feedback around the chain. 0 "
          "takes it out of the path." },
        ParameterTooltip{ "fx_tremolo", "TREM - amplitude modulation at 4.5 Hz; the knob is "
          "the depth, so full travel swings the gain from unity to silence. "
          "0 takes it out of the path." },
        ParameterTooltip{ "fx_vibrato", "VIBRATO - delay modulation at 5 Hz with no dry leg. "
          "The knob blends the dry signal back in at the bottom of its "
          "travel, so switching the stage on is a shallow vibrato rather "
          "than a delay jump. 0 takes it out of the path." },
        ParameterTooltip{ "fx_rotary", "ROTARY - a rotary speaker: Doppler from a moving horn "
          "and its directivity on the same oscillator, the sides a quarter "
          "cycle apart as they are across a real cabinet. The knob sets the "
          "rotation from 0.8 Hz, slow rotor, to 3.3 Hz, fast, and the depth "
          "with it. 0 takes it out of the path." },
        ParameterTooltip{ "fx_vocoder", "VOCODER - sixteen bands of the input's own spectrum "
          "imposed on a synthesised sawtooth carrier, because an insert has "
          "no second input to take a carrier from. The carrier's pitch "
          "follows the input's own fundamental through a 400 Hz low-pass, so "
          "the vocoded signal keeps the source's intonation instead of "
          "sitting on one fixed note; with nothing pitched to follow it "
          "holds at 110 Hz. The knob replaces the direct signal with the "
          "vocoded one. 0 takes it out of the path." },
        ParameterTooltip{ "fx_granular", "GRAIN - four overlapping grains of a shared "
          "history, each windowed so it fades rather than clicks. The knob "
          "sets the grain rate: a sparse cloud at the bottom, a continuous "
          "texture at the top. 0 takes it out of the path." },
        ParameterTooltip{ "fx_spectral", "BLUR - STFT spectral blur that smears frequencies across time into a smooth atmospheric cloud without metallic reverb ringing (0% = 0-latency bypass, 100% = infinite-feeling wash)." },
        ParameterTooltip{ "spectral_tilt", "TILT - balances brightness of the blurred/frozen cloud around 1 kHz (-100% = dark sub fog, +100% = airy shimmer)." },
        ParameterTooltip{ "spectral_lowcut", "LOW CUT - high-pass filter shaping the low end of the spectral cloud (20 to 1000 Hz)." },
        ParameterTooltip{ "spectral_highcut", "HIGH CUT - low-pass filter taming harsh highs in the spectral cloud (1 to 20 kHz)." },
        ParameterTooltip{ "spectral_width", "WIDTH - stereo phase-bloom width of the spectral cloud while keeping sub energy below 120 Hz mono-safe." },
        ParameterTooltip{ "spectral_freeze", "FREEZE - latches the current spectrum into an infinite harmonic drone/pad." },
        ParameterTooltip{ "fx_speed", "SPEED - the tape's own three-position switch, spread "
          "across a continuous knob: below a quarter is half speed, the "
          "middle is 1x and above three quarters is double. Speed and pitch "
          "move together, as they do on a deck, and 1x is a bit-exact "
          "pass-through. Default 50 percent - 1x." },
        ParameterTooltip{ "fx_stutter", "STUTTER - captures a short audio slice (100 to 240 ms) "
          "and repeats it with raised-cosine crossfades. Higher values shorten "
          "the slice and add more repeats. 0 takes it out of the path." },
        ParameterTooltip{ "glue_on", "GLUE COMP - enables the input and output tape glue "
          "compressors around the machine. Off bypasses both glue stages." },
        ParameterTooltip{ "osc_on", "OSC - enables the built-in test oscillator summed into "
          "the plugin input for auditioning the chain without external audio." },
        ParameterTooltip{ "anti_res_depth", "DEPTH - maximum dynamic resonance suppression (up to 24 dB). At 0 percent the module is bit-exact bypassed." },
        ParameterTooltip{ "anti_res_sharpness", "SHARPNESS - narrows cuts from gentle broad smoothing to surgical notch suppression." },
        ParameterTooltip{ "anti_res_selectivity", "SELECTIVITY - higher values target only the sharpest tonal resonances and leave broadband material untouched." },
        ParameterTooltip{ "anti_res_low_freq", "LOW HZ - lower focus boundary for resonance detection (40 to 2000 Hz)." },
        ParameterTooltip{ "anti_res_high_freq", "HIGH HZ - upper focus boundary for resonance detection (1 to 20 kHz)." },
        ParameterTooltip{ "anti_res_attack", "ATTACK - how quickly dynamic notches engage on incoming resonances (1 to 80 ms)." },
        ParameterTooltip{ "anti_res_release", "RELEASE - how quickly notches recover once a resonance decays (20 to 400 ms)." },
        ParameterTooltip{ "anti_res_mode", "MODE - Soft applies smooth transparent attenuation; Hard clamps harsh resonances more aggressively." },
        ParameterTooltip{ "anti_res_delta", "DELTA - auditions only the suppressed resonant frequencies removed from the signal." },
        ParameterTooltip{ "gate_range", "RANGE - maximum attenuation applied when the gate closes (down to -90 dB hard mute). 0 dB leaves the signal untouched." },
        ParameterTooltip{ "gate_hysteresis", "HYSTERESIS - gap in dB between open and close thresholds, preventing chatter on hovering signals." },
        ParameterTooltip{ "gate_attack", "ATTACK - how fast the gate opens when signal exceeds THRESH (0.05 to 100 ms)." },
        ParameterTooltip{ "gate_hold", "HOLD - minimum time the gate stays open after level drops below THRESH (0 to 500 ms)." },
        ParameterTooltip{ "gate_release", "RELEASE - how smoothly the gate closes back down to RANGE (5 to 2000 ms)." },
        ParameterTooltip{ "gate_sc_hpf", "SC HPF - high-pass filter on the detector key signal only, ignoring low rumble or kick bleed (20 to 2000 Hz)." },
        ParameterTooltip{ "gate_sc_lpf", "SC LPF - low-pass filter on the detector key signal only, ignoring cymbal bleed or hiss (500 to 20000 Hz)." },
        ParameterTooltip{ "gate_lookahead", "LOOKAHEAD - delays audio up to 10 ms (with PDC) so the gate opens cleanly ahead of sharp transients." },
        ParameterTooltip{ "gate_mode", "MODE - Gate (hard hysteresis gate), Expander (smooth ~3.5:1 downward expansion), or Duck (attenuates above THRESH)." },
        ParameterTooltip{ "gate_flip", "FLIP - auditions only the gated-out signal removed from the track (dry minus wet)." },
        ParameterTooltip{ "util_trim", "TRIM - clean linear output level adjustment (-48 to +48 dB). Default 0 dB." },
        ParameterTooltip{ "util_pan", "PAN - constant-power stereo pan law (-100% L to +100% R, 0% center unity)." },
        ParameterTooltip{ "util_balance", "BALANCE - attenuates the opposite channel without boosting (-100% L to +100% R)." },
        ParameterTooltip{ "util_invert_l", "INVERT L - flips polarity of the left channel by 180 degrees." },
        ParameterTooltip{ "util_invert_r", "INVERT R - flips polarity of the right channel by 180 degrees." },
        ParameterTooltip{ "util_mono", "MONO - sums left and right channels equally to mono." },
        ParameterTooltip{ "util_swap_lr", "SWAP L/R - exchanges the left and right channels." },
        ParameterTooltip{ "util_ms_mode", "M/S MODE - Normal passthrough, encode L/R into Mid/Side, or decode Mid/Side back to L/R." },
        ParameterTooltip{ "util_dc_block", "DC BLOCK - enables a transparent 5 Hz 1-pole TPT high-pass filter to remove DC offset." },
        ParameterTooltip{ "stereo_low_width", "LOW WIDTH - stereo width for the low band in multiband mode (0% mono, 100% unity, 200% wide)." },
        ParameterTooltip{ "stereo_mid_width", "MID WIDTH - broadband stereo width (single-band) or mid-band width in multiband mode." },
        ParameterTooltip{ "stereo_high_width", "HIGH WIDTH - stereo width for the high band in multiband mode (0% mono, 100% unity, 200% wide)." },
        ParameterTooltip{ "stereo_low_split", "LOW SPLIT - LR4 crossover frequency between low and mid stereo bands (40 to 2000 Hz)." },
        ParameterTooltip{ "stereo_high_split", "HIGH SPLIT - LR4 crossover frequency between mid and high stereo bands (500 to 16000 Hz)." },
        ParameterTooltip{ "stereo_bass_mono", "BASS MONO - collapses Side energy below this LR4 frequency to mono (0 Hz = off, 20..400 Hz)." },
        ParameterTooltip{ "stereo_min_corr", "MIN CORR - automatic stereo correlation safety floor (-1.00 = off; pulls Side in if phase drops below target)." },
        ParameterTooltip{ "stereo_multiband", "MULTIBAND - splits stereo imaging into independent Low, Mid, and High LR4 bands." },
        ParameterTooltip{ "dither_on", "DITHER ON - enables deterministic per-instance TPDF dithering and noise shaping (off = bit-exact bypass)." },
        ParameterTooltip{ "dither_bits", "BIT DEPTH - selects 16-bit (CD) or 24-bit (mastering) quantization grid." },
        ParameterTooltip{ "dither_shaping", "SHAPING - None, flat TPDF, high-pass TPDF, 3-tap Lipshitz, or 5-tap F-Weighted noise shaping." },
        ParameterTooltip{ "dehum_freq", "FREQ - base mains hum fundamental frequency (45 to 65 Hz; 50 Hz EU / 60 Hz US)." },
        ParameterTooltip{ "dehum_harmonics", "HARM - number of harmonic notches placed at multiples of the tracked fundamental (1 to 8)." },
        ParameterTooltip{ "dehum_amount", "AMOUNT - scales the notch bank depth from 0% (bit-exact bypass) to 100% (full max depth)." },
        ParameterTooltip{ "dehum_depth", "DEPTH - maximum notch attenuation cap per harmonic (0 to 30 dB)." },
        ParameterTooltip{ "dehum_q", "Q - notch selectivity (6 to 60; higher Q cuts hum tighter with minimal tonal bleed)." },
        ParameterTooltip{ "dehum_adaptive", "ADAPT - enables Goertzel fine pitch tracking (+/- 2.0 Hz) to follow drifting mains frequency." },
        ParameterTooltip{ "dehum_delta", "DELTA - auditions only the removed mains hum signal (dry minus wet)." },
        ParameterTooltip{ "denoise_reduction", "REDUCE - maximum broadband spectral noise attenuation (0 dB = 0-latency bypass, up to 24 dB)." },
        ParameterTooltip{ "denoise_sensitivity", "SENS - scales the noise floor threshold multiplier (0.25x gentle to 3.0x aggressive)." },
        ParameterTooltip{ "denoise_smooth", "SMOOTH - temporal gain smoothing to reduce musical noise artifacts (0 to 98%)." },
        ParameterTooltip{ "denoise_learn", "LEARN - captures the current audio as a static noise profile (passes signal cleanly while learning)." },
        ParameterTooltip{ "denoise_adaptive", "ADAPT - automatically tracks the quiet spectral floor when no explicit noise profile is learned." },
        ParameterTooltip{ "denoise_delta", "DELTA - auditions only the removed noise signal with exact 1024-sample alignment." },
        ParameterTooltip{ "exciter_freq", "FREQ - LR4 crossover split frequency above which harmonics are generated (1.5 to 10 kHz)." },
        ParameterTooltip{ "exciter_drive", "DRIVE - amount of upper-band harmonic excitation (0% = 0-latency bypass)." },
        ParameterTooltip{ "exciter_harmonics", "EVEN/ODD - blends warm even-order (0%) and crisp odd-order (100%) harmonic saturation." },
        ParameterTooltip{ "exciter_trim", "TRIM - output gain trim for the exciter stage (-12 to +12 dB)." },
        ParameterTooltip{ "exciter_os", "OS - linear-phase oversampling for the exciter (1x, 2x, or 4x) with automatic PDC." },
        ParameterTooltip{ "unmask_amount", "AMOUNT - strength of dynamic spectral unmasking cuts driven by the sidechain (0% = bypass)." },
        ParameterTooltip{ "unmask_max_cut", "MAX CUT - maximum attenuation cap per band (0 to 24 dB)." },
        ParameterTooltip{ "unmask_sensitivity", "SENS - sidechain detector threshold per band (-60 to 0 dB)." },
        ParameterTooltip{ "unmask_attack", "ATTACK - detector attack time in milliseconds (0.5 to 250 ms)." },
        ParameterTooltip{ "unmask_release", "RELEASE - detector release time in milliseconds (5 to 1000 ms)." },
        ParameterTooltip{ "unmask_low_freq", "LOW HZ - lower frequency bound of active unmasking bands (40 to 2000 Hz)." },
        ParameterTooltip{ "unmask_high_freq", "HIGH HZ - upper frequency bound of active unmasking bands (1 to 18 kHz)." },
        ParameterTooltip{ "unmask_sc_source", "SOURCE - chooses External Sidechain bus (Ext SC) or internal Self signal detection." },
        ParameterTooltip{ "unmask_delta", "DELTA - auditions only the carved-out masking energy (dry minus wet)." },
        ParameterTooltip{ "voices_doubler_mix", "DOUBLER - blends ADT micro-pitch vocal doubling voices into the signal." },
        ParameterTooltip{ "voices_doubler_detune", "DETUNE - micro-pitch detune spread in cents across doubler voices (0 to 50 ct)." },
        ParameterTooltip{ "voices_doubler_delay", "DELAY - base ADT delay offset for doubler voices (2 to 35 ms)." },
        ParameterTooltip{ "voices_doubler_voices", "VOICES - selects 2 stereo doubler voices or a fuller 4-voice spread." },
        ParameterTooltip{ "voices_harm_mix", "HARMONY - blends pitch-shifted harmony voices into the output." },
        ParameterTooltip{ "voices_harm_mode", "MODE - Diatonic (follows key/scale), Manual (fixed semitones), or MIDI-driven harmony." },
        ParameterTooltip{ "voices_harm_interval", "INTERVAL - fixed semitone offset (Manual) or mapped scale step (Diatonic), -12 to +12 st." },
        ParameterTooltip{ "voices_harm_spread", "SPREAD - stereo pan width and secondary opposite harmony voice engagement." },
        ParameterTooltip{ "voices_dim_amount", "DIMENS - micro-pitch stereo shimmer with mono-safe LR4 low end." },
        ParameterTooltip{ "voices_dim_air", "AIR - subtle Side high-frequency air lift in the dimension stage (0 to +6 dB)." },
        ParameterTooltip{ "reverb_duck", "DUCK - ducks the wet reverb tail under dry peaks so vocals and lead instruments stay clear (0 to 100%)." },
        ParameterTooltip{ "reverb_duck_thresh", "DUCK THR - dry signal level threshold that triggers wet reverb tail ducking (-48 to 0 dB)." },
        ParameterTooltip{ "autoeq_amount", "AMOUNT - strength of linear-phase spectral matching toward the target curve (0% = 0-latency bypass)." },
        ParameterTooltip{ "autoeq_target", "TARGET - chooses Reference (loaded file, learned capture, or external sidechain) or a noise-color curve (Pink, Brown, White, Blue, Orange, Green, Gray)." },
        ParameterTooltip{ "autoeq_smooth", "SMOOTH - frequency smoothing across the 32 matching bands (0% = surgical 1/3-octave, 100% = broad tonal balance)." },
        ParameterTooltip{ "autoeq_range", "MAX DB - maximum per-band boost/cut cap for matching corrections (1 to 12 dB)." },
        ParameterTooltip{ "autoeq_speed", "SPEED - tracking speed for the spectral analyzer and EQ response (0% = slow mastering average, 100% = fast dynamic tracking)." },
        ParameterTooltip{ "autoeq_tilt", "TILT - shifts the active target curve warmer or brighter around 1 kHz (-6 to +6 dB)." },
        ParameterTooltip{ "autoeq_learn", "LEARN REF - captures the incoming signal (or external sidechain) into the Reference curve while passing audio dry." },
        ParameterTooltip{ "core_master_autoeq_mix", "MODULE MIX - dry/wet blend for MASTER AUTOEQ (0 to 100 percent)." },
    };

    inline juce::String parameterTooltipText (const juce::String& id)
    {
        for (const auto& tooltip : parameterTooltips)
            if (id == tooltip.id)
                return tooltip.text;

        if (id.startsWith ("core_") && id.endsWith ("_mix"))
            return "MODULE MIX - dry/wet blend for this module (0 to 100 percent).";
        if (id.startsWith ("ins_comp"))
            return "INSERT COMP - modular compressor supporting VCA, FET, OPTO, TUBE, BUS, CLEAN, MULTIBAND, and OTT modes.";
        if (id.startsWith ("ins_filter"))
            return "INSERT FILTER - modular state-variable filter (LP / HP / BP) parameter.";
        if (id.startsWith ("ins_eq"))
            return "INSERT EQ - modular 12-band double-precision parametric EQ with per-band Pro-Q dynamic range and threshold.";

        return {};
    }
}
