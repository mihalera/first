// =============================================================================
//  The dynamics family: the noise gate, the guitarist's spike suppressor, the
//  de-esser, the dynamic equaliser - and the multiband compressor that replaces
//  the conventional single-band one on the finished signal.
//
//  Four of these are the same shape: a detector, a threshold, and a gain applied
//  to something narrower than the whole signal (a band, a side, a single
//  sample). The fifth, MultibandCompressor, is the same shape three times over
//  plus an upward stage, and it is the only stage here that the signal path
//  calls directly rather than through FxRack, because it is the plugin's
//  COMP page and not a pedal.
//
//  Linked detection is the rule wherever a stage acts on stereo: both channels
//  are given the gain the louder of them asked for, because two independent
//  detectors pull the image toward whichever side moved first. The rack's
//  creative effects may be per-channel; the dynamics are not.
// =============================================================================
#pragma once

#include "FxPrimitives.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace j37dsp::fx
{

// =============================================================================
//  Noise gate. Threshold from the amount, one fast attack and one slow release,
//  and hysteresis so a signal hovering at the threshold does not chatter.
// =============================================================================
class Gate
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        detector.setTimes (1.0f, 80.0f, rate);
        openCoeff = 1.0f - std::exp (-1.0f / (0.0005f * static_cast<float> (rate)));
        closeCoeff = 1.0f - std::exp (-1.0f / (0.040f * static_cast<float> (rate)));
        reset();
    }

    void reset() noexcept
    {
        detector.reset();
        gain = 1.0f;
        open = true;
    }

    void process (float& left, float& right, float amount) noexcept
    {
        const auto depth = clamp01 (amount);
        const auto thresholdDb = -60.0f + 54.0f * depth;
        const auto threshold = std::pow (10.0f, thresholdDb * 0.05f);
        const auto closeThreshold = threshold * 0.7f;

        const auto peak = std::max (std::abs (left), std::abs (right));
        const auto envelope = detector.process (peak);

        if (open)
            open = envelope > closeThreshold;
        else
            open = envelope > threshold;

        const auto target = open ? 1.0f : 0.0f;
        gain += (target - gain) * (target > gain ? openCoeff : closeCoeff);
        gain = flushDenormal (gain);

        left *= gain;
        right *= gain;
    }

private:
    EnvelopeFollower detector;
    double rate = 48000.0;
    float openCoeff = 0.04f;
    float closeCoeff = 0.0005f;
    float gain = 1.0f;
    bool open = true;
};

// =============================================================================
//  De-esser: a split-band compressor that only ever acts on the sibilance band.
//
//  Splitting at a fixed 5 kHz and attenuating only the high half is what keeps
//  the body of the word intact - a broadband compressor turned up far enough to
//  catch an "s" is a compressor that ducks the whole voice on every "s", which is
//  the pumping de-essers are hated for. The two halves sum back to the input, so
//  at zero reduction the stage is bit-exact.
// =============================================================================
class DeEsser
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        splitterLeft.setCutoff (5000.0f, rate);
        splitterRight.setCutoff (5000.0f, rate);
        detector.setTimes (0.5f, 30.0f, rate);
        attackCoeff = 1.0f - std::exp (-1.0f / (0.0005f * static_cast<float> (rate)));
        releaseCoeff = 1.0f - std::exp (-1.0f / (0.020f * static_cast<float> (rate)));
        reset();
    }

    void reset() noexcept
    {
        splitterLeft.reset();
        splitterRight.reset();
        detector.reset();
        reduction = 1.0f;
    }

    void process (float& left, float& right, float amount) noexcept
    {
        const auto depth = clamp01 (amount);
        const auto lowLeft = splitterLeft.lowPass (left);
        const auto lowRight = splitterRight.lowPass (right);
        const auto highLeft = left - lowLeft;
        const auto highRight = right - lowRight;

        const auto envelope = detector.process (std::max (std::abs (highLeft), std::abs (highRight)));
        const auto threshold = std::pow (10.0f, (-40.0f + 20.0f * (1.0f - depth)) * 0.05f);

        auto target = 1.0f;

        if (envelope > threshold)
        {
            const auto excess = std::min (1.0f, (envelope - threshold) / std::max (threshold, 1.0e-9f));
            const auto maximumReductionDb = 14.0f * depth;
            target = std::pow (10.0f, -maximumReductionDb * excess * 0.05f);
        }

        reduction += (target - reduction) * (target < reduction ? attackCoeff : releaseCoeff);
        reduction = flushDenormal (reduction);

        left = lowLeft + highLeft * reduction;
        right = lowRight + highRight * reduction;
    }

