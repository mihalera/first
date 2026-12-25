// =============================================================================
//  AntiResonantProcessor: Soothe2/3-style zero-allocation dynamic spectral
//  resonance suppressor.
//
//  * Pre-planned radix-2 STFT: fftSize = 1024, hopSize = 256 (75% overlap),
//    periodic sqrt-Hann COLA window (sum w^2 == 2.0 -> olaScale = 0.5).
//  * Zero audio-thread heap allocations, locks, or pocketfft calls.
//  * Bit-exact zero-latency bypass when depth <= 1e-4f (unless delta is active).
//  * Stereo-linked bin prominence detection against a log-scaled local spectral
//    baseline (excluding center peak bins), focus band weighting (lowHz..highHz),
//    sharpness exponent, Soft/Hard knee modes, 24 dB cap, hop-rate attack &
//    release smoothing, and DELTA audition (dry_aligned - wet).
//  * Publishes 24 log-spaced live reduction dB bands and peak reduction dB via
//    relaxed atomics for the live Soothe-style visualizer.
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>

namespace j37dsp
{
    class AntiResonantProcessor
    {
    public:
        static constexpr std::size_t fftSize = 1024;
        static constexpr std::size_t hopSize = 256;
        static constexpr std::size_t numBins = fftSize / 2 + 1;
        static constexpr std::size_t log2Fft = 10;
        static constexpr std::size_t numVisualBands = 24;

        struct Settings
        {
            float depth01 = 0.0f;       // 0..1 (scales up to 24 dB resonance cut)
            float sharpness01 = 0.55f;  // 0..1 (broad smoothing -> surgical narrow cuts)
            float selectivity01 = 0.50f;// 0..1 (cuts more peaks -> only sharpest peaks)
            float lowHz = 200.0f;       // 40..2000 Hz focus low bound
            float highHz = 12000.0f;    // 1000..20000 Hz focus high bound
            float attackMs = 12.0f;     // 1..80 ms
            float releaseMs = 120.0f;   // 20..400 ms
            bool hardMode = false;      // false = Soft, true = Hard
            bool deltaListen = false;   // true = audition removed resonances only
            float mix01 = 1.0f;         // 0..1 outer dry/wet mix
        };

        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 1000.0 ? sampleRateIn : 48000.0;
            constexpr double pi = 3.14159265358979323846;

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

            for (std::size_t k = 0; k < fftSize / 2; ++k)
            {
                const double angle = -2.0 * pi * static_cast<double> (k) / static_cast<double> (fftSize);
                twiddleCos[k] = static_cast<float> (std::cos (angle));
                twiddleSin[k] = static_cast<float> (std::sin (angle));
            }

            for (std::size_t n = 0; n < fftSize; ++n)
            {
                const double w = 0.5 * (1.0 - std::cos (2.0 * pi * static_cast<double> (n)
                                                        / static_cast<double> (fftSize)));
                window[n] = static_cast<float> (std::sqrt (std::max (0.0, w)));
            }

            // Precompute log-spaced bin edges for the 24-band UI reduction curve (40 Hz .. 18 kHz).
            const double binHz = sampleRate / static_cast<double> (fftSize);
            const double fMin = 40.0;
            const double fMax = std::min (18000.0, sampleRate * 0.45);
            const double logRatio = std::log (std::max (1.5, fMax / fMin));
            for (std::size_t b = 0; b < numVisualBands; ++b)
            {
                const double f0 = fMin * std::exp (logRatio * static_cast<double> (b) / static_cast<double> (numVisualBands));
                const double f1 = fMin * std::exp (logRatio * static_cast<double> (b + 1) / static_cast<double> (numVisualBands));
                const std::size_t k0 = std::clamp<std::size_t> (static_cast<std::size_t> (std::floor (f0 / binHz)), 1u, numBins - 1u);
                const std::size_t k1 = std::clamp<std::size_t> (static_cast<std::size_t> (std::ceil (f1 / binHz)), k0, numBins - 1u);
                visualBinStart[b] = k0;
                visualBinEnd[b] = k1;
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
            }
            magDb.fill (-120.0f);
            smoothedGainDb.fill (0.0f);
            targetGainDb.fill (0.0f);
            ringPos = 0;
            dryPos = 0;
            hopCounter = 0;
            for (auto& band : liveReductionBandsDb)
                band.store (0.0f, std::memory_order_relaxed);
            livePeakReductionDb.store (0.0f, std::memory_order_relaxed);
        }

