// =============================================================================
//  RIDER — manual volume fader + Wavebalance-style auto-loudness leveller.
//
//  Reuses LoudnessMeter (ITU-R BS.1770 K-weighting) for LUFS mode alongside
//  RMS, Peak (fast attack / smooth release), and VU (300 ms rectified average).
//  Real-time safe: zero allocations, zero locks, zero per-sample exp/pow calls
//  (block-rate autoAlpha is computed once per block via makeAutoAlpha()).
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
        vuEnv = 0.0f;
        peakEnv = 0.0f;
        appliedAutoGainDb = 0.0f;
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

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, float mix01, float autoAlpha) noexcept
    {
        if (mix01 <= 1.0e-5f)
            return;

        if (! s.autoEnabled
            && std::abs (s.manualGainDb) < 1.0e-5f
            && std::abs (smoothedManualGainDb) < 1.0e-4f
            && std::abs (appliedAutoGainDb) < 1.0e-4f)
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

        // Keep all 4 lightweight detectors warm so mode switches never jump.
        const float framePow = 0.5f * (dryL * dryL + dryR * dryR);
        rmsMeanSq = rmsCoeff * rmsMeanSq + (1.0f - rmsCoeff) * framePow;
        const float rmsDb = juce::jmax (
            -70.0f, 10.0f * j37math::log10 (juce::jmax (1.0e-12f, rmsMeanSq)));

        const float lufsDb = lufsMeter.processFrame (dryL, dryR, lufsWinCoeff);

        const float framePeak = juce::jmax (std::abs (dryL), std::abs (dryR));
        const float pCoeff = (framePeak > peakEnv) ? peakAttackAlpha : peakReleaseAlpha;
        peakEnv += pCoeff * (framePeak - peakEnv);
        const float peakDb = juce::jmax (
            -70.0f, 20.0f * j37math::log10 (juce::jmax (1.0e-6f, peakEnv)));

        // 1.1107207 = pi / (2 * sqrt(2)) so full-wave rectified sine reads its RMS dB
        const float frameRect = 0.5f * (std::abs (dryL) + std::abs (dryR)) * 1.1107207f;
        vuEnv = vuCoeff * vuEnv + (1.0f - vuCoeff) * frameRect;
        const float vuDb = juce::jmax (
            -70.0f, 20.0f * j37math::log10 (juce::jmax (1.0e-6f, vuEnv)));

        float measuredDb = rmsDb;
        switch (s.mode)
        {
            case MeasureMode::rms:  measuredDb = rmsDb;  break;
            case MeasureMode::lufs: measuredDb = lufsDb; break;
            case MeasureMode::peak: measuredDb = peakDb; break;
            case MeasureMode::vu:   measuredDb = vuDb;   break;
        }

        const float clampedRange = juce::jlimit (0.0f, 24.0f, s.rangeDb);
        float desiredAutoDb = 0.0f;
        if (s.autoEnabled && measuredDb > -55.0f && clampedRange > 0.0f)
            desiredAutoDb = juce::jlimit (-clampedRange, clampedRange, s.targetDb - measuredDb);

        const float alpha = juce::jlimit (0.0f, 1.0f, autoAlpha);
        appliedAutoGainDb += alpha * (desiredAutoDb - appliedAutoGainDb);
        if (! std::isfinite (appliedAutoGainDb))
            appliedAutoGainDb = 0.0f;

        const float totalDb = juce::jlimit (-48.0f, 48.0f, smoothedManualGainDb + appliedAutoGainDb);
        // 10^(dB/20) = exp(dB * ln(10)/20)
        const float linGain = j37math::exp (totalDb * 0.11512925465f);

        const float clampedMix = juce::jlimit (0.0f, 1.0f, mix01);
        const float wetL = dryL * linGain;
        left = dryL + (wetL - dryL) * clampedMix;
        if (numChannels >= 2)
        {
            const float wetR = dryR * linGain;
            right = dryR + (wetR - dryR) * clampedMix;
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
    float vuEnv = 0.0f;
    float peakEnv = 0.0f;
    float appliedAutoGainDb = 0.0f;
    float smoothedManualGainDb = 0.0f;
    bool manualPrimed = false;
    float lastMeasuredDb = -70.0f;
    float lastAppliedGainDb = 0.0f;
};

} // namespace j37dsp
