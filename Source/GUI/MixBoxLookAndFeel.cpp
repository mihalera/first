// =============================================================================
//  Mix Box V4 LookAndFeel (P4): flat 270-degree Gauges, crisp V4 pill toggles,
//  fitted combo boxes with model swatches/glyphs, tabular numeric readouts, and
//  the inline form control style.
// =============================================================================

#include "GUI/Knob3DRenderer.h"
#include "GUI/PanelAssets.h"
#include "GUI/PanelPaint.h"
#include "GUI/PanelText.h"
#include "PluginEditor.h"

#include <cmath>
#include <cstring>

using j37panel::paletteForTheme;
using j37panel::principleColour;
using j37panel::principleOf;
using j37panel::shrinkingFont;

namespace
{
    constexpr int comboTextMinimumInset = 3;

    int comboTextInset (int fieldHeight, int panelHeight) noexcept
    {
        const auto fieldShare = juce::roundToInt (static_cast<float> (fieldHeight) * 0.12f);
        const auto panelShare = juce::roundToInt (static_cast<float> (panelHeight) * 0.004f);
        return juce::jmax (comboTextMinimumInset, fieldShare + panelShare);
    }

    int modelGlyphTileFor (const juce::ComboBox& box)
    {
        const auto id = box.getComponentID();
        const auto selected = box.getSelectedId() - 1;
        if (selected < 0)
            return -1;
        if (id == "mibox.valve")
            return juce::jlimit (0, valveTypeCount - 1, selected) + 12;
        if (id == "mibox.pentode")
            return 36;
        if (id == "mibox.triode")
            return 37;
        if (id == "mibox.transistor")
            return 38;
        if (id == "mibox.transformer")
            return juce::jlimit (0, transformerTypeCount - 1, selected) + 18;
        if (id == "mibox.digital")
            return juce::jlimit (0, digitalTypeCount - 1, selected) + 23;
        if (id == "mibox.vinyl")
            return juce::jlimit (0, vinylTypeCount - 1, selected) + 28;
        return -1;
    }

