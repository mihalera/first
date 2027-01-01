// =============================================================================
//  RIDER — manual volume fader + Wavebalance-style auto-loudness leveller.
//
//  Reuses LoudnessMeter (ITU-R BS.1770 K-weighting) for LUFS mode alongside
//  RMS, Peak (fast attack / smooth release), and VU (300 ms rectified average).
//  Real-time safe: zero allocations, zero locks, zero per-sample exp/pow/log10
//  calls (block-rate BlockCoeffs + branchless j37math fast dB helpers).
// =============================================================================
#pragma once

#include "J37Math.h"
#include "LoudnessMeter.h"

#include <algorithm>
#include <cmath>

namespace j37dsp
{

class RiderProcessor
{
public:
    enum class MeasureMode : int
    {
        rms = 0,
        lufs = 1,
        peak = 2,
        vu = 3
    };

    struct Settings
    {
        float manualGainDb = 0.0f;
        float targetDb = -18.0f;
        float speed01 = 0.5f;
        float rangeDb = 12.0f;
        bool autoEnabled = false;
        MeasureMode mode = MeasureMode::rms;
        float idleGateDb = -55.0f;
        float maxBoostDb = -1.0f;    // < 0 uses rangeDb
        float maxCutDb = -1.0f;      // < 0 uses rangeDb
        float returnSpeed01 = -1.0f; // < 0 uses speed01
        float stereoLink01 = 1.0f;   // 0 = dual-mono L/R, 1 = stereo-linked
    };

    struct BlockCoeffs
    {
        float autoAlpha = 0.001f;
        float returnAlpha = 0.001f;
    };

    void prepare (double sr) noexcept
    {
        sampleRate = std::max (8000.0, sr);
        const float srF = static_cast<float> (sampleRate);

        lufsMeter.prepare (sampleRate);
        lufsWinCoeff = LoudnessMeter::makeWindowCoefficient (srF);

        // 300 ms window for RMS and VU ballistics
        rmsCoeff = j37math::exp (-1.0f / (srF * 0.300f));
        vuCoeff = rmsCoeff;

        // 2 ms attack / 250 ms release for Peak mode
        peakAttackAlpha = 1.0f - j37math::exp (-1.0f / (srF * 0.002f));
        peakReleaseAlpha = 1.0f - j37math::exp (-1.0f / (srF * 0.250f));
        // 20 ms smoothing for manual gain fader to eliminate zipper noise
        manualGainAlpha = 1.0f - j37math::exp (-1.0f / (srF * 0.020f));

        reset();
    }

    void reset() noexcept
    {
        lufsMeter.reset();
        rmsMeanSq = 0.0f;
        rmsMeanSqCh = { 0.0f, 0.0f };
        vuEnv = 0.0f;
        peakEnv = 0.0f;
        appliedAutoGainDb = 0.0f;
        appliedAutoGainDbCh = { 0.0f, 0.0f };
        smoothedManualGainDb = 0.0f;
        manualPrimed = false;
        lastMeasuredDb = -70.0f;
        lastAppliedGainDb = 0.0f;
    }

    /** Block-rate smoothing coefficient for the auto-gain ride.
        speed01 = 0 -> tau ~400 ms (slow/smooth), speed01 = 1 -> tau ~30 ms (fast). */
    static float makeAutoAlpha (float sr, float speed01) noexcept
    {
        const float rate = std::max (8000.0f, sr);
        const float sp = juce::jlimit (0.0f, 1.0f, speed01);
        const float tauSec = 0.40f * std::pow (0.03f / 0.40f, sp);
        return 1.0f - j37math::exp (-1.0f / (rate * tauSec));
    }

