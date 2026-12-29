// =============================================================================
//  The conventional feed-forward compressor on the finished signal, plus the
//  upgraded StereoCompressor with 5 topologies (Clean/Opto/VCA/FET/Bus),
//  Linked/DualMono/MidSide channel modes, variable knee, dynamic lookahead,
//  and TPT sidechain HPF.
//
//  Real-time safe: zero heap allocations on audio thread, zero per-sample
//  exp/pow/log10/Decibels calls (uses j37math fast branchless dB helpers and
//  block-rate coefficients).
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

//==============================================================================
/** A conventional feed-forward compressor for the finished signal. It is
    deliberately separate from GlueCompressor, including its detector state. */
struct StandardCompressor
{
    float envelope = 0.0f;
    float gain = 1.0f;

    void reset() noexcept { envelope = 0.0f; gain = 1.0f; }

    /** Block-rate coefficients, so the per-sample loop does no std::exp work. */
    struct Coefficients
    {
        float attack = 0.0f;
        float release = 0.0f;
    };

    static Coefficients makeCoefficients (float sampleRate, float attackMs,
                                          float releaseMs) noexcept
    {
        const auto coefficientForMs = [] (float sRate, float milliseconds) noexcept
        {
            const auto seconds = std::max (0.001f, milliseconds * 0.001f);
            return 1.0f - std::exp (-1.0f / (std::max (1.0f, sRate) * seconds));
        };

        return { coefficientForMs (sampleRate, attackMs),
                 coefficientForMs (sampleRate, releaseMs) };
    }

    float process (float input, float thresholdDb, float ratio,
                   float kneeDb, float makeupDb,
                   const Coefficients& coefficients) noexcept
    {
        if (! std::isfinite (input))
            return 0.0f;

        const auto detector = input * input;
        const auto detectorCoefficient = detector > envelope
            ? coefficients.attack : coefficients.release;
        envelope += (detector - envelope) * detectorCoefficient;
        if (! std::isfinite (envelope) || envelope < 1.0e-20f)
            envelope = 0.0f;

        const auto envelopeDb = j37math::fastPowerToDb (envelope, -100.0f);
        const auto safeRatio = std::max (1.0f, ratio);
        const auto halfKnee = std::max (0.01f, kneeDb * 0.5f);
        const auto over = envelopeDb - thresholdDb;
        float reductionDb = 0.0f;
        if (over > halfKnee)
            reductionDb = -(1.0f - 1.0f / safeRatio) * over;
        else if (over > -halfKnee)
        {
            const auto progress = over + halfKnee;
            reductionDb = -(1.0f - 1.0f / safeRatio) * progress * progress
                        / (4.0f * halfKnee);
        }
        const auto targetGain = j37math::fastDbToGain (reductionDb + makeupDb);
        const auto gainCoefficient = targetGain < gain
            ? coefficients.attack : coefficients.release;
        gain += (targetGain - gain) * gainCoefficient;
        if (! std::isfinite (gain))
            gain = 1.0f;
        return input * gain;
    }
};

//==============================================================================
/** Upgraded stereo compressor supporting variable knee, lookahead (0-5 ms),
    sidechain HPF, Linked/DualMono/MidSide modes, and 5 classic topologies. */
class StereoCompressor
{
public:
    enum class Topology : int
    {
        clean = 0,
        opto = 1,
        vca = 2,
        fet = 3,
        bus = 4,
        tube = 5
    };

    enum class ChannelMode : int
    {
        linked = 0,
        dualMono = 1,
        midSide = 2
    };

    struct Settings
    {
        float thresholdDb = -18.0f;
        float ratio = 2.0f;
        float attackMs = 10.0f;
        float releaseMs = 100.0f;
        float kneeDb = 3.0f;
        float makeupDb = 0.0f;
        float lookaheadMs = 0.0f;
        float scHpfHz = 0.0f;
        float inputDb = 0.0f;
        float scEmphasis01 = 0.0f;
        float stereoLink01 = 1.0f;
        bool autoRelease = false;
        bool allButtons = false;
        ChannelMode channelMode = ChannelMode::linked;
        Topology topology = Topology::clean;
    };

