// =============================================================================
//  Mix Box V4 Live Technical Visualizer & 3D Studio Hardware Stage.
//
//  Gives every non-TAPE module (all 9 core modules + 5 non-EQ insert modules)
//  a dedicated, real-time visual centerpiece matching 02 · TAPE's studio craft:
//    * SATURATION & VINYL: photorealistic 3D hardware hero art fused with live
//      transfer curve / harmonic & surface micro-HUD telemetry.
//    * INPUT / OUTPUT / FILTER: live log-Hz frequency response + spectrum.
//    * DELAY / SPACE / DYNAMICS / RACK / AUTOTUNE / DRIVE: live signal graphs.
//
//  Message-thread only: reads published snapshots/parameter values; never
//  touches live DSP state or allocates on the audio thread.
// =============================================================================
#pragma once

#include "DSP/ClipperProcessor.h"
#include "Graph/ChainModel.h"
#include "GUI/PanelAssets.h"
#include "GUI/PanelPaint.h"
#include "ScaleDegrees.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cmath>
#include <vector>

namespace mibox::ui
{
    struct ModuleStageState
    {
        mibox::ModuleKind kind = mibox::ModuleKind::tape;
        int subView = 0;
        bool darkTheme = true;
        juce::Colour accent { 0xff34d399 };
        juce::Colour bg { 0xff10141b };
        juce::Colour text { 0xffe6edf5 };
        juce::Colour muted { 0xff8b96a8 };

        // General live telemetry
        float inputDb = -60.0f;
        float outputDb = -60.0f;
        float grDb = 0.0f;
        float evenPct = 0.0f;
        float oddPct = 0.0f;
        std::array<float, 24> spectrumDb {
            -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f,
            -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f,
            -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f
        };

        // Saturation / Drive
        float drive = 0.35f;
        float bias = 0.0f;
        float tone = 0.5f;

        // Input / Output 3-band + HP/LP EQ
        float eqLowDb = 0.0f;
        float eqMidDb = 0.0f;
        float eqHighDb = 0.0f;
        bool eqHpOn = false;
        bool eqLpOn = false;

        // Delay
        float delayMs = 240.0f;
        float delayFeedback = 0.35f;
        float delayTone = 0.55f;
        bool delayPingPong = false;
        bool delaySync = false;

        // Space / Reverb
        float spaceSize = 0.5f;
        float spacePreDelayMs = 18.0f;
        float spaceDamp = 0.45f;
        float spaceWidth = 0.8f;

        // Vinyl
        float vinylWear = 0.2f;
        float vinylCrackle = 0.15f;
        float vinylWarp = 0.1f;
        juce::String vinylSpeedText { "33 RPM" };

        // Dynamics / Compressor / Transient
        float compThreshDb = -18.0f;
        float compRatio = 4.0f;
        float compUpward = 0.0f;
        bool compMultiband = false;
        float transAttack = 0.0f;
        float transSustain = 0.0f;

        // Filter insert
        float filterCutoffHz = 1200.0f;
        float filterResQ = 0.707f;
        int filterMode = 0; // 0=LP, 1=BP, 2=HP

        // Autotune
        int tonicIndex = 0; // 0=C .. 11=B
        int modeIndex = 0;  // 0=Chromatic, 1=Major, 2=Minor, etc.
        juce::String detectedNote { "--" };
        float centsOffset = 0.0f;

        // Rack active stages summary (label, normalized amount 0..1)
        struct RackStageBadge
        {
            juce::String name;
            float amount = 0.0f;
            juce::Colour colour { 0xfff97316 };
        };
        std::vector<RackStageBadge> activeRackStages;

        // Optional status footer caption
        juce::String hudLeft;
        juce::String hudRight;

        // Rider (manual volume + Wavebalance-style auto-loudness)
        float riderMeasuredDb = -70.0f;
        float riderTargetDb = -18.0f;
        float riderGainDb = 0.0f;
        float riderManualDb = 0.0f;
        float riderRangeDb = 12.0f;
        bool riderAuto = false;
        int riderMode = 0;

        // Limiter
        float limiterGainDb = 0.0f;
        float limiterCeilingDb = -0.3f;
        float limiterGrDb = 0.0f;
        float limiterOutDb = -70.0f;
        int limiterMode = 0;

        // Clipper
        float clipperDriveDb = 0.0f;
        float clipperCeilingDb = 0.0f;
        float clipperKnee01 = 0.5f;
        float clipperClipDb = 0.0f;
        float clipperInDb = -70.0f;
        bool clipperSoftMode = false;
        int clipperCurve = 0;
    };

    class ModuleVisualStage final : public juce::Component
    {
    public:
        ModuleVisualStage()
        {
            setInterceptsMouseClicks (false, false);
            state.spectrumDb.fill (-90.0f);
        }

