// =============================================================================
//  The saved-state format: the marker a written state carries, the migration that
//  reads an older one, and the capture helper the writer goes through.
//
//  Moved out of PluginProcessor.cpp - prose and all, by matching its exact text -
//  because the state is written from two files now: the processor's own
//  getStateInformation()/setStateInformation() stayed where the processor is, and
//  the preset and A/B code that writes the same tree through captureState() is
//  Source/ProcessorPresets.cpp. A copy of this in each would be exactly the drift
//  tests/state exists to catch, and that harness compiles THIS text: it cuts the
//  banner below and everything under it, so the migration a session runs is the
//  shipping migration rather than a restatement of it.
//
//  Two things about the shape are deliberate:
//
//    * The block below sits in an ANONYMOUS namespace, which is unusual in a header
//      and is the point here. That is the linkage these four names had in the .cpp -
//      one copy per translation unit, internal linkage - and all four are pure
//      functions and constants with no state between them, so two copies cannot
//      disagree. `liveThemeChoice` in Source/GUI/PanelPaint.h is the counter-example
//      that forced `inline` there: it is an OBJECT two files had to share, and a
//      header without `inline` would have handed each of them its own.
//    * Nothing else changed. The indentation is the .cpp's, unchanged: the block was
//      written inside an anonymous namespace there and is inside one here.
// =============================================================================
#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>


namespace
{
    // ==========================================================================
    //  Saved-state format
    //
    //  MIX moved from 0..1 to 0..100, to match the percentage the panel shows. That
    //  rescale is visible in everything already saved, because
    //  AudioProcessorValueTreeState stores DENORMALISED values: ParameterAdapter::
    //  flushToTree writes `unnormalisedValue` into the tree, and setNewState reads
    //  the "value" property back through setDenormalisedValue. The tree is raw, not
    //  normalised, so a session saved at MIX 0.5 comes back as 0.5 PERCENT once the
    //  parameter's range is 0..100 - the machine all but disappears.
    //
    //  Old states are told apart by the absence of a marker property, never by the
    //  value. A value test cannot work here: 0.5 is a perfectly good 0.5% and was
    //  also a perfectly good 50%, so any threshold either rewrites a legitimate
    //  setting or misses a real one. The marker is stamped on the way out, so every
    //  state this build writes is already current and the migration only ever runs
    //  once per file. Later format versions may add similarly explicit migrations.
    //
    //  Unknown properties on the tree root are ignored by AudioProcessorValueTree-
    //  State, so this rides along without touching the parameters or the editor.
    // ==========================================================================
    constexpr const char* stateFormatProperty = "nonlinStateFormat";
    constexpr int currentStateFormat = 14;  // 10 = split RACK into 15 FX modules; 11 = remove neural_drive, add optional RIDER module; 12 = merge duplicate COMP/DELAY/SPACE/DRIVE modules; 13 = Pro-Q Dynamic EQ + dedicated CLEANUP module; 14 = add optional LIMITER and CLIPPER modules