    bool drawStudioButtonIcon (juce::Graphics& g,
                               juce::TextButton& button,
                               const j37panel::UiPalette& palette,
                               juce::Colour ink)
    {
        const auto bounds = button.getLocalBounds().toFloat().reduced (5.0f, 1.0f);
        const auto text = button.getButtonText();
        const auto cid = button.getComponentID();
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();

        if (cid == "mibox.btn.preset_pill")
        {
            const bool dark = palette.panel.getPerceivedBrightness() < 0.5f;
            const float gx = bounds.getX() + 9.0f;
            g.setColour (palette.secondary.withAlpha (0.90f));
            g.drawEllipse (gx - 4.5f, cy - 4.5f, 8.2f, 8.2f, 1.4f);
            g.drawLine (gx + 2.5f, cy + 2.5f, gx + 6.0f, cy + 6.0f, 1.5f);

            auto textArea = bounds.withTrimmedLeft (22.0f);
            const auto sourceBadge = button.getProperties().getWithDefault ("mibox_preset_source", "").toString();
            const bool isDirty = static_cast<bool> (button.getProperties().getWithDefault ("mibox_preset_dirty", false));
            if (bounds.getWidth() >= 150.0f && sourceBadge.isNotEmpty())
            {
                auto userFont = j37panel::panelFont (9.5f, juce::Font::bold);
                userFont.setExtraKerningFactor (0.06f);
                const float badgeW = juce::jlimit (
                    42.0f, 64.0f, juce::GlyphArrangement::getStringWidth (userFont, sourceBadge) + 12.0f);
                const auto tagR = textArea.removeFromRight (badgeW).reduced (0.0f, 5.0f);
                g.setColour (dark ? juce::Colours::white.withAlpha (0.07f)
                                  : palette.border.withAlpha (0.18f));
                g.fillRoundedRectangle (tagR, 4.0f);
                g.setColour (palette.secondary);
                g.setFont (userFont);
                g.drawText (sourceBadge, tagR, juce::Justification::centred, false);
                textArea.removeFromRight (6.0f);
            }

            if (isDirty && textArea.getWidth() > 48.0f)
            {
                const float dotX = textArea.getX() + 3.5f;
                g.setColour (palette.accent);
                g.fillEllipse (dotX - 2.6f, cy - 2.6f, 5.2f, 5.2f);
                textArea.removeFromLeft (10.0f);
            }

            const auto titleFont = shrinkingFont (text, 12.0f, juce::Font::bold,
                                                  juce::jmax (40.0f, textArea.getWidth()));
            const float titleW = juce::jmin (
                textArea.getWidth(),
                juce::GlyphArrangement::getStringWidth (titleFont, text) + 8.0f);
            g.setColour (palette.text);
            g.setFont (titleFont);
            g.drawText (text, textArea.withWidth (titleW), juce::Justification::centredLeft, true);

            // Quiet borderless tag chips right beside the preset name (zero box-in-box borders)
            const auto tagsProp = button.getProperties().getWithDefault ("mibox_tags", "").toString();
            if (tagsProp.isNotEmpty() && textArea.getWidth() - titleW > 56.0f)
            {
                auto chips = juce::StringArray::fromTokens (tagsProp, "|", "");
                chips.removeEmptyStrings();
                float chipX = textArea.getX() + titleW + 6.0f;
                const auto chipFont = j37panel::panelFont (10.0f, juce::Font::plain);
                g.setFont (chipFont);
                for (int i = 0; i < juce::jmin (2, chips.size()); ++i)
                {
                    const auto chipText = chips[i].trim();
                    const float cw = juce::GlyphArrangement::getStringWidth (chipFont, chipText) + 12.0f;
                    if (chipX + cw > textArea.getRight() - 4.0f)
                        break;
                    const auto cr = juce::Rectangle<float> (chipX, cy - 8.5f, cw, 17.0f);
                    g.setColour (dark ? juce::Colours::white.withAlpha (0.06f)
                                      : palette.border.withAlpha (0.16f));
                    g.fillRoundedRectangle (cr, 4.0f);
                    g.setColour (dark ? palette.secondary.brighter (0.14f) : palette.secondary);
                    g.drawText (chipText, cr.toNearestInt(), juce::Justification::centred, false);
                    chipX += cw + 5.0f;
                }
            }
            return true;
        }

        if (cid == "mibox.btn.module_preset_pill")
        {
            const bool isActive = static_cast<bool> (button.getProperties().getWithDefault ("mibox_mini_active", false));
            const bool isOpen = static_cast<bool> (button.getProperties().getWithDefault ("mibox_mini_open", false));
            const auto accCol = (isActive || isOpen)
                                    ? j37panel::readableAccentInk (palette.accent, palette.panel.getPerceivedBrightness() < 0.5f)
                                    : ink.withAlpha (0.85f);

            // Crisp 2x2 studio preset-grid icon on the left
            const float gx = bounds.getX() + 6.5f;
            const float dotSz = 2.6f;
            const float gap = 1.8f;
            g.setColour ((isActive || isOpen) ? palette.accent : palette.secondary.withAlpha (0.82f));
            g.fillRoundedRectangle (gx, cy - dotSz - gap * 0.5f, dotSz, dotSz, 0.7f);
            g.fillRoundedRectangle (gx + dotSz + gap, cy - dotSz - gap * 0.5f, dotSz, dotSz, 0.7f);
            g.fillRoundedRectangle (gx, cy + gap * 0.5f, dotSz, dotSz, 0.7f);
            g.fillRoundedRectangle (gx + dotSz + gap, cy + gap * 0.5f, dotSz, dotSz, 0.7f);

            // Crisp vector chevron on the right (flips up when popover is open)
            const float chevX = bounds.getRight() - 6.5f;
            juce::Path chev;
            if (isOpen)
            {
                chev.startNewSubPath (chevX - 3.2f, cy + 1.5f);
                chev.lineTo (chevX, cy - 1.8f);
                chev.lineTo (chevX + 3.2f, cy + 1.5f);
            }
            else
            {
                chev.startNewSubPath (chevX - 3.2f, cy - 1.5f);
                chev.lineTo (chevX, cy + 1.8f);
                chev.lineTo (chevX + 3.2f, cy - 1.5f);
            }
            g.setColour ((isActive || isOpen) ? accCol : palette.secondary.withAlpha (0.86f));
            g.strokePath (chev, juce::PathStrokeType (1.35f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));

            auto textArea = bounds.withTrimmedLeft (17.5f).withTrimmedRight (14.5f);
            const auto titleFont = shrinkingFont (text, 10.0f, juce::Font::bold,
                                                  juce::jmax (24.0f, textArea.getWidth()));
            g.setColour (accCol);
            g.setFont (titleFont);
            g.drawText (text, textArea.toNearestInt(), juce::Justification::centredLeft, true);
            return true;
        }

        if (cid == "mibox.btn.settings")
        {
            const auto gearCol = button.getToggleState() ? palette.accent : ink;
            g.setColour (gearCol);
            const float rOuter = 6.2f;
            const float rInner = 2.6f;
            for (int k = 0; k < 8; ++k)
            {
                const float a = static_cast<float> (k) * (juce::MathConstants<float>::twoPi / 8.0f);
                g.drawLine (cx + std::cos (a) * (rOuter - 1.6f),
                            cy + std::sin (a) * (rOuter - 1.6f),
                            cx + std::cos (a) * (rOuter + 1.4f),
                            cy + std::sin (a) * (rOuter + 1.4f), 1.8f);
            }
            g.drawEllipse (cx - rOuter + 1.1f, cy - rOuter + 1.1f,
                           (rOuter - 1.1f) * 2.0f, (rOuter - 1.1f) * 2.0f, 1.5f);
            g.drawEllipse (cx - rInner, cy - rInner, rInner * 2.0f, rInner * 2.0f, 1.3f);
            return true;
        }

        if (cid == "mibox.btn.undo" || cid == "mibox.btn.redo")
        {
            const bool isUndo = (cid == "mibox.btn.undo");
            g.setColour (ink);
            juce::Path arc;
            if (isUndo)
            {
                arc.addCentredArc (cx + 1.0f, cy + 1.0f, 5.2f, 4.5f, 0.0f, -1.6f, 2.2f, true);
                g.strokePath (arc, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved,
                                                         juce::PathStrokeType::rounded));
                g.drawLine (cx - 4.8f, cy - 1.2f, cx - 2.0f, cy - 4.0f, 1.5f);
                g.drawLine (cx - 4.8f, cy - 1.2f, cx - 1.4f, cy + 0.5f, 1.5f);
            }
            else
            {
                arc.addCentredArc (cx - 1.0f, cy + 1.0f, 5.2f, 4.5f, 0.0f, -2.2f, 1.6f, true);
                g.strokePath (arc, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved,
                                                         juce::PathStrokeType::rounded));
                g.drawLine (cx + 4.8f, cy - 1.2f, cx + 2.0f, cy - 4.0f, 1.5f);
                g.drawLine (cx + 4.8f, cy - 1.2f, cx + 1.4f, cy + 0.5f, 1.5f);
            }
            return true;
        }

        if (cid == "mibox.btn.stop")
        {
            g.setColour (button.getToggleState() ? palette.accent : ink);
            g.fillRoundedRectangle (cx - 4.5f, cy - 4.5f, 9.0f, 9.0f, 1.5f);
            return true;
        }

        if (cid == "mibox.btn.play")
        {
            juce::Path tri;
            tri.addTriangle (cx - 4.0f, cy - 5.2f, cx - 4.0f, cy + 5.2f, cx + 5.6f, cy);
            g.setColour (button.getToggleState() ? palette.accent : ink);
            g.fillPath (tri);
            return true;
        }

        if (cid == "mibox.btn.start")
        {
            g.setColour (button.getToggleState() ? palette.accent : ink);
            g.fillRoundedRectangle (cx - 5.5f, cy - 4.8f, 2.0f, 9.6f, 0.8f);
            juce::Path tri;
            tri.addTriangle (cx + 5.2f, cy - 4.8f, cx + 5.2f, cy + 4.8f, cx - 2.5f, cy);
            g.fillPath (tri);
            return true;
        }

        if (cid == "mibox.btn.preset_prev" || cid == "mibox.btn.preset_next")
        {
            const float dir = (cid == "mibox.btn.preset_next") ? 1.0f : -1.0f;
            juce::Path chev;
            chev.startNewSubPath (cx - 2.2f * dir, cy - 4.0f);
            chev.lineTo (cx + 2.2f * dir, cy);
            chev.lineTo (cx - 2.2f * dir, cy + 4.0f);
            g.setColour (ink.withAlpha (button.isEnabled() ? 0.85f : 0.35f));
            g.strokePath (chev, juce::PathStrokeType (1.55f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
            return true;
        }

        if (cid == "mibox.btn.spindown")
        {
            // Clean iconic studio Tape-Stop / Spindown exponential pitch-drop curve:
            // horizontal full-speed entry curving smoothly downward into a crisp solid arrowhead
            const bool dark = palette.panel.getPerceivedBrightness() < 0.5f;
            const bool held = button.isDown() || button.getToggleState();
            const auto amberCol = dark ? juce::Colour (0xfff59e0b) : juce::Colour (0xff9a5200);
            const auto iconCol = held ? amberCol
                                      : (button.isEnabled() ? palette.text : palette.secondary.withAlpha (0.45f));

            if (held)
            {
                g.setColour (amberCol.withAlpha (0.22f));
                g.fillEllipse (cx - 9.0f, cy - 9.0f, 18.0f, 18.0f);
            }

            juce::Path curve;
            constexpr int steps = 20;
            float endX = cx + 4.4f;
            float endY = cy + 3.4f;
            for (int i = 0; i <= steps; ++i)
            {
                const float t = static_cast<float> (i) / static_cast<float> (steps);
                const float px = cx - 5.8f + 10.2f * t;
                const float py = cy - 4.4f + 7.8f * std::pow (t, 2.35f);
                if (i == 0)
                    curve.startNewSubPath (px, py);
                else
                    curve.lineTo (px, py);
                endX = px;
                endY = py;
            }
            g.setColour (iconCol);
            g.strokePath (curve, juce::PathStrokeType (1.85f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));

            // Crisp solid downward-right arrowhead aligned to the steep deceleration tangent
            juce::Path tip;
            tip.addTriangle (endX + 0.8f, endY + 2.4f,
                             endX - 3.6f, endY - 1.3f,
                             endX + 2.7f, endY - 2.4f);
            g.fillPath (tip);
            return true;
        }

        if (cid == "mibox.btn.ab_toggle")
        {
            // Dual-segment recessed hardware [ A | B ] illuminated selector switch
            const bool dark = palette.panel.getPerceivedBrightness() < 0.5f;
            const int activeSlot = static_cast<int> (button.getProperties().getWithDefault ("mibox_ab_slot", 0));
            const bool dirty = static_cast<bool> (button.getProperties().getWithDefault ("mibox_ab_dirty", false));
            const auto full = button.getLocalBounds().toFloat().reduced (button.isDown() ? 3.2f : 2.5f);
            const float halfW = full.getWidth() * 0.5f;
            const auto segA = full.withWidth (halfW);
            const auto segB = full.withTrimmedLeft (halfW);
            const auto activeSeg = (activeSlot == 0) ? segA : segB;
            const auto otherSeg = (activeSlot == 0) ? segB : segA;

            // Elevated machined cap on active segment + crisp glowing accent bottom bar
            juce::ColourGradient capGrad (
                dark ? palette.raised.brighter (0.16f) : palette.raised, activeSeg.getX(), activeSeg.getY(),
                dark ? palette.panel.darker (0.12f) : palette.panel, activeSeg.getX(), activeSeg.getBottom(), false);
            g.setGradientFill (capGrad);
            g.fillRoundedRectangle (activeSeg, 4.5f);
            g.setColour (dark ? juce::Colours::white.withAlpha (0.10f) : palette.border.withAlpha (0.45f));
            g.drawRoundedRectangle (activeSeg.reduced (0.4f), 4.5f, 0.85f);

            // Signature accent indicator line at bottom of active slot
            g.setColour (palette.accent);
            g.fillRoundedRectangle (activeSeg.getX() + 5.0f, activeSeg.getBottom() - 2.2f,
                                    activeSeg.getWidth() - 10.0f, 1.8f, 0.9f);

            if (dirty)
            {
                // Tiny amber dot on the inactive slot indicates A and B hold different settings
                g.setColour (juce::Colour (0xfff59e0b));
                g.fillEllipse (otherSeg.getRight() - 6.0f, otherSeg.getY() + 3.0f, 3.6f, 3.6f);
            }

            auto abFont = j37panel::panelFont (10.5f, juce::Font::bold);
            g.setFont (abFont);
            g.setColour (activeSlot == 0 ? palette.text : palette.secondary.withAlpha (dark ? 0.85f : 0.95f));
            g.drawText ("A", segA.toNearestInt(), juce::Justification::centred, false);
            g.setColour (activeSlot == 1 ? palette.text : palette.secondary.withAlpha (dark ? 0.85f : 0.95f));
            g.drawText ("B", segB.toNearestInt(), juce::Justification::centred, false);
            return true;
        }

        if (cid == "mibox.btn.copy_ab")
        {
            // Sub-pixel centered self-explanatory studio transfer control: "COPY -> B" / "COPY -> A"
            const bool dark = palette.panel.getPerceivedBrightness() < 0.5f;
            const int activeSlot = static_cast<int> (button.getProperties().getWithDefault ("mibox_ab_slot", 0));
            const bool dirty = static_cast<bool> (button.getProperties().getWithDefault ("mibox_ab_dirty", false));
            const auto col = dirty ? palette.text : ink.withAlpha (0.92f);
            auto font = j37panel::panelFont (10.0f, juce::Font::bold);
            font.setExtraKerningFactor (0.04f);
            g.setFont (font);

            const auto full = button.getLocalBounds().toFloat().translated (0.0f, button.isDown() ? 0.5f : 0.0f);
            const bool compact = full.getWidth() < 58.0f;
            const juce::String copyWord = compact ? juce::String {} : juce::String ("COPY");
            const juce::String dstChar = (activeSlot == 0) ? (dirty ? "B*" : "B")
                                                           : (dirty ? "A*" : "A");
            const float copyW = compact ? 0.0f : juce::GlyphArrangement::getStringWidth (font, copyWord);
            const float dstW = juce::GlyphArrangement::getStringWidth (font, dstChar);
            const float arrowW = 9.0f;
            const float gap = compact ? 3.5f : 4.5f;
            const float totalW = (compact ? 0.0f : (copyW + gap)) + arrowW + gap + dstW;
            const float startX = std::round (full.getCentreX() - totalW * 0.5f);

            if (! compact)
            {
                g.setColour (col);
                g.drawText (copyWord,
                            juce::Rectangle<float> (startX - 1.0f, full.getY(), copyW + 2.0f, full.getHeight()).toNearestInt(),
                            juce::Justification::centred, false);
            }

            // Crisp pixel-snapped horizontal shaft + solid filled triangle head aligned to exact cap midline
            const float arrowX = std::round (startX + (compact ? 0.0f : (copyW + gap)));
            const float arrowY = std::floor (full.getCentreY()) + 0.5f;
            const auto accentInk = j37panel::readableAccentInk (palette.accent, dark);
            g.setColour (dirty ? accentInk : col.withAlpha (0.85f));
            g.drawLine (arrowX, arrowY, arrowX + arrowW - 3.0f, arrowY, 1.15f);
            juce::Path head;
            head.addTriangle (arrowX + arrowW - 3.5f, arrowY - 2.6f,
                              arrowX + arrowW - 3.5f, arrowY + 2.6f,
                              arrowX + arrowW + 0.2f, arrowY);
            g.fillPath (head);

            const float dstX = std::round (arrowX + arrowW + gap);
            g.setColour (dirty ? accentInk : col);
            g.drawText (dstChar,
                        juce::Rectangle<float> (dstX - 1.0f, full.getY(), dstW + 2.0f, full.getHeight()).toNearestInt(),
                        juce::Justification::centred, false);
            return true;
        }

        if (cid == "mibox.btn.random")
        {
            const auto& diceArt = j37panel::assets::cachedImage ("dice_icon_png");
            const float side = juce::jlimit (20.0f, 23.0f,
                                             juce::jmin (bounds.getWidth(), bounds.getHeight()) - 2.0f);
            const auto dest = juce::Rectangle<float> (
                cx - side * 0.5f, cy - side * 0.5f, side, side);
            if (diceArt.isValid() && diceArt.getWidth() >= 32 && diceArt.getHeight() >= 32)
            {
                const bool hovered = button.isMouseOver() || button.isDown();
                if (button.isDown())
                {
                    g.setColour (palette.accent.withAlpha (0.20f));
                    g.fillEllipse (dest.expanded (2.5f));
                }
                g.setOpacity (button.isEnabled() ? (hovered ? 1.0f : 0.94f) : 0.42f);
                j37panel::drawSmoothImage (g, diceArt, dest, juce::RectanglePlacement::centred);
                g.setOpacity (1.0f);
            }
            else
            {
                // Crisp vector 5-pip studio die fallback when PNG is absent
                const auto die = dest.reduced (1.5f);
                g.setColour (ink);
                g.drawRoundedRectangle (die, 3.0f, 1.4f);
                const float r = 1.4f;
                const float dx = die.getWidth() * 0.25f;
                const float dy = die.getHeight() * 0.25f;
                for (auto pt : { juce::Point<float> (cx - dx, cy - dy),
                                 juce::Point<float> (cx + dx, cy - dy),
                                 juce::Point<float> (cx, cy),
                                 juce::Point<float> (cx - dx, cy + dy),
                                 juce::Point<float> (cx + dx, cy + dy) })
                {
                    g.fillEllipse (pt.x - r, pt.y - r, r * 2.0f, r * 2.0f);
                }
            }
            // Active DiceMode indicator dot in bottom-right corner
            const int diceMode = static_cast<int> (
                button.getProperties().getWithDefault ("mibox_dice_mode", 1));
            const bool dark = palette.panel.getPerceivedBrightness() < 0.5f;
            juce::Colour dotCol = palette.accent;
            if (diceMode == 0)      dotCol = dark ? juce::Colour (0xff2dd4bf) : juce::Colour (0xff0f766e);
            else if (diceMode == 2) dotCol = dark ? juce::Colour (0xfff59e0b) : juce::Colour (0xffb45309);
            else if (diceMode == 3) dotCol = dark ? juce::Colour (0xfff43f5e) : juce::Colour (0xffbe123c);
            const float dx = static_cast<float> (button.getWidth()) - 5.0f;
            const float dy = static_cast<float> (button.getHeight()) - 5.0f;
            g.setColour (palette.panel);
            g.fillEllipse (dx - 3.6f, dy - 3.6f, 7.2f, 7.2f);
            g.setColour (dotCol);
            g.fillEllipse (dx - 2.4f, dy - 2.4f, 4.8f, 4.8f);
            return true;
        }

        return false;
    }
}

