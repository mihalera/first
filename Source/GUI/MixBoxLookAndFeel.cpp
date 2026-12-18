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
                const auto tagR = textArea.removeFromRight (40.0f).reduced (0.0f, 5.0f);
                g.setColour (juce::Colours::white.withAlpha (0.06f));
                g.fillRoundedRectangle (tagR, 4.0f);
                auto userFont = j37panel::panelFont (9.0f, juce::Font::bold);
                userFont.setExtraKerningFactor (0.08f);
                g.setColour (palette.secondary.withAlpha (0.85f));
                g.setFont (userFont);
                g.drawText ("USER", tagR, juce::Justification::centred, false);
                textArea.removeFromRight (6.0f);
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
                const auto chipFont = j37panel::panelFont (9.5f, juce::Font::plain);
                g.setFont (chipFont);
                for (int i = 0; i < juce::jmin (2, chips.size()); ++i)
                {
                    const auto chipText = chips[i].trim();
                    const float cw = juce::GlyphArrangement::getStringWidth (chipFont, chipText) + 12.0f;
                    if (chipX + cw > textArea.getRight() - 4.0f)
                        break;
                    const auto cr = juce::Rectangle<float> (chipX, cy - 8.0f, cw, 16.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.055f));
                    g.fillRoundedRectangle (cr, 4.0f);
                    g.setColour (palette.secondary.brighter (0.14f));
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

        if (cid == "mibox.btn.spindown")
        {
            // Sleek dark obsidian hardware key matching the PLAY OLED lens:
            // clean centered tracked SPINDOWN + subtle machined bottom status bar (glows amber when held)
            const bool held = button.isDown() || button.getToggleState();
            const auto barCol = held ? juce::Colour (0xfff59e0b) : palette.secondary.withAlpha (0.42f);
            const auto full = button.getLocalBounds().toFloat();

            // Subtle machined horizontal indicator bar near bottom edge
            const float barW = held ? full.getWidth() * 0.56f : 22.0f;
            if (held)
            {
                g.setColour (juce::Colour (0xfff59e0b).withAlpha (0.28f));
                g.fillRoundedRectangle (cx - barW * 0.5f - 2.0f, full.getBottom() - 6.0f,
                                        barW + 4.0f, 4.0f, 2.0f);
            }
            g.setColour (barCol);
            g.fillRoundedRectangle (cx - barW * 0.5f, full.getBottom() - 4.8f, barW, 2.0f, 1.0f);

            auto font = j37panel::panelFont (10.0f, juce::Font::bold);
            font.setExtraKerningFactor (0.10f);
            g.setColour (held ? juce::Colour (0xfffef3c7) : palette.text.withAlpha (0.86f));
            g.setFont (font);
            g.drawText ("SPINDOWN",
                        full.withTrimmedBottom (4.0f).toNearestInt(),
                        juce::Justification::centred, false);
            return true;
        }

        if (cid == "mibox.btn.ab_toggle")
        {
            // Dual-segment recessed hardware [ A | B ] illuminated selector switch
            const int activeSlot = static_cast<int> (button.getProperties().getWithDefault ("mibox_ab_slot", 0));
            const auto full = button.getLocalBounds().toFloat().reduced (2.5f);
            const float halfW = full.getWidth() * 0.5f;
            const auto segA = full.withWidth (halfW);
            const auto segB = full.withTrimmedLeft (halfW);
            const auto activeSeg = (activeSlot == 0) ? segA : segB;

            // Elevated machined cap on active segment + crisp glowing accent bottom bar
            juce::ColourGradient capGrad (
                palette.raised.brighter (0.16f), activeSeg.getX(), activeSeg.getY(),
                palette.panel.darker (0.12f), activeSeg.getX(), activeSeg.getBottom(), false);
            g.setGradientFill (capGrad);
            g.fillRoundedRectangle (activeSeg, 4.5f);
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawRoundedRectangle (activeSeg.reduced (0.4f), 4.5f, 0.75f);

            // Signature accent indicator line at bottom of active slot
            g.setColour (palette.accent);
            g.fillRoundedRectangle (activeSeg.getX() + 5.0f, activeSeg.getBottom() - 2.2f,
                                    activeSeg.getWidth() - 10.0f, 1.8f, 0.9f);

            auto abFont = j37panel::panelFont (10.5f, juce::Font::bold);
            g.setFont (abFont);
            g.setColour (activeSlot == 0 ? palette.text : palette.secondary.withAlpha (0.65f));
            g.drawText ("A", segA.toNearestInt(), juce::Justification::centred, false);
            g.setColour (activeSlot == 1 ? palette.text : palette.secondary.withAlpha (0.65f));
            g.drawText ("B", segB.toNearestInt(), juce::Justification::centred, false);
            return true;
        }

        if (cid == "mibox.btn.copy_ab")
        {
            // Pixel-centered self-explanatory studio transfer control: "COPY -> B" / "COPY -> A"
            const int activeSlot = static_cast<int> (button.getProperties().getWithDefault ("mibox_ab_slot", 0));
            const bool dirty = static_cast<bool> (button.getProperties().getWithDefault ("mibox_ab_dirty", false));
            const auto col = dirty ? palette.text.withAlpha (0.94f) : ink.withAlpha (0.86f);
            auto font = j37panel::panelFont (9.5f, juce::Font::bold);
            font.setExtraKerningFactor (0.05f);
            g.setFont (font);

            const juce::String copyWord = "COPY";
            const juce::String dstChar = (activeSlot == 0) ? "B" : "A";
            const float copyW = juce::GlyphArrangement::getStringWidth (font, copyWord);
            const float dstW = juce::GlyphArrangement::getStringWidth (font, dstChar);
            const float arrowW = 8.0f;
            const float gap = 4.0f;
            const float totalW = copyW + gap + arrowW + gap + dstW;
            const float startX = button.getLocalBounds().toFloat().getCentreX() - totalW * 0.5f;
            const float textTop = button.getLocalBounds().toFloat().getY();
            const float textH = button.getLocalBounds().toFloat().getHeight();

            g.setColour (col);
            g.drawText (copyWord,
                        juce::Rectangle<float> (startX - 1.0f, textTop, copyW + 2.0f, textH).toNearestInt(),
                        juce::Justification::centred, false);

            const float arrowX = startX + copyW + gap;
            g.setColour (dirty ? palette.accent : col.withAlpha (0.72f));
            g.drawLine (arrowX, cy, arrowX + arrowW - 1.0f, cy, 1.25f);
            g.drawLine (arrowX + arrowW - 3.6f, cy - 2.3f, arrowX + arrowW - 0.8f, cy, 1.25f);
            g.drawLine (arrowX + arrowW - 3.6f, cy + 2.3f, arrowX + arrowW - 0.8f, cy, 1.25f);

            const float dstX = arrowX + arrowW + gap;
            g.setColour (dirty ? palette.accent.brighter (0.15f) : col);
            g.drawText (dstChar,
                        juce::Rectangle<float> (dstX - 1.0f, textTop, dstW + 2.0f, textH).toNearestInt(),
                        juce::Justification::centred, false);
            return true;
        }

        if (cid == "mibox.btn.random")
        {
            const auto& diceArt = j37panel::assets::cachedImage ("dice_icon_png");
            const float side = juce::jlimit (17.0f, 21.0f,
                                             juce::jmin (bounds.getWidth(), bounds.getHeight()) - 1.0f);
            const auto dest = juce::Rectangle<float> (
                cx - side * 0.5f, cy - side * 0.5f, side, side);
            if (diceArt.isValid() && diceArt.getWidth() >= 32 && diceArt.getHeight() >= 32)
            {
                g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                g.setColour (ink);
                g.drawImage (diceArt, dest, juce::RectanglePlacement::centred, true);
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
    if (const int principle = principleOf (slider); principle >= 0)
        accent = principleColour (principle, isDarkTheme());

    const bool hovered = slider.isMouseOverOrDragging();
    const bool enabled = slider.isEnabled();
    if (! enabled)
        accent = palette.secondary.withAlpha (0.45f);

    // Precision 11-step radial calibration micro-dots around full hardware knobs
    // (crisp circular dots always stay razor-sharp at 100% DPI unlike diagonal sub-pixel hairlines)
    if (! isMini)
    {
        constexpr int tickCount = 11;
        for (int t = 0; t < tickCount; ++t)
        {
            const float frac = static_cast<float> (t) / static_cast<float> (tickCount - 1);
            const float ta = juce::jmap (frac, 0.0f, 1.0f, rotaryStartAngle, rotaryEndAngle)
                             - juce::MathConstants<float>::halfPi;
            const bool major = (t == 0 || t == 5 || t == 10);
            const float dotDist = outerR + strokeW * 0.5f + 3.0f;
            const float dotR = major ? 1.25f : 0.85f;
            const bool lit = frac <= sliderPos + 0.01f && sliderPos > 0.005f;
            g.setColour (lit ? accent.withAlpha (enabled ? 0.82f : 0.25f)
                             : palette.secondary.withAlpha (major ? 0.45f : 0.22f));
            g.fillEllipse (centre.x + std::cos (ta) * dotDist - dotR,
                           centre.y + std::sin (ta) * dotDist - dotR,
                           dotR * 2.0f, dotR * 2.0f);
        }
    }

    // 270-degree clean recessed track arc (crisp, restrained, legible even at 0.000)
    juce::Path trackArc;
    trackArc.addCentredArc (centre.x, centre.y, outerR, outerR, 0.0f,
                            rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (isDarkTheme() ? juce::Colours::white.withAlpha (enabled ? 0.11f : 0.05f)
                               : palette.border.withAlpha (enabled ? 0.45f : 0.20f));
    g.strokePath (trackArc, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));

    // Surgical precision value arc
    if (sliderPos > 0.001f)
    {
        juce::Path valueArc;
        valueArc.addCentredArc (centre.x, centre.y, outerR, outerR, 0.0f,
                                rotaryStartAngle, angle, true);
        if (enabled)
        {
            g.setColour (accent.withAlpha (hovered ? 0.20f : 0.11f));
            g.strokePath (valueArc, juce::PathStrokeType (strokeW + (isMini ? 1.5f : 2.4f),
                                                          juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
        }
        g.setColour (hovered ? accent.brighter (0.14f) : accent);
        g.strokePath (valueArc, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
    }

    // =========================================================================
    //  Arturia-Style 3D Hardware Potentiometers (ALL knobs: full & mini!)
    //  Front-elevated studio console perspective:
    //    * Wide tapered base skirt stays centered cleanly inside the 270° LED ring.
    //    * Raised top cap lifts slightly upward (-Y) with subtle natural horizontal
    //      camera parallax toward the screen centre (so the top cap ALWAYS stays
    //      inside the wider dark base skirt — never colliding with the LED arc!).
    //    * Deep downward ambient-occlusion contact shadow + dark machined fluted
    //      cylinder body + overhead studio key light + photorealistic brushed cap.
    // =========================================================================
    float nx = 0.0f;
    if (auto* topComp = slider.getTopLevelComponent())
    {
        const auto ed = topComp->getLocalBounds().toFloat();
        if (ed.getWidth() > 10.0f)
        {
            const auto posInEd = topComp->getLocalPoint (&slider, centre.toInt()).toFloat();
            nx = juce::jlimit (-1.0f, 1.0f, (posInEd.x - ed.getCentreX()) / (ed.getWidth() * 0.50f));
        }
    }

    const float baseR = innerR * 0.99f;
    const float topR  = innerR * (isMini ? 0.80f : 0.82f);
    // Keep top cap strictly inside base skirt (max shift < baseR - topR) for true tapered frustum geometry!
    const float shiftX = nx * (isMini ? 1.0f : 2.1f);
    const float shiftY = -(isMini ? 1.3f : 2.3f); // Front-elevated Arturia perspective: lower skirt visible below cap!
    const auto baseCentre = centre;
    const auto topCentre = juce::Point<float> (centre.x + shiftX, centre.y + shiftY);

    const auto baseDisc = juce::Rectangle<float> (baseCentre.x - baseR, baseCentre.y - baseR,
                                                  baseR * 2.0f, baseR * 2.0f);
    const auto topDisc = juce::Rectangle<float> (topCentre.x - topR, topCentre.y - topR,
                                                 topR * 2.0f, topR * 2.0f);

    // 1. Deep multi-layer Arturia ambient occlusion shadow cast downward onto the chassis
    for (int sh = 2; sh >= 0; --sh)
    {
        const float expand = static_cast<float> (sh) * 1.4f + 0.6f;
        const float dropY = (isMini ? 1.8f : 3.2f) + static_cast<float> (sh) * (isMini ? 1.1f : 1.8f);
        const float dropX = -shiftX * 0.35f;
        g.setColour (juce::Colours::black.withAlpha ((isDarkTheme() ? 0.52f : 0.16f) / static_cast<float> (sh + 1)));
        g.fillEllipse (baseDisc.expanded (expand).translated (dropX, dropY));
    }

    // Recessed dark mounting bezel flush with panel
    if (isDarkTheme())
    {
        g.setColour (juce::Colours::black.withAlpha (0.72f));
        g.fillEllipse (baseDisc.expanded (isMini ? 0.8f : 1.3f));
    }

    // 2. Cohesive DARK machined gunmetal tapered cylinder skirt (darker than top rim — never a bright grey saucer!)
    const int slices = isMini ? 6 : 10;
    const auto wallDark = isDarkTheme() ? juce::Colour (0xff090b0f) : palette.knobFace.darker (0.34f);
    const auto wallMid  = isDarkTheme() ? juce::Colour (0xff1a1f28) : palette.knobFace.darker (0.10f);
    const auto wallLit  = isDarkTheme() ? juce::Colour (0xff323946) : palette.knobHighlight.darker (0.06f);

    // Overhead studio light wraps cleanly across the tapered skirt (brightest at upper-inward bevel)
    const float litDirX = -nx * 0.45f - 0.15f;
    const float litDirY = -0.88f;

    for (int s = 0; s < slices; ++s)
    {
        const float t = static_cast<float> (s) / static_cast<float> (slices);
        const float sr = juce::jmap (t, baseR, topR);
        const float sx = baseCentre.x + shiftX * t;
        const float sy = baseCentre.y + shiftY * t;
        const auto sRect = juce::Rectangle<float> (sx - sr, sy - sr, sr * 2.0f, sr * 2.0f);

        const float elev = 0.78f + 0.22f * t;
        juce::ColourGradient wallGrad (
            wallLit.withMultipliedBrightness (elev), sx + litDirX * sr, sy + litDirY * sr,
            wallDark.withMultipliedBrightness (elev), sx - litDirX * sr, sy - litDirY * sr, false);
        wallGrad.addColour (0.45, wallMid.withMultipliedBrightness (elev));
        g.setGradientFill (wallGrad);
        g.fillEllipse (sRect);
    }

    // Precision machined knurl flutes along the visible lower/side tapered skirt (Arturia tactile grip!)
    if (isDarkTheme())
    {
        const int ribCount = isMini ? 18 : 28;
        for (int r = 0; r < ribCount; ++r)
        {
            const float ra = static_cast<float> (r) * (juce::MathConstants<float>::twoPi / static_cast<float> (ribCount));
            const float cosR = std::cos (ra);
            const float sinR = std::sin (ra);
            // Visible lower-front & inward flank of the tapered skirt
            if (sinR > -0.15f)
            {
                const float sheen = (r % 2 == 0) ? 0.11f : 0.04f;
                const float fade = juce::jlimit (0.0f, 1.0f, (sinR + 0.25f) * 0.85f);
                g.setColour (juce::Colours::white.withAlpha (sheen * fade));
                g.drawLine (baseCentre.x + cosR * baseR, baseCentre.y + sinR * baseR,
                            topCentre.x + cosR * topR, topCentre.y + sinR * topR, 0.75f);
            }
        }
        // Subtle dark base rim grounding the knob onto the chassis
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawEllipse (baseDisc.reduced (0.3f), 0.75f);
    }

    // 3. Photorealistic machined 3D aluminum top face on EVERY knob (full & Master Strip mini-knobs!)
    const auto& knobArt = j37panel::assets::cachedImage ("studio_knob_hero_png");
    if (knobArt.isValid() && knobArt.getWidth() >= 64 && knobArt.getHeight() >= 64)
    {
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.setOpacity (enabled ? (hovered ? 1.0f : 0.98f) : 0.52f);
        g.drawImage (knobArt, topDisc.expanded (isMini ? 0.5f : 0.8f), juce::RectanglePlacement::centred, false);
        g.setOpacity (1.0f);

        // Crisp overhead Arturia chamfer catchlight along top edge of the raised cap
        juce::Path capCatchlight;
        capCatchlight.addCentredArc (topCentre.x, topCentre.y, topR - 0.5f, topR - 0.5f, 0.0f,
                                     -1.15f, 1.15f, true);
        g.setColour (juce::Colours::white.withAlpha (isDarkTheme() ? 0.24f : 0.45f));
        g.strokePath (capCatchlight, juce::PathStrokeType (0.9f));

        if (hovered && enabled)
        {
            juce::ColourGradient hoverSheen (
                accent.withAlpha (0.16f), topDisc.getCentreX(), topDisc.getY(),
                juce::Colours::transparentBlack, topDisc.getCentreX(), topDisc.getBottom(), false);
            g.setGradientFill (hoverSheen);
            g.fillEllipse (topDisc);
        }
    }
    else
    {
        juce::ColourGradient capGrad (wallLit, topDisc.getX(), topDisc.getY(),
                                      wallDark, topDisc.getRight(), topDisc.getBottom(), false);
        g.setGradientFill (capGrad);
        g.fillEllipse (topDisc);
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.drawEllipse (topDisc, 0.85f);
    }

    // 4. Tactile physical white/accent indicator bar milled into the raised 3D top face
    const float ptrStart = topR * (isMini ? 0.22f : 0.28f);
    const float ptrEnd = topR * (isMini ? 0.82f : 0.80f);
    const float cosA = std::cos (screenAngle);
    const float sinA = std::sin (screenAngle);
    juce::Path ptr;
    ptr.startNewSubPath (topCentre.x + cosA * ptrStart, topCentre.y + sinA * ptrStart);
    ptr.lineTo (topCentre.x + cosA * ptrEnd, topCentre.y + sinA * ptrEnd);
    g.setColour (juce::Colours::black.withAlpha (0.78f));
    g.strokePath (ptr, juce::PathStrokeType (isMini ? 2.6f : 3.4f,
                                             juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));
    if (enabled)
    {
        g.setColour (accent.withAlpha (isMini ? 0.24f : 0.28f));
        g.strokePath (ptr, juce::PathStrokeType (isMini ? 2.2f : 2.9f,
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }
    g.setColour (enabled ? (hovered ? accent.brighter (0.30f) : juce::Colours::white.withAlpha (0.96f))
                         : palette.secondary);
    g.strokePath (ptr, juce::PathStrokeType (isMini ? 1.5f : 2.0f,
                                             juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));

    // 2 px focus-visible ring at 2 px offset (§9.1 & §9.5)
    if (slider.hasKeyboardFocus (false))
    {
        g.setColour (accent);
        g.drawEllipse (baseDisc.expanded (strokeW + 2.5f), 2.0f);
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

        if (slider.getComponentID() == "mibox.slider.module_mix")
        {
            // Unified recessed dark hardware wet/dry bar capsule matching header ComboBoxes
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
                    palette.accent.withAlpha (0.09f), fillR.getX(), 0.0f,
                    palette.accent.withAlpha (hovered ? 0.34f : 0.25f), fillR.getRight(), 0.0f, false);
                g.setGradientFill (barGrad);
                g.fillRect (fillR);

                // Crisp glowing vertical cursor edge marking exact wet/dry balance
                g.setColour (palette.accent.withAlpha (0.95f));
                g.fillRect (fillR.getRight() - 2.0f, fillR.getY() + 2.0f, 2.0f, fillR.getHeight() - 4.0f);
            }

            // Inner recessed top shadow + sleek border matching J37/15 ips/Master Bus boxes
            g.setColour (juce::Colours::black.withAlpha (isDarkTheme() ? 0.35f : 0.08f));
            g.drawHorizontalLine (juce::roundToInt (r.getY() + 1.0f), r.getX() + 5.0f, r.getRight() - 5.0f);
            g.setColour (hovered ? palette.accent.withAlpha (0.58f)
                                 : (isDarkTheme() ? juce::Colours::white.withAlpha (0.10f)
                                                  : palette.border.withAlpha (0.30f)));
            g.drawRoundedRectangle (r, 6.0f, 0.85f);

            // Tracked "MIX" on left, clean tabular percentage on right
            auto lblFont = j37panel::panelFont (9.5f, juce::Font::bold);
            lblFont.setExtraKerningFactor (0.09f);
            g.setColour (palette.secondary.withAlpha (0.85f));
            g.setFont (lblFont);
            g.drawText ("MIX", r.reduced (8.0f, 0.0f).withWidth (30.0f).toNearestInt(),
                        juce::Justification::centredLeft, false);

            const double val = slider.getValue();
            const juce::String valStr = (std::abs (val - std::round (val)) < 0.05)
                                            ? (juce::String (juce::roundToInt (val)) + "%")
                                            : (juce::String (val, 1) + "%");
            g.setColour (palette.text.withAlpha (0.95f));
            g.setFont (j37panel::panelFont (11.0f, juce::Font::bold));
            g.drawText (valStr, r.reduced (8.0f, 0.0f).toNearestInt(),
                        juce::Justification::centredRight, false);
            return;
        }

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
    const float trackH = 3.0f;
    const float left = static_cast<float> (x) + 5.0f;
    const float right = static_cast<float> (x + width) - 5.0f;
    const float clampedPos = juce::jlimit (left, right, sliderPos);

    g.setColour (isDarkTheme() ? juce::Colours::white.withAlpha (0.12f)
                               : palette.border.withAlpha (0.40f));
    g.fillRoundedRectangle (left, cy - trackH * 0.5f, juce::jmax (1.0f, right - left),
                            trackH, trackH * 0.5f);

    if (clampedPos > left + 1.0f)
    {
        g.setColour (palette.accent);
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
}

void MixBoxLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                          bool shouldDrawButtonAsHighlighted,
                                          bool shouldDrawButtonAsDown)
{
    const auto& palette = paletteForTheme (theme);
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool isOn = button.getToggleState();
    const bool enabled = button.isEnabled();

    const bool isSubtleToggle = button.getButtonText().equalsIgnoreCase ("LEVELS");
    // Quiet ghost toggle when OFF (zero noisy wireframe box!); clean recessed tint when ON/hovered
    if (isOn || shouldDrawButtonAsHighlighted || shouldDrawButtonAsDown)
    {
        auto fill = isOn ? (isSubtleToggle ? juce::Colours::white.withAlpha (isDarkTheme() ? 0.08f : 0.14f)
                                           : palette.accent.withAlpha (0.18f))
                         : juce::Colours::white.withAlpha (isDarkTheme() ? 0.06f : 0.10f);
        if (! enabled)
            fill = fill.withMultipliedAlpha (0.45f);
        else if (shouldDrawButtonAsDown)
            fill = fill.withMultipliedAlpha (1.25f);

        g.setColour (fill);
        g.fillRoundedRectangle (bounds, 6.0f);

        const auto borderCol = isOn ? (isSubtleToggle ? juce::Colours::white.withAlpha (0.12f)
                                                      : palette.accent.withAlpha (0.72f))
                                    : juce::Colours::white.withAlpha (0.10f);
        g.setColour (enabled ? borderCol : borderCol.withMultipliedAlpha (0.45f));
        g.drawRoundedRectangle (bounds, 6.0f, (isOn && ! isSubtleToggle) ? 1.1f : 0.85f);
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
        g.setColour (isSubtleToggle ? palette.accent.withAlpha (0.78f) : palette.accent);
        g.fillEllipse (dotX - dotR, dotY - dotR, dotR * 2.0f, dotR * 2.0f);
    }

    const auto textArea = showDot ? bounds.withTrimmedLeft (15.0f).withTrimmedRight (5.0f)
                                  : bounds.reduced (5.0f, 0.0f);
    const auto caption = button.getButtonText().toUpperCase();
    g.setColour (isOn ? palette.text : palette.secondary.withAlpha (0.85f));
    if (! enabled)
        g.setOpacity (0.45f);
    auto font = shrinkingFont (caption, juce::jlimit (9.5f, 10.6f, bounds.getHeight() * 0.39f),
                               juce::Font::bold, textArea.getWidth());
    font.setExtraKerningFactor (0.07f);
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

    g.setColour (box.hasKeyboardFocus (false)
                     ? palette.accent.withAlpha (0.85f)
                     : (isDarkTheme() ? juce::Colours::white.withAlpha (0.10f)
                                      : palette.border.withAlpha (0.28f)));
    g.drawRoundedRectangle (bounds, 6.0f, 0.85f);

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

    // Unified crisp sans family: subtle wide tracking on uppercase parameter captions,
    // calm refined 11.5-12 px numeric readouts (never larger or louder than module titles!)
    if (isSliderValue)
    {
        g.setFont (j37panel::panelFont (
            juce::jlimit (11.0f, 12.2f, static_cast<float> (label.getHeight()) * 0.68f),
            juce::Font::plain));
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
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool enabled = button.isEnabled();
    const bool isOn = button.getToggleState();
    const auto cid = button.getComponentID();

    // Custom sculpted hardware button housings
    if (cid == "mibox.btn.ab_toggle")
    {
        g.setColour (isDarkTheme() ? juce::Colour (0xc4080b10) : palette.readout);
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (juce::Colours::white.withAlpha (isDarkTheme() ? 0.09f : 0.22f));
        g.drawRoundedRectangle (bounds, 6.0f, 0.85f);
        return;
    }

    if (cid == "mibox.btn.spindown")
    {
        // Sleek dark obsidian recessed hardware key matching the PLAY OLED lens right beside it
        const bool held = shouldDrawButtonAsDown || isOn;
        g.setColour (held ? juce::Colour (0xd82b1808)
                          : (isDarkTheme() ? juce::Colour (0xd4080b10) : palette.readout.darker (0.06f)));
        g.fillRoundedRectangle (bounds, 6.0f);

        g.setColour (juce::Colours::black.withAlpha (isDarkTheme() ? 0.40f : 0.08f));
        g.drawHorizontalLine (juce::roundToInt (bounds.getY() + 1.0f),
                              bounds.getX() + 5.0f, bounds.getRight() - 5.0f);
        g.setColour (held ? juce::Colour (0xfff59e0b).withAlpha (0.80f)
                          : juce::Colours::white.withAlpha (shouldDrawButtonAsHighlighted ? 0.16f : 0.09f));
        g.drawRoundedRectangle (bounds, 6.0f, held ? 1.1f : 0.85f);
        return;
    }

    if (cid == "mibox.btn.copy_ab")
    {
        // Matching subtle recessed hardware capsule right beside [ A | B ]
        g.setColour (shouldDrawButtonAsHighlighted
                         ? juce::Colours::white.withAlpha (isDarkTheme() ? 0.09f : 0.12f)
                         : (isDarkTheme() ? juce::Colour (0x98080b10) : palette.readout.withAlpha (0.85f)));
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (juce::Colours::white.withAlpha (shouldDrawButtonAsHighlighted ? 0.15f : 0.08f));
        g.drawRoundedRectangle (bounds, 6.0f, 0.85f);
        return;
    }

    // Quiet borderless ghost toolbar & transport buttons (deletes redundant wireframe boxes!)
    const bool isGhostToolbar = (cid == "mibox.btn.stop" || cid == "mibox.btn.play"
                                 || cid == "mibox.btn.start" || cid == "mibox.btn.settings"
                                 || cid == "mibox.btn.undo" || cid == "mibox.btn.redo"
                                 || cid == "mibox.btn.random");
    if (isGhostToolbar && ! isOn && ! shouldDrawButtonAsHighlighted && ! shouldDrawButtonAsDown)
        return;

    // Preset pill gets a sleek recessed dark capsule; other idle buttons stay whisper-quiet
    const bool isPresetPill = (cid == "mibox.btn.preset_pill");
    auto face = isOn ? palette.accent.withAlpha (0.18f)
                     : (isPresetPill ? palette.readout.withAlpha (isDarkTheme() ? 0.65f : 0.90f)
                                     : juce::Colours::white.withAlpha (isDarkTheme() ? 0.045f : 0.08f));
    if (! enabled)
        face = face.withMultipliedAlpha (0.45f);
    else if (shouldDrawButtonAsDown)
        face = face.brighter (0.08f);
    else if (shouldDrawButtonAsHighlighted)
        face = isDarkTheme() ? juce::Colours::white.withAlpha (0.09f) : face.darker (0.05f);

    g.setColour (face);
    g.fillRoundedRectangle (bounds, 6.0f);

    const auto borderInk = isOn ? palette.accent.withAlpha (0.75f)
                                : (button.hasKeyboardFocus (false)
                                       ? palette.accent.withAlpha (0.85f)
                                       : (isPresetPill
                                              ? juce::Colours::white.withAlpha (isDarkTheme() ? 0.10f : 0.22f)
                                              : juce::Colours::white.withAlpha (
                                                    shouldDrawButtonAsHighlighted ? 0.14f : 0.06f)));
    g.setColour (enabled ? borderInk : borderInk.withMultipliedAlpha (0.40f));
    g.drawRoundedRectangle (bounds, 6.0f, isOn ? 1.15f : 0.85f);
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