    void migrateStateFormat (juce::ValueTree& tree)
    {
        // The cast is not decoration: getProperty returns a juce::var, and var against
        // an int has several viable implicit conversions, so `>=` is ambiguous
        // without it.
        const auto sourceFormat = static_cast<int> (tree.getProperty (stateFormatProperty, 1));
        if (sourceFormat >= currentStateFormat)
            return;

        if (sourceFormat < 2)
        {
            if (auto mixChild = tree.getChildWithProperty ("id", "mix"); mixChild.isValid())
            {
                const auto stored = static_cast<float> (mixChild.getProperty ("value", 50.0f));
                mixChild.setProperty ("value", stored <= 1.0f ? stored * 100.0f : stored, nullptr);
            }
        }

        // Before format 4, WIDTH's 0..1 parameter was scaled by 2 in the DSP,
        // so 0.5 meant natural width. New DSP keeps the same physical mapping,
        // therefore no value migration is required here.

        if (sourceFormat < 5)
        {
            // CASSETTE, VINYL and AMP were retired from the saturation model
            // set, and this is the mapping their shares are folded onto:
            //
            //   cassette -> tape    the same magnetic mechanism, narrower gauge
            //   vinyl    -> tape    the same medium, a gentler knee
            //   amp      -> valve   thermionic; the amp's cascade is what PENTODE
            //                       and TRIODE now describe, and a session that
            //                       dialled AMP meant "a valve stage"
            //
            // The share is ADDED to the survivor rather than replacing it, so a
            // mix of TAPE 60 / CASSETTE 40 comes back as TAPE 100 - the closest
            // one curve can get to the old blend. The alternative was a silent
            // fallback to the default, which is what this harness exists to
            // stop: the session must open with the sound it had, or as near to
            // it as the surviving curves allow.
            //
            // The retired children are removed, not merely ignored, so a session
            // re-saved from this build carries no id the registry no longer has.
            const auto fold = [&tree] (const char* retiredId, const char* survivorId)
            {
                auto from = tree.getChildWithProperty ("id", retiredId);
                if (! from.isValid())
                    return;

                const auto share = static_cast<float> (from.getProperty ("value", 0.0f));
                if (auto into = tree.getChildWithProperty ("id", survivorId); into.isValid())
                {
                    const auto held = static_cast<float> (into.getProperty ("value", 0.0f));
                    into.setProperty ("value",
                                      juce::jlimit (0.0f, 1.0f, held + share), nullptr);
                }

                tree.removeChild (from, nullptr);
            };

            fold ("cassette_source", "tape_source");
            fold ("vinyl_source",    "tape_source");
            fold ("amp_source",      "valve_source");

            // AMP TYPE went with the AMP principle. A session's value for it has
            // nowhere to go, so the property is dropped rather than left to ride
            // along in every future save as an id no parameter answers to.
            if (auto ampType = tree.getChildWithProperty ("id", "amp_type"); ampType.isValid())
                tree.removeChild (ampType, nullptr);
        }

        if (sourceFormat < 6)
        {
            // Format 6 introduces the Mix Box insert zones (PRE / MID / POST).
            // Older sessions migrate with empty zones so they stay bit-exact.
            if (! tree.getChildWithName ("miboxChain").isValid())
            {
                juce::ValueTree chain ("miboxChain");
                chain.addChild (juce::ValueTree ("pre"), -1, nullptr);
                chain.addChild (juce::ValueTree ("mid"), -1, nullptr);
                chain.addChild (juce::ValueTree ("post"), -1, nullptr);
                tree.addChild (chain, -1, nullptr);
            }
        }

        if (sourceFormat < 7)
        {
            // Format 7 (P11) adds an optional unified atomic core-block order list.
            // An empty order list means the calibrated default stage order (1-38).
            auto chain = tree.getChildWithName ("miboxChain");
            if (! chain.isValid())
            {
                chain = juce::ValueTree ("miboxChain");
                chain.addChild (juce::ValueTree ("pre"), -1, nullptr);
                chain.addChild (juce::ValueTree ("mid"), -1, nullptr);
                chain.addChild (juce::ValueTree ("post"), -1, nullptr);
                tree.addChild (chain, -1, nullptr);
            }
            if (! chain.getChildWithName ("order").isValid())
                chain.addChild (juce::ValueTree ("order"), -1, nullptr);
        }

        if (sourceFormat < 8)
        {
            // Format 8 splits the monolithic saturation block into dedicated
            // optional modules (VALVE, PENTODE, TRIODE, TRANSISTOR, TRANSFORMER,
            // FOLD, GLASS, DIGITAL, AMP CAB, NEURAL) and retires the nine
            // legacy *_source blend weights plus core_saturation_mix.
            auto readFloatProp = [&tree] (const char* paramId, float fallback) -> float
            {
                if (auto child = tree.getChildWithProperty ("id", paramId); child.isValid())
                    return static_cast<float> (child.getProperty ("value", fallback));
                return fallback;
            };
            auto setFloatParam = [&tree] (const char* paramId, float value)
            {
                if (auto child = tree.getChildWithProperty ("id", paramId); child.isValid())
                {
                    child.setProperty ("value", value, nullptr);
                }
                else
                {
                    juce::ValueTree param ("PARAM");
                    param.setProperty ("id", paramId, nullptr);
                    param.setProperty ("value", value, nullptr);
                    tree.addChild (param, -1, nullptr);
                }
            };
            auto removeParam = [&tree] (const char* paramId)
            {
                if (auto child = tree.getChildWithProperty ("id", paramId); child.isValid())
                    tree.removeChild (child, nullptr);
            };

            const float legacyDrive = readFloatProp ("drive", 0.0f);
            const float legacyBias = readFloatProp ("bias", 0.5f);
            const float legacySatMix = readFloatProp ("core_saturation_mix", 100.0f);

            auto chain = tree.getChildWithName ("miboxChain");
            if (! chain.isValid())
            {
                chain = juce::ValueTree ("miboxChain");
                chain.addChild (juce::ValueTree ("pre"), -1, nullptr);
                chain.addChild (juce::ValueTree ("mid"), -1, nullptr);
                chain.addChild (juce::ValueTree ("post"), -1, nullptr);
                chain.addChild (juce::ValueTree ("order"), -1, nullptr);
                tree.addChild (chain, -1, nullptr);
            }
            chain.setProperty ("schema", 8, nullptr);

            auto removed = chain.getChildWithName ("removed");
            if (! removed.isValid())
            {
                removed = juce::ValueTree ("removed");
                chain.addChild (removed, -1, nullptr);
            }
            auto ensureRemoved = [&removed] (const char* kindName)
            {
                for (int i = 0; i < removed.getNumChildren(); ++i)
                {
                    if (removed.getChild (i).getProperty ("kind", "").toString() == kindName)
                        return;
                }
                juce::ValueTree node ("slot");
                node.setProperty ("kind", kindName, nullptr);
                removed.addChild (node, -1, nullptr);
            };

            struct LegacySatMap
            {
                const char* oldSourceId;
                const char* kindName;
                const char* driveId;
                const char* biasId;
                const char* mixId;
            };
            static constexpr LegacySatMap satMaps[] = {
                { "valve_source",       "sat_valve",       "sat_valve_drive",       "sat_valve_bias",       "core_sat_valve_mix" },
                { "pentode_source",     "sat_pentode",     "sat_pentode_drive",     "sat_pentode_bias",     "core_sat_pentode_mix" },
                { "triode_source",      "sat_triode",      "sat_triode_drive",      "sat_triode_bias",      "core_sat_triode_mix" },
                { "transistor_source",  "sat_transistor",  "sat_transistor_drive",  "sat_transistor_bias",  "core_sat_transistor_mix" },
                { "transformer_source", "sat_transformer", "sat_transformer_drive", "sat_transformer_bias", "core_sat_transformer_mix" },
                { "fold_source",        "sat_fold",        "sat_fold_drive",        "sat_fold_bias",        "core_sat_fold_mix" },
                { "glass_source",       "sat_glass",       "sat_glass_drive",       "sat_glass_bias",       "core_sat_glass_mix" },
                { "digital_source",     "sat_digital",     "sat_digital_drive",     "sat_digital_bias",     "core_sat_digital_mix" },
            };

            for (const auto& entry : satMaps)
            {
                const float share = readFloatProp (entry.oldSourceId, 0.0f);
                if (share > 0.01f)
                {
                    const float migratedDrive = juce::jlimit (0.0f, 1.0f,
                        legacyDrive > 0.01f ? legacyDrive * share : share * 0.45f);
                    setFloatParam (entry.driveId, migratedDrive);
                    setFloatParam (entry.biasId, legacyBias);
                    setFloatParam (entry.mixId, legacySatMix);
                }
                else
                {
                    ensureRemoved (entry.kindName);
                }
                removeParam (entry.oldSourceId);
            }

            removeParam ("tape_source");
            removeParam ("core_saturation_mix");

            const bool ampActive = std::abs (readFloatProp ("amp_bias", 0.5f) - 0.5f) > 0.01f
                                || readFloatProp ("sag", 0.0f) > 0.01f
                                || std::abs (readFloatProp ("presence", 0.5f) - 0.5f) > 0.01f
                                || readFloatProp ("cabinet", 0.0f) > 0.01f
                                || readFloatProp ("ir_mix", 0.0f) > 0.01f;
            if (! ampActive)
                ensureRemoved ("amp_cab");

            const bool neuralActive = readFloatProp ("neural_mix", 0.0f) > 0.01f;
            if (! neuralActive)
                ensureRemoved ("neural");
        }

        if (sourceFormat < 9)
        {
            // Format 9 retires legacy IN EQ / OUT EQ (use 12-band Parametric EQ inserts
            // anywhere in the chain), removes INPUT / OUTPUT rack containers in favor of
            // fixed Master I/O + optional PREAMP & DI BOX, and merges NEURAL into AMP CAB.
            auto readFloatProp = [&tree] (const char* paramId, float fallback) -> float
            {
                if (auto child = tree.getChildWithProperty ("id", paramId); child.isValid())
                    return static_cast<float> (child.getProperty ("value", fallback));
                return fallback;
            };
            auto setFloatParam = [&tree] (const char* paramId, float value)
            {
                if (auto child = tree.getChildWithProperty ("id", paramId); child.isValid())
                {
                    child.setProperty ("value", value, nullptr);
                }
                else
                {
                    juce::ValueTree param ("PARAM");
                    param.setProperty ("id", paramId, nullptr);
                    param.setProperty ("value", value, nullptr);
                    tree.addChild (param, -1, nullptr);
                }
            };
            auto removeParam = [&tree] (const char* paramId)
            {
                if (auto child = tree.getChildWithProperty ("id", paramId); child.isValid())
                    tree.removeChild (child, nullptr);
            };

            const float legacyInputMix = readFloatProp ("core_input_mix", 100.0f);
            const float legacyNeuralMix = readFloatProp ("core_neural_mix", 100.0f);
            const bool preampActive = readFloatProp ("preamp", 0.0f) > 0.01f
                                   || readFloatProp ("distortion", 0.0f) > 0.01f;
            const bool diActive = readFloatProp ("di", 0.0f) > 0.01f
                               || readFloatProp ("di_load", 0.0f) > 0.01f
                               || readFloatProp ("di_transformer", 0.0f) > 0.01f;
            const bool neuralActive = readFloatProp ("neural_mix", 0.0f) > 0.01f;

            static constexpr const char* retiredIds[] = {
                "in_low", "in_mid", "in_high", "in_hp_freq", "in_lp_freq",
                "in_hp_on", "in_lp_on", "in_eq_order", "in_eq_q",
                "out_low", "out_mid", "out_high", "out_hp_freq", "out_lp_freq",
                "out_hp_on", "out_lp_on", "out_eq_order", "out_eq_q",
                "core_input_mix", "core_output_mix", "core_neural_mix"
            };
            for (const auto* id : retiredIds)
                removeParam (id);

            auto chain = tree.getChildWithName ("miboxChain");
            if (! chain.isValid())
            {
                chain = juce::ValueTree ("miboxChain");
                chain.addChild (juce::ValueTree ("pre"), -1, nullptr);
                chain.addChild (juce::ValueTree ("mid"), -1, nullptr);
                chain.addChild (juce::ValueTree ("post"), -1, nullptr);
                chain.addChild (juce::ValueTree ("order"), -1, nullptr);
                tree.addChild (chain, -1, nullptr);
            }
            chain.setProperty ("schema", 9, nullptr);

            auto removed = chain.getChildWithName ("removed");
            if (! removed.isValid())
            {
                removed = juce::ValueTree ("removed");
                chain.addChild (removed, -1, nullptr);
            }
            auto ensureRemoved = [&removed] (const char* kindName)
            {
                for (int i = 0; i < removed.getNumChildren(); ++i)
                    if (removed.getChild (i).getProperty ("kind", "").toString() == kindName)
                        return;
                juce::ValueTree node ("slot");
                node.setProperty ("kind", kindName, nullptr);
                removed.addChild (node, -1, nullptr);
            };
            auto ensureActive = [&removed] (const char* kindName)
            {
                for (int i = removed.getNumChildren() - 1; i >= 0; --i)
                    if (removed.getChild (i).getProperty ("kind", "").toString() == kindName)
                        removed.removeChild (i, nullptr);
            };

            if (preampActive)
            {
                setFloatParam ("core_preamp_mix", legacyInputMix);
                ensureActive ("preamp");
            }
            else
            {
                ensureRemoved ("preamp");
            }

            if (diActive)
            {
                setFloatParam ("core_di_box_mix", legacyInputMix);
                ensureActive ("di_box");
            }
            else
            {
                ensureRemoved ("di_box");
            }

            if (neuralActive)
            {
                setFloatParam ("core_amp_cab_mix", juce::jmax (readFloatProp ("core_amp_cab_mix", 0.0f), legacyNeuralMix));
                ensureActive ("amp_cab");
            }

            // Strip retired legacy core names so "neural" doesn't alias to amp_cab
            // and accidentally remove the user's active AMP/CAB module.
            for (const char* listName : { "removed", "bypassed", "order" })
            {
                auto list = chain.getChildWithName (listName);
                if (! list.isValid())
                    continue;
                for (int i = list.getNumChildren() - 1; i >= 0; --i)
                {
                    const auto k = list.getChild (i).getProperty ("kind", "").toString();
                    if (k == "neural" || k == "input" || k == "output" || k == "saturation")
                        list.removeChild (i, nullptr);
                }
            }
        }

        if (sourceFormat < 10)
        {
            // Format 10 retires monolithic RACK (and Anti-Spike / Overdrive / Fuzz /
            // Wavefolder duplicates), moves Gate / De-Esser / Dynamic EQ into DYNAMICS
            // -> CLEANUP, and splits the remaining creative effects into 15 optional modules.
            auto readFloatProp = [&tree] (const char* paramId, float fallback) -> float
            {
                if (auto child = tree.getChildWithProperty ("id", paramId); child.isValid())
                    return static_cast<float> (child.getProperty ("value", fallback));
                return fallback;
            };
            auto setFloatParam = [&tree] (const char* paramId, float value)
            {
                if (auto child = tree.getChildWithProperty ("id", paramId); child.isValid())
                {
                    child.setProperty ("value", value, nullptr);
                }
                else
                {
                    juce::ValueTree param ("PARAM");
                    param.setProperty ("id", paramId, nullptr);
                    param.setProperty ("value", value, nullptr);
                    tree.addChild (param, -1, nullptr);
                }
            };
            auto removeParam = [&tree] (const char* paramId)
            {
                if (auto child = tree.getChildWithProperty ("id", paramId); child.isValid())
                    tree.removeChild (child, nullptr);
            };

            const float legacyRackMix = readFloatProp ("core_rack_mix", 100.0f);

            static constexpr const char* retiredIds[] = {
                "fx_anti_spike", "fx_overdrive", "fx_fuzz", "fx_wavefolder", "core_rack_mix"
            };
            for (const auto* id : retiredIds)
                removeParam (id);

            auto chain = tree.getChildWithName ("miboxChain");
            if (! chain.isValid())
            {
                chain = juce::ValueTree ("miboxChain");
                chain.addChild (juce::ValueTree ("pre"), -1, nullptr);
                chain.addChild (juce::ValueTree ("mid"), -1, nullptr);
                chain.addChild (juce::ValueTree ("post"), -1, nullptr);
                chain.addChild (juce::ValueTree ("order"), -1, nullptr);
                tree.addChild (chain, -1, nullptr);
            }
            chain.setProperty ("schema", 10, nullptr);

            auto removed = chain.getChildWithName ("removed");
            if (! removed.isValid())
            {
                removed = juce::ValueTree ("removed");
                chain.addChild (removed, -1, nullptr);
            }
            auto ensureRemoved = [&removed] (const char* kindName)
            {
                for (int i = 0; i < removed.getNumChildren(); ++i)
                    if (removed.getChild (i).getProperty ("kind", "").toString() == kindName)
                        return;
                juce::ValueTree node ("slot");
                node.setProperty ("kind", kindName, nullptr);
                removed.addChild (node, -1, nullptr);
            };
            auto ensureActive = [&removed] (const char* kindName)
            {
                for (int i = removed.getNumChildren() - 1; i >= 0; --i)
                    if (removed.getChild (i).getProperty ("kind", "").toString() == kindName)
                        removed.removeChild (i, nullptr);
            };

            // Remove legacy "rack" entry from removed/bypassed/order lists
            ensureActive ("rack");
            for (const char* listName : { "bypassed", "order" })
            {
                auto list = chain.getChildWithName (listName);
                if (! list.isValid())
                    continue;
                for (int i = list.getNumChildren() - 1; i >= 0; --i)
                    if (list.getChild (i).getProperty ("kind", "").toString() == "rack")
                        list.removeChild (i, nullptr);
            }

            struct FxMigrateSpec
            {
                const char* kindName;
                const char* mixId;
                const char* p1;
                const char* p2;
                const char* p3;
            };
            static constexpr FxMigrateSpec fxSpecs[] = {
                { "fx_chorus",   "core_fx_chorus_mix",   "fx_chorus",     nullptr,           nullptr },
                { "fx_flanger",  "core_fx_flanger_mix",  "fx_flanger",    nullptr,           nullptr },
                { "fx_phaser",   "core_fx_phaser_mix",   "fx_phaser",     nullptr,           nullptr },
                { "fx_tremolo",  "core_fx_tremolo_mix",  "fx_tremolo",    nullptr,           nullptr },
                { "fx_vibrato",  "core_fx_vibrato_mix",  "fx_vibrato",    nullptr,           nullptr },
                { "fx_rotary",   "core_fx_rotary_mix",   "fx_rotary",     nullptr,           nullptr },
                { "fx_wah",      "core_fx_wah_mix",      "fx_wah",        nullptr,           nullptr },
                { "fx_comb",     "core_fx_comb_mix",     "fx_comb",       nullptr,           nullptr },
                { "fx_formant",  "core_fx_formant_mix",  "fx_formant",    nullptr,           nullptr },
                { "fx_spectral", "core_fx_spectral_mix", "fx_spectral",   nullptr,           nullptr },
                { "fx_crusher",  "core_fx_crusher_mix",  "fx_bitcrusher", "fx_rate_crusher", nullptr },
                { "fx_ring_mod", "core_fx_ring_mod_mix", "fx_ring_mod",   nullptr,           nullptr },
                { "fx_pitch",    "core_fx_pitch_mix",    "fx_octaver",    "fx_pitch",        "fx_speed" },
                { "fx_vocoder",  "core_fx_vocoder_mix",  "fx_vocoder",    nullptr,           nullptr },
                { "fx_granular", "core_fx_granular_mix", "fx_granular",   "fx_stutter",      nullptr },
            };
            for (const auto& sp : fxSpecs)
            {
                bool active = false;
                if (sp.p1 != nullptr && readFloatProp (sp.p1, 0.0f) > 0.01f) active = true;
                if (sp.p2 != nullptr && readFloatProp (sp.p2, 0.0f) > 0.01f) active = true;
                if (sp.p3 != nullptr && std::abs (readFloatProp (sp.p3, 0.5f) - 0.5f) > 0.01f) active = true;
                if (active)
                {
                    setFloatParam (sp.mixId, legacyRackMix);
                    ensureActive (sp.kindName);
                }
                else
                {
                    setFloatParam (sp.mixId, 100.0f);
                    ensureRemoved (sp.kindName);
                }
            }
        }

        if (sourceFormat < 11)
        {
            auto removeLegacyParam = [&tree] (const char* id)
            {
                if (auto child = tree.getChildWithProperty ("id", id); child.isValid())
                    tree.removeChild (child, nullptr);
            };
            removeLegacyParam ("neural_drive");

            if (! tree.getChildWithProperty ("id", "core_rider_mix").isValid())
            {
                juce::ValueTree p ("PARAM");
                p.setProperty ("id", "core_rider_mix", nullptr);
                p.setProperty ("value", 100.0f, nullptr);
                tree.addChild (p, -1, nullptr);
            }

            auto chain = tree.getChildWithName ("miboxChain");
            if (! chain.isValid())
            {
                chain = juce::ValueTree ("miboxChain");
                chain.addChild (juce::ValueTree ("pre"), -1, nullptr);
                chain.addChild (juce::ValueTree ("mid"), -1, nullptr);
                chain.addChild (juce::ValueTree ("post"), -1, nullptr);
                chain.addChild (juce::ValueTree ("order"), -1, nullptr);
                tree.addChild (chain, -1, nullptr);
            }
            chain.setProperty ("schema", 11, nullptr);

            auto removed = chain.getChildWithName ("removed");
            if (! removed.isValid())
            {
                removed = juce::ValueTree ("removed");
                chain.addChild (removed, -1, nullptr);
            }
            bool riderListed = false;
            for (int i = 0; i < removed.getNumChildren(); ++i)
                if (removed.getChild (i).getProperty ("kind", "").toString() == "rider")
                    riderListed = true;
            if (! riderListed)
            {
                juce::ValueTree node ("slot");
                node.setProperty ("kind", "rider", nullptr);
                removed.addChild (node, -1, nullptr);
            }
        }

        if (sourceFormat < 12)
        {
            auto readFloatProp = [&tree] (const char* id, float fallback) -> float
            {
                if (auto child = tree.getChildWithProperty ("id", id); child.isValid())
                    return static_cast<float> (child.getProperty ("value", fallback));
                return fallback;
            };
            auto setParam = [&tree] (const char* id, float value)
            {
                if (auto child = tree.getChildWithProperty ("id", id); child.isValid())
                {
                    child.setProperty ("value", value, nullptr);
                }
                else
                {
                    juce::ValueTree p ("PARAM");
                    p.setProperty ("id", id, nullptr);
                    p.setProperty ("value", value, nullptr);
                    tree.addChild (p, -1, nullptr);
                }
            };
            auto removeParam = [&tree] (const char* id)
            {
                if (auto child = tree.getChildWithProperty ("id", id); child.isValid())
                    tree.removeChild (child, nullptr);
            };

            auto chain = tree.getChildWithName ("miboxChain");
            if (! chain.isValid())
            {
                chain = juce::ValueTree ("miboxChain");
                chain.addChild (juce::ValueTree ("pre"), -1, nullptr);
                chain.addChild (juce::ValueTree ("mid"), -1, nullptr);
                chain.addChild (juce::ValueTree ("post"), -1, nullptr);
                chain.addChild (juce::ValueTree ("order"), -1, nullptr);
                tree.addChild (chain, -1, nullptr);
            }

            // Migrate active legacy core compressor into first FREE ins_comp instance
            // across pre, mid, and post (never clobber or duplicate an occupied slot).
            const float legacyCompMix = readFloatProp ("comp_mix", 0.0f);
            if (legacyCompMix > 0.01f)
            {
                bool comp1Used = false;
                bool comp2Used = false;
                for (const char* zName : { "pre", "mid", "post" })
                {
                    auto z = chain.getChildWithName (zName);
                    if (! z.isValid())
                        continue;
                    for (int i = 0; i < z.getNumChildren(); ++i)
                    {
                        const auto c = z.getChild (i);
                        if (c.getProperty ("kind", "").toString() == "ins_comp")
                        {
                            const int inst = static_cast<int> (c.getProperty ("instance", 0));
                            if (inst == 1) comp1Used = true;
                            else if (inst == 2) comp2Used = true;
                        }
                    }
                }

                const int targetInst = ! comp1Used ? 1 : (! comp2Used ? 2 : 0);
                if (targetInst > 0)
                {
                    const juce::String p = "ins_comp" + juce::String (targetInst) + "_";
                    auto setS = [&setParam, &p] (const char* suffix, float v)
                    {
                        setParam ((p + suffix).toRawUTF8(), v);
                    };
                    setS ("thresh",    readFloatProp ("comp_threshold", -18.0f));
                    setS ("ratio",     readFloatProp ("comp_ratio", 2.0f));
                    setS ("attack",    readFloatProp ("comp_attack", 10.0f));
                    setS ("release",   readFloatProp ("comp_release", 120.0f));
                    setS ("makeup",    readFloatProp ("comp_makeup", 0.0f));
                    setS ("upward",    readFloatProp ("comp_upward", 0.0f));
                    setS ("multiband", 1.0f);
                    setS ("mix",       juce::jlimit (0.0f, 100.0f, legacyCompMix * 100.0f));

                    auto post = chain.getChildWithName ("post");
                    if (! post.isValid())
                    {
                        post = juce::ValueTree ("post");
                        chain.addChild (post, -1, nullptr);
                    }
                    juce::ValueTree slot ("slot");
                    slot.setProperty ("kind", "ins_comp", nullptr);
                    slot.setProperty ("instance", targetInst, nullptr);
                    slot.setProperty ("bypass", false, nullptr);
                    post.addChild (slot, -1, nullptr);
                }
            }

            // Strip retired core comp & duplicate insert params
            for (const char* id : {
                "comp_threshold", "comp_ratio", "comp_attack", "comp_release",
                "comp_makeup", "comp_mix", "comp_upward",
                "ins_drive1_drive", "ins_drive1_tone", "ins_drive1_mix",
                "ins_drive2_drive", "ins_drive2_tone", "ins_drive2_mix",
                "ins_delay1_time", "ins_delay1_feedback", "ins_delay1_tone",
                "ins_delay1_low_cut", "ins_delay1_damp", "ins_delay1_ping_pong", "ins_delay1_mix",
                "ins_delay2_time", "ins_delay2_feedback", "ins_delay2_tone",
                "ins_delay2_low_cut", "ins_delay2_damp", "ins_delay2_ping_pong", "ins_delay2_mix",
                "ins_space1_size", "ins_space1_pre_delay", "ins_space1_damp",
                "ins_space1_width", "ins_space1_low_cut", "ins_space1_mix",
                "ins_space2_size", "ins_space2_pre_delay", "ins_space2_damp",
                "ins_space2_width", "ins_space2_low_cut", "ins_space2_mix" })
            {
                removeParam (id);
            }

            // Prune retired insert slots from all chain zones
            for (const char* zoneName : { "pre", "mid", "post", "order" })
            {
                auto zone = chain.getChildWithName (zoneName);
                if (! zone.isValid())
                    continue;
                for (int i = zone.getNumChildren() - 1; i >= 0; --i)
                {
                    const auto k = zone.getChild (i).getProperty ("kind", "").toString();
                    if (k == "ins_drive" || k == "ins_delay" || k == "ins_space")
                        zone.removeChild (i, nullptr);
                }
            }
            chain.setProperty ("schema", 12, nullptr);
        }

        // Preserve any custom v7-v11 chain/order: strip retired names, deduplicate,
        // and append any newly added core kinds in canonicalAudioOrder so isValidCoreOrder() succeeds.
        if (auto chain = tree.getChildWithName ("miboxChain"); chain.isValid())
        {
            if (auto order = chain.getChildWithName ("order"); order.isValid() && order.getNumChildren() > 0)
            {
                std::array<bool, mibox::coreKindCount> seen {};
                for (int i = order.getNumChildren() - 1; i >= 0; --i)
                {
                    const auto kStr = order.getChild (i).getProperty ("kind", "").toString();
                    if (kStr == "input" || kStr == "output" || kStr == "saturation"
                        || kStr == "neural" || kStr == "rack")
                    {
                        order.removeChild (i, nullptr);
                        continue;
                    }
                    mibox::ModuleKind k = mibox::ModuleKind::tape;
                    if (! mibox::parseModuleKind (kStr.toRawUTF8(), k) || ! mibox::isCoreKind (k))
                    {
                        order.removeChild (i, nullptr);
                        continue;
                    }
                }
                for (int i = 0; i < order.getNumChildren(); )
                {
                    const auto kStr = order.getChild (i).getProperty ("kind", "").toString();
                    mibox::ModuleKind k = mibox::ModuleKind::tape;
                    if (mibox::parseModuleKind (kStr.toRawUTF8(), k) && mibox::isCoreKind (k))
                    {
                        const auto idx = static_cast<std::size_t> (k);
                        if (seen[idx])
                        {
                            order.removeChild (i, nullptr);
                            continue;
                        }
                        seen[idx] = true;
                    }
                    ++i;
                }
                for (const int rawK : mibox::canonicalAudioOrder)
                {
                    const auto idx = static_cast<std::size_t> (rawK);
                    if (! seen[idx])
                    {
                        juce::ValueTree slot ("slot");
                        slot.setProperty ("kind", mibox::moduleKindName (static_cast<mibox::ModuleKind> (rawK)), nullptr);
                        slot.setProperty ("instance", 0, nullptr);
                        slot.setProperty ("bypass", false, nullptr);
                        order.addChild (slot, -1, nullptr);
                    }
                }
            }
        }

        if (sourceFormat < 13)
        {
            auto readFloatProp13 = [&tree] (const char* id, float fallback) -> float
            {
                if (auto child = tree.getChildWithProperty ("id", id); child.isValid())
                    return static_cast<float> (child.getProperty ("value", fallback));
                return fallback;
            };
            const bool usedCleanup = readFloatProp13 ("fx_gate", 0.0f) > 0.001f
                                     || readFloatProp13 ("fx_de_esser", 0.0f) > 0.001f;
            if (auto chain = tree.getChildWithName ("miboxChain"); chain.isValid())
            {
                if (auto removed = chain.getChildWithName ("removed"); removed.isValid())
                {
                    if (usedCleanup)
                    {
                        for (int i = removed.getNumChildren() - 1; i >= 0; --i)
                            if (removed.getChild (i).getProperty ("kind", "").toString() == "cleanup")
                                removed.removeChild (i, nullptr);
                    }
                }
            }
        }

        if (sourceFormat < 14)
        {
            auto ensureParam14 = [&tree] (const char* id, float value)
            {
                if (! tree.getChildWithProperty ("id", id).isValid())
                {
                    juce::ValueTree p ("PARAM");
                    p.setProperty ("id", id, nullptr);
                    p.setProperty ("value", value, nullptr);
                    tree.addChild (p, -1, nullptr);
                }
            };
            ensureParam14 ("core_limiter_mix", 100.0f);
            ensureParam14 ("core_clipper_mix", 100.0f);

            auto chain = tree.getChildWithName ("miboxChain");
            if (! chain.isValid())
            {
                chain = juce::ValueTree ("miboxChain");
                chain.addChild (juce::ValueTree ("pre"), -1, nullptr);
                chain.addChild (juce::ValueTree ("mid"), -1, nullptr);
                chain.addChild (juce::ValueTree ("post"), -1, nullptr);
                chain.addChild (juce::ValueTree ("order"), -1, nullptr);
                tree.addChild (chain, -1, nullptr);
            }
            chain.setProperty ("schema", 14, nullptr);
            auto removed = chain.getChildWithName ("removed");
            if (! removed.isValid())
            {
                removed = juce::ValueTree ("removed");
                chain.addChild (removed, -1, nullptr);
            }
            for (const char* kindName : { "limiter", "clipper" })
            {
                bool listed = false;
                for (int i = 0; i < removed.getNumChildren(); ++i)
                    if (removed.getChild (i).getProperty ("kind", "").toString() == kindName)
                        listed = true;
                if (! listed)
                {
                    juce::ValueTree node ("slot");
                    node.setProperty ("kind", kindName, nullptr);
                    removed.addChild (node, -1, nullptr);
                }
            }
        }

        tree.setProperty (stateFormatProperty, currentStateFormat, nullptr);
    }

    /** copyState() with the format marker attached, for writing out. */
    juce::ValueTree captureState (juce::AudioProcessorValueTreeState& parameters)
    {
        auto tree = parameters.copyState();
        tree.setProperty (stateFormatProperty, currentStateFormat, nullptr);
        return tree;
    }
}