//==============================================================================
//  MixBoxLookAndFeel — flat 270-degree Gauge, V4 pill toggle, and shared text
//==============================================================================
void MixBoxLookAndFeel::drawRotarySlider (juce::Graphics& g,
                                          int x, int y, int width, int height,
                                          float sliderPos,
                                          const float rotaryStartAngle,
                                          const float rotaryEndAngle,
                                          juce::Slider& slider)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = juce::Rectangle<float> (static_cast<float> (x),
                                                 static_cast<float> (y),
                                                 static_cast<float> (width),
                                                 static_cast<float> (height)).reduced (1.5f);

    const auto centre = bounds.getCentre();
    const float minDim = static_cast<float> (juce::jmin (width, height));
    const bool isMini = minDim < 40.0f;
    const float outerR = juce::jlimit (8.0f, 30.0f, minDim * 0.5f - (isMini ? 2.8f : 6.0f));
    const float strokeW = isMini ? 2.5f : juce::jlimit (2.8f, 3.4f, outerR * 0.12f);
    const float innerR = juce::jmax (5.0f, outerR - strokeW - (isMini ? 1.8f : 2.6f));
    const float angle = juce::jmap (sliderPos, 0.0f, 1.0f, rotaryStartAngle, rotaryEndAngle);
    const float screenAngle = angle - juce::MathConstants<float>::halfPi;

    auto accent = palette.accent;
    if (slider.getProperties().contains ("mibox_accent"))
    {
        const auto raw = static_cast<juce::uint32> (
            static_cast<juce::int64> (slider.getProperties()["mibox_accent"]));
        if (raw != 0)
            accent = juce::Colour (raw);
    }
    else if (const int principle = principleOf (slider); principle >= 0)
        accent = principleColour (principle, isDarkTheme());

    const bool hovered = slider.isMouseOverOrDragging();
    const bool enabled = slider.isEnabled();
    if (! enabled)
        accent = palette.secondary.withAlpha (0.45f);

    // =========================================================================
    //  True 1-Point Central-Camera 3D PBR Raytraced Hardware Knob (ALL knobs!)
    //  Draw the 3D body & directional faceplate shadow first so the 270-deg LED
    //  ring glows cleanly around the seated mounting collar with zero overlap.
    // =========================================================================
    float nx = 0.0f;
    float ny = 0.0f;
    if (auto* topComp = slider.getTopLevelComponent())
    {
        const auto ed = topComp->getLocalBounds().toFloat();
        if (ed.getWidth() > 10.0f && ed.getHeight() > 10.0f)
        {
            const auto posInEd = topComp->getLocalPoint (&slider, centre.toInt()).toFloat();
            nx = juce::jlimit (-1.0f, 1.0f, (posInEd.x - ed.getCentreX()) / (ed.getWidth() * 0.48f));
            ny = juce::jlimit (-1.0f, 1.0f, (posInEd.y - ed.getCentreY()) / (ed.getHeight() * 0.48f));
        }
    }

    // Radial 1-point perspective (kSpan = 1.80f): even ~38° corner silhouettes
    // (~1.29 max radius) fit cleanly inside the 270° LED ring (~97% of innerR)
    // with zero arc collision and unclipped directional shadow.
    const float spriteHalf = innerR * (isMini ? 1.38f : 1.36f);
    const auto spriteDest = juce::Rectangle<float> (
        centre.x - spriteHalf, centre.y - spriteHalf,
        spriteHalf * 2.0f, spriteHalf * 2.0f);
    const float physScale = juce::jlimit (
        1.0f, 3.0f, static_cast<float> (g.getInternalContext().getPhysicalPixelScaleFactor()));
    const int renderSize = juce::jlimit (
        32, 256, juce::roundToInt (spriteDest.getWidth() * physScale));

    const auto& knob3D = mibox::ui::knob3d::getCachedKnob3D (
        renderSize, nx, ny, screenAngle, theme, accent, hovered, enabled);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (enabled ? (hovered ? 1.0f : 0.99f) : 0.50f);
    g.drawImage (knob3D, spriteDest, juce::RectanglePlacement::centred, false);
    g.setOpacity (1.0f);

    const bool isBipolar = slider.getMinimum() < -1e-6 && slider.getMaximum() > 1e-6;
    const float zeroPos = isBipolar
                              ? juce::jlimit (0.0f, 1.0f,
                                              static_cast<float> (slider.valueToProportionOfLength (0.0)))
                              : 0.0f;
    const float zeroAngle = juce::jmap (zeroPos, 0.0f, 1.0f, rotaryStartAngle, rotaryEndAngle);

    // Smoothly anti-aliased radial calibration micro-ticks around full hardware knobs
    if (! isMini)
    {
        constexpr int tickCount = 11;
        for (int t = 0; t < tickCount; ++t)
        {
            const float frac = static_cast<float> (t) / static_cast<float> (tickCount - 1);
            const float ta = juce::jmap (frac, 0.0f, 1.0f, rotaryStartAngle, rotaryEndAngle)
                             - juce::MathConstants<float>::halfPi;
            const bool major = (t == 0 || t == 5 || t == 10);
            const float rIn  = outerR + strokeW * 0.5f + 2.0f;
            const float rOut = rIn + (major ? 2.8f : 1.8f);
            const bool lit = isBipolar
                                 ? (std::abs (sliderPos - zeroPos) > 0.008f
                                    && frac >= juce::jmin (zeroPos, sliderPos) - 0.01f
                                    && frac <= juce::jmax (zeroPos, sliderPos) + 0.01f)
                                 : (frac <= sliderPos + 0.01f && sliderPos > 0.005f);
            g.setColour (lit ? accent.withAlpha (enabled ? 0.85f : 0.25f)
                             : palette.secondary.withAlpha (major ? 0.50f : 0.24f));
            juce::Path tick;
            tick.startNewSubPath (centre.x + std::cos (ta) * rIn, centre.y + std::sin (ta) * rIn);
            tick.lineTo (centre.x + std::cos (ta) * rOut, centre.y + std::sin (ta) * rOut);
            g.strokePath (tick, juce::PathStrokeType (major ? 1.35f : 1.1f,
                                                      juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        }
    }

    // 270-degree clean recessed track arc (drawn above outer cast shadow edge)
    juce::Path trackArc;
    trackArc.addCentredArc (centre.x, centre.y, outerR, outerR, 0.0f,
                            rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (isDarkTheme() ? juce::Colours::white.withAlpha (enabled ? 0.11f : 0.05f)
                               : palette.border.withAlpha (enabled ? 0.45f : 0.20f));
    g.strokePath (trackArc, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));

    // Surgical precision value arc (center-zero bipolar for signed controls, left-to-right for unipolar)
    const bool drawArc = isBipolar ? (std::abs (sliderPos - zeroPos) > 0.005f)
                                   : (sliderPos > 0.001f);
    if (drawArc)
    {
        const float arcA = isBipolar ? juce::jmin (zeroAngle, angle) : rotaryStartAngle;
        const float arcB = isBipolar ? juce::jmax (zeroAngle, angle) : angle;
        juce::Path valueArc;
        valueArc.addCentredArc (centre.x, centre.y, outerR, outerR, 0.0f, arcA, arcB, true);
        if (enabled)
        {
            g.setColour (accent.withAlpha (hovered ? 0.22f : 0.12f));
            g.strokePath (valueArc, juce::PathStrokeType (strokeW + (isMini ? 1.5f : 2.4f),
                                                          juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
        }
        g.setColour (hovered ? (isDarkTheme() ? accent.brighter (0.14f) : accent.darker (0.12f)) : accent);
        g.strokePath (valueArc, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
    }

    // 2 px focus-visible ring at 2 px offset (§9.1 & §9.5)
    if (slider.hasKeyboardFocus (false))
    {
        g.setColour (accent);
        g.drawEllipse (juce::Rectangle<float> (centre.x - outerR - 2.0f, centre.y - outerR - 2.0f,
                                               (outerR + 2.0f) * 2.0f, (outerR + 2.0f) * 2.0f), 2.0f);
    }
}

void MixBoxLookAndFeel::drawLinearSlider (juce::Graphics& g,
                                          int x, int y, int width, int height,
                                          float sliderPos, float, float,
                                          const juce::Slider::SliderStyle style,
                                          juce::Slider& slider)
{
    const auto& palette = paletteForTheme (theme);
    if (style == juce::Slider::LinearBar)
    {
        const auto r = juce::Rectangle<float> (
            static_cast<float> (x), static_cast<float> (y),
            static_cast<float> (width), static_cast<float> (height)).reduced (0.5f);

        if (slider.getComponentID() == "mibox.slider.module_mix"
            || slider.getComponentID() == "mibox.slider.module_stlink")
        {
            const bool isStLink = (slider.getComponentID() == "mibox.slider.module_stlink");
            auto mixAccent = palette.accent;
            if (slider.getProperties().contains ("mibox_accent"))
            {
                const auto raw = static_cast<juce::uint32> (
                    static_cast<juce::int64> (slider.getProperties()["mibox_accent"]));
                if (raw != 0)
                    mixAccent = juce::Colour (raw);
            }

            // Unified recessed dark hardware capsule matching header ComboBoxes
            const bool hovered = slider.isMouseOverOrDragging();
            g.setColour (isDarkTheme() ? juce::Colour (0xc4080b10) : palette.readout);
            g.fillRoundedRectangle (r, 6.0f);

            const float fillW = juce::jlimit (0.0f, r.getWidth() - 2.0f, sliderPos - r.getX());
            if (fillW > 1.5f)
            {
                juce::Graphics::ScopedSaveState clipState (g);
                juce::Path clipP;
                clipP.addRoundedRectangle (r.reduced (1.0f), 5.0f);
                g.reduceClipRegion (clipP);

                const auto fillR = juce::Rectangle<float> (r.getX() + 1.0f, r.getY() + 1.0f,
                                                           fillW, r.getHeight() - 2.0f);
                juce::ColourGradient barGrad (
                    mixAccent.withAlpha (0.09f), fillR.getX(), 0.0f,
                    mixAccent.withAlpha (hovered ? 0.34f : 0.25f), fillR.getRight(), 0.0f, false);
                g.setGradientFill (barGrad);
                g.fillRect (fillR);

                // Crisp glowing vertical cursor edge marking exact wet/dry or link balance
                g.setColour (mixAccent.withAlpha (0.95f));
                g.fillRect (fillR.getRight() - 2.0f, fillR.getY() + 2.0f, 2.0f, fillR.getHeight() - 4.0f);
            }

            // Inner recessed top shadow + sleek border matching J37/15 ips/Master Bus boxes
            g.setColour (juce::Colours::black.withAlpha (isDarkTheme() ? 0.35f : 0.08f));
            g.drawHorizontalLine (juce::roundToInt (r.getY() + 1.0f), r.getX() + 5.0f, r.getRight() - 5.0f);
            g.setColour (hovered ? mixAccent.withAlpha (0.65f)
                                 : (isDarkTheme() ? juce::Colours::white.withAlpha (0.10f)
                                                  : palette.border.withAlpha (0.45f)));
            g.drawRoundedRectangle (r, 6.0f, 1.0f);

            // Tracked left caption + clean tabular percentage on right
            auto lblFont = j37panel::panelFont (10.0f, juce::Font::bold);
            lblFont.setExtraKerningFactor (0.08f);
            g.setColour (palette.secondary);
            g.setFont (lblFont);
            const char* caption = isStLink ? (r.getWidth() >= 104.0f ? "ST LINK" : "LINK") : "MIX";
            const float captionW = isStLink ? (r.getWidth() >= 104.0f ? 52.0f : 36.0f) : 32.0f;
            g.drawText (caption, r.reduced (8.0f, 0.0f).withWidth (captionW).toNearestInt(),
                        juce::Justification::centredLeft, false);

            const double val = slider.getValue();
            const juce::String valStr = (std::abs (val - std::round (val)) < 0.05)
                                            ? (juce::String (juce::roundToInt (val)) + "%")
                                            : (juce::String (val, 1) + "%");
            g.setColour (palette.text);
            g.setFont (j37panel::numericFont (11.0f, juce::Font::bold));
            g.drawText (valStr, r.reduced (8.0f, 0.0f).toNearestInt(),
                        juce::Justification::centredRight, false);

            if (slider.hasKeyboardFocus (false))
            {
                g.setColour (mixAccent);
                g.drawRoundedRectangle (r.expanded (0.5f), 6.5f, 2.0f);
            }
            return;
        }

        auto barAccent = palette.accent;
        if (slider.getProperties().contains ("mibox_accent"))
        {
            const auto raw = static_cast<juce::uint32> (
                static_cast<juce::int64> (slider.getProperties()["mibox_accent"]));
            if (raw != 0)
                barAccent = juce::Colour (raw);
        }
        g.setColour (palette.readout);
        g.fillRoundedRectangle (r, 4.0f);
        const bool isBipolar = (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0);
        if (isBipolar)
        {
            const float normZero = static_cast<float> ((0.0 - slider.getMinimum())
                                                       / (slider.getMaximum() - slider.getMinimum()));
            const float zeroX = r.getX() + normZero * r.getWidth();
            const float x0 = juce::jmin (zeroX, sliderPos);
            const float x1 = juce::jmax (zeroX, sliderPos);
            if (x1 - x0 > 1.0f)
            {
                g.setColour (barAccent.withAlpha (0.35f));
                g.fillRect (x0, r.getY() + 1.0f, x1 - x0, r.getHeight() - 2.0f);
            }
            g.setColour (palette.text.withAlpha (0.28f));
            g.fillRect (zeroX - 0.5f, r.getY() + 1.5f, 1.0f, 3.5f);
            g.fillRect (zeroX - 0.5f, r.getBottom() - 5.0f, 1.0f, 3.5f);
        }
        else
        {
            const float fillW = juce::jlimit (0.0f, r.getWidth(), sliderPos - r.getX());
            if (fillW > 1.0f)
            {
                g.setColour (barAccent.withAlpha (0.35f));
                g.fillRoundedRectangle (r.withWidth (fillW), 4.0f);
            }
        }
        g.setColour (slider.hasKeyboardFocus (false) ? barAccent : palette.border.withAlpha (0.55f));
        g.drawRoundedRectangle (r, 4.0f, slider.hasKeyboardFocus (false) ? 2.0f : 1.0f);
        return;
    }

    auto hAccent = palette.accent;
    if (slider.getProperties().contains ("mibox_accent"))
    {
        const auto raw = static_cast<juce::uint32> (
            static_cast<juce::int64> (slider.getProperties()["mibox_accent"]));
        if (raw != 0)
            hAccent = juce::Colour (raw);
    }

    const float cy = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
    const float trackH = 3.0f;
    const float left = static_cast<float> (x) + 5.0f;
    const float right = static_cast<float> (x + width) - 5.0f;
    const float clampedPos = juce::jlimit (left, right, sliderPos);

    g.setColour (isDarkTheme() ? juce::Colours::white.withAlpha (0.12f)
                               : palette.border.withAlpha (0.40f));
    g.fillRoundedRectangle (left, cy - trackH * 0.5f, juce::jmax (1.0f, right - left),
                            trackH, trackH * 0.5f);

    if (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0)
    {
        const float normZero = static_cast<float> ((0.0 - slider.getMinimum())
                                                   / (slider.getMaximum() - slider.getMinimum()));
        const float zeroX = left + normZero * (right - left);
        const float x0 = juce::jmin (zeroX, clampedPos);
        const float x1 = juce::jmax (zeroX, clampedPos);
        if (x1 - x0 > 1.0f)
        {
            g.setColour (hAccent);
            g.fillRoundedRectangle (x0, cy - trackH * 0.5f, x1 - x0, trackH, trackH * 0.5f);
        }
        g.setColour (palette.text.withAlpha (0.35f));
        g.fillRect (zeroX - 0.5f, cy - 5.0f, 1.0f, 10.0f);
    }
    else if (clampedPos > left + 1.0f)
    {
        g.setColour (hAccent);
        g.fillRoundedRectangle (left, cy - trackH * 0.5f, clampedPos - left,
                                trackH, trackH * 0.5f);
    }

    // Sleek vertical machined hardware fader cap (replaces clunky HTML ball thumb!)
    const float capW = slider.isMouseOverOrDragging() ? 5.0f : 4.2f;
    const float capH = slider.isMouseOverOrDragging() ? 13.5f : 12.0f;
    const auto capRect = juce::Rectangle<float> (
        clampedPos - capW * 0.5f, cy - capH * 0.5f, capW, capH);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (capRect.translated (0.0f, 1.0f), 2.0f);
    g.setColour (palette.text.withAlpha (0.95f));
    g.fillRoundedRectangle (capRect, 2.0f);

    if (slider.hasKeyboardFocus (false))
    {
        g.setColour (palette.accent);
        g.drawRoundedRectangle (juce::Rectangle<float> (
                                    static_cast<float> (x), static_cast<float> (y),
                                    static_cast<float> (width), static_cast<float> (height)).reduced (1.0f),
                                4.0f, 2.0f);
    }
}

void MixBoxLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                          bool shouldDrawButtonAsHighlighted,
                                          bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = button.getLocalBounds().toFloat().reduced (shouldDrawButtonAsDown ? 1.2f : 0.5f);
    const bool isOn = button.getToggleState();
    const bool enabled = button.isEnabled();
    const bool dark = isDarkTheme();

    const bool isSubtleToggle = (button.getComponentID() == "mibox.btn.levels")
                                || button.getButtonText().equalsIgnoreCase ("LEVELS");
    const bool isBinaryDrawerToggle = button.getButtonText().trim().isEmpty();
    const bool isCapsuleToggle = static_cast<bool> (
        button.getProperties().getWithDefault ("mibox_capsule_toggle", false));
    // Quiet ghost toggle when OFF on Top Bar; drawer toggles (POLARITY / OSC RING / ANTI-PHASE / UI SOUNDS / REDUCED MOTION)
    // keep a crisp recessed capsule so OFF state remains unmistakable and clickable on both dark & light themes.
    if (isOn || isBinaryDrawerToggle || isCapsuleToggle || shouldDrawButtonAsHighlighted || shouldDrawButtonAsDown)
    {
        auto fill = isOn ? (isSubtleToggle
                                ? (dark ? juce::Colours::white.withAlpha (0.08f) : palette.border.withAlpha (0.20f))
                                : palette.accent.withAlpha (dark ? 0.18f : 0.16f))
                         : (shouldDrawButtonAsHighlighted
                                ? (dark ? juce::Colours::white.withAlpha (0.08f) : palette.border.withAlpha (0.16f))
                                : (dark ? juce::Colour (0x88080b10) : palette.readout.withAlpha (0.92f)));
        if (! enabled)
            fill = fill.withMultipliedAlpha (0.45f);
        else if (shouldDrawButtonAsDown)
            fill = fill.withMultipliedAlpha (1.25f);

        g.setColour (fill);
        g.fillRoundedRectangle (bounds, 6.0f);

        const auto borderCol = isOn
                                   ? (isSubtleToggle
                                          ? (dark ? juce::Colours::white.withAlpha (0.14f) : palette.border.withAlpha (0.50f))
                                          : palette.accent.withAlpha (0.78f))
                                   : (dark ? juce::Colours::white.withAlpha (shouldDrawButtonAsHighlighted ? 0.16f : 0.10f)
                                           : palette.border.withAlpha (shouldDrawButtonAsHighlighted ? 0.58f : 0.42f));
        g.setColour (enabled ? borderCol : borderCol.withMultipliedAlpha (0.45f));
        g.drawRoundedRectangle (bounds, 6.0f, (isOn && ! isSubtleToggle) ? 1.15f : 1.0f);
    }

    // Show glowing LED dot ONLY when toggled ON (keeps inactive Top Bar pills calm and uncluttered)
    const bool showDot = isOn;
    if (showDot)
    {
        const float dotR = 2.6f;
        const float dotX = bounds.getX() + 9.0f;
        const float dotY = bounds.getCentreY();
        if (! isSubtleToggle)
        {
            g.setColour (palette.accent.withAlpha (0.20f));
            g.fillEllipse (dotX - dotR * 1.8f, dotY - dotR * 1.8f, dotR * 3.6f, dotR * 3.6f);
        }
        g.setColour (isSubtleToggle ? palette.accent.withAlpha (0.85f) : palette.accent);
        g.fillEllipse (dotX - dotR, dotY - dotR, dotR * 2.0f, dotR * 2.0f);
    }

    const auto textArea = (showDot ? bounds.withTrimmedLeft (15.0f).withTrimmedRight (5.0f)
                                   : bounds.reduced (5.0f, 0.0f))
                              .translated (0.0f, shouldDrawButtonAsDown ? 0.5f : 0.0f);
    const auto caption = isBinaryDrawerToggle
                             ? juce::String (isOn ? "ON" : "OFF")
                             : button.getButtonText().toUpperCase();
    g.setColour (isOn ? palette.text : palette.secondary);
    if (! enabled)
        g.setOpacity (0.45f);
    auto font = shrinkingFont (caption, juce::jlimit (10.0f, 10.8f, bounds.getHeight() * 0.39f),
                               juce::Font::bold, textArea.getWidth());
    font.setExtraKerningFactor (0.06f);
    g.setFont (font);
    g.drawText (caption, textArea, juce::Justification::centred, true);

    if (button.hasKeyboardFocus (false))
    {
        g.setColour (palette.accent);
        g.drawRoundedRectangle (bounds.expanded (1.0f), 7.0f, 2.0f);
    }
}

juce::Font MixBoxLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    const auto height = juce::jlimit (10.5f, 12.2f, static_cast<float> (box.getHeight()) * 0.48f);
    return j37panel::panelFont (height);
}

juce::Font MixBoxLookAndFeel::getPopupMenuFont()
{
    return j37panel::panelFont (12.0f);
}

void MixBoxLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    const auto inset = comboTextInset (box.getHeight(), panelHeight);
    const auto swatchInset = box.getComponentID() == "mibox.tape_stock" ? 11 : 0;
    const auto glyphInset = modelGlyphTileFor (box) >= 0 ? 22 : 0;
    const auto textWidth = juce::jmax (0, box.getWidth() - 30 - swatchInset - glyphInset);
    label.setBounds (inset + swatchInset + glyphInset, 1, textWidth, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void MixBoxLookAndFeel::drawComboBox (juce::Graphics& g,
                                      int width, int height,
                                      bool isButtonDown,
                                      int, int, int, int,
                                      juce::ComboBox& box)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f,
                                                 static_cast<float> (width),
                                                 static_cast<float> (height)).reduced (0.5f);

    g.setColour (isButtonDown ? palette.readout.brighter (0.08f)
                              : palette.readout.withAlpha (isDarkTheme() ? 0.68f : 0.90f));
    g.fillRoundedRectangle (bounds, 6.0f);

    const bool focused = box.hasKeyboardFocus (false);
    g.setColour (focused
                     ? palette.accent
                     : (isDarkTheme() ? juce::Colours::white.withAlpha (0.09f)
                                      : palette.border.withAlpha (0.45f)));
    g.drawRoundedRectangle (bounds, 6.0f, focused ? 2.0f : 1.0f);

    const auto caretCentre = juce::Point<float> (bounds.getRight() - 9.0f, bounds.getCentreY());
    g.setColour (isDarkTheme() ? palette.secondary.brighter (0.15f) : palette.secondary);
    g.drawLine (caretCentre.x - 3.2f, caretCentre.y - 1.6f,
                caretCentre.x, caretCentre.y + 1.6f, 1.35f);
    g.drawLine (caretCentre.x, caretCentre.y + 1.6f,
                caretCentre.x + 3.2f, caretCentre.y - 1.6f, 1.35f);

    if (box.getComponentID() == "mibox.tape_stock")
    {
        const auto tile = box.getSelectedId() - 1;
        const auto& atlas = j37panel::assets::cachedImage ("tape_stock_swatches_png");
        if (juce::isPositiveAndBelow (tile, tapeStockCount) && atlas.isValid()
            && atlas.getWidth() >= tapeStockCount * 78 && atlas.getHeight() >= 128)
        {
            // Sleek 4 px rounded vertical studio stock stripe (sampled from the atlas tile)
            const auto sampleCol = atlas.getPixelAt (tile * 78 + 39, 64);
            const auto barR = juce::Rectangle<float> (
                6.0f, 5.0f, 3.5f, juce::jmax (8.0f, static_cast<float> (height) - 10.0f));
            g.setColour (sampleCol.getAlpha() > 20 ? sampleCol : palette.accent);
            g.fillRoundedRectangle (barR, 1.75f);
        }
    }

    const auto modelTile = modelGlyphTileFor (box);
    if (modelTile < 0)
        return;

    const auto& modelAtlas = j37panel::assets::cachedImage ("machine_models_png");
    if (! modelAtlas.isValid() || modelAtlas.getWidth() < 512 || modelAtlas.getHeight() < 512)
        return;

    const auto glyphSize = juce::jmin (18, juce::jmax (12, height / 2));
    const auto left = juce::jlimit (2, 8, height / 6);
    const auto top = juce::jmax (2, (height - glyphSize) / 2);

    g.setColour (paletteForTheme (theme).text.withAlpha (0.85f));
    g.drawImage (modelAtlas, left, top, glyphSize, glyphSize,
                 (modelTile % 8) * 64, (modelTile / 8) * 64, 64, 64, true);
}

void MixBoxLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    const auto ink = label.findColour (juce::Label::textColourId);
    const auto isSliderValue = dynamic_cast<juce::Slider*> (label.getParentComponent()) != nullptr;

    auto face = label.getFont();
    if (auto* box = dynamic_cast<juce::ComboBox*> (label.getParentComponent()))
        face = j37panel::shrinkingFont (label.getText(), getComboBoxFont (*box).getHeight(),
                                        juce::Font::plain,
                                        static_cast<float> (label.getWidth()));

    // Unified crisp sans family with tabular numerals (tnum) for zero numeric jitter
    if (isSliderValue)
    {
        const float targetH = juce::jlimit (10.5f, 12.2f, static_cast<float> (label.getHeight()) * 0.68f);
        auto nf = j37panel::numericFont (targetH, juce::Font::plain);
        const float w = juce::GlyphArrangement::getStringWidth (nf, label.getText());
        const float avail = static_cast<float> (juce::jmax (1, label.getWidth() - 2));
        if (w > avail && w > 0.0f)
            nf = j37panel::numericFont (juce::jmax (9.0f, targetH * (avail / w)), juce::Font::plain);
        g.setFont (nf);
    }
    else
    {
        if (dynamic_cast<juce::ComboBox*> (label.getParentComponent()) == nullptr)
            face.setExtraKerningFactor (0.07f);
        g.setFont (face);
    }

    auto area = label.getLocalBounds().toFloat();

    const auto controlID = label.getComponentID();
    int controlIndex = -1;
    if (controlID.isNotEmpty())
    {
        for (int i = 0; i < static_cast<int> (controlCount); ++i)
            if (controlID == j37panel::controlSpecs[static_cast<std::size_t> (i)].id)
            {
                controlIndex = i;
                break;
            }
    }
    if (controlIndex >= 0 && area.getHeight() >= 22.0f)
    {
        const auto& glyphs = j37panel::assets::cachedImage ("parameter_glyphs_png");
        constexpr int atlasColumns = 8;
        constexpr int tileSize = 64;
        const auto tileCount = glyphs.isValid() && glyphs.getWidth() % tileSize == 0
                                       && glyphs.getHeight() % tileSize == 0
                                   ? (glyphs.getWidth() / tileSize) * (glyphs.getHeight() / tileSize)
                                   : 0;
        if (controlIndex < tileCount)
        {
            const auto glyphSide = juce::jlimit (11.0f, 14.0f, area.getHeight() - 2.0f);
            if (area.getWidth() >= glyphSide + 14.0f)
            {
                const auto& font = g.getCurrentFont();
                const auto textWidth = juce::GlyphArrangement::getStringWidth (font, label.getText());
                const auto blockWidth = glyphSide + 3.0f + textWidth;
                const auto centred = label.getJustificationType()
                                         .testFlags (juce::Justification::horizontallyCentred);
                const auto blockLeft = centred
                                           ? juce::jmax (area.getX(), area.getCentreX() - blockWidth * 0.5f)
                                           : area.getX() + 1.0f;

                g.setColour (ink.withAlpha (ink.getAlpha() * (label.isEnabled() ? 0.8f : 0.35f)));
                g.drawImage (glyphs,
                             juce::roundToInt (blockLeft),
                             juce::roundToInt (area.getY() + (area.getHeight() - glyphSide) * 0.5f),
                             juce::roundToInt (glyphSide), juce::roundToInt (glyphSide),
                             (controlIndex % atlasColumns) * tileSize,
                             (controlIndex / atlasColumns) * tileSize,
                             tileSize, tileSize, true);
                const auto labelRight = area.getRight();
                area.setLeft (static_cast<float> (juce::roundToInt (blockLeft)) + glyphSide + 3.0f);
                if (centred)
                    area.setWidth (juce::jmin (textWidth + 1.0f, labelRight - area.getX()));
            }
        }
    }

    const auto isComboValue
        = dynamic_cast<juce::ComboBox*> (label.getParentComponent()) != nullptr;
    const auto maxLines
        = isComboValue
              ? 1
              : juce::jmax (1, static_cast<int> (area.getHeight() / g.getCurrentFont().getHeight()));

    g.setColour (ink);
    if (! label.isEnabled())
        g.setOpacity (0.45f);

    g.drawFittedText (label.getText(), area.toNearestInt(),
                      label.getJustificationType(), maxLines,
                      label.getMinimumHorizontalScale());
}

void MixBoxLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                              const juce::Colour&,
                                              bool shouldDrawButtonAsHighlighted,
                                              bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = button.getLocalBounds().toFloat().reduced (shouldDrawButtonAsDown ? 1.2f : 0.5f);
    const bool enabled = button.isEnabled();
    const bool isOn = button.getToggleState();
    const bool dark = isDarkTheme();
    const auto cid = button.getComponentID();

    // Custom sculpted hardware button housings
    if (cid == "mibox.btn.ab_toggle")
    {
        g.setColour (dark ? juce::Colour (0xc4080b10) : palette.readout);
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (dark ? juce::Colours::white.withAlpha (0.09f) : palette.border.withAlpha (0.48f));
        g.drawRoundedRectangle (bounds, 6.0f, 1.0f);
        return;
    }

    if (cid == "mibox.btn.copy_ab")
    {
        // Matching subtle recessed hardware capsule right beside [ A | B ]
        g.setColour (shouldDrawButtonAsDown
                         ? (dark ? juce::Colour (0xd805070b) : palette.panel.darker (0.08f))
                         : (shouldDrawButtonAsHighlighted
                                ? (dark ? juce::Colours::white.withAlpha (0.09f) : palette.border.withAlpha (0.16f))
                                : (dark ? juce::Colour (0x98080b10) : palette.readout.withAlpha (0.92f))));
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (dark ? juce::Colours::white.withAlpha (shouldDrawButtonAsHighlighted ? 0.16f : 0.085f)
                          : palette.border.withAlpha (shouldDrawButtonAsHighlighted ? 0.58f : 0.42f));
        g.drawRoundedRectangle (bounds, 6.0f, 1.0f);
        return;
    }

    // Quiet borderless ghost toolbar & transport icon buttons (includes SPINDOWN icon!)
    const bool isGhostToolbar = (cid == "mibox.btn.stop" || cid == "mibox.btn.play"
                                 || cid == "mibox.btn.start" || cid == "mibox.btn.spindown"
                                 || cid == "mibox.btn.settings" || cid == "mibox.btn.undo"
                                 || cid == "mibox.btn.redo" || cid == "mibox.btn.random"
                                 || cid == "mibox.btn.preset_prev" || cid == "mibox.btn.preset_next");
    if (isGhostToolbar && ! isOn && ! shouldDrawButtonAsHighlighted && ! shouldDrawButtonAsDown)
        return;

    // Preset pill gets a sleek recessed dark capsule; module mini-preset pill glows softly when active/open
    const bool isPresetPill = (cid == "mibox.btn.preset_pill");
    const bool isMiniPresetPill = (cid == "mibox.btn.module_preset_pill");
    const bool miniActive = isMiniPresetPill
                            && (static_cast<bool> (button.getProperties().getWithDefault ("mibox_mini_active", false))
                                || static_cast<bool> (button.getProperties().getWithDefault ("mibox_mini_open", false)));
    auto face = (isOn || miniActive)
                    ? palette.accent.withAlpha (dark ? 0.16f : 0.14f)
                    : (isPresetPill
                           ? palette.readout.withAlpha (dark ? 0.65f : 0.96f)
                           : (isMiniPresetPill
                                  ? (dark ? juce::Colour (0x98080b10) : palette.readout.withAlpha (0.94f))
                                  : (dark ? juce::Colours::white.withAlpha (0.045f)
                                          : palette.readout.withAlpha (0.85f))));
    if (! enabled)
        face = face.withMultipliedAlpha (0.45f);
    else if (shouldDrawButtonAsDown)
        face = dark ? face.brighter (0.08f) : face.darker (0.08f);
    else if (shouldDrawButtonAsHighlighted)
        face = dark ? juce::Colours::white.withAlpha (0.09f) : face.darker (0.04f);

    g.setColour (face);
    g.fillRoundedRectangle (bounds, 6.0f);

    const auto borderInk = (isOn || miniActive) ? palette.accent.withAlpha (0.72f)
                                                : (button.hasKeyboardFocus (false)
                                                       ? palette.accent
                                                       : (dark
                                                              ? juce::Colours::white.withAlpha (
                                                                    (isPresetPill || isMiniPresetPill) ? 0.12f : (shouldDrawButtonAsHighlighted ? 0.15f : 0.07f))
                                                              : palette.border.withAlpha (
                                                                    (isPresetPill || isMiniPresetPill) ? 0.50f : (shouldDrawButtonAsHighlighted ? 0.55f : 0.38f))));
    g.setColour (enabled ? borderInk : borderInk.withMultipliedAlpha (0.40f));
    g.drawRoundedRectangle (bounds, 6.0f, (isOn || miniActive) ? 1.15f : 1.0f);
}

void MixBoxLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                        bool shouldDrawButtonAsHighlighted,
                                        bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    const bool dark = isDarkTheme();
    auto colour = button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                             : juce::TextButton::textColourOffId);
    if (! button.isEnabled())
        colour = colour.withMultipliedAlpha (0.45f);
    if (shouldDrawButtonAsHighlighted)
        colour = dark ? colour.brighter (0.12f) : colour.darker (0.12f);
    if (shouldDrawButtonAsDown)
        colour = dark ? colour.darker (0.15f) : colour.darker (0.25f);

    const auto bounds = button.getLocalBounds().toFloat().reduced (4.0f, 1.0f)
                            .translated (0.0f, shouldDrawButtonAsDown ? 0.5f : 0.0f);
    const auto text = button.getButtonText();

    if (! drawStudioButtonIcon (g, button, palette, colour))
    {
        g.setColour (colour);
        auto font = shrinkingFont (text, 10.5f, juce::Font::bold, bounds.getWidth());
        font.setExtraKerningFactor (0.06f);
        g.setFont (font);
        g.drawText (text, bounds, juce::Justification::centred, true);
    }

    if (button.hasKeyboardFocus (false))
    {
        g.setColour (palette.accent);
        g.drawRoundedRectangle (button.getLocalBounds().toFloat().reduced (1.0f), 6.0f, 2.0f);
    }
}