    struct BlockCoeffs
    {
        float attackAlpha = 0.05f;
        float releaseAlpha = 0.001f;
        float slowReleaseAlpha = 0.0002f;
        float progAlpha = 0.0002f;
        float inputGainLin = 1.0f;
        float makeupGainLin = 1.0f;
        float effectiveKneeDb = 3.0f;
        float scHpfG = 0.0f;
        bool scHpfEnabled = false;
        float scEmphG = 0.0f;
        float scEmphGain = 0.0f;
        bool scEmphEnabled = false;
        int lookaheadSamples = 0;
    };

    static constexpr std::size_t minLookaheadCapacity = 2048;

    static std::size_t requiredCapacityFor (double sr) noexcept
    {
        const double rate = std::max (8000.0, sr);
        return std::max (minLookaheadCapacity,
                         static_cast<std::size_t> (std::ceil (rate * 0.0055)) + 16u);
    }

    static int lookaheadSamplesFor (double sr, float lookaheadMs) noexcept
    {
        const double rate = std::max (8000.0, sr);
        const double lookSec = static_cast<double> (std::clamp (lookaheadMs, 0.0f, 5.0f)) * 0.001;
        const int maxLag = static_cast<int> (requiredCapacityFor (rate)) - 2;
        return std::clamp (static_cast<int> (std::lround (lookSec * rate)), 0, maxLag);
    }

    StereoCompressor()
    {
        prepare (48000.0);
    }

    void prepare (double sr)
    {
        sampleRate = std::max (8000.0, sr);
        const std::size_t cap = requiredCapacityFor (sampleRate);
        delayL.assign (cap, 0.0f);
        delayR.assign (cap, 0.0f);
        tubeDcAlpha = static_cast<float> (1.0 - std::exp (-6.283185307179586 * 10.0 / sampleRate));
        reset();
    }

    std::size_t getBufferCapacity() const noexcept { return delayL.size(); }

    void reset() noexcept
    {
        std::fill (delayL.begin(), delayL.end(), 0.0f);
        std::fill (delayR.begin(), delayR.end(), 0.0f);
        writeIdx = 0;
        env = { 0.0f, 0.0f };
        gain = { 1.0f, 1.0f };
        progEnv = { 0.0f, 0.0f };
        fbPrevOut = { 0.0f, 0.0f };
        scHpfState = { 0.0f, 0.0f };
        scEmphState = { 0.0f, 0.0f };
        tubeDcState = { 0.0f, 0.0f };
        lastGainLin = 1.0f;
    }

