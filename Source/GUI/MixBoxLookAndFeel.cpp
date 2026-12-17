// =============================================================================
//  Mix Box V4 LookAndFeel (P4): flat 270-degree Gauges, crisp V4 pill toggles,
//  fitted combo boxes with model swatches/glyphs, tabular numeric readouts, and
//  the inline form control style.
// =============================================================================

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
            return selected < 6 ? 13 + selected : 19;
        if (id == "mibox.pentode")
            return selected < 4 ? 41 : 12;
        if (id == "mibox.triode")
            return selected < 4 ? 42 : 12;
        if (id == "mibox.transistor")
            return selected < 4 ? 43 : 12;
        if (id == "mibox.transformer")
            return selected < 5 ? 20 + selected : 25;
        if (id == "mibox.digital")
            return selected < 5 ? 26 + selected : 31;
        if (id == "mibox.vinyl")
            return selected < 6 ? 32 + selected : 38;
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
            const float gx = bounds.getX() + 9.0f;
            g.setColour (palette.secondary.withAlpha (0.85f));
            g.drawEllipse (gx - 4.5f, cy - 4.5f, 8.2f, 8.2f, 1.4f);
            g.drawLine (gx + 2.5f, cy + 2.5f, gx + 6.0f, cy + 6.0f, 1.5f);

            auto textArea = bounds.withTrimmedLeft (22.0f);
            if (bounds.getWidth() >= 150.0f)
            {
                const auto tagR = textArea.removeFromRight (42.0f).reduced (0.0f, 4.0f);
                g.setColour (palette.raised.withAlpha (0.90f));
                g.fillRoundedRectangle (tagR, 4.0f);
                g.setColour (palette.border.withAlpha (0.45f));
                g.drawRoundedRectangle (tagR, 4.0f, 0.8f);
                g.setColour (palette.secondary);
                g.setFont (j37panel::panelFont (8.5f, juce::Font::bold));
                g.drawText ("USER", tagR, juce::Justification::centred, false);
                textArea.removeFromRight (6.0f);
            }

            const auto titleFont = shrinkingFont (text, 12.0f, juce::Font::bold,
                                                  juce::jmax (40.0f, textArea.getWidth()));
            const float titleW = juce::jmin (
                textArea.getWidth(),
                juce::GlyphArrangement::getStringWidth (titleFont, text) + 6.0f);
            g.setColour (palette.text);
            g.setFont (titleFont);
            g.drawText (text, textArea.withWidth (titleW), juce::Justification::centredLeft, true);

            // Subtle tag chips right beside the preset name (matching V4 preview!)
            const auto tagsProp = button.getProperties().getWithDefault ("mibox_tags", "").toString();
            if (tagsProp.isNotEmpty() && textArea.getWidth() - titleW > 56.0f)
            {
                auto chips = juce::StringArray::fromTokens (tagsProp, "|", "");
                chips.removeEmptyStrings();
                float chipX = textArea.getX() + titleW + 6.0f;
                const auto chipFont = j37panel::panelFont (9.0f, juce::Font::bold);
                g.setFont (chipFont);
                for (int i = 0; i < juce::jmin (2, chips.size()); ++i)
                {
                    const auto chipText = chips[i].trim();
                    const float cw = juce::GlyphArrangement::getStringWidth (chipFont, chipText) + 12.0f;
                    if (chipX + cw > textArea.getRight() - 4.0f)
                        break;
                    const auto cr = juce::Rectangle<float> (chipX, cy - 8.5f, cw, 17.0f);
                    g.setColour (palette.raised.withAlpha (0.88f));
                    g.fillRoundedRectangle (cr, 4.0f);
                    g.setColour (palette.border.withAlpha (0.35f));
                    g.drawRoundedRectangle (cr, 4.0f, 0.75f);
                    g.setColour (palette.secondary.brighter (0.12f));
                    g.drawText (chipText, cr.toNearestInt(), juce::Justification::centred, false);
                    chipX += cw + 5.0f;
                }
            }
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
    const float availR = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f;
    const float outerR = juce::jlimit (8.0f, 28.0f, availR);
    const bool isMini = outerR < 17.5f;
    const float strokeW = isMini ? 2.6f : juce::jlimit (3.0f, 3.6f, outerR * 0.135f);
    const float innerR = juce::jmax (5.0f, outerR - strokeW - (isMini ? 1.8f : 2.8f));
    const float angle = juce::jmap (sliderPos, 0.0f, 1.0f, rotaryStartAngle, rotaryEndAngle);
    const float screenAngle = angle - juce::MathConstants<float>::halfPi;

    auto accent = palette.accent;
    if (const int principle = principleOf (slider); principle >= 0)
        accent = principleColour (principle, isDarkTheme());

    const bool hovered = slider.isMouseOverOrDragging();
    const bool enabled = slider.isEnabled();
    if (! enabled)
        accent = palette.secondary.withAlpha (0.45f);

    // 270-degree recessed background track arc
    juce::Path trackArc;
    trackArc.addCentredArc (centre.x, centre.y, outerR, outerR, 0.0f,
                            rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (palette.border.withAlpha (enabled ? 0.36f : 0.18f));
    g.strokePath (trackArc, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));

    // Glowing active value arc
    if (sliderPos > 0.001f)
    {
        juce::Path valueArc;
        valueArc.addCentredArc (centre.x, centre.y, outerR, outerR, 0.0f,
                                rotaryStartAngle, angle, true);
        if (enabled)
        {
            g.setColour (accent.withAlpha (hovered ? 0.32f : (isMini ? 0.22f : 0.24f)));
            g.strokePath (valueArc, juce::PathStrokeType (strokeW + (isMini ? 2.4f : 4.0f),
                                                          juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
        }
        g.setColour (hovered ? accent.brighter (0.16f) : accent);
        g.strokePath (valueArc, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
    }

    // Soft cast shadow well beneath sculpted satin-metal cap
    const auto disc = juce::Rectangle<float> (centre.x - innerR, centre.y - innerR,
                                              innerR * 2.0f, innerR * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (isDarkTheme() ? 0.56f : 0.18f));
    g.fillEllipse (disc.translated (0.0f, isMini ? 1.2f : 2.4f));

    // Sculpted satin-graphite cap (rich smooth depth without noisy double rings)
    const auto capTop = isDarkTheme()
                            ? (hovered ? palette.raised.brighter (0.14f) : palette.raised.brighter (0.04f))
                            : (hovered ? palette.knobHighlight.brighter (0.06f) : palette.knobHighlight);
    const auto capBot = isDarkTheme()
                            ? palette.background.darker (0.28f)
                            : palette.knobFace.darker (0.12f);
    juce::ColourGradient capGrad (capTop, disc.getCentreX(), disc.getY(),
                                  capBot, disc.getCentreX(), disc.getBottom(), false);
    g.setGradientFill (capGrad);
    g.fillEllipse (disc);

    // Subtle top specular highlight crescent only (studio overhead rim light)
    juce::Path topRim;
    topRim.addCentredArc (centre.x, centre.y, innerR - 0.5f, innerR - 0.5f, 0.0f,
                          -1.15f, 1.15f, true);
    g.setColour (juce::Colours::white.withAlpha (isDarkTheme() ? 0.18f : 0.42f));
    g.strokePath (topRim, juce::PathStrokeType (1.0f));

    g.setColour (palette.border.withAlpha (hovered ? 0.55f : 0.30f));
    g.drawEllipse (disc, 0.85f);

    // Crisp luminous indicator tick from mid-radius to rim
    const float ptrStart = innerR * (isMini ? 0.30f : 0.42f);
    const float ptrEnd = innerR * 0.88f;
    const float cosA = std::cos (screenAngle);
    const float sinA = std::sin (screenAngle);
    juce::Path ptr;
    ptr.startNewSubPath (centre.x + cosA * ptrStart, centre.y + sinA * ptrStart);
    ptr.lineTo (centre.x + cosA * ptrEnd, centre.y + sinA * ptrEnd);
    g.setColour (enabled ? palette.text.brighter (0.12f) : palette.secondary);
    g.strokePath (ptr, juce::PathStrokeType (isMini ? 1.6f : 2.1f,
                                             juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));

    // 2 px focus-visible ring at 2 px offset (§9.1 & §9.5)
    if (slider.hasKeyboardFocus (false))
    {
        g.setColour (accent);
        g.drawEllipse (disc.expanded (strokeW + 2.5f), 2.0f);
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
            static_cast<float> (width), static_cast<float> (height)).reduced (1.0f);
        g.setColour (palette.readout);
        g.fillRoundedRectangle (r, 4.0f);
        const float fillW = juce::jlimit (0.0f, r.getWidth(), sliderPos - r.getX());
        if (fillW > 1.0f)
        {
            g.setColour (palette.accent.withAlpha (0.35f));
            g.fillRoundedRectangle (r.withWidth (fillW), 4.0f);
        }
        g.setColour (palette.border.withAlpha (0.45f));
        g.drawRoundedRectangle (r, 4.0f, 0.85f);
        return;
    }

    const float cy = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
    const float trackH = 4.0f;
    const float left = static_cast<float> (x) + 6.0f;
    const float right = static_cast<float> (x + width) - 6.0f;
    const float clampedPos = juce::jlimit (left, right, sliderPos);

    g.setColour (palette.border.withAlpha (0.42f));
    g.fillRoundedRectangle (left, cy - trackH * 0.5f, juce::jmax (1.0f, right - left),
                            trackH, trackH * 0.5f);

    if (clampedPos > left + 1.0f)
    {
        g.setColour (palette.accent.withAlpha (0.24f));
        g.fillRoundedRectangle (left, cy - trackH * 0.85f, clampedPos - left,
                                trackH * 1.7f, trackH * 0.85f);
        g.setColour (palette.accent);
        g.fillRoundedRectangle (left, cy - trackH * 0.5f, clampedPos - left,
                                trackH, trackH * 0.5f);
    }

    const float thumbR = slider.isMouseOverOrDragging() ? 6.2f : 5.2f;
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (clampedPos - thumbR, cy - thumbR + 1.0f, thumbR * 2.0f, thumbR * 2.0f);
    g.setColour (palette.text);
    g.fillEllipse (clampedPos - thumbR, cy - thumbR, thumbR * 2.0f, thumbR * 2.0f);
    g.setColour (palette.accent.withAlpha (0.85f));
    g.drawEllipse (clampedPos - thumbR, cy - thumbR, thumbR * 2.0f, thumbR * 2.0f, 1.0f);
}

void MixBoxLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                          bool shouldDrawButtonAsHighlighted,
                                          bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool isOn = button.getToggleState();
    const bool enabled = button.isEnabled();

    auto fill = isOn ? palette.raised.interpolatedWith (palette.accent, 0.24f)
                     : palette.raised;
    if (! enabled)
        fill = fill.interpolatedWith (palette.panel, 0.55f);
    else if (shouldDrawButtonAsDown)
        fill = fill.darker (0.14f);
    else if (shouldDrawButtonAsHighlighted)
        fill = fill.brighter (0.08f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 6.0f);

    const auto borderCol = isOn ? palette.accent.withAlpha (0.85f)
                                : palette.border.withAlpha (shouldDrawButtonAsHighlighted ? 0.85f : 0.55f);
    g.setColour (enabled ? borderCol : borderCol.withMultipliedAlpha (0.5f));
    g.drawRoundedRectangle (bounds, 6.0f, isOn ? 1.25f : 1.0f);

    // Subtle status LED dot on the left
    const float dotR = 3.0f;
    const float dotX = bounds.getX() + 9.0f;
    const float dotY = bounds.getCentreY();
    if (isOn)
    {
        g.setColour (palette.accent.withAlpha (0.24f));
        g.fillEllipse (dotX - dotR * 1.9f, dotY - dotR * 1.9f, dotR * 3.8f, dotR * 3.8f);
    }
    g.setColour (isOn ? palette.accent : palette.secondary.withAlpha (0.45f));
    g.fillEllipse (dotX - dotR, dotY - dotR, dotR * 2.0f, dotR * 2.0f);

    const auto textArea = bounds.withTrimmedLeft (15.0f).withTrimmedRight (5.0f);
    const auto caption = button.getButtonText().toUpperCase();
    g.setColour (isOn ? palette.text : palette.secondary);
    if (! enabled)
        g.setOpacity (0.45f);
    g.setFont (shrinkingFont (caption, juce::jlimit (9.0f, 11.5f, bounds.getHeight() * 0.42f),
                              juce::Font::bold, textArea.getWidth()));
    g.drawText (caption, textArea, juce::Justification::centred, true);

    if (button.hasKeyboardFocus (false))
    {
        g.setColour (palette.accent);
        g.drawRoundedRectangle (bounds.expanded (1.0f), 7.0f, 2.0f);
    }
}

