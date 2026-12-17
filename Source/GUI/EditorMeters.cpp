// =============================================================================
//  The panel's meters.
//
//  The input and output loudness meters, the two glue stages' compressor
//  meters, and the MIX bar that shows what each of the nine principles is
//  contributing. Moved out of PluginEditor.cpp whole, prose and all: they are
//  three component classes the editor declares, and none of them is part of
//  building the panel.
// =============================================================================

#include "PluginEditor.h"
#include <cmath>
#include <chrono>
#include <utility>
#include "GUI/PanelPaint.h"
#include "GUI/PanelAssets.h"
#include "GUI/PanelTabs.h"
#include "GUI/PanelText.h"
#include "GUI/PanelTranslations.h"

// The panel's own tables and palette names, said unqualified below as they
// were said in PluginEditor.cpp:
using j37panel::formatDb;
using j37panel::paletteFor;
using j37panel::principleColour;
using j37panel::shrinkingFont;

void FirstAudioProcessorEditor::PresetArtworkBadge::paint (juce::Graphics& g)
{
    const auto& palette = paletteFor (false);
    const auto bounds = getLocalBounds().toFloat();

    if (bounds.isEmpty())
        return;

    g.setColour (palette.raised);
    g.fillRoundedRectangle (bounds, 3.0f);

    const auto& atlas = j37panel::assets::cachedImage ("factory_preset_art_png");
    const auto index = processor.getLastPresetIndex();
    const auto tiles = atlas.isValid() && atlas.getHeight() == 64 && atlas.getWidth() % 64 == 0
                         ? atlas.getWidth() / 64 : 0;

    if (index >= 0 && index < tiles)
    {
        g.drawImage (atlas, juce::roundToInt (bounds.getX()), juce::roundToInt (bounds.getY()),
                     juce::roundToInt (bounds.getWidth()), juce::roundToInt (bounds.getHeight()),
                     index * 64, 0, 64, 64, false);
    }
    else
    {
        const auto& brand = j37panel::assets::cachedImage ("brand_mark_png");
        if (brand.isValid())
        {
            g.drawImageWithin (brand, getLocalBounds().getX() + 2, getLocalBounds().getY() + 2,
                               juce::jmax (1, getWidth() - 4), juce::jmax (1, getHeight() - 4),
                               juce::RectanglePlacement::centred, false);
        }
        else
        {
            const auto reel = bounds.reduced (4.0f);
            g.setColour (palette.accent);
            g.drawEllipse (reel, 1.5f);
            g.drawEllipse (reel.reduced (reel.getWidth() * 0.28f), 1.0f);
            g.fillEllipse (reel.getCentreX() - 1.2f, reel.getCentreY() - 1.2f, 2.4f, 2.4f);
        }
    }

    // The preset's category glyph, read from the live instrument profile: Master
    // Bus -> mixing, Vocal -> vocals, Bass -> bass, Guitar -> guitar, Piano -> keys,
    // Drums -> drums. Drawn as a small chip in the corner so it does not fight the
    // preset artwork. The atlas's remaining two categories are reserved for a
    // future explicit preset-category field.
    const auto &categoryAtlas = j37panel::assets::cachedImage("preset_categories_png");
    if (categoryAtlas.isValid() && categoryAtlas.getWidth() >= 512 && categoryAtlas.getHeight() >= 64)
    {
        const auto *instrumentValue = processor.parameters.getRawParameterValue("instrument");
        const auto instrument = instrumentValue != nullptr
                                    ? juce::jlimit(0, 5, juce::roundToInt(instrumentValue->load()))
                                    : 0;
        constexpr int categoryTile[] = { 0, 3, 4, 5, 6, 2 };
        const auto tile = categoryTile[instrument];
        const auto chip = juce::jlimit(8.0f, 14.0f, bounds.getWidth() * 0.28f);
        const auto chipRect = juce::Rectangle<float>(bounds.getRight() - chip - 2.0f,
                                                     bounds.getBottom() - chip - 2.0f,
                                                     chip, chip);
        g.setColour(palette.raised.darker(0.2f).withAlpha(0.85f));
        g.fillRoundedRectangle(chipRect, 2.0f);
        g.setColour(palette.text.withAlpha(0.9f));
        g.drawImage(categoryAtlas,
                    juce::roundToInt(chipRect.getX()), juce::roundToInt(chipRect.getY()),
                    juce::roundToInt(chipRect.getWidth()), juce::roundToInt(chipRect.getHeight()),
                    tile * 64, 0, 64, 64, true);
    }

    g.setColour (palette.border.withAlpha (0.9f));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 3.0f, 0.75f);
}

//==============================================================================
FirstAudioProcessorEditor::LevelMeter::LevelMeter (juce::String meterTitle, juce::String meterSubtitle)
    : title (std::move (meterTitle)), subtitle (std::move (meterSubtitle))
{
    setOpaque (false);
}

void FirstAudioProcessorEditor::LevelMeter::setActive (bool shouldBeActive)
{
    if (active == shouldBeActive)
        return;

    active = shouldBeActive;

    // On re-entry the first frame uses the nominal 60 Hz interval rather than the
    // time the meter spent frozen; otherwise a covered panel would make every
    // needle jump forward by the length of the cover period.
    if (active)
    {
        lastUpdate = {};
        repaint();
    }
}

void FirstAudioProcessorEditor::LevelMeter::setLoudness (float peakDbIn, float rmsDbIn,
                                                        float lufsIn, float vuDbIn,
                                                        float combinedDbIn, bool clippingIn)
{
    if (! active)
        return;

    using Clock = std::chrono::steady_clock;
    const auto now = Clock::now();
    const auto frameSeconds = lastUpdate == Clock::time_point {}
                                ? 1.0f / 60.0f
                                : juce::jlimit (0.0f, 0.25f,
                                    std::chrono::duration<float> (now - lastUpdate).count());
    lastUpdate = now;
    constexpr float floorDb = -70.0f;

    peakDb = juce::jlimit (floorDb, 6.0f, peakDbIn);
    rmsDb = juce::jlimit (floorDb, 6.0f, rmsDbIn);
    lufs = juce::jlimit (floorDb, 6.0f, lufsIn);
    vuDb = juce::jlimit (floorDb, 6.0f, vuDbIn);
    combinedDb = juce::jlimit (floorDb, 6.0f, combinedDbIn);
    clipping = clippingIn;

    // Each view gets a ballistic matched to what it represents: the combined reading and
    // the RMS rise quickly and fall slowly, the VU is left slow because that is its whole
    // point, and the K-weighted LUFS is already time-averaged in the DSP.
    //
    // Re-tuned after the "meters look crooked" report: the raw DSP values arrive at
    // 30 Hz with block-to-block jitter of several dB, which made the numbers twitch in
    // a lopsided way. Each rise/fall pair is now an order of magnitude apart (a clean
    // exponential envelope shape) and the RMS/LUFS rows share the same rise so the
    // two "honest average" rows move as one steady pair.
    const auto smoothTowards = [frameSeconds] (float current, float target,
                                                float riseSeconds, float fallSeconds)
    {
        const auto timeConstant = target > current ? riseSeconds : fallSeconds;
        const auto coefficient = timeConstant > 0.0f
                                   ? 1.0f - std::exp (-frameSeconds / timeConstant)
                                   : 1.0f;
        return current + (target - current) * coefficient;
    };

    displayedRms = smoothTowards (displayedRms, rmsDb, 0.045f, 0.20f);
    displayedLufs = smoothTowards (displayedLufs, lufs, 0.045f, 0.25f);
    displayedVu = smoothTowards (displayedVu, vuDb, 0.20f, 0.40f);
    displayedCombined = smoothTowards (displayedCombined, combinedDb, 0.07f, 0.30f);

    // Peak hold, so a fast transient stays readable instead of flashing past.
    if (peakDb >= peakHoldDb)
    {
        peakHoldDb = peakDb;
        peakHoldTime = 0.65f;
    }
    else if (peakHoldTime > 0.0f)
    {
        peakHoldTime = juce::jmax (0.0f, peakHoldTime - frameSeconds);
    }
    else
    {
        constexpr float releaseSeconds = 0.35f;
        const auto coefficient = 1.0f - std::exp (-frameSeconds / releaseSeconds);
        peakHoldDb += (peakDb - peakHoldDb) * coefficient;
    }

    repaint();
}

