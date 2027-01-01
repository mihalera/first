// =============================================================================
//  Local per-module mini-presets (studio starting points) for MiBoX.
//
//  Covers 100% of all 48 ModuleKind values (core + optional + insert modules).
//  Every parameter ID and denormalised value is verified against
//  Source/ParameterTable.cpp.
//  For insert modules (insertComp, insertEq, insertFilter), IDs are stored as
//  suffixes and prefixed with "ins_comp<N>_", "ins_eq<N>_", or "ins_filter<N>_"
//  when applied by FirstAudioProcessorEditor::applyV4ModuleMiniPreset().
// =============================================================================
#pragma once

#include "Graph/ChainModel.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace mibox::ui
{
    struct MiniPresetParam
    {
        const char* paramId; // full ID for core modules; suffix for insert modules
        float denormValue;
    };

    struct ModuleMiniPreset
    {
        const char* name;
        const char* group;    // optional filter chip / section header (nullptr when ungrouped)
        const char* tag;      // concise uppercase badge pill (e.g. "WARM", "VOCAL", "PUNCH")
        const char* subtitle; // concise sonic recipe preview (" | " renders as middot)
        std::vector<MiniPresetParam> params;
    };

    inline std::vector<ModuleMiniPreset> getModuleMiniPresets (ModuleKind kind)
    {
        using K = ModuleKind;

        switch (kind)
        {
            case K::tape:
                return {
                    { "Clean Subtle Polish", "MASTER & BUS", "CLEAN", "30 IPS | Drive 16% | Flux 35%", {
                        { "tape_type", 0.0f }, { "speed", 2.0f }, { "tracks", 0.0f },
                        { "drive", 0.16f }, { "bias", 0.50f }, { "flux", 0.35f },
                        { "wear", 0.0f }, { "mechanics", 0.0f }, { "tone", 0.52f } } },
                    { "Warm Master 30 IPS", "MASTER & BUS", "WARM", "30 IPS | Drive 28% | Flux 55%", {
                        { "tape_type", 0.0f }, { "speed", 2.0f }, { "tracks", 0.0f },
                        { "drive", 0.28f }, { "bias", 0.48f }, { "flux", 0.55f },
                        { "wear", 0.04f }, { "mechanics", 0.06f }, { "tone", 0.54f } } },
                    { "70s Glue 15 IPS", "MASTER & BUS", "GLUE", "15 IPS | Drive 46% | Wear 14%", {
                        { "tape_type", 1.0f }, { "speed", 1.0f }, { "tracks", 1.0f },
                        { "drive", 0.46f }, { "bias", 0.42f }, { "flux", 0.62f },
                        { "wear", 0.14f }, { "mechanics", 0.18f }, { "tone", 0.46f } } },
                    { "Broadcast 15 IPS", "MASTER & BUS", "VOICE", "15 IPS | Drive 34% | Tone 58%", {
                        { "tape_type", 2.0f }, { "speed", 1.0f }, { "tracks", 0.0f },
                        { "drive", 0.34f }, { "bias", 0.52f }, { "flux", 0.48f },
                        { "wear", 0.06f }, { "mechanics", 0.05f }, { "tone", 0.58f } } },
                    { "Punchy Drum Tape", "INSTRUMENTS", "DRUMS", "15 IPS | Drive 58% | Flux 75%", {
                        { "tape_type", 5.0f }, { "speed", 1.0f }, { "tracks", 0.0f },
                        { "drive", 0.58f }, { "bias", 0.54f }, { "flux", 0.75f },
                        { "wear", 0.08f }, { "mechanics", 0.04f }, { "tone", 0.56f } } },
                    { "Saturated Bass Tape", "INSTRUMENTS", "BASS", "15 IPS | Drive 64% | Tone 40%", {
                        { "tape_type", 3.0f }, { "speed", 1.0f }, { "tracks", 1.0f },
                        { "drive", 0.64f }, { "bias", 0.44f }, { "flux", 0.72f },
                        { "wear", 0.10f }, { "mechanics", 0.08f }, { "tone", 0.40f } } },
                    { "Lo-Fi Cassette 7.5 IPS", "CHARACTER", "LO-FI", "7.5 IPS | Wear 55% | Wow 28%", {
                        { "tape_type", 4.0f }, { "speed", 0.0f }, { "tracks", 2.0f },
                        { "drive", 0.62f }, { "bias", 0.30f }, { "flux", 0.70f },
                        { "wear", 0.55f }, { "mechanics", 0.62f }, { "wow", 0.28f },
                        { "flutter", 0.32f }, { "tone", 0.34f } } },
                };

            case K::insertComp:
                // Modes: 0=VCA, 1=FET, 2=OPTO, 3=TUBE, 4=BUS, 5=CLEAN, 6=MB, 7=OTT
                return {
                    { "Vocal 1176 Fast", "ANALOG", "FET", "1176 fast | In +6 dB | 4:1", {
                        { "mode", 1.0f }, { "input", 6.0f }, { "fet_ratio", 0.0f },
                        { "attack", 1.5f }, { "release", 60.0f }, { "makeup", 3.0f },
                        { "mix", 100.0f } } },
                    { "Opto Smooth Vocal", "ANALOG", "OPTO", "LA-2A style | Red 48% | Emph 25%", {
                        { "mode", 2.0f }, { "peak_red", 48.0f }, { "opto_limit", 0.0f },
                        { "makeup", 3.5f }, { "emphasis", 25.0f }, { "mix", 100.0f } } },
                    { "Vari-Mu Warm Master", "ANALOG", "TUBE", "Vari-Mu | Thr -16 dB | Knee 10", {
                        { "mode", 3.0f }, { "thresh", -16.0f }, { "tube_tc", 2.0f },
                        { "makeup", 2.0f }, { "knee", 10.0f }, { "mix", 100.0f } } },
                    { "SSL Bus Glue", "ANALOG", "BUS", "G-Bus 4:1 | Thr -14 dB | Auto Rel", {
                        { "mode", 4.0f }, { "thresh", -14.0f }, { "bus_ratio", 1.0f },
                        { "bus_attack", 4.0f }, { "bus_release", 4.0f }, { "makeup", 2.5f },
                        { "mix", 100.0f } } },
                    { "VCA Snare Punch", "ANALOG", "VCA", "4:1 punch | Att 12 ms | Rel 75 ms", {
                        { "mode", 0.0f }, { "thresh", -20.0f }, { "ratio", 4.0f },
                        { "attack", 12.0f }, { "release", 75.0f }, { "knee", 3.0f },
                        { "makeup", 3.0f }, { "mix", 100.0f } } },
                    { "Transparent Leveler", "ANALOG", "CLEAN", "2.2:1 gentle | Auto Rel | Knee 8", {
                        { "mode", 5.0f }, { "thresh", -18.0f }, { "ratio", 2.2f },
                        { "attack", 15.0f }, { "release", 160.0f }, { "auto_rel", 1.0f },
                        { "knee", 8.0f }, { "mix", 100.0f } } },
                    { "MB Tame Harshness", "MULTIBAND / OTT", "MB", "Multiband | Range 8 dB | 3.2:1", {
                        { "mode", 6.0f }, { "thresh", -20.0f }, { "ratio", 3.2f },
                        { "attack", 6.0f }, { "release", 110.0f }, { "mb_range", 8.0f },
                        { "mix", 100.0f } } },
                    { "OTT Pop Punch", "MULTIBAND / OTT", "OTT", "Up 55% | Down 65% | Mix 35%", {
                        { "mode", 7.0f }, { "upward", 0.55f }, { "ott_down", 65.0f },
                        { "ott_time", 75.0f }, { "ott_low", 1.5f }, { "ott_mid", 0.0f },
                        { "ott_high", 2.5f }, { "mix", 35.0f } } },
                    { "Drum Smash Parallel", "CREATIVE", "PAR", "All-buttons FET | In +14 dB | Mix 38%", {
                        { "mode", 1.0f }, { "input", 14.0f }, { "fet_ratio", 4.0f },
                        { "attack", 5.0f }, { "release", 90.0f }, { "makeup", 4.0f },
                        { "mix", 38.0f } } },
                };

            case K::insertEq:
                // Band types: 0=BELL, 1=LOW SHELF, 2=HIGH SHELF, 3=HP, 4=LP, 5=NOTCH
                return {
                    { "Vocal Air & Clarity", "MIXING", "VOCAL", "HP 85 Hz | -2.5 mud | +3 air", {
                        { "b1_type", 3.0f }, { "b1_freq", 85.0f },  { "b1_q", 0.71f },
                        { "b2_type", 0.0f }, { "b2_freq", 260.0f }, { "b2_gain", -2.5f }, { "b2_q", 1.8f },
                        { "b3_type", 0.0f }, { "b3_freq", 3200.0f },{ "b3_gain", 2.5f },  { "b3_q", 1.2f },
                        { "b4_type", 2.0f }, { "b4_freq", 11000.0f },{ "b4_gain", 3.0f }, { "b4_q", 0.71f },
                        { "out_gain", 0.0f } } },
                    { "Mud Cleanup 250 Hz", "MIXING", "CLEAN", "HP 45 Hz | -3.5 250 Hz | -1.5 480", {
                        { "b1_type", 3.0f }, { "b1_freq", 45.0f },  { "b1_q", 0.71f },
                        { "b2_type", 0.0f }, { "b2_freq", 250.0f }, { "b2_gain", -3.5f }, { "b2_q", 1.6f },
                        { "b3_type", 0.0f }, { "b3_freq", 480.0f }, { "b3_gain", -1.5f }, { "b3_q", 2.2f },
                        { "out_gain", 0.5f } } },
                    { "De-Harsh Dynamic 3.2 kHz", "MIXING", "DYN", "Dynamic -6 dB @ 3.2k & 6.5k", {
                        { "b1_type", 0.0f }, { "b1_freq", 3200.0f },{ "b1_gain", 0.0f },  { "b1_q", 3.2f },
                        { "b1_dyn_range", -6.0f }, { "b1_dyn_thresh", -20.0f },
                        { "b2_type", 0.0f }, { "b2_freq", 6500.0f },{ "b2_gain", 0.0f },  { "b2_q", 4.0f },
                        { "b2_dyn_range", -4.5f }, { "b2_dyn_thresh", -22.0f },
                        { "out_gain", 0.0f } } },
                    { "Tight Sub HPF 35 Hz", "MASTERING", "MASTER", "HP 35 Hz | +1 dB @ 95 Hz", {
                        { "b1_type", 3.0f }, { "b1_freq", 35.0f },  { "b1_q", 0.71f },
                        { "b2_type", 0.0f }, { "b2_freq", 95.0f },  { "b2_gain", 1.0f },  { "b2_q", 1.0f },
                        { "out_gain", 0.0f } } },
                    { "Master Gentle Smile", "MASTERING", "MASTER", "Low +1.5 | -1 mid | Air +1.8 dB", {
                        { "b1_type", 3.0f }, { "b1_freq", 28.0f },  { "b1_q", 0.71f },
                        { "b2_type", 1.0f }, { "b2_freq", 90.0f },  { "b2_gain", 1.5f },  { "b2_q", 0.71f },
                        { "b3_type", 0.0f }, { "b3_freq", 420.0f }, { "b3_gain", -1.0f }, { "b3_q", 1.2f },
                        { "b4_type", 2.0f }, { "b4_freq", 10500.0f },{ "b4_gain", 1.8f }, { "b4_q", 0.71f },
                        { "out_gain", -0.5f } } },
                    { "Warm Analog Tilt", "MASTERING", "WARM", "Low +2 dB | High -1.8 dB tilt", {
                        { "b1_type", 1.0f }, { "b1_freq", 180.0f }, { "b1_gain", 2.0f },  { "b1_q", 0.60f },
                        { "b2_type", 2.0f }, { "b2_freq", 4500.0f },{ "b2_gain", -1.8f }, { "b2_q", 0.60f },
                        { "out_gain", 0.0f } } },
                    { "Telephone Lo-Fi", "CREATIVE", "LO-FI", "BP 420-3.2k | +4.5 dB @ 1.6 kHz", {
                        { "b1_type", 3.0f }, { "b1_freq", 420.0f }, { "b1_q", 1.2f },
                        { "b2_type", 0.0f }, { "b2_freq", 1600.0f },{ "b2_gain", 4.5f },  { "b2_q", 1.5f },
                        { "b3_type", 4.0f }, { "b3_freq", 3200.0f },{ "b3_q", 1.2f },
                        { "out_gain", 1.0f } } },
                };

            case K::insertFilter:
                // Modes: 0=LP, 1=HP, 2=BP
                return {
                    { "Vocal HPF 80 Hz", nullptr, "HPF", "High-pass 80 Hz | Q 0.71", {
                        { "mode", 1.0f }, { "cutoff", 80.0f }, { "resonance", 0.71f }, { "mix", 100.0f } } },
                    { "Sub Rumble Cut 35 Hz", nullptr, "HPF", "High-pass 35 Hz | Sub clean", {
                        { "mode", 1.0f }, { "cutoff", 35.0f }, { "resonance", 0.71f }, { "mix", 100.0f } } },
                    { "Warm High Roll-Off", nullptr, "LPF", "Low-pass 9.5 kHz | Smooth top", {
                        { "mode", 0.0f }, { "cutoff", 9500.0f }, { "resonance", 0.71f }, { "mix", 100.0f } } },
                    { "Lo-Fi Bandpass Radio", nullptr, "LO-FI", "Bandpass 1.45 kHz | Res 2.2", {
                        { "mode", 2.0f }, { "cutoff", 1450.0f }, { "resonance", 2.2f }, { "mix", 100.0f } } },
                    { "Resonant Synth Sweep", nullptr, "SYNTH", "Low-pass 1.8 kHz | Res 5.5 | 80%", {
                        { "mode", 0.0f }, { "cutoff", 1800.0f }, { "resonance", 5.5f }, { "mix", 80.0f } } },
                };

            case K::space:
                return {
                    { "Intimate Vocal Plate", "VOCAL", "PLATE", "Size 42% | Pre 24 ms | Duck 25%", {
                        { "reverb", 0.24f }, { "reverb_size", 0.42f }, { "reverb_predelay", 24.0f },
                        { "reverb_damp", 0.56f }, { "reverb_width", 1.25f }, { "reverb_lowcut", 180.0f },
                        { "reverb_duck", 0.25f }, { "reverb_duck_thresh", -24.0f } } },
                    { "Ducking Pop Vocal", "VOCAL", "POP", "Size 64% | Pre 38 ms | Duck 62%", {
                        { "reverb", 0.36f }, { "reverb_size", 0.64f }, { "reverb_predelay", 38.0f },
                        { "reverb_damp", 0.48f }, { "reverb_width", 1.45f }, { "reverb_lowcut", 220.0f },
                        { "reverb_duck", 0.62f }, { "reverb_duck_thresh", -22.0f } } },
                    { "Studio Ambience", "ROOMS", "ROOM", "Size 24% | Pre 8 ms | Short tail", {
                        { "reverb", 0.14f }, { "reverb_size", 0.24f }, { "reverb_predelay", 8.0f },
                        { "reverb_damp", 0.68f }, { "reverb_width", 1.05f }, { "reverb_lowcut", 140.0f } } },
                    { "Tight Drum Room", "ROOMS", "DRUMS", "Size 34% | Pre 12 ms | Width 120%", {
                        { "reverb", 0.22f }, { "reverb_size", 0.34f }, { "reverb_predelay", 12.0f },
                        { "reverb_damp", 0.60f }, { "reverb_width", 1.20f }, { "reverb_lowcut", 160.0f } } },
                    { "Lush Modern Hall", "SPACES", "HALL", "Size 78% | Pre 42 ms | Width 160%", {
                        { "reverb", 0.42f }, { "reverb_size", 0.78f }, { "reverb_predelay", 42.0f },
                        { "reverb_damp", 0.44f }, { "reverb_width", 1.60f }, { "reverb_lowcut", 200.0f } } },
                    { "Dark Cathedral Tail", "SPACES", "DARK", "Size 94% | Damp 78% | Wide tail", {
                        { "reverb", 0.56f }, { "reverb_size", 0.94f }, { "reverb_predelay", 58.0f },
                        { "reverb_damp", 0.78f }, { "reverb_width", 1.75f }, { "reverb_lowcut", 260.0f } } },
                };

            case K::delay:
                return {
                    { "Quarter Note Vocal", "SYNC", "SYNC", "Modern 1/4 | FB 30% | Cut 220 Hz", {
                        { "delay_type", 2.0f }, { "delay_sync", 1.0f }, { "delay_time", 420.0f },
                        { "delay_feedback", 0.30f }, { "delay_tone", 0.55f }, { "delay_lowcut", 220.0f },
                        { "delay_damp", 0.28f }, { "delay_pingpong", 0.0f } } },
                    { "Dotted 8th Ping-Pong", "SYNC", "WIDE", "Ping-Pong 1/8D | FB 42% | Tone 62%", {
                        { "delay_type", 2.0f }, { "delay_sync", 1.0f }, { "delay_time", 375.0f },
                        { "delay_feedback", 0.42f }, { "delay_tone", 0.62f }, { "delay_lowcut", 250.0f },
                        { "delay_pingpong", 1.0f } } },
                    { "Filtered Throw Delay", "SYNC", "THROW", "Tape sync | FB 52% | Damp 58%", {
                        { "delay_type", 0.0f }, { "delay_sync", 1.0f }, { "delay_time", 500.0f },
                        { "delay_feedback", 0.52f }, { "delay_tone", 0.36f }, { "delay_lowcut", 380.0f },
                        { "delay_damp", 0.58f }, { "delay_pingpong", 0.75f } } },
                    { "Slapback Echo", "FREE TIME", "SLAP", "Tape 110 ms | FB 14% | Warm", {
                        { "delay_type", 0.0f }, { "delay_sync", 0.0f }, { "delay_time", 110.0f },
                        { "delay_feedback", 0.14f }, { "delay_tone", 0.48f }, { "delay_lowcut", 180.0f } } },
                    { "Stereo Haas Widener", "FREE TIME", "HAAS", "Modern 24 ms | FB 0% | Ping-Pong", {
                        { "delay_type", 2.0f }, { "delay_sync", 0.0f }, { "delay_time", 24.0f },
                        { "delay_feedback", 0.0f }, { "delay_tone", 0.55f }, { "delay_pingpong", 1.0f },
                        { "delay_lowcut", 160.0f } } },
                    { "Dark Dub Tape", "CHARACTER", "DUB", "BBD sync | FB 58% | Damp 68%", {
                        { "delay_type", 1.0f }, { "delay_sync", 1.0f }, { "delay_time", 360.0f },
                        { "delay_feedback", 0.58f }, { "delay_tone", 0.32f }, { "delay_lowcut", 280.0f },
                        { "delay_damp", 0.68f }, { "delay_pingpong", 0.85f } } },
                };

            case K::dynamics:
                return {
                    { "Drum Attack Snap", nullptr, "DRUMS", "Att +52% | Sus -22% | Mix 75%", {
                        { "transient_mix", 0.75f }, { "transient_attack", 0.52f },
                        { "transient_sustain", -0.22f }, { "transient_attack_time", 2.5f },
                        { "transient_release_time", 90.0f } } },
                    { "Tight Room Tamer", nullptr, "TIGHT", "Att +15% | Sus -48% | Mix 65%", {
                        { "transient_mix", 0.65f }, { "transient_attack", 0.15f },
                        { "transient_sustain", -0.48f }, { "transient_attack_time", 4.0f },
                        { "transient_release_time", 140.0f } } },
                    { "Acoustic Sustain Bloom", nullptr, "BLOOM", "Att -10% | Sus +38% | 220 ms", {
                        { "transient_mix", 0.60f }, { "transient_attack", -0.10f },
                        { "transient_sustain", 0.38f }, { "transient_attack_time", 6.0f },
                        { "transient_release_time", 220.0f } } },
                    { "Soften Harsh Hits", nullptr, "SOFT", "Att -45% | Sus +18% | 1.5 ms", {
                        { "transient_mix", 0.70f }, { "transient_attack", -0.45f },
                        { "transient_sustain", 0.18f }, { "transient_attack_time", 1.5f },
                        { "transient_release_time", 120.0f } } },
                    { "Parallel Smack", nullptr, "PAR", "Att +78% | Sus +25% | Mix 45%", {
                        { "transient_mix", 0.45f }, { "transient_attack", 0.78f },
                        { "transient_sustain", 0.25f }, { "transient_attack_time", 2.0f },
                        { "transient_release_time", 160.0f } } },
                };

            case K::satValve:
                return {
                    { "Subtle Mastering Warmth", nullptr, "SUBTLE", "Drive 22% | Bias 50%", {
                        { "valve_type", 0.0f }, { "sat_valve_drive", 0.22f },
                        { "sat_valve_bias", 0.50f }, { "sat_valve_tone", 0.52f } } },
                    { "Vocal Tube Sheen", nullptr, "WARM", "Drive 42% | Bias 58%", {
                        { "valve_type", 1.0f }, { "sat_valve_drive", 0.42f },
                        { "sat_valve_bias", 0.58f }, { "sat_valve_tone", 0.60f } } },
                    { "Crunchy EL34 Drive", nullptr, "STUDIO", "Drive 68% | Bias 62%", {
                        { "valve_type", 2.0f }, { "sat_valve_drive", 0.68f },
                        { "sat_valve_bias", 0.62f }, { "sat_valve_tone", 0.56f } } },
                    { "Hot 300B Saturation", nullptr, "DRIVE", "Drive 85% | Bias 68%", {
                        { "valve_type", 4.0f }, { "sat_valve_drive", 0.85f },
                        { "sat_valve_bias", 0.68f }, { "sat_valve_tone", 0.48f } } },
                    { "Lo-Fi Broken Tube", nullptr, "WARM", "Drive 92% | Bias 28%", {
                        { "valve_type", 3.0f }, { "sat_valve_drive", 0.92f },
                        { "sat_valve_bias", 0.28f }, { "sat_valve_tone", 0.36f } } },
                };

            case K::satPentode:
                return {
                    { "Subtle Pentode Air", nullptr, "SUBTLE", "Drive 24% | Bias 50%", {
                        { "pentode_type", 0.0f }, { "sat_pentode_drive", 0.24f },
                        { "sat_pentode_bias", 0.50f }, { "sat_pentode_tone", 0.58f } } },
                    { "Vocal Edge EF86", nullptr, "VOCAL", "Drive 48% | Bias 60%", {
                        { "pentode_type", 0.0f }, { "sat_pentode_drive", 0.48f },
                        { "sat_pentode_bias", 0.60f }, { "sat_pentode_tone", 0.62f } } },
                    { "Aggressive 6SJ7 Grit", nullptr, "DRIVE", "Drive 72% | Bias 65%", {
                        { "pentode_type", 1.0f }, { "sat_pentode_drive", 0.72f },
                        { "sat_pentode_bias", 0.65f }, { "sat_pentode_tone", 0.52f } } },
                    { "Hot Overdrive", nullptr, "DRIVE", "Drive 88% | Bias 72%", {
                        { "pentode_type", 2.0f }, { "sat_pentode_drive", 0.88f },
                        { "sat_pentode_bias", 0.72f }, { "sat_pentode_tone", 0.45f } } },
                };

            case K::satTriode:
                return {
                    { "Subtle Triode Bloom", nullptr, "SUBTLE", "Drive 22% | Bias 50%", {
                        { "triode_type", 0.0f }, { "sat_triode_drive", 0.22f },
                        { "sat_triode_bias", 0.50f }, { "sat_triode_tone", 0.50f } } },
                    { "Silky 12AU7 Vocal", nullptr, "WARM", "Drive 40% | Bias 58%", {
                        { "triode_type", 1.0f }, { "sat_triode_drive", 0.40f },
                        { "sat_triode_bias", 0.58f }, { "sat_triode_tone", 0.58f } } },
                    { "Rich 6SN7 Body", nullptr, "STUDIO", "Drive 62% | Bias 62%", {
                        { "triode_type", 2.0f }, { "sat_triode_drive", 0.62f },
                        { "sat_triode_bias", 0.62f }, { "sat_triode_tone", 0.46f } } },
                    { "Hot 2A3 Drive", nullptr, "DRIVE", "Drive 84% | Bias 66%", {
                        { "triode_type", 3.0f }, { "sat_triode_drive", 0.84f },
                        { "sat_triode_bias", 0.66f }, { "sat_triode_tone", 0.50f } } },
                };

            case K::satTransistor:
                return {
                    { "Clean Class-A Glow", nullptr, "SUBTLE", "Drive 24% | Bias 48%", {
                        { "transistor_type", 0.0f }, { "sat_transistor_drive", 0.24f },
                        { "sat_transistor_bias", 0.48f }, { "sat_transistor_tone", 0.52f } } },
                    { "Console Punch Push", nullptr, "STUDIO", "Drive 50% | Bias 40%", {
                        { "transistor_type", 1.0f }, { "sat_transistor_drive", 0.50f },
                        { "sat_transistor_bias", 0.40f }, { "sat_transistor_tone", 0.58f } } },
                    { "Fuzzy Germanium", nullptr, "STUDIO", "Drive 78% | Bias 62%", {
                        { "transistor_type", 2.0f }, { "sat_transistor_drive", 0.78f },
                        { "sat_transistor_bias", 0.62f }, { "sat_transistor_tone", 0.42f } } },
                    { "Aggressive Silicon", nullptr, "DRIVE", "Drive 86% | Bias 28%", {
                        { "transistor_type", 3.0f }, { "sat_transistor_drive", 0.86f },
                        { "sat_transistor_bias", 0.28f }, { "sat_transistor_tone", 0.60f } } },
                };

            case K::satTransformer:
                return {
                    { "Subtle Iron Weight", nullptr, "SUBTLE", "Drive 22% | Bias 45%", {
                        { "transformer_type", 0.0f }, { "sat_transformer_drive", 0.22f },
                        { "sat_transformer_bias", 0.45f }, { "sat_transformer_tone", 0.48f } } },
                    { "Mix Bus Console Iron", nullptr, "STUDIO", "Drive 44% | Bias 35%", {
                        { "transformer_type", 1.0f }, { "sat_transformer_drive", 0.44f },
                        { "sat_transformer_bias", 0.35f }, { "sat_transformer_tone", 0.52f } } },
                    { "Thick Low-End Core", nullptr, "STUDIO", "Drive 66% | Bias 55%", {
                        { "transformer_type", 2.0f }, { "sat_transformer_drive", 0.66f },
                        { "sat_transformer_bias", 0.55f }, { "sat_transformer_tone", 0.38f } } },
                    { "Overdriven Output Xfmr", nullptr, "DRIVE", "Drive 84% | Bias 62%", {
                        { "transformer_type", 3.0f }, { "sat_transformer_drive", 0.84f },
                        { "sat_transformer_bias", 0.62f }, { "sat_transformer_tone", 0.46f } } },
                };

            case K::satFold:
                return {
                    { "Gentle West-Coast Fold", nullptr, "SUBTLE", "Drive 26% | Bias 48% | Tone 56%", {
                        { "sat_fold_drive", 0.26f }, { "sat_fold_bias", 0.48f },
                        { "sat_fold_tone", 0.56f } } },
                    { "Metallic Synth Edge", nullptr, "STUDIO", "Drive 58% | Bias 60% | Tone 68%", {
                        { "sat_fold_drive", 0.58f }, { "sat_fold_bias", 0.60f },
                        { "sat_fold_tone", 0.68f } } },
                    { "808 Aggressive Fold", nullptr, "DRIVE", "Drive 72% | Bias 54% | Tone 42%", {
                        { "sat_fold_drive", 0.72f }, { "sat_fold_bias", 0.54f },
                        { "sat_fold_tone", 0.42f } } },
                    { "Extreme Harmonic Wrap", nullptr, "DRIVE", "Drive 92% | Bias 72% | Tone 60%", {
                        { "sat_fold_drive", 0.92f }, { "sat_fold_bias", 0.72f },
                        { "sat_fold_tone", 0.60f } } },
                };

            case K::satGlass:
                return {
                    { "Crystal Air Polish", nullptr, "AIR", "Drive 20% | Bias 50% | Tone 68%", {
                        { "sat_glass_drive", 0.20f }, { "sat_glass_bias", 0.50f },
                        { "sat_glass_tone", 0.68f } } },
                    { "Vocal Sparkle Edge", nullptr, "AIR", "Drive 42% | Bias 56% | Tone 74%", {
                        { "sat_glass_drive", 0.42f }, { "sat_glass_bias", 0.56f },
                        { "sat_glass_tone", 0.74f } } },
                    { "Bright Acoustic Sheen", nullptr, "AIR", "Drive 54% | Bias 46% | Tone 80%", {
                        { "sat_glass_drive", 0.54f }, { "sat_glass_bias", 0.46f },
                        { "sat_glass_tone", 0.80f } } },
                    { "Glassy Lead Presence", nullptr, "AIR", "Drive 76% | Bias 62% | Tone 70%", {
                        { "sat_glass_drive", 0.76f }, { "sat_glass_bias", 0.62f },
                        { "sat_glass_tone", 0.70f } } },
                };

            case K::satDigital:
                return {
                    { "12-Bit Vintage Sampler", nullptr, "LO-FI", "Drive 38% | Bias 45%", {
                        { "digital_type", 0.0f }, { "sat_digital_drive", 0.38f },
                        { "sat_digital_bias", 0.45f }, { "sat_digital_tone", 0.44f } } },
                    { "Clean Hard Clip", nullptr, "SUBTLE", "Drive 52% | Bias 50%", {
                        { "digital_type", 1.0f }, { "sat_digital_drive", 0.52f },
                        { "sat_digital_bias", 0.50f }, { "sat_digital_tone", 0.58f } } },
                    { "Bit-Edge Grit", nullptr, "STUDIO", "Drive 74% | Bias 38%", {
                        { "digital_type", 2.0f }, { "sat_digital_drive", 0.74f },
                        { "sat_digital_bias", 0.38f }, { "sat_digital_tone", 0.50f } } },
                    { "Broken Converter", nullptr, "DRIVE", "Drive 90% | Bias 25%", {
                        { "digital_type", 3.0f }, { "sat_digital_drive", 0.90f },
                        { "sat_digital_bias", 0.25f }, { "sat_digital_tone", 0.35f } } },
                };

            case K::ampCab:
                return {
                    { "Clean Boutique Head", nullptr, "SUBTLE", "Cabinet 25% | Bias 50% | Sag 12%", {
                        { "cabinet", 0.25f }, { "amp_bias", 0.50f },
                        { "sag", 0.12f }, { "presence", 0.52f } } },
                    { "Edge of Breakup Combo", nullptr, "STUDIO", "Cabinet 45% | Bias 58% | Sag 26%", {
                        { "cabinet", 0.45f }, { "amp_bias", 0.58f },
                        { "sag", 0.26f }, { "presence", 0.58f } } },
                    { "Modern 4x12 Crunch", nullptr, "STUDIO", "Cabinet 85% | Bias 45% | Sag 18%", {
                        { "cabinet", 0.85f }, { "amp_bias", 0.45f },
                        { "sag", 0.18f }, { "presence", 0.68f } } },
                    { "Warm Studio Mic", nullptr, "WARM", "Cabinet 50% | Bias 62% | Sag 22%", {
                        { "cabinet", 0.50f }, { "amp_bias", 0.62f },
                        { "sag", 0.22f }, { "presence", 0.42f } } },
                    { "Neural Direct Blend", nullptr, "STUDIO", "Mix 65% | Mix 55% | Cabinet 0%", {
                        { "neural_mix", 0.65f }, { "ir_mix", 0.55f },
                        { "cabinet", 0.0f } } },
                };

            case K::preamp:
                return {
                    { "Clean 1073 Lift", nullptr, "SUBTLE", "Preamp 24% | Distortion 6%", {
                        { "preamp", 0.24f }, { "distortion", 0.06f } } },
                    { "Warm Console Push", nullptr, "WARM", "Preamp 52% | Distortion 25%", {
                        { "preamp", 0.52f }, { "distortion", 0.25f } } },
                    { "Driven Mic Pre", nullptr, "STUDIO", "Preamp 80% | Distortion 55%", {
                        { "preamp", 0.80f }, { "distortion", 0.55f } } },
                    { "Aggressive Line Clip", nullptr, "DRIVE", "Preamp 94% | Distortion 76%", {
                        { "preamp", 0.94f }, { "distortion", 0.76f } } },
                };

            case K::diBox:
                return {
                    { "Transparent Active DI", nullptr, "SUBTLE", "Di 22% | Load 25% | Transformer 12%", {
                        { "di", 0.22f }, { "di_load", 0.25f }, { "di_transformer", 0.12f },
                        { "di_pad", 0.0f } } },
                    { "Warm Bass Passive DI", nullptr, "WARM", "Di 55% | Load 52% | Transformer 68%", {
                        { "di", 0.55f }, { "di_load", 0.52f }, { "di_transformer", 0.68f },
                        { "di_pad", 0.0f } } },
                    { "High-Z Guitar Sparkle", nullptr, "AIR", "Di 42% | Load 18% | Transformer 34%", {
                        { "di", 0.42f }, { "di_load", 0.18f }, { "di_transformer", 0.34f },
                        { "di_pad", 0.0f } } },
                    { "Padded Hot Synth DI", nullptr, "DRIVE", "Di 60% | Load 45% | Transformer 58%", {
                        { "di", 0.60f }, { "di_load", 0.45f }, { "di_transformer", 0.58f },
                        { "di_pad", 1.0f } } },
                };

            case K::vinyl:
                return {
                    { "Direct-Metal Master", nullptr, "STUDIO", "Curated studio setting", {
                        { "vinyl_type", 5.0f }, { "vinyl_speed", 0.0f }, { "vinyl_generation", 1.0f },
                        { "vinyl_dust", 0.0f }, { "vinyl_crackle", 0.0f }, { "vinyl_warp", 0.0f } } },
                    { "Subtle Studio Wax", nullptr, "SUBTLE", "Dust 12%", {
                        { "vinyl_type", 0.0f }, { "vinyl_speed", 0.0f }, { "vinyl_dust", 0.12f },
                        { "vinyl_crackle", 0.08f }, { "vinyl_warp", 0.05f }, { "vinyl_rumble", 0.05f } } },
                    { "Dusty 45 Lo-Fi", nullptr, "LO-FI", "Dust 45%", {
                        { "vinyl_type", 1.0f }, { "vinyl_speed", 1.0f }, { "vinyl_dust", 0.45f },
                        { "vinyl_crackle", 0.38f }, { "vinyl_warp", 0.28f }, { "vinyl_rumble", 0.22f } } },
                    { "Worn 78 Antique", nullptr, "LO-FI", "Dust 68%", {
                        { "vinyl_type", 2.0f }, { "vinyl_speed", 2.0f }, { "vinyl_dust", 0.68f },
                        { "vinyl_crackle", 0.62f }, { "vinyl_scratch", 0.35f }, { "vinyl_warp", 0.42f } } },
                    { "Dubplate Crate Cut", nullptr, "LO-FI", "Dust 32%", {
                        { "vinyl_type", 3.0f }, { "vinyl_speed", 1.0f }, { "vinyl_dust", 0.32f },
                        { "vinyl_crackle", 0.28f }, { "vinyl_clicks", 0.20f }, { "vinyl_rumble", 0.30f } } },
                };

            case K::limiter:
                // Modes: 0=Transparent, 1=Punch, 2=True Peak
                return {
                    { "Streaming -1 dBTP", nullptr, "STREAM", "True Peak -1.0 dBTP | Gain +2 dB", {
                        { "limiter_mode", 2.0f }, { "limiter_ceiling", -1.0f }, { "limiter_gain", 2.0f },
                        { "limiter_release", 80.0f }, { "limiter_lookahead", 1.5f } } },
                    { "Transparent Master", nullptr, "MASTER", "Transparent -0.8 dB | Rel 110 ms", {
                        { "limiter_mode", 0.0f }, { "limiter_ceiling", -0.8f }, { "limiter_gain", 2.5f },
                        { "limiter_release", 110.0f }, { "limiter_lookahead", 2.0f } } },
                    { "Loud Club Master", nullptr, "CLUB", "Punch -0.3 dB | Gain +5.5 dB", {
                        { "limiter_mode", 1.0f }, { "limiter_ceiling", -0.3f }, { "limiter_gain", 5.5f },
                        { "limiter_release", 45.0f }, { "limiter_lookahead", 1.0f } } },
                    { "Gentle Bus Safety", nullptr, "BUS", "True Peak -0.5 dB | Safety 0 dB", {
                        { "limiter_mode", 2.0f }, { "limiter_ceiling", -0.5f }, { "limiter_gain", 0.0f },
                        { "limiter_release", 120.0f }, { "limiter_lookahead", 2.0f } } },
                    { "Broadcast Compliance", nullptr, "VOICE", "True Peak -2.0 dBTP | Look 2.5 ms", {
                        { "limiter_mode", 2.0f }, { "limiter_ceiling", -2.0f }, { "limiter_gain", 1.5f },
                        { "limiter_release", 90.0f }, { "limiter_lookahead", 2.5f } } },
                };

            case K::clipper:
                // Curves: 0=Tanh, 1=Cubic, 2=Arctan, 3=Quintic
                return {
                    { "Transparent Peak Shave", nullptr, "SOFT", "Soft Tanh | +1.8 dB | Ceil -0.3", {
                        { "clipper_soft_mode", 1.0f }, { "clipper_curve", 0.0f },
                        { "clipper_drive", 1.8f }, { "clipper_ceiling", -0.3f }, { "clipper_knee", 0.35f } } },
                    { "Soft Tape Clip", nullptr, "WARM", "Soft Cubic | +4.5 dB | Knee 65%", {
                        { "clipper_soft_mode", 1.0f }, { "clipper_curve", 1.0f },
                        { "clipper_drive", 4.5f }, { "clipper_ceiling", -0.5f }, { "clipper_knee", 0.65f } } },
                    { "Warm Master Cushion", nullptr, "MASTER", "Soft Quintic | +2.8 dB | Ceil -0.6", {
                        { "clipper_soft_mode", 1.0f }, { "clipper_curve", 3.0f },
                        { "clipper_drive", 2.8f }, { "clipper_ceiling", -0.6f }, { "clipper_knee", 0.55f } } },
                    { "Hard Drum Punch", nullptr, "HARD", "Hard clip | +3.5 dB | Ceil -0.2", {
                        { "clipper_soft_mode", 0.0f }, { "clipper_curve", 0.0f },
                        { "clipper_drive", 3.5f }, { "clipper_ceiling", -0.2f }, { "clipper_knee", 0.0f } } },
                    { "808 Aggressive Clip", nullptr, "808", "Hard Arctan | +6.5 dB | Ceil -0.5", {
                        { "clipper_soft_mode", 0.0f }, { "clipper_curve", 2.0f },
                        { "clipper_drive", 6.5f }, { "clipper_ceiling", -0.5f }, { "clipper_knee", 0.15f } } },
                };

            case K::gate:
                // Modes: 0=Gate, 1=Expander, 2=Duck
                return {
                    { "Tight Drum Gate", nullptr, "DRUMS", "Gate -32 dB | Range -48 | HP 80 Hz", {
                        { "gate_mode", 0.0f }, { "gate_threshold", -32.0f }, { "gate_range", -48.0f },
                        { "gate_hysteresis", 3.5f }, { "gate_attack", 0.5f }, { "gate_hold", 35.0f },
                        { "gate_release", 95.0f }, { "gate_sc_hpf", 80.0f } } },
                    { "Snare Bleed Cleaner", nullptr, "SNARE", "Gate -26 dB | SC 150-8.5 kHz", {
                        { "gate_mode", 0.0f }, { "gate_threshold", -26.0f }, { "gate_range", -24.0f },
                        { "gate_hysteresis", 4.0f }, { "gate_attack", 0.3f }, { "gate_hold", 28.0f },
                        { "gate_release", 80.0f }, { "gate_sc_hpf", 150.0f }, { "gate_sc_lpf", 8500.0f } } },
                    { "Gentle Vocal Expander", nullptr, "VOCAL", "Expander -42 dB | Range -14 dB", {
                        { "gate_mode", 1.0f }, { "gate_threshold", -42.0f }, { "gate_range", -14.0f },
                        { "gate_hysteresis", 3.0f }, { "gate_attack", 4.0f }, { "gate_hold", 50.0f },
                        { "gate_release", 160.0f }, { "gate_sc_hpf", 100.0f } } },
                    { "Broadcast Noise Floor", nullptr, "VOICE", "Expander -38 dB | Look 2 ms", {
                        { "gate_mode", 1.0f }, { "gate_threshold", -38.0f }, { "gate_range", -20.0f },
                        { "gate_hysteresis", 3.5f }, { "gate_attack", 2.5f }, { "gate_hold", 60.0f },
                        { "gate_release", 210.0f }, { "gate_lookahead", 2.0f } } },
                    { "Sidechain Duck", nullptr, "DUCK", "Duck -26 dB | Range -12 dB", {
                        { "gate_mode", 2.0f }, { "gate_threshold", -26.0f }, { "gate_range", -12.0f },
                        { "gate_attack", 1.0f }, { "gate_hold", 20.0f }, { "gate_release", 120.0f } } },
                };

            case K::cleanup:
                return {
                    { "Vocal Sibilance Polish", nullptr, "VOCAL", "De-Ess 38% | De-Click 18%", {
                        { "fx_de_esser", 0.38f }, { "fx_de_harsh", 0.16f }, { "fx_de_box", 0.12f },
                        { "fx_mouth_declick", 0.18f } } },
                    { "De-Box & De-Harsh", nullptr, "TONE", "De-Harsh 42% | De-Box 45%", {
                        { "fx_de_esser", 0.18f }, { "fx_de_harsh", 0.42f }, { "fx_de_box", 0.45f },
                        { "fx_anti_spike", 0.22f } } },
                    { "Dialog Rescue", nullptr, "VOICE", "De-Click 48% | De-Noise 6 dB", {
                        { "fx_de_esser", 0.42f }, { "fx_de_harsh", 0.35f }, { "fx_de_box", 0.30f },
                        { "fx_mouth_declick", 0.48f }, { "denoise_reduction", 6.0f },
                        { "denoise_adaptive", 1.0f } } },
                    { "50 Hz Mains De-Hum", nullptr, "HUM", "50 Hz | 6 harmonics | Adaptive", {
                        { "dehum_freq", 50.0f }, { "dehum_harmonics", 6.0f }, { "dehum_amount", 0.78f },
                        { "dehum_depth", 24.0f }, { "dehum_q", 30.0f }, { "dehum_adaptive", 1.0f } } },
                    { "Room Noise Reduction", nullptr, "NOISE", "Reduce 9 dB | Adaptive | Smooth 82%", {
                        { "denoise_reduction", 9.0f }, { "denoise_sensitivity", 1.15f },
                        { "denoise_smooth", 82.0f }, { "denoise_adaptive", 1.0f } } },
                };

            case K::antiResonant:
                // Modes: 0=Soft, 1=Hard
                return {
                    { "Vocal Harshness Tamer", nullptr, "VOCAL", "Soft 42% | 1.8-9.5 kHz", {
                        { "anti_res_mode", 0.0f }, { "anti_res_depth", 0.42f },
                        { "anti_res_sharpness", 0.55f }, { "anti_res_low_freq", 1800.0f },
                        { "anti_res_high_freq", 9500.0f }, { "anti_res_attack", 6.0f },
                        { "anti_res_release", 80.0f } } },
                    { "Cymbal Smoothing", nullptr, "DRUMS", "Soft 35% | 2-16 kHz | Sharp 65%", {
                        { "anti_res_mode", 0.0f }, { "anti_res_depth", 0.35f },
                        { "anti_res_sharpness", 0.65f }, { "anti_res_low_freq", 2000.0f },
                        { "anti_res_high_freq", 16000.0f } } },
                    { "Boxy Room Resonance", nullptr, "ROOM", "Soft 38% | 180-1000 Hz", {
                        { "anti_res_mode", 0.0f }, { "anti_res_depth", 0.38f },
                        { "anti_res_sharpness", 0.70f }, { "anti_res_low_freq", 180.0f },
                        { "anti_res_high_freq", 1000.0f } } },
                    { "Mix Bus Balance", nullptr, "BUS", "Soft 25% | 220-12 kHz", {
                        { "anti_res_mode", 0.0f }, { "anti_res_depth", 0.25f },
                        { "anti_res_sharpness", 0.40f }, { "anti_res_low_freq", 220.0f },
                        { "anti_res_high_freq", 12000.0f } } },
                    { "Surgical Whistle Kill", nullptr, "HARD", "Hard 72% | Sharp 88% | 1.2-10 kHz", {
                        { "anti_res_mode", 1.0f }, { "anti_res_depth", 0.72f },
                        { "anti_res_sharpness", 0.88f }, { "anti_res_low_freq", 1200.0f },
                        { "anti_res_high_freq", 10000.0f } } },
                };

            case K::rider:
                // Modes: 0=RMS, 1=LUFS, 2=Peak, 3=VU
                return {
                    { "Vocal Auto-Level -18", nullptr, "VOCAL", "RMS target -18 dB | Range 10 dB", {
                        { "rider_auto", 1.0f }, { "rider_mode", 0.0f }, { "rider_target", -18.0f },
                        { "rider_range", 10.0f }, { "rider_speed", 0.45f } } },
                    { "Tight Broadcast -14", nullptr, "VOICE", "LUFS target -14 dB | Speed 72%", {
                        { "rider_auto", 1.0f }, { "rider_mode", 1.0f }, { "rider_target", -14.0f },
                        { "rider_range", 12.0f }, { "rider_speed", 0.72f } } },
                    { "Gentle Dynamics Ride", nullptr, "SMOOTH", "VU target -20 dB | Range 6 dB", {
                        { "rider_auto", 1.0f }, { "rider_mode", 3.0f }, { "rider_target", -20.0f },
                        { "rider_range", 6.0f }, { "rider_speed", 0.25f } } },
                    { "Bass Evenness", nullptr, "BASS", "RMS target -16 dB | Speed 58%", {
                        { "rider_auto", 1.0f }, { "rider_mode", 0.0f }, { "rider_target", -16.0f },
                        { "rider_range", 8.0f }, { "rider_speed", 0.58f } } },
                    { "Peak Tamer", nullptr, "PEAK", "Peak target -10 dB | Range 8 dB", {
                        { "rider_auto", 1.0f }, { "rider_mode", 2.0f }, { "rider_target", -10.0f },
                        { "rider_range", 8.0f }, { "rider_speed", 0.65f } } },
                };

            case K::exciter:
                // OS: 0=1x, 1=2x, 2=4x
                return {
                    { "Vocal Air Sheen", nullptr, "AIR", "5.2 kHz | Drive 32% | Harm 45%", {
                        { "exciter_freq", 5200.0f }, { "exciter_drive", 0.32f },
                        { "exciter_harmonics", 0.45f }, { "exciter_trim", 0.0f },
                        { "exciter_os", 1.0f } } },
                    { "Hi-Hat Sparkle", nullptr, "TOP", "7.8 kHz | Drive 40% | Harm 62%", {
                        { "exciter_freq", 7800.0f }, { "exciter_drive", 0.40f },
                        { "exciter_harmonics", 0.62f }, { "exciter_trim", -1.0f },
                        { "exciter_os", 1.0f } } },
                    { "Warm Harmonic Lift", nullptr, "WARM", "2.4 kHz | Drive 36% | Even bias", {
                        { "exciter_freq", 2400.0f }, { "exciter_drive", 0.36f },
                        { "exciter_harmonics", 0.28f }, { "exciter_trim", -0.5f },
                        { "exciter_os", 1.0f } } },
                    { "Master Top-End Silk", nullptr, "MASTER", "8.5 kHz | 4x OS | Gentle 20%", {
                        { "exciter_freq", 8500.0f }, { "exciter_drive", 0.20f },
                        { "exciter_harmonics", 0.38f }, { "exciter_trim", 0.0f },
                        { "exciter_os", 2.0f } } },
                    { "Bass Audibility Growl", nullptr, "BASS", "1.5 kHz | Drive 48% | Harm 60%", {
                        { "exciter_freq", 1500.0f }, { "exciter_drive", 0.48f },
                        { "exciter_harmonics", 0.60f }, { "exciter_trim", -1.5f },
                        { "exciter_os", 1.0f } } },
                };

            case K::stereoControl:
                // Multiband widths are 0..200% (100% = unity).
                return {
                    { "Subtle Master Width", nullptr, "MASTER", "Bass mono 120 Hz | High 122%", {
                        { "stereo_multiband", 1.0f }, { "stereo_bass_mono", 120.0f },
                        { "stereo_low_width", 85.0f }, { "stereo_mid_width", 108.0f },
                        { "stereo_high_width", 122.0f } } },
                    { "Mono Sub + Wide Air", nullptr, "WIDE", "Bass mono 160 Hz | High 142%", {
                        { "stereo_multiband", 1.0f }, { "stereo_bass_mono", 160.0f },
                        { "stereo_low_width", 40.0f }, { "stereo_mid_width", 102.0f },
                        { "stereo_high_width", 142.0f } } },
                    { "Focused Center", nullptr, "TIGHT", "Low 65% | Mid 88% | High 108%", {
                        { "stereo_multiband", 1.0f }, { "stereo_bass_mono", 140.0f },
                        { "stereo_low_width", 65.0f }, { "stereo_mid_width", 88.0f },
                        { "stereo_high_width", 108.0f } } },
                    { "Club Wide Sides", nullptr, "CLUB", "Mono 130 Hz | Mid 118% | High 155%", {
                        { "stereo_multiband", 1.0f }, { "stereo_bass_mono", 130.0f },
                        { "stereo_low_width", 55.0f }, { "stereo_mid_width", 118.0f },
                        { "stereo_high_width", 155.0f } } },
                    { "Mono Compatibility Check", nullptr, "MONO", "All bands 0% | Phase check", {
                        { "stereo_multiband", 1.0f }, { "stereo_low_width", 0.0f },
                        { "stereo_mid_width", 0.0f }, { "stereo_high_width", 0.0f } } },
                };

            case K::subfund:
                return {
                    { "Subtle Low Anchor", nullptr, "SUBTLE", "Sub 16%", { { "subfund", 0.16f } } },
                    { "Bass Octave Anchor", nullptr, "SUB", "Sub 28%", { { "subfund", 0.28f } } },
                    { "Kick Fundamental Boost", nullptr, "SUB", "Sub 38%", { { "subfund", 0.38f } } },
                    { "808 Sub Weight", nullptr, "SUB", "Sub 56%", { { "subfund", 0.56f } } },
                };

            case K::autotune:
                return {
                    { "Natural Pitch Polish", nullptr, "SUBTLE", "Amount 45% | Speed 38% | Tolerance 14", {
                        { "autotune_amount", 0.45f }, { "autotune_speed", 0.38f },
                        { "autotune_tolerance", 14.0f }, { "autotune_range", 2.0f },
                        { "autotune_gate", 0.45f } } },
                    { "Pop Tight Tune", nullptr, "VOCAL", "Amount 82% | Speed 72% | Tolerance 8", {
                        { "autotune_amount", 0.82f }, { "autotune_speed", 0.72f },
                        { "autotune_tolerance", 8.0f }, { "autotune_range", 4.0f },
                        { "autotune_gate", 0.40f } } },
                    { "Hard Modern Vocal", nullptr, "DRIVE", "Amount 100% | Speed 96% | Tolerance 3", {
                        { "autotune_amount", 1.00f }, { "autotune_speed", 0.96f },
                        { "autotune_tolerance", 3.0f }, { "autotune_range", 7.0f },
                        { "autotune_gate", 0.35f } } },
                    { "Octave Down Layer", nullptr, "SUB", "Amount 100% | Speed 85% | Octave -1", {
                        { "autotune_amount", 1.00f }, { "autotune_speed", 0.85f },
                        { "autotune_octave", -1.0f }, { "autotune_range", 4.0f } } },
                    { "Octave Up Shimmer", nullptr, "AIR", "Amount 75% | Speed 75% | Octave 1", {
                        { "autotune_amount", 0.75f }, { "autotune_speed", 0.75f },
                        { "autotune_octave", 1.0f }, { "autotune_range", 4.0f } } },
                };

            case K::masterAutoEq:
                // Targets: 0=Reference, 1=Pink, 2=Brown, 3=White, 4=Blue, 5=Orange, 6=Green, 7=Gray
                return {
                    { "Pink Noise Balance", nullptr, "PINK", "Target Pink | Amt 45% | +-6 dB", {
                        { "autoeq_target", 1.0f }, { "autoeq_amount", 0.45f },
                        { "autoeq_smooth", 0.50f }, { "autoeq_range", 6.0f },
                        { "autoeq_tilt", 0.0f } } },
                    { "Warm Brown Tilt", nullptr, "WARM", "Target Brown | Tilt -1.5 dB", {
                        { "autoeq_target", 2.0f }, { "autoeq_amount", 0.42f },
                        { "autoeq_smooth", 0.55f }, { "autoeq_range", 6.0f },
                        { "autoeq_tilt", -1.5f } } },
                    { "Bright Modern Pop", nullptr, "POP", "Target Pink | Tilt +1.8 dB", {
                        { "autoeq_target", 1.0f }, { "autoeq_amount", 0.50f },
                        { "autoeq_smooth", 0.45f }, { "autoeq_range", 6.0f },
                        { "autoeq_tilt", 1.8f } } },
                    { "Match Reference Track", nullptr, "REF", "Target Ref | Amt 55% | +-8 dB", {
                        { "autoeq_target", 0.0f }, { "autoeq_amount", 0.55f },
                        { "autoeq_smooth", 0.45f }, { "autoeq_range", 8.0f },
                        { "autoeq_tilt", 0.0f } } },
                    { "Blue Air Reference", nullptr, "AIR", "Target Blue | Amt 35% | Smooth 60%", {
                        { "autoeq_target", 4.0f }, { "autoeq_amount", 0.35f },
                        { "autoeq_smooth", 0.60f }, { "autoeq_range", 5.0f },
                        { "autoeq_tilt", 0.5f } } },
                };

            case K::utility:
                return {
                    { "Clean Unity + DC Block", nullptr, "SUBTLE", "Trim 0 | Pan 0% | Balance 0%", {
                        { "util_trim", 0.0f }, { "util_pan", 0.0f }, { "util_balance", 0.0f },
                        { "util_dc_block", 1.0f } } },
                    { "Mono Phase Check", nullptr, "UTIL", "Curated studio setting", {
                        { "util_mono", 1.0f }, { "util_dc_block", 1.0f } } },
                    { "Swap L/R Channels", nullptr, "UTIL", "Curated studio setting", {
                        { "util_swap_lr", 1.0f }, { "util_dc_block", 1.0f } } },
                    { "-6 dB Headroom Trim", nullptr, "UTIL", "Trim -6", {
                        { "util_trim", -6.0f }, { "util_dc_block", 1.0f } } },
                };

            case K::unmask:
                // SC Source: 0=Ext SC, 1=Self
                return {
                    { "Vocal vs Instruments", nullptr, "VOCAL", "Amount 52% | Cut 9 | Sensitivity -24", {
                        { "unmask_amount", 0.52f }, { "unmask_max_cut", 9.0f },
                        { "unmask_sensitivity", -24.0f }, { "unmask_attack", 6.0f },
                        { "unmask_release", 110.0f }, { "unmask_low_freq", 350.0f },
                        { "unmask_high_freq", 5200.0f }, { "unmask_sc_source", 1.0f } } },
                    { "Kick vs Bass Pocket", nullptr, "SUB", "Amount 60% | Cut 12 | Sensitivity -22", {
                        { "unmask_amount", 0.60f }, { "unmask_max_cut", 12.0f },
                        { "unmask_sensitivity", -22.0f }, { "unmask_attack", 3.0f },
                        { "unmask_release", 95.0f }, { "unmask_low_freq", 45.0f },
                        { "unmask_high_freq", 1000.0f }, { "unmask_sc_source", 1.0f } } },
                    { "Gentle Mid Carve", nullptr, "SUBTLE", "Amount 34% | Cut 6 | Sensitivity -26", {
                        { "unmask_amount", 0.34f }, { "unmask_max_cut", 6.0f },
                        { "unmask_sensitivity", -26.0f }, { "unmask_attack", 10.0f },
                        { "unmask_release", 140.0f }, { "unmask_low_freq", 250.0f },
                        { "unmask_high_freq", 3800.0f }, { "unmask_sc_source", 1.0f } } },
                    { "External SC Duck", nullptr, "STUDIO", "Amount 72% | Cut 14 | Sensitivity -28", {
                        { "unmask_amount", 0.72f }, { "unmask_max_cut", 14.0f },
                        { "unmask_sensitivity", -28.0f }, { "unmask_attack", 4.0f },
                        { "unmask_release", 120.0f }, { "unmask_sc_source", 0.0f } } },
                };

            case K::vocalVoices:
                return {
                    { "Tight Pop Doubler", nullptr, "VOCAL", "Mix 34% | Detune 9 ct | Delay 14 ms", {
                        { "voices_doubler_mix", 0.34f }, { "voices_doubler_detune", 9.0f },
                        { "voices_doubler_delay", 14.0f }, { "voices_doubler_voices", 0.0f },
                        { "voices_dim_amount", 0.18f }, { "voices_dim_air", 1.8f } } },
                    { "Wide 4-Voice Stack", nullptr, "WIDE", "Mix 52% | Detune 15 ct | Delay 22 ms", {
                        { "voices_doubler_mix", 0.52f }, { "voices_doubler_detune", 15.0f },
                        { "voices_doubler_delay", 22.0f }, { "voices_doubler_voices", 1.0f },
                        { "voices_dim_amount", 0.35f }, { "voices_dim_air", 2.8f } } },
                    { "Third Harmony Lift", nullptr, "VOCAL", "Mix 32% | Interval 4", {
                        { "voices_harm_mix", 0.32f }, { "voices_harm_mode", 0.0f },
                        { "voices_harm_interval", 4.0f }, { "voices_harm_spread", 0.72f },
                        { "voices_dim_air", 2.0f } } },
                    { "Octave Choir Air", nullptr, "AIR", "Mix 38% | Mix 28%", {
                        { "voices_doubler_mix", 0.38f }, { "voices_doubler_voices", 1.0f },
                        { "voices_harm_mix", 0.28f }, { "voices_harm_interval", 12.0f },
                        { "voices_harm_spread", 0.85f }, { "voices_dim_amount", 0.48f },
                        { "voices_dim_air", 3.5f } } },
                    { "Subtle Width Sheen", nullptr, "SUBTLE", "Amount 42% | Air 2.4", {
                        { "voices_dim_amount", 0.42f }, { "voices_dim_air", 2.4f } } },
                };

            case K::fxSpectral:
                return {
                    { "Warm Tilt Dark", nullptr, "WARM", "Mix 45% | Tilt -35 | Lowcut 80 Hz", {
                        { "fx_spectral", 0.45f }, { "spectral_tilt", -35.0f },
                        { "spectral_lowcut", 80.0f }, { "spectral_highcut", 11000.0f },
                        { "spectral_width", 0.75f }, { "spectral_freeze", 0.0f } } },
                    { "Airy Bright Tilt", nullptr, "AIR", "Mix 45% | Tilt 38 | Lowcut 180 Hz", {
                        { "fx_spectral", 0.45f }, { "spectral_tilt", 38.0f },
                        { "spectral_lowcut", 180.0f }, { "spectral_highcut", 18000.0f },
                        { "spectral_width", 0.88f }, { "spectral_freeze", 0.0f } } },
                    { "Band-Limited Shimmer", nullptr, "AIR", "Mix 65% | Tilt 22 | Lowcut 650 Hz", {
                        { "fx_spectral", 0.65f }, { "spectral_tilt", 22.0f },
                        { "spectral_lowcut", 650.0f }, { "spectral_highcut", 14000.0f },
                        { "spectral_width", 0.95f }, { "spectral_freeze", 0.0f } } },
                    { "Frozen Pad Wash", nullptr, "FX", "Mix 80% | Tilt 10 | Lowcut 140 Hz", {
                        { "fx_spectral", 0.80f }, { "spectral_tilt", 10.0f },
                        { "spectral_lowcut", 140.0f }, { "spectral_highcut", 12000.0f },
                        { "spectral_width", 1.0f }, { "spectral_freeze", 1.0f } } },
                };

            case K::fxChorus:
                return {
                    { "Subtle Dimension", nullptr, "SUBTLE", "Mix 28% | Mix 38%", { { "fx_chorus", 0.28f }, { "fx_speed", 0.38f } } },
                    { "Classic 80s Wide", nullptr, "WIDE", "Mix 58% | Mix 52%", { { "fx_chorus", 0.58f }, { "fx_speed", 0.52f } } },
                    { "Lush Ensemble", nullptr, "WIDE", "Mix 85% | Mix 66%", { { "fx_chorus", 0.85f }, { "fx_speed", 0.66f } } },
                };

            case K::fxFlanger:
                return {
                    { "Subtle Metallic Sweep", nullptr, "SUBTLE", "Mix 32% | Mix 35%", { { "fx_flanger", 0.32f }, { "fx_speed", 0.35f } } },
                    { "Jet Plane Classic", nullptr, "STUDIO", "Mix 68% | Mix 50%", { { "fx_flanger", 0.68f }, { "fx_speed", 0.50f } } },
                    { "Extreme Comb Flanger", nullptr, "DRIVE", "Mix 90% | Mix 72%", { { "fx_flanger", 0.90f }, { "fx_speed", 0.72f } } },
                };

            case K::fxPhaser:
                return {
                    { "Warm Slow Phase", nullptr, "WARM", "Mix 36% | Mix 28%", { { "fx_phaser", 0.36f }, { "fx_speed", 0.28f } } },
                    { "Classic 70s Keys", nullptr, "STUDIO", "Mix 64% | Mix 48%", { { "fx_phaser", 0.64f }, { "fx_speed", 0.48f } } },
                    { "Deep Swoop", nullptr, "STUDIO", "Mix 88% | Mix 68%", { { "fx_phaser", 0.88f }, { "fx_speed", 0.68f } } },
                };

            case K::fxTremolo:
                return {
                    { "Gentle Pulse", nullptr, "SUBTLE", "Mix 32% | Mix 42%", { { "fx_tremolo", 0.32f }, { "fx_speed", 0.42f } } },
                    { "Vintage Amp Trem", nullptr, "LO-FI", "Mix 62% | Mix 58%", { { "fx_tremolo", 0.62f }, { "fx_speed", 0.58f } } },
                    { "Hard Chop", nullptr, "DRIVE", "Mix 92% | Mix 78%", { { "fx_tremolo", 0.92f }, { "fx_speed", 0.78f } } },
                };

            case K::fxVibrato:
                return {
                    { "Tape Drift Pitch", nullptr, "STUDIO", "Mix 24% | Mix 32%", { { "fx_vibrato", 0.24f }, { "fx_speed", 0.32f } } },
                    { "Lush Warble", nullptr, "STUDIO", "Mix 52% | Mix 50%", { { "fx_vibrato", 0.52f }, { "fx_speed", 0.50f } } },
                    { "Sea-Sick Wobble", nullptr, "LO-FI", "Mix 84% | Mix 68%", { { "fx_vibrato", 0.84f }, { "fx_speed", 0.68f } } },
                };

            case K::fxRotary:
                return {
                    { "Slow Organ Swirl", nullptr, "STUDIO", "Mix 45% | Mix 28%", { { "fx_rotary", 0.45f }, { "fx_speed", 0.28f } } },
                    { "Studio Leslie Mid", nullptr, "STUDIO", "Mix 68% | Mix 52%", { { "fx_rotary", 0.68f }, { "fx_speed", 0.52f } } },
                    { "Fast Horn Spin", nullptr, "STUDIO", "Mix 88% | Mix 82%", { { "fx_rotary", 0.88f }, { "fx_speed", 0.82f } } },
                };

            case K::fxWah:
                return {
                    { "Subtle Funk Talk", nullptr, "SUBTLE", "Mix 38% | Mix 45%", { { "fx_wah", 0.38f }, { "fx_speed", 0.45f } } },
                    { "Auto-Wah Groove", nullptr, "STUDIO", "Mix 68% | Mix 58%", { { "fx_wah", 0.68f }, { "fx_speed", 0.58f } } },
                    { "Aggressive Envelope", nullptr, "DRIVE", "Mix 92% | Mix 72%", { { "fx_wah", 0.92f }, { "fx_speed", 0.72f } } },
                };

            case K::fxComb:
                return {
                    { "Metallic Sheen", nullptr, "STUDIO", "Mix 28%", { { "fx_comb", 0.28f } } },
                    { "Resonant Pipe", nullptr, "STUDIO", "Mix 58%", { { "fx_comb", 0.58f } } },
                    { "Extreme Comb Ring", nullptr, "DRIVE", "Mix 86%", { { "fx_comb", 0.86f } } },
                };

            case K::fxFormant:
                return {
                    { "Subtle Vocal Character", nullptr, "SUBTLE", "Mix 30%", { { "fx_formant", 0.30f } } },
                    { "Talking Filter", nullptr, "STUDIO", "Mix 62%", { { "fx_formant", 0.62f } } },
                    { "Deep Vowel Shift", nullptr, "STUDIO", "Mix 88%", { { "fx_formant", 0.88f } } },
                };

            case K::fxCrusher:
                return {
                    { "Vintage 12-Bit Grit", nullptr, "LO-FI", "Mix 28% | Crusher 18%", {
                        { "fx_bitcrusher", 0.28f }, { "fx_rate_crusher", 0.18f } } },
                    { "Lo-Fi Drum Crunch", nullptr, "LO-FI", "Mix 54% | Crusher 42%", {
                        { "fx_bitcrusher", 0.54f }, { "fx_rate_crusher", 0.42f } } },
                    { "Broken Arcade", nullptr, "DRIVE", "Mix 86% | Crusher 74%", {
                        { "fx_bitcrusher", 0.86f }, { "fx_rate_crusher", 0.74f } } },
                };

            case K::fxRingMod:
                return {
                    { "Subtle Bell Tone", nullptr, "SUBTLE", "Mod 22% | Mix 42%", { { "fx_ring_mod", 0.22f }, { "fx_speed", 0.42f } } },
                    { "Metallic Sci-Fi", nullptr, "STUDIO", "Mod 56% | Mix 60%", { { "fx_ring_mod", 0.56f }, { "fx_speed", 0.60f } } },
                    { "Robot Modulator", nullptr, "DRIVE", "Mod 86% | Mix 76%", { { "fx_ring_mod", 0.86f }, { "fx_speed", 0.76f } } },
                };

            case K::fxPitch:
                return {
                    { "Subtle Detune Thickener", nullptr, "SUBTLE", "Mix 22% | Mix 0%", { { "fx_pitch", 0.22f }, { "fx_octaver", 0.0f } } },
                    { "Sub Octave Layer", nullptr, "SUB", "Mix 32% | Mix 45%", { { "fx_pitch", 0.32f }, { "fx_octaver", 0.45f } } },
                    { "Wide Harmonized Stack", nullptr, "WIDE", "Mix 62% | Mix 32%", { { "fx_pitch", 0.62f }, { "fx_octaver", 0.32f } } },
                };

            case K::fxVocoder:
                return {
                    { "Subtle Synth Backing", nullptr, "SUBTLE", "Mix 32%", { { "fx_vocoder", 0.32f } } },
                    { "Classic Electro Voice", nullptr, "STUDIO", "Mix 68%", { { "fx_vocoder", 0.68f } } },
                    { "Full Robot Lead", nullptr, "DRIVE", "Mix 94%", { { "fx_vocoder", 0.94f } } },
                };

            case K::fxGranular:
                return {
                    { "Subtle Cloud Tail", nullptr, "SUBTLE", "Mix 34% | Mix 40% | Mix 0%", {
                        { "fx_granular", 0.34f }, { "fx_speed", 0.40f }, { "fx_stutter", 0.0f } } },
                    { "Shimmer Texture", nullptr, "AIR", "Mix 62% | Mix 58% | Mix 18%", {
                        { "fx_granular", 0.62f }, { "fx_speed", 0.58f }, { "fx_stutter", 0.18f } } },
                    { "Glitch Stutter Wash", nullptr, "DRIVE", "Mix 86% | Mix 72% | Mix 48%", {
                        { "fx_granular", 0.86f }, { "fx_speed", 0.72f }, { "fx_stutter", 0.48f } } },
                };
        }
        return {};
    }

    inline bool hasModuleMiniPresets (ModuleKind kind)
    {
        return ! getModuleMiniPresets (kind).empty();
    }
}
