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
#include "DSP/MasterAutoEq.h"
#include "Graph/ChainModel.h"
#include "GUI/Hardware3DLayout.h"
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
        j37panel::ThemeChoice themeChoice = j37panel::ThemeChoice::darkMetal;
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

        // Saturation / Drive / Tube models / Extra hardware params
        float drive = 0.35f;
        float bias = 0.0f;
        float tone = 0.5f;
        int tubeModelIndex = 0; // 0..5 Valve, 0..3 Pentode/Triode, last index = Off
        int hwModelIndex = 0;   // 0..5 Transformer, 0..4 Transistor
        float preampDistortion = 0.0f;
        float diLoad = 0.0f;
        float diXfmr = 0.0f;
        int diPad = 0;
        float ampDrive = 0.0f;
        float ampPresence = 0.5f;
        float ampCabinet = 0.0f;
        float ampBias = 0.5f;
        juce::String tubeModelName;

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
        float spaceDuck01 = 0.0f;
        float spaceDuckGain = 1.0f;

        // Spectral Blur / Freeze
        float spectralBlur01 = 0.0f;
        float spectralTilt = 0.0f;
        float spectralLowCutHz = 80.0f;
        float spectralHighCutHz = 16000.0f;
        float spectralWidth01 = 0.75f;
        bool spectralFreeze = false;
        std::array<float, 24> spectralCloudDb = [] {
            std::array<float, 24> a {};
            a.fill (-90.0f);
            return a;
        }();

        // Vinyl
        float vinylWear = 0.2f;
        float vinylCrackle = 0.15f;
        float vinylWarp = 0.1f;
        int vinylType = 0;        // 0=LP, 1=Single 45, 2=Shellac 78, 3=Worn, 4=Dubplate, 5=Half-Speed, 6=Off
        int vinylSpeed = 0;       // 0=33, 1=45, 2=78, 3=Off
        int vinylGeneration = 0;  // 0=Lacquer, 1=Direct, 2=Printed, 3=Off
        int vinylTurntable = 0;   // 0=Belt, 1=Direct, 2=Idler, 3=Off
        int vinylCartridge = 0;   // 0=MM, 1=MC, 2=DJ, 3=Off
        float vinylDust = 0.0f;
        float vinylScratch = 0.0f;
        float vinylElectrical = 0.0f;
        float vinylClicks = 0.0f;
        float vinylRumble = 0.0f;
        juce::String vinylSpeedText { "33 RPM" };

        // Dynamics / Compressor / Transient
        float compThreshDb = -18.0f;
        float compRatio = 4.0f;
        float compKneeDb = 3.0f;
        float compInputDb = 0.0f;
        float compUpward = 0.0f;
        bool compAllButtons = false;
        int compMode = 0; // 0=VCA, 1=FET, 2=OPTO, 3=TUBE, 4=BUS, 5=CLEAN, 6=MULTIBAND, 7=OTT
        std::array<float, 6> compBandGrDb {};
        float transAttack = 0.0f;
        float transSustain = 0.0f;

        // Subfund
        float subfundTrackedHz = 0.0f;
        float subfundConfidence = 0.0f;
        float subfundAmount = 0.0f;
        juce::String subfundNote { "--" };

        // Anti-Resonant (Soothe-style)
        std::array<float, 24> antiResReductionDb {};
        float antiResPeakDb = 0.0f;
        float antiResLowHz = 200.0f;
        float antiResHighHz = 12000.0f;
        bool antiResHard = false;
        bool antiResDelta = false;

        // Gate / Expander / Duck
        float gateThreshDb = -80.0f;
        float gateRangeDb = -60.0f;
        float gateHysteresisDb = 4.0f;
        float gateGrDb = 0.0f;
        float gateInDb = -120.0f;
        float gateScHpfHz = 20.0f;
        float gateScLpfHz = 20000.0f;
        float gateLookaheadMs = 0.0f;
        int gateMode = 0;   // 0=Gate, 1=Expander, 2=Duck
        int gateState = 2;  // 0=Closed, 1=Hold, 2=Open
        bool gateFlip = false;

        // Utility
        float utilTrimDb = 0.0f;
        float utilPanPct = 0.0f;
        float utilBalancePct = 0.0f;
        bool utilInvertL = false;
        bool utilInvertR = false;
        bool utilMono = false;
        bool utilSwapLr = false;
        int utilMsMode = 0;
        bool utilDcBlock = false;

        // Stereo Control
        float stereoLowWidthPct = 100.0f;
        float stereoMidWidthPct = 100.0f;
        float stereoHighWidthPct = 100.0f;
        float stereoLowSplitHz = 250.0f;
        float stereoHighSplitHz = 3500.0f;
        float stereoBassMonoHz = 0.0f;
        float stereoMinCorr = -1.0f;
        bool stereoMultiband = false;
        float stereoCorrelation = 1.0f;

        // De-Hum
        float dehumBaseHz = 50.0f;
        float dehumTrackedHz = 50.0f;
        int dehumHarmonics = 6;
        float dehumAmount01 = 0.0f;
        float dehumDepthDb = 24.0f;
        float dehumQ = 28.0f;
        bool dehumAdaptive = true;
        bool dehumDelta = false;

        // Denoise
        float denoiseReductionDb = 0.0f;
        float denoiseSensitivity = 1.0f;
        float denoiseSmooth01 = 0.85f;
        bool denoiseLearn = false;
        bool denoiseAdaptive = true;
        bool denoiseDelta = false;
        bool denoiseLearned = false;

        // Exciter
        float exciterFreqHz = 3500.0f;
        float exciterDrive01 = 0.0f;
        float exciterHarmonics01 = 0.50f;
        float exciterTrimDb = 0.0f;
        int exciterOsIndex = 1;

        // Unmask
        float unmaskAmount01 = 0.0f;
        float unmaskMaxCutDb = 12.0f;
        float unmaskLowHz = 80.0f;
        float unmaskHighHz = 12000.0f;
        bool unmaskSelfSc = false;
        bool unmaskDelta = false;
        bool unmaskScActive = false;
        std::array<float, 8> unmaskBandCutsDb {};

        // Vocal Voices
        float voicesDoublerMix01 = 0.0f;
        bool voicesDoubler4 = false;
        float voicesHarmMix01 = 0.0f;
        int voicesHarmMode = 0;
        int voicesHarmInterval = 4;
        float voicesHarmSpread01 = 0.65f;
        float voicesDimAmt01 = 0.0f;

        // Master AutoEQ
        float autoEqAmount01 = 0.0f;
        int autoEqTarget = 1;
        float autoEqMaxRangeDb = 6.0f;
        float autoEqTiltDb = 0.0f;
        bool autoEqLearning = false;
        bool autoEqHasCustomRef = false;
        juce::String autoEqRefName;
        std::array<float, 32> autoEqInputDb = [] {
            std::array<float, 32> a {};
            a.fill (-90.0f);
            return a;
        }();
        std::array<float, 32> autoEqTargetDb {};
        std::array<float, 32> autoEqEqDb {};

        // Filter insert
        float filterCutoffHz = 1200.0f;
        float filterResQ = 0.707f;
        int filterMode = 0; // 0=LP, 1=BP, 2=HP

        // Autotune
        int tonicIndex = 0; // 0=C .. 11=B
        int modeIndex = 0;  // 0=Chromatic, 1=Major, 2=Minor, etc.
        juce::String detectedNote { "--" };
        juce::String targetNote {};
        int detectedPitchClass = -1;
        int targetPitchClass = -1;
        float centsOffset = 0.0f;
        float autoTuneDetectedHz = 0.0f;
        float autoTuneTargetHz = 0.0f;
        float autoTuneConfidence = 0.0f;
        float autoTuneToleranceCents = 10.0f;
        bool autoTuneEngaged = false;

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

        void tickAnimation (float dtSec, bool reducedMotion)
        {
            if (reducedMotion || dtSec <= 0.0f || dtSec > 0.25f)
                return;

            if (state.kind == mibox::ModuleKind::vinyl)
            {
                if (state.vinylSpeed == 3 || state.vinylType == 6)
                    return;
                const float rpm = (state.vinylSpeed == 2) ? 78.0f
                                  : (state.vinylSpeed == 1 ? 45.0f : 33.333f);
                const float omega = (rpm / 60.0f) * 6.2831853f;
                vinylAngleRad = std::fmod (vinylAngleRad - omega * dtSec, 6.2831853f);
                repaint();
            }
            else if (state.kind == mibox::ModuleKind::satValve
                     || state.kind == mibox::ModuleKind::satPentode
                     || state.kind == mibox::ModuleKind::satTriode
                     || state.kind == mibox::ModuleKind::ampCab
                     || state.kind == mibox::ModuleKind::preamp
                     || state.kind == mibox::ModuleKind::satTransformer
                     || state.kind == mibox::ModuleKind::satTransistor)
            {
                animPhaseSec = std::fmod (animPhaseSec + dtSec, 628.31853f);
                repaint();
            }
            else if (state.kind == mibox::ModuleKind::autotune)
            {
                const bool live = state.autoTuneDetectedHz > 20.0f && state.detectedPitchClass >= 0;
                const float alphaCents = reducedMotion ? 1.0f : (1.0f - std::exp (-dtSec / 0.045f));
                const float alphaConf = reducedMotion ? 1.0f : (1.0f - std::exp (-dtSec / 0.065f));
                bool needsRepaint = false;

                const float prevCents = displayCents;
                const float prevConf = displayAtConf;
                const float prevHold = atHoldSec;

                if (live)
                {
                    atHoldSec = 0.28f;
                    heldAtNote = state.detectedNote;
                    heldAtTarget = state.targetNote;
                    heldAtHz = state.autoTuneDetectedHz;
                    heldAtPitchClass = state.detectedPitchClass;
                    heldAtTargetClass = state.targetPitchClass;
                    displayCents += (state.centsOffset - displayCents) * alphaCents;
                }
                else if (atHoldSec > 0.0f)
                {
                    atHoldSec = juce::jmax (0.0f, atHoldSec - dtSec);
                    if (atHoldSec <= 0.0f)
                    {
                        heldAtNote = "--";
                        heldAtTarget = {};
                        heldAtHz = 0.0f;
                        heldAtPitchClass = -1;
                        heldAtTargetClass = -1;
                    }
                    displayCents += (0.0f - displayCents) * (1.0f - std::exp (-dtSec / 0.14f));
                }
                else
                {
                    displayCents += (0.0f - displayCents) * (1.0f - std::exp (-dtSec / 0.14f));
                }

                displayAtConf += (state.autoTuneConfidence - displayAtConf) * alphaConf;

                pitchTraceAccum += dtSec;
                constexpr float traceStepSec = 1.0f / 30.0f;
                if (pitchTraceAccum >= traceStepSec)
                {
                    pitchTraceAccum = std::fmod (pitchTraceAccum, traceStepSec);
                    const auto idx = static_cast<std::size_t> (pitchTraceWrite);
                    pitchTraceCents[idx] = live ? juce::jlimit (-50.0f, 50.0f, state.centsOffset) : displayCents;
                    pitchTraceValid[idx] = live ? juce::jlimit (0.35f, 1.0f, state.autoTuneConfidence) : 0.0f;
                    pitchTraceWrite = (pitchTraceWrite + 1) % static_cast<int> (pitchTraceCents.size());
                    if (live || prevHold > 0.0f)
                        needsRepaint = true;
                }

                if (std::abs (displayCents - prevCents) > 0.05f
                    || std::abs (displayAtConf - prevConf) > 0.005f
                    || (prevHold > 0.0f && atHoldSec <= 0.0f))
                {
                    needsRepaint = true;
                }

                if (needsRepaint)
                    repaint();
            }
            else if (state.kind == mibox::ModuleKind::subfund)
            {
                const bool live = state.subfundTrackedHz > 16.0f && state.subfundConfidence > 0.25f;
                const float alphaHz = reducedMotion ? 1.0f : (1.0f - std::exp (-dtSec / 0.050f));
                const float alphaConf = reducedMotion ? 1.0f : (1.0f - std::exp (-dtSec / 0.070f));
                const float prevHz = displaySubHz;
                const float prevConf = displaySubConf;
                const float prevHold = subHoldSec;

                if (live)
                {
                    subHoldSec = 0.25f;
                    heldSubNote = state.subfundNote.isNotEmpty() ? state.subfundNote : "--";
                    if (displaySubHz <= 16.0f || std::abs (std::log2 (state.subfundTrackedHz / displaySubHz)) > 0.25f)
                        displaySubHz = state.subfundTrackedHz;
                    else
                        displaySubHz += (state.subfundTrackedHz - displaySubHz) * alphaHz;
                }
                else if (subHoldSec > 0.0f)
                {
                    subHoldSec = juce::jmax (0.0f, subHoldSec - dtSec);
                    if (subHoldSec <= 0.0f)
                    {
                        heldSubNote = "--";
                        displaySubHz = 0.0f;
                    }
                }
                else
                {
                    displaySubHz = 0.0f;
                }

                displaySubConf += (state.subfundConfidence - displaySubConf) * alphaConf;

                if (std::abs (displaySubHz - prevHz) > 0.1f
                    || std::abs (displaySubConf - prevConf) > 0.005f
                    || (prevHold > 0.0f && subHoldSec <= 0.0f))
                {
                    repaint();
                }
            }
        }

        void setState (const ModuleStageState& next)
        {
            bool changed = (state.kind != next.kind)
                           || (state.subView != next.subView)
                           || (state.darkTheme != next.darkTheme)
                           || (state.themeChoice != next.themeChoice)
                           || (state.tubeModelIndex != next.tubeModelIndex)
                           || (state.hwModelIndex != next.hwModelIndex)
                           || (state.diPad != next.diPad)
                           || std::abs (state.preampDistortion - next.preampDistortion) > 0.004f
                           || std::abs (state.diLoad - next.diLoad) > 0.004f
                           || std::abs (state.diXfmr - next.diXfmr) > 0.004f
                           || std::abs (state.ampDrive - next.ampDrive) > 0.004f
                           || std::abs (state.ampPresence - next.ampPresence) > 0.004f
                           || std::abs (state.ampCabinet - next.ampCabinet) > 0.004f
                           || std::abs (state.ampBias - next.ampBias) > 0.004f
                           || (state.tubeModelName != next.tubeModelName)
                           || (state.vinylType != next.vinylType)
                           || (state.vinylSpeed != next.vinylSpeed)
                           || (state.vinylGeneration != next.vinylGeneration)
                           || (state.vinylTurntable != next.vinylTurntable)
                           || (state.vinylCartridge != next.vinylCartridge)
                           || std::abs (state.vinylDust - next.vinylDust) > 0.004f
                           || std::abs (state.vinylScratch - next.vinylScratch) > 0.004f
                           || std::abs (state.vinylElectrical - next.vinylElectrical) > 0.004f
                           || std::abs (state.vinylClicks - next.vinylClicks) > 0.004f
                           || std::abs (state.vinylRumble - next.vinylRumble) > 0.004f
                           || (state.accent != next.accent)
                           || (state.bg != next.bg)
                           || (state.hudLeft != next.hudLeft)
                           || (state.hudRight != next.hudRight)
                           || (state.tonicIndex != next.tonicIndex)
                           || (state.modeIndex != next.modeIndex)
                           || (state.detectedNote != next.detectedNote)
                           || (state.targetNote != next.targetNote)
                           || (state.detectedPitchClass != next.detectedPitchClass)
                           || (state.targetPitchClass != next.targetPitchClass)
                           || (state.autoTuneEngaged != next.autoTuneEngaged)
                           || (state.subfundNote != next.subfundNote)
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
                           || std::abs (state.autoTuneDetectedHz - next.autoTuneDetectedHz) > 0.25f
                           || std::abs (state.autoTuneConfidence - next.autoTuneConfidence) > 0.01f
                           || std::abs (state.autoTuneToleranceCents - next.autoTuneToleranceCents) > 0.25f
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
                           || state.compMode != next.compMode
                           || std::abs (state.compKneeDb - next.compKneeDb) > 0.1f
                           || std::abs (state.compInputDb - next.compInputDb) > 0.05f
                           || state.compAllButtons != next.compAllButtons
                           || std::abs (state.compUpward - next.compUpward) > 0.002f
                           || std::abs (state.subfundTrackedHz - next.subfundTrackedHz) > 0.5f
                           || std::abs (state.subfundConfidence - next.subfundConfidence) > 0.01f
                           || std::abs (state.subfundAmount - next.subfundAmount) > 0.005f
                           || std::abs (state.antiResPeakDb - next.antiResPeakDb) > 0.05f
                           || std::abs (state.antiResLowHz - next.antiResLowHz) > 1.0f
                           || std::abs (state.antiResHighHz - next.antiResHighHz) > 10.0f
                           || state.antiResHard != next.antiResHard
                           || state.antiResDelta != next.antiResDelta
                           || std::abs (state.gateThreshDb - next.gateThreshDb) > 0.1f
                           || std::abs (state.gateRangeDb - next.gateRangeDb) > 0.2f
                           || std::abs (state.gateHysteresisDb - next.gateHysteresisDb) > 0.1f
                           || std::abs (state.gateGrDb - next.gateGrDb) > 0.08f
                           || std::abs (state.gateInDb - next.gateInDb) > 0.15f
                           || std::abs (state.gateScHpfHz - next.gateScHpfHz) > 1.0f
                           || std::abs (state.gateScLpfHz - next.gateScLpfHz) > 10.0f
                           || std::abs (state.gateLookaheadMs - next.gateLookaheadMs) > 0.05f
                           || state.gateMode != next.gateMode
                           || state.gateState != next.gateState
                           || state.gateFlip != next.gateFlip
                           || std::abs (state.dehumBaseHz - next.dehumBaseHz) > 0.05f
                           || std::abs (state.dehumTrackedHz - next.dehumTrackedHz) > 0.05f
                           || state.dehumHarmonics != next.dehumHarmonics
                           || std::abs (state.dehumAmount01 - next.dehumAmount01) > 0.005f
                           || std::abs (state.dehumDepthDb - next.dehumDepthDb) > 0.1f
                           || std::abs (state.dehumQ - next.dehumQ) > 0.2f
                           || state.dehumAdaptive != next.dehumAdaptive
                           || state.dehumDelta != next.dehumDelta
                           || std::abs (state.denoiseReductionDb - next.denoiseReductionDb) > 0.05f
                           || std::abs (state.denoiseSensitivity - next.denoiseSensitivity) > 0.01f
                           || std::abs (state.denoiseSmooth01 - next.denoiseSmooth01) > 0.005f
                           || state.denoiseLearn != next.denoiseLearn
                           || state.denoiseAdaptive != next.denoiseAdaptive
                           || state.denoiseDelta != next.denoiseDelta
                           || state.denoiseLearned != next.denoiseLearned
                           || std::abs (state.exciterFreqHz - next.exciterFreqHz) > 5.0f
                           || std::abs (state.exciterDrive01 - next.exciterDrive01) > 0.004f
                           || std::abs (state.exciterHarmonics01 - next.exciterHarmonics01) > 0.004f
                           || state.exciterOsIndex != next.exciterOsIndex
                           || std::abs (state.unmaskAmount01 - next.unmaskAmount01) > 0.004f
                           || std::abs (state.unmaskMaxCutDb - next.unmaskMaxCutDb) > 0.1f
                           || state.unmaskSelfSc != next.unmaskSelfSc
                           || state.unmaskDelta != next.unmaskDelta
                           || state.unmaskScActive != next.unmaskScActive
                           || std::abs (state.voicesDoublerMix01 - next.voicesDoublerMix01) > 0.004f
                           || state.voicesDoubler4 != next.voicesDoubler4
                           || std::abs (state.voicesHarmMix01 - next.voicesHarmMix01) > 0.004f
                           || state.voicesHarmMode != next.voicesHarmMode
                           || state.voicesHarmInterval != next.voicesHarmInterval
                           || std::abs (state.voicesDimAmt01 - next.voicesDimAmt01) > 0.004f
                           || std::abs (state.spaceDuck01 - next.spaceDuck01) > 0.004f
                           || std::abs (state.spaceDuckGain - next.spaceDuckGain) > 0.01f
                           || std::abs (state.spectralBlur01 - next.spectralBlur01) > 0.004f
                           || std::abs (state.spectralTilt - next.spectralTilt) > 0.005f
                           || std::abs (state.spectralLowCutHz - next.spectralLowCutHz) > 1.0f
                           || std::abs (state.spectralHighCutHz - next.spectralHighCutHz) > 10.0f
                           || std::abs (state.spectralWidth01 - next.spectralWidth01) > 0.005f
                           || state.spectralFreeze != next.spectralFreeze
                           || std::abs (state.autoEqAmount01 - next.autoEqAmount01) > 0.004f
                           || state.autoEqTarget != next.autoEqTarget
                           || std::abs (state.autoEqMaxRangeDb - next.autoEqMaxRangeDb) > 0.05f
                           || std::abs (state.autoEqTiltDb - next.autoEqTiltDb) > 0.05f
                           || state.autoEqLearning != next.autoEqLearning
                           || state.autoEqHasCustomRef != next.autoEqHasCustomRef
                           || state.autoEqRefName != next.autoEqRefName
                           || [&] {
                                  for (std::size_t i = 0; i < 32; ++i)
                                      if (std::abs (state.autoEqInputDb[i] - next.autoEqInputDb[i]) > 0.4f
                                          || std::abs (state.autoEqTargetDb[i] - next.autoEqTargetDb[i]) > 0.25f
                                          || std::abs (state.autoEqEqDb[i] - next.autoEqEqDb[i]) > 0.15f)
                                          return true;
                                  return false;
                              }()
                           || [&] {
                                  for (std::size_t i = 0; i < 24; ++i)
                                      if (std::abs (state.spectralCloudDb[i] - next.spectralCloudDb[i]) > 0.4f)
                                          return true;
                                  return false;
                              }()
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
                if (std::abs (state.spectrumDb[i] - next.spectrumDb[i]) > 0.35f
                    || std::abs (state.antiResReductionDb[i] - next.antiResReductionDb[i]) > 0.08f)
                    changed = true;
            for (std::size_t i = 0; ! changed && i < 6; ++i)
                if (std::abs (state.compBandGrDb[i] - next.compBandGrDb[i]) > 0.08f)
                    changed = true;
            for (std::size_t i = 0; ! changed && i < 8; ++i)
                if (std::abs (state.unmaskBandCutsDb[i] - next.unmaskBandCutsDb[i]) > 0.08f)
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

            // Unified transparent studio glass canvas:
            //   * 3D hardware stages rest seamlessly on the translucent panel (no opaque box / hard border!)
            //   * Live graph/meter stages sit over a subtle translucent smoked/frosted glass wash.
            const auto frame = bounds.reduced (0.5f);
            const bool is3DHardwareStage = (state.kind == mibox::ModuleKind::vinyl
                                            || state.kind == mibox::ModuleKind::satValve
                                            || state.kind == mibox::ModuleKind::satPentode
                                            || state.kind == mibox::ModuleKind::satTriode
                                            || state.kind == mibox::ModuleKind::preamp
                                            || state.kind == mibox::ModuleKind::diBox
                                            || state.kind == mibox::ModuleKind::satTransformer
                                            || state.kind == mibox::ModuleKind::satTransistor
                                            || state.kind == mibox::ModuleKind::ampCab);

            if (! is3DHardwareStage)
            {
                juce::ColourGradient stageBg (
                    state.darkTheme ? state.bg.darker (0.28f).withAlpha (0.34f)
                                    : state.bg.darker (0.04f).withAlpha (0.26f),
                    frame.getCentreX(), frame.getY(),
                    state.darkTheme ? state.bg.darker (0.48f).withAlpha (0.46f)
                                    : state.bg.darker (0.10f).withAlpha (0.36f),
                    frame.getCentreX(), frame.getBottom(), false);
                g.setGradientFill (stageBg);
                g.fillRoundedRectangle (frame, 8.0f);
            }

            // Soft radial accent studio glow behind the stage centerpiece
            juce::ColourGradient ambient (
                state.accent.withAlpha (is3DHardwareStage
                                            ? (state.darkTheme ? 0.055f : 0.030f)
                                            : (state.darkTheme ? 0.085f : 0.055f)),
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
                case mibox::ModuleKind::fxSpectral:
                    paintSpectralBlurStage (g, plot);
                    break;
                case mibox::ModuleKind::fxFormant:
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
                    if (state.subView == 1)
                        paintDeHumStage (g, plot);
                    else if (state.subView == 2)
                        paintDenoiseStage (g, plot);
                    else
                        paintDynamicsStage (g, plot);
                    break;
                case mibox::ModuleKind::limiter:
                    paintLimiterStage (g, plot);
                    break;
                case mibox::ModuleKind::clipper:
                    paintClipperStage (g, plot);
                    break;
                case mibox::ModuleKind::subfund:
                    paintSubfundStage (g, plot);
                    break;
                case mibox::ModuleKind::antiResonant:
                    paintAntiResonantStage (g, plot);
                    break;
                case mibox::ModuleKind::gate:
                    paintGateStage (g, plot);
                    break;
                case mibox::ModuleKind::utility:
                    paintUtilityStage (g, plot);
                    break;
                case mibox::ModuleKind::stereoControl:
                    paintStereoControlStage (g, plot);
                    break;
                case mibox::ModuleKind::exciter:
                    paintExciterStage (g, plot);
                    break;
                case mibox::ModuleKind::unmask:
                    paintUnmaskStage (g, plot);
                    break;
                case mibox::ModuleKind::vocalVoices:
                    paintVocalVoicesStage (g, plot);
                    break;
                case mibox::ModuleKind::masterAutoEq:
                    paintMasterAutoEqStage (g, plot);
                    break;
                case mibox::ModuleKind::ampCab:
                    paintAmpCabStage (g, frame);
                    break;
                case mibox::ModuleKind::tape:
                case mibox::ModuleKind::insertEq:
                default:
                    break;
            }

            paintHudCapsules (g, frame);

            if (! is3DHardwareStage)
            {
                g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.08f)
                                             : state.muted.withAlpha (0.24f));
                g.drawRoundedRectangle (frame, 8.0f, 1.0f);
            }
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
            g.setColour (state.darkTheme ? juce::Colour (0x66090c12)
                                         : state.bg.darker (0.05f).withAlpha (0.36f));
            g.fillRoundedRectangle (box, 6.0f);
            g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.09f)
                                         : state.muted.withAlpha (0.24f));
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

        static void drawLiveVuNeedle (juce::Graphics& g,
                                      const juce::Rectangle<float>& dst,
                                      const j37::hw3d::VuNorm& vn,
                                      float norm01)
        {
            if (vn.r <= 0.004f)
                return;
            const float cx = dst.getX() + vn.cx * dst.getWidth();
            const float cy = dst.getY() + vn.cy * dst.getHeight();
            const float rad = vn.r * dst.getHeight();
            const float pivY = cy + rad * 0.72f;
            const float v = juce::jlimit (0.0f, 1.0f, norm01);
            const float ang = juce::jmap (v, 0.0f, 1.0f, -0.66f, 0.66f);
            const float len = rad * 1.18f;
            const float tipX = cx + std::sin (ang) * len;
            const float tipY = pivY - std::cos (ang) * len;
            const float sw = juce::jmax (0.9f, rad * 0.068f);
            g.setColour (juce::Colours::black.withAlpha (0.28f));
            g.drawLine (cx + 0.8f, pivY + 0.8f, tipX + 0.8f, tipY + 0.8f, sw);
            g.setColour (v > 0.86f ? juce::Colour (0xffd92d20) : juce::Colour (0xff15171c));
            g.drawLine (cx, pivY, tipX, tipY, sw);
        }

        static void drawJewelGlow (juce::Graphics& g,
                                   const juce::Rectangle<float>& dst,
                                   const j37::hw3d::Pt2& pt,
                                   juce::Colour col,
                                   float intensity01,
                                   float radiusNorm = 0.018f)
        {
            const float a = juce::jlimit (0.0f, 1.0f, intensity01);
            if (a < 0.02f || (pt.x <= 0.001f && pt.y <= 0.001f))
                return;
            const float px = dst.getX() + pt.x * dst.getWidth();
            const float py = dst.getY() + pt.y * dst.getHeight();
            const float r = juce::jmax (3.5f, dst.getWidth() * radiusNorm);
            juce::ColourGradient grad (col.withAlpha (a * 0.82f), px, py,
                                       juce::Colours::transparentBlack, px + r, py, true);
            g.setGradientFill (grad);
            g.fillEllipse (px - r, py - r, r * 2.0f, r * 2.0f);
            g.setColour (col.brighter (0.45f).withAlpha (a * 0.90f));
            g.fillEllipse (px - r * 0.24f, py - r * 0.24f, r * 0.48f, r * 0.48f);
        }

        void paintSaturationStage (juce::Graphics& g, juce::Rectangle<float> frame,
                                   juce::Rectangle<float>) const
        {
            namespace hw = j37::hw3d;
            const bool tubeKind = state.kind == mibox::ModuleKind::satValve
                                  || state.kind == mibox::ModuleKind::satPentode
                                  || state.kind == mibox::ModuleKind::satTriode;
            const char* extraSlot = nullptr;
            if (state.kind == mibox::ModuleKind::preamp)
                extraSlot = "preamp_3d_themes_png";
            else if (state.kind == mibox::ModuleKind::diBox)
                extraSlot = "dibox_3d_themes_png";
            else if (state.kind == mibox::ModuleKind::satTransformer)
                extraSlot = "xfmr_3d_themes_png";
            else if (state.kind == mibox::ModuleKind::satTransistor)
                extraSlot = "transistor_3d_themes_png";

            const auto chassisAtlas = tubeKind ? j37panel::assets::cachedImage ("valves_3d_chassis_png") : juce::Image {};
            const auto valvesAtlas = tubeKind ? j37panel::assets::cachedImage ("valves_3d_models_png") : juce::Image {};
            const auto glowAtlas = tubeKind ? j37panel::assets::cachedImage ("valves_3d_glow_png") : juce::Image {};
            const auto extraAtlas = (extraSlot != nullptr) ? j37panel::assets::cachedImage (extraSlot) : juce::Image {};

            const bool hasTubeArt = tubeKind && chassisAtlas.isValid() && valvesAtlas.isValid();
            const bool hasExtraArt = (extraSlot != nullptr) && extraAtlas.isValid();
            const bool hasArt = hasTubeArt || hasExtraArt;

            const auto stageRow = frame.withTrimmedBottom (14.0f).reduced (4.0f, 0.0f);
            const float curveW = hasArt ? juce::jlimit (100.0f, 152.0f, stageRow.getWidth() * 0.22f)
                                        : juce::jlimit (120.0f, 230.0f, stageRow.getWidth() * 0.5f);
            const float curveH = juce::jlimit (64.0f, 118.0f, stageRow.getHeight() - 10.0f);
            const float tileAspect = hasTubeArt
                                         ? (static_cast<float> (hw::kValveTileW) / static_cast<float> (hw::kValveTileH))
                                         : (static_cast<float> (hw::kExtraHwTileW) / static_cast<float> (hw::kExtraHwTileH));
            const float maxArtW = stageRow.getWidth() - curveW - 14.0f;
            float artH = stageRow.getHeight();
            float artW = hasArt ? (artH * tileAspect) : 0.0f;
            if (hasArt && artW > maxArtW)
            {
                artW = maxArtW;
                artH = artW / tileAspect;
            }
            const float pairW = (hasArt ? (artW + 14.0f) : 0.0f) + curveW;
            const float startX = stageRow.getCentreX() - pairW * 0.5f;
            const float level01 = juce::jlimit (0.0f, 1.0f, (state.outputDb + 42.0f) / 42.0f);

            if (hasExtraArt)
            {
                const auto artDst = juce::Rectangle<float> (
                    startX, stageRow.getCentreY() - artH * 0.5f, artW, artH);
                const int dstX = juce::roundToInt (artDst.getX());
                const int dstY = juce::roundToInt (artDst.getY());
                const int dstW = juce::roundToInt (artDst.getWidth());
                const int dstH = juce::roundToInt (artDst.getHeight());
                const int themeIdx = juce::jlimit (0, 5, static_cast<int> (state.themeChoice));
                const int tCol = themeIdx % 3;
                const int tRow = themeIdx / 3;
                g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                g.drawImage (extraAtlas, dstX, dstY, dstW, dstH,
                             tCol * hw::kExtraHwTileW, tRow * hw::kExtraHwTileH,
                             hw::kExtraHwTileW, hw::kExtraHwTileH, false);

                if (state.kind == mibox::ModuleKind::satTransformer)
                {
                    const auto mdlAtlas = j37panel::assets::cachedImage ("xfmr_3d_models_png");
                    if (mdlAtlas.isValid() && state.hwModelIndex >= 0 && state.hwModelIndex < 5)
                        g.drawImage (mdlAtlas, dstX, dstY, dstW, dstH,
                                     state.hwModelIndex * hw::kExtraHwTileW, 0,
                                     hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                    const float vuBase = juce::jlimit (0.0f, 1.0f, level01 * 0.72f + state.drive * 0.28f);
                    drawLiveVuNeedle (g, artDst, hw::kXfmrVus[0], vuBase * (0.94f + 0.04f * std::sin (animPhaseSec * 2.3f)));
                    drawLiveVuNeedle (g, artDst, hw::kXfmrVus[1], vuBase * (0.98f - 0.04f * std::sin (animPhaseSec * 2.3f)));
                }
                else if (state.kind == mibox::ModuleKind::satTransistor)
                {
                    const auto mdlAtlas = j37panel::assets::cachedImage ("transistor_3d_models_png");
                    if (mdlAtlas.isValid() && state.hwModelIndex >= 0 && state.hwModelIndex < 4)
                        g.drawImage (mdlAtlas, dstX, dstY, dstW, dstH,
                                     state.hwModelIndex * hw::kExtraHwTileW, 0,
                                     hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                    const float heat = (state.hwModelIndex < 4)
                                           ? juce::jlimit (0.18f, 1.0f, 0.25f + state.drive * 0.45f + level01 * 0.30f)
                                           : 0.04f;
                    drawJewelGlow (g, artDst, hw::kTransistorJewel, juce::Colour (0xffff3b1f), heat, 0.022f);
                }
                else if (state.kind == mibox::ModuleKind::preamp)
                {
                    const auto ctrlAtlas = j37panel::assets::cachedImage ("preamp_3d_controls_png");
                    if (ctrlAtlas.isValid())
                    {
                        const int kFrame = juce::jlimit (0, 5, juce::roundToInt (state.drive * 5.0f));
                        const auto& kr = hw::kPreampKnobRect;
                        g.drawImage (ctrlAtlas,
                                     juce::roundToInt (artDst.getX() + kr.u0 * artDst.getWidth()),
                                     juce::roundToInt (artDst.getY() + kr.v0 * artDst.getHeight()),
                                     juce::roundToInt ((kr.u1 - kr.u0) * artDst.getWidth()),
                                     juce::roundToInt ((kr.v1 - kr.v0) * artDst.getHeight()),
                                     kFrame * hw::kPreampKnobSize, 0,
                                     hw::kPreampKnobSize, hw::kPreampKnobSize, false);
                    }
                    const float vuPre = juce::jlimit (0.0f, 1.0f, level01 * 0.62f + state.drive * 0.42f);
                    drawLiveVuNeedle (g, artDst, hw::kPreampVu, vuPre);
                    drawJewelGlow (g, artDst, hw::kPreampLeds[0], juce::Colour (0xffef4444), 0.35f + state.drive * 0.60f, 0.014f);
                    drawJewelGlow (g, artDst, hw::kPreampLeds[1], juce::Colour (0xfff59e0b), 0.12f + state.preampDistortion * 0.85f, 0.014f);
                    drawJewelGlow (g, artDst, hw::kPreampLeds[2], juce::Colour (0xffef4444), vuPre > 0.78f ? 0.92f : 0.08f, 0.014f);
                }
                else if (state.kind == mibox::ModuleKind::diBox)
                {
                    const auto stAtlas = j37panel::assets::cachedImage ("dibox_3d_states_png");
                    if (stAtlas.isValid())
                    {
                        if (state.drive > 0.01f)
                            g.drawImage (stAtlas, dstX, dstY, dstW, dstH,
                                         0 * hw::kExtraHwTileW, 0, hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                        if (state.diLoad > 0.05f)
                            g.drawImage (stAtlas, dstX, dstY, dstW, dstH,
                                         1 * hw::kExtraHwTileW, 0, hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                        const int padTile = (state.diPad > 0) ? 3 : 2;
                        g.drawImage (stAtlas, dstX, dstY, dstW, dstH,
                                     padTile * hw::kExtraHwTileW, 0, hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                        const int xfmrTile = (state.diXfmr > 0.05f) ? 5 : 4;
                        g.drawImage (stAtlas, dstX, dstY, dstW, dstH,
                                     xfmrTile * hw::kExtraHwTileW, 0, hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                    }
                    drawJewelGlow (g, artDst, hw::kDiBoxLeds[0], juce::Colour (0xff22c55e), state.drive > 0.01f ? 0.85f : 0.10f, 0.016f);
                    drawJewelGlow (g, artDst, hw::kDiBoxLeds[1], juce::Colour (0xfff59e0b),
                                   (state.diPad > 0 || state.diXfmr > 0.05f) ? 0.85f : 0.08f, 0.016f);
                }
            }
            else if (hasTubeArt)
            {
                const auto artDst = juce::Rectangle<float> (
                    startX, stageRow.getCentreY() - artH * 0.5f, artW, artH);
                const int themeIdx = juce::jlimit (0, 5, static_cast<int> (state.themeChoice));
                const int tCol = themeIdx % 3;
                const int tRow = themeIdx / 3;

                // Direct 1:1 mapping of ALL 14 unique MiBoX tube models onto the 7x2 Cycles atlas
                int atlasIdx = 0;
                if (state.kind == mibox::ModuleKind::satValve)
                    atlasIdx = juce::jlimit (0, 5, state.tubeModelIndex); // 0..5: 12AX7, ECC82, EL34, 6L6, 300B, KT88
                else if (state.kind == mibox::ModuleKind::satPentode)
                    atlasIdx = 6 + juce::jlimit (0, 3, state.tubeModelIndex); // 6..9: EF86, 6SJ7, 12BY7, 6AU6
                else if (state.kind == mibox::ModuleKind::satTriode)
                    atlasIdx = 10 + juce::jlimit (0, 3, state.tubeModelIndex); // 10..13: 12AT7, 12AU7, 6SN7, 2A3

                const int dstX = juce::roundToInt (artDst.getX());
                const int dstY = juce::roundToInt (artDst.getY());
                const int dstW = juce::roundToInt (artDst.getWidth());
                const int dstH = juce::roundToInt (artDst.getHeight());

                g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

                // Layer 1: Pure Cycles 3/4 boutique 5-socket porcelain amp chassis deck
                g.drawImage (chassisAtlas, dstX, dstY, dstW, dstH,
                             tCol * hw::kValveTileW, tRow * hw::kValveTileH,
                             hw::kValveTileW, hw::kValveTileH, false);

                {
                    const int col = atlasIdx % hw::kValveCols;
                    const int row = atlasIdx / hw::kValveCols;

                    // Layer 2: Unique 5-tube 3/4-perspective Cycles render
                    g.drawImage (valvesAtlas, dstX, dstY, dstW, dstH,
                                 col * hw::kValveTileW, row * hw::kValveTileH,
                                 hw::kValveTileW, hw::kValveTileH, false);

                    // Layer 3: Volumetric glass-envelope glow + dual Cycles emissive filament pass driven by DRIVE
                    const float d = juce::jlimit (0.0f, 1.0f, state.drive);
                    const float hot = std::pow (d, 0.85f);
                    const float biasHot = juce::jlimit (-0.15f, 0.20f, state.bias * 0.20f);
                    const float breath = 0.025f * std::sin (animPhaseSec * 2.1f);
                    const float themeScale = state.darkTheme ? 1.0f : 0.82f;

                    const bool isNarrowCluster = (atlasIdx == 6 || atlasIdx == 7);
                    const float bankCy = isNarrowCluster
                                             ? ((atlasIdx == 6) ? 0.435f : 0.495f)
                                             : ((atlasIdx == 2 || atlasIdx == 3 || atlasIdx == 4 || atlasIdx == 5 || atlasIdx == 13)
                                                    ? 0.415f
                                                    : ((atlasIdx == 1 || atlasIdx == 8 || atlasIdx == 12) ? 0.455f : 0.485f));
                    const float bankCx = isNarrowCluster ? 0.460f : 0.466f;

                    // 3a. Soft atmospheric warm orange-amber halo around the tube bank + gentle deck spill
                    const float haloAlpha = juce::jlimit (0.0f, 0.56f,
                                                          0.02f + hot * 0.52f + level01 * 0.08f) * themeScale;
                    if (haloAlpha > 0.008f)
                    {
                        const float hcx = artDst.getX() + bankCx * artDst.getWidth();
                        const float hcy = artDst.getY() + (bankCy + 0.035f) * artDst.getHeight();
                        const float hrx = artDst.getWidth() * (isNarrowCluster ? 0.16f : 0.24f) * (0.86f + 0.26f * hot);
                        const float hry = artDst.getHeight() * 0.24f * (0.86f + 0.26f * hot);
                        juce::ColourGradient haloGrad (juce::Colour (0xffff6a00).withAlpha (haloAlpha),
                                                       hcx, hcy,
                                                       juce::Colour (0xffff3b00).withAlpha (0.0f),
                                                       hcx + hrx, hcy, true);
                        haloGrad.addColour (0.48, juce::Colour (0xffff3b00).withAlpha (haloAlpha * 0.42f));
                        g.setGradientFill (haloGrad);
                        g.fillEllipse (hcx - hrx, hcy - hry, hrx * 2.0f, hry * 2.0f);

                        // Gentle warm reflection pool on the top chassis deck beneath the tubes
                        const float poolY = artDst.getY() + 0.575f * artDst.getHeight();
                        const float poolRx = hrx * 0.92f;
                        const float poolRy = artDst.getHeight() * 0.075f;
                        juce::ColourGradient poolGrad (juce::Colour (0xffff7b1a).withAlpha (haloAlpha * 0.34f),
                                                       hcx, poolY,
                                                       juce::Colour (0xffff3b00).withAlpha (0.0f),
                                                       hcx + poolRx, poolY, true);
                        g.setGradientFill (poolGrad);
                        g.fillEllipse (hcx - poolRx, poolY - poolRy, poolRx * 2.0f, poolRy * 2.0f);
                    }

                    // 3b. Focused per-tube incandescent orange-gold inner glow gradients
                    const float tubeGlowAlpha = juce::jlimit (0.0f, 0.68f,
                                                              0.04f + hot * 0.62f + biasHot * 0.35f) * themeScale;
                    if (tubeGlowAlpha > 0.01f)
                    {
                        static constexpr float wideTubeXs[5]   { 0.315f, 0.400f, 0.470f, 0.545f, 0.618f };
                        static constexpr float narrowTubeXs[3] { 0.402f, 0.462f, 0.518f };
                        const float* xs = isNarrowCluster ? narrowTubeXs : wideTubeXs;
                        const int count = isNarrowCluster ? 3 : 5;
                        const float tr = artDst.getHeight() * (0.068f + 0.036f * hot);
                        for (int ti = 0; ti < count; ++ti)
                        {
                            const float tx = artDst.getX() + xs[ti] * artDst.getWidth();
                            const float ty = artDst.getY() + bankCy * artDst.getHeight();
                            juce::ColourGradient tg (juce::Colour (0xffffcc55).withAlpha (tubeGlowAlpha),
                                                     tx, ty,
                                                     juce::Colour (0xffff7810).withAlpha (0.0f),
                                                     tx + tr, ty, true);
                            tg.addColour (0.45, juce::Colour (0xffff7810).withAlpha (tubeGlowAlpha * 0.55f));
                            g.setGradientFill (tg);
                            g.fillEllipse (tx - tr, ty - tr, tr * 2.0f, tr * 2.0f);
                        }
                    }

                    // 3c. Boosted Cycles emissive filament pass (+ soft overdrive bloom pass)
                    if (glowAtlas.isValid())
                    {
                        const float glowAlpha = juce::jlimit (0.12f, 1.0f,
                                                              0.14f + hot * 0.86f + level01 * 0.12f + biasHot + breath)
                                                * themeScale;
                        g.setOpacity (glowAlpha);
                        g.drawImage (glowAtlas, dstX, dstY, dstW, dstH,
                                     col * hw::kValveGlowW, row * hw::kValveGlowH,
                                     hw::kValveGlowW, hw::kValveGlowH, false);
                        if (hot > 0.18f)
                        {
                            const float bloomAlpha = juce::jlimit (0.0f, 0.90f, (hot - 0.18f) * 1.10f) * themeScale;
                            g.setOpacity (bloomAlpha);
                            g.drawImage (glowAtlas, dstX - 2, dstY - 2, dstW + 4, dstH + 4,
                                         col * hw::kValveGlowW, row * hw::kValveGlowH,
                                         hw::kValveGlowW, hw::kValveGlowH, false);
                        }
                        g.setOpacity (1.0f);
                    }

                    drawJewelGlow (g, artDst, hw::kValvePilot, juce::Colour (0xfff59e0b),
                                   0.25f + hot * 0.65f, 0.015f);
                }

                const float vuLvl = juce::jlimit (0.0f, 1.0f, level01 * 0.70f + state.drive * 0.30f);
                drawLiveVuNeedle (g, artDst, hw::kValveVus[0], vuLvl * (0.95f + 0.04f * std::sin (animPhaseSec * 2.0f)));
                drawLiveVuNeedle (g, artDst, hw::kValveVus[1], vuLvl * (0.99f - 0.04f * std::sin (animPhaseSec * 2.0f)));
            }

            const auto curveBox = juce::Rectangle<float> (
                startX + (hasArt ? (artW + 14.0f) : 0.0f),
                stageRow.getCentreY() - curveH * 0.5f,
                curveW, curveH);
            drawTransferCurveBox (g, curveBox, state.drive, state.bias);
        }

        void paintAmpCabStage (juce::Graphics& g, juce::Rectangle<float> frame) const
        {
            namespace hw = j37::hw3d;
            const int rigIdx = (state.ampCabinet < 0.05f) ? 0 : (state.ampCabinet < 0.55f ? 1 : 2);
            const char* slotName = (rigIdx == 0) ? "ampcab_3d_head_png"
                                   : ((rigIdx == 1) ? "ampcab_3d_combo_png" : "ampcab_3d_themes_png");
            auto atlas = j37panel::assets::cachedImage (slotName);
            if (! atlas.isValid())
                atlas = j37panel::assets::cachedImage ("ampcab_3d_themes_png");
            if (! atlas.isValid())
                return;

            const int themeIdx = juce::jlimit (0, 5, static_cast<int> (state.themeChoice));
            const int tCol = themeIdx % 3;
            const int tRow = themeIdx / 3;
            const auto artBox = frame.withTrimmedBottom (8.0f).reduced (2.0f, 0.0f);
            const float tileAspect = static_cast<float> (hw::kExtraHwTileW) / static_cast<float> (hw::kExtraHwTileH);
            float dh = artBox.getHeight();
            float dw = dh * tileAspect;
            if (dw > artBox.getWidth())
            {
                dw = artBox.getWidth();
                dh = dw / tileAspect;
            }
            const auto dst = juce::Rectangle<float> (artBox.getCentreX() - dw * 0.5f,
                                                     artBox.getCentreY() - dh * 0.5f, dw, dh);
            const int dstX = juce::roundToInt (dst.getX());
            const int dstY = juce::roundToInt (dst.getY());
            const int dstW = juce::roundToInt (dst.getWidth());
            const int dstH = juce::roundToInt (dst.getHeight());
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (atlas, dstX, dstY, dstW, dstH,
                         tCol * hw::kExtraHwTileW, tRow * hw::kExtraHwTileH,
                         hw::kExtraHwTileW, hw::kExtraHwTileH, false);

            const auto glowAtlas = j37panel::assets::cachedImage ("ampcab_3d_glow_png");
            const float hot = std::pow (juce::jlimit (0.0f, 1.0f, state.ampDrive), 0.85f);
            const float themeScale = state.darkTheme ? 1.0f : 0.82f;
            const float level01 = juce::jlimit (0.0f, 1.0f, (state.outputDb + 42.0f) / 42.0f);

            static constexpr std::array<hw::Pt2, 3> kAmpGlowCenters {{
                { 0.434f, 0.453f }, { 0.453f, 0.299f }, { 0.453f, 0.224f }
            }};
            const float ampHaloAlpha = juce::jlimit (0.0f, 0.55f, 0.02f + hot * 0.50f + level01 * 0.08f) * themeScale;
            if (ampHaloAlpha > 0.008f)
            {
                const auto gc = kAmpGlowCenters[static_cast<std::size_t> (rigIdx)];
                const float gcx = dst.getX() + gc.x * dst.getWidth();
                const float gcy = dst.getY() + gc.y * dst.getHeight();
                const float grx = dst.getWidth() * (rigIdx == 0 ? 0.18f : 0.14f) * (0.88f + 0.24f * hot);
                const float gry = dst.getHeight() * (rigIdx == 0 ? 0.14f : 0.11f) * (0.88f + 0.24f * hot);
                juce::ColourGradient ag (juce::Colour (0xffff7a18).withAlpha (ampHaloAlpha),
                                         gcx, gcy,
                                         juce::Colour (0xffff3b00).withAlpha (0.0f),
                                         gcx + grx, gcy, true);
                ag.addColour (0.48, juce::Colour (0xffff3b00).withAlpha (ampHaloAlpha * 0.42f));
                g.setGradientFill (ag);
                g.fillEllipse (gcx - grx, gcy - gry, grx * 2.0f, gry * 2.0f);
            }

            if (glowAtlas.isValid())
            {
                const float breath = 0.03f * std::sin (animPhaseSec * 2.2f);
                const float glowAlpha = juce::jlimit (0.12f, 1.0f,
                                                      0.14f + hot * 0.86f + (state.ampBias - 0.5f) * 0.25f + level01 * 0.15f + breath)
                                        * themeScale;
                g.setOpacity (glowAlpha);
                g.drawImage (glowAtlas, dstX, dstY, dstW, dstH,
                             rigIdx * hw::kExtraHwGlowW, 0,
                             hw::kExtraHwGlowW, hw::kExtraHwGlowH, false);
                if (hot > 0.20f)
                {
                    const float bloomAlpha = juce::jlimit (0.0f, 0.88f, (hot - 0.20f) * 1.10f) * themeScale;
                    g.setOpacity (bloomAlpha);
                    g.drawImage (glowAtlas, dstX - 2, dstY - 2, dstW + 4, dstH + 4,
                                 rigIdx * hw::kExtraHwGlowW, 0,
                                 hw::kExtraHwGlowW, hw::kExtraHwGlowH, false);
                }
                g.setOpacity (1.0f);
            }
            drawJewelGlow (g, dst, hw::kAmpCabJewels[static_cast<std::size_t> (rigIdx)],
                           juce::Colour (0xffef4444), 0.28f + hot * 0.60f, 0.016f);
        }

        void paintVinylStage (juce::Graphics& g, juce::Rectangle<float> frame,
                              juce::Rectangle<float> plot) const
        {
            namespace hw = j37::hw3d;
            const auto themesAtlas = j37panel::assets::cachedImage ("vinyl_3d_themes_png");
            const auto discsAtlas = j37panel::assets::cachedImage ("vinyl_3d_discs_png");
            const auto partsAtlas = j37panel::assets::cachedImage ("vinyl_3d_parts_png");

            if (themesAtlas.isValid() && discsAtlas.isValid() && partsAtlas.isValid())
            {
                const int themeIdx = juce::jlimit (0, 5, static_cast<int> (state.themeChoice));
                const int tCol = themeIdx % 3;
                const int tRow = themeIdx / 3;

                const auto artBox = frame.withTrimmedBottom (14.0f).reduced (2.0f, 0.0f);
                const float tileAspect = static_cast<float> (hw::kVinylTileW) / static_cast<float> (hw::kVinylTileH);
                const float maxW = artBox.getWidth();
                const float maxH = artBox.getHeight();
                float dw = maxW;
                float dh = dw / tileAspect;
                if (dh > maxH)
                {
                    dh = maxH;
                    dw = dh * tileAspect;
                }
                const auto dst = juce::Rectangle<float> (artBox.getCentreX() - dw * 0.5f,
                                                         artBox.getCentreY() - dh * 0.5f,
                                                         dw, dh);
                const int dstX = juce::roundToInt (dst.getX());
                const int dstY = juce::roundToInt (dst.getY());
                const int dstW = juce::roundToInt (dst.getWidth());
                const int dstH = juce::roundToInt (dst.getHeight());

                g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

                // Layer 1: Pure Cycles 3/4 turntable plinth + 3D strobe dots + pitch fader + bare slipmat
                g.drawImage (themesAtlas, dstX, dstY, dstW, dstH,
                             tCol * hw::kVinylTileW, tRow * hw::kVinylTileH,
                             hw::kVinylTileW, hw::kVinylTileH, false);

                // Layer 2: Real 3D Cycles holdout pressing (LP/45+spider/78/Worn/Dubplate/HalfSpeed)
                const int vType = juce::jlimit (0, hw::kVinylDiscCount - 1, state.vinylType);
                {
                    const auto discDst = juce::Rectangle<float> (
                        dst.getX() + hw::kVinylDiscRect.u0 * dw,
                        dst.getY() + hw::kVinylDiscRect.v0 * dh,
                        (hw::kVinylDiscRect.u1 - hw::kVinylDiscRect.u0) * dw,
                        (hw::kVinylDiscRect.v1 - hw::kVinylDiscRect.v0) * dh);
                    const float warpShiftY = std::sin (vinylAngleRad) * state.vinylWarp * dh * 0.008f;
                    g.drawImage (discsAtlas,
                                 juce::roundToInt (discDst.getX()),
                                 juce::roundToInt (discDst.getY() + warpShiftY),
                                 juce::roundToInt (discDst.getWidth()),
                                 juce::roundToInt (discDst.getHeight()),
                                 vType * hw::kVinylDiscW, 0,
                                 hw::kVinylDiscW, hw::kVinylDiscH, false);
                }

                // Layer 3: Cartridge-reactive Cycles holdout tonearm (MM / MC / DJ Concorde)
                const auto cartsAtlas = j37panel::assets::cachedImage ("vinyl_3d_cartridges_png");
                const auto armDst = juce::Rectangle<float> (
                    dst.getX() + hw::kVinylArmRect.u0 * dw,
                    dst.getY() + hw::kVinylArmRect.v0 * dh,
                    (hw::kVinylArmRect.u1 - hw::kVinylArmRect.u0) * dw,
                    (hw::kVinylArmRect.v1 - hw::kVinylArmRect.v0) * dh);
                if (cartsAtlas.isValid())
                {
                    const int cIdx = juce::jlimit (0, 2, state.vinylCartridge);
                    g.drawImage (cartsAtlas,
                                 juce::roundToInt (armDst.getX()), juce::roundToInt (armDst.getY()),
                                 juce::roundToInt (armDst.getWidth()), juce::roundToInt (armDst.getHeight()),
                                 cIdx * hw::kVinylArmW, 0,
                                 hw::kVinylArmW, hw::kVinylArmH, false);
                }
                else
                {
                    g.drawImage (partsAtlas,
                                 juce::roundToInt (armDst.getX()), juce::roundToInt (armDst.getY()),
                                 juce::roundToInt (armDst.getWidth()), juce::roundToInt (armDst.getHeight()),
                                 tCol * hw::kVinylArmW, tRow * hw::kVinylArmH,
                                 hw::kVinylArmW, hw::kVinylArmH, false);
                }

                // Subtle rotating sheen & groove wear cues locked to vinylAngleRad
                {
                    const float pcx = dst.getX() + hw::kVinylPlatterCenter.x * dw;
                    const float pcy = dst.getY() + hw::kVinylPlatterCenter.y * dh;
                    const float prx = (hw::kVinylDiscRect.u1 - hw::kVinylDiscRect.u0) * dw * 0.42f;
                    const float pry = (hw::kVinylDiscRect.v1 - hw::kVinylDiscRect.v0) * dh * 0.34f;
                    const float sx = pcx + std::cos (vinylAngleRad) * prx * 0.55f;
                    const float sy = pcy + std::sin (vinylAngleRad) * pry * 0.55f;
                    const float faultAmt = juce::jlimit (0.0f, 1.0f, state.vinylDust * 0.5f + state.vinylScratch * 0.7f + state.vinylClicks * 0.5f);
                    if (faultAmt > 0.04f)
                    {
                        g.setColour (juce::Colours::white.withAlpha (0.20f * faultAmt));
                        g.fillEllipse (sx - 1.5f, sy - 1.5f, 3.0f, 3.0f);
                    }
                    if (state.vinylGeneration == 1) // Direct-metal master crisp specular glint
                    {
                        g.setColour (juce::Colours::white.withAlpha (0.14f));
                        g.drawEllipse (pcx - prx * 0.85f, pcy - pry * 0.85f, prx * 1.70f, pry * 1.70f, 0.9f);
                    }
                }

                // Tiny restrained optical lens glow strictly on the active speed button (33/45/78)
                const int activeSpeed = juce::jlimit (0, 2, state.vinylSpeed);
                {
                    const auto lp = hw::kVinylSpeedLeds[static_cast<std::size_t> (activeSpeed)];
                    const float lx = dst.getX() + lp.x * dw;
                    const float ly = dst.getY() + lp.y * dh;
                    const juce::Colour ledCol = (activeSpeed == 2) ? juce::Colour (0xffff3b30)
                                                : (activeSpeed == 1 ? juce::Colour (0xff38bdf8)
                                                                    : juce::Colour (0xffff9f0a));
                    const float bw = juce::jmax (4.0f, dw * 0.011f);
                    const float bh = juce::jmax (1.6f, dh * 0.0055f);
                    g.setColour (ledCol.withAlpha (0.48f));
                    g.fillRoundedRectangle (lx - bw * 0.7f, ly - bh * 1.2f, bw * 1.4f, bh * 2.4f, bh);
                    g.setColour (ledCol.brighter (0.18f));
                    g.fillRoundedRectangle (lx - bw * 0.45f, ly - bh * 0.5f, bw * 0.9f, bh, bh * 0.5f);
                }

                // Subtle warm strobe tower lamp pulse when Direct-Drive turntable is selected
                if (state.vinylTurntable == 1)
                {
                    const float sx = dst.getX() + hw::kVinylStrobePt.x * dw;
                    const float sy = dst.getY() + hw::kVinylStrobePt.y * dh;
                    const float r = juce::jmax (3.5f, dw * 0.011f);
                    juce::ColourGradient sg (juce::Colour (0xffff8a18).withAlpha (0.45f),
                                             sx, sy, juce::Colours::transparentBlack,
                                             sx + r, sy, true);
                    g.setGradientFill (sg);
                    g.fillEllipse (sx - r, sy - r, r * 2.0f, r * 2.0f);
                }
                return;
            }

            // Clean geometric fallback disc
            const float r = juce::jmin (plot.getWidth(), plot.getHeight()) * 0.42f;
            g.setColour (state.accent.withAlpha (0.45f));
            g.drawEllipse (plot.getCentreX() - r, plot.getCentreY() - r, r * 2.0f, r * 2.0f, 1.5f);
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
                const int mIdx = juce::jlimit (0, 7, state.compMode);
                const float effKnee = (mIdx == 2) ? (state.compKneeDb + 4.0f)
                                    : (mIdx == 3) ? (state.compKneeDb + 6.0f)
                                    : (state.compAllButtons ? 0.5f : juce::jmax (0.01f, state.compKneeDb));
                const float halfKnee = effKnee * 0.5f;

                juce::Path comp;
                constexpr int pts = 80;
                for (int i = 0; i <= pts; ++i)
                {
                    const float t = static_cast<float> (i) / static_cast<float> (pts);
                    const float inDb = -60.0f + t * 60.0f;
                    const float drivenDb = inDb + (mIdx == 1 || mIdx == 3 ? state.compInputDb : 0.0f);
                    const float over = drivenDb - thr;
                    float effRatio = ratio;
                    if (mIdx == 3 && over > 0.0f)
                    {
                        const float prog = juce::jlimit (0.0f, 1.0f, over / 18.0f);
                        effRatio = 1.0f + (ratio - 1.0f) * (0.45f + 0.55f * prog);
                    }
                    float redDb = 0.0f;
                    if (over > halfKnee)
                        redDb = -(1.0f - 1.0f / effRatio) * over;
                    else if (over > -halfKnee && halfKnee > 0.01f)
                    {
                        const float prog = over + halfKnee;
                        redDb = -(1.0f - 1.0f / effRatio) * prog * prog / (4.0f * halfKnee);
                    }
                    float outDb = drivenDb + redDb;
                    if (mIdx == 1 && state.compAllButtons && over > 0.0f)
                        outDb -= 1.2f * juce::jlimit (0.0f, 1.0f, over / 12.0f);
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
                const float tn = juce::jlimit (0.0f, 1.0f, (thr + 60.0f) / 60.0f);
                const float kx = curveBox.getX() + tn * curveBox.getWidth();
                const float ky = curveBox.getBottom() - tn * curveBox.getHeight();
                g.setColour (state.text);
                g.fillEllipse (kx - 3.5f, ky - 3.5f, 7.0f, 7.0f);

                // Active Comp Mode badge (hardware analog references)
                static constexpr const char* modeTags[8] {
                    "VCA 160", "FET 1176", "OPTO LA-2A", "TUBE 670",
                    "BUS SSL-G", "CLEAN PRO", "6-BAND MB", "OTT 3-BAND"
                };
                const auto mbPill = juce::Rectangle<float> (curveBox.getX() + 5.0f, curveBox.getY() + 5.0f, 66.0f, 14.0f);
                g.setColour (state.accent.withAlpha (0.22f));
                g.fillRoundedRectangle (mbPill, 3.0f);
                g.setColour (state.accent);
                g.setFont (j37panel::panelFont (8.0f, juce::Font::bold));
                g.drawText (modeTags[mIdx], mbPill.toNearestInt(), juce::Justification::centred, false);

                // Right live GR meter capsule (or multi-band per-band GR bars for MB/OTT!)
                const auto rightArea = juce::Rectangle<float> (
                    curveBox.getRight() + 18.0f, area.getY() + 6.0f,
                    juce::jmin (220.0f, area.getRight() - curveBox.getRight() - 22.0f),
                    area.getHeight() - 12.0f);
                if (mIdx >= 6 && rightArea.getWidth() >= 84.0f)
                {
                    const int nBands = (mIdx == 7) ? 3 : 6;
                    constexpr const char* mbLabels[6] { "80", "250", "1k", "3.5k", "10k", "HI" };
                    constexpr const char* ottLabels[3] { "LOW", "MID", "HIGH" };
                    const float gap = 6.0f;
                    const float bw = (rightArea.getWidth() - gap * static_cast<float> (nBands - 1))
                                     / static_cast<float> (nBands);
                    const float midY = rightArea.getCentreY();
                    g.setColour (state.muted.withAlpha (0.30f));
                    g.drawHorizontalLine (juce::roundToInt (midY), rightArea.getX(), rightArea.getRight());
                    for (int b = 0; b < nBands; ++b)
                    {
                        const float x = rightArea.getX() + static_cast<float> (b) * (bw + gap);
                        const float gDb = juce::jlimit (-18.0f, 15.0f, state.compBandGrDb[static_cast<std::size_t> (b)]);
                        g.setColour (state.darkTheme ? juce::Colour (0x88080b10) : state.bg.darker (0.08f));
                        g.fillRoundedRectangle (x, rightArea.getY(), bw, rightArea.getHeight() - 14.0f, 3.0f);
                        const float halfH = (rightArea.getHeight() - 14.0f) * 0.48f;
                        const float trackMid = rightArea.getY() + (rightArea.getHeight() - 14.0f) * 0.5f;
                        if (gDb < -0.05f)
                        {
                            const float h = juce::jlimit (0.0f, 1.0f, -gDb / 18.0f) * halfH;
                            g.setColour (juce::Colour (0xfff59e0b).withAlpha (0.88f));
                            g.fillRoundedRectangle (x + 2.0f, trackMid, bw - 4.0f, h, 2.0f);
                        }
                        else if (gDb > 0.05f)
                        {
                            const float h = juce::jlimit (0.0f, 1.0f, gDb / 15.0f) * halfH;
                            g.setColour (juce::Colour (0xff34d399).withAlpha (0.88f));
                            g.fillRoundedRectangle (x + 2.0f, trackMid - h, bw - 4.0f, h, 2.0f);
                        }
                        g.setColour (state.muted);
                        g.setFont (j37panel::numericFont (8.0f, juce::Font::bold));
                        g.drawText (mIdx == 7 ? ottLabels[b] : mbLabels[b],
                                    juce::Rectangle<float> (x, rightArea.getBottom() - 13.0f, bw, 13.0f).toNearestInt(),
                                    juce::Justification::centred, false);
                    }
                }
                else
                {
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
            if (k == K::fxVocoder)
            {
                const int bands = 16;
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
                    g.setColour (state.accent.withAlpha (amt > 0.01f ? 0.78f : 0.42f));
                    g.fillRoundedRectangle (area.getX() + static_cast<float> (i) * (bw + gap),
                                            area.getBottom() - h, bw, h, 3.0f);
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
            const auto area = plot.withTrimmedBottom (20.0f).reduced (8.0f, 4.0f);
            if (area.getWidth() < 80.0f || area.getHeight() < 40.0f)
                return;

            const bool live = state.autoTuneDetectedHz > 20.0f && state.detectedPitchClass >= 0;
            const bool showing = live || atHoldSec > 0.0f;
            const juce::String noteTxt = live ? state.detectedNote
                                              : (atHoldSec > 0.0f ? heldAtNote : juce::String ("--"));
            const juce::String targetTxt = live ? state.targetNote
                                                : (atHoldSec > 0.0f ? heldAtTarget : juce::String {});
            const float shownHz = live ? state.autoTuneDetectedHz : (atHoldSec > 0.0f ? heldAtHz : 0.0f);
            const int activePc = live ? state.detectedPitchClass : heldAtPitchClass;
            const int activeTargetPc = live ? state.targetPitchClass : heldAtTargetClass;
            const float shownCents = juce::jlimit (-50.0f, 50.0f, displayCents);
            const float conf = juce::jlimit (0.0f, 1.0f, displayAtConf);
            const float tol = juce::jlimit (0.0f, 50.0f, state.autoTuneToleranceCents);
            const bool inTol = showing && std::abs (shownCents) <= tol + 0.5f;
            const auto okColour = state.darkTheme ? juce::Colour (0xff34d399) : juce::Colour (0xff059669);
            const auto warnColour = state.darkTheme ? juce::Colour (0xfffbbf24) : juce::Colour (0xffb45309);
            const auto needleColour = ! showing ? state.muted.withAlpha (0.45f)
                                                : (inTol ? okColour : warnColour);

            // Top row: left note/Hz/lock readout + right live pitch-trace tuner bar
            auto topRow = area.withHeight (juce::jmin (56.0f, area.getHeight() * 0.56f));
            const float leftW = juce::jlimit (102.0f, 148.0f, topRow.getWidth() * 0.30f);
            auto noteBox = topRow.removeFromLeft (leftW);

            auto noteLine = noteBox.removeFromTop (24.0f);
            const bool showSnapArrow = showing && targetTxt.isNotEmpty() && targetTxt != noteTxt;
            const juce::String headline = showSnapArrow ? (noteTxt + juce::String::fromUTF8 (" \xe2\x86\x92 ") + targetTxt)
                                                        : noteTxt;
            g.setColour (showing ? state.accent : state.muted.withAlpha (0.72f));
            g.setFont (j37panel::panelFont (showSnapArrow ? 16.0f : 21.0f, juce::Font::bold));
            g.drawText (headline, noteLine.toNearestInt(), juce::Justification::centredLeft, true);

            auto subLine = noteBox.removeFromTop (14.0f);
            g.setFont (j37panel::numericFont (9.5f, juce::Font::bold));
            g.setColour (showing ? state.text.withAlpha (0.85f) : state.muted.withAlpha (0.62f));
            const juce::String hzLabel = shownHz > 20.0f ? (juce::String (shownHz, 1) + " Hz") : "-- Hz";
            g.drawText (hzLabel, subLine.toNearestInt(), juce::Justification::centredLeft, false);

            // Compact lock bar + ACTIVE / MON badge
            auto lockRow = noteBox.removeFromTop (12.0f).withTrimmedRight (8.0f);
            const auto badgeR = lockRow.removeFromRight (state.autoTuneEngaged ? 38.0f : 32.0f);
            g.setColour ((state.autoTuneEngaged ? state.accent : state.muted).withAlpha (0.18f));
            g.fillRoundedRectangle (badgeR, 3.0f);
            g.setColour (state.autoTuneEngaged ? state.accent : state.muted.withAlpha (0.85f));
            g.setFont (j37panel::numericFont (7.5f, juce::Font::bold));
            g.drawText (state.autoTuneEngaged ? "TUNE" : "MON", badgeR.toNearestInt(),
                        juce::Justification::centred, false);
            lockRow.removeFromRight (4.0f);
            const auto barR = lockRow.withSizeKeepingCentre (lockRow.getWidth(), 5.0f);
            g.setColour (state.muted.withAlpha (0.18f));
            g.fillRoundedRectangle (barR, 2.5f);
            if (conf > 0.01f)
            {
                g.setColour (conf > 0.72f ? okColour : (conf > 0.45f ? warnColour : state.muted));
                g.fillRoundedRectangle (barR.withWidth (barR.getWidth() * conf), 2.5f);
            }

            // Right: tuner meter with tolerance dead-zone band and scrolling live pitch trace
            auto meterWrap = topRow.reduced (6.0f, 3.0f);
            auto centsHeader = meterWrap.removeFromTop (13.0f);
            g.setFont (j37panel::numericFont (9.0f, juce::Font::bold));
            g.setColour (state.muted.withAlpha (0.68f));
            g.drawText ("-50", centsHeader.withWidth (26.0f).toNearestInt(),
                        juce::Justification::centredLeft, false);
            g.drawText ("+50", centsHeader.withTrimmedLeft (centsHeader.getWidth() - 26.0f).toNearestInt(),
                        juce::Justification::centredRight, false);
            g.setColour (needleColour);
            const juce::String centsTxt = showing
                                              ? ((shownCents >= 0.0f ? "+" : "")
                                                 + juce::String (juce::roundToInt (shownCents)) + " ct")
                                              : "0 ct";
            g.drawText (centsTxt, centsHeader.toNearestInt(), juce::Justification::centred, false);

            const auto meter = meterWrap.reduced (0.0f, 2.0f);
            g.setColour (state.darkTheme ? juce::Colour (0x6606090f) : state.muted.withAlpha (0.12f));
            g.fillRoundedRectangle (meter, 5.0f);
            g.setColour (state.muted.withAlpha (0.20f));
            g.drawRoundedRectangle (meter, 5.0f, 1.0f);

            // Tolerance dead-zone band around center (0 ct)
            const float halfSpan = meter.getWidth() * 0.46f;
            const float tolHalfW = halfSpan * juce::jlimit (0.0f, 1.0f, tol / 50.0f);
            if (tolHalfW > 1.0f)
            {
                g.setColour (okColour.withAlpha (state.darkTheme ? 0.14f : 0.12f));
                g.fillRect (meter.getCentreX() - tolHalfW, meter.getY() + 1.0f,
                            tolHalfW * 2.0f, meter.getHeight() - 2.0f);
            }

            // Center 0 ct guide line
            g.setColour (state.accent.withAlpha (0.50f));
            g.fillRect (meter.getCentreX() - 0.75f, meter.getY() - 2.0f, 1.5f, meter.getHeight() + 4.0f);

            // Scrolling pitch history trace (bottom -> top or left -> right; right = newest)
            const int traceCount = static_cast<int> (pitchTraceCents.size());
            juce::Path tracePath;
            bool penDown = false;
            for (int i = 0; i < traceCount; ++i)
            {
                const int ringIdx = (pitchTraceWrite + i) % traceCount;
                const float v = pitchTraceValid[static_cast<std::size_t> (ringIdx)];
                if (v <= 0.05f)
                {
                    penDown = false;
                    continue;
                }
                const float t = static_cast<float> (i) / static_cast<float> (traceCount - 1);
                const float px = meter.getCentreX()
                                 + (pitchTraceCents[static_cast<std::size_t> (ringIdx)] / 50.0f) * halfSpan;
                const float py = meter.getBottom() - 3.0f - t * juce::jmax (4.0f, meter.getHeight() - 6.0f);
                if (! penDown)
                {
                    tracePath.startNewSubPath (px, py);
                    penDown = true;
                }
                else
                {
                    tracePath.lineTo (px, py);
                }
            }
            if (! tracePath.isEmpty())
            {
                g.setColour (state.accent.withAlpha (0.45f));
                g.strokePath (tracePath, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved,
                                                               juce::PathStrokeType::rounded));
            }

            // Glowing tuner indicator dot & needle
            const float normCents = juce::jlimit (-1.0f, 1.0f, shownCents / 50.0f);
            const float nx = meter.getCentreX() + normCents * halfSpan;
            if (showing)
            {
                g.setColour (needleColour.withAlpha (0.28f));
                g.fillEllipse (nx - 8.5f, meter.getCentreY() - 8.5f, 17.0f, 17.0f);
            }
            g.setColour (needleColour);
            g.fillEllipse (nx - 4.5f, meter.getCentreY() - 4.5f, 9.0f, 9.0f);
            g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (showing ? 0.90f : 0.35f)
                                         : state.bg.withAlpha (0.90f));
            g.fillEllipse (nx - 1.8f, meter.getCentreY() - 1.8f, 3.6f, 3.6f);

            // Bottom: 12-semitone chromatic scale ribbon highlighting tonic, scale,
            // detected pitch class, and snap target pitch class
            const auto keys = area.withTrimmedTop (topRow.getHeight() + 6.0f)
                                  .withHeight (juce::jmin (30.0f, area.getHeight() * 0.36f));
            constexpr const char* noteNames[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const float kw = (keys.getWidth() - 33.0f) / 12.0f;
            for (int n = 0; n < 12; ++n)
            {
                const int rel = (n - (state.tonicIndex % 12) + 12) % 12;
                const bool inScale = j37::scale::contains (state.modeIndex, rel);
                const bool isTonic = (rel == 0);
                const bool isDetected = (showing && n == activePc);
                const bool isTarget = (showing && n == activeTargetPc && activeTargetPc != activePc);
                const auto kr = juce::Rectangle<float> (
                    keys.getX() + static_cast<float> (n) * (kw + 3.0f), keys.getY(), kw, keys.getHeight());

                juce::Colour fillCol = isTonic ? state.accent.withAlpha (0.30f)
                                               : (inScale ? state.accent.withAlpha (0.12f)
                                                          : state.muted.withAlpha (0.05f));
                juce::Colour borderCol = isTonic ? state.accent.withAlpha (0.85f)
                                                 : (inScale ? state.accent.withAlpha (0.42f)
                                                            : state.muted.withAlpha (0.14f));
                float borderW = isTonic ? 1.25f : 1.0f;

                if (isDetected)
                {
                    fillCol = needleColour.withAlpha (0.38f);
                    borderCol = needleColour;
                    borderW = 1.75f;
                }
                else if (isTarget)
                {
                    fillCol = okColour.withAlpha (0.30f);
                    borderCol = okColour;
                    borderW = 1.6f;
                }

                g.setColour (fillCol);
                g.fillRoundedRectangle (kr, 4.0f);
                g.setColour (borderCol);
                g.drawRoundedRectangle (kr, 4.0f, borderW);
                g.setColour ((isDetected || isTarget || inScale) ? state.text : state.muted.withAlpha (0.68f));
                g.setFont (j37panel::panelFont (10.0f, (isTonic || isDetected || isTarget) ? juce::Font::bold : juce::Font::plain));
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

        void paintSubfundStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (20.0f).reduced (10.0f, 6.0f);
            if (area.getWidth() < 80.0f || area.getHeight() < 34.0f)
                return;

            // Left: tracked pitch (note + Hz), /2 sub freq & lock bar;
            // Right: 9-stage undertone staircase (/2 .. /10) scaled by audibility roll-off.
            auto left = area.withWidth (juce::jmin (196.0f, area.getWidth() * 0.36f));
            auto right = area.withTrimmedLeft (left.getWidth() + 14.0f);

            const bool live = state.subfundTrackedHz > 16.0f && state.subfundConfidence > 0.25f;
            const bool locked = live || subHoldSec > 0.0f;
            const float shownHz = live ? (displaySubHz > 16.0f ? displaySubHz : state.subfundTrackedHz)
                                       : (subHoldSec > 0.0f ? displaySubHz : 0.0f);
            const float shownConf = juce::jlimit (0.0f, 1.0f, displaySubConf);
            const juce::String noteTxt = live ? (state.subfundNote.isNotEmpty() ? state.subfundNote : "--")
                                              : (subHoldSec > 0.0f ? heldSubNote : juce::String ("--"));
            const juce::String hzTxt = locked && shownHz > 16.0f
                                           ? (noteTxt + juce::String::fromUTF8 (" \xc2\xb7 ")
                                              + juce::String (shownHz, 1) + " Hz")
                                           : "-- Hz";
            const auto warnColour = state.darkTheme ? juce::Colour (0xfffbbf24) : juce::Colour (0xffb45309);
            const auto lockColour = ! locked ? state.muted.withAlpha (0.40f)
                                             : (shownConf > 0.60f ? state.accent : warnColour);

            g.setColour (locked ? state.accent : state.muted);
            g.setFont (j37panel::numericFont (16.5f, juce::Font::bold));
            g.drawText (hzTxt, left.removeFromTop (22.0f).toNearestInt(), juce::Justification::centredLeft, true);

            const juce::String subTxt = locked && shownHz > 16.0f
                                            ? ("/2 SUB " + juce::String (shownHz * 0.5f, 1) + " Hz")
                                            : "/2 SUB -- Hz";
            g.setColour (state.text.withAlpha (locked ? 0.78f : 0.45f));
            g.setFont (j37panel::numericFont (9.0f, juce::Font::bold));
            g.drawText (subTxt, left.removeFromTop (13.0f).toNearestInt(), juce::Justification::centredLeft, false);

            g.setColour (state.muted);
            g.setFont (j37panel::panelFont (9.0f, juce::Font::bold));
            g.drawText ("LOCK " + juce::String (juce::roundToInt (shownConf * 100.0f)) + "%",
                        left.removeFromTop (13.0f).toNearestInt(), juce::Justification::centredLeft, false);
            auto lockBar = left.removeFromTop (6.0f).withWidth (juce::jmax (40.0f, left.getWidth() - 8.0f));
            g.setColour (state.muted.withAlpha (0.20f));
            g.fillRoundedRectangle (lockBar, 3.0f);
            g.setColour (lockColour);
            g.fillRoundedRectangle (lockBar.withWidth (lockBar.getWidth() * shownConf), 3.0f);

            // 9-stage undertone bars (/2 through /10) reflecting real 14..22 Hz
            // smoothstep audibility roll-off when a fundamental is tracked.
            const float gap = 5.0f;
            const float bw = (right.getWidth() - gap * 8.0f) / 9.0f;
            const float amt = juce::jlimit (0.0f, 1.0f, state.subfundAmount);
            for (int i = 0; i < 9; ++i)
            {
                const int divider = i + 2;
                float audibility = 1.0f;
                if (locked && shownHz > 16.0f)
                {
                    const float subFreq = shownHz / static_cast<float> (divider);
                    if (subFreq >= 22.0f)
                        audibility = 1.0f;
                    else if (subFreq > 14.0f)
                    {
                        const float t = (subFreq - 14.0f) / (22.0f - 14.0f);
                        audibility = t * t * (3.0f - 2.0f * t);
                    }
                    else
                    {
                        audibility = 0.0f;
                    }
                }
                const float x = right.getX() + static_cast<float> (i) * (bw + gap);
                const float baseH = std::pow (0.76f, static_cast<float> (i));
                const float h = (right.getHeight() - 16.0f) * baseH
                                * (0.14f + 0.86f * amt) * (0.18f + 0.82f * audibility);
                const float alpha = (0.12f + 0.72f * (0.25f + 0.75f * amt) * baseH)
                                    * (0.22f + 0.78f * audibility);
                g.setColour ((audibility > 0.05f ? state.accent : state.muted).withAlpha (alpha));
                g.fillRoundedRectangle (x, right.getBottom() - 14.0f - h, bw, h, 3.0f);
                g.setColour (audibility > 0.05f ? state.muted : state.muted.withAlpha (0.38f));
                g.setFont (j37panel::numericFont (8.0f, juce::Font::bold));
                g.drawText ("/" + juce::String (divider),
                            juce::Rectangle<float> (x, right.getBottom() - 13.0f, bw, 13.0f).toNearestInt(),
                            juce::Justification::centred, false);
            }
        }

        void paintAntiResonantStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (20.0f).reduced (10.0f, 4.0f);
            if (area.getWidth() < 80.0f || area.getHeight() < 34.0f)
                return;

            // Log-Hz focus window highlight (lowHz .. highHz)
            const auto hzToX = [&area] (float hz) noexcept
            {
                const float norm = std::log (juce::jlimit (40.0f, 18000.0f, hz) / 40.0f)
                                   / std::log (18000.0f / 40.0f);
                return area.getX() + norm * area.getWidth();
            };
            const float fx0 = hzToX (state.antiResLowHz);
            const float fx1 = hzToX (state.antiResHighHz);
            g.setColour (state.accent.withAlpha (0.09f));
            g.fillRect (fx0, area.getY(), juce::jmax (2.0f, fx1 - fx0), area.getHeight());
            g.setColour (state.accent.withAlpha (0.38f));
            g.drawVerticalLine (juce::roundToInt (fx0), area.getY(), area.getBottom());
            g.drawVerticalLine (juce::roundToInt (fx1), area.getY(), area.getBottom());

            // Subtle live spectrum backdrop
            juce::Path specPath;
            for (std::size_t b = 0; b < 24; ++b)
            {
                const float x = area.getX() + (static_cast<float> (b) + 0.5f) / 24.0f * area.getWidth();
                const float norm = juce::jlimit (0.0f, 1.0f, (state.spectrumDb[b] + 72.0f) / 72.0f);
                const float y = area.getBottom() - norm * area.getHeight() * 0.90f;
                if (b == 0) specPath.startNewSubPath (x, y);
                else specPath.lineTo (x, y);
            }
            g.setColour (state.muted.withAlpha (0.32f));
            g.strokePath (specPath, juce::PathStrokeType (1.1f));

            // Top 0 dB reference line + Soothe-style inverted glowing reduction curve
            g.setColour (state.muted.withAlpha (0.28f));
            g.drawHorizontalLine (juce::roundToInt (area.getY() + 2.0f), area.getX(), area.getRight());

            juce::Path cutFill, cutLine;
            for (std::size_t b = 0; b < 24; ++b)
            {
                const float x = area.getX() + (static_cast<float> (b) + 0.5f) / 24.0f * area.getWidth();
                const float cutNorm = juce::jlimit (0.0f, 1.0f, -state.antiResReductionDb[b] / 24.0f);
                const float y = area.getY() + 2.0f + cutNorm * (area.getHeight() - 4.0f);
                if (b == 0)
                {
                    cutFill.startNewSubPath (area.getX(), area.getY() + 2.0f);
                    cutFill.lineTo (x, y);
                    cutLine.startNewSubPath (x, y);
                }
                else
                {
                    cutFill.lineTo (x, y);
                    cutLine.lineTo (x, y);
                }
            }
            cutFill.lineTo (area.getRight(), area.getY() + 2.0f);
            cutFill.closeSubPath();

            const auto cutCol = state.antiResDelta ? juce::Colour (0xff38bdf8) : juce::Colour (0xfff59e0b);
            juce::ColourGradient grad (cutCol.withAlpha (0.38f), 0.0f, area.getY(),
                                       cutCol.withAlpha (0.05f), 0.0f, area.getBottom(), false);
            g.setGradientFill (grad);
            g.fillPath (cutFill);
            g.setColour (cutCol.withAlpha (0.95f));
            g.strokePath (cutLine, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                         juce::PathStrokeType::rounded));

            // Mode / DELTA badge in top-right
            const auto badgeTxt = state.antiResDelta ? juce::String ("DELTA")
                                                     : (state.antiResHard ? juce::String ("HARD") : juce::String ("SOFT"));
            const auto badge = juce::Rectangle<float> (area.getRight() - 48.0f, area.getY() + 6.0f, 44.0f, 15.0f);
            g.setColour (cutCol.withAlpha (0.22f));
            g.fillRoundedRectangle (badge, 3.0f);
            g.setColour (cutCol);
            g.setFont (j37panel::panelFont (8.5f, juce::Font::bold));
            g.drawText (badgeTxt, badge.toNearestInt(), juce::Justification::centred, false);
        }

        void paintGateStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (22.0f).reduced (10.0f, 6.0f);
            if (area.getWidth() < 80.0f || area.getHeight() < 36.0f)
                return;

            const float meterW = 14.0f;
            const auto grArea = juce::Rectangle<float> (area.getRight() - meterW, area.getY(), meterW, area.getHeight());
            const auto graph = area.withTrimmedRight (meterW + 10.0f);

            const auto dbToX = [&graph] (float db) noexcept -> float {
                return graph.getX() + juce::jlimit (0.0f, 1.0f, (db + 80.0f) / 80.0f) * graph.getWidth();
            };
            const auto dbToY = [&graph] (float db) noexcept -> float {
                return graph.getBottom() - juce::jlimit (0.0f, 1.0f, (db + 80.0f) / 80.0f) * graph.getHeight();
            };

            // Grid lines at -60, -40, -20 dB
            g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.09f)
                                         : state.muted.withAlpha (0.24f));
            for (float db : { -60.0f, -40.0f, -20.0f })
            {
                const float x = dbToX (db);
                const float y = dbToY (db);
                g.drawVerticalLine (juce::roundToInt (x), graph.getY(), graph.getBottom());
                g.drawHorizontalLine (juce::roundToInt (y), graph.getX(), graph.getRight());
            }

            // Unity reference diagonal
            g.setColour (state.muted.withAlpha (0.28f));
            const float dashDiag[2] { 3.0f, 4.0f };
            juce::Path diag;
            diag.startNewSubPath (graph.getX(), graph.getBottom());
            diag.lineTo (graph.getRight(), graph.getY());
            juce::PathStrokeType (1.0f).createDashedStroke (diag, diag, dashDiag, 2);
            g.strokePath (diag, juce::PathStrokeType (1.0f));

            const float threshDb = juce::jlimit (-80.0f, 0.0f, state.gateThreshDb);
            const float closeDb = juce::jlimit (-80.0f, 0.0f, threshDb - juce::jmax (0.0f, state.gateHysteresisDb));
            const float rangeDb = juce::jlimit (-80.0f, 0.0f, state.gateRangeDb);
            const float openX = dbToX (threshDb);
            const float closeX = dbToX (closeDb);

            // Hysteresis band shading
            if (openX > closeX + 1.0f)
            {
                g.setColour (state.accent.withAlpha (0.10f));
                g.fillRect (juce::Rectangle<float> (closeX, graph.getY(), openX - closeX, graph.getHeight()));
            }
            g.setColour (state.accent.withAlpha (0.55f));
            g.drawLine (openX, graph.getY(), openX, graph.getBottom(), 1.1f);
            if (closeX < openX - 1.0f)
            {
                juce::Path cl;
                cl.startNewSubPath (closeX, graph.getY());
                cl.lineTo (closeX, graph.getBottom());
                juce::PathStrokeType (1.0f).createDashedStroke (cl, cl, dashDiag, 2);
                g.setColour (state.muted.withAlpha (0.55f));
                g.strokePath (cl, juce::PathStrokeType (1.0f));
            }

            // Transfer curve for Gate / Expander / Duck
            juce::Path curve;
            const int steps = 48;
            for (int i = 0; i <= steps; ++i)
            {
                const float inDb = -80.0f + (80.0f * static_cast<float> (i) / static_cast<float> (steps));
                float outDb = inDb;
                if (state.gateMode == 0) // Gate
                {
                    if (inDb < threshDb)
                        outDb = juce::jmax (-80.0f, inDb + rangeDb);
                }
                else if (state.gateMode == 1) // Expander (~3.5:1)
                {
                    if (inDb < threshDb)
                    {
                        const float cut = juce::jmin (-rangeDb, (threshDb - inDb) * 2.5f);
                        outDb = juce::jmax (-80.0f, inDb - cut);
                    }
                }
                else // Duck
                {
                    if (inDb > threshDb)
                        outDb = juce::jmax (-80.0f, inDb + rangeDb);
                }
                const float x = dbToX (inDb);
                const float y = dbToY (outDb);
                if (i == 0)
                    curve.startNewSubPath (x, y);
                else
                    curve.lineTo (x, y);
            }

            const auto curveCol = state.gateFlip ? juce::Colour (0xff38bdf8) : state.accent;
            g.setColour (curveCol.withAlpha (0.95f));
            g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::mitered,
                                                       juce::PathStrokeType::rounded));

            // Live input dot on curve
            if (state.gateInDb > -79.0f)
            {
                const float inClamped = juce::jlimit (-80.0f, 0.0f, state.gateInDb);
                const float outLive = juce::jlimit (-80.0f, 0.0f, inClamped + state.gateGrDb);
                const float dx = dbToX (inClamped);
                const float dy = dbToY (outLive);
                g.setColour (curveCol.withAlpha (0.30f));
                g.fillEllipse (dx - 6.0f, dy - 6.0f, 12.0f, 12.0f);
                g.setColour (curveCol);
                g.fillEllipse (dx - 3.2f, dy - 3.2f, 6.4f, 6.4f);
            }

            // Live GR bar on right
            g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.06f) : state.muted.withAlpha (0.14f));
            g.fillRoundedRectangle (grArea, 3.0f);
            const float grNorm = juce::jlimit (0.0f, 1.0f, -state.gateGrDb / 60.0f);
            if (grNorm > 0.005f)
            {
                const float fh = grArea.getHeight() * grNorm;
                const auto grCol = state.gateFlip ? juce::Colour (0xff38bdf8) : juce::Colour (0xfff59e0b);
                g.setColour (grCol.withAlpha (0.88f));
                g.fillRoundedRectangle (grArea.getX(), grArea.getY(), grArea.getWidth(), fh, 3.0f);
            }

            // State pill (OPEN / HOLD / CLOSED) + Mode/FLIP badge
            const char* stateTxt = (state.gateState == 2) ? "OPEN"
                                   : (state.gateState == 1) ? "HOLD" : "CLOSED";
            const auto stateCol = (state.gateState == 2) ? juce::Colour (0xff4ade80)
                                  : (state.gateState == 1) ? juce::Colour (0xfffacc15)
                                                           : juce::Colour (0xfff87171);
            const auto pill = juce::Rectangle<float> (graph.getX() + 4.0f, graph.getY() + 4.0f, 50.0f, 15.0f);
            g.setColour (stateCol.withAlpha (0.20f));
            g.fillRoundedRectangle (pill, 3.0f);
            g.setColour (stateCol);
            g.setFont (j37panel::panelFont (8.2f, juce::Font::bold));
            g.drawText (stateTxt, pill.toNearestInt(), juce::Justification::centred, false);

            if (state.gateFlip)
            {
                const auto flipPill = juce::Rectangle<float> (pill.getRight() + 6.0f, pill.getY(), 36.0f, 15.0f);
                g.setColour (juce::Colour (0xff38bdf8).withAlpha (0.22f));
                g.fillRoundedRectangle (flipPill, 3.0f);
                g.setColour (juce::Colour (0xff38bdf8));
                g.drawText ("FLIP", flipPill.toNearestInt(), juce::Justification::centred, false);
            }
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

        void paintUtilityStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (24.0f).reduced (16.0f, 10.0f);
            if (area.getWidth() < 80.0f || area.getHeight() < 36.0f)
                return;

            const float trackX = area.getX() + 48.0f;
            const float trackW = area.getWidth() - 56.0f;
            const float midX = trackX + trackW * 0.5f;
            const float barH = juce::jlimit (10.0f, 16.0f, area.getHeight() * 0.22f);

            auto drawBipolar = [&] (const char* lbl, float y, float norm, float scaleText, const char* unit)
            {
                g.setFont (j37panel::numericFont (9.0f, juce::Font::bold));
                g.setColour (state.muted);
                g.drawText (lbl, juce::Rectangle<float> (area.getX(), y, 42.0f, barH).toNearestInt(),
                            juce::Justification::centredRight, false);
                const auto track = juce::Rectangle<float> (trackX, y, trackW, barH);
                g.setColour (state.darkTheme ? juce::Colour (0xaa070a10) : state.bg.darker (0.10f));
                g.fillRoundedRectangle (track, 4.0f);
                const float clamped = juce::jlimit (-1.0f, 1.0f, norm);
                if (std::abs (clamped) > 0.005f)
                {
                    const float x0 = clamped >= 0.0f ? midX : midX + clamped * trackW * 0.5f;
                    const float bw = std::abs (clamped) * trackW * 0.5f;
                    g.setColour (state.accent.withAlpha (0.82f));
                    g.fillRoundedRectangle (x0, y + 1.0f, bw, barH - 2.0f, 3.0f);
                }
                g.setColour (state.muted.withAlpha (0.55f));
                g.drawVerticalLine (juce::roundToInt (midX), y - 1.5f, y + barH + 1.5f);
                g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.10f) : state.muted.withAlpha (0.30f));
                g.drawRoundedRectangle (track, 4.0f, 1.0f);
                (void) scaleText;
                (void) unit;
            };

            const float yTrim = area.getY() + 2.0f;
            const float yPan = yTrim + barH + 7.0f;
            const float yBal = yPan + barH + 7.0f;
            drawBipolar ("TRIM", yTrim, state.utilTrimDb / 48.0f, state.utilTrimDb, "dB");
            drawBipolar ("PAN", yPan, state.utilPanPct / 100.0f, state.utilPanPct, "%");
            drawBipolar ("BAL", yBal, state.utilBalancePct / 100.0f, state.utilBalancePct, "%");

            // Status pills along bottom of plot
            const float pillY = juce::jmin (area.getBottom() - 18.0f, yBal + barH + 10.0f);
            struct Pill { const char* name; bool on; };
            static constexpr const char* msNames[3] { "L/R", "ENC M/S", "DEC L/R" };
            const Pill pills[6] {
                { "Ø L", state.utilInvertL },
                { "Ø R", state.utilInvertR },
                { "MONO", state.utilMono },
                { "SWAP", state.utilSwapLr },
                { msNames[juce::jlimit (0, 2, state.utilMsMode)], state.utilMsMode != 0 },
                { "DC", state.utilDcBlock }
            };
            const float gap = 6.0f;
            const float pw = (area.getWidth() - gap * 5.0f) / 6.0f;
            g.setFont (j37panel::numericFont (8.5f, juce::Font::bold));
            for (int i = 0; i < 6; ++i)
            {
                const auto r = juce::Rectangle<float> (area.getX() + static_cast<float> (i) * (pw + gap), pillY, pw, 17.0f);
                g.setColour (pills[i].on ? state.accent.withAlpha (0.28f)
                                         : (state.darkTheme ? juce::Colour (0x660b0f15) : state.bg.darker (0.06f)));
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (pills[i].on ? state.accent : state.muted.withAlpha (0.28f));
                g.drawRoundedRectangle (r, 4.0f, 1.0f);
                g.setColour (pills[i].on ? state.text : state.muted.withAlpha (0.65f));
                g.drawText (pills[i].name, r.toNearestInt(), juce::Justification::centred, false);
            }
        }

        void paintStereoControlStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (24.0f).reduced (14.0f, 8.0f);
            if (area.getWidth() < 80.0f || area.getHeight() < 36.0f)
                return;

            // Top: 3-band width bars (or single wide bar when multiband is OFF)
            const float barAreaH = area.getHeight() * 0.62f;
            const auto barArea = area.withHeight (barAreaH);
            const char* labels[3] { "LOW", "MID", "HIGH" };
            const float vals[3] {
                state.stereoMultiband ? state.stereoLowWidthPct : state.stereoMidWidthPct,
                state.stereoMidWidthPct,
                state.stereoMultiband ? state.stereoHighWidthPct : state.stereoMidWidthPct
            };
            const float colW = (barArea.getWidth() - 16.0f) / 3.0f;
            for (int b = 0; b < 3; ++b)
            {
                const auto r = juce::Rectangle<float> (barArea.getX() + static_cast<float> (b) * (colW + 8.0f),
                                                       barArea.getY(), colW, barArea.getHeight() - 14.0f);
                g.setColour (state.darkTheme ? juce::Colour (0x88070a10) : state.bg.darker (0.08f));
                g.fillRoundedRectangle (r, 5.0f);
                const float norm = juce::jlimit (0.0f, 1.0f, vals[b] / 200.0f);
                const float midY = r.getY() + r.getHeight() * 0.5f;
                const float fillH = norm * r.getHeight();
                const float alpha = (state.stereoMultiband || b == 1) ? 0.78f : 0.25f;
                g.setColour (state.accent.withAlpha (alpha));
                g.fillRoundedRectangle (r.withTrimmedTop (r.getHeight() - fillH).reduced (2.0f, 1.0f), 4.0f);
                g.setColour (state.muted.withAlpha (0.45f));
                g.drawHorizontalLine (juce::roundToInt (midY), r.getX(), r.getRight());
                g.setColour (state.muted.withAlpha (0.30f));
                g.drawRoundedRectangle (r, 5.0f, 1.0f);
                g.setFont (j37panel::numericFont (9.0f, juce::Font::bold));
                g.setColour (state.text.withAlpha (0.90f));
                g.drawText (juce::String (juce::roundToInt (vals[b])) + "%", r.toNearestInt(),
                            juce::Justification::centred, false);
                g.setColour (state.muted);
                g.drawText (labels[b], juce::Rectangle<float> (r.getX(), r.getBottom() + 1.0f, r.getWidth(), 13.0f).toNearestInt(),
                            juce::Justification::centred, false);
            }

            // Bottom: live phase correlation bar (-1 .. 0 .. +1) + min corr guard marker
            const float corrY = barArea.getBottom() + 8.0f;
            const auto corrTrack = juce::Rectangle<float> (area.getX() + 24.0f, corrY, area.getWidth() - 48.0f, 12.0f);
            g.setColour (state.darkTheme ? juce::Colour (0xaa070a10) : state.bg.darker (0.10f));
            g.fillRoundedRectangle (corrTrack, 4.0f);
            const float corrMid = corrTrack.getCentreX();
            const float corrNorm = juce::jlimit (-1.0f, 1.0f, state.stereoCorrelation);
            const float cX0 = corrNorm >= 0.0f ? corrMid : corrMid + corrNorm * corrTrack.getWidth() * 0.5f;
            const float cW = std::abs (corrNorm) * corrTrack.getWidth() * 0.5f;
            g.setColour (corrNorm < 0.0f ? juce::Colour (0xfff97316) : state.accent);
            g.fillRoundedRectangle (cX0, corrY + 1.0f, juce::jmax (2.0f, cW), 10.0f, 3.0f);
            if (state.stereoMinCorr > -0.99f)
            {
                const float gx = corrTrack.getX() + (state.stereoMinCorr * 0.5f + 0.5f) * corrTrack.getWidth();
                g.setColour (juce::Colours::white.withAlpha (0.85f));
                g.drawLine (gx, corrY - 2.0f, gx, corrY + 14.0f, 1.5f);
            }
            g.setColour (state.muted.withAlpha (0.55f));
            g.drawVerticalLine (juce::roundToInt (corrMid), corrY - 1.5f, corrY + 13.5f);
            g.setColour (state.muted.withAlpha (0.30f));
            g.drawRoundedRectangle (corrTrack, 4.0f, 1.0f);
            g.setFont (j37panel::numericFont (8.5f, juce::Font::bold));
            g.setColour (state.muted);
            g.drawText ("-1", juce::Rectangle<float> (area.getX(), corrY - 1.0f, 20.0f, 14.0f).toNearestInt(),
                        juce::Justification::centredRight, false);
            g.drawText ("+1", juce::Rectangle<float> (corrTrack.getRight() + 4.0f, corrY - 1.0f, 20.0f, 14.0f).toNearestInt(),
                        juce::Justification::centredLeft, false);
        }

        void paintDeHumStage (juce::Graphics& g, juce::Rectangle<float> area) const
        {
            const float fMin = 30.0f;
            const float fMax = 800.0f;
            const float logSpan = std::log (fMax / fMin);
            auto freqToX = [&] (float hz) noexcept
            {
                const float norm = juce::jlimit (0.0f, 1.0f, std::log (juce::jmax (fMin, hz) / fMin) / logSpan);
                return area.getX() + 10.0f + norm * (area.getWidth() - 20.0f);
            };
            const float zeroY = area.getY() + 16.0f;
            const float maxDropPx = juce::jmax (24.0f, area.getHeight() - 36.0f);
            auto dbToY = [&] (float db) noexcept
            {
                return zeroY + juce::jlimit (0.0f, 30.0f, -db) / 30.0f * maxDropPx;
            };

            // Subtle frequency grid
            g.setColour (state.muted.withAlpha (0.18f));
            for (float f : { 50.0f, 60.0f, 100.0f, 150.0f, 200.0f, 300.0f, 400.0f, 600.0f })
            {
                const float gx = freqToX (f);
                g.drawVerticalLine (juce::roundToInt (gx), area.getY() + 6.0f, area.getBottom() - 6.0f);
            }
            g.drawHorizontalLine (juce::roundToInt (zeroY), area.getX() + 8.0f, area.getRight() - 8.0f);

            const float f0 = juce::jlimit (45.0f, 65.0f, state.dehumTrackedHz);
            const float activeDepthDb = state.dehumDepthDb * state.dehumAmount01;
            const float qScale = juce::jlimit (6.0f, 60.0f, state.dehumQ);
            const int nHarm = juce::jlimit (1, 8, state.dehumHarmonics);

            juce::Path resp;
            juce::Path fill;
            constexpr int steps = 200;
            for (int i = 0; i <= steps; ++i)
            {
                const float t = static_cast<float> (i) / static_cast<float> (steps);
                const float hz = fMin * std::exp (t * logSpan);
                float totalCutDb = 0.0f;
                for (int h = 1; h <= nHarm; ++h)
                {
                    const float fc = f0 * static_cast<float> (h);
                    if (fc > fMax * 1.15f)
                        break;
                    const float bw = fc / qScale;
                    const float d = (hz - fc) / juce::jmax (0.5f, bw * 0.65f);
                    const float notch = activeDepthDb / (1.0f + d * d);
                    totalCutDb = juce::jmax (totalCutDb, notch);
                }
                const float px = area.getX() + 10.0f + t * (area.getWidth() - 20.0f);
                const float py = dbToY (-totalCutDb);
                if (i == 0)
                {
                    resp.startNewSubPath (px, py);
                    fill.startNewSubPath (px, zeroY);
                    fill.lineTo (px, py);
                }
                else
                {
                    resp.lineTo (px, py);
                    fill.lineTo (px, py);
                }
            }
            fill.lineTo (area.getRight() - 10.0f, zeroY);
            fill.closeSubPath();

            const auto col = state.dehumDelta ? juce::Colour (0xfffbbf24)
                                              : (activeDepthDb > 0.05f ? state.accent : state.muted.withAlpha (0.55f));
            g.setColour (col.withAlpha (0.20f));
            g.fillPath (fill);
            g.setColour (col);
            g.strokePath (resp, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));

            g.setFont (j37panel::numericFont (10.0f, juce::Font::bold));
            g.setColour (col);
            g.drawText (state.dehumDelta ? "DELTA HUM"
                                         : (juce::String (f0, 1) + " Hz" + (state.dehumAdaptive ? " TRACK" : " FIXED")),
                        area.reduced (10.0f, 6.0f).toNearestInt(), juce::Justification::topRight, false);
        }

        void paintDenoiseStage (juce::Graphics& g, juce::Rectangle<float> area) const
        {
            const float x0 = area.getX() + 10.0f;
            const float w = area.getWidth() - 20.0f;
            const float topY = area.getY() + 14.0f;
            const float h = juce::jmax (24.0f, area.getHeight() - 28.0f);
            const float botY = topY + h;

            g.setColour (state.muted.withAlpha (0.16f));
            for (int r = 0; r <= 4; ++r)
            {
                const float gy = topY + h * (static_cast<float> (r) / 4.0f);
                g.drawHorizontalLine (juce::roundToInt (gy), x0, x0 + w);
            }

            // Representative broadband noise floor + threshold line + post-reduction curve
            const float sensNorm = juce::jlimit (0.0f, 1.0f, (state.denoiseSensitivity - 0.25f) / 2.75f);
            const float redNorm = juce::jlimit (0.0f, 1.0f, state.denoiseReductionDb / 24.0f);
            const float floorY = botY - h * (0.28f + 0.30f * sensNorm);

            juce::Path floorPath;
            juce::Path cleanPath;
            constexpr int pts = 64;
            for (int i = 0; i <= pts; ++i)
            {
                const float t = static_cast<float> (i) / static_cast<float> (pts);
                const float ripple = 0.055f * std::sin (t * 21.0f) + 0.035f * std::cos (t * 37.0f + 0.8f);
                const float rawY = juce::jlimit (topY + 4.0f, botY - 2.0f, floorY + ripple * h);
                const float smoothedDrop = redNorm * h * (0.42f * (0.65f + 0.35f * state.denoiseSmooth01));
                const float cleanY = juce::jlimit (topY + 4.0f, botY - 2.0f, rawY + smoothedDrop);
                const float px = x0 + t * w;
                if (i == 0)
                {
                    floorPath.startNewSubPath (px, rawY);
                    cleanPath.startNewSubPath (px, cleanY);
                }
                else
                {
                    floorPath.lineTo (px, rawY);
                    cleanPath.lineTo (px, cleanY);
                }
            }

            g.setColour (state.muted.withAlpha (0.48f));
            g.strokePath (floorPath, juce::PathStrokeType (1.25f));

            const auto col = state.denoiseLearn ? juce::Colour (0xfffbbf24)
                                                : (state.denoiseDelta ? juce::Colour (0xfff97316)
                                                                      : (redNorm > 0.005f ? state.accent : state.muted.withAlpha (0.6f)));
            g.setColour (col);
            g.strokePath (cleanPath, juce::PathStrokeType (2.1f, juce::PathStrokeType::curved,
                                                           juce::PathStrokeType::rounded));

            g.setFont (j37panel::numericFont (10.0f, juce::Font::bold));
            g.setColour (col);
            const juce::String status = state.denoiseLearn
                                            ? "LEARNING PROFILE"
                                            : (state.denoiseDelta
                                                   ? "DELTA NOISE"
                                                   : (state.denoiseReductionDb > 0.05f ? "1024 PDC ACTIVE" : "0 LATENCY BYPASS"));
            g.drawText (status, area.reduced (10.0f, 6.0f).toNearestInt(),
                        juce::Justification::topRight, false);
        }

        void paintExciterStage (juce::Graphics& g, juce::Rectangle<float> area) const
        {
            const float x0 = area.getX() + 10.0f;
            const float w = area.getWidth() - 20.0f;
            const float topY = area.getY() + 14.0f;
            const float h = juce::jmax (24.0f, area.getHeight() - 26.0f);
            const float botY = topY + h;

            const float splitNorm = juce::jlimit (0.0f, 1.0f,
                std::log (juce::jmax (1500.0f, state.exciterFreqHz) / 1500.0f) / std::log (10000.0f / 1500.0f));
            const float splitX = x0 + w * (0.18f + 0.42f * splitNorm);

            g.setColour (state.accent.withAlpha (0.10f));
            g.fillRect (juce::Rectangle<float> (splitX, topY, x0 + w - splitX, h));
            g.setColour (state.accent.withAlpha (0.75f));
            g.drawVerticalLine (juce::roundToInt (splitX), topY, botY);

            // Harmonic bar spectrum (even vs odd tint)
            const int bars = 8;
            const float barW = juce::jmax (6.0f, (x0 + w - splitX - 18.0f) / static_cast<float> (bars) - 4.0f);
            for (int b = 0; b < bars; ++b)
            {
                const bool isOdd = (b % 2) == 0;
                const float weight = isOdd ? (0.35f + 0.65f * state.exciterHarmonics01)
                                           : (0.35f + 0.65f * (1.0f - state.exciterHarmonics01));
                const float bh = h * (0.10f + 0.78f * state.exciterDrive01 * weight * (1.0f - 0.08f * static_cast<float> (b)));
                const float bx = splitX + 10.0f + static_cast<float> (b) * (barW + 4.0f);
                g.setColour (isOdd ? state.accent : juce::Colour (0xfffbbf24).withAlpha (0.85f));
                g.fillRoundedRectangle (bx, botY - bh, barW, bh, 2.0f);
            }
            g.setFont (j37panel::numericFont (10.0f, juce::Font::bold));
            g.setColour (state.text.withAlpha (0.85f));
            g.drawText ("LR4 SPLIT", area.reduced (10.0f, 6.0f).toNearestInt(), juce::Justification::topLeft, false);
        }

        void paintUnmaskStage (juce::Graphics& g, juce::Rectangle<float> area) const
        {
            const float x0 = area.getX() + 10.0f;
            const float w = area.getWidth() - 20.0f;
            const float topY = area.getY() + 16.0f;
            const float h = juce::jmax (24.0f, area.getHeight() - 28.0f);
            const float step = w / 8.0f;
            static constexpr float freqs[8] { 120.f, 250.f, 500.f, 1000.f, 2000.f, 3500.f, 6000.f, 9500.f };

            g.setColour (state.muted.withAlpha (0.25f));
            g.drawHorizontalLine (juce::roundToInt (topY), x0, x0 + w);
            for (int b = 0; b < 8; ++b)
            {
                const bool inRange = freqs[b] >= state.unmaskLowHz && freqs[b] <= state.unmaskHighHz;
                const float cut = juce::jlimit (0.0f, 24.0f, -state.unmaskBandCutsDb[static_cast<std::size_t> (b)]);
                const float bh = (cut / 24.0f) * h;
                const float bx = x0 + static_cast<float> (b) * step + 4.0f;
                const float bw = juce::jmax (6.0f, step - 8.0f);
                g.setColour (inRange ? state.muted.withAlpha (0.14f) : state.muted.withAlpha (0.05f));
                g.fillRoundedRectangle (bx, topY, bw, h, 2.0f);
                if (bh > 1.0f)
                {
                    g.setColour (state.unmaskDelta ? juce::Colour (0xfffbbf24) : state.accent);
                    g.fillRoundedRectangle (bx, topY, bw, bh, 2.0f);
                }
            }
            g.setFont (j37panel::numericFont (10.0f, juce::Font::bold));
            g.setColour (state.unmaskScActive ? state.accent : state.muted);
            g.drawText (state.unmaskDelta ? "DELTA CARVE" : (state.unmaskSelfSc ? "SELF CARVE" : "EXT SC CARVE"),
                        area.reduced (10.0f, 6.0f).toNearestInt(), juce::Justification::topRight, false);
        }

        void paintVocalVoicesStage (juce::Graphics& g, juce::Rectangle<float> area) const
        {
            const float cx = area.getCentreX();
            const float cy = area.getCentreY() + 2.0f;
            const float rx = area.getWidth() * 0.40f;
            const float ry = area.getHeight() * 0.34f;

            // Stereo field arc
            g.setColour (state.muted.withAlpha (0.20f));
            g.drawEllipse (cx - rx, cy - ry, rx * 2.0f, ry * 2.0f, 1.0f);
            if (state.voicesDimAmt01 > 0.01f)
            {
                const float dimR = 0.45f + 0.55f * state.voicesDimAmt01;
                g.setColour (state.accent.withAlpha (0.18f));
                g.fillEllipse (cx - rx * dimR, cy - ry * dimR, rx * 2.0f * dimR, ry * 2.0f * dimR);
            }
            // Lead center voice
            g.setColour (state.text);
            g.fillEllipse (cx - 5.0f, cy - 5.0f, 10.0f, 10.0f);

            // Doubler nodes
            if (state.voicesDoublerMix01 > 0.01f)
            {
                g.setColour (juce::Colour (0xff38bdf8).withAlpha (0.35f + 0.65f * state.voicesDoublerMix01));
                const int n = state.voicesDoubler4 ? 4 : 2;
                const float offs[4] { -0.68f, 0.68f, -0.38f, 0.38f };
                for (int i = 0; i < n; ++i)
                    g.fillEllipse (cx + offs[i] * rx - 4.0f, cy - 4.0f + (i >= 2 ? 10.0f : -6.0f), 8.0f, 8.0f);
            }
            // Harmony nodes
            if (state.voicesHarmMix01 > 0.01f)
            {
                g.setColour (state.accent.withAlpha (0.35f + 0.65f * state.voicesHarmMix01));
                const float sp = state.voicesHarmSpread01;
                g.fillEllipse (cx - sp * rx - 5.0f, cy - ry * 0.48f - 5.0f, 10.0f, 10.0f);
                if (sp > 0.50f)
                    g.fillEllipse (cx + sp * rx - 5.0f, cy - ry * 0.48f - 5.0f, 10.0f, 10.0f);
            }
        }

        void paintSpectralBlurStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto area = plot.withTrimmedBottom (20.0f).reduced (8.0f, 4.0f);
            if (area.getWidth() < 60.0f || area.getHeight() < 32.0f)
                return;

            paintSpectrumBackdrop (g, area);

            const auto cloudCol = state.spectralFreeze
                                      ? juce::Colour (0xff38bdf8)
                                      : state.accent;
            const float x0 = area.getX();
            const float w = area.getWidth();
            const float botY = area.getBottom();
            const float h = area.getHeight();
            const float blur = juce::jlimit (0.0f, 1.0f, state.spectralBlur01);

            auto hzToNorm = [] (float hz) noexcept -> float
            {
                const float f = juce::jlimit (20.0f, 20000.0f, hz);
                return std::log2 (f / 20.0f) / std::log2 (20000.0f / 20.0f);
            };

            // Shaded Low Cut / High Cut attenuation zones
            const float lcX = x0 + hzToNorm (state.spectralLowCutHz) * w;
            const float hcX = x0 + hzToNorm (state.spectralHighCutHz) * w;
            if (lcX > x0 + 2.0f)
            {
                g.setColour (state.muted.withAlpha (state.darkTheme ? 0.14f : 0.18f));
                g.fillRect (juce::Rectangle<float> (x0, area.getY(), lcX - x0, h));
            }
            if (hcX < area.getRight() - 2.0f)
            {
                g.setColour (state.muted.withAlpha (state.darkTheme ? 0.14f : 0.18f));
                g.fillRect (juce::Rectangle<float> (hcX, area.getY(), area.getRight() - hcX, h));
            }

            // 24-band glowing spectral cloud curve (live STFT energy when active, serene preview when idle)
            bool hasLive = false;
            for (float v : state.spectralCloudDb)
                if (v > -84.0f)
                    hasLive = true;
            const bool useLive = hasLive && (blur > 0.001f || state.spectralFreeze);

            std::array<juce::Point<float>, 24> pts {};
            for (int i = 0; i < 24; ++i)
            {
                const float u = static_cast<float> (i) / 23.0f;
                const float px = x0 + u * w;
                const float f = 20.0f * std::pow (1000.0f, u);
                const float tiltLift = state.spectralTilt * 0.16f * (u - 0.56f);
                const float passMask = (f < state.spectralLowCutHz ? 0.25f : 1.0f)
                                       * (f > state.spectralHighCutHz ? 0.25f : 1.0f);
                const float liveNorm = juce::jlimit (
                    0.02f, 1.0f, (state.spectralCloudDb[static_cast<std::size_t> (i)] + 82.0f) / 72.0f);
                const float idleShape = 0.22f + 0.44f * std::sin (u * juce::MathConstants<float>::pi)
                                        * (0.76f + 0.24f * std::cos (u * 7.5f));
                const float energy = useLive ? liveNorm : (idleShape * (0.45f + 0.55f * (state.spectralFreeze ? 1.0f : blur)));
                const float yNorm = juce::jlimit (0.03f, 0.90f, energy * passMask + tiltLift);
                pts[static_cast<std::size_t> (i)] = { px, botY - yNorm * h };
            }

            juce::Path cloud;
            cloud.startNewSubPath (x0, botY);
            cloud.lineTo (pts[0]);
            for (int i = 1; i < 23; ++i)
            {
                const auto p0 = pts[static_cast<std::size_t> (i)];
                const auto p1 = pts[static_cast<std::size_t> (i + 1)];
                cloud.quadraticTo (p0, (p0 + p1) * 0.5f);
            }
            cloud.lineTo (pts[23]);
            cloud.lineTo (area.getRight(), botY);
            cloud.closeSubPath();

            // Soft glowing gradient fill + bright crest
            juce::ColourGradient grad (cloudCol.withAlpha (state.spectralFreeze ? 0.46f : (0.20f + 0.24f * blur)),
                                       x0, area.getY() + h * 0.15f,
                                       cloudCol.withAlpha (0.03f),
                                       x0, botY, false);
            g.setGradientFill (grad);
            g.fillPath (cloud);

            // Soft halo stroke
            g.setColour (cloudCol.withAlpha (state.spectralFreeze ? 0.40f : 0.22f));
            g.strokePath (cloud, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
            g.setColour (cloudCol.withAlpha (0.92f));
            g.strokePath (cloud, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));

            // Subtle Tilt slope guideline across 1 kHz pivot
            const float tiltY0 = area.getCentreY() + state.spectralTilt * h * 0.24f;
            const float tiltY1 = area.getCentreY() - state.spectralTilt * h * 0.24f;
            g.setColour (state.text.withAlpha (0.35f));
            const float dash[2] { 4.0f, 4.0f };
            g.drawDashedLine (juce::Line<float> (x0 + 4.0f, tiltY0, area.getRight() - 4.0f, tiltY1),
                              dash, 2, 1.0f);

            // Low/High cut vertical markers
            g.setColour (state.muted.withAlpha (0.55f));
            g.drawVerticalLine (juce::roundToInt (lcX), area.getY(), botY);
            g.drawVerticalLine (juce::roundToInt (hcX), area.getY(), botY);

            // Show centered ice-blue FROZEN badge only when freeze is latched.
            if (state.spectralFreeze)
            {
                const auto pill = juce::Rectangle<float> (area.getCentreX() - 38.0f, area.getY() + 6.0f, 76.0f, 18.0f);
                g.setColour (cloudCol.withAlpha (0.30f));
                g.fillRoundedRectangle (pill, 4.0f);
                g.setColour (cloudCol.withAlpha (0.75f));
                g.drawRoundedRectangle (pill, 4.0f, 1.0f);
                g.setColour (juce::Colour (0xffe0f2fe));
                g.setFont (j37panel::panelFont (9.0f, juce::Font::bold));
                g.drawText ("FROZEN", pill.toNearestInt(), juce::Justification::centred, false);
            }
        }

        void paintMasterAutoEqStage (juce::Graphics& g, juce::Rectangle<float> area) const
        {
            const float x0 = area.getX();
            const float y0 = area.getY();
            const float w = area.getWidth();
            const float botY = area.getBottom();
            const float midY = area.getCentreY();

            auto freqToX = [x0, w] (float hz) noexcept -> float
            {
                const float f = juce::jlimit (30.0f, 18000.0f, hz);
                return x0 + (std::log2 (f / 30.0f) / std::log2 (18000.0f / 30.0f)) * w;
            };

            // 1. Subtle frequency grid & 0 dB EQ midline
            g.setFont (j37panel::numericFont (9.0f, juce::Font::plain));
            static constexpr float gridHz[5] { 60.0f, 250.0f, 1000.0f, 4000.0f, 12000.0f };
            static constexpr const char* gridLbl[5] { "60", "250", "1k", "4k", "12k" };
            for (int i = 0; i < 5; ++i)
            {
                const float gx = freqToX (gridHz[i]);
                g.setColour (state.muted.withAlpha (state.darkTheme ? 0.16f : 0.22f));
                g.drawVerticalLine (juce::roundToInt (gx), y0 + 2.0f, botY - 12.0f);
                g.setColour (state.muted.withAlpha (0.55f));
                g.drawText (gridLbl[i], juce::Rectangle<int> (juce::roundToInt (gx) - 14, juce::roundToInt (botY) - 12, 28, 11),
                            juce::Justification::centred, false);
            }
            const float dash[2] { 4.0f, 4.0f };
            g.setColour (state.muted.withAlpha (0.38f));
            g.drawDashedLine (juce::Line<float> (x0, midY, area.getRight(), midY), dash, 2, 1.0f);

            // Target color palette
            static constexpr juce::uint32 targetCols[8] {
                0xfffacc15u, // Reference (gold)
                0xfff472b6u, // Pink
                0xffd97706u, // Brown
                0xffe2e8f0u, // White
                0xff38bdf8u, // Blue
                0xfffb923cu, // Orange
                0xff4ade80u, // Green
                0xff94a3b8u  // Gray
            };
            const int tgtIdx = juce::jlimit (0, 7, state.autoEqTarget);
            const juce::Colour tgtCol (targetCols[tgtIdx]);

            // 2. Smooth 32-band input spectrum fill (live when active, subtle preview when idle)
            bool hasLive = false;
            for (float v : state.autoEqInputDb)
                if (v > -84.0f)
                    hasLive = true;
            const bool useLive = hasLive && (state.autoEqAmount01 > 0.001f || state.autoEqLearning);

            auto makeSmoothPath = [] (const std::array<juce::Point<float>, 32>& pts, bool closed, float closeY)
            {
                juce::Path p;
                if (closed)
                {
                    p.startNewSubPath (pts[0].x, closeY);
                    p.lineTo (pts[0]);
                }
                else
                {
                    p.startNewSubPath (pts[0]);
                }
                for (std::size_t i = 1; i < 31; ++i)
                    p.quadraticTo (pts[i], (pts[i] + pts[i + 1]) * 0.5f);
                p.lineTo (pts[31]);
                if (closed)
                {
                    p.lineTo (pts[31].x, closeY);
                    p.closeSubPath();
                }
                return p;
            };

            std::array<juce::Point<float>, 32> inPts {};
            std::array<juce::Point<float>, 32> tgtPts {};
            std::array<juce::Point<float>, 32> eqPts {};

            const float plotBot = botY - 14.0f;
            const float plotH = juce::jmax (16.0f, plotBot - y0 - 6.0f);
            const float plotMid = y0 + 4.0f + plotH * 0.5f;
            const float rangeSpan = juce::jmax (6.0f, state.autoEqMaxRangeDb * 1.35f);

            // Compute displayed target curve directly from MasterAutoEq formula when idle/non-custom
            float rawTgtMean = 0.0f;
            std::array<float, 32> rawTgt {};
            const bool useSnapTgt = useLive || (tgtIdx == 0 && state.autoEqHasCustomRef);
            for (std::size_t b = 0; b < 32; ++b)
            {
                const float u = static_cast<float> (b) / 31.0f;
                const float fc = 30.0f * std::pow (600.0f, u);
                if (useSnapTgt)
                {
                    rawTgt[b] = state.autoEqTargetDb[b];
                }
                else
                {
                    const float modeDb = j37dsp::MasterAutoEq::computeNoiseTargetDb (
                        static_cast<j37dsp::MasterAutoEq::TargetMode> (tgtIdx), fc);
                    rawTgt[b] = modeDb + state.autoEqTiltDb * (std::log2 (fc / 1000.0f) / 3.0f);
                }
                rawTgtMean += rawTgt[b];
            }
            if (! useSnapTgt)
                rawTgtMean /= 32.0f;
            else
                rawTgtMean = 0.0f;

            for (std::size_t b = 0; b < 32; ++b)
            {
                const float u = static_cast<float> (b) / 31.0f;
                const float px = x0 + u * w;

                // Input spectrum contour
                const float inNorm = useLive
                                         ? juce::jlimit (0.02f, 0.96f, (state.autoEqInputDb[b] + 76.0f) / 70.0f)
                                         : (0.18f + 0.24f * std::sin (u * juce::MathConstants<float>::pi)
                                            * (0.82f + 0.18f * std::cos (u * 8.0f)));
                inPts[b] = { px, plotBot - inNorm * plotH * 0.90f };

                // Target curve (centered around plotMid, +/-14 dB full span)
                const float tDb = juce::jlimit (-16.0f, 16.0f, rawTgt[b] - rawTgtMean);
                tgtPts[b] = { px, plotMid - (tDb / 18.0f) * (plotH * 0.44f) };

                // Live EQ correction curve (centered around plotMid)
                const float eqDb = useLive ? juce::jlimit (-rangeSpan, rangeSpan, state.autoEqEqDb[b]) : 0.0f;
                eqPts[b] = { px, plotMid - (eqDb / rangeSpan) * (plotH * 0.44f) };
            }

            // Paint input spectrum backdrop
            const auto inPath = makeSmoothPath (inPts, true, plotBot);
            juce::ColourGradient inGrad (state.accent.withAlpha (state.darkTheme ? 0.18f : 0.14f), x0, y0,
                                         state.accent.withAlpha (0.01f), x0, plotBot, false);
            g.setGradientFill (inGrad);
            g.fillPath (inPath);

            // Paint color-coded target curve (soft glow + crisp dashed stroke)
            const auto tgtPath = makeSmoothPath (tgtPts, false, plotMid);
            g.setColour (tgtCol.withAlpha (0.28f));
            g.strokePath (tgtPath, juce::PathStrokeType (4.5f, juce::PathStrokeType::curved,
                                                         juce::PathStrokeType::rounded));
            g.setColour (tgtCol.withAlpha (0.92f));
            g.strokePath (tgtPath, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved,
                                                         juce::PathStrokeType::rounded));

            // Paint live EQ correction curve with positive/negative translucent fill
            if (useLive && ! state.autoEqLearning)
            {
                const auto eqFill = makeSmoothPath (eqPts, true, plotMid);
                g.setColour (juce::Colour (0xff22d3ee).withAlpha (0.22f));
                g.fillPath (eqFill);
                const auto eqLine = makeSmoothPath (eqPts, false, plotMid);
                g.setColour (juce::Colour (0xff67e8f9).withAlpha (0.95f));
                g.strokePath (eqLine, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                            juce::PathStrokeType::rounded));
            }

            // Centered status pill only while actively learning a reference
            if (state.autoEqLearning)
            {
                const auto pill = juce::Rectangle<float> (area.getCentreX() - 48.0f, y0 + 6.0f, 96.0f, 18.0f);
                const juce::Colour learnCol (0xfffacc15u);
                g.setColour (learnCol.withAlpha (0.26f));
                g.fillRoundedRectangle (pill, 4.0f);
                g.setColour (learnCol.withAlpha (0.85f));
                g.drawRoundedRectangle (pill, 4.0f, 1.0f);
                g.setColour (juce::Colour (0xfffef9c3u));
                g.setFont (j37panel::panelFont (9.0f, juce::Font::bold));
                g.drawText ("LEARNING REF", pill.toNearestInt(), juce::Justification::centred, false);
            }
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
        float vinylAngleRad = 0.22f;
        float animPhaseSec = 0.0f;

        // Smoothed AUTOTUNE visual readout & scrolling pitch trace
        float displayCents = 0.0f;
        float displayAtConf = 0.0f;
        float atHoldSec = 0.0f;
        juce::String heldAtNote { "--" };
        juce::String heldAtTarget {};
        float heldAtHz = 0.0f;
        int heldAtPitchClass = -1;
        int heldAtTargetClass = -1;
        std::array<float, 64> pitchTraceCents {};
        std::array<float, 64> pitchTraceValid {};
        int pitchTraceWrite = 0;
        float pitchTraceAccum = 0.0f;

        // Smoothed SUBFUND visual readout
        float displaySubHz = 0.0f;
        float displaySubConf = 0.0f;
        float subHoldSec = 0.0f;
        juce::String heldSubNote { "--" };
    };
}