float FirstAudioProcessorEditor::LevelMeter::textScaleForWidth (int width)
{
    // A local text scale derived from the meter's own size (not from the display), so
    // the labels grow with the dial instead of staying at a fixed 8-10 px and becoming
    // unreadable in a large cell or oversized in a small one.
    return juce::jlimit (0.90f, 1.6f, static_cast<float> (width) / 175.0f);
}

int FirstAudioProcessorEditor::LevelMeter::preferredHeightForWidth (int width)
{
    const auto textScale = textScaleForWidth (width);
    const auto titleHeight = juce::roundToInt (18.0f * textScale);
    const auto topBlock = titleHeight + juce::roundToInt (6.0f * textScale);
    const auto rowHeight = juce::jlimit (11, 20, juce::roundToInt (13.0f * textScale));
    const auto cellWidth = static_cast<float> (juce::jmax (1, width - 4));
    const auto radius = juce::jmax (8.0f, cellWidth * 0.5f - 10.0f);

    //  The dial card is (radius + 24) tall, and paint() gives the face 2 px of air
    //  above it; the rows start 4 px below the card and the meter ends 3 px below them.
    //  The radius here is the WIDTH-derived one on purpose: that is what paint() draws
    //  once the face has this height, because its vertical guard only bites on a face
    //  shorter than the card (see the radius note in paint()).
    return topBlock + juce::roundToInt (radius) + 26 + 4 + rowHeight * 5 + 3;
}

