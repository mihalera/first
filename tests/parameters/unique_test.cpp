// =============================================================================
//  One UNIQUE test per parameter, built against the shipping table.
//
//    tests/parameters/run.sh   (second binary; the first is sweep_test.cpp)
//
//  sweep_test.cpp asks every parameter the same five GENERIC questions. This
//  harness asks each parameter its OWN question instead: a row of expectations
//  hand-pinned from the table in Source/ParameterTable.cpp, one row per
//  parameter, written the way a reviewer would state them -
//
//    - the KIND the host automates (float, bool, choice)
//    - the NAME the host and the panel display
//    - the DEFAULT a fresh instance loads, the exact number the table states
//    - a float's RANGE and STEP, and its KNOB TAPER (the skew centre the table
//      gives percentageRange - the taper is a knob-travel contract, not a sound)
//    - the UNIT LABEL the control carries (dB, %, Hz, us, ct, st, oct, x, ms, Q)
//    - a choice's COUNT, DEFAULT INDEX and the option NAMES the table spells out
//
//  So a change to any ONE parameter - a default nudged, a range widened, a step
//  coarsened, a choice renamed, a knob's taper changed, a unit dropped - fails
//  THAT parameter's test and names it, rather than passing a generic sweep that
//  was never asked about the number.
//
//  Two meta rules keep the table complete, and they are the reason a new
//  parameter cannot slip past it:
//
//    1. every registered parameter has a row - a parameter added without its
//       own unique test fails the harness;
//    2. every row matches a registered parameter - a parameter deleted without
//       its row being removed fails the harness too.
//
//  The rows also pin the table's ORDER: row i must be parameter i, because the
//  groups are called in the order the parameters were declared in and the order
//  is part of what a host's parameter index addresses.
//
//  What is deliberately NOT restated: the five model-list choice names
//  (tape_type, valve_type, pentode_type, triode_type, transistor_type, transformer_type,
//  digital_type, vinyl_type). They are single-sourced in the headers and arrive here through
//  the extracted table; restating them would be the second copy that already
//  drifted once. Their rows pin the count and the default index, and the sweep
//  holds their Off-last convention.
//
//  The table is the plugin's own: no JUCE, no host, no audio - juce_stub.h is
//  the same stand-in the state harness uses, and the layout is cut verbatim out
//  of Source/ by tests/state/extract.py, not copied.
// =============================================================================
#include "juce_stub.h"

// <array> and <atomic> explicitly: the extracted preamble declares the model
// name tables as std::array and the processor stand-in below holds
// std::atomic members, and whether the headers already included here happen to
// pull those in is a property of the TOOLCHAIN, not of this harness - it did on
// the machine this was written on and not on the CI runner, where
// mark_preset_clean.inc failed on an incomplete std::atomic<float>.
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "Graph/ChainModel.h"
namespace mibox
{
inline juce::ValueTree chainStateToTree (const ChainState&) { return juce::ValueTree ("miboxChain"); }
}

#include "extracted_preamble.inc"
#include "expected_parameters.h"

/** The stand-in for the plugin processor: only the members the extracted
    functions touch, declared as the shipping class declares them. */
struct FirstAudioProcessor : public juce::AudioProcessor
{
    FirstAudioProcessor() : parameters ("TAPE_NONLIN", createParameterLayout()) {}

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState parameters;

    juce::ValueTree compareSlots[2];
    std::atomic<int> activeSlot { 0 };
    std::atomic<bool> compareDirty { false };
    std::atomic<int> lastPresetIndex { -1 };
    juce::String currentPresetName;
    juce::String cleanChainSignature;
    std::atomic<bool> presetDirty { false };
    std::vector<std::atomic<float>*> dirtyBadgeParameters;
    std::vector<float> presetParameterSnapshot;

    mibox::ChainState getChainState() const { return {}; }

    void copyToCompareSlot (int slot);
    void updateCompareDirty();

#include "mark_preset_clean.inc"

    void getStateInformation (juce::MemoryBlock& destData);
    void setStateInformation (const void* data, int sizeInBytes);
    void attachChainStateToTree (juce::ValueTree&) const {}
    void restoreChainStateFromTree (const juce::ValueTree&) {}
    void attachAutoEqRefToTree (juce::ValueTree&) const {}
    void restoreAutoEqRefFromTree (const juce::ValueTree&) {}
    void attachMultibandConfigToTree (juce::ValueTree&) const {}
    void restoreMultibandConfigFromTree (const juce::ValueTree&) {}

    struct StubUndoManager
    {
        void clearUndoHistory() noexcept {}
    } undoManager;
    juce::ValueTree lastKnownUiState;
    juce::ValueTree captureFullUndoSnapshot() const { return parameters.copyState().createCopy(); }
};

#include "extracted_members.inc"

