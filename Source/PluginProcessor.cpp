/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

// The two pieces of the processor that are no longer in this file and that this
// one still needs to see: the saved-state marker its own save/load stamps and
// migrates, and the factory preset entry points the constructor's debug audit
// calls. Both say in their own banners why they are headers.
#include "ProcessorStateFormat.h"
#include "ProcessorPresets.h"

// The five inline shapers the preparation code below builds its coefficients with.
// They are called from the signal path as well, which is why they are a header
// rather than a file-local block in either - see its own banner.
#include "DSP/HotPathMath.h"

// The ring's register, shared with the editor's widget: the note the panel shows
// and the note the engine plays must come from one table, and they do even while
// the window is closed and only the engine is left. The physics itself is
// Source/OscBall.h, included by the processor header.
#include "ScaleDegrees.h"
#include <map>

#if JUCE_ANDROID
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

// -----------------------------------------------------------------------------
//  OSC, STAGED: compiled here and STARTED NOWHERE.
//
//  Source/Net/Osc.h is the wire format and Source/Net/OscSurface.h is the address
//  map onto the parameter tree. Neither is constructed by this file: there is no
//  socket, no receiver thread, no port, and nothing in the plugin's state - so the
//  include below changes no behaviour at all. It is here because the alternative is
//  code that no build compiles until the day it is switched on, and that is the
//  shape of defect this repository's harnesses exist to prevent.
//
//  The day it IS switched on, what it needs is: a juce::DatagramSocket on its own
//  thread (never the audio thread), a Surface built from the parameter tree's ids,
//  ranges and groups, and a listener for the port the UI would show. tests/osc
//  already pins the half below the socket.
// -----------------------------------------------------------------------------
#include "Net/OscSurface.h"

// The switch, the trace and the shutdown watchdog. Everything they do is behind
// one check of one flag, so a build nobody turned the switch on for behaves and
// costs what it did before - the flag is read once, and every call site is a
// no-op after that. See docs/diagnostics.md for where the files land.
#include "Diagnostics/Platform.h"
#include "Diagnostics/ShutdownWatchdog.h"

#include <array>
#include <cstdint>
#include <limits>
#include <set>
#include <vector>

namespace
{

    // Every parameter whose change should light the editor's "edited" badge. One
    // list, read by both the constructor and the destructor, so the listener and
    // the removal can never disagree about which ids they cover. The editor's own
    // knobs are listed too: a host automation pass and a user drag arrive here by
    // the same route, and both should mark the preset dirty.
    //
    // Returned by reference from a function-local static, so the single list is
    // also the single definition - no header, no duplicated initialiser, and the
    // range-for in both callers reads it without copying.
    // The element count is DEDUCED, not written down. It was a literal 83, and the
    // four EQ on/off parameters added after it made the list 87 - which is a
    // hard compile error ("too many initializers"), so the next parameter added
    // would have been a build break rather than a line to update. Class template
    // argument deduction reads the initialiser and sizes the array to it, which
    // is the whole point of returning the list by reference from one definition.
    const auto& parametersTrackedForDirtyBadge()
    {
        static const auto ids = std::array
        {
            "input", "output", "bypass", "polarity",
            "subfund",
            "stereo_width", "tape_type", "speed", "drive", "bias",
            "oversampling", "tone", "wow", "flutter", "mix", "tracks",
            "character", "delta", "delay_time", "delay_feedback",
            "delay_pingpong", "delay_tone", "delay_lowcut", "delay_damp",
            "st_offset", "noise", "noise_lvl", "transport", "spindown",
            "ui_sounds", "language", "anti_phase_guard", "osc_on",
            "sat_valve_drive", "sat_valve_bias", "sat_valve_tone",
            "sat_pentode_drive", "sat_pentode_bias", "sat_pentode_tone",
            "sat_triode_drive", "sat_triode_bias", "sat_triode_tone",
            "sat_transistor_drive", "sat_transistor_bias", "sat_transistor_tone",
            "sat_transformer_drive", "sat_transformer_bias", "sat_transformer_tone",
            "sat_fold_drive", "sat_fold_bias", "sat_fold_tone",
            "sat_glass_drive", "sat_glass_bias", "sat_glass_tone",
            "sat_digital_drive", "sat_digital_bias", "sat_digital_tone",
            "sag", "presence", "cabinet", "amp_bias",
            "preamp", "flux", "wear", "mechanics", "reverb", "reverb_size",
            "reverb_predelay", "reverb_damp", "reverb_width", "reverb_lowcut",
            "reverb_duck", "reverb_duck_thresh",
            "di", "di_load", "di_transformer", "di_pad",
            "delay_type", "distortion", "modern_mode", "lofi_mode",
            "vinyl", "vinyl_crackle", "vinyl_rumble", "vinyl_speed",
            "vinyl_dust", "vinyl_scratch", "vinyl_warp", "vinyl_electrical",
            "vinyl_clicks", "vinyl_generation", "vinyl_turntable", "vinyl_cartridge",
            "valve_type", "pentode_type", "triode_type", "transistor_type",
            "transformer_type",
            "digital_type", "vinyl_type",
            "delay_sync", "tuning_tonic", "tuning_mode", "autotune_amount",
            "autotune_speed", "autotune_range", "autotune_octave", "autotune_tolerance", "autotune_gate",
            "transient_attack", "transient_sustain", "transient_mix",
            "transient_attack_time", "transient_release_time", "neural_mix", "ir_mix",
            "rider_gain", "rider_target", "rider_speed", "rider_range", "rider_auto", "rider_mode",
            "limiter_gain", "limiter_ceiling", "limiter_release", "limiter_lookahead", "limiter_mode",
            "clipper_drive", "clipper_ceiling", "clipper_knee", "clipper_out", "clipper_soft_mode", "clipper_curve",
            "fx_wah", "fx_bitcrusher", "fx_rate_crusher", "fx_ring_mod", "fx_octaver",
            "fx_pitch", "fx_comb", "fx_formant", "fx_de_harsh", "fx_de_box", "fx_mouth_declick", "fx_anti_spike", "fx_de_esser",
            "fx_chorus", "fx_flanger", "fx_phaser", "fx_tremolo", "fx_vibrato",
            "fx_rotary", "fx_vocoder", "fx_granular", "fx_spectral", "fx_stutter", "fx_speed",
            "spectral_tilt", "spectral_lowcut", "spectral_highcut", "spectral_width", "spectral_freeze",
            "core_tape_mix", "core_delay_mix",
            "core_dynamics_mix", "core_autotune_mix", "core_space_mix",
            "core_vinyl_mix", "core_preamp_mix", "core_di_box_mix",
            "core_sat_valve_mix", "core_sat_pentode_mix", "core_sat_triode_mix",
            "core_sat_transistor_mix", "core_sat_transformer_mix", "core_sat_fold_mix",
            "core_sat_glass_mix", "core_sat_digital_mix",
            "core_amp_cab_mix",
            "core_fx_chorus_mix", "core_fx_flanger_mix", "core_fx_phaser_mix",
            "core_fx_tremolo_mix", "core_fx_vibrato_mix", "core_fx_rotary_mix",
            "core_fx_wah_mix", "core_fx_comb_mix", "core_fx_formant_mix",
            "core_fx_spectral_mix", "core_fx_crusher_mix", "core_fx_ring_mod_mix",
            "core_fx_pitch_mix", "core_fx_vocoder_mix", "core_fx_granular_mix",
            "anti_res_depth", "anti_res_sharpness", "anti_res_selectivity",
            "anti_res_low_freq", "anti_res_high_freq", "anti_res_attack",
            "anti_res_release", "anti_res_mode", "anti_res_delta",
            "gate_threshold", "gate_range", "gate_hysteresis", "gate_attack",
            "gate_hold", "gate_release", "gate_sc_hpf", "gate_sc_lpf",
            "gate_lookahead", "gate_mode", "gate_flip",
            "util_trim", "util_pan", "util_balance", "util_invert_l", "util_invert_r",
            "util_mono", "util_swap_lr", "util_ms_mode", "util_dc_block",
            "stereo_low_width", "stereo_mid_width", "stereo_high_width",
            "stereo_low_split", "stereo_high_split", "stereo_bass_mono",
            "stereo_min_corr", "stereo_multiband",
            "dither_on", "dither_bits", "dither_shaping",
            "dehum_freq", "dehum_harmonics", "dehum_amount", "dehum_depth",
            "dehum_q", "dehum_adaptive", "dehum_delta",
            "denoise_reduction", "denoise_sensitivity", "denoise_smooth",
            "denoise_learn", "denoise_adaptive", "denoise_delta",
            "exciter_freq", "exciter_drive", "exciter_harmonics", "exciter_trim", "exciter_os",
            "unmask_amount", "unmask_max_cut", "unmask_sensitivity", "unmask_attack",
            "unmask_release", "unmask_low_freq", "unmask_high_freq", "unmask_sc_source", "unmask_delta",
            "voices_doubler_mix", "voices_doubler_detune", "voices_doubler_delay", "voices_doubler_voices",
            "voices_harm_mix", "voices_harm_mode", "voices_harm_interval", "voices_harm_spread",
            "voices_dim_amount", "voices_dim_air",
            "core_rider_mix", "core_cleanup_mix", "core_limiter_mix", "core_clipper_mix",
            "core_subfund_mix", "core_anti_resonant_mix", "core_gate_mix",
            "core_utility_mix", "core_stereo_control_mix",
            "core_exciter_mix", "core_unmask_mix", "core_vocal_voices_mix", "core_master_autoeq_mix",
            "core_tape_autogain", "core_delay_autogain", "core_dynamics_autogain", "core_autotune_autogain",
            "core_space_autogain", "core_vinyl_autogain", "core_preamp_autogain", "core_di_box_autogain",
            "core_sat_valve_autogain", "core_sat_pentode_autogain", "core_sat_triode_autogain",
            "core_sat_transistor_autogain", "core_sat_transformer_autogain", "core_sat_fold_autogain",
            "core_sat_glass_autogain", "core_sat_digital_autogain", "core_amp_cab_autogain",
            "core_fx_chorus_autogain", "core_fx_flanger_autogain", "core_fx_phaser_autogain",
            "core_fx_tremolo_autogain", "core_fx_vibrato_autogain", "core_fx_rotary_autogain",
            "core_fx_wah_autogain", "core_fx_comb_autogain", "core_fx_formant_autogain",
            "core_fx_spectral_autogain", "core_fx_crusher_autogain", "core_fx_ring_mod_autogain",
            "core_fx_pitch_autogain", "core_fx_vocoder_autogain", "core_fx_granular_autogain",
            "core_rider_autogain", "core_cleanup_autogain", "core_limiter_autogain", "core_clipper_autogain",
            "core_subfund_autogain", "core_anti_resonant_autogain", "core_gate_autogain",
            "core_utility_autogain", "core_stereo_control_autogain", "core_exciter_autogain",
            "core_unmask_autogain", "core_vocal_voices_autogain", "core_master_autoeq_autogain",
            "ins_comp1_autogain", "ins_comp2_autogain", "ins_filter1_autogain", "ins_filter2_autogain",
            "ins_eq1_autogain", "ins_eq2_autogain",
            "core_tape_st_link", "core_delay_st_link", "core_dynamics_st_link", "core_autotune_st_link",
            "core_space_st_link", "core_vinyl_st_link", "core_preamp_st_link", "core_di_box_st_link",
            "core_sat_valve_st_link", "core_sat_pentode_st_link", "core_sat_triode_st_link",
            "core_sat_transistor_st_link", "core_sat_transformer_st_link", "core_sat_fold_st_link",
            "core_sat_glass_st_link", "core_sat_digital_st_link", "core_amp_cab_st_link",
            "core_fx_chorus_st_link", "core_fx_flanger_st_link", "core_fx_phaser_st_link",
            "core_fx_tremolo_st_link", "core_fx_vibrato_st_link", "core_fx_rotary_st_link",
            "core_fx_wah_st_link", "core_fx_comb_st_link", "core_fx_formant_st_link",
            "core_fx_spectral_st_link", "core_fx_crusher_st_link", "core_fx_ring_mod_st_link",
            "core_fx_pitch_st_link", "core_fx_vocoder_st_link", "core_fx_granular_st_link",
            "core_rider_st_link", "core_cleanup_st_link", "core_limiter_st_link", "core_clipper_st_link",
            "core_subfund_st_link", "core_anti_resonant_st_link", "core_gate_st_link",
            "core_utility_st_link", "core_stereo_control_st_link", "core_exciter_st_link",
            "core_unmask_st_link", "core_vocal_voices_st_link", "core_master_autoeq_st_link",
            "ins_comp1_st_link", "ins_comp2_st_link", "ins_filter1_st_link", "ins_filter2_st_link",
            "ins_eq1_st_link", "ins_eq2_st_link",
            "autoeq_amount", "autoeq_target", "autoeq_smooth", "autoeq_range",
            "autoeq_speed", "autoeq_tilt", "autoeq_learn",
            "ins_comp1_thresh", "ins_comp1_ratio", "ins_comp1_attack", "ins_comp1_release",
            "ins_comp1_makeup", "ins_comp1_upward", "ins_comp1_mode", "ins_comp1_mix",
            "ins_comp1_knee", "ins_comp1_sc_hpf", "ins_comp1_lookahead", "ins_comp1_input",
            "ins_comp1_peak_red", "ins_comp1_emphasis", "ins_comp1_opto_limit", "ins_comp1_fet_ratio",
            "ins_comp1_tube_tc", "ins_comp1_bus_ratio", "ins_comp1_bus_attack", "ins_comp1_bus_release",
            "ins_comp1_auto_rel", "ins_comp1_mb_range", "ins_comp1_ott_time",
            "ins_comp1_ott_down", "ins_comp1_ott_low", "ins_comp1_ott_mid", "ins_comp1_ott_high",
            "ins_comp2_thresh", "ins_comp2_ratio", "ins_comp2_attack", "ins_comp2_release",
            "ins_comp2_makeup", "ins_comp2_upward", "ins_comp2_mode", "ins_comp2_mix",
            "ins_comp2_knee", "ins_comp2_sc_hpf", "ins_comp2_lookahead", "ins_comp2_input",
            "ins_comp2_peak_red", "ins_comp2_emphasis", "ins_comp2_opto_limit", "ins_comp2_fet_ratio",
            "ins_comp2_tube_tc", "ins_comp2_bus_ratio", "ins_comp2_bus_attack", "ins_comp2_bus_release",
            "ins_comp2_auto_rel", "ins_comp2_mb_range", "ins_comp2_ott_time",
            "ins_comp2_ott_down", "ins_comp2_ott_low", "ins_comp2_ott_mid", "ins_comp2_ott_high",
            "ins_filter1_cutoff", "ins_filter1_resonance", "ins_filter1_mode", "ins_filter1_mix",
            "ins_filter2_cutoff", "ins_filter2_resonance", "ins_filter2_mode", "ins_filter2_mix",
            "ins_eq1_b1_freq", "ins_eq1_b1_gain",
            "ins_eq1_b1_q", "ins_eq1_b1_type", "ins_eq1_b2_freq", "ins_eq1_b2_gain",
            "ins_eq1_b2_q", "ins_eq1_b2_type", "ins_eq1_b3_freq", "ins_eq1_b3_gain",
            "ins_eq1_b3_q", "ins_eq1_b3_type", "ins_eq1_b4_freq", "ins_eq1_b4_gain",
            "ins_eq1_b4_q", "ins_eq1_b4_type", "ins_eq1_b5_freq", "ins_eq1_b5_gain",
            "ins_eq1_b5_q", "ins_eq1_b5_type", "ins_eq1_b6_freq", "ins_eq1_b6_gain",
            "ins_eq1_b6_q", "ins_eq1_b6_type", "ins_eq1_b7_freq", "ins_eq1_b7_gain",
            "ins_eq1_b7_q", "ins_eq1_b7_type", "ins_eq1_b8_freq", "ins_eq1_b8_gain",
            "ins_eq1_b8_q", "ins_eq1_b8_type", "ins_eq1_b9_freq", "ins_eq1_b9_gain",
            "ins_eq1_b9_q", "ins_eq1_b9_type", "ins_eq1_b10_freq", "ins_eq1_b10_gain",
            "ins_eq1_b10_q", "ins_eq1_b10_type", "ins_eq1_b11_freq", "ins_eq1_b11_gain",
            "ins_eq1_b11_q", "ins_eq1_b11_type", "ins_eq1_b12_freq", "ins_eq1_b12_gain",
            "ins_eq1_b12_q", "ins_eq1_b12_type", "ins_eq1_mix", "ins_eq1_out_gain",
            "ins_eq2_b1_freq", "ins_eq2_b1_gain", "ins_eq2_b1_q", "ins_eq2_b1_type",
            "ins_eq2_b2_freq", "ins_eq2_b2_gain", "ins_eq2_b2_q", "ins_eq2_b2_type",
            "ins_eq2_b3_freq", "ins_eq2_b3_gain", "ins_eq2_b3_q", "ins_eq2_b3_type",
            "ins_eq2_b4_freq", "ins_eq2_b4_gain", "ins_eq2_b4_q", "ins_eq2_b4_type",
            "ins_eq2_b5_freq", "ins_eq2_b5_gain", "ins_eq2_b5_q", "ins_eq2_b5_type",
            "ins_eq2_b6_freq", "ins_eq2_b6_gain", "ins_eq2_b6_q", "ins_eq2_b6_type",
            "ins_eq2_b7_freq", "ins_eq2_b7_gain", "ins_eq2_b7_q", "ins_eq2_b7_type",
            "ins_eq2_b8_freq", "ins_eq2_b8_gain", "ins_eq2_b8_q", "ins_eq2_b8_type",
            "ins_eq2_b9_freq", "ins_eq2_b9_gain", "ins_eq2_b9_q", "ins_eq2_b9_type",
            "ins_eq2_b10_freq", "ins_eq2_b10_gain", "ins_eq2_b10_q", "ins_eq2_b10_type",
            "ins_eq2_b11_freq", "ins_eq2_b11_gain", "ins_eq2_b11_q", "ins_eq2_b11_type",
            "ins_eq2_b12_freq", "ins_eq2_b12_gain", "ins_eq2_b12_q", "ins_eq2_b12_type",
            "ins_eq2_mix", "ins_eq2_out_gain",
            "ins_eq1_b1_dyn_range", "ins_eq1_b1_dyn_thresh",
            "ins_eq1_b2_dyn_range", "ins_eq1_b2_dyn_thresh",
            "ins_eq1_b3_dyn_range", "ins_eq1_b3_dyn_thresh",
            "ins_eq1_b4_dyn_range", "ins_eq1_b4_dyn_thresh",
            "ins_eq1_b5_dyn_range", "ins_eq1_b5_dyn_thresh",
            "ins_eq1_b6_dyn_range", "ins_eq1_b6_dyn_thresh",
            "ins_eq1_b7_dyn_range", "ins_eq1_b7_dyn_thresh",
            "ins_eq1_b8_dyn_range", "ins_eq1_b8_dyn_thresh",
            "ins_eq1_b9_dyn_range", "ins_eq1_b9_dyn_thresh",
            "ins_eq1_b10_dyn_range", "ins_eq1_b10_dyn_thresh",
            "ins_eq1_b11_dyn_range", "ins_eq1_b11_dyn_thresh",
            "ins_eq1_b12_dyn_range", "ins_eq1_b12_dyn_thresh",
            "ins_eq2_b1_dyn_range", "ins_eq2_b1_dyn_thresh",
            "ins_eq2_b2_dyn_range", "ins_eq2_b2_dyn_thresh",
            "ins_eq2_b3_dyn_range", "ins_eq2_b3_dyn_thresh",
            "ins_eq2_b4_dyn_range", "ins_eq2_b4_dyn_thresh",
            "ins_eq2_b5_dyn_range", "ins_eq2_b5_dyn_thresh",
            "ins_eq2_b6_dyn_range", "ins_eq2_b6_dyn_thresh",
            "ins_eq2_b7_dyn_range", "ins_eq2_b7_dyn_thresh",
            "ins_eq2_b8_dyn_range", "ins_eq2_b8_dyn_thresh",
            "ins_eq2_b9_dyn_range", "ins_eq2_b9_dyn_thresh",
            "ins_eq2_b10_dyn_range", "ins_eq2_b10_dyn_thresh",
            "ins_eq2_b11_dyn_range", "ins_eq2_b11_dyn_thresh",
            "ins_eq2_b12_dyn_range", "ins_eq2_b12_dyn_thresh"
        }; 

        return ids;
    }

