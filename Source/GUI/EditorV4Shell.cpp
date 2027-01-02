// =============================================================================
//  Mix Box V4 Live Main UI Shell (P2-P5, P7-P9, P11).
//
//  Implements the active default layout, painting, APVTS insert/EQ binding,
//  core container routing, and floating ENGINE / SETTINGS drawers for
//  FirstAudioProcessorEditor across all five UiFormFactor modes.
// =============================================================================

#include "PluginEditor.h"

#include "DSP/DelayTime.h"
#include "GUI/ModuleMiniPresets.h"
#include "GUI/PanelAssets.h"
#include "GUI/PanelContainers.h"
#include "GUI/PanelPaint.h"
#include "GUI/PanelText.h"
#include "GUI/PanelTranslations.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace
{
    inline juce::Rectangle<int> toJuceRect (mibox::ui::RectI r) noexcept
    {
        return { r.x, r.y, r.w, r.h };
    }

    // Curated luxury anodized jewel tones for per-module icon & LED identity (WCAG-safe on light themes too!)
    inline juce::Colour studioJewelAccent (j37panel::ContainerAccent a, bool darkTheme = true) noexcept
    {
        juce::Colour base { 0xff34d399 };
        switch (a)
        {
            case j37panel::ContainerAccent::amber:       base = juce::Colour (0xffe5a84b); break; // warm brushed brass
            case j37panel::ContainerAccent::brass:       base = juce::Colour (0xffd4a34a); break; // champagne gold
            case j37panel::ContainerAccent::orange:      base = juce::Colour (0xffe88547); break; // anodized copper
            case j37panel::ContainerAccent::teal:        base = juce::Colour (0xff45c4b0); break; // muted seafoam teal
            case j37panel::ContainerAccent::blue:        base = juce::Colour (0xff58a6e8); break; // cobalt ice
            case j37panel::ContainerAccent::rose:        base = juce::Colour (0xffd87ca8); break; // smoked rose quartz
            case j37panel::ContainerAccent::olive:       base = juce::Colour (0xff9bc456); break; // sage olive
            case j37panel::ContainerAccent::burntOrange: base = juce::Colour (0xffdf7a48); break; // studio terracotta
            case j37panel::ContainerAccent::violet:      base = juce::Colour (0xffa78bfa); break; // amethyst
        }
        return darkTheme ? base : base.darker (0.44f);
    }

    inline juce::Colour insertJewelAccent (bool darkTheme) noexcept
    {
        return darkTheme ? juce::Colour (0xff38bdf8) : juce::Colour (0xff0369a1);
    }

    inline juce::String mixParamIdForModule (mibox::ModuleKind kind, int instance)
    {
        if (mibox::isInsertKind (kind))
            return juce::String (mibox::moduleKindName (kind))
                   + juce::String (instance) + "_mix";

        switch (kind)
        {
            case mibox::ModuleKind::tape:           return "core_tape_mix";
            case mibox::ModuleKind::preamp:         return "core_preamp_mix";
            case mibox::ModuleKind::diBox:          return "core_di_box_mix";
            case mibox::ModuleKind::satValve:       return "core_sat_valve_mix";
            case mibox::ModuleKind::satPentode:     return "core_sat_pentode_mix";
            case mibox::ModuleKind::satTriode:      return "core_sat_triode_mix";
            case mibox::ModuleKind::satTransistor:  return "core_sat_transistor_mix";
            case mibox::ModuleKind::satTransformer: return "core_sat_transformer_mix";
            case mibox::ModuleKind::satFold:        return "core_sat_fold_mix";
            case mibox::ModuleKind::satGlass:       return "core_sat_glass_mix";
            case mibox::ModuleKind::satDigital:     return "core_sat_digital_mix";
            case mibox::ModuleKind::ampCab:         return "core_amp_cab_mix";
            case mibox::ModuleKind::delay:          return "core_delay_mix";
            case mibox::ModuleKind::space:          return "core_space_mix";
            case mibox::ModuleKind::vinyl:          return "core_vinyl_mix";
            case mibox::ModuleKind::dynamics:       return "core_dynamics_mix";
            case mibox::ModuleKind::fxChorus:       return "core_fx_chorus_mix";
            case mibox::ModuleKind::fxFlanger:      return "core_fx_flanger_mix";
            case mibox::ModuleKind::fxPhaser:       return "core_fx_phaser_mix";
            case mibox::ModuleKind::fxTremolo:      return "core_fx_tremolo_mix";
            case mibox::ModuleKind::fxVibrato:      return "core_fx_vibrato_mix";
            case mibox::ModuleKind::fxRotary:       return "core_fx_rotary_mix";
            case mibox::ModuleKind::fxWah:          return "core_fx_wah_mix";
            case mibox::ModuleKind::fxComb:         return "core_fx_comb_mix";
            case mibox::ModuleKind::fxFormant:      return "core_fx_formant_mix";
            case mibox::ModuleKind::fxSpectral:     return "core_fx_spectral_mix";
            case mibox::ModuleKind::fxCrusher:      return "core_fx_crusher_mix";
            case mibox::ModuleKind::fxRingMod:      return "core_fx_ring_mod_mix";
            case mibox::ModuleKind::fxPitch:        return "core_fx_pitch_mix";
            case mibox::ModuleKind::fxVocoder:      return "core_fx_vocoder_mix";
            case mibox::ModuleKind::fxGranular:     return "core_fx_granular_mix";
            case mibox::ModuleKind::rider:          return "core_rider_mix";
            case mibox::ModuleKind::cleanup:        return "core_cleanup_mix";
            case mibox::ModuleKind::limiter:        return "core_limiter_mix";
            case mibox::ModuleKind::clipper:        return "core_clipper_mix";
            case mibox::ModuleKind::subfund:        return "core_subfund_mix";
            case mibox::ModuleKind::antiResonant:   return "core_anti_resonant_mix";
            case mibox::ModuleKind::gate:           return "core_gate_mix";
            case mibox::ModuleKind::utility:        return "core_utility_mix";
            case mibox::ModuleKind::stereoControl:  return "core_stereo_control_mix";
            case mibox::ModuleKind::exciter:        return "core_exciter_mix";
            case mibox::ModuleKind::unmask:         return "core_unmask_mix";
            case mibox::ModuleKind::vocalVoices:    return "core_vocal_voices_mix";
            case mibox::ModuleKind::masterAutoEq:   return "core_master_autoeq_mix";
            case mibox::ModuleKind::autotune:       return "core_autotune_mix";
            case mibox::ModuleKind::insertEq:
            case mibox::ModuleKind::insertComp:
            case mibox::ModuleKind::insertFilter:
                return "core_tape_mix";
        }
        return "core_tape_mix";
    }

    inline juce::String autoGainParamIdForModule (mibox::ModuleKind kind, int instance)
    {
        if (mibox::isInsertKind (kind))
            return juce::String (mibox::moduleKindName (kind))
                   + juce::String (instance) + "_autogain";

        switch (kind)
        {
            case mibox::ModuleKind::tape:           return "core_tape_autogain";
            case mibox::ModuleKind::preamp:         return "core_preamp_autogain";
            case mibox::ModuleKind::diBox:          return "core_di_box_autogain";
            case mibox::ModuleKind::satValve:       return "core_sat_valve_autogain";
            case mibox::ModuleKind::satPentode:     return "core_sat_pentode_autogain";
            case mibox::ModuleKind::satTriode:      return "core_sat_triode_autogain";
            case mibox::ModuleKind::satTransistor:  return "core_sat_transistor_autogain";
            case mibox::ModuleKind::satTransformer: return "core_sat_transformer_autogain";
            case mibox::ModuleKind::satFold:        return "core_sat_fold_autogain";
            case mibox::ModuleKind::satGlass:       return "core_sat_glass_autogain";
            case mibox::ModuleKind::satDigital:     return "core_sat_digital_autogain";
            case mibox::ModuleKind::ampCab:         return "core_amp_cab_autogain";
            case mibox::ModuleKind::delay:          return "core_delay_autogain";
            case mibox::ModuleKind::space:          return "core_space_autogain";
            case mibox::ModuleKind::vinyl:          return "core_vinyl_autogain";
            case mibox::ModuleKind::dynamics:       return "core_dynamics_autogain";
            case mibox::ModuleKind::fxChorus:       return "core_fx_chorus_autogain";
            case mibox::ModuleKind::fxFlanger:      return "core_fx_flanger_autogain";
            case mibox::ModuleKind::fxPhaser:       return "core_fx_phaser_autogain";
            case mibox::ModuleKind::fxTremolo:      return "core_fx_tremolo_autogain";
            case mibox::ModuleKind::fxVibrato:      return "core_fx_vibrato_autogain";
            case mibox::ModuleKind::fxRotary:       return "core_fx_rotary_autogain";
            case mibox::ModuleKind::fxWah:          return "core_fx_wah_autogain";
            case mibox::ModuleKind::fxComb:         return "core_fx_comb_autogain";
            case mibox::ModuleKind::fxFormant:      return "core_fx_formant_autogain";
            case mibox::ModuleKind::fxSpectral:     return "core_fx_spectral_autogain";
            case mibox::ModuleKind::fxCrusher:      return "core_fx_crusher_autogain";
            case mibox::ModuleKind::fxRingMod:      return "core_fx_ring_mod_autogain";
            case mibox::ModuleKind::fxPitch:        return "core_fx_pitch_autogain";
            case mibox::ModuleKind::fxVocoder:      return "core_fx_vocoder_autogain";
            case mibox::ModuleKind::fxGranular:     return "core_fx_granular_autogain";
            case mibox::ModuleKind::rider:          return "core_rider_autogain";
            case mibox::ModuleKind::cleanup:        return "core_cleanup_autogain";
            case mibox::ModuleKind::limiter:        return "core_limiter_autogain";
            case mibox::ModuleKind::clipper:        return "core_clipper_autogain";
            case mibox::ModuleKind::subfund:        return "core_subfund_autogain";
            case mibox::ModuleKind::antiResonant:   return "core_anti_resonant_autogain";
            case mibox::ModuleKind::gate:           return "core_gate_autogain";
            case mibox::ModuleKind::utility:        return "core_utility_autogain";
            case mibox::ModuleKind::stereoControl:  return "core_stereo_control_autogain";
            case mibox::ModuleKind::exciter:        return "core_exciter_autogain";
            case mibox::ModuleKind::unmask:         return "core_unmask_autogain";
            case mibox::ModuleKind::vocalVoices:    return "core_vocal_voices_autogain";
            case mibox::ModuleKind::masterAutoEq:   return "core_master_autoeq_autogain";
            case mibox::ModuleKind::autotune:       return "core_autotune_autogain";
            case mibox::ModuleKind::insertEq:
            case mibox::ModuleKind::insertComp:
            case mibox::ModuleKind::insertFilter:
                return "core_tape_autogain";
        }
        return "core_tape_autogain";
    }

    inline juce::String stLinkParamIdForModule (mibox::ModuleKind kind, int instance)
    {
        if (mibox::isInsertKind (kind))
            return juce::String (mibox::moduleKindName (kind))
                   + juce::String (instance) + "_st_link";

        switch (kind)
        {
            case mibox::ModuleKind::tape:           return "core_tape_st_link";
            case mibox::ModuleKind::preamp:         return "core_preamp_st_link";
            case mibox::ModuleKind::diBox:          return "core_di_box_st_link";
            case mibox::ModuleKind::satValve:       return "core_sat_valve_st_link";
            case mibox::ModuleKind::satPentode:     return "core_sat_pentode_st_link";
            case mibox::ModuleKind::satTriode:      return "core_sat_triode_st_link";
            case mibox::ModuleKind::satTransistor:  return "core_sat_transistor_st_link";
            case mibox::ModuleKind::satTransformer: return "core_sat_transformer_st_link";
            case mibox::ModuleKind::satFold:        return "core_sat_fold_st_link";
            case mibox::ModuleKind::satGlass:       return "core_sat_glass_st_link";
            case mibox::ModuleKind::satDigital:     return "core_sat_digital_st_link";
            case mibox::ModuleKind::ampCab:         return "core_amp_cab_st_link";
            case mibox::ModuleKind::delay:          return "core_delay_st_link";
            case mibox::ModuleKind::space:          return "core_space_st_link";
            case mibox::ModuleKind::vinyl:          return "core_vinyl_st_link";
            case mibox::ModuleKind::dynamics:       return "core_dynamics_st_link";
            case mibox::ModuleKind::fxChorus:       return "core_fx_chorus_st_link";
            case mibox::ModuleKind::fxFlanger:      return "core_fx_flanger_st_link";
            case mibox::ModuleKind::fxPhaser:       return "core_fx_phaser_st_link";
            case mibox::ModuleKind::fxTremolo:      return "core_fx_tremolo_st_link";
            case mibox::ModuleKind::fxVibrato:      return "core_fx_vibrato_st_link";
            case mibox::ModuleKind::fxRotary:       return "core_fx_rotary_st_link";
            case mibox::ModuleKind::fxWah:          return "core_fx_wah_st_link";
            case mibox::ModuleKind::fxComb:         return "core_fx_comb_st_link";
            case mibox::ModuleKind::fxFormant:      return "core_fx_formant_st_link";
            case mibox::ModuleKind::fxSpectral:     return "core_fx_spectral_st_link";
            case mibox::ModuleKind::fxCrusher:      return "core_fx_crusher_st_link";
            case mibox::ModuleKind::fxRingMod:      return "core_fx_ring_mod_st_link";
            case mibox::ModuleKind::fxPitch:        return "core_fx_pitch_st_link";
            case mibox::ModuleKind::fxVocoder:      return "core_fx_vocoder_st_link";
            case mibox::ModuleKind::fxGranular:     return "core_fx_granular_st_link";
            case mibox::ModuleKind::rider:          return "core_rider_st_link";
            case mibox::ModuleKind::cleanup:        return "core_cleanup_st_link";
            case mibox::ModuleKind::limiter:        return "core_limiter_st_link";
            case mibox::ModuleKind::clipper:        return "core_clipper_st_link";
            case mibox::ModuleKind::subfund:        return "core_subfund_st_link";
            case mibox::ModuleKind::antiResonant:   return "core_anti_resonant_st_link";
            case mibox::ModuleKind::gate:           return "core_gate_st_link";
            case mibox::ModuleKind::utility:        return "core_utility_st_link";
            case mibox::ModuleKind::stereoControl:  return "core_stereo_control_st_link";
            case mibox::ModuleKind::exciter:        return "core_exciter_st_link";
            case mibox::ModuleKind::unmask:         return "core_unmask_st_link";
            case mibox::ModuleKind::vocalVoices:    return "core_vocal_voices_st_link";
            case mibox::ModuleKind::masterAutoEq:   return "core_master_autoeq_st_link";
            case mibox::ModuleKind::autotune:       return "core_autotune_st_link";
            case mibox::ModuleKind::insertEq:
            case mibox::ModuleKind::insertComp:
            case mibox::ModuleKind::insertFilter:
                return "core_tape_st_link";
        }
        return "core_tape_st_link";
    }

    inline juce::String makeChainSignature (const mibox::ChainState& st)
    {
        juce::String sig;
        auto appendVec = [&] (const char* tag, const std::vector<mibox::ChainEntry>& v)
        {
            sig << tag;
            for (const auto& e : v)
                sig << static_cast<int> (e.kind) << ":" << e.instance << ":" << (e.bypass ? 1 : 0) << ",";
        };
        appendVec ("P|", st.pre);
        appendVec ("O|", st.order);
        appendVec ("M|", st.mid);
        appendVec ("S|", st.post);
        sig << "R|";
        for (const auto k : st.removedCore)
            sig << static_cast<int> (k) << ",";
        sig << "B|";
        for (const auto k : st.bypassedCore)
            sig << static_cast<int> (k) << ",";
        return sig;
    }

    inline void placeRotaryGrid (juce::Rectangle<int> area,
                                 const std::vector<std::pair<juce::Label*, juce::Slider*>>& items,
                                 bool compact)
    {
        if (items.empty() || area.isEmpty())
            return;

        const int count = static_cast<int> (items.size());
        const auto plan = mibox::ui::solveRotaryGrid (
            area.getWidth(), area.getHeight(), count, compact);

        for (int i = 0; i < count; ++i)
        {
            const int r = i / plan.cols;
            const int c = i % plan.cols;
            const int itemsInRow = (r == plan.rows - 1) ? (count - r * plan.cols) : plan.cols;
            const int rowOffsetX = ((plan.cols - itemsInRow) * plan.cellW) / 2;

            auto cell = juce::Rectangle<int> (
                area.getX() + rowOffsetX + c * plan.cellW,
                area.getY() + r * plan.cellH,
                plan.cellW,
                plan.cellH).reduced (plan.padX, plan.padY);

            // Center vertically inside generous cells so single-row knobs sit balanced
            const int maxKnobBlockH = compact ? 116 : 112;
            if (cell.getHeight() > maxKnobBlockH)
                cell = cell.withSizeKeepingCentre (cell.getWidth(), maxKnobBlockH);

            auto* lbl = items[static_cast<std::size_t> (i)].first;
            auto* sld = items[static_cast<std::size_t> (i)].second;

            auto lblArea = cell.removeFromTop (plan.labelH);
            if (lbl != nullptr)
            {
                if (plan.labelH <= 13)
                    lbl->setFont (j37panel::panelFont (9.0f, juce::Font::bold));
                else if (compact)
                    lbl->setFont (j37panel::panelFont (9.6f, juce::Font::bold));
                lbl->setBounds (lblArea);
                lbl->setJustificationType (juce::Justification::centred);
                lbl->setVisible (true);
            }
            if (sld != nullptr)
            {
                sld->setTextBoxStyle (juce::Slider::TextBoxBelow, false,
                                      juce::jlimit (44, 86, cell.getWidth() - 2), plan.valueBoxH);
                sld->setBounds (cell);
                sld->setVisible (true);
            }
        }
    }

    inline void placeLabeledRow (juce::Rectangle<int> row,
                                 const std::vector<std::pair<juce::Label*, juce::Component*>>& pairs)
    {
        if (pairs.empty() || row.isEmpty())
            return;

        const int n = static_cast<int> (pairs.size());
        const int gap = 8;
        const int cellW = juce::jmax (1, (row.getWidth() - gap * (n - 1)) / n);
        const int lblH = 14;

        for (int i = 0; i < n; ++i)
        {
            auto cell = juce::Rectangle<int> (
                row.getX() + i * (cellW + gap), row.getY(), cellW, row.getHeight());
            auto* lbl = pairs[static_cast<std::size_t> (i)].first;
            auto* comp = pairs[static_cast<std::size_t> (i)].second;

            // Always reserve the label row height across the entire row so unlabeled buttons
            // (e.g. DARK METAL, GUIDE, MODE: OFF) sit on the exact same horizontal baseline!
            auto lblSlice = cell.removeFromTop (lblH);
            cell.removeFromTop (2);
            if (lbl != nullptr)
            {
                lbl->setBounds (lblSlice);
                lbl->setJustificationType (juce::Justification::centredLeft);
                lbl->setVisible (true);
            }
            if (comp != nullptr)
            {
                comp->setBounds (cell.withHeight (juce::jmin (30, cell.getHeight())));
                comp->setVisible (true);
            }
        }
    }
}

bool FirstAudioProcessorEditor::v4SelectedIsInsert() const noexcept
{
    return v4SelectedIndex >= 0
           && v4SelectedIndex < static_cast<int> (v4RackEntries.size())
           && mibox::isInsertKind (
               v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind);
}

bool FirstAudioProcessorEditor::v4SelectedIsEq() const noexcept
{
    return v4SelectedIsInsert()
           && v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind
                  == mibox::ModuleKind::insertEq;
}

juce::String FirstAudioProcessorEditor::v4SelectedMixParamId() const
{
    if (v4SelectedIndex < 0 || v4SelectedIndex >= static_cast<int> (v4RackEntries.size()))
        return "core_tape_mix";
    const auto& item = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
    return mixParamIdForModule (item.kind, item.instance);
}

juce::String FirstAudioProcessorEditor::v4SelectedAutoGainParamId() const
{
    if (v4SelectedIndex < 0 || v4SelectedIndex >= static_cast<int> (v4RackEntries.size()))
        return "core_tape_autogain";
    const auto& item = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
    return autoGainParamIdForModule (item.kind, item.instance);
}

juce::String FirstAudioProcessorEditor::v4SelectedStLinkParamId() const
{
    if (v4SelectedIndex < 0 || v4SelectedIndex >= static_cast<int> (v4RackEntries.size()))
        return "core_tape_st_link";
    const auto& item = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
    return stLinkParamIdForModule (item.kind, item.instance);
}

float FirstAudioProcessorEditor::v4ReadApvtsDenorm (const juce::String& id, float fallback) const
{
    if (const auto* raw = audioProcessor.parameters.getRawParameterValue (id))
        return raw->load();
    return fallback;
}

void FirstAudioProcessorEditor::v4SetApvtsDenorm (const juce::String& id, float value)
{
    if (auto* param = audioProcessor.parameters.getParameter (id))
        param->setValueNotifyingHost (param->convertTo0to1 (value));
}

void FirstAudioProcessorEditor::v4BeginGesture (const juce::String& id)
{
    audioProcessor.beginUndoableEdit ("Edit " + id);
    if (auto* param = audioProcessor.parameters.getParameter (id))
        param->beginChangeGesture();
}

void FirstAudioProcessorEditor::v4EndGesture (const juce::String& id)
{
    if (auto* param = audioProcessor.parameters.getParameter (id))
        param->endChangeGesture();
    audioProcessor.commitUndoableEdit();
}

void FirstAudioProcessorEditor::v4ResetApvtsToDefault (const juce::String& id)
{
    if (auto* param = audioProcessor.parameters.getParameter (id))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->getDefaultValue());
        param->endChangeGesture();
    }
}

void FirstAudioProcessorEditor::refreshV4PresetPillCaption()
{
    const auto current = audioProcessor.getCurrentPresetName();
    const bool dirty = audioProcessor.isPresetDirty();
    const auto factoryFallback = xlat ("FACTORY STATE");
    const juce::String displayFallback
        = (factoryFallback == "FACTORY STATE") ? juce::String ("Factory State") : factoryFallback;
    const juce::String label = current.isEmpty() ? displayFallback : current;
    presetBrowserButton.setButtonText (label);
    presetBrowserButton.setTooltip (label + (dirty ? " (modified)" : ""));

    const int factoryIdx = audioProcessor.getLastPresetIndex();
    const bool isUser = current.isNotEmpty()
                        && (factoryIdx < 0
                            || factoryIdx >= FirstAudioProcessor::numFactoryPresets()
                            || ! FirstAudioProcessor::getFactoryPresetMeta (factoryIdx).name.equalsIgnoreCase (current));
    presetBrowserButton.getProperties().set ("mibox_preset_source", isUser ? "USER" : "FACTORY");
    presetBrowserButton.getProperties().set ("mibox_preset_dirty", dirty);

    juce::String tagStr;
    if (factoryIdx >= 0 && factoryIdx < FirstAudioProcessor::numFactoryPresets())
    {
        const auto meta = FirstAudioProcessor::getFactoryPresetMeta (factoryIdx);
        if (! meta.tags.isEmpty())
            tagStr = meta.tags.joinIntoString ("|");
        else if (meta.category.isNotEmpty())
            tagStr = meta.category;
    }
    if (tagStr.isEmpty())
        tagStr = "Analog|Tape";
    presetBrowserButton.getProperties().set ("mibox_tags", tagStr);
}

void FirstAudioProcessorEditor::syncV4RackFromProcessor()
{
    if (v4RackStrip == nullptr)
        return;

    const auto st = audioProcessor.getChainState();
    v4LastChainSignature = makeChainSignature (st);

    v4RackEntries.clear();
    for (const auto& e : st.pre)
        v4RackEntries.push_back ({ e, mibox::InsertZone::pre });

    if (mibox::isValidCoreOrder (st.order))
    {
        for (const auto& e : st.order)
            if (mibox::isCoreKind (e.kind) && ! st.isCoreRemoved (e.kind))
                v4RackEntries.push_back (
                    { { e.kind, 0, st.isCoreBypassed (e.kind) }, mibox::InsertZone::mid });
    }
    else
    {
        for (std::size_t c = 0; c < j37panel::numContainers; ++c)
        {
            const auto kind = static_cast<mibox::ModuleKind> (c);
            if (! st.isCoreRemoved (kind))
                v4RackEntries.push_back (
                    { { kind, 0, st.isCoreBypassed (kind) }, mibox::InsertZone::mid });
        }
    }

    for (const auto& e : st.mid)
        v4RackEntries.push_back ({ e, mibox::InsertZone::mid });

    for (const auto& e : st.post)
        v4RackEntries.push_back ({ e, mibox::InsertZone::post });

    std::vector<mibox::ui::RackCardModel> cards;
    cards.reserve (v4RackEntries.size());
    for (std::size_t i = 0; i < v4RackEntries.size(); ++i)
    {
        const auto& item = v4RackEntries[i];
        mibox::ui::RackCardModel card {};
        card.kind = item.entry.kind;
        card.instance = item.entry.instance;
        card.zone = item.zone;
        card.bypassed = item.entry.bypass;
        card.isInsert = mibox::isInsertKind (item.entry.kind);
        card.soloed = v4SoloActive && item.entry.kind == v4SoloKind
                      && item.entry.instance == v4SoloInstance;

        if (card.isInsert)
        {
            card.badge = (item.zone == mibox::InsertZone::pre)
                             ? "PRE"
                             : (item.zone == mibox::InsertZone::mid ? "MID" : "POST");
            const auto rawName = juce::String (mibox::moduleKindName (card.kind))
                                     .fromFirstOccurrenceOf ("ins_", false, true)
                                     .toUpperCase();
            card.title = rawName + " " + juce::String (card.instance);
            card.accent = insertJewelAccent (darkTheme);
            card.mixPercent = v4ReadApvtsDenorm (
                mixParamIdForModule (card.kind, card.instance), 100.0f);
        }
        else
        {
            const auto idx = static_cast<std::size_t> (card.kind);
            const auto& spec = j37panel::containerSpecs[idx];
            const int slotNum = static_cast<int> (idx) + 1;
            card.badge = (slotNum < 10 ? "0" : "") + juce::String (slotNum);
            card.title = xlat (spec.name);
            // Curated studio jewel-tone icon & LED colour per module (TAPE uses active theme signature accent)
            card.accent = (card.kind == mibox::ModuleKind::tape)
                              ? j37panel::paletteFor (darkTheme).accent
                              : studioJewelAccent (spec.accent, darkTheme);
            card.mixPercent = v4ReadApvtsDenorm (mixParamIdForModule (card.kind, 0), 100.0f);
            card.statusNote = computeCardStatusNote (item);
        }
        cards.push_back (std::move (card));
    }

    v4SelectedIndex = v4RackEntries.empty()
                          ? -1
                          : juce::jlimit (0, static_cast<int> (v4RackEntries.size()) - 1,
                                          v4SelectedIndex);
    v4RackStrip->setCards (std::move (cards), juce::jmax (0, v4SelectedIndex));
    v4ResetOrderButton.setEnabled (audioProcessor.isCustomCoreOrder()
                                   || audioProcessor.hasRemovedCoreModules());
    updateV4SelectionWidgets();
}

juce::String FirstAudioProcessorEditor::computeCardStatusNote (const V4RackItem& item) const
{
    if (item.entry.bypass)
        return {};

    const auto isNonDefault = [this] (const char* id) -> bool
    {
        if (const auto* param = audioProcessor.parameters.getParameter (id))
            return std::abs (param->getValue() - param->getDefaultValue()) > 0.01f;
        return false;
    };

    const auto kind = item.entry.kind;
    if (mibox::isInsertKind (kind))
    {
        const auto inst = juce::String (item.entry.instance);
        if (kind == mibox::ModuleKind::insertFilter)
        {
            const auto p = "ins_filter" + inst + "_";
            if (isNonDefault ((p + "cutoff").toRawUTF8())
                || isNonDefault ((p + "resonance").toRawUTF8())
                || isNonDefault ((p + "mode").toRawUTF8()))
                return "ON";
        }
        else if (kind == mibox::ModuleKind::insertComp)
        {
            const auto p = "ins_comp" + inst + "_";
            if (isNonDefault ((p + "thresh").toRawUTF8())
                || isNonDefault ((p + "ratio").toRawUTF8())
                || isNonDefault ((p + "makeup").toRawUTF8())
                || isNonDefault ((p + "upward").toRawUTF8())
                || isNonDefault ((p + "multiband").toRawUTF8()))
                return "ON";
        }
        else if (kind == mibox::ModuleKind::insertEq)
        {
            const auto p = "ins_eq" + inst + "_";
            if (isNonDefault ((p + "out_gain").toRawUTF8()))
                return "ON";
            for (int b = 1; b <= static_cast<int> (mibox::maxEqBands); ++b)
            {
                const auto bp = p + "b" + juce::String (b) + "_";
                if (isNonDefault ((bp + "gain").toRawUTF8())
                    || (b <= 5 && (b == 1 || b == 5) && isNonDefault ((bp + "type").toRawUTF8())))
                    return "ON";
            }
        }
        return {};
    }

    const auto idx = static_cast<std::size_t> (kind);
    if (idx >= j37panel::numContainers)
        return {};

    if (kind == mibox::ModuleKind::autotune)
    {
        const float amt = v4ReadApvtsDenorm ("autotune_amount", 0.0f);
        return (amt > 0.001f) ? "ON" : juce::String {};
    }
    if (kind == mibox::ModuleKind::cleanup)
    {
        if (v4ReadApvtsDenorm ("denoise_learn", 0.0f) >= 0.5f)
            return "LEARN";
        int activeCount = 0;
        for (const char* id : { "fx_de_esser", "fx_de_harsh", "fx_de_box",
                                "fx_mouth_declick", "fx_anti_spike",
                                "dehum_amount", "denoise_reduction" })
            if (isNonDefault (id))
                ++activeCount;
        if (activeCount > 0)
            return juce::String (activeCount) + " ON";
        if (isNonDefault ("dehum_delta") || isNonDefault ("denoise_delta"))
            return "DELTA";
        return {};
    }
    const auto& spec = j37panel::containerSpecs[idx];
    for (std::size_t k = 0; k < spec.count; ++k)
    {
        const auto cIdx = spec.controls[k];
        if (cIdx < controlCount && isNonDefault (j37panel::controlSpecs[cIdx].id))
            return "ON";
    }

    auto anyNonDefault = [&isNonDefault] (std::initializer_list<const char*> ids)
    {
        for (const char* id : ids)
            if (isNonDefault (id))
                return true;
        return false;
    };

    if (kind == mibox::ModuleKind::tape)
    {
        if (anyNonDefault ({ "tape_type", "speed", "tracks" })) return "ON";
    }
    else if (kind == mibox::ModuleKind::delay)
    {
        if (anyNonDefault ({ "delay_type", "delay_sync" })) return "ON";
    }
    else if (kind == mibox::ModuleKind::subfund)
    {
        if (isNonDefault ("subfund")) return "ON";
    }
    else if (kind == mibox::ModuleKind::antiResonant)
    {
        if (anyNonDefault ({ "anti_res_depth", "anti_res_delta" })) return "ON";
    }
    else if (kind == mibox::ModuleKind::gate)
    {
        if (anyNonDefault ({ "gate_threshold", "gate_flip", "gate_mode" })) return "ON";
    }
    else if (kind == mibox::ModuleKind::utility)
    {
        if (anyNonDefault ({ "util_trim", "util_pan", "util_balance", "util_invert_l",
                             "util_invert_r", "util_mono", "util_swap_lr", "util_ms_mode",
                             "util_dc_block" })) return "ON";
    }
    else if (kind == mibox::ModuleKind::stereoControl)
    {
        if (anyNonDefault ({ "stereo_low_width", "stereo_mid_width", "stereo_high_width",
                             "stereo_bass_mono", "stereo_min_corr", "stereo_multiband" })) return "ON";
    }
    else if (kind == mibox::ModuleKind::exciter)
    {
        if (isNonDefault ("exciter_drive")) return "ON";
    }
    else if (kind == mibox::ModuleKind::unmask)
    {
        if (isNonDefault ("unmask_amount") || isNonDefault ("unmask_delta")) return "ON";
    }
    else if (kind == mibox::ModuleKind::fxSpectral)
    {
        if (v4ReadApvtsDenorm ("spectral_freeze", 0.0f) >= 0.5f) return "FREEZE";
        if (isNonDefault ("fx_spectral")) return "ON";
    }
    else if (kind == mibox::ModuleKind::vocalVoices)
    {
        if (anyNonDefault ({ "voices_doubler_mix", "voices_harm_mix", "voices_dim_amount" })) return "ON";
    }
    else if (kind == mibox::ModuleKind::masterAutoEq)
    {
        if (v4ReadApvtsDenorm ("autoeq_learn", 0.0f) >= 0.5f) return "LEARN";
        if (isNonDefault ("autoeq_amount")) return "ON";
    }
    else if (kind == mibox::ModuleKind::vinyl)
    {
        if (anyNonDefault ({ "vinyl_type", "vinyl_speed", "vinyl_generation", "vinyl_turntable", "vinyl_cartridge" })
            || audioProcessor.hasNoisePrint()) return "ON";
    }
    else if (kind == mibox::ModuleKind::diBox)
    {
        if (anyNonDefault ({ "di_pad" })) return "ON";
    }
    else if (kind == mibox::ModuleKind::ampCab)
    {
        if (audioProcessor.hasNeuralModel() || audioProcessor.hasIr()) return "ON";
    }
    else if (kind == mibox::ModuleKind::satValve)
    {
        if (isNonDefault ("valve_type")) return "ON";
    }
    else if (kind == mibox::ModuleKind::satPentode)
    {
        if (isNonDefault ("pentode_type")) return "ON";
    }
    else if (kind == mibox::ModuleKind::satTriode)
    {
        if (isNonDefault ("triode_type")) return "ON";
    }
    else if (kind == mibox::ModuleKind::satTransistor)
    {
        if (isNonDefault ("transistor_type")) return "ON";
    }
    else if (kind == mibox::ModuleKind::satTransformer)
    {
        if (isNonDefault ("transformer_type")) return "ON";
    }
    else if (kind == mibox::ModuleKind::satDigital)
    {
        if (isNonDefault ("digital_type")) return "ON";
    }
    else if (kind == mibox::ModuleKind::rider)
    {
        if (anyNonDefault ({ "rider_auto", "rider_gain", "rider_mode" })) return "ON";
    }
    else if (kind == mibox::ModuleKind::cleanup)
    {
        if (anyNonDefault ({ "fx_de_esser", "fx_de_harsh",
                             "fx_de_box", "fx_mouth_declick", "fx_anti_spike",
                             "dehum_amount", "dehum_delta",
                             "denoise_reduction", "denoise_learn", "denoise_delta" })) return "ON";
    }
    else if (kind == mibox::ModuleKind::limiter)
    {
        if (anyNonDefault ({ "limiter_gain", "limiter_ceiling", "limiter_mode" })) return "ON";
    }
    else if (kind == mibox::ModuleKind::clipper)
    {
        if (anyNonDefault ({ "clipper_drive", "clipper_ceiling", "clipper_soft_mode", "clipper_out" })) return "ON";
    }

    return {};
}

