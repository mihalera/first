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
#include "DSP/MultibandDynamics.h"
#include "Graph/ChainModel.h"
#include "GUI/Hardware3DLayout.h"
#include "GUI/PanelAssets.h"
#include "GUI/PanelPaint.h"
#include "ScaleDegrees.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace mibox::ui
{
    struct ModuleStageState
    {
        mibox::ModuleKind kind = mibox::ModuleKind::tape;
        int subView = 0;
        bool bypassed = false;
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
        std::array<float, 6> compBandInputDb { -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f };
        j37dsp::MultibandDynamics::ExtendedConfig compMbConfig {};
        int compMbSelectedBand = 0;
        bool compMbLinkAll = false;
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

        // Direct-manipulation metadata
        int insertInstance = 1;
        float compMakeupDb = 0.0f;
        float compPeakRedPct = 0.0f;
        int compFetRatioIdx = 0;
        int compBusRatioIdx = 1;
        float antiResDepth01 = 0.0f;
        juce::String fxPrimaryParamId;
        juce::String fxSecondaryParamId;
        float fxSecondaryAmount = 0.0f;
    };

    class ModuleVisualStage final : public juce::Component
    {
    public:
        std::function<void (const juce::String&)> onBeginGesture;
        std::function<void (const juce::String&, float)> onSetParam;
        std::function<void (const juce::String&)> onEndGesture;
        std::function<void (const juce::String&)> onResetParam;
        std::function<float (const juce::String&, float)> onReadParam;
        std::function<void (int instance, const j37dsp::MultibandDynamics::ExtendedConfig& cfg,
                            int selectedBand, bool linkAll)> onMultibandConfigChanged;
        std::function<void ()> onToggleBypass;

        ModuleVisualStage()
        {
            setInterceptsMouseClicks (true, false);
            state.spectrumDb.fill (-90.0f);
        }

        ~ModuleVisualStage() override
        {
            endActiveDrag();
        }

        void tickAnimation (float dtSec, bool reducedMotion)
        {
            if (reducedMotion || state.bypassed || dtSec <= 0.0f || dtSec > 0.25f)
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
                     || state.kind == mibox::ModuleKind::satTransistor
                     || state.kind == mibox::ModuleKind::satGlass)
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
                           || (state.bypassed != next.bypassed)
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
                if (std::abs (state.compBandGrDb[i] - next.compBandGrDb[i]) > 0.08f
                    || std::abs (state.compBandInputDb[i] - next.compBandInputDb[i]) > 0.25f)
                    changed = true;
            if (! changed && (state.compMbSelectedBand != next.compMbSelectedBand
                              || state.compMbLinkAll != next.compMbLinkAll
                              || state.compMbConfig.mb.numBands != next.compMbConfig.mb.numBands
                              || state.compMbConfig.mb.customPerBand != next.compMbConfig.mb.customPerBand
                              || state.compMbConfig.ott.numBands != next.compMbConfig.ott.numBands))
                changed = true;
            if (! changed && state.kind == mibox::ModuleKind::insertComp && state.compMode >= 6)
            {
                for (std::size_t k = 0; ! changed && k < 5; ++k)
                    if (std::abs (state.compMbConfig.mb.crossoversHz[k] - next.compMbConfig.mb.crossoversHz[k]) > 0.2f)
                        changed = true;
                for (std::size_t b = 0; ! changed && b < 6; ++b)
                {
                    const auto& a = state.compMbConfig.mb.bands[b];
                    const auto& c = next.compMbConfig.mb.bands[b];
                    if (a.bypass != c.bypass || a.solo != c.solo || a.midSide != c.midSide
                        || std::abs (a.thresholdDb - c.thresholdDb) > 0.05f
                        || std::abs (a.makeupDb - c.makeupDb) > 0.05f
                        || std::abs (a.ratio - c.ratio) > 0.05f
                        || std::abs (a.rangeDb - c.rangeDb) > 0.05f
                        || std::abs (a.upward01 - c.upward01) > 0.005f)
                        changed = true;
                }
                for (std::size_t k = 0; ! changed && k < 5; ++k)
                    if (std::abs (state.compMbConfig.ott.crossoversHz[k] - next.compMbConfig.ott.crossoversHz[k]) > 0.2f)
                        changed = true;
                for (std::size_t b = 0; ! changed && b < 6; ++b)
                {
                    const auto& a = state.compMbConfig.ott.bands[b];
                    const auto& c = next.compMbConfig.ott.bands[b];
                    if (a.bypass != c.bypass || a.solo != c.solo
                        || std::abs (a.downThreshDb - c.downThreshDb) > 0.05f
                        || std::abs (a.upThreshDb - c.upThreshDb) > 0.05f
                        || std::abs (a.gainDb - c.gainDb) > 0.05f)
                        changed = true;
                }
            }
            for (std::size_t i = 0; ! changed && i < 8; ++i)
                if (std::abs (state.unmaskBandCutsDb[i] - next.unmaskBandCutsDb[i]) > 0.08f)
                    changed = true;

            if (state.kind != next.kind || state.subView != next.subView
                || (state.kind == mibox::ModuleKind::insertComp && state.compMode != next.compMode))
            {
                endActiveDrag();
                hoveredHotspotIdx = -1;
                mbDragKind = MbDragKind::none;
                mbHoverTag = {};
                activeHintText = {};
                setMouseCursor (juce::MouseCursor::NormalCursor);
            }

            state = next;
            if (changed)
                repaint();
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            if (dragActive || mbDragKind != MbDragKind::none)
                return;

            const auto pos = e.position;
            const auto bounds = getLocalBounds().toFloat();
            const auto frame = bounds.reduced (0.5f);
            const auto plot = frame.reduced (12.0f, 10.0f);

            if (isMbOrOttActive())
            {
                handleMbOttHover (plot, pos);
                return;
            }

            const auto hotspots = buildHotspots (frame, plot);
            const int hit = findHotspotAt (hotspots, pos);
            if (hit != hoveredHotspotIdx)
            {
                hoveredHotspotIdx = hit;
                if (hit >= 0)
                {
                    const auto& hs = hotspots[static_cast<std::size_t> (hit)];
                    setMouseCursor (hs.cursor);
                    activeHintText = hs.label;
                }
                else
                {
                    setMouseCursor (juce::MouseCursor::NormalCursor);
                    activeHintText = {};
                }
                repaint();
            }
        }

        void mouseExit (const juce::MouseEvent&) override
        {
            if (dragActive || mbDragKind != MbDragKind::none)
                return;
            if (hoveredHotspotIdx >= 0 || activeHintText.isNotEmpty() || mbHoverTag.isNotEmpty())
            {
                hoveredHotspotIdx = -1;
                mbHoverTag = {};
                activeHintText = {};
                setMouseCursor (juce::MouseCursor::NormalCursor);
                repaint();
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            endActiveDrag();
            const auto bounds = getLocalBounds().toFloat();
            const auto frame = bounds.reduced (0.5f);
            const auto plot = frame.reduced (12.0f, 10.0f);

            if (isMbOrOttActive())
            {
                handleMbOttMouseDown (plot, e);
                return;
            }

            const auto hotspots = buildHotspots (frame, plot);
            const int hit = findHotspotAt (hotspots, e.position);
            if (hit < 0)
                return;

            const auto hs = hotspots[static_cast<std::size_t> (hit)];
            hoveredHotspotIdx = hit;

            if (e.mods.isPopupMenu() && hs.rightClickParam.isNotEmpty() && hs.rightClickCount >= 2)
            {
                applyCycle (hs.rightClickParam, hs.rightClickCount, false);
                activeHintText = hs.label;
                repaint();
                return;
            }

            if (hs.mode == HotspotMode::clickBypass)
            {
                if (onToggleBypass)
                    onToggleBypass();
                activeHintText = state.bypassed ? "POWER: OFF" : "POWER: ON";
                repaint();
                return;
            }
            if (hs.mode == HotspotMode::clickToggle)
            {
                if (e.mods.isPopupMenu() && hs.rightClickParam.isNotEmpty())
                    applyCycle (hs.rightClickParam, hs.rightClickCount, false);
                else
                    applyCycle (hs.paramX, 2, false);
                activeHintText = hs.label;
                repaint();
                return;
            }
            if (hs.mode == HotspotMode::clickCycle)
            {
                if (e.mods.isPopupMenu() && hs.rightClickParam.isNotEmpty())
                    applyCycle (hs.rightClickParam, hs.rightClickCount, false);
                else
                    applyCycle (hs.paramX, juce::jmax (2, hs.cycleCount), e.mods.isPopupMenu());
                activeHintText = hs.label;
                repaint();
                return;
            }
            if (hs.mode == HotspotMode::clickSetValue)
            {
                beginGesture (hs.paramX);
                setParam (hs.paramX, hs.clickValue);
                endGesture (hs.paramX);
                activeHintText = hs.label;
                repaint();
                return;
            }

            // Drag or clickOrDragY
            dragActive = true;
            dragMoved = false;
            dragHotspot = hs;
            dragHotspotIdx = hit;
            dragStartPos = e.position;
            dragStartX = hs.paramX.isNotEmpty() ? readParam (hs.paramX, 0.0f) : 0.0f;
            dragStartY = hs.paramY.isNotEmpty() ? readParam (hs.paramY, 0.0f) : 0.0f;
            setMouseCursor (hs.cursor);

            if (hs.mode != HotspotMode::clickOrDragY)
            {
                beginDragGestures (hs);
                if (hs.absoluteX || hs.absoluteY)
                    applyDragAt (e.position, e.mods.isShiftDown());
                else
                    activeHintText = formatLiveHint (hs);
                repaint();
            }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (mbDragKind != MbDragKind::none)
            {
                const auto plot = getLocalBounds().toFloat().reduced (0.5f).reduced (12.0f, 10.0f);
                handleMbOttMouseDrag (plot, e);
                return;
            }

            if (! dragActive)
                return;

            if (! dragMoved)
            {
                const float dragDeadzone = (dragHotspot.mode == HotspotMode::clickOrDragY) ? 8.0f : 4.0f;
                if (e.position.getDistanceFrom (dragStartPos) <= dragDeadzone)
                    return;
                dragMoved = true;
                if (dragHotspot.mode == HotspotMode::clickOrDragY)
                    beginDragGestures (dragHotspot);
            }

            applyDragAt (e.position, e.mods.isShiftDown());
            repaint();
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (mbDragKind != MbDragKind::none)
            {
                handleMbOttMouseUp (e);
                return;
            }

            if (! dragActive)
                return;

            const auto hs = dragHotspot;
            const bool wasMoved = dragMoved;
            endActiveDrag();

            if (! wasMoved && hs.mode == HotspotMode::clickOrDragY)
            {
                if (e.mods.isPopupMenu() && hs.rightClickParam.isNotEmpty() && hs.rightClickCount >= 2)
                {
                    applyCycle (hs.rightClickParam, hs.rightClickCount, false);
                }
                else if (hs.clickParam.isNotEmpty())
                {
                    if (hs.cycleCount >= 2)
                        applyCycle (hs.clickParam, hs.cycleCount, e.mods.isPopupMenu());
                    else
                    {
                        const float cur = readParam (hs.clickParam, 0.0f);
                        const float next = (hs.clickParam == "cabinet")
                                               ? hs.clickValue
                                               : ((cur > 0.1f) ? 0.0f : hs.clickValue);
                        beginGesture (hs.clickParam);
                        setParam (hs.clickParam, next);
                        endGesture (hs.clickParam);
                    }
                }
            }

            const auto bounds = getLocalBounds().toFloat();
            const auto frame = bounds.reduced (0.5f);
            const auto plot = frame.reduced (12.0f, 10.0f);
            const auto hotspots = buildHotspots (frame, plot);
            hoveredHotspotIdx = findHotspotAt (hotspots, e.position);
            if (hoveredHotspotIdx >= 0)
            {
                const auto& curHs = hotspots[static_cast<std::size_t> (hoveredHotspotIdx)];
                setMouseCursor (curHs.cursor);
                activeHintText = curHs.label;
            }
            else
            {
                setMouseCursor (juce::MouseCursor::NormalCursor);
                activeHintText = {};
            }
            repaint();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            endActiveDrag();
            const auto bounds = getLocalBounds().toFloat();
            const auto frame = bounds.reduced (0.5f);
            const auto plot = frame.reduced (12.0f, 10.0f);

            if (isMbOrOttActive())
            {
                handleMbOttDoubleClick (plot, e);
                return;
            }

            const auto hotspots = buildHotspots (frame, plot);
            const int hit = findHotspotAt (hotspots, e.position);
            if (hit < 0)
                return;

            const auto& hs = hotspots[static_cast<std::size_t> (hit)];
            if (hs.mode == HotspotMode::clickToggle || hs.mode == HotspotMode::clickCycle
                || hs.mode == HotspotMode::clickSetValue || hs.mode == HotspotMode::clickOrDragY
                || hs.mode == HotspotMode::clickBypass)
                return;

            if (hs.paramX.isNotEmpty())
                resetParam (hs.paramX);
            if (hs.paramY.isNotEmpty() && hs.paramY != hs.paramX)
                resetParam (hs.paramY);
            activeHintText = hs.label + " (RESET)";
            repaint();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            if (std::abs (wheel.deltaY) < 1.0e-4f)
                return;

            const auto bounds = getLocalBounds().toFloat();
            const auto frame = bounds.reduced (0.5f);
            const auto plot = frame.reduced (12.0f, 10.0f);

            if (isMbOrOttActive())
            {
                handleMbOttWheel (plot, e, wheel.deltaY);
                return;
            }

            const auto hotspots = buildHotspots (frame, plot);
            const int hit = findHotspotAt (hotspots, e.position);
            if (hit < 0)
                return;

            const auto& hs = hotspots[static_cast<std::size_t> (hit)];
            const juce::String target = hs.wheelParam.isNotEmpty() ? hs.wheelParam
                                      : (hs.paramY.isNotEmpty() ? hs.paramY : hs.paramX);
            if (target.isEmpty())
                return;

            const float dir = wheel.deltaY > 0.0f ? 1.0f : -1.0f;
            if (hs.wheelCycleCount >= 2 && hs.wheelParam.isNotEmpty())
            {
                applyCycle (hs.wheelParam, hs.wheelCycleCount, dir < 0.0f);
                activeHintText = hs.label;
                repaint();
                return;
            }

            const float minV = hs.wheelParam.isNotEmpty() ? hs.wheelMin
                               : (hs.paramY.isNotEmpty() ? hs.minY : hs.minX);
            const float maxV = hs.wheelParam.isNotEmpty() ? hs.wheelMax
                               : (hs.paramY.isNotEmpty() ? hs.maxY : hs.maxX);
            const float step = (hs.wheelParam.isNotEmpty() && hs.wheelStep > 0.0f)
                                   ? hs.wheelStep
                                   : ((maxV - minV) * 0.04f);
            const float fine = e.mods.isShiftDown() ? 0.25f : 1.0f;
            const float cur = readParam (target, minV);
            const float next = juce::jlimit (minV, maxV, cur + dir * step * fine);
            beginGesture (target);
            setParam (target, next);
            endGesture (target);
            activeHintText = target.toUpperCase().replaceCharacter ('_', ' ') + " "
                             + formatNumber (next, hs.wheelUnit);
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
                                            || state.kind == mibox::ModuleKind::satFold
                                            || state.kind == mibox::ModuleKind::satGlass
                                            || state.kind == mibox::ModuleKind::satDigital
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
            paintInteractionOverlay (g, frame, plot);

            if (! is3DHardwareStage)
            {
                if (state.bypassed)
                {
                    g.setColour (state.darkTheme ? juce::Colour (0x62080b10) : juce::Colour (0x5cf2efe9));
                    g.fillRoundedRectangle (frame, 8.0f);
                    const auto badge = juce::Rectangle<float> (
                        frame.getCentreX() - 38.0f, frame.getBottom() - 24.0f, 76.0f, 17.0f);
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

        static void drawDarkUnlitJewel (juce::Graphics& g,
                                        const juce::Rectangle<float>& dst,
                                        float u, float v, float radiusNorm)
        {
            const float px = dst.getX() + u * dst.getWidth();
            const float py = dst.getY() + v * dst.getHeight();
            const float r = juce::jmax (3.5f, dst.getWidth() * radiusNorm);
            juce::ColourGradient dg (juce::Colour (0xff272b33), px - r * 0.25f, py - r * 0.25f,
                                     juce::Colour (0xff0b0d11), px + r, py + r, true);
            g.setGradientFill (dg);
            g.fillEllipse (px - r, py - r, r * 2.0f, r * 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.16f));
            g.drawEllipse (px - r, py - r, r * 2.0f, r * 2.0f, 0.8f);
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.fillEllipse (px - r * 0.42f, py - r * 0.46f, r * 0.38f, r * 0.26f);
        }

        static void drawToggleLeverDown (juce::Graphics& g,
                                         const juce::Rectangle<float>& dst,
                                         float u, float v, juce::Colour metalCol)
        {
            const float tx = dst.getX() + u * dst.getWidth();
            const float ty = dst.getY() + v * dst.getHeight();
            const float len = juce::jmax (8.0f, dst.getHeight() * 0.048f);
            const float sw = juce::jmax (2.2f, dst.getWidth() * 0.0046f);
            // Recessed collar + shadow
            g.setColour (juce::Colours::black.withAlpha (0.58f));
            g.fillEllipse (tx - sw * 1.6f, ty - sw * 1.2f, sw * 3.2f, sw * 2.4f);
            g.setColour (juce::Colours::black.withAlpha (0.42f));
            g.drawLine (tx + 0.8f, ty + 1.0f, tx + 0.8f, ty + len + 1.6f, sw * 1.25f);
            // Lever angled down (OFF)
            g.setColour (metalCol);
            g.drawLine (tx, ty, tx, ty + len, sw);
            g.setColour (metalCol.brighter (0.45f));
            g.fillEllipse (tx - sw * 0.85f, ty + len - sw * 0.7f, sw * 1.7f, sw * 1.7f);
        }

        static void drawPowerOffBadge (juce::Graphics& g, const juce::Rectangle<float>& artDst)
        {
            const auto badge = juce::Rectangle<float> (
                artDst.getX() + 10.0f, artDst.getBottom() - 22.0f, 76.0f, 16.0f);
            g.setColour (juce::Colour (0xcc0b0e13));
            g.fillRoundedRectangle (badge, 4.0f);
            g.setColour (juce::Colour (0x66ef4444));
            g.drawRoundedRectangle (badge, 4.0f, 0.9f);
            g.setColour (juce::Colour (0xff525866));
            g.fillEllipse (badge.getX() + 6.0f, badge.getCentreY() - 2.5f, 5.0f, 5.0f);
            g.setColour (juce::Colours::white.withAlpha (0.76f));
            g.setFont (j37panel::numericFont (8.2f, juce::Font::bold));
            g.drawText ("POWER OFF", badge.withTrimmedLeft (13.0f).toNearestInt(),
                        juce::Justification::centred, false);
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
            else if (state.kind == mibox::ModuleKind::satFold)
                extraSlot = "fold_3d_themes_png";
            else if (state.kind == mibox::ModuleKind::satGlass)
                extraSlot = "glass_3d_themes_png";
            else if (state.kind == mibox::ModuleKind::satDigital)
                extraSlot = "digital_3d_themes_png";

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
            const bool poweredOff = state.bypassed;
            const float level01 = poweredOff ? 0.0f : juce::jlimit (0.0f, 1.0f, (state.outputDb + 42.0f) / 42.0f);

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
                g.setOpacity (poweredOff ? 0.74f : 1.0f);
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
                    g.setOpacity (1.0f);
                    const float vuBase = poweredOff ? 0.0f : juce::jlimit (0.0f, 1.0f, level01 * 0.72f + state.drive * 0.28f);
                    drawLiveVuNeedle (g, artDst, hw::kXfmrVus[0], poweredOff ? 0.0f : vuBase * (0.94f + 0.04f * std::sin (animPhaseSec * 2.3f)));
                    drawLiveVuNeedle (g, artDst, hw::kXfmrVus[1], poweredOff ? 0.0f : vuBase * (0.98f - 0.04f * std::sin (animPhaseSec * 2.3f)));
                    if (poweredOff)
                        drawToggleLeverDown (g, artDst, 0.440f, 0.688f, juce::Colour (0xffc8b07a));
                }
                else if (state.kind == mibox::ModuleKind::satTransistor)
                {
                    const auto mdlAtlas = j37panel::assets::cachedImage ("transistor_3d_models_png");
                    if (mdlAtlas.isValid() && state.hwModelIndex >= 0 && state.hwModelIndex < 4)
                        g.drawImage (mdlAtlas, dstX, dstY, dstW, dstH,
                                     state.hwModelIndex * hw::kExtraHwTileW, 0,
                                     hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                    g.setOpacity (1.0f);
                    if (poweredOff)
                    {
                        drawDarkUnlitJewel (g, artDst, hw::kTransistorJewel.x, hw::kTransistorJewel.y, 0.017f);
                    }
                    else
                    {
                        const float heat = (state.hwModelIndex < 4)
                                               ? juce::jlimit (0.18f, 1.0f, 0.25f + state.drive * 0.45f + level01 * 0.30f)
                                               : 0.04f;
                        drawJewelGlow (g, artDst, hw::kTransistorJewel, juce::Colour (0xffff3b1f), heat, 0.022f);
                    }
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
                    const auto togAtlas = j37panel::assets::cachedImage ("preamp_3d_toggles_png");
                    if (togAtlas.isValid())
                    {
                        if (! poweredOff && state.drive > 0.08f)
                            g.drawImage (togAtlas, dstX, dstY, dstW, dstH,
                                         0 * hw::kExtraHwTileW, 0, hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                        if (state.preampDistortion > 0.05f)
                            g.drawImage (togAtlas, dstX, dstY, dstW, dstH,
                                         1 * hw::kExtraHwTileW, 0, hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                        if (state.preampDistortion > 0.50f)
                            g.drawImage (togAtlas, dstX, dstY, dstW, dstH,
                                         2 * hw::kExtraHwTileW, 0, hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                    }
                    g.setOpacity (1.0f);
                    const float vuPre = poweredOff ? 0.0f : juce::jlimit (0.0f, 1.0f, level01 * 0.62f + state.drive * 0.42f);
                    drawLiveVuNeedle (g, artDst, hw::kPreampVu, vuPre);
                    if (poweredOff)
                    {
                        drawDarkUnlitJewel (g, artDst, hw::kPreampLeds[0].x, hw::kPreampLeds[0].y, 0.011f);
                        drawDarkUnlitJewel (g, artDst, hw::kPreampLeds[1].x, hw::kPreampLeds[1].y, 0.011f);
                        drawDarkUnlitJewel (g, artDst, hw::kPreampLeds[2].x, hw::kPreampLeds[2].y, 0.011f);
                        drawToggleLeverDown (g, artDst, 0.426f, 0.580f, juce::Colour (0xffc0c6ce));
                    }
                    else
                    {
                        drawJewelGlow (g, artDst, hw::kPreampLeds[0], juce::Colour (0xffef4444), 0.35f + state.drive * 0.60f, 0.014f);
                        drawJewelGlow (g, artDst, hw::kPreampLeds[1], juce::Colour (0xfff59e0b), 0.12f + state.preampDistortion * 0.85f, 0.014f);
                        drawJewelGlow (g, artDst, hw::kPreampLeds[2], juce::Colour (0xffef4444), vuPre > 0.78f ? 0.92f : 0.08f, 0.014f);
                    }
                }
                else if (state.kind == mibox::ModuleKind::satFold)
                {
                    const auto stAtlas = j37panel::assets::cachedImage ("fold_3d_states_png");
                    if (stAtlas.isValid())
                    {
                        const int cableTile = (state.drive < 0.30f) ? 0 : (state.drive < 0.68f ? 1 : 2);
                        g.drawImage (stAtlas, dstX, dstY, dstW, dstH,
                                     cableTile * hw::kExtraHwTileW, 0, hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                        if (std::abs (state.bias) > 0.25f)
                            g.drawImage (stAtlas, dstX, dstY, dstW, dstH,
                                         3 * hw::kExtraHwTileW, 0, hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                    }
                    g.setOpacity (1.0f);
                    if (poweredOff)
                    {
                        // Extinguish green CRT scope display to dark unlit glass
                        juce::Path crt;
                        crt.startNewSubPath (artDst.getX() + 0.499f * artDst.getWidth(), artDst.getY() + 0.568f * artDst.getHeight());
                        crt.lineTo (artDst.getX() + 0.586f * artDst.getWidth(), artDst.getY() + 0.584f * artDst.getHeight());
                        crt.lineTo (artDst.getX() + 0.586f * artDst.getWidth(), artDst.getY() + 0.674f * artDst.getHeight());
                        crt.lineTo (artDst.getX() + 0.499f * artDst.getWidth(), artDst.getY() + 0.654f * artDst.getHeight());
                        crt.closeSubPath();
                        g.setColour (juce::Colour (0xeb0d1216));
                        g.fillPath (crt);
                        g.setColour (juce::Colours::white.withAlpha (0.08f));
                        g.strokePath (crt, juce::PathStrokeType (1.0f));
                        drawDarkUnlitJewel (g, artDst, hw::kFoldLeds[0].x, hw::kFoldLeds[0].y, 0.008f);
                        drawDarkUnlitJewel (g, artDst, hw::kFoldLeds[1].x, hw::kFoldLeds[1].y, 0.008f);
                        drawDarkUnlitJewel (g, artDst, hw::kFoldLeds[2].x, hw::kFoldLeds[2].y, 0.008f);
                    }
                    else
                    {
                        drawJewelGlow (g, artDst, hw::kFoldLeds[0], juce::Colour (0xffef4444), 0.25f + state.drive * 0.72f, 0.014f);
                        drawJewelGlow (g, artDst, hw::kFoldLeds[1], juce::Colour (0xff38bdf8), 0.20f + std::abs (state.bias) * 0.75f, 0.014f);
                        drawJewelGlow (g, artDst, hw::kFoldLeds[2], juce::Colour (0xfff59e0b), 0.18f + state.tone * 0.78f, 0.014f);
                    }
                }
                else if (state.kind == mibox::ModuleKind::satGlass)
                {
                    g.setOpacity (1.0f);
                    if (poweredOff)
                    {
                        drawDarkUnlitJewel (g, artDst, hw::kGlassPilot.x, hw::kGlassPilot.y, 0.013f);
                    }
                    else
                    {
                        const auto ggAtlas = j37panel::assets::cachedImage ("glass_3d_glow_png");
                        if (ggAtlas.isValid())
                        {
                            const int gIdx = (state.tone > 0.60f) ? 0 : (state.tone < 0.40f ? 2 : 1);
                            const float hot = std::pow (juce::jlimit (0.0f, 1.0f, state.drive), 0.85f);
                            const float breath = 0.03f * std::sin (animPhaseSec * 2.0f);
                            const float themeScale = state.darkTheme ? 1.0f : 0.82f;
                            const float gAlpha = juce::jlimit (0.16f, 1.0f, 0.22f + hot * 0.72f + level01 * 0.14f + breath) * themeScale;
                            g.setOpacity (gAlpha);
                            g.drawImage (ggAtlas, dstX, dstY, dstW, dstH,
                                         gIdx * hw::kExtraHwGlowW, 0, hw::kExtraHwGlowW, hw::kExtraHwGlowH, false);
                            if (hot > 0.24f)
                            {
                                g.setOpacity (juce::jlimit (0.0f, 0.80f, (hot - 0.24f) * 1.05f) * themeScale);
                                g.drawImage (ggAtlas, dstX - 2, dstY - 2, dstW + 4, dstH + 4,
                                             gIdx * hw::kExtraHwGlowW, 0, hw::kExtraHwGlowW, hw::kExtraHwGlowH, false);
                            }
                            g.setOpacity (1.0f);
                        }
                        const juce::Colour pCol = (state.tone > 0.60f) ? juce::Colour (0xff38bdf8)
                                                  : (state.tone < 0.40f ? juce::Colour (0xffe879f9) : juce::Colour (0xfffde68a));
                        drawJewelGlow (g, artDst, hw::kGlassPilot, pCol, 0.35f + state.drive * 0.62f, 0.018f);
                    }
                }
                else if (state.kind == mibox::ModuleKind::satDigital)
                {
                    const auto dmAtlas = j37panel::assets::cachedImage ("digital_3d_models_png");
                    const int dIdx = juce::jlimit (0, 4, state.hwModelIndex);
                    if (dmAtlas.isValid())
                        g.drawImage (dmAtlas, dstX, dstY, dstW, dstH,
                                     dIdx * hw::kExtraHwTileW, 0, hw::kExtraHwTileW, hw::kExtraHwTileH, false);
                    g.setOpacity (1.0f);
                    if (! poweredOff)
                    {
                        const int lit = juce::jlimit (1, 8, juce::roundToInt (1.0f + state.drive * 5.0f + level01 * 2.5f));
                        for (int li = 0; li < lit; ++li)
                        {
                            const juce::Colour lc = (li >= 6) ? juce::Colour (0xffef4444)
                                                    : (li >= 4 ? juce::Colour (0xfff59e0b)
                                                               : (dIdx == 4 ? juce::Colour (0xff22d3ee) : juce::Colour (0xff34d399)));
                            drawJewelGlow (g, artDst, hw::kDigitalLeds[static_cast<std::size_t> (li)], lc, 0.85f, 0.011f);
                        }
                    }
                    else
                    {
                        drawDarkUnlitJewel (g, artDst, 0.645f, 0.630f, 0.011f);
                    }
                }
                else if (state.kind == mibox::ModuleKind::diBox)
                {
                    const auto stAtlas = j37panel::assets::cachedImage ("dibox_3d_states_png");
                    if (stAtlas.isValid())
                    {
                        if (! poweredOff && state.drive > 0.01f)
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
                    g.setOpacity (1.0f);
                    if (poweredOff)
                    {
                        drawDarkUnlitJewel (g, artDst, hw::kDiBoxLeds[0].x, hw::kDiBoxLeds[0].y, 0.013f);
                        drawDarkUnlitJewel (g, artDst, hw::kDiBoxLeds[1].x, hw::kDiBoxLeds[1].y, 0.013f);
                    }
                    else
                    {
                        drawJewelGlow (g, artDst, hw::kDiBoxLeds[0], juce::Colour (0xff22c55e), state.drive > 0.01f ? 0.85f : 0.10f, 0.016f);
                        drawJewelGlow (g, artDst, hw::kDiBoxLeds[1], juce::Colour (0xfff59e0b),
                                       (state.diPad > 0 || state.diXfmr > 0.05f) ? 0.85f : 0.08f, 0.016f);
                    }
                }
                g.setOpacity (1.0f);
                if (poweredOff)
                    drawPowerOffBadge (g, artDst);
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
                g.setOpacity (poweredOff ? 0.72f : 1.0f);
                g.drawImage (chassisAtlas, dstX, dstY, dstW, dstH,
                             tCol * hw::kValveTileW, tRow * hw::kValveTileH,
                             hw::kValveTileW, hw::kValveTileH, false);

                // Layer 1b: Family-specific chassis hardware trim (Valve rails / Pentode RF collars / Triode dampers)
                const auto varAtlas = j37panel::assets::cachedImage ("valves_3d_variants_png");
                if (varAtlas.isValid())
                {
                    const int famIdx = (state.kind == mibox::ModuleKind::satValve) ? 0
                                       : (state.kind == mibox::ModuleKind::satPentode ? 1 : 2);
                    g.drawImage (varAtlas, dstX, dstY, dstW, dstH,
                                 famIdx * hw::kValveTileW, 0,
                                 hw::kValveTileW, hw::kValveTileH, false);
                }

                {
                    const int col = atlasIdx % hw::kValveCols;
                    const int row = atlasIdx / hw::kValveCols;

                    // Layer 2: Unique 5-tube 3/4-perspective Cycles render
                    g.drawImage (valvesAtlas, dstX, dstY, dstW, dstH,
                                 col * hw::kValveTileW, row * hw::kValveTileH,
                                 hw::kValveTileW, hw::kValveTileH, false);

                    // Layer 2b: Front-panel Bias Boost & Bright Presence switch overlays
                    if (varAtlas.isValid())
                    {
                        if (state.bias > 0.20f)
                            g.drawImage (varAtlas, dstX, dstY, dstW, dstH,
                                         3 * hw::kValveTileW, 0, hw::kValveTileW, hw::kValveTileH, false);
                        if (state.tone > 0.62f)
                            g.drawImage (varAtlas, dstX, dstY, dstW, dstH,
                                         4 * hw::kValveTileW, 0, hw::kValveTileW, hw::kValveTileH, false);
                    }
                    g.setOpacity (1.0f);

                    if (poweredOff)
                    {
                        drawDarkUnlitJewel (g, artDst, hw::kValvePilot.x, hw::kValvePilot.y, 0.015f);
                        drawToggleLeverDown (g, artDst, 0.252f, 0.680f, juce::Colour (0xffd4af65));
                        drawPowerOffBadge (g, artDst);
                    }
                    else
                    {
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
                }

                const float vuLvl = poweredOff ? 0.0f : juce::jlimit (0.0f, 1.0f, level01 * 0.70f + state.drive * 0.30f);
                drawLiveVuNeedle (g, artDst, hw::kValveVus[0], poweredOff ? 0.0f : vuLvl * (0.95f + 0.04f * std::sin (animPhaseSec * 2.0f)));
                drawLiveVuNeedle (g, artDst, hw::kValveVus[1], poweredOff ? 0.0f : vuLvl * (0.99f - 0.04f * std::sin (animPhaseSec * 2.0f)));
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
            const bool poweredOff = state.bypassed;
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.setOpacity (poweredOff ? 0.74f : 1.0f);
            g.drawImage (atlas, dstX, dstY, dstW, dstH,
                         tCol * hw::kExtraHwTileW, tRow * hw::kExtraHwTileH,
                         hw::kExtraHwTileW, hw::kExtraHwTileH, false);
            g.setOpacity (1.0f);

            const auto glowAtlas = j37panel::assets::cachedImage ("ampcab_3d_glow_png");
            const float hot = poweredOff ? 0.0f : std::pow (juce::jlimit (0.0f, 1.0f, state.ampDrive), 0.85f);
            const float themeScale = state.darkTheme ? 1.0f : 0.82f;
            const float level01 = poweredOff ? 0.0f : juce::jlimit (0.0f, 1.0f, (state.outputDb + 42.0f) / 42.0f);

            static constexpr std::array<hw::Pt2, 3> kAmpGlowCenters {{
                { 0.434f, 0.453f }, { 0.453f, 0.299f }, { 0.453f, 0.224f }
            }};
            static constexpr std::array<hw::Pt2, 3> kAmpPwrToggles {{
                { 0.659f, 0.625f }, { 0.606f, 0.405f }, { 0.585f, 0.305f }
            }};

            if (poweredOff)
            {
                const auto jPt = hw::kAmpCabJewels[static_cast<std::size_t> (rigIdx)];
                const float jRad = (rigIdx == 0) ? 0.015f : (rigIdx == 1 ? 0.012f : 0.010f);
                drawDarkUnlitJewel (g, dst, jPt.x, jPt.y, jRad);
                const auto tPt = kAmpPwrToggles[static_cast<std::size_t> (rigIdx)];
                drawToggleLeverDown (g, dst, tPt.x, tPt.y, juce::Colour (0xffc8cfd8));
                drawPowerOffBadge (g, dst);
            }
            else
            {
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

            const auto micsAtlas = j37panel::assets::cachedImage ("ampcab_3d_mics_png");
            if (micsAtlas.isValid())
            {
                int micIdx = -1;
                if (rigIdx == 2)
                    micIdx = (state.ampPresence >= 0.62f) ? 0 : (state.ampPresence < 0.35f ? 1 : 2);
                else if (rigIdx == 1 && state.ampPresence >= 0.20f)
                    micIdx = 3;
                if (micIdx >= 0)
                    g.drawImage (micsAtlas, dstX, dstY, dstW, dstH,
                                 micIdx * hw::kExtraHwTileW, 0,
                                 hw::kExtraHwTileW, hw::kExtraHwTileH, false);
            }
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
                const bool poweredOff = state.bypassed;
                g.setOpacity (poweredOff ? 0.74f : 1.0f);

                // Layer 1: Pure Cycles 3/4 turntable plinth + 3D strobe dots + pitch fader + bare slipmat
                g.drawImage (themesAtlas, dstX, dstY, dstW, dstH,
                             tCol * hw::kVinylTileW, tRow * hw::kVinylTileH,
                             hw::kVinylTileW, hw::kVinylTileH, false);

                // Layer 1b: Real 3D turntable drive overlay (Belt pulley/belt, Direct quartz hood, Idler brass rim)
                const auto drivesAtlas = j37panel::assets::cachedImage ("vinyl_3d_drives_png");
                if (drivesAtlas.isValid())
                {
                    const int drvIdx = juce::jlimit (0, 2, state.vinylTurntable);
                    g.drawImage (drivesAtlas, dstX, dstY, dstW, dstH,
                                 drvIdx * hw::kVinylTileW, 0,
                                 hw::kVinylTileW, hw::kVinylTileH, false);
                }

                // Layer 2: Real 3D Cycles holdout pressing (LP/45+spider/78/Worn/Dubplate/HalfSpeed)
                const int vType = juce::jlimit (0, hw::kVinylDiscCount - 1, state.vinylType);
                {
                    const auto discDst = juce::Rectangle<float> (
                        dst.getX() + hw::kVinylDiscRect.u0 * dw,
                        dst.getY() + hw::kVinylDiscRect.v0 * dh,
                        (hw::kVinylDiscRect.u1 - hw::kVinylDiscRect.u0) * dw,
                        (hw::kVinylDiscRect.v1 - hw::kVinylDiscRect.v0) * dh);
                    const float warpShiftY = poweredOff ? 0.0f : (std::sin (vinylAngleRad) * state.vinylWarp * dh * 0.008f);
                    g.drawImage (discsAtlas,
                                 juce::roundToInt (discDst.getX()),
                                 juce::roundToInt (discDst.getY() + warpShiftY),
                                 juce::roundToInt (discDst.getWidth()),
                                 juce::roundToInt (discDst.getHeight()),
                                 vType * hw::kVinylDiscW, 0,
                                 hw::kVinylDiscW, hw::kVinylDiscH, false);

                    // Layer 2b: 3D Record stabilizer clamp matching vinyl_generation (skip on 45 spider & HalfSpeed puck)
                    const auto clampsAtlas = j37panel::assets::cachedImage ("vinyl_3d_clamps_png");
                    if (clampsAtlas.isValid() && vType != 1 && vType != 5)
                    {
                        const int genIdx = juce::jlimit (0, 2, state.vinylGeneration);
                        g.drawImage (clampsAtlas,
                                     juce::roundToInt (discDst.getX()),
                                     juce::roundToInt (discDst.getY() + warpShiftY),
                                     juce::roundToInt (discDst.getWidth()),
                                     juce::roundToInt (discDst.getHeight()),
                                     genIdx * hw::kVinylDiscW, 0,
                                     hw::kVinylDiscW, hw::kVinylDiscH, false);
                    }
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
                g.setOpacity (1.0f);
                if (! poweredOff)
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
                if (! poweredOff)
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
                if (! poweredOff && state.vinylTurntable == 1)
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
                if (poweredOff)
                    drawPowerOffBadge (g, dst);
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

            if (state.kind == mibox::ModuleKind::insertComp && state.compMode == 6)
            {
                paintMultibandCompStage (g, plot);
                return;
            }
            if (state.kind == mibox::ModuleKind::insertComp && state.compMode == 7)
            {
                paintOttCompStage (g, plot);
                return;
            }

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
                { "\xc3\x98 L", state.utilInvertL },
                { "\xc3\x98 R", state.utilInvertR },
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
                g.drawText (juce::String::fromUTF8 (pills[i].name), r.toNearestInt(), juce::Justification::centred, false);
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
                g.setColour (state.darkTheme ? juce::Colour (0xffe0f2fe) : juce::Colour (0xff0c4a6e));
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
                g.setColour (state.darkTheme ? juce::Colour (0xfffef9c3u) : juce::Colour (0xff92400e));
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

        // Direct-manipulation interaction engine
        enum class HotspotMode
        {
            dragX,
            dragY,
            dragXY,
            clickToggle,
            clickCycle,
            clickSetValue,
            clickOrDragY,
            clickBypass
        };

        struct StageHotspot
        {
            HotspotMode mode = HotspotMode::dragXY;
            juce::Rectangle<float> hitRect;
            juce::Rectangle<float> mapRect;
            juce::Point<float> handlePos;
            bool drawHandle = false;
            bool isVerticalLineHandle = false;
            bool isHorizontalLineHandle = false;
            bool isCircularHover = false;

            juce::String paramX;
            float minX = 0.0f, maxX = 1.0f;
            bool logX = false;
            bool absoluteX = false;

            juce::String paramY;
            float minY = 0.0f, maxY = 1.0f;
            bool logY = false;
            bool absoluteY = false;
            bool invertY = true;

            juce::String clickParam;
            int cycleCount = 0;
            float clickValue = 1.0f;

            juce::String wheelParam;
            float wheelMin = 0.0f, wheelMax = 1.0f, wheelStep = 0.0f;
            int wheelCycleCount = 0;
            juce::String wheelUnit;

            juce::String rightClickParam;
            int rightClickCount = 0;

            juce::String autoEnableParam;

            juce::String label;
            juce::String unitX;
            juce::String unitY;
            juce::MouseCursor::StandardCursorType cursor = juce::MouseCursor::PointingHandCursor;
        };

        static float mapNormToRange (float t01, float minV, float maxV, bool isLog) noexcept
        {
            const float u = juce::jlimit (0.0f, 1.0f, t01);
            if (isLog && minV > 0.0f && maxV > minV)
                return minV * std::pow (maxV / minV, u);
            return minV + u * (maxV - minV);
        }

        static float mapRangeToNorm (float v, float minV, float maxV, bool isLog) noexcept
        {
            if (maxV <= minV)
                return 0.0f;
            const float c = juce::jlimit (minV, maxV, v);
            if (isLog && minV > 0.0f)
                return std::log (c / minV) / std::log (maxV / minV);
            return (c - minV) / (maxV - minV);
        }

        static juce::String formatNumber (float v, const juce::String& unit)
        {
            if (unit == "Hz")
                return v >= 1000.0f ? (juce::String (v * 0.001f, 2) + " kHz")
                                    : (juce::String (juce::roundToInt (v)) + " Hz");
            if (unit == "%01")
                return juce::String (juce::roundToInt (v * 100.0f)) + "%";
            if (unit == "%")
                return juce::String (juce::roundToInt (v)) + "%";
            if (unit == "dB")
                return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB";
            if (unit == "ms")
                return juce::String (juce::roundToInt (v)) + " ms";
            if (unit == "ct")
                return juce::String (juce::roundToInt (v)) + " ct";
            if (unit == ":1")
                return juce::String (v, 1) + ":1";
            if (unit == "Q")
                return "Q " + juce::String (v, 2);
            return juce::String (v, 2);
        }

        float readParam (const juce::String& id, float fallback) const
        {
            return onReadParam ? onReadParam (id, fallback) : fallback;
        }

        void beginGesture (const juce::String& id)
        {
            if (onBeginGesture && id.isNotEmpty())
                onBeginGesture (id);
        }

        void setParam (const juce::String& id, float val)
        {
            if (onSetParam && id.isNotEmpty())
                onSetParam (id, val);
        }

        void endGesture (const juce::String& id)
        {
            if (onEndGesture && id.isNotEmpty())
                onEndGesture (id);
        }

        void resetParam (const juce::String& id)
        {
            if (onResetParam && id.isNotEmpty())
                onResetParam (id);
        }

        void applyCycle (const juce::String& id, int count, bool backwards)
        {
            if (id.isEmpty() || count < 2)
                return;
            const int cur = static_cast<int> (std::lround (readParam (id, 0.0f)));
            const int delta = backwards ? -1 : 1;
            const int next = ((cur + delta) % count + count) % count;
            beginGesture (id);
            setParam (id, static_cast<float> (next));
            endGesture (id);
        }

        void beginDragGestures (const StageHotspot& hs)
        {
            activeGestureCount = 0;
            if (hs.autoEnableParam.isNotEmpty() && readParam (hs.autoEnableParam, 0.0f) < 0.5f)
            {
                beginGesture (hs.autoEnableParam);
                setParam (hs.autoEnableParam, 1.0f);
                endGesture (hs.autoEnableParam);
            }
            if (hs.paramX.isNotEmpty() && hs.mode != HotspotMode::dragY && hs.mode != HotspotMode::clickOrDragY)
            {
                beginGesture (hs.paramX);
                activeGestures[static_cast<std::size_t> (activeGestureCount++)] = hs.paramX;
            }
            if (hs.paramY.isNotEmpty() && hs.paramY != hs.paramX && hs.mode != HotspotMode::dragX)
            {
                beginGesture (hs.paramY);
                activeGestures[static_cast<std::size_t> (activeGestureCount++)] = hs.paramY;
            }
        }

        void endActiveDrag()
        {
            for (int i = 0; i < activeGestureCount; ++i)
                endGesture (activeGestures[static_cast<std::size_t> (i)]);
            activeGestureCount = 0;
            dragActive = false;
            dragMoved = false;
            dragHotspotIdx = -1;
        }

        void applyDragAt (juce::Point<float> pos, bool shiftFine)
        {
            const auto& hs = dragHotspot;
            const auto mr = hs.mapRect.isEmpty() ? getLocalBounds().toFloat() : hs.mapRect;
            const float fineScale = shiftFine ? 0.25f : 1.0f;

            if (hs.paramX.isNotEmpty() && hs.mode != HotspotMode::dragY && hs.mode != HotspotMode::clickOrDragY)
            {
                float val = dragStartX;
                if (hs.absoluteX && ! shiftFine)
                {
                    const float t = (pos.x - mr.getX()) / juce::jmax (1.0f, mr.getWidth());
                    val = mapNormToRange (t, hs.minX, hs.maxX, hs.logX);
                }
                else
                {
                    const float startT = mapRangeToNorm (dragStartX, hs.minX, hs.maxX, hs.logX);
                    const float dxNorm = ((pos.x - dragStartPos.x) / juce::jmax (80.0f, mr.getWidth())) * fineScale;
                    val = mapNormToRange (startT + dxNorm, hs.minX, hs.maxX, hs.logX);
                }
                setParam (hs.paramX, val);
            }

            if (hs.paramY.isNotEmpty() && hs.mode != HotspotMode::dragX)
            {
                float val = dragStartY;
                if (hs.absoluteY && ! shiftFine)
                {
                    const float rawT = (pos.y - mr.getY()) / juce::jmax (1.0f, mr.getHeight());
                    const float t = hs.invertY ? (1.0f - rawT) : rawT;
                    val = mapNormToRange (t, hs.minY, hs.maxY, hs.logY);
                }
                else
                {
                    const float startT = mapRangeToNorm (dragStartY, hs.minY, hs.maxY, hs.logY);
                    const float dy = hs.invertY ? (dragStartPos.y - pos.y) : (pos.y - dragStartPos.y);
                    const float dyNorm = (dy / juce::jmax (72.0f, mr.getHeight())) * fineScale;
                    val = mapNormToRange (startT + dyNorm, hs.minY, hs.maxY, hs.logY);
                }
                setParam (hs.paramY, val);
            }

            activeHintText = formatLiveHint (hs);
        }

        juce::String formatLiveHint (const StageHotspot& hs) const
        {
            juce::String out;
            if (hs.paramX.isNotEmpty() && hs.mode != HotspotMode::dragY && hs.mode != HotspotMode::clickOrDragY)
                out << formatNumber (readParam (hs.paramX, dragStartX), hs.unitX);
            if (hs.paramY.isNotEmpty() && hs.mode != HotspotMode::dragX)
            {
                if (out.isNotEmpty())
                    out << juce::String::fromUTF8 ("  \xc2\xb7  ");
                out << formatNumber (readParam (hs.paramY, dragStartY), hs.unitY);
            }
            return out.isNotEmpty() ? out : hs.label;
        }

        static int findHotspotAt (const std::vector<StageHotspot>& hotspots, juce::Point<float> pos) noexcept
        {
            for (int i = static_cast<int> (hotspots.size()) - 1; i >= 0; --i)
                if (hotspots[static_cast<std::size_t> (i)].hitRect.contains (pos))
                    return i;
            return -1;
        }

        StageHotspot makePowerHotspot (const juce::Rectangle<float>& dst,
                                       float u0, float v0, float u1, float v1,
                                       bool circular = false) const
        {
            StageHotspot hs;
            hs.mode = HotspotMode::clickBypass;
            hs.hitRect = juce::Rectangle<float> (
                dst.getX() + u0 * dst.getWidth(),
                dst.getY() + v0 * dst.getHeight(),
                (u1 - u0) * dst.getWidth(),
                (v1 - v0) * dst.getHeight());
            hs.isCircularHover = circular;
            hs.label = state.bypassed ? juce::String::fromUTF8 ("POWER: OFF \xe2\x86\x92 ON")
                                      : juce::String::fromUTF8 ("POWER: ON \xe2\x86\x92 OFF");
            hs.cursor = juce::MouseCursor::PointingHandCursor;
            return hs;
        }

        std::vector<StageHotspot> buildHotspots (juce::Rectangle<float> frame,
                                                 juce::Rectangle<float> plot) const
        {
            std::vector<StageHotspot> out;
            using K = mibox::ModuleKind;
            const auto k = state.kind;

            if (k == K::insertFilter)
            {
                const auto area = plot.withTrimmedBottom (20.0f).withTrimmedLeft (24.0f).withTrimmedRight (8.0f);
                if (area.getWidth() < 40.0f || area.getHeight() < 30.0f)
                    return out;
                const auto pfx = "ins_filter" + juce::String (juce::jmax (1, state.insertInstance)) + "_";
                const float fc = juce::jlimit (20.0f, 20000.0f, state.filterCutoffHz);
                const float ct = std::log10 (fc / 20.0f) / 3.0f;
                const float cx = area.getX() + ct * area.getWidth();
                const float cy = area.getCentreY() - juce::jlimit (-12.0f, 16.0f, 20.0f * std::log10 (juce::jmax (0.5f, state.filterResQ))) / 24.0f * (area.getHeight() * 0.48f);

                StageHotspot hs;
                hs.mode = HotspotMode::dragXY;
                hs.hitRect = area;
                hs.mapRect = area;
                hs.handlePos = { cx, juce::jlimit (area.getY() + 8.0f, area.getBottom() - 8.0f, cy) };
                hs.drawHandle = true;
                hs.paramX = pfx + "cutoff"; hs.minX = 20.0f; hs.maxX = 20000.0f; hs.logX = true; hs.absoluteX = true; hs.unitX = "Hz";
                hs.paramY = pfx + "resonance"; hs.minY = 0.5f; hs.maxY = 10.0f; hs.unitY = "Q";
                hs.wheelParam = pfx + "resonance"; hs.wheelMin = 0.5f; hs.wheelMax = 10.0f; hs.wheelStep = 0.25f; hs.wheelUnit = "Q";
                hs.rightClickParam = pfx + "mode"; hs.rightClickCount = 3;
                hs.label = juce::String::fromUTF8 ("DRAG: CUTOFF / Q  \xc2\xb7  R-CLICK: MODE");
                hs.cursor = juce::MouseCursor::DraggingHandCursor;
                out.push_back (hs);
            }
            else if (k == K::insertComp)
            {
                if (state.compMode >= 6)
                    return out;
                const auto area = plot.withTrimmedBottom (20.0f).reduced (6.0f, 4.0f);
                if (area.getWidth() < 40.0f || area.getHeight() < 30.0f)
                    return out;
                const auto pfx = "ins_comp" + juce::String (juce::jmax (1, state.insertInstance)) + "_";
                const float sqSize = juce::jmin (area.getHeight(), area.getWidth() * 0.55f);
                const auto curveBox = juce::Rectangle<float> (
                    area.getCentreX() - sqSize * 0.72f, area.getCentreY() - sqSize * 0.5f,
                    sqSize, sqSize);
                const int mIdx = juce::jlimit (0, 7, state.compMode);
                const float tn = juce::jlimit (0.0f, 1.0f, (state.compThreshDb + 60.0f) / 60.0f);

                StageHotspot curve;
                curve.mode = HotspotMode::dragXY;
                curve.hitRect = curveBox;
                curve.mapRect = curveBox;
                curve.handlePos = { curveBox.getX() + tn * curveBox.getWidth(),
                                    curveBox.getBottom() - tn * curveBox.getHeight() };
                curve.drawHandle = true;
                curve.cursor = juce::MouseCursor::DraggingHandCursor;
                if (mIdx == 1) // FET 1176
                {
                    curve.paramX = pfx + "input"; curve.minX = -24.0f; curve.maxX = 24.0f; curve.unitX = "dB";
                    curve.paramY = pfx + "makeup"; curve.minY = -12.0f; curve.maxY = 24.0f; curve.unitY = "dB";
                    curve.wheelParam = pfx + "fet_ratio"; curve.wheelCycleCount = 5;
                    curve.rightClickParam = pfx + "fet_ratio"; curve.rightClickCount = 5;
                    curve.label = juce::String::fromUTF8 ("DRAG: IN / OUT  \xc2\xb7  R-CLICK: RATIO");
                }
                else if (mIdx == 2) // OPTO LA-2A
                {
                    curve.paramX = pfx + "peak_red"; curve.minX = 0.0f; curve.maxX = 100.0f; curve.unitX = "%";
                    curve.paramY = pfx + "makeup"; curve.minY = -12.0f; curve.maxY = 24.0f; curve.unitY = "dB";
                    curve.rightClickParam = pfx + "opto_limit"; curve.rightClickCount = 2;
                    curve.label = juce::String::fromUTF8 ("DRAG: PEAK RED / GAIN  \xc2\xb7  R-CLICK: LIMIT");
                }
                else if (mIdx == 3) // TUBE 670
                {
                    curve.paramX = pfx + "thresh"; curve.minX = -60.0f; curve.maxX = 0.0f; curve.absoluteX = true; curve.unitX = "dB";
                    curve.paramY = pfx + "input"; curve.minY = -24.0f; curve.maxY = 24.0f; curve.unitY = "dB";
                    curve.wheelParam = pfx + "tube_tc"; curve.wheelCycleCount = 6;
                    curve.label = juce::String::fromUTF8 ("DRAG: THRESH / IN  \xc2\xb7  WHEEL: TC");
                }
                else if (mIdx == 4) // BUS SSL-G
                {
                    curve.paramX = pfx + "thresh"; curve.minX = -60.0f; curve.maxX = 0.0f; curve.absoluteX = true; curve.unitX = "dB";
                    curve.paramY = pfx + "makeup"; curve.minY = -12.0f; curve.maxY = 24.0f; curve.unitY = "dB";
                    curve.wheelParam = pfx + "bus_ratio"; curve.wheelCycleCount = 3;
                    curve.rightClickParam = pfx + "bus_ratio"; curve.rightClickCount = 3;
                    curve.label = juce::String::fromUTF8 ("DRAG: THRESH / MAKEUP  \xc2\xb7  R-CLICK: RATIO");
                }
                else if (mIdx == 7) // OTT
                {
                    curve.paramX = pfx + "thresh"; curve.minX = -60.0f; curve.maxX = 0.0f; curve.absoluteX = true; curve.unitX = "dB";
                    curve.paramY = pfx + "upward"; curve.minY = 0.0f; curve.maxY = 1.0f; curve.unitY = "%01";
                    curve.wheelParam = pfx + "knee"; curve.wheelMin = 0.0f; curve.wheelMax = 18.0f; curve.wheelStep = 1.0f; curve.wheelUnit = "dB";
                    curve.label = "DRAG: THRESH / UPWARD";
                }
                else // VCA / CLEAN / MB
                {
                    curve.paramX = pfx + "thresh"; curve.minX = -60.0f; curve.maxX = 0.0f; curve.absoluteX = true; curve.unitX = "dB";
                    curve.paramY = pfx + "ratio"; curve.minY = 1.0f; curve.maxY = 20.0f; curve.unitY = ":1";
                    curve.wheelParam = pfx + "knee"; curve.wheelMin = 0.0f; curve.wheelMax = 18.0f; curve.wheelStep = 1.0f; curve.wheelUnit = "dB";
                    curve.label = juce::String::fromUTF8 ("DRAG: THRESH / RATIO  \xc2\xb7  WHEEL: KNEE");
                }
                out.push_back (curve);

                StageHotspot pill;
                pill.mode = HotspotMode::clickCycle;
                pill.hitRect = juce::Rectangle<float> (curveBox.getX() + 5.0f, curveBox.getY() + 5.0f, 66.0f, 16.0f);
                pill.paramX = pfx + "mode"; pill.cycleCount = 8;
                pill.rightClickParam = pfx + "mode"; pill.rightClickCount = 8;
                pill.label = "CLICK: SWITCH COMP MODEL";
                out.push_back (pill);
            }
            else if (k == K::gate)
            {
                const auto area = plot.withTrimmedBottom (22.0f).reduced (10.0f, 6.0f);
                if (area.getWidth() < 80.0f || area.getHeight() < 36.0f)
                    return out;
                const auto graph = area.withTrimmedRight (24.0f);
                const float openX = graph.getX() + juce::jlimit (0.0f, 1.0f, (state.gateThreshDb + 80.0f) / 80.0f) * graph.getWidth();

                StageHotspot body;
                body.mode = HotspotMode::dragXY;
                body.hitRect = graph; body.mapRect = graph;
                body.paramX = "gate_threshold"; body.minX = -80.0f; body.maxX = 0.0f; body.absoluteX = true; body.unitX = "dB";
                body.paramY = "gate_range"; body.minY = -80.0f; body.maxY = 0.0f; body.unitY = "dB";
                body.wheelParam = "gate_hysteresis"; body.wheelMin = 0.0f; body.wheelMax = 18.0f; body.wheelStep = 0.5f; body.wheelUnit = "dB";
                body.rightClickParam = "gate_mode"; body.rightClickCount = 3;
                body.label = juce::String::fromUTF8 ("DRAG: THRESH / RANGE  \xc2\xb7  R-CLICK: MODE");
                body.cursor = juce::MouseCursor::DraggingHandCursor;
                out.push_back (body);

                StageHotspot thrLine;
                thrLine.mode = HotspotMode::dragX;
                thrLine.hitRect = juce::Rectangle<float> (openX - 8.0f, graph.getY(), 16.0f, graph.getHeight());
                thrLine.mapRect = graph;
                thrLine.handlePos = { openX, graph.getCentreY() };
                thrLine.isVerticalLineHandle = true;
                thrLine.paramX = "gate_threshold"; thrLine.minX = -80.0f; thrLine.maxX = 0.0f; thrLine.absoluteX = true; thrLine.unitX = "dB";
                thrLine.wheelParam = "gate_hysteresis"; thrLine.wheelMin = 0.0f; thrLine.wheelMax = 18.0f; thrLine.wheelStep = 0.5f; thrLine.wheelUnit = "dB";
                thrLine.label = juce::String::fromUTF8 ("DRAG: THRESHOLD  \xc2\xb7  WHEEL: HYST");
                thrLine.cursor = juce::MouseCursor::LeftRightResizeCursor;
                out.push_back (thrLine);

                StageHotspot modePill;
                modePill.mode = HotspotMode::clickCycle;
                modePill.hitRect = juce::Rectangle<float> (graph.getX() + 4.0f, graph.getY() + 4.0f, 52.0f, 17.0f);
                modePill.paramX = "gate_mode"; modePill.cycleCount = 3;
                modePill.rightClickParam = "gate_flip"; modePill.rightClickCount = 2;
                modePill.label = juce::String::fromUTF8 ("CLICK: MODE  \xc2\xb7  R-CLICK: FLIP");
                out.push_back (modePill);
            }
            else if (k == K::limiter)
            {
                const auto area = plot.withTrimmedBottom (24.0f).reduced (12.0f, 8.0f);
                if (area.getWidth() < 80.0f || area.getHeight() < 36.0f)
                    return out;
                const float meterW = juce::jmin (44.0f, area.getWidth() * 0.14f);
                const auto sqMax = juce::jmin (area.getHeight(), area.getWidth() - meterW - 28.0f);
                const auto curveBox = juce::Rectangle<float> (
                    area.getCentreX() - (sqMax + meterW + 22.0f) * 0.5f,
                    area.getCentreY() - sqMax * 0.5f, sqMax, sqMax);
                const float ceilU = juce::jlimit (0.0f, 1.0f, (state.limiterCeilingDb + 36.0f) / 36.0f);
                const float ceilY = curveBox.getBottom() - ceilU * curveBox.getHeight();

                StageHotspot body;
                body.mode = HotspotMode::dragY;
                body.hitRect = curveBox; body.mapRect = curveBox;
                body.paramY = "limiter_gain"; body.minY = 0.0f; body.maxY = 24.0f; body.unitY = "dB";
                body.wheelParam = "limiter_ceiling"; body.wheelMin = -12.0f; body.wheelMax = 0.0f; body.wheelStep = 0.2f; body.wheelUnit = "dB";
                body.rightClickParam = "limiter_mode"; body.rightClickCount = 3;
                body.label = juce::String::fromUTF8 ("DRAG: GAIN  \xc2\xb7  R-CLICK: MODE");
                body.cursor = juce::MouseCursor::UpDownResizeCursor;
                out.push_back (body);

                StageHotspot ceilLine;
                ceilLine.mode = HotspotMode::dragY;
                ceilLine.hitRect = juce::Rectangle<float> (curveBox.getX(), ceilY - 8.0f, curveBox.getWidth(), 16.0f);
                ceilLine.mapRect = curveBox;
                ceilLine.handlePos = { curveBox.getCentreX(), ceilY };
                ceilLine.isHorizontalLineHandle = true;
                ceilLine.paramY = "limiter_ceiling"; ceilLine.minY = -12.0f; ceilLine.maxY = 0.0f; ceilLine.unitY = "dB";
                ceilLine.label = "DRAG: CEILING";
                ceilLine.cursor = juce::MouseCursor::UpDownResizeCursor;
                out.push_back (ceilLine);
            }
            else if (k == K::clipper)
            {
                const auto area = plot.withTrimmedBottom (24.0f).reduced (12.0f, 8.0f);
                if (area.getWidth() < 80.0f || area.getHeight() < 36.0f)
                    return out;
                const float meterW = juce::jmin (44.0f, area.getWidth() * 0.14f);
                const auto sqMax = juce::jmin (area.getHeight(), area.getWidth() - meterW - 28.0f);
                const auto curveBox = juce::Rectangle<float> (
                    area.getCentreX() - (sqMax + meterW + 22.0f) * 0.5f,
                    area.getCentreY() - sqMax * 0.5f, sqMax, sqMax);
                constexpr float range = 1.5f;
                const float ceilLin = std::pow (10.0f, juce::jlimit (-18.0f, 0.0f, state.clipperCeilingDb) * 0.05f);
                const float ceilYPos = curveBox.getCentreY() - (ceilLin / range) * (curveBox.getHeight() * 0.5f);

                StageHotspot body;
                body.mode = HotspotMode::dragY;
                body.hitRect = curveBox; body.mapRect = curveBox;
                body.paramY = "clipper_drive"; body.minY = 0.0f; body.maxY = 24.0f; body.unitY = "dB";
                body.wheelParam = "clipper_curve"; body.wheelCycleCount = 4;
                body.rightClickParam = "clipper_soft_mode"; body.rightClickCount = 2;
                body.label = juce::String::fromUTF8 ("DRAG: DRIVE  \xc2\xb7  R-CLICK: SOFT MODE");
                body.cursor = juce::MouseCursor::UpDownResizeCursor;
                out.push_back (body);

                StageHotspot ceilLine;
                ceilLine.mode = HotspotMode::dragY;
                ceilLine.hitRect = juce::Rectangle<float> (curveBox.getX(), ceilYPos - 8.0f, curveBox.getWidth(), 16.0f);
                ceilLine.mapRect = curveBox;
                ceilLine.handlePos = { curveBox.getCentreX(), ceilYPos };
                ceilLine.isHorizontalLineHandle = true;
                ceilLine.paramY = "clipper_ceiling"; ceilLine.minY = -18.0f; ceilLine.maxY = 0.0f; ceilLine.unitY = "dB";
                ceilLine.label = "DRAG: CEILING";
                ceilLine.cursor = juce::MouseCursor::UpDownResizeCursor;
                out.push_back (ceilLine);

                if (state.clipperSoftMode)
                {
                    const float driveLin = std::pow (10.0f, juce::jlimit (0.0f, 24.0f, state.clipperDriveDb) * 0.05f);
                    const float t = (1.0f - 0.85f * juce::jlimit (0.0f, 1.0f, state.clipperKnee01)) * ceilLin;
                    const float kneeIn = juce::jmin (range, t / std::max (1.0e-3f, driveLin));
                    const float kx = curveBox.getCentreX() + (kneeIn / range) * (curveBox.getWidth() * 0.5f);
                    const float ky = curveBox.getCentreY() - (t / range) * (curveBox.getHeight() * 0.5f);
                    StageHotspot knee;
                    knee.mode = HotspotMode::dragY;
                    knee.hitRect = juce::Rectangle<float> (kx - 10.0f, ky - 10.0f, 20.0f, 20.0f);
                    knee.mapRect = curveBox;
                    knee.handlePos = { kx, ky };
                    knee.drawHandle = true;
                    knee.paramY = "clipper_knee"; knee.minY = 0.0f; knee.maxY = 1.0f; knee.unitY = "%01";
                    knee.wheelParam = "clipper_curve"; knee.wheelCycleCount = 4;
                    knee.label = juce::String::fromUTF8 ("DRAG: SOFT KNEE  \xc2\xb7  WHEEL: CURVE");
                    knee.cursor = juce::MouseCursor::DraggingHandCursor;
                    out.push_back (knee);
                }
            }
            else if (k == K::delay)
            {
                const auto area = plot.withTrimmedBottom (22.0f).reduced (8.0f, 6.0f);
                if (area.getWidth() < 40.0f || area.getHeight() < 30.0f)
                    return out;
                const float spanMs = juce::jmax (600.0f, state.delayMs * 5.2f);
                const float baseY = area.getBottom() - 6.0f;
                const float maxH = area.getHeight() - 12.0f;
                const float tap1X = area.getX() + (juce::jmax (18.0f, state.delayMs) / spanMs) * area.getWidth();
                const float tap1Y = baseY - juce::jlimit (0.05f, 0.94f, state.delayFeedback) * maxH;

                StageHotspot hs;
                hs.mode = HotspotMode::dragXY;
                hs.hitRect = area; hs.mapRect = area;
                hs.handlePos = { juce::jlimit (area.getX() + 6.0f, area.getRight() - 6.0f, tap1X),
                                 juce::jlimit (area.getY() + 6.0f, baseY - 4.0f, tap1Y) };
                hs.drawHandle = true;
                hs.paramX = "delay_time"; hs.minX = 0.0f; hs.maxX = 1000.0f; hs.unitX = "ms";
                hs.paramY = "delay_feedback"; hs.minY = 0.0f; hs.maxY = 0.95f; hs.unitY = "%01";
                hs.wheelParam = "delay_tone"; hs.wheelMin = 0.0f; hs.wheelMax = 1.0f; hs.wheelStep = 0.04f; hs.wheelUnit = "%01";
                hs.rightClickParam = "delay_pingpong"; hs.rightClickCount = 2;
                hs.label = juce::String::fromUTF8 ("DRAG: TIME / FEEDBACK  \xc2\xb7  R-CLICK: PING-PONG");
                hs.cursor = juce::MouseCursor::DraggingHandCursor;
                out.push_back (hs);
            }
            else if (k == K::space)
            {
                const auto area = plot.withTrimmedBottom (22.0f).reduced (8.0f, 6.0f);
                if (area.getWidth() < 40.0f || area.getHeight() < 30.0f)
                    return out;
                const float preFrac = juce::jlimit (0.02f, 0.24f, state.spacePreDelayMs / 100.0f);
                const float startX = area.getX() + preFrac * area.getWidth();
                const float tailX = startX + (area.getRight() - startX) * (0.28f + 0.45f * juce::jlimit (0.0f, 1.0f, state.spaceSize));
                const float tailY = area.getBottom() - 4.0f - (area.getHeight() - 10.0f) * (0.28f + 0.45f * (1.0f - juce::jlimit (0.0f, 1.0f, state.spaceDamp)));

                StageHotspot body;
                body.mode = HotspotMode::dragXY;
                body.hitRect = area; body.mapRect = area;
                body.handlePos = { tailX, tailY };
                body.drawHandle = true;
                body.paramX = "reverb_size"; body.minX = 0.0f; body.maxX = 1.0f; body.unitX = "%01";
                body.paramY = "reverb_damp"; body.minY = 0.0f; body.maxY = 1.0f; body.invertY = false; body.unitY = "%01";
                body.wheelParam = "reverb_width"; body.wheelMin = 0.0f; body.wheelMax = 2.0f; body.wheelStep = 0.05f; body.wheelUnit = "%01";
                body.label = juce::String::fromUTF8 ("DRAG: SIZE / DAMP  \xc2\xb7  WHEEL: WIDTH");
                body.cursor = juce::MouseCursor::DraggingHandCursor;
                out.push_back (body);

                StageHotspot preLine;
                preLine.mode = HotspotMode::dragX;
                preLine.hitRect = juce::Rectangle<float> (startX - 8.0f, area.getY(), 16.0f, area.getHeight());
                preLine.mapRect = area;
                preLine.handlePos = { startX, area.getCentreY() };
                preLine.isVerticalLineHandle = true;
                preLine.paramX = "reverb_predelay"; preLine.minX = 0.0f; preLine.maxX = 100.0f; preLine.unitX = "ms";
                preLine.label = "DRAG: PRE-DELAY";
                preLine.cursor = juce::MouseCursor::LeftRightResizeCursor;
                out.push_back (preLine);
            }
            else if (k == K::dynamics && state.subView == 0)
            {
                const auto area = plot.withTrimmedBottom (20.0f).reduced (6.0f, 4.0f);
                if (area.getWidth() < 40.0f || area.getHeight() < 30.0f)
                    return out;
                const float splitX = area.getX() + area.getWidth() * 0.34f;
                const float midY = area.getCentreY();
                const float maxA = area.getHeight() * 0.44f;

                StageHotspot atk;
                atk.mode = HotspotMode::dragY;
                atk.hitRect = area.withRight (splitX); atk.mapRect = area;
                atk.handlePos = { area.getX() + area.getWidth() * 0.18f,
                                  midY - maxA * juce::jlimit (0.15f, 0.92f, 0.55f + state.transAttack * 0.35f) };
                atk.drawHandle = true;
                atk.paramY = "transient_attack"; atk.minY = -1.0f; atk.maxY = 1.0f;
                atk.label = "DRAG: ATTACK";
                atk.cursor = juce::MouseCursor::UpDownResizeCursor;
                out.push_back (atk);

                StageHotspot sus;
                sus.mode = HotspotMode::dragY;
                sus.hitRect = area.withLeft (splitX); sus.mapRect = area;
                sus.handlePos = { area.getX() + area.getWidth() * 0.58f,
                                  midY - maxA * juce::jlimit (0.12f, 0.78f, 0.40f + state.transSustain * 0.30f) };
                sus.drawHandle = true;
                sus.paramY = "transient_sustain"; sus.minY = -1.0f; sus.maxY = 1.0f;
                sus.label = "DRAG: SUSTAIN";
                sus.cursor = juce::MouseCursor::UpDownResizeCursor;
                out.push_back (sus);
            }
            else if (k == K::cleanup)
            {
                const auto area = plot.withTrimmedBottom (20.0f).reduced (6.0f, 4.0f);
                if (state.subView == 1) // DE-HUM
                {
                    StageHotspot body;
                    body.mode = HotspotMode::dragXY;
                    body.hitRect = area; body.mapRect = area;
                    body.paramX = "dehum_q"; body.minX = 6.0f; body.maxX = 60.0f; body.unitX = "Q";
                    body.paramY = "dehum_amount"; body.minY = 0.0f; body.maxY = 1.0f; body.unitY = "%01";
                    body.wheelParam = "dehum_depth"; body.wheelMin = 0.0f; body.wheelMax = 36.0f; body.wheelStep = 1.0f; body.wheelUnit = "dB";
                    body.rightClickParam = "dehum_adaptive"; body.rightClickCount = 2;
                    body.label = juce::String::fromUTF8 ("DRAG: Q / AMOUNT  \xc2\xb7  WHEEL: DEPTH");
                    body.cursor = juce::MouseCursor::DraggingHandCursor;
                    out.push_back (body);

                    StageHotspot badge;
                    badge.mode = HotspotMode::clickToggle;
                    badge.hitRect = juce::Rectangle<float> (area.getRight() - 96.0f, area.getY() + 2.0f, 88.0f, 20.0f);
                    badge.paramX = "dehum_delta";
                    badge.rightClickParam = "dehum_adaptive"; badge.rightClickCount = 2;
                    badge.label = juce::String::fromUTF8 ("CLICK: DELTA  \xc2\xb7  R-CLICK: ADAPT");
                    out.push_back (badge);
                }
                else if (state.subView == 2) // DE-NOISE
                {
                    StageHotspot body;
                    body.mode = HotspotMode::dragXY;
                    body.hitRect = area; body.mapRect = area;
                    body.paramX = "denoise_sensitivity"; body.minX = 0.25f; body.maxX = 3.0f;
                    body.paramY = "denoise_reduction"; body.minY = 0.0f; body.maxY = 24.0f; body.unitY = "dB";
                    body.rightClickParam = "denoise_delta"; body.rightClickCount = 2;
                    body.label = juce::String::fromUTF8 ("DRAG: SENS / REDUCTION  \xc2\xb7  R-CLICK: DELTA");
                    body.cursor = juce::MouseCursor::DraggingHandCursor;
                    out.push_back (body);

                    StageHotspot badge;
                    badge.mode = HotspotMode::clickToggle;
                    badge.hitRect = juce::Rectangle<float> (area.getRight() - 120.0f, area.getY() + 2.0f, 112.0f, 20.0f);
                    badge.paramX = "denoise_learn";
                    badge.rightClickParam = "denoise_delta"; badge.rightClickCount = 2;
                    badge.label = juce::String::fromUTF8 ("CLICK: LEARN  \xc2\xb7  R-CLICK: DELTA");
                    out.push_back (badge);
                }
                else // 5 cleanup bar sliders
                {
                    constexpr const char* cleanupIds[5] {
                        "fx_de_esser", "fx_de_harsh", "fx_de_box", "fx_mouth_declick", "fx_anti_spike"
                    };
                    const auto sqSize = juce::jmin (area.getHeight(), area.getWidth() * 0.28f);
                    const auto curveBox = juce::Rectangle<float> (
                        area.getX() + 10.0f, area.getCentreY() - sqSize * 0.5f, sqSize, sqSize);
                    const auto listArea = area.withTrimmedLeft (curveBox.getRight() + 14.0f).withTrimmedRight (6.0f);
                    const int count = juce::jmin (5, static_cast<int> (state.activeRackStages.size()));
                    if (count > 0 && listArea.getWidth() >= 140.0f)
                    {
                        const int cols = listArea.getWidth() >= 320.0f ? 2 : 1;
                        const int rows = (count + cols - 1) / cols;
                        const float gapX = 8.0f, gapY = 6.0f;
                        const float cellW = (listArea.getWidth() - gapX * static_cast<float> (cols - 1)) / static_cast<float> (cols);
                        const float rowH = juce::jlimit (18.0f, 28.0f,
                                                         (listArea.getHeight() - gapY * static_cast<float> (rows - 1)) / static_cast<float> (rows));
                        const float startY = listArea.getCentreY() - (rowH * static_cast<float> (rows) + gapY * static_cast<float> (rows - 1)) * 0.5f;
                        for (int i = 0; i < count; ++i)
                        {
                            const int col = i % cols;
                            const int row = i / cols;
                            const auto rr = juce::Rectangle<float> (
                                listArea.getX() + static_cast<float> (col) * (cellW + gapX),
                                startY + static_cast<float> (row) * (rowH + gapY),
                                cellW, rowH);
                            const float labelW = juce::jmin (84.0f, rr.getWidth() * 0.44f);
                            const auto bar = rr.reduced (8.0f, 0.0f).withTrimmedLeft (labelW + 4.0f).withSizeKeepingCentre (
                                juce::jmax (18.0f, rr.getWidth() - labelW - 22.0f), rowH);
                            StageHotspot hs;
                            hs.mode = HotspotMode::dragX;
                            hs.hitRect = rr;
                            hs.mapRect = bar;
                            hs.paramX = cleanupIds[i]; hs.minX = 0.0f; hs.maxX = 1.0f; hs.absoluteX = true; hs.unitX = "%01";
                            hs.label = "DRAG: " + state.activeRackStages[static_cast<std::size_t> (i)].name;
                            hs.cursor = juce::MouseCursor::LeftRightResizeCursor;
                            out.push_back (hs);
                        }
                    }
                }
            }
            else if (k == K::antiResonant)
            {
                const auto area = plot.withTrimmedBottom (20.0f).reduced (10.0f, 4.0f);
                if (area.getWidth() < 80.0f || area.getHeight() < 34.0f)
                    return out;
                auto hzToX = [&area] (float hz) noexcept
                {
                    const float norm = std::log (juce::jlimit (40.0f, 18000.0f, hz) / 40.0f)
                                       / std::log (18000.0f / 40.0f);
                    return area.getX() + norm * area.getWidth();
                };
                const float fx0 = hzToX (state.antiResLowHz);
                const float fx1 = hzToX (state.antiResHighHz);

                StageHotspot body;
                body.mode = HotspotMode::dragY;
                body.hitRect = area; body.mapRect = area;
                body.paramY = "anti_res_depth"; body.minY = 0.0f; body.maxY = 1.0f; body.unitY = "%01";
                body.wheelParam = "anti_res_sharpness"; body.wheelMin = 0.0f; body.wheelMax = 1.0f; body.wheelStep = 0.04f; body.wheelUnit = "%01";
                body.rightClickParam = "anti_res_delta"; body.rightClickCount = 2;
                body.label = juce::String::fromUTF8 ("DRAG: DEPTH  \xc2\xb7  WHEEL: SHARPNESS");
                body.cursor = juce::MouseCursor::UpDownResizeCursor;
                out.push_back (body);

                StageHotspot loLine;
                loLine.mode = HotspotMode::dragX;
                loLine.hitRect = juce::Rectangle<float> (fx0 - 8.0f, area.getY(), 16.0f, area.getHeight());
                loLine.mapRect = area; loLine.handlePos = { fx0, area.getCentreY() }; loLine.isVerticalLineHandle = true;
                loLine.paramX = "anti_res_low_freq"; loLine.minX = 40.0f; loLine.maxX = juce::jmax (120.0f, state.antiResHighHz - 50.0f);
                loLine.logX = true; loLine.absoluteX = true; loLine.unitX = "Hz";
                loLine.label = "DRAG: LOW FREQ";
                loLine.cursor = juce::MouseCursor::LeftRightResizeCursor;
                out.push_back (loLine);

                StageHotspot hiLine;
                hiLine.mode = HotspotMode::dragX;
                hiLine.hitRect = juce::Rectangle<float> (fx1 - 8.0f, area.getY(), 16.0f, area.getHeight());
                hiLine.mapRect = area; hiLine.handlePos = { fx1, area.getCentreY() }; hiLine.isVerticalLineHandle = true;
                hiLine.paramX = "anti_res_high_freq"; hiLine.minX = juce::jmin (16000.0f, state.antiResLowHz + 50.0f); hiLine.maxX = 18000.0f;
                hiLine.logX = true; hiLine.absoluteX = true; hiLine.unitX = "Hz";
                hiLine.label = "DRAG: HIGH FREQ";
                hiLine.cursor = juce::MouseCursor::LeftRightResizeCursor;
                out.push_back (hiLine);

                StageHotspot badge;
                badge.mode = HotspotMode::clickToggle;
                badge.hitRect = juce::Rectangle<float> (area.getRight() - 50.0f, area.getY() + 4.0f, 48.0f, 18.0f);
                badge.paramX = "anti_res_mode";
                badge.rightClickParam = "anti_res_delta"; badge.rightClickCount = 2;
                badge.label = juce::String::fromUTF8 ("CLICK: SOFT/HARD  \xc2\xb7  R-CLICK: DELTA");
                out.push_back (badge);
            }
            else if (k == K::rider)
            {
                const auto area = plot.withTrimmedBottom (24.0f).reduced (10.0f, 6.0f);
                if (area.getWidth() < 80.0f || area.getHeight() < 34.0f)
                    return out;
                const float rowGap = 10.0f;
                const float barH = juce::jlimit (10.0f, 18.0f, (area.getHeight() - rowGap - 16.0f) * 0.5f);
                const float labelW = 58.0f;
                const float trackX = area.getX() + labelW;
                const float trackW = juce::jmax (40.0f, area.getWidth() - labelW - 4.0f);
                const float y1 = area.getY() + 2.0f;
                const float y2 = y1 + barH + rowGap;
                const float tgtX = trackX + trackW * juce::jlimit (0.0f, 1.0f, (state.riderTargetDb + 60.0f) / 60.0f);

                StageHotspot modeBtn;
                modeBtn.mode = HotspotMode::clickCycle;
                modeBtn.hitRect = juce::Rectangle<float> (area.getX(), y1 - 2.0f, labelW - 2.0f, barH + 4.0f);
                modeBtn.paramX = "rider_mode"; modeBtn.cycleCount = 4;
                modeBtn.label = "CLICK: METER MODE";
                out.push_back (modeBtn);

                StageHotspot tgtBar;
                tgtBar.mode = HotspotMode::dragX;
                tgtBar.hitRect = juce::Rectangle<float> (trackX, y1 - 4.0f, trackW, barH + 8.0f);
                tgtBar.mapRect = juce::Rectangle<float> (trackX, y1, trackW, barH);
                tgtBar.handlePos = { tgtX, y1 + barH * 0.5f };
                tgtBar.drawHandle = true;
                tgtBar.paramX = "rider_target"; tgtBar.minX = -60.0f; tgtBar.maxX = 0.0f; tgtBar.absoluteX = true; tgtBar.unitX = "dB";
                tgtBar.label = "DRAG: TARGET LEVEL";
                tgtBar.cursor = juce::MouseCursor::LeftRightResizeCursor;
                out.push_back (tgtBar);

                StageHotspot autoBtn;
                autoBtn.mode = HotspotMode::clickToggle;
                autoBtn.hitRect = juce::Rectangle<float> (area.getX(), y2 - 2.0f, labelW - 2.0f, barH + 4.0f);
                autoBtn.paramX = "rider_auto";
                autoBtn.label = "CLICK: AUTO / TRIM";
                out.push_back (autoBtn);

                StageHotspot gainBar;
                gainBar.mode = HotspotMode::dragX;
                gainBar.hitRect = juce::Rectangle<float> (trackX, y2 - 4.0f, trackW, barH + 8.0f);
                gainBar.mapRect = juce::Rectangle<float> (trackX, y2, trackW, barH);
                if (state.riderAuto)
                {
                    gainBar.paramX = "rider_range"; gainBar.minX = 0.0f; gainBar.maxX = 24.0f; gainBar.unitX = "dB";
                    gainBar.label = "DRAG: AUTO RANGE";
                }
                else
                {
                    gainBar.paramX = "rider_gain"; gainBar.minX = -24.0f; gainBar.maxX = 24.0f; gainBar.absoluteX = true; gainBar.unitX = "dB";
                    gainBar.label = "DRAG: MANUAL GAIN";
                }
                gainBar.cursor = juce::MouseCursor::LeftRightResizeCursor;
                out.push_back (gainBar);
            }
            else if (k == K::utility)
            {
                const auto area = plot.withTrimmedBottom (24.0f).reduced (16.0f, 10.0f);
                if (area.getWidth() < 80.0f || area.getHeight() < 36.0f)
                    return out;
                const float trackX = area.getX() + 48.0f;
                const float trackW = area.getWidth() - 56.0f;
                const float barH = juce::jlimit (10.0f, 16.0f, area.getHeight() * 0.22f);
                const float yTrim = area.getY() + 2.0f;
                const float yPan = yTrim + barH + 7.0f;
                const float yBal = yPan + barH + 7.0f;

                auto addBar = [&] (const char* id, float y, float minV, float maxV, const char* unit, const char* lbl)
                {
                    StageHotspot hs;
                    hs.mode = HotspotMode::dragX;
                    hs.hitRect = juce::Rectangle<float> (trackX, y - 3.0f, trackW, barH + 6.0f);
                    hs.mapRect = juce::Rectangle<float> (trackX, y, trackW, barH);
                    hs.paramX = id; hs.minX = minV; hs.maxX = maxV; hs.absoluteX = true; hs.unitX = unit;
                    hs.label = lbl;
                    hs.cursor = juce::MouseCursor::LeftRightResizeCursor;
                    out.push_back (hs);
                };
                addBar ("util_trim", yTrim, -48.0f, 48.0f, "dB", "DRAG: TRIM");
                addBar ("util_pan", yPan, -100.0f, 100.0f, "%", "DRAG: PAN");
                addBar ("util_balance", yBal, -100.0f, 100.0f, "%", "DRAG: BALANCE");

                const float pillY = juce::jmin (area.getBottom() - 18.0f, yBal + barH + 10.0f);
                const float gap = 6.0f;
                const float pw = (area.getWidth() - gap * 5.0f) / 6.0f;
                constexpr const char* pillIds[6] { "util_invert_l", "util_invert_r", "util_mono", "util_swap_lr", "util_ms_mode", "util_dc_block" };
                constexpr const char* pillLabels[6] { "PHASE L", "PHASE R", "MONO", "SWAP L/R", "M/S MODE", "DC BLOCK" };
                for (int i = 0; i < 6; ++i)
                {
                    StageHotspot hs;
                    hs.mode = (i == 4) ? HotspotMode::clickCycle : HotspotMode::clickToggle;
                    hs.cycleCount = (i == 4) ? 3 : 2;
                    hs.hitRect = juce::Rectangle<float> (area.getX() + static_cast<float> (i) * (pw + gap), pillY, pw, 17.0f);
                    hs.paramX = pillIds[i];
                    hs.label = juce::String ("CLICK: ") + pillLabels[i];
                    out.push_back (hs);
                }
            }
            else if (k == K::stereoControl)
            {
                const auto area = plot.withTrimmedBottom (24.0f).reduced (14.0f, 8.0f);
                if (area.getWidth() < 80.0f || area.getHeight() < 36.0f)
                    return out;
                const float barAreaH = area.getHeight() * 0.62f;
                const auto barArea = area.withHeight (barAreaH);
                const float colW = (barArea.getWidth() - 16.0f) / 3.0f;
                constexpr const char* ids[3] { "stereo_low_width", "stereo_mid_width", "stereo_high_width" };
                constexpr const char* lbls[3] { "DRAG: LOW WIDTH", "DRAG: MID WIDTH", "DRAG: HIGH WIDTH" };
                for (int b = 0; b < 3; ++b)
                {
                    const auto r = juce::Rectangle<float> (barArea.getX() + static_cast<float> (b) * (colW + 8.0f),
                                                           barArea.getY(), colW, barArea.getHeight() - 14.0f);
                    StageHotspot hs;
                    hs.mode = HotspotMode::dragY;
                    hs.hitRect = r; hs.mapRect = r;
                    hs.paramY = ids[b]; hs.minY = 0.0f; hs.maxY = 200.0f; hs.absoluteY = true; hs.unitY = "%";
                    if (b != 1)
                        hs.autoEnableParam = "stereo_multiband";
                    hs.label = lbls[b];
                    hs.cursor = juce::MouseCursor::UpDownResizeCursor;
                    out.push_back (hs);
                }

                const float corrY = barArea.getBottom() + 8.0f;
                const auto corrTrack = juce::Rectangle<float> (area.getX() + 24.0f, corrY, area.getWidth() - 48.0f, 12.0f);
                const float gx = corrTrack.getX() + (juce::jlimit (-1.0f, 1.0f, state.stereoMinCorr) * 0.5f + 0.5f) * corrTrack.getWidth();
                StageHotspot guard;
                guard.mode = HotspotMode::dragX;
                guard.hitRect = corrTrack.expanded (0.0f, 4.0f);
                guard.mapRect = corrTrack;
                guard.handlePos = { gx, corrTrack.getCentreY() };
                guard.drawHandle = true;
                guard.paramX = "stereo_min_corr"; guard.minX = -1.0f; guard.maxX = 1.0f; guard.absoluteX = true;
                guard.label = "DRAG: CORR GUARD";
                guard.cursor = juce::MouseCursor::LeftRightResizeCursor;
                out.push_back (guard);
            }
            else if (k == K::autotune)
            {
                const auto area = plot.withTrimmedBottom (20.0f).reduced (8.0f, 4.0f);
                if (area.getWidth() < 80.0f || area.getHeight() < 40.0f)
                    return out;
                const auto topRow = area.withHeight (juce::jmin (56.0f, area.getHeight() * 0.56f));
                const float leftW = juce::jlimit (102.0f, 148.0f, topRow.getWidth() * 0.30f);
                const auto meterWrap = topRow.withTrimmedLeft (leftW).reduced (6.0f, 3.0f);

                StageHotspot meter;
                meter.mode = HotspotMode::dragXY;
                meter.hitRect = meterWrap; meter.mapRect = meterWrap;
                meter.paramX = "autotune_tolerance"; meter.minX = 0.0f; meter.maxX = 50.0f; meter.unitX = "ct";
                meter.paramY = "autotune_amount"; meter.minY = 0.0f; meter.maxY = 1.0f; meter.unitY = "%01";
                meter.wheelParam = "autotune_tolerance"; meter.wheelMin = 0.0f; meter.wheelMax = 50.0f; meter.wheelStep = 1.0f; meter.wheelUnit = "ct";
                meter.rightClickParam = "tuning_mode"; meter.rightClickCount = 6;
                meter.label = juce::String::fromUTF8 ("DRAG: TOLERANCE / AMOUNT  \xc2\xb7  R-CLICK: SCALE");
                meter.cursor = juce::MouseCursor::DraggingHandCursor;
                out.push_back (meter);

                // MON / TUNE badge toggle
                const auto badgeR = juce::Rectangle<float> (area.getX() + leftW - 48.0f, topRow.getY() + 38.0f, 40.0f, 15.0f);
                StageHotspot toggle;
                toggle.mode = HotspotMode::clickOrDragY;
                toggle.hitRect = badgeR;
                toggle.clickParam = "autotune_amount"; toggle.clickValue = 0.85f;
                toggle.paramY = "autotune_amount"; toggle.minY = 0.0f; toggle.maxY = 1.0f; toggle.unitY = "%01";
                toggle.label = "CLICK: TOGGLE CORRECTION";
                out.push_back (toggle);

                // 12 chromatic keys -> click to set tuning_tonic
                const auto keys = area.withTrimmedTop (topRow.getHeight() + 6.0f)
                                      .withHeight (juce::jmin (30.0f, area.getHeight() * 0.36f));
                constexpr const char* noteNames[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                const float kw = (keys.getWidth() - 33.0f) / 12.0f;
                for (int n = 0; n < 12; ++n)
                {
                    StageHotspot key;
                    key.mode = HotspotMode::clickSetValue;
                    key.hitRect = juce::Rectangle<float> (
                        keys.getX() + static_cast<float> (n) * (kw + 3.0f), keys.getY(), kw, keys.getHeight());
                    key.paramX = "tuning_tonic";
                    key.clickValue = static_cast<float> (n);
                    key.label = juce::String ("TONIC: ") + noteNames[n];
                    out.push_back (key);
                }
            }
            else if (k == K::subfund)
            {
                const auto area = plot.withTrimmedBottom (20.0f).reduced (10.0f, 6.0f);
                if (area.getWidth() < 80.0f || area.getHeight() < 34.0f)
                    return out;
                const auto left = area.withWidth (juce::jmin (196.0f, area.getWidth() * 0.36f));
                const auto right = area.withTrimmedLeft (left.getWidth() + 14.0f);
                StageHotspot bars;
                bars.mode = HotspotMode::dragY;
                bars.hitRect = right; bars.mapRect = right;
                bars.paramY = "subfund"; bars.minY = 0.0f; bars.maxY = 1.0f; bars.absoluteY = true; bars.unitY = "%01";
                bars.wheelParam = "subfund"; bars.wheelMin = 0.0f; bars.wheelMax = 1.0f; bars.wheelStep = 0.04f; bars.wheelUnit = "%01";
                bars.label = "DRAG: SUBFUND DEPTH";
                bars.cursor = juce::MouseCursor::UpDownResizeCursor;
                out.push_back (bars);
            }
            else if (k == K::fxSpectral)
            {
                const auto area = plot.withTrimmedBottom (20.0f).reduced (8.0f, 4.0f);
                if (area.getWidth() < 60.0f || area.getHeight() < 32.0f)
                    return out;
                auto hzToNorm = [] (float hz) noexcept -> float
                {
                    const float f = juce::jlimit (20.0f, 20000.0f, hz);
                    return std::log2 (f / 20.0f) / std::log2 (20000.0f / 20.0f);
                };
                const float lcX = area.getX() + hzToNorm (state.spectralLowCutHz) * area.getWidth();
                const float hcX = area.getX() + hzToNorm (state.spectralHighCutHz) * area.getWidth();

                StageHotspot body;
                body.mode = HotspotMode::dragXY;
                body.hitRect = area; body.mapRect = area;
                body.paramX = "spectral_tilt"; body.minX = -100.0f; body.maxX = 100.0f; body.unitX = "%";
                body.paramY = "fx_spectral"; body.minY = 0.0f; body.maxY = 1.0f; body.unitY = "%01";
                body.wheelParam = "spectral_width"; body.wheelMin = 0.0f; body.wheelMax = 1.0f; body.wheelStep = 0.05f; body.wheelUnit = "%01";
                body.rightClickParam = "spectral_freeze"; body.rightClickCount = 2;
                body.label = juce::String::fromUTF8 ("DRAG: TILT / BLUR  \xc2\xb7  R-CLICK: FREEZE");
                body.cursor = juce::MouseCursor::DraggingHandCursor;
                out.push_back (body);

                StageHotspot lc;
                lc.mode = HotspotMode::dragX;
                lc.hitRect = juce::Rectangle<float> (lcX - 8.0f, area.getY(), 16.0f, area.getHeight());
                lc.mapRect = area; lc.handlePos = { lcX, area.getCentreY() }; lc.isVerticalLineHandle = true;
                lc.paramX = "spectral_lowcut"; lc.minX = 20.0f; lc.maxX = 20000.0f; lc.logX = true; lc.absoluteX = true; lc.unitX = "Hz";
                lc.label = "DRAG: LOW CUT";
                lc.cursor = juce::MouseCursor::LeftRightResizeCursor;
                out.push_back (lc);

                StageHotspot hc;
                hc.mode = HotspotMode::dragX;
                hc.hitRect = juce::Rectangle<float> (hcX - 8.0f, area.getY(), 16.0f, area.getHeight());
                hc.mapRect = area; hc.handlePos = { hcX, area.getCentreY() }; hc.isVerticalLineHandle = true;
                hc.paramX = "spectral_highcut"; hc.minX = 20.0f; hc.maxX = 20000.0f; hc.logX = true; hc.absoluteX = true; hc.unitX = "Hz";
                hc.label = "DRAG: HIGH CUT";
                hc.cursor = juce::MouseCursor::LeftRightResizeCursor;
                out.push_back (hc);
            }
            else if (k == K::masterAutoEq)
            {
                StageHotspot body;
                body.mode = HotspotMode::dragXY;
                body.hitRect = plot; body.mapRect = plot;
                body.paramX = "autoeq_tilt"; body.minX = -6.0f; body.maxX = 6.0f; body.unitX = "dB";
                body.paramY = "autoeq_amount"; body.minY = 0.0f; body.maxY = 1.0f; body.unitY = "%01";
                body.wheelParam = "autoeq_range"; body.wheelMin = 1.0f; body.wheelMax = 12.0f; body.wheelStep = 0.5f; body.wheelUnit = "dB";
                body.rightClickParam = "autoeq_target"; body.rightClickCount = 8;
                body.label = juce::String::fromUTF8 ("DRAG: TILT / AMOUNT  \xc2\xb7  R-CLICK: TARGET");
                body.cursor = juce::MouseCursor::DraggingHandCursor;
                out.push_back (body);
            }
            else if (k == K::exciter)
            {
                const float x0 = plot.getX() + 10.0f;
                const float w = plot.getWidth() - 20.0f;
                const float splitNorm = juce::jlimit (0.0f, 1.0f,
                    std::log (juce::jmax (1500.0f, state.exciterFreqHz) / 1500.0f) / std::log (10000.0f / 1500.0f));
                const float splitX = x0 + w * (0.18f + 0.42f * splitNorm);

                StageHotspot body;
                body.mode = HotspotMode::dragY;
                body.hitRect = plot; body.mapRect = plot;
                body.paramY = "exciter_drive"; body.minY = 0.0f; body.maxY = 1.0f; body.unitY = "%01";
                body.wheelParam = "exciter_harmonics"; body.wheelMin = 0.0f; body.wheelMax = 1.0f; body.wheelStep = 0.05f; body.wheelUnit = "%01";
                body.label = juce::String::fromUTF8 ("DRAG: DRIVE  \xc2\xb7  WHEEL: HARMONICS");
                body.cursor = juce::MouseCursor::UpDownResizeCursor;
                out.push_back (body);

                StageHotspot split;
                split.mode = HotspotMode::dragX;
                split.hitRect = juce::Rectangle<float> (splitX - 8.0f, plot.getY(), 16.0f, plot.getHeight());
                split.mapRect = juce::Rectangle<float> (x0 + w * 0.18f, plot.getY(), w * 0.42f, plot.getHeight());
                split.handlePos = { splitX, plot.getCentreY() }; split.isVerticalLineHandle = true;
                split.paramX = "exciter_freq"; split.minX = 1500.0f; split.maxX = 10000.0f; split.logX = true; split.absoluteX = true; split.unitX = "Hz";
                split.label = "DRAG: SPLIT FREQ";
                split.cursor = juce::MouseCursor::LeftRightResizeCursor;
                out.push_back (split);
            }
            else if (k == K::unmask)
            {
                StageHotspot body;
                body.mode = HotspotMode::dragY;
                body.hitRect = plot; body.mapRect = plot;
                body.paramY = "unmask_amount"; body.minY = 0.0f; body.maxY = 1.0f; body.unitY = "%01";
                body.wheelParam = "unmask_max_cut"; body.wheelMin = 0.0f; body.wheelMax = 24.0f; body.wheelStep = 1.0f; body.wheelUnit = "dB";
                body.rightClickParam = "unmask_sc_source"; body.rightClickCount = 2;
                body.label = juce::String::fromUTF8 ("DRAG: AMOUNT  \xc2\xb7  WHEEL: MAX CUT");
                body.cursor = juce::MouseCursor::UpDownResizeCursor;
                out.push_back (body);

                StageHotspot badge;
                badge.mode = HotspotMode::clickToggle;
                badge.hitRect = juce::Rectangle<float> (plot.getRight() - 96.0f, plot.getY() + 2.0f, 90.0f, 20.0f);
                badge.paramX = "unmask_delta";
                badge.rightClickParam = "unmask_sc_source"; badge.rightClickCount = 2;
                badge.label = juce::String::fromUTF8 ("CLICK: DELTA  \xc2\xb7  R-CLICK: SC SRC");
                out.push_back (badge);
            }
            else if (k == K::vocalVoices)
            {
                StageHotspot body;
                body.mode = HotspotMode::dragXY;
                body.hitRect = plot; body.mapRect = plot;
                body.paramX = "voices_harm_spread"; body.minX = 0.0f; body.maxX = 1.0f; body.unitX = "%01";
                body.paramY = "voices_harm_mix"; body.minY = 0.0f; body.maxY = 1.0f; body.unitY = "%01";
                body.wheelParam = "voices_dim_amount"; body.wheelMin = 0.0f; body.wheelMax = 1.0f; body.wheelStep = 0.05f; body.wheelUnit = "%01";
                body.rightClickParam = "voices_doubler_voices"; body.rightClickCount = 2;
                body.label = juce::String::fromUTF8 ("DRAG: SPREAD / HARMONY  \xc2\xb7  R-CLICK: 2V/4V");
                body.cursor = juce::MouseCursor::DraggingHandCursor;
                out.push_back (body);
            }
            else if (k == K::vinyl)
            {
                namespace hw = j37::hw3d;
                const auto artBox = frame.withTrimmedBottom (14.0f).reduced (2.0f, 0.0f);
                const float tileAspect = static_cast<float> (hw::kVinylTileW) / static_cast<float> (hw::kVinylTileH);
                float dw = artBox.getWidth(), dh = dw / tileAspect;
                if (dh > artBox.getHeight()) { dh = artBox.getHeight(); dw = dh * tileAspect; }
                const auto dst = juce::Rectangle<float> (artBox.getCentreX() - dw * 0.5f,
                                                         artBox.getCentreY() - dh * 0.5f, dw, dh);
                const auto discRect = juce::Rectangle<float> (
                    dst.getX() + hw::kVinylDiscRect.u0 * dw, dst.getY() + hw::kVinylDiscRect.v0 * dh,
                    (hw::kVinylDiscRect.u1 - hw::kVinylDiscRect.u0) * dw,
                    (hw::kVinylDiscRect.v1 - hw::kVinylDiscRect.v0) * dh);

                StageHotspot disc;
                disc.mode = HotspotMode::clickOrDragY;
                disc.hitRect = discRect; disc.mapRect = discRect;
                disc.clickParam = "vinyl_type"; disc.cycleCount = 6;
                disc.rightClickParam = "vinyl_type"; disc.rightClickCount = 6;
                disc.paramY = "vinyl"; disc.minY = 0.0f; disc.maxY = 1.0f; disc.unitY = "%01";
                disc.wheelParam = "vinyl_crackle"; disc.wheelMin = 0.0f; disc.wheelMax = 1.0f; disc.wheelStep = 0.04f; disc.wheelUnit = "%01";
                disc.label = juce::String::fromUTF8 ("CLICK: SWAP DISC  \xc2\xb7  DRAG: WEAR");
                disc.cursor = juce::MouseCursor::DraggingHandCursor;
                out.push_back (disc);

                const auto armRect = juce::Rectangle<float> (
                    dst.getX() + hw::kVinylArmRect.u0 * dw + (hw::kVinylArmRect.u1 - hw::kVinylArmRect.u0) * dw * 0.45f,
                    dst.getY() + hw::kVinylArmRect.v0 * dh,
                    (hw::kVinylArmRect.u1 - hw::kVinylArmRect.u0) * dw * 0.55f,
                    (hw::kVinylArmRect.v1 - hw::kVinylArmRect.v0) * dh);
                StageHotspot arm;
                arm.mode = HotspotMode::clickCycle;
                arm.hitRect = armRect;
                arm.paramX = "vinyl_cartridge"; arm.cycleCount = 3;
                arm.label = "CLICK: SWAP CARTRIDGE";
                out.push_back (arm);

                const float sx = dst.getX() + hw::kVinylStrobePt.x * dw;
                const float sy = dst.getY() + hw::kVinylStrobePt.y * dh;
                StageHotspot strobe;
                strobe.mode = HotspotMode::clickCycle;
                strobe.hitRect = juce::Rectangle<float> (sx - 12.0f, sy - 12.0f, 24.0f, 24.0f);
                strobe.isCircularHover = true;
                strobe.paramX = "vinyl_turntable"; strobe.cycleCount = 3;
                strobe.label = "CLICK: TURNTABLE DRIVE";
                out.push_back (strobe);

                constexpr const char* spdNames[3] { "33 RPM", "45 RPM", "78 RPM" };
                for (int s = 0; s < 3; ++s)
                {
                    const auto lp = hw::kVinylSpeedLeds[static_cast<std::size_t> (s)];
                    const float lx = dst.getX() + lp.x * dw;
                    const float ly = dst.getY() + lp.y * dh;
                    StageHotspot btn;
                    btn.mode = HotspotMode::clickSetValue;
                    btn.hitRect = juce::Rectangle<float> (lx - 10.0f, ly - 10.0f, 20.0f, 20.0f);
                    btn.isCircularHover = true;
                    btn.paramX = "vinyl_speed"; btn.clickValue = static_cast<float> (s);
                    btn.label = spdNames[s];
                    out.push_back (btn);
                }
                // Physical START / STOP power button on front-left of plinth
                out.push_back (makePowerHotspot (dst, 0.118f, 0.558f, 0.198f, 0.640f, false));
            }
            else if (k == K::ampCab)
            {
                namespace hw = j37::hw3d;
                const auto artBox = frame.withTrimmedBottom (8.0f).reduced (2.0f, 0.0f);
                const float tileAspect = static_cast<float> (hw::kExtraHwTileW) / static_cast<float> (hw::kExtraHwTileH);
                float dh = artBox.getHeight(), dw = dh * tileAspect;
                if (dw > artBox.getWidth()) { dw = artBox.getWidth(); dh = dw / tileAspect; }
                const auto dst = juce::Rectangle<float> (artBox.getCentreX() - dw * 0.5f,
                                                         artBox.getCentreY() - dh * 0.5f, dw, dh);
                StageHotspot rig;
                rig.mode = HotspotMode::clickOrDragY;
                rig.hitRect = dst; rig.mapRect = dst;
                rig.clickParam = "cabinet"; rig.cycleCount = 0;
                // Handled directly via right-click/lower cab; use custom step below
                rig.paramY = "sag"; rig.minY = 0.0f; rig.maxY = 1.0f; rig.unitY = "%01";
                rig.wheelParam = "amp_bias"; rig.wheelMin = 0.0f; rig.wheelMax = 1.0f; rig.wheelStep = 0.04f; rig.wheelUnit = "%01";
                rig.label = juce::String::fromUTF8 ("DRAG: SAG  \xc2\xb7  WHEEL: BIAS  \xc2\xb7  CLICK CAB: RIG");
                rig.cursor = juce::MouseCursor::DraggingHandCursor;
                rig.clickParam = "cabinet";
                rig.clickValue = (state.ampCabinet < 0.05f) ? 0.40f
                                 : (state.ampCabinet < 0.55f ? 0.85f : 0.0f);
                // Keep click cycling across 0 -> 0.4 -> 0.85 -> 0
                rig.cycleCount = 0;
                out.push_back (rig);

                const int rigIdx = (state.ampCabinet < 0.05f) ? 0 : (state.ampCabinet < 0.55f ? 1 : 2);
                if (rigIdx == 0)
                {
                    out.push_back (makePowerHotspot (dst, 0.236f, 0.530f, 0.278f, 0.605f, true));
                    out.push_back (makePowerHotspot (dst, 0.640f, 0.595f, 0.722f, 0.662f, false));
                }
                else if (rigIdx == 1)
                {
                    out.push_back (makePowerHotspot (dst, 0.314f, 0.356f, 0.352f, 0.412f, true));
                    out.push_back (makePowerHotspot (dst, 0.592f, 0.382f, 0.648f, 0.432f, false));
                }
                else
                {
                    out.push_back (makePowerHotspot (dst, 0.340f, 0.272f, 0.376f, 0.322f, true));
                    out.push_back (makePowerHotspot (dst, 0.570f, 0.282f, 0.622f, 0.330f, false));
                }
            }
            else if (k == K::preamp || k == K::diBox || mibox::isSaturationFlavorKind (k))
            {
                namespace hw = j37::hw3d;
                const bool tubeKind = k == K::satValve || k == K::satPentode || k == K::satTriode;
                const bool hasExtra = k == K::preamp || k == K::diBox
                                      || k == K::satTransformer || k == K::satTransistor
                                      || k == K::satFold || k == K::satGlass || k == K::satDigital;
                const bool hasArt = tubeKind || hasExtra;
                const auto stageRow = frame.withTrimmedBottom (14.0f).reduced (4.0f, 0.0f);
                const float curveW = hasArt ? juce::jlimit (100.0f, 152.0f, stageRow.getWidth() * 0.22f)
                                            : juce::jlimit (120.0f, 230.0f, stageRow.getWidth() * 0.5f);
                const float curveH = juce::jlimit (64.0f, 118.0f, stageRow.getHeight() - 10.0f);
                const float tileAspect = tubeKind
                                             ? (static_cast<float> (hw::kValveTileW) / static_cast<float> (hw::kValveTileH))
                                             : (static_cast<float> (hw::kExtraHwTileW) / static_cast<float> (hw::kExtraHwTileH));
                const float maxArtW = stageRow.getWidth() - curveW - 14.0f;
                float artH = stageRow.getHeight();
                float artW = hasArt ? (artH * tileAspect) : 0.0f;
                if (hasArt && artW > maxArtW) { artW = maxArtW; artH = artW / tileAspect; }
                const float pairW = (hasArt ? (artW + 14.0f) : 0.0f) + curveW;
                const float startX = stageRow.getCentreX() - pairW * 0.5f;
                const auto artDst = juce::Rectangle<float> (startX, stageRow.getCentreY() - artH * 0.5f, artW, artH);
                const auto curveBox = juce::Rectangle<float> (
                    startX + (hasArt ? (artW + 14.0f) : 0.0f),
                    stageRow.getCentreY() - curveH * 0.5f, curveW, curveH);

                if (k == K::preamp)
                {
                    const auto& kr = hw::kPreampKnobRect;
                    const auto knobRect = juce::Rectangle<float> (
                        artDst.getX() + kr.u0 * artDst.getWidth(), artDst.getY() + kr.v0 * artDst.getHeight(),
                        (kr.u1 - kr.u0) * artDst.getWidth(), (kr.v1 - kr.v0) * artDst.getHeight());
                    StageHotspot knob;
                    knob.mode = HotspotMode::dragY;
                    knob.hitRect = knobRect; knob.mapRect = artDst; knob.isCircularHover = true;
                    knob.paramY = "preamp"; knob.minY = 0.0f; knob.maxY = 1.0f; knob.unitY = "%01";
                    knob.wheelParam = "distortion"; knob.wheelMin = 0.0f; knob.wheelMax = 1.0f; knob.wheelStep = 0.04f; knob.wheelUnit = "%01";
                    knob.label = juce::String::fromUTF8 ("DRAG: PREAMP  \xc2\xb7  WHEEL: DISTORT");
                    knob.cursor = juce::MouseCursor::UpDownResizeCursor;
                    out.push_back (knob);

                    // 48V power toggle + red pilot LED
                    out.push_back (makePowerHotspot (artDst, 0.404f, 0.545f, 0.450f, 0.675f, false));

                    StageHotspot curve;
                    curve.mode = HotspotMode::dragXY;
                    curve.hitRect = curveBox; curve.mapRect = curveBox;
                    curve.paramX = "distortion"; curve.minX = 0.0f; curve.maxX = 1.0f; curve.unitX = "%01";
                    curve.paramY = "preamp"; curve.minY = 0.0f; curve.maxY = 1.0f; curve.unitY = "%01";
                    curve.label = "DRAG: DISTORT / PREAMP";
                    curve.cursor = juce::MouseCursor::DraggingHandCursor;
                    out.push_back (curve);
                }
                else if (k == K::diBox)
                {
                    const auto p1 = hw::kDiBoxLeds[1];
                    // Actual front-panel -15 dB PAD toggle
                    StageHotspot padSw;
                    padSw.mode = HotspotMode::clickCycle;
                    padSw.hitRect = juce::Rectangle<float> (
                        artDst.getX() + 0.562f * artDst.getWidth(),
                        artDst.getY() + 0.568f * artDst.getHeight(),
                        0.064f * artDst.getWidth(),
                        0.120f * artDst.getHeight());
                    padSw.isCircularHover = true;
                    padSw.paramX = "di_pad"; padSw.cycleCount = 4;
                    padSw.label = "CLICK: DI PAD";
                    out.push_back (padSw);

                    StageHotspot xfmrSw;
                    xfmrSw.mode = HotspotMode::clickOrDragY;
                    xfmrSw.hitRect = juce::Rectangle<float> (artDst.getX() + p1.x * artDst.getWidth() - 18.0f,
                                                             artDst.getY() + p1.y * artDst.getHeight() - 18.0f, 36.0f, 36.0f);
                    xfmrSw.isCircularHover = true;
                    xfmrSw.clickParam = "di_transformer"; xfmrSw.clickValue = 0.75f;
                    xfmrSw.paramY = "di_transformer"; xfmrSw.minY = 0.0f; xfmrSw.maxY = 1.0f; xfmrSw.unitY = "%01";
                    xfmrSw.label = "CLICK / DRAG: DI XFMR";
                    out.push_back (xfmrSw);

                    // Top-left 48V PHANTOM green LED powers DI Box ON/OFF
                    out.push_back (makePowerHotspot (artDst, 0.386f, 0.258f, 0.434f, 0.318f, true));

                    StageHotspot curve;
                    curve.mode = HotspotMode::dragXY;
                    curve.hitRect = curveBox; curve.mapRect = curveBox;
                    curve.paramX = "di_load"; curve.minX = 0.0f; curve.maxX = 1.0f; curve.unitX = "%01";
                    curve.paramY = "di"; curve.minY = 0.0f; curve.maxY = 1.0f; curve.unitY = "%01";
                    curve.label = "DRAG: LOAD / DI";
                    curve.cursor = juce::MouseCursor::DraggingHandCursor;
                    out.push_back (curve);
                }
                else
                {
                    const auto pfx = juce::String ("sat_")
                                     + juce::String (mibox::moduleKindName (k)).fromFirstOccurrenceOf ("sat_", false, false);
                    juce::String modelParam;
                    int modelCount = 0;
                    if (k == K::satValve) { modelParam = "valve_type"; modelCount = 6; }
                    else if (k == K::satPentode) { modelParam = "pentode_type"; modelCount = 4; }
                    else if (k == K::satTriode) { modelParam = "triode_type"; modelCount = 4; }
                    else if (k == K::satTransformer) { modelParam = "transformer_type"; modelCount = 5; }
                    else if (k == K::satTransistor) { modelParam = "transistor_type"; modelCount = 4; }
                    else if (k == K::satDigital) { modelParam = "digital_type"; modelCount = 5; }

                    if (hasArt)
                    {
                        StageHotspot hwHs;
                        hwHs.mode = (modelParam.isNotEmpty() && modelCount >= 2)
                                        ? HotspotMode::clickOrDragY
                                        : HotspotMode::dragY;
                        hwHs.hitRect = artDst; hwHs.mapRect = artDst;
                        hwHs.clickParam = modelParam; hwHs.cycleCount = modelCount;
                        hwHs.rightClickParam = modelParam; hwHs.rightClickCount = modelCount;
                        hwHs.paramY = pfx + "_drive"; hwHs.minY = 0.0f; hwHs.maxY = 1.0f; hwHs.unitY = "%01";
                        hwHs.wheelParam = pfx + "_tone"; hwHs.wheelMin = 0.0f; hwHs.wheelMax = 1.0f; hwHs.wheelStep = 0.04f; hwHs.wheelUnit = "%01";
                        hwHs.label = (modelParam.isNotEmpty() && modelCount >= 2)
                                         ? juce::String::fromUTF8 ("CLICK: SWAP MODEL  \xc2\xb7  DRAG: DRIVE")
                                         : juce::String ("DRAG: DRIVE");
                        hwHs.cursor = juce::MouseCursor::DraggingHandCursor;
                        out.push_back (hwHs);

                        if (tubeKind)
                            out.push_back (makePowerHotspot (artDst, 0.184f, 0.630f, 0.278f, 0.735f, false));
                        else if (k == K::satTransistor)
                            out.push_back (makePowerHotspot (artDst, 0.642f, 0.696f, 0.695f, 0.785f, true));
                        else if (k == K::satTransformer)
                            out.push_back (makePowerHotspot (artDst, 0.418f, 0.658f, 0.464f, 0.736f, false));
                        else if (k == K::satFold)
                            out.push_back (makePowerHotspot (artDst, 0.495f, 0.562f, 0.592f, 0.682f, false));
                        else if (k == K::satGlass)
                            out.push_back (makePowerHotspot (artDst, 0.606f, 0.642f, 0.652f, 0.730f, true));
                        else if (k == K::satDigital)
                            out.push_back (makePowerHotspot (artDst, 0.620f, 0.585f, 0.672f, 0.718f, false));
                    }

                    StageHotspot curve;
                    curve.mode = HotspotMode::dragXY;
                    curve.hitRect = curveBox; curve.mapRect = curveBox;
                    curve.paramX = pfx + "_bias"; curve.minX = 0.0f; curve.maxX = 1.0f; curve.unitX = "%01";
                    curve.paramY = pfx + "_drive"; curve.minY = 0.0f; curve.maxY = 1.0f; curve.unitY = "%01";
                    curve.wheelParam = pfx + "_tone"; curve.wheelMin = 0.0f; curve.wheelMax = 1.0f; curve.wheelStep = 0.04f; curve.wheelUnit = "%01";
                    curve.label = juce::String::fromUTF8 ("DRAG: BIAS / DRIVE  \xc2\xb7  WHEEL: TONE");
                    curve.cursor = juce::MouseCursor::DraggingHandCursor;
                    out.push_back (curve);
                }
            }
            else if (mibox::isFxModuleKind (k) && state.fxPrimaryParamId.isNotEmpty())
            {
                StageHotspot fx;
                fx.mode = HotspotMode::dragXY;
                fx.hitRect = plot; fx.mapRect = plot;
                fx.paramX = state.fxPrimaryParamId; fx.minX = 0.0f; fx.maxX = 1.0f; fx.unitX = "%01";
                if (state.fxSecondaryParamId.isNotEmpty())
                {
                    fx.paramY = state.fxSecondaryParamId; fx.minY = 0.0f; fx.maxY = 1.0f; fx.unitY = "%01";
                    fx.label = "DRAG: " + state.fxPrimaryParamId.fromFirstOccurrenceOf ("fx_", false, false).toUpperCase().replaceCharacter ('_', ' ')
                               + " / " + state.fxSecondaryParamId.fromFirstOccurrenceOf ("fx_", false, false).toUpperCase().replaceCharacter ('_', ' ');
                }
                else
                {
                    fx.mode = HotspotMode::dragY;
                    fx.paramY = state.fxPrimaryParamId; fx.minY = 0.0f; fx.maxY = 1.0f; fx.unitY = "%01";
                    fx.label = "DRAG: " + state.fxPrimaryParamId.fromFirstOccurrenceOf ("fx_", false, false).toUpperCase().replaceCharacter ('_', ' ');
                }
                fx.cursor = juce::MouseCursor::DraggingHandCursor;
                out.push_back (fx);
            }

            if (state.bypassed)
            {
                const bool is3D = (k == K::vinyl || k == K::satValve || k == K::satPentode
                                   || k == K::satTriode || k == K::preamp || k == K::diBox
                                   || k == K::satTransformer || k == K::satTransistor
                                   || k == K::satFold || k == K::satGlass || k == K::satDigital
                                   || k == K::ampCab);
                if (! is3D)
                {
                    StageHotspot bp;
                    bp.mode = HotspotMode::clickBypass;
                    bp.hitRect = juce::Rectangle<float> (
                        frame.getCentreX() - 38.0f, frame.getBottom() - 24.0f, 76.0f, 17.0f);
                    bp.label = juce::String::fromUTF8 ("POWER: OFF \xe2\x86\x92 ON");
                    bp.cursor = juce::MouseCursor::PointingHandCursor;
                    out.push_back (bp);
                }
            }

            return out;
        }

        void paintInteractionOverlay (juce::Graphics& g, juce::Rectangle<float> frame,
                                      juce::Rectangle<float> plot) const
        {
            const auto hotspots = buildHotspots (frame, plot);
            const int activeIdx = dragActive ? dragHotspotIdx : hoveredHotspotIdx;

            for (int i = 0; i < static_cast<int> (hotspots.size()); ++i)
            {
                const auto& hs = hotspots[static_cast<std::size_t> (i)];
                const bool isActive = (i == activeIdx);

                if (hs.drawHandle)
                {
                    const float r = isActive ? 6.0f : 4.2f;
                    g.setColour (state.accent.withAlpha (isActive ? 0.34f : 0.18f));
                    g.fillEllipse (hs.handlePos.x - r - 3.0f, hs.handlePos.y - r - 3.0f,
                                   (r + 3.0f) * 2.0f, (r + 3.0f) * 2.0f);
                    g.setColour (isActive ? juce::Colours::white : state.accent);
                    g.fillEllipse (hs.handlePos.x - r, hs.handlePos.y - r, r * 2.0f, r * 2.0f);
                    g.setColour (state.darkTheme ? juce::Colour (0xcc080b10) : state.bg);
                    g.drawEllipse (hs.handlePos.x - r, hs.handlePos.y - r, r * 2.0f, r * 2.0f, 1.25f);
                }
                else if (hs.isVerticalLineHandle && isActive)
                {
                    g.setColour (state.accent.withAlpha (0.85f));
                    g.fillRoundedRectangle (hs.handlePos.x - 1.5f, hs.hitRect.getY() + 4.0f,
                                            3.0f, hs.hitRect.getHeight() - 8.0f, 1.5f);
                }
                else if (hs.isHorizontalLineHandle && isActive)
                {
                    g.setColour (state.accent.withAlpha (0.85f));
                    g.fillRoundedRectangle (hs.hitRect.getX() + 4.0f, hs.handlePos.y - 1.5f,
                                            hs.hitRect.getWidth() - 8.0f, 3.0f, 1.5f);
                }

                if (isActive && ! hs.drawHandle && ! hs.isVerticalLineHandle && ! hs.isHorizontalLineHandle)
                {
                    if (hs.isCircularHover)
                    {
                        const float rr = juce::jmin (hs.hitRect.getWidth(), hs.hitRect.getHeight()) * 0.48f;
                        const auto ringCol = (hs.mode == HotspotMode::clickBypass && state.bypassed)
                                                 ? juce::Colour (0xff34d399)
                                                 : state.accent;
                        g.setColour (ringCol.withAlpha (0.72f));
                        g.drawEllipse (hs.hitRect.getCentreX() - rr, hs.hitRect.getCentreY() - rr,
                                       rr * 2.0f, rr * 2.0f, 1.6f);
                    }
                    else if (hs.mode == HotspotMode::clickToggle || hs.mode == HotspotMode::clickCycle
                             || hs.mode == HotspotMode::clickSetValue || hs.mode == HotspotMode::clickBypass)
                    {
                        const auto boxCol = (hs.mode == HotspotMode::clickBypass && state.bypassed)
                                                ? juce::Colour (0xff34d399)
                                                : state.accent;
                        g.setColour (boxCol.withAlpha (0.76f));
                        g.drawRoundedRectangle (hs.hitRect.expanded (1.0f), 4.0f, 1.5f);
                    }
                }
            }

            // Floating compact hint / live value pill strictly while hovering or dragging
            if ((dragActive || hoveredHotspotIdx >= 0 || mbDragKind != MbDragKind::none || mbHoverTag.isNotEmpty())
                && activeHintText.isNotEmpty())
            {
                auto hintFont = j37panel::numericFont (9.2f, juce::Font::bold);
                hintFont.setExtraKerningFactor (0.04f);
                g.setFont (hintFont);
                const float tw = juce::GlyphArrangement::getStringWidth (hintFont, activeHintText);
                const float pw = juce::jmin (frame.getWidth() - 24.0f, tw + 18.0f);
                const float pillY = isMbOrOttActive() ? (frame.getBottom() - 48.0f) : (frame.getY() + 6.0f);
                const auto pill = juce::Rectangle<float> (frame.getCentreX() - pw * 0.5f,
                                                          pillY, pw, 18.0f);
                g.setColour (state.darkTheme ? juce::Colour (0xd8070a10) : state.bg.withAlpha (0.94f));
                g.fillRoundedRectangle (pill, 5.0f);
                g.setColour (state.accent.withAlpha ((dragActive || mbDragKind != MbDragKind::none) ? 0.85f : 0.48f));
                g.drawRoundedRectangle (pill, 5.0f, 1.0f);
                g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.94f) : state.text);
                g.drawText (activeHintText, pill.toNearestInt(), juce::Justification::centred, true);
            }
        }

        // =====================================================================
        //  Dedicated MB (Pro-MB style) & OTT (Xfer OTT style) Stages
        // =====================================================================
        enum class MbDragKind
        {
            none,
            mbXover,
            mbThresh,
            ottXover,
            ottUpThresh,
            ottDownThresh,
            ottBandGain
        };

        bool isMbOrOttActive() const noexcept
        {
            return state.kind == mibox::ModuleKind::insertComp
                   && (state.compMode == 6 || state.compMode == 7);
        }

        static juce::Colour mbBandColour (int b, bool darkTheme) noexcept
        {
            static constexpr juce::uint32 kDark[6] {
                0xfff59e0bu, // Low amber
                0xff34d399u, // Low-mid emerald
                0xff38bdf8u, // Mid sky
                0xffa78bfau, // Upper-mid violet
                0xfff472b6u, // High rose
                0xfffb923cu  // Air coral
            };
            static constexpr juce::uint32 kLight[6] {
                0xffb45309u,
                0xff047857u,
                0xff0369a1u,
                0xff6d28d9u,
                0xffbe185du,
                0xffc2410cu
            };
            const auto idx = static_cast<std::size_t> (juce::jlimit (0, 5, b));
            return juce::Colour (darkTheme ? kDark[idx] : kLight[idx]);
        }

        static juce::Colour ottBandColour (int b, int numBands, bool darkTheme) noexcept
        {
            if (numBands <= 3)
            {
                static constexpr juce::uint32 kDark3[3]  { 0xfff59e0bu, 0xff34d399u, 0xff38bdf8u };
                static constexpr juce::uint32 kLight3[3] { 0xffb45309u, 0xff047857u, 0xff0369a1u };
                const auto idx = static_cast<std::size_t> (juce::jlimit (0, 2, b));
                return juce::Colour (darkTheme ? kDark3[idx] : kLight3[idx]);
            }
            return mbBandColour (b, darkTheme);
        }

        static const char* ottBandLabel (int b, int numBands) noexcept
        {
            static constexpr const char* k3[3] { "LOW", "MID", "HIGH" };
            static constexpr const char* k4[4] { "SUB", "LOW", "MID", "HIGH" };
            static constexpr const char* k5[5] { "SUB", "LOW", "MID", "HI-M", "HIGH" };
            static constexpr const char* k6[6] { "SUB", "LOW", "LO-M", "HI-M", "HIGH", "AIR" };
            if (numBands <= 3) return k3[juce::jlimit (0, 2, b)];
            if (numBands == 4) return k4[juce::jlimit (0, 3, b)];
            if (numBands == 5) return k5[juce::jlimit (0, 4, b)];
            return k6[juce::jlimit (0, 5, b)];
        }

        static juce::String formatShortHz (float hz)
        {
            if (hz >= 1000.0f)
                return juce::String (hz * 0.001f, hz >= 10000.0f ? 0 : 1) + "k";
            return juce::String (juce::roundToInt (hz));
        }

        static float mbHzToX (float hz, juce::Rectangle<float> canvas) noexcept
        {
            const float f = juce::jlimit (20.0f, 20000.0f, hz);
            return canvas.getX() + (std::log10 (f / 20.0f) / 3.0f) * canvas.getWidth();
        }

        static float mbXToHz (float x, juce::Rectangle<float> canvas) noexcept
        {
            const float u = juce::jlimit (0.0f, 1.0f, (x - canvas.getX()) / juce::jmax (1.0f, canvas.getWidth()));
            return 20.0f * std::pow (10.0f, u * 3.0f);
        }

        static float mbDbToY (float db, juce::Rectangle<float> canvas) noexcept
        {
            const float u = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            return canvas.getBottom() - u * canvas.getHeight();
        }

        static float mbYToDb (float y, juce::Rectangle<float> canvas) noexcept
        {
            const float u = juce::jlimit (0.0f, 1.0f, (canvas.getBottom() - y) / juce::jmax (1.0f, canvas.getHeight()));
            return -60.0f + u * 60.0f;
        }

        struct MbLayout
        {
            juce::Rectangle<float> topBar;
            juce::Rectangle<float> canvas;
            std::array<juce::Rectangle<float>, 6> bandPills {};
            std::array<juce::Rectangle<float>, 4> countPills {}; // 3,4,5,6
            juce::Rectangle<float> msPill;
            juce::Rectangle<float> linkPill;
            juce::Rectangle<float> resetPill;
            std::array<float, 6> xLeft {};
            std::array<float, 6> xRight {};
            std::array<juce::Rectangle<float>, 6> soloRects {};
            std::array<juce::Rectangle<float>, 6> bypassRects {};
            int numBands = 4;
        };

        MbLayout computeMbLayout (juce::Rectangle<float> plot) const noexcept
        {
            MbLayout L {};
            const auto area = plot.withTrimmedBottom (22.0f).reduced (2.0f, 0.0f);
            L.topBar = juce::Rectangle<float> (area.getX(), area.getY(), area.getWidth(), 19.0f);
            L.canvas = juce::Rectangle<float> (area.getX(), L.topBar.getBottom() + 4.0f,
                                               area.getWidth(), juce::jmax (36.0f, area.getBottom() - L.topBar.getBottom() - 4.0f));
            L.numBands = juce::jlimit (2, 6, state.compMbConfig.mb.numBands);

            // Top bar left: B1..BN
            float bx = L.topBar.getX();
            for (int b = 0; b < L.numBands; ++b)
            {
                L.bandPills[static_cast<std::size_t> (b)] = { bx, L.topBar.getY() + 1.0f, 28.0f, 17.0f };
                bx += 31.0f;
            }

            // Top bar right: RST | LINK | M/S | 3 4 5 6
            float rx = L.topBar.getRight();
            L.resetPill = { rx - 30.0f, L.topBar.getY() + 1.0f, 30.0f, 17.0f };
            rx -= 34.0f;
            L.linkPill = { rx - 38.0f, L.topBar.getY() + 1.0f, 38.0f, 17.0f };
            rx -= 42.0f;
            L.msPill = { rx - 32.0f, L.topBar.getY() + 1.0f, 32.0f, 17.0f };
            rx -= 38.0f;
            for (int i = 3; i >= 0; --i)
            {
                L.countPills[static_cast<std::size_t> (i)] = { rx - 19.0f, L.topBar.getY() + 1.0f, 19.0f, 17.0f };
                rx -= 21.0f;
            }

            // Band horizontal spans
            float prevX = L.canvas.getX();
            for (int b = 0; b < L.numBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                L.xLeft[bi] = prevX;
                if (b < L.numBands - 1)
                {
                    const float xov = mbHzToX (state.compMbConfig.mb.crossoversHz[bi], L.canvas);
                    L.xRight[bi] = juce::jlimit (prevX + 18.0f, L.canvas.getRight() - 18.0f * static_cast<float> (L.numBands - 1 - b), xov);
                }
                else
                {
                    L.xRight[bi] = L.canvas.getRight();
                }
                prevX = L.xRight[bi];

                const float bw = L.xRight[bi] - L.xLeft[bi];
                if (bw >= 44.0f)
                {
                    L.soloRects[bi] = { L.xLeft[bi] + 4.0f, L.canvas.getY() + 4.0f, 15.0f, 14.0f };
                    L.bypassRects[bi] = { L.xLeft[bi] + 21.0f, L.canvas.getY() + 4.0f, 15.0f, 14.0f };
                }
            }
            return L;
        }

        struct OttLayout
        {
            int numBands = 3;
            juce::Rectangle<float> topBar;
            juce::Rectangle<float> badge;
            std::array<juce::Rectangle<float>, 4> countPills {}; // 3,4,5,6
            std::array<juce::Rectangle<float>, 5> xoPills {};
            juce::Rectangle<float> resetPill;
            std::array<juce::Rectangle<float>, 6> rows {};       // indexed by band 0=lowest .. numBands-1=highest
            std::array<juce::Rectangle<float>, 6> soloRects {};
            std::array<juce::Rectangle<float>, 6> bypassRects {};
            std::array<juce::Rectangle<float>, 6> meterRects {};
            std::array<juce::Rectangle<float>, 6> gainRects {};
        };

        OttLayout computeOttLayout (juce::Rectangle<float> plot) const noexcept
        {
            OttLayout L {};
            L.numBands = juce::jlimit (3, 6, state.compMbConfig.ott.numBands);
            const auto area = plot.withTrimmedBottom (22.0f).reduced (2.0f, 0.0f);
            L.topBar = { area.getX(), area.getY(), area.getWidth(), 19.0f };
            L.badge = { L.topBar.getX(), L.topBar.getY() + 1.0f, 36.0f, 17.0f };

            float lx = L.badge.getRight() + 5.0f;
            for (int i = 0; i < 4; ++i)
            {
                L.countPills[static_cast<std::size_t> (i)] = { lx, L.topBar.getY() + 1.0f, 19.0f, 17.0f };
                lx += 21.0f;
            }

            L.resetPill = { L.topBar.getRight() - 32.0f, L.topBar.getY() + 1.0f, 32.0f, 17.0f };

            const int numXo = L.numBands - 1;
            const float xoZoneL = lx + 8.0f;
            const float xoZoneR = L.resetPill.getX() - 8.0f;
            const float availW = juce::jmax (40.0f, xoZoneR - xoZoneL);
            const float xoGap = 5.0f;
            const float maxPillW = (numXo <= 2) ? 56.0f : 44.0f;
            const float pillW = juce::jlimit (28.0f, maxPillW,
                                              (availW - xoGap * static_cast<float> (numXo - 1)) / static_cast<float> (numXo));
            const float totalXoW = pillW * static_cast<float> (numXo) + xoGap * static_cast<float> (numXo - 1);
            float xx = xoZoneL + (availW - totalXoW) * 0.5f;
            for (int k = 0; k < numXo; ++k)
            {
                L.xoPills[static_cast<std::size_t> (k)] = { xx, L.topBar.getY() + 1.0f, pillW, 17.0f };
                xx += pillW + xoGap;
            }

            const auto body = juce::Rectangle<float> (area.getX(), L.topBar.getBottom() + 5.0f,
                                                      area.getWidth(), juce::jmax (54.0f, area.getBottom() - L.topBar.getBottom() - 5.0f));
            const float gap = L.numBands >= 5 ? 3.5f : 5.0f;
            const float rowH = juce::jmax (16.0f, (body.getHeight() - gap * static_cast<float> (L.numBands - 1))
                                                      / static_cast<float> (L.numBands));
            const float leftW = juce::jlimit (76.0f, 102.0f, body.getWidth() * 0.16f);
            const float rightW = juce::jlimit (80.0f, 130.0f, body.getWidth() * 0.21f);
            const float sbH = juce::jlimit (12.0f, 17.0f, rowH - 5.0f);
            const float sbYOff = sbH * 0.5f;
            const float gainH = juce::jlimit (13.0f, 18.0f, rowH - 4.0f);

            // Top visual row = highest band (numBands - 1), bottom = lowest (0)
            for (int vr = 0; vr < L.numBands; ++vr)
            {
                const int b = L.numBands - 1 - vr;
                const auto bi = static_cast<std::size_t> (b);
                const juce::Rectangle<float> row { body.getX(), body.getY() + static_cast<float> (vr) * (rowH + gap),
                                                   body.getWidth(), rowH };
                L.rows[bi] = row;
                L.soloRects[bi] = { row.getX() + leftW - 35.0f, row.getCentreY() - sbYOff, 15.5f, sbH };
                L.bypassRects[bi] = { row.getX() + leftW - 17.5f, row.getCentreY() - sbYOff, 15.5f, sbH };
                L.meterRects[bi] = { row.getX() + leftW + 8.0f, row.getY() + 2.5f,
                                     juce::jmax (60.0f, row.getWidth() - leftW - rightW - 20.0f),
                                     juce::jmax (11.0f, row.getHeight() - 5.0f) };
                L.gainRects[bi] = { row.getRight() - rightW - 4.0f, row.getCentreY() - gainH * 0.5f,
                                    rightW - 4.0f, gainH };
            }
            return L;
        }

        void seedMbConfigFromApvts (j37dsp::MultibandDynamics::ExtendedConfig& cfg) const
        {
            if (cfg.mb.customPerBand)
                return;
            const auto pfx = "ins_comp" + juce::String (juce::jmax (1, state.insertInstance)) + "_";
            const float gThr = readParam (pfx + "thresh", state.compThreshDb);
            const float gRat = readParam (pfx + "ratio", state.compRatio);
            const float gAtt = readParam (pfx + "attack", 10.0f);
            const float gRel = readParam (pfx + "release", 120.0f);
            const float gKnee = readParam (pfx + "knee", state.compKneeDb);
            const float gRng = readParam (pfx + "mb_range", 24.0f);
            const float gUp = readParam (pfx + "upward", state.compUpward);
            for (std::size_t b = 0; b < 6; ++b)
            {
                auto& bd = cfg.mb.bands[b];
                bd.thresholdDb = gThr;
                bd.ratio = gRat;
                bd.attackMs = gAtt;
                bd.releaseMs = gRel;
                bd.kneeDb = gKnee;
                bd.rangeDb = gRng;
                bd.upward01 = gUp;
                bd.makeupDb = 0.0f;
            }
            cfg.mb.customPerBand = true;
        }

        void emitMbConfig (const j37dsp::MultibandDynamics::ExtendedConfig& cfg,
                           int selBand, bool linkAll)
        {
            state.compMbConfig = cfg;
            state.compMbSelectedBand = juce::jlimit (0, juce::jmax (0, cfg.mb.numBands - 1), selBand);
            state.compMbLinkAll = linkAll;
            if (onMultibandConfigChanged)
                onMultibandConfigChanged (juce::jmax (1, state.insertInstance), cfg,
                                          state.compMbSelectedBand, state.compMbLinkAll);
        }

        void paintMultibandCompStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto L = computeMbLayout (plot);
            if (L.canvas.getWidth() < 80.0f || L.canvas.getHeight() < 36.0f)
                return;

            const auto& mb = state.compMbConfig.mb;
            const int sel = juce::jlimit (0, L.numBands - 1, state.compMbSelectedBand);
            const auto pfx = "ins_comp" + juce::String (juce::jmax (1, state.insertInstance)) + "_";
            const float gThr = readParam (pfx + "thresh", state.compThreshDb);

            bool anySolo = false;
            for (int b = 0; b < L.numBands; ++b)
                anySolo = anySolo || mb.bands[static_cast<std::size_t> (b)].solo;

            // --- Top mini-toolbar ---
            g.setFont (j37panel::numericFont (8.8f, juce::Font::bold));
            for (int b = 0; b < L.numBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                const auto r = L.bandPills[bi];
                const auto col = mbBandColour (b, state.darkTheme);
                const bool isSel = (b == sel);
                const bool isByp = mb.bands[bi].bypass;
                const bool isSolo = mb.bands[bi].solo;
                g.setColour (isSel ? col.withAlpha (0.28f)
                                   : (state.darkTheme ? juce::Colour (0x800a0e14) : state.bg.darker (0.06f)));
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (isSel ? col : (isSolo ? juce::Colour (0xfff59e0b) : state.muted.withAlpha (0.28f)));
                g.drawRoundedRectangle (r, 4.0f, isSel ? 1.4f : 0.9f);
                g.setColour (isByp ? state.muted.withAlpha (0.45f) : (isSel ? state.text : state.muted));
                g.drawText ("B" + juce::String (b + 1), r.toNearestInt(), juce::Justification::centred, false);
                if (isSolo)
                {
                    g.setColour (juce::Colour (0xfff59e0b));
                    g.fillEllipse (r.getRight() - 5.0f, r.getY() + 2.0f, 3.5f, 3.5f);
                }
            }

            // Band-count pills: 3 4 5 6
            for (int i = 0; i < 4; ++i)
            {
                const int cnt = 3 + i;
                const auto r = L.countPills[static_cast<std::size_t> (i)];
                const bool active = (L.numBands == cnt);
                g.setColour (active ? state.accent.withAlpha (0.26f)
                                    : (state.darkTheme ? juce::Colour (0x700a0e14) : state.bg.darker (0.05f)));
                g.fillRoundedRectangle (r, 3.5f);
                g.setColour (active ? state.accent : state.muted.withAlpha (0.24f));
                g.drawRoundedRectangle (r, 3.5f, 0.9f);
                g.setColour (active ? state.text : state.muted);
                g.drawText (juce::String (cnt), r.toNearestInt(), juce::Justification::centred, false);
            }

            // M/S toggle pill for selected MB band
            const bool selMs = mb.bands[static_cast<std::size_t> (sel)].midSide;
            g.setColour (selMs ? state.accent.withAlpha (0.30f)
                               : (state.darkTheme ? juce::Colour (0x700a0e14) : state.bg.darker (0.05f)));
            g.fillRoundedRectangle (L.msPill, 3.5f);
            g.setColour (selMs ? state.accent : state.muted.withAlpha (0.26f));
            g.drawRoundedRectangle (L.msPill, 3.5f, 0.9f);
            g.setColour (selMs ? state.text : state.muted);
            g.drawText ("M/S", L.msPill.toNearestInt(), juce::Justification::centred, false);

            // LINK pill
            g.setColour (state.compMbLinkAll ? state.accent.withAlpha (0.30f)
                                             : (state.darkTheme ? juce::Colour (0x700a0e14) : state.bg.darker (0.05f)));
            g.fillRoundedRectangle (L.linkPill, 3.5f);
            g.setColour (state.compMbLinkAll ? state.accent : state.muted.withAlpha (0.26f));
            g.drawRoundedRectangle (L.linkPill, 3.5f, 0.9f);
            g.setColour (state.compMbLinkAll ? state.text : state.muted);
            g.drawText ("LINK", L.linkPill.toNearestInt(), juce::Justification::centred, false);

            // RST pill
            g.setColour (state.darkTheme ? juce::Colour (0x700a0e14) : state.bg.darker (0.05f));
            g.fillRoundedRectangle (L.resetPill, 3.5f);
            g.setColour (state.muted.withAlpha (0.28f));
            g.drawRoundedRectangle (L.resetPill, 3.5f, 0.9f);
            g.setColour (state.muted);
            g.drawText ("RST", L.resetPill.toNearestInt(), juce::Justification::centred, false);

            // --- Main Log-Hz Canvas ---
            g.setColour (state.darkTheme ? juce::Colour (0x88070a10) : state.bg.darker (0.05f).withAlpha (0.86f));
            g.fillRoundedRectangle (L.canvas, 6.0f);
            paintSpectrumBackdrop (g, L.canvas.reduced (1.0f));

            // Grid lines (Hz + dB)
            static constexpr float gridHz[8] { 60.0f, 120.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 10000.0f };
            static constexpr const char* gridLbl[8] { "60", "120", "250", "500", "1k", "2k", "4k", "10k" };
            g.setFont (j37panel::numericFont (7.8f, juce::Font::plain));
            for (int i = 0; i < 8; ++i)
            {
                const float gx = mbHzToX (gridHz[i], L.canvas);
                g.setColour (state.muted.withAlpha (state.darkTheme ? 0.11f : 0.16f));
                g.drawVerticalLine (juce::roundToInt (gx), L.canvas.getY() + 1.0f, L.canvas.getBottom() - 12.0f);
                bool nearXover = false;
                for (int k = 0; k < L.numBands - 1; ++k)
                    if (std::abs (gx - L.xRight[static_cast<std::size_t> (k)]) < 20.0f)
                        nearXover = true;
                if (! nearXover)
                {
                    g.setColour (state.muted.withAlpha (state.darkTheme ? 0.48f : 0.68f));
                    g.drawText (gridLbl[i], juce::Rectangle<int> (juce::roundToInt (gx) - 12,
                                                                  juce::roundToInt (L.canvas.getBottom()) - 12, 24, 11),
                                juce::Justification::centred, false);
                }
            }
            for (float db : { -12.0f, -24.0f, -36.0f, -48.0f })
            {
                const float gy = mbDbToY (db, L.canvas);
                g.setColour (state.muted.withAlpha (state.darkTheme ? 0.09f : 0.13f));
                g.drawHorizontalLine (juce::roundToInt (gy), L.canvas.getX() + 1.0f, L.canvas.getRight() - 1.0f);
            }

            // Per-band zones: tint, live input level, threshold bar, live GR fill, S/B badges
            for (int b = 0; b < L.numBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                const auto& bd = mb.bands[bi];
                const auto col = mbBandColour (b, state.darkTheme);
                const bool isSel = (b == sel);
                const bool audible = (! anySolo || bd.solo) && ! bd.bypass;
                const juce::Rectangle<float> br { L.xLeft[bi], L.canvas.getY() + 1.0f,
                                                  L.xRight[bi] - L.xLeft[bi], L.canvas.getHeight() - 2.0f };

                g.setColour (col.withAlpha (isSel ? (state.darkTheme ? 0.14f : 0.12f)
                                                  : (audible ? (state.darkTheme ? 0.055f : 0.045f) : 0.015f)));
                g.fillRect (br);

                if (isSel)
                {
                    g.setColour (col.withAlpha (0.55f));
                    g.drawRect (br.reduced (0.5f), 1.2f);
                }

                // Live input level rising from bottom
                const float inNorm = juce::jlimit (0.0f, 1.0f, (state.compBandInputDb[bi] + 60.0f) / 60.0f);
                if (inNorm > 0.01f)
                {
                    const float inH = inNorm * (br.getHeight() - 14.0f);
                    const float inY = br.getBottom() - 12.0f - inH;
                    g.setColour (col.withAlpha (audible ? 0.24f : 0.08f));
                    g.fillRect (br.getX() + 2.0f, inY, juce::jmax (2.0f, br.getWidth() - 4.0f), inH);
                    g.setColour (col.withAlpha (audible ? 0.72f : 0.20f));
                    g.fillRect (br.getX() + 2.0f, inY, juce::jmax (2.0f, br.getWidth() - 4.0f), 1.8f);
                }

                // Live dynamic GR fill from threshold/midline
                const float grDb = juce::jlimit (-24.0f, 15.0f, state.compBandGrDb[bi]);
                const float thrDb = mb.customPerBand ? bd.thresholdDb : gThr;
                const float thrY = juce::jlimit (br.getY() + 20.0f, br.getBottom() - 14.0f, mbDbToY (thrDb, L.canvas));
                if (grDb < -0.05f && audible)
                {
                    const float h = juce::jlimit (2.0f, br.getHeight() * 0.45f, (-grDb / 24.0f) * br.getHeight() * 0.45f);
                    g.setColour (juce::Colour (0xfff59e0b).withAlpha (0.34f));
                    g.fillRect (br.getX() + 2.0f, br.getY() + 20.0f, juce::jmax (2.0f, br.getWidth() - 4.0f), h);
                }
                else if (grDb > 0.05f && audible)
                {
                    const float h = juce::jlimit (2.0f, br.getHeight() * 0.35f, (grDb / 15.0f) * br.getHeight() * 0.35f);
                    g.setColour (juce::Colour (0xff34d399).withAlpha (0.34f));
                    g.fillRect (br.getX() + 2.0f, thrY - h, juce::jmax (2.0f, br.getWidth() - 4.0f), h);
                }

                // Draggable horizontal Threshold bar
                const bool thrActive = (mbDragKind == MbDragKind::mbThresh && mbDragIndex == b)
                                       || mbHoverTag == ("mb_thr_" + juce::String (b));
                g.setColour (col.withAlpha (audible ? (thrActive || isSel ? 0.96f : 0.70f) : 0.25f));
                g.fillRoundedRectangle (br.getX() + 3.0f, thrY - (thrActive ? 1.8f : 1.1f),
                                        juce::jmax (4.0f, br.getWidth() - 6.0f), thrActive ? 3.6f : 2.2f, 1.5f);
                if (isSel || thrActive)
                {
                    const float gx = br.getCentreX();
                    g.setColour (col);
                    g.fillRoundedRectangle (gx - 11.0f, thrY - 3.5f, 22.0f, 7.0f, 3.5f);
                }

                // Solo / Bypass mini-buttons + GR readout
                if (br.getWidth() >= 44.0f)
                {
                    const auto sr = L.soloRects[bi];
                    const auto byr = L.bypassRects[bi];
                    g.setFont (j37panel::numericFont (7.6f, juce::Font::bold));

                    g.setColour (bd.solo ? juce::Colour (0xfff59e0b)
                                         : (state.darkTheme ? juce::Colour (0x990b0f16) : state.bg.darker (0.10f)));
                    g.fillRoundedRectangle (sr, 2.5f);
                    g.setColour (bd.solo ? juce::Colour (0xff10141b) : state.muted);
                    g.drawText ("S", sr.toNearestInt(), juce::Justification::centred, false);

                    g.setColour (bd.bypass ? juce::Colour (0xffef4444).withAlpha (0.85f)
                                           : (state.darkTheme ? juce::Colour (0x990b0f16) : state.bg.darker (0.10f)));
                    g.fillRoundedRectangle (byr, 2.5f);
                    g.setColour (bd.bypass ? juce::Colours::white : state.muted);
                    g.drawText ("B", byr.toNearestInt(), juce::Justification::centred, false);

                    if (br.getWidth() >= 76.0f && std::abs (grDb) > 0.08f && audible)
                    {
                        g.setColour (grDb < 0.0f ? juce::Colour (0xfff59e0b) : juce::Colour (0xff34d399));
                        const juce::String txt = (grDb > 0.0f ? "+" : "") + juce::String (grDb, 1);
                        g.drawText (txt, juce::Rectangle<int> (juce::roundToInt (byr.getRight() + 3.0f),
                                                               juce::roundToInt (sr.getY()),
                                                               juce::jmax (24, juce::roundToInt (br.getRight() - byr.getRight() - 6.0f)), 14),
                                    juce::Justification::centredLeft, false);
                    }
                }
            }

            // Continuous combined dynamic gain curve across full canvas (-18..+18 dB around center)
            {
                juce::Path gainCurve;
                const float midY = L.canvas.getCentreY() - 2.0f;
                const float spanH = L.canvas.getHeight() * 0.34f;
                constexpr int pts = 96;
                for (int i = 0; i <= pts; ++i)
                {
                    const float u = static_cast<float> (i) / static_cast<float> (pts);
                    const float x = L.canvas.getX() + u * L.canvas.getWidth();
                    const float hz = mbXToHz (x, L.canvas);
                    const float logHz = std::log10 (hz);
                    // Smooth blend across band boundaries
                    float num = 0.0f, den = 0.0f;
                    for (int b = 0; b < L.numBands; ++b)
                    {
                        const auto bi = static_cast<std::size_t> (b);
                        const float fLo = (b == 0) ? 20.0f : mb.crossoversHz[static_cast<std::size_t> (b - 1)];
                        const float fHi = (b == L.numBands - 1) ? 20000.0f : mb.crossoversHz[bi];
                        const float lLo = std::log10 (juce::jmax (20.0f, fLo));
                        const float lHi = std::log10 (juce::jmax (fLo * 1.05f, fHi));
                        const float d = (logHz < lLo) ? (lLo - logHz) : ((logHz > lHi) ? (logHz - lHi) : 0.0f);
                        const float w = std::exp (-d * d * 280.0f);
                        const float val = mb.bands[bi].bypass ? 0.0f
                                        : ((mb.customPerBand ? mb.bands[bi].makeupDb : 0.0f) + state.compBandGrDb[bi]);
                        num += val * w;
                        den += w;
                    }
                    const float netDb = juce::jlimit (-18.0f, 18.0f, den > 1.0e-5f ? (num / den) : 0.0f);
                    const float py = midY - (netDb / 18.0f) * spanH;
                    if (i == 0) gainCurve.startNewSubPath (x, py);
                    else gainCurve.lineTo (x, py);
                }
                g.setColour (state.text.withAlpha (0.20f));
                g.strokePath (gainCurve, juce::PathStrokeType (4.2f, juce::PathStrokeType::curved,
                                                               juce::PathStrokeType::rounded));
                g.setColour (state.darkTheme ? juce::Colours::white.withAlpha (0.86f) : state.text.withAlpha (0.88f));
                g.strokePath (gainCurve, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved,
                                                               juce::PathStrokeType::rounded));
            }

            // Draggable vertical crossover split lines & frequency pills
            g.setFont (j37panel::numericFont (7.8f, juce::Font::bold));
            for (int k = 0; k < L.numBands - 1; ++k)
            {
                const auto ki = static_cast<std::size_t> (k);
                const float x = L.xRight[ki];
                const bool hot = (mbDragKind == MbDragKind::mbXover && mbDragIndex == k)
                                 || mbHoverTag == ("mb_xo_" + juce::String (k));
                g.setColour (hot ? state.accent : state.text.withAlpha (0.36f));
                g.fillRect (x - (hot ? 1.4f : 0.7f), L.canvas.getY() + 1.0f, hot ? 2.8f : 1.4f, L.canvas.getHeight() - 2.0f);

                const auto pill = juce::Rectangle<float> (x - 16.0f, L.canvas.getBottom() - 29.0f, 32.0f, 13.0f);
                g.setColour (hot ? state.accent : (state.darkTheme ? juce::Colour (0xd80a0e14) : state.bg.withAlpha (0.94f)));
                g.fillRoundedRectangle (pill, 3.0f);
                g.setColour (hot ? juce::Colour (0xff0b0f16) : state.text.withAlpha (0.86f));
                g.drawText (formatShortHz (mb.crossoversHz[ki]), pill.toNearestInt(), juce::Justification::centred, false);
            }

            g.setColour (state.muted.withAlpha (0.28f));
            g.drawRoundedRectangle (L.canvas, 6.0f, 1.0f);
        }

        void paintOttCompStage (juce::Graphics& g, juce::Rectangle<float> plot) const
        {
            const auto L = computeOttLayout (plot);
            if (L.meterRects[0].getWidth() < 48.0f)
                return;

            const auto& ott = state.compMbConfig.ott;
            const int numB = L.numBands;
            const auto pfx = "ins_comp" + juce::String (juce::jmax (1, state.insertInstance)) + "_";
            static constexpr const char* kGain3[3] { "ott_low", "ott_mid", "ott_high" };

            bool anySolo = false;
            for (int b = 0; b < numB; ++b)
                anySolo = anySolo || ott.bands[static_cast<std::size_t> (b)].solo;

            // --- Top mini-toolbar ---
            g.setFont (j37panel::numericFont (8.6f, juce::Font::bold));
            g.setColour (state.accent.withAlpha (0.20f));
            g.fillRoundedRectangle (L.badge, 4.0f);
            g.setColour (state.accent);
            g.drawText ("OTT", L.badge.toNearestInt(), juce::Justification::centred, false);

            // Band-count pills: 3 4 5 6
            for (int i = 0; i < 4; ++i)
            {
                const int cnt = 3 + i;
                const auto r = L.countPills[static_cast<std::size_t> (i)];
                const bool active = (numB == cnt);
                g.setColour (active ? state.accent.withAlpha (0.28f)
                                    : (state.darkTheme ? juce::Colour (0x700a0e14) : state.bg.darker (0.05f)));
                g.fillRoundedRectangle (r, 3.5f);
                g.setColour (active ? state.accent : state.muted.withAlpha (0.26f));
                g.drawRoundedRectangle (r, 3.5f, 0.9f);
                g.setColour (active ? state.text : state.muted);
                g.drawText (juce::String (cnt), r.toNearestInt(), juce::Justification::centred, false);
            }

            // Draggable crossover pills
            const int numXo = numB - 1;
            g.setFont (j37panel::numericFont (numXo >= 4 ? 7.8f : 8.2f, juce::Font::bold));
            for (int k = 0; k < numXo; ++k)
            {
                const auto ki = static_cast<std::size_t> (k);
                const bool hot = (mbDragKind == MbDragKind::ottXover && mbDragIndex == k)
                                 || mbHoverTag == ("ott_xo_" + juce::String (k));
                const auto r = L.xoPills[ki];
                g.setColour (hot ? state.accent.withAlpha (0.34f)
                                 : (state.darkTheme ? juce::Colour (0x900a0e14) : state.bg.darker (0.06f)));
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (hot ? state.accent : state.muted.withAlpha (0.32f));
                g.drawRoundedRectangle (r, 4.0f, 1.0f);
                g.setColour (state.text);
                const juce::String txt = numXo <= 2 ? (formatShortHz (ott.crossoversHz[ki]) + " Hz")
                                                    : formatShortHz (ott.crossoversHz[ki]);
                g.drawText (txt, r.toNearestInt(), juce::Justification::centred, false);
            }

            g.setFont (j37panel::numericFont (8.4f, juce::Font::bold));
            g.setColour (state.darkTheme ? juce::Colour (0x700a0e14) : state.bg.darker (0.05f));
            g.fillRoundedRectangle (L.resetPill, 3.5f);
            g.setColour (state.muted.withAlpha (0.28f));
            g.drawRoundedRectangle (L.resetPill, 3.5f, 0.9f);
            g.setColour (state.muted);
            g.drawText ("RST", L.resetPill.toNearestInt(), juce::Justification::centred, false);

            // --- Stacked OTT Dual-Threshold Band Rows (3..6 bands) ---
            const float labelFontPt = numB >= 5 ? 8.3f : 9.4f;
            const float readFontPt = numB >= 5 ? 7.4f : 8.2f;
            for (int b = 0; b < numB; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                const auto& ob = ott.bands[bi];
                const auto row = L.rows[bi];
                const auto mr = L.meterRects[bi];
                const auto gr = L.gainRects[bi];
                const auto col = ottBandColour (b, numB, state.darkTheme);
                const bool audible = (! anySolo || ob.solo) && ! ob.bypass;
                const float gainDb = juce::jlimit (-12.0f, 12.0f,
                                                   numB == 3 ? readParam (pfx + kGain3[b], ob.gainDb) : ob.gainDb);

                g.setColour (state.darkTheme ? juce::Colour (0x88080c12) : state.bg.darker (0.05f));
                g.fillRoundedRectangle (row, 4.5f);
                g.setColour (col.withAlpha (audible ? 0.24f : 0.10f));
                g.drawRoundedRectangle (row, 4.5f, 1.0f);

                // Left accent stripe + name + S/B
                g.setColour (col.withAlpha (audible ? 0.90f : 0.28f));
                g.fillRoundedRectangle (row.getX() + 3.0f, row.getY() + 3.5f, 3.0f, row.getHeight() - 7.0f, 1.5f);
                g.setFont (j37panel::panelFont (labelFontPt, juce::Font::bold));
                g.setColour (audible ? state.text : state.muted.withAlpha (0.5f));
                g.drawText (ottBandLabel (b, numB),
                            juce::Rectangle<int> (juce::roundToInt (row.getX() + 9.0f), juce::roundToInt (row.getY()),
                                                  38, juce::roundToInt (row.getHeight())),
                            juce::Justification::centredLeft, false);

                // S / B pills
                g.setFont (j37panel::numericFont (numB >= 5 ? 7.0f : 7.8f, juce::Font::bold));
                g.setColour (ob.solo ? juce::Colour (0xfff59e0b)
                                     : (state.darkTheme ? juce::Colour (0xaa0f1520) : state.bg.darker (0.10f)));
                g.fillRoundedRectangle (L.soloRects[bi], 2.5f);
                g.setColour (ob.solo ? juce::Colour (0xff0d1117) : state.muted);
                g.drawText ("S", L.soloRects[bi].toNearestInt(), juce::Justification::centred, false);

                g.setColour (ob.bypass ? juce::Colour (0xffef4444).withAlpha (0.88f)
                                       : (state.darkTheme ? juce::Colour (0xaa0f1520) : state.bg.darker (0.10f)));
                g.fillRoundedRectangle (L.bypassRects[bi], 2.5f);
                g.setColour (ob.bypass ? juce::Colours::white : state.muted);
                g.drawText ("B", L.bypassRects[bi].toNearestInt(), juce::Justification::centred, false);

                // Center Dual-Threshold Horizontal Meter (-60..0 dB)
                g.setColour (state.darkTheme ? juce::Colour (0xcc05080c) : state.bg.darker (0.12f));
                g.fillRoundedRectangle (mr, 3.5f);

                const float upNorm = juce::jlimit (0.0f, 1.0f, (ob.upThreshDb + 60.0f) / 60.0f);
                const float dnNorm = juce::jlimit (0.0f, 1.0f, (ob.downThreshDb + 60.0f) / 60.0f);
                const float upX = mr.getX() + upNorm * mr.getWidth();
                const float dnX = mr.getX() + dnNorm * mr.getWidth();

                // Upward (left, emerald) & Downward (right, amber) zones
                g.setColour (juce::Colour (0xff34d399).withAlpha (audible ? 0.14f : 0.04f));
                g.fillRoundedRectangle (mr.getX() + 1.0f, mr.getY() + 1.0f,
                                        juce::jmax (1.0f, upX - mr.getX() - 1.0f), mr.getHeight() - 2.0f, 2.5f);
                g.setColour (juce::Colour (0xfff59e0b).withAlpha (audible ? 0.16f : 0.04f));
                g.fillRoundedRectangle (dnX, mr.getY() + 1.0f,
                                        juce::jmax (1.0f, mr.getRight() - dnX - 1.0f), mr.getHeight() - 2.0f, 2.5f);

                // Subtle dB tick marks (plus faint ruler labels inside bottom row)
                for (float db : { -48.0f, -36.0f, -24.0f, -12.0f })
                {
                    const float tx = mr.getX() + ((db + 60.0f) / 60.0f) * mr.getWidth();
                    g.setColour (state.muted.withAlpha (0.20f));
                    g.drawVerticalLine (juce::roundToInt (tx), mr.getY() + 2.0f, mr.getBottom() - 2.0f);
                    if (b == 0 && mr.getHeight() >= 18.0f)
                    {
                        g.setFont (j37panel::numericFont (6.8f, juce::Font::plain));
                        g.setColour (state.muted.withAlpha (state.darkTheme ? 0.45f : 0.62f));
                        g.drawText (juce::String (juce::roundToInt (db)),
                                    juce::Rectangle<int> (juce::roundToInt (tx) - 11, juce::roundToInt (mr.getBottom()) - 9, 22, 8),
                                    juce::Justification::centred, false);
                    }
                }

                // Live horizontal input level bar + bidirectional OTT upward/downward pull indicator
                const float inDb = state.compBandInputDb[bi];
                const float grDb = state.compBandGrDb[bi];
                const float inNorm = juce::jlimit (0.0f, 1.0f, (inDb + 60.0f) / 60.0f);
                const float barH = juce::jmax (5.0f, mr.getHeight() - (numB >= 5 ? 7.0f : 10.0f));
                const float barY = mr.getCentreY() - barH * 0.5f;
                if (inNorm > 0.01f)
                {
                    const float bw = inNorm * (mr.getWidth() - 2.0f);
                    g.setColour (col.withAlpha (audible ? 0.56f : 0.16f));
                    g.fillRoundedRectangle (mr.getX() + 1.0f, barY, bw, barH, 2.5f);

                    if (audible && std::abs (grDb) > 0.10f)
                    {
                        const float postNorm = juce::jlimit (0.0f, 1.0f, (inDb + grDb + 60.0f) / 60.0f);
                        const float xIn = mr.getX() + 1.0f + inNorm * (mr.getWidth() - 2.0f);
                        const float xPost = mr.getX() + 1.0f + postNorm * (mr.getWidth() - 2.0f);
                        const float loX = juce::jmin (xIn, xPost);
                        const float segW = juce::jmax (2.0f, std::abs (xPost - xIn));
                        g.setColour ((grDb > 0.0f ? juce::Colour (0xff34d399) : juce::Colour (0xfff59e0b)).withAlpha (0.85f));
                        g.fillRoundedRectangle (loX, barY, segW, barH, 2.0f);
                    }
                }

                // Live GR readout overlay inside meter
                if (std::abs (grDb) > 0.08f && audible)
                {
                    const auto grCol = grDb > 0.0f ? juce::Colour (0xff34d399) : juce::Colour (0xfff59e0b);
                    const juce::String txt = (grDb > 0.0f ? "+" : "") + juce::String (grDb, 1) + " dB";
                    g.setColour (grCol);
                    g.setFont (j37panel::numericFont (readFontPt, juce::Font::bold));
                    g.drawText (txt, mr.reduced (6.0f, 0.0f).toNearestInt(), juce::Justification::centredRight, false);
                }

                // Draggable UP threshold handle (emerald)
                const bool upHot = (mbDragKind == MbDragKind::ottUpThresh && mbDragIndex == b)
                                   || mbHoverTag == ("ott_up_" + juce::String (b));
                g.setColour (juce::Colour (0xff34d399).withAlpha (audible ? 1.0f : 0.4f));
                g.fillRoundedRectangle (upX - (upHot ? 3.5f : 2.3f), mr.getY() - 1.0f,
                                        upHot ? 7.0f : 4.6f, mr.getHeight() + 2.0f, 2.3f);

                // Draggable DN threshold handle (amber)
                const bool dnHot = (mbDragKind == MbDragKind::ottDownThresh && mbDragIndex == b)
                                   || mbHoverTag == ("ott_dn_" + juce::String (b));
                g.setColour (juce::Colour (0xfff59e0b).withAlpha (audible ? 1.0f : 0.4f));
                g.fillRoundedRectangle (dnX - (dnHot ? 3.5f : 2.3f), mr.getY() - 1.0f,
                                        dnHot ? 7.0f : 4.6f, mr.getHeight() + 2.0f, 2.3f);

                // Right cluster: Bipolar Band Output Gain fader (-12..+12 dB)
                const bool gHot = (mbDragKind == MbDragKind::ottBandGain && mbDragIndex == b)
                                  || mbHoverTag == ("ott_g_" + juce::String (b));
                g.setColour (state.darkTheme ? juce::Colour (0xcc05080c) : state.bg.darker (0.12f));
                g.fillRoundedRectangle (gr, 3.5f);
                const float midX = gr.getCentreX();
                g.setColour (state.muted.withAlpha (0.35f));
                g.drawVerticalLine (juce::roundToInt (midX), gr.getY() + 2.0f, gr.getBottom() - 2.0f);
                if (std::abs (gainDb) > 0.05f)
                {
                    const float fw = (std::abs (gainDb) / 12.0f) * (gr.getWidth() * 0.5f - 2.0f);
                    g.setColour (col.withAlpha (gHot ? 0.58f : 0.36f));
                    g.fillRoundedRectangle (gainDb >= 0.0f ? midX : (midX - fw), gr.getY() + 2.0f,
                                            fw, gr.getHeight() - 4.0f, 2.0f);
                }
                g.setColour (gHot ? state.accent : state.muted.withAlpha (0.28f));
                g.drawRoundedRectangle (gr, 3.5f, gHot ? 1.2f : 0.8f);
                const auto gainText = (gainDb >= 0.05f ? juce::String ("+") : juce::String {})
                                      + juce::String (gainDb, 1) + " dB";
                g.setFont (j37panel::numericFont (readFontPt, juce::Font::bold));
                g.setColour (state.darkTheme ? juce::Colour (0xcc05080c) : state.bg.withAlpha (0.75f));
                g.drawText (gainText, gr.translated (0.0f, 1.0f).toNearestInt(), juce::Justification::centred, false);
                g.setColour (state.text);
                g.drawText (gainText, gr.toNearestInt(), juce::Justification::centred, false);
            }
        }

        void handleMbOttHover (juce::Rectangle<float> plot, juce::Point<float> pos)
        {
            juce::String tag, hint;
            auto cur = juce::MouseCursor::NormalCursor;

            if (state.compMode == 6)
            {
                const auto L = computeMbLayout (plot);
                if (L.resetPill.contains (pos)) { tag = "mb_rst"; hint = "RESET MB BANDS"; cur = juce::MouseCursor::PointingHandCursor; }
                else if (L.linkPill.contains (pos)) { tag = "mb_link"; hint = state.compMbLinkAll ? "LINK ALL: ON" : "LINK ALL: OFF"; cur = juce::MouseCursor::PointingHandCursor; }
                else if (L.msPill.contains (pos))
                {
                    const int sel = juce::jlimit (0, L.numBands - 1, state.compMbSelectedBand);
                    tag = "mb_ms";
                    hint = state.compMbConfig.mb.bands[static_cast<std::size_t> (sel)].midSide ? "BAND M/S: ON" : "BAND M/S: OFF";
                    cur = juce::MouseCursor::PointingHandCursor;
                }
                else
                {
                    for (int i = 0; i < 4; ++i)
                        if (L.countPills[static_cast<std::size_t> (i)].contains (pos))
                        { tag = "mb_cnt_" + juce::String (3 + i); hint = "SET " + juce::String (3 + i) + " BANDS"; cur = juce::MouseCursor::PointingHandCursor; }
                    for (int b = 0; tag.isEmpty() && b < L.numBands; ++b)
                    {
                        const auto bi = static_cast<std::size_t> (b);
                        if (L.bandPills[bi].contains (pos)) { tag = "mb_sel_" + juce::String (b); hint = "SELECT BAND " + juce::String (b + 1); cur = juce::MouseCursor::PointingHandCursor; }
                        else if (L.soloRects[bi].contains (pos)) { tag = "mb_s_" + juce::String (b); hint = "SOLO B" + juce::String (b + 1); cur = juce::MouseCursor::PointingHandCursor; }
                        else if (L.bypassRects[bi].contains (pos)) { tag = "mb_b_" + juce::String (b); hint = "BYPASS B" + juce::String (b + 1); cur = juce::MouseCursor::PointingHandCursor; }
                    }
                    if (tag.isEmpty())
                    {
                        for (int k = 0; k < L.numBands - 1; ++k)
                        {
                            const float x = L.xRight[static_cast<std::size_t> (k)];
                            if (std::abs (pos.x - x) <= 7.0f && pos.y >= L.canvas.getY() && pos.y <= L.canvas.getBottom())
                            {
                                tag = "mb_xo_" + juce::String (k);
                                hint = "DRAG XOVER: " + formatShortHz (state.compMbConfig.mb.crossoversHz[static_cast<std::size_t> (k)]) + " Hz";
                                cur = juce::MouseCursor::LeftRightResizeCursor;
                                break;
                            }
                        }
                    }
                    if (tag.isEmpty() && L.canvas.contains (pos))
                    {
                        for (int b = 0; b < L.numBands; ++b)
                        {
                            const auto bi = static_cast<std::size_t> (b);
                            if (pos.x >= L.xLeft[bi] && pos.x <= L.xRight[bi])
                            {
                                tag = "mb_thr_" + juce::String (b);
                                hint = "B" + juce::String (b + 1) + juce::String::fromUTF8 (" \xc2\xb7 DRAG THRESH");
                                cur = juce::MouseCursor::UpDownResizeCursor;
                                break;
                            }
                        }
                    }
                }
            }
            else
            {
                const auto L = computeOttLayout (plot);
                if (L.resetPill.contains (pos)) { tag = "ott_rst"; hint = "RESET OTT"; cur = juce::MouseCursor::PointingHandCursor; }
                for (int i = 0; tag.isEmpty() && i < 4; ++i)
                    if (L.countPills[static_cast<std::size_t> (i)].contains (pos))
                    { tag = "ott_cnt_" + juce::String (3 + i); hint = "SET " + juce::String (3 + i) + " BANDS"; cur = juce::MouseCursor::PointingHandCursor; }
                for (int k = 0; tag.isEmpty() && k < L.numBands - 1; ++k)
                    if (L.xoPills[static_cast<std::size_t> (k)].contains (pos))
                    {
                        tag = "ott_xo_" + juce::String (k);
                        hint = "DRAG XOVER: " + formatShortHz (state.compMbConfig.ott.crossoversHz[static_cast<std::size_t> (k)]) + " Hz";
                        cur = juce::MouseCursor::LeftRightResizeCursor;
                    }
                for (int b = 0; tag.isEmpty() && b < L.numBands; ++b)
                {
                    const auto bi = static_cast<std::size_t> (b);
                    if (L.soloRects[bi].contains (pos)) { tag = "ott_s_" + juce::String (b); hint = "SOLO BAND"; cur = juce::MouseCursor::PointingHandCursor; }
                    else if (L.bypassRects[bi].contains (pos)) { tag = "ott_b_" + juce::String (b); hint = "BYPASS BAND"; cur = juce::MouseCursor::PointingHandCursor; }
                    else if (L.gainRects[bi].contains (pos)) { tag = "ott_g_" + juce::String (b); hint = "DRAG: BAND GAIN"; cur = juce::MouseCursor::LeftRightResizeCursor; }
                    else if (L.meterRects[bi].contains (pos))
                    {
                        const auto mr = L.meterRects[bi];
                        const auto& ob = state.compMbConfig.ott.bands[bi];
                        const float upX = mr.getX() + juce::jlimit (0.0f, 1.0f, (ob.upThreshDb + 60.0f) / 60.0f) * mr.getWidth();
                        const float dnX = mr.getX() + juce::jlimit (0.0f, 1.0f, (ob.downThreshDb + 60.0f) / 60.0f) * mr.getWidth();
                        if (std::abs (pos.x - upX) <= std::abs (pos.x - dnX) && std::abs (pos.x - upX) <= 14.0f)
                        {
                            tag = "ott_up_" + juce::String (b);
                            hint = "UP THRESH " + juce::String (ob.upThreshDb, 1) + " dB";
                            cur = juce::MouseCursor::LeftRightResizeCursor;
                        }
                        else if (std::abs (pos.x - dnX) <= 14.0f)
                        {
                            tag = "ott_dn_" + juce::String (b);
                            hint = "DN THRESH " + juce::String (ob.downThreshDb, 1) + " dB";
                            cur = juce::MouseCursor::LeftRightResizeCursor;
                        }
                    }
                }
            }

            if (tag != mbHoverTag || hint != activeHintText)
            {
                mbHoverTag = tag;
                activeHintText = hint;
                setMouseCursor (cur);
                repaint();
            }
        }

        void handleMbOttMouseDown (juce::Rectangle<float> plot, const juce::MouseEvent& e)
        {
            const auto pos = e.position;
            auto cfg = state.compMbConfig;

            if (state.compMode == 6)
            {
                const auto L = computeMbLayout (plot);
                if (L.resetPill.contains (pos))
                {
                    cfg.mb = j37dsp::MultibandDynamics::MbUserConfig {};
                    emitMbConfig (cfg, 0, false);
                    activeHintText = "MB RESET";
                    repaint();
                    return;
                }
                if (L.linkPill.contains (pos))
                {
                    emitMbConfig (cfg, state.compMbSelectedBand, ! state.compMbLinkAll);
                    activeHintText = state.compMbLinkAll ? "LINK ALL: ON" : "LINK ALL: OFF";
                    repaint();
                    return;
                }
                if (L.msPill.contains (pos))
                {
                    const int sel = juce::jlimit (0, L.numBands - 1, state.compMbSelectedBand);
                    cfg.mb.bands[static_cast<std::size_t> (sel)].midSide = ! cfg.mb.bands[static_cast<std::size_t> (sel)].midSide;
                    emitMbConfig (cfg, sel, state.compMbLinkAll);
                    activeHintText = "B" + juce::String (sel + 1)
                                     + (cfg.mb.bands[static_cast<std::size_t> (sel)].midSide ? " M/S ON" : " M/S OFF");
                    repaint();
                    return;
                }
                for (int i = 0; i < 4; ++i)
                {
                    if (L.countPills[static_cast<std::size_t> (i)].contains (pos))
                    {
                        const int nextN = 3 + i;
                        cfg.mb.numBands = nextN;
                        cfg.mb.crossoversHz = j37dsp::MultibandDynamics::MbUserConfig::defaultCrossoversForBands (nextN);
                        emitMbConfig (cfg, juce::jmin (state.compMbSelectedBand, nextN - 1), state.compMbLinkAll);
                        activeHintText = juce::String (nextN) + " BANDS";
                        repaint();
                        return;
                    }
                }
                for (int b = 0; b < L.numBands; ++b)
                {
                    const auto bi = static_cast<std::size_t> (b);
                    if (L.bandPills[bi].contains (pos))
                    {
                        emitMbConfig (cfg, b, state.compMbLinkAll);
                        activeHintText = "BAND " + juce::String (b + 1);
                        repaint();
                        return;
                    }
                    if (L.soloRects[bi].contains (pos))
                    {
                        cfg.mb.bands[bi].solo = ! cfg.mb.bands[bi].solo;
                        emitMbConfig (cfg, b, state.compMbLinkAll);
                        activeHintText = "B" + juce::String (b + 1) + (cfg.mb.bands[bi].solo ? " SOLO" : " UNSOLO");
                        repaint();
                        return;
                    }
                    if (L.bypassRects[bi].contains (pos))
                    {
                        cfg.mb.bands[bi].bypass = ! cfg.mb.bands[bi].bypass;
                        emitMbConfig (cfg, b, state.compMbLinkAll);
                        activeHintText = "B" + juce::String (b + 1) + (cfg.mb.bands[bi].bypass ? " BYPASS" : " ACTIVE");
                        repaint();
                        return;
                    }
                }
                // Crossover line hit?
                for (int k = 0; k < L.numBands - 1; ++k)
                {
                    const float x = L.xRight[static_cast<std::size_t> (k)];
                    if (std::abs (pos.x - x) <= 7.0f && pos.y >= L.canvas.getY() && pos.y <= L.canvas.getBottom())
                    {
                        mbDragKind = MbDragKind::mbXover;
                        mbDragIndex = k;
                        mbDragStartPos = pos;
                        mbDragStartVal = cfg.mb.crossoversHz[static_cast<std::size_t> (k)];
                        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
                        activeHintText = "XOVER " + formatShortHz (mbDragStartVal) + " Hz";
                        repaint();
                        return;
                    }
                }
                // Inside band -> select + start threshold drag
                if (L.canvas.contains (pos))
                {
                    for (int b = 0; b < L.numBands; ++b)
                    {
                        const auto bi = static_cast<std::size_t> (b);
                        if (pos.x >= L.xLeft[bi] && pos.x <= L.xRight[bi])
                        {
                            seedMbConfigFromApvts (cfg);
                            const float newThr = juce::jlimit (-60.0f, 0.0f, mbYToDb (pos.y, L.canvas));
                            if (state.compMbLinkAll)
                                for (int j = 0; j < L.numBands; ++j)
                                    cfg.mb.bands[static_cast<std::size_t> (j)].thresholdDb = newThr;
                            else
                                cfg.mb.bands[bi].thresholdDb = newThr;
                            emitMbConfig (cfg, b, state.compMbLinkAll);
                            mbDragKind = MbDragKind::mbThresh;
                            mbDragIndex = b;
                            mbDragStartPos = pos;
                            mbDragStartVal = newThr;
                            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
                            activeHintText = "B" + juce::String (b + 1) + " THRESH " + juce::String (newThr, 1) + " dB";
                            repaint();
                            return;
                        }
                    }
                }
                return;
            }

            // OTT mode (7)
            const auto L = computeOttLayout (plot);
            const auto pfx = "ins_comp" + juce::String (juce::jmax (1, state.insertInstance)) + "_";
            static constexpr const char* kGainIds[3] { "ott_low", "ott_mid", "ott_high" };

            if (L.resetPill.contains (pos))
            {
                cfg.ott = j37dsp::MultibandDynamics::OttUserConfig {};
                emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                for (const char* gid : kGainIds)
                    resetParam (pfx + gid);
                activeHintText = "OTT RESET";
                repaint();
                return;
            }
            for (int i = 0; i < 4; ++i)
            {
                if (L.countPills[static_cast<std::size_t> (i)].contains (pos))
                {
                    const int nextN = 3 + i;
                    if (cfg.ott.numBands == 3 && nextN > 3)
                    {
                        for (int k = 0; k < 3; ++k)
                            cfg.ott.bands[static_cast<std::size_t> (k)].gainDb = readParam (pfx + kGainIds[k], 0.0f);
                    }
                    cfg.ott.numBands = nextN;
                    cfg.ott.crossoversHz = j37dsp::MultibandDynamics::OttUserConfig::defaultCrossoversForBands (nextN);
                    emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                    activeHintText = "OTT " + juce::String (nextN) + " BANDS";
                    repaint();
                    return;
                }
            }
            for (int k = 0; k < L.numBands - 1; ++k)
            {
                if (L.xoPills[static_cast<std::size_t> (k)].contains (pos))
                {
                    mbDragKind = MbDragKind::ottXover;
                    mbDragIndex = k;
                    mbDragStartPos = pos;
                    mbDragStartVal = cfg.ott.crossoversHz[static_cast<std::size_t> (k)];
                    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
                    activeHintText = "XOVER " + formatShortHz (mbDragStartVal) + " Hz";
                    repaint();
                    return;
                }
            }
            for (int b = 0; b < L.numBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                if (L.soloRects[bi].contains (pos))
                {
                    cfg.ott.bands[bi].solo = ! cfg.ott.bands[bi].solo;
                    emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                    repaint();
                    return;
                }
                if (L.bypassRects[bi].contains (pos))
                {
                    cfg.ott.bands[bi].bypass = ! cfg.ott.bands[bi].bypass;
                    emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                    repaint();
                    return;
                }
                if (L.gainRects[bi].contains (pos))
                {
                    const float norm = juce::jlimit (0.0f, 1.0f, (pos.x - L.gainRects[bi].getX()) / juce::jmax (1.0f, L.gainRects[bi].getWidth()));
                    const float db = -12.0f + norm * 24.0f;
                    if (L.numBands == 3)
                    {
                        const auto gid = pfx + kGainIds[b];
                        beginGesture (gid);
                        activeGestures[0] = gid;
                        activeGestureCount = 1;
                        setParam (gid, db);
                    }
                    cfg.ott.bands[bi].gainDb = db;
                    emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                    mbDragKind = MbDragKind::ottBandGain;
                    mbDragIndex = b;
                    mbDragStartPos = pos;
                    activeHintText = juce::String ("GAIN ") + (db >= 0.05f ? "+" : "") + juce::String (db, 1) + " dB";
                    repaint();
                    return;
                }
                if (L.meterRects[bi].contains (pos))
                {
                    const auto mr = L.meterRects[bi];
                    auto& ob = cfg.ott.bands[bi];
                    const float upX = mr.getX() + juce::jlimit (0.0f, 1.0f, (ob.upThreshDb + 60.0f) / 60.0f) * mr.getWidth();
                    const float dnX = mr.getX() + juce::jlimit (0.0f, 1.0f, (ob.downThreshDb + 60.0f) / 60.0f) * mr.getWidth();
                    const float db = juce::jlimit (-58.0f, 0.0f, -60.0f + ((pos.x - mr.getX()) / juce::jmax (1.0f, mr.getWidth())) * 60.0f);
                    if (std::abs (pos.x - upX) <= std::abs (pos.x - dnX))
                    {
                        ob.upThreshDb = juce::jlimit (-58.0f, ob.downThreshDb - 1.0f, db);
                        mbDragKind = MbDragKind::ottUpThresh;
                        mbDragIndex = b;
                        mbDragStartVal = ob.upThreshDb;
                        activeHintText = "UP THRESH " + juce::String (ob.upThreshDb, 1) + " dB";
                    }
                    else
                    {
                        ob.downThreshDb = juce::jlimit (ob.upThreshDb + 1.0f, 0.0f, db);
                        mbDragKind = MbDragKind::ottDownThresh;
                        mbDragIndex = b;
                        mbDragStartVal = ob.downThreshDb;
                        activeHintText = "DN THRESH " + juce::String (ob.downThreshDb, 1) + " dB";
                    }
                    emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
                    repaint();
                    return;
                }
            }
        }

        void handleMbOttMouseDrag (juce::Rectangle<float> plot, const juce::MouseEvent& e)
        {
            if (mbDragKind == MbDragKind::none)
                return;
            // Ensure every MB/OTT drag (including 4-6 band & crossovers) coalesces into ONE undo step.
            if (activeGestureCount == 0)
            {
                const juce::String pfx = "ins_comp" + juce::String (juce::jmax (1, state.insertInstance)) + "_";
                const juce::String gid = pfx + "mode";
                beginGesture (gid);
                activeGestures[0] = gid;
                activeGestureCount = 1;
            }
            const auto pos = e.position;
            const bool fine = e.mods.isShiftDown();
            auto cfg = state.compMbConfig;

            if (mbDragKind == MbDragKind::mbXover)
            {
                const auto L = computeMbLayout (plot);
                const auto ki = static_cast<std::size_t> (mbDragIndex);
                const float lo = (mbDragIndex == 0) ? 30.0f : (cfg.mb.crossoversHz[ki - 1] * 1.2f);
                const float hi = (mbDragIndex == L.numBands - 2) ? 16000.0f : (cfg.mb.crossoversHz[ki + 1] / 1.2f);
                const float hz = juce::jlimit (lo, hi, mbXToHz (pos.x, L.canvas));
                cfg.mb.crossoversHz[ki] = hz;
                emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                activeHintText = "XOVER " + formatShortHz (hz) + " Hz";
                repaint();
            }
            else if (mbDragKind == MbDragKind::mbThresh)
            {
                const auto L = computeMbLayout (plot);
                const auto bi = static_cast<std::size_t> (mbDragIndex);
                seedMbConfigFromApvts (cfg);
                float nextDb = mbYToDb (pos.y, L.canvas);
                if (fine)
                    nextDb = juce::jlimit (-60.0f, 0.0f, mbDragStartVal + (mbDragStartPos.y - pos.y) * 0.12f);
                if (state.compMbLinkAll)
                    for (int j = 0; j < L.numBands; ++j)
                        cfg.mb.bands[static_cast<std::size_t> (j)].thresholdDb = nextDb;
                else
                    cfg.mb.bands[bi].thresholdDb = nextDb;
                emitMbConfig (cfg, mbDragIndex, state.compMbLinkAll);
                activeHintText = "B" + juce::String (mbDragIndex + 1) + " THRESH " + juce::String (nextDb, 1) + " dB";
                repaint();
            }
            else if (mbDragKind == MbDragKind::ottXover)
            {
                const int numB = juce::jlimit (3, 6, cfg.ott.numBands);
                const auto ki = static_cast<std::size_t> (mbDragIndex);
                const float dx = (pos.x - mbDragStartPos.x) * (fine ? 0.25f : 1.0f);
                const float lo = (mbDragIndex == 0) ? 30.0f : (cfg.ott.crossoversHz[ki - 1] * 1.2f);
                const float hi = (mbDragIndex == numB - 2) ? 16000.0f : (cfg.ott.crossoversHz[ki + 1] / 1.2f);
                const float ratio = std::pow (2.0f, dx / 80.0f);
                cfg.ott.crossoversHz[ki] = juce::jlimit (lo, hi, mbDragStartVal * ratio);
                emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                activeHintText = "XOVER " + formatShortHz (cfg.ott.crossoversHz[ki]) + " Hz";
                repaint();
            }
            else if (mbDragKind == MbDragKind::ottUpThresh || mbDragKind == MbDragKind::ottDownThresh)
            {
                const auto L = computeOttLayout (plot);
                const auto bi = static_cast<std::size_t> (mbDragIndex);
                const auto mr = L.meterRects[bi];
                auto& ob = cfg.ott.bands[bi];
                const float rawDb = -60.0f + juce::jlimit (0.0f, 1.0f, (pos.x - mr.getX()) / juce::jmax (1.0f, mr.getWidth())) * 60.0f;
                if (mbDragKind == MbDragKind::ottUpThresh)
                {
                    ob.upThreshDb = juce::jlimit (-58.0f, ob.downThreshDb - 1.0f, rawDb);
                    activeHintText = "UP THRESH " + juce::String (ob.upThreshDb, 1) + " dB";
                }
                else
                {
                    ob.downThreshDb = juce::jlimit (ob.upThreshDb + 1.0f, 0.0f, rawDb);
                    activeHintText = "DN THRESH " + juce::String (ob.downThreshDb, 1) + " dB";
                }
                emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                repaint();
            }
            else if (mbDragKind == MbDragKind::ottBandGain)
            {
                const auto L = computeOttLayout (plot);
                const auto bi = static_cast<std::size_t> (mbDragIndex);
                const auto gr = L.gainRects[bi];
                const auto pfx = "ins_comp" + juce::String (juce::jmax (1, state.insertInstance)) + "_";
                static constexpr const char* kGainIds[3] { "ott_low", "ott_mid", "ott_high" };
                const float norm = juce::jlimit (0.0f, 1.0f, (pos.x - gr.getX()) / juce::jmax (1.0f, gr.getWidth()));
                const float db = -12.0f + norm * 24.0f;
                if (L.numBands == 3 && mbDragIndex < 3)
                    setParam (pfx + kGainIds[mbDragIndex], db);
                cfg.ott.bands[bi].gainDb = db;
                emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                activeHintText = juce::String ("GAIN ") + (db >= 0.05f ? "+" : "") + juce::String (db, 1) + " dB";
                repaint();
            }
        }

        void handleMbOttMouseUp (const juce::MouseEvent& e)
        {
            for (int i = 0; i < activeGestureCount; ++i)
                endGesture (activeGestures[static_cast<std::size_t> (i)]);
            activeGestureCount = 0;
            mbDragKind = MbDragKind::none;
            const auto plot = getLocalBounds().toFloat().reduced (0.5f).reduced (12.0f, 10.0f);
            handleMbOttHover (plot, e.position);
            repaint();
        }

        void handleMbOttDoubleClick (juce::Rectangle<float> plot, const juce::MouseEvent& e)
        {
            const auto pos = e.position;
            auto cfg = state.compMbConfig;
            if (state.compMode == 6)
            {
                const auto L = computeMbLayout (plot);
                for (int b = 0; b < L.numBands; ++b)
                {
                    const auto bi = static_cast<std::size_t> (b);
                    if (L.canvas.contains (pos) && pos.x >= L.xLeft[bi] && pos.x <= L.xRight[bi])
                    {
                        seedMbConfigFromApvts (cfg);
                        cfg.mb.bands[bi].thresholdDb = -18.0f;
                        emitMbConfig (cfg, b, state.compMbLinkAll);
                        activeHintText = "B" + juce::String (b + 1) + " RESET";
                        repaint();
                        return;
                    }
                }
            }
            else
            {
                const auto L = computeOttLayout (plot);
                const auto pfx = "ins_comp" + juce::String (juce::jmax (1, state.insertInstance)) + "_";
                static constexpr const char* kGainIds[3] { "ott_low", "ott_mid", "ott_high" };
                const auto defaults = j37dsp::MultibandDynamics::OttUserConfig::defaultCrossoversForBands (L.numBands);
                for (int k = 0; k < L.numBands - 1; ++k)
                {
                    if (L.xoPills[static_cast<std::size_t> (k)].contains (pos))
                    {
                        cfg.ott.crossoversHz[static_cast<std::size_t> (k)] = defaults[static_cast<std::size_t> (k)];
                        emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                        repaint();
                        return;
                    }
                }
                for (int b = 0; b < L.numBands; ++b)
                {
                    const auto bi = static_cast<std::size_t> (b);
                    if (L.gainRects[bi].contains (pos))
                    {
                        if (L.numBands == 3 && b < 3)
                            resetParam (pfx + kGainIds[b]);
                        cfg.ott.bands[bi].gainDb = 0.0f;
                        emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                        repaint();
                        return;
                    }
                    if (L.meterRects[bi].contains (pos))
                    {
                        const auto def = j37dsp::MultibandDynamics::OttUserConfig {};
                        cfg.ott.bands[bi].downThreshDb = def.bands[bi].downThreshDb;
                        cfg.ott.bands[bi].upThreshDb = def.bands[bi].upThreshDb;
                        emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                        repaint();
                        return;
                    }
                }
            }
        }

        void handleMbOttWheel (juce::Rectangle<float> plot, const juce::MouseEvent& e, float deltaY)
        {
            const auto pos = e.position;
            const float step = (deltaY > 0.0f ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 0.5f : 1.5f);
            auto cfg = state.compMbConfig;

            if (state.compMode == 6)
            {
                const auto L = computeMbLayout (plot);
                for (int b = 0; b < L.numBands; ++b)
                {
                    const auto bi = static_cast<std::size_t> (b);
                    if (L.canvas.contains (pos) && pos.x >= L.xLeft[bi] && pos.x <= L.xRight[bi])
                    {
                        seedMbConfigFromApvts (cfg);
                        const float next = juce::jlimit (-60.0f, 0.0f, cfg.mb.bands[bi].thresholdDb + step);
                        cfg.mb.bands[bi].thresholdDb = next;
                        emitMbConfig (cfg, b, state.compMbLinkAll);
                        activeHintText = "B" + juce::String (b + 1) + " THRESH " + juce::String (next, 1) + " dB";
                        repaint();
                        return;
                    }
                }
            }
            else
            {
                const auto L = computeOttLayout (plot);
                const float ratio = (deltaY > 0.0f ? 1.06f : 0.94f);
                for (int k = 0; k < L.numBands - 1; ++k)
                {
                    if (L.xoPills[static_cast<std::size_t> (k)].contains (pos))
                    {
                        const auto ki = static_cast<std::size_t> (k);
                        const float lo = (k == 0) ? 30.0f : (cfg.ott.crossoversHz[ki - 1] * 1.2f);
                        const float hi = (k == L.numBands - 2) ? 16000.0f : (cfg.ott.crossoversHz[ki + 1] / 1.2f);
                        cfg.ott.crossoversHz[ki] = juce::jlimit (lo, hi, cfg.ott.crossoversHz[ki] * ratio);
                        emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                        activeHintText = "XOVER " + formatShortHz (cfg.ott.crossoversHz[ki]) + " Hz";
                        repaint();
                        return;
                    }
                }
                const auto pfx = "ins_comp" + juce::String (juce::jmax (1, state.insertInstance)) + "_";
                static constexpr const char* kGainIds[3] { "ott_low", "ott_mid", "ott_high" };
                for (int b = 0; b < L.numBands; ++b)
                {
                    const auto bi = static_cast<std::size_t> (b);
                    if (L.gainRects[bi].contains (pos))
                    {
                        const float cur = (L.numBands == 3 && b < 3) ? readParam (pfx + kGainIds[b], cfg.ott.bands[bi].gainDb)
                                                                     : cfg.ott.bands[bi].gainDb;
                        const float next = juce::jlimit (-12.0f, 12.0f, cur + step * 0.5f);
                        if (L.numBands == 3 && b < 3)
                        {
                            const auto gid = pfx + kGainIds[b];
                            beginGesture (gid);
                            setParam (gid, next);
                            endGesture (gid);
                        }
                        cfg.ott.bands[bi].gainDb = next;
                        emitMbConfig (cfg, state.compMbSelectedBand, state.compMbLinkAll);
                        activeHintText = juce::String ("GAIN ") + (next >= 0.05f ? "+" : "") + juce::String (next, 1) + " dB";
                        repaint();
                        return;
                    }
                }
            }
        }

        MbDragKind mbDragKind = MbDragKind::none;
        int mbDragIndex = -1;
        juce::Point<float> mbDragStartPos {};
        float mbDragStartVal = 0.0f;
        juce::String mbHoverTag {};

        int hoveredHotspotIdx = -1;
        bool dragActive = false;
        bool dragMoved = false;
        int dragHotspotIdx = -1;
        StageHotspot dragHotspot {};
        juce::Point<float> dragStartPos {};
        float dragStartX = 0.0f;
        float dragStartY = 0.0f;
        std::array<juce::String, 2> activeGestures {};
        int activeGestureCount = 0;
        juce::String activeHintText {};
    };
}