    /**
        Subharmonic generator - the descendant of the fundamental.

        Everything else in this plugin produces OVERtones: harmonics at integer multiples
        of the input frequency. A 100 Hz tone gets 200, 300, 400 Hz and so on. This stage
        is the opposite - it produces the component at HALF the input frequency, so a
        100 Hz note also gains weight at 50 Hz.

        This cannot come out of the saturating curve, and it is worth being clear why,
        because it looks like it should. `tanh (sin (wt))` is a curve applied to a value,
        with no notion of time of its own, so its output is a function of the instantaneous
        input phase - and any such function has period 2pi/w, which means its Fourier
        series contains only multiples of w. Subharmonics need a process with its OWN
        timescale that can fall out of step with the signal.

        On a real machine there are three such processes, and this models all three:

          - Bias leakage. The ultrasonic bias oscillator is not perfectly suppressed on
            playback; the residue weakly modulates the operating point.
          - Domain-wall motion. Magnetic domains flip in groups, and the boundaries
            between them move at a rate that is not locked to the signal. This is the
            best-documented source of subharmonic content in magnetic recording.
          - Scrape flutter. Tape-to-head friction excites the tape's own mechanical
            resonances, modulating the effective head-to-tape speed.

        All three are the same shape mathematically: a slow, signal-dependent modulation
        of the transfer curve. The implementation below is a bi-stable follower - a
        phase-locked relaxation oscillator - which is how a domain-wall group behaves: it
        holds one state through a half cycle, then flips under sufficient drive, giving an
        output that completes one cycle for every TWO input cycles and is therefore an
        octave below the note.

        Phase-locking is the point. A free-running oscillator would drone at a fixed pitch
        under everything, which is an artefact rather than a tape; this only flips when the
        input actually drives it, so it follows what is playing and stays silent when
        nothing is.
    */

    // -------------------------------------------------------------------------
    //  OSC, the note generator on the deck: where its packets go, and which of
    //  the map's slots says what.
    //
    //  LOOPBACK, and that is a decision rather than a default. The module
    //  PUBLISHES; it does not listen, so nothing here ever binds a port, opens a
    //  thread or takes a socket another piece of software could hold - the day
    //  the panel is driven from outside is the day Source/Net's receive half
    //  lands, and that is when a port number becomes a setting the user owns.
    //  Until then 127.0.0.1:9000 is the address an OSC client is pointed at by
    //  convention, and a machine with nothing listening sees no difference at
    //  all: UDP to a closed port fails quietly and costs one small write.
    //
    //  The slots are named because the publish path is written in terms of them:
    //  the map has two entries, built once in the constructor, and an index that
    //  had to be remembered as "the second one" is exactly the kind of thing that
    //  silently swaps a note for a switch one refactor later.
    // -------------------------------------------------------------------------
    constexpr int oscSendPort = 9000;
    constexpr std::size_t oscSlotOn = 0;
    constexpr std::size_t oscSlotNote = 1;

}


//==============================================================================
FirstAudioProcessor::FirstAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                       .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)
                      #endif
                       .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                     #endif
                       ),
       parameters (*this, nullptr, "TAPE_NONLIN", createParameterLayout())
#endif
{
    startTimer (50);

    // Every cached raw-parameter pointer, filled by one loop through a static
    // id-to-member table (see cacheRawParameterPointers below) instead of ~130
    // hand-written getRawParameterValue calls. Each miss is reported in debug
    // builds; every member stays nullptr-initialised so a miss is a visible
    // meter read of zero, never a dereference of a bad pointer.
    cacheRawParameterPointers();
    insertRackEngine.bindParameters (parameters);
    masterChainGraph.setNodes ({ &preZoneStageNode, &coreEngineStageNode, &postMachineStageNode });
    setChainState (mibox::makeDefaultChainState());

    spindownHeld.store (spindownParam != nullptr && spindownParam->load() >= 0.5f,
                        std::memory_order_relaxed);

    // The module's address map, built once here from the two things it publishes.
    // It is a Surface rather than two string literals because the address is the
    // part of OSC that has to be right: the map is what a client would be told to
    // send to, and building it here means the on-wire address and the documented
    // one are the same expression. The full parameter map arrives with the receive
    // half - see the banner at the top of this file for what that still needs.
    oscSurface = std::make_unique<j37::osc::Surface> (
        std::vector<j37::osc::ParameterSlot> {
            { "osc_on",   "osc/on",   0.0f, 1.0f },
            // The note slot is in MIDI numbers, not in "0..1 over one octave":
            // the ring spans three octaves of the selected scale now, so a
            // client that wants the pitch reads the slot's own range (0..127)
            // and multiplies the normalised float by it.
            { "osc_note", "osc/note", 0.0f, 127.0f },
        },
        "/mibox");

    // Four fixed oversampling engines (off / 2x / 4x / 8x). Each owns its own filter
    // state, so switching between them is glitch-free even mid-render, and the
    // host is told the latency of whichever one is active.
    oversamplers.add (new j37::Oversampler (2));       // dummy, factor 1
    oversamplers.add (new j37::Oversampler (2, 2));    // the ratio, not the stage count
    oversamplers.add (new j37::Oversampler (2, 4));
    oversamplers.add (new j37::Oversampler (2, 8));

    for (auto& rack : fxRacks)
        rack = std::make_unique<j37dsp::FxRack>();

    // The A/B slots start as copies of the default state (including chain topology).
    compareSlots[0] = parameters.copyState().createCopy();
    attachChainStateToTree (compareSlots[0]);
    compareSlots[1] = compareSlots[0].createCopy();

    // Cache the raw atomics used by the message-thread dirty-badge poll. APVTS
    // listeners may execute under its parameter lock, so host automation must not
    // invoke processor callbacks from the audio thread.
    const auto& dirtyParameterIDs = parametersTrackedForDirtyBadge();
    dirtyBadgeParameters.reserve (dirtyParameterIDs.size());
    presetParameterSnapshot.reserve (dirtyParameterIDs.size());
    for (const auto* parameterID : dirtyParameterIDs)
    {
        if (auto* value = parameters.getRawParameterValue (parameterID))
        {
            dirtyBadgeParameters.push_back (value);
            presetParameterSnapshot.push_back (value->load (std::memory_order_relaxed));
        }
    }

#if DEBUG
    auditFactoryPresets();
#endif
    lastKnownUiState = captureFullUndoSnapshot();
}

// -----------------------------------------------------------------------------
//  cacheRawParameterPointers: one loop over a static id-to-member table.
//
//  Every cached `*Param` pointer in the header used to be assigned by its own
//  hand-written `parameters.getRawParameterValue ("...")` line in the
//  constructor - ~130 of them, each an opportunity to misspell an id and cache
//  a null that only a dead control would ever reveal. The table below is the
//  one place the id and the member meet; the loop assigns them all, and a miss
//  is named in debug builds.
// -----------------------------------------------------------------------------
void FirstAudioProcessor::cacheRawParameterPointers()
{
    struct CacheEntry { const char* id; std::atomic<float>* FirstAudioProcessor::* member; };

    static const CacheEntry entries[] =
    {
        { "input", &FirstAudioProcessor::inputDbParam },
        { "output", &FirstAudioProcessor::outputDbParam },
        { "bypass", &FirstAudioProcessor::bypassParam },
        { "polarity", &FirstAudioProcessor::polarityParam },
        { "subfund", &FirstAudioProcessor::subFundamentalParam },
        { "stereo_width", &FirstAudioProcessor::widthParam },
        { "tape_type", &FirstAudioProcessor::tapeTypeParam },
        { "speed", &FirstAudioProcessor::speedParam },
        { "drive", &FirstAudioProcessor::driveParam },
        { "bias", &FirstAudioProcessor::biasParam },
        { "oversampling", &FirstAudioProcessor::oversamplingParam },
        { "tone", &FirstAudioProcessor::toneParam },
        { "wow", &FirstAudioProcessor::wowParam },
        { "flutter", &FirstAudioProcessor::flutterParam },
        { "mix", &FirstAudioProcessor::mixParam },
        { "tracks", &FirstAudioProcessor::tracksParam },
        { "character", &FirstAudioProcessor::characterParam },
        { "delta", &FirstAudioProcessor::deltaParam },
        { "delay_time", &FirstAudioProcessor::delayTimeParam },
        { "delay_feedback", &FirstAudioProcessor::delayFeedbackParam },
        { "delay_pingpong", &FirstAudioProcessor::delayPingPongParam },
        { "delay_tone", &FirstAudioProcessor::delayToneParam },
        { "delay_lowcut", &FirstAudioProcessor::delayLowCutParam },
        { "delay_damp", &FirstAudioProcessor::delayDampParam },
        { "st_offset", &FirstAudioProcessor::stOffsetParam },
        { "noise", &FirstAudioProcessor::noiseParam },
        { "noise_lvl", &FirstAudioProcessor::noiseLvlParam },
        { "transport", &FirstAudioProcessor::transportParam },
        { "spindown", &FirstAudioProcessor::spindownParam },
        { "ui_sounds", &FirstAudioProcessor::uiSoundsParam },
        { "language", &FirstAudioProcessor::languageParam },
        { "anti_phase_guard", &FirstAudioProcessor::antiPhaseGuardParam },
        { "osc_on", &FirstAudioProcessor::oscOnParam },
        { "sag", &FirstAudioProcessor::sagParam },
        { "presence", &FirstAudioProcessor::presenceParam },
        { "cabinet", &FirstAudioProcessor::cabinetParam },
        { "amp_bias", &FirstAudioProcessor::ampBiasParam },
        { "preamp", &FirstAudioProcessor::preampParam },
        { "flux", &FirstAudioProcessor::fluxParam },
        { "wear", &FirstAudioProcessor::wearParam },
        { "mechanics", &FirstAudioProcessor::mechanicsParam },
        { "reverb", &FirstAudioProcessor::reverbParam },
        { "reverb_size", &FirstAudioProcessor::reverbSizeParam },
        { "reverb_predelay", &FirstAudioProcessor::reverbPreDelayParam },
        { "reverb_damp", &FirstAudioProcessor::reverbDampParam },
        { "reverb_width", &FirstAudioProcessor::reverbWidthParam },
        { "reverb_lowcut", &FirstAudioProcessor::reverbLowCutParam },
        { "reverb_duck", &FirstAudioProcessor::reverbDuckParam },
        { "reverb_duck_thresh", &FirstAudioProcessor::reverbDuckThreshParam },
        { "di", &FirstAudioProcessor::diParam },
        { "di_load", &FirstAudioProcessor::diLoadParam },
        { "di_transformer", &FirstAudioProcessor::diTransformerParam },
        { "di_pad", &FirstAudioProcessor::diPadParam },
        { "delay_type", &FirstAudioProcessor::delayTypeParam },
        { "distortion", &FirstAudioProcessor::distortionParam },
        { "modern_mode", &FirstAudioProcessor::modernModeParam },
        { "lofi_mode", &FirstAudioProcessor::lofiModeParam },
        { "vinyl", &FirstAudioProcessor::vinylParam },
        { "vinyl_crackle", &FirstAudioProcessor::vinylCrackleParam },
        { "vinyl_rumble", &FirstAudioProcessor::vinylRumbleParam },
        { "vinyl_speed", &FirstAudioProcessor::vinylSpeedParam },
        { "vinyl_dust", &FirstAudioProcessor::vinylDustParam },
        { "vinyl_scratch", &FirstAudioProcessor::vinylScratchParam },
        { "vinyl_warp", &FirstAudioProcessor::vinylWarpParam },
        { "vinyl_electrical", &FirstAudioProcessor::vinylElectricalParam },
        { "vinyl_clicks", &FirstAudioProcessor::vinylClicksParam },
        { "vinyl_generation", &FirstAudioProcessor::vinylGenerationParam },
        { "vinyl_turntable", &FirstAudioProcessor::vinylTurntableParam },
        { "vinyl_cartridge", &FirstAudioProcessor::vinylCartridgeParam },
        { "valve_type", &FirstAudioProcessor::valveTypeParam },
        { "pentode_type", &FirstAudioProcessor::pentodeTypeParam },
        { "triode_type", &FirstAudioProcessor::triodeTypeParam },
        { "transistor_type", &FirstAudioProcessor::transistorTypeParam },
        { "transformer_type", &FirstAudioProcessor::transformerTypeParam },
        { "digital_type", &FirstAudioProcessor::digitalTypeParam },
        { "vinyl_type", &FirstAudioProcessor::vinylTypeParam },
        { "delay_sync", &FirstAudioProcessor::delaySyncParam },
        { "tuning_tonic", &FirstAudioProcessor::tuningTonicParam },
        { "tuning_mode", &FirstAudioProcessor::tuningModeParam },
        { "autotune_amount", &FirstAudioProcessor::autoTuneAmountParam },
        { "autotune_speed", &FirstAudioProcessor::autoTuneSpeedParam },
        { "autotune_range", &FirstAudioProcessor::autoTuneRangeParam },
        { "autotune_octave", &FirstAudioProcessor::autoTuneOctaveParam },
        { "autotune_tolerance", &FirstAudioProcessor::autoTuneToleranceParam },
        { "autotune_gate", &FirstAudioProcessor::autoTuneGateParam },
        { "transient_attack", &FirstAudioProcessor::transientAttackParam },
        { "transient_sustain", &FirstAudioProcessor::transientSustainParam },
        { "transient_mix", &FirstAudioProcessor::transientMixParam },
        { "transient_attack_time", &FirstAudioProcessor::transientAttackTimeParam },
        { "transient_release_time", &FirstAudioProcessor::transientReleaseTimeParam },
        { "neural_mix", &FirstAudioProcessor::neuralMixParam },
        { "ir_mix", &FirstAudioProcessor::irMixParam },
        { "rider_gain", &FirstAudioProcessor::riderGainParam },
        { "rider_target", &FirstAudioProcessor::riderTargetParam },
        { "rider_speed", &FirstAudioProcessor::riderSpeedParam },
        { "rider_range", &FirstAudioProcessor::riderRangeParam },
        { "rider_auto", &FirstAudioProcessor::riderAutoParam },
        { "rider_mode", &FirstAudioProcessor::riderModeParam },
        { "fx_wah", &FirstAudioProcessor::fxWahParam },
        { "fx_bitcrusher", &FirstAudioProcessor::fxBitcrusherParam },
        { "fx_rate_crusher", &FirstAudioProcessor::fxRateCrusherParam },
        { "fx_ring_mod", &FirstAudioProcessor::fxRingModParam },
        { "fx_octaver", &FirstAudioProcessor::fxOctaverParam },
        { "fx_pitch", &FirstAudioProcessor::fxPitchParam },
        { "fx_comb", &FirstAudioProcessor::fxCombParam },
        { "fx_formant", &FirstAudioProcessor::fxFormantParam },
        { "fx_de_harsh", &FirstAudioProcessor::fxDeHarshParam },
        { "fx_de_box", &FirstAudioProcessor::fxDeBoxParam },
        { "fx_mouth_declick", &FirstAudioProcessor::fxMouthDeClickParam },
        { "fx_anti_spike", &FirstAudioProcessor::fxAntiSpikeParam },
        { "fx_de_esser", &FirstAudioProcessor::fxDeEsserParam },
        { "fx_chorus", &FirstAudioProcessor::fxChorusParam },
        { "fx_flanger", &FirstAudioProcessor::fxFlangerParam },
        { "fx_phaser", &FirstAudioProcessor::fxPhaserParam },
        { "fx_tremolo", &FirstAudioProcessor::fxTremoloParam },
        { "fx_vibrato", &FirstAudioProcessor::fxVibratoParam },
        { "fx_rotary", &FirstAudioProcessor::fxRotaryParam },
        { "fx_vocoder", &FirstAudioProcessor::fxVocoderParam },
        { "fx_granular", &FirstAudioProcessor::fxGranularParam },
        { "fx_spectral", &FirstAudioProcessor::fxSpectralParam },
        { "spectral_tilt", &FirstAudioProcessor::spectralTiltParam },
        { "spectral_lowcut", &FirstAudioProcessor::spectralLowCutParam },
        { "spectral_highcut", &FirstAudioProcessor::spectralHighCutParam },
        { "spectral_width", &FirstAudioProcessor::spectralWidthParam },
        { "spectral_freeze", &FirstAudioProcessor::spectralFreezeParam },
        { "fx_stutter", &FirstAudioProcessor::fxStutterParam },
        { "fx_speed", &FirstAudioProcessor::fxSpeedParam },
        { "core_tape_mix", &FirstAudioProcessor::coreTapeMixParam },
        { "core_delay_mix", &FirstAudioProcessor::coreDelayMixParam },
        { "core_dynamics_mix", &FirstAudioProcessor::coreDynamicsMixParam },
        { "core_autotune_mix", &FirstAudioProcessor::coreAutotuneMixParam },
        { "core_space_mix", &FirstAudioProcessor::coreSpaceMixParam },
        { "core_vinyl_mix", &FirstAudioProcessor::coreVinylMixParam },
        { "core_preamp_mix", &FirstAudioProcessor::corePreampMixParam },
        { "core_di_box_mix", &FirstAudioProcessor::coreDiBoxMixParam },
        { "core_amp_cab_mix", &FirstAudioProcessor::coreAmpCabMixParam },
        { "core_rider_mix", &FirstAudioProcessor::coreRiderMixParam },
        { "core_cleanup_mix", &FirstAudioProcessor::coreCleanupMixParam },
        { "core_limiter_mix", &FirstAudioProcessor::coreLimiterMixParam },
        { "core_clipper_mix", &FirstAudioProcessor::coreClipperMixParam },
        { "core_subfund_mix", &FirstAudioProcessor::coreSubfundMixParam },
        { "core_anti_resonant_mix", &FirstAudioProcessor::coreAntiResMixParam },
        { "core_gate_mix", &FirstAudioProcessor::coreGateMixParam },
        { "gate_threshold", &FirstAudioProcessor::gateThresholdParam },
        { "gate_range", &FirstAudioProcessor::gateRangeParam },
        { "gate_hysteresis", &FirstAudioProcessor::gateHysteresisParam },
        { "gate_attack", &FirstAudioProcessor::gateAttackParam },
        { "gate_hold", &FirstAudioProcessor::gateHoldParam },
        { "gate_release", &FirstAudioProcessor::gateReleaseParam },
        { "gate_sc_hpf", &FirstAudioProcessor::gateScHpfParam },
        { "gate_sc_lpf", &FirstAudioProcessor::gateScLpfParam },
        { "gate_lookahead", &FirstAudioProcessor::gateLookaheadParam },
        { "gate_mode", &FirstAudioProcessor::gateModeParam },
        { "gate_flip", &FirstAudioProcessor::gateFlipParam },
        { "core_utility_mix", &FirstAudioProcessor::coreUtilityMixParam },
        { "util_trim", &FirstAudioProcessor::utilTrimParam },
        { "util_pan", &FirstAudioProcessor::utilPanParam },
        { "util_balance", &FirstAudioProcessor::utilBalanceParam },
        { "util_invert_l", &FirstAudioProcessor::utilInvertLParam },
        { "util_invert_r", &FirstAudioProcessor::utilInvertRParam },
        { "util_mono", &FirstAudioProcessor::utilMonoParam },
        { "util_swap_lr", &FirstAudioProcessor::utilSwapLrParam },
        { "util_ms_mode", &FirstAudioProcessor::utilMsModeParam },
        { "util_dc_block", &FirstAudioProcessor::utilDcBlockParam },
        { "core_stereo_control_mix", &FirstAudioProcessor::coreStereoControlMixParam },
        { "stereo_low_width", &FirstAudioProcessor::stereoLowWidthParam },
        { "stereo_mid_width", &FirstAudioProcessor::stereoMidWidthParam },
        { "stereo_high_width", &FirstAudioProcessor::stereoHighWidthParam },
        { "stereo_low_split", &FirstAudioProcessor::stereoLowSplitParam },
        { "stereo_high_split", &FirstAudioProcessor::stereoHighSplitParam },
        { "stereo_bass_mono", &FirstAudioProcessor::stereoBassMonoParam },
        { "stereo_min_corr", &FirstAudioProcessor::stereoMinCorrParam },
        { "stereo_multiband", &FirstAudioProcessor::stereoMultibandParam },
        { "dither_on", &FirstAudioProcessor::ditherOnParam },
        { "dither_bits", &FirstAudioProcessor::ditherBitsParam },
        { "dither_shaping", &FirstAudioProcessor::ditherShapingParam },
        { "dehum_freq", &FirstAudioProcessor::dehumFreqParam },
        { "dehum_harmonics", &FirstAudioProcessor::dehumHarmonicsParam },
        { "dehum_amount", &FirstAudioProcessor::dehumAmountParam },
        { "dehum_depth", &FirstAudioProcessor::dehumDepthParam },
        { "dehum_q", &FirstAudioProcessor::dehumQParam },
        { "dehum_adaptive", &FirstAudioProcessor::dehumAdaptiveParam },
        { "dehum_delta", &FirstAudioProcessor::dehumDeltaParam },
        { "denoise_reduction", &FirstAudioProcessor::denoiseReductionParam },
        { "denoise_sensitivity", &FirstAudioProcessor::denoiseSensitivityParam },
        { "denoise_smooth", &FirstAudioProcessor::denoiseSmoothParam },
        { "denoise_learn", &FirstAudioProcessor::denoiseLearnParam },
        { "denoise_adaptive", &FirstAudioProcessor::denoiseAdaptiveParam },
        { "denoise_delta", &FirstAudioProcessor::denoiseDeltaParam },
        { "core_exciter_mix", &FirstAudioProcessor::coreExciterMixParam },
        { "exciter_freq", &FirstAudioProcessor::exciterFreqParam },
        { "exciter_drive", &FirstAudioProcessor::exciterDriveParam },
        { "exciter_harmonics", &FirstAudioProcessor::exciterHarmonicsParam },
        { "exciter_trim", &FirstAudioProcessor::exciterTrimParam },
        { "exciter_os", &FirstAudioProcessor::exciterOsParam },
        { "core_unmask_mix", &FirstAudioProcessor::coreUnmaskMixParam },
        { "unmask_amount", &FirstAudioProcessor::unmaskAmountParam },
        { "unmask_max_cut", &FirstAudioProcessor::unmaskMaxCutParam },
        { "unmask_sensitivity", &FirstAudioProcessor::unmaskSensitivityParam },
        { "unmask_attack", &FirstAudioProcessor::unmaskAttackParam },
        { "unmask_release", &FirstAudioProcessor::unmaskReleaseParam },
        { "unmask_low_freq", &FirstAudioProcessor::unmaskLowFreqParam },
        { "unmask_high_freq", &FirstAudioProcessor::unmaskHighFreqParam },
        { "unmask_sc_source", &FirstAudioProcessor::unmaskScSourceParam },
        { "unmask_delta", &FirstAudioProcessor::unmaskDeltaParam },
        { "core_vocal_voices_mix", &FirstAudioProcessor::coreVocalVoicesMixParam },
        { "core_master_autoeq_mix", &FirstAudioProcessor::coreMasterAutoEqMixParam },
        { "autoeq_amount", &FirstAudioProcessor::autoEqAmountParam },
        { "autoeq_target", &FirstAudioProcessor::autoEqTargetParam },
        { "autoeq_smooth", &FirstAudioProcessor::autoEqSmoothParam },
        { "autoeq_range", &FirstAudioProcessor::autoEqRangeParam },
        { "autoeq_speed", &FirstAudioProcessor::autoEqSpeedParam },
        { "autoeq_tilt", &FirstAudioProcessor::autoEqTiltParam },
        { "autoeq_learn", &FirstAudioProcessor::autoEqLearnParam },
        { "voices_doubler_mix", &FirstAudioProcessor::voicesDoublerMixParam },
        { "voices_doubler_detune", &FirstAudioProcessor::voicesDoublerDetuneParam },
        { "voices_doubler_delay", &FirstAudioProcessor::voicesDoublerDelayParam },
        { "voices_doubler_voices", &FirstAudioProcessor::voicesDoublerVoicesParam },
        { "voices_harm_mix", &FirstAudioProcessor::voicesHarmMixParam },
        { "voices_harm_mode", &FirstAudioProcessor::voicesHarmModeParam },
        { "voices_harm_interval", &FirstAudioProcessor::voicesHarmIntervalParam },
        { "voices_harm_spread", &FirstAudioProcessor::voicesHarmSpreadParam },
        { "voices_dim_amount", &FirstAudioProcessor::voicesDimAmountParam },
        { "voices_dim_air", &FirstAudioProcessor::voicesDimAirParam },
        { "anti_res_depth", &FirstAudioProcessor::antiResDepthParam },
        { "anti_res_sharpness", &FirstAudioProcessor::antiResSharpnessParam },
        { "anti_res_selectivity", &FirstAudioProcessor::antiResSelectivityParam },
        { "anti_res_low_freq", &FirstAudioProcessor::antiResLowFreqParam },
        { "anti_res_high_freq", &FirstAudioProcessor::antiResHighFreqParam },
        { "anti_res_attack", &FirstAudioProcessor::antiResAttackParam },
        { "anti_res_release", &FirstAudioProcessor::antiResReleaseParam },
        { "anti_res_mode", &FirstAudioProcessor::antiResModeParam },
        { "anti_res_delta", &FirstAudioProcessor::antiResDeltaParam },
        { "limiter_gain", &FirstAudioProcessor::limiterGainParam },
        { "limiter_ceiling", &FirstAudioProcessor::limiterCeilingParam },
        { "limiter_release", &FirstAudioProcessor::limiterReleaseParam },
        { "limiter_lookahead", &FirstAudioProcessor::limiterLookaheadParam },
        { "limiter_mode", &FirstAudioProcessor::limiterModeParam },
        { "clipper_drive", &FirstAudioProcessor::clipperDriveParam },
        { "clipper_ceiling", &FirstAudioProcessor::clipperCeilingParam },
        { "clipper_knee", &FirstAudioProcessor::clipperKneeParam },
        { "clipper_out", &FirstAudioProcessor::clipperOutParam },
        { "clipper_soft_mode", &FirstAudioProcessor::clipperSoftModeParam },
        { "clipper_curve", &FirstAudioProcessor::clipperCurveParam },
    };

    for (const auto& entry : entries)
    {
        auto* value = parameters.getRawParameterValue (entry.id);
        this->*entry.member = value;

        jassert (value != nullptr); // cache table names a parameter that is not registered
    }

    static constexpr std::array<const char*, mibox::saturationFlavorCount> satPrefixes {
        "sat_valve", "sat_pentode", "sat_triode", "sat_transistor",
        "sat_transformer", "sat_fold", "sat_glass", "sat_digital"
    };
    static constexpr std::array<const char*, mibox::saturationFlavorCount> satMixIds {
        "core_sat_valve_mix", "core_sat_pentode_mix", "core_sat_triode_mix",
        "core_sat_transistor_mix", "core_sat_transformer_mix", "core_sat_fold_mix",
        "core_sat_glass_mix", "core_sat_digital_mix"
    };
    for (std::size_t i = 0; i < mibox::saturationFlavorCount; ++i)
    {
        const juce::String pfx (satPrefixes[i]);
        satDriveParams[i] = parameters.getRawParameterValue (pfx + "_drive");
        satBiasParams[i]  = parameters.getRawParameterValue (pfx + "_bias");
        satToneParams[i]  = parameters.getRawParameterValue (pfx + "_tone");
        coreSatMixParams[i] = parameters.getRawParameterValue (satMixIds[i]);
        jassert (satDriveParams[i] != nullptr && satBiasParams[i] != nullptr
                 && satToneParams[i] != nullptr && coreSatMixParams[i] != nullptr);
    }

    static constexpr std::array<const char*, mibox::fxModuleCount> fxMixIds {
        "core_fx_chorus_mix", "core_fx_flanger_mix", "core_fx_phaser_mix",
        "core_fx_tremolo_mix", "core_fx_vibrato_mix", "core_fx_rotary_mix",
        "core_fx_wah_mix", "core_fx_comb_mix", "core_fx_formant_mix",
        "core_fx_spectral_mix", "core_fx_crusher_mix", "core_fx_ring_mod_mix",
        "core_fx_pitch_mix", "core_fx_vocoder_mix", "core_fx_granular_mix"
    };
    for (std::size_t i = 0; i < mibox::fxModuleCount; ++i)
    {
        coreFxMixParams[i] = parameters.getRawParameterValue (fxMixIds[i]);
        jassert (coreFxMixParams[i] != nullptr);
    }

    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::tape)]           = parameters.getRawParameterValue ("core_tape_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::delay)]          = parameters.getRawParameterValue ("core_delay_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::dynamics)]       = parameters.getRawParameterValue ("core_dynamics_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::autotune)]       = parameters.getRawParameterValue ("core_autotune_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::space)]          = parameters.getRawParameterValue ("core_space_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::vinyl)]          = parameters.getRawParameterValue ("core_vinyl_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::preamp)]         = parameters.getRawParameterValue ("core_preamp_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::diBox)]          = parameters.getRawParameterValue ("core_di_box_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::satValve)]       = parameters.getRawParameterValue ("core_sat_valve_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::satPentode)]     = parameters.getRawParameterValue ("core_sat_pentode_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::satTriode)]      = parameters.getRawParameterValue ("core_sat_triode_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::satTransistor)]  = parameters.getRawParameterValue ("core_sat_transistor_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::satTransformer)] = parameters.getRawParameterValue ("core_sat_transformer_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::satFold)]        = parameters.getRawParameterValue ("core_sat_fold_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::satGlass)]       = parameters.getRawParameterValue ("core_sat_glass_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::satDigital)]     = parameters.getRawParameterValue ("core_sat_digital_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::ampCab)]         = parameters.getRawParameterValue ("core_amp_cab_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxChorus)]       = parameters.getRawParameterValue ("core_fx_chorus_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxFlanger)]      = parameters.getRawParameterValue ("core_fx_flanger_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxPhaser)]       = parameters.getRawParameterValue ("core_fx_phaser_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxTremolo)]      = parameters.getRawParameterValue ("core_fx_tremolo_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxVibrato)]      = parameters.getRawParameterValue ("core_fx_vibrato_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxRotary)]       = parameters.getRawParameterValue ("core_fx_rotary_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxWah)]          = parameters.getRawParameterValue ("core_fx_wah_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxComb)]         = parameters.getRawParameterValue ("core_fx_comb_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxFormant)]      = parameters.getRawParameterValue ("core_fx_formant_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxSpectral)]     = parameters.getRawParameterValue ("core_fx_spectral_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxCrusher)]      = parameters.getRawParameterValue ("core_fx_crusher_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxRingMod)]      = parameters.getRawParameterValue ("core_fx_ring_mod_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxPitch)]        = parameters.getRawParameterValue ("core_fx_pitch_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxVocoder)]      = parameters.getRawParameterValue ("core_fx_vocoder_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::fxGranular)]     = parameters.getRawParameterValue ("core_fx_granular_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::rider)]          = parameters.getRawParameterValue ("core_rider_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::cleanup)]        = parameters.getRawParameterValue ("core_cleanup_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::limiter)]        = parameters.getRawParameterValue ("core_limiter_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::clipper)]        = parameters.getRawParameterValue ("core_clipper_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::subfund)]        = parameters.getRawParameterValue ("core_subfund_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::antiResonant)]   = parameters.getRawParameterValue ("core_anti_resonant_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::gate)]           = parameters.getRawParameterValue ("core_gate_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::utility)]        = parameters.getRawParameterValue ("core_utility_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::stereoControl)]  = parameters.getRawParameterValue ("core_stereo_control_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::exciter)]        = parameters.getRawParameterValue ("core_exciter_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::unmask)]         = parameters.getRawParameterValue ("core_unmask_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::vocalVoices)]    = parameters.getRawParameterValue ("core_vocal_voices_autogain");
    coreAutoGainParams[static_cast<std::size_t> (mibox::ModuleKind::masterAutoEq)]   = parameters.getRawParameterValue ("core_master_autoeq_autogain");
    for (auto* p : coreAutoGainParams)
    {
        jassert (p != nullptr);
        juce::ignoreUnused (p);
    }

    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::tape)]           = parameters.getRawParameterValue ("core_tape_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::delay)]          = parameters.getRawParameterValue ("core_delay_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::dynamics)]       = parameters.getRawParameterValue ("core_dynamics_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::autotune)]       = parameters.getRawParameterValue ("core_autotune_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::space)]          = parameters.getRawParameterValue ("core_space_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::vinyl)]          = parameters.getRawParameterValue ("core_vinyl_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::preamp)]         = parameters.getRawParameterValue ("core_preamp_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::diBox)]          = parameters.getRawParameterValue ("core_di_box_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::satValve)]       = parameters.getRawParameterValue ("core_sat_valve_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::satPentode)]     = parameters.getRawParameterValue ("core_sat_pentode_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::satTriode)]      = parameters.getRawParameterValue ("core_sat_triode_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::satTransistor)]  = parameters.getRawParameterValue ("core_sat_transistor_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::satTransformer)] = parameters.getRawParameterValue ("core_sat_transformer_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::satFold)]        = parameters.getRawParameterValue ("core_sat_fold_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::satGlass)]       = parameters.getRawParameterValue ("core_sat_glass_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::satDigital)]     = parameters.getRawParameterValue ("core_sat_digital_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::ampCab)]         = parameters.getRawParameterValue ("core_amp_cab_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxChorus)]       = parameters.getRawParameterValue ("core_fx_chorus_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxFlanger)]      = parameters.getRawParameterValue ("core_fx_flanger_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxPhaser)]       = parameters.getRawParameterValue ("core_fx_phaser_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxTremolo)]      = parameters.getRawParameterValue ("core_fx_tremolo_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxVibrato)]      = parameters.getRawParameterValue ("core_fx_vibrato_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxRotary)]       = parameters.getRawParameterValue ("core_fx_rotary_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxWah)]          = parameters.getRawParameterValue ("core_fx_wah_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxComb)]         = parameters.getRawParameterValue ("core_fx_comb_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxFormant)]      = parameters.getRawParameterValue ("core_fx_formant_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxSpectral)]     = parameters.getRawParameterValue ("core_fx_spectral_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxCrusher)]      = parameters.getRawParameterValue ("core_fx_crusher_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxRingMod)]      = parameters.getRawParameterValue ("core_fx_ring_mod_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxPitch)]        = parameters.getRawParameterValue ("core_fx_pitch_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxVocoder)]      = parameters.getRawParameterValue ("core_fx_vocoder_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::fxGranular)]     = parameters.getRawParameterValue ("core_fx_granular_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::rider)]          = parameters.getRawParameterValue ("core_rider_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::cleanup)]        = parameters.getRawParameterValue ("core_cleanup_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::limiter)]        = parameters.getRawParameterValue ("core_limiter_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::clipper)]        = parameters.getRawParameterValue ("core_clipper_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::subfund)]        = parameters.getRawParameterValue ("core_subfund_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::antiResonant)]   = parameters.getRawParameterValue ("core_anti_resonant_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::gate)]           = parameters.getRawParameterValue ("core_gate_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::utility)]        = parameters.getRawParameterValue ("core_utility_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::stereoControl)]  = parameters.getRawParameterValue ("core_stereo_control_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::exciter)]        = parameters.getRawParameterValue ("core_exciter_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::unmask)]         = parameters.getRawParameterValue ("core_unmask_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::vocalVoices)]    = parameters.getRawParameterValue ("core_vocal_voices_st_link");
    coreStLinkParams[static_cast<std::size_t> (mibox::ModuleKind::masterAutoEq)]   = parameters.getRawParameterValue ("core_master_autoeq_st_link");
    for (auto* p : coreStLinkParams)
    {
        jassert (p != nullptr);
        juce::ignoreUnused (p);
    }

    for (auto& v : spectralCloudBandsDb)
        v.store (-90.0f, std::memory_order_relaxed);
}

