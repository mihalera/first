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
                                                 static_cast<float> (height)).reduced (4.0f);

    const auto centre = bounds.getCentre();
    const float outerR = juce::jmax (8.0f, juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 3.0f);
    const float strokeW = juce::jlimit (2.6f, 4.4f, outerR * 0.16f);
    const float innerR = juce::jmax (4.0f, outerR - strokeW - 2.0f);
    const float angle = juce::jmap (sliderPos, 0.0f, 1.0f, rotaryStartAngle, rotaryEndAngle);
    const float screenAngle = angle - juce::MathConstants<float>::halfPi;

    auto accent = palette.accent;
    if (const int principle = principleOf (slider); principle >= 0)
        accent = principleColour (principle, isDarkTheme());

    const bool hovered = slider.isMouseOverOrDragging();
    const bool enabled = slider.isEnabled();
    if (! enabled)
        accent = palette.secondary.withAlpha (0.45f);

    // 270-degree background track arc
    juce::Path trackArc;
    trackArc.addCentredArc (centre.x, centre.y, outerR, outerR, 0.0f,
                            rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (palette.border.withAlpha (enabled ? 0.55f : 0.25f));
    g.strokePath (trackArc, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));

    // Active value arc
    if (sliderPos > 0.001f)
    {
        juce::Path valueArc;
        valueArc.addCentredArc (centre.x, centre.y, outerR, outerR, 0.0f,
                                rotaryStartAngle, angle, true);
        g.setColour (hovered ? accent.brighter (0.18f) : accent);
        g.strokePath (valueArc, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
    }

    // Flat inner disc
    const auto disc = juce::Rectangle<float> (centre.x - innerR, centre.y - innerR,
                                              innerR * 2.0f, innerR * 2.0f);
    g.setColour (hovered ? palette.raised.brighter (0.08f) : palette.raised);
    g.fillEllipse (disc);
    g.setColour (palette.border.withAlpha (hovered ? 0.85f : 0.50f));
    g.drawEllipse (disc, 1.0f);

    // Radial pointer
    const float ptrStart = innerR * 0.25f;
    const float ptrEnd = innerR * 0.86f;
    const float cosA = std::cos (screenAngle);
    const float sinA = std::sin (screenAngle);
    g.setColour (enabled ? palette.text : palette.secondary);
    g.drawLine (centre.x + cosA * ptrStart, centre.y + sinA * ptrStart,
                centre.x + cosA * ptrEnd, centre.y + sinA * ptrEnd,
                juce::jlimit (1.6f, 2.4f, strokeW * 0.55f));

    // 2 px focus-visible ring at 2 px offset (§9.1 & §9.5)
    if (slider.hasKeyboardFocus (false))
    {
        g.setColour (accent);
        g.drawEllipse (bounds.expanded (1.0f), 2.0f);
    }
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
                                      int buttonX, int buttonY,
                                      int buttonW, int buttonH,
                                      juce::ComboBox& box)
{
    juce::LookAndFeel_V4::drawComboBox (g, width, height, isButtonDown, buttonX, buttonY,
                                        buttonW, buttonH, box);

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

    g.setFont (isSliderValue
                   ? juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                                    juce::jlimit (11.0f, 13.5f,
                                                                  static_cast<float> (label.getHeight()) * 0.85f),
                                                    juce::Font::plain))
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
    if (controlIndex >= 0)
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

    g.setColour (colour);
    g.setFont (shrinkingFont (text, 11.5f, juce::Font::bold, bounds.getWidth()));
    g.drawText (text, bounds, juce::Justification::centred, true);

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

    g.setColour (palette.border.withAlpha (0.80f));
    g.drawRoundedRectangle (bounds, 6.0f, 1.0f);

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
        ink = ink.withMultipliedAlpha (0.45f);
    if (shouldDrawButtonAsDown)
        ink = ink.brighter (0.18f);
    else if (shouldDrawButtonAsHighlighted)
        ink = ink.brighter (0.10f);

    g.setColour (ink);
    g.setFont (shrinkingFont (text, 11.0f, juce::Font::bold, bounds.getWidth()));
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