    static BlockCoeffs computeBlockCoeffs (double sr, const Settings& s) noexcept
    {
        constexpr double pi = 3.14159265358979323846;
        const double rate = std::max (8000.0, sr);
        const float rateF = static_cast<float> (rate);

        float attMs = std::clamp (s.attackMs, 0.02f, 250.0f);
        float relMs = std::clamp (s.releaseMs, 5.0f, 5000.0f);
        float kneeDb = std::clamp (s.kneeDb, 0.0f, 24.0f);
        float slowRelMs = relMs;

        switch (s.topology)
        {
            case Topology::clean:
            case Topology::vca:
                slowRelMs = std::max (relMs * 2.5f, 250.0f);
                break;
            case Topology::opto:
                attMs = std::max (attMs, 8.0f);
                slowRelMs = std::max (relMs * 3.0f, 500.0f);
                kneeDb += 4.0f;
                break;
            case Topology::fet:
                if (s.allButtons)
                {
                    attMs = std::min (attMs, 0.05f);
                    relMs = std::max (15.0f, relMs * 0.5f);
                    kneeDb = 0.5f;
                }
                slowRelMs = relMs;
                break;
            case Topology::bus:
                slowRelMs = std::max (relMs * 2.5f, 240.0f);
                kneeDb = std::max (kneeDb, 2.0f);
                break;
            case Topology::tube:
                // Vari-Mu / Fairchild-style soft progressive tube compression.
                slowRelMs = std::max (relMs * 2.2f, 250.0f);
                kneeDb += 6.0f;
                break;
        }

        BlockCoeffs c;
        c.attackAlpha = onePoleAlpha (rateF, attMs * 0.001f);
        c.releaseAlpha = onePoleAlpha (rateF, relMs * 0.001f);
        c.slowReleaseAlpha = onePoleAlpha (rateF, slowRelMs * 0.001f);
        c.progAlpha = onePoleAlpha (rateF, 0.150f);
        c.inputGainLin = std::pow (10.0f, std::clamp (s.inputDb, -24.0f, 24.0f) * 0.05f);
        c.makeupGainLin = std::pow (10.0f, std::clamp (s.makeupDb, -24.0f, 24.0f) * 0.05f);
        c.effectiveKneeDb = std::max (0.01f, kneeDb);
        c.lookaheadSamples = lookaheadSamplesFor (rate, s.lookaheadMs);

        if (s.scHpfHz >= 20.0f)
        {
            const double fc = std::min (static_cast<double> (std::clamp (s.scHpfHz, 20.0f, 400.0f)),
                                        rate * 0.40);
            c.scHpfG = static_cast<float> (std::tan (pi * fc / rate));
            c.scHpfEnabled = true;
        }
        if (s.scEmphasis01 > 1.0e-4f)
        {
            const double fc = std::min (2500.0, rate * 0.40);
            c.scEmphG = static_cast<float> (std::tan (pi * fc / rate));
            c.scEmphGain = std::clamp (s.scEmphasis01, 0.0f, 1.0f) * 2.5f;
            c.scEmphEnabled = true;
        }
        return c;
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, const BlockCoeffs& c,
                       float extScL = 0.0f, float extScR = 0.0f,
                       bool useExternalSc = false) noexcept
    {
        const float inL = (std::isfinite (left) ? left : 0.0f) * c.inputGainLin;
        const float inR = (numChannels >= 2)
                              ? (std::isfinite (right) ? right : 0.0f) * c.inputGainLin
                              : inL;

        const std::size_t cap = delayL.size();
        if (cap < 4u)
            return;

        // Lookahead ring for the audio path.
        delayL[writeIdx] = inL;
        delayR[writeIdx] = inR;
        const std::size_t lag = static_cast<std::size_t> (
            std::clamp (c.lookaheadSamples, 0, static_cast<int> (cap) - 2));
        const std::size_t readIdx = (writeIdx + cap - lag) % cap;
        const float delL = delayL[readIdx];
        const float delR = delayR[readIdx];
        writeIdx = (writeIdx + 1u) % cap;

        float sigDetL = useExternalSc ? (std::isfinite (extScL) ? extScL : 0.0f) : inL;
        float sigDetR = useExternalSc
                            ? ((numChannels >= 2) ? (std::isfinite (extScR) ? extScR : 0.0f) : sigDetL)
                            : inR;

        if (c.scHpfEnabled)
        {
            sigDetL = processOnePoleHpf (sigDetL, c.scHpfG, scHpfState[0]);
            sigDetR = (numChannels >= 2)
                          ? processOnePoleHpf (sigDetR, c.scHpfG, scHpfState[1])
                          : sigDetL;
        }
        if (c.scEmphEnabled)
        {
            // LA-2A R37 HF sidechain emphasis shelf.
            sigDetL += c.scEmphGain * processOnePoleHpf (sigDetL, c.scEmphG, scEmphState[0]);
            sigDetR = (numChannels >= 2)
                          ? (sigDetR + c.scEmphGain * processOnePoleHpf (sigDetR, c.scEmphG, scEmphState[1]))
                          : sigDetL;
        }

        const bool isFet = (s.topology == Topology::fet);
        if (isFet && ! useExternalSc)
        {
            // Feedback-influenced peak detection characteristic of classic FET units.
            const float fbWeight = s.allButtons ? 0.65f : 0.50f;
            const float ffWeight = 1.0f - fbWeight;
            sigDetL = ffWeight * sigDetL + fbWeight * fbPrevOut[0];
            sigDetR = ffWeight * sigDetR + fbWeight * fbPrevOut[1];
        }

        const bool useRms = (s.topology == Topology::vca || s.topology == Topology::tube);
        const bool dualStageRel = (s.topology == Topology::opto) || s.autoRelease;

        float outL = delL;
        float outR = delR;
        float appliedGainMin = 1.0f;

        if (s.channelMode == ChannelMode::midSide && numChannels >= 2)
        {
            const float delM = 0.5f * (delL + delR);
            const float delS = 0.5f * (delL - delR);
            const float detM = 0.5f * (sigDetL + sigDetR);
            const float detS = 0.5f * (sigDetL - sigDetR);

            const float gM = updateChannel (0, detM, s, c, useRms, dualStageRel);
            const float gS = updateChannel (1, detS, s, c, useRms, dualStageRel);
            const float outM = delM * gM * c.makeupGainLin;
            const float outS = delS * gS * c.makeupGainLin;
            outL = outM + outS;
            outR = outM - outS;
            appliedGainMin = std::min (gM, gS);
        }
        else if (s.channelMode == ChannelMode::dualMono && numChannels >= 2)
        {
            const float gL = updateChannel (0, sigDetL, s, c, useRms, dualStageRel);
            const float gR = updateChannel (1, sigDetR, s, c, useRms, dualStageRel);
            outL = delL * gL * c.makeupGainLin;
            outR = delR * gR * c.makeupGainLin;
            appliedGainMin = std::min (gL, gR);
        }
        else
        {
            if (numChannels >= 2 && s.stereoLink01 < 0.999f)
            {
                const float gL = updateChannel (0, sigDetL, s, c, useRms, dualStageRel);
                const float gR = updateChannel (1, sigDetR, s, c, useRms, dualStageRel);
                const float gLinked = std::min (gL, gR);
                const float link = std::clamp (s.stereoLink01, 0.0f, 1.0f);
                const float appliedL = gL + link * (gLinked - gL);
                const float appliedR = gR + link * (gLinked - gR);
                outL = delL * appliedL * c.makeupGainLin;
                outR = delR * appliedR * c.makeupGainLin;
                appliedGainMin = std::min (appliedL, appliedR);
            }
            else
            {
                const float linkedDet = (numChannels >= 2)
                                            ? std::max (std::abs (sigDetL), std::abs (sigDetR))
                                            : std::abs (sigDetL);
                const float g = updateChannel (0, linkedDet, s, c, useRms, dualStageRel);
                gain[1] = gain[0];
                outL = delL * g * c.makeupGainLin;
                outR = delR * g * c.makeupGainLin;
                appliedGainMin = g;
            }
        }

        // Subtle, DC-free analog output coloration per hardware topology.
        if (s.topology == Topology::fet)
        {
            if (s.allButtons)
            {
                outL = j37math::fastTanh (outL * 1.35f) / 1.35f;
                outR = j37math::fastTanh (outR * 1.35f) / 1.35f;
            }
            else
            {
                outL = 0.90f * outL + 0.10f * j37math::fastTanh (outL * 1.15f);
                outR = 0.90f * outR + 0.10f * j37math::fastTanh (outR * 1.15f);
            }
        }
        else if (s.topology == Topology::tube)
        {
            constexpr float b = 0.08f;
            const float tb = j37math::fastTanh (b);
            const float rawL = j37math::fastTanh (outL * 1.2f + b) - tb;
            const float rawR = j37math::fastTanh (outR * 1.2f + b) - tb;
            tubeDcState[0] += tubeDcAlpha * (rawL - tubeDcState[0]);
            tubeDcState[1] += tubeDcAlpha * (rawR - tubeDcState[1]);
            if (! std::isfinite (tubeDcState[0]) || std::abs (tubeDcState[0]) < 1.0e-18f) tubeDcState[0] = 0.0f;
            if (! std::isfinite (tubeDcState[1]) || std::abs (tubeDcState[1]) < 1.0e-18f) tubeDcState[1] = 0.0f;
            outL = 0.86f * outL + 0.14f * (rawL - tubeDcState[0]);
            outR = 0.86f * outR + 0.14f * (rawR - tubeDcState[1]);
        }
        else if (s.topology == Topology::opto)
        {
            outL = 0.93f * outL + 0.07f * j37math::fastTanh (outL * 1.1f);
            outR = 0.93f * outR + 0.07f * j37math::fastTanh (outR * 1.1f);
        }

        fbPrevOut[0] = std::isfinite (outL) ? outL : 0.0f;
        fbPrevOut[1] = std::isfinite (outR) ? outR : 0.0f;
        if (std::abs (fbPrevOut[0]) < 1.0e-18f) fbPrevOut[0] = 0.0f;
        if (std::abs (fbPrevOut[1]) < 1.0e-18f) fbPrevOut[1] = 0.0f;

        left = outL;
        if (numChannels >= 2)
            right = outR;
        lastGainLin = std::clamp (appliedGainMin, 1.0e-6f, 1.0f);
    }