#if DEBUG
void FirstAudioProcessor::auditFactoryPresets()
{
    // =======================================================================
    //  The preset audit, run once at construction in debug builds.
    //
    //  The factory presets went wrong twice, in two different ways, and both
    //  produced the same user-visible report ("the presets do not work") with
    //  nothing in a release build to say why:
    //
    //    1. THE NAMES AND THE TABLE DISAGREED. getPresetNames() returned
    //       twenty names for a twenty-six row table, so six rows had no name
    //       and - because the box, the undo label and the badge all index by
    //       POSITION - every name below the gap was attached to the wrong
    //       sound. Nothing crashed; the list simply lied.
    //
    //    2. THE TABLE AND THE PARAMETERS DISAGREED. Fifteen sound-bearing
    //       parameters had no column, so they kept the session's value and
    //       every preset loaded "mostly". See the field block in the table.
    //
    //  Both are compile-time-shaped mistakes - a list length, a set of names,
    //  a set of ids - and both are invisible at runtime by construction. So
    //  they are checked here instead, from the three sources themselves rather
    //  than from a count written down beside them: the names, the table, and
    //  the parameters the processor actually registered. A fourth source of the
    //  same class of bug - a map key naming a parameter that does not exist - is
    //  checked here too, as the keys are collected.
    //
    //  DEBUG only. It is O(presets x parameters) with a ValueTree read per key,
    //  which is nothing to pay for while developing and nothing to pay for at
    //  all in a shipping build.
    // =======================================================================
    static std::atomic<bool> alreadyAudited { false };
    if (alreadyAudited.exchange (true, std::memory_order_acq_rel))
        return;

    const auto names = getPresetNames();
        jassert (names.size() == FactoryPresets::count());

        // A name that is empty, or the same as another, is the same class of bug
        // as a name list that is the wrong length: the box would show two blank
        // entries and the user would have no way to tell which is which. Cheap to
        // check here, invisible from the outside until it happens.
        for (int i = 0; i < names.size(); ++i)
        {
            jassert (names[i].isNotEmpty());

            for (int j = i + 1; j < names.size(); ++j)
                jassert (names[i] != names[j]);
        }

        // The REAL parameter set, from the processor rather than from a list
        // written out beside it: getParameters() is what was registered with the
        // host, and the APVTS member has already built and installed it by the
        // time this constructor body runs.
        //
        //  The layout object is not the source, and asking it is not an option:
        //  JUCE 9's ParameterLayout exposes only add() - its storage vector and
        //  anything that would enumerate it are private - so getParameterIds()
        //  and getParameter() do not exist on it. The cast is to
        //  RangedAudioParameter because that is where the id lives; a parameter
        //  that is not one (a group) has no single id and is skipped, which is
        //  right - the layout registers no groups.
        std::set<juce::String> registered;
        for (const auto* parameter : getParameters())
            if (const auto* ranged = dynamic_cast<const juce::RangedAudioParameter*> (parameter))
                registered.insert (ranged->paramID);

        // Keep the dirty-badge cache complete as well as valid: every registered
        // parameter must be tracked, and every tracked id must resolve in the host
        // parameter set. This debug check catches omissions when new controls land.
        std::set<juce::String> dirtyTracked;
        for (const auto* id : parametersTrackedForDirtyBadge())
        {
            dirtyTracked.insert (id);
            jassert (registered.count (id) != 0);
        }
        jassert (dirtyTracked.size() == parametersTrackedForDirtyBadge().size());
        for (const auto& id : registered)
            jassert (dirtyTracked.count (id) != 0);

        // On the list itself: an empty one would make every check below pass for
        //  the wrong reason, which is the one way a check written this way fails
        //  to fail.
        jassert (! registered.empty());

        // Every id any preset mentions, so the "is every parameter in a preset"
        // pass below can be the complement of this set rather than a second
        // hand-written list that drifts from the first. And every key is
        // checked against the real set as it is collected: a key naming a
        // parameter that does not exist is dropped SILENTLY by
        // applyFactoryPreset()'s getParameter() guard, so the preset loads with
        // that one control left wherever the session had it.
        std::set<juce::String> covered;
        for (int i = 0; i < FactoryPresets::count(); ++i)
            for (const auto& entry : factoryPresetValues (i))
            {
                jassert (registered.count (entry.first) != 0);
                jassert (! FactoryPresets::isSentinelValue (entry.second));
                covered.insert (entry.first);
            }

        // The five parameters a preset deliberately does NOT state, and the
        // reason for each. This list is the point: the check is only useful if
        // it can be satisfied, so the exclusions are named and justified here
        // rather than the check being weakened until it stops failing.
        //
        //   bypass       a preset that silently bypasses the plugin is a trap;
        //               the user asks for that by pressing BYPASS.
        //   delta        the A/B reference tool, a comparison aid and not a
        //               sound the author would want to hand back on a load.
        //   ui_sounds    a panel preference. It is not audio, it never reaches
        //               an output, and a preset is the wrong place to change
        //               how someone's interface feels.
        //   transport    whether the machine is running is the session's
        //               state, not a property of a sound.
        //   spindown     the same argument: it is how the machine STOPS, so
        //               loading a preset with it on would stop the machine for
        //               a user who never asked for that.
        //   transient_*  and neural_mix. All five transient controls default to
        //               their NEUTRAL value (amounts and mix 0, times 2 ms and
        //               120 ms - the detector the stage shipped with), so a
        //               preset that does not state them loads to the stage being
        //               absent, which is exactly what every preset written before
        //               these controls existed intends. Stating them would also
        //               mean every factory preset had to be rewritten, which is
        //               the churn the single-source registries below exist to
        //               avoid.
        //
        // Anything else missing from every preset is a bug, and the jassert
        // says which id by name rather than just failing.
        const std::set<juce::String> intentionallyNotPresettable {
            "bypass", "delta", "ui_sounds", "language", "anti_phase_guard",
            "transport", "spindown",
            "transient_attack", "transient_sustain", "transient_mix",
            "transient_attack_time", "transient_release_time", "neural_mix",
            "ir_mix",
            // OSC is the same KIND of entry as bypass and delta: a listening state
            // rather than a property of a sound. A factory preset that switched the
            // note generator on would surprise every load, and no preset should have
            // to be rewritten to say "the oscillator stays off".
            "osc_on",
            // The rack is NOT excluded, and this is the entry that used to be
            // here. Its 26 controls default to 0 - out of the path rather than a
            // bypass - so leaving them out of a preset is harmless on a fresh
            // session and wrong on every other one: applying such a preset over a
            // session that had FUZZ at 0.8 left FUZZ at 0.8, because no key in the
            // file disagreed. A factory preset has to be deterministic, so every
            // file states the whole rack (all zeros for the presets that do not
            // use it) and check_presets.py keeps them doing it.
            //
            // The same block also held comp_upward with no comma after it, so the
            // two literals either side of it concatenated into one name that is not
            // a parameter: neither key was ever excluded, and the debug audit
            // asserted on them instead. One line, two keys, and the difference
            // between a table that says what it means and one that merely reads
            // right in a diff.
            // (osc_note used to be listed beside it: that id is the OSC surface's
            // note slot, not a plugin parameter - no preset can carry it - so the
            // audit below has nothing to exclude. Naming it in quotes here would
            // make this very list read as if it still did.)
            // GLUE COMP is a property of the MACHINE rather than of a sound, like
            // bypass and delta: it switches the deck's two compressors in or out,
            // and a preset that silently turned them back on would fight a session
            // deliberately running without them. A factory preset leaves the
            // switch where the user put it.
            "core_tape_autogain", "core_delay_autogain", "core_dynamics_autogain", "core_autotune_autogain",
            "core_space_autogain", "core_vinyl_autogain", "core_preamp_autogain", "core_di_box_autogain",
            "core_sat_valve_autogain", "core_sat_pentode_autogain", "core_sat_triode_autogain",
            "core_sat_transistor_autogain", "core_sat_transformer_autogain", "core_sat_fold_autogain",
            "core_sat_glass_autogain", "core_sat_digital_autogain", "core_amp_cab_autogain",
            "core_fx_chorus_autogain", "core_fx_flanger_autogain", "core_fx_phaser_autogain",
            "core_fx_tremolo_autogain", "core_fx_vibrato_autogain", "core_fx_rotary_autogain",
            "core_fx_wah_autogain", "core_fx_comb_autogain", "core_fx_formant_autogain",
            "core_fx_spectral_autogain", "core_fx_crusher_autogain", "core_fx_ring_mod_autogain",
            "core_fx_pitch_autogain", "core_fx_vocoder_autogain", "core_fx_granular_autogain",
            "core_rider_autogain", "core_cleanup_autogain", "core_limiter_autogain", "core_clipper_autogain",
            "core_subfund_autogain", "core_anti_resonant_autogain", "core_gate_autogain",
            "core_utility_autogain", "core_stereo_control_autogain", "core_exciter_autogain",
            "core_unmask_autogain", "core_vocal_voices_autogain", "core_master_autoeq_autogain",
            "ins_comp1_autogain", "ins_comp2_autogain", "ins_filter1_autogain", "ins_filter2_autogain",
            "ins_eq1_autogain", "ins_eq2_autogain",
            "core_tape_st_link", "core_delay_st_link", "core_dynamics_st_link", "core_autotune_st_link",
            "core_space_st_link", "core_vinyl_st_link", "core_preamp_st_link", "core_di_box_st_link",
            "core_sat_valve_st_link", "core_sat_pentode_st_link", "core_sat_triode_st_link",
            "core_sat_transistor_st_link", "core_sat_transformer_st_link", "core_sat_fold_st_link",
            "core_sat_glass_st_link", "core_sat_digital_st_link", "core_amp_cab_st_link",
            "core_fx_chorus_st_link", "core_fx_flanger_st_link", "core_fx_phaser_st_link",
            "core_fx_tremolo_st_link", "core_fx_vibrato_st_link", "core_fx_rotary_st_link",
            "core_fx_wah_st_link", "core_fx_comb_st_link", "core_fx_formant_st_link",
            "core_fx_spectral_st_link", "core_fx_crusher_st_link", "core_fx_ring_mod_st_link",
            "core_fx_pitch_st_link", "core_fx_vocoder_st_link", "core_fx_granular_st_link",
            "core_rider_st_link", "core_cleanup_st_link", "core_limiter_st_link", "core_clipper_st_link",
            "core_subfund_st_link", "core_anti_resonant_st_link", "core_gate_st_link",
            "core_utility_st_link", "core_stereo_control_st_link", "core_exciter_st_link",
            "core_unmask_st_link", "core_vocal_voices_st_link", "core_master_autoeq_st_link",
            "ins_comp1_st_link", "ins_comp2_st_link", "ins_filter1_st_link", "ins_filter2_st_link",
            "ins_eq1_st_link", "ins_eq2_st_link",
            "anti_res_delta",
            "gate_flip",
            "dehum_delta",
            "denoise_learn",
            "denoise_delta",
            "unmask_delta",
            // Modular insert slot parameters (ins_*) are scoped to active PRE/MID/POST
            // insert zones serialized in the chain block rather than fixed columns of the
            // 35 legacy factory presets; user presets and chain presets capture all 304.
            "ins_comp1_thresh", "ins_comp1_ratio", "ins_comp1_attack", "ins_comp1_release",
            "ins_comp1_makeup", "ins_comp1_upward", "ins_comp1_mode", "ins_comp1_mix",
            "ins_comp1_knee", "ins_comp1_sc_hpf", "ins_comp1_lookahead", "ins_comp1_input",
            "ins_comp1_peak_red", "ins_comp1_emphasis", "ins_comp1_opto_limit", "ins_comp1_fet_ratio",
            "ins_comp1_tube_tc", "ins_comp1_bus_ratio", "ins_comp1_bus_attack", "ins_comp1_bus_release",
            "ins_comp1_auto_rel", "ins_comp1_mb_range", "ins_comp1_ott_time",
            "ins_comp1_ott_down", "ins_comp1_ott_low", "ins_comp1_ott_mid", "ins_comp1_ott_high",
            "ins_comp2_thresh", "ins_comp2_ratio", "ins_comp2_attack", "ins_comp2_release",
            "ins_comp2_makeup", "ins_comp2_upward", "ins_comp2_mode", "ins_comp2_mix",
            "ins_comp2_knee", "ins_comp2_sc_hpf", "ins_comp2_lookahead", "ins_comp2_input",
            "ins_comp2_peak_red", "ins_comp2_emphasis", "ins_comp2_opto_limit", "ins_comp2_fet_ratio",
            "ins_comp2_tube_tc", "ins_comp2_bus_ratio", "ins_comp2_bus_attack", "ins_comp2_bus_release",
            "ins_comp2_auto_rel", "ins_comp2_mb_range", "ins_comp2_ott_time",
            "ins_comp2_ott_down", "ins_comp2_ott_low", "ins_comp2_ott_mid", "ins_comp2_ott_high",
            "ins_filter1_cutoff", "ins_filter1_resonance", "ins_filter1_mode", "ins_filter1_mix",
            "ins_filter2_cutoff", "ins_filter2_resonance", "ins_filter2_mode", "ins_filter2_mix",
            "ins_eq1_b1_freq", "ins_eq1_b1_gain", "ins_eq1_b1_q", "ins_eq1_b1_type",
            "ins_eq1_b2_freq", "ins_eq1_b2_gain", "ins_eq1_b2_q", "ins_eq1_b2_type",
            "ins_eq1_b3_freq", "ins_eq1_b3_gain", "ins_eq1_b3_q", "ins_eq1_b3_type",
            "ins_eq1_b4_freq", "ins_eq1_b4_gain", "ins_eq1_b4_q", "ins_eq1_b4_type",
            "ins_eq1_b5_freq", "ins_eq1_b5_gain", "ins_eq1_b5_q", "ins_eq1_b5_type",
            "ins_eq1_b6_freq", "ins_eq1_b6_gain", "ins_eq1_b6_q", "ins_eq1_b6_type",
            "ins_eq1_b7_freq", "ins_eq1_b7_gain", "ins_eq1_b7_q", "ins_eq1_b7_type",
            "ins_eq1_b8_freq", "ins_eq1_b8_gain", "ins_eq1_b8_q", "ins_eq1_b8_type",
            "ins_eq1_b9_freq", "ins_eq1_b9_gain", "ins_eq1_b9_q", "ins_eq1_b9_type",
            "ins_eq1_b10_freq", "ins_eq1_b10_gain", "ins_eq1_b10_q", "ins_eq1_b10_type",
            "ins_eq1_b11_freq", "ins_eq1_b11_gain", "ins_eq1_b11_q", "ins_eq1_b11_type",
            "ins_eq1_b12_freq", "ins_eq1_b12_gain", "ins_eq1_b12_q", "ins_eq1_b12_type",
            "ins_eq1_mix", "ins_eq1_out_gain", "ins_eq2_b1_freq", "ins_eq2_b1_gain",
            "ins_eq2_b1_q", "ins_eq2_b1_type", "ins_eq2_b2_freq", "ins_eq2_b2_gain",
            "ins_eq2_b2_q", "ins_eq2_b2_type", "ins_eq2_b3_freq", "ins_eq2_b3_gain",
            "ins_eq2_b3_q", "ins_eq2_b3_type", "ins_eq2_b4_freq", "ins_eq2_b4_gain",
            "ins_eq2_b4_q", "ins_eq2_b4_type", "ins_eq2_b5_freq", "ins_eq2_b5_gain",
            "ins_eq2_b5_q", "ins_eq2_b5_type", "ins_eq2_b6_freq", "ins_eq2_b6_gain",
            "ins_eq2_b6_q", "ins_eq2_b6_type", "ins_eq2_b7_freq", "ins_eq2_b7_gain",
            "ins_eq2_b7_q", "ins_eq2_b7_type", "ins_eq2_b8_freq", "ins_eq2_b8_gain",
            "ins_eq2_b8_q", "ins_eq2_b8_type", "ins_eq2_b9_freq", "ins_eq2_b9_gain",
            "ins_eq2_b9_q", "ins_eq2_b9_type", "ins_eq2_b10_freq", "ins_eq2_b10_gain",
            "ins_eq2_b10_q", "ins_eq2_b10_type", "ins_eq2_b11_freq", "ins_eq2_b11_gain",
            "ins_eq2_b11_q", "ins_eq2_b11_type", "ins_eq2_b12_freq", "ins_eq2_b12_gain",
            "ins_eq2_b12_q", "ins_eq2_b12_type", "ins_eq2_mix", "ins_eq2_out_gain",
            "ins_eq1_b1_dyn_range", "ins_eq1_b1_dyn_thresh", "ins_eq1_b2_dyn_range", "ins_eq1_b2_dyn_thresh",
            "ins_eq1_b3_dyn_range", "ins_eq1_b3_dyn_thresh", "ins_eq1_b4_dyn_range", "ins_eq1_b4_dyn_thresh",
            "ins_eq1_b5_dyn_range", "ins_eq1_b5_dyn_thresh", "ins_eq1_b6_dyn_range", "ins_eq1_b6_dyn_thresh",
            "ins_eq1_b7_dyn_range", "ins_eq1_b7_dyn_thresh", "ins_eq1_b8_dyn_range", "ins_eq1_b8_dyn_thresh",
            "ins_eq1_b9_dyn_range", "ins_eq1_b9_dyn_thresh", "ins_eq1_b10_dyn_range", "ins_eq1_b10_dyn_thresh",
            "ins_eq1_b11_dyn_range", "ins_eq1_b11_dyn_thresh", "ins_eq1_b12_dyn_range", "ins_eq1_b12_dyn_thresh",
            "ins_eq2_b1_dyn_range", "ins_eq2_b1_dyn_thresh", "ins_eq2_b2_dyn_range", "ins_eq2_b2_dyn_thresh",
            "ins_eq2_b3_dyn_range", "ins_eq2_b3_dyn_thresh", "ins_eq2_b4_dyn_range", "ins_eq2_b4_dyn_thresh",
            "ins_eq2_b5_dyn_range", "ins_eq2_b5_dyn_thresh", "ins_eq2_b6_dyn_range", "ins_eq2_b6_dyn_thresh",
            "ins_eq2_b7_dyn_range", "ins_eq2_b7_dyn_thresh", "ins_eq2_b8_dyn_range", "ins_eq2_b8_dyn_thresh",
            "ins_eq2_b9_dyn_range", "ins_eq2_b9_dyn_thresh", "ins_eq2_b10_dyn_range", "ins_eq2_b10_dyn_thresh",
            "ins_eq2_b11_dyn_range", "ins_eq2_b11_dyn_thresh", "ins_eq2_b12_dyn_range", "ins_eq2_b12_dyn_thresh",
    };

        for (const auto& id : registered)
            jassert (covered.count (id) != 0
                  || intentionallyNotPresettable.count (id) != 0);

        // THE LOAD ITSELF, exercised: apply each preset and re-read what landed in
        // the tree. Every listed key must come back equal to the file's value and
        // nothing may throw. This is the objective half of "presets don't work":
        // the apply path (values -> tree -> replaceState) runs here against the
        // real engine, so a broken round-trip is a named key on the console rather
        // than a user's impression. It runs in the constructor, before any editor
        // exists; afterwards the "no preset loaded" state is put back, so the host
        // state lands on top of a clean tree, not on the last audited preset.
        {
            // A FRESH snapshot per preset: replaceState installs a new tree object,
            // so build a key->value map once per preset instead of copying and
            // linearly scanning the whole ValueTree for every key.
            const auto idProperty = juce::Identifier ("id");
            const auto valueProperty = juce::Identifier ("value");

            const auto initialState = parameters.copyState().createCopy();
            const auto initialChain = getChainState();

            for (int i = 0; i < FactoryPresets::count(); ++i)
            {
                applyFactoryPreset (i);

                const auto state = parameters.copyState();
                std::map<juce::String, float> landedByKey;
                for (int c = 0; c < state.getNumChildren(); ++c)
                {
                    const auto child = state.getChild (c);
                    if (child.hasProperty (idProperty))
                        landedByKey[child.getProperty (idProperty).toString()]
                            = static_cast<float> (child.getProperty (valueProperty));
                }

                for (const auto& entry : factoryPresetValues (i))
                {
                    const auto it = landedByKey.find (entry.first);
                    const auto landed = (it != landedByKey.end())
                                            ? it->second
                                            : std::numeric_limits<float>::quiet_NaN();
                    if (! juce::approximatelyEqual (landed, entry.second))
                        DBG ("[presets] preset " << i << " key " << entry.first
                             << ": wanted " << entry.second << ", tree holds " << landed);
                }
            }

            // Restore the untouched initial default state and chain after auditing.
            parameters.replaceState (initialState);
            setChainState (initialChain);
            lastPresetIndex.store (-1, std::memory_order_relaxed);
            markPresetClean ({});
            undoManager.clearUndoHistory();
            lastKnownUiState = captureFullUndoSnapshot();
        }
}
#endif
FirstAudioProcessor::~FirstAudioProcessor()
{
    // The second half of the teardown window: a host that closes a project
    // destroys the editor and then this object, and either one can be where it
    // stops. The watchdog is shared, so one already armed by the editor is not
    // restarted here - it just keeps its clock.
    auto& guard = j37diag::shutdownWatchdog();

    if (j37diag::enabled())
        j37diag::recordThread (j37diag::ThreadSlot::message);

    guard.arm();
    guard.phase ("processor dtor: stop the timer");
    stopTimer();

    // What the callback did while it ran. Written here, once, on the message
    // thread, from counters the audio thread only ever incremented: a session
    // whose sound was wrong can now say whether the engine was overrunning its
    // own blocks or handing the host non-finite samples, and neither answer was
    // available anywhere before.
    if (j37diag::enabled())
    {
        const auto audio = j37diag::audioReportText();

        if (! audio.empty())
            j37diag::note (audio);
    }

    guard.phase ("processor dtor: done");
    guard.disarm();
}