    static BlockCoeffs computeBlockCoeffs (float sr, const Settings& s) noexcept
    {
        BlockCoeffs c;
        c.autoAlpha = makeAutoAlpha (sr, s.speed01);
        c.returnAlpha = (s.returnSpeed01 >= 0.0f)
                            ? makeAutoAlpha (sr, s.returnSpeed01)
                            : c.autoAlpha;
        return c;
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, float mix01, float autoAlpha) noexcept
    {
        const BlockCoeffs c { autoAlpha, autoAlpha };
        processFrame (left, right, numChannels, s, mix01, c);
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, float mix01, const BlockCoeffs& c,
                       float extScL = 0.0f, float extScR = 0.0f,
                       bool useExternalSc = false, bool duckMode = false) noexcept
    {
        if (mix01 <= 1.0e-5f)
            return;

        if (! s.autoEnabled
            && std::abs (s.manualGainDb) < 1.0e-5f
            && std::abs (smoothedManualGainDb) < 1.0e-4f
            && std::abs (appliedAutoGainDb) < 1.0e-4f
            && std::abs (appliedAutoGainDbCh[0]) < 1.0e-4f
            && std::abs (appliedAutoGainDbCh[1]) < 1.0e-4f)
            return;

        if (! manualPrimed)
        {
            smoothedManualGainDb = s.manualGainDb;
            manualPrimed = true;
        }
        else
        {
            smoothedManualGainDb += manualGainAlpha * (s.manualGainDb - smoothedManualGainDb);
            if (std::abs (smoothedManualGainDb) < 1.0e-6f && std::abs (s.manualGainDb) < 1.0e-6f)
                smoothedManualGainDb = 0.0f;
        }

        const float dryL = std::isfinite (left) ? left : 0.0f;
        const float dryR = (numChannels >= 2)
                               ? (std::isfinite (right) ? right : 0.0f)
                               : dryL;

        const float detL = useExternalSc ? (std::isfinite (extScL) ? extScL : 0.0f) : dryL;
        const float detR = useExternalSc
                               ? ((numChannels >= 2) ? (std::isfinite (extScR) ? extScR : 0.0f) : detL)
                               : dryR;

        // Keep all 4 lightweight detectors warm so mode switches never jump.
        const float framePow = 0.5f * (detL * detL + detR * detR);
        rmsMeanSq = rmsCoeff * rmsMeanSq + (1.0f - rmsCoeff) * framePow;
        if (! std::isfinite (rmsMeanSq) || rmsMeanSq < 1.0e-20f)
            rmsMeanSq = 0.0f;
        const float rmsDb = j37math::fastPowerToDb (rmsMeanSq, -70.0f);

        const float lufsPower = lufsMeter.processFramePower (detL, detR, lufsWinCoeff);
        const float lufsDb = juce::jmax (-70.0f, -0.691f + j37math::fastPowerToDb (lufsPower, -120.0f));

        const float framePeak = juce::jmax (std::abs (detL), std::abs (detR));
        const float pCoeff = (framePeak > peakEnv) ? peakAttackAlpha : peakReleaseAlpha;
        peakEnv += pCoeff * (framePeak - peakEnv);
        if (! std::isfinite (peakEnv) || peakEnv < 1.0e-12f)
            peakEnv = 0.0f;
        const float peakDb = j37math::fastGainToDb (peakEnv, -70.0f);

        // 1.1107207 = pi / (2 * sqrt(2)) so full-wave rectified sine reads its RMS dB
        const float frameRect = 0.5f * (std::abs (detL) + std::abs (detR)) * 1.1107207f;
        vuEnv = vuCoeff * vuEnv + (1.0f - vuCoeff) * frameRect;
        if (! std::isfinite (vuEnv) || vuEnv < 1.0e-12f)
            vuEnv = 0.0f;
        const float vuDb = j37math::fastGainToDb (vuEnv, -70.0f);

        float measuredDb = rmsDb;
        switch (s.mode)
        {
            case MeasureMode::rms:  measuredDb = rmsDb;  break;
            case MeasureMode::lufs: measuredDb = lufsDb; break;
            case MeasureMode::peak: measuredDb = peakDb; break;
            case MeasureMode::vu:   measuredDb = vuDb;   break;
        }

        const float clampedRange = juce::jlimit (0.0f, 24.0f, s.rangeDb);
        const float effMaxBoost = (s.maxBoostDb >= 0.0f)
                                      ? juce::jlimit (0.0f, 24.0f, s.maxBoostDb)
                                      : clampedRange;
        const float effMaxCut = (s.maxCutDb >= 0.0f)
                                    ? juce::jlimit (0.0f, 24.0f, s.maxCutDb)
                                    : clampedRange;
        const float gateDb = juce::jlimit (-90.0f, 0.0f, s.idleGateDb);

        const bool gated = (! s.autoEnabled) || (measuredDb <= gateDb);
        float desiredAutoDb = 0.0f;
        if (! gated)
        {
            const float err = duckMode
                                  ? std::min (0.0f, s.targetDb - measuredDb)
                                  : (s.targetDb - measuredDb);
            desiredAutoDb = juce::jlimit (-effMaxCut, effMaxBoost, err);
        }

        const float alpha = juce::jlimit (0.0f, 1.0f, gated ? c.returnAlpha : c.autoAlpha);
        appliedAutoGainDb += alpha * (desiredAutoDb - appliedAutoGainDb);
        if (! std::isfinite (appliedAutoGainDb) || (gated && std::abs (appliedAutoGainDb) < 1.0e-5f))
            appliedAutoGainDb = 0.0f;

        const float totalDb = juce::jlimit (-48.0f, 48.0f, smoothedManualGainDb + appliedAutoGainDb);
        const float linGain = j37math::fastDbToGain (totalDb);

        const float clampedMix = juce::jlimit (0.0f, 1.0f, mix01);
        if (numChannels >= 2 && s.stereoLink01 < 0.999f)
        {
            const float link = juce::jlimit (0.0f, 1.0f, s.stereoLink01);
            const float detCh[2] { detL, detR };
            float gainLinCh[2] { linGain, linGain };
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                rmsMeanSqCh[ch] = rmsCoeff * rmsMeanSqCh[ch] + (1.0f - rmsCoeff) * (detCh[ch] * detCh[ch]);
                if (! std::isfinite (rmsMeanSqCh[ch]) || rmsMeanSqCh[ch] < 1.0e-20f)
                    rmsMeanSqCh[ch] = 0.0f;
                const float chDb = j37math::fastPowerToDb (rmsMeanSqCh[ch], -70.0f);
                const bool chGated = (! s.autoEnabled) || (chDb <= gateDb);
                float desCh = 0.0f;
                if (! chGated)
                {
                    const float errCh = duckMode ? std::min (0.0f, s.targetDb - chDb) : (s.targetDb - chDb);
                    desCh = juce::jlimit (-effMaxCut, effMaxBoost, errCh);
                }
                const float aCh = juce::jlimit (0.0f, 1.0f, chGated ? c.returnAlpha : c.autoAlpha);
                appliedAutoGainDbCh[ch] += aCh * (desCh - appliedAutoGainDbCh[ch]);
                if (! std::isfinite (appliedAutoGainDbCh[ch]) || (chGated && std::abs (appliedAutoGainDbCh[ch]) < 1.0e-5f))
                    appliedAutoGainDbCh[ch] = 0.0f;
                const float autoDb = appliedAutoGainDbCh[ch] + link * (appliedAutoGainDb - appliedAutoGainDbCh[ch]);
                gainLinCh[ch] = j37math::fastDbToGain (juce::jlimit (-48.0f, 48.0f, smoothedManualGainDb + autoDb));
            }
            const float wetL = dryL * gainLinCh[0];
            const float wetR = dryR * gainLinCh[1];
            left = dryL + (wetL - dryL) * clampedMix;
            right = dryR + (wetR - dryR) * clampedMix;
        }
        else
        {
            const float wetL = dryL * linGain;
            left = dryL + (wetL - dryL) * clampedMix;
            if (numChannels >= 2)
            {
                const float wetR = dryR * linGain;
                right = dryR + (wetR - dryR) * clampedMix;
            }
        }

        lastMeasuredDb = measuredDb;
        lastAppliedGainDb = appliedAutoGainDb;
    }

    float getLastMeasuredDb() const noexcept { return lastMeasuredDb; }
    float getLastAppliedGainDb() const noexcept { return lastAppliedGainDb; }

private:
    double sampleRate = 48000.0;
    LoudnessMeter lufsMeter;
    float lufsWinCoeff = 0.9999f;
    float rmsCoeff = 0.9999f;
    float vuCoeff = 0.9999f;
    float peakAttackAlpha = 0.01f;
    float peakReleaseAlpha = 0.0001f;
    float manualGainAlpha = 0.001f;

    float rmsMeanSq = 0.0f;
    std::array<float, 2> rmsMeanSqCh { 0.0f, 0.0f };
    float vuEnv = 0.0f;
    float peakEnv = 0.0f;
    float appliedAutoGainDb = 0.0f;
    std::array<float, 2> appliedAutoGainDbCh { 0.0f, 0.0f };
    float smoothedManualGainDb = 0.0f;
    bool manualPrimed = false;
    float lastMeasuredDb = -70.0f;
    float lastAppliedGainDb = 0.0f;
};

} // namespace j37dsp