private:
    OnePole splitterLeft, splitterRight;
    EnvelopeFollower detector;
    double rate = 48000.0;
    float attackCoeff = 0.04f;
    float releaseCoeff = 0.001f;
    float reduction = 1.0f;
};

// =============================================================================
//  Anti-spike: 3-sample median + sample-rate-compensated slew limiter.
//
//  Catches pick clicks, cable pops, and single-sample impulses faster than any
//  envelope compressor can react.
// =============================================================================
class AntiSpike
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        reset();
    }

    void reset() noexcept
    {
        historyLeft = { 0.0f, 0.0f, 0.0f };
        historyRight = { 0.0f, 0.0f, 0.0f };
        lastLeft = lastRight = 0.0f;
        filled = 0;
    }

    void process (float& left, float& right, float amount) noexcept
    {
        if (! std::isfinite (left)) left = 0.0f;
        if (! std::isfinite (right)) right = 0.0f;

        const auto mix = clamp01 (amount);
        if (mix <= 1.0e-5f)
            return;

        const auto dryLeft = left;
        const auto dryRight = right;

        historyLeft[0] = historyLeft[1];
        historyLeft[1] = historyLeft[2];
        historyLeft[2] = left;
        historyRight[0] = historyRight[1];
        historyRight[1] = historyRight[2];
        historyRight[2] = right;

        if (filled < 3)
            ++filled;

        const auto medianLeft = filled < 3 ? left : middleOfThree (historyLeft);
        const auto medianRight = filled < 3 ? right : middleOfThree (historyRight);

        // Preserve physical V/ms slew rate across 44.1..384 kHz engine rates.
        const auto rateScale = static_cast<float> (std::min (1.0, 48000.0 / rate));
        const auto maximumStep = (0.25f * rateScale) / std::max (0.1f, mix);
        const auto limitedLeft = flushDenormal (
            lastLeft + std::clamp (medianLeft - lastLeft, -maximumStep, maximumStep));
        const auto limitedRight = flushDenormal (
            lastRight + std::clamp (medianRight - lastRight, -maximumStep, maximumStep));

        lastLeft = limitedLeft;
        lastRight = limitedRight;

        left = dryLeft + (limitedLeft - dryLeft) * mix;
        right = dryRight + (limitedRight - dryRight) * mix;
    }

private:
    static float middleOfThree (const std::array<float, 3>& values) noexcept
    {
        const auto a = values[0], b = values[1], c = values[2];
        return std::max (std::min (a, b), std::min (std::max (a, b), c));
    }

    std::array<float, 3> historyLeft {}, historyRight {};
    double rate = 48000.0;
    float lastLeft = 0.0f, lastRight = 0.0f;
    int filled = 0;
};

// =============================================================================
//  De-Harsh: phase-coherent 2.2 - 5.5 kHz dynamic harshness suppressor.
// =============================================================================
class DeHarsh
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        lowerLeft.setCutoff (2200.0f, rate);
        lowerRight.setCutoff (2200.0f, rate);
        upperLeft.setCutoff (5500.0f, rate);
        upperRight.setCutoff (5500.0f, rate);
        bandDetector.setTimes (2.0f, 60.0f, rate);
        broadDetector.setTimes (15.0f, 120.0f, rate);
        attackCoeff = 1.0f - std::exp (-1.0f / (0.0015f * static_cast<float> (rate)));
        releaseCoeff = 1.0f - std::exp (-1.0f / (0.045f * static_cast<float> (rate)));
        reset();
    }

    void reset() noexcept
    {
        lowerLeft.reset();
        lowerRight.reset();
        upperLeft.reset();
        upperRight.reset();
        bandDetector.reset();
        broadDetector.reset();
        reduction = 1.0f;
    }

    void process (float& left, float& right, float amount) noexcept
    {
        if (! std::isfinite (left)) left = 0.0f;
        if (! std::isfinite (right)) right = 0.0f;

        const auto depth = clamp01 (amount);
        if (depth <= 1.0e-5f)
            return;

        const auto lowL = lowerLeft.lowPass (left);
        const auto lowR = lowerRight.lowPass (right);
        const auto highL = upperLeft.lowPass (left);
        const auto highR = upperRight.lowPass (right);
        const auto bandL = highL - lowL;
        const auto bandR = highR - lowR;

        const auto bandEnv = bandDetector.process (std::max (std::abs (bandL), std::abs (bandR)));
        const auto broadEnv = broadDetector.process (std::max (std::abs (left), std::abs (right)));
        const auto absThreshold = std::pow (10.0f, (-36.0f + 18.0f * (1.0f - depth)) * 0.05f);
        const auto relThreshold = broadEnv * (0.45f - 0.15f * depth);
        const auto threshold = std::max (absThreshold, relThreshold);

        auto target = 1.0f;
        if (bandEnv > threshold)
        {
            const auto excess = std::min (1.0f, (bandEnv - threshold) / std::max (threshold, 1.0e-9f));
            target = std::pow (10.0f, -12.0f * depth * excess * 0.05f);
        }

        reduction += (target - reduction) * (target < reduction ? attackCoeff : releaseCoeff);
        reduction = flushDenormal (reduction);

        left = (left - bandL) + bandL * reduction;
        right = (right - bandR) + bandR * reduction;
    }