//==============================================================================
//  OSC: the ring's note, and what goes on the wire with it.
//
//  Both are MESSAGE-thread calls - the editor's timer is the only caller - and
//  neither can touch the audio thread with anything but an atomic. That is the
//  whole reason these two are here rather than in the editor: the note is the
//  engine's state and the packet is the module's, so both belong with the object
//  that outlives the window that asked for them.
//
//  The engine steps the same ball itself when no editor exists (advanceOscBall in
//  ProcessorSignalPath.cpp), which is why the sector is kept here beside the
//  note: it is the handoff between the two clocks, and it has to survive the
//  window that wrote it.
//==============================================================================
void FirstAudioProcessor::setOscNote (int midiNote, bool retrigger, float impactGain) noexcept
{
    const auto note = juce::jlimit (0, 127, midiNote);
    oscNoteMidi.store (note, std::memory_order_relaxed);

    // The wall hit's speed becomes the note's level here rather than in the audio
    // callback: the mapping is OscBall's, so the editor and the engine cannot use
    // two different curves for the same impact.
    oscImpactGain.store (juce::jlimit (0.05f, 2.0f, impactGain), std::memory_order_relaxed);

    // Keep the ball's place with the note. While the panel is open this is how a
    // hit becomes the engine's starting sector when the window closes; a note that
    // is not in the current key's register leaves the sector alone.
    if (const auto sector = j37::scale::ringSectorOfNote (getTuningTonic(), getTuningMode(), note);
        sector >= 0)
        oscSector.store (sector, std::memory_order_relaxed);

    // A counter, not a flag: the audio thread compares it with what it saw at the
    // last block, so two hits inside one block both count and neither can be lost
    // to a read that happens between the write and the flag's reset.
    if (retrigger)
        oscPulse.fetch_add (1, std::memory_order_relaxed);
}

void FirstAudioProcessor::publishOscState (bool noteChanged)
{
    if (oscSurface == nullptr || oscOnParam == nullptr)
        return;

    const auto on = oscOnParam->load() >= 0.5f;

    // A wall hit only matters while the module is running - with the switch off the
    // ball freezes and nothing is generated, so publishing a note would be a message
    // about a sound nobody is making. The switch itself is the exception in the
    // other direction: the OFF packet is the one a client most needs to receive, so
    // it is sent whatever the state is.
    if (noteChanged && ! on)
        return;

    const auto slot = noteChanged ? oscSlotNote : oscSlotOn;
    const auto normalised = noteChanged
                              ? static_cast<float> (oscNoteMidi.load (std::memory_order_relaxed)) / 127.0f
                              : (on ? 1.0f : 0.0f);

    const auto message = oscSurface->feedback (slot, normalised);

    // feedback() returns an empty message for a slot it does not hold or a value
    // it cannot state. Sending nothing is the right answer to both, and an empty
    // address here would encode as a packet no client could route.
    if (message.address.empty())
        return;

    const auto packet = j37::osc::encode (message);

    if (packet.empty())
        return;

    // Fire-and-forget, from a socket that was never bound: write() caches the
    // address lookup after the first call, so the steady state is one sendto().
    juce::ignoreUnused (oscSocket.write ("127.0.0.1", oscSendPort,
                                         packet.data(), static_cast<int> (packet.size())));
}


//==============================================================================
const juce::String FirstAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool FirstAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool FirstAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool FirstAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double FirstAudioProcessor::getTailLengthSeconds() const
{
    if (bypassParam != nullptr && bypassParam->load (std::memory_order_relaxed) >= 0.5f)
        return 0.0;

    const auto mutedCore = mutedCoreMask.load (std::memory_order_acquire);
    const auto isCoreUnmuted = [mutedCore] (const std::atomic<float>* mixPtr,
                                            mibox::ModuleKind kind) noexcept -> bool
    {
        if ((mutedCore & (std::uint64_t { 1 } << static_cast<unsigned> (kind))) != 0u)
            return false;
        return mixPtr == nullptr || mixPtr->load (std::memory_order_relaxed) > 0.01f;
    };

    const bool spaceTail = reverbParam != nullptr
                           && reverbParam->load (std::memory_order_relaxed) > 1.0e-4f
                           && isCoreUnmuted (coreSpaceMixParam, mibox::ModuleKind::space);
    const bool delayTail = delayFeedbackParam != nullptr
                           && delayFeedbackParam->load (std::memory_order_relaxed) > 1.0e-4f
                           && isCoreUnmuted (coreDelayMixParam, mibox::ModuleKind::delay);
    const bool vinylTail = vinylParam != nullptr
                           && vinylParam->load (std::memory_order_relaxed) > 1.0e-4f
                           && isCoreUnmuted (coreVinylMixParam, mibox::ModuleKind::vinyl);
    if (spaceTail || delayTail || vinylTail)
        return 30.0;

    const bool hasInserts = insertRackEngine.hasActivePre()
                            || insertRackEngine.hasActiveMid()
                            || insertRackEngine.hasActivePost();
    const bool mainMixActive = mixParam == nullptr
                               || mixParam->load (std::memory_order_relaxed) > 1.0e-4f;
    if (! mainMixActive && ! hasInserts)
        return 0.0;

    return 2.0;
}

int FirstAudioProcessor::getNumPrograms()
{
    return 1;
}

int FirstAudioProcessor::getCurrentProgram()
{
    return 0;
}

void FirstAudioProcessor::setCurrentProgram (int)
{
}

const juce::String FirstAudioProcessor::getProgramName (int)
{
    return {};
}

void FirstAudioProcessor::changeProgramName (int, const juce::String&)
{
}

