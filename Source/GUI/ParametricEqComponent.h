// =============================================================================
//  Mix Box V4 Parametric EQ Graph Component (P6b, §5.2.1, §7.4 touch-native).
//
//  Plots a 256-point log-frequency curve directly from mibox::ParametricEq
//  (exact same RBJ biquad coefficients as the audio thread), renders 5-12
//  draggable band nodes with adaptive desktop (14 px) vs touch (32 px) hit
//  radii, supports Shift-fine drag, double-click band reset, wheel Q, crisp
//  Hz/dB axis labels, live selected-band readout pill, and host gesture hooks.
// =============================================================================
#pragma once

#include "DSP/ParametricEq.h"
#include "GUI/FormFactor.h"
#include "GUI/PanelPaint.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cmath>
#include <functional>

namespace mibox::ui
{
    class ParametricEqComponent final : public juce::Component
    {
    public:
        static constexpr int curvePoints = 256;

        std::function<void (const ParametricEqParams&)> onParamsChanged;
        std::function<void (int)> onSelectionChanged;
        std::function<void()> onGestureBegin;
        std::function<void()> onGestureEnd;

        ParametricEqComponent()
        {
            setWantsKeyboardFocus (true);
            setTitle ("Parametric EQ graph");
            previewEq.prepare (48000.0);
            setParams (ParametricEqParams::makeDefault());
        }

        void setFormFactor (UiFormFactor ff) noexcept { formFactor = ff; }

        void setPaletteColours (juce::Colour bgIn,
                                juce::Colour gridIn,
                                juce::Colour zeroLineIn,
                                juce::Colour accentIn,
                                juce::Colour nodeStrokeIn)
        {
            bgColour = bgIn;
            gridColour = gridIn;
            zeroLineColour = zeroLineIn;
            accentColour = accentIn;
            nodeStrokeColour = nodeStrokeIn;
            repaint();
        }

        void setParams (const ParametricEqParams& next)
        {
            params = next;
            previewEq.setParams (params, true);
            recomputeCurve();
            repaint();
        }

        void setBypassed (bool nextBypassed)
        {
            if (bypassed == nextBypassed)
                return;
            bypassed = nextBypassed;
            repaint();
        }

        bool isBypassed() const noexcept { return bypassed; }

        std::function<void ()> onToggleBypass;

        void setSpectrumBandsDb (const std::array<float, 24>& bandsDb)
        {
            bool changed = false;
            for (std::size_t i = 0; i < 24; ++i)
            {
                const float clamped = juce::jlimit (-90.0f, 6.0f, bandsDb[i]);
                if (std::abs (clamped - spectrumDb[i]) > 0.35f)
                {
                    spectrumDb[i] = clamped;
                    changed = true;
                }
            }
            if (changed)
                repaint();
        }

        void setLiveDynGainDb (const std::array<float, maxEqBands>& next)
        {
            bool changed = false;
            for (std::size_t i = 0; i < maxEqBands; ++i)
            {
                const float clamped = juce::jlimit (-24.0f, 24.0f, next[i]);
                if (std::abs (clamped - liveDynGainDb[i]) > 0.08f)
                {
                    liveDynGainDb[i] = clamped;
                    changed = true;
                }
            }
            if (changed)
            {
                recomputeLiveDynCurve();
                repaint();
            }
        }

        const ParametricEqParams& getParams() const noexcept { return params; }

        int getSelectedBand() const noexcept { return selectedBand; }

        void resetFlat()
        {
            setParams (ParametricEqParams::makeDefault());
            if (onParamsChanged)
                onParamsChanged (params);
        }

        int addBandAt (float freqHz, float gainDb = 0.0f)
        {
            if (params.activeBands >= static_cast<int> (maxEqBands))
                return -1;

            const int idx = params.activeBands++;
            auto& b = params.bands[static_cast<std::size_t> (idx)];
            b.freqHz = juce::jlimit (20.0f, 20000.0f, freqHz);
            b.gainDb = juce::jlimit (-18.0f, 18.0f, gainDb);
            b.q = 1.0f;
            b.type = EqBandType::bell;
            b.enabled = true;
            selectedBand = idx;
            previewEq.setParams (params, true);
            recomputeCurve();
            repaint();
            if (onParamsChanged)
                onParamsChanged (params);
            return idx;
        }

