// =============================================================================
//  AdaptiveSpectralDenoise: zero-allocation pre-planned radix-2 STFT denoiser
//  (Stage 5a).
//
//  * fftSize = 1024, hopSize = 256 (75% overlap), periodic sqrt-Hann window
//    satisfying exact COLA (sum w^2 == 2.0 -> olaScale = 0.5).
//  * Zero audio-thread heap allocations, locks, or pocketfft calls.
//  * Noise profile learn mode + adaptive quiet-floor tracking.
//  * Hard floor cap (0..24 dB), temporal + 3-bin frequency smoothing, DELTA
//    removed-signal audition with exact integer latency alignment (1024).
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace j37dsp
{
    class AdaptiveSpectralDenoise
    {
    public:
        static constexpr std::size_t fftSize = 1024;
        static constexpr std::size_t hopSize = 256;
        static constexpr std::size_t numBins = fftSize / 2 + 1;
        static constexpr std::size_t log2Fft = 10;

        struct Settings
        {
            float reductionDb = 12.0f;
            float sensitivity = 1.0f;
            float smoothing01 = 0.85f;
            bool learnNoiseProfile = false;
            bool adaptiveFloor = true;
            float mix01 = 1.0f;
            bool deltaListen = false;
        };

        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            constexpr double pi = 3.14159265358979323846;

            // Precompute bit-reversal table.
            for (std::size_t i = 0; i < fftSize; ++i)
            {
                std::size_t rev = 0;
                std::size_t x = i;
                for (std::size_t b = 0; b < log2Fft; ++b)
                {
                    rev = (rev << 1) | (x & 1u);
                    x >>= 1;
                }
                bitRev[i] = rev;
            }

            // Precompute FFT twiddle factors exp(-j * 2*pi*k / N).
            for (std::size_t k = 0; k < fftSize / 2; ++k)
            {
                const double angle = -2.0 * pi * static_cast<double> (k) / static_cast<double> (fftSize);
                twiddleCos[k] = static_cast<float> (std::cos (angle));
                twiddleSin[k] = static_cast<float> (std::sin (angle));
            }

            // Periodic sqrt-Hann window: exact COLA at hop = N/4 with olaScale = 0.5.
            for (std::size_t n = 0; n < fftSize; ++n)
            {
                const double w = 0.5 * (1.0 - std::cos (2.0 * pi * static_cast<double> (n)
                                                        / static_cast<double> (fftSize)));
                window[n] = static_cast<float> (std::sqrt (std::max (0.0, w)));
            }

            reset();
        }

        void reset() noexcept
        {
            flushAudioBuffers();
            noisePsd.fill (0.0f);
            learnFrames = 0;
            profileLearned = false;
            wasLearning = false;
        }

        /** Flushes STFT audio/gain rings on active->inactive transition while
            preserving the learned noise profile. */
        void flushAudioBuffers() noexcept
        {
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                inRing[ch].fill (0.0f);
                outRing[ch].fill (0.0f);
                dryRing[ch].fill (0.0f);
                specRe[ch].fill (0.0f);
                specIm[ch].fill (0.0f);
            }
            prevGain.fill (1.0f);
            rawGain.fill (1.0f);
            ringPos = 0;
            dryPos = 0;
            hopCounter = 0;
        }

        void clearNoiseProfile() noexcept
        {
            noisePsd.fill (0.0f);
            prevGain.fill (1.0f);
            learnFrames = 0;
            profileLearned = false;
        }

        bool hasLearnedProfile() const noexcept { return profileLearned; }

        int getLatencySamples() const noexcept { return static_cast<int> (fftSize); }

        void processBlock (float* left, float* right, int numSamples, const Settings& s) noexcept
        {
            if (left == nullptr || numSamples <= 0)
                return;

            const bool stereo = (right != nullptr);
            const float mix = std::clamp (s.mix01, 0.0f, 1.0f);

            for (int i = 0; i < numSamples; ++i)
            {
                const float inL = std::isfinite (left[i]) ? left[i] : 0.0f;
                const float inR = stereo ? (std::isfinite (right[i]) ? right[i] : 0.0f) : 0.0f;

                const float wetL = outRing[0][ringPos];
                outRing[0][ringPos] = 0.0f;
                inRing[0][ringPos] = inL;

                float wetR = 0.0f;
                if (stereo)
                {
                    wetR = outRing[1][ringPos];
                    outRing[1][ringPos] = 0.0f;
                    inRing[1][ringPos] = inR;
                }

                const float alignedDryL = dryRing[0][dryPos];
                dryRing[0][dryPos] = inL;
                float alignedDryR = 0.0f;
                if (stereo)
                {
                    alignedDryR = dryRing[1][dryPos];
                    dryRing[1][dryPos] = inR;
                }

                ringPos = (ringPos + 1u) % fftSize;
                dryPos = (dryPos + 1u) % fftSize;

                if (++hopCounter >= hopSize)
                {
                    hopCounter = 0;
                    processFrame (stereo, s);
                }

                if (s.deltaListen)
                {
                    left[i] = (alignedDryL - wetL) * mix;
                    if (stereo)
                        right[i] = (alignedDryR - wetR) * mix;
                }
                else
                {
                    left[i] = alignedDryL + (wetL - alignedDryL) * mix;
                    if (stereo)
                        right[i] = alignedDryR + (wetR - alignedDryR) * mix;
                }
            }
        }

    private:
        void processFrame (bool stereo, const Settings& s) noexcept
        {
            const std::size_t chCount = stereo ? 2u : 1u;

            // 1. Window + forward FFT each active channel.
            for (std::size_t ch = 0; ch < chCount; ++ch)
            {
                for (std::size_t n = 0; n < fftSize; ++n)
                {
                    specRe[ch][n] = inRing[ch][(ringPos + n) % fftSize] * window[n];
                    specIm[ch][n] = 0.0f;
                }
                runFft (specRe[ch], specIm[ch], false);
            }

            // 2. Stereo-linked PSD, noise profile update, and smooth spectral gains.
            const float redDb = std::clamp (s.reductionDb, 0.0f, 24.0f);
            const float minGain = j37math::fastDbToGain (-redDb);
            const float sens = std::clamp (s.sensitivity, 0.25f, 3.0f);
            const float smooth = std::clamp (s.smoothing01, 0.0f, 0.98f);
            const bool bypassGains = (redDb <= 1.0e-4f || s.learnNoiseProfile);
            if (s.learnNoiseProfile && ! wasLearning)
                learnFrames = 0;

            for (std::size_t k = 0; k < numBins; ++k)
            {
                float magSq = specRe[0][k] * specRe[0][k] + specIm[0][k] * specIm[0][k];
                if (stereo)
                    magSq = 0.5f * (magSq + specRe[1][k] * specRe[1][k] + specIm[1][k] * specIm[1][k]);

                if (s.learnNoiseProfile)
                {
                    const float alpha = (learnFrames < 4) ? 0.35f : 0.08f;
                    noisePsd[k] = (learnFrames == 0) ? magSq : (noisePsd[k] + alpha * (magSq - noisePsd[k]));
                }
                else if (s.adaptiveFloor && ! profileLearned)
                {
                    if (magSq < noisePsd[k] || noisePsd[k] <= 1.0e-18f)
                        noisePsd[k] = magSq;
                    else
                        noisePsd[k] += 0.002f * (magSq - noisePsd[k]);
                }

                if (bypassGains)
                {
                    rawGain[k] = 1.0f;
                }
                else
                {
                    const float floorVal = std::max (noisePsd[k] * sens, 1.0e-12f);
                    const float snrPost = magSq / floorVal;
                    // Smooth Wiener-style gain suppression curve.
                    const float target = std::clamp ((snrPost - 1.0f) / std::max (snrPost, 1.0e-6f),
                                                     minGain, 1.0f);
                    const float g = smooth * prevGain[k] + (1.0f - smooth) * target;
                    rawGain[k] = std::clamp (g, minGain, 1.0f);
                }
            }

            if (s.learnNoiseProfile)
            {
                ++learnFrames;
                profileLearned = true;
            }
            wasLearning = s.learnNoiseProfile;

            // 3-bin frequency smoothing reduces musical noise artifacts.
            for (std::size_t k = 0; k < numBins; ++k)
            {
                if (bypassGains)
                {
                    prevGain[k] = 1.0f;
                }
                else
                {
                    const float gL = (k > 0) ? rawGain[k - 1] : rawGain[k];
                    const float gC = rawGain[k];
                    const float gR = (k + 1 < numBins) ? rawGain[k + 1] : rawGain[k];
                    prevGain[k] = std::clamp (0.2f * gL + 0.6f * gC + 0.2f * gR, minGain, 1.0f);
                }
            }

            // 3. Apply Hermitian-symmetric gains, inverse FFT, and COLA overlap-add.
            static constexpr float olaScale = 0.5f;
            for (std::size_t ch = 0; ch < chCount; ++ch)
            {
                if (! bypassGains)
                {
                    specRe[ch][0] *= prevGain[0];
                    specIm[ch][0] *= prevGain[0];
                    specRe[ch][fftSize / 2] *= prevGain[fftSize / 2];
                    specIm[ch][fftSize / 2] *= prevGain[fftSize / 2];
                    for (std::size_t k = 1; k < fftSize / 2; ++k)
                    {
                        const float g = prevGain[k];
                        specRe[ch][k] *= g;
                        specIm[ch][k] *= g;
                        specRe[ch][fftSize - k] *= g;
                        specIm[ch][fftSize - k] *= g;
                    }
                }
                runFft (specRe[ch], specIm[ch], true);
                for (std::size_t n = 0; n < fftSize; ++n)
                {
                    const std::size_t dst = (ringPos + n) % fftSize;
                    outRing[ch][dst] += specRe[ch][n] * window[n] * olaScale;
                }
            }
        }

        void runFft (std::array<float, fftSize>& re, std::array<float, fftSize>& im, bool inverse) const noexcept
        {
            for (std::size_t i = 0; i < fftSize; ++i)
            {
                const std::size_t j = bitRev[i];
                if (i < j)
                {
                    std::swap (re[i], re[j]);
                    std::swap (im[i], im[j]);
                }
            }

            const float sign = inverse ? -1.0f : 1.0f;
            for (std::size_t len = 2; len <= fftSize; len <<= 1)
            {
                const std::size_t half = len >> 1;
                const std::size_t step = fftSize / len;
                for (std::size_t i = 0; i < fftSize; i += len)
                {
                    for (std::size_t k = 0; k < half; ++k)
                    {
                        const float wr = twiddleCos[k * step];
                        const float wi = twiddleSin[k * step] * sign;
                        const std::size_t idx1 = i + k;
                        const std::size_t idx2 = idx1 + half;
                        const float tr = wr * re[idx2] - wi * im[idx2];
                        const float ti = wr * im[idx2] + wi * re[idx2];
                        re[idx2] = re[idx1] - tr;
                        im[idx2] = im[idx1] - ti;
                        re[idx1] += tr;
                        im[idx1] += ti;
                    }
                }
            }

            if (inverse)
            {
                static constexpr float invN = 1.0f / static_cast<float> (fftSize);
                for (std::size_t i = 0; i < fftSize; ++i)
                {
                    re[i] *= invN;
                    im[i] *= invN;
                }
            }
        }

        double sampleRate = 48000.0;
        std::array<std::size_t, fftSize> bitRev {};
        std::array<float, fftSize / 2> twiddleCos {};
        std::array<float, fftSize / 2> twiddleSin {};
        std::array<float, fftSize> window {};

        std::array<std::array<float, fftSize>, 2> inRing {};
        std::array<std::array<float, fftSize>, 2> outRing {};
        std::array<std::array<float, fftSize>, 2> dryRing {};
        std::array<std::array<float, fftSize>, 2> specRe {};
        std::array<std::array<float, fftSize>, 2> specIm {};

        std::array<float, numBins> noisePsd {};
        std::array<float, numBins> prevGain {};
        std::array<float, numBins> rawGain {};

        std::size_t ringPos = 0;
        std::size_t dryPos = 0;
        std::size_t hopCounter = 0;
        int learnFrames = 0;
        bool profileLearned = false;
        bool wasLearning = false;
    };
} // namespace j37dsp