private:
    OnePole lowerLeft, lowerRight, upperLeft, upperRight;
    EnvelopeFollower bandDetector, broadDetector;
    double rate = 48000.0;
    float attackCoeff = 0.014f;
    float releaseCoeff = 0.0005f;
    float reduction = 1.0f;
};

// =============================================================================
//  De-Box: phase-coherent 200 - 550 Hz dynamic boxiness / mud tamer.
// =============================================================================
class DeBox
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        lowerLeft.setCutoff (200.0f, rate);
        lowerRight.setCutoff (200.0f, rate);
        upperLeft.setCutoff (550.0f, rate);
        upperRight.setCutoff (550.0f, rate);
        detector.setTimes (8.0f, 120.0f, rate);
        attackCoeff = 1.0f - std::exp (-1.0f / (0.004f * static_cast<float> (rate)));
        releaseCoeff = 1.0f - std::exp (-1.0f / (0.090f * static_cast<float> (rate)));
        reset();
    }

    void reset() noexcept
    {
        lowerLeft.reset();
        lowerRight.reset();
        upperLeft.reset();
        upperRight.reset();
        detector.reset();
        reduction = 1.0f;
    }

    void process (float& left, float& right, float amount) noexcept
    {
        if (! std::isfinite (left)) left = 0.0f;
        if (! std::isfinite (right)) right = 0.0f;

        const auto depth = clamp01 (amount);
        if (depth <= 1.0e-5f)
            return;

        const auto lowL = lowerLeft.lowPass (left);
        const auto lowR = lowerRight.lowPass (right);
        const auto highL = upperLeft.lowPass (left);
        const auto highR = upperRight.lowPass (right);
        const auto bandL = highL - lowL;
        const auto bandR = highR - lowR;

        const auto envelope = detector.process (std::max (std::abs (bandL), std::abs (bandR)));
        const auto threshold = std::pow (10.0f, (-34.0f + 16.0f * (1.0f - depth)) * 0.05f);

        auto target = 1.0f;
        if (envelope > threshold)
        {
            const auto excess = std::min (1.0f, (envelope - threshold) / std::max (threshold, 1.0e-9f));
            target = std::pow (10.0f, -12.0f * depth * excess * 0.05f);
        }

        reduction += (target - reduction) * (target < reduction ? attackCoeff : releaseCoeff);
        reduction = flushDenormal (reduction);

        left = (left - bandL) + bandL * reduction;
        right = (right - bandR) + bandR * reduction;
    }

private:
    OnePole lowerLeft, lowerRight, upperLeft, upperRight;
    EnvelopeFollower detector;
    double rate = 48000.0;
    float attackCoeff = 0.005f;
    float releaseCoeff = 0.00023f;
    float reduction = 1.0f;
};

