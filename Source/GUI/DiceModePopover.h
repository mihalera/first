// =============================================================================
//  Hover-activated, dwell-pinned Dice intensity popover (Surface 3).
//
//  Opens immediately when hovering over the Dice icon in the top bar, fills a
//  subtle dwell progress bar over 600 ms, and locks ("PINNED x") so the user
//  can comfortably pick a mode without rushing. Also closes on Esc, outside
//  click, selecting a mode, clicking the Dice icon, or clicking the pin pill.
// =============================================================================
#pragma once

#include "GUI/PanelPaint.h"
#include "Graph/ChainModel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>

namespace mibox::ui
{
    class DiceModePopover final : public juce::Component
    {
    public:
        static constexpr int preferredWidth = 204;
        static constexpr int notchHeight = 6;
        static constexpr int headerHeight = 26;
        static constexpr int rowHeight = 31;
        static constexpr int preferredHeight = notchHeight + 4 + headerHeight + 4 * rowHeight + 8;

        std::function<void (int)> onSelectMode;
        std::function<void()> onRequestClose;

        DiceModePopover()
        {
            setInterceptsMouseClicks (true, false);
            setTitle ("Dice mode selector");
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
            repaint();
        }

        void setSelectedMode (int mode)
        {
            const int clamped = juce::jlimit (0, 3, mode);
            if (selectedMode != clamped)
            {
                selectedMode = clamped;
                repaint();
            }
        }

        void setPinState (bool isPinnedNow, float progress01)
        {
            const float clamped = juce::jlimit (0.0f, 1.0f, progress01);
            if (pinned != isPinnedNow || std::abs (dwellProgress - clamped) > 0.01f)
            {
                pinned = isPinnedNow;
                dwellProgress = clamped;
                repaint();
            }
        }

        bool isPinned() const noexcept { return pinned; }

        void setAnchorX (float localX)
        {
            const float clamped = juce::jlimit (18.0f, static_cast<float> (getWidth() - 18), localX);
            if (std::abs (anchorX - clamped) > 0.5f)
            {
                anchorX = clamped;
                repaint();
            }
        }

        void setLabels (const juce::String& titleIn,
                        const juce::String& pinnedIn,
                        const juce::String& subtleIn,
                        const juce::String& creativeIn,
                        const juce::String& chaosIn,
                        const juce::String& fullRackIn)
        {
            titleText = titleIn;
            pinnedText = pinnedIn;
            rowNames[0] = subtleIn;
            rowNames[1] = creativeIn;
            rowNames[2] = chaosIn;
            rowNames[3] = fullRackIn;
            repaint();
        }

        juce::Colour dotColourForMode (int mode) const noexcept
        {
            switch (juce::jlimit (0, 3, mode))
            {
                case 0: return dark ? juce::Colour (0xff2dd4bf) : juce::Colour (0xff0f766e); // SUBTLE teal
                case 1: return accent;                                                        // CREATIVE accent
                case 2: return dark ? juce::Colour (0xfff59e0b) : juce::Colour (0xffb45309); // CHAOS amber
                case 3: return dark ? juce::Colour (0xfff43f5e) : juce::Colour (0xffbe123c); // ALL+MAX rose
                default: return accent;
            }
        }