namespace
{
int failures = 0;

void check (bool condition, const std::string& what)
{
    if (! condition)
    {
        std::printf ("  FAIL  %s\n", what.c_str());
        ++failures;
    }
}

std::string idOf (const juce::RangedAudioParameter& parameter)
{
    return parameter.getParameterID().id.toStdString();
}

constexpr const char* const* noOptions = nullptr;

// The option lists the table spells out, pinned exactly as written there.
const char* const speedOptions[] = { "7.5 ips", "15 ips", "30 ips" };
const char* const insertFilterModeOptions[] = { "LP", "HP", "BP" };
const char* const insertEqBandTypeOptions[] = { "BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH" };
const char* const riderModeOptions[] = { "RMS", "LUFS", "Peak", "VU" };
const char* const limiterModeOptions[] = { "Transparent", "Punch", "True Peak" };
const char* const clipperCurveOptions[] = { "Tanh", "Cubic", "Arctan", "Quintic" };
const char* const insertCompModeOptions[] = { "VCA", "FET", "OPTO", "TUBE", "BUS", "CLEAN", "MULTIBAND", "OTT" };
const char* const autoEqTargetOptions[] = { "Reference", "Pink", "Brown", "White", "Blue", "Orange", "Green", "Gray" };
const char* const compFetRatioOptions[] = { "4:1", "8:1", "12:1", "20:1", "ALL" };
const char* const compTubeTcOptions[] = { "1 (0.2ms/0.3s)", "2 (0.2ms/0.8s)", "3 (0.4ms/2.0s)", "4 (0.8ms/5.0s)", "5 (Auto Fast)", "6 (Auto Slow)" };
const char* const compBusRatioOptions[] = { "2:1", "4:1", "10:1" };
const char* const compBusAttackOptions[] = { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" };
const char* const compBusReleaseOptions[] = { "0.1 s", "0.3 s", "0.6 s", "1.2 s", "AUTO" };
const char* const antiResModeOptions[] = { "Soft", "Hard" };
const char* const gateModeOptions[] = { "Gate", "Expander", "Duck" };
const char* const utilMsModeOptions[] = { "Normal", "L/R -> M/S", "M/S -> L/R" };
const char* const ditherBitsOptions[] = { "16-bit", "24-bit" };
const char* const ditherShapingOptions[] = { "None", "TPDF", "HP-TPDF", "Lipshitz", "F-Weighted" };
const char* const oversamplingOptions[] = { "Off", "2x", "4x", "8x" };
const char* const tracksOptions[] = { "2", "2+3", "3" };
const char* const transportOptions[] = { "Stop", "Play", "Start" };
const char* const tonicOptions[] = { "C", "C#", "D", "D#", "E", "F",
                                     "F#", "G", "G#", "A", "A#", "B" };
const char* const modeOptions[] = { "Chromatic", "Major", "Minor", "Dorian",
                                    "Pentatonic Major", "Pentatonic Minor" };
// The language list's second entry is written with the SAME hex-escape literal
// the table uses, so the harness's compiler builds the pinned expectation and
// the extracted table identically - whatever it does with the escapes, it does
// it to both.
const char* const languageOptions[] = { "English",
                                        "\xd0\xa3\xd0\xba\xd1\x80\xd0\xb0\xd1\x97\xd0\xbd"
                                        "\xd1\x81\xd1\x8c\xd0\xba\xd0\xb0" };
const char* const padOptions[] = { "0 dB", "-10 dB", "-20 dB", "-30 dB" };
const char* const delayTypeOptions[] = { "Tape", "BBD", "Modern" };
const char* const vinylSpeedOptions[] = { "33 RPM", "45 RPM", "78 RPM" };
const char* const generationOptions[] = { "Lacquer", "Direct", "Printed" };
const char* const turntableOptions[] = { "Belt", "Direct", "Idler" };
const char* const cartridgeOptions[] = { "MM", "MC", "DJ" };
const char* const exciterOsOptions[] = { "1x", "2x", "4x" };
const char* const unmaskScOptions[] = { "Ext SC", "Self" };
const char* const doublerVoicesOptions[] = { "2 Voices", "4 Voices" };
const char* const harmModeOptions[] = { "Diatonic", "Manual", "MIDI" };

/** One parameter's unique expectations, in the order the table builds them.

    `def` is the value the table STATES: the number in the layout call. The
    parameter stores it snapped to its own grid, so the check compares the
    stored default against the same snap of the stated number - the identical
    arithmetic the parameter's own constructor runs - rather than pretending
    every stated number is already a legal grid value.
*/
struct Expect
{
    const char* id;
    char kind;              // 'F' float, 'B' bool, 'C' choice
    const char* name;       // the display name the host and the panel read
    float def;              // the default as the table states it
    float start;            // floats: the range as stated
    float end;
    float step;
    float taper;            // floats: the knob taper's centre; 0 when none
    const char* unit;       // the attribute label; "" when there is none
    int options;            // choices: how many entries
    const char* const* list; // exact names when the table spells them; nullptr for a model list
};

// -- addMonitorControls: the panel-wide monitors ---------------------------------
constexpr Expect uniqueExpectations[] =
{
    { "input", 'F', "Input", 0.0f, -32.0f, 32.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "output", 'F', "Output", 0.0f, -32.0f, 32.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "bypass", 'B', "Bypass", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "delta", 'B', "Delta Listen", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "polarity", 'B', "Polarity Invert", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },

    // -- addSubFundAndWidthControls --------------------------------------------
    { "subfund", 'F', "Sub-Fundamental", 0.0f, 0.0f, 1.0f, 0.001f, 0.0f, "%", 0, noOptions },
    { "stereo_width", 'F', "Stereo Width", 0.5f, 0.0f, 1.0f, 0.001f, 0.0f, "%", 0, noOptions },
    { "anti_phase_guard", 'B', "Anti-Phase Guard", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },

    // -- addDeckControls: the deck itself ---------------------------------------
    { "tape_type", 'C', "Tape Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 12, noOptions },
    { "speed", 'C', "Speed", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, speedOptions },
    { "drive", 'F', "Drive", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "bias", 'F', "Bias", 0.42f, 0.0f, 1.0f, 0.001f, 0.40f, "%", 0, noOptions },
    { "oversampling", 'C', "Oversampling", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 4,
      oversamplingOptions },
    { "tone", 'F', "Brightness", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "wow", 'F', "Wow", 0.0f, 0.0f, 1.0f, 0.001f, 0.35f, "%", 0, noOptions },
    { "flutter", 'F', "Flutter", 0.0f, 0.0f, 1.0f, 0.001f, 0.35f, "%", 0, noOptions },
    { "mix", 'F', "Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "tracks", 'C', "Modeled Tracks", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, tracksOptions },
    { "character", 'F', "Tone", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },

    // -- addTapeDelayControls: the second playback head -------------------------
    { "delay_time", 'F', "Delay", 0.0f, 0.0f, 1000.0f, 0.1f, 0.0f, "ms", 0, noOptions },
    { "delay_feedback", 'F', "Delay Level", 0.0f, 0.0f, 1.0f, 0.001f, 0.40f, "%", 0, noOptions },
    { "delay_pingpong", 'F', "Ping-Pong", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "delay_tone", 'F', "Delay Tone", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "delay_lowcut", 'F', "Delay Low Cut", 80.0f, 20.0f, 1000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "delay_damp", 'F', "Delay Damping", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },

    // -- addOffsetAndNoiseControls ----------------------------------------------
    { "st_offset", 'F', "ST Offset", 0.0f, -500.0f, 500.0f, 1.0f, 0.0f, "us", 0, noOptions },
    { "noise", 'F', "Noise Mix", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "noise_lvl", 'F', "Noise Level", 1.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },

    // -- addTransportControls ---------------------------------------------------
    { "transport", 'C', "Transport", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, transportOptions },
    { "spindown", 'B', "Spindown", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "ui_sounds", 'B', "UI Sounds", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "osc_on", 'B', "OSC", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },

    // -- addTuningControls ------------------------------------------------------
    { "tuning_tonic", 'C', "Tonic", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 12, tonicOptions },
    { "tuning_mode", 'C', "Mode", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, modeOptions },
    { "autotune_amount", 'F', "Auto Tune Amount", 0.0f, 0.0f, 1.0f, 0.001f, 0.0f, "", 0,
      noOptions },
    { "autotune_speed", 'F', "Auto Tune Speed", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0,
      noOptions },
    { "autotune_tolerance", 'F', "Auto Tune Tolerance", 10.0f, 0.0f, 50.0f, 0.5f, 0.0f, "ct", 0,
      noOptions },
    { "autotune_gate", 'F', "Auto Tune Gate", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "autotune_range", 'F', "Auto Tune Range", 1.0f, 1.0f, 12.0f, 1.0f, 0.0f, "st", 0, noOptions },
    { "autotune_octave", 'F', "Auto Tune Octave", 0.0f, -1.0f, 1.0f, 1.0f, 0.0f, "oct", 0,
      noOptions },

    // -- addLanguageControl -----------------------------------------------------
    { "language", 'C', "Language", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 2, languageOptions },

    // -- addSaturationMixControls: eight dedicated modular saturation stages ----
    { "sat_valve_drive", 'F', "Valve Drive", 0.35f, 0.0f, 1.0f, 0.001f, 0.35f, "%", 0, noOptions },
    { "sat_valve_bias", 'F', "Valve Bias", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_valve_tone", 'F', "Valve Tone", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_pentode_drive", 'F', "Pentode Drive", 0.35f, 0.0f, 1.0f, 0.001f, 0.35f, "%", 0, noOptions },
    { "sat_pentode_bias", 'F', "Pentode Bias", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_pentode_tone", 'F', "Pentode Tone", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_triode_drive", 'F', "Triode Drive", 0.35f, 0.0f, 1.0f, 0.001f, 0.35f, "%", 0, noOptions },
    { "sat_triode_bias", 'F', "Triode Bias", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_triode_tone", 'F', "Triode Tone", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_transistor_drive", 'F', "Transistor Drive", 0.35f, 0.0f, 1.0f, 0.001f, 0.35f, "%", 0, noOptions },
    { "sat_transistor_bias", 'F', "Transistor Bias", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_transistor_tone", 'F', "Transistor Tone", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_transformer_drive", 'F', "Transformer Drive", 0.35f, 0.0f, 1.0f, 0.001f, 0.35f, "%", 0, noOptions },
    { "sat_transformer_bias", 'F', "Transformer Bias", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_transformer_tone", 'F', "Transformer Tone", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_fold_drive", 'F', "Fold Drive", 0.35f, 0.0f, 1.0f, 0.001f, 0.35f, "%", 0, noOptions },
    { "sat_fold_bias", 'F', "Fold Bias", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_fold_tone", 'F', "Fold Tone", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_glass_drive", 'F', "Glass Drive", 0.35f, 0.0f, 1.0f, 0.001f, 0.35f, "%", 0, noOptions },
    { "sat_glass_bias", 'F', "Glass Bias", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_glass_tone", 'F', "Glass Tone", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_digital_drive", 'F', "Digital Drive", 0.35f, 0.0f, 1.0f, 0.001f, 0.35f, "%", 0, noOptions },
    { "sat_digital_bias", 'F', "Digital Bias", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "sat_digital_tone", 'F', "Digital Tone", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },

    // -- addAmpVoicingControls --------------------------------------------------
    { "sag", 'F', "Sag", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "presence", 'F', "Presence", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "cabinet", 'F', "Cabinet", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "amp_bias", 'F', "Amp Bias", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },

    // -- addPreampControl -------------------------------------------------------
    { "preamp", 'F', "Preamp", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },

    // -- addDiBoxControls -------------------------------------------------------
    { "di", 'F', "DI", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "di_load", 'F', "DI Load", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "di_transformer", 'F', "DI XFMR", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "di_pad", 'C', "DI Pad", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 4, padOptions },

    // -- addMediaWearControls: FLUX, WEAR, MECHANICS ----------------------------
    { "flux", 'F', "Flux", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "wear", 'F', "Wear", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "mechanics", 'F', "Mechanics", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },

    // -- addReverbControls: the room --------------------------------------------
    { "reverb", 'F', "Reverb", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "reverb_size", 'F', "Reverb Size", 0.40f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "reverb_predelay", 'F', "Reverb Pre-Delay", 20.0f, 0.0f, 100.0f, 0.1f, 0.0f, "ms", 0,
      noOptions },
    { "reverb_damp", 'F', "Reverb Damping", 0.45f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "reverb_width", 'F', "Reverb Width", 1.0f, 0.0f, 2.0f, 0.001f, 0.0f, "x", 0, noOptions },
    { "reverb_lowcut", 'F', "Reverb Low Cut", 120.0f, 20.0f, 1000.0f, 1.0f, 0.0f, "Hz", 0,
      noOptions },
    { "reverb_duck", 'F', "Reverb Duck", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "reverb_duck_thresh", 'F', "Reverb Duck Threshold", -24.0f, -48.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },

    // -- addColourControls ------------------------------------------------------
    { "delay_type", 'C', "Delay Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, delayTypeOptions },
    { "distortion", 'F', "Distortion", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "modern_mode", 'B', "Modern", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "lofi_mode", 'B', "Lo-Fi", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },

    // -- addVinylControls: the record-playing end -------------------------------
    { "vinyl", 'F', "Vinyl", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "vinyl_crackle", 'F', "Crackle", 0.5f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "vinyl_rumble", 'F', "Rumble", 0.35f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "vinyl_speed", 'C', "Vinyl Speed", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, vinylSpeedOptions },
    { "vinyl_dust", 'F', "Dust", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "vinyl_scratch", 'F', "Scratch", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "vinyl_warp", 'F', "Warp", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "vinyl_electrical", 'F', "Electrical", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "vinyl_clicks", 'F', "Clicks", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "vinyl_generation", 'C', "Generation", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3,
      generationOptions },
    { "vinyl_turntable", 'C', "Turntable", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3,
      turntableOptions },
    { "vinyl_cartridge", 'C', "Cartridge", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3,
      cartridgeOptions },

    // -- addTypeSwitchControls: the five model lists ----------------------------
    { "valve_type", 'C', "Valve Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, noOptions },
    { "pentode_type", 'C', "Pentode Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 4, noOptions },
    { "triode_type", 'C', "Triode Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 4, noOptions },
    { "transistor_type", 'C', "Transistor Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 4, noOptions },
    { "transformer_type", 'C', "Transformer Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 5, noOptions },
    { "digital_type", 'C', "Digital Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 5, noOptions },
    { "vinyl_type", 'C', "Vinyl Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, noOptions },

    // -- addDelaySyncControls ---------------------------------------------------
    { "delay_sync", 'B', "Delay Sync", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },

    // -- addTransientControls ---------------------------------------------------
    { "transient_attack", 'F', "Transient Attack", 0.0f, -1.0f, 1.0f, 0.001f, 0.0f, "", 0,
      noOptions },
    { "transient_sustain", 'F', "Transient Sustain", 0.0f, -1.0f, 1.0f, 0.001f, 0.0f, "", 0,
      noOptions },
    { "transient_mix", 'F', "Transient Mix", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "transient_attack_time", 'F', "Transient Attack Time", 2.0f, 0.1f, 100.0f, 0.1f, 2.0f, "ms", 0, noOptions },
    { "transient_release_time", 'F', "Transient Release Time", 120.0f, 5.0f, 500.0f, 1.0f, 120.0f, "ms", 0, noOptions },

    // -- addModelMixControls ----------------------------------------------------
    { "neural_mix", 'F', "Neural Mix", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "ir_mix", 'F', "IR Mix", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },

    // -- addEffectsRackControls: one control per stage --------------------------
    { "fx_wah", 'F', "Wah", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_bitcrusher", 'F', "Bitcrusher", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_rate_crusher", 'F', "Rate Crusher", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_ring_mod", 'F', "Ring Mod", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_octaver", 'F', "Octaver", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_pitch", 'F', "Pitch Shift", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_comb", 'F', "Comb", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_formant", 'F', "Formant", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_de_harsh", 'F', "De-Harsh", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_de_box", 'F', "De-Box", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_mouth_declick", 'F', "Mouth De-Click", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_anti_spike", 'F', "Anti-Spike", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_de_esser", 'F', "De-Esser", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_chorus", 'F', "Chorus", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_flanger", 'F', "Flanger", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_phaser", 'F', "Phaser", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_tremolo", 'F', "Tremolo", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_vibrato", 'F', "Vibrato", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_rotary", 'F', "Rotary", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_vocoder", 'F', "Vocoder", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_granular", 'F', "Granular", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_spectral", 'F', "Spectral Blur", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "spectral_tilt", 'F', "Spectral Tilt", 0.0f, -100.0f, 100.0f, 1.0f, 0.0f, "%", 0, noOptions },
    { "spectral_lowcut", 'F', "Spectral Low Cut", 80.0f, 20.0f, 1000.0f, 1.0f, 160.0f, "Hz", 0, noOptions },
    { "spectral_highcut", 'F', "Spectral High Cut", 16000.0f, 1000.0f, 20000.0f, 10.0f, 5000.0f, "Hz", 0, noOptions },
    { "spectral_width", 'F', "Spectral Width", 0.75f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "spectral_freeze", 'B', "Spectral Freeze", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "fx_stutter", 'F', "Stutter", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "fx_speed", 'F', "Speed", 0.5f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    // -- addRiderControls -------------------------------------------------------
    { "rider_gain", 'F', "Rider Gain", 0.0f, -24.0f, 24.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "rider_target", 'F', "Rider Target", -18.0f, -48.0f, 0.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "rider_speed", 'F', "Rider Speed", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "rider_range", 'F', "Rider Range", 12.0f, 0.0f, 24.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "rider_auto", 'B', "Rider Auto", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "rider_mode", 'C', "Rider Mode", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 4, riderModeOptions },
    // -- addLimiterControls --------------------------------------------------
    { "limiter_gain", 'F', "Limiter Gain", 0.0f, 0.0f, 24.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "limiter_ceiling", 'F', "Limiter Ceiling", -0.3f, -12.0f, 0.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "limiter_release", 'F', "Limiter Release", 80.0f, 10.0f, 500.0f, 1.0f, 0.0f, "ms", 0, noOptions },
    { "limiter_lookahead", 'F', "Limiter Lookahead", 1.5f, 0.0f, 5.0f, 0.1f, 0.0f, "ms", 0, noOptions },
    { "limiter_mode", 'C', "Limiter Mode", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, limiterModeOptions },
    // -- addClipperControls --------------------------------------------------
    { "clipper_drive", 'F', "Clipper Drive", 0.0f, 0.0f, 24.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "clipper_ceiling", 'F', "Clipper Ceiling", 0.0f, -18.0f, 0.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "clipper_knee", 'F', "Clipper Softness", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "clipper_out", 'F', "Clipper Output", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "clipper_soft_mode", 'B', "Clipper Soft Mode", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "clipper_curve", 'C', "Clipper Curve", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 4, clipperCurveOptions },
    // -- addAntiResonantControls -----------------------------------------------
    { "anti_res_depth", 'F', "Anti-Res Depth", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "anti_res_sharpness", 'F', "Anti-Res Sharpness", 0.55f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "anti_res_selectivity", 'F', "Anti-Res Selectivity", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "anti_res_low_freq", 'F', "Anti-Res Low Freq", 200.0f, 40.0f, 2000.0f, 1.0f, 300.0f, "Hz", 0, noOptions },
    { "anti_res_high_freq", 'F', "Anti-Res High Freq", 12000.0f, 1000.0f, 20000.0f, 1.0f, 5000.0f, "Hz", 0, noOptions },
    { "anti_res_attack", 'F', "Anti-Res Attack", 12.0f, 1.0f, 80.0f, 0.5f, 0.0f, "ms", 0, noOptions },
    { "anti_res_release", 'F', "Anti-Res Release", 120.0f, 20.0f, 400.0f, 1.0f, 0.0f, "ms", 0, noOptions },
    { "anti_res_mode", 'C', "Anti-Res Mode", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 2, antiResModeOptions },
    { "anti_res_delta", 'B', "Anti-Res Delta", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    // -- addGateControls -------------------------------------------------------
    { "gate_threshold", 'F', "Gate Threshold", -80.0f, -80.0f, 0.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "gate_range", 'F', "Gate Range", -60.0f, -90.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "gate_hysteresis", 'F', "Gate Hysteresis", 4.0f, 0.0f, 24.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "gate_attack", 'F', "Gate Attack", 0.5f, 0.05f, 100.0f, 0.05f, 5.0f, "ms", 0, noOptions },
    { "gate_hold", 'F', "Gate Hold", 20.0f, 0.0f, 500.0f, 1.0f, 50.0f, "ms", 0, noOptions },
    { "gate_release", 'F', "Gate Release", 80.0f, 5.0f, 2000.0f, 1.0f, 150.0f, "ms", 0, noOptions },
    { "gate_sc_hpf", 'F', "Gate SC HPF", 20.0f, 20.0f, 2000.0f, 1.0f, 200.0f, "Hz", 0, noOptions },
    { "gate_sc_lpf", 'F', "Gate SC LPF", 20000.0f, 500.0f, 20000.0f, 1.0f, 4000.0f, "Hz", 0, noOptions },
    { "gate_lookahead", 'F', "Gate Lookahead", 0.0f, 0.0f, 10.0f, 0.1f, 0.0f, "ms", 0, noOptions },
    { "gate_mode", 'C', "Gate Mode", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, gateModeOptions },
    { "gate_flip", 'B', "Gate Flip", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    // -- addUtilityControls --------------------------------------------------
    { "util_trim", 'F', "Utility Trim", 0.0f, -48.0f, 48.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "util_pan", 'F', "Utility Pan", 0.0f, -100.0f, 100.0f, 0.5f, 0.0f, "%", 0, noOptions },
    { "util_balance", 'F', "Utility Balance", 0.0f, -100.0f, 100.0f, 0.5f, 0.0f, "%", 0, noOptions },
    { "util_invert_l", 'B', "Utility Invert L", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "util_invert_r", 'B', "Utility Invert R", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "util_mono", 'B', "Utility Mono", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "util_swap_lr", 'B', "Utility Swap L/R", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "util_ms_mode", 'C', "Utility M/S Mode", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, utilMsModeOptions },
    { "util_dc_block", 'B', "Utility DC Block", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    // -- addStereoControlControls --------------------------------------------
    { "stereo_low_width", 'F', "Stereo Low Width", 100.0f, 0.0f, 200.0f, 0.5f, 0.0f, "%", 0, noOptions },
    { "stereo_mid_width", 'F', "Stereo Mid Width", 100.0f, 0.0f, 200.0f, 0.5f, 0.0f, "%", 0, noOptions },
    { "stereo_high_width", 'F', "Stereo High Width", 100.0f, 0.0f, 200.0f, 0.5f, 0.0f, "%", 0, noOptions },
    { "stereo_low_split", 'F', "Stereo Low Split", 250.0f, 40.0f, 2000.0f, 1.0f, 250.0f, "Hz", 0, noOptions },
    { "stereo_high_split", 'F', "Stereo High Split", 3500.0f, 500.0f, 16000.0f, 1.0f, 3500.0f, "Hz", 0, noOptions },
    { "stereo_bass_mono", 'F', "Stereo Bass Mono", 0.0f, 0.0f, 400.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "stereo_min_corr", 'F', "Stereo Min Corr", -1.0f, -1.0f, 1.0f, 0.01f, 0.0f, "", 0, noOptions },
    { "stereo_multiband", 'B', "Stereo Multiband", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    // -- addDitherControls ---------------------------------------------------
    { "dither_on", 'B', "Dither On", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "dither_bits", 'C', "Dither Bit Depth", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 2, ditherBitsOptions },
    { "dither_shaping", 'C', "Dither Shaping", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 5, ditherShapingOptions },
    // -- addDeHumControls ----------------------------------------------------
    { "dehum_freq", 'F', "De-Hum Frequency", 50.0f, 45.0f, 65.0f, 0.1f, 0.0f, "Hz", 0, noOptions },
    { "dehum_harmonics", 'F', "De-Hum Harmonics", 6.0f, 1.0f, 8.0f, 1.0f, 0.0f, "", 0, noOptions },
    { "dehum_amount", 'F', "De-Hum Amount", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "dehum_depth", 'F', "De-Hum Max Depth", 24.0f, 0.0f, 30.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "dehum_q", 'F', "De-Hum Q", 28.0f, 6.0f, 60.0f, 0.5f, 0.0f, "Q", 0, noOptions },
    { "dehum_adaptive", 'B', "De-Hum Adaptive Tracking", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "dehum_delta", 'B', "De-Hum Delta", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    // -- addDenoiseControls --------------------------------------------------
    { "denoise_reduction", 'F', "Denoise Reduction", 0.0f, 0.0f, 24.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "denoise_sensitivity", 'F', "Denoise Sensitivity", 1.0f, 0.25f, 3.0f, 0.01f, 0.0f, "x", 0, noOptions },
    { "denoise_smooth", 'F', "Denoise Smoothing", 85.0f, 0.0f, 98.0f, 0.5f, 0.0f, "%", 0, noOptions },
    { "denoise_learn", 'B', "Denoise Learn Noise", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "denoise_adaptive", 'B', "Denoise Adaptive Floor", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "denoise_delta", 'B', "Denoise Delta", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    // -- addExciterControls --------------------------------------------------
    { "exciter_freq", 'F', "Exciter Freq", 3500.0f, 1500.0f, 10000.0f, 10.0f, 3500.0f, "Hz", 0, noOptions },
    { "exciter_drive", 'F', "Exciter Drive", 0.0f, 0.0f, 1.0f, 0.001f, 0.45f, "%", 0, noOptions },
    { "exciter_harmonics", 'F', "Exciter Harmonics", 0.50f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "exciter_trim", 'F', "Exciter Output Trim", 0.0f, -12.0f, 12.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "exciter_os", 'C', "Exciter Oversampling", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, exciterOsOptions },
    // -- addUnmaskControls ---------------------------------------------------
    { "unmask_amount", 'F', "Unmask Amount", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "unmask_max_cut", 'F', "Unmask Max Cut", 12.0f, 0.0f, 24.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "unmask_sensitivity", 'F', "Unmask Sensitivity", -24.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "unmask_attack", 'F', "Unmask Attack", 5.0f, 0.5f, 250.0f, 0.5f, 15.0f, "ms", 0, noOptions },
    { "unmask_release", 'F', "Unmask Release", 120.0f, 5.0f, 1000.0f, 1.0f, 120.0f, "ms", 0, noOptions },
    { "unmask_low_freq", 'F', "Unmask Low Freq", 80.0f, 40.0f, 2000.0f, 1.0f, 250.0f, "Hz", 0, noOptions },
    { "unmask_high_freq", 'F', "Unmask High Freq", 12000.0f, 1000.0f, 18000.0f, 1.0f, 5000.0f, "Hz", 0, noOptions },
    { "unmask_sc_source", 'C', "Unmask Sidechain", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 2, unmaskScOptions },
    { "unmask_delta", 'B', "Unmask Delta", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    // -- addVocalVoicesControls ----------------------------------------------
    { "voices_doubler_mix", 'F', "Voices Doubler", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "voices_doubler_detune", 'F', "Doubler Detune", 11.0f, 0.0f, 50.0f, 0.5f, 0.0f, "ct", 0, noOptions },
    { "voices_doubler_delay", 'F', "Doubler Delay", 15.0f, 2.0f, 35.0f, 0.5f, 0.0f, "ms", 0, noOptions },
    { "voices_doubler_voices", 'C', "Doubler Voices", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 2, doublerVoicesOptions },
    { "voices_harm_mix", 'F', "Voices Harmony", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "voices_harm_mode", 'C', "Harmony Mode", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, harmModeOptions },
    { "voices_harm_interval", 'F', "Harmony Interval", 4.0f, -12.0f, 12.0f, 1.0f, 0.0f, "st", 0, noOptions },
    { "voices_harm_spread", 'F', "Harmony Spread", 0.65f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "voices_dim_amount", 'F', "Voices Dimension", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "voices_dim_air", 'F', "Dimension Air", 2.0f, 0.0f, 6.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    // -- addMasterAutoEqControls -----------------------------------------------
    { "autoeq_amount", 'F', "AutoEQ Amount", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "autoeq_target", 'C', "AutoEQ Target", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 8, autoEqTargetOptions },
    { "autoeq_smooth", 'F', "AutoEQ Smooth", 0.45f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "autoeq_range", 'F', "AutoEQ Max Range", 6.0f, 1.0f, 12.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "autoeq_speed", 'F', "AutoEQ Speed", 0.35f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "autoeq_tilt", 'F', "AutoEQ Tilt", 0.0f, -6.0f, 6.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "autoeq_learn", 'B', "AutoEQ Learn Ref", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    // -- addCoreMixControls ----------------------------------------------------
    { "core_tape_mix", 'F', "Core Tape Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_delay_mix", 'F', "Core Delay Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_dynamics_mix", 'F', "Core Dynamics Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_autotune_mix", 'F', "Core Autotune Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_space_mix", 'F', "Core Space Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_vinyl_mix", 'F', "Core Vinyl Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_preamp_mix", 'F', "Core Preamp Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_di_box_mix", 'F', "Core DI Box Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_valve_mix", 'F', "Core Valve Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_pentode_mix", 'F', "Core Pentode Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_triode_mix", 'F', "Core Triode Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_transistor_mix", 'F', "Core Transistor Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_transformer_mix", 'F', "Core Transformer Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_fold_mix", 'F', "Core Fold Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_glass_mix", 'F', "Core Glass Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_digital_mix", 'F', "Core Digital Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_amp_cab_mix", 'F', "Core Amp / Neural Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_chorus_mix", 'F', "Core Chorus Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_flanger_mix", 'F', "Core Flanger Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_phaser_mix", 'F', "Core Phaser Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_tremolo_mix", 'F', "Core Tremolo Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_vibrato_mix", 'F', "Core Vibrato Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_rotary_mix", 'F', "Core Rotary Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_wah_mix", 'F', "Core Wah Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_comb_mix", 'F', "Core Comb Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_formant_mix", 'F', "Core Formant Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_spectral_mix", 'F', "Core Spectral Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_crusher_mix", 'F', "Core Crusher Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_ring_mod_mix", 'F', "Core Ring Mod Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_pitch_mix", 'F', "Core Pitch Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_vocoder_mix", 'F', "Core Vocoder Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_granular_mix", 'F', "Core Granular Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_rider_mix", 'F', "Core Rider Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_cleanup_mix", 'F', "Core Cleanup Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_limiter_mix", 'F', "Core Limiter Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_clipper_mix", 'F', "Core Clipper Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_subfund_mix", 'F', "Core Subfund Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_anti_resonant_mix", 'F', "Core Anti-Resonant Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_gate_mix", 'F', "Core Gate Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_utility_mix", 'F', "Core Utility Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_stereo_control_mix", 'F', "Core Stereo Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_exciter_mix", 'F', "Core Exciter Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_unmask_mix", 'F', "Core Unmask Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_vocal_voices_mix", 'F', "Core Voices Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_master_autoeq_mix", 'F', "Core AutoEQ Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_tape_autogain", 'B', "Core Tape Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_delay_autogain", 'B', "Core Delay Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_dynamics_autogain", 'B', "Core Dynamics Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_autotune_autogain", 'B', "Core Autotune Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_space_autogain", 'B', "Core Space Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_vinyl_autogain", 'B', "Core Vinyl Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_preamp_autogain", 'B', "Core Preamp Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_di_box_autogain", 'B', "Core DI Box Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_sat_valve_autogain", 'B', "Core Valve Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_sat_pentode_autogain", 'B', "Core Pentode Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_sat_triode_autogain", 'B', "Core Triode Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_sat_transistor_autogain", 'B', "Core Transistor Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_sat_transformer_autogain", 'B', "Core Transformer Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_sat_fold_autogain", 'B', "Core Fold Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_sat_glass_autogain", 'B', "Core Glass Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_sat_digital_autogain", 'B', "Core Digital Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_amp_cab_autogain", 'B', "Core Amp / Neural Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_chorus_autogain", 'B', "Core Chorus Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_flanger_autogain", 'B', "Core Flanger Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_phaser_autogain", 'B', "Core Phaser Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_tremolo_autogain", 'B', "Core Tremolo Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_vibrato_autogain", 'B', "Core Vibrato Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_rotary_autogain", 'B', "Core Rotary Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_wah_autogain", 'B', "Core Wah Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_comb_autogain", 'B', "Core Comb Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_formant_autogain", 'B', "Core Formant Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_spectral_autogain", 'B', "Core Spectral Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_crusher_autogain", 'B', "Core Crusher Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_ring_mod_autogain", 'B', "Core Ring Mod Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_pitch_autogain", 'B', "Core Pitch Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_vocoder_autogain", 'B', "Core Vocoder Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_fx_granular_autogain", 'B', "Core Granular Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_rider_autogain", 'B', "Core Rider Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_cleanup_autogain", 'B', "Core Cleanup Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_limiter_autogain", 'B', "Core Limiter Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_clipper_autogain", 'B', "Core Clipper Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_subfund_autogain", 'B', "Core Subfund Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_anti_resonant_autogain", 'B', "Core Anti-Resonant Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_gate_autogain", 'B', "Core Gate Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_utility_autogain", 'B', "Core Utility Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_stereo_control_autogain", 'B', "Core Stereo Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_exciter_autogain", 'B', "Core Exciter Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_unmask_autogain", 'B', "Core Unmask Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_vocal_voices_autogain", 'B', "Core Voices Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_master_autoeq_autogain", 'B', "Core AutoEQ Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "core_tape_st_link", 'F', "Core Tape ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_delay_st_link", 'F', "Core Delay ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_dynamics_st_link", 'F', "Core Dynamics ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_autotune_st_link", 'F', "Core Autotune ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_space_st_link", 'F', "Core Space ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_vinyl_st_link", 'F', "Core Vinyl ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_preamp_st_link", 'F', "Core Preamp ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_di_box_st_link", 'F', "Core DI Box ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_valve_st_link", 'F', "Core Valve ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_pentode_st_link", 'F', "Core Pentode ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_triode_st_link", 'F', "Core Triode ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_transistor_st_link", 'F', "Core Transistor ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_transformer_st_link", 'F', "Core Transformer ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_fold_st_link", 'F', "Core Fold ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_glass_st_link", 'F', "Core Glass ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_sat_digital_st_link", 'F', "Core Digital ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_amp_cab_st_link", 'F', "Core Amp / Neural ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_chorus_st_link", 'F', "Core Chorus ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_flanger_st_link", 'F', "Core Flanger ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_phaser_st_link", 'F', "Core Phaser ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_tremolo_st_link", 'F', "Core Tremolo ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_vibrato_st_link", 'F', "Core Vibrato ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_rotary_st_link", 'F', "Core Rotary ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_wah_st_link", 'F', "Core Wah ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_comb_st_link", 'F', "Core Comb ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_formant_st_link", 'F', "Core Formant ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_spectral_st_link", 'F', "Core Spectral ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_crusher_st_link", 'F', "Core Crusher ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_ring_mod_st_link", 'F', "Core Ring Mod ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_pitch_st_link", 'F', "Core Pitch ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_vocoder_st_link", 'F', "Core Vocoder ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_fx_granular_st_link", 'F', "Core Granular ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_rider_st_link", 'F', "Core Rider ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_cleanup_st_link", 'F', "Core Cleanup ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_limiter_st_link", 'F', "Core Limiter ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_clipper_st_link", 'F', "Core Clipper ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_subfund_st_link", 'F', "Core Subfund ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_anti_resonant_st_link", 'F', "Core Anti-Resonant ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_gate_st_link", 'F', "Core Gate ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_utility_st_link", 'F', "Core Utility ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_stereo_control_st_link", 'F', "Core Stereo ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_exciter_st_link", 'F', "Core Exciter ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_unmask_st_link", 'F', "Core Unmask ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_vocal_voices_st_link", 'F', "Core Voices ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "core_master_autoeq_st_link", 'F', "Core AutoEQ ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    // -- addInsertEffectControls -----------------------------------------------
    { "ins_comp1_thresh", 'F', "Insert Comp 1 Thresh", 0.0f, -60.0f, 0.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp1_ratio", 'F', "Insert Comp 1 Ratio", 2.0f, 1.0f, 20.0f, 0.1f, 0.0f, ":1", 0, noOptions },
    { "ins_comp1_attack", 'F', "Insert Comp 1 Attack", 10.0f, 0.1f, 100.0f, 0.1f, 0.0f, "ms", 0, noOptions },
    { "ins_comp1_release", 'F', "Insert Comp 1 Release", 120.0f, 10.0f, 1000.0f, 1.0f, 0.0f, "ms", 0, noOptions },
    { "ins_comp1_makeup", 'F', "Insert Comp 1 Makeup", 0.0f, -12.0f, 24.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp1_upward", 'F', "Insert Comp 1 Upward", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "ins_comp1_mode", 'C', "Insert Comp 1 Mode", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 8, insertCompModeOptions },
    { "ins_comp1_mix", 'F', "Insert Comp 1 Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_comp1_autogain", 'B', "Insert Comp 1 Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "ins_comp1_st_link", 'F', "Insert Comp 1 ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_comp1_knee", 'F', "Insert Comp 1 Knee", 3.0f, 0.0f, 24.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_comp1_sc_hpf", 'F', "Insert Comp 1 SC HPF", 0.0f, 0.0f, 400.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_comp1_lookahead", 'F', "Insert Comp 1 Lookahead", 0.0f, 0.0f, 5.0f, 0.1f, 0.0f, "ms", 0, noOptions },
    { "ins_comp1_input", 'F', "Insert Comp 1 Input", 0.0f, -12.0f, 24.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp1_peak_red", 'F', "Insert Comp 1 Peak Red", 0.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_comp1_emphasis", 'F', "Insert Comp 1 Emphasis", 0.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_comp1_opto_limit", 'B', "Insert Comp 1 Opto Limit", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "ins_comp1_fet_ratio", 'C', "Insert Comp 1 FET Ratio", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 5, compFetRatioOptions },
    { "ins_comp1_tube_tc", 'C', "Insert Comp 1 Tube TC", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, compTubeTcOptions },
    { "ins_comp1_bus_ratio", 'C', "Insert Comp 1 Bus Ratio", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, compBusRatioOptions },
    { "ins_comp1_bus_attack", 'C', "Insert Comp 1 Bus Attack", 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, compBusAttackOptions },
    { "ins_comp1_bus_release", 'C', "Insert Comp 1 Bus Release", 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 5, compBusReleaseOptions },
    { "ins_comp1_auto_rel", 'B', "Insert Comp 1 Auto Release", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "ins_comp1_mb_range", 'F', "Insert Comp 1 MB Range", 24.0f, 0.0f, 24.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp1_ott_time", 'F', "Insert Comp 1 OTT Time", 100.0f, 25.0f, 400.0f, 1.0f, 0.0f, "%", 0, noOptions },
    { "ins_comp1_ott_down", 'F', "Insert Comp 1 OTT Down", 50.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_comp1_ott_low", 'F', "Insert Comp 1 OTT Low", 0.0f, -12.0f, 12.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp1_ott_mid", 'F', "Insert Comp 1 OTT Mid", 0.0f, -12.0f, 12.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp1_ott_high", 'F', "Insert Comp 1 OTT High", 0.0f, -12.0f, 12.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp2_thresh", 'F', "Insert Comp 2 Thresh", 0.0f, -60.0f, 0.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp2_ratio", 'F', "Insert Comp 2 Ratio", 2.0f, 1.0f, 20.0f, 0.1f, 0.0f, ":1", 0, noOptions },
    { "ins_comp2_attack", 'F', "Insert Comp 2 Attack", 10.0f, 0.1f, 100.0f, 0.1f, 0.0f, "ms", 0, noOptions },
    { "ins_comp2_release", 'F', "Insert Comp 2 Release", 120.0f, 10.0f, 1000.0f, 1.0f, 0.0f, "ms", 0, noOptions },
    { "ins_comp2_makeup", 'F', "Insert Comp 2 Makeup", 0.0f, -12.0f, 24.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp2_upward", 'F', "Insert Comp 2 Upward", 0.0f, 0.0f, 1.0f, 0.001f, 0.50f, "%", 0, noOptions },
    { "ins_comp2_mode", 'C', "Insert Comp 2 Mode", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 8, insertCompModeOptions },
    { "ins_comp2_mix", 'F', "Insert Comp 2 Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_comp2_autogain", 'B', "Insert Comp 2 Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "ins_comp2_st_link", 'F', "Insert Comp 2 ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_comp2_knee", 'F', "Insert Comp 2 Knee", 3.0f, 0.0f, 24.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_comp2_sc_hpf", 'F', "Insert Comp 2 SC HPF", 0.0f, 0.0f, 400.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_comp2_lookahead", 'F', "Insert Comp 2 Lookahead", 0.0f, 0.0f, 5.0f, 0.1f, 0.0f, "ms", 0, noOptions },
    { "ins_comp2_input", 'F', "Insert Comp 2 Input", 0.0f, -12.0f, 24.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp2_peak_red", 'F', "Insert Comp 2 Peak Red", 0.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_comp2_emphasis", 'F', "Insert Comp 2 Emphasis", 0.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_comp2_opto_limit", 'B', "Insert Comp 2 Opto Limit", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "ins_comp2_fet_ratio", 'C', "Insert Comp 2 FET Ratio", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 5, compFetRatioOptions },
    { "ins_comp2_tube_tc", 'C', "Insert Comp 2 Tube TC", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, compTubeTcOptions },
    { "ins_comp2_bus_ratio", 'C', "Insert Comp 2 Bus Ratio", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, compBusRatioOptions },
    { "ins_comp2_bus_attack", 'C', "Insert Comp 2 Bus Attack", 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, compBusAttackOptions },
    { "ins_comp2_bus_release", 'C', "Insert Comp 2 Bus Release", 4.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 5, compBusReleaseOptions },
    { "ins_comp2_auto_rel", 'B', "Insert Comp 2 Auto Release", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "ins_comp2_mb_range", 'F', "Insert Comp 2 MB Range", 24.0f, 0.0f, 24.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp2_ott_time", 'F', "Insert Comp 2 OTT Time", 100.0f, 25.0f, 400.0f, 1.0f, 0.0f, "%", 0, noOptions },
    { "ins_comp2_ott_down", 'F', "Insert Comp 2 OTT Down", 50.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_comp2_ott_low", 'F', "Insert Comp 2 OTT Low", 0.0f, -12.0f, 12.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp2_ott_mid", 'F', "Insert Comp 2 OTT Mid", 0.0f, -12.0f, 12.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_comp2_ott_high", 'F', "Insert Comp 2 OTT High", 0.0f, -12.0f, 12.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_filter1_cutoff", 'F', "Insert Filter 1 Cutoff", 18000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_filter1_resonance", 'F', "Insert Filter 1 Resonance", 0.71f, 0.5f, 10.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_filter1_mode", 'C', "Insert Filter 1 Mode", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, insertFilterModeOptions },
    { "ins_filter1_mix", 'F', "Insert Filter 1 Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_filter1_autogain", 'B', "Insert Filter 1 Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "ins_filter1_st_link", 'F', "Insert Filter 1 ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_filter2_cutoff", 'F', "Insert Filter 2 Cutoff", 18000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_filter2_resonance", 'F', "Insert Filter 2 Resonance", 0.71f, 0.5f, 10.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_filter2_mode", 'C', "Insert Filter 2 Mode", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 3, insertFilterModeOptions },
    { "ins_filter2_mix", 'F', "Insert Filter 2 Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_filter2_autogain", 'B', "Insert Filter 2 Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "ins_filter2_st_link", 'F', "Insert Filter 2 ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    // -- addInsertEqControls ---------------------------------------------------
    { "ins_eq1_b1_freq", 'F', "Insert EQ 1 B1 Freq", 30.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq1_b1_gain", 'F', "Insert EQ 1 B1 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b1_q", 'F', "Insert EQ 1 B1 Q", 0.71f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq1_b1_type", 'C', "Insert EQ 1 B1 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq1_b1_dyn_range", 'F', "Insert EQ 1 B1 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b1_dyn_thresh", 'F', "Insert EQ 1 B1 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b2_freq", 'F', "Insert EQ 1 B2 Freq", 80.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq1_b2_gain", 'F', "Insert EQ 1 B2 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b2_q", 'F', "Insert EQ 1 B2 Q", 0.71f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq1_b2_type", 'C', "Insert EQ 1 B2 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq1_b2_dyn_range", 'F', "Insert EQ 1 B2 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b2_dyn_thresh", 'F', "Insert EQ 1 B2 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b3_freq", 'F', "Insert EQ 1 B3 Freq", 1200.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq1_b3_gain", 'F', "Insert EQ 1 B3 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b3_q", 'F', "Insert EQ 1 B3 Q", 1.4f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq1_b3_type", 'C', "Insert EQ 1 B3 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq1_b3_dyn_range", 'F', "Insert EQ 1 B3 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b3_dyn_thresh", 'F', "Insert EQ 1 B3 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b4_freq", 'F', "Insert EQ 1 B4 Freq", 8000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq1_b4_gain", 'F', "Insert EQ 1 B4 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b4_q", 'F', "Insert EQ 1 B4 Q", 0.71f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq1_b4_type", 'C', "Insert EQ 1 B4 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq1_b4_dyn_range", 'F', "Insert EQ 1 B4 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b4_dyn_thresh", 'F', "Insert EQ 1 B4 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b5_freq", 'F', "Insert EQ 1 B5 Freq", 18000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq1_b5_gain", 'F', "Insert EQ 1 B5 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b5_q", 'F', "Insert EQ 1 B5 Q", 0.71f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq1_b5_type", 'C', "Insert EQ 1 B5 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq1_b5_dyn_range", 'F', "Insert EQ 1 B5 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b5_dyn_thresh", 'F', "Insert EQ 1 B5 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b6_freq", 'F', "Insert EQ 1 B6 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq1_b6_gain", 'F', "Insert EQ 1 B6 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b6_q", 'F', "Insert EQ 1 B6 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq1_b6_type", 'C', "Insert EQ 1 B6 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq1_b6_dyn_range", 'F', "Insert EQ 1 B6 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b6_dyn_thresh", 'F', "Insert EQ 1 B6 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b7_freq", 'F', "Insert EQ 1 B7 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq1_b7_gain", 'F', "Insert EQ 1 B7 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b7_q", 'F', "Insert EQ 1 B7 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq1_b7_type", 'C', "Insert EQ 1 B7 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq1_b7_dyn_range", 'F', "Insert EQ 1 B7 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b7_dyn_thresh", 'F', "Insert EQ 1 B7 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b8_freq", 'F', "Insert EQ 1 B8 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq1_b8_gain", 'F', "Insert EQ 1 B8 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b8_q", 'F', "Insert EQ 1 B8 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq1_b8_type", 'C', "Insert EQ 1 B8 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq1_b8_dyn_range", 'F', "Insert EQ 1 B8 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b8_dyn_thresh", 'F', "Insert EQ 1 B8 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b9_freq", 'F', "Insert EQ 1 B9 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq1_b9_gain", 'F', "Insert EQ 1 B9 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b9_q", 'F', "Insert EQ 1 B9 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq1_b9_type", 'C', "Insert EQ 1 B9 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq1_b9_dyn_range", 'F', "Insert EQ 1 B9 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b9_dyn_thresh", 'F', "Insert EQ 1 B9 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b10_freq", 'F', "Insert EQ 1 B10 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq1_b10_gain", 'F', "Insert EQ 1 B10 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b10_q", 'F', "Insert EQ 1 B10 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq1_b10_type", 'C', "Insert EQ 1 B10 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq1_b10_dyn_range", 'F', "Insert EQ 1 B10 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b10_dyn_thresh", 'F', "Insert EQ 1 B10 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b11_freq", 'F', "Insert EQ 1 B11 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq1_b11_gain", 'F', "Insert EQ 1 B11 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b11_q", 'F', "Insert EQ 1 B11 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq1_b11_type", 'C', "Insert EQ 1 B11 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq1_b11_dyn_range", 'F', "Insert EQ 1 B11 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b11_dyn_thresh", 'F', "Insert EQ 1 B11 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b12_freq", 'F', "Insert EQ 1 B12 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq1_b12_gain", 'F', "Insert EQ 1 B12 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b12_q", 'F', "Insert EQ 1 B12 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq1_b12_type", 'C', "Insert EQ 1 B12 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq1_b12_dyn_range", 'F', "Insert EQ 1 B12 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_b12_dyn_thresh", 'F', "Insert EQ 1 B12 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq1_mix", 'F', "Insert EQ 1 Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_eq1_autogain", 'B', "Insert EQ 1 Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "ins_eq1_st_link", 'F', "Insert EQ 1 ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_eq1_out_gain", 'F', "Insert EQ 1 Out Gain", 0.0f, -12.0f, 12.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b1_freq", 'F', "Insert EQ 2 B1 Freq", 30.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq2_b1_gain", 'F', "Insert EQ 2 B1 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b1_q", 'F', "Insert EQ 2 B1 Q", 0.71f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq2_b1_type", 'C', "Insert EQ 2 B1 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq2_b1_dyn_range", 'F', "Insert EQ 2 B1 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b1_dyn_thresh", 'F', "Insert EQ 2 B1 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b2_freq", 'F', "Insert EQ 2 B2 Freq", 80.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq2_b2_gain", 'F', "Insert EQ 2 B2 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b2_q", 'F', "Insert EQ 2 B2 Q", 0.71f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq2_b2_type", 'C', "Insert EQ 2 B2 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq2_b2_dyn_range", 'F', "Insert EQ 2 B2 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b2_dyn_thresh", 'F', "Insert EQ 2 B2 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b3_freq", 'F', "Insert EQ 2 B3 Freq", 1200.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq2_b3_gain", 'F', "Insert EQ 2 B3 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b3_q", 'F', "Insert EQ 2 B3 Q", 1.4f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq2_b3_type", 'C', "Insert EQ 2 B3 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq2_b3_dyn_range", 'F', "Insert EQ 2 B3 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b3_dyn_thresh", 'F', "Insert EQ 2 B3 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b4_freq", 'F', "Insert EQ 2 B4 Freq", 8000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq2_b4_gain", 'F', "Insert EQ 2 B4 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b4_q", 'F', "Insert EQ 2 B4 Q", 0.71f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq2_b4_type", 'C', "Insert EQ 2 B4 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq2_b4_dyn_range", 'F', "Insert EQ 2 B4 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b4_dyn_thresh", 'F', "Insert EQ 2 B4 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b5_freq", 'F', "Insert EQ 2 B5 Freq", 18000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq2_b5_gain", 'F', "Insert EQ 2 B5 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b5_q", 'F', "Insert EQ 2 B5 Q", 0.71f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq2_b5_type", 'C', "Insert EQ 2 B5 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq2_b5_dyn_range", 'F', "Insert EQ 2 B5 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b5_dyn_thresh", 'F', "Insert EQ 2 B5 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b6_freq", 'F', "Insert EQ 2 B6 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq2_b6_gain", 'F', "Insert EQ 2 B6 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b6_q", 'F', "Insert EQ 2 B6 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq2_b6_type", 'C', "Insert EQ 2 B6 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq2_b6_dyn_range", 'F', "Insert EQ 2 B6 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b6_dyn_thresh", 'F', "Insert EQ 2 B6 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b7_freq", 'F', "Insert EQ 2 B7 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq2_b7_gain", 'F', "Insert EQ 2 B7 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b7_q", 'F', "Insert EQ 2 B7 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq2_b7_type", 'C', "Insert EQ 2 B7 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq2_b7_dyn_range", 'F', "Insert EQ 2 B7 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b7_dyn_thresh", 'F', "Insert EQ 2 B7 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b8_freq", 'F', "Insert EQ 2 B8 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq2_b8_gain", 'F', "Insert EQ 2 B8 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b8_q", 'F', "Insert EQ 2 B8 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq2_b8_type", 'C', "Insert EQ 2 B8 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq2_b8_dyn_range", 'F', "Insert EQ 2 B8 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b8_dyn_thresh", 'F', "Insert EQ 2 B8 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b9_freq", 'F', "Insert EQ 2 B9 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq2_b9_gain", 'F', "Insert EQ 2 B9 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b9_q", 'F', "Insert EQ 2 B9 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq2_b9_type", 'C', "Insert EQ 2 B9 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq2_b9_dyn_range", 'F', "Insert EQ 2 B9 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b9_dyn_thresh", 'F', "Insert EQ 2 B9 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b10_freq", 'F', "Insert EQ 2 B10 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq2_b10_gain", 'F', "Insert EQ 2 B10 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b10_q", 'F', "Insert EQ 2 B10 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq2_b10_type", 'C', "Insert EQ 2 B10 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq2_b10_dyn_range", 'F', "Insert EQ 2 B10 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b10_dyn_thresh", 'F', "Insert EQ 2 B10 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b11_freq", 'F', "Insert EQ 2 B11 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq2_b11_gain", 'F', "Insert EQ 2 B11 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b11_q", 'F', "Insert EQ 2 B11 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq2_b11_type", 'C', "Insert EQ 2 B11 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq2_b11_dyn_range", 'F', "Insert EQ 2 B11 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b11_dyn_thresh", 'F', "Insert EQ 2 B11 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b12_freq", 'F', "Insert EQ 2 B12 Freq", 1000.0f, 20.0f, 20000.0f, 1.0f, 0.0f, "Hz", 0, noOptions },
    { "ins_eq2_b12_gain", 'F', "Insert EQ 2 B12 Gain", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b12_q", 'F', "Insert EQ 2 B12 Q", 1.0f, 0.1f, 18.0f, 0.01f, 0.0f, "Q", 0, noOptions },
    { "ins_eq2_b12_type", 'C', "Insert EQ 2 B12 Type", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 6, insertEqBandTypeOptions },
    { "ins_eq2_b12_dyn_range", 'F', "Insert EQ 2 B12 Dyn Range", 0.0f, -18.0f, 18.0f, 0.1f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_b12_dyn_thresh", 'F', "Insert EQ 2 B12 Dyn Thresh", -18.0f, -60.0f, 0.0f, 0.5f, 0.0f, "dB", 0, noOptions },
    { "ins_eq2_mix", 'F', "Insert EQ 2 Mix", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_eq2_autogain", 'B', "Insert EQ 2 Auto Gain", 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, "", 0, noOptions },
    { "ins_eq2_st_link", 'F', "Insert EQ 2 ST Link", 100.0f, 0.0f, 100.0f, 0.1f, 0.0f, "%", 0, noOptions },
    { "ins_eq2_out_gain", 'F', "Insert EQ 2 Out Gain", 0.0f, -12.0f, 12.0f, 0.1f, 0.0f, "dB", 0, noOptions },
};

constexpr int uniqueExpectationCount =
    static_cast<int> (sizeof (uniqueExpectations) / sizeof (uniqueExpectations[0]));

/** What one parameter's PASS line summarises. */
std::string summaryOf (const Expect& row)
{
    std::string summary;

    if (row.kind == 'F')
    {
        summary = "float  default " + std::to_string (row.def)
                  + "  [" + std::to_string (row.start) + ".." + std::to_string (row.end) + "]"
                  + " step " + std::to_string (row.step)
                  + "  taper " + std::to_string (row.taper)
                  + "  \"" + row.unit + "\"";
    }
    else if (row.kind == 'B')
    {
        summary = std::string ("bool   default ") + (row.def > 0.5f ? "on" : "off");
    }
    else
    {
        summary = "choice default " + std::to_string (static_cast<int> (row.def))
                  + "/" + std::to_string (row.options);

        if (row.list == nullptr)
        {
            summary += "  (model list in the header)";
        }
        else
        {
            summary += "  {";
            for (int index = 0; index < row.options; ++index)
                summary += (index == 0 ? "" : ", ") + std::string (row.list[index]);
            summary += "}";
        }
    }

    return summary;
}

/** The row's own question, asked of the parameter the row names. */
void checkOne (const Expect& row, const juce::RangedAudioParameter& parameter)
{
    const std::string id = row.id;

    check (parameter.getName().toStdString() == row.name,
           id + ": name is \"" + parameter.getName().toStdString()
               + "\", the unique test pins \"" + row.name + "\"");

    if (row.kind == 'F')
    {
        const auto* floating = dynamic_cast<const juce::AudioParameterFloat*> (&parameter);

        if (floating == nullptr)
        {
            check (false, id + ": the table no longer builds a float for this parameter");
            return;
        }

        const auto& range = floating->getRange();

        check (range.getStart() == row.start,
               id + ": range start is " + std::to_string (range.getStart())
                   + ", the unique test pins " + std::to_string (row.start));

        check (range.getEnd() == row.end,
               id + ": range end is " + std::to_string (range.getEnd())
                   + ", the unique test pins " + std::to_string (row.end));

        check (range.interval == row.step,
               id + ": step is " + std::to_string (range.interval)
                   + ", the unique test pins " + std::to_string (row.step));

        check (range.centrePoint == row.taper,
               id + ": knob taper centre is " + std::to_string (range.centrePoint)
                   + ", the unique test pins " + std::to_string (row.taper));

        check (floating->getAttributes().label().toStdString() == row.unit,
               id + ": unit label is \"" + floating->getAttributes().label().toStdString()
                   + "\", the unique test pins \"" + row.unit + "\"");

        // The stored default against the same snap the parameter's constructor
        // runs on the stated number - exact equality, same code path.
        const float expectedDefault = range.snapToLegalValue (row.def);

        check (floating->getDefaultValue() == expectedDefault,
               id + ": default is " + std::to_string (floating->getDefaultValue())
                   + ", the unique test pins " + std::to_string (row.def)
                   + " (snaps to " + std::to_string (expectedDefault) + ")");
    }
    else if (row.kind == 'B')
    {
        if (dynamic_cast<const juce::AudioParameterBool*> (&parameter) == nullptr)
        {
            check (false, id + ": the table no longer builds a bool for this parameter");
            return;
        }

        check (parameter.getDefaultValue() == row.def,
               id + ": default is " + std::to_string (parameter.getDefaultValue())
                   + ", the unique test pins " + std::to_string (row.def));

        auto* mutableParameter = const_cast<juce::RangedAudioParameter*> (&parameter);
        mutableParameter->setValue (1.0f);
        check (mutableParameter->getValue() == 1.0f, id + ": on did not read back as 1");
        mutableParameter->setValue (0.0f);
        check (mutableParameter->getValue() == 0.0f, id + ": off did not read back as 0");
        mutableParameter->setValue (row.def);
    }
    else if (row.kind == 'C')
    {
        const auto* choice = dynamic_cast<const juce::AudioParameterChoice*> (&parameter);

        if (choice == nullptr)
        {
            check (false, id + ": the table no longer builds a choice for this parameter");
            return;
        }

        check (choice->getNumChoices() == row.options,
               id + ": has " + std::to_string (choice->getNumChoices())
                   + " options, the unique test pins " + std::to_string (row.options));

        check (parameter.getDefaultValue() == row.def,
               id + ": default index is "
                   + std::to_string (static_cast<int> (parameter.getDefaultValue()))
                   + ", the unique test pins " + std::to_string (static_cast<int> (row.def)));

        if (row.list == nullptr)
        {
            // A model list arrives through the extracted table; its names are
            // single-sourced elsewhere, so only their presence is asked here.
            for (int index = 0; index < row.options; ++index)
                check (! choice->getChoiceName (index).isEmpty(),
                       id + ": option " + std::to_string (index) + " has no name");
        }
        else
        {
            for (int index = 0; index < row.options; ++index)
                check (choice->getChoiceName (index).toStdString() == row.list[index],
                       id + ": option " + std::to_string (index) + " is \""
                           + choice->getChoiceName (index).toStdString()
                           + "\", the unique test pins \"" + row.list[index] + "\"");
        }

        auto* mutableParameter = const_cast<juce::RangedAudioParameter*> (&parameter);
        for (int index = 0; index < row.options; ++index)
        {
            mutableParameter->setValue (static_cast<float> (index));
            check (mutableParameter->getValue() == static_cast<float> (index),
                   id + ": selecting option " + std::to_string (index) + " read back as "
                       + std::to_string (mutableParameter->getValue()));
        }
        mutableParameter->setValue (row.def);
    }
}

} // namespace

int main()
{
    FirstAudioProcessor processor;
    const auto count = processor.parameters.getNumParameters();

    std::printf ("unique parameter tests: %d rows against the shipping table\n",
                 uniqueExpectationCount);

    check (count == expectedParameterCount,
           "the shipping table builds " + std::to_string (count)
               + " parameters, but the source counts " + std::to_string (expectedParameterCount));

    check (uniqueExpectationCount == count,
           "there are " + std::to_string (uniqueExpectationCount) + " unique test rows for "
               + std::to_string (count) + " registered parameters - every parameter needs "
               "exactly one, and no row may outlive its parameter");

    // The order IS the table: row i must be parameter i. A group whose call
    // moved is a different parameter index space for the host.
    for (int index = 0; index < uniqueExpectationCount && index < count; ++index)
    {
        const auto* parameter = processor.parameters.getParameterAt (index);

        if (parameter == nullptr)
        {
            check (false, "parameter " + std::to_string (index) + " is null");
            continue;
        }

        check (idOf (*parameter) == uniqueExpectations[index].id,
               "table position " + std::to_string (index) + " is \"" + idOf (*parameter)
                   + "\", the unique test pins \"" + uniqueExpectations[index].id + "\"");
    }

    // Every row against its parameter, by id - which also refuses a row whose
    // parameter no longer exists.
    std::map<std::string, int> rowsPerParameter;
    std::map<std::string, const juce::RangedAudioParameter*> byId;

    for (int index = 0; index < count; ++index)
    {
        const auto* parameter = processor.parameters.getParameterAt (index);

        if (parameter != nullptr)
            byId[idOf (*parameter)] = parameter;
    }

    int passed = 0;

    for (const auto& row : uniqueExpectations)
    {
        const std::string id = row.id;
        ++rowsPerParameter[id];

        const auto found = byId.find (id);

        if (found == byId.end())
        {
            check (false, "unique test row \"" + id + "\" matches no registered parameter");
            std::printf ("FAIL       %-18s (no such parameter)\n", id.c_str());
            continue;
        }

        const int before = failures;
        checkOne (row, *found->second);

        if (failures == before)
        {
            ++passed;
            std::printf ("PASS  %3d  %-18s  %s\n", passed, id.c_str(),
                         summaryOf (row).c_str());
        }
        else
        {
            std::printf ("FAIL       %-18s  (see the failures above)\n", id.c_str());
        }
    }

    // And every parameter has a row - a parameter added without its own unique
    // test stops the harness here, by name.
    for (int index = 0; index < count; ++index)
    {
        const auto* parameter = processor.parameters.getParameterAt (index);

        if (parameter == nullptr)
            continue;

        const auto id = idOf (*parameter);
        const auto rows = rowsPerParameter.find (id);

        if (rows == rowsPerParameter.end())
            check (false, "parameter \"" + id + "\" has no unique test");

        if (rows != rowsPerParameter.end() && rows->second > 1)
            check (false, "parameter \"" + id + "\" has " + std::to_string (rows->second)
                              + " unique test rows");
    }

    if (failures == 0)
        std::printf ("unique parameter tests: every one of the %d parameters has its own "
                     "unique, passing test\n", count);

    std::printf ("%s (%d failure%s across %d tests)\n",
                 failures == 0 ? "UNIQUE PARAMETER TESTS PASSED" : "UNIQUE PARAMETER TESTS FAILED",
                 failures, failures == 1 ? "" : "s", uniqueExpectationCount);

    return failures == 0 ? 0 : 1;
}