        void setState (const ModuleStageState& next)
        {
            bool changed = (state.kind != next.kind)
                           || (state.subView != next.subView)
                           || (state.darkTheme != next.darkTheme)
                           || (state.accent != next.accent)
                           || (state.bg != next.bg)
                           || (state.hudLeft != next.hudLeft)
                           || (state.hudRight != next.hudRight)
                           || (state.tonicIndex != next.tonicIndex)
                           || (state.modeIndex != next.modeIndex)
                           || (state.filterMode != next.filterMode)
                           || (state.eqHpOn != next.eqHpOn)
                           || (state.eqLpOn != next.eqLpOn)
                           || (state.delayPingPong != next.delayPingPong)
                           || (state.delaySync != next.delaySync)
                           || (state.activeRackStages.size() != next.activeRackStages.size())
                           || std::abs (state.drive - next.drive) > 0.002f
                           || std::abs (state.bias - next.bias) > 0.002f
                           || std::abs (state.tone - next.tone) > 0.002f
                           || std::abs (state.eqLowDb - next.eqLowDb) > 0.04f
                           || std::abs (state.eqMidDb - next.eqMidDb) > 0.04f
                           || std::abs (state.eqHighDb - next.eqHighDb) > 0.04f
                           || std::abs (state.delayMs - next.delayMs) > 0.25f
                           || std::abs (state.delayFeedback - next.delayFeedback) > 0.002f
                           || std::abs (state.spaceSize - next.spaceSize) > 0.002f
                           || std::abs (state.spaceDamp - next.spaceDamp) > 0.002f
                           || std::abs (state.transAttack - next.transAttack) > 0.002f
                           || std::abs (state.transSustain - next.transSustain) > 0.002f
                           || std::abs (state.compThreshDb - next.compThreshDb) > 0.05f
                           || std::abs (state.compRatio - next.compRatio) > 0.05f
                           || std::abs (state.grDb - next.grDb) > 0.05f
                           || std::abs (state.filterCutoffHz - next.filterCutoffHz) > 0.5f
                           || std::abs (state.filterResQ - next.filterResQ) > 0.01f
                           || std::abs (state.centsOffset - next.centsOffset) > 0.2f
                           || std::abs (state.riderMeasuredDb - next.riderMeasuredDb) > 0.08f
                           || std::abs (state.riderTargetDb - next.riderTargetDb) > 0.05f
                           || std::abs (state.riderGainDb - next.riderGainDb) > 0.05f
                           || std::abs (state.riderManualDb - next.riderManualDb) > 0.05f
                           || std::abs (state.riderRangeDb - next.riderRangeDb) > 0.05f
                           || state.riderAuto != next.riderAuto
                           || state.riderMode != next.riderMode
                           || std::abs (state.limiterGainDb - next.limiterGainDb) > 0.05f
                           || std::abs (state.limiterCeilingDb - next.limiterCeilingDb) > 0.05f
                           || std::abs (state.limiterGrDb - next.limiterGrDb) > 0.05f
                           || std::abs (state.limiterOutDb - next.limiterOutDb) > 0.08f
                           || state.limiterMode != next.limiterMode
                           || std::abs (state.clipperDriveDb - next.clipperDriveDb) > 0.05f
                           || std::abs (state.clipperCeilingDb - next.clipperCeilingDb) > 0.05f
                           || std::abs (state.clipperKnee01 - next.clipperKnee01) > 0.004f
                           || std::abs (state.clipperClipDb - next.clipperClipDb) > 0.05f
                           || std::abs (state.clipperInDb - next.clipperInDb) > 0.08f
                           || state.clipperSoftMode != next.clipperSoftMode
                           || state.clipperCurve != next.clipperCurve
                           || state.compMultiband != next.compMultiband
                           || std::abs (state.compUpward - next.compUpward) > 0.002f
                           || std::abs (state.spacePreDelayMs - next.spacePreDelayMs) > 0.1f
                           || std::abs (state.spaceWidth - next.spaceWidth) > 0.002f
                           || std::abs (state.delayTone - next.delayTone) > 0.002f
                           || std::abs (state.vinylWear - next.vinylWear) > 0.002f
                           || std::abs (state.vinylCrackle - next.vinylCrackle) > 0.002f
                           || std::abs (state.vinylWarp - next.vinylWarp) > 0.002f
                           || state.detectedNote != next.detectedNote;

            for (std::size_t i = 0; ! changed && i < state.activeRackStages.size(); ++i)
                if (state.activeRackStages[i].name != next.activeRackStages[i].name
                    || std::abs (state.activeRackStages[i].amount - next.activeRackStages[i].amount) > 0.002f)
                    changed = true;

            for (std::size_t i = 0; ! changed && i < 24; ++i)
                if (std::abs (state.spectrumDb[i] - next.spectrumDb[i]) > 0.35f)
                    changed = true;

            state = next;
            if (changed)
                repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const auto bounds = getLocalBounds().toFloat();
            if (bounds.getWidth() < 24.0f || bounds.getHeight() < 24.0f)
                return;

            // Recessed obsidian-glass stage frame matching TapeScene
            const auto frame = bounds.reduced (0.5f);
            juce::ColourGradient stageBg (
                state.darkTheme ? state.bg.darker (0.18f) : state.bg.darker (0.04f),
                frame.getCentreX(), frame.getY(),
                state.darkTheme ? state.bg.darker (0.42f) : state.bg.darker (0.10f),
                frame.getCentreX(), frame.getBottom(), false);
            g.setGradientFill (stageBg);
            g.fillRoundedRectangle (frame, 8.0f);

            // Soft radial accent studio glow behind the stage centerpiece
            juce::ColourGradient ambient (
                state.accent.withAlpha (state.darkTheme ? 0.085f : 0.06f),
                frame.getCentreX(), frame.getCentreY() * 0.92f,
                juce::Colours::transparentBlack,
                frame.getCentreX(), frame.getBottom() * 1.15f, true);
            g.setGradientFill (ambient);
            g.fillRoundedRectangle (frame, 8.0f);

            const auto plot = frame.reduced (12.0f, 10.0f);
            switch (state.kind)
            {
                case mibox::ModuleKind::preamp:
                case mibox::ModuleKind::diBox:
                case mibox::ModuleKind::satValve:
                case mibox::ModuleKind::satPentode:
                case mibox::ModuleKind::satTriode:
                case mibox::ModuleKind::satTransistor:
                case mibox::ModuleKind::satTransformer:
                case mibox::ModuleKind::satFold:
                case mibox::ModuleKind::satGlass:
                case mibox::ModuleKind::satDigital:
                    paintSaturationStage (g, frame, plot);
                    break;
                case mibox::ModuleKind::vinyl:
                    paintVinylStage (g, frame, plot);
                    break;
                case mibox::ModuleKind::delay:
                    paintDelayStage (g, plot);
                    break;
                case mibox::ModuleKind::space:
                    paintSpaceStage (g, plot);
                    break;
                case mibox::ModuleKind::dynamics:
                case mibox::ModuleKind::insertComp:
                    paintDynamicsStage (g, plot);
                    break;
                case mibox::ModuleKind::fxChorus:
                case mibox::ModuleKind::fxFlanger:
                case mibox::ModuleKind::fxPhaser:
                case mibox::ModuleKind::fxTremolo:
                case mibox::ModuleKind::fxVibrato:
                case mibox::ModuleKind::fxRotary:
                case mibox::ModuleKind::fxWah:
                case mibox::ModuleKind::fxComb:
                case mibox::ModuleKind::fxFormant:
                case mibox::ModuleKind::fxSpectral:
                case mibox::ModuleKind::fxCrusher:
                case mibox::ModuleKind::fxRingMod:
                case mibox::ModuleKind::fxPitch:
                case mibox::ModuleKind::fxVocoder:
                case mibox::ModuleKind::fxGranular:
                    paintFxModuleStage (g, plot);
                    break;
                case mibox::ModuleKind::autotune:
                    paintAutotuneStage (g, plot);
                    break;
                case mibox::ModuleKind::insertFilter:
                    paintFilterInsertStage (g, plot);
                    break;
                case mibox::ModuleKind::rider:
                    paintRiderStage (g, plot);
                    break;
                case mibox::ModuleKind::cleanup:
                    paintDynamicsStage (g, plot);
                    break;
                case mibox::ModuleKind::limiter:
                    paintLimiterStage (g, plot);
                    break;
                case mibox::ModuleKind::clipper:
                    paintClipperStage (g, plot);
                    break;
                case mibox::ModuleKind::tape:
                case mibox::ModuleKind::ampCab:
                case mibox::ModuleKind::insertEq:
                default:
                    break;
            }

            paintHudCapsules (g, frame);

            g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.08f)
                                         : state.muted.withAlpha (0.28f));
            g.drawRoundedRectangle (frame, 8.0f, 1.0f);
        }

    private:
        void paintSpectrumBackdrop (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            float maxSpec = -90.0f;
            for (float v : state.spectrumDb)
                maxSpec = juce::jmax (maxSpec, v);
            if (maxSpec <= -84.0f)
                return;

            juce::Path fill, line;
            for (std::size_t b = 0; b < 24; ++b)
            {
                const float t = (static_cast<float> (b) + 0.5f) / 24.0f;
                const float x = plot.getX() + t * plot.getWidth();
                const float norm = juce::jlimit (0.0f, 1.0f, (state.spectrumDb[b] + 72.0f) / 72.0f);
                const float y = plot.getBottom() - norm * plot.getHeight() * 0.88f;
                if (b == 0)
                {
                    fill.startNewSubPath (plot.getX(), plot.getBottom());
                    fill.lineTo (x, y);
                    line.startNewSubPath (x, y);
                }
                else
                {
                    fill.lineTo (x, y);
                    line.lineTo (x, y);
                }
            }
            fill.lineTo (plot.getRight(), plot.getBottom());
            fill.closeSubPath();

            juce::ColourGradient sg (state.accent.withAlpha (0.14f), 0.0f, plot.getY(),
                                     state.accent.withAlpha (0.01f), 0.0f, plot.getBottom(), false);
            g.setGradientFill (sg);
            g.fillPath (fill);
            g.setColour (state.accent.withAlpha (0.25f));
            g.strokePath (line, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        }

        void drawTransferCurveBox (juce::Graphics& g, juce::Rectangle<float> box,
                                   float driveAmt, float biasAmt) const
        {
            g.setColour (state.darkTheme ? juce::Colour (0xaa090c12) : state.bg.darker (0.08f));
            g.fillRoundedRectangle (box, 6.0f);
            g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.09f)
                                         : state.muted.withAlpha (0.28f));
            g.drawRoundedRectangle (box, 6.0f, 1.0f);

            const auto inner = box.reduced (8.0f, 7.0f);
            g.setColour (state.muted.withAlpha (0.20f));
            g.drawHorizontalLine (juce::roundToInt (inner.getCentreY()), inner.getX(), inner.getRight());
            g.drawVerticalLine (juce::roundToInt (inner.getCentreX()), inner.getY(), inner.getBottom());

            // Linear unity reference diagonal
            juce::Path ref;
            ref.startNewSubPath (inner.getX(), inner.getBottom());
            ref.lineTo (inner.getRight(), inner.getY());
            g.setColour (state.muted.withAlpha (0.22f));
            g.strokePath (ref, juce::PathStrokeType (1.0f));

            // Per-module transfer curve: each saturation flavour draws its own shape.
            const float gain = 1.0f + juce::jlimit (0.0f, 1.0f, driveAmt) * 4.5f;
            const float asym = juce::jlimit (-0.45f, 0.45f, biasAmt * 0.45f);
            const auto shape = [this, gain, asym, driveAmt] (float x) -> float
            {
                using K = mibox::ModuleKind;
                const auto k = state.kind;
                const float d01 = juce::jlimit (0.0f, 1.0f, driveAmt);
                if (k == K::satPentode)
                    return std::tanh (gain * 1.35f * (x + asym * 0.4f)) / std::tanh (gain * 1.35f);
                if (k == K::satTransistor)
                {
                    const float dz = 0.07f + 0.05f * d01;
                    const float xs = x + asym;
                    const float m = std::max (0.0f, std::abs (xs) - dz) * (xs < 0.0f ? -1.0f : 1.0f);
                    return juce::jlimit (-1.0f, 1.0f, std::tanh (gain * m * 1.2f) / std::tanh (gain * 0.9f));
                }
                if (k == K::satTransformer)
                {
                    const float y = std::tanh (gain * 0.85f * x);
                    return juce::jlimit (-1.0f, 1.0f, (y + 0.18f * y * y * y) / 1.18f);
                }
                if (k == K::satFold)
                    return std::sin (x * juce::MathConstants<float>::halfPi * (1.0f + d01 * 3.0f));
                if (k == K::satGlass)
                {
                    const float q = 0.18f + 0.5f * d01;
                    return juce::jlimit (-1.0f, 1.0f, (x + q * x * std::abs (x)) / (1.0f + q));
                }
                if (k == K::satDigital)
                {
                    const float levels = 32.0f - 28.0f * d01;
                    return juce::jlimit (-1.0f, 1.0f, std::round (x * levels) / levels);
                }
                if (k == K::preamp)
                    return juce::jlimit (-1.0f, 1.0f, std::tanh (gain * 1.15f * (x + asym * 0.25f)) / std::tanh (gain * 1.15f));
                if (k == K::diBox)
                {
                    const float y = std::tanh ((0.85f + d01 * 1.6f) * x);
                    return juce::jlimit (-1.0f, 1.0f, (y + 0.14f * y * y * y) / 1.14f);
                }
                return (std::tanh (gain * (x + asym)) - std::tanh (gain * asym)) / juce::jmax (0.2f, std::tanh (gain));
            };

            juce::Path curve;
            constexpr int pts = 96;
            for (int i = 0; i <= pts; ++i)
            {
                const float t = static_cast<float> (i) / static_cast<float> (pts);
                const float xIn = t * 2.0f - 1.0f;
                const float yOut = juce::jlimit (-1.0f, 1.0f, shape (xIn));
                const float px = inner.getX() + t * inner.getWidth();
                const float py = inner.getCentreY() - yOut * (inner.getHeight() * 0.46f);
                if (i == 0)
                    curve.startNewSubPath (px, py);
                else
                    curve.lineTo (px, py);
            }
            g.setColour (state.accent.withAlpha (0.22f));
            g.strokePath (curve, juce::PathStrokeType (4.2f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
            g.setColour (state.accent);
            g.strokePath (curve, juce::PathStrokeType (1.85f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
        }

        void paintSaturationStage (juce::Graphics& g, juce::Rectangle<float> frame,
                                   juce::Rectangle<float>) const
        {
            // Symmetrically centered studio pair: 3D vacuum tubes + live nonlinear transfer curve
            const auto& tubesArt = j37panel::assets::cachedImage (
                state.darkTheme ? "saturation_tubes_hero_png" : "saturation_tubes_hero_light_png");
            const bool tubeKind = state.kind == mibox::ModuleKind::satValve
                                  || state.kind == mibox::ModuleKind::satPentode
                                  || state.kind == mibox::ModuleKind::satTriode;
            const bool hasArt = tubeKind && tubesArt.isValid() && tubesArt.getWidth() >= 256;
            const auto stageRow = frame.withTrimmedBottom (22.0f).reduced (16.0f, 6.0f);
            const float curveW = hasArt ? juce::jlimit (96.0f, 148.0f, stageRow.getWidth() * 0.22f)
                                        : juce::jlimit (120.0f, 230.0f, stageRow.getWidth() * 0.5f);
            const float curveH = juce::jlimit (64.0f, 112.0f, stageRow.getHeight() - 8.0f);
            const float artW = hasArt
                                   ? juce::jmin (stageRow.getWidth() - curveW - 18.0f,
                                                 stageRow.getHeight() * 2.95f)
                                   : 0.0f;
            const float pairW = (hasArt ? (artW + 18.0f) : 0.0f) + curveW;
            const float startX = stageRow.getCentreX() - pairW * 0.5f;

            if (hasArt)
            {
                const auto artBox = juce::Rectangle<float> (
                    startX, stageRow.getY(), artW, stageRow.getHeight());
                if (state.darkTheme)
                {
                    const float warmAmt = 0.08f + juce::jlimit (0.0f, 1.0f, state.drive) * 0.14f;
                    juce::ColourGradient warmGlow (
                        juce::Colour (0xffff7b1c).withAlpha (warmAmt),
                        artBox.getCentreX(), artBox.getCentreY(),
                        juce::Colours::transparentBlack,
                        artBox.getCentreX(), artBox.getBottom() * 1.1f, true);
                    g.setGradientFill (warmGlow);
                    g.fillEllipse (artBox.reduced (artBox.getWidth() * 0.14f, 4.0f));
                }

                j37panel::drawSmoothImage (g, tubesArt, artBox, juce::RectanglePlacement::centred);
            }

            const auto curveBox = juce::Rectangle<float> (
                startX + (hasArt ? (artW + 18.0f) : 0.0f),
                stageRow.getCentreY() - curveH * 0.5f,
                curveW, curveH);
            drawTransferCurveBox (g, curveBox, state.drive, state.bias);
        }

        void paintVinylStage (juce::Graphics& g, juce::Rectangle<float> frame,
                              juce::Rectangle<float> plot) const
        {
            const auto& vinylArt = j37panel::assets::cachedImage (
                state.darkTheme ? "vinyl_deck_hero_png" : "vinyl_deck_hero_light_png");
            if (vinylArt.isValid() && vinylArt.getWidth() >= 256)
            {
                const auto artBox = frame.withTrimmedBottom (20.0f).reduced (6.0f, 2.0f);
                j37panel::drawSmoothImage (g, vinylArt, artBox, juce::RectanglePlacement::centred);
            }
            else
            {
                // Clean geometric fallback disc
                const float r = juce::jmin (plot.getWidth(), plot.getHeight()) * 0.42f;
                g.setColour (state.accent.withAlpha (0.45f));
                g.drawEllipse (plot.getCentreX() - r, plot.getCentreY() - r, r * 2.0f, r * 2.0f, 1.5f);
            }
        }

        void paintToneEqStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (20.0f).withTrimmedLeft (24.0f).withTrimmedRight (8.0f);
            if (area.getWidth() < 40.0f || area.getHeight() < 30.0f)
                return;

            paintSpectrumBackdrop (g, area);

            // Log-Hz grid
            constexpr float freqs[] { 50.0f, 100.0f, 250.0f, 500.0f, 1000.0f, 2500.0f, 5000.0f, 10000.0f };
            constexpr const char* labels[] { "50", "100", "250", "500", "1k", "2.5k", "5k", "10k" };
            g.setFont (j37panel::panelFont (8.8f, juce::Font::plain));
            for (std::size_t i = 0; i < 8; ++i)
            {
                const float t = std::log10 (freqs[i] / 20.0f) / 3.0f;
                const float x = area.getX() + t * area.getWidth();
                g.setColour (state.muted.withAlpha (0.14f));
                g.drawVerticalLine (juce::roundToInt (x), area.getY(), area.getBottom());
                g.setColour (state.muted.withAlpha (0.65f));
                g.drawText (labels[i], juce::roundToInt (x) - 14, juce::roundToInt (area.getBottom()) + 2,
                            28, 12, juce::Justification::centred, false);
            }
            const float zeroY = area.getCentreY();
            g.setColour (state.muted.withAlpha (0.28f));
            g.drawHorizontalLine (juce::roundToInt (zeroY), area.getX(), area.getRight());
            g.setColour (state.muted.withAlpha (0.65f));
            g.drawText ("0", juce::roundToInt (area.getX()) - 22, juce::roundToInt (zeroY) - 6,
                        18, 12, juce::Justification::centredRight, false);

            // Smooth 3-band + HP/LP analog EQ response curve
            juce::Path curve, fill;
            constexpr int pts = 128;
            for (int i = 0; i <= pts; ++i)
            {
                const float t = static_cast<float> (i) / static_cast<float> (pts);
                const float hz = 20.0f * std::pow (1000.0f, t);
                const float logF = std::log10 (hz);

                // Smooth low shelf (120 Hz), mid bell (1 kHz), high shelf (6 kHz)
                const float wLow = 1.0f / (1.0f + std::exp ((logF - std::log10 (120.0f)) * 5.2f));
                const float dMid = (logF - std::log10 (1000.0f)) / 0.36f;
                const float wMid = std::exp (-dMid * dMid);
                const float wHigh = 1.0f / (1.0f + std::exp ((std::log10 (6000.0f) - logF) * 5.2f));

                float db = state.eqLowDb * wLow + state.eqMidDb * wMid + state.eqHighDb * wHigh;
                if (state.eqHpOn && hz < 95.0f)
                    db -= 14.0f * std::pow (1.0f - (logF - std::log10 (20.0f)) / (std::log10 (95.0f) - std::log10 (20.0f)), 1.7f);
                if (state.eqLpOn && hz > 7500.0f)
                    db -= 14.0f * std::pow ((logF - std::log10 (7500.0f)) / (std::log10 (20000.0f) - std::log10 (7500.0f)), 1.7f);

                const float clampedDb = juce::jlimit (-15.0f, 15.0f, db);
                const float px = area.getX() + t * area.getWidth();
                const float py = zeroY - (clampedDb / 15.0f) * (area.getHeight() * 0.46f);
                if (i == 0)
                {
                    curve.startNewSubPath (px, py);
                    fill.startNewSubPath (px, zeroY);
                    fill.lineTo (px, py);
                }
                else
                {
                    curve.lineTo (px, py);
                    fill.lineTo (px, py);
                }
            }
            fill.lineTo (area.getRight(), zeroY);
            fill.closeSubPath();

            g.setColour (state.accent.withAlpha (0.14f));
            g.fillPath (fill);
            g.setColour (state.accent.withAlpha (0.24f));
            g.strokePath (curve, juce::PathStrokeType (4.2f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
            g.setColour (state.accent);
            g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
        }

        void paintDelayStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (22.0f).reduced (8.0f, 6.0f);
            if (area.getWidth() < 40.0f || area.getHeight() < 30.0f)
                return;

            const float baseY = area.getBottom() - 6.0f;
            const float maxH = area.getHeight() - 12.0f;
            g.setColour (state.muted.withAlpha (0.20f));
            g.drawHorizontalLine (juce::roundToInt (baseY), area.getX(), area.getRight());

            // Exponentially decaying stereo echo tap timeline (up to 10 taps across 1600 ms span)
            const float spanMs = juce::jmax (600.0f, state.delayMs * 5.2f);
            const float fb = juce::jlimit (0.05f, 0.94f, state.delayFeedback);

            // Smooth feedback envelope guide curve
            juce::Path env;
            constexpr int pts = 48;
            for (int i = 0; i <= pts; ++i)
            {
                const float t = static_cast<float> (i) / static_cast<float> (pts);
                const float ms = t * spanMs;
                const float taps = ms / juce::jmax (12.0f, state.delayMs);
                const float amp = std::pow (fb, taps);
                const float px = area.getX() + t * area.getWidth();
                const float py = baseY - amp * maxH;
                if (i == 0)
                    env.startNewSubPath (px, py);
                else
                    env.lineTo (px, py);
            }
            g.setColour (state.accent.withAlpha (0.22f));
            g.strokePath (env, juce::PathStrokeType (1.25f, juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));

            const auto altCol = state.accent.withRotatedHue (0.14f);
            for (int tap = 0; tap < 12; ++tap)
            {
                const float ms = static_cast<float> (tap) * juce::jmax (18.0f, state.delayMs);
                const float t = ms / spanMs;
                if (t > 0.98f)
                    break;
                const float amp = (tap == 0) ? 0.96f : std::pow (fb, static_cast<float> (tap));
                if (amp < 0.03f)
                    break;

                const float px = area.getX() + t * area.getWidth();
                const float barH = amp * maxH;
                const auto barCol = (tap == 0)
                                        ? state.text.withAlpha (0.85f)
                                        : ((state.delayPingPong && (tap % 2 == 1)) ? altCol : state.accent);
                const float barW = (tap == 0) ? 3.5f : 5.0f;

                g.setColour (barCol.withAlpha (0.22f));
                g.fillRoundedRectangle (px - barW * 0.9f, baseY - barH - 2.0f,
                                        barW * 1.8f, barH + 2.0f, 3.0f);
                g.setColour (barCol.withAlpha (0.90f));
                g.fillRoundedRectangle (px - barW * 0.5f, baseY - barH, barW, barH, 2.0f);

                // Subtle L/R indicator dot for Ping-Pong stereo taps
                if (state.delayPingPong && tap > 0 && tap <= 6)
                {
                    g.setFont (j37panel::panelFont (8.5f, juce::Font::bold));
                    g.setColour (barCol.withAlpha (0.82f));
                    g.drawText ((tap % 2 == 1) ? "R" : "L",
                                juce::roundToInt (px) - 7, juce::roundToInt (baseY - barH) - 13,
                                14, 11, juce::Justification::centred, false);
                }
            }
        }

        void paintSpaceStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (22.0f).reduced (8.0f, 6.0f);
            if (area.getWidth() < 40.0f || area.getHeight() < 30.0f)
                return;

            const float baseY = area.getBottom() - 4.0f;
            const float h = area.getHeight() - 10.0f;
            const float preFrac = juce::jlimit (0.02f, 0.24f, state.spacePreDelayMs / 250.0f);
            const float decayRate = 1.6f + (1.0f - juce::jlimit (0.0f, 1.0f, state.spaceSize)) * 5.2f;
            const float hfDecay = decayRate * (1.15f + juce::jlimit (0.0f, 1.0f, state.spaceDamp) * 2.1f);

            // Low/body reverb tail + high-frequency damped inner tail (shows DAMP vs SIZE live!)
            auto buildTail = [&] (float rate)
            {
                juce::Path p;
                const float startX = area.getX() + preFrac * area.getWidth();
                p.startNewSubPath (startX, baseY);
                constexpr int pts = 64;
                for (int i = 0; i <= pts; ++i)
                {
                    const float t = static_cast<float> (i) / static_cast<float> (pts);
                    const float attack = juce::jlimit (0.0f, 1.0f, t * 14.0f);
                    const float env = attack * std::exp (-t * rate);
                    const float px = startX + t * (area.getRight() - startX);
                    const float py = baseY - env * h;
                    p.lineTo (px, py);
                }
                p.lineTo (area.getRight(), baseY);
                p.closeSubPath();
                return p;
            };

            // Dry impulse spike at x = 0
            g.setColour (state.text.withAlpha (0.75f));
            g.fillRoundedRectangle (area.getX(), baseY - h * 0.92f, 2.5f, h * 0.92f, 1.0f);

            // Body decay tail
            const auto bodyTail = buildTail (decayRate);
            juce::ColourGradient grad (state.accent.withAlpha (0.28f), area.getX(), area.getY(),
                                       state.accent.withAlpha (0.03f), area.getRight(), baseY, false);
            g.setGradientFill (grad);
            g.fillPath (bodyTail);
            g.setColour (state.accent.withAlpha (0.85f));
            g.strokePath (bodyTail, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));

            // High-frequency damped inner tail (theme-aware contrast)
            const auto hfTail = buildTail (hfDecay);
            const auto hfCol = j37panel::readableAccentInk (state.accent, state.darkTheme);
            g.setColour (hfCol.withAlpha (0.18f));
            g.fillPath (hfTail);
            g.setColour (hfCol.withAlpha (0.62f));
            g.strokePath (hfTail, juce::PathStrokeType (1.15f, juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));

            g.setColour (state.muted.withAlpha (0.22f));
            g.drawHorizontalLine (juce::roundToInt (baseY), area.getX(), area.getRight());
        }

        void paintDynamicsStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (20.0f).reduced (6.0f, 4.0f);
            if (area.getWidth() < 40.0f || area.getHeight() < 30.0f)
                return;

            const bool isTransientView = (state.kind == mibox::ModuleKind::dynamics && state.subView == 0);
            if (isTransientView)
            {
                // ShaperBox-style before/after transient pulse overlay (gray input vs colored Attack/Sustain output)
                const float midY = area.getCentreY();
                const float maxA = area.getHeight() * 0.44f;
                g.setColour (state.muted.withAlpha (0.20f));
                g.drawHorizontalLine (juce::roundToInt (midY), area.getX(), area.getRight());

                juce::Path dryP, wetP;
                constexpr int pts = 96;
                for (int i = 0; i <= pts; ++i)
                {
                    const float t = static_cast<float> (i) / static_cast<float> (pts);
                    const float x = area.getX() + t * area.getWidth();
                    const float atkEnv = std::exp (-std::pow ((t - 0.18f) / 0.06f, 2.0f));
                    const float susEnv = (t > 0.16f) ? (0.48f * std::exp (-(t - 0.16f) * 3.8f)) : 0.0f;
                    const float dry = juce::jmax (atkEnv * 0.85f, susEnv);
                    const float wetAtk = juce::jlimit (0.15f, 1.45f, 1.0f + state.transAttack * 0.65f);
                    const float wetSus = juce::jlimit (0.15f, 1.45f, 1.0f + state.transSustain * 0.70f);
                    const float wet = juce::jlimit (0.0f, 1.0f, juce::jmax (atkEnv * 0.85f * wetAtk, susEnv * wetSus));
                    const float osc = std::sin (t * 42.0f);

                    const float yd = midY - dry * osc * maxA;
                    const float yw = midY - wet * osc * maxA;
                    if (i == 0)
                    {
                        dryP.startNewSubPath (x, yd);
                        wetP.startNewSubPath (x, yw);
                    }
                    else
                    {
                        dryP.lineTo (x, yd);
                        wetP.lineTo (x, yw);
                    }
                }
                g.setColour (state.muted.withAlpha (0.42f));
                g.strokePath (dryP, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
                g.setColour (state.accent);
                g.strokePath (wetP, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
            }
            else if (state.kind == mibox::ModuleKind::cleanup)
            {
                // Dedicated CLEANUP view: Gate threshold curve + 2x3 live restoration grid (6 tools)
                const auto sqSize = juce::jmin (area.getHeight(), area.getWidth() * 0.28f);
                const auto curveBox = juce::Rectangle<float> (
                    area.getX() + 10.0f, area.getCentreY() - sqSize * 0.5f, sqSize, sqSize);
                g.setColour (state.muted.withAlpha (0.16f));
                g.drawRoundedRectangle (curveBox, 4.0f, 1.0f);
                g.drawLine (curveBox.getX(), curveBox.getBottom(), curveBox.getRight(), curveBox.getY(), 1.0f);
                const float gateAmt = (! state.activeRackStages.empty())
                                          ? juce::jlimit (0.0f, 1.0f, state.activeRackStages[0].amount)
                                          : 0.0f;
                const float knee = 0.08f + gateAmt * 0.55f;
                juce::Path gate;
                gate.startNewSubPath (curveBox.getX(), curveBox.getBottom());
                gate.lineTo (curveBox.getX() + knee * curveBox.getWidth(), curveBox.getBottom());
                gate.lineTo (curveBox.getX() + knee * curveBox.getWidth(),
                             curveBox.getBottom() - knee * curveBox.getHeight());
                gate.lineTo (curveBox.getRight(), curveBox.getY());
                g.setColour (state.accent);
                g.strokePath (gate, juce::PathStrokeType (2.0f));

                const auto listArea = area.withTrimmedLeft (curveBox.getRight() + 14.0f).withTrimmedRight (6.0f);
                const int count = juce::jmin (6, static_cast<int> (state.activeRackStages.size()));
                if (count > 0 && listArea.getWidth() >= 140.0f)
                {
                    const int cols = listArea.getWidth() >= 320.0f ? 2 : 1;
                    const int rows = (count + cols - 1) / cols;
                    const float gapX = 8.0f;
                    const float gapY = 6.0f;
                    const float cellW = (listArea.getWidth() - gapX * static_cast<float> (cols - 1)) / static_cast<float> (cols);
                    const float rowH = juce::jlimit (18.0f, 28.0f,
                                                     (listArea.getHeight() - gapY * static_cast<float> (rows - 1)) / static_cast<float> (rows));
                    const float startY = listArea.getCentreY() - (rowH * static_cast<float> (rows) + gapY * static_cast<float> (rows - 1)) * 0.5f;
                    for (int i = 0; i < count; ++i)
                    {
                        const int col = i % cols;
                        const int row = i / cols;
                        const auto& st = state.activeRackStages[static_cast<std::size_t> (i)];
                        const auto rr = juce::Rectangle<float> (
                            listArea.getX() + static_cast<float> (col) * (cellW + gapX),
                            startY + static_cast<float> (row) * (rowH + gapY),
                            cellW, rowH);
                        g.setColour (state.darkTheme ? juce::Colour (0xcc0d1118) : state.bg.darker (0.06f));
                        g.fillRoundedRectangle (rr, 5.0f);
                        g.setColour (state.accent.withAlpha (st.amount > 0.01f ? 0.55f : 0.18f));
                        g.drawRoundedRectangle (rr, 5.0f, 1.0f);
                        g.setColour (state.text);
                        g.setFont (j37panel::panelFont (9.5f, juce::Font::bold));
                        const float labelW = juce::jmin (84.0f, rr.getWidth() * 0.44f);
                        g.drawText (st.name, rr.reduced (8.0f, 0.0f).removeFromLeft (labelW).toNearestInt(),
                                    juce::Justification::centredLeft, true);
                        const auto bar = rr.reduced (8.0f, 0.0f).withTrimmedLeft (labelW + 4.0f).withSizeKeepingCentre (
                            juce::jmax (18.0f, rr.getWidth() - labelW - 22.0f), 5.0f);
                        g.setColour (state.muted.withAlpha (0.20f));
                        g.fillRoundedRectangle (bar, 2.5f);
                        if (st.amount > 0.005f)
                        {
                            g.setColour (state.accent);
                            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.02f, 1.0f, st.amount)), 2.5f);
                        }
                    }
                }
            }
            else
            {
                // Compressor transfer curve (-60..0 dB) with optional upward lift + live GR reduction bar
                const float sqSize = juce::jmin (area.getHeight(), area.getWidth() * 0.55f);
                const auto curveBox = juce::Rectangle<float> (
                    area.getCentreX() - sqSize * 0.72f, area.getCentreY() - sqSize * 0.5f,
                    sqSize, sqSize);

                g.setColour (state.muted.withAlpha (0.16f));
                g.drawRoundedRectangle (curveBox, 4.0f, 1.0f);
                g.drawLine (curveBox.getX(), curveBox.getBottom(), curveBox.getRight(), curveBox.getY(), 1.0f);

                const float thr = juce::jlimit (-60.0f, 0.0f, state.compThreshDb);
                const float ratio = juce::jmax (1.0f, state.compRatio);
                const float upward = juce::jlimit (0.0f, 1.0f, state.compUpward);

                juce::Path comp;
                constexpr int pts = 60;
                for (int i = 0; i <= pts; ++i)
                {
                    const float t = static_cast<float> (i) / static_cast<float> (pts);
                    const float inDb = -60.0f + t * 60.0f;
                    float outDb = (inDb > thr) ? (thr + (inDb - thr) / ratio) : inDb;
                    if (upward > 0.01f && outDb < -30.0f)
                        outDb += juce::jlimit (0.0f, 18.0f, -30.0f - outDb) * upward;
                    const float px = curveBox.getX() + t * curveBox.getWidth();
                    const float py = curveBox.getBottom()
                                     - juce::jlimit (0.0f, 1.0f, (outDb + 60.0f) / 60.0f) * curveBox.getHeight();
                    if (i == 0)
                        comp.startNewSubPath (px, py);
                    else
                        comp.lineTo (px, py);
                }
                g.setColour (state.accent);
                g.strokePath (comp, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));

                // Threshold knee marker dot
                const float tn = (thr + 60.0f) / 60.0f;
                const float kx = curveBox.getX() + tn * curveBox.getWidth();
                const float ky = curveBox.getBottom() - tn * curveBox.getHeight();
                g.setColour (state.text);
                g.fillEllipse (kx - 3.5f, ky - 3.5f, 7.0f, 7.0f);

                // Subtle 3-BAND / SINGLE pill in top-left of curve box
                if (state.compMultiband)
                {
                    const auto mbPill = juce::Rectangle<float> (curveBox.getX() + 5.0f, curveBox.getY() + 5.0f, 46.0f, 14.0f);
                    g.setColour (state.accent.withAlpha (0.22f));
                    g.fillRoundedRectangle (mbPill, 3.0f);
                    g.setColour (state.accent);
                    g.setFont (j37panel::panelFont (8.0f, juce::Font::bold));
                    g.drawText ("3-BAND", mbPill.toNearestInt(), juce::Justification::centred, false);
                }

                // Right live GR meter capsule
                const auto grBox = juce::Rectangle<float> (
                    curveBox.getRight() + 20.0f, curveBox.getCentreY() - 16.0f,
                    juce::jmin (160.0f, area.getRight() - curveBox.getRight() - 24.0f), 32.0f);
                if (grBox.getWidth() >= 60.0f)
                {
                    g.setColour (state.darkTheme ? juce::Colour (0xaa080b10) : state.bg.darker (0.08f));
                    g.fillRoundedRectangle (grBox, 6.0f);
                    const float grNorm = juce::jlimit (0.0f, 1.0f, -state.grDb / 18.0f);
                    if (grNorm > 0.01f)
                    {
                        const float fw = grNorm * (grBox.getWidth() - 4.0f);
                        g.setColour ((state.darkTheme ? juce::Colour (0xfff59e0b) : juce::Colour (0xff9a5200))
                                         .withAlpha (0.85f));
                        g.fillRoundedRectangle (grBox.getRight() - 2.0f - fw, grBox.getY() + 2.0f,
                                                fw, grBox.getHeight() - 4.0f, 4.0f);
                    }
                    const float cleanGr = std::round (state.grDb * 10.0f) * 0.1f + 0.0f;
                    g.setColour (state.text);
                    g.setFont (j37panel::numericFont (10.5f, juce::Font::bold));
                    g.drawText ("GR " + juce::String (cleanGr, 1) + " dB",
                                grBox.reduced (8.0f, 0.0f).toNearestInt(),
                                juce::Justification::centredLeft, false);
                }
            }
        }

        void paintFxModuleStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (20.0f).reduced (8.0f, 4.0f);
            if (area.getWidth() < 60.0f || area.getHeight() < 32.0f)
                return;

            paintSpectrumBackdrop (g, area);

            const float midY = area.getCentreY();
            const float amt = (! state.activeRackStages.empty())
                                  ? juce::jlimit (0.0f, 1.0f, state.activeRackStages[0].amount)
                                  : 0.0f;

            g.setColour (state.muted.withAlpha (0.20f));
            g.drawHorizontalLine (juce::roundToInt (midY), area.getX(), area.getRight());

            // Draw expressive live curve tailored to each FX module family
            using K = mibox::ModuleKind;
            const auto k = state.kind;
            if (k == K::fxSpectral || k == K::fxVocoder)
            {
                const int bands = (k == K::fxSpectral) ? 7 : 16;
                const float gap = 5.0f;
                const float bw = juce::jmax (4.0f, (area.getWidth() - gap * static_cast<float> (bands - 1)) / static_cast<float> (bands));
                bool hasLiveSpec = false;
                for (float v : state.spectrumDb)
                    if (v > -84.0f && v < -0.5f)
                        hasLiveSpec = true;
                for (int i = 0; i < bands; ++i)
                {
                    const float u = static_cast<float> (i) / static_cast<float> (juce::jmax (1, bands - 1));
                    const float rawSpec = hasLiveSpec
                                              ? juce::jlimit (0.08f, 1.0f, (state.spectrumDb[static_cast<std::size_t> (i * 24 / bands)] + 70.0f) / 70.0f)
                                              : 0.0f;
                    const float shape = 0.22f + 0.68f * std::sin (u * juce::MathConstants<float>::pi)
                                        * (0.72f + 0.28f * std::cos (u * 9.0f));
                    const float h = area.getHeight() * 0.80f * juce::jmax (rawSpec * 0.9f, shape * (0.42f + 0.58f * amt));
                    const bool open = (k != K::fxSpectral) || (h / area.getHeight() > amt * 0.55f);
                    g.setColour (open ? state.accent.withAlpha (amt > 0.01f ? 0.78f : 0.42f) : state.muted.withAlpha (0.22f));
                    g.fillRoundedRectangle (area.getX() + static_cast<float> (i) * (bw + gap),
                                            area.getBottom() - h, bw, h, 3.0f);
                }
                if (k == K::fxSpectral)
                {
                    const float thrY = area.getBottom() - area.getHeight() * 0.80f * (0.05f + 0.55f * amt);
                    g.setColour (state.text.withAlpha (0.75f));
                    g.drawHorizontalLine (juce::roundToInt (thrY), area.getX(), area.getRight());
                }
            }
            else if (k == K::fxGranular)
            {
                const int grains = 6 + static_cast<int> (amt * 14.0f);
                for (int i = 0; i < grains; ++i)
                {
                    const float fi = static_cast<float> (i);
                    const float gx = area.getX() + area.getWidth() * (0.08f + 0.84f * std::fmod (fi * 0.371f + 0.13f, 1.0f));
                    const float gy = area.getY() + area.getHeight() * (0.14f + 0.72f * std::fmod (fi * 0.618f + 0.21f, 1.0f));
                    const float gr = 5.0f + amt * 10.0f * (0.5f + 0.5f * std::sin (fi * 1.9f));
                    g.setColour (state.accent.withAlpha (0.16f + 0.24f * (1.0f - std::fmod (fi * 0.29f, 1.0f))));
                    g.fillEllipse (gx - gr * 1.5f, gy - gr, gr * 3.0f, gr * 2.0f);
                    g.setColour (state.accent.withAlpha (0.75f));
                    g.fillEllipse (gx - 2.5f, gy - 2.5f, 5.0f, 5.0f);
                }
            }
            else if (k == K::fxCrusher)
            {
                const int steps = juce::jmax (3, 18 - static_cast<int> (amt * 13.0f));
                juce::Path p;
                constexpr int pts = 96;
                for (int i = 0; i <= pts; ++i)
                {
                    const float u = static_cast<float> (i) / static_cast<float> (pts);
                    const float s = std::sin (u * juce::MathConstants<float>::twoPi * 2.0f);
                    const float q = std::round (s * static_cast<float> (steps) * 0.5f) / (static_cast<float> (steps) * 0.5f);
                    const float px = area.getX() + u * area.getWidth();
                    const float py = midY - q * area.getHeight() * 0.36f;
                    if (i == 0) p.startNewSubPath (px, py);
                    else p.lineTo (px, py);
                }
                g.setColour (state.accent);
                g.strokePath (p, juce::PathStrokeType (1.85f));
            }
            else if (k == K::fxWah || k == K::fxComb || k == K::fxFormant)
            {
                juce::Path p, fill;
                constexpr int pts = 96;
                for (int i = 0; i <= pts; ++i)
                {
                    const float u = static_cast<float> (i) / static_cast<float> (pts);
                    float yNorm = 0.0f;
                    if (k == K::fxWah)
                    {
                        const float c = 0.28f + 0.44f * amt;
                        const float d = (u - c) / 0.11f;
                        yNorm = std::exp (-d * d) * 0.85f;
                    }
                    else if (k == K::fxComb)
                    {
                        yNorm = 0.15f + (0.2f + 0.65f * amt) * std::abs (std::sin (u * juce::MathConstants<float>::pi * 6.0f));
                    }
                    else
                    {
                        const float f1 = std::exp (-std::pow ((u - (0.18f + 0.18f * amt)) / 0.09f, 2.0f));
                        const float f2 = std::exp (-std::pow ((u - (0.48f + 0.16f * amt)) / 0.08f, 2.0f));
                        const float f3 = std::exp (-std::pow ((u - 0.78f) / 0.07f, 2.0f));
                        yNorm = juce::jlimit (0.0f, 1.0f, 0.78f * f1 + 0.88f * f2 + 0.52f * f3);
                    }
                    const float px = area.getX() + u * area.getWidth();
                    const float py = area.getBottom() - 6.0f - yNorm * (area.getHeight() - 12.0f);
                    if (i == 0)
                    {
                        p.startNewSubPath (px, py);
                        fill.startNewSubPath (px, area.getBottom());
                        fill.lineTo (px, py);
                    }
                    else
                    {
                        p.lineTo (px, py);
                        fill.lineTo (px, py);
                    }
                }
                fill.lineTo (area.getRight(), area.getBottom());
                fill.closeSubPath();
                g.setColour (state.accent.withAlpha (0.15f));
                g.fillPath (fill);
                g.setColour (state.accent);
                g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                           juce::PathStrokeType::rounded));
            }
            else
            {
                // Modulation / Pitch / RingMod dual-trace phase display
                juce::Path dryP, wetP;
                constexpr int pts = 96;
                const float cycles = (k == K::fxRingMod) ? (3.0f + amt * 9.0f)
                                   : (k == K::fxPitch)   ? 3.5f
                                                         : 2.5f;
                for (int i = 0; i <= pts; ++i)
                {
                    const float u = static_cast<float> (i) / static_cast<float> (pts);
                    const float x = area.getX() + u * area.getWidth();
                    const float base = std::sin (u * juce::MathConstants<float>::twoPi * 2.5f);
                    float mod = base;
                    if (k == K::fxTremolo)
                        mod = base * (1.0f - amt * 0.75f * (0.5f - 0.5f * std::cos (u * juce::MathConstants<float>::twoPi * 2.0f)));
                    else if (k == K::fxRingMod)
                        mod = base * std::sin (u * juce::MathConstants<float>::twoPi * cycles);
                    else if (k == K::fxVibrato || k == K::fxRotary)
                        mod = std::sin (u * juce::MathConstants<float>::twoPi * 2.5f + amt * 1.8f * std::sin (u * juce::MathConstants<float>::twoPi * 2.0f));
                    else if (k == K::fxPitch)
                        mod = std::sin (u * juce::MathConstants<float>::twoPi * (2.5f + (amt - 0.5f) * 2.2f));
                    else
                        mod = std::sin (u * juce::MathConstants<float>::twoPi * 2.5f + 0.55f + amt * 1.4f);

                    const float yd = midY - base * area.getHeight() * 0.34f;
                    const float yw = midY - mod * area.getHeight() * 0.34f;
                    if (i == 0)
                    {
                        dryP.startNewSubPath (x, yd);
                        wetP.startNewSubPath (x, yw);
                    }
                    else
                    {
                        dryP.lineTo (x, yd);
                        wetP.lineTo (x, yw);
                    }
                }
                g.setColour (state.muted.withAlpha (0.38f));
                g.strokePath (dryP, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
                g.setColour (state.accent);
                g.strokePath (wetP, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
            }
        }

        void paintAutotuneStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (18.0f).reduced (8.0f, 4.0f);
            if (area.getWidth() < 80.0f || area.getHeight() < 40.0f)
                return;

            // Top: detected note + cents deviation tuner bar (-50 .. 0 .. +50 ct)
            auto topRow = area.withHeight (juce::jmin (44.0f, area.getHeight() * 0.50f));
            const auto noteBox = topRow.removeFromLeft (72.0f);
            g.setColour (state.accent);
            g.setFont (j37panel::panelFont (22.0f, juce::Font::bold));
            g.drawText (state.detectedNote.isNotEmpty() ? state.detectedNote : "--",
                        noteBox.toNearestInt(), juce::Justification::centred, false);

            const auto meter = topRow.reduced (8.0f, 12.0f);
            g.setColour (state.muted.withAlpha (0.18f));
            g.fillRoundedRectangle (meter, 4.0f);
            g.setColour (state.accent.withAlpha (0.55f));
            g.fillRect (meter.getCentreX() - 1.0f, meter.getY() - 3.0f, 2.0f, meter.getHeight() + 6.0f);
            const float normCents = juce::jlimit (-1.0f, 1.0f, state.centsOffset / 50.0f);
            const float nx = meter.getCentreX() + normCents * (meter.getWidth() * 0.46f);
            g.setColour (state.text);
            g.fillEllipse (nx - 4.5f, meter.getCentreY() - 4.5f, 9.0f, 9.0f);

            // Bottom: 12-semitone chromatic scale ribbon highlighting active tonic/scale degrees
            const auto keys = area.withTrimmedTop (topRow.getHeight() + 8.0f)
                                  .withHeight (juce::jmin (30.0f, area.getHeight() * 0.40f));
            constexpr const char* noteNames[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const float kw = (keys.getWidth() - 33.0f) / 12.0f;
            for (int n = 0; n < 12; ++n)
            {
                const int rel = (n - (state.tonicIndex % 12) + 12) % 12;
                const bool inScale = j37::scale::contains (state.modeIndex, rel);
                const bool isTonic = (rel == 0);
                const auto kr = juce::Rectangle<float> (
                    keys.getX() + static_cast<float> (n) * (kw + 3.0f), keys.getY(), kw, keys.getHeight());
                g.setColour (isTonic ? state.accent.withAlpha (0.34f)
                                     : (inScale ? state.accent.withAlpha (0.14f)
                                                : state.muted.withAlpha (0.06f)));
                g.fillRoundedRectangle (kr, 4.0f);
                g.setColour (isTonic ? state.accent : (inScale ? state.accent.withAlpha (0.45f)
                                                               : state.muted.withAlpha (0.14f)));
                g.drawRoundedRectangle (kr, 4.0f, isTonic ? 1.25f : 1.0f);
                g.setColour (inScale ? state.text : state.muted.withAlpha (0.72f));
                g.setFont (j37panel::panelFont (10.0f, isTonic ? juce::Font::bold : juce::Font::plain));
                g.drawText (noteNames[n], kr.toNearestInt(), juce::Justification::centred, false);
            }
        }

        void paintFilterInsertStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (20.0f).withTrimmedLeft (24.0f).withTrimmedRight (8.0f);
            if (area.getWidth() < 40.0f || area.getHeight() < 30.0f)
                return;

            paintSpectrumBackdrop (g, area);

            const float fc = juce::jlimit (20.0f, 20000.0f, state.filterCutoffHz);
            const float q = juce::jlimit (0.5f, 10.0f, state.filterResQ);
            const float zeroY = area.getCentreY();
            g.setColour (state.muted.withAlpha (0.24f));
            g.drawHorizontalLine (juce::roundToInt (zeroY), area.getX(), area.getRight());

            juce::Path curve, fill;
            constexpr int pts = 128;
            for (int i = 0; i <= pts; ++i)
            {
                const float t = static_cast<float> (i) / static_cast<float> (pts);
                const float f = 20.0f * std::pow (1000.0f, t);
                const float r = f / fc;
                const float r2 = r * r;
                const float denom = std::sqrt ((1.0f - r2) * (1.0f - r2) + (r / q) * (r / q));
                float mag = 1.0f;
                if (state.filterMode == 0)      mag = 1.0f / juce::jmax (1e-4f, denom);          // LP
                else if (state.filterMode == 1) mag = r2 / juce::jmax (1e-4f, denom);            // HP
                else                            mag = (r / q) / juce::jmax (1e-4f, denom);       // BP
                const float db = juce::jlimit (-24.0f, 18.0f, 20.0f * std::log10 (juce::jmax (1e-4f, mag)));
                const float px = area.getX() + t * area.getWidth();
                const float py = zeroY - (db / 24.0f) * (area.getHeight() * 0.48f);
                if (i == 0)
                {
                    curve.startNewSubPath (px, py);
                    fill.startNewSubPath (px, area.getBottom());
                    fill.lineTo (px, py);
                }
                else
                {
                    curve.lineTo (px, py);
                    fill.lineTo (px, py);
                }
            }
            fill.lineTo (area.getRight(), area.getBottom());
            fill.closeSubPath();
            g.setColour (state.accent.withAlpha (0.14f));
            g.fillPath (fill);
            g.setColour (state.accent);
            g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));

            // Glowing cutoff marker
            const float ct = std::log10 (fc / 20.0f) / 3.0f;
            const float cx = area.getX() + ct * area.getWidth();
            g.setColour (state.accent.withAlpha (0.35f));
            g.drawVerticalLine (juce::roundToInt (cx), area.getY(), area.getBottom());
        }

        void paintRiderStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (24.0f).reduced (10.0f, 6.0f);
            if (area.getWidth() < 80.0f || area.getHeight() < 34.0f)
                return;

            const float rowGap = 10.0f;
            const float barH = juce::jlimit (10.0f, 18.0f, (area.getHeight() - rowGap - 16.0f) * 0.5f);
            const float labelW = 58.0f;
            const float trackX = area.getX() + labelW;
            const float trackW = juce::jmax (40.0f, area.getWidth() - labelW - 4.0f);

            const auto lblFont = j37panel::panelFont (9.0f, juce::Font::bold);
            g.setFont (lblFont);

            // Row 1: Loudness vs Target (-60 .. 0 dB)
            const float y1 = area.getY() + 2.0f;
            const auto levelTrack = juce::Rectangle<float> (trackX, y1, trackW, barH);
            constexpr const char* modeTags[4] { "RMS", "LUFS", "PEAK", "VU" };
            g.setColour (state.muted);
            g.drawText (modeTags[juce::jlimit (0, 3, state.riderMode)],
                        juce::Rectangle<float> (area.getX(), y1, labelW - 6.0f, barH).toNearestInt(),
                        juce::Justification::centredRight, false);

            g.setColour (state.darkTheme ? juce::Colour (0xaa070a10) : state.bg.darker (0.10f));
            g.fillRoundedRectangle (levelTrack, 4.0f);
            const float meas01 = juce::jlimit (0.0f, 1.0f, (state.riderMeasuredDb + 60.0f) / 60.0f);
            if (meas01 > 0.005f)
            {
                juce::ColourGradient lg (state.accent.withAlpha (0.35f), trackX, y1,
                                         state.accent.withAlpha (0.90f), trackX + trackW * meas01, y1, false);
                g.setGradientFill (lg);
                g.fillRoundedRectangle (levelTrack.withWidth (trackW * meas01), 4.0f);
            }
            const float tgt01 = juce::jlimit (0.0f, 1.0f, (state.riderTargetDb + 60.0f) / 60.0f);
            const float tgtX = trackX + trackW * tgt01;
            g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.92f) : state.text);
            g.drawLine (tgtX, y1 - 3.0f, tgtX, y1 + barH + 3.0f, 2.0f);
            g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.10f) : state.muted.withAlpha (0.30f));
            g.drawRoundedRectangle (levelTrack, 4.0f, 1.0f);

            // Row 2: Bidirectional Ride Gain (-24 .. +24 dB)
            const float y2 = y1 + barH + rowGap;
            const auto gainTrack = juce::Rectangle<float> (trackX, y2, trackW, barH);
            g.setColour (state.muted);
            g.drawText (state.riderAuto ? "AUTO" : "TRIM",
                        juce::Rectangle<float> (area.getX(), y2, labelW - 6.0f, barH).toNearestInt(),
                        juce::Justification::centredRight, false);

            g.setColour (state.darkTheme ? juce::Colour (0xaa070a10) : state.bg.darker (0.10f));
            g.fillRoundedRectangle (gainTrack, 4.0f);
            const float centreX = trackX + trackW * 0.5f;
            const float range01 = juce::jlimit (0.0f, 1.0f, state.riderRangeDb / 24.0f);
            if (state.riderAuto && range01 > 0.01f)
            {
                const float rHalf = trackW * 0.5f * range01;
                g.setColour (state.accent.withAlpha (0.10f));
                g.fillRoundedRectangle (centreX - rHalf, y2, rHalf * 2.0f, barH, 3.0f);
            }
            const float shownDb = state.riderAuto ? state.riderGainDb : state.riderManualDb;
            const float gainNorm = juce::jlimit (-1.0f, 1.0f, shownDb / 24.0f);
            if (std::abs (gainNorm) > 0.005f)
            {
                const float gx0 = gainNorm >= 0.0f ? centreX : centreX + gainNorm * trackW * 0.5f;
                const float gw = std::abs (gainNorm) * trackW * 0.5f;
                const auto fillCol = state.riderAuto ? state.accent : state.accent.interpolatedWith (state.text, 0.25f);
                g.setColour (fillCol.withAlpha (0.85f));
                g.fillRoundedRectangle (gx0, y2 + 1.0f, gw, barH - 2.0f, 3.0f);
            }
            g.setColour (state.muted.withAlpha (0.55f));
            g.drawVerticalLine (juce::roundToInt (centreX), y2 - 2.0f, y2 + barH + 2.0f);
            g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.10f) : state.muted.withAlpha (0.30f));
            g.drawRoundedRectangle (gainTrack, 4.0f, 1.0f);

            // Subtle dB tick labels under gain bar
            g.setFont (j37panel::numericFont (8.5f, juce::Font::plain));
            g.setColour (state.muted.withAlpha (0.72f));
            const float tickY = y2 + barH + 2.0f;
            g.drawText ("-24", juce::Rectangle<float> (trackX, tickY, 28.0f, 12.0f).toNearestInt(),
                        juce::Justification::centredLeft, false);
            g.drawText ("0 dB", juce::Rectangle<float> (centreX - 18.0f, tickY, 36.0f, 12.0f).toNearestInt(),
                        juce::Justification::centred, false);
            g.drawText ("+24", juce::Rectangle<float> (trackX + trackW - 28.0f, tickY, 28.0f, 12.0f).toNearestInt(),
                        juce::Justification::centredRight, false);
        }

        void paintLimiterStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (24.0f).reduced (12.0f, 8.0f);
            if (area.getWidth() < 80.0f || area.getHeight() < 36.0f)
                return;

            const float meterW = juce::jmin (44.0f, area.getWidth() * 0.14f);
            const auto sqMax = juce::jmin (area.getHeight(), area.getWidth() - meterW - 28.0f);
            const auto curveBox = juce::Rectangle<float> (
                area.getCentreX() - (sqMax + meterW + 22.0f) * 0.5f,
                area.getCentreY() - sqMax * 0.5f, sqMax, sqMax);

            // Grid and -36..0 dB transfer frame
            g.setColour (state.darkTheme ? juce::Colour (0x660b0f15) : state.bg.darker (0.04f));
            g.fillRoundedRectangle (curveBox, 5.0f);
            g.setColour (state.muted.withAlpha (0.20f));
            g.drawRoundedRectangle (curveBox, 5.0f, 1.0f);
            for (int db : { -24, -12 })
            {
                const float u = static_cast<float> (db + 36) / 36.0f;
                const float gx = curveBox.getX() + u * curveBox.getWidth();
                const float gy = curveBox.getBottom() - u * curveBox.getHeight();
                g.setColour (state.muted.withAlpha (0.10f));
                g.drawLine (gx, curveBox.getY(), gx, curveBox.getBottom(), 1.0f);
                g.drawLine (curveBox.getX(), gy, curveBox.getRight(), gy, 1.0f);
            }

            // Unity diagonal
            g.setColour (state.muted.withAlpha (0.24f));
            g.drawLine (curveBox.getX(), curveBox.getBottom(), curveBox.getRight(), curveBox.getY(), 1.0f);

            // Ceiling region shading
            const float ceilU = juce::jlimit (0.0f, 1.0f, (state.limiterCeilingDb + 36.0f) / 36.0f);
            const float ceilY = curveBox.getBottom() - ceilU * curveBox.getHeight();
            g.setColour (state.accent.withAlpha (0.10f));
            g.fillRect (curveBox.getX(), curveBox.getY(), curveBox.getWidth(), ceilY - curveBox.getY());
            const float dash[2] { 4.0f, 3.0f };
            g.setColour (state.accent.withAlpha (0.72f));
            g.drawDashedLine (juce::Line<float> (curveBox.getX(), ceilY, curveBox.getRight(), ceilY), dash, 2, 1.2f);

            // Brickwall transfer curve shifted by input gain
            juce::Path transfer;
            constexpr int steps = 72;
            for (int i = 0; i <= steps; ++i)
            {
                const float u = static_cast<float> (i) / static_cast<float> (steps);
                const float inDb = -36.0f + u * 36.0f;
                const float outDb = juce::jmin (state.limiterCeilingDb, inDb + state.limiterGainDb);
                const float x = curveBox.getX() + u * curveBox.getWidth();
                const float y = curveBox.getBottom() - juce::jlimit (0.0f, 1.0f, (outDb + 36.0f) / 36.0f) * curveBox.getHeight();
                if (i == 0)
                    transfer.startNewSubPath (x, y);
                else
                    transfer.lineTo (x, y);
            }
            g.setColour (state.accent);
            g.strokePath (transfer, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));

            // Live vertical GR reduction meter
            const auto grBox = juce::Rectangle<float> (curveBox.getRight() + 22.0f, curveBox.getY(), meterW, curveBox.getHeight());
            g.setColour (state.darkTheme ? juce::Colour (0x880b0f15) : state.bg.darker (0.06f));
            g.fillRoundedRectangle (grBox, 4.0f);
            const float grFrac = juce::jlimit (0.0f, 1.0f, state.limiterGrDb / 24.0f);
            if (grFrac > 0.005f)
            {
                g.setColour (state.accent);
                g.fillRoundedRectangle (grBox.withHeight (grBox.getHeight() * grFrac).reduced (2.0f, 1.0f), 3.0f);
            }
            g.setColour (state.muted.withAlpha (0.28f));
            g.drawRoundedRectangle (grBox, 4.0f, 1.0f);

            g.setFont (j37panel::numericFont (9.0f, juce::Font::bold));
            g.setColour (state.muted);
            g.drawText ("GR", grBox.withTrimmedTop (grBox.getHeight() - 16.0f).toNearestInt(),
                        juce::Justification::centred, false);
            g.setColour (state.text);
            const float cleanGr = std::round (state.limiterGrDb * 10.0f) * 0.1f;
            g.drawText (cleanGr > 0.05f ? ("-" + juce::String (cleanGr, 1)) : "0.0",
                        grBox.withHeight (16.0f).toNearestInt(), juce::Justification::centred, false);
        }

        void paintClipperStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (24.0f).reduced (12.0f, 8.0f);
            if (area.getWidth() < 80.0f || area.getHeight() < 36.0f)
                return;

            const float meterW = juce::jmin (44.0f, area.getWidth() * 0.14f);
            const auto sqMax = juce::jmin (area.getHeight(), area.getWidth() - meterW - 28.0f);
            const auto curveBox = juce::Rectangle<float> (
                area.getCentreX() - (sqMax + meterW + 22.0f) * 0.5f,
                area.getCentreY() - sqMax * 0.5f, sqMax, sqMax);

            g.setColour (state.darkTheme ? juce::Colour (0x660b0f15) : state.bg.darker (0.04f));
            g.fillRoundedRectangle (curveBox, 5.0f);
            g.setColour (state.muted.withAlpha (0.20f));
            g.drawRoundedRectangle (curveBox, 5.0f, 1.0f);

            const float cx = curveBox.getCentreX();
            const float cy = curveBox.getCentreY();
            g.setColour (state.muted.withAlpha (0.14f));
            g.drawLine (curveBox.getX(), cy, curveBox.getRight(), cy, 1.0f);
            g.drawLine (cx, curveBox.getY(), cx, curveBox.getBottom(), 1.0f);

            // Unity reference diagonal (-1.5 .. +1.5)
            constexpr float range = 1.5f;
            g.setColour (state.muted.withAlpha (0.22f));
            g.drawLine (curveBox.getX(), curveBox.getBottom(), curveBox.getRight(), curveBox.getY(), 1.0f);

            const float ceilLin = std::pow (10.0f, juce::jlimit (-18.0f, 0.0f, state.clipperCeilingDb) * 0.05f);
            const float driveLin = std::pow (10.0f, juce::jlimit (0.0f, 24.0f, state.clipperDriveDb) * 0.05f);
            const float ceilYPos = cy - (ceilLin / range) * (curveBox.getHeight() * 0.5f);
            const float ceilYNeg = cy + (ceilLin / range) * (curveBox.getHeight() * 0.5f);
            const float dash[2] { 4.0f, 3.0f };
            g.setColour (state.accent.withAlpha (0.50f));
            g.drawDashedLine (juce::Line<float> (curveBox.getX(), ceilYPos, curveBox.getRight(), ceilYPos), dash, 2, 1.0f);
            g.drawDashedLine (juce::Line<float> (curveBox.getX(), ceilYNeg, curveBox.getRight(), ceilYNeg), dash, 2, 1.0f);

            // Exact DSP transfer curve plotted via ClipperProcessor::shapeSample()
            const auto curve = static_cast<j37dsp::ClipperProcessor::SoftCurve> (
                juce::jlimit (0, 3, state.clipperCurve));
            juce::Path path;
            constexpr int steps = 96;
            for (int i = 0; i <= steps; ++i)
            {
                const float u = static_cast<float> (i) / static_cast<float> (steps);
                const float inX = (u * 2.0f - 1.0f) * range;
                const float outY = j37dsp::ClipperProcessor::shapeSample (
                    inX * driveLin, ceilLin, state.clipperSoftMode, state.clipperKnee01, curve);
                const float px = curveBox.getX() + u * curveBox.getWidth();
                const float py = cy - juce::jlimit (-range, range, outY) / range * (curveBox.getHeight() * 0.5f);
                if (i == 0)
                    path.startNewSubPath (px, py);
                else
                    path.lineTo (px, py);
            }
            g.setColour (state.accent);
            g.strokePath (path, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));

            // Highlight Soft Mode knee point
            if (state.clipperSoftMode)
            {
                const float t = (1.0f - 0.85f * juce::jlimit (0.0f, 1.0f, state.clipperKnee01)) * ceilLin;
                const float kneeIn = t / std::max (1.0e-3f, driveLin);
                if (kneeIn <= range)
                {
                    const float kx = cx + (kneeIn / range) * (curveBox.getWidth() * 0.5f);
                    const float ky = cy - (t / range) * (curveBox.getHeight() * 0.5f);
                    g.setColour (state.accent.brighter (0.35f));
                    g.fillEllipse (kx - 3.5f, ky - 3.5f, 7.0f, 7.0f);
                }
            }

            // Live CLIP reduction meter
            const auto clipBox = juce::Rectangle<float> (curveBox.getRight() + 22.0f, curveBox.getY(), meterW, curveBox.getHeight());
            g.setColour (state.darkTheme ? juce::Colour (0x880b0f15) : state.bg.darker (0.06f));
            g.fillRoundedRectangle (clipBox, 4.0f);
            const float clipFrac = juce::jlimit (0.0f, 1.0f, state.clipperClipDb / 18.0f);
            if (clipFrac > 0.005f)
            {
                g.setColour (state.accent);
                g.fillRoundedRectangle (clipBox.withHeight (clipBox.getHeight() * clipFrac).reduced (2.0f, 1.0f), 3.0f);
            }
            g.setColour (state.muted.withAlpha (0.28f));
            g.drawRoundedRectangle (clipBox, 4.0f, 1.0f);

            g.setFont (j37panel::numericFont (8.5f, juce::Font::bold));
            g.setColour (state.muted);
            g.drawText ("CLIP", clipBox.withTrimmedTop (clipBox.getHeight() - 16.0f).toNearestInt(),
                        juce::Justification::centred, false);
            g.setColour (state.text);
            const float cleanClip = std::round (state.clipperClipDb * 10.0f) * 0.1f;
            g.drawText (cleanClip > 0.05f ? ("-" + juce::String (cleanClip, 1)) : "0.0",
                        clipBox.withHeight (16.0f).toNearestInt(), juce::Justification::centred, false);
        }

        void paintHudCapsules (juce::Graphics& g, juce::Rectangle<float> frame) const
        {
            const float pillH = 20.0f;
            const float pillY = frame.getBottom() - pillH - 6.0f;
            auto hudFont = j37panel::numericFont (10.0f, juce::Font::bold);
            hudFont.setExtraKerningFactor (0.05f);
            g.setFont (hudFont);

            auto quantizePillW = [] (float rawW, float maxW) noexcept
            {
                const float snapped = std::ceil ((rawW + 16.0f) / 24.0f) * 24.0f;
                return juce::jmin (maxW, snapped);
            };

            if (state.hudLeft.isNotEmpty())
            {
                const float tw = juce::GlyphArrangement::getStringWidth (hudFont, state.hudLeft);
                const auto r = juce::Rectangle<float> (
                    frame.getX() + 10.0f, pillY,
                    quantizePillW (tw, frame.getWidth() * 0.56f), pillH);
                g.setColour (state.darkTheme ? juce::Colour (0xb0070a10) : state.bg.darker (0.06f));
                g.fillRoundedRectangle (r, 5.0f);
                g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.09f) : state.muted.withAlpha (0.35f));
                g.drawRoundedRectangle (r, 5.0f, 1.0f);
                g.setColour (state.text.withAlpha (0.92f));
                g.drawText (state.hudLeft, r.reduced (6.0f, 0.0f).toNearestInt(),
                            juce::Justification::centredLeft, true);
            }
            if (state.hudRight.isNotEmpty())
            {
                const float tw = juce::GlyphArrangement::getStringWidth (hudFont, state.hudRight);
                const float rw = quantizePillW (tw, frame.getWidth() * 0.42f);
                const auto r = juce::Rectangle<float> (frame.getRight() - rw - 10.0f, pillY, rw, pillH);
                g.setColour (state.darkTheme ? juce::Colour (0xb0070a10) : state.bg.darker (0.06f));
                g.fillRoundedRectangle (r, 5.0f);
                g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.09f) : state.muted.withAlpha (0.35f));
                g.drawRoundedRectangle (r, 5.0f, 1.0f);
                g.setColour (j37panel::readableAccentInk (state.accent, state.darkTheme));
                g.drawText (state.hudRight, r.reduced (6.0f, 0.0f).toNearestInt(),
                            juce::Justification::centredRight, true);
            }
        }

        ModuleStageState state;
    };
}
