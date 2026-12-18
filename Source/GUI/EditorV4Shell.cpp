// =============================================================================
//  Mix Box V4 Live Main UI Shell (P2-P5, P7-P9, P11).
//
//  Implements the active default layout, painting, APVTS insert/EQ binding,
//  core container routing, and floating ENGINE / SETTINGS drawers for
//  FirstAudioProcessorEditor across all five UiFormFactor modes.
// =============================================================================

#include "PluginEditor.h"

#include "GUI/PanelAssets.h"
#include "GUI/PanelContainers.h"
#include "GUI/PanelPaint.h"
#include "GUI/PanelText.h"
#include "GUI/PanelTranslations.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
    inline juce::Rectangle<int> toJuceRect (mibox::ui::RectI r) noexcept
    {
        return { r.x, r.y, r.w, r.h };
    }

    // Curated luxury anodized jewel tones for per-module icon & LED identity
    inline juce::Colour studioJewelAccent (j37panel::ContainerAccent a) noexcept
    {
        switch (a)
        {
            case j37panel::ContainerAccent::amber:       return juce::Colour (0xffe5a84b); // warm brushed brass
            case j37panel::ContainerAccent::brass:       return juce::Colour (0xffd4a34a); // champagne gold
            case j37panel::ContainerAccent::orange:      return juce::Colour (0xffe88547); // anodized copper
            case j37panel::ContainerAccent::teal:        return juce::Colour (0xff45c4b0); // muted seafoam teal
            case j37panel::ContainerAccent::blue:        return juce::Colour (0xff58a6e8); // cobalt ice
            case j37panel::ContainerAccent::rose:        return juce::Colour (0xffd87ca8); // smoked rose quartz
            case j37panel::ContainerAccent::olive:       return juce::Colour (0xff9bc456); // sage olive
            case j37panel::ContainerAccent::burntOrange: return juce::Colour (0xffdf7a48); // studio terracotta
            case j37panel::ContainerAccent::violet:      return juce::Colour (0xffa78bfa); // amethyst
            case j37panel::ContainerAccent::neutral:     return juce::Colour (0xff94a3b8); // brushed titanium
        }
        return juce::Colour (0xff34d399);
    }

    inline juce::String mixParamIdForModule (mibox::ModuleKind kind, int instance)
    {
        if (mibox::isInsertKind (kind))
            return "ins_" + juce::String (mibox::moduleKindName (kind))
                   + juce::String (instance) + "_mix";

        switch (kind)
        {
            case mibox::ModuleKind::input:      return "core_input_mix";
            case mibox::ModuleKind::tape:       return "core_tape_mix";
            case mibox::ModuleKind::saturation: return "core_saturation_mix";
            case mibox::ModuleKind::delay:      return "core_delay_mix";
            case mibox::ModuleKind::space:      return "core_space_mix";
            case mibox::ModuleKind::vinyl:      return "core_vinyl_mix";
            case mibox::ModuleKind::dynamics:   return "core_dynamics_mix";
            case mibox::ModuleKind::rack:       return "core_rack_mix";
            case mibox::ModuleKind::autotune:     return "core_autotune_mix";
            case mibox::ModuleKind::output:       return "core_output_mix";
            case mibox::ModuleKind::insertEq:
            case mibox::ModuleKind::insertComp:
            case mibox::ModuleKind::insertDrive:
            case mibox::ModuleKind::insertFilter:
            case mibox::ModuleKind::insertDelay:
            case mibox::ModuleKind::insertSpace:
                return "core_tape_mix";
        }
        return "core_tape_mix";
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
        int cols = count;
        if (compact)
            cols = juce::jmin (count, area.getWidth() < 420 ? 3 : 4);
        else if (count <= 7 && area.getWidth() >= 540)
            cols = count; // Single studio horizontal row (matches V4 preview)
        else if (count > 7)
            cols = (count + 1) / 2;
        else if (count > 4 && area.getWidth() < 540)
            cols = (count + 1) / 2;
        cols = juce::jmax (1, cols);
        const int rows = (count + cols - 1) / cols;

        const int cellW = juce::jmax (1, area.getWidth() / cols);
        const int cellH = juce::jmax (1, area.getHeight() / rows);
        const int labelH = compact ? 15 : 17;

        for (int i = 0; i < count; ++i)
        {
            const int r = i / cols;
            const int c = i % cols;
            const int itemsInRow = (r == rows - 1) ? (count - r * cols) : cols;
            const int rowOffsetX = ((cols - itemsInRow) * cellW) / 2;

            auto cell = juce::Rectangle<int> (
                area.getX() + rowOffsetX + c * cellW,
                area.getY() + r * cellH,
                cellW,
                cellH).reduced (4, 2);

            // Center vertically inside generous cells so single-row knobs sit balanced
            const int maxKnobBlockH = compact ? 92 : 108;
            if (cell.getHeight() > maxKnobBlockH)
                cell = cell.withSizeKeepingCentre (cell.getWidth(), maxKnobBlockH);

            auto* lbl = items[static_cast<std::size_t> (i)].first;
            auto* sld = items[static_cast<std::size_t> (i)].second;

            auto lblArea = cell.removeFromTop (labelH);
            if (lbl != nullptr)
            {
                lbl->setBounds (lblArea);
                lbl->setJustificationType (juce::Justification::centred);
                lbl->setVisible (true);
            }
            if (sld != nullptr)
            {
                const int boxH = compact ? 16 : 19;
                sld->setTextBoxStyle (juce::Slider::TextBoxBelow, false,
                                      juce::jlimit (46, 86, cell.getWidth() - 4), boxH);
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
    if (auto* param = audioProcessor.parameters.getParameter (id))
        param->beginChangeGesture();
}

void FirstAudioProcessorEditor::v4EndGesture (const juce::String& id)
{
    if (auto* param = audioProcessor.parameters.getParameter (id))
        param->endChangeGesture();
}

void FirstAudioProcessorEditor::refreshV4PresetPillCaption()
{
    const auto current = audioProcessor.getCurrentPresetName();
    const bool dirty = audioProcessor.isPresetDirty();
    const auto factoryFallback = xlat ("FACTORY STATE");
    const juce::String displayFallback
        = (factoryFallback == "FACTORY STATE") ? juce::String ("Factory State") : factoryFallback;
    const juce::String label = current.isEmpty()
                                   ? displayFallback
                                   : (dirty ? current + " *" : current);
    presetBrowserButton.setButtonText (label);

    juce::String tagStr;
    const int factoryIdx = audioProcessor.getLastPresetIndex();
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

        if (card.isInsert)
        {
            card.badge = (item.zone == mibox::InsertZone::pre)
                             ? "PRE"
                             : (item.zone == mibox::InsertZone::mid ? "MID" : "POST");
            const auto rawName = juce::String (mibox::moduleKindName (card.kind))
                                     .fromFirstOccurrenceOf ("ins_", false, true)
                                     .toUpperCase();
            card.title = rawName + " " + juce::String (card.instance);
            card.accent = juce::Colour (0xff38bdf8);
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
                              : studioJewelAccent (spec.accent);
            card.mixPercent = v4ReadApvtsDenorm (mixParamIdForModule (card.kind, 0), 100.0f);

            // RACK card shows live active-stage count (§8: "RACK card shows the active count")
            if (card.kind == mibox::ModuleKind::rack)
            {
                int activeCount = 0;
                for (std::size_t k = 0; k < spec.count; ++k)
                {
                    const auto cIdx = spec.controls[k];
                    if (cIdx < controlCount
                        && v4ReadApvtsDenorm (j37panel::controlSpecs[cIdx].id, 0.0f) > 0.01f)
                    {
                        ++activeCount;
                    }
                }
                if (activeCount > 0)
                    card.statusNote = juce::String (activeCount) + " ON";
            }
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

void FirstAudioProcessorEditor::selectV4RackEntry (int index, bool openPortraitDetail)
{
    if (v4RackEntries.empty())
        return;

    v4SelectedIndex = juce::jlimit (0, static_cast<int> (v4RackEntries.size()) - 1, index);
    if (v4RackStrip != nullptr)
        v4RackStrip->setSelectedIndex (v4SelectedIndex);

    if (openPortraitDetail)
    {
        const auto ff = mibox::ui::resolveFormFactor (getWidth(), getHeight());
        if (ff == mibox::ui::UiFormFactor::phonePortrait)
            v4PortraitDetailOpen = true;
    }

    updateV4SelectionWidgets();
    resized();
    repaint();
}

void FirstAudioProcessorEditor::toggleV4BypassAt (int index)
{
    if (index < 0 || index >= static_cast<int> (v4RackEntries.size()))
        return;
    const auto target = v4RackEntries[static_cast<std::size_t> (index)];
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
    resized();
    repaint();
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

        const int nextPos = juce::jlimit (0, static_cast<int> (st.order.size()) - 1, pos + delta);
        if (pos < 0 || nextPos == pos)
            return;

        std::swap (st.order[static_cast<std::size_t> (pos)],
                   st.order[static_cast<std::size_t> (nextPos)]);
        audioProcessor.applyChainStateWithUndo (st, "Reorder Core Block");
        v4SelectedIndex += (nextPos - pos);
        syncV4RackFromProcessor();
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
    auto st = audioProcessor.getChainState();
    st.order.clear();
    st.removedCore.clear();
    st.bypassedCore.clear();
    audioProcessor.applyChainStateWithUndo (st, "Reset Chain Order");
    syncV4RackFromProcessor();
    resized();
    repaint();
}

void FirstAudioProcessorEditor::resetV4SelectedModule()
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

    resetParam (v4SelectedMixParamId());

    if (v4SelectedIsEq())
    {
        if (v4EqView != nullptr)
            v4EqView->resetFlat();
    }
    else if (v4SelectedIsInsert())
    {
        for (const auto& id : v4ActiveInsertParamIds)
            resetParam (id);
        updateV4SelectionWidgets();
    }
    else
    {
        const auto kindIdx = static_cast<std::size_t> (
            v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind);
        if (kindIdx < j37panel::numContainers)
        {
            const auto& spec = j37panel::containerSpecs[kindIdx];
            for (std::size_t i = 0; i < spec.count; ++i)
            {
                const auto ctrlIdx = spec.controls[i];
                if (ctrlIdx < controlCount)
                    resetParam (j37panel::controlSpecs[ctrlIdx].id);
            }
        }
    }

    syncV4RackFromProcessor();
    repaint();
}

void FirstAudioProcessorEditor::toggleV4Drawer (int drawerKind)
{
    if (drawerKind == 0 || v4ActiveDrawer == drawerKind)
        v4ActiveDrawer = 0;
    else
        v4ActiveDrawer = drawerKind;

    v4EngineButton.setToggleState (v4ActiveDrawer == 1, juce::dontSendNotification);
    v4SettingsButton.setToggleState (v4ActiveDrawer == 2, juce::dontSendNotification);
    v4IoSheetButton.setToggleState (v4ActiveDrawer == 3, juce::dontSendNotification);
    resized();
    repaint();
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
        if (b >= mibox::minEqBands
            && (std::abs (p.bands[b].gainDb) > 0.05f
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
    v4EqOutSlider.setValue (p.outGainDb, juce::dontSendNotification);
    v4EqRemoveBandButton.setEnabled (idx >= static_cast<int> (mibox::minEqBands));
    v4EqAddBandButton.setEnabled (p.activeBands < static_cast<int> (mibox::maxEqBands));
    v4UpdatingDockedEq = false;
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
    p.outGainDb = static_cast<float> (v4EqOutSlider.getValue());
    v4EqView->setParams (p);
    pushV4EqToApvts (p);
}

void FirstAudioProcessorEditor::configureV4InsertSliders (mibox::ModuleKind kind, int instance)
{
    v4ActiveInsertParamIds.clear();
    struct FieldSpec
    {
        const char* label;
        juce::String id;
        double minV;
        double maxV;
        double step;
        const char* suffix;
    };
    std::vector<FieldSpec> fields;
    const auto inst = juce::String (instance);

    if (kind == mibox::ModuleKind::insertComp)
    {
        const auto p = "ins_comp" + inst + "_";
        fields = {
            { "THRESH",  p + "thresh",  -48.0, 0.0,    0.1, " dB" },
            { "RATIO",   p + "ratio",   1.0,   20.0,   0.1, ":1" },
            { "ATTACK",  p + "attack",  0.1,   100.0,  0.1, " ms" },
            { "RELEASE", p + "release", 10.0,  1000.0, 1.0, " ms" },
            { "MAKEUP",  p + "makeup",  -12.0, 24.0,   0.1, " dB" }
        };
    }
    else if (kind == mibox::ModuleKind::insertDrive)
    {
        const auto p = "ins_drive" + inst + "_";
        fields = {
            { "DRIVE", p + "drive", 0.0, 1.0, 0.001, "" },
            { "TONE",  p + "tone",  0.0, 1.0, 0.001, "" }
        };
    }
    else if (kind == mibox::ModuleKind::insertFilter)
    {
        const auto p = "ins_filter" + inst + "_";
        fields = {
            { "CUTOFF",    p + "cutoff",    20.0, 20000.0, 1.0,  " Hz" },
            { "RESONANCE", p + "resonance", 0.5,  10.0,    0.01, " Q" },
            { "MODE",      p + "mode",      0.0,  2.0,     1.0,  "" }
        };
    }
    else if (kind == mibox::ModuleKind::insertDelay)
    {
        const auto p = "ins_delay" + inst + "_";
        fields = {
            { "TIME",      p + "time",      1.0,  1000.0, 0.1,   " ms" },
            { "FEEDBACK",  p + "feedback",  0.0,  0.95,   0.001, "" },
            { "TONE",      p + "tone",      0.0,  1.0,    0.001, "" },
            { "LOW CUT",   p + "low_cut",   20.0, 1000.0, 1.0,   " Hz" },
            { "DAMP",      p + "damp",      0.0,  1.0,    0.001, "" },
            { "PING-PONG", p + "ping_pong", 0.0,  1.0,    1.0,   "" }
        };
    }
    else if (kind == mibox::ModuleKind::insertSpace)
    {
        const auto p = "ins_space" + inst + "_";
        fields = {
            { "SIZE",      p + "size",      0.0,  1.0,    0.001, "" },
            { "PRE-DELAY", p + "pre_delay", 0.0,  100.0,  0.1,   " ms" },
            { "DAMP",      p + "damp",      0.0,  1.0,    0.001, "" },
            { "WIDTH",     p + "width",     0.0,  1.0,    0.001, "" },
            { "LOW CUT",   p + "low_cut",   20.0, 1000.0, 1.0,   " Hz" }
        };
    }

    for (std::size_t i = 0; i < v4InsertSliders.size(); ++i)
    {
        if (i < fields.size())
        {
            const auto& f = fields[i];
            v4ActiveInsertParamIds.push_back (f.id);
            v4InsertLabels[i].setText (f.label, juce::dontSendNotification);
            v4InsertSliders[i].setRange (f.minV, f.maxV, f.step);
            v4InsertSliders[i].setTextValueSuffix (f.suffix);
            v4InsertSliders[i].setValue (
                v4ReadApvtsDenorm (f.id, static_cast<float> (f.minV)),
                juce::dontSendNotification);
        }
    }
}

void FirstAudioProcessorEditor::updateV4SelectionWidgets()
{
    v4ModuleMixSlider.setValue (
        v4ReadApvtsDenorm (v4SelectedMixParamId(), 100.0f), juce::dontSendNotification);

    const bool hasSelection = v4SelectedIndex >= 0
                              && v4SelectedIndex < static_cast<int> (v4RackEntries.size());
    const bool isIns = v4SelectedIsInsert();
    const bool isEq = v4SelectedIsEq();

    v4BypassInsertButton.setEnabled (hasSelection);
    v4RemoveInsertButton.setEnabled (hasSelection);
    v4ResetOrderButton.setEnabled (audioProcessor.isCustomCoreOrder()
                                   || audioProcessor.hasRemovedCoreModules());

    if (hasSelection)
    {
        const auto& entry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
        v4BypassInsertButton.setToggleState (entry.bypass, juce::dontSendNotification);
    }

    if (isIns)
    {
        const auto& entry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
        v4BypassInsertButton.setToggleState (entry.bypass, juce::dontSendNotification);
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

    v4Bounds = mibox::ui::computeV4ShellBounds (getWidth(), getHeight(), levelsVisible,
                                                v4PickerOpen, v4AllExpanded,
                                                v4PortraitDetailOpen);
    const auto ff = v4Bounds.formFactor;
    const bool isPhonePortrait = ff == mibox::ui::UiFormFactor::phonePortrait;
    const bool isPhoneLandscape = ff == mibox::ui::UiFormFactor::phoneLandscape;
    const bool isTouch = mibox::ui::isTouchFormFactor (ff);
    const bool isCompactDesktop = ff == mibox::ui::UiFormFactor::desktopCompact;

    // -------------------------------------------------------------------------
    //  1. TOP BAR (50 px standard / 46 px compact / 48 px portrait / 40 px landscape)
    // -------------------------------------------------------------------------
    auto top = toJuceRect (v4Bounds.topBar).reduced (10, 6);
    const int btnH = juce::jlimit (24, 32, top.getHeight());
    const int btnY = top.getY() + (top.getHeight() - btnH) / 2;

    const int wordmarkW = isPhonePortrait ? 62 : (isCompactDesktop ? 76 : 86);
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
        if (! isCompactDesktop && ! isPhoneLandscape)
            placeTopRight (copyBButton, 68);
        placeTopRight (compareButton, isCompactDesktop ? 50 : 56);
    }

    // Preset Browser pill fills remaining center-left space between wordmark and buttons
    const int pillX = top.getX() + wordmarkW + 18;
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

        // Filter search + PRE/MID/POST target zone pills + matching insert type buttons
        if (! isPhonePortrait)
        {
            v4PickerSearch.setBounds (pb.removeFromLeft (juce::jmin (116, pb.getWidth() / 5)));
            v4PickerSearch.setVisible (true);
            pb.removeFromLeft (6);

            const int zW = 40;
            for (std::size_t z = 0; z < 3; ++z)
            {
                v4PickerZoneButtons[z].setBounds (pb.removeFromLeft (zW));
                v4PickerZoneButtons[z].setVisible (true);
                pb.removeFromLeft (3);
            }
            pb.removeFromLeft (5);
        }
        else
        {
            auto topPick = pb.removeFromTop (28);
            pb.removeFromTop (4);
            v4PickerSearch.setBounds (topPick.removeFromLeft (topPick.getWidth() / 2));
            v4PickerSearch.setVisible (true);
            topPick.removeFromLeft (4);
            const int zW = juce::jmax (1, (topPick.getWidth() - 6) / 3);
            for (std::size_t z = 0; z < 3; ++z)
            {
                v4PickerZoneButtons[z].setBounds (topPick.removeFromLeft (zW));
                v4PickerZoneButtons[z].setVisible (true);
                topPick.removeFromLeft (3);
            }
        }

        std::vector<juce::TextButton*> visibleButtons;
        // Include any removed core modules first so the user can restore ANY module from '+'
        const auto liveChain = audioProcessor.getChainState();
        for (std::size_t c = 0; c < j37panel::numContainers; ++c)
        {
            const auto kind = static_cast<mibox::ModuleKind> (c);
            if (! liveChain.isCoreRemoved (kind))
                continue;
            v4CoreRestoreButtons[c].setButtonText (
                juce::String ("+ ") + xlat (j37panel::containerSpecs[c].name));
            if (query.isEmpty()
                || v4CoreRestoreButtons[c].getButtonText().toLowerCase().contains (query))
                visibleButtons.push_back (&v4CoreRestoreButtons[c]);
        }
        for (int i = 0; i < 6; ++i)
        {
            const auto txt = v4PickerButtons[static_cast<std::size_t> (i)].getButtonText().toLowerCase();
            if (query.isEmpty() || txt.contains (query))
                visibleButtons.push_back (&v4PickerButtons[static_cast<std::size_t> (i)]);
        }

        const int nShow = juce::jmax (1, static_cast<int> (visibleButtons.size()));
        const int cols = isPhonePortrait ? juce::jmin (3, nShow) : juce::jmin (8, nShow);
        const int rows = (nShow + cols - 1) / cols;
        const int gap = 5;
        const int cw = juce::jmax (1, (pb.getWidth() - gap * (cols - 1)) / cols);
        const int ch = juce::jmax (1, (pb.getHeight() - gap * (rows - 1)) / rows);
        for (int k = 0; k < static_cast<int> (visibleButtons.size()); ++k)
        {
            const int r = k / cols;
            const int c = k % cols;
            auto* btn = visibleButtons[static_cast<std::size_t> (k)];
            btn->setBounds (pb.getX() + c * (cw + gap), pb.getY() + r * (ch + gap), cw, ch);
            btn->setVisible (true);
        }
    }

    // -------------------------------------------------------------------------
    //  3. MODULE CANVAS (Header + Real Core Container Controls OR Insert Editor)
    // -------------------------------------------------------------------------
    if (v4Bounds.showModuleCanvas && ! v4Bounds.moduleCanvas.empty())
    {
        auto hdr = toJuceRect (v4Bounds.canvasHeader);
        const int hBtnH = juce::jlimit (22, 30, hdr.getHeight() - 4);
        const int hBtnY = hdr.getY() + (hdr.getHeight() - hBtnH) / 2;

        int hx = hdr.getX();
        if (isPhonePortrait)
        {
            v4BackButton.setBounds (hx, hBtnY, 74, hBtnH);
            v4BackButton.setVisible (true);
            hx += 80;
        }

        // Reserve space on the left for painted "SIGNAL PATH / 02 · TAPE" + "IN PATH" pill
        hx += isPhonePortrait ? 116 : (isCompactDesktop ? 148 : 228);

        // Right-aligned header actions: ghost REMOVE, RESET, ghost BYPASS, ghost < >, MIX %,
        // plus inline TAPE selectors (J37 / 15 ips / Master Bus) on 02 · TAPE so there is
        // ZERO lopsided floating ComboBox row between the Tape Deck and the 7 knobs!
        int hrx = hdr.getRight();
        const auto placeHdrRight = [&] (juce::Component& c, int w)
        {
            hrx -= w;
            c.setBounds (hrx, hBtnY, w, hBtnH);
            c.setVisible (true);
            hrx -= 4;
        };

        const bool hasSelection = v4SelectedIndex >= 0
                                  && v4SelectedIndex < static_cast<int> (v4RackEntries.size());
        const bool isIns = v4SelectedIsInsert();
        const bool isTapeDesktop = ! isTouch && ! isIns && hasSelection
                                   && v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind
                                          == mibox::ModuleKind::tape;

        if (hasSelection)
        {
            placeHdrRight (v4RemoveInsertButton, isTapeDesktop ? 50 : 54);
            placeHdrRight (v4ResetModuleButton, isTapeDesktop ? 44 : 48);
            // On desktop 02 · TAPE, bypass and drag-reorder live cleanly on the rack card directly above,
            // keeping the module header calm and uncrowded for [J37] [15 ips] [Master Bus] + MIX.
            if (! isPhonePortrait && ! isTapeDesktop)
                placeHdrRight (v4BypassInsertButton, 54);
        }

        if ((audioProcessor.isCustomCoreOrder() || audioProcessor.hasRemovedCoreModules())
            && ! isPhonePortrait)
        {
            placeHdrRight (v4ResetOrderButton, 82);
        }

        if (hasSelection)
        {
            if (! isTapeDesktop)
            {
                placeHdrRight (v4MoveRightButton, 22);
                placeHdrRight (v4MoveLeftButton, 22);
            }

            if (isTapeDesktop && hrx - hx > 360)
            {
                hrx -= 6;
                placeHdrRight (instrumentBox, isCompactDesktop ? 86 : 104);
                placeHdrRight (speedBox, isCompactDesktop ? 64 : 72);
                placeHdrRight (tapeTypeBox, isCompactDesktop ? 72 : 80);
                hrx -= 6;
            }

            const int mixSliderW = isPhonePortrait ? 92 : (isCompactDesktop ? 104 : 132);
            if (hrx - mixSliderW > hx)
            {
                placeHdrRight (v4ModuleMixSlider, mixSliderW);
                v4ModuleMixLabel.setVisible (false); // Drawn cleanly inside the recessed MIX capsule
            }
        }

        // Sub-view pills (never nested; at most 4 flat pills from containerSpecs)
        if (! isIns && v4SelectedIndex >= 0
            && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
        {
            const auto kindIdx = static_cast<std::size_t> (
                v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind);
            if (kindIdx < j37panel::numContainers)
            {
                const auto& spec = j37panel::containerSpecs[kindIdx];
                if (spec.subViewCount > 0 && hrx > hx + 40)
                {
                    const int nSub = static_cast<int> (spec.subViewCount);
                    const int availSubW = hrx - hx - 4;
                    const int subW = juce::jlimit (44, 78, (availSubW - (nSub - 1) * 4) / nSub);
                    for (int s = 0; s < nSub; ++s)
                    {
                        v4SubViewButtons[static_cast<std::size_t> (s)].setBounds (
                            hx + s * (subW + 4), hBtnY, subW, hBtnH);
                        v4SubViewButtons[static_cast<std::size_t> (s)].setVisible (true);
                    }
                }
            }
        }

        // ---- Module Canvas Body ----
        auto body = toJuceRect (v4Bounds.canvasBody);
        if (isIns)
        {
            if (v4SelectedIsEq() && v4EqView != nullptr)
            {
                const int dockedH = isTouch ? 74 : 42;
                auto docked = body.removeFromBottom (dockedH);
                body.removeFromBottom (6);
                v4EqView->setBounds (body);
                v4EqView->setVisible (true);

                // Docked selected-band controls (zero hover/wheel dependency on mobile)
                if (isTouch)
                {
                    auto row1 = docked.removeFromTop (34);
                    docked.removeFromTop (4);
                    auto row2 = docked;
                    const int rw1 = row1.getWidth() / 4;
                    v4EqTypeBox.setBounds (row1.removeFromLeft (rw1).reduced (2));
                    v4EqAddBandButton.setBounds (row1.removeFromLeft (rw1).reduced (2));
                    v4EqRemoveBandButton.setBounds (row1.removeFromLeft (rw1).reduced (2));
                    v4EqFlatButton.setBounds (row1.reduced (2));

                    const int rw2 = row2.getWidth() / 4;
                    v4EqFreqSlider.setBounds (row2.removeFromLeft (rw2).reduced (2));
                    v4EqGainSlider.setBounds (row2.removeFromLeft (rw2).reduced (2));
                    v4EqQSlider.setBounds (row2.removeFromLeft (rw2).reduced (2));
                    v4EqOutSlider.setBounds (row2.reduced (2));
                }
                else
                {
                    v4EqTypeBox.setBounds (docked.removeFromLeft (96).reduced (2, 4));
                    v4EqAddBandButton.setBounds (docked.removeFromLeft (66).reduced (2, 4));
                    v4EqRemoveBandButton.setBounds (docked.removeFromLeft (66).reduced (2, 4));
                    v4EqFlatButton.setBounds (docked.removeFromLeft (54).reduced (2, 4));
                    const int slW = juce::jmax (1, docked.getWidth() / 4);
                    v4EqFreqSlider.setBounds (docked.removeFromLeft (slW).reduced (2, 4));
                    v4EqGainSlider.setBounds (docked.removeFromLeft (slW).reduced (2, 4));
                    v4EqQSlider.setBounds (docked.removeFromLeft (slW).reduced (2, 4));
                    v4EqOutSlider.setBounds (docked.reduced (2, 4));
                }

                v4EqTypeBox.setVisible (true);
                v4EqAddBandButton.setVisible (true);
                v4EqRemoveBandButton.setVisible (true);
                v4EqFlatButton.setVisible (true);
                v4EqFreqSlider.setVisible (true);
                v4EqGainSlider.setVisible (true);
                v4EqQSlider.setVisible (true);
                v4EqOutSlider.setVisible (true);
            }
            else
            {
                // Generic APVTS insert controls (COMP / DRIVE / FILTER / DELAY / SPACE)
                const int nFields = static_cast<int> (v4ActiveInsertParamIds.size());
                const int rowH = juce::jlimit (34, 48, body.getHeight() / juce::jmax (1, nFields));
                int y = body.getY() + 6;
                for (int i = 0; i < nFields && i < static_cast<int> (v4InsertSliders.size()); ++i)
                {
                    const auto idx = static_cast<std::size_t> (i);
                    v4InsertLabels[idx].setBounds (body.getX() + 6, y, 108, rowH - 6);
                    v4InsertSliders[idx].setBounds (body.getX() + 118, y,
                                                    juce::jmax (80, body.getWidth() - 124),
                                                    rowH - 6);
                    v4InsertLabels[idx].setVisible (true);
                    v4InsertSliders[idx].setVisible (true);
                    y += rowH;
                }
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
            else if (kind == mibox::ModuleKind::dynamics && subIdx == 1)
            {
                for (std::size_t i = 0; i < compressorControls.size(); ++i)
                    knobItems.emplace_back (&compressorControlLabels[i], &compressorControls[i]);
                knobItems.emplace_back (&controlLabels[98], &controls[98]);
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
                                                 { &speedLabel, &speedBox } });
                    // Force single horizontal row so discs remain full height
                    placeRotaryGrid (body, knobItems, false);
                }
                else if (! isTouch)
                {
                    // Studio hero layout matching V4 preview (impeccable layout balance):
                    // 1) Generous full-width photorealistic studio TapeScene (~62% height) with built-in HUD
                    // 2) Single balanced horizontal row of 7 sculpted rotary knobs directly below
                    // (TAPE / SPEED / INSTRUMENT selectors sit neatly integrated in the module header above!)
                    const int sceneH = juce::jlimit (156, 290, (body.getHeight() * 61) / 100);
                    auto sceneBox = body.removeFromTop (sceneH);
                    body.removeFromTop (8);
                    tapeScene.setBounds (sceneBox);
                    tapeScene.setVisible (true);

                    // Keep initial HUD summary fresh even before the first timer tick
                    {
                        const auto tr = currentTransportState() == 0 ? "STOPPED" : "PLAYING";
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

                    // Fallback inline selector strip ONLY when compact width hid header combos
                    if (! tapeTypeBox.isVisible())
                    {
                        auto metaStrip = body.removeFromTop (26);
                        body.removeFromTop (4);
                        const int tapeW = 86;
                        const int speedW = 72;
                        const int instW = 104;
                        int mx = metaStrip.getX();
                        tapeTypeBox.setBounds (mx, metaStrip.getY(), tapeW, 24);
                        tapeTypeBox.setVisible (true);
                        mx += tapeW + 6;
                        speedBox.setBounds (mx, metaStrip.getY(), speedW, 24);
                        speedBox.setVisible (true);
                        mx += speedW + 6;
                        instrumentBox.setBounds (mx, metaStrip.getY(), instW, 24);
                        instrumentBox.setVisible (true);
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
                    placeLabeledRow (selRow, { { &tapeTypeLabel, &tapeTypeBox },
                                               { &speedLabel, &speedBox } });
                    placeRotaryGrid (body, knobItems, true);
                }
            }
            else if (kind == mibox::ModuleKind::input)
            {
                auto bottomRow = body.removeFromBottom (48);
                body.removeFromBottom (6);
                if (subIdx == 0)
                {
                    placeLabeledRow (bottomRow, { { &diPadLabel, &diPadBox },
                                                  { &tracksLabel, &tracksBox } });
                }
                else
                {
                    placeLabeledRow (bottomRow, { { &inputEqOrderLabel, &inputEqOrderBox },
                                                  { nullptr, &inputEqHpButton },
                                                  { nullptr, &inputEqLpButton } });
                }
                placeRotaryGrid (body, knobItems, isTouch || isCompactDesktop);
            }
            else if (kind == mibox::ModuleKind::saturation)
            {
                if (subIdx == 0)
                {
                    auto barRow = body.removeFromTop (24);
                    body.removeFromTop (4);
                    mixBar.setBounds (barRow);
                    mixBar.setVisible (true);

                    auto selRow = body.removeFromBottom (46);
                    body.removeFromBottom (4);
                    placeLabeledRow (selRow, {
                        { &valveTypeLabel, &valveTypeBox },
                        { &pentodeTypeLabel, &pentodeTypeBox },
                        { &triodeTypeLabel, &triodeTypeBox },
                        { &transistorTypeLabel, &transistorTypeBox },
                        { &transformerTypeLabel, &transformerTypeBox },
                        { &digitalTypeLabel, &digitalTypeBox }
                    });
                }
                else if (subIdx == 1)
                {
                    auto infoRow = body.removeFromBottom (26);
                    body.removeFromBottom (4);
                    subfundLabel.setBounds (infoRow.removeFromLeft (110));
                    subfundLabel.setVisible (true);
                    subfundReadout.setBounds (infoRow);
                    subfundReadout.setVisible (true);
                }
                else if (subIdx == 2)
                {
                    auto loaderRow = body.removeFromBottom (62);
                    body.removeFromBottom (6);
                    auto leftCard = loaderRow.removeFromLeft (loaderRow.getWidth() / 2).reduced (4, 0);
                    auto rightCard = loaderRow.reduced (4, 0);

                    neuralStatusLabel.setBounds (leftCard.removeFromTop (18));
                    neuralStatusLabel.setVisible (true);
                    leftCard.removeFromTop (4);
                    loadNeuralButton.setBounds (leftCard.removeFromLeft (leftCard.getWidth() / 2 - 3));
                    leftCard.removeFromLeft (6);
                    clearNeuralButton.setBounds (leftCard);
                    loadNeuralButton.setVisible (true);
                    clearNeuralButton.setVisible (true);

                    irStatusLabel.setBounds (rightCard.removeFromTop (18));
                    irStatusLabel.setVisible (true);
                    rightCard.removeFromTop (4);
                    loadIrButton.setBounds (rightCard.removeFromLeft (rightCard.getWidth() / 2 - 3));
                    rightCard.removeFromLeft (6);
                    clearIrButton.setBounds (rightCard);
                    loadIrButton.setVisible (true);
                    clearIrButton.setVisible (true);
                }
                placeRotaryGrid (body, knobItems, isTouch || isCompactDesktop);
            }
            else if (kind == mibox::ModuleKind::delay)
            {
                auto bottomRow = body.removeFromBottom (48);
                body.removeFromBottom (6);
                placeLabeledRow (bottomRow, { { &delayTypeLabel, &delayTypeBox },
                                              { &delaySyncLabel, &delaySyncButton },
                                              { &delayRateLabel, &delayRateBox } });
                placeRotaryGrid (body, knobItems, isTouch || isCompactDesktop);
            }
            else if (kind == mibox::ModuleKind::vinyl)
            {
                if (subIdx == 0)
                {
                    auto loaderRow = body.removeFromBottom (58);
                    body.removeFromBottom (6);
                    noiseStatusLabel.setBounds (loaderRow.removeFromTop (18));
                    noiseStatusLabel.setVisible (true);
                    loaderRow.removeFromTop (4);
                    loadNoiseButton.setBounds (loaderRow.removeFromLeft (140));
                    loaderRow.removeFromLeft (8);
                    clearNoiseButton.setBounds (loaderRow.removeFromLeft (120));
                    loadNoiseButton.setVisible (true);
                    clearNoiseButton.setVisible (true);
                }
                else if (subIdx == 1)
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
                placeRotaryGrid (body, knobItems, isTouch || isCompactDesktop);
            }
            else if (kind == mibox::ModuleKind::autotune)
            {
                auto topRow = body.removeFromTop (46);
                body.removeFromTop (6);
                placeLabeledRow (topRow, { { &tuningTonicLabel, &tuningTonicBox },
                                           { &tuningModeLabel, &tuningModeBox } });
                placeRotaryGrid (body, knobItems, isTouch || isCompactDesktop);
            }
            else if (kind == mibox::ModuleKind::output)
            {
                if (subIdx == 0)
                {
                    auto infoRow = body.removeFromBottom (26);
                    body.removeFromBottom (4);
                    antiPhaseLabel.setBounds (infoRow.removeFromLeft (110));
                    antiPhaseLabel.setVisible (true);
                    antiPhaseReadout.setBounds (infoRow);
                    antiPhaseReadout.setVisible (true);
                }
                else
                {
                    auto bottomRow = body.removeFromBottom (48);
                    body.removeFromBottom (6);
                    placeLabeledRow (bottomRow, { { &outputEqOrderLabel, &outputEqOrderBox },
                                                  { nullptr, &outputEqHpButton },
                                                  { nullptr, &outputEqLpButton } });
                }
                placeRotaryGrid (body, knobItems, isTouch || isCompactDesktop);
            }
            else
            {
                placeRotaryGrid (body, knobItems, isTouch || isCompactDesktop);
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
            // Clean symmetric Studio I/O Meter Bridge:
            //   Top:    IN stereo bars | centered 0..-60 dB scale | OUT stereo bars
            //   Middle: Dedicated horizontal right-to-left COMP GR meter (honest 0..-12 dB scale!)
            //   Bottom: Seamless recessed 2x2 PEAK / RMS / LUFS / GR telemetry footer (58 px)
            io.removeFromTop (36);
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
    if (! v4Bounds.masterStrip.empty())
    {
        auto master = toJuceRect (v4Bounds.masterStrip).reduced (10, 5);
        const int mH = master.getHeight();
        const int tBtnH = juce::jlimit (24, 28, mH);
        const int tBtnY = master.getY() + (mH - tBtnH) / 2;

        // Right-aligned vector transport cluster (■ / ▶ / |◀ / SPINDOWN + painted ● PLAY OLED lens)
        if (! isPhonePortrait)
        {
            const int statusPillW = isPhoneLandscape ? 0 : 72;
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

        // Four always-visible Master Controls:
        // Desktop/landscape: crisp 38x38 NoTextBox rotary mini-knob + stacked label & painted readout right beside it
        const int gap = isPhonePortrait ? 5 : 14;
        const int maxBlockW = isPhonePortrait ? master.getWidth() : juce::jmin (master.getWidth(), 480);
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
                v4MasterSliders[idx].setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 18);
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
            drawerRect.setHeight (juce::jmin (drawerRect.getHeight(), 274));
        else if (v4ActiveDrawer == 2 && ! isTouch)
            drawerRect.setHeight (juce::jmin (drawerRect.getHeight(), 216));

        if (v4DrawerBackdrop != nullptr)
        {
            v4DrawerBackdrop->darkBackdrop = darkTheme;
            v4DrawerBackdrop->cardBounds = drawerRect;
            v4DrawerBackdrop->fillColour = darkTheme ? pal.panel.brighter (0.04f)
                                                     : pal.panel.brighter (0.08f);
            v4DrawerBackdrop->borderColour = pal.accent.withAlpha (0.58f);
            v4DrawerBackdrop->titleColour = pal.accent;
            v4DrawerBackdrop->titleText = (v4ActiveDrawer == 1)
                                              ? xlat ("ENGINE")
                                              : (v4ActiveDrawer == 2 ? xlat ("SETTINGS")
                                                                     : xlat ("LEVELS"));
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

        if (v4ActiveDrawer == 1)
        {
            // ENGINE drawer: POLARITY, AUTO GAIN, OSCRING, GLUE COMP, OVERSAMPLING, MODE, GUARD, UI SOUNDS + oscRing
            auto topSw = dr.removeFromTop (34);
            const int swW = (topSw.getWidth() - 18) / 4;
            polarityButton.setBounds (topSw.removeFromLeft (swW));
            topSw.removeFromLeft (6);
            autoGainButton.setBounds (topSw.removeFromLeft (swW));
            topSw.removeFromLeft (6);
            oscButton.setBounds (topSw.removeFromLeft (swW));
            topSw.removeFromLeft (6);
            glueButton.setBounds (topSw);
            for (auto* c : { static_cast<juce::Component*> (&polarityButton),
                             static_cast<juce::Component*> (&autoGainButton),
                             static_cast<juce::Component*> (&oscButton),
                             static_cast<juce::Component*> (&glueButton) })
            {
                c->setVisible (true);
                c->toFront (false);
            }

            dr.removeFromTop (12);
            auto midRow = dr.removeFromTop (48);
            placeLabeledRow (midRow, { { &oversamplingLabel, &oversamplingBox },
                                       { nullptr, &modeCycleButton },
                                       { &antiPhaseGuardLabel, &antiPhaseGuardButton },
                                       { &uiSoundsLabel, &uiSoundsButton } });
            for (auto* c : { static_cast<juce::Component*> (&oversamplingLabel),
                             static_cast<juce::Component*> (&oversamplingBox),
                             static_cast<juce::Component*> (&modeCycleButton),
                             static_cast<juce::Component*> (&antiPhaseGuardLabel),
                             static_cast<juce::Component*> (&antiPhaseGuardButton),
                             static_cast<juce::Component*> (&uiSoundsLabel),
                             static_cast<juce::Component*> (&uiSoundsButton) })
            {
                c->toFront (false);
            }

            dr.removeFromTop (12);
            if (dr.getHeight() >= 48)
            {
                const int ringSize = juce::jmin (dr.getHeight(), 98);
                const int ringY = dr.getY() + (dr.getHeight() - ringSize) / 2;
                oscRing.setBounds (dr.getX(), ringY, ringSize, ringSize);
                oscRing.setVisible (true);
                oscRing.toFront (false);

                auto statArea = dr.withTrimmedLeft (ringSize + 18)
                                  .withSizeKeepingCentre (dr.getWidth() - ringSize - 18, 48);
                if (bpmReadout.getText().trim().isEmpty() || bpmReadout.getText().trim() == "-")
                    bpmReadout.setText (juce::String (juce::roundToInt (audioProcessor.getDeckTempoBpm())) + " BPM",
                                        juce::dontSendNotification);
                bpmReadout.setJustificationType (juce::Justification::centredLeft);
                bpmReadout.setBounds (statArea.removeFromTop (22));
                bpmReadout.setVisible (true);
                bpmReadout.toFront (false);
                statArea.removeFromTop (4);
                statusLabel.setJustificationType (juce::Justification::centredLeft);
                statusLabel.setBounds (statArea.removeFromTop (22));
                statusLabel.setVisible (true);
                statusLabel.toFront (false);
            }
        }
        else if (v4ActiveDrawer == 2)
        {
            // SETTINGS sheet: THEME, USER COLOURS, LANGUAGE, UI SCALE, RENDERER, PARAMETERS, GUIDE, BUILD
            auto row1 = dr.removeFromTop (48);
            placeLabeledRow (row1, { { nullptr, &themeButton },
                                     { &userThemeLabel, &userThemeButton },
                                     { &languageLabel, &languageBox },
                                     { &uiScaleLabel, &uiScaleBox } });
            dr.removeFromTop (10);
            auto row2 = dr.removeFromTop (48);
            placeLabeledRow (row2, { { &backendLabel, &backendBox },
                                     { &reducedMotionLabel, &reducedMotionButton },
                                     { &parameterSheetLabel, &parameterSheetButton },
                                     { nullptr, &guideButton } });
            dr.removeFromTop (14);
            auto footRow = dr.removeFromTop (20);
            buildLabel.setJustificationType (juce::Justification::centredLeft);
            buildLabel.setBounds (footRow.removeFromLeft (footRow.getWidth() / 2));
            buildLabel.setVisible (true);
            rendererLabel.setJustificationType (juce::Justification::centredRight);
            rendererLabel.setBounds (footRow);
            rendererLabel.setVisible (true);

            for (auto* c : { static_cast<juce::Component*> (&themeButton),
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
    }

    // -------------------------------------------------------------------------
    //  7. FULL-BOUNDS OVERLAYS ALWAYS ON TOP WHEN OPEN
    // -------------------------------------------------------------------------
    if (parameterSheet != nullptr)
    {
        parameterSheet->setBounds (getLocalBounds());
        parameterSheet->setVisible (parameterSheetWasOpen);
        if (parameterSheetWasOpen)
            parameterSheet->toFront (false);
    }
    if (helpSheet != nullptr)
    {
        helpSheet->setBounds (getLocalBounds());
        helpSheet->setVisible (helpSheetWasOpen);
        if (helpSheetWasOpen)
            helpSheet->toFront (false);
    }
    if (presetBrowserOverlay != nullptr)
    {
        presetBrowserOverlay->setBounds (getLocalBounds());
        presetBrowserOverlay->setVisible (presetBrowserWasOpen);
        if (presetBrowserWasOpen)
            presetBrowserOverlay->toFront (false);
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

    // Photorealistic shallow-depth-of-field studio control room backdrop with theme-aware glaze
    const auto& studioBg = j37panel::assets::cachedImage ("studio_backdrop_png");
    const bool hasStudioBackdrop = studioBg.isValid() && studioBg.getWidth() >= 320 && studioBg.getHeight() >= 200;
    if (hasStudioBackdrop)
    {
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (studioBg, getLocalBounds().toFloat(), juce::RectanglePlacement::fillDestination, false);

        // Theme-harmonized atmospheric glaze (lets warm studio bokeh & monitors breathe cleanly in dark mode,
        // while preserving full WCAG AA readability in bright themes)
        g.setColour (surface0.withAlpha (darkTheme ? 0.34f : 0.84f));
        g.fillAll();
    }
    else
    {
        g.fillAll (surface0);
    }

    const auto surface1 = hasStudioBackdrop
                              ? surface1Base.withAlpha (darkTheme ? 0.72f : 0.90f)
                              : surface1Base;
    const auto surface2 = hasStudioBackdrop
                              ? surface2Base.withAlpha (darkTheme ? 0.84f : 0.94f)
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
            g.drawText ("No active modules in chain — click '+' to add or restore a module.",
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
                accent = juce::Colour (0xff38bdf8);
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
                             : studioJewelAccent (spec.accent);
            }

            int tx = hdr.getX() + (v4Bounds.formFactor == mibox::ui::UiFormFactor::phonePortrait ? 80 : 2);
            if (v4Bounds.formFactor != mibox::ui::UiFormFactor::phonePortrait)
            {
                auto crumbFont = j37panel::panelFont (10.0f, juce::Font::bold);
                crumbFont.setExtraKerningFactor (0.08f);
                const int crumbW = juce::roundToInt (
                    juce::GlyphArrangement::getStringWidth (crumbFont, "SIGNAL PATH /")) + 8;
                g.setColour (palette.secondary.withAlpha (0.72f));
                g.setFont (crumbFont);
                g.drawText ("SIGNAL PATH /", tx, hdr.getY(), crumbW, hdr.getHeight(),
                            juce::Justification::centredLeft, false);
                tx += crumbW;
            }

            auto titleFont = j37panel::panelFont (12.0f, juce::Font::bold);
            titleFont.setExtraKerningFactor (0.05f);
            const int titleW = juce::jmin (
                136, juce::roundToInt (juce::GlyphArrangement::getStringWidth (titleFont, title)) + 10);
            g.setColour (palette.text);
            g.setFont (titleFont);
            g.drawText (title, tx, hdr.getY(), titleW, hdr.getHeight(),
                        juce::Justification::centredLeft, true);

            // Crisp "IN PATH" / "OUT" status pill snugly beside module title
            if (v4Bounds.formFactor != mibox::ui::UiFormFactor::phonePortrait)
            {
                const bool bypassed = item.entry.bypass;
                const auto pillRect = juce::Rectangle<float> (
                    static_cast<float> (tx + titleW + 4), static_cast<float> (hdr.getCentreY() - 8),
                    54.0f, 16.0f);
                g.setColour (bypassed ? palette.raised : accent.withAlpha (0.16f));
                g.fillRoundedRectangle (pillRect, 4.0f);
                auto pillFont = j37panel::panelFont (9.0f, juce::Font::bold);
                pillFont.setExtraKerningFactor (0.07f);
                g.setColour (bypassed ? palette.secondary : accent.brighter (0.15f));
                g.setFont (pillFont);
                g.drawText (bypassed ? "OUT" : "IN PATH", pillRect.toNearestInt(),
                            juce::Justification::centred, false);
            }
        }
    }

    // 4. Unified Studio I/O Panel surface + "I/O" / divider / "LEVELS" + Crisp 2x2 Telemetry Grid
    if (v4Bounds.showIoPanel && ! v4Bounds.ioPanel.empty())
    {
        drawSurfaceCard (v4Bounds.ioPanel, surface1, 10.0f);
        if (! v4Bounds.ioIsCompactRail)
        {
            const int ix = v4Bounds.ioPanel.x + 12;
            const int iy = v4Bounds.ioPanel.y + 8;
            const int iw = v4Bounds.ioPanel.w - 24;
            g.setColour (palette.text);
            g.setFont (j37panel::panelFont (11.5f, juce::Font::bold));
            g.drawText ("I/O", ix, iy, iw, 16, juce::Justification::centredLeft, false);

            g.setColour (borderCol.withAlpha (0.65f));
            g.drawHorizontalLine (iy + 19, static_cast<float> (ix), static_cast<float> (ix + iw));

            g.setColour (palette.secondary.withAlpha (0.85f));
            g.setFont (j37panel::panelFont (10.0f, juce::Font::bold));
            g.drawText (xlat ("LEVELS"), ix, iy + 22, iw, 14,
                        juce::Justification::centredLeft, false);

            // Single seamless recessed telemetry footer with hairline cross-divider (deletes 4 noisy boxes!)
            const auto gridArea = juce::Rectangle<float> (
                static_cast<float> (v4Bounds.ioPanel.x + 8),
                static_cast<float> (v4Bounds.ioPanel.bottom() - 56),
                static_cast<float> (v4Bounds.ioPanel.w - 16), 48.0f);
            g.setColour (darkTheme ? juce::Colours::black.withAlpha (0.30f)
                                   : palette.readout.darker (0.08f));
            g.fillRoundedRectangle (gridArea, 6.0f);
            g.setColour (darkTheme ? juce::Colours::white.withAlpha (0.06f) : borderCol.withAlpha (0.35f));
            g.drawRoundedRectangle (gridArea.reduced (0.5f), 6.0f, 0.75f);
            g.drawHorizontalLine (juce::roundToInt (gridArea.getCentreY()),
                                  gridArea.getX() + 6.0f, gridArea.getRight() - 6.0f);
            g.drawVerticalLine (juce::roundToInt (gridArea.getCentreX()),
                                gridArea.getY() + 5.0f, gridArea.getBottom() - 5.0f);

            const float cw = gridArea.getWidth() * 0.5f;
            const float ch = gridArea.getHeight() * 0.5f;

            auto fmtDb = [] (float db) -> juce::String
            {
                return db <= -69.5f ? "-inf" : juce::String (db, 1);
            };
            auto lblFont = j37panel::panelFont (9.0f, juce::Font::plain);
            lblFont.setExtraKerningFactor (0.07f);
            const auto valFont = j37panel::panelFont (10.5f, juce::Font::bold);

            const auto drawCell = [&] (int col, int row, const char* lbl,
                                       const juce::String& val, juce::Colour valCol)
            {
                const auto inner = juce::Rectangle<int> (
                    juce::roundToInt (gridArea.getX() + static_cast<float> (col) * cw) + 7,
                    juce::roundToInt (gridArea.getY() + static_cast<float> (row) * ch),
                    juce::roundToInt (cw) - 14, juce::roundToInt (ch));

                g.setColour (palette.secondary.withAlpha (0.76f));
                g.setFont (lblFont);
                g.drawText (lbl, inner.withWidth (36), juce::Justification::centredLeft, false);

                g.setColour (valCol);
                g.setFont (valFont);
                g.drawText (val, inner, juce::Justification::centredRight, false);
            };

            drawCell (0, 0, "PEAK", fmtDb (outputMeter.getPeakHoldDb()),
                      outputMeter.isClipping() ? juce::Colour (0xffef4444) : palette.text);
            drawCell (1, 0, "RMS", fmtDb (outputMeter.getDisplayedRms()), palette.text);
            drawCell (0, 1, "LUFS", fmtDb (outputMeter.getDisplayedLufs()), palette.accent);
            drawCell (1, 1, "GR", juce::String (compressorMeterOut.getDisplayedDb(), 1),
                      compressorMeterOut.getDisplayedDb() < -0.1f ? juce::Colour (0xfff59e0b)
                                                                  : palette.secondary.brighter (0.25f));
        }
    }

    // 5. Fixed Master Strip surface + Crisp Painted Mini-Knob Value Readouts + Live Status Pill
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
            g.setColour (palette.text.withAlpha (0.92f));
            g.setFont (j37panel::panelFont (11.5f, juce::Font::bold));
            g.drawText (v4MasterSliders[i].getTextFromValue (v4MasterSliders[i].getValue()),
                        valRect, juce::Justification::centredLeft, false);
        }

        // Subtle centered studio telemetry bridging Master Strip space cleanly on wide desktop
        if (v4Bounds.masterStrip.w >= 1020)
        {
            const int midLeft = v4Bounds.masterStrip.x + 510;
            const int midRight = transportStopButton.getX() - 16;
            if (midRight - midLeft >= 140)
            {
                auto metaFont = j37panel::panelFont (9.5f, juce::Font::plain);
                metaFont.setExtraKerningFactor (0.08f);
                g.setColour (palette.secondary.withAlpha (0.55f));
                g.setFont (metaFont);
                g.drawText (statusLabel.getText().isNotEmpty() ? statusLabel.getText().toUpperCase()
                                                               : juce::String ("STEREO  /  REAL TIME"),
                            juce::Rectangle<int> (midLeft, v4Bounds.masterStrip.y,
                                                  midRight - midLeft, v4Bounds.masterStrip.h),
                            juce::Justification::centred, true);
            }
        }

        // Far-right recessed obsidian OLED transport status lens (replaces flat Bootstrap badge!)
        if (v4Bounds.formFactor != mibox::ui::UiFormFactor::phoneLandscape)
        {
            const auto pillRect = juce::Rectangle<float> (
                static_cast<float> (v4Bounds.masterStrip.right() - 80),
                static_cast<float> (v4Bounds.masterStrip.y + (v4Bounds.masterStrip.h - 28) / 2),
                70.0f, 28.0f);
            const bool running = currentTransportState() != 0;
            const auto ledCol = running ? palette.accent : palette.secondary.withAlpha (0.55f);

            // Dark recessed glass bay with subtle inner top shadow and crisp bottom catchlight
            g.setColour (darkTheme ? juce::Colour (0xd8070a0f) : palette.readout.darker (0.08f));
            g.fillRoundedRectangle (pillRect, 6.0f);
            g.setColour (juce::Colours::black.withAlpha (darkTheme ? 0.45f : 0.10f));
            g.drawHorizontalLine (juce::roundToInt (pillRect.getY() + 1.0f),
                                  pillRect.getX() + 5.0f, pillRect.getRight() - 5.0f);
            g.setColour (darkTheme ? juce::Colours::white.withAlpha (0.09f) : borderCol);
            g.drawRoundedRectangle (pillRect.reduced (0.5f), 6.0f, 0.85f);

            // Multi-layer jewel LED lens (outer soft bloom + saturated core + tiny specular pinpoint)
            const float lx = pillRect.getX() + 14.0f;
            const float ly = pillRect.getCentreY();
            if (running)
            {
                g.setColour (ledCol.withAlpha (0.20f));
                g.fillEllipse (lx - 6.5f, ly - 6.5f, 13.0f, 13.0f);
                g.setColour (ledCol.withAlpha (0.38f));
                g.fillEllipse (lx - 4.0f, ly - 4.0f, 8.0f, 8.0f);
            }
            g.setColour (ledCol);
            g.fillEllipse (lx - 2.6f, ly - 2.6f, 5.2f, 5.2f);
            if (running)
            {
                g.setColour (juce::Colours::white.withAlpha (0.78f));
                g.fillEllipse (lx - 1.1f, ly - 1.4f, 1.8f, 1.8f);
            }

            auto statusFont = j37panel::panelFont (10.5f, juce::Font::bold);
            statusFont.setExtraKerningFactor (0.10f);
            g.setColour (running ? palette.text.withAlpha (0.94f) : palette.secondary);
            g.setFont (statusFont);
            g.drawText (running ? "PLAY" : "STOP",
                        pillRect.withTrimmedLeft (24.0f).withTrimmedRight (6.0f).toNearestInt(),
                        juce::Justification::centredLeft, false);
        }
    }
}