//==============================================================================
void FirstAudioProcessor::prepareToPlay (double sampleRateToUse, int samplesPerBlock)
{
    //  The stream is starting again, so the teardown releaseResources() armed the
    //  watchdog for is not coming: a host that stopped the plugin only to
    //  reconfigure it - a device or rate change - would otherwise leave a watch
    //  running that reports a false stall the next time the message thread is busy
    //  for two seconds. This is the other end of that arm.
    j37diag::shutdownWatchdog().disarm();

    sampleRate = static_cast<float> (sampleRateToUse);

    prepareOscillatorAndOversampling (sampleRateToUse, samplesPerBlock);
    // All 64 per-sample smoothers run on sampleClock at the active engine rate;
    // resetSampleRateDependentState() times and seeds them once the factor is set.

    resetPreparedMachineState();

    resetPreparedTapeState();
    prepareRateDependentPlaybackState (sampleRateToUse, samplesPerBlock);
    resetPreparedSignalStages (sampleRateToUse);
    masterChainGraph.prepare (sampleRateToUse, juce::jmax (1, samplesPerBlock), 2);
    modulationEngine.prepare (sampleRateToUse);
    antiResonantProcessor.prepare (sampleRateToUse);
    dehumProcessor.prepare (sampleRateToUse);
    dehumDryScratch.setSize (2, juce::jmax (1, samplesPerBlock), false, true, true);
    autoGainPreScratch.setSize (2, juce::jmax (1, samplesPerBlock * 8), false, true, true);
    autoGainPreScratch.clear();
    bypassDelayRing.setSize (2, 32768, false, true, true);
    bypassDelayRing.clear();
    bypassDelayWritePos = 0;
    prepareModuleAutoGains (sampleRateToUse,
                            static_cast<double> (sampleRateToUse * oversamplingRateFactor));
    spectralDenoiseProcessor.prepare (sampleRateToUse);
    spectralBlurProcessor.prepare (sampleRateToUse);
    spectralBlurWasActive = false;
    antiResWasActive = false;
    dehumWasActive = false;
    spectralDenoiseWasActive = false;
    exciterWasActive = false;
    unmaskWasActive = false;
    vocalVoicesWasActive = false;
    publishedSpectralLatencySamples.store (0, std::memory_order_release);
    for (auto& v : spectralCloudBandsDb)
        v.store (-90.0f, std::memory_order_relaxed);
    exciterProcessor.prepare (sampleRateToUse);
    unmaskProcessor.prepare (sampleRateToUse);
    vocalDoubler.prepare (sampleRateToUse);
    vocalHarmony.prepare (sampleRateToUse);
    vocalDimension.prepare (sampleRateToUse);
    masterAutoEqProcessor.prepare (sampleRateToUse);
    masterAutoEqWasActive = false;
    publishedAutoEqLatencySamples.store (0, std::memory_order_release);
    referenceAb.prepare (sampleRateToUse, 0);
    referenceFadeTailSamples = 0;
    const auto capFrames = static_cast<std::size_t> (
        std::clamp (static_cast<double> (sampleRateToUse) * 6.0, 48000.0, 576000.0));
    assistantCaptureL.assign (capFrames, 0.0f);
    assistantCaptureR.assign (capFrames, 0.0f);
    assistantCaptureWritePos = 0;
    assistantCaptureCount.store (0, std::memory_order_release);
    assistantCapturing.store (false, std::memory_order_release);

    const bool limiterActive = ((mutedCoreMask.load (std::memory_order_acquire)
                                 & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::limiter))) == 0u)
                               && (coreLimiterMixParam == nullptr
                                   || coreLimiterMixParam->load (std::memory_order_relaxed) > 0.01f);
    const float lookMs = limiterLookaheadParam != nullptr
                             ? juce::jlimit (0.0f, 5.0f, limiterLookaheadParam->load (std::memory_order_relaxed))
                             : 1.5f;
    const int limSessionLat = limiterActive
                                  ? j37dsp::LimiterProcessor::lookaheadSamplesFor (sampleRateToUse, lookMs)
                                  : 0;
    publishedLimiterLatencySamples.store (limSessionLat, std::memory_order_release);
    lastPublishedLimiterActive = limiterActive;
    const bool gateActive = ((mutedCoreMask.load (std::memory_order_acquire)
                              & (std::uint64_t { 1 } << static_cast<unsigned> (mibox::ModuleKind::gate))) == 0u)
                            && (coreGateMixParam == nullptr
                                || coreGateMixParam->load (std::memory_order_relaxed) > 0.01f);
    const float gateLookMs = gateLookaheadParam != nullptr
                                 ? juce::jlimit (0.0f, 10.0f, gateLookaheadParam->load (std::memory_order_relaxed))
                                 : 0.0f;
    const int gateSessionLat = gateActive
                                   ? j37dsp::GateProcessor::lookaheadSamplesFor (sampleRateToUse, gateLookMs)
                                   : 0;
    publishedGateLatencySamples.store (gateSessionLat, std::memory_order_release);
    lastPublishedGateActive = gateActive;
    publishedAntiResLatencySamples.store (0, std::memory_order_release);
    publishedDenoiseLatencySamples.store (0, std::memory_order_release);
    dehumTrackedHzPublished.store (dehumFreqParam != nullptr ? dehumFreqParam->load (std::memory_order_relaxed) : 50.0f,
                                   std::memory_order_relaxed);
    denoiseProfileLearnedPublished.store (false, std::memory_order_relaxed);
    publishedExciterLatencySamples.store (0, std::memory_order_release);
    for (auto& g : unmaskBandCutsPublished)
        g.store (0.0f, std::memory_order_relaxed);
    unmaskSidechainActivePublished.store (false, std::memory_order_relaxed);
    reverbDuckGainPublished.store (1.0f, std::memory_order_relaxed);
    publishReportedLatency();
    AudioProcessor::setLatencySamples (requestedLatencySamples.load (std::memory_order_acquire));
}

void FirstAudioProcessor::prepareOscillatorAndOversampling (double sampleRateToUse,
                                                            int samplesPerBlock)
{
    // The OSC voice is tuned at the engine rate. Preparing it here clears any
    // tail from the previous session before the first block at the new rate.
    oscVoice.prepare (sampleRateToUse);
    oscGate = 0.0f;
    oscSeenPulse = oscPulse.load (std::memory_order_relaxed);

    const auto requestedOversampling = oversamplingParam != nullptr
        ? static_cast<OversamplingFactor> (static_cast<int> (oversamplingParam->load()))
        : currentOversampling;
    const auto preparedBlockSize = juce::jmax (1, samplesPerBlock);
    prepareOversamplingStages (sampleRateToUse, preparedBlockSize);
    setOversamplingFactor (requestedOversampling, preparedBlockSize);
}

void FirstAudioProcessor::prepareRateDependentPlaybackState (double sampleRateToUse,
                                                             int samplesPerBlock)
{
    for (auto& stage : irStages)
        stage.reset();
    prepareRateDependentBuffers (sampleRateToUse, samplesPerBlock);
    transport.prepare (static_cast<double> (sampleRate) * oversamplingRateFactor);
}

void FirstAudioProcessor::resetPreparedTapeState()
{
    hystL.fill (0.0f);
    hystR.fill (0.0f);
    highFreqL.fill (0.0f);
    highFreqR.fill (0.0f);
    hissLowPassL = hissLowPassR = 0.0f;
    wowPhaseL = wowPhaseR = flutterPhaseL = flutterPhaseR = 0.0f;
    previousTone = previousCharacter = -1.0f;
    toneLpAc = 0.0f;
    toneShelfSplit.fill (0.0f);
    headGapHz = 24000.0f;
    preDriveGain = flutterScale = 1.0f;
    autoTuneCorrectionSmoothed.fill (1.0f);
    autoTuneGateOpen.fill (false);
    autoTuneLastPeriodHint.fill (0);
    for (auto& delay : autoTuneInputDelays)
        delay.reset();
    for (auto& corrector : correctors)
        corrector.reset();
    resetSampleRateDependentState();
}

void FirstAudioProcessor::resetPreparedSignalStages (double sampleRateToUse)
{
    // The delay's damping is tied to the machine's own low-pass so a dark tape
    // gives dark repeats without a second control to keep in sync.
    delayDampCoefficient = juce::jlimit (0.02f, 0.9f, toneLpAc + 0.08f);

    // The new stages' state. Everything that carries signal history has to start
    // clean on a rate change or the first block carries a stale tail - which for a
    // reverb means an audible burst of the previous session's room.
    inputStageL.reset();
    inputStageR.reset();
    tapeConditionL.reset();
    tapeConditionR.reset();
    vinylL.reset();
    vinylR.reset();

    // The DI's own smoother starts from the value the parameter restores, so a
    // session saved with the box engaged does not spend its first 20 ms sliding
    // into it.
    diSmoothed.setCurrentAndTargetValue (diParam != nullptr ? diParam->load() : 0.0f);
    diLoadSmoothed.setCurrentAndTargetValue (diLoadParam != nullptr ? diLoadParam->load() : 0.0f);
    diTransformerSmoothed.setCurrentAndTargetValue (diTransformerParam != nullptr
                                                        ? diTransformerParam->load() : 0.0f);

    // Reseeded rather than zeroed: zero is a degenerate LCG state, and the two
    // channels get different seeds so their clock noise is uncorrelated - sharing
    // one would put the BBD buzz in the centre of the image.
    bbdNoiseStateL = 0x85ebca6bu;
    bbdNoiseStateR = 0xc2b2ae35u;
    bbdLowL = bbdLowR = 0.0f;
    lofiLowL = lofiLowR = 0.0f;
    lofiHoldL = lofiHoldR = 0.0f;
    loFiHoldClock.reset();
    wearModulation = 0.0f;

    // The room starts empty per oversampling slot (allocated in prepareOversamplingStages).
    // Its active tank is reset in setOversamplingFactor().

    // The vinyl stage's generator gets its own seed, separate from the tape hiss,
    // so the two noise sources are uncorrelated.
    vinylNoiseState = 0x9e3779b9u;

    // The tape noise generator is a per-instance LCG so that every plugin instance
    // and every render pass is deterministic, rather than sharing one thread_local
    // stream whose content would depend on how many instances happen to exist.
    noiseState = 0x1b873593u;

    // The anti-phase guard starts neutral: no correction, and an energy floor that
    // keeps a silent opening passage from dividing by nothing.
    antiPhaseProduct = 0.0f;
    antiPhaseCorrection = 0.0f;
    antiPhaseProductMagnitude = 1.0e-3f;
    antiPhaseAmount.store (0.0f, std::memory_order_relaxed);

    const auto activeEngineRate = sampleRateToUse * static_cast<double> (oversamplingRateFactor);

    // The per-band guard is prepared at the engine's rate here - the crossovers'
    // coefficients and the envelope's pole are both functions of it - and reset
    // so the first block after a rate change does not start with a stale filter.
    antiPhaseGuard.prepare (activeEngineRate);
    antiPhaseGuard.reset();

    harmonicAnalyser.reset();
    evenHarmonicRatio.store (0.0f, std::memory_order_relaxed);
    oddHarmonicRatio.store (0.0f, std::memory_order_relaxed);

    // Loudness metering runs inside processTapeEngine at the engine rate. The
    // K-weighting filters are built from the active engine rate here.
    outputLoudness.prepare (activeEngineRate);
    outputLoudness.reset();
    inputLoudness.prepare (activeEngineRate);
    inputLoudness.reset();
    vuAverage = 0.0f;
    inputVuAverage = 0.0f;

    resetModuleAutoGains();
}

void FirstAudioProcessor::prepareModuleAutoGains (double hostSampleRate, double engineRate) noexcept
{
    const auto isSessionRateKind = [] (mibox::ModuleKind kind) noexcept -> bool
    {
        return kind == mibox::ModuleKind::antiResonant
               || kind == mibox::ModuleKind::fxSpectral
               || kind == mibox::ModuleKind::exciter
               || kind == mibox::ModuleKind::unmask
               || kind == mibox::ModuleKind::vocalVoices
               || kind == mibox::ModuleKind::masterAutoEq;
    };

    for (std::size_t i = 0; i < mibox::coreKindCount; ++i)
    {
        const auto kind = static_cast<mibox::ModuleKind> (i);
        coreAutoGain[i].prepare (isSessionRateKind (kind) ? hostSampleRate : engineRate);
        coreStereoLink[i].prepare (isSessionRateKind (kind) ? hostSampleRate : engineRate);
    }
    tapePlaybackAutoGain.prepare (engineRate);
    ampCabNeuralAutoGain.prepare (engineRate);
    ampCabIrAutoGain.prepare (engineRate);
    cleanupSessionAutoGain.prepare (hostSampleRate);
    tapePlaybackStereoLink.prepare (engineRate);
    ampCabNeuralStereoLink.prepare (engineRate);
    ampCabIrStereoLink.prepare (engineRate);
    cleanupSessionStereoLink.prepare (hostSampleRate);
}

void FirstAudioProcessor::resetModuleAutoGains() noexcept
{
    for (auto& ag : coreAutoGain)
        ag.reset();
    for (auto& sl : coreStereoLink)
        sl.reset();
    tapePlaybackAutoGain.reset();
    ampCabNeuralAutoGain.reset();
    ampCabIrAutoGain.reset();
    cleanupSessionAutoGain.reset();
    tapePlaybackStereoLink.reset();
    ampCabNeuralStereoLink.reset();
    ampCabIrStereoLink.reset();
    cleanupSessionStereoLink.reset();
}

void FirstAudioProcessor::resetPreparedMachineState()
{
    inputPeakLevel.store (0.0f, std::memory_order_relaxed);
    inputRmsLevel.store (0.0f, std::memory_order_relaxed);
    inputPeakDb.store (-70.0f, std::memory_order_relaxed);
    inputRmsDb.store (-70.0f, std::memory_order_relaxed);
    inputLufs.store (-70.0f, std::memory_order_relaxed);
    inputVuDb.store (-70.0f, std::memory_order_relaxed);
    inputCombinedDb.store (-70.0f, std::memory_order_relaxed);
    inputClipping.store (false, std::memory_order_relaxed);
    outputPeakLevel.store (0.0f, std::memory_order_relaxed);
    outputRmsLevel.store (0.0f, std::memory_order_relaxed);
    outputPeakDb.store (-70.0f, std::memory_order_relaxed);
    outputRmsDb.store (-70.0f, std::memory_order_relaxed);
    outputLufs.store (-70.0f, std::memory_order_relaxed);
    outputVuDb.store (-70.0f, std::memory_order_relaxed);
    outputCombinedDb.store (-70.0f, std::memory_order_relaxed);
    outputClipping.store (false, std::memory_order_relaxed);
    inputGainReductionDb.store (0.0f, std::memory_order_relaxed);
    outputGainReductionDb.store (0.0f, std::memory_order_relaxed);
    inputCompressorActivity.store (0.0f, std::memory_order_relaxed);
    outputCompressorActivity.store (0.0f, std::memory_order_relaxed);
    compressorActivity.store (0.0f, std::memory_order_relaxed);
    transportDrift.store (0.5f, std::memory_order_relaxed);
    harmonicCharacter.store (0.0f, std::memory_order_relaxed);
    bypassActive.store (false, std::memory_order_relaxed);
}

void FirstAudioProcessor::prepareOversamplingStages (double sampleRateToUse, int preparedBlockSize)
{
    //  Prepare every oversampler AND every rate-dependent stage once, here, for
    //  every factor. This is the allocation point for the whole oversampling
    //  switch: processBlock later only selects a slot, so pressing OVERSAMPLING
    //  no longer calls CorrectorStage::prepare, IrStage::prepare, DattorroRoom::prepare,
    //  FxRack::prepare, or RepitchStage::prepare on the audio thread.
    for (int slot = 0; slot < static_cast<int> (oversamplingFactorCount); ++slot)
    {
        const auto factor = 1 << slot; // 1, 2, 4, 8 - the order of `oversamplers`
        const auto engineRate = sampleRateToUse * static_cast<double> (factor);
        const auto engineBlock = preparedBlockSize * factor;

        if (auto* oversampler = oversamplers[slot])
        {
            oversampler->initProcessing (static_cast<size_t> (preparedBlockSize));
            oversampler->reset();
        }

        auto& corrector = correctors[static_cast<std::size_t> (slot)];
        corrector.prepare (engineRate, 2);

        irStages[static_cast<std::size_t> (slot)].prepare (
            { engineRate, static_cast<juce::uint32> (engineBlock), 2 });

        reverbs[static_cast<std::size_t> (slot)].prepare (engineRate);
        riderProcessors[static_cast<std::size_t> (slot)].prepare (engineRate);
        limiterProcessors[static_cast<std::size_t> (slot)].prepare (engineRate);
        clipperProcessors[static_cast<std::size_t> (slot)].prepare (engineRate);
        gateProcessors[static_cast<std::size_t> (slot)].prepare (engineRate);
        utilityProcessors[static_cast<std::size_t> (slot)].prepare (engineRate);
        stereoControlProcessors[static_cast<std::size_t> (slot)].prepare (engineRate);
        ditherProcessors[static_cast<std::size_t> (slot)].reset();
        if (fxRacks[static_cast<std::size_t> (slot)] != nullptr)
            fxRacks[static_cast<std::size_t> (slot)]->prepare (engineRate);

        repitchStages[static_cast<std::size_t> (slot)].prepare (engineRate);

        for (auto& tracker : autoTuneTrackers[static_cast<std::size_t> (slot)])
            tracker.prepare (engineRate);

        //  The alignment delay is the tracker's own group delay, taken from the
        //  rate that tracker ended up analysing at rather than from the nominal
        //  12 kHz. The tracker's window is stated in seconds, so the delay is the
        //  same 42.7 ms at every analysis rate; it is the frame count that follows
        //  the rounded decimation, and this is what converts it to engine frames.
        autoTuneInputDelays[static_cast<std::size_t> (slot)].prepare (
            engineRate, 2,
            AutoTuneInputDelay::detectorDelaySeconds (
                autoTuneTrackers[static_cast<std::size_t> (slot)][0].analysisRateHz()));
    }
}

void FirstAudioProcessor::prepareRateDependentBuffers (double sampleRateToUse, int samplesPerBlock)
{
    // The noise print, if one is loaded, is converted to this rate HERE - a
    // prepare may allocate, an audio callback may not - and the print stays in
    // its decoded form so a later rate switch costs arithmetic rather than
    // another read of the file.
    noiseLoader.prepare (sampleRateToUse);
    masteringMeter.prepare (sampleRateToUse);
    postFxScratch.setSize (2, juce::jmax (1, samplesPerBlock * 8), false, true, true);
    postFxScratch.clear();
    bypassDryScratch.setSize (2, juce::jmax (1, samplesPerBlock * 8), false, true, true);
    bypassDryScratch.clear();
    machineDryScratch.setSize (2, juce::jmax (1, samplesPerBlock * 8), false, true, true);
    machineDryScratch.clear();

    // Per-channel DC-blocker state: AC coupling restarts from zero after a rate
    // change, exactly like the analogue coupling capacitors do on power-up.
    dcBlockXState.fill (0.0f);
    dcBlockYState.fill (0.0f);

    const double maxEngineRate = juce::jmax (44100.0, sampleRateToUse) * 8.0;
    const int maxDelaySamples = static_cast<int> (std::ceil (1.0 * maxEngineRate)) + 4;
    delayBufferLength = juce::jmax (4, maxDelaySamples);
    delayBuffer.setSize (juce::jmax (1, juce::jmin (2, getTotalNumOutputChannels())),
                         delayBufferLength, false, true, true);
    delayBuffer.clear();
    delayWritePosition = 0;
    delayToneLpState.fill (0.0f);
    delayHpXState.fill (0.0f);
    delayHpYState.fill (0.0f);
    delayFeedbackDampState.fill (0.0f);
    delayToneCurrent = 0.5f;
    delayFeedbackHpRCurrent = 0.99f;

    // The offset buffer is a fixed short window - a few hundred microseconds is far
    // more than the tens the control asks for - so it is a plain array, not an
    // allocation.
    stOffsetBuffer.reset();
}

void FirstAudioProcessor::resetControlSmoothers (double engineRate, bool preserveCurrentValues)
{
    const double rate = juce::jmax (1.0, engineRate);

    // Every per-sample smoother advances on `sampleClock`, which steps once per
    // engine frame inside `processTapeEngine`. Timing all of them at `engineRate`
    // keeps every ramp duration accurate in seconds across host rates and 1x..8x
    // oversampling, and guarantees none stay at SmoothedValue's default 0-step jump.
    constexpr double controlRampSeconds = 0.02;
    constexpr double bypassRampSeconds = 0.01;
    constexpr double formulaSwitchSeconds = 0.15;
    constexpr double transportGateSeconds = 0.75;

    struct SmootherSpec
    {
        SampleSmoother* smoother;
        double seconds;
    };

    const SmootherSpec specs[] =
    {
        { &inputGainSmoothed, controlRampSeconds },
        { &outputGainSmoothed, controlRampSeconds },
        { &mixSmoothed, controlRampSeconds },
        { &widthSmoothed, controlRampSeconds },
        { &bypassSmoothed, bypassRampSeconds },
        { &deltaListenSmoothed, controlRampSeconds },
        { &toneShelfGainSmoothed, controlRampSeconds },
        { &toneShelfBoostSmoothed, controlRampSeconds },
        { &preDriveGainSmoothed, controlRampSeconds },
        { &shaperDriveSmoothed, controlRampSeconds },
        { &shaperAsymmetrySmoothed, controlRampSeconds },
        { &driveAmountSmoothed, controlRampSeconds },
        { &toneLpSmoothed, controlRampSeconds },
        { &hfPostSmoothed, controlRampSeconds },
        { &headGapSmoothed, controlRampSeconds },
        { &flutterScaleSmoothed, controlRampSeconds },
        { &hissGainSmoothed, transportGateSeconds },
        { &headDampingSwitchSmoothed, formulaSwitchSeconds },
        { &subFundamentalSmoothed, controlRampSeconds },
        { &delaySamplesSmoothed, controlRampSeconds },
        { &delayFeedbackSmoothed, controlRampSeconds },
        { &pingPongSmoothed, controlRampSeconds },
        { &stOffsetSamplesSmoothed, controlRampSeconds },
        { &noiseTrimSmoothed, controlRampSeconds },
        { &sagSmoothed, controlRampSeconds },
        { &presenceSmoothed, controlRampSeconds },
        { &cabinetSmoothed, controlRampSeconds },
        { &ampBiasSmoothed, controlRampSeconds },
        { &preampSmoothed, controlRampSeconds },
        { &distortionSmoothed, controlRampSeconds },
        { &diSmoothed, controlRampSeconds },
        { &diLoadSmoothed, controlRampSeconds },
        { &diTransformerSmoothed, controlRampSeconds },
        { &fluxSmoothed, controlRampSeconds },
        { &wearSmoothed, controlRampSeconds },
        { &mechanicsSmoothed, controlRampSeconds },
        { &reverbMixSmoothed, controlRampSeconds },
        { &reverbSizeSmoothed, controlRampSeconds },
        { &vinylSmoothed, controlRampSeconds },
        { &noiseLvlSmoothed, controlRampSeconds },
        { &vinylCrackleSmoothed, controlRampSeconds },
        { &vinylRumbleSmoothed, controlRampSeconds },
        { &transientAttackSmoothed, controlRampSeconds },
        { &transientSustainSmoothed, controlRampSeconds },
        { &transientMixSmoothed, controlRampSeconds },
        { &transientAttackTimeSmoothed, controlRampSeconds },
        { &transientReleaseTimeSmoothed, controlRampSeconds },
        { &neuralMixSmoothed, controlRampSeconds },
        { &irMixSmoothed, controlRampSeconds },
    };

    for (const auto& spec : specs)
    {
        const float currentValue = spec.smoother->getCurrentValue();
        spec.smoother->reset (rate, spec.seconds);
        if (preserveCurrentValues)
            spec.smoother->setCurrentAndTargetValue (currentValue);
    }
}