void FirstAudioProcessorEditor::selectV4RackEntry (int index, bool openPortraitDetail)
{
    if (v4RackEntries.empty())
        return;

    closeV4ModulePresetPopover();
    v4SelectedIndex = juce::jlimit (0, static_cast<int> (v4RackEntries.size()) - 1, index);
    if (v4RackStrip != nullptr)
        v4RackStrip->setSelectedIndex (v4SelectedIndex);

    if (openPortraitDetail)
    {
        const auto ff = mibox::ui::resolveFormFactor (getWidth(), getHeight());
        if (ff == mibox::ui::UiFormFactor::phonePortrait)
            v4PortraitDetailOpen = true;
    }

    refreshV4ModulePresetPillCaption();
    updateV4SelectionWidgets();
    resized();
    repaint();
}

void FirstAudioProcessorEditor::toggleV4BypassAt (int index)
{
    if (index < 0 || index >= static_cast<int> (v4RackEntries.size()))
        return;
    const auto target = v4RackEntries[static_cast<std::size_t> (index)];
    v4SoloActive = false;
    auto st = audioProcessor.getChainState();

    if (mibox::isInsertKind (target.entry.kind))
    {
        auto flipIn = [&] (std::vector<mibox::ChainEntry>& v)
        {
            for (auto& e : v)
                if (e.kind == target.entry.kind && e.instance == target.entry.instance)
                    e.bypass = ! e.bypass;
        };
        flipIn (st.pre);
        flipIn (st.mid);
        flipIn (st.post);
        audioProcessor.applyChainStateWithUndo (st, "Bypass Insert");
    }
    else
    {
        auto it = std::find (st.bypassedCore.begin(), st.bypassedCore.end(), target.entry.kind);
        if (it != st.bypassedCore.end())
            st.bypassedCore.erase (it);
        else
            st.bypassedCore.push_back (target.entry.kind);
        audioProcessor.applyChainStateWithUndo (
            st, "Bypass " + juce::String (mibox::moduleKindName (target.entry.kind)).toUpperCase());
    }
    syncV4RackFromProcessor();
    {
        TapeScene::TapeHardwareState hw;
        hw.themeChoice = themeChoice;
        hw.tapeType = juce::jlimit (0, 11, static_cast<int> (std::lround (v4ReadApvtsDenorm ("tape_type", 0.0f))));
        hw.speedIndex = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("speed", 1.0f))));
        hw.tracksIndex = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("tracks", 0.0f))));
        hw.drive = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("drive", 0.30f));
        hw.bias = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("bias", 0.42f));
        hw.flux = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("flux", 0.50f));
        hw.wear = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("wear", 0.0f));
        hw.mechanics = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("mechanics", 0.0f));
        hw.mixPct = juce::jlimit (0.0f, 100.0f, v4ReadApvtsDenorm ("core_tape_mix", 100.0f));
        hw.transportMode = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("transport", 1.0f))));
        hw.spindown = v4ReadApvtsDenorm ("spindown", 0.0f) >= 0.5f;
        hw.bypassed = st.isCoreBypassed (mibox::ModuleKind::tape);
        tapeScene.setTapeHardwareState (hw);
    }
    refreshV4ModuleVisualStage();
    if (v4RackEntries.empty())
        v4PortraitDetailOpen = false;
    resized();
    repaint();
}

void FirstAudioProcessorEditor::toggleV4SoloAt (int index)
{
    if (index < 0 || index >= static_cast<int> (v4RackEntries.size()))
        return;

    const auto target = v4RackEntries[static_cast<std::size_t> (index)].entry;
    auto st = audioProcessor.getChainState();

    if (v4SoloActive && v4SoloKind == target.kind && v4SoloInstance == target.instance)
    {
        st.bypassedCore = v4PreSoloBypassedCore;
        auto restoreIn = [&] (std::vector<mibox::ChainEntry>& v)
        {
            for (auto& e : v)
                for (const auto& sv : v4PreSoloInsertBypass)
                    if (e.kind == sv.kind && e.instance == sv.instance)
                        e.bypass = sv.bypass;
        };
        restoreIn (st.pre);
        restoreIn (st.mid);
        restoreIn (st.post);
        v4SoloActive = false;
        v4PreSoloBypassedCore.clear();
        v4PreSoloInsertBypass.clear();
        audioProcessor.applyChainStateWithUndo (st, "Un-Solo Module");
    }
    else
    {
        if (! v4SoloActive)
        {
            v4PreSoloBypassedCore = st.bypassedCore;
            v4PreSoloInsertBypass.clear();
            auto saveIn = [&] (const std::vector<mibox::ChainEntry>& v)
            {
                for (const auto& e : v)
                    v4PreSoloInsertBypass.push_back ({ e.kind, e.instance, e.bypass });
            };
            saveIn (st.pre);
            saveIn (st.mid);
            saveIn (st.post);
        }

        st.bypassedCore.clear();
        for (const auto& item : v4RackEntries)
        {
            const bool isTarget = (item.entry.kind == target.kind && item.entry.instance == target.instance);
            if (! mibox::isInsertKind (item.entry.kind) && ! isTarget)
                st.bypassedCore.push_back (item.entry.kind);
        }
        auto setIn = [&] (std::vector<mibox::ChainEntry>& v)
        {
            for (auto& e : v)
                e.bypass = ! (e.kind == target.kind && e.instance == target.instance);
        };
        setIn (st.pre);
        setIn (st.mid);
        setIn (st.post);

        v4SoloActive = true;
        v4SoloKind = target.kind;
        v4SoloInstance = target.instance;
        audioProcessor.applyChainStateWithUndo (st, "Solo Module");
    }

    syncV4RackFromProcessor();
    refreshV4ModuleVisualStage();
    resized();
    repaint();
}

std::vector<juce::String> FirstAudioProcessorEditor::collectV4ModuleParamKeys (
    mibox::ModuleKind kind, int instance) const
{
    std::vector<juce::String> keys;
    auto addIfExists = [&] (const juce::String& id)
    {
        if (audioProcessor.parameters.getParameter (id) != nullptr)
            keys.push_back (id);
    };

    addIfExists (mixParamIdForModule (kind, instance));
    if (mibox::isInsertKind (kind))
    {
        if (kind == mibox::ModuleKind::insertComp)
        {
            const auto pfx = "ins_comp" + juce::String (instance) + "_";
            static constexpr const char* suffixes[] {
                "autogain", "st_link", "thresh", "ratio", "attack", "release", "makeup",
                "upward", "mode", "knee", "sc_hpf", "lookahead", "input", "peak_red",
                "emphasis", "opto_limit", "fet_ratio", "tube_tc", "bus_ratio", "bus_attack",
                "bus_release", "auto_rel", "mb_range", "ott_time", "ott_down", "ott_low",
                "ott_mid", "ott_high"
            };
            for (const char* sfx : suffixes)
                addIfExists (pfx + sfx);
        }
        else if (kind == mibox::ModuleKind::insertFilter)
        {
            const auto pfx = "ins_filter" + juce::String (instance) + "_";
            for (const char* sfx : { "autogain", "st_link", "cutoff", "resonance", "mode" })
                addIfExists (pfx + sfx);
        }
        else if (kind == mibox::ModuleKind::insertEq)
        {
            const auto pfx = "ins_eq" + juce::String (instance) + "_";
            addIfExists (pfx + "autogain");
            addIfExists (pfx + "st_link");
            addIfExists (pfx + "out_gain");
            for (std::size_t b = 1; b <= mibox::maxEqBands; ++b)
            {
                const auto bp = pfx + "b" + juce::String (b) + "_";
                for (const char* sfx : { "en", "type", "freq", "gain", "q", "dyn_range", "dyn_thresh" })
                    addIfExists (bp + sfx);
            }
        }
        return keys;
    }

    const auto kindIdx = static_cast<std::size_t> (kind);
    if (kindIdx < j37panel::numContainers)
    {
        const auto& spec = j37panel::containerSpecs[kindIdx];
        for (std::size_t i = 0; i < spec.count; ++i)
            if (spec.controls[i] < controlCount)
                addIfExists (j37panel::controlSpecs[spec.controls[i]].id);
    }
    if (kind == mibox::ModuleKind::tape)
        for (const char* id : { "tape_type", "speed", "tracks" }) addIfExists (id);
    else if (kind == mibox::ModuleKind::delay)
        for (const char* id : { "delay_type", "delay_sync" }) addIfExists (id);
    else if (kind == mibox::ModuleKind::antiResonant)
        for (const char* id : { "anti_res_mode", "anti_res_delta" }) addIfExists (id);
    else if (kind == mibox::ModuleKind::gate)
        for (const char* id : { "gate_mode", "gate_flip" }) addIfExists (id);
    else if (kind == mibox::ModuleKind::utility)
        for (const char* id : { "util_invert_l", "util_invert_r", "util_mono",
                                "util_swap_lr", "util_ms_mode", "util_dc_block" }) addIfExists (id);
    else if (kind == mibox::ModuleKind::stereoControl) addIfExists ("stereo_multiband");
    else if (kind == mibox::ModuleKind::exciter)       addIfExists ("exciter_os");
    else if (kind == mibox::ModuleKind::unmask)
        for (const char* id : { "unmask_sc_source", "unmask_delta" }) addIfExists (id);
    else if (kind == mibox::ModuleKind::fxSpectral)    addIfExists ("spectral_freeze");
    else if (kind == mibox::ModuleKind::vocalVoices)
        for (const char* id : { "voices_doubler_voices", "voices_harm_mode" }) addIfExists (id);
    else if (kind == mibox::ModuleKind::masterAutoEq)
        for (const char* id : { "autoeq_target", "autoeq_learn" }) addIfExists (id);
    else if (kind == mibox::ModuleKind::vinyl)
        for (const char* id : { "vinyl_type", "vinyl_speed", "vinyl_generation",
                                "vinyl_turntable", "vinyl_cartridge" }) addIfExists (id);
    else if (kind == mibox::ModuleKind::diBox)         addIfExists ("di_pad");
    else if (kind == mibox::ModuleKind::satValve)      addIfExists ("valve_type");
    else if (kind == mibox::ModuleKind::satPentode)    addIfExists ("pentode_type");
    else if (kind == mibox::ModuleKind::satTriode)     addIfExists ("triode_type");
    else if (kind == mibox::ModuleKind::satTransistor) addIfExists ("transistor_type");
    else if (kind == mibox::ModuleKind::satTransformer) addIfExists ("transformer_type");
    else if (kind == mibox::ModuleKind::satDigital)    addIfExists ("digital_type");
    else if (kind == mibox::ModuleKind::rider)
        for (const char* id : { "rider_auto", "rider_mode" }) addIfExists (id);
    else if (kind == mibox::ModuleKind::cleanup)
        for (const char* id : { "fx_de_esser", "fx_de_harsh", "fx_de_box",
                                "fx_mouth_declick", "fx_anti_spike",
                                "dehum_adaptive", "dehum_delta",
                                "denoise_learn", "denoise_adaptive", "denoise_delta" }) addIfExists (id);
    else if (kind == mibox::ModuleKind::limiter)       addIfExists ("limiter_mode");
    else if (kind == mibox::ModuleKind::clipper)
        for (const char* id : { "clipper_soft_mode", "clipper_curve" }) addIfExists (id);
    else if (kind == mibox::ModuleKind::autotune)
        for (const char* id : { "autotune_amount", "autotune_speed", "autotune_range",
                                "autotune_octave", "autotune_tolerance", "autotune_gate",
                                "tuning_tonic", "tuning_mode" }) addIfExists (id);
    return keys;
}

void FirstAudioProcessorEditor::copyV4ModuleSettingsAt (int index)
{
    if (index < 0 || index >= static_cast<int> (v4RackEntries.size()))
        return;
    const auto& e = v4RackEntries[static_cast<std::size_t> (index)].entry;
    v4CopiedModuleParams.clear();
    v4CopiedModuleKind = e.kind;
    const juce::String pfx = mibox::isInsertKind (e.kind)
                                 ? (juce::String (mibox::moduleKindName (e.kind))
                                    + juce::String (e.instance) + "_")
                                 : juce::String {};
    for (const auto& id : collectV4ModuleParamKeys (e.kind, e.instance))
    {
        const juce::String key = (pfx.isNotEmpty() && id.startsWith (pfx))
                                     ? id.substring (pfx.length())
                                     : id;
        v4CopiedModuleParams.push_back ({ key, v4ReadApvtsDenorm (id, 0.0f) });
    }
    v4HasCopiedModule = ! v4CopiedModuleParams.empty();
}

bool FirstAudioProcessorEditor::canPasteV4ModuleSettingsAt (int index) const
{
    if (! v4HasCopiedModule || index < 0 || index >= static_cast<int> (v4RackEntries.size()))
        return false;
    return v4RackEntries[static_cast<std::size_t> (index)].entry.kind == v4CopiedModuleKind;
}

void FirstAudioProcessorEditor::pasteV4ModuleSettingsAt (int index)
{
    if (! canPasteV4ModuleSettingsAt (index))
        return;
    const auto& e = v4RackEntries[static_cast<std::size_t> (index)].entry;
    const juce::String pfx = mibox::isInsertKind (e.kind)
                                 ? (juce::String (mibox::moduleKindName (e.kind))
                                    + juce::String (e.instance) + "_")
                                 : juce::String {};
    audioProcessor.beginUndoableEdit ("Paste Module Settings");
    for (const auto& kv : v4CopiedModuleParams)
    {
        const juce::String targetId = pfx.isNotEmpty() ? (pfx + kv.first) : kv.first;
        v4BeginGesture (targetId);
        v4SetApvtsDenorm (targetId, kv.second);
        v4EndGesture (targetId);
    }
    audioProcessor.commitUndoableEdit();
    v4LastMiniPresetIndex.erase ({ e.kind, e.instance });
    refreshV4ModulePresetPillCaption();
    syncV4RackFromProcessor();
    updateV4SelectionWidgets();
    refreshV4ModuleVisualStage();
    repaint();
}

bool FirstAudioProcessorEditor::canDuplicateV4InsertAt (int index) const
{
    if (index < 0 || index >= static_cast<int> (v4RackEntries.size()))
        return false;
    const auto& item = v4RackEntries[static_cast<std::size_t> (index)];
    if (! mibox::isInsertKind (item.entry.kind))
        return false;
    int count = 0;
    for (const auto& r : v4RackEntries)
        if (r.entry.kind == item.entry.kind)
            ++count;
    return count < mibox::maxLaunchInsertInstances;
}

void FirstAudioProcessorEditor::duplicateV4InsertAt (int index)
{
    if (! canDuplicateV4InsertAt (index))
        return;
    const auto srcItem = v4RackEntries[static_cast<std::size_t> (index)];
    copyV4ModuleSettingsAt (index);
    v4PickerTargetZone = srcItem.zone;
    addV4Insert (srcItem.entry.kind);
    if (v4SelectedIndex >= 0 && canPasteV4ModuleSettingsAt (v4SelectedIndex))
        pasteV4ModuleSettingsAt (v4SelectedIndex);
}

void FirstAudioProcessorEditor::applyV4ModuleMiniPreset (int presetIndex)
{
    if (v4SelectedIndex < 0 || v4SelectedIndex >= static_cast<int> (v4RackEntries.size()))
        return;
    const auto entry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
    const auto presets = mibox::ui::getModuleMiniPresets (entry.kind);
    if (presetIndex < 0 || presetIndex >= static_cast<int> (presets.size()))
        return;

    const auto& chosen = presets[static_cast<std::size_t> (presetIndex)];
    juce::String pfx;
    if (entry.kind == mibox::ModuleKind::insertComp)
        pfx = "ins_comp" + juce::String (entry.instance) + "_";
    else if (entry.kind == mibox::ModuleKind::insertEq)
        pfx = "ins_eq" + juce::String (entry.instance) + "_";
    else if (entry.kind == mibox::ModuleKind::insertFilter)
        pfx = "ins_filter" + juce::String (entry.instance) + "_";

    audioProcessor.beginUndoableEdit (juce::String ("Module Preset: ") + chosen.name);
    // Reset target module parameters to defaults first (keeping header Mix/AutoGain/StLink
    // unless the preset explicitly sets them) so stale settings never bleed between presets.
    resetV4SelectedModuleInternal (true);
    for (const auto& pp : chosen.params)
    {
        const juce::String fullId = pfx + pp.paramId;
        v4BeginGesture (fullId);
        v4SetApvtsDenorm (fullId, pp.denormValue);
        v4EndGesture (fullId);
    }
    audioProcessor.commitUndoableEdit();

    v4LastMiniPresetIndex[{ entry.kind, entry.instance }] = presetIndex;
    refreshV4ModulePresetPillCaption();
    if (v4ModulePresetPopover != nullptr && v4ModulePresetPopoverOpen)
        v4ModulePresetPopover->setActiveIndex (presetIndex);

    if (entry.kind == mibox::ModuleKind::insertComp || entry.kind == mibox::ModuleKind::insertFilter)
        configureV4InsertSliders (entry.kind, entry.instance);
    if (entry.kind == mibox::ModuleKind::insertEq)
        loadV4EqFromApvts (entry.instance);
    syncV4RackFromProcessor();
    updateV4SelectionWidgets();
    syncV4ActiveControlsFromApvts();
    refreshV4ModuleVisualStage();
    resized();
    repaint();
}

void FirstAudioProcessorEditor::cycleV4ModuleMiniPreset()
{
    if (v4SelectedIndex < 0 || v4SelectedIndex >= static_cast<int> (v4RackEntries.size()))
        return;
    const auto entry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
    const auto presets = mibox::ui::getModuleMiniPresets (entry.kind);
    if (presets.empty())
        return;
    const auto it = v4LastMiniPresetIndex.find ({ entry.kind, entry.instance });
    const int cur = (it != v4LastMiniPresetIndex.end()) ? it->second : -1;
    const int next = (cur + 1) % static_cast<int> (presets.size());
    applyV4ModuleMiniPreset (next);
}

void FirstAudioProcessorEditor::refreshV4ModulePresetPillCaption()
{
    bool hasActive = false;
    juce::String label = xlat ("PRESETS");
    if (v4SelectedIndex >= 0 && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
    {
        const auto entry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
        const auto it = v4LastMiniPresetIndex.find ({ entry.kind, entry.instance });
        if (it != v4LastMiniPresetIndex.end())
        {
            const auto presets = mibox::ui::getModuleMiniPresets (entry.kind);
            if (it->second >= 0 && it->second < static_cast<int> (presets.size()))
            {
                label = presets[static_cast<std::size_t> (it->second)].name;
                hasActive = true;
            }
        }
    }
    v4ModulePresetButton.setButtonText (label);
    v4ModulePresetButton.getProperties().set ("mibox_mini_active", hasActive);
    v4ModulePresetButton.getProperties().set ("mibox_mini_open", v4ModulePresetPopoverOpen);
    v4ModulePresetButton.repaint();
}

void FirstAudioProcessorEditor::positionV4ModulePresetPopover()
{
    if (v4ModulePresetPopover == nullptr || ! v4ModulePresetButton.isVisible())
        return;
    const auto safeOuter = (! v4Bounds.outer.empty())
                               ? toJuceRect (v4Bounds.outer)
                               : getLocalBounds().reduced (6);
    const int popW = juce::jmin (mibox::ui::ModuleMiniPresetPopover::preferredWidth,
                                 juce::jmax (220, safeOuter.getWidth() - 12));
    const int maxPopH = juce::jmax (160, safeOuter.getHeight() - 12);
    const int popH = juce::jmin (maxPopH, v4ModulePresetPopover->computePreferredHeight());
    v4ModulePresetPopover->setSize (popW, popH);
    const int anchorCenterX = v4ModulePresetButton.getBounds().getCentreX();
    const int popX = juce::jlimit (safeOuter.getX() + 4,
                                   juce::jmax (safeOuter.getX() + 4, safeOuter.getRight() - popW - 4),
                                   anchorCenterX - popW + 46);
    const int popY = juce::jlimit (safeOuter.getY() + 4,
                                   juce::jmax (safeOuter.getY() + 4, safeOuter.getBottom() - popH - 4),
                                   v4ModulePresetButton.getBottom() + 4);
    v4ModulePresetPopover->setBounds (popX, popY, popW, popH);
    v4ModulePresetPopover->setAnchorX (static_cast<float> (anchorCenterX - popX));
}

void FirstAudioProcessorEditor::closeV4ModulePresetPopover()
{
    if (! v4ModulePresetPopoverOpen && (v4ModulePresetPopover == nullptr || ! v4ModulePresetPopover->isVisible()))
        return;
    v4ModulePresetPopoverOpen = false;
    if (v4ModulePresetPopover != nullptr)
        v4ModulePresetPopover->setVisible (false);
    refreshV4ModulePresetPillCaption();
}

void FirstAudioProcessorEditor::openV4ModulePresetMenu()
{
    if (v4SelectedIndex < 0 || v4SelectedIndex >= static_cast<int> (v4RackEntries.size()))
        return;
    if (v4ModulePresetPopoverOpen)
    {
        closeV4ModulePresetPopover();
        return;
    }

    const auto& item = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)];
    const auto entry = item.entry;
    const auto presets = mibox::ui::getModuleMiniPresets (entry.kind);
    if (presets.empty() || v4ModulePresetPopover == nullptr)
        return;

    const auto it = v4LastMiniPresetIndex.find ({ entry.kind, entry.instance });
    const int activeIdx = (it != v4LastMiniPresetIndex.end()) ? it->second : -1;

    const auto& pal = j37panel::paletteFor (darkTheme);
    const auto popSurface = darkTheme ? pal.panel.brighter (0.06f) : pal.panel.brighter (0.03f);
    const auto popBorder = darkTheme ? juce::Colours::white.withAlpha (0.16f) : pal.border.withAlpha (0.60f);
    v4ModulePresetPopover->setPalette (popSurface, popBorder, pal.text, pal.secondary, pal.accent, darkTheme);

    const auto modAccent = mibox::isInsertKind (entry.kind)
                               ? insertJewelAccent (darkTheme)
                               : (entry.kind == mibox::ModuleKind::tape
                                      ? pal.accent
                                      : studioJewelAccent (
                                            j37panel::containerSpecs[static_cast<std::size_t> (entry.kind)].accent,
                                            darkTheme));
    v4ModulePresetPopover->setModuleAccent (modAccent);

    juce::String modTitle;
    if (mibox::isInsertKind (entry.kind))
        modTitle = juce::String (mibox::moduleKindName (entry.kind))
                       .fromFirstOccurrenceOf ("ins_", false, true).toUpperCase()
                   + " " + juce::String (entry.instance);
    else
        modTitle = xlat (j37panel::containerSpecs[static_cast<std::size_t> (entry.kind)].name);

    v4ModulePresetPopover->setLabels (xlat ("RESET TO DEFAULT"),
                                      xlat ("Click to audition"),
                                      xlat ("ALL"));
    v4ModulePresetPopover->setContent (modTitle, presets, activeIdx);

    closeDicePopover();
    v4ModulePresetPopoverOpen = true;
    positionV4ModulePresetPopover();
    v4ModulePresetPopover->setVisible (true);
    v4ModulePresetPopover->toFront (true);
    v4ModulePresetPopover->grabKeyboardFocus();
    refreshV4ModulePresetPillCaption();
}

void FirstAudioProcessorEditor::addV4Insert (mibox::ModuleKind kind)
{
    auto st = audioProcessor.getChainState();
    int nextInst = 1;
    const auto used = [&] (int inst)
    {
        auto hasIn = [&] (const std::vector<mibox::ChainEntry>& v)
        {
            for (const auto& e : v)
                if (e.kind == kind && e.instance == inst)
                    return true;
            return false;
        };
        return hasIn (st.pre) || hasIn (st.mid) || hasIn (st.post);
    };
    while (nextInst <= mibox::maxLaunchInsertInstances && used (nextInst))
        ++nextInst;

    if (nextInst > mibox::maxLaunchInsertInstances)
        return;

    if (v4PickerTargetZone == mibox::InsertZone::pre)
        st.pre.push_back ({ kind, nextInst, false });
    else if (v4PickerTargetZone == mibox::InsertZone::mid)
        st.mid.push_back ({ kind, nextInst, false });
    else
        st.post.push_back ({ kind, nextInst, false });

    v4PickerOpen = false;
    audioProcessor.applyChainStateWithUndo (
        st, "Add " + juce::String (mibox::moduleKindName (kind)));
    syncV4RackFromProcessor();

    int insertedIdx = static_cast<int> (v4RackEntries.size()) - 1;
    for (int i = 0; i < static_cast<int> (v4RackEntries.size()); ++i)
    {
        const auto& e = v4RackEntries[static_cast<std::size_t> (i)].entry;
        if (e.kind == kind && e.instance == nextInst)
        {
            insertedIdx = i;
            break;
        }
    }
    selectV4RackEntry (insertedIdx, true);
}

void FirstAudioProcessorEditor::removeV4ModuleAt (int index)
{
    if (index < 0 || index >= static_cast<int> (v4RackEntries.size()))
        return;

    const auto target = v4RackEntries[static_cast<std::size_t> (index)].entry;
    auto st = audioProcessor.getChainState();

    if (mibox::isInsertKind (target.kind))
    {
        auto eraseFrom = [&] (std::vector<mibox::ChainEntry>& v)
        {
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const mibox::ChainEntry& e) {
                         return e.kind == target.kind && e.instance == target.instance;
                     }),
                     v.end());
        };
        eraseFrom (st.pre);
        eraseFrom (st.mid);
        eraseFrom (st.post);
        audioProcessor.applyChainStateWithUndo (st, "Remove Insert");
    }
    else
    {
        if (! st.isCoreRemoved (target.kind))
            st.removedCore.push_back (target.kind);
        audioProcessor.applyChainStateWithUndo (
            st, "Remove " + juce::String (mibox::moduleKindName (target.kind)).toUpperCase());
    }

    syncV4RackFromProcessor();
    {
        TapeScene::TapeHardwareState hw;
        hw.themeChoice = themeChoice;
        hw.tapeType = juce::jlimit (0, 11, static_cast<int> (std::lround (v4ReadApvtsDenorm ("tape_type", 0.0f))));
        hw.speedIndex = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("speed", 1.0f))));
        hw.tracksIndex = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("tracks", 0.0f))));
        hw.drive = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("drive", 0.30f));
        hw.bias = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("bias", 0.42f));
        hw.flux = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("flux", 0.50f));
        hw.wear = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("wear", 0.0f));
        hw.mechanics = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("mechanics", 0.0f));
        hw.mixPct = juce::jlimit (0.0f, 100.0f, v4ReadApvtsDenorm ("core_tape_mix", 100.0f));
        hw.transportMode = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("transport", 1.0f))));
        hw.spindown = v4ReadApvtsDenorm ("spindown", 0.0f) >= 0.5f;
        hw.bypassed = st.isCoreBypassed (mibox::ModuleKind::tape);
        tapeScene.setTapeHardwareState (hw);
    }
    refreshV4ModuleVisualStage();
    if (v4RackEntries.empty())
        v4PortraitDetailOpen = false;
    resized();
    repaint();
}

void FirstAudioProcessorEditor::restoreV4CoreModule (mibox::ModuleKind kind)
{
    if (! mibox::isCoreKind (kind))
        return;

    auto st = audioProcessor.getChainState();
    st.removedCore.erase (
        std::remove (st.removedCore.begin(), st.removedCore.end(), kind),
        st.removedCore.end());
    st.bypassedCore.erase (
        std::remove (st.bypassedCore.begin(), st.bypassedCore.end(), kind),
        st.bypassedCore.end());

    v4PickerOpen = false;
    audioProcessor.applyChainStateWithUndo (
        st, "Restore " + juce::String (mibox::moduleKindName (kind)).toUpperCase());
    syncV4RackFromProcessor();

    for (int i = 0; i < static_cast<int> (v4RackEntries.size()); ++i)
    {
        if (v4RackEntries[static_cast<std::size_t> (i)].entry.kind == kind)
        {
            selectV4RackEntry (i, true);
            return;
        }
    }
    resized();
    repaint();
}

void FirstAudioProcessorEditor::removeV4SelectedInsert()
{
    removeV4ModuleAt (v4SelectedIndex);
}

void FirstAudioProcessorEditor::moveV4Selected (int delta)
{
    if (v4SelectedIndex < 0 || v4SelectedIndex >= static_cast<int> (v4RackEntries.size()))
        return;

    const auto item = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)];
    auto st = audioProcessor.getChainState();

    if (mibox::isInsertKind (item.entry.kind))
    {
        const int curZ = static_cast<int> (item.zone);
        const int nextZ = juce::jlimit (0, 2, curZ + delta);
        if (nextZ == curZ)
            return;

        auto eraseFrom = [&] (std::vector<mibox::ChainEntry>& v)
        {
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const mibox::ChainEntry& e) {
                         return e.kind == item.entry.kind && e.instance == item.entry.instance;
                     }),
                     v.end());
        };
        eraseFrom (st.pre);
        eraseFrom (st.mid);
        eraseFrom (st.post);

        if (nextZ == 0) st.pre.push_back (item.entry);
        else if (nextZ == 1) st.mid.push_back (item.entry);
        else st.post.push_back (item.entry);

        audioProcessor.applyChainStateWithUndo (st, "Move Insert Zone");
        syncV4RackFromProcessor();
        for (int i = 0; i < static_cast<int> (v4RackEntries.size()); ++i)
        {
            const auto& e = v4RackEntries[static_cast<std::size_t> (i)].entry;
            if (e.kind == item.entry.kind && e.instance == item.entry.instance)
            {
                v4SelectedIndex = i;
                if (v4RackStrip != nullptr)
                    v4RackStrip->setSelectedIndex (i);
                break;
            }
        }
    }
    else
    {
        if (! mibox::isValidCoreOrder (st.order))
        {
            st.order.clear();
            for (std::size_t c = 0; c < mibox::coreKindCount; ++c)
                st.order.push_back ({ static_cast<mibox::ModuleKind> (c), 0, false });
        }

        int pos = -1;
        for (std::size_t i = 0; i < st.order.size(); ++i)
            if (st.order[i].kind == item.entry.kind)
                pos = static_cast<int> (i);

        if (pos < 0)
            return;

        // Skip removed core slots so < / > always swaps with the visible neighbor.
        int nextPos = -1;
        for (int j = pos + delta; j >= 0 && j < static_cast<int> (st.order.size()); j += delta)
        {
            if (! st.isCoreRemoved (st.order[static_cast<std::size_t> (j)].kind))
            {
                nextPos = j;
                break;
            }
        }
        if (nextPos < 0 || nextPos == pos)
            return;

        std::swap (st.order[static_cast<std::size_t> (pos)],
                   st.order[static_cast<std::size_t> (nextPos)]);
        audioProcessor.applyChainStateWithUndo (st, "Reorder Core Block");
        syncV4RackFromProcessor();
        for (int i = 0; i < static_cast<int> (v4RackEntries.size()); ++i)
        {
            const auto& e = v4RackEntries[static_cast<std::size_t> (i)].entry;
            if (e.kind == item.entry.kind && e.instance == item.entry.instance)
            {
                v4SelectedIndex = i;
                if (v4RackStrip != nullptr)
                    v4RackStrip->setSelectedIndex (i);
                break;
            }
        }
    }

    resized();
    repaint();
}

void FirstAudioProcessorEditor::reorderV4Card (int fromIdx, int toIdx)
{
    if (fromIdx < 0 || toIdx < 0 || fromIdx == toIdx
        || fromIdx >= static_cast<int> (v4RackEntries.size())
        || toIdx >= static_cast<int> (v4RackEntries.size()))
        return;

    const auto src = v4RackEntries[static_cast<std::size_t> (fromIdx)];
    const auto dst = v4RackEntries[static_cast<std::size_t> (toIdx)];
    auto st = audioProcessor.getChainState();

    if (mibox::isInsertKind (src.entry.kind))
    {
        auto eraseFrom = [&] (std::vector<mibox::ChainEntry>& v)
        {
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const mibox::ChainEntry& e) {
                         return e.kind == src.entry.kind && e.instance == src.entry.instance;
                     }),
                     v.end());
        };
        eraseFrom (st.pre);
        eraseFrom (st.mid);
        eraseFrom (st.post);

        // Determine target zone from drop destination
        mibox::InsertZone targetZone = dst.zone;
        if (! mibox::isInsertKind (dst.entry.kind))
            targetZone = (toIdx < fromIdx) ? mibox::InsertZone::pre : mibox::InsertZone::mid;

        auto& destVec = (targetZone == mibox::InsertZone::pre)
                            ? st.pre
                            : (targetZone == mibox::InsertZone::mid ? st.mid : st.post);

        if (mibox::isInsertKind (dst.entry.kind) && dst.zone == targetZone)
        {
            auto it = std::find_if (destVec.begin(), destVec.end(), [&] (const mibox::ChainEntry& e) {
                return e.kind == dst.entry.kind && e.instance == dst.entry.instance;
            });
            if (it != destVec.end())
                destVec.insert (toIdx > fromIdx ? std::next (it) : it, src.entry);
            else
                destVec.push_back (src.entry);
        }
        else
        {
            destVec.push_back (src.entry);
        }

        audioProcessor.applyChainStateWithUndo (st, "Reorder Insert");
        syncV4RackFromProcessor();
        for (int i = 0; i < static_cast<int> (v4RackEntries.size()); ++i)
        {
            const auto& e = v4RackEntries[static_cast<std::size_t> (i)].entry;
            if (e.kind == src.entry.kind && e.instance == src.entry.instance)
            {
                v4SelectedIndex = i;
                break;
            }
        }
    }
    else if (! mibox::isInsertKind (dst.entry.kind))
    {
        // P11 Free-Chain Core Reorder via drag-and-drop
        if (! mibox::isValidCoreOrder (st.order))
        {
            st.order.clear();
            for (std::size_t c = 0; c < mibox::coreKindCount; ++c)
                st.order.push_back ({ static_cast<mibox::ModuleKind> (c), 0, false });
        }

        int srcPos = -1;
        int dstPos = -1;
        for (std::size_t i = 0; i < st.order.size(); ++i)
        {
            if (st.order[i].kind == src.entry.kind) srcPos = static_cast<int> (i);
            if (st.order[i].kind == dst.entry.kind) dstPos = static_cast<int> (i);
        }
        if (srcPos >= 0 && dstPos >= 0 && srcPos != dstPos)
        {
            const auto moved = st.order[static_cast<std::size_t> (srcPos)];
            st.order.erase (st.order.begin() + srcPos);
            st.order.insert (st.order.begin() + dstPos, moved);
            audioProcessor.applyChainStateWithUndo (st, "Reorder Core Block");
            syncV4RackFromProcessor();
            v4SelectedIndex = toIdx;
        }
    }

    if (v4RackStrip != nullptr)
        v4RackStrip->setSelectedIndex (v4SelectedIndex);
    updateV4SelectionWidgets();
    resized();
    repaint();
}