//==============================================================================
//  MixBoxInlineLookAndFeel — recessed inline fields, buttons & switches
//==============================================================================
void MixBoxInlineLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height,
                                            bool isButtonDown,
                                            int, int, int, int,
                                            juce::ComboBox& box)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f,
                                                 static_cast<float> (width),
                                                 static_cast<float> (height)).reduced (0.5f);

    g.setColour (isButtonDown ? palette.readout.brighter (0.06f) : palette.readout);
    g.fillRoundedRectangle (bounds, 6.0f);

    g.setColour (palette.border.withAlpha (0.34f));
    g.drawRoundedRectangle (bounds, 6.0f, 0.9f);

    const auto caretCentre = juce::Point<float> (bounds.getRight() - 9.0f, bounds.getCentreY());
    g.setColour (palette.accent);
    g.drawLine (caretCentre.x - 3.5f, caretCentre.y - 1.8f,
                caretCentre.x, caretCentre.y + 1.8f, 1.4f);
    g.drawLine (caretCentre.x, caretCentre.y + 1.8f,
                caretCentre.x + 3.5f, caretCentre.y - 1.8f, 1.4f);

    if (box.hasKeyboardFocus (false))
    {
        g.setColour (palette.accent);
        g.drawRoundedRectangle (bounds.expanded (0.5f), 6.5f, 1.5f);
    }
}