void FirstAudioProcessorEditor::LevelMeter::paint (juce::Graphics& g)
{
    const auto& palette = paletteFor (darkTheme);
    const auto bounds = getLocalBounds().toFloat().reduced (2.0f);

    const auto textScale = textScaleForWidth (getWidth());

    // The title and subtitle get two NON-OVERLAPPING bands carved out of one
    // proportional top block. The old code removed 20*scale for the title, then
    // removed 32*scale and trimmed 18*scale off that for the subtitle, so the
    // subtitle actually started at 14*scale - six pixels (scaled) BEFORE the title
    // ended and the two lines printed on top of each other.
    //  A meter with no subtitle gives that band back to the dial. The two bands are
    //  proportional to the title's own height rather than a fixed 32/18 pair, so
    //  removing the second line does not leave a hole where it used to be.
    const auto titleHeight = juce::roundToInt (18.0f * textScale);
    const auto topBlock = subtitle.isEmpty()
                              ? titleHeight + juce::roundToInt (6.0f * textScale)
                              : juce::roundToInt (32.0f * textScale);
    auto localBounds = getLocalBounds();
    const auto titleBand = localBounds.removeFromTop (titleHeight);
    const auto subtitleBand = localBounds.removeFromTop (topBlock - titleHeight);

    // Everything below is derived from this component's own bounds rather than from
    // fixed pixel offsets, so the dial stays centred and correctly scaled whether the
    // meter is a tall single-column VU or one cell of the 2 x 2 grid, and at any
    // display scale factor. `bounds` is the same rectangle the frame above was drawn
    // from, so it is reused rather than recomputed.
    //
    // The vertical budget is now PROPORTIONAL rather than a stack of measured fixed
    // slices: the dial face gets a fixed share of what is left after the title block,
    // and the five readout rows share the remainder EVENLY. A previous scheme reserved
    // per-row heights that scaled with textScale, so on short, narrow cells the rows
    // bunched against the bottom edge while the dial sat high - the lopsided look that
    // made the input/output meters read as crooked next to the compressor bars.
    constexpr int readoutRowCount = 5;
    constexpr float rowGapAbove = 4.0f;
    constexpr float rowBottomMargin = 3.0f;

    // The readout block is RESERVED FIRST and the dial takes whatever is left. Doing it
    // the other way round - give the dial a share, let the rows take the remainder - let
    // a short cell clamp the rows back up over the gauge, so the numbers printed on top
    // of the dial. Reserving the rows first guarantees they always sit below the dial
    // with the gap above and the margin below, at every cell size.
    const auto bodyTop = bounds.getY() + static_cast<float> (topBlock);
    const auto bodyBottom = bounds.getBottom() - rowBottomMargin;
    const auto rowHeight = juce::jlimit (11, 20, juce::roundToInt (13.0f * textScale));
    const auto readoutBlockHeight = static_cast<float> (rowHeight * readoutRowCount);
    const auto faceHeight = juce::jmax (24.0f, bodyBottom - bodyTop - readoutBlockHeight
                                                  - rowGapAbove);
    const auto face = juce::Rectangle<float> (bounds.getX(), bodyTop,
                                              bounds.getWidth(), faceHeight);
    const auto rowsTop = face.getBottom() + rowGapAbove;
    const auto readoutTop = rowsTop;

    // The frame encloses the whole meter - caption, dial and the readout rows - so the
    // loudness indicators live in the SAME box as the gauge they belong to.
    g.setColour (palette.raised.darker (0.12f));
    g.fillRoundedRectangle (bounds, 5.0f);
    g.setColour (palette.border.withAlpha (0.9f));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 5.0f, 1.0f);

    // The meter's own status glyph: input or output, from the meter_status atlas.
    // The title stays centred; the glyph sits in the left margin and the clipping
    // indicator in the right margin, so neither competes with the reading.
    const auto &meterAtlas = j37panel::assets::cachedImage("meter_status_png");
    if (meterAtlas.isValid() && meterAtlas.getWidth() >= 512 && meterAtlas.getHeight() >= 256)
    {
        const auto glyphSide = juce::jlimit(10, 16, juce::roundToInt(14.0f * textScale));
        const auto tile = title.equalsIgnoreCase("OUTPUT") ? 1 : 0;
        g.setColour(palette.text.withAlpha(0.85f));
        g.drawImage(meterAtlas,
                    titleBand.getX() + 4, titleBand.getCentreY() - glyphSide / 2,
                    glyphSide, glyphSide,
                    (tile % 8) * 64, (tile / 8) * 64, 64, 64, true);
        if (clipping)
        {
            g.setColour(juce::Colour::fromRGB(208, 82, 58));
            g.drawImage(meterAtlas,
                        titleBand.getRight() - 4 - glyphSide, titleBand.getCentreY() - glyphSide / 2,
                        glyphSide, glyphSide,
                        (6 % 8) * 64, (6 / 8) * 64, 64, 64, true);
        }
    }

    g.setColour (palette.text);
    g.setFont (j37panel::panelFont (10.5f * textScale, juce::Font::bold));
    g.drawText (title, titleBand, juce::Justification::centred, false);
    if (subtitle.isNotEmpty())
    {
        g.setColour (palette.secondary);
        g.setFont (j37panel::panelFont (9.0f * textScale));
        g.drawText (subtitle, subtitleBand, juce::Justification::centred, false);
    }

    if (modernBarStyle)
    {
        // P5 (§3.5): Modern vertical stereo bar-pair meter with smooth RMS fill,
        // crisp peak-hold tick line, clip latch indicator, and aligned tabular rows.
        // In compact 40 px rail mode (< 64 px wide), omit numeric rows so bars stay
        // tall and legible without crushed text.
        const bool compactRail = getWidth() < 64;
        constexpr int modernRows = 3;
        const auto mRowH = juce::jlimit (12, 18, juce::roundToInt (13.0f * textScale));
        const float mReadoutH = compactRail ? 0.0f : static_cast<float> (modernRows * mRowH);
        const float mBarH = juce::jmax (24.0f, bodyBottom - bodyTop - mReadoutH - 6.0f);
        const auto barRegion = juce::Rectangle<float> (bounds.getX() + 4.0f, bodyTop + 2.0f,
                                                       bounds.getWidth() - 8.0f, mBarH);
        const float barGap = compactRail ? 3.0f : 4.0f;
        const float barW = compactRail
                               ? juce::jlimit (4.0f, 10.0f, (barRegion.getWidth() - barGap - 4.0f) * 0.5f)
                               : juce::jlimit (6.0f, 18.0f, (barRegion.getWidth() - barGap - 16.0f) * 0.5f);
        const float pairW = barW * 2.0f + barGap;
        const float leftX = barRegion.getCentreX() - pairW * 0.5f;

        auto dbToNorm = [] (float db) noexcept
        {
            return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 63.0f);
        };

        const float rmsNorm = dbToNorm (displayedRms);
        const float peakNorm = dbToNorm (peakHoldDb);

        for (int ch = 0; ch < 2; ++ch)
        {
            const float bx = leftX + static_cast<float> (ch) * (barW + barGap);
            const auto track = juce::Rectangle<float> (bx, barRegion.getY(), barW, barRegion.getHeight());
            g.setColour (palette.background.withAlpha (0.8f));
            g.fillRoundedRectangle (track, 3.0f);

            if (rmsNorm > 0.002f)
            {
                const float fillH = track.getHeight() * rmsNorm;
                const auto fillRect = juce::Rectangle<float> (
                    track.getX(), track.getBottom() - fillH, track.getWidth(), fillH);
                juce::ColourGradient grad (
                    palette.accent, track.getX(), track.getBottom(),
                    juce::Colour (0xfff59e0b), track.getX(),
                    track.getY() + track.getHeight() * 0.16f, false);
                grad.addColour (0.94, juce::Colour (0xffef4444));
                g.setGradientFill (grad);
                g.fillRoundedRectangle (fillRect, 2.5f);
            }

            if (peakNorm > 0.01f)
            {
                const float py = track.getBottom() - track.getHeight() * peakNorm;
                g.setColour (clipping ? juce::Colour (0xffef4444) : palette.text);
                g.fillRect (track.getX(), py - 1.0f, track.getWidth(), 2.0f);
            }

            if (clipping)
            {
                g.setColour (juce::Colour (0xffef4444));
                g.fillRoundedRectangle (track.getX(), track.getY(), track.getWidth(), 4.0f, 2.0f);
            }

            g.setColour (palette.border.withAlpha (0.45f));
            g.drawRoundedRectangle (track, 3.0f, 0.75f);
        }

        if (compactRail)
            return;

        // Crisp aligned tabular monospace readout rows: PEAK / RMS / LUFS
        const float mRowsTop = barRegion.getBottom() + 4.0f;
        const int insetX = juce::jmax (6, juce::roundToInt (static_cast<float> (getWidth()) * 0.06f));
        const auto lblFont = j37panel::panelFont (9.0f * textScale, juce::Font::bold);
        const auto valFont = juce::Font (juce::FontOptions (
            juce::Font::getDefaultMonospacedFontName(), 9.0f * textScale, juce::Font::bold));

        auto drawRow = [&] (int r, const char* lbl, float dbVal, juce::Colour valCol)
        {
            const int ry = juce::roundToInt (mRowsTop) + r * mRowH;
            const auto rowRect = juce::Rectangle<int> (insetX, ry, getWidth() - insetX * 2, mRowH);
            g.setColour (palette.secondary);
            g.setFont (lblFont);
            g.drawFittedText (lbl, rowRect.withWidth (rowRect.getWidth() / 2),
                              juce::Justification::centredLeft, 1);
            g.setColour (valCol);
            g.setFont (valFont);
            g.drawFittedText (formatDb (dbVal), rowRect, juce::Justification::centredRight, 1);
        };

        drawRow (0, "PEAK", peakHoldDb, clipping ? juce::Colour (0xffef4444) : palette.accent);
        drawRow (1, "RMS",  displayedRms, palette.text);
        drawRow (2, "LUFS", displayedLufs, palette.accent);
        return;
    }

    const auto centreX = face.getCentreX();
    //  The dial is a half circle sitting on the lower edge of the face area, and its
    //  WIDTH is what makes it a dial. The vertical term is only a guard, not a second
    //  size rule: the dial card is (radius + 16) tall, so a face that a short cell made
    //  shorter than that has to shrink the dial to stay inside it. A percentage cap
    //  (0.72 of the face) instead capped a wide meter's dial well below the width it
    //  had room for, and made preferredHeightForWidth() reserve a height that paint
    //  then drew a smaller dial in - the blank strip this row was meant to remove.
    const auto radius = juce::jmin (face.getWidth() * 0.5f - 10.0f,
                                    juce::jmax (8.0f, face.getHeight() - 26.0f));

    //  The pivot sits 14 px ABOVE the dial card's bottom edge, not 6: the card used to
    //  end on the face's own bottom line, so the arc's two ends, the scale's end
    //  labels and the needle's hub all landed on its border and were shaved by the
    //  clip - the flats and stubs that made the instrument look crooked. The card is
    //  (radius + 24) tall and ends 2 px inside the face.
    const auto centreY = face.getBottom() - 16.0f;
    const auto startAngle = juce::MathConstants<float>::pi;
    const auto endAngle = juce::MathConstants<float>::twoPi;

    const auto dial = juce::Rectangle<float> (centreX - radius - 8.0f,
                                              centreY - radius - 10.0f,
                                              (radius + 8.0f) * 2.0f,
                                              radius + 24.0f);

    // The whole dial is clipped to the face it belongs to. This is the guarantee that
    // nothing drawn here can ever continue past the dial box and into the readout rows
    // below: whatever the gauge geometry does, the PEAK/RMS/LUFS/VU/AVG rows are simply
    // unreachable. The box itself ends exactly on the face's bottom edge, so the clip
    // never cuts the visible instrument. (JUCE 9 removed GraphicsStateSaver; saveState /
    // restoreState are the pair it wrapped, and the restore is called explicitly below.)
    g.saveState();
    // 1 px of slack so rounding the float face to an integer clip cannot shave the
    // bottom border off the dial's own rounded box. The readout rows start 4 px below
    // the face, so this still leaves 3 px of guaranteed clearance.
    g.reduceClipRegion (face.toNearestInt().reduced (1, 1));

    g.setColour (palette.knobEdge.withAlpha (0.55f));
    g.fillRoundedRectangle (dial, 4.0f);
    g.setColour (palette.gaugeFace);
    g.fillRoundedRectangle (dial.reduced (3.0f), 3.0f);
    g.setColour (palette.border);
    g.drawRoundedRectangle (dial.reduced (3.0f), 3.0f, 0.9f);

    // The tick marks and their labels only make sense once the dial is big enough to
    // separate them, so they are drawn from an adaptive count rather than always ten.
    const auto tickCount = radius > 34.0f ? 10 : 6;

    // The gauge arc, and the reason its angles are NOT the startAngle/endAngle the tick
    // loop below uses. JUCE's arc convention is 0 radians = 12 o'clock with the angle
    // increasing clockwise - Point::getPointOnCircumference is (x + r*sin a, y - r*cos a)
    // - so the top half, left over the top to the right, is 3/2*pi to 5/2*pi. Handing
    // addCentredArc the tick loop's pi..2*pi put the sweep on the WRONG half: it began
    // at the BOTTOM of the dial, bulged out to the left and ended at the top, which is
    // the black half-circle that hung below the meter and ran through the readout rows.
    // 3/2*pi -> 5/2*pi traces the same left -> top -> right path that the ticks and the
    // needle describe with (cos a, sin a) over pi..2*pi, so all three agree exactly.
    //  The printed scale is drawn by the ARC it prints, never by a rectangle.
    //
    //  Its 512 x 256 atlas is a half circle whose arc is centred at (256, 251)
    //  with a 214 px radius. Stretching that atlas into the dial's box - which is
    //  not 2:1 - turned the arc into an ellipse, pushed its endpoints below the
    //  needle's pivot and shrank the printed numbers to a smear, so the dial read
    //  as loose ticks over an empty face. Scale it uniformly about that centre so
    //  the printed arc lands exactly on the gauge's own radius, and print the
    //  numbers from code where the type survives the meter's size.
    const auto &scaleImage = j37panel::assets::cachedImage("level_scale_png");
    const auto hasScaleImage =
        scaleImage.isValid() && scaleImage.getWidth() >= 512 && scaleImage.getHeight() >= 256;

    //  The vector scale: the arc and its ticks, drawn from code at any size. It is
    //  used whenever the atlas cannot carry the dial - no atlas at all, or a dial too
    //  small for its strokes.
    const auto drawVectorScale = [&]
    {
        juce::Path scaleArc;
        scaleArc.addCentredArc(centreX, centreY, radius, radius, 0.0f,
                               juce::MathConstants<float>::pi * 1.5f,
                               juce::MathConstants<float>::pi * 2.5f, true);
        g.setColour(palette.gaugeInk.withAlpha(0.8f));
        g.strokePath(scaleArc, juce::PathStrokeType(1.1f));

        //  The two END ticks are skipped: at 180 and 360 degrees they are drawn
        //  horizontally, so they read as little feet hanging off the card's bottom
        //  corners rather than as scale marks. The arc's own ends mark the range.
        for (int tick = 1; tick < tickCount; ++tick) {
            const auto fraction = static_cast<float>(tick) / static_cast<float>(tickCount);
            const auto angle = juce::jmap(fraction, startAngle, endAngle);
            const auto major = tick % 2 == 0;
            const auto outerRadius = radius - 1.0f;
            const auto innerRadius = radius - (major ? 8.0f : 4.0f);
            const auto outer = juce::Point<float>(centreX + std::cos(angle) * outerRadius,
                                                  centreY + std::sin(angle) * outerRadius);
            const auto inner = juce::Point<float>(centreX + std::cos(angle) * innerRadius,
                                                  centreY + std::sin(angle) * innerRadius);
            g.setColour(palette.gaugeInk);
            g.drawLine(inner.x, inner.y, outer.x, outer.y, major ? 1.1f : 0.7f);
        }
    };

    //  The printed scale is PRINT, and print has a minimum size: at the 45-60 px dial
    //  of the 2 x 2 meter grid its one-pixel arc lands on a fifth of a pixel and
    //  resamples into a dotted grey line - worse than the vector scale it replaced.
    //  Below a 96 px radius the dial keeps the vector arc and ticks; the atlas takes
    //  over only where its own strokes actually survive.
    if (hasScaleImage) {
        if (radius >= 96.0f) {
            constexpr float sourceCentreX = 256.0f;
            constexpr float sourceCentreY = 251.0f;
            constexpr float sourceRadius = 214.0f;
            const auto uniform = radius / sourceRadius;

            //  The printed arc and its ticks only. Its numbers are cut away with an
            //  even-odd annulus so they can never print twice against the code type
            //  below - at this dial size they are a sub-pixel smear anyway.
            juce::Path band;
            band.setUsingNonZeroWinding (false);
            //  The atlas prints its numbers at roughly 0.78 radii; the arc and ticks
            //  live outside 0.88. The cut is a SHARE of the radius, not a fixed inset:
            //  a fixed 14 px looked clear on a 62 px dial and left the labels inside
            //  the visible band on the 37 px dial at the minimum window, where they
            //  printed a second time under the code type.
            const auto inkBand = juce::jmax (4.0f, radius * 0.9f);
            band.addEllipse (centreX - radius - 3.0f, centreY - radius - 3.0f,
                             (radius + 3.0f) * 2.0f, (radius + 3.0f) * 2.0f);
            band.addEllipse (centreX - inkBand, centreY - inkBand, inkBand * 2.0f, inkBand * 2.0f);

            g.saveState();
            g.reduceClipRegion (band);
            g.drawImage(scaleImage,
                        juce::Rectangle<float>(centreX - sourceCentreX * uniform,
                                               centreY - sourceCentreY * uniform,
                                               static_cast<float>(scaleImage.getWidth()) * uniform,
                                               static_cast<float>(scaleImage.getHeight()) * uniform),
                        juce::RectanglePlacement::stretchToFit, false);
            g.restoreState();
        } else {
            drawVectorScale();
        }
    } else {
        drawVectorScale();
    }

    //  The numbers are ALWAYS code. A raster number that has to survive a 0.3x
    //  downscale is unreadable at every dial size this panel has, and the code
    //  type follows the palette and the UI scale like the rest of the readouts.
    //
    //  They are placed at FIXED dB values rather than derived from the tick index.
    //  Six ticks over a -20..+3 arc divide it into 4.6 dB steps, which printed the
    //  scale as -20, -15, -11, -6, -2, +3: numbers no one reads a meter by. Four
    //  dB steps land on -20, -16, -12, -8, -4, 0, and each is placed at its own
    //  point on the arc, so the type sits on the instrument's true scale.
    //  -20 is where the needle rests, so it is the one mark never labelled: the
    //  pointer covers it at silence and printed over it reads as a smudge.
    //
    //  A small dial prints every other mark. Five labels in a 78 px wide arc ran
    //  into each other ("-12 -8 -4" merged into one smudge at the minimum window);
    //  -16, -8 and 0 name the same scale with room to read it.
    constexpr int labelDbs[] = { -16, -12, -8, -4, 0 };
    const auto labelStride = radius < 36.0f ? 2 : 1;
    const auto labelBoxWidth = juce::jmax(14, juce::roundToInt(20.0f * textScale));

    for (int i = 0; i < static_cast<int> (std::size(labelDbs)); i += labelStride)
    {
        const auto db = labelDbs[i];
        const auto fraction = static_cast<float>(db + 20) / 23.0f;
        const auto angle = juce::jmap(fraction, startAngle, endAngle);
        //  0.70 of the radius keeps every label inside the arc and clear of the
        //  needle; the old fixed 18 px inset pushed the end labels onto the sides.
        const auto labelRadius = juce::jmax(10.0f, radius * 0.70f);
        const auto labelPoint = juce::Point<float>(centreX + std::cos(angle) * labelRadius,
                                                   centreY + std::sin(angle) * labelRadius);

        g.setColour(palette.gaugeInk.withAlpha(0.85f));
        g.setFont(j37panel::panelFont(8.0f * textScale));
        g.drawText(juce::String(db > 0 ? "+" : "") + juce::String(db),
                   juce::Rectangle<int>(juce::roundToInt(labelPoint.x
                                                         - static_cast<float> (labelBoxWidth) * 0.5f),
                                        juce::roundToInt(labelPoint.y - 5.0f),
                                        labelBoxWidth, 11),
                   juce::Justification::centred, false);
    }

    // (The old standalone "VU" caption was removed: it sat at centreY + 13, exactly
    // where the readout rows begin, and printed over the PEAK and RMS rows. The scale
    // is already named by the meter subtitle and by the VU row itself.)
    // The needle rides the combined 25 %-each reading, so the dial shows one trustworthy
    // number while the text block below shows exactly how that number was arrived at.
    const auto needleDb = juce::jlimit (-20.0f, 3.0f, displayedCombined);
    const auto needleFraction = (needleDb + 20.0f) / 23.0f;
    const auto needleAngle = juce::jmap (needleFraction, startAngle, endAngle);
    const auto needleLength = juce::jmax (4.0f, radius - 8.0f);
    const auto &needleImage = j37panel::assets::cachedImage("vu_needle_profile_png");

    //  The raster needle is an instrument PART: it carries its own hub as a wide
    //  block of its source, and at the 45-60 px dial of the meter grid that block
    //  scaled down into the big brown ball that sat on the scale. Like the printed
    //  scale, it is used only where it is actually printed at size; below a 96 px
    //  radius the needle is a tapered vector pointer with a small hub.
    if (radius >= 96.0f && needleImage.isValid() && needleImage.getWidth() >= 256
        && needleImage.getHeight() >= 64) {
        constexpr float pivotX = 15.0f;
        constexpr float pivotY = 32.0f;
        constexpr float sourceLength = 235.0f;
        const auto scale = needleLength / sourceLength;
        const auto cosine = std::cos(needleAngle);
        const auto sine = std::sin(needleAngle);
        const juce::AffineTransform needleTransform(
            scale * cosine, -scale * sine, centreX - scale * (cosine * pivotX - sine * pivotY),
            scale * sine, scale * cosine, centreY - scale * (sine * pivotX + cosine * pivotY));
        g.drawImageTransformed(needleImage, needleTransform, true);
    } else {
        const auto dirX = std::cos(needleAngle);
        const auto dirY = std::sin(needleAngle);
        const auto tip = juce::Point<float>(centreX + dirX * needleLength,
                                            centreY + dirY * needleLength);

        //  A needle, not a wedge: a hairline from a short counterweight behind the
        //  pivot to the tip, tapering from 1.6 px to 0.5 px. A solid triangle from
        //  the pivot reads as a spearhead at 45 px and as a blob at 140.
        const auto tailLength = juce::jmax (2.0f, radius * 0.14f);
        const auto tail = juce::Point<float>(centreX - dirX * tailLength,
                                            centreY - dirY * tailLength);
        constexpr float halfTail = 1.6f;
        constexpr float halfTip = 0.5f;

        juce::Path pointer;
        pointer.startNewSubPath (tail.x - dirY * halfTail, tail.y + dirX * halfTail);
        pointer.lineTo (tip.x - dirY * halfTip, tip.y + dirX * halfTip);
        pointer.lineTo (tip.x + dirY * halfTip, tip.y - dirX * halfTip);
        pointer.lineTo (tail.x + dirY * halfTail, tail.y - dirX * halfTail);
        pointer.closeSubPath();
        g.setColour (palette.needle);
        g.fillPath (pointer);
    }

    //  The hub belongs to whichever needle was drawn; the raster one already has its
    //  own, so only the vector pointer gets one painted under it.
    if (radius < 96.0f)
    {
        g.setColour (palette.needle);
        g.fillEllipse (centreX - 3.2f, centreY - 3.2f, 6.4f, 6.4f);
    }
    g.restoreState();   // end of the dial clip - the readout rows below draw unclipped

    // -------------------------------------------------------------------
    //  Four-way readout.
    //
    //  Each scale gets its own row because they answer different questions and their
    //  spread is meaningful: PEAK against LUFS shows how dynamic the material is, and
    //  the gap between VU and RMS shows how much transient content is present.
    //  The combined row is the equal-weighted average of the four, which is what the
    //  needle and the dial are driven from.
    // -------------------------------------------------------------------
    // The readout rows are inset from the meter's rounded border by a share of the
    // cell's own width instead of a hardcoded 2 px. At the minimum panel size the
    // left-aligned label started and the right-aligned value ended two pixels from the
    // border, which is what made the numbers look pasted onto the panel edge and the
    // column read as crooked.
    const auto rowInset = juce::jmax (5, juce::roundToInt (static_cast<float> (getWidth()) * 0.055f));
    // One label column, measured from the widest label ("PEAK dB"), and one value column
    // measured from the widest reading: together they form one block that is CENTRED in
    // the meter, so every name and its number sit evenly inside the frame instead of
    // hugging the left edge.
    const auto labelFont = j37panel::panelFont (9.0f * textScale);
    const auto valueFont = juce::Font (juce::FontOptions (
        juce::Font::getDefaultMonospacedFontName(), 8.5f * textScale, juce::Font::bold));
    const auto labelColumnWidth = juce::roundToInt (
        juce::GlyphArrangement::getStringWidth (labelFont, "PEAK dB"))
        + juce::roundToInt (5.0f * textScale);
    const auto valueColumnWidth = juce::jmax (1, juce::roundToInt (
        juce::GlyphArrangement::getStringWidth (valueFont, "-70.0 dB")));
    const auto readoutBlockWidth = labelColumnWidth + valueColumnWidth;
    const auto readoutLeft = juce::jmax (rowInset, (getWidth() - readoutBlockWidth) / 2);

    const auto drawReadoutRow = [&] (const juce::String& label, float value,
                                     juce::Colour valueColour, int row,
                                     juce::Colour labelColour)
    {
        const auto rowTop = juce::roundToInt (readoutTop) + row * rowHeight;

        // The name and the number are two fixed columns of one centred block, so the
        // pair reads as a unit inside the frame and every value lines up at the same x.
        auto nameArea = juce::Rectangle<int> (readoutLeft, rowTop,
                                              labelColumnWidth, rowHeight);
        auto valueArea = juce::Rectangle<int> (readoutLeft + labelColumnWidth, rowTop,
                                               valueColumnWidth, rowHeight);

        g.setColour (labelColour);
        g.setFont (labelFont);
        g.drawFittedText (label, nameArea, juce::Justification::centredLeft, 1);

        // The value column uses a monospaced face so digits are all the same width: with
        // a proportional font the numbers kept shifting sideways frame to frame ("1" is
        // narrower than "8"), which read as the meter being crooked.
        g.setColour (valueColour);
        g.setFont (valueFont);
        g.drawFittedText (formatDb (value), valueArea, juce::Justification::centredLeft, 1);
    };

    //  PEAK is the reading the dial, the clip lamp and every gain decision on the
    //  panel are made from; its value is drawn in the accent ink so it reads as
    //  the meter's headline, matching the LUFS and AVG rows. When the signal
    //  actually clips, the value turns red so the overload is visible on the
    //  number as well as on the clip lamp.
    drawReadoutRow ("PEAK dB", peakHoldDb, clipping ? juce::Colour::fromRGB (208, 82, 58) : palette.accent, 0, palette.secondary);
    drawReadoutRow ("RMS", displayedRms, palette.text, 1, palette.secondary);
    drawReadoutRow ("LUFS", displayedLufs, palette.accent, 2, palette.secondary);
    drawReadoutRow ("VU", displayedVu, palette.text, 3, palette.secondary);

    // Hairline on the exact boundary between the four measurement rows and the
    // summary row (neither row's centred text reaches its own edge), so the average
    // reads as a summary.
    g.setColour (palette.border.withAlpha (0.45f));
    g.drawHorizontalLine (juce::roundToInt (readoutTop) + 4 * rowHeight,
                          static_cast<float> (rowInset),
                          static_cast<float> (getWidth() - rowInset));

    // The summary row drives the needle: it is the equal-weighted average of the four
    // views above (the old "MIX 25%" caption wrongly suggested it had something to do
    // with the MIX control).
    drawReadoutRow ("AVG", displayedCombined, palette.accent, 4, palette.secondary);
}
//==============================================================================
FirstAudioProcessorEditor::CompressorMeter::CompressorMeter (juce::String meterTitle,
                                                             juce::String stageCaption)
    : title (std::move (meterTitle)), caption (std::move (stageCaption))
{
    setInterceptsMouseClicks (false, false);
}