void FirstAudioProcessorEditor::resetV4CoreOrder()
{
    const auto prev = audioProcessor.getChainState();
    auto st = mibox::makeDefaultChainState();
    st.pre = prev.pre;
    st.mid = prev.mid;
    st.post = prev.post;
    audioProcessor.applyChainStateWithUndo (st, "Reset Chain Order");
    syncV4RackFromProcessor();
    {
        TapeScene::TapeHardwareState hw;
        hw.themeChoice = themeChoice;
        hw.tapeType = juce::jlimit (0, 11, static_cast<int> (std::lround (v4ReadApvtsDenorm ("tape_type", 0.0f))));
        hw.speedIndex = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("speed", 1.0f))));
        hw.tracksIndex = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("tracks", 0.0f))));
        hw.drive = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("drive", 0.30f));
        hw.bias = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("bias", 0.42f));
        hw.flux = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("flux", 0.50f));
        hw.wear = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("wear", 0.0f));
        hw.mechanics = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("mechanics", 0.0f));
        hw.mixPct = juce::jlimit (0.0f, 100.0f, v4ReadApvtsDenorm ("core_tape_mix", 100.0f));
        hw.transportMode = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("transport", 1.0f))));
        hw.spindown = v4ReadApvtsDenorm ("spindown", 0.0f) >= 0.5f;
        hw.bypassed = st.isCoreBypassed (mibox::ModuleKind::tape);
        tapeScene.setTapeHardwareState (hw);
    }
    refreshV4ModuleVisualStage();
    if (v4RackEntries.empty())
        v4PortraitDetailOpen = false;
    resized();
    repaint();
}

void FirstAudioProcessorEditor::resetV4SelectedModule()
{
    if (v4SelectedIndex < 0 || v4SelectedIndex >= static_cast<int> (v4RackEntries.size()))
        return;

    const auto entry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
    audioProcessor.beginUndoableEdit ("Reset Module");
    resetV4SelectedModuleInternal (false);
    audioProcessor.commitUndoableEdit();
    v4LastMiniPresetIndex.erase ({ entry.kind, entry.instance });
    refreshV4ModulePresetPillCaption();
    if (v4ModulePresetPopover != nullptr && v4ModulePresetPopoverOpen)
        v4ModulePresetPopover->setActiveIndex (-1);

    syncV4RackFromProcessor();
    refreshV4ModuleVisualStage();
    resized();
    repaint();
}

void FirstAudioProcessorEditor::resetV4SelectedModuleInternal (bool preserveHeaderParams)
{
    if (v4SelectedIndex < 0 || v4SelectedIndex >= static_cast<int> (v4RackEntries.size()))
        return;

    const auto resetParam = [this] (const juce::String& id)
    {
        if (auto* param = audioProcessor.parameters.getParameter (id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->getDefaultValue());
            param->endChangeGesture();
        }
    };

    if (! preserveHeaderParams)
    {
        resetParam (v4SelectedMixParamId());
        resetParam (v4SelectedAutoGainParamId());
        resetParam (v4SelectedStLinkParamId());
    }

    if (v4SelectedIsEq())
    {
        const auto& selEntry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
        const juce::String pfx = "ins_eq" + juce::String (selEntry.instance) + "_";
        resetParam (pfx + "out_gain");
        for (int b = 1; b <= static_cast<int> (mibox::maxEqBands); ++b)
        {
            const juce::String bp = pfx + "b" + juce::String (b) + "_";
            resetParam (bp + "freq");
            resetParam (bp + "gain");
            resetParam (bp + "q");
            resetParam (bp + "type");
            resetParam (bp + "dyn_range");
            resetParam (bp + "dyn_thresh");
        }
        if (! preserveHeaderParams)
            loadV4EqFromApvts (selEntry.instance);
    }
    else if (v4SelectedIsInsert())
    {
        for (const auto& id : v4ActiveInsertParamIds)
            resetParam (id);
        for (int c = 0; c < v4ActiveInsertChoiceCount && c < static_cast<int> (v4InsertChoiceParamIds.size()); ++c)
            if (v4InsertChoiceParamIds[static_cast<std::size_t> (c)].isNotEmpty())
                resetParam (v4InsertChoiceParamIds[static_cast<std::size_t> (c)]);
        const auto& selEntry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
        if (selEntry.kind == mibox::ModuleKind::insertComp)
        {
            const juce::String p = "ins_comp" + juce::String (selEntry.instance) + "_";
            static constexpr const char* compSuffixes[] {
                "thresh", "ratio", "attack", "release", "makeup", "upward", "mode",
                "knee", "sc_hpf", "lookahead", "input", "peak_red", "emphasis",
                "opto_limit", "fet_ratio", "tube_tc", "bus_ratio", "bus_attack",
                "bus_release", "auto_rel", "mb_range", "ott_time",
                "ott_down", "ott_low", "ott_mid", "ott_high"
            };
            for (const char* sfx : compSuffixes)
                resetParam (p + sfx);
            for (std::size_t m = 0; m < v4CompModeButtons.size(); ++m)
                v4CompModeButtons[m].setToggleState (m == 0, juce::dontSendNotification);
        }
        if (v4InsertToggleParamId.isNotEmpty())
            resetParam (v4InsertToggleParamId);
        updateV4SelectionWidgets();
    }
    else
    {
        const auto kind = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind;
        const auto kindIdx = static_cast<std::size_t> (kind);
        if (kindIdx < j37panel::numContainers)
        {
            const auto& spec = j37panel::containerSpecs[kindIdx];
            for (std::size_t i = 0; i < spec.count; ++i)
            {
                const auto ctrlIdx = spec.controls[i];
                if (ctrlIdx < controlCount)
                    resetParam (j37panel::controlSpecs[ctrlIdx].id);
            }
            if (kind == mibox::ModuleKind::tape)
            {
                for (const char* id : { "tape_type", "speed", "tracks" })
                    resetParam (id);
            }
            else if (kind == mibox::ModuleKind::delay)
            {
                for (const char* id : { "delay_type", "delay_sync" })
                    resetParam (id);
            }
            else if (kind == mibox::ModuleKind::antiResonant)
            {
                resetParam ("anti_res_mode");
                resetParam ("anti_res_delta");
            }
            else if (kind == mibox::ModuleKind::gate)
            {
                resetParam ("gate_mode");
                resetParam ("gate_flip");
            }
            else if (kind == mibox::ModuleKind::utility)
            {
                for (const char* id : { "util_invert_l", "util_invert_r", "util_mono",
                                        "util_swap_lr", "util_ms_mode", "util_dc_block" })
                    resetParam (id);
            }
            else if (kind == mibox::ModuleKind::stereoControl)
            {
                resetParam ("stereo_multiband");
            }
            else if (kind == mibox::ModuleKind::exciter)
            {
                resetParam ("exciter_os");
            }
            else if (kind == mibox::ModuleKind::unmask)
            {
                resetParam ("unmask_sc_source");
                resetParam ("unmask_delta");
            }
            else if (kind == mibox::ModuleKind::fxSpectral)
            {
                resetParam ("spectral_freeze");
            }
            else if (kind == mibox::ModuleKind::vocalVoices)
            {
                resetParam ("voices_doubler_voices");
                resetParam ("voices_harm_mode");
            }
            else if (kind == mibox::ModuleKind::masterAutoEq)
            {
                resetParam ("autoeq_target");
                resetParam ("autoeq_learn");
            }
            else if (kind == mibox::ModuleKind::vinyl)
            {
                for (const char* id : { "vinyl_type", "vinyl_speed", "vinyl_generation",
                                        "vinyl_turntable", "vinyl_cartridge" })
                    resetParam (id);
            }
            else if (kind == mibox::ModuleKind::diBox)
            {
                resetParam ("di_pad");
            }
            else if (kind == mibox::ModuleKind::satValve)       { resetParam ("valve_type"); }
            else if (kind == mibox::ModuleKind::satPentode)     { resetParam ("pentode_type"); }
            else if (kind == mibox::ModuleKind::satTriode)      { resetParam ("triode_type"); }
            else if (kind == mibox::ModuleKind::satTransistor)  { resetParam ("transistor_type"); }
            else if (kind == mibox::ModuleKind::satTransformer) { resetParam ("transformer_type"); }
            else if (kind == mibox::ModuleKind::satDigital)     { resetParam ("digital_type"); }
            else if (kind == mibox::ModuleKind::autotune)
            {
                for (const char* id : { "autotune_amount", "autotune_speed", "autotune_range",
                                        "autotune_octave", "autotune_tolerance", "autotune_gate",
                                        "tuning_tonic", "tuning_mode" })
                    resetParam (id);
            }
            else if (kind == mibox::ModuleKind::rider)
            {
                resetParam ("rider_auto");
                resetParam ("rider_mode");
            }
            else if (kind == mibox::ModuleKind::cleanup)
            {
                for (const char* id : { "fx_de_esser", "fx_de_harsh",
                                        "fx_de_box", "fx_mouth_declick", "fx_anti_spike",
                                        "dehum_adaptive", "dehum_delta",
                                        "denoise_learn", "denoise_adaptive", "denoise_delta" })
                    resetParam (id);
            }
            else if (kind == mibox::ModuleKind::limiter)
            {
                resetParam ("limiter_mode");
            }
            else if (kind == mibox::ModuleKind::clipper)
            {
                resetParam ("clipper_soft_mode");
                resetParam ("clipper_curve");
            }
        }
    }
}

void FirstAudioProcessorEditor::toggleV4Drawer (int drawerKind)
{
    closeV4ModulePresetPopover();
    closeDicePopover();
    const int prevDrawer = v4ActiveDrawer;
    if (drawerKind == 0 || v4ActiveDrawer == drawerKind)
        v4ActiveDrawer = 0;
    else
        v4ActiveDrawer = drawerKind;

    if (prevDrawer == 0 && v4ActiveDrawer != 0)
    {
        v4DrawerFocusReturn = (v4ActiveDrawer == 1)
                                  ? static_cast<juce::Component*> (&v4EngineButton)
                                  : (v4ActiveDrawer == 2
                                         ? static_cast<juce::Component*> (&v4SettingsButton)
                                         : (v4ActiveDrawer == 4
                                                ? static_cast<juce::Component*> (&v4AssistButton)
                                                : static_cast<juce::Component*> (&v4IoSheetButton)));
    }

    v4EngineButton.setToggleState (v4ActiveDrawer == 1, juce::dontSendNotification);
    v4SettingsButton.setToggleState (v4ActiveDrawer == 2, juce::dontSendNotification);
    v4IoSheetButton.setToggleState (v4ActiveDrawer == 3, juce::dontSendNotification);
    v4AssistButton.setToggleState (v4ActiveDrawer == 4, juce::dontSendNotification);
    resized();
    repaint();

    if (v4ActiveDrawer != 0)
    {
        v4DrawerCloseButton.grabKeyboardFocus();
    }
    else if (prevDrawer != 0 && v4DrawerFocusReturn != nullptr)
    {
        v4DrawerFocusReturn->grabKeyboardFocus();
        v4DrawerFocusReturn = nullptr;
    }
}

void FirstAudioProcessorEditor::loadV4EqFromApvts (int instance)
{
    if (v4EqView == nullptr)
        return;

    auto p = mibox::ParametricEqParams::makeDefault();
    const auto prefix = "ins_eq" + juce::String (instance) + "_";
    p.outGainDb = v4ReadApvtsDenorm (prefix + "out_gain", 0.0f);
    int highestActive = static_cast<int> (mibox::minEqBands);

    for (std::size_t b = 0; b < mibox::maxEqBands; ++b)
    {
        const auto bp = prefix + "b" + juce::String (static_cast<int> (b + 1)) + "_";
        p.bands[b].freqHz = v4ReadApvtsDenorm (bp + "freq", 1000.0f);
        p.bands[b].gainDb = v4ReadApvtsDenorm (bp + "gain", 0.0f);
        p.bands[b].q = v4ReadApvtsDenorm (bp + "q", 0.707f);
        p.bands[b].type = static_cast<mibox::EqBandType> (juce::jlimit (
            0, 5, static_cast<int> (std::lround (v4ReadApvtsDenorm (bp + "type", 0.0f)))));
        p.bands[b].dynRangeDb = v4ReadApvtsDenorm (bp + "dyn_range", 0.0f);
        p.bands[b].dynThresholdDb = v4ReadApvtsDenorm (bp + "dyn_thresh", -18.0f);
        if (b >= mibox::minEqBands
            && (std::abs (p.bands[b].gainDb) > 0.05f
                || std::abs (p.bands[b].dynRangeDb) > 0.05f
                || p.bands[b].type != mibox::EqBandType::bell))
        {
            highestActive = static_cast<int> (b + 1);
        }
    }
    p.activeBands = highestActive;
    v4EqView->setParams (p);
    syncV4EqDockedControls();
}

void FirstAudioProcessorEditor::pushV4EqToApvts (const mibox::ParametricEqParams& next)
{
    if (! v4SelectedIsEq())
        return;

    const int instance = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance;
    const auto prefix = "ins_eq" + juce::String (instance) + "_";
    v4SetApvtsDenorm (prefix + "out_gain", next.outGainDb);
    for (std::size_t b = 0; b < mibox::maxEqBands; ++b)
    {
        const auto bp = prefix + "b" + juce::String (static_cast<int> (b + 1)) + "_";
        const bool active = static_cast<int> (b) < next.activeBands;
        v4SetApvtsDenorm (bp + "freq", next.bands[b].freqHz);
        v4SetApvtsDenorm (bp + "gain", active ? next.bands[b].gainDb : 0.0f);
        v4SetApvtsDenorm (bp + "q", next.bands[b].q);
        v4SetApvtsDenorm (bp + "type", active ? static_cast<float> (next.bands[b].type) : 0.0f);
        v4SetApvtsDenorm (bp + "dyn_range", active ? next.bands[b].dynRangeDb : 0.0f);
        v4SetApvtsDenorm (bp + "dyn_thresh", next.bands[b].dynThresholdDb);
    }
}

void FirstAudioProcessorEditor::syncV4EqDockedControls()
{
    if (v4EqView == nullptr)
        return;

    const auto& p = v4EqView->getParams();
    const int idx = juce::jlimit (0, juce::jmax (0, p.activeBands - 1), v4EqView->getSelectedBand());
    const auto& b = p.bands[static_cast<std::size_t> (idx)];

    v4UpdatingDockedEq = true;
    v4EqTypeBox.setSelectedId (static_cast<int> (b.type) + 1, juce::dontSendNotification);
    v4EqFreqSlider.setValue (b.freqHz, juce::dontSendNotification);
    v4EqGainSlider.setValue (b.gainDb, juce::dontSendNotification);
    v4EqQSlider.setValue (b.q, juce::dontSendNotification);
    v4EqDynSlider.setValue (b.dynRangeDb, juce::dontSendNotification);
    v4EqThreshSlider.setValue (b.dynThresholdDb, juce::dontSendNotification);
    v4EqOutSlider.setValue (p.outGainDb, juce::dontSendNotification);
    const bool hasGain = (b.type == mibox::EqBandType::bell
                          || b.type == mibox::EqBandType::lowShelf
                          || b.type == mibox::EqBandType::highShelf);
    const bool dynActive = hasGain && std::abs (b.dynRangeDb) >= 0.05f;
    v4EqGainSlider.setEnabled (hasGain);
    v4EqGainSlider.setAlpha (hasGain ? 1.0f : 0.42f);
    v4EqControlLabels[1].setAlpha (hasGain ? 1.0f : 0.42f);
    v4EqDynSlider.setEnabled (hasGain);
    v4EqDynSlider.setAlpha (hasGain ? 1.0f : 0.42f);
    v4EqControlLabels[3].setAlpha (hasGain ? 1.0f : 0.42f);
    v4EqThreshSlider.setEnabled (hasGain);
    v4EqThreshSlider.setAlpha (dynActive ? 1.0f : (hasGain ? 0.58f : 0.42f));
    v4EqControlLabels[4].setAlpha (dynActive ? 1.0f : (hasGain ? 0.58f : 0.42f));
    v4EqRemoveBandButton.setEnabled (idx >= static_cast<int> (mibox::minEqBands));
    v4EqAddBandButton.setEnabled (p.activeBands < static_cast<int> (mibox::maxEqBands));
    v4EqDynToggleButton.setEnabled (hasGain);
    v4EqDynToggleButton.setToggleState (dynActive, juce::dontSendNotification);
    v4UpdatingDockedEq = false;
    if (v4Bounds.showModuleCanvas && ! v4Bounds.canvasBody.empty())
        repaint (toJuceRect (v4Bounds.canvasBody).removeFromBottom (64));
}

void FirstAudioProcessorEditor::applyV4EqDockedControls()
{
    if (v4UpdatingDockedEq || ! v4SelectedIsEq() || v4EqView == nullptr)
        return;

    auto p = v4EqView->getParams();
    const int idx = juce::jlimit (0, juce::jmax (0, p.activeBands - 1), v4EqView->getSelectedBand());
    auto& b = p.bands[static_cast<std::size_t> (idx)];
    b.type = static_cast<mibox::EqBandType> (juce::jlimit (0, 5, v4EqTypeBox.getSelectedId() - 1));
    b.freqHz = static_cast<float> (v4EqFreqSlider.getValue());
    b.gainDb = static_cast<float> (v4EqGainSlider.getValue());
    b.q = static_cast<float> (v4EqQSlider.getValue());
    b.dynRangeDb = static_cast<float> (v4EqDynSlider.getValue());
    b.dynThresholdDb = static_cast<float> (v4EqThreshSlider.getValue());
    p.outGainDb = static_cast<float> (v4EqOutSlider.getValue());
    const bool hasGain = (b.type == mibox::EqBandType::bell
                          || b.type == mibox::EqBandType::lowShelf
                          || b.type == mibox::EqBandType::highShelf);
    const bool dynActive = hasGain && std::abs (b.dynRangeDb) >= 0.05f;
    v4EqGainSlider.setEnabled (hasGain);
    v4EqGainSlider.setAlpha (hasGain ? 1.0f : 0.42f);
    v4EqControlLabels[1].setAlpha (hasGain ? 1.0f : 0.42f);
    v4EqDynSlider.setEnabled (hasGain);
    v4EqDynSlider.setAlpha (hasGain ? 1.0f : 0.42f);
    v4EqControlLabels[3].setAlpha (hasGain ? 1.0f : 0.42f);
    v4EqThreshSlider.setEnabled (hasGain);
    v4EqThreshSlider.setAlpha (dynActive ? 1.0f : (hasGain ? 0.58f : 0.42f));
    v4EqControlLabels[4].setAlpha (dynActive ? 1.0f : (hasGain ? 0.58f : 0.42f));
    v4EqView->setParams (p);
    pushV4EqToApvts (p);
}

