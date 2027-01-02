// =============================================================================
//  Studio Mini-Preset Floating Popover (ModuleMiniPresetPopover).
//
//  Visual sibling of DiceModePopover.h & PresetBrowserComponent.h:
//  - Upward pointer notch anchored under the module header PRESETS pill
//  - Header: glowing module accent dot, module name + preset count, < / > steppers, close X
//  - Clickable group filter chips when the module has >= 2 distinct groups
//  - Scrollable preset cards: active 3px left accent pill bar, bold name,
//    right-aligned tag badge + checkmark, muted sonic subtitle preview
//  - Single-click live auditioning while keeping the popover open
//  - Footer: RESET TO DEFAULT pill + concise hint
//  - Keyboard: Up/Down step & audition, Enter/Esc close, Ctrl+Z/Ctrl+Shift+Z bubble up
// =============================================================================
#pragma once

#include "GUI/ModuleMiniPresets.h"
#include "GUI/PanelPaint.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace mibox::ui
{
    class ModuleMiniPresetPopover final : public juce::Component
    {
    public:
        static constexpr int preferredWidth = 324;
        static constexpr int notchHeight = 6;
        static constexpr int headerHeight = 36;
        static constexpr int chipsHeight = 30;
        static constexpr int rowHeight = 48;
        static constexpr int maxVisibleRows = 6;
        static constexpr int footerHeight = 34;

        std::function<void (int)> onSelectPreset;
        std::function<void()> onResetModule;
        std::function<void()> onRequestClose;

        ModuleMiniPresetPopover()
        {
            setWantsKeyboardFocus (true);
            setInterceptsMouseClicks (true, true);
            setTitle ("Module mini-presets");

            listContent = std::make_unique<ListContent> (*this);
            viewport.setViewedComponent (listContent.get(), false);
            viewport.setScrollBarsShown (true, false);
            viewport.setScrollBarThickness (8);
            viewport.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::nonHover);
            addAndMakeVisible (viewport);
        }

        void setPalette (juce::Colour surfaceIn,
                         juce::Colour borderIn,
                         juce::Colour textIn,
                         juce::Colour mutedIn,
                         juce::Colour accentIn,
                         bool darkIn)
        {
            surface = surfaceIn;
            border = borderIn;
            text = textIn;
            muted = mutedIn;
            accent = accentIn;
            dark = darkIn;
            viewport.getVerticalScrollBar().setColour (
                juce::ScrollBar::thumbColourId,
                accent.withAlpha (dark ? 0.50f : 0.45f));
            viewport.getVerticalScrollBar().setColour (
                juce::ScrollBar::trackColourId,
                juce::Colours::transparentBlack);
            if (listContent != nullptr)
                listContent->repaint();
            repaint();
        }

        void setModuleAccent (juce::Colour modAccent)
        {
            moduleAccent = modAccent;
            repaint();
            if (listContent != nullptr)
                listContent->repaint();
        }

        void setLabels (const juce::String& resetLabelIn,
                        const juce::String& hintLabelIn,
                        const juce::String& allLabelIn)
        {
            resetLabel = resetLabelIn;
            hintLabel = hintLabelIn;
            allLabel = allLabelIn;
            repaint();
        }

        void setContent (const juce::String& moduleTitleIn,
                         const std::vector<ModuleMiniPreset>& presetsIn,
                         int activeIdxIn)
        {
            moduleTitle = moduleTitleIn.toUpperCase();
            presets = presetsIn;
            activeIndex = activeIdxIn;
            selectedGroup = allLabel;
            hoveredHeaderBtn = -1;
            hoveredReset = false;
            hoveredChip = -1;
            if (listContent != nullptr)
                listContent->hoveredRow = -1;

            groups.clear();
            groups.add (allLabel);
            for (const auto& p : presets)
            {
                if (p.group != nullptr)
                {
                    const juce::String g (p.group);
                    if (g.isNotEmpty())
                        groups.addIfNotAlreadyThere (g);
                }
            }
            showChips = (groups.size() >= 3); // ALL + at least 2 distinct groups

            rebuildFilteredRows();
            updatePreferredHeight();
            layoutChildren();
            if (listContent != nullptr)
                listContent->repaint();
            repaint();
        }

        void setActiveIndex (int activeIdxIn)
        {
            activeIndex = activeIdxIn;
            scrollToActiveRow();
            if (listContent != nullptr)
                listContent->repaint();
            repaint();
        }

        int getActiveIndex() const noexcept { return activeIndex; }
        int getPresetCount() const noexcept { return static_cast<int> (presets.size()); }

        int computePreferredHeight() const noexcept
        {
            const int visibleCount = juce::jlimit (1, maxVisibleRows,
                                                   static_cast<int> (filteredIndices.size()));
            const int listH = visibleCount * rowHeight + 8;
            return notchHeight + headerHeight + (showChips ? chipsHeight : 0) + listH + footerHeight + 6;
        }

        void setAnchorX (float localX)
        {
            const float clamped = juce::jlimit (20.0f, static_cast<float> (juce::jmax (40, getWidth() - 20)), localX);
            if (std::abs (anchorX - clamped) > 0.5f)
            {
                anchorX = clamped;
                repaint();
            }
        }

        void resized() override
        {
            layoutChildren();
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            // Never swallow Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y so global Undo/Redo always works.
            if (key.getModifiers().isCommandDown())
                return false;

            if (key == juce::KeyPress::escapeKey || key == juce::KeyPress::returnKey)
            {
                if (onRequestClose)
                    onRequestClose();
                return true;
            }
            if (key == juce::KeyPress::downKey || key == juce::KeyPress::upKey)
            {
                stepPreset (key == juce::KeyPress::downKey ? 1 : -1);
                return true;
            }
            return false;
        }

        void paint (juce::Graphics& g) override
        {
            const auto card = juce::Rectangle<float> (
                0.5f,
                static_cast<float> (notchHeight) + 0.5f,
                static_cast<float> (getWidth()) - 1.0f,
                static_cast<float> (getHeight() - notchHeight) - 1.0f);

            const auto acc = moduleAccent.getAlpha() > 0 ? moduleAccent : accent;
            const auto accInk = j37panel::readableAccentInk (acc, dark);

            // Soft layered drop shadow
            g.setColour (juce::Colours::black.withAlpha (dark ? 0.34f : 0.14f));
            g.fillRoundedRectangle (card.translated (0.0f, 5.0f).expanded (1.0f), 11.0f);
            g.setColour (juce::Colours::black.withAlpha (dark ? 0.42f : 0.16f));
            g.fillRoundedRectangle (card.translated (0.0f, 2.0f), 10.0f);

            // Main rounded body + upward pointer notch
            juce::Path outline;
            outline.addRoundedRectangle (card, 9.0f);

            const float nx = juce::jlimit (20.0f, card.getRight() - 20.0f, anchorX);
            juce::Path notch;
            notch.startNewSubPath (nx - 6.5f, card.getY() + 1.2f);
            notch.lineTo (nx, 1.0f);
            notch.lineTo (nx + 6.5f, card.getY() + 1.2f);
            notch.closeSubPath();

            g.setColour (surface);
            g.fillPath (outline);
            g.fillPath (notch);

            g.setColour (border);
            g.strokePath (outline, juce::PathStrokeType (1.0f));
            g.drawLine (nx - 6.5f, card.getY() + 0.6f, nx, 1.0f, 1.0f);
            g.drawLine (nx, 1.0f, nx + 6.5f, card.getY() + 0.6f, 1.0f);

            // Header bar: glowing module dot + title + count + prev/next/close pills
            const auto hdr = getHeaderBounds().toFloat();
            const float cy = hdr.getCentreY();

            const float dotX = hdr.getX() + 14.0f;
            g.setColour (acc.withAlpha (dark ? 0.32f : 0.22f));
            g.fillEllipse (dotX - 6.5f, cy - 6.5f, 13.0f, 13.0f);
            g.setColour (acc);
            g.fillEllipse (dotX - 3.6f, cy - 3.6f, 7.2f, 7.2f);

            const auto titleTxt = moduleTitle + juce::String::fromUTF8 ("  \xc2\xb7  ")
                                  + juce::String (static_cast<int> (presets.size()));
            g.setColour (text);
            g.setFont (j37panel::panelFont (10.5f, juce::Font::bold));
            g.drawText (titleTxt,
                        hdr.withTrimmedLeft (26.0f).withTrimmedRight (88.0f).toNearestInt(),
                        juce::Justification::centredLeft, true);

            // Compact vector buttons: [ < ] [ > ] [ x ]
            for (int b = 0; b < 3; ++b)
            {
                const auto br = getHeaderButtonBounds (b).toFloat();
                const bool hov = (hoveredHeaderBtn == b);
                g.setColour (hov ? (dark ? juce::Colours::white.withAlpha (0.12f)
                                         : border.withAlpha (0.30f))
                                 : (dark ? juce::Colours::white.withAlpha (0.045f)
                                         : border.withAlpha (0.14f)));
                g.fillRoundedRectangle (br, 5.0f);
                g.setColour (hov ? border.brighter (0.15f) : border.withAlpha (0.55f));
                g.drawRoundedRectangle (br, 5.0f, 0.8f);

                const float bx = br.getCentreX();
                const float by = br.getCentreY();
                g.setColour (hov ? text : muted);
                if (b == 0)
                {
                    juce::Path chev;
                    chev.startNewSubPath (bx + 2.0f, by - 3.8f);
                    chev.lineTo (bx - 2.0f, by);
                    chev.lineTo (bx + 2.0f, by + 3.8f);
                    g.strokePath (chev, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
                }
                else if (b == 1)
                {
                    juce::Path chev;
                    chev.startNewSubPath (bx - 2.0f, by - 3.8f);
                    chev.lineTo (bx + 2.0f, by);
                    chev.lineTo (bx - 2.0f, by + 3.8f);
                    g.strokePath (chev, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
                }
                else
                {
                    g.drawLine (bx - 3.3f, by - 3.3f, bx + 3.3f, by + 3.3f, 1.4f);
                    g.drawLine (bx + 3.3f, by - 3.3f, bx - 3.3f, by + 3.3f, 1.4f);
                }
            }

            // Divider under header
            g.setColour (border.withAlpha (0.55f));
            g.drawHorizontalLine (juce::roundToInt (hdr.getBottom()), card.getX() + 10.0f, card.getRight() - 10.0f);

            // Optional group filter chips row
            if (showChips)
            {
                const auto chipFont = j37panel::panelFont (9.0f, juce::Font::bold);
                g.setFont (chipFont);
                for (std::size_t i = 0; i < chipRects.size(); ++i)
                {
                    const auto cr = chipRects[i].toFloat();
                    const bool isSelected = (groups[static_cast<int> (i)] == selectedGroup);
                    const bool isHov = (hoveredChip == static_cast<int> (i));

                    if (isSelected)
                    {
                        g.setColour (acc.withAlpha (dark ? 0.22f : 0.18f));
                        g.fillRoundedRectangle (cr, 5.0f);
                        g.setColour (acc.withAlpha (0.78f));
                        g.drawRoundedRectangle (cr, 5.0f, 1.0f);
                        g.setColour (accInk);
                    }
                    else
                    {
                        g.setColour (isHov ? (dark ? juce::Colours::white.withAlpha (0.09f)
                                                   : border.withAlpha (0.24f))
                                           : (dark ? juce::Colours::white.withAlpha (0.04f)
                                                   : border.withAlpha (0.12f)));
                        g.fillRoundedRectangle (cr, 5.0f);
                        g.setColour (muted.withAlpha (isHov ? 1.0f : 0.85f));
                    }
                    g.drawText (groups[static_cast<int> (i)], cr.toNearestInt(),
                                juce::Justification::centred, false);
                }

                const int chipDivY = notchHeight + headerHeight + chipsHeight;
                g.setColour (border.withAlpha (0.45f));
                g.drawHorizontalLine (chipDivY, card.getX() + 10.0f, card.getRight() - 10.0f);
            }

            // Footer bar
            const auto ftr = getFooterBounds().toFloat();
            g.setColour (border.withAlpha (0.55f));
            g.drawHorizontalLine (juce::roundToInt (ftr.getY()), card.getX() + 10.0f, card.getRight() - 10.0f);

            const auto resetR = getResetButtonBounds().toFloat();
            g.setColour (hoveredReset ? (dark ? juce::Colours::white.withAlpha (0.11f)
                                              : border.withAlpha (0.26f))
                                      : (dark ? juce::Colours::white.withAlpha (0.045f)
                                              : border.withAlpha (0.14f)));
            g.fillRoundedRectangle (resetR, 5.0f);
            g.setColour (hoveredReset ? border.brighter (0.18f) : border.withAlpha (0.55f));
            g.drawRoundedRectangle (resetR, 5.0f, 0.9f);
            g.setColour (hoveredReset ? text : muted.brighter (0.12f));
            g.setFont (j37panel::panelFont (9.0f, juce::Font::bold));
            g.drawText (resetLabel, resetR.toNearestInt(), juce::Justification::centred, true);

            g.setColour (muted.withAlpha (0.76f));
            g.setFont (j37panel::panelFont (9.0f, juce::Font::plain));
            const float hintSpace = ftr.getRight() - 10.0f - (resetR.getRight() + 8.0f);
            if (hintSpace >= 54.0f)
                g.drawText (hintLabel,
                            juce::Rectangle<float> (resetR.getRight() + 8.0f, ftr.getY(),
                                                    hintSpace, ftr.getHeight()).toNearestInt(),
                            juce::Justification::centredRight, true);
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const auto pt = e.getPosition();
            int nextHdr = -1;
            for (int b = 0; b < 3; ++b)
                if (getHeaderButtonBounds (b).contains (pt))
                    nextHdr = b;

            int nextChip = -1;
            if (showChips)
                for (std::size_t i = 0; i < chipRects.size(); ++i)
                    if (chipRects[i].contains (pt))
                        nextChip = static_cast<int> (i);

            const bool nextReset = getResetButtonBounds().contains (pt);
            if (nextHdr != hoveredHeaderBtn || nextChip != hoveredChip || nextReset != hoveredReset)
            {
                hoveredHeaderBtn = nextHdr;
                hoveredChip = nextChip;
                hoveredReset = nextReset;
                repaint();
            }
        }

        void mouseExit (const juce::MouseEvent&) override
        {
            if (hoveredHeaderBtn != -1 || hoveredChip != -1 || hoveredReset)
            {
                hoveredHeaderBtn = -1;
                hoveredChip = -1;
                hoveredReset = false;
                repaint();
            }
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! e.mods.isLeftButtonDown() && e.mods.isPopupMenu())
                return;
            const auto pt = e.getPosition();

            if (getHeaderButtonBounds (0).contains (pt)) { stepPreset (-1); return; }
            if (getHeaderButtonBounds (1).contains (pt)) { stepPreset (1);  return; }
            if (getHeaderButtonBounds (2).contains (pt))
            {
                if (onRequestClose) onRequestClose();
                return;
            }
            if (getResetButtonBounds().contains (pt))
            {
                if (onResetModule) onResetModule();
                if (onRequestClose) onRequestClose();
                return;
            }
            if (showChips)
            {
                for (std::size_t i = 0; i < chipRects.size(); ++i)
                {
                    if (chipRects[i].contains (pt))
                    {
                        selectedGroup = groups[static_cast<int> (i)];
                        rebuildFilteredRows();
                        layoutChildren();
                        if (listContent != nullptr)
                            listContent->repaint();
                        repaint();
                        return;
                    }
                }
            }
        }

    private:
        struct ListContent final : public juce::Component
        {
            ModuleMiniPresetPopover& owner;
            int hoveredRow = -1;

            explicit ListContent (ModuleMiniPresetPopover& o) : owner (o)
            {
                setInterceptsMouseClicks (true, false);
            }

            int hitRow (juce::Point<int> pt) const noexcept
            {
                const int y = pt.y - 4;
                if (y < 0)
                    return -1;
                const int idx = y / rowHeight;
                if (idx >= 0 && idx < static_cast<int> (owner.filteredIndices.size()))
                    return idx;
                return -1;
            }

            void paint (juce::Graphics& g) override
            {
                const auto acc = owner.moduleAccent.getAlpha() > 0 ? owner.moduleAccent : owner.accent;
                const auto accInk = j37panel::readableAccentInk (acc, owner.dark);
                const float w = static_cast<float> (getWidth());

                for (std::size_t row = 0; row < owner.filteredIndices.size(); ++row)
                {
                    const int origIdx = owner.filteredIndices[row];
                    const auto& preset = owner.presets[static_cast<std::size_t> (origIdx)];
                    const bool isActive = (origIdx == owner.activeIndex);
                    const bool isHov = (static_cast<int> (row) == hoveredRow);

                    const auto rr = juce::Rectangle<float> (
                        8.0f,
                        4.0f + static_cast<float> (row * rowHeight) + 2.0f,
                        w - 16.0f,
                        static_cast<float> (rowHeight - 4));

                    if (isActive)
                    {
                        g.setColour (acc.withAlpha (owner.dark ? 0.16f : 0.13f));
                        g.fillRoundedRectangle (rr, 6.0f);
                        g.setColour (acc.withAlpha (0.58f));
                        g.drawRoundedRectangle (rr, 6.0f, 1.0f);

                        // Crisp 3 px vertical left accent pill bar
                        g.setColour (acc);
                        g.fillRoundedRectangle (rr.getX() + 2.5f, rr.getY() + 7.0f,
                                                3.0f, rr.getHeight() - 14.0f, 1.5f);
                    }
                    else if (isHov)
                    {
                        g.setColour (owner.dark ? juce::Colours::white.withAlpha (0.065f)
                                                : owner.border.withAlpha (0.20f));
                        g.fillRoundedRectangle (rr, 6.0f);
                    }

                    const float textLeft = rr.getX() + 12.0f;
                    const float topY = rr.getY() + 5.0f;
                    const float topH = 19.0f;
                    float rightEdge = rr.getRight() - 9.0f;

                    // Active UTF-8 checkmark
                    if (isActive)
                    {
                        g.setColour (accInk);
                        g.setFont (j37panel::panelFont (11.0f, juce::Font::bold));
                        g.drawText (juce::String::fromUTF8 ("\xe2\x9c\x93"),
                                    juce::Rectangle<float> (rightEdge - 14.0f, topY, 14.0f, topH).toNearestInt(),
                                    juce::Justification::centredRight, false);
                        rightEdge -= 17.0f;
                    }

                    // Concise tag pill badge (e.g. WARM, VOCAL, OTT)
                    if (preset.tag != nullptr && preset.tag[0] != '\0')
                    {
                        const juce::String tagStr (preset.tag);
                        auto tagFont = j37panel::panelFont (8.2f, juce::Font::bold);
                        tagFont.setExtraKerningFactor (0.05f);
                        const float tw = juce::jlimit (
                            30.0f, 62.0f,
                            juce::GlyphArrangement::getStringWidth (tagFont, tagStr) + 10.0f);
                        const auto tr = juce::Rectangle<float> (rightEdge - tw, topY + 2.0f, tw, 15.0f);
                        g.setColour (isActive
                                         ? acc.withAlpha (owner.dark ? 0.28f : 0.22f)
                                         : (owner.dark ? juce::Colours::white.withAlpha (0.075f)
                                                       : owner.border.withAlpha (0.18f)));
                        g.fillRoundedRectangle (tr, 4.0f);
                        g.setColour (isActive ? accInk : owner.muted);
                        g.setFont (tagFont);
                        g.drawText (tagStr, tr.toNearestInt(), juce::Justification::centred, false);
                        rightEdge -= (tw + 6.0f);
                    }

                    // Bold preset title
                    g.setColour (isActive ? owner.text : owner.text.withAlpha (0.92f));
                    g.setFont (j37panel::panelFont (11.0f, juce::Font::bold));
                    g.drawText (juce::String (preset.name),
                                juce::Rectangle<float> (textLeft, topY,
                                                        juce::jmax (40.0f, rightEdge - textLeft), topH).toNearestInt(),
                                juce::Justification::centredLeft, true);

                    // Muted sonic recipe subtitle (replaces " | " with clean UTF-8 middot)
                    if (preset.subtitle != nullptr && preset.subtitle[0] != '\0')
                    {
                        const auto sub = juce::String (preset.subtitle)
                                             .replace (" | ", juce::String::fromUTF8 (" \xc2\xb7 "));
                        g.setColour (isActive
                                         ? owner.text.withAlpha (0.72f)
                                         : owner.muted.withAlpha (0.86f));
                        g.setFont (j37panel::panelFont (9.4f, juce::Font::plain));
                        g.drawText (sub,
                                    juce::Rectangle<float> (textLeft, topY + 19.0f,
                                                            rr.getRight() - 9.0f - textLeft, 16.0f).toNearestInt(),
                                    juce::Justification::centredLeft, true);
                    }
                }
            }

            void mouseMove (const juce::MouseEvent& e) override
            {
                const int next = hitRow (e.getPosition());
                if (next != hoveredRow)
                {
                    hoveredRow = next;
                    repaint();
                }
            }

            void mouseExit (const juce::MouseEvent&) override
            {
                if (hoveredRow != -1)
                {
                    hoveredRow = -1;
                    repaint();
                }
            }

            void mouseUp (const juce::MouseEvent& e) override
            {
                const int row = hitRow (e.getPosition());
                if (row < 0 || row >= static_cast<int> (owner.filteredIndices.size()))
                    return;
                const int origIdx = owner.filteredIndices[static_cast<std::size_t> (row)];
                owner.activeIndex = origIdx;
                if (owner.onSelectPreset)
                    owner.onSelectPreset (origIdx);
                repaint();
            }
        };

        void rebuildFilteredRows()
        {
            filteredIndices.clear();
            for (std::size_t i = 0; i < presets.size(); ++i)
            {
                if (selectedGroup == allLabel)
                {
                    filteredIndices.push_back (static_cast<int> (i));
                    continue;
                }
                const auto grp = presets[i].group != nullptr ? juce::String (presets[i].group) : juce::String {};
                if (grp == selectedGroup)
                    filteredIndices.push_back (static_cast<int> (i));
            }
            if (filteredIndices.empty() && ! presets.empty())
                for (std::size_t i = 0; i < presets.size(); ++i)
                    filteredIndices.push_back (static_cast<int> (i));
        }

        void stepPreset (int delta)
        {
            if (filteredIndices.empty())
                return;
            int pos = 0;
            bool found = false;
            for (std::size_t i = 0; i < filteredIndices.size(); ++i)
            {
                if (filteredIndices[i] == activeIndex)
                {
                    pos = static_cast<int> (i);
                    found = true;
                    break;
                }
            }
            const int n = static_cast<int> (filteredIndices.size());
            const int nextPos = found ? ((pos + delta + n) % n) : (delta >= 0 ? 0 : n - 1);
            const int nextOrig = filteredIndices[static_cast<std::size_t> (nextPos)];
            activeIndex = nextOrig;
            scrollToActiveRow();
            if (onSelectPreset)
                onSelectPreset (nextOrig);
            if (listContent != nullptr)
                listContent->repaint();
            repaint();
        }

        void scrollToActiveRow()
        {
            for (std::size_t row = 0; row < filteredIndices.size(); ++row)
            {
                if (filteredIndices[row] == activeIndex)
                {
                    const int rowTop = 4 + static_cast<int> (row) * rowHeight;
                    const int rowBot = rowTop + rowHeight;
                    const int viewY = viewport.getViewPositionY();
                    const int viewH = viewport.getViewHeight();
                    if (rowTop < viewY)
                        viewport.setViewPosition (0, rowTop);
                    else if (rowBot > viewY + viewH)
                        viewport.setViewPosition (0, rowBot - viewH);
                    return;
                }
            }
        }

        void updatePreferredHeight()
        {
            if (getWidth() <= 0)
                return;
            setSize (getWidth(), computePreferredHeight());
        }

        void layoutChildren()
        {
            const int w = juce::jmax (120, getWidth());
            int y = notchHeight + headerHeight;

            chipRects.clear();
            if (showChips)
            {
                int cx = 10;
                const int cy = y + 5;
                const int ch = 20;
                const auto chipFont = j37panel::panelFont (9.0f, juce::Font::bold);
                for (int i = 0; i < groups.size(); ++i)
                {
                    const int cw = juce::jlimit (
                        34, 128,
                        juce::roundToInt (juce::GlyphArrangement::getStringWidth (chipFont, groups[i])) + 14);
                    if (cx + cw > w - 10)
                        break;
                    chipRects.emplace_back (cx, cy, cw, ch);
                    cx += cw + 5;
                }
                y += chipsHeight;
            }

            const int listH = juce::jmax (rowHeight, getHeight() - y - footerHeight - 4);
            viewport.setBounds (2, y + 1, w - 4, listH);

            const bool needsScroll = static_cast<int> (filteredIndices.size()) * rowHeight + 8 > listH;
            const int innerW = juce::jmax (100, viewport.getWidth() - (needsScroll ? 6 : 0));
            const int innerH = juce::jmax (listH, static_cast<int> (filteredIndices.size()) * rowHeight + 8);
            if (listContent != nullptr)
                listContent->setSize (innerW, innerH);
        }

        juce::Rectangle<int> getHeaderBounds() const noexcept
        {
            return { 1, notchHeight + 1, getWidth() - 2, headerHeight - 1 };
        }

        juce::Rectangle<int> getHeaderButtonBounds (int index) const noexcept
        {
            const auto hdr = getHeaderBounds();
            const int sz = 22;
            const int by = hdr.getCentreY() - sz / 2;
            const int rightX = hdr.getRight() - 9;
            return { rightX - (3 - index) * (sz + 4) + 4, by, sz, sz };
        }

        juce::Rectangle<int> getFooterBounds() const noexcept
        {
            return { 1, getHeight() - footerHeight - 1, getWidth() - 2, footerHeight };
        }

        juce::Rectangle<int> getResetButtonBounds() const noexcept
        {
            const auto ftr = getFooterBounds();
            const int measured = juce::roundToInt (
                juce::GlyphArrangement::getStringWidth (j37panel::panelFont (9.0f, juce::Font::bold), resetLabel)) + 20;
            const int w = juce::jlimit (108, juce::jmax (108, getWidth() - 20), measured);
            return { ftr.getX() + 9, ftr.getCentreY() - 10, w, 20 };
        }

        juce::Colour surface { 0xff161922 };
        juce::Colour border { 0x33ffffff };
        juce::Colour text { 0xffeef2f7 };
        juce::Colour muted { 0xff8f98a8 };
        juce::Colour accent { 0xfff59e0b };
        juce::Colour moduleAccent { 0x00000000 };
        bool dark = true;

        juce::String moduleTitle { "MODULE" };
        juce::String resetLabel { "RESET TO DEFAULT" };
        juce::String hintLabel { "Click to audition" };
        juce::String allLabel { "ALL" };
        juce::String selectedGroup { "ALL" };

        std::vector<ModuleMiniPreset> presets;
        juce::StringArray groups;
        std::vector<juce::Rectangle<int>> chipRects;
        std::vector<int> filteredIndices;
        bool showChips = false;
        int activeIndex = -1;
        float anchorX = 240.0f;

        int hoveredHeaderBtn = -1;
        int hoveredChip = -1;
        bool hoveredReset = false;

        juce::Viewport viewport;
        std::unique_ptr<ListContent> listContent;
    };
}