juce::Font MixBoxLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    const auto height = juce::jlimit (10.0f, 15.0f, static_cast<float> (box.getHeight()) * 0.52f);
    return j37panel::panelFont (height);
}

juce::Font MixBoxLookAndFeel::getPopupMenuFont()
{
    return j37panel::panelFont (12.0f);
}

void MixBoxLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    const auto inset = comboTextInset (box.getHeight(), panelHeight);
    const auto swatchInset = box.getComponentID() == "mibox.tape_stock" ? 23 : 0;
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

    g.setColour (isButtonDown ? palette.readout.brighter (0.08f) : palette.readout);
    g.fillRoundedRectangle (bounds, 6.0f);

    g.setColour (palette.border.withAlpha (box.hasKeyboardFocus (false) ? 0.85f : 0.28f));
    g.drawRoundedRectangle (bounds, 6.0f, 0.9f);

    const auto caretCentre = juce::Point<float> (bounds.getRight() - 9.0f, bounds.getCentreY());
    g.setColour (palette.secondary.brighter (0.15f));
    g.drawLine (caretCentre.x - 3.2f, caretCentre.y - 1.6f,
                caretCentre.x, caretCentre.y + 1.6f, 1.35f);
    g.drawLine (caretCentre.x, caretCentre.y + 1.6f,
                caretCentre.x + 3.2f, caretCentre.y - 1.6f, 1.35f);

    if (box.getComponentID() == "mibox.tape_stock")
    {
        const auto tile = box.getSelectedId() - 1;
        const auto& atlas = j37panel::assets::cachedImage ("tape_stock_swatches_png");
        if (juce::isPositiveAndBelow (tile, 13) && atlas.isValid()
            && atlas.getWidth() >= 1014 && atlas.getHeight() >= 128)
        {
            const auto left = juce::jlimit (2, 8, height / 6);
            const auto top = juce::jmax (2, height / 8);
            const auto swatchWidth = juce::jmin (18, juce::jmax (10, height / 2));
            const auto swatchHeight = juce::jmax (1, height - top * 2);
            g.drawImage (atlas, left, top, swatchWidth, swatchHeight,
                         tile * 78, 0, 78, 128, true);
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

    // Unified crisp sans family for both labels and numeric readouts (impeccable/operate.md)
    g.setFont (isSliderValue
                   ? j37panel::panelFont (
                         juce::jlimit (12.0f, 14.0f,
                                       static_cast<float> (label.getHeight()) * 0.78f),
                         juce::Font::plain)
                   : face);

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
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool enabled = button.isEnabled();
    const bool isOn = button.getToggleState();
    const auto cid = button.getComponentID();

    // Ghost borderless icon controls (transport & settings gear) stay calm until hovered/active
    const bool isGhostIcon = (cid == "mibox.btn.stop" || cid == "mibox.btn.play"
                              || cid == "mibox.btn.start" || cid == "mibox.btn.settings");
    if (isGhostIcon && ! isOn && ! shouldDrawButtonAsHighlighted && ! shouldDrawButtonAsDown)
        return;

    auto face = isOn ? palette.raised.interpolatedWith (palette.accent, 0.18f)
                     : (cid == "mibox.btn.preset_pill"
                            ? palette.readout
                            : palette.readout.interpolatedWith (palette.raised, 0.34f));
    if (! enabled)
        face = face.interpolatedWith (palette.panel, 0.55f);
    else if (shouldDrawButtonAsDown)
        face = face.darker (0.15f);
    else if (shouldDrawButtonAsHighlighted)
        face = face.brighter (0.10f);

    g.setColour (face);
    g.fillRoundedRectangle (bounds, 6.0f);

    if (isDarkTheme() && enabled && ! isGhostIcon)
    {
        g.setColour (juce::Colours::white.withAlpha (isOn ? 0.08f : 0.035f));
        g.drawHorizontalLine (juce::roundToInt (bounds.getY() + 1.0f),
                              bounds.getX() + 5.0f, bounds.getRight() - 5.0f);
    }

    const auto borderInk = isOn ? palette.accent.withAlpha (0.85f)
                                : palette.border.withAlpha (button.hasKeyboardFocus (false) ? 0.85f
                                                            : (shouldDrawButtonAsHighlighted ? 0.45f : 0.24f));
    g.setColour (enabled ? borderInk : borderInk.withMultipliedAlpha (0.40f));
    g.drawRoundedRectangle (bounds, 6.0f, isOn ? 1.25f : 0.9f);
}

void MixBoxLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                        bool shouldDrawButtonAsHighlighted,
                                        bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    auto colour = button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                             : juce::TextButton::textColourOffId);
    if (! button.isEnabled())
        colour = colour.withMultipliedAlpha (0.45f);
    if (shouldDrawButtonAsHighlighted)
        colour = colour.brighter (0.12f);
    if (shouldDrawButtonAsDown)
        colour = colour.darker (0.25f);

    const auto bounds = button.getLocalBounds().toFloat().reduced (4.0f, 1.0f);
    const auto text = button.getButtonText();

    if (! drawStudioButtonIcon (g, button, palette, colour))
    {
        g.setColour (colour);
        g.setFont (shrinkingFont (text, 11.0f, juce::Font::bold, bounds.getWidth()));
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
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool enabled = button.isEnabled();
    const bool isOn = button.getToggleState();
    const auto cid = button.getComponentID();

    // Ghost secondary buttons stay quiet and borderless until hovered/active (impeccable restraint)
    const bool isGhost = (cid == "mibox.btn.settings" || cid == "mibox.btn.ghost");
    if (isGhost && ! isOn && ! shouldDrawButtonAsHighlighted && ! shouldDrawButtonAsDown)
        return;

    auto face = isOn ? palette.raised.interpolatedWith (palette.accent, 0.20f)
                     : palette.readout.interpolatedWith (palette.raised, 0.32f);

    if (! enabled)
        face = face.interpolatedWith (palette.panel, 0.55f);
    else if (shouldDrawButtonAsDown)
        face = face.darker (0.16f);
    else if (shouldDrawButtonAsHighlighted)
        face = face.brighter (0.10f);

    g.setColour (face);
    g.fillRoundedRectangle (bounds, 6.0f);

    if (palette.panel.getPerceivedBrightness() < 0.5f && enabled && ! isGhost)
    {
        g.setColour (juce::Colours::white.withAlpha (isOn ? 0.08f : 0.035f));
        g.drawHorizontalLine (juce::roundToInt (bounds.getY() + 1.0f),
                              bounds.getX() + 5.0f, bounds.getRight() - 5.0f);
    }

    const auto borderInk = isOn ? palette.accent.withAlpha (0.85f)
                                : palette.border.withAlpha (button.hasKeyboardFocus (false) ? 0.85f
                                                            : (shouldDrawButtonAsHighlighted ? 0.45f : 0.24f));
    g.setColour (enabled ? borderInk : borderInk.withMultipliedAlpha (0.40f));
    g.drawRoundedRectangle (bounds, 6.0f, isOn ? 1.25f : 0.9f);
}

void MixBoxInlineLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                              bool shouldDrawButtonAsHighlighted,
                                              bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = button.getLocalBounds().toFloat().reduced (5.0f, 1.0f);
    const auto text = button.getButtonText();

    auto ink = button.getToggleState() ? palette.text : palette.secondary;
    if (! button.isEnabled())
        ink = ink.withMultipliedAlpha (0.42f);
    if (shouldDrawButtonAsDown)
        ink = ink.brighter (0.18f);
    else if (shouldDrawButtonAsHighlighted)
        ink = ink.brighter (0.12f);

    if (drawStudioButtonIcon (g, button, palette, ink))
        return;

    g.setColour (ink);
    g.setFont (shrinkingFont (text, 10.5f, juce::Font::bold, bounds.getWidth()));
    g.drawText (text, bounds, juce::Justification::centred, true);
}

void MixBoxInlineLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                                bool shouldDrawButtonAsHighlighted,
                                                bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool isOn = button.getToggleState();
    const bool enabled = button.isEnabled();

    auto face = isOn ? palette.readout.interpolatedWith (palette.accent, 0.24f)
                     : palette.readout;

    if (! enabled)
        face = face.interpolatedWith (palette.panel, 0.55f);
    else if (shouldDrawButtonAsDown)
        face = face.darker (0.16f);
    else if (shouldDrawButtonAsHighlighted)
        face = face.brighter (0.07f);

    g.setColour (face);
    g.fillRoundedRectangle (bounds, 6.0f);

    const auto borderInk = isOn ? palette.accent.withAlpha (0.85f)
                                : palette.border.withAlpha (button.hasKeyboardFocus (false) ? 0.95f : 0.75f);
    g.setColour (enabled ? borderInk : borderInk.withMultipliedAlpha (0.55f));
    g.drawRoundedRectangle (bounds, 6.0f, isOn ? 1.25f : 1.0f);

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