        bool removeBand (int index)
        {
            // Bands 0..4 are the five permanent bands and cannot be removed.
            if (index < static_cast<int> (minEqBands) || index >= params.activeBands)
                return false;

            for (int i = index; i + 1 < params.activeBands; ++i)
                params.bands[static_cast<std::size_t> (i)]
                    = params.bands[static_cast<std::size_t> (i + 1)];
            --params.activeBands;
            params.bands[static_cast<std::size_t> (params.activeBands)].enabled = false;
            selectedBand = juce::jlimit (0, params.activeBands - 1, selectedBand);
            previewEq.setParams (params, true);
            recomputeCurve();
            repaint();
            if (onSelectionChanged)
                onSelectionChanged (selectedBand);
            if (onParamsChanged)
                onParamsChanged (params);
            return true;
        }

        static float xToHz (float x, juce::Rectangle<float> plot) noexcept
        {
            const float t = juce::jlimit (
                0.0f, 1.0f, (x - plot.getX()) / juce::jmax (1.0f, plot.getWidth()));
            return 20.0f * std::pow (1000.0f, t);
        }

        static float hzToX (float hz, juce::Rectangle<float> plot) noexcept
        {
            const float clamped = juce::jlimit (20.0f, 20000.0f, hz);
            const float t = std::log10 (clamped / 20.0f) / 3.0f;
            return plot.getX() + t * plot.getWidth();
        }

        static float yToDb (float y, juce::Rectangle<float> plot) noexcept
        {
            const float t = juce::jlimit (
                0.0f, 1.0f, (plot.getBottom() - y) / juce::jmax (1.0f, plot.getHeight()));
            return juce::jmap (t, -18.0f, 18.0f);
        }

        static float dbToY (float db, juce::Rectangle<float> plot) noexcept
        {
            const float clamped = juce::jlimit (-18.0f, 18.0f, db);
            const float t = (clamped + 18.0f) / 36.0f;
            return plot.getBottom() - t * plot.getHeight();
        }

        void paint (juce::Graphics& g) override
        {
            const auto plot = plotBounds();
            g.setColour (bgColour);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);

            const bool isDark = bgColour.getPerceivedBrightness() < 0.5f;
            const auto labelInk = isDark ? zeroLineColour.brighter (0.55f)
                                         : zeroLineColour.darker (0.45f);
            g.setFont (j37panel::numericFont (9.5f, juce::Font::plain));

            // Grid lines + Hz labels
            constexpr float freqLines[] { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f };
            constexpr const char* freqLabels[] { "50", "100", "200", "500", "1k", "2k", "5k", "10k" };
            for (std::size_t i = 0; i < 8; ++i)
            {
                const float x = hzToX (freqLines[i], plot);
                g.setColour (gridColour);
                g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
                g.setColour (labelInk);
                g.drawText (freqLabels[i], juce::roundToInt (x) - 14,
                            juce::roundToInt (plot.getBottom()) + 1, 28, 12,
                            juce::Justification::centred, false);
            }

            // Grid lines + dB labels
            constexpr float dbLines[] { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f };
            constexpr const char* dbLabels[] { "-12", "-6", "0", "+6", "+12" };
            for (std::size_t i = 0; i < 5; ++i)
            {
                const float y = dbToY (dbLines[i], plot);
                g.setColour (i == 2 ? zeroLineColour : gridColour);
                g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
                g.setColour (labelInk);
                g.drawText (dbLabels[i], 2, juce::roundToInt (y) - 6, 22, 12,
                            juce::Justification::centredRight, false);
            }

            // Live real-time spectrum analyzer backdrop (24 log-spaced bands from SpectrumAnalyser)
            {
                float maxSpec = -90.0f;
                for (float v : spectrumDb)
                    maxSpec = juce::jmax (maxSpec, v);
                if (maxSpec > -84.0f)
                {
                    juce::Path specFill;
                    juce::Path specLine;
                    for (std::size_t b = 0; b < 24; ++b)
                    {
                        const float t = (static_cast<float> (b) + 0.5f) / 24.0f;
                        const float x = plot.getX() + t * plot.getWidth();
                        const float norm = juce::jlimit (0.0f, 1.0f, (spectrumDb[b] + 72.0f) / 72.0f);
                        const float y = plot.getBottom() - norm * plot.getHeight() * 0.92f;
                        if (b == 0)
                        {
                            specFill.startNewSubPath (plot.getX(), plot.getBottom());
                            specFill.lineTo (x, y);
                            specLine.startNewSubPath (x, y);
                        }
                        else
                        {
                            specFill.lineTo (x, y);
                            specLine.lineTo (x, y);
                        }
                    }
                    specFill.lineTo (plot.getRight(), plot.getBottom());
                    specFill.closeSubPath();

                    juce::ColourGradient sg (
                        accentColour.withAlpha (0.16f), 0.0f, plot.getY(),
                        accentColour.withAlpha (0.02f), 0.0f, plot.getBottom(), false);
                    g.setGradientFill (sg);
                    g.fillPath (specFill);
                    g.setColour (accentColour.withAlpha (0.28f));
                    g.strokePath (specLine, juce::PathStrokeType (1.1f, juce::PathStrokeType::curved,
                                                                  juce::PathStrokeType::rounded));
                }
            }