        static constexpr int latencySamplesActive() noexcept { return static_cast<int> (fftSize); }

        int getLatencySamples (float depth01, bool deltaListen = false) const noexcept
        {
            return (depth01 > 1.0e-4f || deltaListen) ? static_cast<int> (fftSize) : 0;
        }

        std::array<float, numVisualBands> getLiveReductionBandsDb() const noexcept
        {
            std::array<float, numVisualBands> out {};
            for (std::size_t b = 0; b < numVisualBands; ++b)
                out[b] = liveReductionBandsDb[b].load (std::memory_order_relaxed);
            return out;
        }

        float getLivePeakReductionDb() const noexcept
        {
            return livePeakReductionDb.load (std::memory_order_relaxed);
        }

        void processBlock (float* left, float* right, int numSamples, const Settings& s) noexcept
        {
            if (left == nullptr || numSamples <= 0)
                return;

            const bool stereo = (right != nullptr);
            const float depth = std::clamp (s.depth01, 0.0f, 1.0f);
            const float mix = std::clamp (s.mix01, 0.0f, 1.0f);

            // Bit-exact zero-latency passthrough when depth is zero and DELTA is off.
            if (depth <= 1.0e-4f && ! s.deltaListen)
            {
                for (auto& band : liveReductionBandsDb)
                    band.store (0.0f, std::memory_order_relaxed);
                livePeakReductionDb.store (0.0f, std::memory_order_relaxed);
                return;
            }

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
        void fftRadix2 (std::array<float, fftSize>& re, std::array<float, fftSize>& im,
                        bool inverse) noexcept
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
                const std::size_t stride = fftSize / len;
                for (std::size_t i = 0; i < fftSize; i += len)
                {
                    for (std::size_t j = 0; j < half; ++j)
                    {
                        const std::size_t twIdx = j * stride;
                        const float wr = twiddleCos[twIdx];
                        const float wi = sign * twiddleSin[twIdx];

                        const std::size_t u = i + j;
                        const std::size_t v = u + half;
                        const float tr = re[v] * wr - im[v] * wi;
                        const float ti = re[v] * wi + im[v] * wr;

                        re[v] = re[u] - tr;
                        im[v] = im[u] - ti;
                        re[u] += tr;
                        im[u] += ti;
                    }
                }
            }