void FirstAudioProcessorEditor::configureV4InsertSliders (mibox::ModuleKind kind, int instance)
{
    v4ActiveInsertParamIds.clear();
    v4ActiveInsertChoiceCount = 0;
    for (auto& cid : v4InsertChoiceParamIds)
        cid.clear();
    v4InsertToggleParamId.clear();

    enum class FieldFmt : int
    {
        plain = 0,
        percent01,
        scHpf,
        lookahead,
        fetAttack,
        fetRelease,
        percentDirect
    };
    struct FieldSpec
    {
        const char* label;
        juce::String id;
        double minV;
        double maxV;
        double step;
        const char* suffix;
        int decimals;
        double skewMid;
        FieldFmt fmt;
    };
    auto setChoice = [&] (int slot, const char* label, const juce::String& paramId,
                          const juce::StringArray& items, int fallbackIdx)
    {
        const auto idx = static_cast<std::size_t> (slot);
        if (idx >= v4InsertChoiceBoxes.size())
            return;
        v4InsertChoiceLabels[idx].setText (xlat (label), juce::dontSendNotification);
        v4InsertChoiceParamIds[idx] = paramId;
        v4InsertChoiceBoxes[idx].clear (juce::dontSendNotification);
        v4InsertChoiceBoxes[idx].addItemList (items, 1);
        const int maxIdx = juce::jmax (0, items.size() - 1);
        const int selIdx = juce::jlimit (
            0, maxIdx,
            static_cast<int> (std::lround (v4ReadApvtsDenorm (paramId, static_cast<float> (fallbackIdx)))));
        v4InsertChoiceBoxes[idx].setSelectedId (selIdx + 1, juce::dontSendNotification);
        v4ActiveInsertChoiceCount = juce::jmax (v4ActiveInsertChoiceCount, slot + 1);
    };

    std::vector<FieldSpec> fields;
    const auto inst = juce::String (instance);

    if (kind == mibox::ModuleKind::insertComp)
    {
        const auto p = "ins_comp" + inst + "_";
        const int activeMode = juce::jlimit (
            0, 7, static_cast<int> (std::lround (v4ReadApvtsDenorm (p + "mode", 0.0f))));
        v4LastCompModeShown = activeMode;
        for (std::size_t m = 0; m < v4CompModeButtons.size(); ++m)
            v4CompModeButtons[m].setToggleState (static_cast<int> (m) == activeMode,
                                                 juce::dontSendNotification);

        switch (activeMode)
        {
            case 0: // VCA (dbx 160 / API 2500)
                fields = {
                    { "THRESH",  p + "thresh",  -60.0, 0.0,    0.1, " dB", 1, 0.0,   FieldFmt::plain },
                    { "RATIO",   p + "ratio",   1.0,   20.0,   0.1, ":1",  1, 4.0,   FieldFmt::plain },
                    { "ATTACK",  p + "attack",  0.1,   100.0,  0.1, " ms", 1, 10.0,  FieldFmt::plain },
                    { "RELEASE", p + "release", 10.0,  1000.0, 1.0, " ms", 0, 150.0, FieldFmt::plain },
                    { "KNEE",    p + "knee",    0.0,   24.0,   0.5, " dB", 1, 0.0,   FieldFmt::plain },
                    { "SC HPF",  p + "sc_hpf",  0.0,   400.0,  1.0, " Hz", 0, 0.0,   FieldFmt::scHpf },
                    { "MAKEUP",  p + "makeup",  -12.0, 24.0,   0.1, " dB", 1, 0.0,   FieldFmt::plain }
                };
                break;
            case 1: // FET (1176 LN)
                fields = {
                    { "INPUT",   p + "input",   -12.0, 24.0,   0.1, " dB", 1, 0.0, FieldFmt::plain },
                    { "OUTPUT",  p + "makeup",  -12.0, 24.0,   0.1, " dB", 1, 0.0, FieldFmt::plain },
                    { "ATTACK",  p + "attack",  0.1,   100.0,  0.1, "",    0, 0.0, FieldFmt::fetAttack },
                    { "RELEASE", p + "release", 10.0,  1000.0, 1.0, "",    0, 0.0, FieldFmt::fetRelease },
                    { "SC HPF",  p + "sc_hpf",  0.0,   400.0,  1.0, " Hz", 0, 0.0, FieldFmt::scHpf }
                };
                setChoice (0, "RATIO", p + "fet_ratio",
                           { "4:1", "8:1", "12:1", "20:1", "ALL" }, 0);
                break;
            case 2: // OPTO (LA-2A)
                fields = {
                    { "PEAK RED", p + "peak_red", 0.0,   100.0, 0.1, " %",  1, 0.0, FieldFmt::percentDirect },
                    { "GAIN",     p + "makeup",   -12.0, 24.0,  0.1, " dB", 1, 0.0, FieldFmt::plain },
                    { "EMPHASIS", p + "emphasis", 0.0,   100.0, 0.1, " %",  1, 0.0, FieldFmt::percentDirect },
                    { "SC HPF",   p + "sc_hpf",   0.0,   400.0, 1.0, " Hz", 0, 0.0, FieldFmt::scHpf }
                };
                v4InsertToggleParamId = p + "opto_limit";
                v4InsertToggleButton.setButtonText (xlat ("LIMIT"));
                v4InsertToggleButton.setToggleState (
                    v4ReadApvtsDenorm (v4InsertToggleParamId, 0.0f) >= 0.5f,
                    juce::dontSendNotification);
                break;
            case 3: // TUBE (Fairchild 670 / Vari-Mu)
                fields = {
                    { "INPUT",  p + "input",  -12.0, 24.0,  0.1, " dB", 1, 0.0, FieldFmt::plain },
                    { "THRESH", p + "thresh", -60.0, 0.0,   0.1, " dB", 1, 0.0, FieldFmt::plain },
                    { "SC HPF", p + "sc_hpf", 0.0,   400.0, 1.0, " Hz", 0, 0.0, FieldFmt::scHpf },
                    { "OUTPUT", p + "makeup", -12.0, 24.0,  0.1, " dB", 1, 0.0, FieldFmt::plain }
                };
                setChoice (0, "TIME CONST", p + "tube_tc",
                           { "1 (0.2ms/0.3s)", "2 (0.2ms/0.8s)", "3 (0.4ms/2.0s)",
                             "4 (0.8ms/5.0s)", "5 (Auto Fast)", "6 (Auto Slow)" }, 0);
                break;
            case 4: // BUS (SSL 4000 G-Bus)
                fields = {
                    { "THRESH", p + "thresh", -60.0, 0.0,   0.1, " dB", 1, 0.0, FieldFmt::plain },
                    { "SC HPF", p + "sc_hpf", 0.0,   400.0, 1.0, " Hz", 0, 0.0, FieldFmt::scHpf },
                    { "MAKEUP", p + "makeup", -12.0, 24.0,  0.1, " dB", 1, 0.0, FieldFmt::plain }
                };
                setChoice (0, "RATIO", p + "bus_ratio", { "2:1", "4:1", "10:1" }, 1);
                setChoice (1, "ATTACK", p + "bus_attack",
                           { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 4);
                setChoice (2, "RELEASE", p + "bus_release",
                           { "0.1 s", "0.3 s", "0.6 s", "1.2 s", "AUTO" }, 4);
                break;
            case 5: // CLEAN (Pro-C 2 Clean)
                fields = {
                    { "THRESH",    p + "thresh",    -60.0, 0.0,    0.1, " dB", 1, 0.0,   FieldFmt::plain },
                    { "RATIO",     p + "ratio",     1.0,   20.0,   0.1, ":1",  1, 4.0,   FieldFmt::plain },
                    { "ATTACK",    p + "attack",    0.1,   100.0,  0.1, " ms", 1, 10.0,  FieldFmt::plain },
                    { "RELEASE",   p + "release",   10.0,  1000.0, 1.0, " ms", 0, 150.0, FieldFmt::plain },
                    { "KNEE",      p + "knee",      0.0,   24.0,   0.5, " dB", 1, 0.0,   FieldFmt::plain },
                    { "LOOKAHEAD", p + "lookahead", 0.0,   5.0,    0.1, " ms", 1, 0.0,   FieldFmt::lookahead },
                    { "SC HPF",    p + "sc_hpf",    0.0,   400.0,  1.0, " Hz", 0, 0.0,   FieldFmt::scHpf },
                    { "MAKEUP",    p + "makeup",    -12.0, 24.0,   0.1, " dB", 1, 0.0,   FieldFmt::plain }
                };
                v4InsertToggleParamId = p + "auto_rel";
                v4InsertToggleButton.setButtonText (xlat ("AUTO REL"));
                v4InsertToggleButton.setToggleState (
                    v4ReadApvtsDenorm (v4InsertToggleParamId, 0.0f) >= 0.5f,
                    juce::dontSendNotification);
                break;
            case 6: // MB (Pro-MB 6-Band)
                fields = {
                    { "THRESH",    p + "thresh",   -60.0, 0.0,    0.1,   " dB", 1, 0.0,   FieldFmt::plain },
                    { "RATIO",     p + "ratio",    1.0,   20.0,   0.1,   ":1",  1, 4.0,   FieldFmt::plain },
                    { "ATTACK",    p + "attack",   0.1,   100.0,  0.1,   " ms", 1, 10.0,  FieldFmt::plain },
                    { "RELEASE",   p + "release",  10.0,  1000.0, 1.0,   " ms", 0, 150.0, FieldFmt::plain },
                    { "KNEE",      p + "knee",     0.0,   24.0,   0.5,   " dB", 1, 0.0,   FieldFmt::plain },
                    { "RANGE",     p + "mb_range", 0.0,   24.0,   0.1,   " dB", 1, 0.0,   FieldFmt::plain },
                    { "UPWARD",    p + "upward",   0.0,   1.0,    0.001, "",    0, 0.0,   FieldFmt::percent01 },
                    { "BAND GAIN", p + "makeup",   -18.0, 18.0,   0.1,   " dB", 1, 0.0,   FieldFmt::plain }
                };
                break;
            case 7: // OTT (Xfer OTT 3..6-Band: 5 streamlined macro knobs; band gains/thresholds live on stage)
            default:
                fields = {
                    { "IN GAIN",  p + "input",    -12.0, 24.0,  0.1,   " dB", 1, 0.0, FieldFmt::plain },
                    { "UPWD",     p + "upward",   0.0,   1.0,   0.001, "",    0, 0.0, FieldFmt::percent01 },
                    { "DNWD",     p + "ott_down", 0.0,   100.0, 0.1,   " %",  0, 0.0, FieldFmt::percentDirect },
                    { "TIME",     p + "ott_time", 25.0,  400.0, 1.0,   " %",  0, 0.0, FieldFmt::percentDirect },
                    { "OUT GAIN", p + "makeup",   -12.0, 24.0,  0.1,   " dB", 1, 0.0, FieldFmt::plain }
                };
                break;
        }
    }
    else if (kind == mibox::ModuleKind::insertFilter)
    {
        v4LastCompModeShown = -1;
        const auto p = "ins_filter" + inst + "_";
        fields = {
            { "CUTOFF",    p + "cutoff",    20.0, 20000.0, 1.0,  " Hz", 0, 1000.0, FieldFmt::plain },
            { "RESONANCE", p + "resonance", 0.5,  10.0,    0.01, " Q",  2, 0.0,    FieldFmt::plain }
        };
        setChoice (0, "MODE", p + "mode",
                   { "LP (Lowpass)", "HP (Highpass)", "BP (Bandpass)" }, 0);
    }

    for (std::size_t i = 0; i < v4InsertSliders.size(); ++i)
    {
        if (i < fields.size())
        {
            const auto& f = fields[i];
            v4ActiveInsertParamIds.push_back (f.id);
            v4InsertLabels[i].setText (xlat (f.label), juce::dontSendNotification);
            v4InsertSliders[i].setRange (f.minV, f.maxV, f.step);
            if (f.skewMid > 0.0)
                v4InsertSliders[i].setSkewFactorFromMidPoint (f.skewMid);
            else
                v4InsertSliders[i].setSkewFactor (1.0);
            v4InsertSliders[i].setNumDecimalPlacesToDisplay (f.decimals);

            switch (f.fmt)
            {
                case FieldFmt::percent01:
                    v4InsertSliders[i].setTextValueSuffix ({});
                    v4InsertSliders[i].textFromValueFunction = [] (double v)
                    { return juce::String (juce::roundToInt (v * 100.0)) + " %"; };
                    v4InsertSliders[i].valueFromTextFunction = [] (const juce::String& t)
                    { return juce::jlimit (0.0, 1.0, t.getDoubleValue() / 100.0); };
                    break;
                case FieldFmt::scHpf:
                    v4InsertSliders[i].setTextValueSuffix ({});
                    v4InsertSliders[i].textFromValueFunction = [] (double v)
                    { return v < 1.0 ? juce::String ("OFF") : (juce::String (juce::roundToInt (v)) + " Hz"); };
                    v4InsertSliders[i].valueFromTextFunction = [] (const juce::String& t)
                    {
                        const auto tr = t.trim();
                        if (tr.equalsIgnoreCase ("off"))
                            return 0.0;
                        return juce::jlimit (0.0, 400.0, tr.getDoubleValue());
                    };
                    break;
                case FieldFmt::lookahead:
                    v4InsertSliders[i].setTextValueSuffix ({});
                    v4InsertSliders[i].textFromValueFunction = [] (double v)
                    { return v < 0.05 ? juce::String ("OFF") : (juce::String (v, 1) + " ms"); };
                    v4InsertSliders[i].valueFromTextFunction = [] (const juce::String& t)
                    {
                        const auto tr = t.trim();
                        if (tr.equalsIgnoreCase ("off"))
                            return 0.0;
                        return juce::jlimit (0.0, 5.0, tr.getDoubleValue());
                    };
                    break;
                case FieldFmt::fetAttack:
                    v4InsertSliders[i].setTextValueSuffix ({});
                    v4InsertSliders[i].textFromValueFunction = [] (double v)
                    {
                        const double us = 20.0 + (juce::jlimit (0.1, 100.0, v) - 0.1) / 99.9 * 780.0;
                        return juce::String (juce::roundToInt (us)) + juce::String::fromUTF8 (" \xc2\xb5s");
                    };
                    v4InsertSliders[i].valueFromTextFunction = [] (const juce::String& t)
                    {
                        const double us = juce::jlimit (20.0, 800.0, t.getDoubleValue());
                        return 0.1 + (us - 20.0) / 780.0 * 99.9;
                    };
                    break;
                case FieldFmt::fetRelease:
                    v4InsertSliders[i].setTextValueSuffix ({});
                    v4InsertSliders[i].textFromValueFunction = [] (double v)
                    {
                        const double ms = 50.0 + (juce::jlimit (10.0, 1000.0, v) - 10.0) / 990.0 * 1050.0;
                        return juce::String (juce::roundToInt (ms)) + " ms";
                    };
                    v4InsertSliders[i].valueFromTextFunction = [] (const juce::String& t)
                    {
                        const double ms = juce::jlimit (50.0, 1100.0, t.getDoubleValue());
                        return 10.0 + (ms - 50.0) / 1050.0 * 990.0;
                    };
                    break;
                case FieldFmt::percentDirect:
                case FieldFmt::plain:
                    v4InsertSliders[i].textFromValueFunction = nullptr;
                    v4InsertSliders[i].valueFromTextFunction = nullptr;
                    v4InsertSliders[i].setTextValueSuffix (f.suffix);
                    break;
            }
            if (auto* param = audioProcessor.parameters.getParameter (f.id))
                v4InsertSliders[i].setDoubleClickReturnValue (
                    true, param->convertFrom0to1 (param->getDefaultValue()));
            v4InsertSliders[i].setValue (
                v4ReadApvtsDenorm (f.id, static_cast<float> (f.minV)),
                juce::dontSendNotification);
            v4InsertSliders[i].updateText();
        }
    }

    if (kind == mibox::ModuleKind::insertComp && v4LastCompModeShown == 6)
    {
        v4InsertSliders[7].setDoubleClickReturnValue (true, 0.0);
        syncV4MbBandSlidersFromConfig (instance);
    }
}

void FirstAudioProcessorEditor::syncV4MbBandSlidersFromConfig (int instance)
{
    if (instance < 1 || instance > 2)
        return;
    const auto cfg = audioProcessor.getInsertCompMultibandConfig (instance);
    if (! cfg.mb.customPerBand)
    {
        if (! v4InsertSliders[7].isMouseButtonDown())
        {
            v4InsertSliders[7].setValue (0.0, juce::dontSendNotification);
            v4InsertSliders[7].updateText();
        }
        return;
    }
    const auto idx = static_cast<std::size_t> (instance - 1);
    const int numB = juce::jlimit (2, 6, cfg.mb.numBands);
    const int selB = juce::jlimit (0, numB - 1, v4CompMbSelectedBand[idx]);
    v4CompMbSelectedBand[idx] = selB;
    const auto& bd = cfg.mb.bands[static_cast<std::size_t> (selB)];
    const std::array<float, 8> vals {
        bd.thresholdDb, bd.ratio, bd.attackMs, bd.releaseMs,
        bd.kneeDb, bd.rangeDb, bd.upward01, bd.makeupDb
    };
    for (std::size_t i = 0; i < 8; ++i)
    {
        if (v4InsertSliders[i].isMouseButtonDown())
            continue;
        if (std::abs (static_cast<float> (v4InsertSliders[i].getValue()) - vals[i]) > 1.0e-4f)
        {
            v4InsertSliders[i].setValue (vals[i], juce::dontSendNotification);
            v4InsertSliders[i].updateText();
        }
    }
}

void FirstAudioProcessorEditor::refreshV4ModuleVisualStage (
    const FirstAudioProcessor::TelemetryFrame* preDrainedTelemetry)
{
    if (v4ModuleVisualStage == nullptr
        || v4SelectedIndex < 0
        || v4SelectedIndex >= static_cast<int> (v4RackEntries.size()))
    {
        audioProcessor.setAutoTuneMonitorActive (false);
        audioProcessor.setSubfundMonitorActive (false);
        return;
    }

    const auto& item = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)];
    const auto kind = item.entry.kind;
    audioProcessor.setAutoTuneMonitorActive (kind == mibox::ModuleKind::autotune);
    audioProcessor.setSubfundMonitorActive (kind == mibox::ModuleKind::subfund);
    if (kind == mibox::ModuleKind::insertEq && v4EqView != nullptr)
        v4EqView->setBypassed (item.entry.bypass);
    if (kind == mibox::ModuleKind::tape || kind == mibox::ModuleKind::insertEq)
        return;

    const auto& pal = j37panel::paletteFor (darkTheme);
    const auto telem = preDrainedTelemetry != nullptr ? *preDrainedTelemetry
                                                      : audioProcessor.getTelemetry();

    mibox::ui::ModuleStageState st {};
    st.kind = kind;
    st.bypassed = item.entry.bypass;
    st.darkTheme = darkTheme;
    st.themeChoice = themeChoice;
    st.bg = pal.panel;
    st.text = pal.text;
    st.muted = pal.secondary;
    st.inputDb = telem.inputCombinedDb;
    st.outputDb = telem.outputCombinedDb;
    st.grDb = compressorMeterOut.getDisplayedDb();
    st.evenPct = telem.evenHarmonicRatio * 100.0f;
    st.oddPct = telem.oddHarmonicRatio * 100.0f;
    st.spectrumDb = telem.spectrumBandsDb;

    const auto sep = juce::String::fromUTF8 ("  \xc2\xb7  ");

    if (mibox::isInsertKind (kind))
    {
        st.accent = insertJewelAccent (darkTheme);
        const auto inst = juce::String (item.entry.instance);
        st.insertInstance = item.entry.instance;
        if (kind == mibox::ModuleKind::insertComp)
        {
            const auto p = "ins_comp" + inst + "_";
            const int mode = juce::jlimit (
                0, 7, static_cast<int> (std::lround (v4ReadApvtsDenorm (p + "mode", 0.0f))));
            st.compMode = mode;
            st.compMakeupDb = v4ReadApvtsDenorm (p + "makeup", 0.0f);
            st.compPeakRedPct = v4ReadApvtsDenorm (p + "peak_red", 0.0f);
            st.compFetRatioIdx = juce::jlimit (
                0, 4, static_cast<int> (std::lround (v4ReadApvtsDenorm (p + "fet_ratio", 0.0f))));
            st.compBusRatioIdx = juce::jlimit (
                0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm (p + "bus_ratio", 1.0f))));
            st.compBandGrDb = audioProcessor.getInsertCompBandGrDb (item.entry.instance);
            st.compBandInputDb = audioProcessor.getInsertCompBandInputDb (item.entry.instance);
            st.compMbConfig = audioProcessor.getInsertCompMultibandConfig (item.entry.instance);
            {
                const auto mbIdx = static_cast<std::size_t> (juce::jlimit (0, 1, item.entry.instance - 1));
                const int maxB = juce::jmax (0, st.compMbConfig.mb.numBands - 1);
                st.compMbSelectedBand = juce::jlimit (0, maxB, v4CompMbSelectedBand[mbIdx]);
                st.compMbLinkAll = v4CompMbLinkAll[mbIdx];
            }
            st.grDb = audioProcessor.getInsertCompGainReductionDb (item.entry.instance);
            st.compInputDb = v4ReadApvtsDenorm (p + "input", 0.0f);
            st.compKneeDb = v4ReadApvtsDenorm (p + "knee", 3.0f);
            st.compUpward = v4ReadApvtsDenorm (p + "upward", 0.0f);
            st.compAllButtons = false;
            const float cleanGr = std::round (st.grDb * 10.0f) * 0.1f + 0.0f;

            switch (mode)
            {
                case 0: // VCA (dbx 160 / API 2500)
                    st.compThreshDb = v4ReadApvtsDenorm (p + "thresh", 0.0f);
                    st.compRatio = v4ReadApvtsDenorm (p + "ratio", 2.0f);
                    st.hudLeft = "VCA 160" + sep + "THRESH " + juce::String (st.compThreshDb, 1)
                                 + " dB" + sep + "RATIO " + juce::String (st.compRatio, 1) + ":1";
                    st.hudRight = "KNEE " + juce::String (st.compKneeDb, 1) + " dB" + sep
                                  + "GR " + juce::String (cleanGr, 1) + " dB";
                    break;
                case 1: // FET (1176 LN)
                {
                    const int fIdx = juce::jlimit (
                        0, 4, static_cast<int> (std::lround (v4ReadApvtsDenorm (p + "fet_ratio", 0.0f))));
                    static constexpr float fetR[5] { 4.0f, 8.0f, 12.0f, 20.0f, 20.0f };
                    static constexpr const char* fetLbl[5] { "4:1", "8:1", "12:1", "20:1", "ALL" };
                    st.compAllButtons = (fIdx == 4);
                    st.compThreshDb = st.compAllButtons ? -24.0f : -18.0f;
                    st.compRatio = fetR[fIdx];
                    st.compKneeDb = st.compAllButtons ? 0.5f : 1.5f;
                    st.hudLeft = "FET 1176" + sep + "IN " + juce::String (st.compInputDb, 1)
                                 + " dB" + sep + "RATIO " + fetLbl[fIdx];
                    st.hudRight = "OUT " + juce::String (v4ReadApvtsDenorm (p + "makeup", 0.0f), 1)
                                  + " dB" + sep + "GR " + juce::String (cleanGr, 1) + " dB";
                    break;
                }
                case 2: // OPTO (LA-2A)
                {
                    const float pr = v4ReadApvtsDenorm (p + "peak_red", 0.0f);
                    const bool lim = v4ReadApvtsDenorm (p + "opto_limit", 0.0f) >= 0.5f;
                    st.compThreshDb = -48.0f * (pr * 0.01f);
                    st.compRatio = lim ? 10.0f : 3.0f;
                    st.compKneeDb = lim ? 4.0f : 8.0f;
                    st.hudLeft = "OPTO LA-2A" + sep + "PEAK RED " + juce::String (juce::roundToInt (pr))
                                 + "%" + sep + (lim ? "LIMIT" : "COMP");
                    st.hudRight = "GAIN " + juce::String (v4ReadApvtsDenorm (p + "makeup", 0.0f), 1)
                                  + " dB" + sep + "GR " + juce::String (cleanGr, 1) + " dB";
                    break;
                }
                case 3: // TUBE (Fairchild 670)
                {
                    const int tc = juce::jlimit (
                        0, 5, static_cast<int> (std::lround (v4ReadApvtsDenorm (p + "tube_tc", 0.0f))));
                    st.compThreshDb = v4ReadApvtsDenorm (p + "thresh", 0.0f);
                    st.compRatio = 8.0f;
                    st.compKneeDb = 6.0f;
                    st.hudLeft = "TUBE 670" + sep + "IN " + juce::String (st.compInputDb, 1)
                                 + " dB" + sep + "TC " + juce::String (tc + 1);
                    st.hudRight = "OUT " + juce::String (v4ReadApvtsDenorm (p + "makeup", 0.0f), 1)
                                  + " dB" + sep + "GR " + juce::String (cleanGr, 1) + " dB";
                    break;
                }
                case 4: // BUS (SSL 4000 G-Bus)
                {
                    const int br = juce::jlimit (
                        0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm (p + "bus_ratio", 1.0f))));
                    const int ba = juce::jlimit (
                        0, 5, static_cast<int> (std::lround (v4ReadApvtsDenorm (p + "bus_attack", 4.0f))));
                    const int brel = juce::jlimit (
                        0, 4, static_cast<int> (std::lround (v4ReadApvtsDenorm (p + "bus_release", 4.0f))));
                    static constexpr float busR[3] { 2.0f, 4.0f, 10.0f };
                    static constexpr const char* busAL[6] { "0.1", "0.3", "1", "3", "10", "30" };
                    static constexpr const char* busRL[5] { "0.1s", "0.3s", "0.6s", "1.2s", "AUTO" };
                    st.compThreshDb = v4ReadApvtsDenorm (p + "thresh", 0.0f);
                    st.compRatio = busR[br];
                    st.compKneeDb = 2.0f;
                    st.hudLeft = "BUS SSL-G" + sep + juce::String (juce::roundToInt (busR[br]))
                                 + ":1" + sep + busAL[ba] + " ms / " + busRL[brel];
                    st.hudRight = "THRESH " + juce::String (st.compThreshDb, 1)
                                  + " dB" + sep + "GR " + juce::String (cleanGr, 1) + " dB";
                    break;
                }
                case 5: // CLEAN (Pro-C 2 Clean)
                    st.compThreshDb = v4ReadApvtsDenorm (p + "thresh", 0.0f);
                    st.compRatio = v4ReadApvtsDenorm (p + "ratio", 2.0f);
                    st.hudLeft = "CLEAN PRO" + sep + "THRESH " + juce::String (st.compThreshDb, 1)
                                 + " dB" + sep + "RATIO " + juce::String (st.compRatio, 1) + ":1";
                    st.hudRight = "LA " + juce::String (v4ReadApvtsDenorm (p + "lookahead", 0.0f), 1)
                                  + " ms" + sep + "GR " + juce::String (cleanGr, 1) + " dB";
                    break;
                case 6: // MB (2..6-Band Pro-MB)
                {
                    const int numB = juce::jlimit (2, 6, st.compMbConfig.mb.numBands);
                    const int selB = juce::jlimit (0, numB - 1, st.compMbSelectedBand);
                    const auto& bd = st.compMbConfig.mb.bands[static_cast<std::size_t> (selB)];
                    const float effThr = st.compMbConfig.mb.customPerBand ? bd.thresholdDb : v4ReadApvtsDenorm (p + "thresh", 0.0f);
                    const float effRat = st.compMbConfig.mb.customPerBand ? bd.ratio : v4ReadApvtsDenorm (p + "ratio", 2.0f);
                    const float effGain = st.compMbConfig.mb.customPerBand ? bd.makeupDb : 0.0f;
                    st.compThreshDb = effThr;
                    st.compRatio = effRat;
                    const float fLo = (selB == 0) ? 20.0f : st.compMbConfig.mb.crossoversHz[static_cast<std::size_t> (selB - 1)];
                    const float fHi = (selB == numB - 1) ? 20000.0f : st.compMbConfig.mb.crossoversHz[static_cast<std::size_t> (selB)];
                    auto fmtHz = [] (float hz)
                    {
                        return hz >= 1000.0f ? (juce::String (hz * 0.001f, 1) + "k") : juce::String (juce::roundToInt (hz));
                    };
                    st.hudLeft = juce::String (numB) + "-BAND MB" + sep + "B" + juce::String (selB + 1)
                                 + " " + fmtHz (fLo) + "-" + fmtHz (fHi) + " Hz"
                                 + (st.compMbLinkAll ? (sep + "LINK") : juce::String {});
                    st.hudRight = juce::String ("GAIN ") + (effGain >= 0.05f ? "+" : "") + juce::String (effGain, 1)
                                  + " dB" + sep + "GR " + juce::String (cleanGr, 1) + " dB";
                    break;
                }
                case 7: // OTT (3..6-Band Xfer OTT)
                default:
                {
                    const int ottN = juce::jlimit (3, 6, st.compMbConfig.ott.numBands);
                    st.compThreshDb = st.compMbConfig.ott.bands[1].downThreshDb;
                    const float dn01 = v4ReadApvtsDenorm (p + "ott_down", 50.0f) * 0.01f;
                    st.compRatio = 1.0f + 4.5f * dn01 + 42.5f * dn01 * dn01;
                    const float x0 = st.compMbConfig.ott.crossoversHz[0];
                    const float x1 = st.compMbConfig.ott.crossoversHz[1];
                    const juce::String xoInfo = (ottN == 3)
                        ? (sep + juce::String (juce::roundToInt (x0)) + " / " + juce::String (x1 * 0.001f, 1) + "k")
                        : juce::String {};
                    st.hudLeft = "OTT " + juce::String (ottN) + "-BAND" + xoInfo + sep
                                 + "TIME " + juce::String (juce::roundToInt (v4ReadApvtsDenorm (p + "ott_time", 100.0f))) + "%";
                    st.hudRight = "UP " + juce::String (juce::roundToInt (st.compUpward * 100.0f))
                                  + "%" + sep + "DN " + juce::String (juce::roundToInt (v4ReadApvtsDenorm (p + "ott_down", 50.0f)))
                                  + "%" + sep + "GR " + juce::String (cleanGr, 1) + " dB";
                    break;
                }
            }
        }
        else if (kind == mibox::ModuleKind::insertFilter)
        {
            const auto p = "ins_filter" + inst + "_";
            st.filterCutoffHz = v4ReadApvtsDenorm (p + "cutoff", 1200.0f);
            st.filterResQ = v4ReadApvtsDenorm (p + "resonance", 0.707f);
            st.filterMode = juce::jlimit (
                0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm (p + "mode", 0.0f))));
            constexpr const char* modeNames[3] { "LOWPASS", "HIGHPASS", "BANDPASS" };
            st.hudLeft = juce::String (modeNames[st.filterMode]) + sep
                         + (st.filterCutoffHz >= 1000.0f
                                ? (juce::String (st.filterCutoffHz / 1000.0f, 2) + " kHz")
                                : (juce::String (juce::roundToInt (st.filterCutoffHz)) + " Hz"));
            st.hudRight = "Q " + juce::String (st.filterResQ, 2);
        }
        v4ModuleVisualStage->setState (st);
        return;
    }

    const auto kindIdx = static_cast<std::size_t> (kind);
    const auto& spec = j37panel::containerSpecs[kindIdx];
    st.accent = studioJewelAccent (spec.accent, darkTheme);
    st.subView = spec.subViewCount > 0
                     ? juce::jlimit (0, static_cast<int> (spec.subViewCount) - 1,
                                     v4SubViewPerContainer[kindIdx])
                     : 0;

    if (kind == mibox::ModuleKind::preamp)
    {
        st.drive = v4ReadApvtsDenorm ("preamp", 0.0f);
        st.preampDistortion = v4ReadApvtsDenorm ("distortion", 0.0f);
        st.bias = (st.preampDistortion - 0.5f) * 2.0f;
        st.hudLeft = "PREAMP " + juce::String (juce::roundToInt (st.drive * 100.0f)) + "%";
        st.hudRight = "DISTORT " + juce::String (juce::roundToInt (st.preampDistortion * 100.0f)) + "%";
    }
    else if (kind == mibox::ModuleKind::diBox)
    {
        st.drive = v4ReadApvtsDenorm ("di", 0.0f);
        st.diLoad = v4ReadApvtsDenorm ("di_load", 0.0f);
        st.diXfmr = v4ReadApvtsDenorm ("di_transformer", 0.0f);
        st.diPad = juce::jlimit (0, 3, static_cast<int> (std::lround (v4ReadApvtsDenorm ("di_pad", 0.0f))));
        st.bias = (st.diXfmr - 0.5f) * 2.0f;
        st.hudLeft = "DI " + juce::String (juce::roundToInt (st.drive * 100.0f)) + "%" + sep
                     + "LOAD " + juce::String (juce::roundToInt (st.diLoad * 100.0f)) + "%";
        st.hudRight = "XFMR " + juce::String (juce::roundToInt (st.diXfmr * 100.0f)) + "%" + sep
                      + (diPadBox.getText().isNotEmpty() ? diPadBox.getText().toUpperCase() : juce::String ("0 DB"));
    }
    else if (kind == mibox::ModuleKind::ampCab)
    {
        st.ampDrive = v4ReadApvtsDenorm ("sag", 0.0f);
        st.ampPresence = v4ReadApvtsDenorm ("presence", 0.5f);
        st.ampCabinet = v4ReadApvtsDenorm ("cabinet", 0.0f);
        st.ampBias = v4ReadApvtsDenorm ("amp_bias", 0.5f);
        st.drive = st.ampDrive;
        st.bias = (st.ampBias - 0.5f) * 2.0f;
        const juce::String rigLabel = (st.ampCabinet < 0.05f) ? "HEAD ONLY"
                                      : (st.ampCabinet < 0.55f ? "2x12 CAB" : "4x12 STACK");
        st.hudLeft = rigLabel + sep + "SAG " + juce::String (juce::roundToInt (st.ampDrive * 100.0f)) + "%";
        st.hudRight = "BIAS " + juce::String (juce::roundToInt (st.ampBias * 100.0f)) + "%" + sep
                      + "PRES " + juce::String (juce::roundToInt (st.ampPresence * 100.0f)) + "%";
    }
    else if (kind == mibox::ModuleKind::tape)
    {
        st.drive = v4ReadApvtsDenorm ("drive", 0.30f);
        st.bias = (v4ReadApvtsDenorm ("bias", 0.42f) - 0.5f) * 2.0f;
        st.hudLeft = "DRIVE " + juce::String (juce::roundToInt (st.drive * 100.0f))
                     + "%" + sep + "BIAS " + juce::String (juce::roundToInt (v4ReadApvtsDenorm ("bias", 0.42f) * 100.0f)) + "%";
        st.hudRight = "EVEN " + juce::String (st.evenPct, 1) + "%" + sep + "ODD " + juce::String (st.oddPct, 1) + "%";
    }
    else if (mibox::isSaturationFlavorKind (kind))
    {
        const juce::String pfx = juce::String ("sat_") + (juce::String (mibox::moduleKindName (kind)).fromFirstOccurrenceOf ("sat_", false, false));
        st.drive = v4ReadApvtsDenorm (pfx + "_drive", 0.35f);
        const float biasRaw = v4ReadApvtsDenorm (pfx + "_bias", 0.5f);
        const float toneRaw = v4ReadApvtsDenorm (pfx + "_tone", 0.5f);
        st.bias = (biasRaw - 0.5f) * 2.0f;
        st.tone = toneRaw;
        if (kind == mibox::ModuleKind::satValve)
        {
            st.tubeModelIndex = juce::jlimit (0, 5, static_cast<int> (std::lround (v4ReadApvtsDenorm ("valve_type", 0.0f))));
            st.tubeModelName = valveTypeBox.getText().isNotEmpty() ? valveTypeBox.getText().toUpperCase() : juce::String ("12AX7");
        }
        else if (kind == mibox::ModuleKind::satPentode)
        {
            st.tubeModelIndex = juce::jlimit (0, 3, static_cast<int> (std::lround (v4ReadApvtsDenorm ("pentode_type", 0.0f))));
            st.tubeModelName = pentodeTypeBox.getText().isNotEmpty() ? pentodeTypeBox.getText().toUpperCase() : juce::String ("EF86");
        }
        else if (kind == mibox::ModuleKind::satTriode)
        {
            st.tubeModelIndex = juce::jlimit (0, 3, static_cast<int> (std::lround (v4ReadApvtsDenorm ("triode_type", 0.0f))));
            st.tubeModelName = triodeTypeBox.getText().isNotEmpty() ? triodeTypeBox.getText().toUpperCase() : juce::String ("12AT7");
        }
        else if (kind == mibox::ModuleKind::satTransistor)
        {
            st.hwModelIndex = juce::jlimit (0, 3, static_cast<int> (std::lround (v4ReadApvtsDenorm ("transistor_type", 0.0f))));
            st.tubeModelName = transistorTypeBox.getText().isNotEmpty() ? transistorTypeBox.getText().toUpperCase() : juce::String ("AC128");
        }
        else if (kind == mibox::ModuleKind::satTransformer)
        {
            st.hwModelIndex = juce::jlimit (0, 4, static_cast<int> (std::lround (v4ReadApvtsDenorm ("transformer_type", 0.0f))));
            st.tubeModelName = transformerTypeBox.getText().isNotEmpty() ? transformerTypeBox.getText().toUpperCase() : juce::String ("JENSEN JT-11P");
        }
        else if (kind == mibox::ModuleKind::satDigital)
        {
            st.hwModelIndex = juce::jlimit (0, 4, static_cast<int> (std::lround (v4ReadApvtsDenorm ("digital_type", 0.0f))));
            st.tubeModelName = digitalTypeBox.getText().isNotEmpty() ? digitalTypeBox.getText().toUpperCase() : juce::String ("16-BIT");
        }
        st.hudLeft = (st.tubeModelName.isNotEmpty() ? (st.tubeModelName + sep) : juce::String {})
                     + "DRIVE " + juce::String (juce::roundToInt (st.drive * 100.0f))
                     + "%" + sep + "BIAS " + juce::String (juce::roundToInt (biasRaw * 100.0f)) + "%";
        st.hudRight = "TONE " + juce::String (juce::roundToInt (toneRaw * 100.0f)) + "%";
    }
    else if (kind == mibox::ModuleKind::delay)
    {
        const float rawTime = v4ReadApvtsDenorm ("delay_time", 0.0f);
        st.delaySync = delaySyncButton.getToggleState();
        const double bpm = audioProcessor.getDeckTempoBpm();
        st.delayMs = juce::jlimit (0.0f, 1000.0f,
                                   j37delay::effectiveDelayMs (rawTime, st.delaySync, bpm));
        st.delayFeedback = v4ReadApvtsDenorm ("delay_feedback", 0.0f);
        st.delayTone = v4ReadApvtsDenorm ("delay_tone", 0.5f);
        st.delayPingPong = v4ReadApvtsDenorm ("delay_pingpong", 0.0f) > 0.1f;
        const juce::String timeLabel = st.delaySync
            ? (juce::String (j37delay::syncDivisionLabel (j37delay::syncDivisionIndexFromDelayMs (rawTime)))
               + " (" + juce::String (juce::roundToInt (st.delayMs)) + " ms)")
            : (juce::String (juce::roundToInt (st.delayMs)) + " ms");
        st.hudLeft = timeLabel + sep + "FEEDBACK " + juce::String (juce::roundToInt (st.delayFeedback * 100.0f)) + "%";
        st.hudRight = delayTypeBox.getText().isNotEmpty() ? delayTypeBox.getText().toUpperCase() : juce::String ("TAPE HEAD");
    }
    else if (kind == mibox::ModuleKind::subfund)
    {
        st.subfundTrackedHz = telem.subfundTrackedHz;
        st.subfundConfidence = telem.subfundConfidence;
        st.subfundAmount = v4ReadApvtsDenorm ("subfund", 0.0f);
        if (st.subfundTrackedHz > 16.0f && st.subfundConfidence > 0.25f)
        {
            static constexpr const char* noteNames[12] {
                "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
            };
            const float midi = 69.0f + 12.0f * std::log2 (st.subfundTrackedHz / 440.0f);
            const int midiInt = juce::jlimit (0, 127, juce::roundToInt (midi));
            st.subfundNote = juce::String (noteNames[midiInt % 12]) + juce::String (midiInt / 12 - 1);
            st.hudLeft = "TRACKED " + st.subfundNote + " (" + juce::String (st.subfundTrackedHz, 1) + " Hz)";
        }
        else
        {
            st.subfundNote = "--";
            st.hudLeft = juce::String ("WAITING FOR FUNDAMENTAL");
        }
        st.hudRight = "DEPTH " + juce::String (juce::roundToInt (st.subfundAmount * 100.0f)) + "%";
    }
    else if (kind == mibox::ModuleKind::antiResonant)
    {
        st.antiResReductionDb = audioProcessor.getAntiResReductionBandsDb();
        st.antiResPeakDb = audioProcessor.getAntiResPeakReductionDb();
        st.antiResDepth01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("anti_res_depth", 0.0f));
        st.antiResLowHz = v4ReadApvtsDenorm ("anti_res_low_freq", 200.0f);
        st.antiResHighHz = v4ReadApvtsDenorm ("anti_res_high_freq", 12000.0f);
        st.antiResHard = v4ReadApvtsDenorm ("anti_res_mode", 0.0f) >= 0.5f;
        st.antiResDelta = v4ReadApvtsDenorm ("anti_res_delta", 0.0f) >= 0.5f;
        const float cleanPeak = std::round (st.antiResPeakDb * 10.0f) * 0.1f + 0.0f;
        st.hudLeft = juce::String (st.antiResHard ? "HARD" : "SOFT") + sep
                     + juce::String (juce::roundToInt (st.antiResLowHz)) + " - "
                     + juce::String (st.antiResHighHz >= 1000.0f
                                         ? (juce::String (st.antiResHighHz / 1000.0f, 1) + " kHz")
                                         : (juce::String (juce::roundToInt (st.antiResHighHz)) + " Hz"));
        st.hudRight = (st.antiResDelta ? juce::String::fromUTF8 ("DELTA \xc2\xb7 ") : juce::String ("CUT ")) + juce::String (cleanPeak, 1) + " dB";
    }
    else if (kind == mibox::ModuleKind::gate)
    {
        st.gateThreshDb = v4ReadApvtsDenorm ("gate_threshold", -80.0f);
        st.gateRangeDb = v4ReadApvtsDenorm ("gate_range", -60.0f);
        st.gateHysteresisDb = v4ReadApvtsDenorm ("gate_hysteresis", 4.0f);
        st.gateScHpfHz = v4ReadApvtsDenorm ("gate_sc_hpf", 20.0f);
        st.gateScLpfHz = v4ReadApvtsDenorm ("gate_sc_lpf", 20000.0f);
        st.gateLookaheadMs = v4ReadApvtsDenorm ("gate_lookahead", 0.0f);
        st.gateMode = juce::jlimit (
            0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("gate_mode", 0.0f))));
        st.gateFlip = v4ReadApvtsDenorm ("gate_flip", 0.0f) >= 0.5f;
        st.gateGrDb = audioProcessor.getGateGrDb();
        st.gateInDb = audioProcessor.getGateInputDb();
        st.gateState = audioProcessor.getGateOpenState();
        static constexpr const char* modeNames[3] { "GATE", "EXPANDER", "DUCK" };
        const float cleanGr = std::round (st.gateGrDb * 10.0f) * 0.1f + 0.0f;
        st.hudLeft = juce::String (modeNames[st.gateMode]) + sep
                     + "THR " + juce::String (st.gateThreshDb, 1) + " dB"
                     + (st.gateLookaheadMs > 0.05f
                            ? (sep + "LA " + juce::String (st.gateLookaheadMs, 1) + " ms")
                            : juce::String {});
        st.hudRight = (st.gateFlip ? juce::String::fromUTF8 ("FLIP \xc2\xb7 ") : juce::String ("GR ")) + juce::String (cleanGr, 1) + " dB";
    }
    else if (kind == mibox::ModuleKind::utility)
    {
        st.utilTrimDb = v4ReadApvtsDenorm ("util_trim", 0.0f);
        st.utilPanPct = v4ReadApvtsDenorm ("util_pan", 0.0f);
        st.utilBalancePct = v4ReadApvtsDenorm ("util_balance", 0.0f);
        st.utilInvertL = v4ReadApvtsDenorm ("util_invert_l", 0.0f) >= 0.5f;
        st.utilInvertR = v4ReadApvtsDenorm ("util_invert_r", 0.0f) >= 0.5f;
        st.utilMono = v4ReadApvtsDenorm ("util_mono", 0.0f) >= 0.5f;
        st.utilSwapLr = v4ReadApvtsDenorm ("util_swap_lr", 0.0f) >= 0.5f;
        st.utilMsMode = juce::jlimit (
            0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("util_ms_mode", 0.0f))));
        st.utilDcBlock = v4ReadApvtsDenorm ("util_dc_block", 0.0f) >= 0.5f;
        static constexpr const char* msTags[3] { "STEREO", "ENC M/S", "DEC L/R" };
        st.hudLeft = juce::String (msTags[st.utilMsMode]) + sep
                     + "TRIM " + (st.utilTrimDb > 0.0f ? "+" : "") + juce::String (st.utilTrimDb, 1) + " dB";
        st.hudRight = "PAN " + juce::String (juce::roundToInt (st.utilPanPct)) + "%";
    }
    else if (kind == mibox::ModuleKind::stereoControl)
    {
        st.stereoLowWidthPct = v4ReadApvtsDenorm ("stereo_low_width", 100.0f);
        st.stereoMidWidthPct = v4ReadApvtsDenorm ("stereo_mid_width", 100.0f);
        st.stereoHighWidthPct = v4ReadApvtsDenorm ("stereo_high_width", 100.0f);
        st.stereoLowSplitHz = v4ReadApvtsDenorm ("stereo_low_split", 250.0f);
        st.stereoHighSplitHz = v4ReadApvtsDenorm ("stereo_high_split", 3500.0f);
        st.stereoBassMonoHz = v4ReadApvtsDenorm ("stereo_bass_mono", 0.0f);
        st.stereoMinCorr = v4ReadApvtsDenorm ("stereo_min_corr", -1.0f);
        st.stereoMultiband = v4ReadApvtsDenorm ("stereo_multiband", 0.0f) >= 0.5f;
        st.stereoCorrelation = audioProcessor.getStereoControlCorrelation();
        st.hudLeft = juce::String (st.stereoMultiband ? "MULTIBAND" : "BROADBAND")
                     + (st.stereoBassMonoHz >= 20.0f
                            ? (sep + "MONO < " + juce::String (juce::roundToInt (st.stereoBassMonoHz)) + " Hz")
                            : juce::String {});
        st.hudRight = "CORR " + juce::String (st.stereoCorrelation, 2);
    }
    else if (kind == mibox::ModuleKind::exciter)
    {
        st.exciterFreqHz = v4ReadApvtsDenorm ("exciter_freq", 3500.0f);
        st.exciterDrive01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("exciter_drive", 0.0f));
        st.exciterHarmonics01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("exciter_harmonics", 0.50f));
        st.exciterTrimDb = v4ReadApvtsDenorm ("exciter_trim", 0.0f);
        st.exciterOsIndex = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("exciter_os", 1.0f))));
        static constexpr const char* osLbl[3] { "1x", "2x", "4x" };
        st.hudLeft = juce::String (st.exciterFreqHz / 1000.0f, 2) + " kHz" + sep + "OS " + osLbl[st.exciterOsIndex];
        st.hudRight = st.exciterDrive01 > 0.001f
                          ? (juce::String (juce::roundToInt (st.exciterDrive01 * 100.0f)) + "% DRIVE")
                          : "BYPASSED";
    }
    else if (kind == mibox::ModuleKind::unmask)
    {
        st.unmaskAmount01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("unmask_amount", 0.0f));
        st.unmaskMaxCutDb = v4ReadApvtsDenorm ("unmask_max_cut", 12.0f);
        st.unmaskLowHz = v4ReadApvtsDenorm ("unmask_low_freq", 80.0f);
        st.unmaskHighHz = v4ReadApvtsDenorm ("unmask_high_freq", 12000.0f);
        st.unmaskSelfSc = v4ReadApvtsDenorm ("unmask_sc_source", 0.0f) >= 0.5f;
        st.unmaskDelta = v4ReadApvtsDenorm ("unmask_delta", 0.0f) >= 0.5f;
        st.unmaskScActive = audioProcessor.isUnmaskSidechainActive();
        st.unmaskBandCutsDb = audioProcessor.getUnmaskBandCutsDb();
        float peakCut = 0.0f;
        for (float c : st.unmaskBandCutsDb) peakCut = juce::jmin (peakCut, c);
        st.hudLeft = juce::String (st.unmaskSelfSc ? "SELF SC" : (st.unmaskScActive ? "EXT SC LIVE" : "EXT SC IDLE"))
                     + sep + juce::String (juce::roundToInt (st.unmaskLowHz)) + "-"
                     + juce::String (st.unmaskHighHz / 1000.0f, 1) + "k";
        st.hudRight = st.unmaskDelta ? "DELTA" : ("CUT " + juce::String (peakCut, 1) + " dB");
    }
    else if (kind == mibox::ModuleKind::vocalVoices)
    {
        st.voicesDoublerMix01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("voices_doubler_mix", 0.0f));
        st.voicesDoubler4 = v4ReadApvtsDenorm ("voices_doubler_voices", 0.0f) >= 0.5f;
        st.voicesHarmMix01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("voices_harm_mix", 0.0f));
        st.voicesHarmMode = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("voices_harm_mode", 0.0f))));
        st.voicesHarmInterval = static_cast<int> (std::lround (v4ReadApvtsDenorm ("voices_harm_interval", 4.0f)));
        st.voicesHarmSpread01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("voices_harm_spread", 0.65f));
        st.voicesDimAmt01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("voices_dim_amount", 0.0f));
        static constexpr const char* hModes[3] { "DIATONIC", "MANUAL", "MIDI" };
        st.hudLeft = juce::String (st.voicesDoubler4 ? "4V DBL" : "2V DBL") + sep + hModes[st.voicesHarmMode];
        st.hudRight = "DIM " + juce::String (juce::roundToInt (st.voicesDimAmt01 * 100.0f)) + "%";
    }
    else if (kind == mibox::ModuleKind::masterAutoEq)
    {
        const auto snap = audioProcessor.getAutoEqVisualSnapshot();
        st.autoEqAmount01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("autoeq_amount", 0.0f));
        st.autoEqTarget = juce::jlimit (0, 7, static_cast<int> (std::lround (v4ReadApvtsDenorm ("autoeq_target", 1.0f))));
        st.autoEqMaxRangeDb = juce::jlimit (1.0f, 12.0f, v4ReadApvtsDenorm ("autoeq_range", 6.0f));
        st.autoEqTiltDb = juce::jlimit (-6.0f, 6.0f, v4ReadApvtsDenorm ("autoeq_tilt", 0.0f));
        st.autoEqLearning = v4ReadApvtsDenorm ("autoeq_learn", 0.0f) >= 0.5f || snap.learning;
        st.autoEqHasCustomRef = snap.hasCustomRef;
        st.autoEqInputDb = snap.inputDb;
        st.autoEqTargetDb = snap.targetDb;
        st.autoEqEqDb = snap.eqDb;
        st.autoEqRefName = audioProcessor.getAutoEqReferenceName();
        static constexpr const char* aeTargets[8] { "REF", "PINK", "BROWN", "WHITE", "BLUE", "ORANGE", "GREEN", "GRAY" };
        if (st.autoEqLearning)
            st.hudLeft = "LEARNING REF";
        else if (st.autoEqTarget == 0 && st.autoEqHasCustomRef && st.autoEqRefName.isNotEmpty())
            st.hudLeft = "TARGET: REF (" + st.autoEqRefName.substring (0, 14) + ")";
        else
            st.hudLeft = juce::String ("TARGET: ") + aeTargets[st.autoEqTarget]
                         + sep + "AMOUNT " + juce::String (juce::roundToInt (st.autoEqAmount01 * 100.0f)) + "%";
        const juce::String tiltStr = (st.autoEqTiltDb >= 0.0f ? "+" : "") + juce::String (st.autoEqTiltDb, 1) + " dB";
        st.hudRight = "MAX " + juce::String::fromUTF8 ("\xc2\xb1") + juce::String (st.autoEqMaxRangeDb, 1) + " dB" + sep + "TILT " + tiltStr;
    }
    else if (kind == mibox::ModuleKind::fxSpectral)
    {
        st.spectralBlur01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("fx_spectral", 0.0f));
        st.spectralTilt = juce::jlimit (-1.0f, 1.0f, v4ReadApvtsDenorm ("spectral_tilt", 0.0f) * 0.01f);
        st.spectralLowCutHz = v4ReadApvtsDenorm ("spectral_lowcut", 80.0f);
        st.spectralHighCutHz = v4ReadApvtsDenorm ("spectral_highcut", 16000.0f);
        st.spectralWidth01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("spectral_width", 0.75f));
        st.spectralFreeze = v4ReadApvtsDenorm ("spectral_freeze", 0.0f) >= 0.5f;
        st.spectralCloudDb = audioProcessor.getSpectralCloudBandsDb();
        st.hudLeft = "BLUR " + juce::String (juce::roundToInt (st.spectralBlur01 * 100.0f))
                     + "%" + sep + (st.spectralFreeze ? "FREEZE ON" : "FREEZE OFF");
        const juce::String tiltStr = (st.spectralTilt >= 0.0f ? "+" : "")
                                     + juce::String (juce::roundToInt (st.spectralTilt * 100.0f)) + "%";
        const juce::String hcStr = st.spectralHighCutHz >= 1000.0f
                                       ? (juce::String (st.spectralHighCutHz / 1000.0f, 1) + " kHz")
                                       : (juce::String (juce::roundToInt (st.spectralHighCutHz)) + " Hz");
        st.hudRight = "TILT " + tiltStr + sep + juce::String (juce::roundToInt (st.spectralLowCutHz))
                      + " Hz" + sep + hcStr;
    }
    else if (kind == mibox::ModuleKind::space)
    {
        st.spaceSize = v4ReadApvtsDenorm ("reverb_size", 0.40f);
        st.spacePreDelayMs = v4ReadApvtsDenorm ("reverb_predelay", 20.0f);
        st.spaceDamp = v4ReadApvtsDenorm ("reverb_damp", 0.45f);
        st.spaceWidth = v4ReadApvtsDenorm ("reverb_width", 1.0f);
        st.spaceDuck01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("reverb_duck", 0.0f));
        st.spaceDuckGain = audioProcessor.getReverbDuckGain();
        st.hudLeft = "PLATE SIZE " + juce::String (juce::roundToInt (st.spaceSize * 100.0f))
                     + "%" + sep + "PRE-DELAY " + juce::String (juce::roundToInt (st.spacePreDelayMs)) + " ms";
        st.hudRight = "DAMP " + juce::String (juce::roundToInt (st.spaceDamp * 100.0f)) + "%" + sep + "WIDTH "
                      + juce::String (juce::roundToInt (st.spaceWidth * 100.0f)) + "%";
        if (st.spaceDuck01 > 0.01f)
        {
            const float duckDb = juce::Decibels::gainToDecibels (juce::jmax (0.05f, st.spaceDuckGain));
            st.hudRight += sep + "DUCK " + juce::String (duckDb, 1) + " dB";
        }
    }
    else if (kind == mibox::ModuleKind::vinyl)
    {
        st.vinylWear = v4ReadApvtsDenorm ("vinyl", 0.0f);
        st.vinylCrackle = v4ReadApvtsDenorm ("vinyl_crackle", 0.50f);
        st.vinylWarp = v4ReadApvtsDenorm ("vinyl_warp", 0.0f);
        st.vinylType = juce::jlimit (0, 5, static_cast<int> (std::lround (v4ReadApvtsDenorm ("vinyl_type", 0.0f))));
        st.vinylSpeed = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("vinyl_speed", 0.0f))));
        st.vinylGeneration = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("vinyl_generation", 0.0f))));
        st.vinylTurntable = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("vinyl_turntable", 0.0f))));
        st.vinylCartridge = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("vinyl_cartridge", 0.0f))));
        st.vinylDust = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("vinyl_dust", 0.0f));
        st.vinylScratch = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("vinyl_scratch", 0.0f));
        st.vinylElectrical = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("vinyl_electrical", 0.0f));
        st.vinylClicks = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("vinyl_clicks", 0.0f));
        st.vinylRumble = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("vinyl_rumble", 0.35f));
        static constexpr const char* kCartNames[3] { "MM", "MC", "DJ" };
        static constexpr const char* kDriveNames[3] { "BELT", "DIRECT", "IDLER" };
        st.vinylSpeedText = vinylSpeedBox.getText().isNotEmpty() ? vinylSpeedBox.getText().toUpperCase() : juce::String ("33 RPM");
        st.hudLeft = st.vinylSpeedText + (vinylTypeBox.getText().isNotEmpty()
                                              ? (sep + vinylTypeBox.getText().toUpperCase())
                                              : juce::String())
                     + sep + kDriveNames[st.vinylTurntable] + " / " + kCartNames[st.vinylCartridge];
        st.hudRight = "CRACKLE " + juce::String (juce::roundToInt (st.vinylCrackle * 100.0f))
                      + "%" + sep + "WARP " + juce::String (juce::roundToInt (st.vinylWarp * 100.0f)) + "%";
    }
    else if (kind == mibox::ModuleKind::dynamics)
    {
        st.transAttack = v4ReadApvtsDenorm ("transient_attack", 0.0f);
        st.transSustain = v4ReadApvtsDenorm ("transient_sustain", 0.0f);
        st.compThreshDb = -18.0f;
        st.compRatio = 4.0f;
        st.hudLeft = "TRANSIENT SHAPER" + sep + "ATK " + juce::String (st.transAttack, 2)
                     + "  SUS " + juce::String (st.transSustain, 2);
        st.hudRight = "MIX " + juce::String (juce::roundToInt (v4ReadApvtsDenorm ("transient_mix", 0.0f) * 100.0f)) + "%";
    }
    else if (kind == mibox::ModuleKind::cleanup)
    {
        if (st.subView == 1)
        {
            st.dehumBaseHz = v4ReadApvtsDenorm ("dehum_freq", 50.0f);
            st.dehumTrackedHz = audioProcessor.getDeHumTrackedHz();
            st.dehumHarmonics = juce::jlimit (
                1, 8, static_cast<int> (std::lround (v4ReadApvtsDenorm ("dehum_harmonics", 6.0f))));
            st.dehumAmount01 = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("dehum_amount", 0.0f));
            st.dehumDepthDb = v4ReadApvtsDenorm ("dehum_depth", 24.0f);
            st.dehumQ = v4ReadApvtsDenorm ("dehum_q", 28.0f);
            st.dehumAdaptive = v4ReadApvtsDenorm ("dehum_adaptive", 1.0f) >= 0.5f;
            st.dehumDelta = v4ReadApvtsDenorm ("dehum_delta", 0.0f) >= 0.5f;
            st.hudLeft = juce::String (st.dehumTrackedHz, 1) + " Hz" + sep
                         + juce::String (st.dehumHarmonics) + " HARM"
                         + (st.dehumAdaptive ? (sep + "TRACK") : juce::String {});
            st.hudRight = st.dehumDelta
                              ? "DELTA"
                              : ("-" + juce::String (st.dehumDepthDb * st.dehumAmount01, 1) + " dB"
                                 + sep + "Q " + juce::String (st.dehumQ, 0));
        }
        else if (st.subView == 2)
        {
            st.denoiseReductionDb = v4ReadApvtsDenorm ("denoise_reduction", 0.0f);
            st.denoiseSensitivity = v4ReadApvtsDenorm ("denoise_sensitivity", 1.0f);
            st.denoiseSmooth01 = juce::jlimit (0.0f, 0.98f, v4ReadApvtsDenorm ("denoise_smooth", 85.0f) * 0.01f);
            st.denoiseLearn = v4ReadApvtsDenorm ("denoise_learn", 0.0f) >= 0.5f;
            st.denoiseAdaptive = v4ReadApvtsDenorm ("denoise_adaptive", 1.0f) >= 0.5f;
            st.denoiseDelta = v4ReadApvtsDenorm ("denoise_delta", 0.0f) >= 0.5f;
            st.denoiseLearned = audioProcessor.isDenoiseProfileLearned();
            const juce::String modeTxt = st.denoiseLearn
                                             ? "LEARNING"
                                             : (st.denoiseLearned ? "LEARNED"
                                                                  : (st.denoiseAdaptive ? "ADAPTIVE" : "STATIC"));
            st.hudLeft = modeTxt + sep + "SENS " + juce::String (st.denoiseSensitivity, 2) + "x";
            st.hudRight = st.denoiseDelta ? "DELTA" : ("NR " + juce::String (st.denoiseReductionDb, 1) + " dB");
        }
        else
        {
            constexpr const char* cleanupIds[5] {
                "fx_de_esser", "fx_de_harsh",
                "fx_de_box", "fx_mouth_declick", "fx_anti_spike"
            };
            constexpr const char* cleanupNames[5] {
                "DE-ESS", "DE-HARSH", "DE-BOX", "DE-CLICK", "ANTI-SPIKE"
            };
            int engaged = 0;
            for (int i = 0; i < 5; ++i)
            {
                const float val = v4ReadApvtsDenorm (cleanupIds[i], 0.0f);
                if (val > 0.01f)
                    ++engaged;
                st.activeRackStages.push_back ({ xlat (cleanupNames[i]), val, st.accent });
            }
            st.hudLeft = xlat ("CLEANUP") + sep + juce::String (engaged) + " / 5 ON";
            st.hudRight = engaged > 0 ? xlat ("ACTIVE") : xlat ("NEUTRAL");
        }
    }
    else if (mibox::isFxModuleKind (kind))
    {
        bool active = false;
        float primaryPct = 0.0f;
        for (std::size_t k = 0; k < spec.count; ++k)
        {
            const auto cIdx = spec.controls[k];
            if (cIdx < controlCount)
            {
                const float def = static_cast<float> (j37panel::controlSpecs[cIdx].defaultValue);
                const float val = v4ReadApvtsDenorm (j37panel::controlSpecs[cIdx].id, def);
                if (k == 0)
                {
                    primaryPct = val * 100.0f;
                    st.fxPrimaryParamId = j37panel::controlSpecs[cIdx].id;
                }
                else if (k == 1)
                {
                    st.fxSecondaryParamId = j37panel::controlSpecs[cIdx].id;
                    st.fxSecondaryAmount = val;
                }
                if (std::abs (val - def) > 0.01f)
                    active = true;
                st.activeRackStages.push_back ({
                    xlat (j37panel::controlSpecs[cIdx].caption), val, st.accent
                });
            }
        }
        st.hudLeft = xlat (spec.name) + sep + juce::String (juce::roundToInt (primaryPct)) + "%";
        st.hudRight = active ? xlat ("ACTIVE") : xlat ("NEUTRAL");
    }
    else if (kind == mibox::ModuleKind::rider)
    {
        st.riderMeasuredDb = audioProcessor.getRiderMeasuredDb();
        st.riderGainDb = audioProcessor.getRiderGainDb();
        st.riderManualDb = v4ReadApvtsDenorm ("rider_gain", 0.0f);
        st.riderTargetDb = v4ReadApvtsDenorm ("rider_target", -18.0f);
        st.riderRangeDb = v4ReadApvtsDenorm ("rider_range", 12.0f);
        st.riderAuto = v4ReadApvtsDenorm ("rider_auto", 0.0f) >= 0.5f;
        st.riderMode = juce::jlimit (
            0, 3, static_cast<int> (std::lround (v4ReadApvtsDenorm ("rider_mode", 0.0f))));
        constexpr const char* modeTags[4] { "RMS", "LUFS", "PEAK", "VU" };
        const float cleanMeas = std::round (st.riderMeasuredDb * 10.0f) * 0.1f + 0.0f;
        const float cleanTgt = std::round (st.riderTargetDb * 10.0f) * 0.1f + 0.0f;
        const float shownGain = st.riderAuto ? st.riderGainDb : st.riderManualDb;
        const float cleanGain = std::round (shownGain * 10.0f) * 0.1f + 0.0f;
        st.hudLeft = juce::String (modeTags[st.riderMode]) + " " + juce::String (cleanMeas, 1)
                     + " dB" + sep + "TGT " + juce::String (cleanTgt, 1) + " dB";
        st.hudRight = (st.riderAuto ? "AUTO " : "GAIN ")
                      + juce::String (cleanGain >= 0.05f ? "+" : "")
                      + juce::String (cleanGain, 1) + " dB";
    }
    else if (kind == mibox::ModuleKind::limiter)
    {
        st.limiterGainDb = v4ReadApvtsDenorm ("limiter_gain", 0.0f);
        st.limiterCeilingDb = v4ReadApvtsDenorm ("limiter_ceiling", -0.3f);
        st.limiterGrDb = audioProcessor.getLimiterGrDb();
        st.limiterOutDb = audioProcessor.getLimiterOutDb();
        st.limiterMode = juce::jlimit (
            0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("limiter_mode", 0.0f))));
        constexpr const char* limModes[3] { "TRANSPARENT", "PUNCH", "TRUE PEAK" };
        const float cleanGr = std::round (st.limiterGrDb * 10.0f) * 0.1f;
        const float cleanCeil = std::round (st.limiterCeilingDb * 10.0f) * 0.1f;
        st.hudLeft = juce::String (limModes[st.limiterMode]) + sep + "CEIL "
                     + juce::String (cleanCeil, 1) + " dB";
        st.hudRight = "GR " + (cleanGr > 0.05f ? ("-" + juce::String (cleanGr, 1)) : juce::String ("0.0")) + " dB";
    }
    else if (kind == mibox::ModuleKind::clipper)
    {
        st.clipperDriveDb = v4ReadApvtsDenorm ("clipper_drive", 0.0f);
        st.clipperCeilingDb = v4ReadApvtsDenorm ("clipper_ceiling", 0.0f);
        st.clipperKnee01 = v4ReadApvtsDenorm ("clipper_knee", 0.5f);
        st.clipperClipDb = audioProcessor.getClipperClipDb();
        st.clipperInDb = audioProcessor.getClipperInDb();
        st.clipperSoftMode = v4ReadApvtsDenorm ("clipper_soft_mode", 0.0f) >= 0.5f;
        st.clipperCurve = juce::jlimit (
            0, 3, static_cast<int> (std::lround (v4ReadApvtsDenorm ("clipper_curve", 0.0f))));
        constexpr const char* curveNames[4] { "TANH", "CUBIC", "ARCTAN", "QUINTIC" };
        const float cleanClip = std::round (st.clipperClipDb * 10.0f) * 0.1f;
        st.hudLeft = st.clipperSoftMode
                         ? (juce::String ("SOFT") + sep + curveNames[st.clipperCurve])
                         : juce::String ("HARD CLIP");
        st.hudRight = "CLIP " + (cleanClip > 0.05f ? ("-" + juce::String (cleanClip, 1)) : juce::String ("0.0")) + " dB";
    }
    else if (kind == mibox::ModuleKind::autotune)
    {
        st.tonicIndex = juce::jmax (0, tuningTonicBox.getSelectedId() - 1);
        st.modeIndex = juce::jmax (0, tuningModeBox.getSelectedId() - 1);
        st.autoTuneDetectedHz = telem.autoTuneDetectedHz;
        st.autoTuneTargetHz = telem.autoTuneTargetHz;
        st.autoTuneConfidence = telem.autoTuneConfidence;
        st.autoTuneEngaged = telem.autoTuneEngaged;
        st.autoTuneToleranceCents = v4ReadApvtsDenorm ("autotune_tolerance", 10.0f);

        static constexpr const char* noteNames[12] {
            "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
        };
        if (telem.autoTuneDetectedHz > 20.0f)
        {
            const float midi = 69.0f + 12.0f * std::log2 (telem.autoTuneDetectedHz / 440.0f);
            const int midiInt = juce::jlimit (0, 127, juce::roundToInt (midi));
            st.detectedPitchClass = midiInt % 12;
            st.detectedNote = juce::String (noteNames[st.detectedPitchClass]) + juce::String (midiInt / 12 - 1);
            // Chromatic cents relative to detectedNote so needle and note name always agree.
            st.centsOffset = juce::jlimit (-50.0f, 50.0f, (midi - static_cast<float> (midiInt)) * 100.0f);
        }
        else
        {
            st.detectedNote = "--";
            st.detectedPitchClass = -1;
            st.centsOffset = 0.0f;
        }
        if (telem.autoTuneTargetHz > 20.0f)
        {
            const float targetMidi = 69.0f + 12.0f * std::log2 (telem.autoTuneTargetHz / 440.0f);
            const int targetInt = juce::jlimit (0, 127, juce::roundToInt (targetMidi));
            st.targetPitchClass = targetInt % 12;
            st.targetNote = juce::String (noteNames[st.targetPitchClass]) + juce::String (targetInt / 12 - 1);
        }
        else
        {
            st.targetPitchClass = -1;
            st.targetNote = {};
        }
        st.hudLeft = (tuningTonicBox.getText().isNotEmpty() ? tuningTonicBox.getText() : juce::String ("C"))
                     + sep
                     + (tuningModeBox.getText().isNotEmpty() ? tuningModeBox.getText().toUpperCase() : juce::String ("CHROMATIC"));
        const int lockPct = juce::roundToInt (juce::jlimit (0.0f, 1.0f, telem.autoTuneConfidence) * 100.0f);
        st.hudRight = telem.autoTuneEngaged
                          ? ("CORRECTING" + sep + "LOCK " + juce::String (lockPct) + "%")
                          : (telem.autoTuneDetectedHz > 20.0f
                                 ? ("MONITOR" + sep + "LOCK " + juce::String (lockPct) + "%")
                                 : juce::String ("MONITOR" + sep + "IDLE"));
    }

    v4ModuleVisualStage->setState (st);
}

