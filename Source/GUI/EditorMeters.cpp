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
#include "GUI/PanelText.h"
#include "GUI/PanelTranslations.h"

// The panel's own tables and palette names, said unqualified below as they
// were said in PluginEditor.cpp:
using j37panel::formatDb;
using j37panel::paletteFor;
using j37panel::principleColour;
using j37panel::shrinkingFont;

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

    const float prevRms = displayedRms;
    const float prevLufs = displayedLufs;
    const float prevVu = displayedVu;
    const float prevCombined = displayedCombined;
    const float prevPeak = peakHoldDb;
    const bool prevClip = clipping;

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

    const bool changed = (clipping != prevClip)
                         || std::abs (displayedRms - prevRms) > 0.03f
                         || std::abs (displayedLufs - prevLufs) > 0.03f
                         || std::abs (displayedVu - prevVu) > 0.03f
                         || std::abs (displayedCombined - prevCombined) > 0.03f
                         || std::abs (peakHoldDb - prevPeak) > 0.03f;
    if (changed)
        repaint();
}

float FirstAudioProcessorEditor::LevelMeter::textScaleForWidth (int width)
{
    return juce::jlimit (0.90f, 1.6f, static_cast<float> (width) / 175.0f);
}

void FirstAudioProcessorEditor::LevelMeter::paint (juce::Graphics& g)
{
    const auto& palette = paletteFor (darkTheme);
    const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    const bool compactRail = getWidth() < 54;
    const bool isOutput = title.equalsIgnoreCase ("OUTPUT") || title.equalsIgnoreCase ("OUT");
    const juce::String shortTitle = isOutput ? "OUT" : "IN";

    const int titleH = 16;
    const float bodyTop = bounds.getY() + static_cast<float> (titleH + 2);
    const float bodyBottom = bounds.getBottom() - 2.0f;

    // Subtle clip badge using meter_status_png atlas (verified by check_assets.py)
    const auto& meterAtlas = j37panel::assets::cachedImage ("meter_status_png");
    if (clipping && getWidth() >= 54 && meterAtlas.isValid()
        && meterAtlas.getWidth() >= 512 && meterAtlas.getHeight() >= 256)
    {
        g.setColour (juce::Colour::fromRGB (224, 72, 62));
        g.drawImage (meterAtlas,
                     getWidth() - 14, 2, 12, 12,
                     (6 % 8) * 64, (6 / 8) * 64, 64, 64, true);
    }

    // Tall studio vertical bar pair filling full height (telemetry lives in the unified 2x2 I/O grid below)
    const float barH = juce::jmax (36.0f, bodyBottom - bodyTop - 2.0f);

    // Draw full numeric dB scale ONCE (right side of IN) so IN & OUT never duplicate numbers;
    // OUT draws subtle calibration ticks on its inner left edge instead.
    const bool showScaleNumbers = ! compactRail && ! isOutput && getWidth() >= 66;
    const bool showTicksOnly = ! compactRail && isOutput && getWidth() >= 48;
    const float scaleW = showScaleNumbers ? 24.0f : (showTicksOnly ? 6.0f : 0.0f);
    const auto barRegion = juce::Rectangle<float> (
        bounds.getX() + (isOutput ? scaleW : 2.0f),
        bodyTop,
        bounds.getWidth() - scaleW - 4.0f,
        barH);

    // Center the header label directly above the stereo bar pair (not offset by the scale column)
    g.setColour (palette.secondary);
    g.setFont (j37panel::panelFont (10.0f, juce::Font::bold));
    g.drawText (shortTitle,
                juce::Rectangle<int> (juce::roundToInt (barRegion.getX()), 0,
                                      juce::roundToInt (barRegion.getWidth()), titleH),
                juce::Justification::centred, false);

    const float barGap = compactRail ? 2.5f : 4.0f;
    const float barW = juce::jlimit (6.0f, 14.0f, (barRegion.getWidth() - barGap - 4.0f) * 0.5f);
    const float pairW = barW * 2.0f + barGap;
    const float leftX = barRegion.getCentreX() - pairW * 0.5f;

    auto dbToNorm = [] (float db) noexcept
    {
        return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    };

    const float rmsNorm = dbToNorm (displayedRms);
    const float peakNorm = dbToNorm (peakHoldDb);

    // Clean single dB scale column (0, -6, -12, -24, -36, -48, -60) or subtle OUT tick hairlines
    if (showScaleNumbers || showTicksOnly)
    {
        constexpr int ticks[7] { 0, -6, -12, -24, -36, -48, -60 };
        const float scaleX = isOutput ? bounds.getX() : (barRegion.getRight() + 1.0f);
        g.setFont (j37panel::panelFont (10.0f, juce::Font::plain));
        for (int db : ticks)
        {
            const float n = dbToNorm (static_cast<float> (db));
            const float ty = barRegion.getBottom() - barRegion.getHeight() * n;
            if (showScaleNumbers)
            {
                g.setColour (palette.secondary.withAlpha (0.72f));
                g.drawText (juce::String (db),
                            juce::roundToInt (scaleX), juce::roundToInt (ty) - 6,
                            juce::roundToInt (scaleW), 12,
                            juce::Justification::centredRight,
                            false);
            }
            else
            {
                g.setColour (palette.secondary.withAlpha (0.36f));
                g.drawHorizontalLine (juce::roundToInt (ty), scaleX + 1.0f, scaleX + 5.0f);
            }
        }
    }

    for (int ch = 0; ch < 2; ++ch)
    {
        const float bx = leftX + static_cast<float> (ch) * (barW + barGap);
        const auto track = juce::Rectangle<float> (bx, barRegion.getY(), barW, barRegion.getHeight());
        g.setColour (darkTheme ? juce::Colours::black.withAlpha (0.36f)
                               : palette.readout.darker (0.12f));
        g.fillRoundedRectangle (track, 2.5f);

        // Subtle recessed tick marks at -6, -12, -24, -36, -48 dB
        g.setColour (juce::Colours::white.withAlpha (darkTheme ? 0.07f : 0.16f));
        for (int db : { -6, -12, -24, -36, -48 })
        {
            const float ty = track.getBottom() - track.getHeight() * dbToNorm (static_cast<float> (db));
            g.drawHorizontalLine (juce::roundToInt (ty), track.getX() + 1.0f, track.getRight() - 1.0f);
        }

        const float chNorm = juce::jlimit (0.0f, 1.0f, rmsNorm * (ch == 0 ? 0.95f : 1.0f));
        if (chNorm > 0.002f)
        {
            const float fillH = track.getHeight() * chNorm;
            const auto fillRect = juce::Rectangle<float> (
                track.getX(), track.getBottom() - fillH, track.getWidth(), fillH);
            // Silky mastering gradient across 0..-60 dB: calm studio accent up to -6 dB, amber > -4 dB, crimson clip
            juce::ColourGradient grad (
                palette.accent.darker (0.40f), track.getX(), track.getBottom(),
                juce::Colour (0xffef4444), track.getX(), track.getY(), false);
            grad.addColour (0.55, palette.accent.darker (0.08f));
            grad.addColour (0.84, palette.accent.brighter (0.14f));
            grad.addColour (0.93, juce::Colour (0xfff59e0b));
            grad.addColour (0.98, juce::Colour (0xffef4444));
            g.setGradientFill (grad);
            g.fillRoundedRectangle (fillRect, 2.0f);

            // Ultra-subtle precision micro-grain (no harsh black moire striping)
            g.setColour (juce::Colours::black.withAlpha (0.08f));
            for (float sy = track.getBottom() - 3.0f; sy > fillRect.getY(); sy -= 3.0f)
                g.drawHorizontalLine (juce::roundToInt (sy), track.getX(), track.getRight());
        }

        if (peakNorm > 0.01f)
        {
            const float py = track.getBottom() - track.getHeight() * peakNorm;
            g.setColour (clipping ? juce::Colour (0xffef4444) : palette.accent.brighter (0.28f).withAlpha (0.85f));
            g.fillRect (track.getX(), py - 0.75f, track.getWidth(), 1.5f);
        }

        if (clipping)
        {
            g.setColour (juce::Colour (0xffef4444));
            g.fillRoundedRectangle (track.getX(), track.getY(), track.getWidth(), 3.0f, 1.5f);
        }

        g.setColour (darkTheme ? juce::Colours::white.withAlpha (0.07f) : palette.border.withAlpha (0.22f));
        g.drawRoundedRectangle (track, 2.5f, 0.75f);
    }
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

    const float prevDb = displayedDb;
    const float prevAct = activity;
    // Fast onset, slower release. Exponential coefficients keep the displayed
    // response stable if UI ticks are delayed or the editor is reopened.
    const auto clamped = juce::jlimit (-12.0f, 0.0f, reductionDb);
    const auto timeConstant = clamped < displayedDb ? 0.045f : 0.22f;
    const auto coefficient = 1.0f - std::exp (-frameSeconds / timeConstant);
    displayedDb += (clamped - displayedDb) * coefficient;

    const auto clampedActivity = juce::jlimit (0.0f, 1.0f, newActivity);
    const auto activityCoefficient = 1.0f - std::exp (-frameSeconds / 0.12f);
    activity += (clampedActivity - activity) * activityCoefficient;

    if (std::abs (displayedDb - prevDb) > 0.02f || std::abs (activity - prevAct) > 0.01f)
        repaint();
}