void FirstAudioProcessorEditor::CompressorMeter::setActive (bool shouldBeActive)
{
    if (active == shouldBeActive)
        return;

    active = shouldBeActive;

    if (active)
    {
        lastUpdate = {};
        repaint();
    }
}

void FirstAudioProcessorEditor::CompressorMeter::setReduction (float reductionDb, float newActivity)
{
    if (! active)
        return;

    using Clock = std::chrono::steady_clock;
    const auto now = Clock::now();
    const auto frameSeconds = lastUpdate == Clock::time_point {}
                                ? 1.0f / 60.0f
                                : juce::jlimit (0.0f, 0.25f,
                                    std::chrono::duration<float> (now - lastUpdate).count());
    lastUpdate = now;

    // Fast onset, slower release. Exponential coefficients keep the displayed
    // response stable if UI ticks are delayed or the editor is reopened.
    const auto clamped = juce::jlimit (-12.0f, 0.0f, reductionDb);
    const auto timeConstant = clamped < displayedDb ? 0.045f : 0.22f;
    const auto coefficient = 1.0f - std::exp (-frameSeconds / timeConstant);
    displayedDb += (clamped - displayedDb) * coefficient;

    const auto clampedActivity = juce::jlimit (0.0f, 1.0f, newActivity);
    const auto activityCoefficient = 1.0f - std::exp (-frameSeconds / 0.12f);
    activity += (clampedActivity - activity) * activityCoefficient;

    repaint();
}