// =============================================================================
//  Mouth De-Click: real-time HF (>1.8 kHz) short-impulse click suppressor.
//  Uses fast-vs-slow HF crest ratio with a 10 ms max burst duration so
//  sustained sibilance and cymbals release cleanly untouched.
// =============================================================================
class MouthDeClick
{
public:
    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        splitterLeft.setCutoff (1800.0f, rate);
        splitterRight.setCutoff (1800.0f, rate);
        fastDetector.setTimes (0.15f, 3.0f, rate);
        slowDetector.setTimes (25.0f, 60.0f, rate);
        attackCoeff = 1.0f - std::exp (-1.0f / (0.0002f * static_cast<float> (rate)));
        releaseCoeff = 1.0f - std::exp (-1.0f / (0.006f * static_cast<float> (rate)));
        maxBurstSamples = std::max (1, static_cast<int> (0.010 * rate));
        reset();
    }

    void reset() noexcept
    {
        splitterLeft.reset();
        splitterRight.reset();
        fastDetector.reset();
        slowDetector.reset();
        histL = { 0.0f, 0.0f, 0.0f };
        histR = { 0.0f, 0.0f, 0.0f };
        reduction = 1.0f;
        burstSamples = 0;
        filled = 0;
    }

    void process (float& left, float& right, float amount) noexcept
    {
        if (! std::isfinite (left)) left = 0.0f;
        if (! std::isfinite (right)) right = 0.0f;

        const auto depth = clamp01 (amount);
        if (depth <= 1.0e-5f)
            return;

        const auto lowL = splitterLeft.lowPass (left);
        const auto lowR = splitterRight.lowPass (right);
        const auto highL = left - lowL;
        const auto highR = right - lowR;

        histL[0] = histL[1];
        histL[1] = histL[2];
        histL[2] = highL;
        histR[0] = histR[1];
        histR[1] = histR[2];
        histR[2] = highR;
        if (filled < 3)
            ++filled;

        const auto hfPeak = std::max (std::abs (highL), std::abs (highR));
        const auto fastEnv = fastDetector.process (hfPeak);
        const auto slowEnv = slowDetector.process (hfPeak);

        const auto ratioThresh = 4.2f - 2.6f * depth;
        const bool isBurst = (fastEnv > slowEnv * ratioThresh) && (fastEnv > 1.0e-4f);
        if (isBurst)
            burstSamples = std::min (maxBurstSamples + 1, burstSamples + 1);
        else
            burstSamples = std::max (0, burstSamples - 2);

        const bool clickActive = isBurst && (burstSamples < maxBurstSamples);
        auto target = 1.0f;
        float medianBlend = 0.0f;
        if (clickActive)
        {
            const auto ratio = fastEnv / std::max (slowEnv * ratioThresh, 1.0e-6f);
            const auto excess = std::min (1.0f, (ratio - 1.0f) * 0.5f + 0.35f);
            target = std::pow (10.0f, -24.0f * depth * excess * 0.05f);
            medianBlend = std::min (1.0f, depth * excess);
        }

        reduction += (target - reduction) * (target < reduction ? attackCoeff : releaseCoeff);
        reduction = flushDenormal (reduction);

        const auto medL = filled < 3 ? highL : middleOfThree (histL);
        const auto medR = filled < 3 ? highR : middleOfThree (histR);
        const auto cleanedL = (highL + (medL - highL) * medianBlend) * reduction;
        const auto cleanedR = (highR + (medR - highR) * medianBlend) * reduction;

        left = lowL + cleanedL;
        right = lowR + cleanedR;
    }

private:
    static float middleOfThree (const std::array<float, 3>& v) noexcept
    {
        return std::max (std::min (v[0], v[1]), std::min (std::max (v[0], v[1]), v[2]));
    }

    OnePole splitterLeft, splitterRight;
    EnvelopeFollower fastDetector, slowDetector;
    std::array<float, 3> histL {}, histR {};
    double rate = 48000.0;
    float attackCoeff = 0.098f;
    float releaseCoeff = 0.0035f;
    float reduction = 1.0f;
    int maxBurstSamples = 480;
    int burstSamples = 0;
    int filled = 0;
};

// =============================================================================
//  Multiband compressor with an upward stage.
//
//  The COMP page used to be one feed-forward compressor on the finished signal.
//  It is now three of them, split at 120 Hz and 1.2 kHz - the two corners that
//  put the bass, the body of an instrument and the presence range in separate
//  hands, which is the split a mastering compressor actually uses - plus an
//  UPWARD stage that lifts what sits below its threshold toward it.
//
//  Upward compression is the other direction from the downward one and it is not
//  a makeup gain: the downward stage turns the loud down, the upward stage turns
//  the quiet up, and only the second changes the dynamic range at the bottom of
//  the programme. Both are reported through the same MIX, so the page's knob
//  still means "how much of the compressor reaches the output".
//
//  The split is phase-coherent by construction (three branches of two cascaded
//  one-poles that sum back to the input), and the band gains are linked across
//  the two channels so the image does not wander.
// =============================================================================
class MultibandCompressor
{
public:
    struct Settings
    {
        float thresholdDb = -18.0f;
        float ratio = 4.0f;
        float attackMs = 10.0f;
        float releaseMs = 120.0f;
        float kneeDb = 6.0f;
        float makeupDb = 0.0f;
        float mix = 1.0f;
        float upward = 0.0f;      ///< 0..1, how much of the upward stage is in
    };