            if (inverse)
            {
                constexpr float invN = 1.0f / static_cast<float> (fftSize);
                for (std::size_t i = 0; i < fftSize; ++i)
                {
                    re[i] *= invN;
                    im[i] *= invN;
                }
            }
        }

        void processFrame (bool stereo, const Settings& s) noexcept
        {
            const std::size_t numCh = stereo ? 2u : 1u;

            for (std::size_t ch = 0; ch < numCh; ++ch)
            {
                for (std::size_t n = 0; n < fftSize; ++n)
                {
                    const std::size_t idx = (ringPos + n) % fftSize;
                    specRe[ch][n] = inRing[ch][idx] * window[n];
                    specIm[ch][n] = 0.0f;
                }
                fftRadix2 (specRe[ch], specIm[ch], false);
            }

            // 1. Stereo-linked bin magnitude in dB.
            for (std::size_t k = 0; k < numBins; ++k)
            {
                float power = specRe[0][k] * specRe[0][k] + specIm[0][k] * specIm[0][k];
                if (stereo)
                    power = 0.5f * (power + specRe[1][k] * specRe[1][k] + specIm[1][k] * specIm[1][k]);
                magDb[k] = j37math::fastPowerToDb (power, -120.0f);
            }

            // 2. Resonance prominence against local spectral baseline (excluding center ±excl bins).
            const float depth = std::clamp (s.depth01, 0.0f, 1.0f);
            const float sharpness = std::clamp (s.sharpness01, 0.0f, 1.0f);
            const float selectivity = std::clamp (s.selectivity01, 0.0f, 1.0f);
            const float lowHz = std::clamp (s.lowHz, 40.0f, 2000.0f);
            const float highHz = std::clamp (std::max (s.highHz, lowHz * 1.25f), 1000.0f, 20000.0f);
            const float binHz = static_cast<float> (sampleRate) / static_cast<float> (fftSize);

            // Selectivity threshold compensates the ~2.5 dB log-mean bias of broadband
            // exponential FFT bin powers so white/pink noise stays transparent while
            // narrow tonal resonances are cleanly notched (4.5 dB lenient .. 14.5 dB strict).
            const float threshDb = 4.5f + selectivity * 10.0f;
            const float exponent = 1.0f + sharpness * 1.8f;
            const float maxCutDb = 24.0f * depth;
            const float driveScale = (s.hardMode ? 1.55f : 0.95f) * depth;

            // Prefix sum for O(1) baseline window queries around each bin.
            prefixMagDb[0] = 0.0f;
            for (std::size_t k = 0; k < numBins; ++k)
                prefixMagDb[k + 1] = prefixMagDb[k] + magDb[k];

            targetGainDb[0] = 0.0f;
            targetGainDb[numBins - 1] = 0.0f;

            for (std::size_t k = 1; k < numBins - 1; ++k)
            {
                const float freq = static_cast<float> (k) * binHz;

                // Smooth focus-band weighting (12 dB/oct-like smooth roll-off outside lowHz..highHz).
                float bandWeight = 1.0f;
                if (freq < lowHz)
                {
                    const float r = freq / std::max (1.0f, lowHz);
                    bandWeight = r * r;
                }
                else if (freq > highHz)
                {
                    const float r = highHz / std::max (1.0f, freq);
                    bandWeight = r * r;
                }

                if (bandWeight < 0.01f || magDb[k] < -96.0f)
                {
                    targetGainDb[k] = 0.0f;
                    continue;
                }

                // Log-scaled neighborhood radius (wider in bins at higher frequencies).
                const std::size_t halfWin = std::clamp<std::size_t> (
                    4u + (k / 14u), 4u, 28u);
                const std::size_t excl = (sharpness > 0.6f) ? 1u : 2u;

                const std::size_t leftStart = (k > halfWin) ? (k - halfWin) : 1u;
                const std::size_t leftEnd = (k > excl) ? (k - excl) : 1u;
                const std::size_t rightStart = std::min (numBins - 1u, k + excl + 1u);
                const std::size_t rightEnd = std::min (numBins - 1u, k + halfWin + 1u);

                float sum = 0.0f;
                int count = 0;
                if (leftEnd > leftStart)
                {
                    sum += prefixMagDb[leftEnd] - prefixMagDb[leftStart];
                    count += static_cast<int> (leftEnd - leftStart);
                }
                if (rightEnd > rightStart)
                {
                    sum += prefixMagDb[rightEnd] - prefixMagDb[rightStart];
                    count += static_cast<int> (rightEnd - rightStart);
                }

                const float baselineDb = (count > 0) ? (sum / static_cast<float> (count)) : magDb[k];
                const float prominenceDb = magDb[k] - baselineDb;
                const float excessDb = prominenceDb - threshDb;

                if (excessDb <= 0.0f)
                {
                    targetGainDb[k] = 0.0f;
                    continue;
                }

                // Soft mode uses smooth power shaping; Hard mode clamps aggressively.
                float cutDb = 0.0f;
                if (s.hardMode)
                {
                    cutDb = excessDb * driveScale * (0.85f + 0.5f * sharpness);
                }
                else
                {
                    const float norm = std::min (excessDb / 12.0f, 3.0f);
                    const float shaped = (exponent <= 1.05f)
                                             ? norm
                                             : (norm * std::sqrt (norm) * (0.65f + 0.35f * sharpness));
                    cutDb = shaped * 12.0f * driveScale;
                }

                cutDb = std::clamp (cutDb * bandWeight, 0.0f, maxCutDb);
                targetGainDb[k] = -cutDb;
            }

            // 3. Light frequency smoothing (narrower at high sharpness so surgical notches stay tight).
            const float freqSmooth = (1.0f - sharpness) * 0.32f;
            if (freqSmooth > 0.01f)
            {
                const float cCenter = 1.0f - 2.0f * freqSmooth;
                float prev = targetGainDb[0];
                for (std::size_t k = 1; k < numBins - 1; ++k)
                {
                    const float cur = targetGainDb[k];
                    const float next = targetGainDb[k + 1];
                    targetGainDb[k] = prev * freqSmooth + cur * cCenter + next * freqSmooth;
                    prev = cur;
                }
            }

            // 4. Hop-rate attack / release ballistics + apply linear gain to spectrum.
            const float hopSec = static_cast<float> (hopSize) / static_cast<float> (sampleRate);
            const float attSec = std::max (0.001f, std::clamp (s.attackMs, 1.0f, 80.0f) * 0.001f);
            const float relSec = std::max (0.005f, std::clamp (s.releaseMs, 20.0f, 400.0f) * 0.001f);
            const float attAlpha = 1.0f - std::exp (-hopSec / attSec);
            const float relAlpha = 1.0f - std::exp (-hopSec / relSec);

            float peakCutDb = 0.0f;
            for (std::size_t k = 0; k < numBins; ++k)
            {
                const float tgt = targetGainDb[k];
                const float cur = smoothedGainDb[k];
                // More negative = stronger cut = attack.
                const float alpha = (tgt < cur) ? attAlpha : relAlpha;
                float gDb = cur + (tgt - cur) * alpha;
                if (! std::isfinite (gDb) || std::abs (gDb) < 1.0e-4f)
                    gDb = 0.0f;
                smoothedGainDb[k] = std::clamp (gDb, -24.0f, 0.0f);
                if (smoothedGainDb[k] < peakCutDb)
                    peakCutDb = smoothedGainDb[k];

                const float gLin = (smoothedGainDb[k] < -1.0e-3f)
                                       ? j37math::fastDbToGain (smoothedGainDb[k])
                                       : 1.0f;

                for (std::size_t ch = 0; ch < numCh; ++ch)
                {
                    specRe[ch][k] *= gLin;
                    specIm[ch][k] *= gLin;
                    if (k > 0 && k < numBins - 1)
                    {
                        const std::size_t mirror = fftSize - k;
                        specRe[ch][mirror] = specRe[ch][k];
                        specIm[ch][mirror] = -specIm[ch][k];
                    }
                }
            }

            // 5. Publish 24-band live reduction curve (negative dB values, peak-per-band).
            for (std::size_t b = 0; b < numVisualBands; ++b)
            {
                float bandMin = 0.0f;
                for (std::size_t k = visualBinStart[b]; k <= visualBinEnd[b]; ++k)
                    if (smoothedGainDb[k] < bandMin)
                        bandMin = smoothedGainDb[k];
                liveReductionBandsDb[b].store (bandMin, std::memory_order_relaxed);
            }
            livePeakReductionDb.store (peakCutDb, std::memory_order_relaxed);

            // 6. Inverse FFT + sqrt-Hann COLA overlap-add (olaScale = 0.5).
            constexpr float olaScale = 0.5f;
            for (std::size_t ch = 0; ch < numCh; ++ch)
            {
                fftRadix2 (specRe[ch], specIm[ch], true);
                for (std::size_t n = 0; n < fftSize; ++n)
                {
                    const std::size_t idx = (ringPos + n) % fftSize;
                    outRing[ch][idx] += specRe[ch][n] * window[n] * olaScale;
                }
            }
        }

        double sampleRate = 48000.0;
        std::array<std::size_t, fftSize> bitRev {};
        std::array<float, fftSize / 2> twiddleCos {};
        std::array<float, fftSize / 2> twiddleSin {};
        std::array<float, fftSize> window {};
        std::array<std::size_t, numVisualBands> visualBinStart {};
        std::array<std::size_t, numVisualBands> visualBinEnd {};

        std::array<std::array<float, fftSize>, 2> inRing {};
        std::array<std::array<float, fftSize>, 2> outRing {};
        std::array<std::array<float, fftSize>, 2> dryRing {};
        std::array<std::array<float, fftSize>, 2> specRe {};
        std::array<std::array<float, fftSize>, 2> specIm {};

        std::array<float, numBins> magDb {};
        std::array<float, numBins + 1> prefixMagDb {};
        std::array<float, numBins> targetGainDb {};
        std::array<float, numBins> smoothedGainDb {};

        std::array<std::atomic<float>, numVisualBands> liveReductionBandsDb {};
        std::atomic<float> livePeakReductionDb { 0.0f };

        std::size_t ringPos = 0;
        std::size_t dryPos = 0;
        std::size_t hopCounter = 0;
    };
} // namespace j37dsp
