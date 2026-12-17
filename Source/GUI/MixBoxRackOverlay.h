// =============================================================================
//  Mix Box V4 Modular Rack & Insert Studio (P2-P7, P9, P11).
//
//  Complete multi-form-factor V4 modular interface wired directly to APVTS:
//    * Unified Rack Strip (10 core containers + live PRE / MID / POST inserts
//      + single permanently pinned '+' and 'ALL' expand toggle)
//    * Live 6-type Insert Picker (EQ, COMP, DRIVE, FILTER, DELAY, SPACE)
//    * APVTS-backed per-module MIX % for ALL 10 Core Containers (core_*_mix)
//      and ALL 12 Insert slots (ins_*_mix) with proper host automation gestures
//    * Interactive 5-to-12-band ParametricEq graph wired to ins_eq{1,2}_*
//      PLUS docked touch selected-band controls (FREQ, GAIN, Q, TYPE, + BAND,
//      REMOVE BAND, FLAT) for zero hover/wheel dependency on mobile
//    * Full APVTS parameter sliders for COMP, DRIVE, FILTER, DELAY, SPACE
//    * Undoable add / remove / bypass / zone move / P11 core reorder + RESET ORDER
//    * Responsive UiFormFactor layouts: desktop horizontal Rack Strip,
//      phoneLandscape split left chain rail, and phonePortrait master-detail
//      drill-down (Screen A chain list -> Screen B module sheet with <- BACK)
//    * Theme-synced dark/light palette (WCAG 2.2 AA contrast) & status warning
// =============================================================================
#pragma once