    float getLastGainLin() const noexcept { return lastGainLin; }

    float getLastGainReductionDb() const noexcept
    {
        return j37math::fastGainToDb (std::max (lastGainLin, 1.0e-6f), -60.0f);
    }

private:
    static float onePoleAlpha (float sr, float seconds) noexcept
    {
        const float s = std::max (1.0e-5f, seconds);
        return std::clamp (1.0f - std::exp (-1.0f / (sr * s)), 0.0f, 1.0f);
    }

    static float processOnePoleHpf (float x, float g, float& state) noexcept
    {
        const float v = (x - state) * (g / (1.0f + g));
        const float lp = v + state;
        state = lp + v;
        if (! std::isfinite (state) || std::abs (state) < 1.0e-18f)
            state = 0.0f;
        return x - lp;
    }

    float updateChannel (std::size_t ch, float detSample, const Settings& s,
                         const BlockCoeffs& c, bool useRms, bool dualStageRel) noexcept
    {
        const float det = useRms ? (detSample * detSample) : std::abs (detSample);
        float& e = env[ch];
        float& g = gain[ch];
        float& p = progEnv[ch];

        const float envCoeff = (det > e) ? c.attackAlpha : c.releaseAlpha;
        e += (det - e) * envCoeff;
        if (! std::isfinite (e) || e < 1.0e-20f)
            e = 0.0f;

        const float envDb = useRms
                                ? j37math::fastPowerToDb (e, -100.0f)
                                : j37math::fastGainToDb (e, -100.0f);
        float safeRatio = std::max (1.0f, s.ratio);
        const float halfKnee = c.effectiveKneeDb * 0.5f;
        const float over = envDb - s.thresholdDb;
        if (s.topology == Topology::tube && over > 0.0f)
        {
            // Vari-Mu progressive ratio: starts gentle near threshold, tightens with overshoot.
            const float prog = std::min (over / 18.0f, 1.0f);
            safeRatio = 1.0f + (safeRatio - 1.0f) * (0.45f + 0.55f * prog);
        }
        float reductionDb = 0.0f;
        if (over > halfKnee)
            reductionDb = -(1.0f - 1.0f / safeRatio) * over;
        else if (over > -halfKnee)
        {
            const float progress = over + halfKnee;
            reductionDb = -(1.0f - 1.0f / safeRatio) * progress * progress
                        / (4.0f * halfKnee);
        }

        const float targetGain = j37math::fastDbToGain (reductionDb);
        float relAlpha = c.releaseAlpha;
        if (dualStageRel)
        {
            p += c.progAlpha * ((1.0f - targetGain) - p);
            if (! std::isfinite (p) || std::abs (p) < 1.0e-18f)
                p = 0.0f;
            relAlpha = c.releaseAlpha
                     + std::clamp (p, 0.0f, 1.0f) * (c.slowReleaseAlpha - c.releaseAlpha);
        }

        const float gCoeff = (targetGain < g) ? c.attackAlpha : relAlpha;
        g += (targetGain - g) * gCoeff;
        if (! std::isfinite (g))
            g = 1.0f;
        return g;
    }

    double sampleRate = 48000.0;
    std::vector<float> delayL;
    std::vector<float> delayR;
    std::size_t writeIdx = 0;

    std::array<float, 2> env { 0.0f, 0.0f };
    std::array<float, 2> gain { 1.0f, 1.0f };
    std::array<float, 2> progEnv { 0.0f, 0.0f };
    std::array<float, 2> fbPrevOut { 0.0f, 0.0f };
    std::array<float, 2> scHpfState { 0.0f, 0.0f };
    std::array<float, 2> scEmphState { 0.0f, 0.0f };
    std::array<float, 2> tubeDcState { 0.0f, 0.0f };
    float tubeDcAlpha = 0.0013f;
    float lastGainLin = 1.0f;
};