        void paint (juce::Graphics& g) override
        {
            const auto card = juce::Rectangle<float> (
                0.5f,
                static_cast<float> (notchHeight) + 0.5f,
                static_cast<float> (getWidth()) - 1.0f,
                static_cast<float> (getHeight() - notchHeight) - 1.0f);

            // Soft drop shadow
            g.setColour (juce::Colours::black.withAlpha (dark ? 0.44f : 0.18f));
            g.fillRoundedRectangle (card.translated (0.0f, 3.0f), 9.0f);

            // Unified rounded card + upward pointer notch
            juce::Path outline;
            outline.addRoundedRectangle (card, 8.0f);

            const float nx = juce::jlimit (16.0f, card.getRight() - 16.0f, anchorX);
            juce::Path notch;
            notch.startNewSubPath (nx - 6.0f, card.getY() + 1.0f);
            notch.lineTo (nx, 1.0f);
            notch.lineTo (nx + 6.0f, card.getY() + 1.0f);
            notch.closeSubPath();

            g.setColour (surface);
            g.fillPath (outline);
            g.fillPath (notch);

            g.setColour (border);
            g.strokePath (outline, juce::PathStrokeType (1.0f));
            g.drawLine (nx - 6.0f, card.getY() + 0.5f, nx, 1.0f, 1.0f);
            g.drawLine (nx, 1.0f, nx + 6.0f, card.getY() + 0.5f, 1.0f);

            // Header bar: DICE MODE title + dwell bar OR clickable PINNED x pill
            const auto hdr = getHeaderBounds().toFloat();
            g.setFont (j37panel::panelFont (9.5f, juce::Font::bold));
            g.setColour (muted);
            g.drawText (titleText, hdr.withTrimmedLeft (10.0f).withTrimmedRight (84.0f).toNearestInt(),
                        juce::Justification::centredLeft, true);

            const auto pinR = getPinPillBounds().toFloat();
            if (pinned)
            {
                g.setColour (accent.withAlpha (pinHovered ? 0.30f : 0.18f));
                g.fillRoundedRectangle (pinR, 4.0f);
                g.setColour (accent.withAlpha (0.72f));
                g.drawRoundedRectangle (pinR, 4.0f, 1.0f);
                g.setColour (j37panel::readableAccentInk (accent, dark));
                g.setFont (j37panel::panelFont (8.6f, juce::Font::bold));
                g.drawText (pinnedText + juce::String::fromUTF8 (" \xc3\x97"),
                            pinR.reduced (4.0f, 0.0f).toNearestInt(),
                            juce::Justification::centred, true);
            }
            else
            {
                // Sleek dwell-to-pin filling track
                const auto track = pinR.withSizeKeepingCentre (juce::jmin (54.0f, pinR.getWidth()), 4.0f);
                g.setColour (muted.withAlpha (0.24f));
                g.fillRoundedRectangle (track, 2.0f);
                if (dwellProgress > 0.01f)
                {
                    g.setColour (accent);
                    g.fillRoundedRectangle (track.withWidth (track.getWidth() * dwellProgress), 2.0f);
                }
            }

            // Divider under header
            g.setColour (border.withAlpha (0.65f));
            g.drawHorizontalLine (juce::roundToInt (hdr.getBottom() + 1.0f), card.getX() + 8.0f, card.getRight() - 8.0f);

            // 4 interactive mode rows
            const juce::String badges[4] {
                "25%", "60%", "100%",
                juce::String (static_cast<int> (mibox::coreKindCount)) + " MOD"
            };
            for (int i = 0; i < 4; ++i)
            {
                const auto rr = getRowBounds (i).toFloat();
                const bool active = (i == selectedMode);
                const bool hov = (i == hoveredRow);

                if (active)
                {
                    g.setColour (accent.withAlpha (dark ? 0.18f : 0.14f));
                    g.fillRoundedRectangle (rr, 5.0f);
                    g.setColour (accent.withAlpha (0.50f));
                    g.drawRoundedRectangle (rr, 5.0f, 1.0f);
                }
                else if (hov)
                {
                    g.setColour (dark ? juce::Colours::white.withAlpha (0.07f)
                                      : border.withAlpha (0.22f));
                    g.fillRoundedRectangle (rr, 5.0f);
                }

                const float cy = rr.getCentreY();
                const float dotX = rr.getX() + 12.0f;
                const auto dc = dotColourForMode (i);
                g.setColour (dc.withAlpha (active ? 1.0f : 0.78f));
                g.fillEllipse (dotX - 3.5f, cy - 3.5f, 7.0f, 7.0f);

                g.setFont (j37panel::panelFont (10.5f, active ? juce::Font::bold : juce::Font::plain));
                g.setColour (active ? text : text.withAlpha (0.88f));
                g.drawText (rowNames[static_cast<std::size_t> (i)],
                            rr.withTrimmedLeft (24.0f).withTrimmedRight (68.0f).toNearestInt(),
                            juce::Justification::centredLeft, true);

                g.setFont (j37panel::numericFont (9.5f, juce::Font::bold));
                g.setColour (active ? j37panel::readableAccentInk (accent, dark) : muted);
                const juce::String rightTxt = active
                                                  ? (juce::String (badges[i]) + juce::String::fromUTF8 ("  \xe2\x9c\x93"))
                                                  : juce::String (badges[i]);
                g.drawText (rightTxt,
                            rr.withTrimmedRight (8.0f).removeFromRight (64.0f).toNearestInt(),
                            juce::Justification::centredRight, false);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int nextRow = hitTestRow (e.getPosition());
            const bool nextPin = pinned && getPinPillBounds().contains (e.getPosition());
            if (nextRow != hoveredRow || nextPin != pinHovered)
            {
                hoveredRow = nextRow;
                pinHovered = nextPin;
                repaint();
            }
        }

        void mouseExit (const juce::MouseEvent&) override
        {
            if (hoveredRow != -1 || pinHovered)
            {
                hoveredRow = -1;
                pinHovered = false;
                repaint();
            }
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! e.mouseWasClicked())
                return;

            if (pinned && getPinPillBounds().contains (e.getPosition()))
            {
                if (onRequestClose != nullptr)
                    onRequestClose();
                return;
            }

            const int row = hitTestRow (e.getPosition());
            if (row >= 0)
            {
                selectedMode = row;
                repaint();
                if (onSelectMode != nullptr)
                    onSelectMode (row);
            }
        }

    private:
        juce::Rectangle<int> getHeaderBounds() const noexcept
        {
            return { 0, notchHeight + 2, getWidth(), headerHeight };
        }

        juce::Rectangle<int> getPinPillBounds() const noexcept
        {
            const auto hdr = getHeaderBounds();
            const int pw = pinned ? 82 : 56;
            return { hdr.getRight() - pw - 8, hdr.getY() + 4, pw, hdr.getHeight() - 8 };
        }

        juce::Rectangle<int> getRowBounds (int i) const noexcept
        {
            const int top = notchHeight + 4 + headerHeight + 3;
            return { 6, top + i * rowHeight, getWidth() - 12, rowHeight - 2 };
        }

        int hitTestRow (juce::Point<int> pt) const noexcept
        {
            for (int i = 0; i < 4; ++i)
                if (getRowBounds (i).contains (pt))
                    return i;
            return -1;
        }

        juce::Colour surface { 0xff1e2430 };
        juce::Colour border { 0x33ffffff };
        juce::Colour text { 0xffeef2f8 };
        juce::Colour muted { 0xff94a3b8 };
        juce::Colour accent { 0xffa78bfa };
        bool dark = true;

        int selectedMode = 1;
        bool pinned = false;
        float dwellProgress = 0.0f;
        float anchorX = 160.0f;
        int hoveredRow = -1;
        bool pinHovered = false;

        juce::String titleText { "DICE MODE" };
        juce::String pinnedText { "PINNED" };
        std::array<juce::String, 4> rowNames { "SUBTLE", "CREATIVE", "CHAOS", "ALL+MAX" };
    };
}
