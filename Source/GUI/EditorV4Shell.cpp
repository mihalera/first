// =============================================================================
//  Mix Box V4 Live Main UI Shell (P2-P5, P7-P9, P11).
//
//  Implements the active default layout, painting, APVTS insert/EQ binding,
//  core container routing, and floating ENGINE / SETTINGS drawers for
//  FirstAudioProcessorEditor across all five UiFormFactor modes.
// =============================================================================

#include "PluginEditor.h"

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

    inline juce::Colour accentForContainer (j37panel::ContainerAccent a) noexcept
    {
        switch (a)
        {
            case j37panel::ContainerAccent::amber:       return juce::Colour (0xfff59e0b);
            case j37panel::ContainerAccent::brass:       return juce::Colour (0xffd4a34a);
            case j37panel::ContainerAccent::orange:      return juce::Colour (0xfff97316);
            case j37panel::ContainerAccent::teal:        return juce::Colour (0xff2dd4bf);
            case j37panel::ContainerAccent::blue:        return juce::Colour (0xff38bdf8);
            case j37panel::ContainerAccent::rose:        return juce::Colour (0xfff472b6);
            case j37panel::ContainerAccent::olive:       return juce::Colour (0xffa3e635);
            case j37panel::ContainerAccent::burntOrange: return juce::Colour (0xffea580c);
            case j37panel::ContainerAccent::violet:      return juce::Colour (0xffa78bfa);
            case j37panel::ContainerAccent::neutral:     return juce::Colour (0xff94a3b8);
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
        else if (count > 6)
            cols = (count + 1) / 2;
        else if (count > 4 && area.getHeight() >= 210)
            cols = (count + 1) / 2;
        cols = juce::jmax (1, cols);
        const int rows = (count + cols - 1) / cols;

        const int cellW = juce::jmax (1, area.getWidth() / cols);
        const int cellH = juce::jmax (1, area.getHeight() / rows);
        const int labelH = compact ? 15 : 16;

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
                cellH).reduced (4, 3);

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
                const int boxH = compact ? 16 : 18;
                sld->setTextBoxStyle (juce::Slider::TextBoxBelow, false,
                                      juce::jlimit (46, 92, cell.getWidth() - 6), boxH);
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

            if (lbl != nullptr)
            {
                lbl->setBounds (cell.removeFromTop (lblH));
                lbl->setJustificationType (juce::Justification::centredLeft);
                lbl->setVisible (true);
                cell.removeFromTop (2);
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
    const juce::String label = current.isEmpty()
                                   ? xlat ("FACTORY STATE")
                                   : (dirty ? current + " *" : current);
    presetBrowserButton.setButtonText (label);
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
            if (mibox::isCoreKind (e.kind))
                v4RackEntries.push_back ({ e, mibox::InsertZone::mid });
    }
    else
    {
        for (std::size_t c = 0; c < j37panel::numContainers; ++c)
            v4RackEntries.push_back ({ { static_cast<mibox::ModuleKind> (c), 0, false },
                                       mibox::InsertZone::mid });
    }

    for (const auto& e : st.mid)
        v4RackEntries.push_back ({ e, mibox::InsertZone::mid });

    for (const auto& e : st.post)
        v4RackEntries.push_back ({ e, mibox::InsertZone::post });

    std::vector<mibox::ui::RackCardModel> cards;
    cards.reserve (v4RackEntries.size());
    for (const auto& item : v4RackEntries)
    {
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
            card.title = juce::String (mibox::moduleKindName (card.kind)).toUpperCase()
                         + " " + juce::String (card.instance);
            card.accent = juce::Colour (0xff38bdf8);
            card.mixPercent = v4ReadApvtsDenorm (
                mixParamIdForModule (card.kind, card.instance), 100.0f);
        }
        else
        {
            const auto idx = static_cast<std::size_t> (card.kind);
            const auto& spec = j37panel::containerSpecs[idx];
            card.badge = spec.stageBadge;
            card.title = xlat (spec.name);
            card.accent = accentForContainer (spec.accent);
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

    v4SelectedIndex = juce::jlimit (
        0, juce::jmax (0, static_cast<int> (v4RackEntries.size()) - 1), v4SelectedIndex);
    v4RackStrip->setCards (std::move (cards), v4SelectedIndex);
    v4ResetOrderButton.setEnabled (audioProcessor.isCustomCoreOrder());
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
    if (! mibox::isInsertKind (target.entry.kind))
        return;

    auto st = audioProcessor.getChainState();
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

void FirstAudioProcessorEditor::removeV4SelectedInsert()
{
    if (! v4SelectedIsInsert())
        return;

    const auto target = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
    auto st = audioProcessor.getChainState();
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
    syncV4RackFromProcessor();
    resized();
    repaint();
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

    const bool isIns = v4SelectedIsInsert();
    const bool isEq = v4SelectedIsEq();

    v4BypassInsertButton.setEnabled (isIns);
    v4RemoveInsertButton.setEnabled (isIns);
    v4ResetOrderButton.setEnabled (audioProcessor.isCustomCoreOrder());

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

void FirstAudioProcessorEditor::hideV4OnlyWidgets()
{
    if (v4RackStrip != nullptr)
        v4RackStrip->setVisible (false);
    if (v4EqView != nullptr)
        v4EqView->setVisible (false);
    if (v4DrawerBackdrop != nullptr)
        v4DrawerBackdrop->setVisible (false);

    v4EngineButton.setVisible (false);
    v4SettingsButton.setVisible (false);
    v4IoSheetButton.setVisible (false);
    v4DrawerCloseButton.setVisible (false);
    v4PickerSearch.setVisible (false);
    for (auto& z : v4PickerZoneButtons)
        z.setVisible (false);
    v4BackButton.setVisible (false);
    v4ModuleMixLabel.setVisible (false);
    v4ModuleMixSlider.setVisible (false);
    v4MoveLeftButton.setVisible (false);
    v4MoveRightButton.setVisible (false);
    v4BypassInsertButton.setVisible (false);
    v4RemoveInsertButton.setVisible (false);
    v4ResetModuleButton.setVisible (false);
    v4ResetOrderButton.setVisible (false);
    v4EqTypeBox.setVisible (false);
    v4EqAddBandButton.setVisible (false);
    v4EqRemoveBandButton.setVisible (false);
    v4EqFlatButton.setVisible (false);
    v4EqFreqSlider.setVisible (false);
    v4EqGainSlider.setVisible (false);
    v4EqQSlider.setVisible (false);
    v4EqOutSlider.setVisible (false);

    for (auto& b : v4PickerButtons)
        b.setVisible (false);
    for (auto& b : v4SubViewButtons)
        b.setVisible (false);
    for (auto& l : v4InsertLabels)
        l.setVisible (false);
    for (auto& s : v4InsertSliders)
        s.setVisible (false);
    for (auto& l : v4MasterLabels)
        l.setVisible (false);
    for (auto& s : v4MasterSliders)
        s.setVisible (false);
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
    const bool mixBoxRackWasOpen
        = mixBoxRackOverlay != nullptr && mixBoxRackOverlay->isVisible();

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
    //  1. TOP BAR (52 px standard / 46 px compact / 48 px portrait / 40 px landscape)
    // -------------------------------------------------------------------------
    auto top = toJuceRect (v4Bounds.topBar).reduced (10, 6);
    const int btnH = juce::jlimit (24, 34, top.getHeight());
    const int btnY = top.getY() + (top.getHeight() - btnH) / 2;

    const int wordmarkW = isPhonePortrait ? 64 : (isCompactDesktop ? 82 : 96);
    titleLabel.setFont (juce::Font (juce::FontOptions (
        "Georgia, Times New Roman, Times, serif",
        uiFontSize (isPhonePortrait ? 18.0f : 23.0f), juce::Font::bold)));
    titleLabel.setJustificationType (juce::Justification::centredLeft);
    titleLabel.setBounds (top.getX(), top.getY(), wordmarkW, top.getHeight());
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

    placeTopRight (v4SettingsButton, isPhonePortrait ? 48 : (isCompactDesktop ? 66 : 76));
    placeTopRight (v4EngineButton, isPhonePortrait ? 46 : (isCompactDesktop ? 58 : 70));
    if (isTouch || isCompactDesktop)
        placeTopRight (v4IoSheetButton, isPhonePortrait ? 32 : 42);
    if (! isTouch && ! isCompactDesktop)
        placeTopRight (levelsButton, 70);
    placeTopRight (bypassButton, isPhonePortrait ? 52 : (isCompactDesktop ? 58 : 66));
    if (! isPhonePortrait)
        placeTopRight (deltaButton, isCompactDesktop ? 54 : 64);

    // Center-right workflow cluster (desktop & landscape)
    if (! isPhonePortrait)
    {
        rx -= 3;
        placeTopRight (randomButton, isCompactDesktop ? 36 : 42);
        placeTopRight (redoButton, isCompactDesktop ? 42 : 48);
        placeTopRight (undoButton, isCompactDesktop ? 42 : 48);
        if (! isCompactDesktop && ! isPhoneLandscape)
            placeTopRight (copyBButton, 62);
        placeTopRight (compareButton, isCompactDesktop ? 50 : 56);
    }

    // Preset Browser pill fills remaining center-left space between wordmark and buttons
    const int pillX = top.getX() + wordmarkW + 6;
    const int pillW = juce::jmax (24, rx - pillX - 4);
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

        std::vector<int> visibleIdx;
        for (int i = 0; i < 6; ++i)
        {
            const auto txt = v4PickerButtons[static_cast<std::size_t> (i)].getButtonText().toLowerCase();
            if (query.isEmpty() || txt.contains (query))
                visibleIdx.push_back (i);
        }

        const int nShow = juce::jmax (1, static_cast<int> (visibleIdx.size()));
        const int cols = isPhonePortrait ? juce::jmin (3, nShow) : nShow;
        const int rows = (nShow + cols - 1) / cols;
        const int gap = 5;
        const int cw = juce::jmax (1, (pb.getWidth() - gap * (cols - 1)) / cols);
        const int ch = juce::jmax (1, (pb.getHeight() - gap * (rows - 1)) / rows);
        for (int k = 0; k < static_cast<int> (visibleIdx.size()); ++k)
        {
            const int r = k / cols;
            const int c = k % cols;
            auto& btn = v4PickerButtons[static_cast<std::size_t> (visibleIdx[static_cast<std::size_t> (k)])];
            btn.setBounds (pb.getX() + c * (cw + gap), pb.getY() + r * (ch + gap), cw, ch);
            btn.setVisible (true);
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

        // Reserve space on the left for painted stage badge + module title
        hx += isPhonePortrait ? 110 : (isCompactDesktop ? 130 : 175);

        // Right-aligned header actions: RESET/REMOVE, BYPASS, RESET ORDER, <, >, MIX %
        int hrx = hdr.getRight();
        const auto placeHdrRight = [&] (juce::Component& c, int w)
        {
            hrx -= w;
            c.setBounds (hrx, hBtnY, w, hBtnH);
            c.setVisible (true);
            hrx -= 4;
        };

        const bool isIns = v4SelectedIsInsert();
        if (isIns)
        {
            placeHdrRight (v4RemoveInsertButton, 62);
            placeHdrRight (v4BypassInsertButton, 60);
        }
        else
        {
            placeHdrRight (v4ResetModuleButton, 54);
        }

        if (audioProcessor.isCustomCoreOrder() && ! isPhonePortrait)
            placeHdrRight (v4ResetOrderButton, 86);

        placeHdrRight (v4MoveRightButton, 26);
        placeHdrRight (v4MoveLeftButton, 26);

        const int mixSliderW = isPhonePortrait ? 96 : (isCompactDesktop ? 104 : 124);
        if (hrx - mixSliderW - 30 > hx)
        {
            placeHdrRight (v4ModuleMixSlider, mixSliderW);
            v4ModuleMixLabel.setBounds (hrx - 28, hBtnY, 28, hBtnH);
            v4ModuleMixLabel.setVisible (true);
            hrx -= 32;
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
                    const int sceneH = juce::jlimit (84, 152, (body.getHeight() * 34) / 100);
                    auto sceneRow = body.removeFromTop (sceneH);
                    body.removeFromTop (6);

                    auto rightInfo = sceneRow.removeFromRight (juce::jmin (220, sceneRow.getWidth() / 3));
                    sceneRow.removeFromRight (8);
                    tapeScene.setBounds (sceneRow);
                    tapeScene.setVisible (true);

                    auto selTop = rightInfo.removeFromTop (44);
                    placeLabeledRow (selTop, { { &tapeTypeLabel, &tapeTypeBox },
                                               { &speedLabel, &speedBox } });
                    rightInfo.removeFromTop (6);
                    auto selMid = rightInfo.removeFromTop (44);
                    placeLabeledRow (selMid, { { &instrumentLabel, &instrumentBox } });
                    rightInfo.removeFromTop (4);
                    if (rightInfo.getHeight() >= 18)
                    {
                        auto telemRow = rightInfo.removeFromTop (18);
                        bpmReadout.setBounds (telemRow.removeFromLeft (telemRow.getWidth() / 2));
                        bpmReadout.setVisible (true);
                        harmonicsReadout.setBounds (telemRow);
                        harmonicsReadout.setVisible (true);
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
            io.removeFromTop (20); // I/O header painted by paintV4Shell()
            const int grH = juce::jlimit (64, 96, io.getHeight() / 4);
            auto grArea = io.removeFromBottom (grH);
            io.removeFromBottom (8);

            const int meterW = (io.getWidth() - 6) / 2;
            inputMeter.setBounds (io.removeFromLeft (meterW));
            io.removeFromLeft (6);
            outputMeter.setBounds (io);

            compressorMeterOut.setBounds (grArea);

            inputMeter.setVisible (true);
            outputMeter.setVisible (true);
            compressorMeterOut.setVisible (true);
        }
    }

    // -------------------------------------------------------------------------
    //  5. FIXED MASTER STRIP (Always-Visible INPUT / MIX / OUTPUT / WIDTH + Transport)
    // -------------------------------------------------------------------------
    if (! v4Bounds.masterStrip.empty())
    {
        auto master = toJuceRect (v4Bounds.masterStrip).reduced (10, 6);
        const int mH = master.getHeight();
        const int tBtnH = juce::jlimit (24, 34, mH);
        const int tBtnY = master.getY() + (mH - tBtnH) / 2;

        // Right-aligned transport cluster (STOP / PLAY / START / BRAKE — NO 3D/DECK button!)
        if (! isPhonePortrait)
        {
            const int tW = isPhoneLandscape ? 46 : 54;
            const int brakeW = isPhoneLandscape ? 54 : 68;
            auto transportBox = master.removeFromRight (tW * 3 + brakeW + 12);
            master.removeFromRight (10);

            transportStopButton.setBounds (transportBox.removeFromLeft (tW).withY (tBtnY).withHeight (tBtnH));
            transportBox.removeFromLeft (4);
            transportPlayButton.setBounds (transportBox.removeFromLeft (tW).withY (tBtnY).withHeight (tBtnH));
            transportBox.removeFromLeft (4);
            transportStartButton.setBounds (transportBox.removeFromLeft (tW).withY (tBtnY).withHeight (tBtnH));
            transportBox.removeFromLeft (4);
            spindownButton.setBounds (transportBox.withY (tBtnY).withHeight (tBtnH));

            transportStopButton.setVisible (true);
            transportPlayButton.setVisible (true);
            transportStartButton.setVisible (true);
            spindownButton.setVisible (true);
        }

        // Four always-visible Master Controls
        const int gap = isPhonePortrait ? 5 : 8;
        const int slotW = juce::jmax (1, (master.getWidth() - gap * 3) / 4);
        for (int i = 0; i < 4; ++i)
        {
            const auto idx = static_cast<std::size_t> (i);
            auto cell = juce::Rectangle<int> (
                master.getX() + i * (slotW + gap), master.getY(), slotW, mH);
            v4MasterLabels[idx].setBounds (cell.removeFromTop (14));
            if (isPhonePortrait)
            {
                v4MasterSliders[idx].setSliderStyle (juce::Slider::LinearBar);
                v4MasterSliders[idx].setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 18);
            }
            else
            {
                v4MasterSliders[idx].setSliderStyle (juce::Slider::LinearHorizontal);
                v4MasterSliders[idx].setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 20);
            }
            v4MasterSliders[idx].setBounds (cell);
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
        if (v4DrawerBackdrop != nullptr)
        {
            v4DrawerBackdrop->fillColour = darkTheme ? pal.raised.darker (0.08f)
                                                     : pal.panel.brighter (0.08f);
            v4DrawerBackdrop->borderColour = pal.accent.withAlpha (0.72f);
            v4DrawerBackdrop->titleColour = pal.accent;
            v4DrawerBackdrop->titleText = (v4ActiveDrawer == 1)
                                              ? xlat ("ENGINE")
                                              : (v4ActiveDrawer == 2 ? xlat ("SETTINGS")
                                                                     : xlat ("LEVELS"));
            v4DrawerBackdrop->setBounds (toJuceRect (v4Bounds.drawerOverlay));
            v4DrawerBackdrop->setVisible (true);
            v4DrawerBackdrop->toFront (false);
        }

        auto dr = toJuceRect (v4Bounds.drawerOverlay).reduced (14, 12);
        auto hdrRow = dr.removeFromTop (28);
        v4DrawerCloseButton.setBounds (hdrRow.removeFromRight (64));
        v4DrawerCloseButton.setVisible (true);
        v4DrawerCloseButton.toFront (false);
        dr.removeFromTop (8);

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

            dr.removeFromTop (10);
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

            dr.removeFromTop (10);
            if (dr.getHeight() >= 48)
            {
                const int ringSize = juce::jmin (dr.getHeight(), 112);
                oscRing.setBounds (dr.getX(), dr.getY(), ringSize, ringSize);
                oscRing.setVisible (true);
                oscRing.toFront (false);

                auto statArea = dr.withTrimmedLeft (ringSize + 14);
                bpmReadout.setBounds (statArea.removeFromTop (22));
                bpmReadout.setVisible (true);
                bpmReadout.toFront (false);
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
                                     { &parameterSheetLabel, &parameterSheetButton },
                                     { nullptr, &guideButton } });
            dr.removeFromTop (12);
            buildLabel.setBounds (dr.removeFromTop (20));
            buildLabel.setVisible (true);
            rendererLabel.setBounds (dr.removeFromTop (18));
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
    if (mixBoxRackOverlay != nullptr)
    {
        mixBoxRackOverlay->setBounds (getLocalBounds());
        mixBoxRackOverlay->setVisible (mixBoxRackWasOpen);
        if (mixBoxRackWasOpen)
            mixBoxRackOverlay->toFront (false);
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
    const auto surface0 = darkTheme ? palette.background.darker (0.28f)
                                    : palette.background.darker (0.06f);
    const auto surface1 = darkTheme ? palette.panel.darker (0.08f)
                                    : palette.panel.brighter (0.04f);
    const auto surface2 = darkTheme ? palette.raised
                                    : palette.raised.brighter (0.03f);
    const auto borderCol = palette.knobEdge.withAlpha (darkTheme ? 0.55f : 0.40f);

    g.fillAll (surface0);

    const auto drawSurfaceCard = [&] (mibox::ui::RectI rect, juce::Colour fill, float radius)
    {
        if (rect.empty())
            return;
        auto rf = toJuceRect (rect).toFloat();
        g.setColour (fill);
        g.fillRoundedRectangle (rf, radius);
        g.setColour (borderCol);
        g.drawRoundedRectangle (rf.reduced (0.5f), radius, 1.0f);
    };

    // 1. Top Bar surface
    drawSurfaceCard (v4Bounds.topBar, surface1, 10.0f);

    // 2. Inline Insert Picker bar when open
    if (v4PickerOpen && ! v4Bounds.pickerBar.empty())
        drawSurfaceCard (v4Bounds.pickerBar, surface2, 8.0f);

    // 3. Module Canvas surface + painted stage badge & module title in header
    if (v4Bounds.showModuleCanvas && ! v4Bounds.moduleCanvas.empty())
    {
        drawSurfaceCard (v4Bounds.moduleCanvas, surface1, 10.0f);

        auto hdr = toJuceRect (v4Bounds.canvasHeader);
        g.setColour (borderCol.withAlpha (0.45f));
        g.drawHorizontalLine (hdr.getBottom() + 2,
                              static_cast<float> (v4Bounds.moduleCanvas.x + 10),
                              static_cast<float> (v4Bounds.moduleCanvas.right() - 10));

        if (v4SelectedIndex >= 0 && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
        {
            const auto& item = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)];
            const bool isIns = mibox::isInsertKind (item.entry.kind);
            juce::String badge;
            juce::String title;
            juce::Colour accent = palette.accent;

            if (isIns)
            {
                badge = (item.zone == mibox::InsertZone::pre)
                            ? "PRE"
                            : (item.zone == mibox::InsertZone::mid ? "MID" : "POST");
                title = juce::String (mibox::moduleKindName (item.entry.kind)).toUpperCase()
                        + " " + juce::String (item.entry.instance);
                accent = juce::Colour (0xff38bdf8);
            }
            else
            {
                const auto& spec = j37panel::containerSpecs[static_cast<std::size_t> (item.entry.kind)];
                badge = spec.stageBadge;
                title = xlat (spec.name);
                accent = accentForContainer (spec.accent);
            }

            int tx = hdr.getX() + (v4Bounds.formFactor == mibox::ui::UiFormFactor::phonePortrait ? 80 : 0);
            auto badgeRect = juce::Rectangle<float> (
                static_cast<float> (tx), static_cast<float> (hdr.getY() + 7), 46.0f, 20.0f);
            g.setColour (accent.withAlpha (0.18f));
            g.fillRoundedRectangle (badgeRect, 5.0f);
            g.setColour (accent);
            g.setFont (j37panel::panelFont (9.5f, juce::Font::bold));
            g.drawText (badge, badgeRect.toNearestInt(), juce::Justification::centred, true);

            g.setColour (palette.text);
            g.setFont (j37panel::panelFont (13.0f, juce::Font::bold));
            g.drawText (title, tx + 54, hdr.getY(), 140, hdr.getHeight(),
                        juce::Justification::centredLeft, true);
        }
    }

    // 4. I/O Panel surface + heading
    if (v4Bounds.showIoPanel && ! v4Bounds.ioPanel.empty())
    {
        drawSurfaceCard (v4Bounds.ioPanel, surface1, 10.0f);
        if (! v4Bounds.ioIsCompactRail)
        {
            g.setColour (palette.secondary);
            g.setFont (j37panel::panelFont (9.5f, juce::Font::bold));
            g.drawText (xlat ("LEVELS"),
                        v4Bounds.ioPanel.x + 10, v4Bounds.ioPanel.y + 6,
                        v4Bounds.ioPanel.w - 20, 16,
                        juce::Justification::centredLeft, true);
        }
    }

    // 5. Fixed Master Strip surface
    drawSurfaceCard (v4Bounds.masterStrip, surface1, 10.0f);
}
