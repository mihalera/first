// =============================================================================
//  ParametricEq: 5-to-12-band double-precision RBJ biquad parametric equaliser
//  for Mix Box EQ insert slots (P6b).
//
//  Design contracts:
//    * Standalone C++20 header (zero JUCE GUI dependency, directly testable).
//    * 12 pre-allocated stereo bands, 5 permanent default bands, zero allocation
//      in process().
//    * Coefficient smoothing across blocks prevents clicks during high-Q drags.
//    * magnitudeDb(hz) evaluates the exact same RBJ coefficients used for audio,
//      so the plotted curve can never drift from the sound.
//    * Neutral bands + 0 dB outGain is a bit-exact pass-through.
// =============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace mibox
{
    inline constexpr std::size_t maxEqBands = 12;
    inline constexpr std::size_t minEqBands = 5;

    enum class EqBandType : int
    {
        bell = 0,
        lowShelf = 1,
        highShelf = 2,
        highPass = 3,
        lowPass = 4,
        notch = 5
    };

    struct EqBandParams
    {
        float freqHz = 1000.0f;
        float gainDb = 0.0f;
        float q = 0.707f;
        EqBandType type = EqBandType::bell;
        bool enabled = true;
    };

    struct ParametricEqParams
    {
        std::array<EqBandParams, maxEqBands> bands {};
        int activeBands = static_cast<int> (minEqBands);
        float outGainDb = 0.0f;

        static ParametricEqParams makeDefault() noexcept
        {
            ParametricEqParams p {};
            p.activeBands = static_cast<int> (minEqBands);
            p.outGainDb = 0.0f;

            // Five permanent bands (neutral by default so flat = bit-exact bypass):
            p.bands[0] = { 30.0f,    0.0f, 0.707f, EqBandType::highPass,  false };
            p.bands[1] = { 80.0f,    0.0f, 0.707f, EqBandType::lowShelf,  true  };
            p.bands[2] = { 1200.0f,  0.0f, 1.400f, EqBandType::bell,      true  };
            p.bands[3] = { 8000.0f,  0.0f, 0.707f, EqBandType::highShelf, true  };
            p.bands[4] = { 18000.0f, 0.0f, 0.707f, EqBandType::lowPass,   false };

            for (std::size_t i = minEqBands; i < maxEqBands; ++i)
                p.bands[i] = { 1000.0f, 0.0f, 1.0f, EqBandType::bell, false };

            return p;
        }
    };

    struct EqBiquadCoeffs
    {
        double b0 = 1.0;
        double b1 = 0.0;
        double b2 = 0.0;
        double a1 = 0.0;
        double a2 = 0.0;

        static EqBiquadCoeffs identity() noexcept { return {}; }

        static EqBiquadCoeffs compute (EqBandType type, double sampleRate, double freqHz,
                                       double q, double gainDb) noexcept
        {
            if (sampleRate <= 0.0)
                return identity();

            constexpr double twoPi = 6.283185307179586476925286766559;
            const double maxFreq = std::min (20000.0, sampleRate * 0.45);
            const double clampedFreq = std::clamp (freqHz, 20.0, std::max (20.0, maxFreq));
            const double clampedQ = std::clamp (q, 0.1, 18.0);
            const double clampedGain = std::clamp (gainDb, -18.0, 18.0);

            const double w0 = twoPi * clampedFreq / sampleRate;
            const double cosW0 = std::cos (w0);
            const double sinW0 = std::sin (w0);
            const double alpha = sinW0 / (2.0 * clampedQ);
            const double A = std::pow (10.0, clampedGain / 40.0);

            double b0 = 1.0, b1 = 0.0, b2 = 0.0;
            double a0 = 1.0, a1 = 0.0, a2 = 0.0;

            switch (type)
            {
                case EqBandType::bell:
                    b0 = 1.0 + alpha * A;
                    b1 = -2.0 * cosW0;
                    b2 = 1.0 - alpha * A;
                    a0 = 1.0 + alpha / A;
                    a1 = -2.0 * cosW0;
                    a2 = 1.0 - alpha / A;
                    break;

                case EqBandType::lowShelf:
                {
                    const double sqrtA = std::sqrt (A);
                    const double twoSqrtAAlpha = 2.0 * sqrtA * alpha;
                    b0 = A * ((A + 1.0) - (A - 1.0) * cosW0 + twoSqrtAAlpha);
                    b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cosW0);
                    b2 = A * ((A + 1.0) - (A - 1.0) * cosW0 - twoSqrtAAlpha);
                    a0 = (A + 1.0) + (A - 1.0) * cosW0 + twoSqrtAAlpha;
                    a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cosW0);
                    a2 = (A + 1.0) + (A - 1.0) * cosW0 - twoSqrtAAlpha;
                    break;
                }

                case EqBandType::highShelf:
                {
                    const double sqrtA = std::sqrt (A);
                    const double twoSqrtAAlpha = 2.0 * sqrtA * alpha;
                    b0 = A * ((A + 1.0) + (A - 1.0) * cosW0 + twoSqrtAAlpha);
                    b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW0);
                    b2 = A * ((A + 1.0) + (A - 1.0) * cosW0 - twoSqrtAAlpha);
                    a0 = (A + 1.0) - (A - 1.0) * cosW0 + twoSqrtAAlpha;
                    a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cosW0);
                    a2 = (A + 1.0) - (A - 1.0) * cosW0 - twoSqrtAAlpha;
                    break;
                }

                case EqBandType::highPass:
                    b0 = (1.0 + cosW0) * 0.5;
                    b1 = -(1.0 + cosW0);
                    b2 = (1.0 + cosW0) * 0.5;
                    a0 = 1.0 + alpha;
                    a1 = -2.0 * cosW0;
                    a2 = 1.0 - alpha;
                    break;

                case EqBandType::lowPass:
                    b0 = (1.0 - cosW0) * 0.5;
                    b1 = 1.0 - cosW0;
                    b2 = (1.0 - cosW0) * 0.5;
                    a0 = 1.0 + alpha;
                    a1 = -2.0 * cosW0;
                    a2 = 1.0 - alpha;
                    break;

                case EqBandType::notch:
                    b0 = 1.0;
                    b1 = -2.0 * cosW0;
                    b2 = 1.0;
                    a0 = 1.0 + alpha;
                    a1 = -2.0 * cosW0;
                    a2 = 1.0 - alpha;
                    break;
            }

            if (std::abs (a0) < 1.0e-18 || ! std::isfinite (a0))
                return identity();

            const double invA0 = 1.0 / a0;
            return { b0 * invA0, b1 * invA0, b2 * invA0, a1 * invA0, a2 * invA0 };
        }

        double magnitudeSquared (double hz, double sampleRate) const noexcept
        {
            if (sampleRate <= 0.0)
                return 1.0;
            constexpr double twoPi = 6.283185307179586476925286766559;
            const double w = twoPi * hz / sampleRate;
            const double cos1 = std::cos (w);
            const double sin1 = std::sin (w);
            const double cos2 = std::cos (2.0 * w);
            const double sin2 = std::sin (2.0 * w);

            const double numRe = b0 + b1 * cos1 + b2 * cos2;
            const double numIm = -(b1 * sin1 + b2 * sin2);
            const double denRe = 1.0 + a1 * cos1 + a2 * cos2;
            const double denIm = -(a1 * sin1 + a2 * sin2);

            const double num2 = numRe * numRe + numIm * numIm;
            const double den2 = denRe * denRe + denIm * denIm;
            return den2 > 1.0e-24 ? (num2 / den2) : 1.0;
        }
    };

    class ParametricEq
    {
    public:
        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 0.0 ? sampleRateIn : 48000.0;
            reset();
            updateTargets (params, true);
        }

        void reset() noexcept
        {
            for (auto& chStates : states)
                for (auto& s : chStates)
                    s = {};
        }

        void setParams (const ParametricEqParams& next, bool snapImmediate = false) noexcept
        {
            params = next;
            params.activeBands = std::clamp (params.activeBands,
                                             static_cast<int> (minEqBands),
                                             static_cast<int> (maxEqBands));
            updateTargets (params, snapImmediate);
        }

        bool isFlat() const noexcept { return flatBypass; }

        void processBlock (float* const* channelData, int numChannels, int numSamples) noexcept
        {
            if (flatBypass || numChannels <= 0 || numSamples <= 0)
                return;

            const int chCount = std::min (numChannels, 2);
            const double invSamples = 1.0 / static_cast<double> (numSamples);

            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                if (! bandActive[bi])
                    continue;

                auto cur = currentCoeffs[bi];
                const auto& tgt = targetCoeffs[bi];
                const double db0 = (tgt.b0 - cur.b0) * invSamples;
                const double db1 = (tgt.b1 - cur.b1) * invSamples;
                const double db2 = (tgt.b2 - cur.b2) * invSamples;
                const double da1 = (tgt.a1 - cur.a1) * invSamples;
                const double da2 = (tgt.a2 - cur.a2) * invSamples;

                for (int i = 0; i < numSamples; ++i)
                {
                    cur.b0 += db0;
                    cur.b1 += db1;
                    cur.b2 += db2;
                    cur.a1 += da1;
                    cur.a2 += da2;

                    for (int ch = 0; ch < chCount; ++ch)
                    {
                        auto& st = states[static_cast<std::size_t> (ch)][bi];
                        const double x = static_cast<double> (channelData[ch][i]);
                        const double y = cur.b0 * x + st.z1;
                        st.z1 = cur.b1 * x - cur.a1 * y + st.z2;
                        st.z2 = cur.b2 * x - cur.a2 * y;
                        channelData[ch][i] = static_cast<float> (y);
                    }
                }

                currentCoeffs[bi] = tgt;
            }

            if (std::abs (currentOutGain - targetOutGain) > 1.0e-7
                || std::abs (targetOutGain - 1.0) > 1.0e-7)
            {
                const double dg = (targetOutGain - currentOutGain) * invSamples;
                double g = currentOutGain;
                for (int i = 0; i < numSamples; ++i)
                {
                    g += dg;
                    const float gf = static_cast<float> (g);
                    for (int ch = 0; ch < chCount; ++ch)
                        channelData[ch][i] *= gf;
                }
                currentOutGain = targetOutGain;
            }
        }

        double magnitudeDb (double hz) const noexcept
        {
            double mag2 = targetOutGain * targetOutGain;
            for (int b = 0; b < params.activeBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                if (bandActive[bi])
                    mag2 *= targetCoeffs[bi].magnitudeSquared (hz, sampleRate);
            }
            return 10.0 * std::log10 (std::max (mag2, 1.0e-12));
        }

        double getSampleRate() const noexcept { return sampleRate; }

    private:
        struct BiquadState
        {
            double z1 = 0.0;
            double z2 = 0.0;
        };

        static bool isBandNeutral (const EqBandParams& b) noexcept
        {
            if (! b.enabled)
                return true;
            if (b.type == EqBandType::bell
                || b.type == EqBandType::lowShelf
                || b.type == EqBandType::highShelf)
                return std::abs (b.gainDb) < 1.0e-4f;
            return false;
        }

        void updateTargets (const ParametricEqParams& next, bool snapImmediate) noexcept
        {
            bool anyBand = false;
            for (std::size_t i = 0; i < maxEqBands; ++i)
            {
                const bool inRange = static_cast<int> (i) < next.activeBands;
                const bool active = inRange && ! isBandNeutral (next.bands[i]);
                bandActive[i] = active;
                targetCoeffs[i] = active
                    ? EqBiquadCoeffs::compute (next.bands[i].type, sampleRate,
                                               next.bands[i].freqHz, next.bands[i].q,
                                               next.bands[i].gainDb)
                    : EqBiquadCoeffs::identity();
                if (snapImmediate)
                    currentCoeffs[i] = targetCoeffs[i];
                anyBand = anyBand || active;
            }

            const double clampedOutDb = std::clamp (static_cast<double> (next.outGainDb), -12.0, 12.0);
            targetOutGain = std::abs (clampedOutDb) < 1.0e-4
                                ? 1.0
                                : std::pow (10.0, clampedOutDb / 20.0);
            if (snapImmediate)
                currentOutGain = targetOutGain;

            flatBypass = ! anyBand && std::abs (clampedOutDb) < 1.0e-4
                         && std::abs (currentOutGain - 1.0) < 1.0e-7;
        }

        double sampleRate = 48000.0;
        ParametricEqParams params = ParametricEqParams::makeDefault();
        std::array<bool, maxEqBands> bandActive {};
        std::array<EqBiquadCoeffs, maxEqBands> currentCoeffs {};
        std::array<EqBiquadCoeffs, maxEqBands> targetCoeffs {};
        std::array<std::array<BiquadState, maxEqBands>, 2> states {};
        double currentOutGain = 1.0;
        double targetOutGain = 1.0;
        bool flatBypass = true;
    };
}