void FirstAudioProcessor::seedControlSmoothers()
{
    inputGainSmoothed.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (
        inputDbParam != nullptr ? inputDbParam->load() : 0.0f));
    outputGainSmoothed.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (
        outputDbParam != nullptr ? outputDbParam->load() : 0.0f));
    const float initialMix = (mixParam != nullptr ? mixParam->load() : 50.0f) * 0.01f;
    mixSmoothed.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, initialMix));
    widthSmoothed.setCurrentAndTargetValue (widthParam != nullptr
        ? juce::jlimit (0.0f, 2.0f, widthParam->load() * 2.0f) : 1.0f);
    bypassSmoothed.setCurrentAndTargetValue (bypassParam != nullptr && bypassParam->load() >= 0.5f ? 0.0f : 1.0f);
    deltaListenSmoothed.setCurrentAndTargetValue (deltaParam != nullptr && deltaParam->load() >= 0.5f ? 1.0f : 0.0f);
    monitorMonoBlend.reset (sampleRate, 0.005);
    monitorMonoBlend.setCurrentAndTargetValue (monitorMono.load (std::memory_order_relaxed) ? 1.0f : 0.0f);
    monitorDimGain.reset (sampleRate, 0.005);
    monitorDimGain.setCurrentAndTargetValue (monitorDim.load (std::memory_order_relaxed) ? 0.25118864f : 1.0f);

    toneShelfGainSmoothed.setCurrentAndTargetValue (toneShelfGain);
    toneShelfBoostSmoothed.setCurrentAndTargetValue (toneShelfBoost);
    preDriveGainSmoothed.setCurrentAndTargetValue (preDriveGain);
    toneLpSmoothed.setCurrentAndTargetValue (toneLpAc);
    flutterScaleSmoothed.setCurrentAndTargetValue (flutterScale);

    diSmoothed.setCurrentAndTargetValue (diParam != nullptr ? diParam->load() : 0.0f);
    diLoadSmoothed.setCurrentAndTargetValue (diLoadParam != nullptr ? diLoadParam->load() : 0.0f);
    diTransformerSmoothed.setCurrentAndTargetValue (diTransformerParam != nullptr
                                                        ? diTransformerParam->load() : 0.0f);

    subFundamentalSmoothed.setCurrentAndTargetValue (
        subFundamentalParam != nullptr ? subFundamentalParam->load() : 0.0f);
    transientAttackSmoothed.setCurrentAndTargetValue (
        transientAttackParam != nullptr ? transientAttackParam->load() : 0.0f);
    transientSustainSmoothed.setCurrentAndTargetValue (
        transientSustainParam != nullptr ? transientSustainParam->load() : 0.0f);
    transientMixSmoothed.setCurrentAndTargetValue (
        transientMixParam != nullptr ? transientMixParam->load() : 0.0f);
    transientAttackTimeSmoothed.setCurrentAndTargetValue (
        transientAttackTimeParam != nullptr ? transientAttackTimeParam->load() : 2.0f);
    transientReleaseTimeSmoothed.setCurrentAndTargetValue (
        transientReleaseTimeParam != nullptr ? transientReleaseTimeParam->load() : 120.0f);
    neuralMixSmoothed.setCurrentAndTargetValue (
        neuralMixParam != nullptr ? neuralMixParam->load() : 0.0f);
    irMixSmoothed.setCurrentAndTargetValue (
        irMixParam != nullptr ? irMixParam->load() : 0.0f);
}

void FirstAudioProcessor::resetSampleRateDependentState()
{
    // Wow and flutter are very low frequency modulators, but they are advanced as
    // phase increments per sample, so a stale phase after a rate change is audible
    // as a click. Starting them from zero makes the transport restart cleanly.
    wowPhaseL = 0.0f;
    wowPhaseR = 0.0f;
    flutterPhaseL = 0.0f;
    flutterPhaseR = 0.0f;

    const double engineRate = sampleRate * static_cast<double> (oversamplingRateFactor);
    const float engineRateFloat = static_cast<float> (engineRate);

    // Force the tone and TONE caches to rebuild against the active engine rate.
    previousTone = -1.0f;
    previousCharacter = -1.0f;
    previousToneSampleRate = -1.0f;
    if (toneParam != nullptr)
        updateToneCoefficients (toneParam->load(), engineRateFloat);

    // Re-time all per-sample parameter smoothers against the engine rate, then
    // seed restored parameter-backed smoothers so the first block does not ramp
    // away from the session's loaded state.
    resetControlSmoothers (engineRate, false);
    seedControlSmoothers();

    // The subharmonic generators hold a bi-stable state and a follower, so they carry
    // across blocks and have to start clean.
    subharmonicL.reset();
    subharmonicR.reset();

    // A rate change invalidates any switch in progress, so the countdown is cleared and
    // the next block re-seeds activeTapeType instead of treating the new rate as a
    // formula change.
    activeTapeType = -1;
    tapeTypeChangeCountdown = 0;

    // The transient shaper's state is envelope-based, so a rate change invalidates it:
    // resuming from a stale envelope would read as a false transient on the first
    // block.
    transientL.reset();
    transientR.reset();

    // The detector's time constants at their defaults (2 ms transient window,
    // 120 ms programme reference): the gap between the two is what the detector
    // reads as an edge. Per block the smoothed knobs rebuild these poles. The
    // gain smoother is slower than the control ramp so the ride stays a ride
    // rather than following the waveform.
    transientFastCoefficient = onePoleCoefficient (
        transientAttackTimeParam != nullptr ? transientAttackTimeParam->load() : 2.0f,
        engineRateFloat);
    transientSlowCoefficient = onePoleCoefficient (
        transientReleaseTimeParam != nullptr ? transientReleaseTimeParam->load() : 120.0f,
        engineRateFloat);
    transientGainCoefficient = onePoleCoefficient (30.0f, engineRateFloat);

    insertRackEngine.prepare (engineRate, juce::jmax (1, lastBlockSize * 8), 2);
    resetCoreMixSmoothers (engineRate, false);
    for (auto& s : satStages)
        s.prepare (engineRateFloat);
    const double maxEngineRateForRing = juce::jmax (44100.0, static_cast<double> (sampleRate)) * 8.0;
    coreAutotuneDryRing.setSize (2, juce::jmax (64, static_cast<int> (maxEngineRateForRing * 0.25)),
                                 false, true, true);
    coreAutotuneDryRing.clear();
    coreAutotuneDryWritePos = 0;

    irMixPostSmoothed.reset (engineRate, 0.005);
    reverbMixPostSmoothed.reset (engineRate, 0.02);
    reverbSizePostSmoothed.reset (engineRate, 0.02);
    vinylMixPostSmoothed.reset (engineRate, 0.02);
    vinylCracklePostSmoothed.reset (engineRate, 0.02);
    vinylRumblePostSmoothed.reset (engineRate, 0.02);
    bypassPostSmoothed.reset (engineRate, 0.01);
    deltaPostSmoothed.reset (engineRate, 0.02);
    irMixPostSmoothed.setCurrentAndTargetValue (irMixParam != nullptr ? irMixParam->load() : 0.0f);
    reverbMixPostSmoothed.setCurrentAndTargetValue (reverbParam != nullptr ? reverbParam->load() : 0.0f);
    reverbSizePostSmoothed.setCurrentAndTargetValue (reverbSizeParam != nullptr ? reverbSizeParam->load() : 0.40f);
    vinylMixPostSmoothed.setCurrentAndTargetValue (vinylParam != nullptr ? vinylParam->load() : 0.0f);
    vinylCracklePostSmoothed.setCurrentAndTargetValue (vinylCrackleParam != nullptr ? vinylCrackleParam->load() : 0.50f);
    vinylRumblePostSmoothed.setCurrentAndTargetValue (vinylRumbleParam != nullptr ? vinylRumbleParam->load() : 0.35f);
    bypassPostSmoothed.setCurrentAndTargetValue (bypassParam != nullptr && bypassParam->load() >= 0.5f ? 0.0f : 1.0f);
    deltaPostSmoothed.setCurrentAndTargetValue (deltaParam != nullptr && deltaParam->load() >= 0.5f ? 1.0f : 0.0f);

    // The neural stage's recurrent state is let go of on a rate change for the same
    // reason the shaper's is: resuming a hidden state from a different rate would
    // produce a step. The model itself is untouched.
    neuralL.reset();
    neuralR.reset();
    for (auto& rider : riderProcessors)
        rider.reset();
    for (auto& lim : limiterProcessors)
        lim.reset();
    for (auto& clip : clipperProcessors)
        clip.reset();
    for (auto& gt : gateProcessors)
        gt.reset();
    for (auto& u : utilityProcessors)
        u.reset();
    for (auto& sc : stereoControlProcessors)
        sc.reset();
    for (auto& d : ditherProcessors)
        d.reset();
    dehumProcessor.reset();
    spectralDenoiseProcessor.reset();
    spectralBlurProcessor.reset();
    spectralBlurWasActive = false;
    antiResWasActive = false;
    dehumWasActive = false;
    spectralDenoiseWasActive = false;
    exciterWasActive = false;
    unmaskWasActive = false;
    vocalVoicesWasActive = false;
    for (auto& v : spectralCloudBandsDb)
        v.store (-90.0f, std::memory_order_relaxed);
    exciterProcessor.reset();
    unmaskProcessor.reset();
    vocalDoubler.reset();
    vocalHarmony.reset();
    vocalDimension.reset();
    masterAutoEqProcessor.reset();
    masterAutoEqWasActive = false;
    referenceAb.reset();
    referenceFadeTailSamples = 0;

    // The oversampling filters hold per-rate state (their half-band coefficients are
    // tuned to the incoming rate), so they must be flushed on a rate change or the
    // first block after the switch carries a stale pipeline and clicks.
    for (auto* oversampler : oversamplers)
        if (oversampler != nullptr)
            oversampler->reset();
}

void FirstAudioProcessor::publishReportedLatency()
{
    const auto insertEngineLat = insertRackEngine.activeLatencySamples();
    const auto factor = juce::jmax (1.0f, publishedOversamplingFactor.load (std::memory_order_acquire));
    const auto insertSessionLat = insertEngineLat > 0
                                      ? static_cast<int> (std::lround (
                                            static_cast<double> (insertEngineLat)
                                            / static_cast<double> (factor)))
                                      : 0;
    const auto total = oversamplerLatencySamples.load (std::memory_order_acquire)
                     + publishedCorrectorLatencySamples.load (std::memory_order_acquire)
                     + publishedLimiterLatencySamples.load (std::memory_order_acquire)
                     + publishedGateLatencySamples.load (std::memory_order_acquire)
                     + publishedAntiResLatencySamples.load (std::memory_order_acquire)
                     + publishedDenoiseLatencySamples.load (std::memory_order_acquire)
                     + publishedSpectralLatencySamples.load (std::memory_order_acquire)
                     + publishedExciterLatencySamples.load (std::memory_order_acquire)
                     + publishedAutoEqLatencySamples.load (std::memory_order_acquire)
                     + insertSessionLat;
    requestedLatencySamples.store (total, std::memory_order_release);
}

void FirstAudioProcessor::timerCallback()
{
    insertRackEngine.reclaimRetired();

    const auto total = requestedLatencySamples.load (std::memory_order_acquire);
    if (getLatencySamples() != total)
        AudioProcessor::setLatencySamples (total);

    updatePresetDirty();
}

void FirstAudioProcessor::updatePresetDirty() noexcept
{
    if (currentPresetName.isEmpty())
        return;

    for (std::size_t i = 0; i < dirtyBadgeParameters.size(); ++i)
    {
        const auto current = dirtyBadgeParameters[i]->load (std::memory_order_relaxed);
        if (std::abs (current - presetParameterSnapshot[i]) > 1.0e-6f)
        {
            presetDirty.store (true, std::memory_order_relaxed);
            return;
        }
    }

    const auto currentChainSig = mibox::chainStateToTree (getChainState()).toXmlString();
    presetDirty.store (currentChainSig != cleanChainSignature, std::memory_order_relaxed);
}

void FirstAudioProcessor::setOversamplingFactor (OversamplingFactor factor, int samplesPerBlock)
{
    const auto clamped = (factor == OversamplingFactor::x2
                          || factor == OversamplingFactor::x4
                          || factor == OversamplingFactor::x8)
                       ? factor : OversamplingFactor::off;
    const auto clampedIndex = static_cast<int> (clamped);

    //  The slot this switch is leaving, captured before currentOversampling moves:
    //  its alignment ring holds the last detector window of real audio, and the
    //  slot being selected has an empty one.
    const auto previousSlot = oversamplingSlot (currentOversampling);

    const float oldFactor = juce::jmax (1.0f, oversamplingRateFactor);
    lastBlockSize = juce::jmax (1, samplesPerBlock);
    if (clamped == OversamplingFactor::x2)
        oversamplingRateFactor = 2.0f;
    else if (clamped == OversamplingFactor::x4)
        oversamplingRateFactor = 4.0f;
    else if (clamped == OversamplingFactor::x8)
        oversamplingRateFactor = 8.0f;
    else
        oversamplingRateFactor = 1.0f;
    publishedOversamplingFactor.store (oversamplingRateFactor, std::memory_order_release);

    const auto engineRate = static_cast<double> (
        juce::jmax (1.0f, sampleRate * oversamplingRateFactor));

    resetControlSmoothers (engineRate, true);
    resetCoreMixSmoothers (engineRate, true);
    insertRackEngine.setSampleRate (engineRate);
    for (std::size_t i = 0; i < mibox::coreKindCount; ++i)
    {
        const auto kind = static_cast<mibox::ModuleKind> (i);
        const bool sessionRateKind = (kind == mibox::ModuleKind::antiResonant
                                      || kind == mibox::ModuleKind::fxSpectral
                                      || kind == mibox::ModuleKind::exciter
                                      || kind == mibox::ModuleKind::unmask
                                      || kind == mibox::ModuleKind::vocalVoices
                                      || kind == mibox::ModuleKind::masterAutoEq);
        if (! sessionRateKind)
        {
            coreAutoGain[i].setSampleRate (engineRate);
            coreStereoLink[i].setSampleRate (engineRate);
        }
    }
    tapePlaybackAutoGain.setSampleRate (engineRate);
    ampCabNeuralAutoGain.setSampleRate (engineRate);
    ampCabIrAutoGain.setSampleRate (engineRate);
    tapePlaybackStereoLink.setSampleRate (engineRate);
    ampCabNeuralStereoLink.setSampleRate (engineRate);
    ampCabIrStereoLink.setSampleRate (engineRate);
    for (auto& s : satStages)
        s.prepare (static_cast<float> (engineRate));

    if (std::abs (oversamplingRateFactor - oldFactor) > 0.01f)
    {
        const float ratio = oversamplingRateFactor / oldFactor;
        delayBuffer.clear();
        delayWritePosition = 0;
        stOffsetBuffer.reset();
        coreAutotuneDryRing.clear();
        coreAutotuneDryWritePos = 0;
        delaySamplesSmoothed.setCurrentAndTargetValue (
            juce::jlimit (0.0f, static_cast<float> (juce::jmax (0, delayBufferLength - 1)),
                          delaySamplesSmoothed.getTargetValue() * ratio));
        stOffsetSamplesSmoothed.setCurrentAndTargetValue (
            stOffsetSamplesSmoothed.getTargetValue() * ratio);
    }

    auto retimeLinear = [engineRate] (juce::LinearSmoothedValue<float>& s, double sec)
    {
        const float cur = s.getCurrentValue();
        const float tgt = s.getTargetValue();
        s.reset (engineRate, sec);
        s.setCurrentAndTargetValue (cur);
        s.setTargetValue (tgt);
    };
    retimeLinear (irMixPostSmoothed, 0.005);
    retimeLinear (reverbMixPostSmoothed, 0.02);
    retimeLinear (reverbSizePostSmoothed, 0.02);
    retimeLinear (vinylMixPostSmoothed, 0.02);
    retimeLinear (vinylCracklePostSmoothed, 0.02);
    retimeLinear (vinylRumblePostSmoothed, 0.02);
    retimeLinear (bypassPostSmoothed, 0.01);
    retimeLinear (deltaPostSmoothed, 0.02);

    // Force the tone filter cache to rebuild at the new engine rate.
    previousToneSampleRate = -1.0f;

    // Allocation-free stages that run inside the oversampled loop must track the
    // new engine rate immediately; all slot-based allocating stages were
    // prepared for every factor in prepareOversamplingStages().
    antiPhaseGuard.prepare (engineRate);
    outputLoudness.prepare (engineRate);
    inputLoudness.prepare (engineRate);

    // Select the PREPARED slot. prepareToPlay has already called prepare() on the
    // corrector, IR, reverb, FX rack, trackers and repitch stage for every factor,
    // so nothing here allocates and nothing here may call prepare(): this function
    // also runs from processBlock when the host automation moves OVERSAMPLING.
    currentOversampling = clamped;

    if (auto* oversampler = oversamplers.getUnchecked (clampedIndex))
    {
        oversampler->reset();

        // The dummy stage adds no delay; the real ones report their filter latency
        // so every DAW can compensate sample-accurately. The message-thread timer
        // publishes the combined latency to the host.
        oversamplerLatencySamples.store ((clamped == OversamplingFactor::off)
                                             ? 0
                                             : juce::roundToInt (oversampler->getLatencyInSamples()),
                                         std::memory_order_release);

        // A factor change lands in a different engine, so the slot it left behind
        // must not hand its old tail to the new rate. These resets only clear
        // state without allocating - every buffer was sized in prepareToPlay,
        // and DattorroRoom::reset() allocates a new tank so reverbs are only
        // reset at prepare time in prepareOversamplingStages().
        activeCorrector().reset();
        activeIrStage().reset();
        activeFxRack().reset();
        activeRepitchStage().reset();
        activeRiderProcessor().reset();
        activeLimiterProcessor().reset();
        activeClipperProcessor().reset();
        activeGateProcessor().reset();
        activeUtilityProcessor().reset();
        activeStereoControlProcessor().reset();
        activeDitherProcessor().reset();

        for (auto& tracker : activeAutoTuneTrackers())
            tracker.reset();

        //  A factor change lands in a different slot whose alignment ring is
        //  empty. Resetting it leaves the corrector handing back a detector
        //  window of zeros - a 33-37 ms dropout at every switch on material that
        //  never stopped - so the new ring is primed from the old one's history
        //  instead, resampled to its own rate. With the stage off there is no
        //  history worth carrying (and a later engagement must not replay it), so
        //  the ring is cleared as before.
        const auto stageEngaged = autoTuneAmountParam != nullptr
                                  && autoTuneAmountParam->load() > 1.0e-5f;

        if (previousSlot != static_cast<std::size_t> (clampedIndex) && stageEngaged)
            activeAutoTuneInputDelay().primeFrom (autoTuneInputDelays[previousSlot], 2);
        else
            activeAutoTuneInputDelay().reset();

        //  The correction itself is rate-independent, so it is CARRIED across the
        //  switch rather than restarted at unity: snapping to 1.0 and gliding back
        //  is a pitch step of up to the ratio the switch interrupted. The gate's
        //  hysteresis and the last period hint do belong to the slot, and are
        //  reset with it.
        autoTuneGateOpen.fill (false);
        autoTuneLastPeriodHint.fill (0);
        autoTuneRatiosForFrame = { 1.0f, 1.0f };
        autoTunePeriodHintsFor = { 0, 0 };

        publishReportedLatency();
    }

    // The engine's rate just moved, so a loaded model's conversion has to move
    // with it: a model trained at 48 kHz is run at 48 kHz from a 96 kHz engine
    // and from a 384 kHz one alike (see RateBridge). Cheap - it publishes two
    // numbers and the stages latch them - and safe here because the spectrum
    // analyser's prepare() is allocation-free.
    updateNeuralSampleRates();
}

