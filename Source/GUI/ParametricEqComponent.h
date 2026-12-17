// =============================================================================
//  Mix Box V4 Parametric EQ Graph Component (P6b, §7.4 touch-native).
//
//  Plots a 256-point log-frequency curve directly from mibox::ParametricEq
//  (exact same RBJ biquad coefficients as the audio thread), renders 5-12
//  draggable band nodes with adaptive desktop (14 px) vs touch (32 px) hit
//  radii, supports mouse wheel Q + touch docked selected-band controls, and
//  never allocates inside paint().
// =============================================================================
#pragma once

#include "DSP/ParametricEq.h"
#include "GUI/FormFactor.h"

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

        ParametricEqComponent()
        {
            previewEq.prepare (48000.0);
            setParams (ParametricEqParams::makeDefault());
        }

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
            if (onParamsChanged)
                onParamsChanged (params);
            return true;
        }

        static float xToHz (float x, juce::Rectangle<float> plot) noexcept
        {
            const float t = juce::jlimit (0.0f, 1.0f, (x - plot.getX()) / juce::jmax (1.0f, plot.getWidth()));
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
            const float t = juce::jlimit (0.0f, 1.0f, (plot.getBottom() - y) / juce::jmax (1.0f, plot.getHeight()));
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

            // Grid lines (Hz and dB)
            g.setColour (gridColour);
            constexpr float freqLines[] { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f };
            for (const float hz : freqLines)
            {
                const float x = hzToX (hz, plot);
                g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            }
            constexpr float dbLines[] { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f };
            for (const float db : dbLines)
            {
                const float y = dbToY (db, plot);
                g.setColour (db > -0.5f && db < 0.5f ? zeroLineColour : gridColour);
                g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
            }

            // 256-point response path (pre-computed, zero alloc in audio; lightweight path)
            curvePath.clear();
            for (int i = 0; i < curvePoints; ++i)
            {
                const float t = static_cast<float> (i) / static_cast<float> (curvePoints - 1);
                const float x = plot.getX() + t * plot.getWidth();
                const float y = dbToY (curveDb[static_cast<std::size_t> (i)], plot);
                if (i == 0)
                    curvePath.startNewSubPath (x, y);
                else
                    curvePath.lineTo (x, y);
            }

            g.setColour (accentColour);
            g.strokePath (curvePath, juce::PathStrokeType (2.0f));

            // Band nodes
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

                if (b == selectedBand)
                {
                    g.setColour (accentColour.withAlpha (0.28f));
                    g.fillEllipse (nx - 11.0f, ny - 11.0f, 22.0f, 22.0f);
                }

                g.setColour (band.enabled ? accentColour : juce::Colour (0xff64748b));
                g.fillEllipse (nx - 5.5f, ny - 5.5f, 11.0f, 11.0f);
                g.setColour (nodeStrokeColour);
                g.drawEllipse (nx - 5.5f, ny - 5.5f, 11.0f, 11.0f, 1.5f);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const auto plot = plotBounds();
            const auto ff = resolveFormFactor (getWidth(), getHeight());
            const float hitRadius = static_cast<float> (tokensForFormFactor (ff).eqNodeHitRadius);
            const auto pos = e.position;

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

            if (closest >= 0)
            {
                selectedBand = closest;
                dragging = true;
                repaint();
            }
            else if (plot.contains (pos))
            {
                if (addBandAt (xToHz (pos.x, plot), yToDb (pos.y, plot)) >= 0)
                    dragging = true;
            }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging || selectedBand < 0 || selectedBand >= params.activeBands)
                return;

            const auto plot = plotBounds();
            auto& band = params.bands[static_cast<std::size_t> (selectedBand)];
            band.freqHz = xToHz (e.position.x, plot);
            band.gainDb = yToDb (e.position.y, plot);
            band.enabled = true;
            previewEq.setParams (params, true);
            recomputeCurve();
            repaint();
            if (onParamsChanged)
                onParamsChanged (params);
        }

        void mouseUp (const juce::MouseEvent&) override { dragging = false; }

        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
        {
            if (selectedBand < 0 || selectedBand >= params.activeBands)
                return;
            auto& band = params.bands[static_cast<std::size_t> (selectedBand)];
            const float factor = wheel.deltaY >= 0.0f ? 1.12f : 0.89f;
            band.q = juce::jlimit (0.1f, 18.0f, band.q * factor);
            previewEq.setParams (params, true);
            recomputeCurve();
            repaint();
            if (onParamsChanged)
                onParamsChanged (params);
        }

    private:
        juce::Rectangle<float> plotBounds() const noexcept
        {
            return getLocalBounds().toFloat().reduced (14.0f, 12.0f);
        }

        void recomputeCurve() noexcept
        {
            for (int i = 0; i < curvePoints; ++i)
            {
                const double t = static_cast<double> (i) / static_cast<double> (curvePoints - 1);
                const double hz = 20.0 * std::pow (1000.0, t);
                curveDb[static_cast<std::size_t> (i)]
                    = static_cast<float> (previewEq.magnitudeDb (hz));
            }
        }

        ParametricEq previewEq;
        ParametricEqParams params = ParametricEqParams::makeDefault();
        std::array<float, curvePoints> curveDb {};
        juce::Path curvePath;
        int selectedBand = 2;
        bool dragging = false;
        juce::Colour bgColour { 0xff12161c };
        juce::Colour gridColour { 0xff232b36 };
        juce::Colour zeroLineColour { 0xff3a4658 };
        juce::Colour accentColour { 0xff34d399 };
        juce::Colour nodeStrokeColour { 0xff0d1014 };
    };
}