void FirstAudioProcessorEditor::syncV4ActiveControlsFromApvts()
{
    if (v4RackEntries.empty() || v4SelectedIndex < 0
        || v4SelectedIndex >= static_cast<int> (v4RackEntries.size()))
        return;

    const auto& item = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)];
    const auto mixId = v4SelectedMixParamId();
    if (mixId.isNotEmpty() && ! v4ModuleMixSlider.isMouseButtonDown())
    {
        const float liveMix = v4ReadApvtsDenorm (mixId, 100.0f);
        if (std::abs (static_cast<float> (v4ModuleMixSlider.getValue()) - liveMix) > 0.05f)
            v4ModuleMixSlider.setValue (liveMix, juce::dontSendNotification);
    }
    const auto agId = v4SelectedAutoGainParamId();
    if (agId.isNotEmpty() && ! v4ModuleAutoGainButton.isMouseButtonDown())
    {
        const bool liveAg = v4ReadApvtsDenorm (agId, 1.0f) >= 0.5f;
        if (v4ModuleAutoGainButton.getToggleState() != liveAg)
            v4ModuleAutoGainButton.setToggleState (liveAg, juce::dontSendNotification);
    }
    const auto stLinkId = v4SelectedStLinkParamId();
    if (stLinkId.isNotEmpty() && ! v4ModuleStLinkSlider.isMouseButtonDown())
    {
        const float liveStLink = v4ReadApvtsDenorm (stLinkId, 100.0f);
        if (std::abs (static_cast<float> (v4ModuleStLinkSlider.getValue()) - liveStLink) > 0.05f)
            v4ModuleStLinkSlider.setValue (liveStLink, juce::dontSendNotification);
    }

    if (v4RackStrip != nullptr)
    {
        for (std::size_t i = 0; i < v4RackEntries.size(); ++i)
        {
            const auto& e = v4RackEntries[i].entry;
            const auto id = mixParamIdForModule (e.kind, e.instance);
            if (id.isNotEmpty())
                v4RackStrip->updateCardMix (static_cast<int> (i), v4ReadApvtsDenorm (id, 100.0f));
        }
    }

    if (v4SelectedIsEq() && v4EqView != nullptr)
    {
        const bool anyEqDrag = v4EqFreqSlider.isMouseButtonDown()
                               || v4EqGainSlider.isMouseButtonDown()
                               || v4EqQSlider.isMouseButtonDown()
                               || v4EqDynSlider.isMouseButtonDown()
                               || v4EqThreshSlider.isMouseButtonDown()
                               || v4EqOutSlider.isMouseButtonDown();
        if (! anyEqDrag && ! juce::Component::isMouseButtonDownAnywhere())
        {
            const auto inst = juce::String (item.entry.instance);
            const auto& cur = v4EqView->getParams();
            const float outDb = v4ReadApvtsDenorm ("ins_eq" + inst + "_out_gain", 0.0f);
            bool changed = std::abs (outDb - cur.outGainDb) > 0.02f;
            for (int b = 0; ! changed && b < cur.activeBands; ++b)
            {
                const auto bp = "ins_eq" + inst + "_b" + juce::String (b + 1) + "_";
                const auto& cb = cur.bands[static_cast<std::size_t> (b)];
                if (std::abs (v4ReadApvtsDenorm (bp + "freq", cb.freqHz) - cb.freqHz) > 0.5f
                    || std::abs (v4ReadApvtsDenorm (bp + "gain", cb.gainDb) - cb.gainDb) > 0.02f
                    || std::abs (v4ReadApvtsDenorm (bp + "q", cb.q) - cb.q) > 0.005f
                    || std::abs (v4ReadApvtsDenorm (bp + "dyn_range", cb.dynRangeDb) - cb.dynRangeDb) > 0.02f
                    || std::abs (v4ReadApvtsDenorm (bp + "dyn_thresh", cb.dynThresholdDb) - cb.dynThresholdDb) > 0.05f
                    || static_cast<int> (std::lround (v4ReadApvtsDenorm (bp + "type", static_cast<float> (cb.type))))
                           != static_cast<int> (cb.type))
                    changed = true;
            }
            if (changed)
                loadV4EqFromApvts (item.entry.instance);
        }
    }
    else if (v4SelectedIsInsert())
    {
        const bool isCustomMb = (item.entry.kind == mibox::ModuleKind::insertComp
                                 && v4LastCompModeShown == 6
                                 && audioProcessor.getInsertCompMultibandConfig (item.entry.instance).mb.customPerBand);
        if (isCustomMb)
        {
            syncV4MbBandSlidersFromConfig (item.entry.instance);
        }
        else
        {
            for (std::size_t i = 0; i < v4ActiveInsertParamIds.size() && i < v4InsertSliders.size(); ++i)
            {
                if (v4InsertSliders[i].isMouseButtonDown())
                    continue;
                const float live = v4ReadApvtsDenorm (v4ActiveInsertParamIds[i],
                                                      static_cast<float> (v4InsertSliders[i].getValue()));
                if (std::abs (static_cast<float> (v4InsertSliders[i].getValue()) - live) > 1.0e-4f)
                    v4InsertSliders[i].setValue (live, juce::dontSendNotification);
            }
        }
        if (v4SelectedIsInsert() && item.entry.kind == mibox::ModuleKind::insertComp)
        {
            const int liveMode = juce::jlimit (
                0, 7, static_cast<int> (std::lround (v4ReadApvtsDenorm (
                          "ins_comp" + juce::String (item.entry.instance) + "_mode", 0.0f))));
            if (liveMode != v4LastCompModeShown)
            {
                configureV4InsertSliders (item.entry.kind, item.entry.instance);
                layoutV4Shell();
            }
            else
            {
                for (std::size_t m = 0; m < v4CompModeButtons.size(); ++m)
                    if (v4CompModeButtons[m].getToggleState() != (static_cast<int> (m) == liveMode))
                        v4CompModeButtons[m].setToggleState (static_cast<int> (m) == liveMode,
                                                             juce::dontSendNotification);
            }
        }
        for (int c = 0; c < v4ActiveInsertChoiceCount && c < static_cast<int> (v4InsertChoiceBoxes.size()); ++c)
        {
            const auto ci = static_cast<std::size_t> (c);
            if (v4InsertChoiceParamIds[ci].isNotEmpty())
            {
                const int liveIdx = juce::jmax (
                    0, static_cast<int> (std::lround (v4ReadApvtsDenorm (v4InsertChoiceParamIds[ci], 0.0f))));
                if (v4InsertChoiceBoxes[ci].getSelectedId() != liveIdx + 1)
                    v4InsertChoiceBoxes[ci].setSelectedId (liveIdx + 1, juce::dontSendNotification);
            }
        }
        if (v4InsertToggleParamId.isNotEmpty())
        {
            const bool liveOn = v4ReadApvtsDenorm (v4InsertToggleParamId, 0.0f) >= 0.5f;
            if (v4InsertToggleButton.getToggleState() != liveOn)
                v4InsertToggleButton.setToggleState (liveOn, juce::dontSendNotification);
        }
    }
    else if (item.entry.kind == mibox::ModuleKind::rider)
    {
        const bool autoOn = v4ReadApvtsDenorm ("rider_auto", 0.0f) >= 0.5f;
        const float targetAlpha = autoOn ? 1.0f : 0.52f;
        for (std::size_t idx : { std::size_t { 100 }, std::size_t { 101 }, std::size_t { 102 } })
        {
            if (std::abs (controls[idx].getAlpha() - targetAlpha) > 0.01f)
            {
                controlLabels[idx].setAlpha (targetAlpha);
                controls[idx].setAlpha (targetAlpha);
            }
        }
    }
    else if (item.entry.kind == mibox::ModuleKind::clipper)
    {
        const bool softOn = v4ReadApvtsDenorm ("clipper_soft_mode", 0.0f) >= 0.5f;
        const float targetAlpha = softOn ? 1.0f : 0.52f;
        if (std::abs (controls[112].getAlpha() - targetAlpha) > 0.01f)
        {
            controlLabels[112].setAlpha (targetAlpha);
            controls[112].setAlpha (targetAlpha);
            clipperCurveLabel.setAlpha (targetAlpha);
            clipperCurveBox.setAlpha (targetAlpha);
        }
    }
    else if (item.entry.kind == mibox::ModuleKind::delay)
    {
        const bool syncNow = delaySyncButton.getToggleState();
        const int bpmTenths = juce::roundToInt (audioProcessor.getDeckTempoBpm() * 10.0);
        if (syncNow != v4LastDelaySyncShown || (syncNow && bpmTenths != v4LastDelayBpmTenths))
        {
            v4LastDelaySyncShown = syncNow;
            v4LastDelayBpmTenths = bpmTenths;
            controls[23].updateText();
        }
    }
}

