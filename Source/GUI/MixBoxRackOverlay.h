// =============================================================================
//  Mix Box V4 Modular Rack & Insert Studio Overlay (P2-P5, P6b, P7, P9).
//
//  Provides live interactive access inside FirstAudioProcessorEditor to:
//    * Unified Rack Strip (10 core containers + live PRE / MID / POST inserts
//      + single permanently pinned '+' and 'ALL' toggle)
//    * Live 6-type Insert Picker (EQ, COMP, DRIVE, FILTER, DELAY, SPACE)
//    * Interactive 5-to-12-band ParametricEq graph wired directly to
//      FirstAudioProcessor::getInsertRackEngine()
//    * Per-insert MIX %, BYPASS, REMOVE, and PRE/MID/POST zone move controls
//    * Full multi-form-factor adaptation via UiFormFactor (desktop & mobile)
// =============================================================================
#pragma once

#include "GUI/FormFactor.h"
#include "GUI/PanelContainers.h"
#include "GUI/ParametricEqComponent.h"
#include "GUI/RackStripComponent.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace mibox::ui
{
    class MixBoxRackOverlay final : public juce::Component
    {
    public:
        struct Callbacks
        {
            std::function<void()> onClose;
        };

        MixBoxRackOverlay (FirstAudioProcessor& processorIn, Callbacks callbacksIn = {})
            : processor (processorIn),
              callbacks (std::move (callbacksIn)),
              rackStrip ({
                  [this] (int idx) { selectEntry (idx); },
                  [this] (int idx) { toggleBypassAt (idx); },
                  [this] { togglePicker(); },
                  [this] { expandedAll = ! expandedAll; resized(); repaint(); },
                  nullptr
              })
        {
            setWantsKeyboardFocus (true);

            addAndMakeVisible (rackStrip);

            closeButton.setButtonText ("CLOSE");
            closeButton.onClick = [this]
            {
                if (callbacks.onClose)
                    callbacks.onClose();
            };
            addAndMakeVisible (closeButton);

            bypassButton.setButtonText ("BYPASS");
            bypassButton.setClickingTogglesState (true);
            bypassButton.onClick = [this] { toggleBypassSelected(); };
            addAndMakeVisible (bypassButton);

            removeButton.setButtonText ("REMOVE");
            removeButton.onClick = [this] { removeSelectedInsert(); };
            addAndMakeVisible (removeButton);

            moveLeftButton.setButtonText ("< MOVE");
            moveLeftButton.onClick = [this] { moveSelectedInsert (-1); };
            addAndMakeVisible (moveLeftButton);

            moveRightButton.setButtonText ("MOVE >");
            moveRightButton.onClick = [this] { moveSelectedInsert (1); };
            addAndMakeVisible (moveRightButton);

            flatEqButton.setButtonText ("FLAT");
            flatEqButton.onClick = [this] { eqView.resetFlat(); };
            addChildComponent (flatEqButton);

            mixSlider.setSliderStyle (juce::Slider::LinearHorizontal);
            mixSlider.setRange (0.0, 100.0, 0.1);
            mixSlider.setValue (100.0, juce::dontSendNotification);
            mixSlider.setTextValueSuffix (" %");
            mixSlider.onValueChange = [this] { applySelectedMix(); };
            addAndMakeVisible (mixSlider);

            eqView.onParamsChanged = [this] (const ParametricEqParams& next)
            {
                applyEqParamsToSelected (next);
            };
            addChildComponent (eqView);

            // Six addable insert picker buttons (shown when pinned '+' is pressed)
            constexpr const char* labels[6] { "EQ", "COMP", "DRIVE", "FILTER", "DELAY", "SPACE" };
            constexpr ModuleKind kinds[6] {
                ModuleKind::insertEq,    ModuleKind::insertComp,  ModuleKind::insertDrive,
                ModuleKind::insertFilter, ModuleKind::insertDelay, ModuleKind::insertSpace
            };
            for (std::size_t i = 0; i < 6; ++i)
            {
                pickerButtons[i].setButtonText (juce::String ("+ ") + labels[i]);
                pickerButtons[i].onClick = [this, k = kinds[i]] { addInsert (k); };
                addChildComponent (pickerButtons[i]);
            }

            syncFromProcessor();
        }

        void syncFromProcessor()
        {
            entries.clear();
            const auto st = processor.getChainState();

            for (const auto& e : st.pre)
                entries.push_back ({ e, InsertZone::pre });

            // Core anchors in Mix Box conceptual order
            for (std::size_t c = 0; c < j37panel::numContainers; ++c)
                entries.push_back ({ { static_cast<ModuleKind> (c), 0, false }, InsertZone::mid });

            for (const auto& e : st.mid)
                entries.push_back ({ e, InsertZone::mid });

            for (const auto& e : st.post)
                entries.push_back ({ e, InsertZone::post });

            std::vector<RackCardModel> cards;
            cards.reserve (entries.size());
            for (const auto& item : entries)
            {
                RackCardModel m {};
                m.kind = item.entry.kind;
                m.instance = item.entry.instance;
                m.zone = item.zone;
                m.bypassed = item.entry.bypass;
                m.isInsert = isInsertKind (item.entry.kind);

                if (m.isInsert)
                {
                    m.badge = (item.zone == InsertZone::pre) ? "PRE"
                              : (item.zone == InsertZone::mid ? "MID" : "POST");
                    m.title = juce::String (moduleKindName (m.kind)).toUpperCase()
                              + " " + juce::String (m.instance);
                    m.accent = juce::Colour (0xff38bdf8);
                    if (auto* node = processor.getInsertRackEngine().lookupNode (m.kind, m.instance))
                        m.mixPercent = node->getMixTarget() * 100.0f;
                }
                else
                {
                    const auto& spec = j37panel::containerSpecs[static_cast<std::size_t> (m.kind)];
                    m.badge = spec.stageBadge;
                    m.title = spec.name;
                    m.accent = juce::Colour (0xff34d399);
                    m.mixPercent = 100.0f;
                }
                cards.push_back (std::move (m));
            }

            selectedIndex = juce::jlimit (
                0, juce::jmax (0, static_cast<int> (entries.size()) - 1), selectedIndex);
            rackStrip.setCards (std::move (cards), selectedIndex);
            updateInspectorForSelection();
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress::escapeKey)
            {
                if (callbacks.onClose)
                    callbacks.onClose();
                return true;
            }
            return false;
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colour (0xe60d1014));
            auto frame = getLocalBounds().reduced (10).toFloat();
            g.setColour (juce::Colour (0xff151920));
            g.fillRoundedRectangle (frame, 10.0f);
            g.setColour (juce::Colour (0xff2b3442));
            g.drawRoundedRectangle (frame, 10.0f, 1.0f);

            g.setColour (juce::Colour (0xffe8eef6));
            g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
            g.drawText ("MiBoX  /  MODULAR RACK (PRE / MID / POST)",
                        24, 18, getWidth() - 120, 26, juce::Justification::centredLeft);

            if (! selectedIsEq())
            {
                auto info = canvasBounds.reduced (16);
                g.setColour (juce::Colour (0xff9aa5b5));
                g.setFont (juce::Font (juce::FontOptions (13.0f)));
                g.drawFittedText (selectedDescription(), info, juce::Justification::centred, 4);
            }
        }

        void resized() override
        {
            const auto ff = resolveFormFactor (getWidth(), getHeight());
            const auto tokens = tokensForFormFactor (ff);
            auto area = getLocalBounds().reduced (20);

            auto header = area.removeFromTop (34);
            closeButton.setBounds (header.removeFromRight (76));
            area.removeFromTop (8);

            if (ff == UiFormFactor::phoneLandscape)
            {
                auto leftRail = area.removeFromLeft (tokens.landscapeChainRailWidth);
                rackStrip.setBounds (leftRail);
                area.removeFromLeft (8);
            }
            else
            {
                const int stripH = expandedAll ? juce::jmin (220, area.getHeight() / 2)
                                               : juce::jmax (74, tokens.rackStripHeight);
                rackStrip.setBounds (area.removeFromTop (stripH));
                area.removeFromTop (8);
            }

            if (pickerVisible)
            {
                auto pickerRow = area.removeFromTop (34);
                const int w = juce::jmax (56, (pickerRow.getWidth() - 20) / 6);
                for (std::size_t i = 0; i < 6; ++i)
                {
                    pickerButtons[i].setVisible (true);
                    pickerButtons[i].setBounds (pickerRow.removeFromLeft (w));
                    pickerRow.removeFromLeft (4);
                }
                area.removeFromTop (8);
            }
            else
            {
                for (auto& b : pickerButtons)
                    b.setVisible (false);
            }

            auto actionRow = area.removeFromTop (32);
            bypassButton.setBounds (actionRow.removeFromLeft (76));
            actionRow.removeFromLeft (6);
            moveLeftButton.setBounds (actionRow.removeFromLeft (74));
            actionRow.removeFromLeft (4);
            moveRightButton.setBounds (actionRow.removeFromLeft (74));
            actionRow.removeFromLeft (6);
            removeButton.setBounds (actionRow.removeFromLeft (76));
            actionRow.removeFromLeft (6);
            flatEqButton.setBounds (actionRow.removeFromLeft (64));
            actionRow.removeFromLeft (10);
            mixSlider.setBounds (actionRow);

            area.removeFromTop (8);
            canvasBounds = area;
            eqView.setBounds (area);
        }

    private:
        struct DisplayItem
        {
            ChainEntry entry;
            InsertZone zone = InsertZone::mid;
        };

        void togglePicker()
        {
            pickerVisible = ! pickerVisible;
            resized();
            repaint();
        }

        void selectEntry (int idx)
        {
            selectedIndex = juce::jlimit (
                0, juce::jmax (0, static_cast<int> (entries.size()) - 1), idx);
            updateInspectorForSelection();
        }

        bool selectedIsInsert() const noexcept
        {
            return selectedIndex >= 0 && selectedIndex < static_cast<int> (entries.size())
                   && isInsertKind (entries[static_cast<std::size_t> (selectedIndex)].entry.kind);
        }

        bool selectedIsEq() const noexcept
        {
            return selectedIsInsert()
                   && entries[static_cast<std::size_t> (selectedIndex)].entry.kind
                          == ModuleKind::insertEq;
        }

        juce::String selectedDescription() const
        {
            if (selectedIndex < 0 || selectedIndex >= static_cast<int> (entries.size()))
                return "Press '+' to add an insert module (EQ, COMP, DRIVE, FILTER, DELAY, SPACE).";

            const auto& item = entries[static_cast<std::size_t> (selectedIndex)];
            if (isInsertKind (item.entry.kind))
                return "Insert slot active in DSP graph. Adjust MIX, BYPASS, or move across PRE / MID / POST.";

            const auto& spec = j37panel::containerSpecs[static_cast<std::size_t> (item.entry.kind)];
            return juce::String (spec.name) + " (Stages " + spec.stageBadge + "): " + spec.hint;
        }

        void updateInspectorForSelection()
        {
            const bool ins = selectedIsInsert();
            const bool isEq = selectedIsEq();
            bypassButton.setEnabled (ins);
            removeButton.setEnabled (ins);
            moveLeftButton.setEnabled (ins);
            moveRightButton.setEnabled (ins);
            mixSlider.setEnabled (ins);
            eqView.setVisible (isEq);
            flatEqButton.setVisible (isEq);

            if (ins)
            {
                const auto& entry = entries[static_cast<std::size_t> (selectedIndex)].entry;
                bypassButton.setToggleState (entry.bypass, juce::dontSendNotification);
                if (auto* node = processor.getInsertRackEngine().lookupNode (entry.kind, entry.instance))
                    mixSlider.setValue (node->getMixTarget() * 100.0, juce::dontSendNotification);
            }
            repaint();
        }

        void addInsert (ModuleKind kind)
        {
            auto st = processor.getChainState();
            int nextInst = 1;
            const auto used = [&] (int inst)
            {
                auto hasIn = [&] (const std::vector<ChainEntry>& v)
                {
                    for (const auto& e : v)
                        if (e.kind == kind && e.instance == inst)
                            return true;
                    return false;
                };
                return hasIn (st.pre) || hasIn (st.mid) || hasIn (st.post);
            };
            while (nextInst <= maxLaunchInsertInstances && used (nextInst))
                ++nextInst;

            if (nextInst > maxLaunchInsertInstances)
                return;

            st.post.push_back ({ kind, nextInst, false });
            pickerVisible = false;
            processor.setChainState (st);
            syncFromProcessor();
            selectEntry (static_cast<int> (entries.size()) - 1);
            resized();
        }

        void toggleBypassAt (int idx)
        {
            if (idx < 0 || idx >= static_cast<int> (entries.size()))
                return;
            const auto target = entries[static_cast<std::size_t> (idx)];
            if (! isInsertKind (target.entry.kind))
                return;

            auto st = processor.getChainState();
            auto flipIn = [&] (std::vector<ChainEntry>& v)
            {
                for (auto& e : v)
                    if (e.kind == target.entry.kind && e.instance == target.entry.instance)
                        e.bypass = ! e.bypass;
            };
            flipIn (st.pre);
            flipIn (st.mid);
            flipIn (st.post);
            processor.setChainState (st);
            syncFromProcessor();
        }

        void toggleBypassSelected() { toggleBypassAt (selectedIndex); }

        void removeSelectedInsert()
        {
            if (! selectedIsInsert())
                return;
            const auto target = entries[static_cast<std::size_t> (selectedIndex)].entry;
            auto st = processor.getChainState();
            auto eraseFrom = [&] (std::vector<ChainEntry>& v)
            {
                v.erase (std::remove_if (v.begin(), v.end(), [&] (const ChainEntry& e) {
                             return e.kind == target.kind && e.instance == target.instance;
                         }),
                         v.end());
            };
            eraseFrom (st.pre);
            eraseFrom (st.mid);
            eraseFrom (st.post);
            processor.setChainState (st);
            syncFromProcessor();
        }

        void moveSelectedInsert (int deltaZone)
        {
            if (! selectedIsInsert())
                return;
            const auto item = entries[static_cast<std::size_t> (selectedIndex)];
            const int curZ = static_cast<int> (item.zone);
            const int nextZ = juce::jlimit (0, 2, curZ + deltaZone);
            if (nextZ == curZ)
                return;

            auto st = processor.getChainState();
            auto eraseFrom = [&] (std::vector<ChainEntry>& v)
            {
                v.erase (std::remove_if (v.begin(), v.end(), [&] (const ChainEntry& e) {
                             return e.kind == item.entry.kind && e.instance == item.entry.instance;
                         }),
                         v.end());
            };
            eraseFrom (st.pre);
            eraseFrom (st.mid);
            eraseFrom (st.post);

            if (nextZ == 0)
                st.pre.push_back (item.entry);
            else if (nextZ == 1)
                st.mid.push_back (item.entry);
            else
                st.post.push_back (item.entry);

            processor.setChainState (st);
            syncFromProcessor();
        }

        void applySelectedMix()
        {
            if (! selectedIsInsert())
                return;
            const auto entry = entries[static_cast<std::size_t> (selectedIndex)].entry;
            if (auto* node = processor.getInsertRackEngine().lookupNode (entry.kind, entry.instance))
                node->setMix (static_cast<float> (mixSlider.getValue() * 0.01));
            syncFromProcessor();
        }

        void applyEqParamsToSelected (const ParametricEqParams& next)
        {
            if (! selectedIsEq())
                return;
            const auto entry = entries[static_cast<std::size_t> (selectedIndex)].entry;
            if (auto* mixNode = processor.getInsertRackEngine().lookupNode (entry.kind, entry.instance))
                if (auto* eqNode = dynamic_cast<ParametricEqNode*> (mixNode->getInner()))
                    eqNode->setParams (next);
        }

        FirstAudioProcessor& processor;
        Callbacks callbacks;
        RackStripComponent rackStrip;
        ParametricEqComponent eqView;

        juce::TextButton closeButton;
        juce::TextButton bypassButton, removeButton, moveLeftButton, moveRightButton, flatEqButton;
        juce::Slider mixSlider;
        std::array<juce::TextButton, 6> pickerButtons;

        std::vector<DisplayItem> entries;
        juce::Rectangle<int> canvasBounds;
        int selectedIndex = 1;
        bool pickerVisible = false;
        bool expandedAll = false;
    };
}