void FirstAudioProcessorEditor::CompressorMeter::paint (juce::Graphics& g)
{
    const auto& palette = paletteFor (darkTheme);
    const auto bounds = getLocalBounds().toFloat().reduced (2.0f);

    g.setColour (palette.raised.darker (0.12f));
    g.fillRoundedRectangle (bounds, 5.0f);
    g.setColour (palette.border.withAlpha (0.9f));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 5.0f, 1.0f);

    // Text and ladder scale with this meter's own size, so the reduction display stays
    // legible whether it is one cell of the 2 x 2 grid or a large panel, without any
    // dependence on the host's display scale.
    const auto textScale = juce::jlimit (0.85f, 1.6f, static_cast<float> (getWidth()) / 190.0f);

    g.setColour (palette.text);
    g.setFont (j37panel::panelFont (10.5f * textScale, juce::Font::bold));
    g.drawText (title, getLocalBounds().removeFromTop (juce::roundToInt (22.0f * textScale)),
                juce::Justification::centred, false);

    const auto trackTop = 26.0f * textScale;
    const auto trackBottom = static_cast<float> (getHeight()) - 46.0f * textScale;
    const auto trackLeft = 12.0f;
    const auto trackRight = static_cast<float> (getWidth()) - 12.0f;
    const auto trackHeight = juce::jmax (24.0f, trackBottom - trackTop);

    const auto centreX = 0.5f * (trackLeft + trackRight);
    const auto barWidth = juce::jmin (30.0f * textScale, (trackRight - trackLeft) * 0.44f);
    const auto barLeft = centreX - barWidth * 0.5f;

    // Segmented LED ladder: it reads as a classic hardware reduction display. The
    // segment count is chosen from the available height so the ladder fills the cell
    // instead of leaving gaps in a tall layout or overlapping in a short one.
    const auto segments = juce::jlimit (8, 24, juce::roundToInt (trackHeight / (7.0f * textScale)));
    const auto segmentGap = 2.0f * textScale;
    const auto segmentHeight = (trackHeight - segmentGap * static_cast<float> (segments - 1))
                               / static_cast<float> (segments);
    const auto litFraction = juce::jlimit (0.0f, 1.0f, -displayedDb / 12.0f);
    const auto litSegments = static_cast<int> (std::ceil (litFraction * static_cast<float> (segments)));

    for (int segment = 0; segment < segments; ++segment)
    {
        const auto y = trackTop + static_cast<float> (segment) * (segmentHeight + segmentGap);
        const auto lit = segments - segment <= litSegments;
        const auto position = static_cast<float> (segment) / static_cast<float> (segments - 1);

        juce::Colour segmentColour = palette.status;
        if (position > 0.45f) segmentColour = palette.accent;
        if (position > 0.78f) segmentColour = juce::Colour::fromRGB (196, 74, 52);

        if (lit)
        {
            g.setColour (segmentColour.withAlpha (0.30f));
            g.fillRoundedRectangle (barLeft - 2.0f, y - 1.0f, barWidth + 4.0f,
                                    segmentHeight + 2.0f, 2.5f);
            g.setColour (segmentColour);
        }
        else
        {
            g.setColour (palette.border.withAlpha (0.35f));
        }

        g.fillRoundedRectangle (barLeft, y, barWidth, segmentHeight, 2.0f);
    }

    // Activity glow behind the ladder so the meter still shows the compressor
    // breathing during quiet passages where no reduction is happening.
    if (activity > 0.01f)
    {
        const auto glowHeight = trackHeight * juce::jlimit (0.0f, 1.0f, activity);
        g.setColour (palette.accent.withAlpha (0.10f + activity * 0.10f));
        g.fillRoundedRectangle (barLeft - 5.0f, trackBottom - glowHeight,
                                barWidth + 10.0f, glowHeight, 3.0f);
    }

    const auto readoutY = getHeight() - juce::roundToInt (42.0f * textScale);
    const auto reducing = displayedDb < -0.05f;
    g.setColour (reducing ? palette.accent : palette.secondary);
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                              10.0f * textScale, juce::Font::bold)));
    // Same rounding-then-printing rule as the level meters' formatDb: near-zero
    // reductions must read "0.0 dB", never "-0.0 dB".
    g.drawText (formatDb (displayedDb),
                juce::Rectangle<int> (2, readoutY, getWidth() - 4, 16),
                juce::Justification::centred, false);

    // Each meter now belongs to exactly one stage, so the caption names the point in
    // the chain that stage sits at rather than splitting one readout into IN and OUT.
    g.setColour (palette.secondary);
    g.setFont (j37panel::panelFont (9.0f * textScale));
    g.drawText (caption,
                juce::Rectangle<int> (2, readoutY + 16, getWidth() - 4, 13),
                juce::Justification::centred, false);
}