            // 256-point response path + subtle 0-dB translucent fill (Pro-Q style)
            const float zeroY = dbToY (0.0f, plot);
            curvePath.clear();
            juce::Path fillPath;
            for (int i = 0; i < curvePoints; ++i)
            {
                const float t = static_cast<float> (i) / static_cast<float> (curvePoints - 1);
                const float x = plot.getX() + t * plot.getWidth();
                const float y = dbToY (curveDb[static_cast<std::size_t> (i)], plot);
                if (i == 0)
                {
                    curvePath.startNewSubPath (x, y);
                    fillPath.startNewSubPath (x, zeroY);
                    fillPath.lineTo (x, y);
                }
                else
                {
                    curvePath.lineTo (x, y);
                    fillPath.lineTo (x, y);
                }
            }
            fillPath.lineTo (plot.getRight(), zeroY);
            fillPath.closeSubPath();
            g.setColour (accentColour.withAlpha (0.11f));
            g.fillPath (fillPath);

            g.setColour (accentColour);
            g.strokePath (curvePath, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                           juce::PathStrokeType::rounded));

            // Pro-Q style dynamic range envelope + live animated dynamic curve
            bool anyDynRange = false;
            bool anyDynLive = false;
            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                if (bandSupportsGain (params.bands[bi].type))
                {
                    if (std::abs (params.bands[bi].dynRangeDb) >= 0.05f)
                        anyDynRange = true;
                    if (std::abs (liveDynGainDb[bi]) >= 0.05f)
                        anyDynLive = true;
                }
            }

            if (anyDynRange)
            {
                juce::Path dynFill;
                for (int i = 0; i < curvePoints; ++i)
                {
                    const float t = static_cast<float> (i) / static_cast<float> (curvePoints - 1);
                    const float x = plot.getX() + t * plot.getWidth();
                    const float y = dbToY (dynRangeCurveDb[static_cast<std::size_t> (i)], plot);
                    if (i == 0)
                        dynFill.startNewSubPath (x, y);
                    else
                        dynFill.lineTo (x, y);
                }
                for (int i = curvePoints - 1; i >= 0; --i)
                {
                    const float t = static_cast<float> (i) / static_cast<float> (curvePoints - 1);
                    const float x = plot.getX() + t * plot.getWidth();
                    const float y = dbToY (curveDb[static_cast<std::size_t> (i)], plot);
                    dynFill.lineTo (x, y);
                }
                dynFill.closeSubPath();
                g.setColour (juce::Colour (0xfff59e0b).withAlpha (0.14f));
                g.fillPath (dynFill);
            }

            if (anyDynLive)
            {
                juce::Path livePath;
                for (int i = 0; i < curvePoints; ++i)
                {
                    const float t = static_cast<float> (i) / static_cast<float> (curvePoints - 1);
                    const float x = plot.getX() + t * plot.getWidth();
                    const float y = dbToY (liveCurveDb[static_cast<std::size_t> (i)], plot);
                    if (i == 0)
                        livePath.startNewSubPath (x, y);
                    else
                        livePath.lineTo (x, y);
                }
                g.setColour ((isDark ? juce::Colour (0xfffbbf24) : juce::Colour (0xff92400e)).withAlpha (0.90f));
                g.strokePath (livePath, juce::PathStrokeType (1.75f, juce::PathStrokeType::curved,
                                                              juce::PathStrokeType::rounded));
            }

            // Band nodes (+ Pro-Q style dynamic stems, outer halo, draggable top/bottom arrows)
            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                const auto& band = params.bands[bi];
                const bool hasGain = bandSupportsGain (band.type);
                const bool isSel = (b == selectedBand);
                const float nx = hzToX (band.freqHz, plot);
                const float ny = dbToY (hasGain ? band.gainDb : 0.0f, plot);
                const bool hasDyn = hasGain && std::abs (band.dynRangeDb) >= 0.05f;
                const bool hasLive = hasGain && std::abs (liveDynGainDb[bi]) >= 0.05f;
                const auto dynCol = (band.dynRangeDb < 0.0f
                                     || (std::abs (band.dynRangeDb) < 0.05f && liveDynGainDb[bi] < 0.0f))
                                        ? juce::Colour (0xfff59e0b)
                                        : juce::Colour (0xff34d399);

                // Always-discoverable outer dynamic halo + drag pips on selected gain band
                if (hasGain && isSel && ! hasDyn)
                {
                    const float pipDist = 17.0f;
                    g.setColour (juce::Colour (0xfff59e0b).withAlpha (0.38f));
                    g.drawEllipse (nx - 14.0f, ny - 14.0f, 28.0f, 28.0f, 1.15f);
                    // Up arrow (expand) and down arrow (compress)
                    const auto drawArrow = [&] (float dirY, juce::Colour col)
                    {
                        const float ay = ny + dirY * pipDist;
                        juce::Path tri;
                        tri.addTriangle (nx, ay + dirY * 4.5f, nx - 4.0f, ay, nx + 4.0f, ay);
                        g.setColour (col.withAlpha (hoveredDynBand == b ? 0.95f : 0.65f));
                        g.fillPath (tri);
                    };
                    drawArrow (-1.0f, juce::Colour (0xff34d399));
                    drawArrow ( 1.0f, juce::Colour (0xfff59e0b));
                }

                if (hasDyn)
                {
                    const float dyEnd = dbToY (band.gainDb + band.dynRangeDb, plot);
                    const float dyLive = dbToY (band.gainDb + liveDynGainDb[bi], plot);

                    // Translucent vertical dynamic range ribbon
                    g.setColour (dynCol.withAlpha (isSel ? 0.22f : 0.14f));
                    g.fillRoundedRectangle (
                        nx - 4.5f, juce::jmin (ny, dyEnd), 9.0f, std::abs (dyEnd - ny), 4.0f);

                    // Dashed range guide line
                    float dashes[2] { 3.0f, 2.5f };
                    juce::Path stem;
                    stem.startNewSubPath (nx, ny);
                    stem.lineTo (nx, dyEnd);
                    juce::Path dashed;
                    juce::PathStrokeType (1.4f).createDashedStroke (dashed, stem, dashes, 2);
                    g.setColour (dynCol.withAlpha (0.78f));
                    g.fillPath (dashed);

                    // Real-time live dynamic excursion bar + pulsing live ring
                    if (hasLive)
                    {
                        g.setColour (dynCol);
                        g.drawLine (nx, ny, nx, dyLive, 3.6f);
                        g.setColour (dynCol.withAlpha (0.35f));
                        g.fillEllipse (nx - 6.0f, dyLive - 6.0f, 12.0f, 12.0f);
                        g.setColour (dynCol);
                        g.fillEllipse (nx - 3.0f, dyLive - 3.0f, 6.0f, 6.0f);
                    }

                    // Draggable endpoint target cap
                    const float capR = (isSel && (draggingDyn || hoveredDynBand == b)) ? 5.6f : 4.4f;
                    g.setColour (bgColour);
                    g.fillEllipse (nx - capR, dyEnd - capR, capR * 2.0f, capR * 2.0f);
                    g.setColour (dynCol);
                    g.drawEllipse (nx - capR, dyEnd - capR, capR * 2.0f, capR * 2.0f, 1.9f);
                    // Outer dynamic halo ring on the main node when DYN is active
                    g.setColour (dynCol.withAlpha (isSel ? 0.55f : 0.30f));
                    g.drawEllipse (nx - 12.5f, ny - 12.5f, 25.0f, 25.0f, 1.3f);
                }

                if (b == hoveredBand && ! isSel)
                {
                    g.setColour (accentColour.withAlpha (0.18f));
                    g.fillEllipse (nx - 10.0f, ny - 10.0f, 20.0f, 20.0f);
                }

                if (isSel)
                {
                    g.setColour (accentColour.withAlpha (0.28f));
                    g.fillEllipse (nx - 11.5f, ny - 11.5f, 23.0f, 23.0f);
                }

                const float nodeR = (isSel || b == hoveredBand) ? 7.0f : 5.5f;
                g.setColour (band.enabled ? accentColour : juce::Colour (0xff64748b));
                g.fillEllipse (nx - nodeR, ny - nodeR, nodeR * 2.0f, nodeR * 2.0f);
                g.setColour (nodeStrokeColour);
                g.drawEllipse (nx - nodeR, ny - nodeR, nodeR * 2.0f, nodeR * 2.0f, 1.5f);

                if (isSel || b == hoveredBand)
                {
                    g.setColour (accentColour.getPerceivedBrightness() > 0.55f
                                     ? juce::Colour (0xff0b0f14)
                                     : juce::Colours::white);
                    g.setFont (j37panel::numericFont (8.5f, juce::Font::bold));
                    g.drawText (juce::String (b + 1),
                                juce::Rectangle<float> (nx - nodeR, ny - nodeR, nodeR * 2.0f, nodeR * 2.0f).toNearestInt(),
                                juce::Justification::centred, false);
                }
            }

            // Live selected-band readout pill (top-left inside plot, dynamically sized)
            if (selectedBand >= 0 && selectedBand < params.activeBands)
            {
                const auto& sel = params.bands[static_cast<std::size_t> (selectedBand)];
                const juce::String freqStr = sel.freqHz >= 10000.0f
                                                 ? juce::String (sel.freqHz / 1000.0f, 1) + " kHz"
                                                 : (sel.freqHz >= 1000.0f
                                                        ? juce::String (sel.freqHz / 1000.0f, 2) + " kHz"
                                                        : juce::String (juce::roundToInt (sel.freqHz)) + " Hz");
                const float cleanGain = std::round (sel.gainDb * 10.0f) * 0.1f + 0.0f;
                const juce::String gainStr
                    = (cleanGain >= 0.0f ? "+" : "") + juce::String (cleanGain, 1) + " dB";
                const auto sep = juce::String::fromUTF8 (" \xc2\xb7 ");
                juce::String text = "B" + juce::String (selectedBand + 1) + sep
                                    + typeLabel (sel.type) + sep + freqStr + sep
                                    + gainStr + sep + "Q " + juce::String (sel.q, 2);
                if (bandSupportsGain (sel.type) && std::abs (sel.dynRangeDb) >= 0.05f)
                {
                    const float cleanDyn = std::round (sel.dynRangeDb * 10.0f) * 0.1f + 0.0f;
                    const float cleanLive = std::round (liveDynGainDb[static_cast<std::size_t> (selectedBand)] * 10.0f) * 0.1f + 0.0f;
                    text += sep + "DYN " + (cleanDyn >= 0.0f ? "+" : "") + juce::String (cleanDyn, 1)
                            + " dB" + sep + "THR " + juce::String (juce::roundToInt (sel.dynThresholdDb)) + " dB";
                    if (std::abs (cleanLive) >= 0.05f)
                        text += sep + "LIVE " + (cleanLive >= 0.0f ? "+" : "") + juce::String (cleanLive, 1) + " dB";
                }
                const auto pillFont = j37panel::numericFont (10.0f, juce::Font::bold);
                const float pillW = juce::jmin (
                    plot.getWidth() - 12.0f,
                    juce::jmax (160.0f, juce::GlyphArrangement::getStringWidth (pillFont, text) + 16.0f));
                auto pill = juce::Rectangle<float> (plot.getX() + 6.0f, plot.getY() + 4.0f, pillW, 19.0f);
                g.setColour (bgColour.withAlpha (0.90f));
                g.fillRoundedRectangle (pill, 5.0f);
                g.setColour (accentColour.withAlpha (0.60f));
                g.drawRoundedRectangle (pill, 5.0f, 1.0f);
                g.setColour (j37panel::readableAccentInk (accentColour, isDark));
                g.setFont (pillFont);
                g.drawText (text, pill.toNearestInt().reduced (6, 0),
                            juce::Justification::centredLeft, true);
            }

            if (bypassed)
            {
                const auto full = getLocalBounds().toFloat();
                g.setColour (isDark ? juce::Colour (0x6e080b10) : juce::Colour (0x66f2efe9));
                g.fillRoundedRectangle (full, 8.0f);
                const auto badge = juce::Rectangle<float> (full.getX() + 10.0f, full.getBottom() - 26.0f, 76.0f, 18.0f);
                g.setColour (juce::Colour (0xd80b0e13));
                g.fillRoundedRectangle (badge, 4.0f);
                g.setColour (juce::Colour (0x88ef4444));
                g.drawRoundedRectangle (badge, 4.0f, 0.9f);
                g.setColour (juce::Colour (0xff5a6270));
                g.fillEllipse (badge.getX() + 6.0f, badge.getCentreY() - 2.5f, 5.0f, 5.0f);
                g.setColour (juce::Colours::white.withAlpha (0.82f));
                g.setFont (j37panel::numericFont (8.2f, juce::Font::bold));
                g.drawText ("BYPASSED", badge.withTrimmedLeft (13.0f).toNearestInt(),
                            juce::Justification::centred, false);
            }

            if (hasKeyboardFocus (false))
            {
                g.setColour (accentColour);
                g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 8.0f, 2.0f);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            if (e.source.isTouch())
                return;
            const auto plot = plotBounds();
            const int dynHit = hitTestDynHandle (e.position, plot);
            const int hit = (dynHit >= 0) ? -1 : hitTestBand (e.position, plot);
            if (hit != hoveredBand || dynHit != hoveredDynBand)
            {
                hoveredBand = hit;
                hoveredDynBand = dynHit;
                setMouseCursor (hoveredDynBand >= 0 ? juce::MouseCursor::UpDownResizeCursor
                                                    : (hoveredBand >= 0 ? juce::MouseCursor::DraggingHandCursor
                                                                        : juce::MouseCursor::NormalCursor));
                repaint();
            }
        }

        void mouseExit (const juce::MouseEvent&) override
        {
            if (hoveredBand != -1 || hoveredDynBand != -1)
            {
                hoveredBand = -1;
                hoveredDynBand = -1;
                setMouseCursor (juce::MouseCursor::NormalCursor);
                repaint();
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (bypassed)
            {
                const auto full = getLocalBounds().toFloat();
                const auto badge = juce::Rectangle<float> (full.getX() + 10.0f, full.getBottom() - 26.0f, 76.0f, 18.0f);
                if (badge.contains (e.position) && onToggleBypass)
                {
                    onToggleBypass();
                    return;
                }
            }
            const auto plot = plotBounds();
            const int dynHit = hitTestDynHandle (e.position, plot);
            if (dynHit >= 0)
            {
                const bool selChanged = (selectedBand != dynHit);
                selectedBand = dynHit;
                dragging = true;
                draggingDyn = true;
                dragLastPos = e.position;
                if (selChanged && onSelectionChanged)
                    onSelectionChanged (selectedBand);
                if (onGestureBegin)
                    onGestureBegin();
                repaint();
                return;
            }

            const int closest = hitTestBand (e.position, plot);

            if (closest >= 0)
            {
                const bool selChanged = (selectedBand != closest);
                selectedBand = closest;
                dragging = true;
                draggingDyn = e.mods.isAltDown()
                              && bandSupportsGain (params.bands[static_cast<std::size_t> (closest)].type);
                dragLastPos = e.position;
                if (selChanged && onSelectionChanged)
                    onSelectionChanged (selectedBand);
                if (onGestureBegin)
                    onGestureBegin();
                repaint();
            }
            else if (plot.contains (e.position) && ! e.mods.isPopupMenu())
            {
                if (addBandAt (xToHz (e.position.x, plot), yToDb (e.position.y, plot)) >= 0)
                {
                    dragging = true;
                    draggingDyn = false;
                    dragLastPos = e.position;
                    if (onGestureBegin)
                        onGestureBegin();
                }
            }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging || selectedBand < 0 || selectedBand >= params.activeBands)
                return;

            const auto plot = plotBounds();
            auto& band = params.bands[static_cast<std::size_t> (selectedBand)];
            const bool hasGain = bandSupportsGain (band.type);

            if (draggingDyn && hasGain)
            {
                const float targetDb = yToDb (e.position.y, plot);
                const float newDyn = juce::jlimit (-18.0f, 18.0f, targetDb - band.gainDb);
                band.dynRangeDb = std::abs (newDyn) < 0.15f ? 0.0f : newDyn;
                dragLastPos = e.position;
                band.enabled = true;
                previewEq.setParams (params, true);
                recomputeCurve();
                repaint();
                if (onParamsChanged)
                    onParamsChanged (params);
                return;
            }
            if (e.mods.isShiftDown() || e.mods.isCommandDown())
            {
                const float dx = (e.position.x - dragLastPos.x) * 0.1f;
                const float curX = hzToX (band.freqHz, plot) + dx;
                band.freqHz = xToHz (curX, plot);
                if (hasGain)
                {
                    const float dy = (e.position.y - dragLastPos.y) * 0.1f;
                    const float curY = dbToY (band.gainDb, plot) + dy;
                    band.gainDb = yToDb (curY, plot);
                }
            }
            else
            {
                band.freqHz = xToHz (e.position.x, plot);
                if (hasGain)
                    band.gainDb = yToDb (e.position.y, plot);
            }
            dragLastPos = e.position;
            band.enabled = true;
            previewEq.setParams (params, true);
            recomputeCurve();
            repaint();
            if (onParamsChanged)
                onParamsChanged (params);
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragging)
            {
                dragging = false;
                draggingDyn = false;
                if (onGestureEnd)
                    onGestureEnd();
            }
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const auto plot = plotBounds();
            const int closest = hitTestBand (e.position, plot);
            if (closest >= 0 && closest < params.activeBands)
            {
                const auto def = ParametricEqParams::makeDefault();
                auto& b = params.bands[static_cast<std::size_t> (closest)];
                if (closest < static_cast<int> (minEqBands))
                    b = def.bands[static_cast<std::size_t> (closest)];
                else
                {
                    b.gainDb = 0.0f;
                    b.q = 1.0f;
                    b.dynRangeDb = 0.0f;
                    b.dynThresholdDb = -18.0f;
                }
                selectedBand = closest;
                if (onGestureBegin)
                    onGestureBegin();
                previewEq.setParams (params, true);
                recomputeCurve();
                repaint();
                if (onSelectionChanged)
                    onSelectionChanged (selectedBand);
                if (onParamsChanged)
                    onParamsChanged (params);
                if (onGestureEnd)
                    onGestureEnd();
            }
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            const int targetBand = (hoveredBand >= 0 && hoveredBand < params.activeBands)
                                       ? hoveredBand
                                       : selectedBand;
            if (targetBand < 0 || targetBand >= params.activeBands || std::abs (wheel.deltaY) < 1e-4f)
                return;
            const bool bandChanged = (selectedBand != targetBand);
            selectedBand = targetBand;
            if (bandChanged && onSelectionChanged)
                onSelectionChanged (selectedBand);
            auto& band = params.bands[static_cast<std::size_t> (selectedBand)];
            const bool fine = e.mods.isShiftDown() || e.mods.isCommandDown();
            const float factor = std::pow (2.0f, wheel.deltaY * (fine ? 0.25f : 0.90f));
            band.q = juce::jlimit (0.1f, 18.0f, band.q * factor);
            if (onGestureBegin)
                onGestureBegin();
            previewEq.setParams (params, true);
            recomputeCurve();
            repaint();
            if (onParamsChanged)
                onParamsChanged (params);
            if (onGestureEnd)
                onGestureEnd();
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            if (params.activeBands <= 0)
                return false;
            if (key.isKeyCode ('['))
            {
                selectedBand = (selectedBand + params.activeBands - 1) % params.activeBands;
                if (onSelectionChanged)
                    onSelectionChanged (selectedBand);
                repaint();
                if (onParamsChanged)
                    onParamsChanged (params);
                return true;
            }
            if (key.isKeyCode (']'))
            {
                selectedBand = (selectedBand + 1) % params.activeBands;
                if (onSelectionChanged)
                    onSelectionChanged (selectedBand);
                repaint();
                if (onParamsChanged)
                    onParamsChanged (params);
                return true;
            }
            if (selectedBand < 0 || selectedBand >= params.activeBands)
                return false;

            auto& band = params.bands[static_cast<std::size_t> (selectedBand)];
            const bool fine = key.getModifiers().isShiftDown();
            bool edited = false;

            if (key == juce::KeyPress::leftKey || key == juce::KeyPress::rightKey)
            {
                const float ratio = fine ? 1.015f : 1.08f;
                band.freqHz = juce::jlimit (20.0f, 20000.0f,
                                            key == juce::KeyPress::rightKey ? band.freqHz * ratio
                                                                            : band.freqHz / ratio);
                edited = true;
            }
            else if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
            {
                const float delta = fine ? 0.2f : 1.0f;
                band.gainDb = juce::jlimit (-18.0f, 18.0f,
                                            band.gainDb + (key == juce::KeyPress::upKey ? delta : -delta));
                edited = true;
            }
            else if (key.isKeyCode ('+') || key.isKeyCode ('=') || key.isKeyCode ('-'))
            {
                const float mul = (key.isKeyCode ('-')) ? (1.0f / 1.12f) : 1.12f;
                band.q = juce::jlimit (0.1f, 18.0f, band.q * mul);
                edited = true;
            }
            else if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
            {
                if (removeBand (selectedBand))
                    return true;
            }
            else if (key == juce::KeyPress::returnKey || key == juce::KeyPress::spaceKey)
            {
                band.gainDb = 0.0f;
                band.q = 1.0f;
                edited = true;
            }

            if (edited)
            {
                band.enabled = true;
                if (onGestureBegin)
                    onGestureBegin();
                previewEq.setParams (params, true);
                recomputeCurve();
                repaint();
                if (onParamsChanged)
                    onParamsChanged (params);
                if (onGestureEnd)
                    onGestureEnd();
                return true;
            }
            return false;
        }

    private:
        static const char* typeLabel (EqBandType t) noexcept
        {
            switch (t)
            {
                case EqBandType::bell:      return "BELL";
                case EqBandType::lowShelf:  return "LO SHELF";
                case EqBandType::highShelf: return "HI SHELF";
                case EqBandType::highPass:  return "HP";
                case EqBandType::lowPass:   return "LP";
                case EqBandType::notch:     return "NOTCH";
            }
            return "BELL";
        }

        int hitTestBand (juce::Point<float> pos, juce::Rectangle<float> plot) const noexcept
        {
            const float hitRadius = static_cast<float> (tokensForFormFactor (formFactor).eqNodeHitRadius);
            int closest = -1;
            float bestDist = hitRadius;
            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto& band = params.bands[static_cast<std::size_t> (b)];
                const float nx = hzToX (band.freqHz, plot);
                const float ny = dbToY (
                    (band.type == EqBandType::highPass || band.type == EqBandType::lowPass
                     || band.type == EqBandType::notch)
                        ? 0.0f
                        : band.gainDb,
                    plot);
                const float dist = pos.getDistanceFrom ({ nx, ny });
                if (dist <= bestDist)
                {
                    bestDist = dist;
                    closest = b;
                }
            }
            return closest;
        }

        juce::Rectangle<float> plotBounds() const noexcept
        {
            return getLocalBounds().toFloat().withTrimmedLeft (28.0f).withTrimmedRight (12.0f)
                .withTrimmedTop (10.0f).withTrimmedBottom (18.0f);
        }

        static bool bandSupportsGain (EqBandType t) noexcept
        {
            return t == EqBandType::bell
                   || t == EqBandType::lowShelf
                   || t == EqBandType::highShelf;
        }

        int hitTestDynHandle (juce::Point<float> pos, juce::Rectangle<float> plot) const noexcept
        {
            const float hitRadius = juce::jmax (10.0f, static_cast<float> (tokensForFormFactor (formFactor).eqNodeHitRadius) * 0.75f);
            int closest = -1;
            float bestDist = hitRadius;
            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto& band = params.bands[static_cast<std::size_t> (b)];
                if (! bandSupportsGain (band.type))
                    continue;
                const float nx = hzToX (band.freqHz, plot);
                if (std::abs (band.dynRangeDb) >= 0.05f)
                {
                    const float dyEnd = dbToY (band.gainDb + band.dynRangeDb, plot);
                    const float dist = pos.getDistanceFrom ({ nx, dyEnd });
                    if (dist <= bestDist)
                    {
                        bestDist = dist;
                        closest = b;
                    }
                }
                else if (b == selectedBand)
                {
                    // Allow grabbing the discoverable top/bottom Pro-Q arrow pips directly!
                    const float ny = dbToY (band.gainDb, plot);
                    const float dUp = pos.getDistanceFrom ({ nx, ny - 18.0f });
                    const float dDn = pos.getDistanceFrom ({ nx, ny + 18.0f });
                    const float dist = juce::jmin (dUp, dDn);
                    if (dist <= 10.0f && dist <= bestDist)
                    {
                        bestDist = dist;
                        closest = b;
                    }
                }
            }
            return closest;
        }

        void recomputeCurve() noexcept
        {
            std::array<float, maxEqBands> dynRanges {};
            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                dynRanges[bi] = bandSupportsGain (params.bands[bi].type)
                                    ? params.bands[bi].dynRangeDb
                                    : 0.0f;
            }
            for (int i = 0; i < curvePoints; ++i)
            {
                const double t = static_cast<double> (i) / static_cast<double> (curvePoints - 1);
                const double hz = 20.0 * std::pow (1000.0, t);
                curveDb[static_cast<std::size_t> (i)]
                    = static_cast<float> (previewEq.magnitudeDb (hz));
                dynRangeCurveDb[static_cast<std::size_t> (i)]
                    = static_cast<float> (previewEq.magnitudeDbWithDyn (hz, dynRanges));
            }
            recomputeLiveDynCurve();
        }

        void recomputeLiveDynCurve() noexcept
        {
            for (int i = 0; i < curvePoints; ++i)
            {
                const double t = static_cast<double> (i) / static_cast<double> (curvePoints - 1);
                const double hz = 20.0 * std::pow (1000.0, t);
                liveCurveDb[static_cast<std::size_t> (i)]
                    = static_cast<float> (previewEq.magnitudeDbWithDyn (hz, liveDynGainDb));
            }
        }

        ParametricEq previewEq;
        ParametricEqParams params = ParametricEqParams::makeDefault();
        bool bypassed = false;
        std::array<float, curvePoints> curveDb {};
        std::array<float, curvePoints> dynRangeCurveDb {};
        std::array<float, curvePoints> liveCurveDb {};
        std::array<float, maxEqBands> liveDynGainDb {};
        std::array<float, 24> spectrumDb {
            -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f,
            -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f,
            -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f
        };
        juce::Path curvePath;
        UiFormFactor formFactor = UiFormFactor::desktopStandard;
        int selectedBand = 2;
        int hoveredBand = -1;
        int hoveredDynBand = -1;
        bool dragging = false;
        bool draggingDyn = false;
        juce::Point<float> dragLastPos {};
        juce::Colour bgColour { 0xff12161c };
        juce::Colour gridColour { 0xff232b36 };
        juce::Colour zeroLineColour { 0xff3a4658 };
        juce::Colour accentColour { 0xff34d399 };
        juce::Colour nodeStrokeColour { 0xff0d1014 };
    };
}