void FirstAudioProcessorEditor::updateV4SelectionWidgets()
{
    v4ModuleMixSlider.setValue (
        v4ReadApvtsDenorm (v4SelectedMixParamId(), 100.0f), juce::dontSendNotification);
    v4ModuleStLinkSlider.setValue (
        v4ReadApvtsDenorm (v4SelectedStLinkParamId(), 100.0f), juce::dontSendNotification);
    v4ModuleAutoGainButton.setToggleState (
        v4ReadApvtsDenorm (v4SelectedAutoGainParamId(), 1.0f) >= 0.5f, juce::dontSendNotification);

    const bool hasSelection = v4SelectedIndex >= 0
                              && v4SelectedIndex < static_cast<int> (v4RackEntries.size());
    const bool isIns = v4SelectedIsInsert();
    const bool isEq = v4SelectedIsEq();

    v4BypassInsertButton.setEnabled (hasSelection);
    v4ModuleStLinkSlider.setEnabled (hasSelection);
    v4ModuleAutoGainButton.setEnabled (hasSelection);
    v4RemoveInsertButton.setEnabled (hasSelection);
    v4ResetOrderButton.setEnabled (audioProcessor.isCustomCoreOrder()
                                   || audioProcessor.hasRemovedCoreModules());

    if (hasSelection)
    {
        const auto& entry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
        v4BypassInsertButton.setToggleState (entry.bypass, juce::dontSendNotification);
        const float ctrlAlpha = entry.bypass ? 0.58f : 1.0f;
        for (auto& s : v4InsertSliders)
            s.setAlpha (ctrlAlpha);
        for (auto& c : controls)
            c.setAlpha (ctrlAlpha);

        // Propagate the active module's jewel accent into MIX bar, sub-view tabs, and module knobs
        const auto activeAccent = isIns
                                      ? insertJewelAccent (darkTheme)
                                      : (entry.kind == mibox::ModuleKind::tape
                                             ? j37panel::paletteFor (darkTheme).accent
                                             : studioJewelAccent (
                                                   j37panel::containerSpecs[static_cast<std::size_t> (entry.kind)].accent,
                                                   darkTheme));
        const auto argb = static_cast<juce::int64> (activeAccent.getARGB());
        v4ModuleMixSlider.getProperties().set ("mibox_accent", argb);
        v4ModuleStLinkSlider.getProperties().set ("mibox_accent", argb);
        v4ModuleAutoGainButton.getProperties().set ("mibox_accent", argb);
        for (auto& b : v4SubViewButtons)
            b.getProperties().set ("mibox_accent", argb);
        for (auto& b : v4CompModeButtons)
            b.getProperties().set ("mibox_accent", argb);
        for (auto& s : controls)
            s.getProperties().set ("mibox_accent", argb);
        for (auto& s : autoTuneControls)
            s.getProperties().set ("mibox_accent", argb);
        for (auto& s : v4InsertSliders)
            s.getProperties().set ("mibox_accent", argb);
        for (auto* eqS : { &v4EqFreqSlider, &v4EqGainSlider, &v4EqQSlider,
                           &v4EqDynSlider, &v4EqThreshSlider, &v4EqOutSlider })
            eqS->getProperties().set ("mibox_accent", argb);
    }

    if (isIns)
    {
        const auto& entry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
        v4BypassInsertButton.setToggleState (entry.bypass, juce::dontSendNotification);
        const float ctrlAlpha = entry.bypass ? 0.58f : 1.0f;
        for (auto& s : v4InsertSliders)
            s.setAlpha (ctrlAlpha);
        for (auto& c : controls)
            c.setAlpha (ctrlAlpha);
        for (auto& b : v4SubViewButtons)
            b.setVisible (false);

        if (isEq)
        {
            v4ActiveInsertParamIds.clear();
            loadV4EqFromApvts (entry.instance);
        }
        else
        {
            configureV4InsertSliders (entry.kind, entry.instance);
        }
    }
    else if (v4SelectedIndex >= 0 && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
    {
        v4ActiveInsertParamIds.clear();
        const auto kindIdx = static_cast<std::size_t> (
            v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind);
        if (kindIdx < j37panel::numContainers)
        {
            const auto& spec = j37panel::containerSpecs[kindIdx];
            const int activeSub = juce::jlimit (
                0, juce::jmax (0, static_cast<int> (spec.subViewCount) - 1),
                v4SubViewPerContainer[kindIdx]);
            v4SubViewPerContainer[kindIdx] = activeSub;
            for (std::size_t i = 0; i < v4SubViewButtons.size(); ++i)
            {
                const bool hasSub = i < spec.subViewCount;
                if (hasSub)
                {
                    v4SubViewButtons[i].setButtonText (xlat (spec.subViews[i].label));
                    v4SubViewButtons[i].setToggleState (
                        static_cast<int> (i) == activeSub, juce::dontSendNotification);
                }
            }
        }
    }
}

void FirstAudioProcessorEditor::layoutV4Shell()
{
    // setUpWindowAndSize() calls setSize() before setUpV4Shell() creates v4RackStrip.
    if (v4RackStrip == nullptr)
        return;

    const bool parameterSheetWasOpen = parameterSheet != nullptr && parameterSheet->isOpen();
    const bool helpSheetWasOpen = helpSheet != nullptr && helpSheet->isOpen();
    const bool presetBrowserWasOpen
        = presetBrowserOverlay != nullptr && presetBrowserOverlay->isVisible();

    // Hide all children cleanly before placing only the active V4 shell surfaces.
    for (int i = 0; i < getNumChildComponents(); ++i)
        getChildComponent (i)->setVisible (false);

    mibox::ui::SafeAreaInsets safeInsets {};
#if defined (JUCE_ANDROID) || defined (JUCE_IOS)
    {
        const auto& displays = juce::Desktop::getInstance().getDisplays();
        const auto* disp = displays.getDisplayForRect (getScreenBounds());
        if (disp == nullptr)
            disp = displays.getPrimaryDisplay();
        if (disp != nullptr)
        {
            safeInsets.top = juce::jmax (0, disp->safeAreaInsets.getTop());
            safeInsets.bottom = juce::jmax (disp->safeAreaInsets.getBottom(),
                                            disp->keyboardInsets.getBottom());
            safeInsets.left = juce::jmax (0, disp->safeAreaInsets.getLeft());
            safeInsets.right = juce::jmax (0, disp->safeAreaInsets.getRight());
        }
    }
#endif

    v4Bounds = mibox::ui::computeV4ShellBounds (getWidth(), getHeight(), levelsVisible,
                                                v4PickerOpen, v4AllExpanded,
                                                v4PortraitDetailOpen, safeInsets);
    const auto ff = v4Bounds.formFactor;
    const bool isPhonePortrait = ff == mibox::ui::UiFormFactor::phonePortrait;
    const bool isPhoneLandscape = ff == mibox::ui::UiFormFactor::phoneLandscape;
    const bool isTouch = mibox::ui::isTouchFormFactor (ff);
    const bool isCompactDesktop = ff == mibox::ui::UiFormFactor::desktopCompact;

    // Make rotary and linear controls crisp and responsive under thumb drags on touch
    const auto applyDragSens = [] (juce::Slider& s, int target)
    {
        if (s.getMouseDragSensitivity() != target)
            s.setMouseDragSensitivity (target);
    };
    const int mainDragSens = isTouch ? 145 : 280;
    const int auxDragSens = isTouch ? 145 : 260;
    for (auto& s : controls)
        applyDragSens (s, mainDragSens);
    for (auto& s : autoTuneControls)
        applyDragSens (s, mainDragSens);
    for (auto& s : v4InsertSliders)
        applyDragSens (s, mainDragSens);
    for (auto& s : v4MasterSliders)
        applyDragSens (s, auxDragSens);
    for (auto* eqS : { &v4EqFreqSlider, &v4EqGainSlider, &v4EqQSlider,
                       &v4EqDynSlider, &v4EqThreshSlider, &v4EqOutSlider })
        applyDragSens (*eqS, auxDragSens);

    // Hide desktop resize corner on phone layouts and keep component form factors in sync
    setResizable (true, ! isTouch);
    v4RackStrip->setFormFactor (ff);
    if (v4EqView != nullptr)
        v4EqView->setFormFactor (ff);

    // -------------------------------------------------------------------------
    //  1. TOP BAR (50 px standard / 46 px compact / 48 px portrait / 40 px landscape)
    // -------------------------------------------------------------------------
    auto top = toJuceRect (v4Bounds.topBar).reduced (10, isTouch ? 3 : 6);
    const int btnH = isTouch ? juce::jlimit (30, 42, top.getHeight())
                             : juce::jlimit (24, 32, top.getHeight());
    const int btnY = top.getY() + (top.getHeight() - btnH) / 2;

    const int wordmarkW = isPhonePortrait ? (getWidth() < 360 ? 48 : 62)
                                          : (isCompactDesktop ? 76 : 86);
    titleLabel.setFont (j37panel::panelFont (
        uiFontSize (isPhonePortrait ? 17.0f : 20.0f), juce::Font::bold));
    titleLabel.setJustificationType (juce::Justification::centredLeft);
    // Offset 10 px right to leave space for the vertical accent brand bar painted in paintV4Shell()
    titleLabel.setBounds (top.getX() + 10, top.getY(), wordmarkW, top.getHeight());
    titleLabel.setVisible (true);

    // Right-aligned utilities & monitors
    int rx = top.getRight();
    const auto placeTopRight = [&] (juce::Component& c, int w)
    {
        rx -= w;
        c.setBounds (rx, btnY, w, btnH);
        c.setVisible (true);
        rx -= (isPhonePortrait ? 3 : 5);
    };

    placeTopRight (v4SettingsButton, isPhonePortrait ? 34 : 34); // Vector gear icon
    placeTopRight (v4EngineButton, isPhonePortrait ? 48 : (isCompactDesktop ? 56 : 64));
    if (! isPhonePortrait)
        placeTopRight (v4AssistButton, isCompactDesktop ? 48 : 56);
    placeTopRight (bypassButton, isPhonePortrait ? 56 : (isCompactDesktop ? 62 : 70));
    if (! isPhonePortrait)
        placeTopRight (deltaButton, isCompactDesktop ? 54 : 62);
    if (isTouch || isCompactDesktop)
        placeTopRight (v4IoSheetButton, isPhonePortrait ? 32 : 42);
    if (! isTouch && ! isCompactDesktop)
        placeTopRight (levelsButton, 68);

    // Center workflow cluster (desktop & landscape): Segmented [A | B], [COPY -> B], Undo/Redo, Dice
    if (! isPhonePortrait)
    {
        rx -= 6;
        placeTopRight (randomButton, isCompactDesktop ? 30 : 32);
        placeTopRight (redoButton, 28);
        placeTopRight (undoButton, 28);
        if (! isPhoneLandscape)
            placeTopRight (copyBButton, isCompactDesktop ? 44 : 68);
        placeTopRight (compareButton, isCompactDesktop ? 50 : 56);
    }

    // Preset Browser pill + quick < > preset steppers fill center-left space cleanly
    const int pillX = top.getX() + wordmarkW + 18;
    const bool showPresetStepper = ! isPhonePortrait && (rx - pillX) >= 186;
    if (showPresetStepper)
    {
        rx -= 2;
        const int stepW = isTouch ? 32 : 26;
        placeTopRight (v4PresetNextButton, stepW);
        placeTopRight (v4PresetPrevButton, stepW);
        rx -= 2;
    }
    const int pillW = juce::jmax (24, rx - pillX - 6);
    refreshV4PresetPillCaption();
    presetBrowserButton.setBounds (pillX, btnY, pillW, btnH);
    presetBrowserButton.setVisible (pillW >= 28);

    // -------------------------------------------------------------------------
    //  2. UNIFIED RACK STRIP + INLINE 6-TYPE PICKER
    // -------------------------------------------------------------------------
    if (v4Bounds.showRackStrip && ! v4Bounds.rackStrip.empty())
    {
        v4RackStrip->setBounds (toJuceRect (v4Bounds.rackStrip));
        v4RackStrip->setVisible (true);
    }

    if (v4PickerOpen && ! v4Bounds.pickerBar.empty())
    {
        auto pb = toJuceRect (v4Bounds.pickerBar).reduced (6, 4);
        const auto query = v4PickerSearch.getText().trim().toLowerCase();

        // Filter row: search + category pills (ALL/SAT/MOD/FILTER/FX/INS) + PRE/MID/POST zone pills
        auto filterRow = pb.removeFromTop (isPhonePortrait ? 26 : 24);
        pb.removeFromTop (5);

        if (! isPhonePortrait)
        {
            v4PickerSearch.setBounds (filterRow.removeFromLeft (juce::jmin (116, filterRow.getWidth() / 6)));
            v4PickerSearch.setVisible (true);
            filterRow.removeFromLeft (6);

            const int catW = filterRow.getWidth() < 560 ? 38 : 48;
            for (std::size_t cat = 0; cat < v4PickerCategoryButtons.size(); ++cat)
            {
                v4PickerCategoryButtons[cat].setBounds (filterRow.removeFromLeft (catW));
                v4PickerCategoryButtons[cat].setVisible (true);
                filterRow.removeFromLeft (3);
            }

            const int zW = 40;
            for (int z = 2; z >= 0; --z)
            {
                v4PickerZoneButtons[static_cast<std::size_t> (z)].setBounds (filterRow.removeFromRight (zW));
                v4PickerZoneButtons[static_cast<std::size_t> (z)].setVisible (true);
                filterRow.removeFromRight (3);
            }
        }
        else
        {
            v4PickerSearch.setBounds (filterRow.removeFromLeft (filterRow.getWidth() / 2));
            v4PickerSearch.setVisible (true);
            filterRow.removeFromLeft (4);
            const int zW = juce::jmax (1, (filterRow.getWidth() - 6) / 3);
            for (std::size_t z = 0; z < 3; ++z)
            {
                v4PickerZoneButtons[z].setBounds (filterRow.removeFromLeft (zW));
                v4PickerZoneButtons[z].setVisible (true);
                filterRow.removeFromLeft (3);
            }
            auto catRow = pb.removeFromTop (24);
            pb.removeFromTop (4);
            const int catW = juce::jmax (1, (catRow.getWidth() - 15) / 6);
            for (std::size_t cat = 0; cat < v4PickerCategoryButtons.size(); ++cat)
            {
                v4PickerCategoryButtons[cat].setBounds (catRow.removeFromLeft (catW));
                v4PickerCategoryButtons[cat].setVisible (true);
                catRow.removeFromLeft (3);
            }
        }

        const auto matchesCategory = [cat = v4PickerCategory] (mibox::ModuleKind kind) noexcept -> bool
        {
            using K = mibox::ModuleKind;
            if (cat == 0) return true;
            if (cat == 1) return kind == K::preamp || kind == K::diBox
                                 || mibox::isSaturationFlavorKind (kind) || kind == K::ampCab
                                 || kind == K::exciter;
            if (cat == 2) return kind == K::fxChorus || kind == K::fxFlanger || kind == K::fxPhaser
                                 || kind == K::fxTremolo || kind == K::fxVibrato || kind == K::fxRotary
                                 || kind == K::vocalVoices;
            if (cat == 3) return kind == K::fxWah || kind == K::fxComb || kind == K::fxFormant
                                 || kind == K::insertEq || kind == K::insertFilter
                                 || kind == K::rider || kind == K::cleanup
                                 || kind == K::limiter || kind == K::clipper
                                 || kind == K::antiResonant || kind == K::gate
                                 || kind == K::unmask || kind == K::masterAutoEq
                                 || kind == K::utility || kind == K::stereoControl;
            if (cat == 4) return kind == K::fxCrusher || kind == K::fxRingMod || kind == K::fxPitch
                                 || kind == K::fxVocoder || kind == K::fxGranular || kind == K::fxSpectral
                                 || kind == K::subfund
                                 || mibox::isBaseCoreKind (kind);
            if (cat == 5) return mibox::isInsertKind (kind);
            return true;
        };

        std::vector<juce::TextButton*> visibleButtons;
        // Include any removed core modules matching category/search first so any module can be restored
        const auto liveChain = audioProcessor.getChainState();
        for (std::size_t c = 0; c < j37panel::numContainers; ++c)
        {
            const auto kind = static_cast<mibox::ModuleKind> (c);
            if (! liveChain.isCoreRemoved (kind) || ! matchesCategory (kind))
                continue;
            v4CoreRestoreButtons[c].setButtonText (
                juce::String ("+ ") + xlat (j37panel::containerSpecs[c].name));
            if (query.isEmpty()
                || v4CoreRestoreButtons[c].getButtonText().toLowerCase().contains (query))
                visibleButtons.push_back (&v4CoreRestoreButtons[c]);
        }
        constexpr mibox::ModuleKind pickerKinds[3] {
            mibox::ModuleKind::insertEq,
            mibox::ModuleKind::insertComp,
            mibox::ModuleKind::insertFilter
        };
        constexpr const char* pickerNames[3] { "EQ", "COMP", "FILTER" };
        auto countInsertUsed = [&liveChain] (mibox::ModuleKind k) -> int
        {
            int used = 0;
            auto scan = [&] (const std::vector<mibox::ChainEntry>& v)
            {
                for (const auto& e : v)
                    if (e.kind == k)
                        ++used;
            };
            scan (liveChain.pre);
            scan (liveChain.mid);
            scan (liveChain.post);
            return used;
        };
        for (int i = 0; i < 3; ++i)
        {
            const bool maxed = countInsertUsed (pickerKinds[i]) >= mibox::maxLaunchInsertInstances;
            v4PickerButtons[static_cast<std::size_t> (i)].setButtonText (
                juce::String ("+ ") + pickerNames[i] + (maxed ? " (MAX)" : ""));
            v4PickerButtons[static_cast<std::size_t> (i)].setEnabled (! maxed);
            if (! matchesCategory (pickerKinds[i]))
                continue;
            const auto txt = v4PickerButtons[static_cast<std::size_t> (i)].getButtonText().toLowerCase();
            if (query.isEmpty() || txt.contains (query))
                visibleButtons.push_back (&v4PickerButtons[static_cast<std::size_t> (i)]);
        }

        for (auto& b : v4CoreRestoreButtons)
            b.setVisible (false);
        for (auto& b : v4PickerButtons)
            b.setVisible (false);

        const int nShow = juce::jmax (1, static_cast<int> (visibleButtons.size()));
        const int viewW = juce::jmax (1, pb.getWidth());
        const int cols = isPhonePortrait ? juce::jmin (2, nShow)
                                         : (viewW >= 960 ? juce::jmin (9, nShow)
                                                         : (viewW >= 540 ? juce::jmin (6, nShow) : juce::jmin (4, nShow)));
        const int rows = (nShow + cols - 1) / cols;
        const int gap = 4;
        const int sbW = isTouch ? 10 : 6;
        const int contentW = juce::jmax (1, viewW - sbW);
        const int cw = juce::jmax (1, (contentW - gap * (cols - 1)) / cols);
        const int ch = isTouch ? 44 : 28;
        const int contentH = juce::jmax (pb.getHeight(), rows * ch + juce::jmax (0, rows - 1) * gap);

        v4PickerViewport.setScrollBarThickness (isTouch ? 8 : 5);
        v4PickerViewport.setBounds (pb);
        v4PickerViewport.setVisible (true);
        v4PickerContent.setSize (contentW, contentH);
        for (int k = 0; k < static_cast<int> (visibleButtons.size()); ++k)
        {
            const int r = k / cols;
            const int c = k % cols;
            auto* btn = visibleButtons[static_cast<std::size_t> (k)];
            btn->setBounds (c * (cw + gap), r * (ch + gap), cw, ch);
            btn->setVisible (true);
        }
    }

    // -------------------------------------------------------------------------
    //  3. MODULE CANVAS (Header + Real Core Container Controls OR Insert Editor)
    // -------------------------------------------------------------------------
    if (v4Bounds.showModuleCanvas && ! v4Bounds.moduleCanvas.empty())
    {
        auto hdr = toJuceRect (v4Bounds.canvasHeader);
        const int hBtnH = isTouch ? juce::jlimit (28, 34, hdr.getHeight() - 2)
                                  : juce::jlimit (24, 30, hdr.getHeight() - 4);
        const int hBtnY = hdr.getY() + (hdr.getHeight() - hBtnH) / 2;

        int hx = hdr.getX();
        if (isPhonePortrait)
        {
            v4BackButton.setBounds (hx, hdr.getY() + (hdr.getHeight() - 34) / 2, 68, 34);
            v4BackButton.setVisible (true);
            hx += 74;
        }

        // Reserve space on the left for painted title (+ "SIGNAL PATH /" on desktopStandard only)
        hx += isPhonePortrait ? 108 : ((isCompactDesktop || isPhoneLandscape) ? 148 : 228);

        // Right-aligned header actions sized dynamically to fit English & Ukrainian labels cleanly
        int hrx = hdr.getRight();
        const auto placeHdrRight = [&] (juce::Component& c, int w)
        {
            hrx -= w;
            c.setBounds (hrx, hBtnY, w, hBtnH);
            c.setVisible (true);
            hrx -= 4;
        };
        const auto fitHdrBtnW = [] (const juce::TextButton& b, int minW, int maxW)
        {
            const auto f = j37panel::panelFont (10.5f, juce::Font::bold);
            const int measured = juce::roundToInt (
                juce::GlyphArrangement::getStringWidth (f, b.getButtonText())) + 16;
            return juce::jlimit (minW, maxW, measured);
        };

        const bool hasSelection = v4SelectedIndex >= 0
                                  && v4SelectedIndex < static_cast<int> (v4RackEntries.size());
        const bool isIns = v4SelectedIsInsert();
        const bool isTapeDesktop = ! isTouch && ! isIns && hasSelection
                                   && v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind
                                          == mibox::ModuleKind::tape;

        if (hasSelection)
        {
            if (isPhonePortrait)
            {
                placeHdrRight (v4BypassInsertButton, fitHdrBtnW (v4BypassInsertButton, 56, 74));
                placeHdrRight (v4MoveRightButton, 30);
                placeHdrRight (v4MoveLeftButton, 30);
            }
            else
            {
                placeHdrRight (v4RemoveInsertButton, fitHdrBtnW (v4RemoveInsertButton, 54, 76));
                placeHdrRight (v4ResetModuleButton, fitHdrBtnW (v4ResetModuleButton, 48, 70));
                const auto selKind = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind;
                if (mibox::ui::hasModuleMiniPresets (selKind))
                {
                    const bool hasMiniActive = static_cast<bool> (
                        v4ModulePresetButton.getProperties().getWithDefault ("mibox_mini_active", false));
                    const int minPresetW = hasMiniActive ? 92 : 82;
                    const int maxPresetW = isCompactDesktop ? 124 : (hasMiniActive ? 156 : 98);
                    const int presetW = juce::jlimit (
                        minPresetW, maxPresetW,
                        juce::roundToInt (juce::GlyphArrangement::getStringWidth (
                            j37panel::panelFont (10.0f, juce::Font::bold),
                            v4ModulePresetButton.getButtonText())) + 38);
                    placeHdrRight (v4ModulePresetButton, presetW);
                    if (v4ModulePresetPopoverOpen)
                        positionV4ModulePresetPopover();
                }
                else
                {
                    v4ModulePresetButton.setVisible (false);
                }
                // On desktop 02 · TAPE, bypass and drag-reorder live cleanly on the rack card directly above,
                // keeping the module header calm and uncrowded for [J37] [15 ips] [Master Bus] + MIX.
                if (! isTapeDesktop)
                    placeHdrRight (v4BypassInsertButton, fitHdrBtnW (v4BypassInsertButton, 54, 72));
            }
        }
        else
        {
            v4ModulePresetButton.setVisible (false);
        }

        if ((audioProcessor.isCustomCoreOrder() || audioProcessor.hasRemovedCoreModules())
            && ! isPhonePortrait)
        {
            placeHdrRight (v4ResetOrderButton, fitHdrBtnW (v4ResetOrderButton, 82, 134));
        }

        if (hasSelection)
        {
            if (! isTapeDesktop && ! isPhonePortrait)
            {
                const int stepW = isTouch ? 30 : 26;
                placeHdrRight (v4MoveRightButton, stepW);
                placeHdrRight (v4MoveLeftButton, stepW);
            }

            if (isTapeDesktop && hrx - hx > 400)
            {
                hrx -= 6;
                placeHdrRight (tracksBox, isCompactDesktop ? 56 : 64);
                placeHdrRight (speedBox, isCompactDesktop ? 62 : 70);
                placeHdrRight (tapeTypeBox, isCompactDesktop ? 70 : 78);
                hrx -= 6;
            }
            else if (isTapeDesktop && hrx - hx > 290)
            {
                hrx -= 6;
                placeHdrRight (speedBox, 64);
                placeHdrRight (tapeTypeBox, 72);
                hrx -= 6;
            }

            const int mixSliderW = isPhonePortrait ? 88 : ((isCompactDesktop || isPhoneLandscape) ? 90 : 104);
            const int stLinkW = isPhonePortrait ? 88 : ((isCompactDesktop || isPhoneLandscape) ? 90 : 110);
            const auto agFont = j37panel::panelFont (9.8f, juce::Font::bold);
            const int agBtnW = juce::jlimit (
                82, 114,
                juce::roundToInt (juce::GlyphArrangement::getStringWidth (
                    agFont, v4ModuleAutoGainButton.getButtonText())) + 28);
            if (! isPhonePortrait && hrx - (mixSliderW + stLinkW + agBtnW + 8) > hx)
            {
                placeHdrRight (v4ModuleMixSlider, mixSliderW);
                placeHdrRight (v4ModuleStLinkSlider, stLinkW);
                placeHdrRight (v4ModuleAutoGainButton, agBtnW);
                v4ModuleMixLabel.setVisible (false); // Drawn cleanly inside the recessed MIX capsule
            }
        }

        // ---- Module Canvas Body ----
        auto body = toJuceRect (v4Bounds.canvasBody);

        // Empty chain clickable restore CTA so user is never stranded at 0 modules
        if (v4RackEntries.empty())
        {
            v4RestoreChainButton.setBounds (
                body.getCentreX() - 104, body.getCentreY() + 20, 208, isTouch ? 42 : 34);
            v4RestoreChainButton.setVisible (true);
        }
        else if (hasSelection && (isPhonePortrait || ! v4ModuleMixSlider.isVisible()
                                  || ! v4ModuleStLinkSlider.isVisible()
                                  || ! v4ModuleAutoGainButton.isVisible()))
        {
            // Dedicated Auto Gain + ST Link + Mix strip keeping exact [AUTO GAIN] [ST LINK] [MIX] order
            auto mixRow = body.removeFromTop (isPhonePortrait ? 36 : 26);
            body.removeFromTop (isPhonePortrait ? 6 : 4);
            const auto agFont = j37panel::panelFont (9.8f, juce::Font::bold);
            const int agRowW = juce::jlimit (
                82, 114,
                juce::roundToInt (juce::GlyphArrangement::getStringWidth (
                    agFont, v4ModuleAutoGainButton.getButtonText())) + 28);
            v4ModuleAutoGainButton.setBounds (mixRow.removeFromLeft (agRowW));
            v4ModuleAutoGainButton.setVisible (true);
            mixRow.removeFromLeft (6);
            const int halfW = juce::jmax (1, (mixRow.getWidth() - 6) / 2);
            v4ModuleStLinkSlider.setBounds (mixRow.removeFromLeft (halfW));
            v4ModuleStLinkSlider.setVisible (true);
            mixRow.removeFromLeft (6);
            v4ModuleMixSlider.setBounds (mixRow);
            v4ModuleMixSlider.setVisible (true);
            v4ModuleMixLabel.setVisible (false);

            if (isPhonePortrait)
            {
                auto actionRow = body.removeFromTop (34);
                body.removeFromTop (6);
                const int actGap = 5;
                const int remW = fitHdrBtnW (v4RemoveInsertButton, 54, 78);
                const int rstW = fitHdrBtnW (v4ResetModuleButton, 48, 72);
                const int undoW = 34;

                v4RemoveInsertButton.setBounds (actionRow.removeFromRight (remW));
                v4RemoveInsertButton.setVisible (true);
                actionRow.removeFromRight (actGap);

                v4ResetModuleButton.setBounds (actionRow.removeFromRight (rstW));
                v4ResetModuleButton.setVisible (true);
                actionRow.removeFromRight (actGap);

                redoButton.setBounds (actionRow.removeFromRight (undoW));
                redoButton.setVisible (true);
                actionRow.removeFromRight (actGap);

                undoButton.setBounds (actionRow.removeFromRight (undoW));
                undoButton.setVisible (true);

                const auto selKind = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind;
                if (mibox::ui::hasModuleMiniPresets (selKind) && actionRow.getWidth() >= 68)
                {
                    actionRow.removeFromRight (actGap);
                    v4ModulePresetButton.setBounds (actionRow);
                    v4ModulePresetButton.setVisible (true);
                    if (v4ModulePresetPopoverOpen)
                        positionV4ModulePresetPopover();
                }
                else
                {
                    v4ModulePresetButton.setVisible (false);
                }
            }
        }

        // Dedicated segmented sub-view bar right below header (zero collision with MIX / RESET ORDER / REMOVE!)
        if (! isIns && v4SelectedIndex >= 0
            && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
        {
            const auto kindIdx = static_cast<std::size_t> (
                v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind);
            if (kindIdx < j37panel::numContainers)
            {
                const auto& spec = j37panel::containerSpecs[kindIdx];
                if (spec.subViewCount > 0)
                {
                    auto subRow = body.removeFromTop (isTouch ? 32 : 28);
                    body.removeFromTop (8);
                    const int nSub = static_cast<int> (spec.subViewCount);
                    const int gap = 6;
                    const int maxPillW = isTouch ? 120 : 112;
                    const int subW = juce::jlimit (
                        58, maxPillW, (subRow.getWidth() - (nSub - 1) * gap) / nSub);
                    for (int s = 0; s < nSub; ++s)
                    {
                        v4SubViewButtons[static_cast<std::size_t> (s)].setBounds (
                            subRow.getX() + s * (subW + gap), subRow.getY(),
                            subW, subRow.getHeight());
                        v4SubViewButtons[static_cast<std::size_t> (s)].setVisible (true);
                    }
                }
            }
        }

        if (isIns)
        {
            if (v4SelectedIsEq() && v4EqView != nullptr)
            {
                const int dockedH = isTouch ? 122 : 52;
                auto docked = body.removeFromBottom (dockedH);
                body.removeFromBottom (6);
                v4EqView->setBounds (body);
                v4EqView->setVisible (true);

                // Docked selected-band controls: shape/actions + 6 labeled 3D PBR mini-knobs
                // (FREQ / GAIN / Q / DYN / THR / OUT — Pro-Q style Dynamic EQ)
                std::array<juce::Slider*, 6> eqSliders {
                    &v4EqFreqSlider, &v4EqGainSlider, &v4EqQSlider,
                    &v4EqDynSlider, &v4EqThreshSlider, &v4EqOutSlider
                };
                if (isTouch)
                {
                    auto row1 = docked.removeFromTop (34);
                    docked.removeFromTop (6);
                    const int rw1 = row1.getWidth() / 5;
                    v4EqTypeBox.setBounds (row1.removeFromLeft (rw1).reduced (2));
                    v4EqAddBandButton.setBounds (row1.removeFromLeft (rw1).reduced (2));
                    v4EqRemoveBandButton.setBounds (row1.removeFromLeft (rw1).reduced (2));
                    v4EqDynToggleButton.setBounds (row1.removeFromLeft (rw1).reduced (2));
                    v4EqFlatButton.setBounds (row1.reduced (2));

                    auto row2 = docked.removeFromTop (38);
                    docked.removeFromTop (4);
                    auto row3 = docked;
                    for (std::size_t i = 0; i < 6; ++i)
                    {
                        auto& row = (i < 3) ? row2 : row3;
                        const int cellW = juce::jmax (1, (i < 3 ? row2.getWidth() : row3.getWidth()) / 3);
                        auto cell = row.removeFromLeft (cellW).reduced (2, 0);
                        const int kSide = juce::jlimit (26, 34, cell.getHeight());
                        eqSliders[i]->setBounds (cell.getX(), cell.getCentreY() - kSide / 2, kSide, kSide);
                        v4EqControlLabels[i].setBounds (cell.getX() + kSide + 4, cell.getCentreY() - 14,
                                                        juce::jmax (28, cell.getWidth() - kSide - 4), 12);
                    }
                }
                else
                {
                    const int actH = 30;
                    const int actY = docked.getCentreY() - actH / 2;
                    const bool tight = docked.getWidth() < 760;
                    const int typeW = tight ? 78 : 88;
                    const int btnW = tight ? 50 : 58;
                    v4EqTypeBox.setBounds (docked.removeFromLeft (typeW).withY (actY).withHeight (actH).reduced (2, 0));
                    v4EqAddBandButton.setBounds (docked.removeFromLeft (btnW).withY (actY).withHeight (actH).reduced (2, 0));
                    v4EqRemoveBandButton.setBounds (docked.removeFromLeft (btnW).withY (actY).withHeight (actH).reduced (2, 0));
                    v4EqDynToggleButton.setBounds (docked.removeFromLeft (44).withY (actY).withHeight (actH).reduced (2, 0));
                    v4EqFlatButton.setBounds (docked.removeFromLeft (44).withY (actY).withHeight (actH).reduced (2, 0));
                    docked.removeFromLeft (6);

                    const int cellW = juce::jmax (1, docked.getWidth() / 6);
                    const int kSide = juce::jlimit (30, 38, docked.getHeight() - 6);
                    for (std::size_t i = 0; i < 6; ++i)
                    {
                        auto cell = docked.removeFromLeft (cellW).reduced (1, 0);
                        eqSliders[i]->setBounds (cell.getX(), cell.getCentreY() - kSide / 2, kSide, kSide);
                        v4EqControlLabels[i].setBounds (cell.getX() + kSide + 4, cell.getCentreY() - 15,
                                                        juce::jmax (34, cell.getWidth() - kSide - 5), 13);
                    }
                }

                v4EqTypeBox.setVisible (true);
                v4EqAddBandButton.setVisible (true);
                v4EqRemoveBandButton.setVisible (true);
                v4EqDynToggleButton.setVisible (true);
                v4EqFlatButton.setVisible (true);
                for (std::size_t i = 0; i < 6; ++i)
                {
                    v4EqControlLabels[i].setVisible (true);
                    eqSliders[i]->setVisible (true);
                }
            }
            else
            {
                const auto insKind = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind;
                // Segmented top mode buttons for COMP (VCA, FET, OPTO, TUBE, BUS, CLEAN, MB, OTT)
                if (insKind == mibox::ModuleKind::insertComp)
                {
                    auto modeBar = body.removeFromTop (isTouch ? 34 : 28);
                    body.removeFromTop (8);
                    const int nModes = static_cast<int> (v4CompModeButtons.size());
                    const int gap = 4;
                    const int bw = juce::jmax (28, (modeBar.getWidth() - (nModes - 1) * gap) / nModes);
                    for (int m = 0; m < nModes; ++m)
                    {
                        auto& btn = v4CompModeButtons[static_cast<std::size_t> (m)];
                        btn.setBounds (modeBar.getX() + m * (bw + gap), modeBar.getY(), bw, modeBar.getHeight());
                        btn.setVisible (true);
                    }
                }

                const int nFields = static_cast<int> (v4ActiveInsertParamIds.size());
                // Live visualizer stage + 3D PBR rotary knobs + discrete analog selector/toggle row
                if (v4ModuleVisualStage != nullptr && ! isPhoneLandscape && body.getHeight() >= 210)
                {
                    const bool isOttTall = (insKind == mibox::ModuleKind::insertComp && v4LastCompModeShown == 7);
                    const bool isMbTall = (insKind == mibox::ModuleKind::insertComp && v4LastCompModeShown == 6);
                    const int stageMin = isOttTall ? 165 : (isMbTall ? 130 : ((nFields > 6) ? 88 : 108));
                    const int stageMax = isOttTall ? 320 : (isMbTall ? 245 : ((nFields > 6) ? 164 : 210));
                    const int stagePct = isOttTall ? 66 : (isMbTall ? 54 : ((nFields > 6) ? 38 : 46));
                    const int stageH = juce::jlimit (stageMin, stageMax, (body.getHeight() * stagePct) / 100);
                    v4ModuleVisualStage->setBounds (body.removeFromTop (stageH));
                    body.removeFromTop (6);
                    v4ModuleVisualStage->setVisible (true);
                    refreshV4ModuleVisualStage();
                }

                const bool hasChoices = (v4ActiveInsertChoiceCount > 0);
                const bool hasToggle = v4InsertToggleParamId.isNotEmpty();
                if (hasChoices || hasToggle)
                {
                    auto bottomRow = body.removeFromBottom (44);
                    body.removeFromBottom (6);
                    const int countItems = v4ActiveInsertChoiceCount + (hasToggle ? 1 : 0);
                    const int maxRowW = juce::jmin (bottomRow.getWidth(),
                                                    countItems == 1 ? 220 : (countItems == 2 ? 420 : 580));
                    auto centered = bottomRow.withSizeKeepingCentre (maxRowW, bottomRow.getHeight());
                    const int gap = 10;
                    const int itemW = juce::jmax (72, (centered.getWidth() - (countItems - 1) * gap) / countItems);
                    int x = centered.getX();
                    for (int c = 0; c < v4ActiveInsertChoiceCount && c < static_cast<int> (v4InsertChoiceBoxes.size()); ++c)
                    {
                        const auto ci = static_cast<std::size_t> (c);
                        placeLabeledRow (juce::Rectangle<int> (x, centered.getY(), itemW, centered.getHeight()),
                                         { { &v4InsertChoiceLabels[ci], &v4InsertChoiceBoxes[ci] } });
                        x += itemW + gap;
                    }
                    if (hasToggle)
                    {
                        const auto togBounds = juce::Rectangle<int> (x, centered.getY(), itemW, centered.getHeight())
                                                   .withSizeKeepingCentre (juce::jmin (132, itemW), 30);
                        v4InsertToggleButton.setBounds (togBounds);
                        v4InsertToggleButton.setVisible (true);
                    }
                }

                std::vector<std::pair<juce::Label*, juce::Slider*>> insItems;
                for (int i = 0; i < nFields && i < static_cast<int> (v4InsertSliders.size()); ++i)
                {
                    const auto idx = static_cast<std::size_t> (i);
                    insItems.emplace_back (&v4InsertLabels[idx], &v4InsertSliders[idx]);
                }
                placeRotaryGrid (body, insItems, isTouch || isCompactDesktop);
            }
        }
        else if (v4SelectedIndex >= 0
                 && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
        {
            const auto kind = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind;
            const auto kindIdx = static_cast<std::size_t> (kind);
            const auto& spec = j37panel::containerSpecs[kindIdx];
            const int subIdx = spec.subViewCount > 0
                                   ? juce::jlimit (0, static_cast<int> (spec.subViewCount) - 1,
                                                   v4SubViewPerContainer[kindIdx])
                                   : 0;

            std::vector<std::pair<juce::Label*, juce::Slider*>> knobItems;
            if (kind == mibox::ModuleKind::autotune)
            {
                for (std::size_t i = 0; i < autoTuneControls.size(); ++i)
                    knobItems.emplace_back (&autoTuneControlLabels[i], &autoTuneControls[i]);
            }
            else if (spec.subViewCount > 0)
            {
                const auto& sv = spec.subViews[static_cast<std::size_t> (subIdx)];
                for (std::size_t i = 0; i < sv.count; ++i)
                {
                    const auto c = sv.controls[i];
                    if (c < controlCount)
                        knobItems.emplace_back (&controlLabels[c], &controls[c]);
                }
            }
            else
            {
                for (std::size_t i = 0; i < spec.count; ++i)
                {
                    const auto c = spec.controls[i];
                    if (c < controlCount)
                        knobItems.emplace_back (&controlLabels[c], &controls[c]);
                }
            }

            // Container-specific rich visuals & inline selectors
            if (kind == mibox::ModuleKind::tape)
            {
                // Metallic 3D Tape Deck lives cleanly INSIDE 02 · TAPE ONLY (no EQ curve here!)
                if (isPhoneLandscape && body.getHeight() < 230)
                {
                    // Short landscape phone: compact side-by-side strip (3D deck + selectors)
                    // leaving room for a clean 1-row 7-knob strip below.
                    auto topStrip = body.removeFromTop (juce::jmin (62, body.getHeight() / 3));
                    body.removeFromTop (4);
                    auto sceneBox = topStrip.removeFromLeft (juce::jmin (160, topStrip.getWidth() / 3));
                    topStrip.removeFromLeft (6);
                    tapeScene.setBounds (sceneBox);
                    tapeScene.setVisible (true);
                    placeLabeledRow (topStrip, { { &tapeTypeLabel, &tapeTypeBox },
                                                 { &speedLabel, &speedBox },
                                                 { &tracksLabel, &tracksBox } });
                    // Force single horizontal row so discs remain full height
                    placeRotaryGrid (body, knobItems, false);
                }
                else if (! isTouch)
                {
                    // Studio hero layout matching V4 preview (impeccable layout balance):
                    // 1) Generous full-width photorealistic studio TapeScene (~62% height) with built-in HUD
                    // 2) Single balanced horizontal row of 7 sculpted rotary knobs directly below
                    // (TAPE / SPEED / INSTRUMENT selectors sit neatly integrated in the module header above!)
                    const bool needMetaStrip = ! tapeTypeBox.isVisible() || ! speedBox.isVisible()
                                               || ! tracksBox.isVisible();
                    const int reservedMetaH = needMetaStrip ? 30 : 0;
                    const int sceneH = mibox::ui::solveVisualStageHeight (
                        body.getWidth(), body.getHeight(), static_cast<int> (knobItems.size()),
                        reservedMetaH, isCompactDesktop ? 42 : 61,
                        isCompactDesktop ? 104 : 156, isCompactDesktop ? 168 : 290,
                        isCompactDesktop);
                    if (sceneH > 0)
                    {
                        auto sceneBox = body.removeFromTop (sceneH);
                        body.removeFromTop (8);
                        tapeScene.setBounds (sceneBox);
                        tapeScene.setVisible (true);

                        // Keep initial HUD summary fresh even before the first timer tick
                        const auto tr = currentTransportStatusWord();
                        const auto spTxt = speedBox.getText().isNotEmpty()
                                               ? speedBox.getText().toUpperCase()
                                               : juce::String ("15 IPS");
                        const auto tpTxt = tapeTypeBox.getText().isNotEmpty()
                                               ? tapeTypeBox.getText().toUpperCase()
                                               : juce::String ("J37");
                        const auto bpmTxt
                            = juce::String (juce::roundToInt (audioProcessor.getDeckTempoBpm())) + " BPM";
                        const auto telem = audioProcessor.getTelemetry();
                        const auto sep = juce::String::fromUTF8 ("  \xc2\xb7  ");
                        tapeScene.setHudTelemetry (
                            juce::String (tr) + sep + spTxt + sep + tpTxt + sep + bpmTxt,
                            telem.evenHarmonicRatio * 100.0f, telem.oddHarmonicRatio * 100.0f);
                    }
                    else
                    {
                        tapeScene.setVisible (false);
                    }

                    // Fallback inline selector strip ONLY for combos hidden by narrow header width
                    if (needMetaStrip)
                    {
                        auto metaStrip = body.removeFromTop (24);
                        body.removeFromTop (6);
                        int mx = metaStrip.getX();
                        const auto addHiddenCombo = [&] (juce::ComboBox& box, int w)
                        {
                            if (! box.isVisible() && mx + w <= metaStrip.getRight())
                            {
                                box.setBounds (mx, metaStrip.getY(), w, 24);
                                box.setVisible (true);
                                mx += w + 6;
                            }
                        };
                        addHiddenCombo (tapeTypeBox, 86);
                        addHiddenCombo (speedBox, 72);
                        addHiddenCombo (tracksBox, 64);
                    }

                    placeRotaryGrid (body, knobItems, isCompactDesktop);
                }
                else
                {
                    const int sceneH = juce::jlimit (76, 132, (body.getHeight() * 24) / 100);
                    auto sceneRow = body.removeFromTop (sceneH);
                    body.removeFromTop (6);
                    auto selRow = body.removeFromTop (44);
                    body.removeFromTop (4);
                    tapeScene.setBounds (sceneRow);
                    tapeScene.setVisible (true);
                    // Concise HUD summary on narrow phone portrait so 120 BPM never truncates with "..."
                    {
                        const auto spTxt = speedBox.getText().isNotEmpty()
                                               ? speedBox.getText().toUpperCase()
                                               : juce::String ("15 IPS");
                        const auto tpTxt = tapeTypeBox.getText().isNotEmpty()
                                               ? tapeTypeBox.getText().toUpperCase()
                                               : juce::String ("J37");
                        const auto bpmTxt
                            = juce::String (juce::roundToInt (audioProcessor.getDeckTempoBpm())) + " BPM";
                        const auto telem = audioProcessor.getTelemetry();
                        const auto sep = juce::String::fromUTF8 (" \xc2\xb7 ");
                        tapeScene.setHudTelemetry (
                            spTxt + sep + tpTxt + sep + bpmTxt,
                            telem.evenHarmonicRatio * 100.0f, telem.oddHarmonicRatio * 100.0f);
                    }
                    placeLabeledRow (selRow, { { &tapeTypeLabel, &tapeTypeBox },
                                               { &speedLabel, &speedBox },
                                               { &tracksLabel, &tracksBox } });
                    placeRotaryGrid (body, knobItems, true);
                }
            }
            else
            {
                const bool compactGrid = isTouch || isCompactDesktop;
                const auto placeOptionalStage = [&] (int reservedBottomH, int preferredPct, int minStageH, int maxStageH)
                {
                    if (v4ModuleVisualStage == nullptr || isPhoneLandscape)
                        return;
                    const int stageH = mibox::ui::solveVisualStageHeight (
                        body.getWidth(), body.getHeight(), static_cast<int> (knobItems.size()),
                        reservedBottomH, preferredPct, minStageH, maxStageH, compactGrid);
                    if (stageH > 0)
                    {
                        v4ModuleVisualStage->setBounds (body.removeFromTop (stageH));
                        body.removeFromTop (8);
                        v4ModuleVisualStage->setVisible (true);
                        refreshV4ModuleVisualStage();
                    }
                    else
                    {
                        v4ModuleVisualStage->setVisible (false);
                    }
                };

                if (kind == mibox::ModuleKind::preamp)
                {
                    placeOptionalStage (0, 44, 96, 200);
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::diBox)
                {
                    placeOptionalStage (54, 42, 96, 196);
                    auto bottomRow = body.removeFromBottom (48);
                    body.removeFromBottom (6);
                    auto centered = bottomRow.withSizeKeepingCentre (
                        juce::jmin (260, bottomRow.getWidth()), bottomRow.getHeight());
                    placeLabeledRow (centered, { { &diPadLabel, &diPadBox } });
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (mibox::isSaturationFlavorKind (kind) || kind == mibox::ModuleKind::ampCab)
                {
                    const bool showNeuralAndIr = (kind == mibox::ModuleKind::ampCab && subIdx == 1);
                    const bool stackLoaders = showNeuralAndIr && body.getWidth() < 480;
                    const int reservedBottom = showNeuralAndIr
                                                   ? (stackLoaders ? 124 : 68)
                                                   : ((kind != mibox::ModuleKind::ampCab
                                                       && kind != mibox::ModuleKind::satFold
                                                       && kind != mibox::ModuleKind::satGlass) ? 54 : 0);
                    if (kind != mibox::ModuleKind::ampCab || subIdx == 0)
                        placeOptionalStage (reservedBottom, 44, 96, 210);

                    if (showNeuralAndIr)
                    {
                        if (! stackLoaders && body.getHeight() > 240)
                            body = body.withSizeKeepingCentre (body.getWidth(), 220);

                        auto placeLoaderPair = [] (juce::Rectangle<int> area,
                                                   juce::Label& status,
                                                   juce::Component& loadBtn,
                                                   juce::Component& clearBtn)
                        {
                            status.setBounds (area.removeFromTop (18));
                            status.setVisible (true);
                            area.removeFromTop (4);
                            const int halfW = (area.getWidth() - 8) / 2;
                            loadBtn.setBounds (area.removeFromLeft (halfW));
                            area.removeFromLeft (8);
                            clearBtn.setBounds (area);
                            loadBtn.setVisible (true);
                            clearBtn.setVisible (true);
                        };

                        if (stackLoaders)
                        {
                            auto loaderRow = body.removeFromBottom (118);
                            body.removeFromBottom (6);
                            auto neuralBox = loaderRow.removeFromTop (56);
                            loaderRow.removeFromTop (6);
                            placeLoaderPair (neuralBox, neuralStatusLabel, loadNeuralButton, clearNeuralButton);
                            placeLoaderPair (loaderRow, irStatusLabel, loadIrButton, clearIrButton);
                        }
                        else
                        {
                            auto loaderRow = body.removeFromBottom (62);
                            body.removeFromBottom (6);
                            const int cardW = juce::jmin (680, loaderRow.getWidth() - 8);
                            auto card = loaderRow.withSizeKeepingCentre (cardW, loaderRow.getHeight());
                            const int colW = (card.getWidth() - 16) / 2;
                            placeLoaderPair (card.removeFromLeft (colW),
                                             neuralStatusLabel, loadNeuralButton, clearNeuralButton);
                            card.removeFromLeft (16);
                            placeLoaderPair (card, irStatusLabel, loadIrButton, clearIrButton);
                        }
                    }
                    else if (kind != mibox::ModuleKind::ampCab
                             && kind != mibox::ModuleKind::satFold
                             && kind != mibox::ModuleKind::satGlass)
                    {
                        auto selRowFull = body.removeFromBottom (48);
                        body.removeFromBottom (6);
                        const int selW = juce::jmin (280, selRowFull.getWidth());
                        auto selRow = selRowFull.withSizeKeepingCentre (selW, selRowFull.getHeight());
                        if (kind == mibox::ModuleKind::satValve)
                            placeLabeledRow (selRow, { { &valveTypeLabel, &valveTypeBox } });
                        else if (kind == mibox::ModuleKind::satPentode)
                            placeLabeledRow (selRow, { { &pentodeTypeLabel, &pentodeTypeBox } });
                        else if (kind == mibox::ModuleKind::satTriode)
                            placeLabeledRow (selRow, { { &triodeTypeLabel, &triodeTypeBox } });
                        else if (kind == mibox::ModuleKind::satTransistor)
                            placeLabeledRow (selRow, { { &transistorTypeLabel, &transistorTypeBox } });
                        else if (kind == mibox::ModuleKind::satTransformer)
                            placeLabeledRow (selRow, { { &transformerTypeLabel, &transformerTypeBox } });
                        else if (kind == mibox::ModuleKind::satDigital)
                            placeLabeledRow (selRow, { { &digitalTypeLabel, &digitalTypeBox } });
                    }
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::delay)
                {
                    placeOptionalStage (54, 44, 96, 210);
                    auto bottomRow = body.removeFromBottom (48);
                    body.removeFromBottom (6);
                    placeLabeledRow (bottomRow, { { &delayTypeLabel, &delayTypeBox },
                                                  { &delaySyncLabel, &delaySyncButton } });
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::vinyl)
                {
                    const int reservedBottom = (subIdx == 0) ? 64
                                             : (subIdx == 1 ? (body.getWidth() < 460 ? 100 : 54) : 0);
                    placeOptionalStage (reservedBottom, 48, 96, 232);
                    if (subIdx == 0)
                    {
                        auto loaderRow = body.removeFromBottom (58);
                        body.removeFromBottom (6);
                        noiseStatusLabel.setBounds (loaderRow.removeFromTop (18));
                        noiseStatusLabel.setVisible (true);
                        loaderRow.removeFromTop (4);
                        const int btnRowW = juce::jmin (268, loaderRow.getWidth());
                        auto btnBar = loaderRow.withSizeKeepingCentre (btnRowW, loaderRow.getHeight());
                        const int loadW = juce::jmin (134, (btnRowW - 8) / 2 + 7);
                        loadNoiseButton.setBounds (btnBar.removeFromLeft (loadW));
                        btnBar.removeFromLeft (8);
                        clearNoiseButton.setBounds (btnBar);
                        loadNoiseButton.setVisible (true);
                        clearNoiseButton.setVisible (true);
                    }
                    else if (subIdx == 1)
                    {
                        if (body.getWidth() < 460)
                        {
                            auto selBlock = body.removeFromBottom (94);
                            body.removeFromBottom (6);
                            auto r1 = selBlock.removeFromTop (44);
                            selBlock.removeFromTop (6);
                            placeLabeledRow (r1, {
                                { &vinylTypeLabel, &vinylTypeBox },
                                { &vinylSpeedLabel, &vinylSpeedBox },
                                { &vinylGenerationLabel, &vinylGenerationBox }
                            });
                            placeLabeledRow (selBlock, {
                                { &vinylTurntableLabel, &vinylTurntableBox },
                                { &vinylCartridgeLabel, &vinylCartridgeBox }
                            });
                        }
                        else
                        {
                            auto selRow = body.removeFromBottom (48);
                            body.removeFromBottom (6);
                            placeLabeledRow (selRow, {
                                { &vinylTypeLabel, &vinylTypeBox },
                                { &vinylSpeedLabel, &vinylSpeedBox },
                                { &vinylGenerationLabel, &vinylGenerationBox },
                                { &vinylTurntableLabel, &vinylTurntableBox },
                                { &vinylCartridgeLabel, &vinylCartridgeBox }
                            });
                        }
                    }
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::rider)
                {
                    // Stage + dedicated horizontal GAIN volume fader + 3 auto-loudness knobs + AUTO/MODE row
                    placeOptionalStage (124, 34, 78, 150);

                    const bool autoOn = riderAutoButton.getToggleState();
                    const int faderW = juce::jmin (460, body.getWidth() - 16);
                    auto faderBand = body.removeFromTop (44).withSizeKeepingCentre (faderW, 44);
                    body.removeFromTop (6);
                    controlLabels[99].setFont (j37panel::panelFont (9.5f, juce::Font::bold));
                    controlLabels[99].setJustificationType (juce::Justification::centredLeft);
                    controlLabels[99].setBounds (faderBand.removeFromTop (14));
                    controlLabels[99].setVisible (true);
                    controls[99].setSliderStyle (juce::Slider::LinearHorizontal);
                    controls[99].setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 22);
                    controls[99].setBounds (faderBand.withHeight (26));
                    controls[99].setVisible (true);

                    auto ctrlRow = body.removeFromBottom (48);
                    body.removeFromBottom (6);
                    auto centered = ctrlRow.withSizeKeepingCentre (
                        juce::jmin (360, ctrlRow.getWidth()), ctrlRow.getHeight());
                    placeLabeledRow (centered, { { &riderAutoLabel, &riderAutoButton },
                                                 { &riderModeLabel, &riderModeBox } });

                    std::vector<std::pair<juce::Label*, juce::Slider*>> autoKnobs;
                    for (std::size_t idx : { std::size_t { 100 }, std::size_t { 101 }, std::size_t { 102 } })
                    {
                        controlLabels[idx].setAlpha (autoOn ? 1.0f : 0.52f);
                        controls[idx].setAlpha (autoOn ? 1.0f : 0.52f);
                        autoKnobs.emplace_back (&controlLabels[idx], &controls[idx]);
                    }
                    placeRotaryGrid (body, autoKnobs, compactGrid);
                }
                else if (kind == mibox::ModuleKind::limiter)
                {
                    placeOptionalStage (98, 44, 96, 196);
                    auto ctrlRow = body.removeFromTop (44);
                    body.removeFromTop (6);
                    auto centered = ctrlRow.withSizeKeepingCentre (
                        juce::jmin (220, ctrlRow.getWidth()), ctrlRow.getHeight());
                    placeLabeledRow (centered, { { &limiterModeLabel, &limiterModeBox } });
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::clipper)
                {
                    placeOptionalStage (98, 44, 96, 196);
                    const bool softOn = clipperSoftButton.getToggleState();
                    const float softAlpha = softOn ? 1.0f : 0.52f;
                    clipperCurveLabel.setAlpha (softAlpha);
                    clipperCurveBox.setAlpha (softAlpha);
                    controlLabels[112].setAlpha (softAlpha);
                    controls[112].setAlpha (softAlpha);
                    auto ctrlRow = body.removeFromTop (44);
                    body.removeFromTop (6);
                    auto centered = ctrlRow.withSizeKeepingCentre (
                        juce::jmin (360, ctrlRow.getWidth()), ctrlRow.getHeight());
                    placeLabeledRow (centered, { { &clipperSoftLabel, &clipperSoftButton },
                                                 { &clipperCurveLabel, &clipperCurveBox } });
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::antiResonant)
                {
                    placeOptionalStage (52, 44, 96, 204);
                    auto ctrlRow = body.removeFromTop (44);
                    body.removeFromTop (6);
                    auto centered = ctrlRow.withSizeKeepingCentre (
                        juce::jmin (360, ctrlRow.getWidth()), ctrlRow.getHeight());
                    placeLabeledRow (centered, { { &antiResModeLabel, &antiResModeBox },
                                                 { &antiResDeltaLabel, &antiResDeltaButton } });
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::gate)
                {
                    placeOptionalStage (52, 44, 96, 204);
                    auto ctrlRow = body.removeFromTop (44);
                    body.removeFromTop (6);
                    auto centered = ctrlRow.withSizeKeepingCentre (
                        juce::jmin (360, ctrlRow.getWidth()), ctrlRow.getHeight());
                    placeLabeledRow (centered, { { &gateModeLabel, &gateModeBox },
                                                 { &gateFlipLabel, &gateFlipButton } });
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::utility)
                {
                    placeOptionalStage (52, 42, 92, 196);
                    auto row1 = body.removeFromTop (38);
                    body.removeFromTop (4);
                    auto centered1 = row1.withSizeKeepingCentre (
                        juce::jmin (260, row1.getWidth()), row1.getHeight());
                    placeLabeledRow (centered1, { { &utilMsModeLabel, &utilMsModeBox } });

                    auto row2 = body.removeFromTop (30);
                    body.removeFromTop (6);
                    const int gap = 6;
                    const int totalW = juce::jmin (420, row2.getWidth());
                    const int bw = juce::jmax (44, (totalW - gap * 4) / 5);
                    auto utilRowX = row2.getCentreX() - (bw * 5 + gap * 4) / 2;
                    juce::ToggleButton* toggles[5] {
                        &utilInvertLButton, &utilInvertRButton, &utilMonoButton,
                        &utilSwapLrButton, &utilDcBlockButton
                    };
                    for (int i = 0; i < 5; ++i)
                    {
                        toggles[i]->setBounds (utilRowX + i * (bw + gap), row2.getY(), bw, 26);
                        toggles[i]->setVisible (true);
                    }
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::stereoControl)
                {
                    placeOptionalStage (44, 44, 96, 204);
                    auto ctrlRow = body.removeFromTop (36);
                    body.removeFromTop (6);
                    stereoMultibandLabel.setVisible (false);
                    stereoMultibandButton.setBounds (
                        ctrlRow.withSizeKeepingCentre (juce::jmin (164, ctrlRow.getWidth()), 28));
                    stereoMultibandButton.setVisible (true);
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::cleanup)
                {
                    if (subIdx == 1)
                    {
                        placeOptionalStage (44, 44, 96, 204);
                        auto ctrlRow = body.removeFromTop (36);
                        body.removeFromTop (6);
                        dehumAdaptiveLabel.setVisible (false);
                        dehumDeltaLabel.setVisible (false);
                        const int tw = juce::jmin (268, ctrlRow.getWidth());
                        auto bar = ctrlRow.withSizeKeepingCentre (tw, 28);
                        const int bw = (tw - 8) / 2;
                        dehumAdaptiveButton.setBounds (bar.removeFromLeft (bw));
                        bar.removeFromLeft (8);
                        dehumDeltaButton.setBounds (bar);
                        dehumAdaptiveButton.setVisible (true);
                        dehumDeltaButton.setVisible (true);
                        placeRotaryGrid (body, knobItems, compactGrid);
                    }
                    else if (subIdx == 2)
                    {
                        placeOptionalStage (44, 44, 96, 204);
                        auto ctrlRow = body.removeFromTop (36);
                        body.removeFromTop (6);
                        denoiseLearnLabel.setVisible (false);
                        denoiseAdaptiveLabel.setVisible (false);
                        denoiseDeltaLabel.setVisible (false);
                        const int tw = juce::jmin (368, ctrlRow.getWidth());
                        auto bar = ctrlRow.withSizeKeepingCentre (tw, 28);
                        const int bw = (tw - 16) / 3;
                        denoiseLearnButton.setBounds (bar.removeFromLeft (bw));
                        bar.removeFromLeft (8);
                        denoiseAdaptiveButton.setBounds (bar.removeFromLeft (bw));
                        bar.removeFromLeft (8);
                        denoiseDeltaButton.setBounds (bar);
                        denoiseLearnButton.setVisible (true);
                        denoiseAdaptiveButton.setVisible (true);
                        denoiseDeltaButton.setVisible (true);
                        placeRotaryGrid (body, knobItems, compactGrid);
                    }
                    else
                    {
                        placeOptionalStage (0, 46, 84, 216);
                        placeRotaryGrid (body, knobItems, compactGrid);
                    }
                }
                else if (kind == mibox::ModuleKind::exciter)
                {
                    placeOptionalStage (52, 44, 96, 204);
                    auto ctrlRow = body.removeFromTop (42);
                    body.removeFromTop (6);
                    auto centered = ctrlRow.withSizeKeepingCentre (
                        juce::jmin (220, ctrlRow.getWidth()), ctrlRow.getHeight());
                    placeLabeledRow (centered, { { &exciterOsLabel, &exciterOsBox } });
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::unmask)
                {
                    placeOptionalStage (52, 44, 96, 204);
                    auto ctrlRow = body.removeFromTop (42);
                    body.removeFromTop (6);
                    auto centered = ctrlRow.withSizeKeepingCentre (
                        juce::jmin (380, ctrlRow.getWidth()), ctrlRow.getHeight());
                    placeLabeledRow (centered, { { &unmaskScSourceLabel, &unmaskScSourceBox },
                                                 { &unmaskDeltaLabel, &unmaskDeltaButton } });
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::vocalVoices)
                {
                    placeOptionalStage (52, 40, 92, 184);
                    auto ctrlRow = body.removeFromTop (42);
                    body.removeFromTop (6);
                    auto centered = ctrlRow.withSizeKeepingCentre (
                        juce::jmin (420, ctrlRow.getWidth()), ctrlRow.getHeight());
                    placeLabeledRow (centered, { { &voicesDoublerVoicesLabel, &voicesDoublerVoicesBox },
                                                 { &voicesHarmModeLabel, &voicesHarmModeBox } });
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::fxSpectral)
                {
                    placeOptionalStage (44, 44, 96, 200);
                    auto ctrlRow = body.removeFromTop (36);
                    body.removeFromTop (6);
                    spectralFreezeLabel.setVisible (false);
                    spectralFreezeButton.setBounds (
                        ctrlRow.withSizeKeepingCentre (juce::jmin (164, ctrlRow.getWidth()), 28));
                    spectralFreezeButton.setVisible (true);
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::masterAutoEq)
                {
                    placeOptionalStage (48, 44, 96, 204);
                    auto ctrlRow = body.removeFromTop (36);
                    body.removeFromTop (6);
                    autoEqTargetLabel.setVisible (false);
                    const int totalW = juce::jmin (ctrlRow.getWidth(), 132 + 8 + 98 + 8 + 94 + 8 + 68);
                    auto bar = ctrlRow.withSizeKeepingCentre (totalW, 28);
                    const int gap = 8;
                    const float scale = static_cast<float> (totalW) / 416.0f;
                    const int wBox = juce::jmax (70, juce::roundToInt (132.0f * scale));
                    const int wLearn = juce::jmax (64, juce::roundToInt (98.0f * scale));
                    const int wLoad = juce::jmax (64, juce::roundToInt (94.0f * scale));
                    autoEqTargetBox.setBounds (bar.removeFromLeft (wBox));
                    bar.removeFromLeft (gap);
                    autoEqLearnButton.setBounds (bar.removeFromLeft (wLearn));
                    bar.removeFromLeft (gap);
                    autoEqLoadRefButton.setBounds (bar.removeFromLeft (wLoad));
                    bar.removeFromLeft (gap);
                    autoEqClearRefButton.setBounds (bar);
                    autoEqTargetBox.setVisible (true);
                    autoEqLearnButton.setVisible (true);
                    autoEqLoadRefButton.setVisible (true);
                    autoEqClearRefButton.setVisible (true);
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else if (kind == mibox::ModuleKind::autotune)
                {
                    placeOptionalStage (52, 38, 96, 176);
                    auto topRow = body.removeFromTop (46);
                    body.removeFromTop (6);
                    placeLabeledRow (topRow, { { &tuningTonicLabel, &tuningTonicBox },
                                               { &tuningModeLabel, &tuningModeBox } });
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
                else
                {
                    // SPACE, DYNAMICS, and FX modules: live technical stage above 3D PBR rotary knobs!
                    const int pct = mibox::isFxModuleKind (kind) ? 38 : 46;
                    const int maxH = mibox::isFxModuleKind (kind) ? 164 : 216;
                    placeOptionalStage (0, pct, 84, maxH);
                    placeRotaryGrid (body, knobItems, compactGrid);
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    //  4. MODERN I/O PANEL (Vertical Stereo Bar Pairs + Unified GR Bar)
    // -------------------------------------------------------------------------
    if (v4Bounds.showIoPanel && ! v4Bounds.ioPanel.empty())
    {
        auto io = toJuceRect (v4Bounds.ioPanel).reduced (v4Bounds.ioIsCompactRail ? 4 : 8);
        if (v4Bounds.ioIsCompactRail)
        {
            const int halfH = (io.getHeight() - 6) / 2;
            inputMeter.setBounds (io.removeFromTop (halfH));
            io.removeFromTop (6);
            outputMeter.setBounds (io);
            inputMeter.setVisible (true);
            outputMeter.setVisible (true);
        }
        else
        {
            // Clean symmetric Studio I/O Meter Bridge (+16 px taller meters with single I/O LEVELS header)
            io.removeFromTop (22);
            io.removeFromBottom (58);

            auto grStrip = io.removeFromBottom (26);
            io.removeFromBottom (6);

            const int totalW = io.getWidth();
            const int scaleExtra = 18; // IN carries the single centered 0..-60 dB scale column
            const int outW = juce::jmax (1, (totalW - scaleExtra - 2) / 2);
            const int inW = juce::jmax (1, totalW - outW - 2);
            inputMeter.setBounds (io.removeFromLeft (inW));
            io.removeFromLeft (2);
            outputMeter.setBounds (io);
            compressorMeterOut.setBounds (grStrip);

            inputMeter.setVisible (true);
            compressorMeterOut.setVisible (true);
            outputMeter.setVisible (true);
        }
    }

    // -------------------------------------------------------------------------
    //  5. FIXED MASTER STRIP (4 Crisp 38x38 Rotary Mini-Knobs + Vector Transport + Status Pill)
    // -------------------------------------------------------------------------
    // -------------------------------------------------------------------------
    //  5. FIXED MASTER STRIP + PORTRAIT SCREEN A THUMB QUICK BAR
    // -------------------------------------------------------------------------
    if (isPhonePortrait && ! v4PortraitDetailOpen && ! v4Bounds.portraitQuickBar.empty())
    {
        auto qb = toJuceRect (v4Bounds.portraitQuickBar).reduced (6, 4);
        const int qbGap = 5;
        juce::Component* items[6] {
            &compareButton, &undoButton, &redoButton,
            &randomButton, &deltaButton, &v4AssistButton
        };
        const int nItems = 6;
        const int itemW = juce::jmax (30, (qb.getWidth() - qbGap * (nItems - 1)) / nItems);
        for (int i = 0; i < nItems; ++i)
        {
            const int w = (i == nItems - 1) ? juce::jmax (30, qb.getRight() - qb.getX()) : itemW;
            items[i]->setBounds (qb.removeFromLeft (w));
            items[i]->setVisible (true);
            if (i + 1 < nItems)
                qb.removeFromLeft (qbGap);
        }
    }

    if (! v4Bounds.masterStrip.empty())
    {
        auto master = toJuceRect (v4Bounds.masterStrip).reduced (10, 5);
        const int mH = master.getHeight();
        const int tBtnH = juce::jlimit (24, 28, mH);
        const int tBtnY = master.getY() + (mH - tBtnH) / 2;

        // Right-aligned vector transport cluster (■ / ▶ / |◀ / SPINDOWN + painted ● PLAY OLED lens)
        if (! isPhonePortrait)
        {
            const int statusPillW = isPhoneLandscape ? 0 : 96;
            if (statusPillW > 0)
            {
                master.removeFromRight (statusPillW);
                master.removeFromRight (8);
            }

            const int iconW = isPhoneLandscape ? 30 : 32;
            const int spinW = iconW; // Clean ghost spindown transport icon matching stop / play / start
            auto transportBox = master.removeFromRight (iconW * 4 + 12);
            master.removeFromRight (14);

            transportStopButton.setBounds (transportBox.removeFromLeft (iconW).withY (tBtnY).withHeight (tBtnH));
            transportBox.removeFromLeft (3);
            transportPlayButton.setBounds (transportBox.removeFromLeft (iconW).withY (tBtnY).withHeight (tBtnH));
            transportBox.removeFromLeft (3);
            transportStartButton.setBounds (transportBox.removeFromLeft (iconW).withY (tBtnY).withHeight (tBtnH));
            transportBox.removeFromLeft (6);
            spindownButton.setBounds (transportBox.withWidth (spinW).withY (tBtnY).withHeight (tBtnH));

            transportStopButton.setVisible (true);
            transportPlayButton.setVisible (true);
            transportStartButton.setVisible (true);
            spindownButton.setVisible (true);
        }

        // Optional Master Monitor MONO / DIM (-12 dB) buttons docked cleanly right of WIDTH
        if (! isPhonePortrait && master.getWidth() >= 410)
        {
            const int monBtnW = isPhoneLandscape ? 38 : 44;
            const int monBtnH = juce::jlimit (22, 26, mH);
            const int monBtnY = master.getY() + (mH - monBtnH) / 2;
            auto monBox = master.removeFromRight (monBtnW * 2 + 4);
            master.removeFromRight (10);
            v4MonitorMonoButton.setBounds (monBox.removeFromLeft (monBtnW).withY (monBtnY).withHeight (monBtnH));
            monBox.removeFromLeft (4);
            v4MonitorDimButton.setBounds (monBox.withWidth (monBtnW).withY (monBtnY).withHeight (monBtnH));
            v4MonitorMonoButton.setVisible (true);
            v4MonitorDimButton.setVisible (true);
        }
        else
        {
            v4MonitorMonoButton.setVisible (false);
            v4MonitorDimButton.setVisible (false);
        }

        // Four always-visible Master Controls (INPUT, MIX, OUTPUT, WIDTH):
        // Desktop/landscape: crisp 38x38 NoTextBox rotary mini-knob + stacked label & painted readout right beside it
        const int gap = isPhonePortrait ? 4 : 10;
        const int maxBlockW = isPhonePortrait ? master.getWidth() : juce::jmin (master.getWidth(), 460);
        const int slotW = juce::jmax (1, (maxBlockW - gap * 3) / 4);
        for (int i = 0; i < 4; ++i)
        {
            const auto idx = static_cast<std::size_t> (i);
            auto cell = juce::Rectangle<int> (
                master.getX() + i * (slotW + gap), master.getY(), slotW, mH);

            if (isPhonePortrait)
            {
                v4MasterLabels[idx].setJustificationType (juce::Justification::centredLeft);
                v4MasterLabels[idx].setBounds (cell.removeFromTop (14));
                v4MasterSliders[idx].setSliderStyle (juce::Slider::LinearBar);
                v4MasterSliders[idx].setTextBoxStyle (juce::Slider::TextBoxRight, false, 36, 18);
                v4MasterSliders[idx].setBounds (cell);
            }
            else
            {
                const int knobSide = juce::jlimit (32, 38, mH);
                const int knobY = cell.getY() + (mH - knobSide) / 2;
                v4MasterSliders[idx].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
                v4MasterSliders[idx].setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                v4MasterSliders[idx].setBounds (cell.getX(), knobY, knobSide, knobSide);

                const int textX = cell.getX() + knobSide + 7;
                const int textW = juce::jmax (40, cell.getRight() - textX);
                const int lblY = cell.getCentreY() - 15;
                v4MasterLabels[idx].setJustificationType (juce::Justification::centredLeft);
                v4MasterLabels[idx].setBounds (textX, lblY, textW, 13);
            }
            v4MasterLabels[idx].setVisible (true);
            v4MasterSliders[idx].setVisible (true);
        }
    }

    // -------------------------------------------------------------------------
    //  6. FLOATING SURFACE-3 DRAWERS (ENGINE / SETTINGS / I/O)
    // -------------------------------------------------------------------------
    if (v4ActiveDrawer != 0 && ! v4Bounds.drawerOverlay.empty())
    {
        const auto& pal = j37panel::paletteFor (darkTheme);
        auto drawerRect = toJuceRect (v4Bounds.drawerOverlay);
        // Tight auto-fit drawer heights on desktop so there is zero empty bottom cavern
        if (v4ActiveDrawer == 1 && ! isTouch)
            drawerRect.setHeight (juce::jmin (drawerRect.getHeight(), 324));
        else if (v4ActiveDrawer == 2 && ! isTouch)
            drawerRect.setHeight (juce::jmin (drawerRect.getHeight(), 218));
        else if (v4ActiveDrawer == 4 && ! isTouch)
            drawerRect.setHeight (juce::jmin (drawerRect.getHeight(), 320));

        if (v4DrawerBackdrop != nullptr)
        {
            v4DrawerBackdrop->darkBackdrop = darkTheme;
            v4DrawerBackdrop->cardBounds = drawerRect;
            v4DrawerBackdrop->fillColour = darkTheme ? pal.panel.brighter (0.04f)
                                                     : pal.panel.brighter (0.08f);
            // Quiet structural hairline so elevation comes from scrim + shadow (no double accent outline)
            v4DrawerBackdrop->borderColour = darkTheme ? juce::Colours::white.withAlpha (0.14f)
                                                       : pal.border.withAlpha (0.45f);
            v4DrawerBackdrop->titleColour = pal.accent;
            v4DrawerBackdrop->titleText = (v4ActiveDrawer == 1)
                                              ? xlat ("ENGINE")
                                              : (v4ActiveDrawer == 2
                                                     ? xlat ("SETTINGS")
                                                     : (v4ActiveDrawer == 4
                                                            ? xlat ("ASSIST & REF")
                                                            : xlat ("LEVELS")));
            v4DrawerBackdrop->setBounds (getLocalBounds());
            v4DrawerBackdrop->setVisible (true);
            v4DrawerBackdrop->toFront (false);
        }

        auto dr = drawerRect.reduced (16, 11);
        auto hdrRow = dr.removeFromTop (26);
        v4DrawerCloseButton.setBounds (hdrRow.removeFromRight (64));
        v4DrawerCloseButton.setVisible (true);
        v4DrawerCloseButton.toFront (false);
        dr.removeFromTop (14);

        const bool narrowDrawer = drawerRect.getWidth() < 440;
        if (v4ActiveDrawer == 1)
        {
            // ENGINE drawer: POLARITY, OSCRING, OVERSAMPLING, MODE, GUARD, UI SOUNDS + oscRing
            auto topSw = dr.removeFromTop (34);
            const int swW = (topSw.getWidth() - 6) / 2;
            polarityButton.setBounds (topSw.removeFromLeft (swW));
            topSw.removeFromLeft (6);
            oscButton.setBounds (topSw);
            for (auto* c : { static_cast<juce::Component*> (&polarityButton),
                             static_cast<juce::Component*> (&oscButton) })
            {
                c->setVisible (true);
                c->toFront (false);
            }

            dr.removeFromTop (10);
            if (narrowDrawer)
            {
                auto mid1 = dr.removeFromTop (48);
                placeLabeledRow (mid1, { { &oversamplingLabel, &oversamplingBox },
                                         { &v4ModeDrawerLabel, &modeCycleButton } });
                dr.removeFromTop (8);
                auto mid2 = dr.removeFromTop (48);
                placeLabeledRow (mid2, { { &antiPhaseGuardLabel, &antiPhaseGuardButton },
                                         { &uiSoundsLabel, &uiSoundsButton } });
            }
            else
            {
                auto midRow = dr.removeFromTop (48);
                placeLabeledRow (midRow, { { &oversamplingLabel, &oversamplingBox },
                                           { &v4ModeDrawerLabel, &modeCycleButton },
                                           { &antiPhaseGuardLabel, &antiPhaseGuardButton },
                                           { &uiSoundsLabel, &uiSoundsButton } });
            }
            for (auto* c : { static_cast<juce::Component*> (&oversamplingLabel),
                             static_cast<juce::Component*> (&oversamplingBox),
                             static_cast<juce::Component*> (&v4ModeDrawerLabel),
                             static_cast<juce::Component*> (&modeCycleButton),
                             static_cast<juce::Component*> (&antiPhaseGuardLabel),
                             static_cast<juce::Component*> (&antiPhaseGuardButton),
                             static_cast<juce::Component*> (&uiSoundsLabel),
                             static_cast<juce::Component*> (&uiSoundsButton) })
            {
                c->toFront (false);
            }

            dr.removeFromTop (8);
            auto ditherRow = dr.removeFromTop (48);
            placeLabeledRow (ditherRow, { { &ditherOnLabel, &ditherOnButton },
                                          { &ditherBitsLabel, &ditherBitsBox },
                                          { &ditherShapingLabel, &ditherShapingBox } });
            for (auto* c : { static_cast<juce::Component*> (&ditherOnLabel),
                             static_cast<juce::Component*> (&ditherOnButton),
                             static_cast<juce::Component*> (&ditherBitsLabel),
                             static_cast<juce::Component*> (&ditherBitsBox),
                             static_cast<juce::Component*> (&ditherShapingLabel),
                             static_cast<juce::Component*> (&ditherShapingBox) })
            {
                c->toFront (false);
            }

            dr.removeFromTop (10);
            if (dr.getHeight() >= 48)
            {
                const int ringSize = juce::jmin (dr.getHeight(), 74);
                const int ringY = dr.getY() + (dr.getHeight() - ringSize) / 2;
                oscRing.setBounds (dr.getX(), ringY, ringSize, ringSize);
                oscRing.setVisible (true);
                oscRing.toFront (false);

                const int statW = juce::jmax (60, dr.getWidth() - ringSize - 16);
                auto statArea = juce::Rectangle<int> (
                    dr.getX() + ringSize + 16,
                    dr.getY() + (dr.getHeight() - 60) / 2,
                    statW, 60);
                if (bpmReadout.getText().trim().isEmpty() || bpmReadout.getText().trim() == "-")
                    bpmReadout.setText (juce::String (juce::roundToInt (audioProcessor.getDeckTempoBpm())) + " BPM",
                                        juce::dontSendNotification);
                bpmReadout.setJustificationType (juce::Justification::centredLeft);
                bpmReadout.setBounds (statArea.removeFromTop (18));
                bpmReadout.setVisible (true);
                bpmReadout.toFront (false);
                statArea.removeFromTop (3);
                statusLabel.setJustificationType (juce::Justification::centredLeft);
                statusLabel.setBounds (statArea.removeFromTop (18));
                statusLabel.setVisible (true);
                statusLabel.toFront (false);
                statArea.removeFromTop (3);
                auto phaseRow = statArea.removeFromTop (18);
                antiPhaseLabel.setJustificationType (juce::Justification::centredLeft);
                antiPhaseLabel.setBounds (phaseRow.removeFromLeft (92));
                antiPhaseLabel.setVisible (true);
                antiPhaseLabel.toFront (false);
                antiPhaseReadout.setJustificationType (juce::Justification::centredLeft);
                antiPhaseReadout.setBounds (phaseRow);
                antiPhaseReadout.setVisible (true);
                antiPhaseReadout.toFront (false);
            }
        }
        else if (v4ActiveDrawer == 2)
        {
            // SETTINGS sheet: 2x4 on narrow phone portrait, 4x2 on desktop
            if (narrowDrawer)
            {
                auto r1 = dr.removeFromTop (48);
                placeLabeledRow (r1, { { &v4ThemeDrawerLabel, &themeButton },
                                       { &userThemeLabel, &userThemeButton } });
                dr.removeFromTop (8);
                auto r2 = dr.removeFromTop (48);
                placeLabeledRow (r2, { { &languageLabel, &languageBox },
                                       { &uiScaleLabel, &uiScaleBox } });
                dr.removeFromTop (8);
                auto r3 = dr.removeFromTop (48);
                placeLabeledRow (r3, { { &backendLabel, &backendBox },
                                       { &reducedMotionLabel, &reducedMotionButton } });
                dr.removeFromTop (8);
                auto r4 = dr.removeFromTop (48);
                placeLabeledRow (r4, { { &parameterSheetLabel, &parameterSheetButton },
                                       { &v4GuideDrawerLabel, &guideButton } });
            }
            else
            {
                auto row1 = dr.removeFromTop (48);
                placeLabeledRow (row1, { { &v4ThemeDrawerLabel, &themeButton },
                                         { &userThemeLabel, &userThemeButton },
                                         { &languageLabel, &languageBox },
                                         { &uiScaleLabel, &uiScaleBox } });
                dr.removeFromTop (10);
                auto row2 = dr.removeFromTop (48);
                placeLabeledRow (row2, { { &backendLabel, &backendBox },
                                         { &reducedMotionLabel, &reducedMotionButton },
                                         { &parameterSheetLabel, &parameterSheetButton },
                                         { &v4GuideDrawerLabel, &guideButton } });
            }
            dr.removeFromTop (14);
            auto footRow = dr.removeFromTop (20);
            buildLabel.setJustificationType (juce::Justification::centredLeft);
            buildLabel.setBounds (footRow.removeFromLeft (footRow.getWidth() / 2));
            buildLabel.setVisible (true);
            rendererLabel.setJustificationType (juce::Justification::centredRight);
            rendererLabel.setBounds (footRow);
            rendererLabel.setVisible (true);

            for (auto* c : { static_cast<juce::Component*> (&v4ThemeDrawerLabel),
                             static_cast<juce::Component*> (&themeButton),
                             static_cast<juce::Component*> (&userThemeLabel),
                             static_cast<juce::Component*> (&userThemeButton),
                             static_cast<juce::Component*> (&languageLabel),
                             static_cast<juce::Component*> (&languageBox),
                             static_cast<juce::Component*> (&uiScaleLabel),
                             static_cast<juce::Component*> (&uiScaleBox),
                             static_cast<juce::Component*> (&backendLabel),
                             static_cast<juce::Component*> (&backendBox),
                             static_cast<juce::Component*> (&reducedMotionLabel),
                             static_cast<juce::Component*> (&reducedMotionButton),
                             static_cast<juce::Component*> (&parameterSheetLabel),
                             static_cast<juce::Component*> (&parameterSheetButton),
                             static_cast<juce::Component*> (&v4GuideDrawerLabel),
                             static_cast<juce::Component*> (&guideButton),
                             static_cast<juce::Component*> (&buildLabel),
                             static_cast<juce::Component*> (&rendererLabel) })
            {
                c->toFront (false);
            }
        }
        else if (v4ActiveDrawer == 3)
        {
            // Full I/O Meters Sheet (for phonePortrait, phoneLandscape, desktopCompact)
            const int grH = juce::jlimit (64, 96, dr.getHeight() / 3);
            auto grRow = dr.removeFromBottom (grH);
            dr.removeFromBottom (8);
            const int halfW = (dr.getWidth() - 8) / 2;
            inputMeter.setBounds (dr.removeFromLeft (halfW));
            dr.removeFromLeft (8);
            outputMeter.setBounds (dr);

            const int grW = (grRow.getWidth() - 8) / 2;
            compressorMeterIn.setBounds (grRow.removeFromLeft (grW));
            grRow.removeFromLeft (8);
            compressorMeterOut.setBounds (grRow);

            for (auto* c : { static_cast<juce::Component*> (&inputMeter),
                             static_cast<juce::Component*> (&outputMeter),
                             static_cast<juce::Component*> (&compressorMeterIn),
                             static_cast<juce::Component*> (&compressorMeterOut) })
            {
                c->setVisible (true);
                c->toFront (false);
            }
        }
        else if (v4ActiveDrawer == 4)
        {
            // ASSIST & REF drawer: Reference A/B + off-thread DSP Assistant
            refSectionLabel.setBounds (dr.removeFromTop (20));
            refSectionLabel.setVisible (true);
            dr.removeFromTop (4);
            auto refRow = dr.removeFromTop (30);
            const int gap = 6;
            const int refW = juce::jmax (56, (refRow.getWidth() - gap * 4) / 5);
            for (auto* b : { static_cast<juce::Component*> (&refLoadButton),
                             static_cast<juce::Component*> (&refListenButton),
                             static_cast<juce::Component*> (&refMatchButton),
                             static_cast<juce::Component*> (&refRewindButton),
                             static_cast<juce::Component*> (&refClearButton) })
            {
                b->setBounds (refRow.removeFromLeft (refW));
                b->setVisible (true);
                refRow.removeFromLeft (gap);
            }
            dr.removeFromTop (4);
            refStatusLabel.setBounds (dr.removeFromTop (20));
            refStatusLabel.setVisible (true);
            dr.removeFromTop (12);

            assistSectionLabel.setBounds (dr.removeFromTop (20));
            assistSectionLabel.setVisible (true);
            dr.removeFromTop (4);
            auto astRow = dr.removeFromTop (32);
            const int profW = juce::jmin (160, astRow.getWidth() / 3);
            placeLabeledRow (astRow.removeFromLeft (profW), { { &assistProfileLabel, &assistProfileBox } });
            astRow.removeFromLeft (gap);
            const int astBtnW = juce::jmax (52, (astRow.getWidth() - gap * 3) / 4);
            for (auto* b : { static_cast<juce::Component*> (&assistCaptureButton),
                             static_cast<juce::Component*> (&assistAnalyzeButton),
                             static_cast<juce::Component*> (&assistApplyButton),
                             static_cast<juce::Component*> (&assistUndoButton) })
            {
                b->setBounds (astRow.removeFromLeft (astBtnW));
                b->setVisible (true);
                astRow.removeFromLeft (gap);
            }
            dr.removeFromTop (8);
            assistReportLabel.setBounds (dr);
            assistReportLabel.setVisible (true);

            for (auto* c : { static_cast<juce::Component*> (&refSectionLabel),
                             static_cast<juce::Component*> (&refLoadButton),
                             static_cast<juce::Component*> (&refListenButton),
                             static_cast<juce::Component*> (&refMatchButton),
                             static_cast<juce::Component*> (&refRewindButton),
                             static_cast<juce::Component*> (&refClearButton),
                             static_cast<juce::Component*> (&refStatusLabel),
                             static_cast<juce::Component*> (&assistSectionLabel),
                             static_cast<juce::Component*> (&assistProfileLabel),
                             static_cast<juce::Component*> (&assistProfileBox),
                             static_cast<juce::Component*> (&assistCaptureButton),
                             static_cast<juce::Component*> (&assistAnalyzeButton),
                             static_cast<juce::Component*> (&assistApplyButton),
                             static_cast<juce::Component*> (&assistUndoButton),
                             static_cast<juce::Component*> (&assistReportLabel) })
            {
                c->toFront (false);
            }
        }
    }

    // -------------------------------------------------------------------------
    //  7. FULL-BOUNDS OVERLAYS ALWAYS ON TOP WHEN OPEN
    // -------------------------------------------------------------------------
    const auto overlayBounds = (isTouch && ! v4Bounds.outer.empty())
                                   ? toJuceRect (v4Bounds.outer)
                                   : getLocalBounds();
    if (parameterSheet != nullptr)
    {
        parameterSheet->setBounds (overlayBounds);
        parameterSheet->setVisible (parameterSheetWasOpen);
        if (parameterSheetWasOpen)
            parameterSheet->toFront (false);
    }
    if (helpSheet != nullptr)
    {
        helpSheet->setBounds (overlayBounds);
        helpSheet->setVisible (helpSheetWasOpen);
        if (helpSheetWasOpen)
            helpSheet->toFront (false);
    }
    if (presetBrowserOverlay != nullptr)
    {
        presetBrowserOverlay->setBounds (overlayBounds);
        presetBrowserOverlay->setVisible (presetBrowserWasOpen);
        if (presetBrowserWasOpen)
            presetBrowserOverlay->toFront (false);
    }

    if (v4ModulePresetPopover != nullptr && v4ModulePresetPopoverOpen)
    {
        if (v4ModulePresetButton.isVisible() && ! presetBrowserWasOpen
            && ! parameterSheetWasOpen && ! helpSheetWasOpen && v4ActiveDrawer == 0)
        {
            positionV4ModulePresetPopover();
            v4ModulePresetPopover->setVisible (true);
            v4ModulePresetPopover->toFront (false);
        }
        else
        {
            closeV4ModulePresetPopover();
        }
    }

    if (v4DicePopover != nullptr && v4DicePopoverOpen && randomButton.isVisible())
    {
        const auto safeOuter = (! v4Bounds.outer.empty())
                                   ? toJuceRect (v4Bounds.outer)
                                   : getLocalBounds().reduced (6);
        const int popW = juce::jmin (mibox::ui::DiceModePopover::preferredWidth,
                                     juce::jmax (180, safeOuter.getWidth() - 8));
        const int popH = juce::jmin (mibox::ui::DiceModePopover::preferredHeight,
                                     juce::jmax (120, safeOuter.getHeight() - 8));
        const int anchorCenterX = randomButton.getBounds().getCentreX();
        const int popX = juce::jlimit (safeOuter.getX() + 4,
                                       juce::jmax (safeOuter.getX() + 4, safeOuter.getRight() - popW - 4),
                                       anchorCenterX - popW + 26);
        const int desiredY = (isPhonePortrait && ! v4PortraitDetailOpen)
                                 ? (randomButton.getY() - popH - 4)
                                 : (randomButton.getBottom() + 4);
        const int popY = juce::jlimit (safeOuter.getY() + 4,
                                       juce::jmax (safeOuter.getY() + 4, safeOuter.getBottom() - popH - 4),
                                       desiredY);
        v4DicePopover->setBounds (popX, popY, popW, popH);
        v4DicePopover->setAnchorX (static_cast<float> (anchorCenterX - popX));
        v4DicePopover->setVisible (true);
        v4DicePopover->toFront (false);
    }

    // Native scene swapchain follows tapeScene's visible bounds
    if (! tapeScene.isVisible() && nativeRenderer != nullptr)
    {
        shutDownNativeScene();
        nativeSceneAttachAttemptsLeft = 90;
    }
    else if (tapeScene.isVisible() && nativeRenderer != nullptr)
    {
        nativeRenderer->resize (nativeSceneConfig());
    }
}

void FirstAudioProcessorEditor::paintV4Shell (juce::Graphics& g)
{
    j37diag::noteFirstFrame ("editor: first frame painted");

    const auto& palette = j37panel::paletteFor (darkTheme);
    const auto surface0 = darkTheme ? palette.background.darker (0.38f)
                                    : palette.background.darker (0.06f);
    const auto surface1Base = darkTheme ? palette.panel.darker (0.22f)
                                        : palette.panel.brighter (0.04f);
    const auto surface2Base = darkTheme ? palette.panel.brighter (0.04f)
                                        : palette.raised.brighter (0.03f);
    const auto borderCol = palette.border.withAlpha (darkTheme ? 0.30f : 0.30f);

    // Photorealistic shallow-depth-of-field studio control room backdrop (evening studio for dark themes,
    // sunlit Scandinavian mastering studio for light themes) with theme-aware frosted glass glaze
    const auto& studioBg = j37panel::assets::cachedImage (
        darkTheme ? "studio_backdrop_png" : "studio_backdrop_light_png");
    const bool hasStudioBackdrop = studioBg.isValid() && studioBg.getWidth() >= 320 && studioBg.getHeight() >= 200;
    if (hasStudioBackdrop)
    {
        j37panel::drawSmoothImage (g, studioBg, getLocalBounds().toFloat(), juce::RectanglePlacement::fillDestination);

        // Theme-harmonized atmospheric glaze (lets warm evening bokeh or sunlit studio breathe softly
        // behind smoked/frosted glass panels while preserving full WCAG AA readability)
        g.setColour (surface0.withAlpha (darkTheme ? 0.34f : 0.36f));
        g.fillAll();
    }
    else
    {
        g.fillAll (surface0);
    }

    const auto surface1 = hasStudioBackdrop
                              ? surface1Base.withAlpha (darkTheme ? 0.68f : 0.72f)
                              : surface1Base;
    const auto surface2 = hasStudioBackdrop
                              ? surface2Base.withAlpha (darkTheme ? 0.84f : 0.84f)
                              : surface2Base;

    const auto& materialAtlas = j37panel::assets::cachedImage ("panel_materials_png");
    const bool hasMaterialGrain = materialAtlas.isValid() && materialAtlas.getWidth() >= 3072
                                  && materialAtlas.getHeight() >= 256;

    const auto drawSurfaceCard = [&] (mibox::ui::RectI rect, juce::Colour fill, float radius)
    {
        if (rect.empty())
            return;
        auto rf = toJuceRect (rect).toFloat();
        if (hasStudioBackdrop && darkTheme)
        {
            g.setColour (juce::Colours::black.withAlpha (0.34f));
            g.fillRoundedRectangle (rf.expanded (1.0f).translated (0.0f, 3.0f), radius + 1.0f);
        }

        // Smoked-glass vertical gradient fill so studio lighting breathes gently through panels
        juce::ColourGradient cardGrad (fill.brighter (darkTheme ? 0.045f : 0.02f), rf.getX(), rf.getY(),
                                       fill.darker (darkTheme ? 0.06f : 0.02f), rf.getX(), rf.getBottom(), false);
        g.setGradientFill (cardGrad);
        g.fillRoundedRectangle (rf, radius);

        // Subtle physical brushed-anodized micro-grain clipped inside the rounded panel (eliminates flat plastic feel!)
        if (hasMaterialGrain)
        {
            juce::Graphics::ScopedSaveState clipState (g);
            juce::Path clipPath;
            clipPath.addRoundedRectangle (rf, radius);
            g.reduceClipRegion (clipPath);
            const int tileIndex = juce::jlimit (0, 5, static_cast<int> (themeChoice));
            g.setOpacity (darkTheme ? 0.065f : 0.05f);
            g.drawImage (materialAtlas,
                         juce::roundToInt (rf.getX()), juce::roundToInt (rf.getY()),
                         juce::roundToInt (rf.getWidth()), juce::roundToInt (rf.getHeight()),
                         tileIndex * 512, 0, 512, 256, false);
            g.setOpacity (1.0f);
        }

        if (darkTheme)
        {
            g.setColour (juce::Colours::white.withAlpha (hasStudioBackdrop ? 0.09f : 0.045f));
            g.drawHorizontalLine (juce::roundToInt (rf.getY() + 1.0f),
                                  rf.getX() + radius, rf.getRight() - radius);
        }
        g.setColour (hasStudioBackdrop && darkTheme ? juce::Colours::white.withAlpha (0.095f) : borderCol);
        g.drawRoundedRectangle (rf.reduced (0.5f), radius, 1.0f);
    };

    // 1. Top Bar surface + vertical studio brand bar beside MiBoX wordmark + calm group dividers
    drawSurfaceCard (v4Bounds.topBar, surface1, 10.0f);
    if (! v4Bounds.topBar.empty())
    {
        const float barX = static_cast<float> (v4Bounds.topBar.x + 12);
        const float barY = static_cast<float> (v4Bounds.topBar.y + 12);
        const float barH = static_cast<float> (juce::jmax (16, v4Bounds.topBar.h - 24));
        g.setColour (palette.accent);
        g.fillRoundedRectangle (barX, barY, 3.0f, barH, 1.5f);

        if (v4Bounds.formFactor != mibox::ui::UiFormFactor::phonePortrait
            && randomButton.isVisible() && compareButton.isVisible())
        {
            const float divTop = static_cast<float> (v4Bounds.topBar.y + 13);
            const float divBot = static_cast<float> (v4Bounds.topBar.bottom() - 13);
            g.setColour (borderCol.withAlpha (0.65f));
            g.drawVerticalLine (compareButton.getX() - 6, divTop, divBot);
            g.drawVerticalLine (randomButton.getRight() + 5, divTop, divBot);
        }
    }

    // 2. Inline Module Picker bar when open
    if (v4PickerOpen && ! v4Bounds.pickerBar.empty())
        drawSurfaceCard (v4Bounds.pickerBar, surface2, 8.0f);

    // 3. Module Canvas surface + Studio breadcrumb header ("SIGNAL PATH / 02 · TAPE" + "IN PATH")
    if (v4Bounds.showModuleCanvas && ! v4Bounds.moduleCanvas.empty())
    {
        drawSurfaceCard (v4Bounds.moduleCanvas, surface1, 10.0f);

        auto hdr = toJuceRect (v4Bounds.canvasHeader);
        g.setColour (borderCol.withAlpha (0.65f));
        g.drawHorizontalLine (hdr.getBottom() + 2,
                              static_cast<float> (v4Bounds.moduleCanvas.x + 10),
                              static_cast<float> (v4Bounds.moduleCanvas.right() - 10));

        if (v4RackEntries.empty())
        {
            g.setColour (palette.secondary);
            g.setFont (j37panel::panelFont (13.0f, juce::Font::bold));
            g.drawText (juce::String::fromUTF8 ("No active modules in chain \xe2\x80\x94 click '+' to add or restore a module."),
                        toJuceRect (v4Bounds.canvasBody), juce::Justification::centred, true);
        }
        else if (v4SelectedIndex >= 0 && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
        {
            const auto& item = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)];
            const bool isIns = mibox::isInsertKind (item.entry.kind);
            juce::String title;
            juce::Colour accent = palette.accent;

            if (isIns)
            {
                const auto rawName = juce::String (mibox::moduleKindName (item.entry.kind))
                                         .fromFirstOccurrenceOf ("ins_", false, true)
                                         .toUpperCase();
                title = rawName + " " + juce::String (item.entry.instance);
                accent = insertJewelAccent (darkTheme);
            }
            else
            {
                const auto kindIdx = static_cast<std::size_t> (item.entry.kind);
                const auto& spec = j37panel::containerSpecs[kindIdx];
                const int slotNum = static_cast<int> (kindIdx) + 1;
                title = (slotNum < 10 ? "0" : "") + juce::String (slotNum)
                        + juce::String::fromUTF8 (" \xc2\xb7 ") + xlat (spec.name);
                accent = (item.entry.kind == mibox::ModuleKind::tape)
                             ? palette.accent
                             : studioJewelAccent (spec.accent, darkTheme);
            }

            int tx = hdr.getX() + (v4Bounds.formFactor == mibox::ui::UiFormFactor::phonePortrait ? 80 : 2);
            if (v4Bounds.formFactor == mibox::ui::UiFormFactor::desktopStandard)
            {
                auto crumbFont = j37panel::panelFont (10.0f, juce::Font::bold);
                crumbFont.setExtraKerningFactor (0.08f);
                const int crumbW = juce::roundToInt (
                    juce::GlyphArrangement::getStringWidth (crumbFont, "SIGNAL PATH /")) + 8;
                g.setColour (palette.secondary.withAlpha (darkTheme ? 0.88f : 0.96f));
                g.setFont (crumbFont);
                g.drawText ("SIGNAL PATH /", tx, hdr.getY(), crumbW, hdr.getHeight(),
                            juce::Justification::centredLeft, false);
                tx += crumbW;
            }

            auto titleFont = j37panel::panelFont (12.0f, juce::Font::bold);
            titleFont.setExtraKerningFactor (0.05f);
            const int maxTitleW = (v4Bounds.formFactor == mibox::ui::UiFormFactor::phonePortrait
                                   && v4ResetModuleButton.isVisible())
                                      ? juce::jmax (40, v4ResetModuleButton.getX() - tx - 6)
                                      : 136;
            const int titleW = juce::jmin (
                maxTitleW, juce::roundToInt (juce::GlyphArrangement::getStringWidth (titleFont, title)) + 10);
            g.setColour (palette.text);
            g.setFont (titleFont);
            g.drawText (title, tx, hdr.getY(), titleW, hdr.getHeight(),
                        juce::Justification::centredLeft, true);

            // Crisp "IN PATH" / "OUT" status pill snugly beside module title (hidden if header controls crowd it)
            int rightCtrlMinX = hdr.getRight();
            for (const juce::Component* c : { static_cast<const juce::Component*> (&v4ModulePresetButton),
                                              static_cast<const juce::Component*> (&v4ResetOrderButton),
                                              static_cast<const juce::Component*> (&v4MoveLeftButton),
                                              static_cast<const juce::Component*> (&v4BypassInsertButton),
                                              static_cast<const juce::Component*> (&v4ModuleMixSlider),
                                              static_cast<const juce::Component*> (&v4ModuleStLinkSlider),
                                              static_cast<const juce::Component*> (&v4ModuleAutoGainButton),
                                              static_cast<const juce::Component*> (&tapeTypeBox),
                                              static_cast<const juce::Component*> (&tracksBox) })
                if (c->isVisible())
                    rightCtrlMinX = juce::jmin (rightCtrlMinX, c->getX());

            if (v4Bounds.formFactor != mibox::ui::UiFormFactor::phonePortrait)
            {
                const bool bypassed = item.entry.bypass;
                const auto pillRect = juce::Rectangle<float> (
                    static_cast<float> (tx + titleW + 4), static_cast<float> (hdr.getCentreY() - 8),
                    56.0f, 16.0f);
                if (pillRect.getRight() + 6.0f <= static_cast<float> (rightCtrlMinX))
                {
                    g.setColour (bypassed ? palette.raised : accent.withAlpha (darkTheme ? 0.16f : 0.14f));
                    g.fillRoundedRectangle (pillRect, 4.0f);
                    auto pillFont = j37panel::panelFont (9.5f, juce::Font::bold);
                    pillFont.setExtraKerningFactor (0.06f);
                    g.setColour (bypassed ? palette.secondary
                                          : j37panel::readableAccentInk (accent, darkTheme));
                    g.setFont (pillFont);
                    g.drawText (bypassed ? "OUT" : "IN PATH", pillRect.toNearestInt(),
                                juce::Justification::centred, false);
                }
            }
        }
    }

    // 4. Unified Studio I/O Panel surface + Single "I/O LEVELS" header + Crisp 2x2 Telemetry Grid
    if (v4Bounds.showIoPanel && ! v4Bounds.ioPanel.empty())
    {
        drawSurfaceCard (v4Bounds.ioPanel, surface1, 10.0f);
        if (! v4Bounds.ioIsCompactRail)
        {
            const int ix = v4Bounds.ioPanel.x + 12;
            const int iy = v4Bounds.ioPanel.y + 6;
            const int iw = v4Bounds.ioPanel.w - 24;
            g.setColour (palette.text);
            g.setFont (j37panel::panelFont (10.5f, juce::Font::bold));
            g.drawText ("I/O  " + xlat ("LEVELS"), ix, iy, iw, 15,
                        juce::Justification::centredLeft, true);

            g.setColour (borderCol.withAlpha (0.65f));
            g.drawHorizontalLine (iy + 18, static_cast<float> (ix), static_cast<float> (ix + iw));

            // Single seamless recessed telemetry footer with hairline cross-divider (deletes 4 noisy boxes!)
            const auto gridArea = juce::Rectangle<float> (
                static_cast<float> (v4Bounds.ioPanel.x + 8),
                static_cast<float> (v4Bounds.ioPanel.bottom() - 56),
                static_cast<float> (v4Bounds.ioPanel.w - 16), 48.0f);
            g.setColour (darkTheme ? juce::Colours::black.withAlpha (0.30f)
                                   : palette.readout.darker (0.08f));
            g.fillRoundedRectangle (gridArea, 6.0f);
            g.setColour (darkTheme ? juce::Colours::white.withAlpha (0.07f) : borderCol.withAlpha (0.42f));
            g.drawRoundedRectangle (gridArea.reduced (0.5f), 6.0f, 1.0f);
            g.drawHorizontalLine (juce::roundToInt (gridArea.getCentreY()),
                                  gridArea.getX() + 6.0f, gridArea.getRight() - 6.0f);
            g.drawVerticalLine (juce::roundToInt (gridArea.getCentreX()),
                                gridArea.getY() + 5.0f, gridArea.getBottom() - 5.0f);

            const float cw = gridArea.getWidth() * 0.5f;
            const float ch = gridArea.getHeight() * 0.5f;

            auto fmtDb = [] (float db) -> juce::String
            {
                if (db <= -69.5f)
                    return juce::String::fromUTF8 ("\xe2\x88\x92\xe2\x88\x9e");
                const float clean = std::round (db * 10.0f) * 0.1f + 0.0f;
                return juce::String (clean, 1);
            };
            auto lblFont = j37panel::panelFont (9.5f, juce::Font::plain);
            lblFont.setExtraKerningFactor (0.06f);
            const auto valFont = j37panel::numericFont (10.5f, juce::Font::bold);

            const auto drawCell = [&] (int col, int row, const char* lbl,
                                       const juce::String& val, juce::Colour valCol)
            {
                const auto inner = juce::Rectangle<int> (
                    juce::roundToInt (gridArea.getX() + static_cast<float> (col) * cw) + 7,
                    juce::roundToInt (gridArea.getY() + static_cast<float> (row) * ch),
                    juce::roundToInt (cw) - 14, juce::roundToInt (ch));

                g.setColour (palette.secondary.withAlpha (darkTheme ? 0.90f : 0.98f));
                g.setFont (lblFont);
                g.drawText (lbl, inner.withWidth (36), juce::Justification::centredLeft, false);

                g.setColour (valCol);
                g.setFont (valFont);
                g.drawText (val, inner, juce::Justification::centredRight, false);
            };

            const auto clipCol = darkTheme ? juce::Colour (0xffef4444) : juce::Colour (0xffb91c1c);
            const auto grAmber = darkTheme ? juce::Colour (0xfff59e0b) : juce::Colour (0xff9a5200);
            const float cleanGr = std::round (compressorMeterOut.getDisplayedDb() * 10.0f) * 0.1f + 0.0f;
            drawCell (0, 0, "PEAK",
                      fmtDb (outputMeter.getPeakHoldDb()) + (outputMeter.isClipping() ? "!" : ""),
                      outputMeter.isClipping() ? clipCol : palette.text);
            drawCell (1, 0, "RMS", fmtDb (outputMeter.getDisplayedRms()), palette.text);
            drawCell (0, 1, "LUFS", fmtDb (outputMeter.getDisplayedLufs()), palette.accent);
            drawCell (1, 1, "GR", juce::String (cleanGr, 1),
                      cleanGr < -0.05f ? grAmber : palette.secondary);
        }
    }

    // 5. Fixed Master Strip surface + Crisp Painted Mini-Knob Value Readouts + Live Status Pill
    if (v4SelectedIsEq() && v4EqView != nullptr && v4EqView->isVisible())
    {
        const std::array<const juce::Slider*, 6> eqSliders {
            &v4EqFreqSlider, &v4EqGainSlider, &v4EqQSlider,
            &v4EqDynSlider, &v4EqThreshSlider, &v4EqOutSlider
        };
        for (std::size_t i = 0; i < 6; ++i)
        {
            if (! eqSliders[i]->isVisible())
                continue;
            const auto lblB = v4EqControlLabels[i].getBounds();
            const auto valRect = juce::Rectangle<int> (
                lblB.getX(), lblB.getBottom(), juce::jmax (30, lblB.getWidth()), 16);
            juce::String valStr;
            const double v = eqSliders[i]->getValue();
            if (i == 0)
                valStr = (v >= 10000.0) ? (juce::String (v / 1000.0, 1) + " kHz")
                                        : (v >= 1000.0 ? (juce::String (v / 1000.0, 2) + " kHz")
                                                       : (juce::String (juce::roundToInt (v)) + " Hz"));
            else if (i == 2)
                valStr = juce::String (v, 2);
            else
            {
                const double clean = std::round (v * 10.0) * 0.1 + 0.0;
                valStr = (clean >= 0.05 ? "+" : "") + juce::String (clean, 1) + " dB";
            }
            const bool dynActive = (i == 3 || i == 4) && std::abs (v4EqDynSlider.getValue()) >= 0.05;
            g.setColour (dynActive ? (darkTheme ? juce::Colour (0xfffbbf24) : juce::Colour (0xff92400e))
                                   : palette.text.withAlpha (0.94f));
            auto nf = j37panel::numericFont (11.0f, juce::Font::bold);
            const float tw = juce::GlyphArrangement::getStringWidth (nf, valStr);
            if (tw > static_cast<float> (valRect.getWidth()) && tw > 0.0f)
                nf = j37panel::numericFont (
                    juce::jmax (9.0f, 11.0f * (static_cast<float> (valRect.getWidth()) / tw)),
                    juce::Font::bold);
            g.setFont (nf);
            g.drawText (valStr, valRect, juce::Justification::centredLeft, true);
        }
    }

    if (! v4Bounds.portraitQuickBar.empty())
        drawSurfaceCard (v4Bounds.portraitQuickBar, surface1, 10.0f);
    drawSurfaceCard (v4Bounds.masterStrip, surface1, 10.0f);
    if (! v4Bounds.masterStrip.empty()
        && v4Bounds.formFactor != mibox::ui::UiFormFactor::phonePortrait)
    {
        for (std::size_t i = 0; i < 4; ++i)
        {
            if (! v4MasterSliders[i].isVisible())
                continue;
            const auto lblB = v4MasterLabels[i].getBounds();
            const auto valRect = juce::Rectangle<int> (
                lblB.getX(), lblB.getBottom(), juce::jmax (54, lblB.getWidth()), 16);
            g.setColour (palette.text.withAlpha (0.94f));
            g.setFont (j37panel::numericFont (11.5f, juce::Font::bold));
            g.drawText (v4MasterSliders[i].getTextFromValue (v4MasterSliders[i].getValue()),
                        valRect, juce::Justification::centredLeft, false);
        }

        // Subtle centered studio telemetry bridging Master Strip space cleanly on wide desktop
        if (v4Bounds.masterStrip.w >= 1020)
        {
            const int midLeft = v4MasterLabels[3].getRight() + 14;
            const int midRight = transportStopButton.getX() - 16;
            if (midRight - midLeft >= 140)
            {
                auto metaFont = j37panel::panelFont (10.0f, juce::Font::plain);
                metaFont.setExtraKerningFactor (0.07f);
                g.setColour (palette.secondary.withAlpha (darkTheme ? 0.86f : 0.96f));
                g.setFont (metaFont);
                g.drawText (statusLabel.getText().isNotEmpty() ? statusLabel.getText().toUpperCase()
                                                               : juce::String ("STEREO  /  REAL TIME"),
                            juce::Rectangle<int> (midLeft, v4Bounds.masterStrip.y,
                                                  midRight - midLeft, v4Bounds.masterStrip.h),
                            juce::Justification::centred, true);
            }
        }

        // Far-right recessed obsidian OLED transport status lens (STOP / START / PLAY / SPINDOWN)
        if (v4Bounds.formFactor != mibox::ui::UiFormFactor::phoneLandscape)
        {
            const auto pillRect = juce::Rectangle<float> (
                static_cast<float> (v4Bounds.masterStrip.right() - 104),
                static_cast<float> (v4Bounds.masterStrip.y + (v4Bounds.masterStrip.h - 28) / 2),
                94.0f, 28.0f);
            const auto statusWord = currentTransportStatusWord();
            const bool isSpindown = (statusWord == "SPINDOWN");
            const bool isStart = (statusWord == "START");
            const bool isPlay = (statusWord == "PLAY");
            const bool lit = isSpindown || isStart || isPlay;

            const auto ledCol = isSpindown
                                    ? (darkTheme ? juce::Colour (0xfff59e0b) : juce::Colour (0xffb45309))
                                : isStart
                                    ? (darkTheme ? juce::Colour (0xff38bdf8) : juce::Colour (0xff0369a1))
                                : isPlay
                                    ? palette.accent
                                    : palette.secondary.withAlpha (0.55f);
            const auto textCol = isSpindown
                                     ? (darkTheme ? juce::Colour (0xfffbbf24) : juce::Colour (0xff92400e))
                                 : lit
                                     ? palette.text.withAlpha (0.94f)
                                     : palette.secondary;

            // Dark recessed glass bay with subtle inner top shadow and crisp bottom catchlight
            g.setColour (darkTheme ? juce::Colour (0xd8070a0f) : palette.readout.darker (0.08f));
            g.fillRoundedRectangle (pillRect, 6.0f);
            g.setColour (juce::Colours::black.withAlpha (darkTheme ? 0.45f : 0.10f));
            g.drawHorizontalLine (juce::roundToInt (pillRect.getY() + 1.0f),
                                  pillRect.getX() + 5.0f, pillRect.getRight() - 5.0f);
            g.setColour (darkTheme ? juce::Colours::white.withAlpha (0.09f) : borderCol);
            g.drawRoundedRectangle (pillRect.reduced (0.5f), 6.0f, 0.85f);

            // Multi-layer jewel LED lens (outer soft bloom + saturated core + tiny specular pinpoint)
            const float lx = pillRect.getX() + 13.0f;
            const float ly = pillRect.getCentreY();
            if (lit)
            {
                g.setColour (ledCol.withAlpha (0.20f));
                g.fillEllipse (lx - 6.5f, ly - 6.5f, 13.0f, 13.0f);
                g.setColour (ledCol.withAlpha (0.38f));
                g.fillEllipse (lx - 4.0f, ly - 4.0f, 8.0f, 8.0f);
            }
            g.setColour (ledCol);
            g.fillEllipse (lx - 2.6f, ly - 2.6f, 5.2f, 5.2f);
            if (lit)
            {
                g.setColour (juce::Colours::white.withAlpha (0.78f));
                g.fillEllipse (lx - 1.1f, ly - 1.4f, 1.8f, 1.8f);
            }

            const auto textBox = pillRect.withTrimmedLeft (22.0f).withTrimmedRight (6.0f);
            auto statusFont = j37panel::shrinkingFont (
                statusWord, 10.2f, juce::Font::bold, textBox.getWidth());
            statusFont.setExtraKerningFactor (0.06f);
            g.setColour (textCol);
            g.setFont (statusFont);
            g.drawText (statusWord, textBox.toNearestInt(),
                        juce::Justification::centredLeft, false);
        }
    }
}