    static constexpr int bands = 3;

    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        updateRateDependentCoefficients();
        reset();
    }

    /** Allocation-free sample-rate change without resetting envelopes. */
    void setSampleRate (double sampleRate) noexcept
    {
        const double next = sampleRate > 0.0 ? sampleRate : 48000.0;
        if (std::abs (next - rate) < 1.0)
            return;
        rate = next;
        updateRateDependentCoefficients();
    }

    void reset() noexcept
    {
        for (auto& split : states)
        {
            split.lowSplitter.reset();
            split.lowSplitter2.reset();
            split.highSplitter.reset();
            split.highSplitter2.reset();
        }

        for (auto& band : bandStates)
        {
            band.detector.reset();
            band.gain = 1.0f;
        }

        upwardDetector.reset();
        upwardGain = 1.0f;
        currentMakeup = 1.0f;
        lastReductionDb = 0.0f;
    }

    float getLastReductionDb() const noexcept { return lastReductionDb; }

    void process (float& left, float& right, const Settings& settings) noexcept
    {
        const auto mix = clamp01 (settings.mix);

        if (mix <= 1.0e-5f)
        {
            lastReductionDb = 0.0f;
            return;
        }

        const float inL = std::isfinite (left) ? left : 0.0f;
        const float inR = std::isfinite (right) ? right : 0.0f;

        if (std::abs (settings.makeupDb - cachedMakeupDb) > 1.0e-4f)
        {
            cachedMakeupDb = settings.makeupDb;
            targetMakeup = std::pow (10.0f, cachedMakeupDb * 0.05f);
        }
        if (std::abs (settings.attackMs - cachedAttackMs) > 1.0e-3f
            || std::abs (settings.releaseMs - cachedReleaseMs) > 1.0e-3f)
        {
            cachedAttackMs = settings.attackMs;
            cachedReleaseMs = settings.releaseMs;
            attackCoeff = smoothingCoefficient (cachedAttackMs);
            releaseCoeff = smoothingCoefficient (cachedReleaseMs);
            for (auto& band : bandStates)
                band.detector.setTimes (cachedAttackMs, cachedReleaseMs, rate);
        }

        currentMakeup += (targetMakeup - currentMakeup) * makeupCoeff;
        const auto thresholdDb = settings.thresholdDb;
        const auto ratio = std::max (1.0f, settings.ratio);
        const auto attack = attackCoeff;
        const auto release = releaseCoeff;

        // Split both sides first, so each band's DETECTOR can be fed the louder
        // of the two channels and both sides then take that one gain. Splitting
        // and detecting per channel would let the sides compress at different
        // instants, which is where image wander on a transient comes from.
        std::array<float, bands> leftBands {}, rightBands {};
        splitIntoBands (inL, states[0], leftBands);
        splitIntoBands (inR, states[1], rightBands);

        float compressedLeft = 0.0f, compressedRight = 0.0f;
        float maxReductionDb = 0.0f;

        for (std::size_t band = 0; band < bands; ++band)
        {
            auto& state = bandStates[band];
            const auto peak = std::max (std::abs (leftBands[band]), std::abs (rightBands[band]));
            state.detector.process (peak);

            const auto levelDb = 20.0f * std::log10 (std::max (state.detector.value(), 1.0e-9f));
            const auto over = levelDb - thresholdDb;
            const auto halfKnee = std::max (0.0f, settings.kneeDb) * 0.5f;
            const auto slope = 1.0f - 1.0f / ratio;
            auto reductionDb = 0.0f;

            if (over > halfKnee)
            {
                reductionDb = over * slope;
            }
            else if (halfKnee > 0.0f && over > -halfKnee)
            {
                const auto position = (over + halfKnee) / (2.0f * halfKnee);
                reductionDb = slope * position * position * halfKnee;
            }

            maxReductionDb = std::max (maxReductionDb, reductionDb);
            const auto targetGain = std::pow (10.0f, -reductionDb * 0.05f);

            const auto coefficient = targetGain < state.gain ? attack : release;
            state.gain += (targetGain - state.gain) * coefficient;
            state.gain = flushDenormal (state.gain);

            compressedLeft += leftBands[band] * state.gain;
            compressedRight += rightBands[band] * state.gain;
        }

        lastReductionDb = -maxReductionDb;
        compressedLeft *= currentMakeup;
        compressedRight *= currentMakeup;

        // Upward stage with noise-floor taper (-72..-60 dBFS) so silence is never
        // boosted by +18 dB, and asymmetric smoothing (fast pull-down, slow lift).
        const auto upward = clamp01 (settings.upward);

        if (upward > 1.0e-5f || std::abs (upwardGain - 1.0f) > 1.0e-4f)
        {
            const auto peak = std::max (std::abs (compressedLeft), std::abs (compressedRight));
            upwardDetector.process (peak);

            float targetGain = 1.0f;
            if (upward > 1.0e-5f)
            {
                const auto levelDb = 20.0f * std::log10 (std::max (upwardDetector.value(), 1.0e-9f));
                const auto floorGate = std::clamp ((levelDb + 72.0f) / 12.0f, 0.0f, 1.0f);
                const auto deficit = std::clamp (-30.0f - levelDb, 0.0f, 18.0f) * floorGate;
                targetGain = std::pow (10.0f, deficit * upward * 0.05f);
            }

            const auto coeff = (targetGain < upwardGain) ? upwardAttackCoeff : upwardReleaseCoeff;
            upwardGain += (targetGain - upwardGain) * coeff;
            upwardGain = flushDenormal (upwardGain);

            compressedLeft *= upwardGain;
            compressedRight *= upwardGain;
        }

        left = inL + (compressedLeft - inL) * mix;
        right = inR + (compressedRight - inR) * mix;
    }