void FirstAudioProcessor::updateNeuralSampleRates()
{
    // The rate the engine is running at: the session's rate times the oversampling
    // factor, which is the rate every stage inside the engine sees and therefore
    // the rate a model would be run at if it were not carried to its own.
    //
    // The model's rate may be 0, which means unknown - the RTNeural JSON format
    // carries no rate, and no model at all is the same case. Unknowable is not a
    // reason to guess: 0 leaves the model on the engine's samples, which is the
    // behaviour every build before the bridge had.
    const auto engineRate = static_cast<double> (
        juce::jmax (1.0f, sampleRate * oversamplingRateFactor));
    neuralEngineRate.store (engineRate, std::memory_order_relaxed);

    // The spectrum analyser is rebuilt from the same number, here, for the same
    // reason and in the same place. Its window and its band ladder are both
    // functions of the rate, so an OVERSAMPLING change moves every band edge: a
    // ladder built for a 48 kHz engine would label a 384 kHz transform with the
    // wrong frequencies and the curve would be a picture of nothing.
    //
    // This function is the engine-rate hook - reached from prepareToPlay and from
    // a factor change, which arrives on the audio thread - so preparing here is
    // what keeps a second copy of `sampleRate * oversamplingRateFactor` from being
    // written somewhere else and drifting. prepare() allocates nothing and takes
    // no lock (every buffer it fills is a member), so it is safe on that thread.
    spectrumAnalyser.prepare (engineRate);

    const auto modelRate = neuralModelRate.load (std::memory_order_relaxed);
    neuralL.setSampleRates (modelRate, engineRate);
    neuralR.setSampleRates (modelRate, engineRate);
}

void FirstAudioProcessor::updateToneCoefficients (float toneValue, float engineSampleRate)
{
    // Tone tilt: 0 = warm/soft, 1 = open/bright. Every corner is a real frequency in
    // Hz converted with onePoleCoefficientHz, so it means the same thing at every
    // sample rate. (The previous version passed millisecond values that were written
    // as if they were kilohertz - a 2*pi unit error - which put both corners around
    // 5-16 Hz and made the whole wet path sub-audio.)
    const auto toneCurve = std::pow (toneValue, 0.92f);

    // BRIGHTNESS is a true TILT: ONE control sweeping the machine's whole spectral
    // balance around a fixed pivot, not a shelf bolted on top of a fixed roll-off.
    // Both halves move together - the record roll-off pole AND the playback tilt
    // gains - from the same curve:
    //
    //   - record side: the magnetic medium's roll-off travels 3 kHz -> 30 kHz, so
    //     warm genuinely darkens the source and bright opens the record path wide.
    //
    //   - playback side: a fixed-PIVOT tilt stage low-passes the WET SIGNAL
    //     itself at 1.6 kHz and applies a matched gain PAIR - the band above the
    //     pivot and the band below move in opposite directions from the same
    //     Brightness value - removal is capped at a gentle ~4 dB while the
    //     opposite band opens up to +15 dB. 50 percent is exactly
    //     neutral (both gains unity). The pivot split is taken from the signal
    //     itself, NOT from a filtered copy: the previous "shelf" split the signal
    //     against its own already-low-passed output, so the "high band" it
    //     boosted was mostly hiss residue - which is why the knob never showed up
    //     on an analyser no matter how far it travelled.
    toneLpAc = onePoleCoefficientHz (3000.0f + 27000.0f * toneCurve, engineSampleRate);

    toneShelfCoefficient = onePoleCoefficientHz (1600.0f, engineSampleRate);

    // Matched tilt gains around the 1.6 kHz pivot, deliberately ASYMMETRIC:
    // a band never loses more than about 3.75 dB, while the opposite band opens
    // up to +15 dB - the knob should take away a little and give a lot. u sweeps
    // -1..+1 as Brightness sweeps 0..1 and is built from the raw control (not
    // the record-side curve), so at the 50 percent pivot u is exactly 0, both
    // gains are unity and the playback passes through untouched.
    const auto tiltU = 2.0f * toneValue - 1.0f;
    const auto lowExp  = (tiltU < 0.0f) ? (-0.75f * tiltU) : (-0.1875f * tiltU);
    const auto highExp = (tiltU > 0.0f) ? ( 0.75f * tiltU) : ( 0.1875f * tiltU);
    toneShelfGain  = std::pow (10.0f, lowExp);  // low:  +15 dB warm .. -3.75 dB bright
    toneShelfBoost = std::pow (10.0f, highExp); // high: -3.75 dB warm .. +15 dB bright
    previousTone = toneValue;
    previousToneSampleRate = engineSampleRate;

    // TONE macro crossfade, between machine states rather than dry/wet:
    //   head gap  - the dominant top-end damping of the playback head
    //   pre-bias  - how hard the record head is driven for a given input
    //   flutter   - the fast transport shimmer every speed sets
    // 0 % is the classic slow machine (soft, dark, wide wow), 100 % the fast one
    // (open, tight, present). Cached here so the per-sample loop only ever reads
    // ready-made coefficients.
    const auto character = (characterParam != nullptr
                               ? juce::jlimit (0.0f, 1.0f, characterParam->load())
                               : 0.5f);
    const auto characterCurve = std::pow (character, 1.20f);

    headGapHz = 24000.0f * std::pow (0.28f, characterCurve); // 24 kHz -> 4.3 kHz
    preDriveGain = 1.0f + 0.55f * (1.0f - characterCurve);
    flutterScale = 0.75f + 0.55f * characterCurve;
    previousCharacter = character;
}

void FirstAudioProcessor::releaseResources()
{
    // The host calls this when it stops using the plugin: on a device change, on a
    // project close, and before it destroys it. It does nothing to the engine - the
    // stages are prepared again on the next prepareToPlay - but it is the last
    // message-thread moment before the teardown in some hosts, so it is where the
    // shutdown trace says which of the two it was.
    //
    //  IT IS ALSO WATCHED, and that is the CLAP half of the diagnostic. A wrapper
    //  the host has to unwind the plug-in through - clap-juce-extensions included -
    //  reaches this call while the project is closing; JUCE then detaches the editor
    //  and only afterwards runs a destructor. A host that stops HERE therefore hangs
    //  with the editor gone and no CPU in its message thread, which is exactly the
    //  shape a "REAPER freezes on the last plug-in window" report has, and the
    //  teardown trace used to begin one call too late - in a destructor that was
    //  never reached. Bracketing the call with the watchdog means the dump names this
    //  phase, and the phase names the host's stop rather than the panel.
    auto& guard = j37diag::shutdownWatchdog();
    guard.arm();
    guard.phase ("releaseResources: the host stopped the stream");
    j37diag::note ("releaseResources: the host stopped the stream");
    guard.phase ("releaseResources: returned");

    //  IT IS DELIBERATELY LEFT ARMED. The hang this guards against is the one AFTER
    //  this callback returns - JUCE detaching the editor, the wrapper unwinding the
    //  plug-in, the destructor that never runs - so disarming here would stop the
    //  watch at the last moment it was still useful. Both destructors re-arm (arm()
    //  is idempotent) and disarm at the end of the teardown they own, so the watch
    //  stays continuous from this call to the end of the shutdown, and
    //  prepareToPlay() disarms it when the host restarts the stream instead - which
    //  is what keeps a device change from leaving a false stall report behind.
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool FirstAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

   #if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
    if (layouts.outputBuses.size() > 1 || layouts.inputBuses.size() > 2)
        return false;
    if (layouts.inputBuses.size() == 2)
    {
        const auto sc = layouts.inputBuses.getReference (1);
        if (! sc.isDisabled()
            && sc != juce::AudioChannelSet::mono()
            && sc != juce::AudioChannelSet::stereo())
            return false;
    }
   #endif

    return true;
  #endif
}
#endif


//==============================================================================
FirstAudioProcessor::TelemetryFrame FirstAudioProcessor::getTelemetry() const
{
#if J37_HAS_RWQ
    // Drain to the NEWEST frame rather than taking the first: the editor polls at
    // 30 Hz while the audio thread may push a frame per block (which can be several
    // hundred a second), so reading the oldest would show the panel a picture from
    // well behind the audio. Popping until the ring is empty leaves `frame` holding
    // the most recent one - which is the only one worth drawing.
    TelemetryFrame frame;
    bool got = false;

    TelemetryFrame next;
    while (telemetryQueue.try_dequeue (next))
    {
        frame = next;
        got = true;
    }

    if (got)
    {
        lastTelemetrySnapshot = frame;
        return frame;
    }
#endif

    // Either the library is absent or nothing has been pushed since the last drain
    // (for example, a second reader on the same UI tick). Start from the cached
    // frame so spectrum bands are preserved, and refresh every live atomic mirror.
    TelemetryFrame fallback = lastTelemetrySnapshot;
    fallback.inputPeakDb = telemetryInputPeakDb.load (std::memory_order_relaxed);
    fallback.outputPeakDb = telemetryOutputPeakDb.load (std::memory_order_relaxed);
    fallback.inputRmsDb = telemetryInputRmsDb.load (std::memory_order_relaxed);
    fallback.outputRmsDb = telemetryOutputRmsDb.load (std::memory_order_relaxed);
    fallback.inputCombinedDb = inputCombinedDb.load (std::memory_order_relaxed);
    fallback.outputCombinedDb = outputCombinedDb.load (std::memory_order_relaxed);
    fallback.evenHarmonicRatio = evenHarmonicRatio.load (std::memory_order_relaxed);
    fallback.oddHarmonicRatio = oddHarmonicRatio.load (std::memory_order_relaxed);
    fallback.subfundTrackedHz = subfundTrackedHz.load (std::memory_order_relaxed);
    fallback.subfundConfidence = subfundConfidence.load (std::memory_order_relaxed);
    fallback.antiPhaseAmount = telemetryAntiPhase.load (std::memory_order_relaxed);
    fallback.transportRamp = telemetryPlatter.load (std::memory_order_relaxed);
    fallback.spindownRamp = spindownRampPublished.load (std::memory_order_relaxed);
    fallback.autoTuneDetectedHz = autoTuneDetectedHzPublished.load (std::memory_order_relaxed);
    fallback.autoTuneTargetHz = autoTuneTargetHzPublished.load (std::memory_order_relaxed);
    fallback.autoTuneCentsOffset = autoTuneCentsPublished.load (std::memory_order_relaxed);
    fallback.autoTuneConfidence = autoTuneConfidencePublished.load (std::memory_order_relaxed);
    fallback.autoTuneEngaged = autoTuneEngagedPublished.load (std::memory_order_relaxed);
    fallback.bypassActive = bypassActive.load (std::memory_order_relaxed);
    lastTelemetrySnapshot = fallback;
    return fallback;
}

//==============================================================================
bool FirstAudioProcessor::loadNeuralModel (const juce::String& modelJson)
{
    // The new model is staged for adoption at the next audio block, so loading
    // never replaces the instance currently in inference.
    lastLoadErrorMessage = {};
    lastLoadDetailMessage = {};

    if (modelJson.isEmpty())
    {
        lastLoadErrorMessage = "EMPTY FILE";
        return false;
    }

    const bool loadedLeft = neuralL.loadFromJson (modelJson);
    const bool loadedRight = neuralR.loadFromJson (modelJson);
    if (loadedLeft != loadedRight)
    {
        neuralL.clear();
        neuralR.clear();
    }

    if (! (loadedLeft && loadedRight))
    {
        lastLoadErrorMessage = "NOT A MODEL FILE";
        lastLoadDetailMessage = "The file parsed as JSON but not as an RTNeural "
                                "network: the layer stack it describes is not one "
                                "this build can build.";
    }

    // RTNeural's own JSON carries no rate - the model's topology is all it
    // describes - so this model has no rate to be run at and keeps the engine's,
    // which is what every build before the bridge did. A rate left over from a
    // .nam model must NOT survive here: it would be that file's rate applied to
    // this one.
    if (loadedLeft && loadedRight)
    {
        neuralModelRate.store (0.0, std::memory_order_relaxed);
        updateNeuralSampleRates();
    }

    return loadedLeft && loadedRight;
}

bool FirstAudioProcessor::loadNamModel (const juce::String& namJson)
{
    // Same two-stages-at-once discipline as loadNeuralModel above, through
    // NAM Core: the shared model pointer must not end up describing two
    // different networks on the two sides of the image.
#if J37_HAS_RTNEURAL || J37_HAS_NAMCORE
    lastLoadErrorMessage = {};
    lastLoadDetailMessage = {};

    if (namJson.isEmpty())
    {
        lastLoadErrorMessage = "EMPTY FILE";
        return false;
    }

    bool loadedLeft = false;
    bool loadedRight = false;

    try
    {
        //  A .nam file written on Windows sometimes carries a UTF-8 byte-order
        //  mark. nlohmann's parser refuses it - correctly, it is not JSON - and
        //  the rejection reads as "NOT JSON" for a file that is exactly JSON.
        //  JUCE's loadFileAsString() drops the mark for us; this guard keeps the
        //  processor honest for any other caller that hands it raw bytes.
        auto text = namJson;
        if (text.startsWithChar (static_cast<juce::juce_wchar> (0xfeff)))
            text = text.substring (1);

        const auto parsed = nlohmann::json::parse (text.toStdString());

        // A build without NAM Core has no engine for .nam files at all - the
        // architecture check here is only what lets the panel say which kind of
        // file arrived instead of a bare "INVALID MODEL" that sends the user
        // looking for a corrupt file. NAM Core builds every architecture in
        // the format, LSTM included, so with it in the build the decision is
        // left to the stage.
    #if ! J37_HAS_NAMCORE
        if (! parsed.contains ("architecture") || ! parsed["architecture"].is_string()
            || parsed["architecture"].get<std::string>() != "LSTM")
        {
            lastLoadErrorMessage = "NEEDS LSTM";
            return false;
        }
    #endif

        // The rate the model was TRAINED at. It is the one thing in a .nam file
        // the loader has no use for and the ENGINE does: a neural net's memory
        // is counted in samples rather than seconds, so a 48 kHz model run on a
        // 192 kHz engine is a different network rather than a brighter one (see
        // RateBridge).
        //
        // `sample_rate` is OPTIONAL in the format, and the format's own
        // documentation says to assume 48 kHz when it is absent - which is also
        // the rate every .nam model this build is likely to meet was trained at,
        // so that is the assumption, and it only ever changes the model's sound
        // where the engine is NOT already running at 48 kHz. NAM Core also
        // reports the model's rate from its own header; the stage's bridge is
        // fed this one, so the two agree by construction.
        auto modelRate = 48000.0;
        if (const auto rate = parsed.find ("sample_rate");
            rate != parsed.end() && rate->is_number())
            modelRate = rate->get<double>();

        loadedLeft = neuralL.buildFromNam (parsed);
        loadedRight = neuralR.buildFromNam (parsed);

        if (loadedLeft && loadedRight)
            neuralModelRate.store (modelRate, std::memory_order_relaxed);
    }
    catch (const std::exception& error)
    {
        lastLoadErrorMessage = "NOT JSON";
        // The parser's own "[json.exception.parse_error.101] ..." is too long
        // for the readout and just right for its tooltip - cut to one line's
        // worth, because the parser quotes the document it choked on and a .nam
        // document is mostly a weights array.
        lastLoadDetailMessage = juce::String (error.what()).trim().substring (0, 240);
        loadedLeft = false;
        loadedRight = false;
    }
    catch (...)
    {
        lastLoadErrorMessage = "NOT JSON";
        loadedLeft = false;
        loadedRight = false;
    }

    if (loadedLeft != loadedRight)
    {
        neuralL.clear();
        neuralR.clear();
    }

    if (! (loadedLeft && loadedRight) && lastLoadErrorMessage.isEmpty())
    {
        lastLoadErrorMessage = "BAD SHAPE";

        //  Neither engine produced a model. NAM Core's own sentence is the one
        //  thing that can tell a user whether the file is corrupt, from an
        //  unsupported version, or simply an architecture this build lacks.
        const auto engineSaid = juce::String (neuralL.lastBuildErrorText()).trim().substring (0, 240);
        if (engineSaid.isNotEmpty())
        {
            lastLoadDetailMessage = engineSaid;

            //  A version refusal is the one failure with a one-line answer, so
            //  it keeps its own short label rather than "BAD SHAPE".
            if (engineSaid.containsIgnoreCase ("unsupported version"))
                lastLoadErrorMessage = "NAM VERSION";
            else if (engineSaid.containsIgnoreCase ("missing required key"))
                lastLoadErrorMessage = "NOT A NAM FILE";
        }
        else
        {
            lastLoadDetailMessage = "The file was read as a .nam document, but "
                                    "NAM Core could not build a model from it.";
        }
    }

    // The model's own rate reaches the stages here, after the load rather than
    // before it: the stages latch the pair on their next inference, so the bridge
    // is prepared for the model that is actually installed.
    if (loadedLeft && loadedRight)
        updateNeuralSampleRates();

    return loadedLeft && loadedRight;
#else
    //  A pruned build has neither engine. Said out loud rather than returned as
    //  a bare false: a silent refusal is what made "NAM does not load" look like
    //  a button that does nothing, because the readout never left "NO MODEL".
    juce::ignoreUnused (namJson);
    lastLoadErrorMessage = "NO NAM ENGINE";
    lastLoadDetailMessage = "This build has neither RTNeural nor NAM Core, so no "
                            ".nam file can be played - rebuild with the vendored "
                            "libraries, or with -DJ37_NAMCORE=ON.";
    return false;
#endif
}

bool FirstAudioProcessor::loadIrFile (const juce::File& irFile)
{
    lastLoadErrorMessage = {};
    lastLoadDetailMessage = {};

    if (! irFile.existsAsFile())
    {
        lastLoadErrorMessage = "NO SUCH FILE";
        return false;
    }

    // Decode once, here, and hand the same response to every factor's slot: each
    // slot's convolvers were prepared for a different engine rate in
    // prepareToPlay, and the active one can change while this IR is loaded, so
    // loading only the slot that happens to be active would leave the next factor
    // silent. The decode is on this message-thread call because the stage
    // normalises the response before the convolvers see it (see IrStage.h); it is
    // one read of a file the user just picked, not the four a per-slot load would
    // have made.
    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (irFile));

    bool anyLoaded = false;
    bool allLoaded = true;

    if (reader != nullptr && reader->lengthInSamples > 0)
    {
        const bool stereo = reader->numChannels >= 2;
        juce::AudioBuffer<float> impulse (stereo ? 2 : 1,
                                          static_cast<int> (reader->lengthInSamples));

        if (reader->read (&impulse, 0, impulse.getNumSamples(), 0, true, stereo))
        {
            for (auto& stage : irStages)
            {
                const auto loaded = stage.loadFromBuffer (impulse, reader->sampleRate);
                anyLoaded = anyLoaded || loaded;
                allLoaded = allLoaded && loaded;
            }
        }
        else
        {
            allLoaded = false;
        }
    }
    else
    {
        allLoaded = false;
    }

    if (allLoaded)
        return true;

    // A partial load is not a usable IR: keep every slot in the same state rather
    // than leaving one factor with a file and the others without one. If NO slot
    // loaded, every stage still holds its previous IR and nothing changes - the
    // same "a failed load does not replace what was playing" rule as before.
    if (anyLoaded)
        for (auto& stage : irStages)
            stage.clear();

    // The one way a real WAV gets here is a header JUCE will not decode (an
    // unsupported codec, or a file that is not audio at all). The reason is
    // about THIS file, not about the stage.
    lastLoadErrorMessage = "NOT AUDIO";
    lastLoadDetailMessage = "JUCE's basic formats read this file and found no "
                            "audio frames: it is not a WAV or AIFF this build can "
                            "decode, or it is empty.";
    return false;
}

void FirstAudioProcessor::clearIr()
{
    for (auto& stage : irStages)
        stage.clear();
    loadedIrName = {};
}

bool FirstAudioProcessor::loadNoiseFile (const juce::File& noiseFile)
{
    if (! noiseFile.existsAsFile())
        return false;

    // Everything else about this load happens on the loader's own thread: the
    // read, the decode and the rate conversion all allocate, and none of them may
    // happen anywhere near the audio callback. The audio thread sees the result
    // as one pointer swap, or never sees it at all if the file turns out not to
    // be a WAV this build can read - in which case getNoiseError() says why and
    // the previous print, if there was one, is still playing.
    noiseLoader.requestLoad (noiseFile);
    return true;
}

void FirstAudioProcessor::clearNoiseFile()
{
    noiseLoader.clear();
}

void FirstAudioProcessor::clearNeuralModel()
{
    neuralL.clear();
    neuralR.clear();
    loadedNeuralName = {};
}

//==============================================================================
bool FirstAudioProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* FirstAudioProcessor::createEditor()
{
    return new FirstAudioProcessorEditor (*this);
}

//==============================================================================
void FirstAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Stamped with the current format, so the session this saves never needs
    // migrating when it is opened again.
    auto state = captureState (parameters);
    attachChainStateToTree (state);
    attachAutoEqRefToTree (state);
    attachMultibandConfigToTree (state);
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void FirstAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    // sizeInBytes is already an int, and so is getXmlFromBinary()'s second parameter, so
    // casting it to size_t only bought a size_t -> int narrowing warning.
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));

    if (xmlState == nullptr)
        return;

    auto tree = juce::ValueTree::fromXml (*xmlState);
    if (! tree.isValid() || ! tree.hasType (parameters.state.getType()))
        return;

    migrateStateFormat (tree);
    restoreChainStateFromTree (tree);
    restoreAutoEqRefFromTree (tree);
    restoreMultibandConfigFromTree (tree);
    parameters.replaceState (tree);

    // A freshly loaded session defines both A/B slots: the loaded state becomes
    // the active side and both slots are seeded with it, so compare starts clean.
    copyToCompareSlot (0);
    copyToCompareSlot (1);
    activeSlot.store (0, std::memory_order_relaxed);

    // The audio block reads the momentary spindown parameter directly, so no
    // mirrored state needs synchronising after the session restore.

    // A session load restores the parameters, not the preset that produced them:
    // the badge starts clean and unnamed, exactly like a freshly opened plugin.
    markPresetClean ({});
    lastPresetIndex.store (-1, std::memory_order_relaxed);
    undoManager.clearUndoHistory();
    lastKnownUiState = captureFullUndoSnapshot();
}

