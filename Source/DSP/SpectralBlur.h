// =============================================================================
//  SpectralBlur: zero-allocation pre-planned radix-2 STFT Spectral Blur &
//  Infinite Freeze engine (Ableton Spectral Time / PaulXStretch style).
//
//  * fftSize = 2048, hopSize = 512 (75% overlap), periodic sqrt-Hann window
//    satisfying exact COLA (sum w^2 == 2.0 -> olaScale = 0.5).
//  * Zero audio-thread heap allocations, locks, or external FFT libraries.
//  * Real-time controls: Blur smear, Freeze infinite drone, spectral Tilt
//    (-4.5..+4.5 dB/oct around 1 kHz), 2nd-order Butterworth Low/High Cut,
//    and mono-safe stereo phase-bloom Width (< 120 Hz remains mono-coherent).
//  * Exact integer latency alignment (2048 samples) for dry/wet Mix blend.
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace j37dsp
{
    class SpectralBlur
    {
    public:
        static constexpr std::size_t fftSize = 2048;
        static constexpr std::size_t hopSize = 512;
        static constexpr std::size_t numBins = fftSize / 2 + 1;
        static constexpr std::size_t log2Fft = 11;
        static constexpr std::size_t numVisualBands = 24;

        struct Settings
        {
            float blur01 = 0.0f;
            float tilt = 0.0f;
            float lowCutHz = 80.0f;
            float highCutHz = 16000.0f;
            float width01 = 0.75f;
            bool freeze = false;
            float mix01 = 1.0f;
        };

        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            constexpr double pi = 3.14159265358979323846;
            constexpr double twoPi = 2.0 * pi;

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
                const double angle = -twoPi * static_cast<double> (k) / static_cast<double> (fftSize);
                twiddleCos[k] = static_cast<float> (std::cos (angle));
                twiddleSin[k] = static_cast<float> (std::sin (angle));
            }

            // Periodic sqrt-Hann window: exact COLA at hop = N/4 with olaScale = 0.5.
            for (std::size_t n = 0; n < fftSize; ++n)
            {
                const double w = 0.5 * (1.0 - std::cos (twoPi * static_cast<double> (n)
                                                        / static_cast<double> (fftSize)));
                window[n] = static_cast<float> (std::sqrt (std::max (0.0, w)));
            }

            const double binHz = sampleRate / static_cast<double> (fftSize);
            for (std::size_t k = 0; k < numBins; ++k)
            {
                const double f = static_cast<double> (k) * binHz;
                binFreqHz[k] = static_cast<float> (f);
                binLogTilt[k] = static_cast<float> (std::log2 (std::max (20.0, f) / 1000.0));
                const double rawAdv = twoPi * static_cast<double> (k)
                                      * static_cast<double> (hopSize) / static_cast<double> (fftSize);
                binPhaseAdvance[k] = wrapPi (static_cast<float> (std::fmod (rawAdv, twoPi)));
            }

            // Precompute 24 log-spaced visual frequency bands across 40 Hz .. 16 kHz.
            constexpr double fMin = 40.0;
            const double fMax = std::min (16000.0, sampleRate * 0.45);
            for (std::size_t b = 0; b < numVisualBands; ++b)
            {
                const double t0 = static_cast<double> (b) / static_cast<double> (numVisualBands);
                const double t1 = static_cast<double> (b + 1) / static_cast<double> (numVisualBands);
                const double loHz = fMin * std::pow (fMax / fMin, t0);
                const double hiHz = fMin * std::pow (fMax / fMin, t1);
                const std::size_t k0 = std::clamp<std::size_t> (
                    static_cast<std::size_t> (std::floor (loHz / binHz)), 1u, numBins - 1u);
                const std::size_t k1 = std::clamp<std::size_t> (
                    static_cast<std::size_t> (std::ceil (hiHz / binHz)), k0 + 1u, numBins);
                bandBinStart[b] = k0;
                bandBinEnd[b] = k1;
            }

            reset();
        }

        void reset() noexcept
        {
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                inRing[ch].fill (0.0f);
                outRing[ch].fill (0.0f);
                dryRing[ch].fill (0.0f);
                specRe[ch].fill (0.0f);
                specIm[ch].fill (0.0f);
                blurMag[ch].fill (0.0f);
                synthPhase[ch].fill (0.0f);
            }
            visualBandsDb.fill (-90.0f);
            ringPos = 0;
            dryPos = 0;
            hopCounter = 0;
            wasFrozen = false;
            frozenPeak = 0.0f;
            rngState = 0x13579BDFu;
        }

        int getLatencySamples() const noexcept { return static_cast<int> (fftSize); }

        std::array<float, numVisualBands> getVisualBandsDb() const noexcept
        {
            return visualBandsDb;
        }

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

                left[i] = alignedDryL + (wetL - alignedDryL) * mix;
                if (stereo)
                    right[i] = alignedDryR + (wetR - alignedDryR) * mix;
            }
        }

    private:
        static constexpr float kPi = 3.14159265358979323846f;
        static constexpr float kTwoPi = 6.28318530717958647692f;

        static float wrapPi (float angle) noexcept
        {
            while (angle > kPi)
                angle -= kTwoPi;
            while (angle < -kPi)
                angle += kTwoPi;
            return angle;
        }

        float randSigned() noexcept
        {
            std::uint32_t x = rngState;
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            rngState = x;
            // Map to [-1, +1]
            return static_cast<float> (x) * (2.0f / 4294967295.0f) - 1.0f;
        }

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

            const float blur = std::clamp (s.blur01, 0.0f, 1.0f);
            const float smearAlpha = std::min (0.992f, 1.0f - std::pow (1.0f - blur, 2.2f));
            const float tilt = std::clamp (s.tilt, -1.0f, 1.0f);
            const float lcHz = std::clamp (s.lowCutHz, 20.0f, 1000.0f);
            const float hcHz = std::clamp (s.highCutHz, 1000.0f, 20000.0f);
            const bool lcOn = (lcHz > 20.5f);
            const bool hcOn = (hcHz < 19950.0f);
            const float width = std::clamp (s.width01, 0.0f, 1.0f);
            const float phaseBlend = s.freeze ? 1.0f : std::clamp (blur * 3.0f, 0.0f, 1.0f);
            const float dryPhaseGain = std::cos (phaseBlend * (0.5f * kPi));
            const float wetPhaseGain = std::sin (phaseBlend * (0.5f * kPi));

            const bool latchCapture = s.freeze && (! wasFrozen || frozenPeak < 1.0e-5f);
            if (! s.freeze)
                frozenPeak = 0.0f;

            std::array<float, numBins> visMag {};
            for (std::size_t k = 0; k < numBins; ++k)
            {
                const float f = binFreqHz[k];
                const float tiltDb = std::clamp (tilt * 4.5f * binLogTilt[k], -18.0f, 18.0f);
                const float tiltGain = j37math::fastDbToGain (tiltDb);
                float hp = 1.0f;
                if (lcOn)
                {
                    const float r = f / lcHz;
                    const float r2 = r * r;
                    hp = r2 / std::sqrt (1.0f + r2 * r2);
                }
                float lp = 1.0f;
                if (hcOn)
                {
                    const float r = f / hcHz;
                    const float r2 = r * r;
                    lp = 1.0f / std::sqrt (1.0f + r2 * r2);
                }
                const float shapeGain = tiltGain * hp * lp;

                // Random phase jitter drives velvety cloud smear & stereo bloom.
                const float jitterL = randSigned() * kPi * phaseBlend;
                synthPhase[0][k] = wrapPi (synthPhase[0][k] + binPhaseAdvance[k] + jitterL);
                if (f < 120.0f)
                    synthPhase[1][k] = synthPhase[0][k];
                else
                    synthPhase[1][k] = wrapPi (synthPhase[0][k] + width * randSigned() * kPi);

                float peakMag = 0.0f;
                for (std::size_t ch = 0; ch < chCount; ++ch)
                {
                    const float rawRe = specRe[ch][k];
                    const float rawIm = specIm[ch][k];
                    const float mag = std::sqrt (rawRe * rawRe + rawIm * rawIm);

                    float& bm = blurMag[ch][k];
                    if (s.freeze)
                    {
                        if (latchCapture)
                        {
                            bm = std::max (bm, mag);
                            if (bm > frozenPeak)
                                frozenPeak = bm;
                        }
                    }
                    else
                    {
                        bm = smearAlpha * bm + (1.0f - smearAlpha) * mag;
                        if (! std::isfinite (bm) || bm < 1.0e-18f)
                            bm = 0.0f;
                    }

                    const float shapedMag = bm * shapeGain;
                    if (shapedMag > peakMag)
                        peakMag = shapedMag;

                    float outRe = 0.0f;
                    float outIm = 0.0f;
                    if (k == 0 || k == fftSize / 2)
                    {
                        outRe = (s.freeze || dryPhaseGain <= 1.0e-4f)
                                    ? shapedMag
                                    : (dryPhaseGain * rawRe * shapeGain + wetPhaseGain * shapedMag);
                        outIm = 0.0f;
                    }
                    else
                    {
                        const float p = synthPhase[ch][k];
                        const float synRe = shapedMag * std::cos (p);
                        const float synIm = shapedMag * std::sin (p);
                        outRe = dryPhaseGain * (rawRe * shapeGain) + wetPhaseGain * synRe;
                        outIm = dryPhaseGain * (rawIm * shapeGain) + wetPhaseGain * synIm;
                    }

                    specRe[ch][k] = std::isfinite (outRe) ? outRe : 0.0f;
                    specIm[ch][k] = std::isfinite (outIm) ? outIm : 0.0f;
                    if (k > 0 && k < fftSize / 2)
                    {
                        specRe[ch][fftSize - k] = specRe[ch][k];
                        specIm[ch][fftSize - k] = -specIm[ch][k];
                    }
                }
                visMag[k] = peakMag;
            }
            wasFrozen = s.freeze;

            // 2. Inverse FFT + COLA overlap-add.
            static constexpr float olaScale = 0.5f;
            for (std::size_t ch = 0; ch < chCount; ++ch)
            {
                runFft (specRe[ch], specIm[ch], true);
                for (std::size_t n = 0; n < fftSize; ++n)
                {
                    const std::size_t dst = (ringPos + n) % fftSize;
                    outRing[ch][dst] += specRe[ch][n] * window[n] * olaScale;
                }
            }

            // 3. Publish smoothed 24-band spectral cloud energy for UI visualizer.
            static constexpr float magNorm = 2.0f / static_cast<float> (fftSize);
            for (std::size_t b = 0; b < numVisualBands; ++b)
            {
                float sumSq = 0.0f;
                const std::size_t k0 = bandBinStart[b];
                const std::size_t k1 = bandBinEnd[b];
                const std::size_t count = std::max<std::size_t> (1u, k1 - k0);
                for (std::size_t k = k0; k < k1; ++k)
                {
                    const float m = visMag[k] * magNorm;
                    sumSq += m * m;
                }
                const float rms = std::sqrt (sumSq / static_cast<float> (count));
                const float db = std::clamp (j37math::fastGainToDb (rms, -90.0f), -90.0f, 0.0f);
                visualBandsDb[b] = 0.65f * visualBandsDb[b] + 0.35f * db;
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
        std::array<float, numBins> binFreqHz {};
        std::array<float, numBins> binLogTilt {};
        std::array<float, numBins> binPhaseAdvance {};
        std::array<std::size_t, numVisualBands> bandBinStart {};
        std::array<std::size_t, numVisualBands> bandBinEnd {};

        std::array<std::array<float, fftSize>, 2> inRing {};
        std::array<std::array<float, fftSize>, 2> outRing {};
        std::array<std::array<float, fftSize>, 2> dryRing {};
        std::array<std::array<float, fftSize>, 2> specRe {};
        std::array<std::array<float, fftSize>, 2> specIm {};
        std::array<std::array<float, numBins>, 2> blurMag {};
        std::array<std::array<float, numBins>, 2> synthPhase {};
        std::array<float, numVisualBands> visualBandsDb {};

        std::size_t ringPos = 0;
        std::size_t dryPos = 0;
        std::size_t hopCounter = 0;
        bool wasFrozen = false;
        float frozenPeak = 0.0f;
        std::uint32_t rngState = 0x13579BDFu;
    };
} // namespace j37dsp