//==============================================================================
// The MIX page's saturation mix, as hardware rather than as a number.
//
// Nine knobs answer "how much did I ask for"; this answers "how much did the
// core get", and after normalisation those are different questions - turning
// TAPE up from 60 with nothing else up changes nothing audible, because the
// other shares are scaled to fit around it. So the bar reads the SHARES, not
// the knob positions, and it reads them the way the panel reads everything else:
// nine recessed cells, each filled from the bottom in that machine's colour,
// each still visible at zero so the row always shows all nine.
//
// The empty mix is drawn as pure tape, the same answer SaturationCore gives -
// so the bar and the sound can never disagree about what the engine is doing.
//==============================================================================
void FirstAudioProcessorEditor::MixBar::setShares (const std::array<float, principleCount>& newShares,
                                                     float newTotal)
{
    shares = newShares;
    total = juce::jlimit (0.0f, 1.0f, newTotal);
    repaint();
}

void FirstAudioProcessorEditor::MixBar::paint (juce::Graphics& g)
{
    const auto& palette = paletteFor (darkTheme);

    auto area = getLocalBounds().toFloat();
    if (area.getWidth() < 60.0f || area.getHeight() < 24.0f)
        return;

    // The heading row: what this strip IS on the left, what the numbers mean on
    // the right. Both are the panel's own two voices - the accent for the name
    // of the thing, the secondary for the note about it - so the strip reads as
    // part of the panel rather than as an overlay somebody dropped on it.
//
    // The right-hand note carries the AMOUNT as well as the share, because the
    // nine cells always add up to 100 % and a bar that always reads full is a
    // bar that cannot report that every SOURCE knob is at zero. The total is
    // the number that says how hard the stage is running; the shares are the
    // number that says which machines are doing it.
    auto heading = area.removeFromTop (13.0f);
    g.setColour (palette.accent);
    g.setFont (j37panel::panelFont (9.5f, juce::Font::bold));
    g.drawText ("SATURATION MIX", heading.reduced (1.0f, 0.0f),
                juce::Justification::centredLeft, false);
    g.setColour (total > 0.005f ? palette.readout.withAlpha (0.85f) : palette.accent);
    g.setFont (j37panel::panelFont (9.5f, juce::Font::bold));
    g.drawText ("AMOUNT " + juce::String (juce::roundToInt (total * 100.0f)) + " %",
                heading.reduced (1.0f, 0.0f), juce::Justification::centredRight, false);
    g.setColour (palette.secondary);
    g.setFont (j37panel::panelFont (9.0f));
    g.drawText (xlat ("nine machines' shares"), heading.reduced (1.0f, 0.0f).reduced (96.0f, 0.0f),
                juce::Justification::centredRight, false);

    // The cells. A 3 px gap reads as the milled groove between two plates, and
    // the recess is drawn with the same three terms every other recess on this
    // panel uses: a dark floor, a darker seam at the top (the shadow the lip
    // casts INTO the slot) and a lit line at the bottom (the far wall catching
    // the lamp).
    static constexpr const char* principleNames[principleCount] {
        "TAPE", "VALVE", "PENTODE", "TRIODE", "TRANSISTOR", "FOLD", "GLASS",
        "TRANSFORMER", "DIGITAL"
    };
    static constexpr const char* principleIconSymbol = "principle_icons_png";

    const auto strip = area.reduced (0.0f, 3.0f);
    constexpr float gap = 3.0f;
    const auto cellWidth = (strip.getWidth() - gap * static_cast<float> (principleCount - 1))
                           / static_cast<float> (principleCount);

    for (int p = 0; p < principleCount; ++p)
    {
        const auto share = juce::jlimit (0.0f, 1.0f, shares[static_cast<std::size_t> (p)]);
        const auto ink = principleColour (p, darkTheme);
        const auto cell = juce::Rectangle<float> (strip.getX()
                                                      + static_cast<float> (p) * (cellWidth + gap),
                                                  strip.getY(), cellWidth, strip.getHeight());
        const auto corner = juce::jmin (4.0f, cell.getWidth() * 0.12f);

        g.setColour (palette.readout.withAlpha (darkTheme ? 0.55f : 0.42f));
        g.fillRoundedRectangle (cell, corner);

        // The lip's shadow, thrown INTO the well along its top and left edges -
        // three lines down the top, darkest at the lip where the wall it falls
        // from is nearest, and two down the left at half the strength because
        // the lamp stands off to the left and so misses the wall on that side.
        // Drawn before the fill so the fill sits down inside the shadow.
        for (int line = 0; line < 3; ++line)
        {
            const auto step = static_cast<float> (line);
            g.setColour (juce::Colours::black.withAlpha (0.17f - 0.048f * step));
            g.drawLine (cell.getX() + corner - step * 0.5f, cell.getY() + 1.0f + step * 1.2f,
                        cell.getRight() - corner + step * 0.5f, cell.getY() + 1.0f + step * 1.2f,
                        1.0f);
        }
        for (int line = 0; line < 2; ++line)
        {
            const auto step = static_cast<float> (line);
            g.setColour (juce::Colours::black.withAlpha (0.12f - 0.045f * step));
            g.drawLine (cell.getX() + 1.0f + step * 1.2f, cell.getY() + corner - step * 0.5f,
                        cell.getX() + 1.0f + step * 1.2f, cell.getBottom() - corner + step * 0.5f,
                        1.0f);
        }

        // The fill: from the floor up, in the machine's colour, with a bright
        // meniscus on its surface so a full cell and a nearly-full one are told
        // apart at a glance rather than only by the printed percentage.
        if (share > 0.0005f)
        {
            const auto fillHeight = juce::jmax (2.0f, share * cell.getHeight());
            const auto fill = juce::Rectangle<float> (cell.getX(), cell.getBottom() - fillHeight,
                                                      cell.getWidth(), fillHeight);
            juce::ColourGradient fluid (ink.brighter (0.30f), fill.getX(), fill.getY(),
                                        ink.darker (0.34f), fill.getX(), fill.getBottom(), false);
            fluid.addColour (0.28f, ink.brighter (0.10f));
            fluid.addColour (0.62f, ink);
            g.setGradientFill (fluid);
            g.fillRoundedRectangle (fill, corner);

            // The meniscus catches the lamp along its top edge, and casts its
            // own short shadow down into the fluid below it - two lines, because
            // one reads as a border and the pair reads as a surface.
            g.setColour (ink.brighter (0.55f).withAlpha (0.90f));
            g.drawLine (cell.getX() + 2.0f, fill.getY() + 0.5f,
                        cell.getRight() - 2.0f, fill.getY() + 0.5f, 1.2f);
            g.setColour (juce::Colours::black.withAlpha (0.20f));
            g.drawLine (cell.getX() + 2.0f, fill.getY() + 1.8f,
                        cell.getRight() - 2.0f, fill.getY() + 1.8f, 1.0f);
        }

        // The far wall, lit on its INNER face - the only bright edge on a
        // carved shape, and the term that gives the cell depth rather than a
        // border. The same line down the right edge, dimmer, for the same
        // reason the knob's rim bounce is dimmer than its lit bevel.
        g.setColour (palette.knobEdge.withAlpha (darkTheme ? 0.45f : 0.32f));
        g.drawLine (cell.getX() + 2.0f, cell.getBottom() - 0.5f,
                    cell.getRight() - 2.0f, cell.getBottom() - 0.5f, 1.0f);
        g.setColour (palette.knobEdge.withAlpha (darkTheme ? 0.26f : 0.18f));
        g.drawLine (cell.getRight() - 0.5f, cell.getY() + 2.0f,
                    cell.getRight() - 0.5f, cell.getBottom() - 2.0f, 1.0f);

        // The name, in the machine's own colour, and the share underneath it.
        // Both shrink to the cell rather than clipping: at the minimum panel
        // width a cell is about 100 px, which TRANSFORMER at 9 px just fits,
        // and on a narrower host it has to fit anyway.
        auto nameRow = cell.reduced (3.0f, 2.0f).removeFromTop (cell.getHeight() * 0.42f);
        const auto nameInk = share > 0.0005f ? ink.brighter (0.30f)
                                             : palette.secondary.withAlpha (0.65f);
        auto labelBounds = nameRow;
        const auto& icons = j37panel::assets::cachedImage (principleIconSymbol);
        const auto iconSide = juce::jmin (11.0f, nameRow.getHeight() - 1.0f,
                                         cell.getWidth() * 0.14f);

        if (icons.isValid() && iconSide >= 4.0f)
        {
            const auto iconX = juce::roundToInt (cell.getX() + 4.0f);
            const auto iconY = juce::roundToInt (nameRow.getCentreY() - iconSide * 0.5f);
            g.setColour (nameInk);
            g.drawImage (icons, iconX, iconY,
                         juce::roundToInt (iconSide), juce::roundToInt (iconSide),
                         p * 64, 0, 64, 64, true /* alpha mask, tinted with this machine's colour */);
            labelBounds.removeFromLeft (iconSide + 4.0f);
        }

        g.setColour (nameInk);
        g.setFont (shrinkingFont (principleNames[p], 8.5f, juce::Font::bold, labelBounds.getWidth()));
        g.drawText (principleNames[p], labelBounds, juce::Justification::centred, false);

        auto valueRow = cell.reduced (3.0f, 2.0f).removeFromBottom (cell.getHeight() * 0.40f);
        g.setColour (share > 0.0005f ? palette.readout.withAlpha (0.92f)
                                     : palette.secondary.withAlpha (0.45f));
        g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                                  8.0f, juce::Font::bold)));
        g.drawText (juce::String (juce::roundToInt (share * 100.0f)) + " %",
                    valueRow, juce::Justification::centred, false);
    }
}