#include "GUI/FormFactor.h"
#include "GUI/PanelContainers.h"
#include "GUI/ParametricEqComponent.h"
#include "GUI/RackStripComponent.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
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
            std::function<void (int coreContainerIndex)> onOpenCoreContainer;
        };

        MixBoxRackOverlay (FirstAudioProcessor& processorIn, Callbacks callbacksIn = {})
            : processor (processorIn),
              callbacks (std::move (callbacksIn)),
              rackStrip ({
                  [this] (int idx) { onCardSelected (idx); },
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

            backButton.setButtonText ("< CHAIN");
            backButton.onClick = [this]
            {
                portraitDetailOpen = false;
                resized();
                repaint();
            };
            addChildComponent (backButton);

            resetOrderButton.setButtonText ("RESET ORDER");
            resetOrderButton.onClick = [this]
            {
                auto next = processor.getChainState();
                next.order.clear();
                processor.applyChainStateWithUndo (next, "Reset Chain Order");
                syncFromProcessor();
            };
            addAndMakeVisible (resetOrderButton);

            bypassButton.setButtonText ("BYPASS");
            bypassButton.setClickingTogglesState (true);
            bypassButton.onClick = [this] { toggleBypassSelected(); };
            addAndMakeVisible (bypassButton);

            removeButton.setButtonText ("REMOVE");
            removeButton.onClick = [this] { removeSelectedInsert(); };
            addAndMakeVisible (removeButton);

            moveLeftButton.setButtonText ("< MOVE");
            moveLeftButton.onClick = [this] { moveSelected (-1); };
            addAndMakeVisible (moveLeftButton);

            moveRightButton.setButtonText ("MOVE >");
            moveRightButton.onClick = [this] { moveSelected (1); };
            addAndMakeVisible (moveRightButton);

            openCoreButton.setButtonText ("OPEN PANEL");
            openCoreButton.onClick = [this]
            {
                if (! selectedIsInsert() && selectedIndex >= 0
                    && selectedIndex < static_cast<int> (entries.size())
                    && callbacks.onOpenCoreContainer)
                {
                    callbacks.onOpenCoreContainer (
                        static_cast<int> (entries[static_cast<std::size_t> (selectedIndex)].entry.kind));
                }
            };
            addChildComponent (openCoreButton);

            mixSlider.setSliderStyle (juce::Slider::LinearHorizontal);
            mixSlider.setRange (0.0, 100.0, 0.1);
            mixSlider.setValue (100.0, juce::dontSendNotification);
            mixSlider.setTextValueSuffix (" %");
            mixSlider.onDragStart = [this] { beginParamGesture (selectedMixParamId()); };
            mixSlider.onValueChange = [this]
            {
                setApvtsParamDenorm (selectedMixParamId(), static_cast<float> (mixSlider.getValue()));
                syncCardMixReadoutOnly();
            };
            mixSlider.onDragEnd = [this] { endParamGesture (selectedMixParamId()); };
            addAndMakeVisible (mixSlider);

            // Parametric EQ view + docked touch selected-band controls (zero wheel/hover dependency)
            eqView.onParamsChanged = [this] (const ParametricEqParams& next)
            {
                pushEqParamsToApvts (next);
                syncEqDockedBandControls();
            };
            addChildComponent (eqView);

            flatEqButton.setButtonText ("FLAT");
            flatEqButton.onClick = [this] { eqView.resetFlat(); };
            addChildComponent (flatEqButton);

            addEqBandButton.setButtonText ("+ BAND");
            addEqBandButton.onClick = [this]
            {
                const int added = eqView.addBandAt (1500.0f, 0.0f);
                if (added >= 0)
                    syncEqDockedBandControls();
            };
            addChildComponent (addEqBandButton);

            removeEqBandButton.setButtonText ("- BAND");
            removeEqBandButton.onClick = [this]
            {
                if (eqView.removeBand (eqView.getSelectedBand()))
                    syncEqDockedBandControls();
            };
            addChildComponent (removeEqBandButton);

            eqBandTypeBox.addItemList ({ "BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH" }, 1);
            eqBandTypeBox.onChange = [this] { applyDockedEqBandControls(); };
            addChildComponent (eqBandTypeBox);

            setupCompactSlider (eqBandFreqSlider, 20.0, 20000.0, 1.0, " Hz");
            eqBandFreqSlider.setSkewFactorFromMidPoint (1000.0);
            eqBandFreqSlider.onValueChange = [this] { applyDockedEqBandControls(); };
            addChildComponent (eqBandFreqSlider);

            setupCompactSlider (eqBandGainSlider, -18.0, 18.0, 0.1, " dB");
            eqBandGainSlider.onValueChange = [this] { applyDockedEqBandControls(); };
            addChildComponent (eqBandGainSlider);

            setupCompactSlider (eqBandQSlider, 0.1, 18.0, 0.01, " Q");
            eqBandQSlider.setSkewFactorFromMidPoint (1.5);
            eqBandQSlider.onValueChange = [this] { applyDockedEqBandControls(); };
            addChildComponent (eqBandQSlider);

            setupCompactSlider (eqOutGainSlider, -12.0, 12.0, 0.1, " dB");
            eqOutGainSlider.onValueChange = [this] { applyDockedEqBandControls(); };
            addChildComponent (eqOutGainSlider);

            // Generic 6-control APVTS inspector strip for COMP / DRIVE / FILTER / DELAY / SPACE
            for (std::size_t i = 0; i < insertParamSliders.size(); ++i)
            {
                insertParamLabels[i].setJustificationType (juce::Justification::centredLeft);
                insertParamLabels[i].setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
                addChildComponent (insertParamLabels[i]);

                insertParamSliders[i].setSliderStyle (juce::Slider::LinearHorizontal);
                insertParamSliders[i].setTextBoxStyle (juce::Slider::TextBoxRight, false, 68, 22);
                insertParamSliders[i].onDragStart = [this, i]
                {
                    if (i < activeInsertParamIds.size())
                        beginParamGesture (activeInsertParamIds[i]);
                };
                insertParamSliders[i].onValueChange = [this, i]
                {
                    if (i < activeInsertParamIds.size())
                        setApvtsParamDenorm (activeInsertParamIds[i],
                                             static_cast<float> (insertParamSliders[i].getValue()));
                };
                insertParamSliders[i].onDragEnd = [this, i]
                {
                    if (i < activeInsertParamIds.size())
                        endParamGesture (activeInsertParamIds[i]);
                };
                addChildComponent (insertParamSliders[i]);
            }

            // Six addable insert picker buttons (shown when pinned '+' is pressed)
            constexpr const char* labels[6] { "EQ", "COMP", "DRIVE", "FILTER", "DELAY", "SPACE" };
            constexpr ModuleKind kinds[6] {
                ModuleKind::insertEq,     ModuleKind::insertComp,  ModuleKind::insertDrive,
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

        void setDarkTheme (bool isDarkIn) noexcept
        {
            darkMode = isDarkIn;
            repaint();
        }

        void syncFromProcessor()
        {
            entries.clear();
            const auto st = processor.getChainState();

            for (const auto& e : st.pre)
                entries.push_back ({ e, InsertZone::pre });

            // Core blocks in P11 custom order if present & valid, else default 0..9 order
            if (isValidCoreOrder (st.order))
            {
                for (const auto& e : st.order)
                    if (isCoreKind (e.kind))
                        entries.push_back ({ e, InsertZone::mid });
            }
            else
            {
                for (std::size_t c = 0; c < j37panel::numContainers; ++c)
                    entries.push_back ({ { static_cast<ModuleKind> (c), 0, false }, InsertZone::mid });
            }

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
                    m.mixPercent = readApvtsParamDenorm (mixParamIdFor (m.kind, m.instance), 100.0f);
                }
                else
                {
                    const auto& spec = j37panel::containerSpecs[static_cast<std::size_t> (m.kind)];
                    m.badge = spec.stageBadge;
                    m.title = spec.name;
                    m.accent = accentColourFor (spec.accent);
                    m.mixPercent = readApvtsParamDenorm (mixParamIdFor (m.kind, 0), 100.0f);
                }
                cards.push_back (std::move (m));
            }

            selectedIndex = juce::jlimit (
                0, juce::jmax (0, static_cast<int> (entries.size()) - 1), selectedIndex);
            rackStrip.setCards (std::move (cards), selectedIndex);
            resetOrderButton.setEnabled (processor.isCustomCoreOrder());
            updateInspectorForSelection();
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress::escapeKey)
            {
                if (portraitDetailOpen)
                {
                    portraitDetailOpen = false;
                    resized();
                    repaint();
                    return true;
                }
                if (callbacks.onClose)
                    callbacks.onClose();
                return true;
            }
            return false;
        }

        void paint (juce::Graphics& g) override
        {
            const auto bgScrim = darkMode ? juce::Colour (0xeb0d1014) : juce::Colour (0xebdce1e8);
            const auto surface = darkMode ? juce::Colour (0xff151920) : juce::Colour (0xfff4f6f9);
            const auto border = darkMode ? juce::Colour (0xff2b3442) : juce::Colour (0xffaeb8c6);
            const auto textPrimary = darkMode ? juce::Colour (0xffe8eef6) : juce::Colour (0xff151b24);
            const auto textMuted = darkMode ? juce::Colour (0xff9aa5b5) : juce::Colour (0xff475569);

            g.fillAll (bgScrim);
            auto frame = getLocalBounds().reduced (8).toFloat();
            g.setColour (surface);
            g.fillRoundedRectangle (frame, 10.0f);
            g.setColour (border);
            g.drawRoundedRectangle (frame, 10.0f, 1.0f);

            const auto ff = resolveFormFactor (getWidth(), getHeight());
            const int titleX = (ff == UiFormFactor::phonePortrait && portraitDetailOpen) ? 104 : 22;
            const auto titleText = processor.isCustomCoreOrder()
                ? "MiBoX  /  MODULAR RACK (FREE ORDER)"
                : "MiBoX  /  MODULAR RACK (PRE / MID / POST)";

            g.setColour (textPrimary);
            g.setFont (juce::Font (juce::FontOptions (ff == UiFormFactor::phonePortrait ? 13.5f : 15.0f,
                                                      juce::Font::bold)));
            g.drawText (titleText, titleX, 16, juce::jmax (100, getWidth() - titleX - 196), 26,
                        juce::Justification::centredLeft, true);

            const auto warning = processor.getChainCompatibilityWarning();
            if (warning.isNotEmpty())
            {
                g.setColour (juce::Colour (0xfff59e0b));
                g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
                g.drawText (warning, 22, getHeight() - 28, getWidth() - 44, 18,
                            juce::Justification::centredLeft, true);
            }

            if (ff == UiFormFactor::phonePortrait && ! portraitDetailOpen)
                return;

            if (! selectedIsEq() && activeInsertParamIds.empty())
            {
                auto info = canvasBounds.reduced (16);
                g.setColour (textMuted);
                g.setFont (juce::Font (juce::FontOptions (13.0f)));
                g.drawFittedText (selectedDescription(), info, juce::Justification::centred, 5);
            }
        }

        void resized() override
        {
            const auto ff = resolveFormFactor (getWidth(), getHeight());
            const auto tokens = tokensForFormFactor (ff);
            const int pad = (ff == UiFormFactor::phonePortrait) ? 12 : 18;
            auto area = getLocalBounds().reduced (pad);

            auto header = area.removeFromTop (ff == UiFormFactor::phonePortrait ? 40 : 32);
            closeButton.setBounds (header.removeFromRight (74));
            header.removeFromRight (6);
            resetOrderButton.setBounds (header.removeFromRight (102));

            if (ff == UiFormFactor::phonePortrait && portraitDetailOpen)
            {
                backButton.setVisible (true);
                backButton.setBounds (header.removeFromLeft (78));
            }
            else
            {
                backButton.setVisible (false);
            }
            area.removeFromTop (8);

            // Phone Portrait Master-Detail Drill-Down (§7.4):
            // Screen A = vertical chain overview; Screen B = selected module editor sheet.
            const bool portraitOverviewOnly = (ff == UiFormFactor::phonePortrait && ! portraitDetailOpen);
            if (portraitOverviewOnly)
            {
                if (pickerVisible)
                {
                    auto pickerBox = area.removeFromBottom (88);
                    const int colW = juce::jmax (70, (pickerBox.getWidth() - 8) / 3);
                    for (std::size_t i = 0; i < 6; ++i)
                    {
                        const int row = static_cast<int> (i / 3);
                        const int col = static_cast<int> (i % 3);
                        pickerButtons[i].setVisible (true);
                        pickerButtons[i].setBounds (pickerBox.getX() + col * (colW + 4),
                                                    pickerBox.getY() + row * 44, colW, 40);
                    }
                    area.removeFromBottom (8);
                }
                else
                {
                    for (auto& b : pickerButtons)
                        b.setVisible (false);
                }

                rackStrip.setVisible (true);
                rackStrip.setBounds (area);
                setInspectorChildrenVisible (false);
                return;
            }

            if (ff == UiFormFactor::phonePortrait)
            {
                rackStrip.setVisible (false);
            }
            else if (ff == UiFormFactor::phoneLandscape)
            {
                rackStrip.setVisible (true);
                auto leftRail = area.removeFromLeft (tokens.landscapeChainRailWidth);
                rackStrip.setBounds (leftRail);
                area.removeFromLeft (8);
            }
            else
            {
                rackStrip.setVisible (true);
                const int stripH = expandedAll ? juce::jmin (220, area.getHeight() / 2)
                                               : juce::jmax (74, tokens.rackStripHeight);
                rackStrip.setBounds (area.removeFromTop (stripH));
                area.removeFromTop (8);
            }

            if (pickerVisible)
            {
                auto pickerRow = area.removeFromTop (36);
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

            const int actionH = (ff == UiFormFactor::phonePortrait) ? 40 : 32;
            auto actionRow = area.removeFromTop (actionH);
            bypassButton.setVisible (true);
            moveLeftButton.setVisible (true);
            moveRightButton.setVisible (true);
            removeButton.setVisible (true);
            mixSlider.setVisible (true);

            bypassButton.setBounds (actionRow.removeFromLeft (72));
            actionRow.removeFromLeft (4);
            moveLeftButton.setBounds (actionRow.removeFromLeft (68));
            actionRow.removeFromLeft (4);
            moveRightButton.setBounds (actionRow.removeFromLeft (68));
            actionRow.removeFromLeft (4);
            if (selectedIsInsert())
            {
                removeButton.setBounds (actionRow.removeFromLeft (72));
                openCoreButton.setVisible (false);
            }
            else
            {
                removeButton.setVisible (false);
                openCoreButton.setVisible (callbacks.onOpenCoreContainer != nullptr);
                if (openCoreButton.isVisible())
                    openCoreButton.setBounds (actionRow.removeFromLeft (92));
            }
            actionRow.removeFromLeft (8);
            mixSlider.setBounds (actionRow);

            area.removeFromTop (8);
            canvasBounds = area;

            if (selectedIsEq())
            {
                // Docked touch selected-band controls below the EQ graph (§7.4 & §5.2.1)
                auto dockArea = area.removeFromBottom (ff == UiFormFactor::phonePortrait ? 88 : 40);
                area.removeFromBottom (6);
                eqView.setBounds (area);

                if (ff == UiFormFactor::phonePortrait)
                {
                    auto topDock = dockArea.removeFromTop (40);
                    dockArea.removeFromTop (4);
                    eqBandTypeBox.setBounds (topDock.removeFromLeft (96));
                    topDock.removeFromLeft (4);
                    addEqBandButton.setBounds (topDock.removeFromLeft (68));
                    topDock.removeFromLeft (4);
                    removeEqBandButton.setBounds (topDock.removeFromLeft (68));
                    topDock.removeFromLeft (4);
                    flatEqButton.setBounds (topDock.removeFromLeft (56));

                    const int sw = juce::jmax (70, dockArea.getWidth() / 4);
                    eqBandFreqSlider.setBounds (dockArea.removeFromLeft (sw));
                    eqBandGainSlider.setBounds (dockArea.removeFromLeft (sw));
                    eqBandQSlider.setBounds (dockArea.removeFromLeft (sw));
                    eqOutGainSlider.setBounds (dockArea);
                }
                else
                {
                    eqBandTypeBox.setBounds (dockArea.removeFromLeft (96));
                    dockArea.removeFromLeft (4);
                    addEqBandButton.setBounds (dockArea.removeFromLeft (64));
                    dockArea.removeFromLeft (4);
                    removeEqBandButton.setBounds (dockArea.removeFromLeft (64));
                    dockArea.removeFromLeft (4);
                    flatEqButton.setBounds (dockArea.removeFromLeft (52));
                    dockArea.removeFromLeft (6);

                    const int sw = juce::jmax (70, dockArea.getWidth() / 4);
                    eqBandFreqSlider.setBounds (dockArea.removeFromLeft (sw));
                    eqBandGainSlider.setBounds (dockArea.removeFromLeft (sw));
                    eqBandQSlider.setBounds (dockArea.removeFromLeft (sw));
                    eqOutGainSlider.setBounds (dockArea);
                }
            }
            else if (! activeInsertParamIds.empty())
            {
                auto grid = area.reduced (8);
                const int rowH = (ff == UiFormFactor::phonePortrait) ? 44 : 36;
                for (std::size_t i = 0; i < activeInsertParamIds.size() && i < insertParamSliders.size(); ++i)
                {
                    auto row = grid.removeFromTop (rowH);
                    insertParamLabels[i].setBounds (row.removeFromLeft (112));
                    insertParamSliders[i].setBounds (row);
                    grid.removeFromTop (6);
                }
            }
        }

    private:
        struct DisplayItem
        {
            ChainEntry entry;
            InsertZone zone = InsertZone::mid;
        };

        static void setupCompactSlider (juce::Slider& s, double minV, double maxV,
                                        double step, const char* suffix)
        {
            s.setSliderStyle (juce::Slider::LinearHorizontal);
            s.setRange (minV, maxV, step);
            s.setTextValueSuffix (suffix);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
        }

        static juce::Colour accentColourFor (j37panel::ContainerAccent a) noexcept
        {
            switch (a)
            {
                case j37panel::ContainerAccent::amber:       return juce::Colour (0xfff59e0b);
                case j37panel::ContainerAccent::brass:       return juce::Colour (0xffd4a34a);
                case j37panel::ContainerAccent::orange:      return juce::Colour (0xfff97316);
                case j37panel::ContainerAccent::teal:        return juce::Colour (0xff14b8a6);
                case j37panel::ContainerAccent::blue:        return juce::Colour (0xff38bdf8);
                case j37panel::ContainerAccent::rose:        return juce::Colour (0xfff43f5e);
                case j37panel::ContainerAccent::olive:       return juce::Colour (0xff84cc16);
                case j37panel::ContainerAccent::burntOrange: return juce::Colour (0xffea580c);
                case j37panel::ContainerAccent::violet:      return juce::Colour (0xffa855f7);
                case j37panel::ContainerAccent::neutral:     return juce::Colour (0xff94a3b8);
            }
            return juce::Colour (0xff34d399);
        }

        static juce::String mixParamIdFor (ModuleKind kind, int instance)
        {
            switch (kind)
            {
                case ModuleKind::input:        return "core_input_mix";
                case ModuleKind::tape:         return "core_tape_mix";
                case ModuleKind::saturation:   return "core_saturation_mix";
                case ModuleKind::delay:        return "core_delay_mix";
                case ModuleKind::space:        return "core_space_mix";
                case ModuleKind::vinyl:        return "core_vinyl_mix";
                case ModuleKind::dynamics:     return "core_dynamics_mix";
                case ModuleKind::rack:         return "core_rack_mix";
                case ModuleKind::autotune:     return "core_autotune_mix";
                case ModuleKind::output:       return "core_output_mix";
                case ModuleKind::insertEq:     return "ins_eq" + juce::String (instance) + "_mix";
                case ModuleKind::insertComp:   return "ins_comp" + juce::String (instance) + "_mix";
                case ModuleKind::insertDrive:  return "ins_drive" + juce::String (instance) + "_mix";
                case ModuleKind::insertFilter: return "ins_filter" + juce::String (instance) + "_mix";
                case ModuleKind::insertDelay:  return "ins_delay" + juce::String (instance) + "_mix";
                case ModuleKind::insertSpace:  return "ins_space" + juce::String (instance) + "_mix";
            }
            return {};
        }

        juce::String selectedMixParamId() const
        {
            if (selectedIndex < 0 || selectedIndex >= static_cast<int> (entries.size()))
                return {};
            const auto& e = entries[static_cast<std::size_t> (selectedIndex)].entry;
            return mixParamIdFor (e.kind, e.instance);
        }

        float readApvtsParamDenorm (const juce::String& id, float fallback) const noexcept
        {
            if (id.isEmpty())
                return fallback;
            if (auto* raw = processor.parameters.getRawParameterValue (id))
                return raw->load (std::memory_order_relaxed);
            return fallback;
        }

        void beginParamGesture (const juce::String& id)
        {
            if (auto* p = processor.parameters.getParameter (id))
                p->beginChangeGesture();
        }

        void endParamGesture (const juce::String& id)
        {
            if (auto* p = processor.parameters.getParameter (id))
                p->endChangeGesture();
        }

        void setApvtsParamDenorm (const juce::String& id, float value)
        {
            if (id.isEmpty())
                return;
            if (auto* p = processor.parameters.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (value));
        }

        void setInspectorChildrenVisible (bool vis)
        {
            bypassButton.setVisible (vis);
            removeButton.setVisible (vis);
            moveLeftButton.setVisible (vis);
            moveRightButton.setVisible (vis);
            openCoreButton.setVisible (vis);
            mixSlider.setVisible (vis);
            eqView.setVisible (vis);
            flatEqButton.setVisible (vis);
            addEqBandButton.setVisible (vis);
            removeEqBandButton.setVisible (vis);
            eqBandTypeBox.setVisible (vis);
            eqBandFreqSlider.setVisible (vis);
            eqBandGainSlider.setVisible (vis);
            eqBandQSlider.setVisible (vis);
            eqOutGainSlider.setVisible (vis);
            for (std::size_t i = 0; i < insertParamSliders.size(); ++i)
            {
                insertParamLabels[i].setVisible (vis);
                insertParamSliders[i].setVisible (vis);
            }
        }

        void onCardSelected (int idx)
        {
            selectEntry (idx);
            if (resolveFormFactor (getWidth(), getHeight()) == UiFormFactor::phonePortrait)
            {
                portraitDetailOpen = true;
                resized();
            }
        }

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
            resized();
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
            const auto& spec = j37panel::containerSpecs[static_cast<std::size_t> (item.entry.kind)];
            return juce::String (spec.name) + " (Stages " + spec.stageBadge + "): " + spec.hint
                   + "\nUse MIX % for outer dry/wet or < MOVE / MOVE > for P11 free-chain order.";
        }

        void syncCardMixReadoutOnly()
        {
            if (selectedIndex < 0 || selectedIndex >= static_cast<int> (entries.size()))
                return;
            // Refresh card labels without resetting slider focus
            const auto st = processor.getChainState();
            juce::ignoreUnused (st);
            repaint();
        }

        void loadEqParamsFromApvts (int instance)
        {
            ParametricEqParams p = ParametricEqParams::makeDefault();
            const auto prefix = "ins_eq" + juce::String (instance) + "_";
            p.outGainDb = readApvtsParamDenorm (prefix + "out_gain", 0.0f);
            int highestNonNeutral = static_cast<int> (minEqBands);
            for (std::size_t b = 0; b < maxEqBands; ++b)
            {
                const auto bp = prefix + "b" + juce::String (static_cast<int> (b + 1)) + "_";
                p.bands[b].freqHz = readApvtsParamDenorm (bp + "freq", 1000.0f);
                p.bands[b].gainDb = readApvtsParamDenorm (bp + "gain", 0.0f);
                p.bands[b].q = readApvtsParamDenorm (bp + "q", 0.707f);
                p.bands[b].type = static_cast<EqBandType> (
                    juce::jlimit (0, 5, static_cast<int> (std::lround (readApvtsParamDenorm (bp + "type", 0.0f)))));
                if (b >= minEqBands
                    && (std::abs (p.bands[b].gainDb) > 0.05f || p.bands[b].type != EqBandType::bell))
                {
                    highestNonNeutral = static_cast<int> (b + 1);
                }
            }
            p.activeBands = highestNonNeutral;
            eqView.setParams (p);
            syncEqDockedBandControls();
        }

        void pushEqParamsToApvts (const ParametricEqParams& next)
        {
            if (! selectedIsEq())
                return;
            const int instance = entries[static_cast<std::size_t> (selectedIndex)].entry.instance;
            const auto prefix = "ins_eq" + juce::String (instance) + "_";
            setApvtsParamDenorm (prefix + "out_gain", next.outGainDb);
            for (std::size_t b = 0; b < maxEqBands; ++b)
            {
                const auto bp = prefix + "b" + juce::String (static_cast<int> (b + 1)) + "_";
                const bool active = static_cast<int> (b) < next.activeBands;
                setApvtsParamDenorm (bp + "freq", next.bands[b].freqHz);
                setApvtsParamDenorm (bp + "gain", active ? next.bands[b].gainDb : 0.0f);
                setApvtsParamDenorm (bp + "q", next.bands[b].q);
                setApvtsParamDenorm (bp + "type", active ? static_cast<float> (next.bands[b].type) : 0.0f);
            }
        }

        void syncEqDockedBandControls()
        {
            const auto& p = eqView.getParams();
            const int idx = juce::jlimit (0, juce::jmax (0, p.activeBands - 1), eqView.getSelectedBand());
            const auto& b = p.bands[static_cast<std::size_t> (idx)];
            updatingDockedEq = true;
            eqBandTypeBox.setSelectedId (static_cast<int> (b.type) + 1, juce::dontSendNotification);
            eqBandFreqSlider.setValue (b.freqHz, juce::dontSendNotification);
            eqBandGainSlider.setValue (b.gainDb, juce::dontSendNotification);
            eqBandQSlider.setValue (b.q, juce::dontSendNotification);
            eqOutGainSlider.setValue (p.outGainDb, juce::dontSendNotification);
            removeEqBandButton.setEnabled (idx >= static_cast<int> (minEqBands));
            addEqBandButton.setEnabled (p.activeBands < static_cast<int> (maxEqBands));
            updatingDockedEq = false;
        }

        void applyDockedEqBandControls()
        {
            if (updatingDockedEq || ! selectedIsEq())
                return;
            auto p = eqView.getParams();
            const int idx = juce::jlimit (0, juce::jmax (0, p.activeBands - 1), eqView.getSelectedBand());
            auto& b = p.bands[static_cast<std::size_t> (idx)];
            b.type = static_cast<EqBandType> (juce::jlimit (0, 5, eqBandTypeBox.getSelectedId() - 1));
            b.freqHz = static_cast<float> (eqBandFreqSlider.getValue());
            b.gainDb = static_cast<float> (eqBandGainSlider.getValue());
            b.q = static_cast<float> (eqBandQSlider.getValue());
            p.outGainDb = static_cast<float> (eqOutGainSlider.getValue());
            eqView.setParams (p);
            pushEqParamsToApvts (p);
        }

        void configureInsertSliders (ModuleKind kind, int instance)
        {
            activeInsertParamIds.clear();
            struct FieldSpec { const char* label; juce::String id; double minV; double maxV; double step; const char* suffix; };
            std::vector<FieldSpec> fields;
            const auto inst = juce::String (instance);

            if (kind == ModuleKind::insertComp)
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
            else if (kind == ModuleKind::insertDrive)
            {
                const auto p = "ins_drive" + inst + "_";
                fields = {
                    { "DRIVE", p + "drive", 0.0, 1.0, 0.001, "" },
                    { "TONE",  p + "tone",  0.0, 1.0, 0.001, "" }
                };
            }
            else if (kind == ModuleKind::insertFilter)
            {
                const auto p = "ins_filter" + inst + "_";
                fields = {
                    { "CUTOFF",    p + "cutoff",    20.0, 20000.0, 1.0,  " Hz" },
                    { "RESONANCE", p + "resonance", 0.5,  10.0,    0.01, " Q" },
                    { "MODE",      p + "mode",      0.0,  2.0,     1.0,  "" }
                };
            }
            else if (kind == ModuleKind::insertDelay)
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
            else if (kind == ModuleKind::insertSpace)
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

            for (std::size_t i = 0; i < insertParamSliders.size(); ++i)
            {
                if (i < fields.size())
                {
                    const auto& f = fields[i];
                    activeInsertParamIds.push_back (f.id);
                    insertParamLabels[i].setText (f.label, juce::dontSendNotification);
                    insertParamLabels[i].setVisible (true);
                    insertParamSliders[i].setRange (f.minV, f.maxV, f.step);
                    insertParamSliders[i].setTextValueSuffix (f.suffix);
                    insertParamSliders[i].setValue (
                        readApvtsParamDenorm (f.id, static_cast<float> (f.minV)),
                        juce::dontSendNotification);
                    insertParamSliders[i].setVisible (true);
                }
                else
                {
                    insertParamLabels[i].setVisible (false);
                    insertParamSliders[i].setVisible (false);
                }
            }
        }

        void updateInspectorForSelection()
        {
            const bool ins = selectedIsInsert();
            const bool isEq = selectedIsEq();

            bypassButton.setEnabled (ins);
            removeButton.setEnabled (ins);
            moveLeftButton.setEnabled (true);
            moveRightButton.setEnabled (true);
            mixSlider.setEnabled (true);

            eqView.setVisible (isEq);
            flatEqButton.setVisible (isEq);
            addEqBandButton.setVisible (isEq);
            removeEqBandButton.setVisible (isEq);
            eqBandTypeBox.setVisible (isEq);
            eqBandFreqSlider.setVisible (isEq);
            eqBandGainSlider.setVisible (isEq);
            eqBandQSlider.setVisible (isEq);
            eqOutGainSlider.setVisible (isEq);

            mixSlider.setValue (readApvtsParamDenorm (selectedMixParamId(), 100.0f),
                                juce::dontSendNotification);

            if (ins)
            {
                const auto& entry = entries[static_cast<std::size_t> (selectedIndex)].entry;
                bypassButton.setToggleState (entry.bypass, juce::dontSendNotification);
                if (isEq)
                {
                    activeInsertParamIds.clear();
                    for (std::size_t i = 0; i < insertParamSliders.size(); ++i)
                    {
                        insertParamLabels[i].setVisible (false);
                        insertParamSliders[i].setVisible (false);
                    }
                    loadEqParamsFromApvts (entry.instance);
                }
                else
                {
                    configureInsertSliders (entry.kind, entry.instance);
                }
            }
            else
            {
                activeInsertParamIds.clear();
                for (std::size_t i = 0; i < insertParamSliders.size(); ++i)
                {
                    insertParamLabels[i].setVisible (false);
                    insertParamSliders[i].setVisible (false);
                }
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
            processor.applyChainStateWithUndo (st, "Add " + juce::String (moduleKindName (kind)));
            syncFromProcessor();
            selectEntry (static_cast<int> (entries.size()) - 1);
            if (resolveFormFactor (getWidth(), getHeight()) == UiFormFactor::phonePortrait)
                portraitDetailOpen = true;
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
            processor.applyChainStateWithUndo (st, "Bypass Insert");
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
            processor.applyChainStateWithUndo (st, "Remove Insert");
            syncFromProcessor();
        }

        void moveSelected (int delta)
        {
            if (selectedIndex < 0 || selectedIndex >= static_cast<int> (entries.size()))
                return;

            const auto item = entries[static_cast<std::size_t> (selectedIndex)];
            auto st = processor.getChainState();

            if (isInsertKind (item.entry.kind))
            {
                const int curZ = static_cast<int> (item.zone);
                const int nextZ = juce::jlimit (0, 2, curZ + delta);
                if (nextZ == curZ)
                    return;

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

                if (nextZ == 0) st.pre.push_back (item.entry);
                else if (nextZ == 1) st.mid.push_back (item.entry);
                else st.post.push_back (item.entry);

                processor.applyChainStateWithUndo (st, "Move Insert Zone");
                syncFromProcessor();
            }
            else
            {
                // P11 Free-Chain Core Reorder (atomic core blocks, protection always fixed last)
                if (! isValidCoreOrder (st.order))
                {
                    st.order.clear();
                    for (std::size_t c = 0; c < coreKindCount; ++c)
                        st.order.push_back ({ static_cast<ModuleKind> (c), 0, false });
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
                processor.applyChainStateWithUndo (st, "Reorder Core Block");
                selectedIndex += (nextPos - pos);
                syncFromProcessor();
            }
        }

        FirstAudioProcessor& processor;
        Callbacks callbacks;
        RackStripComponent rackStrip;
        ParametricEqComponent eqView;

        juce::TextButton closeButton, backButton, resetOrderButton;
        juce::TextButton bypassButton, removeButton, moveLeftButton, moveRightButton, openCoreButton;
        juce::TextButton flatEqButton, addEqBandButton, removeEqBandButton;
        juce::ComboBox eqBandTypeBox;
        juce::Slider eqBandFreqSlider, eqBandGainSlider, eqBandQSlider, eqOutGainSlider;
        juce::Slider mixSlider;

        std::array<juce::Label, 6> insertParamLabels;
        std::array<juce::Slider, 6> insertParamSliders;
        std::vector<juce::String> activeInsertParamIds;

        std::array<juce::TextButton, 6> pickerButtons;

        std::vector<DisplayItem> entries;
        juce::Rectangle<int> canvasBounds;
        int selectedIndex = 1;
        bool pickerVisible = false;
        bool expandedAll = false;
        bool portraitDetailOpen = false;
        bool updatingDockedEq = false;
        bool darkMode = true;
    };
}