juce::Font MixBoxInlineLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    const auto height = juce::jlimit (9.5f, 14.0f, static_cast<float> (box.getHeight()) * 0.50f);
    return j37panel::panelFont (height);
}

void MixBoxInlineLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    const auto inset = comboTextInset (box.getHeight(), panelHeight);
    label.setBounds (inset, 1, juce::jmax (0, box.getWidth() - 26), box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (juce::Justification::centredLeft);
}

void MixBoxInlineLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    g.setColour (label.findColour (juce::Label::textColourId));
    g.setFont (label.getFont());

    const auto area = label.getLocalBounds().toFloat();
    if (! label.isEnabled())
        g.setOpacity (0.45f);

    const auto isComboValue
        = dynamic_cast<juce::ComboBox*> (label.getParentComponent()) != nullptr;
    const auto maxLines
        = isComboValue
              ? 1
              : juce::jmax (1, static_cast<int> (area.getHeight() / g.getCurrentFont().getHeight()));

    g.drawFittedText (label.getText(), area.toNearestInt(),
                      label.getJustificationType(), maxLines,
                      label.getMinimumHorizontalScale());
}

juce::Font MixBoxInlineLookAndFeel::getPopupMenuFont()
{
    return j37panel::panelFont (12.0f);
}

void MixBoxInlineLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                                    const juce::Colour&,
                                                    bool shouldDrawButtonAsHighlighted,
                                                    bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = button.getLocalBounds().toFloat().reduced (shouldDrawButtonAsDown ? 1.2f : 0.5f);
    const bool enabled = button.isEnabled();
    const bool isOn = button.getToggleState();
    const bool focused = button.hasKeyboardFocus (false);
    const auto cid = button.getComponentID();

    auto activeAccent = palette.accent;
    if (button.getProperties().contains ("mibox_accent"))
    {
        const auto raw = static_cast<juce::uint32> (
            static_cast<juce::int64> (button.getProperties()["mibox_accent"]));
        if (raw != 0)
            activeAccent = juce::Colour (raw);
    }

    if (cid == "mibox.btn.module_autogain")
    {
        const bool dark = palette.panel.getPerceivedBrightness() < 0.5f;
        const auto cap = button.getLocalBounds().toFloat().reduced (shouldDrawButtonAsDown ? 0.9f : 0.5f);

        // Recessed hardware cavity matching MIX / ST LINK capsules
        g.setColour (dark ? juce::Colour (0xc4080b10) : palette.readout);
        g.fillRoundedRectangle (cap, 6.0f);

        if (enabled && isOn)
        {
            juce::Graphics::ScopedSaveState clipState (g);
            juce::Path clipP;
            clipP.addRoundedRectangle (cap.reduced (1.0f), 5.0f);
            g.reduceClipRegion (clipP);

            juce::ColourGradient onGrad (
                activeAccent.withAlpha (dark ? 0.24f : 0.18f), cap.getX(), 0.0f,
                activeAccent.withAlpha (dark ? 0.10f : 0.07f), cap.getRight(), 0.0f, false);
            g.setGradientFill (onGrad);
            g.fillRect (cap.reduced (1.0f));

            // Subtle accent left-edge highlight anchoring the lit LED
            g.setColour (activeAccent.withAlpha (0.45f));
            g.fillRect (cap.getX() + 1.0f, cap.getY() + 2.0f, 1.5f, cap.getHeight() - 4.0f);
        }
        else if (enabled && shouldDrawButtonAsHighlighted)
        {
            g.setColour (activeAccent.withAlpha (0.06f));
            g.fillRoundedRectangle (cap.reduced (1.0f), 5.0f);
        }

        // Inner recessed top shadow matching MIX / ST LINK
        g.setColour (juce::Colours::black.withAlpha (dark ? 0.35f : 0.08f));
        g.drawHorizontalLine (juce::roundToInt (cap.getY() + 1.0f), cap.getX() + 5.0f, cap.getRight() - 5.0f);

        // Hairline hardware border
        const auto borderCol = ! enabled
                                   ? (dark ? juce::Colours::white.withAlpha (0.07f) : palette.border.withAlpha (0.28f))
                                   : (isOn
                                          ? activeAccent.withAlpha (0.88f)
                                          : (shouldDrawButtonAsHighlighted
                                                 ? activeAccent.withAlpha (0.60f)
                                                 : (dark ? juce::Colours::white.withAlpha (0.10f)
                                                         : palette.border.withAlpha (0.45f))));
        g.setColour (borderCol);
        g.drawRoundedRectangle (cap, 6.0f, isOn ? 1.25f : 1.0f);

        if (focused)
        {
            g.setColour (activeAccent);
            g.drawRoundedRectangle (cap.expanded (0.5f), 6.5f, 2.0f);
        }

        // Hardware LED jewel on the left side of the capsule
        const float cx = cap.getX() + 10.5f;
        const float cy = cap.getCentreY();
        constexpr float ledDia = 5.5f;
        if (isOn && enabled)
        {
            g.setColour (activeAccent.withAlpha (dark ? 0.34f : 0.22f));
            g.fillEllipse (cx - 5.5f, cy - 5.5f, 11.0f, 11.0f);

            g.setColour (activeAccent);
            g.fillEllipse (cx - ledDia * 0.5f, cy - ledDia * 0.5f, ledDia, ledDia);

            g.setColour (juce::Colours::white.withAlpha (0.78f));
            g.fillEllipse (cx - 0.8f - 0.9f, cy - 0.8f - 0.9f, 1.8f, 1.8f);
        }
        else
        {
            g.setColour (dark ? juce::Colour (0xff151a22) : palette.border.withAlpha (0.28f));
            g.fillEllipse (cx - ledDia * 0.5f, cy - ledDia * 0.5f, ledDia, ledDia);
            g.setColour (dark ? juce::Colours::white.withAlpha (0.16f) : palette.border.withAlpha (0.55f));
            g.drawEllipse (cx - ledDia * 0.5f, cy - ledDia * 0.5f, ledDia, ledDia, 0.9f);
        }
        return;
    }

    // Ghost secondary buttons stay quiet and borderless until hovered/active/focused
    const bool isGhost = (cid == "mibox.btn.settings" || cid == "mibox.btn.ghost");
    if (isGhost && ! isOn && ! shouldDrawButtonAsHighlighted && ! shouldDrawButtonAsDown && ! focused)
        return;

    auto face = isOn ? palette.raised.interpolatedWith (activeAccent, 0.22f)
                     : palette.readout.interpolatedWith (palette.raised, 0.32f);

    if (! enabled)
        face = face.interpolatedWith (palette.panel, 0.55f);
    else if (shouldDrawButtonAsDown)
        face = face.darker (0.16f);
    else if (shouldDrawButtonAsHighlighted)
        face = (palette.panel.getPerceivedBrightness() < 0.5f) ? face.brighter (0.10f) : face.darker (0.05f);

    g.setColour (face);
    g.fillRoundedRectangle (bounds, 6.0f);

    if (palette.panel.getPerceivedBrightness() < 0.5f && enabled && ! isGhost)
    {
        g.setColour (juce::Colours::white.withAlpha (isOn ? 0.08f : 0.035f));
        g.drawHorizontalLine (juce::roundToInt (bounds.getY() + 1.0f),
                              bounds.getX() + 5.0f, bounds.getRight() - 5.0f);
    }

    const auto borderInk = isOn ? activeAccent.withAlpha (0.88f)
                                : (focused
                                       ? palette.accent
                                       : palette.border.withAlpha (shouldDrawButtonAsHighlighted ? 0.55f : 0.34f));
    g.setColour (enabled ? borderInk : borderInk.withMultipliedAlpha (0.40f));
    g.drawRoundedRectangle (bounds, 6.0f, focused ? 2.0f : (isOn ? 1.25f : 1.0f));
}

void MixBoxInlineLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                              bool shouldDrawButtonAsHighlighted,
                                              bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    const bool dark = palette.panel.getPerceivedBrightness() < 0.5f;
    const auto bounds = button.getLocalBounds().toFloat().reduced (5.0f, 1.0f)
                            .translated (0.0f, shouldDrawButtonAsDown ? 0.5f : 0.0f);
    const auto text = button.getButtonText();

    auto ink = button.getToggleState() ? palette.text : palette.secondary;
    if (! button.isEnabled())
        ink = ink.withMultipliedAlpha (0.42f);
    if (shouldDrawButtonAsDown)
        ink = dark ? ink.brighter (0.18f) : ink.darker (0.18f);
    else if (shouldDrawButtonAsHighlighted)
        ink = dark ? ink.brighter (0.12f) : ink.darker (0.12f);

    if (button.getComponentID() == "mibox.btn.module_autogain")
    {
        const auto textBounds = button.getLocalBounds().toFloat()
                                    .withTrimmedLeft (17.0f)
                                    .withTrimmedRight (6.0f)
                                    .translated (0.0f, shouldDrawButtonAsDown ? 0.5f : 0.0f);
        auto agFont = shrinkingFont (text, 9.8f, juce::Font::bold, textBounds.getWidth());
        agFont.setExtraKerningFactor (0.06f);
        g.setColour (ink);
        g.setFont (agFont);
        g.drawText (text, textBounds, juce::Justification::centred, true);
        return;
    }

    if (! drawStudioButtonIcon (g, button, palette, ink))
    {
        g.setColour (ink);
        g.setFont (shrinkingFont (text, 10.5f, juce::Font::bold, bounds.getWidth()));
        g.drawText (text, bounds, juce::Justification::centred, true);
    }

    if (button.hasKeyboardFocus (false))
    {
        g.setColour (palette.accent);
        g.drawRoundedRectangle (button.getLocalBounds().toFloat().reduced (1.0f), 6.0f, 2.0f);
    }
}

void MixBoxInlineLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                                bool shouldDrawButtonAsHighlighted,
                                                bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = button.getLocalBounds().toFloat().reduced (shouldDrawButtonAsDown ? 1.2f : 0.5f);
    const bool isOn = button.getToggleState();
    const bool enabled = button.isEnabled();
    const bool focused = button.hasKeyboardFocus (false);

    auto face = isOn ? palette.readout.interpolatedWith (palette.accent, 0.24f)
                     : palette.readout;

    if (! enabled)
        face = face.interpolatedWith (palette.panel, 0.55f);
    else if (shouldDrawButtonAsDown)
        face = face.darker (0.16f);
    else if (shouldDrawButtonAsHighlighted)
        face = (palette.panel.getPerceivedBrightness() < 0.5f) ? face.brighter (0.07f) : face.darker (0.04f);

    g.setColour (face);
    g.fillRoundedRectangle (bounds, 6.0f);

    const auto borderInk = focused ? palette.accent
                                   : (isOn ? palette.accent.withAlpha (0.85f)
                                           : palette.border.withAlpha (0.75f));
    g.setColour (enabled ? borderInk : borderInk.withMultipliedAlpha (0.55f));
    g.drawRoundedRectangle (bounds, 6.0f, focused ? 2.0f : (isOn ? 1.25f : 1.0f));

    const auto lampDiameter = juce::jlimit (6.0f, 9.0f, bounds.getHeight() * 0.28f);
    const auto lampCentre = juce::Point<float> (bounds.getRight() - 11.0f - lampDiameter * 0.5f,
                                                bounds.getCentreY());

    if (isOn)
    {
        g.setColour (palette.accent.withAlpha (0.18f));
        g.fillEllipse (lampCentre.x - lampDiameter * 1.25f,
                       lampCentre.y - lampDiameter * 1.25f,
                       lampDiameter * 2.5f, lampDiameter * 2.5f);
    }

    g.setColour (isOn ? palette.accent : palette.readout.darker (0.45f));
    g.fillEllipse (lampCentre.x - lampDiameter * 0.5f, lampCentre.y - lampDiameter * 0.5f,
                   lampDiameter, lampDiameter);
    g.setColour (palette.knobEdge.withAlpha (isOn ? 0.9f : 0.55f));
    g.drawEllipse (lampCentre.x - lampDiameter * 0.5f, lampCentre.y - lampDiameter * 0.5f,
                   lampDiameter, lampDiameter, 0.8f);

    const auto captionArea = bounds.withTrimmedLeft (10.0f)
                                   .withRight (lampCentre.x - lampDiameter * 1.3f);

    if (captionArea.getWidth() > 6.0f)
    {
        const auto named = button.getButtonText().toUpperCase();
        const auto caption = named.isNotEmpty() ? named : juce::String (isOn ? "ON" : "OFF");
        g.setColour (isOn ? palette.text : palette.secondary);
        g.setFont (shrinkingFont (caption,
                                   juce::jlimit (8.5f, 11.5f, bounds.getHeight() * 0.40f),
                                   juce::Font::bold, captionArea.getWidth()));
        g.drawText (caption, captionArea, juce::Justification::centredLeft, true);
    }
}