private:
    void updateRateDependentCoefficients() noexcept
    {
        for (auto& split : states)
        {
            split.lowSplitter.setCutoff (120.0f, rate);
            split.lowSplitter2.setCutoff (120.0f, rate);
            split.highSplitter.setCutoff (1200.0f, rate);
            split.highSplitter2.setCutoff (1200.0f, rate);
        }

        for (auto& band : bandStates)
            band.detector.setTimes (cachedAttackMs, cachedReleaseMs, rate);

        upwardDetector.setTimes (20.0f, 200.0f, rate);
        attackCoeff = smoothingCoefficient (cachedAttackMs);
        releaseCoeff = smoothingCoefficient (cachedReleaseMs);
        upwardAttackCoeff = smoothingCoefficient (3.0f);
        upwardReleaseCoeff = smoothingCoefficient (200.0f);
        makeupCoeff = smoothingCoefficient (15.0f);
    }

    float smoothingCoefficient (float milliseconds) const noexcept
    {
        const auto seconds = std::max (0.05f, milliseconds) * 0.001f;
        return 1.0f - std::exp (-1.0f / (seconds * static_cast<float> (rate)));
    }

    struct SplitState
    {
        OnePole lowSplitter, lowSplitter2, highSplitter, highSplitter2;
    };

    struct BandState
    {
        EnvelopeFollower detector;
        float gain = 1.0f;
    };

    void splitIntoBands (float input, SplitState& split, std::array<float, bands>& out) noexcept
    {
        const auto low = split.lowSplitter2.lowPass (split.lowSplitter.lowPass (input));
        const auto belowHigh = split.highSplitter2.lowPass (split.highSplitter.lowPass (input));

        out[0] = low;
        out[1] = belowHigh - low;
        out[2] = input - belowHigh;
    }

    std::array<SplitState, 2> states;
    std::array<BandState, bands> bandStates;
    EnvelopeFollower upwardDetector;
    double rate = 48000.0;
    float upwardGain = 1.0f;
    float cachedAttackMs = 10.0f;
    float cachedReleaseMs = 120.0f;
    float cachedMakeupDb = 0.0f;
    float attackCoeff = 0.002f;
    float releaseCoeff = 0.0002f;
    float upwardAttackCoeff = 0.007f;
    float upwardReleaseCoeff = 0.0001f;
    float makeupCoeff = 0.0014f;
    float targetMakeup = 1.0f;
    float currentMakeup = 1.0f;
    float lastReductionDb = 0.0f;
};

} // namespace j37dsp::fx