//==============================================================================
//  Batch 4: Reference A/B & off-thread DSP Assistant
//==============================================================================
bool FirstAudioProcessor::loadReferenceFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return false;

    const auto maxFrames = static_cast<std::int64_t> (reader->sampleRate * 300.0);
    const auto framesToRead = static_cast<int> (std::min<std::int64_t> (reader->lengthInSamples, maxFrames));
    const int chs = juce::jlimit (1, 2, static_cast<int> (reader->numChannels));
    juce::AudioBuffer<float> tmp (chs, framesToRead);
    if (! reader->read (&tmp, 0, framesToRead, 0, true, chs > 1))
        return false;

    return loadReferenceSamples (tmp.getReadPointer (0),
                                 chs > 1 ? tmp.getReadPointer (1) : nullptr,
                                 static_cast<std::size_t> (framesToRead),
                                 reader->sampleRate,
                                 file.getFileName());
}

bool FirstAudioProcessor::loadReferenceSamples (const float* left, const float* right,
                                                std::size_t count, double srcRate,
                                                const juce::String& displayName)
{
    const double targetSr = sampleRate > 1.0f ? static_cast<double> (sampleRate) : 48000.0;
    if (! referenceAb.loadFromSamples (left, right, count, srcRate, targetSr))
        return false;

    const juce::ScopedLock sl (referenceMetaLock);
    referenceFileName = displayName.isNotEmpty() ? displayName : juce::String ("Reference");
    if (! masterAutoEqProcessor.hasCustomReference())
        loadAutoEqReferenceSamples (left, right, count, srcRate, referenceFileName);
    return true;
}

bool FirstAudioProcessor::loadAutoEqReferenceFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return false;

    const auto maxFrames = static_cast<std::int64_t> (reader->sampleRate * 300.0);
    const auto framesToRead = static_cast<int> (std::min<std::int64_t> (reader->lengthInSamples, maxFrames));
    const int chs = juce::jlimit (1, 2, static_cast<int> (reader->numChannels));
    juce::AudioBuffer<float> tmp (chs, framesToRead);
    if (! reader->read (&tmp, 0, framesToRead, 0, true, chs > 1))
        return false;

    return loadAutoEqReferenceSamples (tmp.getReadPointer (0),
                                       chs > 1 ? tmp.getReadPointer (1) : nullptr,
                                       static_cast<std::size_t> (framesToRead),
                                       reader->sampleRate,
                                       file.getFileNameWithoutExtension());
}

bool FirstAudioProcessor::loadAutoEqReferenceSamples (const float* left, const float* right,
                                                      std::size_t count, double srcRate,
                                                      const juce::String& displayName)
{
    std::array<float, j37dsp::MasterAutoEq::numBands> curve {};
    if (! j37dsp::MasterAutoEq::analyzeReferenceBuffer (left, right, count, srcRate, curve))
        return false;

    masterAutoEqProcessor.setCustomReferenceCurve (curve);
    const juce::ScopedLock sl (autoEqMetaLock);
    autoEqRefName = displayName.isNotEmpty() ? displayName : juce::String ("Reference");
    return true;
}

void FirstAudioProcessor::clearAutoEqReference()
{
    masterAutoEqProcessor.clearCustomReference();
    const juce::ScopedLock sl (autoEqMetaLock);
    autoEqRefName.clear();
}

juce::String FirstAudioProcessor::getAutoEqReferenceName() const
{
    const juce::ScopedLock sl (autoEqMetaLock);
    return autoEqRefName;
}

void FirstAudioProcessor::attachAutoEqRefToTree (juce::ValueTree& state) const
{
    if (masterAutoEqProcessor.hasCustomReference())
    {
        const auto curve = masterAutoEqProcessor.getCustomReferenceCurve();
        juce::StringArray parts;
        parts.ensureStorageAllocated (static_cast<int> (curve.size()));
        for (float v : curve)
            parts.add (juce::String (v, 3));
        state.setProperty ("autoEqRefCurve", parts.joinIntoString (","), nullptr);
        state.setProperty ("autoEqRefName", getAutoEqReferenceName(), nullptr);
    }
    else
    {
        state.removeProperty ("autoEqRefCurve", nullptr);
        state.removeProperty ("autoEqRefName", nullptr);
    }
}

void FirstAudioProcessor::restoreAutoEqRefFromTree (const juce::ValueTree& tree)
{
    if (tree.hasProperty ("autoEqRefCurve"))
    {
        const auto parts = juce::StringArray::fromTokens (
            tree.getProperty ("autoEqRefCurve").toString(), ",", "");
        if (parts.size() == static_cast<int> (j37dsp::MasterAutoEq::numBands))
        {
            std::array<float, j37dsp::MasterAutoEq::numBands> curve {};
            for (std::size_t b = 0; b < curve.size(); ++b)
                curve[b] = parts[static_cast<int> (b)].getFloatValue();
            masterAutoEqProcessor.setCustomReferenceCurve (curve);
            const juce::ScopedLock sl (autoEqMetaLock);
            autoEqRefName = tree.getProperty ("autoEqRefName").toString();
        }
        else
        {
            clearAutoEqReference();
        }
    }
    else
    {
        clearAutoEqReference();
    }
}

void FirstAudioProcessor::attachMultibandConfigToTree (juce::ValueTree& state) const
{
    if (auto existing = state.getChildWithName ("miboxMultiband"); existing.isValid())
        state.removeChild (existing, nullptr);

    juce::ValueTree root ("miboxMultiband");
    for (int inst = 1; inst <= 2; ++inst)
    {
        const auto cfg = insertRackEngine.getCompMultibandConfig (inst);
        juce::ValueTree node ("comp");
        node.setProperty ("inst", inst, nullptr);
        node.setProperty ("mbNumBands", cfg.mb.numBands, nullptr);
        node.setProperty ("mbCustom", cfg.mb.customPerBand, nullptr);

        juce::StringArray mbXo;
        for (float hz : cfg.mb.crossoversHz)
            mbXo.add (juce::String (hz, 2));
        node.setProperty ("mbXovers", mbXo.joinIntoString (","), nullptr);

        for (std::size_t b = 0; b < j37dsp::MultibandDynamics::maxBands; ++b)
        {
            const auto& bd = cfg.mb.bands[b];
            juce::StringArray parts;
            parts.add (juce::String (bd.thresholdDb, 2));
            parts.add (juce::String (bd.ratio, 3));
            parts.add (juce::String (bd.attackMs, 3));
            parts.add (juce::String (bd.releaseMs, 2));
            parts.add (juce::String (bd.kneeDb, 2));
            parts.add (juce::String (bd.rangeDb, 2));
            parts.add (juce::String (bd.makeupDb, 2));
            parts.add (juce::String (bd.upward01, 4));
            parts.add (juce::String (bd.upwardThreshDb, 2));
            parts.add (bd.bypass ? "1" : "0");
            parts.add (bd.solo ? "1" : "0");
            parts.add (bd.midSide ? "1" : "0");
            node.setProperty ("mbB" + juce::String (static_cast<int> (b)), parts.joinIntoString (","), nullptr);
        }

        node.setProperty ("ottNumBands", cfg.ott.numBands, nullptr);
        juce::StringArray ottXo;
        for (float hz : cfg.ott.crossoversHz)
            ottXo.add (juce::String (hz, 2));
        node.setProperty ("ottXovers", ottXo.joinIntoString (","), nullptr);

        for (std::size_t b = 0; b < j37dsp::MultibandDynamics::maxBands; ++b)
        {
            const auto& ob = cfg.ott.bands[b];
            juce::StringArray parts;
            parts.add (juce::String (ob.downThreshDb, 2));
            parts.add (juce::String (ob.upThreshDb, 2));
            parts.add (juce::String (ob.gainDb, 2));
            parts.add (ob.bypass ? "1" : "0");
            parts.add (ob.solo ? "1" : "0");
            node.setProperty ("ottB" + juce::String (static_cast<int> (b)), parts.joinIntoString (","), nullptr);
        }

        root.addChild (node, -1, nullptr);
    }
    state.addChild (root, -1, nullptr);
}

void FirstAudioProcessor::restoreMultibandConfigFromTree (const juce::ValueTree& tree)
{
    auto resetBoth = [this]
    {
        for (int inst = 1; inst <= 2; ++inst)
            insertRackEngine.setCompMultibandConfig (inst, j37dsp::MultibandDynamics::ExtendedConfig::makeDefault());
    };

    const auto root = tree.getChildWithName ("miboxMultiband");
    if (! root.isValid())
    {
        resetBoth();
        return;
    }

    std::array<bool, 2> restored { false, false };
    for (int i = 0; i < root.getNumChildren(); ++i)
    {
        const auto node = root.getChild (i);
        if (! node.hasType ("comp"))
            continue;
        const int inst = static_cast<int> (node.getProperty ("inst", 0));
        if (inst < 1 || inst > 2)
            continue;

        auto cfg = j37dsp::MultibandDynamics::ExtendedConfig::makeDefault();
        cfg.mb.numBands = juce::jlimit (
            2, static_cast<int> (j37dsp::MultibandDynamics::maxBands),
            static_cast<int> (node.getProperty ("mbNumBands", cfg.mb.numBands)));
        cfg.mb.customPerBand = static_cast<bool> (node.getProperty ("mbCustom", false));

        if (node.hasProperty ("mbXovers"))
        {
            const auto parts = juce::StringArray::fromTokens (
                node.getProperty ("mbXovers").toString(), ",", "");
            for (int k = 0; k < juce::jmin (parts.size(), static_cast<int> (j37dsp::MultibandDynamics::maxCrossovers)); ++k)
                cfg.mb.crossoversHz[static_cast<std::size_t> (k)] = parts[k].getFloatValue();
        }

        for (std::size_t b = 0; b < j37dsp::MultibandDynamics::maxBands; ++b)
        {
            const auto key = "mbB" + juce::String (static_cast<int> (b));
            if (! node.hasProperty (key))
                continue;
            const auto p = juce::StringArray::fromTokens (node.getProperty (key).toString(), ",", "");
            if (p.size() >= 12)
            {
                auto& bd = cfg.mb.bands[b];
                bd.thresholdDb = juce::jlimit (-60.0f, 0.0f, p[0].getFloatValue());
                bd.ratio = juce::jlimit (1.0f, 20.0f, p[1].getFloatValue());
                bd.attackMs = juce::jlimit (0.1f, 100.0f, p[2].getFloatValue());
                bd.releaseMs = juce::jlimit (10.0f, 1000.0f, p[3].getFloatValue());
                bd.kneeDb = juce::jlimit (0.0f, 24.0f, p[4].getFloatValue());
                bd.rangeDb = juce::jlimit (0.0f, 24.0f, p[5].getFloatValue());
                bd.makeupDb = juce::jlimit (-18.0f, 18.0f, p[6].getFloatValue());
                bd.upward01 = juce::jlimit (0.0f, 1.0f, p[7].getFloatValue());
                bd.upwardThreshDb = juce::jlimit (-60.0f, 0.0f, p[8].getFloatValue());
                bd.bypass = (p[9].getIntValue() != 0);
                bd.solo = (p[10].getIntValue() != 0);
                bd.midSide = (p[11].getIntValue() != 0);
            }
        }

        cfg.ott.numBands = juce::jlimit (
            3, static_cast<int> (j37dsp::MultibandDynamics::maxBands),
            static_cast<int> (node.getProperty ("ottNumBands", cfg.ott.numBands)));

        if (node.hasProperty ("ottXovers"))
        {
            const auto parts = juce::StringArray::fromTokens (
                node.getProperty ("ottXovers").toString(), ",", "");
            for (int k = 0; k < juce::jmin (parts.size(), static_cast<int> (j37dsp::MultibandDynamics::maxCrossovers)); ++k)
                cfg.ott.crossoversHz[static_cast<std::size_t> (k)] = juce::jlimit (25.0f, 18000.0f, parts[k].getFloatValue());
        }

        for (std::size_t b = 0; b < j37dsp::MultibandDynamics::maxBands; ++b)
        {
            const auto key = "ottB" + juce::String (static_cast<int> (b));
            if (! node.hasProperty (key))
                continue;
            const auto p = juce::StringArray::fromTokens (node.getProperty (key).toString(), ",", "");
            if (p.size() >= 5)
            {
                auto& ob = cfg.ott.bands[b];
                ob.downThreshDb = juce::jlimit (-56.0f, 0.0f, p[0].getFloatValue());
                ob.upThreshDb = juce::jlimit (-58.0f, -1.0f, p[1].getFloatValue());
                ob.gainDb = juce::jlimit (-12.0f, 12.0f, p[2].getFloatValue());
                ob.bypass = (p[3].getIntValue() != 0);
                ob.solo = (p[4].getIntValue() != 0);
            }
            else if (p.size() >= 4)
            {
                auto& ob = cfg.ott.bands[b];
                ob.downThreshDb = juce::jlimit (-56.0f, 0.0f, p[0].getFloatValue());
                ob.upThreshDb = juce::jlimit (-58.0f, -1.0f, p[1].getFloatValue());
                ob.gainDb = 0.0f;
                ob.bypass = (p[2].getIntValue() != 0);
                ob.solo = (p[3].getIntValue() != 0);
            }
        }

        insertRackEngine.setCompMultibandConfig (inst, cfg);
        restored[static_cast<std::size_t> (inst - 1)] = true;
    }

    for (int inst = 1; inst <= 2; ++inst)
        if (! restored[static_cast<std::size_t> (inst - 1)])
            insertRackEngine.setCompMultibandConfig (inst, j37dsp::MultibandDynamics::ExtendedConfig::makeDefault());
}

void FirstAudioProcessor::clearReferenceTrack()
{
    referenceListen.store (false, std::memory_order_release);
    referenceAb.clear();
    const juce::ScopedLock sl (referenceMetaLock);
    referenceFileName.clear();
}

juce::String FirstAudioProcessor::getReferenceFileName() const
{
    const juce::ScopedLock sl (referenceMetaLock);
    return referenceFileName;
}

void FirstAudioProcessor::setAssistantCapturing (bool on) noexcept
{
    assistantCapturing.store (on, std::memory_order_release);
}

void FirstAudioProcessor::resetAssistantCapture() noexcept
{
    assistantCapturing.store (false, std::memory_order_release);
    assistantCaptureCount.store (0, std::memory_order_release);
    assistantCaptureWritePos = 0;
}

float FirstAudioProcessor::getAssistantCapturedSeconds() const noexcept
{
    const auto sr = static_cast<double> (juce::jmax (1.0f, sampleRate));
    return static_cast<float> (static_cast<double> (assistantCaptureCount.load (std::memory_order_acquire)) / sr);
}

namespace
{
    struct AssistantParamMap
    {
        const char* semanticId;
        const char* apvtsId;
    };

    static constexpr std::array<AssistantParamMap, 10> kAssistantParamMap { {
        { "eq_hpf_hz",          "ins_eq1_b1_freq" },
        { "eq_mud_gain_db",     "ins_eq1_b2_gain" },
        { "deesser_amount",     "fx_de_esser" },
        { "comp_ratio",         "ins_comp1_ratio" },
        { "eq_harsh_gain_db",   "ins_eq1_b4_gain" },
        { "eq_res_gain_db",     "anti_res_depth" },
        { "eq_air_gain_db",     "tone" },
        { "stereo_width",       "stereo_width" },
        { "limiter_ceiling_db", "limiter_ceiling" },
        { "limiter_drive_db",   "limiter_gain" }
    } };
}

mibox::AssistantSuggestion FirstAudioProcessor::analyzeBufferForAssistant (
    const float* left, const float* right, int numSamples, double sr,
    mibox::AssistantProfile profile)
{
    const auto report = mibox::AudioFeatureAnalyzer::analyzeBuffer (left, right, numSamples, sr);

    mibox::ChainSnapshot snap;
    for (const auto& m : kAssistantParamMap)
    {
        if (auto* raw = parameters.getRawParameterValue (m.apvtsId))
        {
            float v = raw->load (std::memory_order_relaxed);
            if (std::strcmp (m.semanticId, "eq_air_gain_db") == 0)
                v = (v - 0.5f) * 24.0f;
            else if (std::strcmp (m.semanticId, "stereo_width") == 0)
                v = v * 2.0f;
            else if (std::strcmp (m.semanticId, "eq_res_gain_db") == 0)
                v = -v * 12.0f;
            snap.params[m.semanticId] = v;
        }
    }

    std::set<std::string> locked;
    return mibox::DspAssistant::generateSuggestion (report, profile, snap, locked);
}

mibox::AssistantSuggestion FirstAudioProcessor::analyzeCapturedAudio (mibox::AssistantProfile profile)
{
    assistantCapturing.store (false, std::memory_order_release);
    const std::size_t cap = std::min (assistantCaptureL.size(), assistantCaptureR.size());
    const std::size_t available = static_cast<std::size_t> (
        std::min<std::uint64_t> (assistantCaptureCount.load (std::memory_order_acquire), cap));
    if (available == 0u || cap == 0u)
    {
        mibox::AssistantSuggestion empty;
        empty.profile = profile;
        return empty;
    }

    std::vector<float> tmpL (assistantCaptureL.begin(),
                             assistantCaptureL.begin() + static_cast<std::ptrdiff_t> (available));
    std::vector<float> tmpR (assistantCaptureR.begin(),
                             assistantCaptureR.begin() + static_cast<std::ptrdiff_t> (available));
    return analyzeBufferForAssistant (tmpL.data(), tmpR.data(), static_cast<int> (available),
                                      static_cast<double> (juce::jmax (1.0f, sampleRate)), profile);
}

bool FirstAudioProcessor::applyAssistantSuggestion (const mibox::AssistantSuggestion& suggestion)
{
    if (suggestion.deltas.empty())
        return false;

    std::vector<std::pair<juce::String, float>> undoList;
    undoList.reserve (suggestion.deltas.size());
    bool anyApplied = false;

    for (const auto& d : suggestion.deltas)
    {
        const char* targetId = nullptr;
        for (const auto& m : kAssistantParamMap)
            if (d.paramId == m.semanticId) { targetId = m.apvtsId; break; }
        if (targetId == nullptr)
            continue;

        auto* param = parameters.getParameter (targetId);
        if (param == nullptr)
            continue;

        undoList.emplace_back (targetId, param->getValue());
        float mapped = d.afterValue;
        if (d.paramId == "eq_air_gain_db")
            mapped = 0.5f + d.afterValue / 24.0f;
        else if (d.paramId == "stereo_width")
            mapped = d.afterValue * 0.5f;
        else if (d.paramId == "eq_res_gain_db")
            mapped = std::clamp (-d.afterValue / 12.0f, 0.0f, 1.0f);

        const float norm = juce::jlimit (0.0f, 1.0f, param->convertTo0to1 (mapped));
        param->setValueNotifyingHost (norm);
        anyApplied = true;
    }

    if (anyApplied)
    {
        assistantUndoNormValues = std::move (undoList);
        assistantHasUndo = true;
    }
    return anyApplied;
}

bool FirstAudioProcessor::undoAssistantSuggestion()
{
    if (! assistantHasUndo)
        return false;

    for (const auto& entry : assistantUndoNormValues)
    {
        if (auto* param = parameters.getParameter (entry.first))
            param->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, entry.second));
    }
    assistantUndoNormValues.clear();
    assistantHasUndo = false;
    return true;
}

//==============================================================================
#if JUCE_ANDROID
namespace
{
    //  The standalone holder asks for zero inputs when the microphone permission
    //  is denied, but a saved DEVICESETUP can still carry `audioDeviceInChans`.
    //  AudioDeviceManager restores that mask before its output-only retry, so the
    //  retry asks for the microphone again and the app stays silent. The holder's
    //  settings are already loaded when createPluginFilter() runs, and this call
    //  happens before the holder reloads the device, so drop the mask here when the
    //  permission is not granted. If it is granted later, the default channel count
    //  rebuilds the mask; nothing is lost but the stale disabled-input setup.
    void dropSavedInputChannelsWithoutPermission()
    {
        if (juce::RuntimePermissions::isGranted (juce::RuntimePermissions::recordAudio))
        {
            j37diag::note ("android: microphone permission granted before the device opened");
            return;
        }

        j37diag::note ("android: microphone permission not granted, dropping saved input channels");

        if (auto* holder = juce::StandalonePluginHolder::getInstance())
        {
            if (auto* settings = holder->settings.get())
            {
                if (auto savedState = settings->getXmlValue ("audioSetup"))
                {
                    savedState->removeAttribute ("audioDeviceInChans");
                    settings->setValue ("audioSetup", savedState.get());
                }
                // Also set a flag to indicate permission was denied, so the UI can
                // show an appropriate message if needed
                settings->setValue ("microphonePermissionDenied", true);
            }
        }
    }
}
#endif

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    // The earliest point the native half is reached, and on Android the earliest
    // the diagnostic file can be named: the Java half has already written its
    // lifecycle lines by the time this runs, so the two halves share one file.
    j37diag::beginRunForThisPlatform ("createPluginFilter");

   #if JUCE_ANDROID
    dropSavedInputChannelsWithoutPermission();
   #endif

    auto* processor = new FirstAudioProcessor();
    j37diag::note ("native: plugin instance created");
    return processor;
}