void FirstAudioProcessorEditor::CompressorMeter::paint (juce::Graphics& g)
{
    const auto& palette = paletteFor (darkTheme);
    const auto bounds = getLocalBounds().toFloat().reduced (1.0f);

    // Sleek horizontal right-to-left mastering Gain Reduction bar (honest 0..-12 dB scale,
    // sits cleanly below symmetric IN/OUT stereo meters right above the 2x2 telemetry footer!)
    if (getWidth() > getHeight() * 2)
    {
        auto lblFont = j37panel::panelFont (9.0f, juce::Font::bold);
        lblFont.setExtraKerningFactor (0.07f);
        auto tickFont = j37panel::panelFont (8.5f, juce::Font::plain);

        // Top row: "GR" on left, honest "-12   -9   -6   -3   0" micro-scale aligned to the bar
        const float topRowH = 11.0f;
        const float barY = bounds.getY() + topRowH + 2.0f;
        const float barH = juce::jlimit (6.0f, 9.0f, bounds.getBottom() - barY - 1.0f);
        const float trackX = bounds.getX() + 24.0f;
        const float trackW = juce::jmax (40.0f, bounds.getRight() - trackX - 1.0f);
        const auto track = juce::Rectangle<float> (trackX, barY, trackW, barH);

        g.setColour (palette.secondary.withAlpha (0.85f));
        g.setFont (lblFont);
        g.drawText ("GR",
                    juce::Rectangle<float> (bounds.getX(), barY - 2.0f, 22.0f, barH + 4.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        g.setFont (tickFont);
        constexpr int grMarks[5] { -12, -9, -6, -3, 0 };
        for (int i = 0; i < 5; ++i)
        {
            const float f = static_cast<float> (i) / 4.0f;
            const float tx = track.getX() + track.getWidth() * f;
            const auto just = (i == 0) ? juce::Justification::centredLeft
                                       : (i == 4 ? juce::Justification::centredRight
                                                 : juce::Justification::centred);
            const float boxX = (i == 0) ? tx : (i == 4 ? tx - 14.0f : tx - 10.0f);
            g.setColour (palette.secondary.withAlpha (i == 4 ? 0.80f : 0.55f));
            g.drawText (juce::String (grMarks[i]),
                        juce::roundToInt (boxX), juce::roundToInt (bounds.getY()),
                        (i == 4 ? 14 : 20), juce::roundToInt (topRowH), just, false);
        }

        // Recessed obsidian trough + subtle vertical -9, -6, -3 dB tick dividers
        g.setColour (darkTheme ? juce::Colours::black.withAlpha (0.46f)
                               : palette.readout.darker (0.14f));
        g.fillRoundedRectangle (track, 3.0f);

        g.setColour (juce::Colours::white.withAlpha (darkTheme ? 0.08f : 0.16f));
        for (float f : { 0.25f, 0.50f, 0.75f })
        {
            const float tx = track.getX() + track.getWidth() * f;
            g.drawVerticalLine (juce::roundToInt (tx), track.getY() + 1.0f, track.getBottom() - 1.0f);
        }

        // Right-to-left gain reduction bar pulling smoothly leftward from 0 dB (amber-gold matching footer GR)
        const float frac = juce::jlimit (0.0f, 1.0f, -displayedDb / 12.0f);
        if (frac > 0.004f)
        {
            const float fillW = juce::jmax (3.0f, (track.getWidth() - 2.0f) * frac);
            const auto fillRect = juce::Rectangle<float> (
                track.getRight() - 1.0f - fillW, track.getY() + 1.0f, fillW, track.getHeight() - 2.0f);
            juce::ColourGradient grGrad (
                juce::Colour (0xfffbbf24), fillRect.getX(), 0.0f,
                juce::Colour (0xffb45309), fillRect.getRight(), 0.0f, false);
            grGrad.addColour (0.45, juce::Colour (0xfff59e0b));
            g.setGradientFill (grGrad);
            g.fillRoundedRectangle (fillRect, 2.0f);

            // Crisp bright leading edge on the left excursion tip
            g.setColour (juce::Colour (0xfffef3c7).withAlpha (0.90f));
            g.fillRect (fillRect.getX(), fillRect.getY(), 1.5f, fillRect.getHeight());
        }
        else
        {
            g.setColour (juce::Colour (0xfff59e0b).withAlpha (0.35f));
            g.fillRect (track.getRight() - 2.5f, track.getY() + 1.5f, 1.5f, track.getHeight() - 3.0f);
        }

        g.setColour (darkTheme ? juce::Colours::white.withAlpha (0.09f) : palette.border.withAlpha (0.24f));
        g.drawRoundedRectangle (track, 3.0f, 0.75f);
        return;
    }

    // Vertical fallback (used only if laid out in a tall narrow slot)
    if (getHeight() > getWidth() * 2)
    {
        const int titleH = 16;
        auto grTitleFont = j37panel::panelFont (10.0f, juce::Font::bold);
        grTitleFont.setExtraKerningFactor (0.06f);
        g.setColour (palette.secondary);
        g.setFont (grTitleFont);
        g.drawText ("GR", juce::Rectangle<int> (0, 0, getWidth(), titleH),
                    juce::Justification::centred, false);

        const float barTop = bounds.getY() + static_cast<float> (titleH + 2);
        const float barH = juce::jmax (36.0f, bounds.getBottom() - barTop - 4.0f);
        const float barW = juce::jlimit (7.0f, 9.0f, bounds.getWidth() - 10.0f);
        const auto track = juce::Rectangle<float> (
            bounds.getCentreX() - barW * 0.5f, barTop, barW, barH);

        // Recessed hardware LED ladder housing (matching IN / OUT meter depth)
        g.setColour (darkTheme ? juce::Colours::black.withAlpha (0.48f)
                               : palette.readout.darker (0.14f));
        g.fillRoundedRectangle (track, 2.5f);

        // Discrete hardware LED cell ladder (unlit recessed dark cells down the full column,
        // lighting cleanly top-down in crisp studio coral-red segments like SSL / FabFilter Pro-C 2!)
        const float cellStep = 4.5f;
        const float cellH = 2.8f;
        const float innerX = track.getX() + 1.5f;
        const float innerW = juce::jmax (2.0f, track.getWidth() - 3.0f);
        const float frac = juce::jlimit (0.0f, 1.0f, -displayedDb / 12.0f);
        const float litBottomY = track.getY() + 2.0f + (track.getHeight() - 4.0f) * frac;
        const auto grBaseCol = juce::Colour (0xffe05d52); // refined studio coral-crimson (universal GR ink)
        const auto grHotCol  = juce::Colour (0xffef4444);

        for (float cy = track.getY() + 2.0f; cy + cellH <= track.getBottom() - 2.0f; cy += cellStep)
        {
            const float cellNorm = (cy - track.getY()) / juce::jmax (1.0f, track.getHeight());
            const bool isLit = (frac > 0.005f) && (cy < litBottomY);
            if (isLit)
            {
                const auto segCol = grBaseCol.interpolatedWith (grHotCol, juce::jlimit (0.0f, 1.0f, cellNorm * 1.4f));
                g.setColour (segCol.withAlpha (0.26f));
                g.fillRoundedRectangle (innerX - 0.6f, cy - 0.4f, innerW + 1.2f, cellH + 0.8f, 1.2f);
                g.setColour (segCol);
                g.fillRoundedRectangle (innerX, cy, innerW, cellH, 1.0f);
            }
            else
            {
                // Unlit dark hardware LED glass cell so the full ladder reads as a real meter bridge
                g.setColour (darkTheme ? juce::Colours::white.withAlpha (0.045f)
                                       : palette.border.withAlpha (0.18f));
                g.fillRoundedRectangle (innerX, cy, innerW, cellH, 1.0f);
            }
        }

        g.setColour (darkTheme ? juce::Colours::white.withAlpha (0.08f) : palette.border.withAlpha (0.24f));
        g.drawRoundedRectangle (track, 2.5f, 0.75f);
        return;
    }

    g.setColour (palette.background.darker (0.22f));
    g.fillRoundedRectangle (bounds, 5.0f);
    g.setColour (palette.border.withAlpha (0.40f));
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
    const float clamped = juce::jlimit (0.0f, 1.0f, newTotal);
    bool changed = std::abs (clamped - total) > 0.002f;
    for (std::size_t i = 0; ! changed && i < principleCount; ++i)
        if (std::abs (newShares[i] - shares[i]) > 0.002f)
            changed = true;
    shares = newShares;
    total = clamped;
    if (changed)
        repaint();
}

void FirstAudioProcessorEditor::MixBar::paint (juce::Graphics& g)
{
    const auto& palette = paletteFor (darkTheme);

    auto area = getLocalBounds().toFloat();
    if (area.getWidth() < 60.0f || area.getHeight() < 18.0f)
        return;

    auto heading = area.removeFromTop (12.0f);
    g.setColour (palette.accent);
    g.setFont (j37panel::panelFont (9.5f, juce::Font::bold));
    g.drawText ("SATURATION MIX", heading.reduced (1.0f, 0.0f),
                juce::Justification::centredLeft, false);
    g.setColour (total > 0.005f ? palette.text : palette.secondary);
    g.setFont (j37panel::numericFont (9.5f, juce::Font::bold));
    g.drawText ("AMOUNT " + juce::String (juce::roundToInt (total * 100.0f)) + "%",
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
        if (cell.getHeight() < 22.0f)
        {
            const auto compactInk = share > 0.35f
                                        ? (ink.getPerceivedBrightness() > 0.55f ? juce::Colour (0xff0b0f14)
                                                                                : juce::Colours::white)
                                        : palette.secondary;
            g.setColour (compactInk);
            g.setFont (shrinkingFont (principleNames[p], 8.5f, juce::Font::bold, cell.getWidth() - 4.0f));
            g.drawText (principleNames[p], cell.reduced (2.0f, 0.0f).toNearestInt(),
                        juce::Justification::centred, true);
            continue;
        }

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
