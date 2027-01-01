// =============================================================================
//  MasterAutoEq: zero-allocation pre-planned radix-2 STFT mastering auto-EQ.
//
//  Balances the programme spectrum either toward a user Reference (offline
//  analyzed audio file, live-learned capture, or live external sidechain) or
//  toward one of seven constant-Q noise-color target curves:
//    PINK, BROWN, WHITE, BLUE, ORANGE, GREEN, GRAY.
//
//  * fftSize = 2048, hopSize = 512 (75% overlap), periodic sqrt-Hann window
//    satisfying exact COLA (sum w^2 == 2.0 -> olaScale = 0.5).
//  * 32 log-spaced constant-Q bands across 30 Hz .. min(18 kHz, 0.45 * sr).
//  * Linear-phase, stereo-linked complex spectral gain multiplier.
//  * Zero audio-thread heap allocations, locks, or per-bin log2 calls.
//  * Pure C++20, zero JUCE dependency.
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace j37dsp
{
    class MasterAutoEq
    {
    public:
        static constexpr std::size_t fftSize = 2048;
        static constexpr std::size_t hopSize = 512;
        static constexpr std::size_t numBins = fftSize / 2 + 1;
        static constexpr std::size_t log2Fft = 11;
        static constexpr std::size_t numBands = 32;

        enum class TargetMode : int
        {
            reference = 0,
            pink = 1,
            brown = 2,
            white = 3,
            blue = 4,
            orange = 5,
            green = 6,
            gray = 7,
            count = 8
        };

        struct Settings
        {
            float amount01 = 0.0f;
            int targetMode = 1; // TargetMode::pink
            float smooth01 = 0.45f;
            float maxRangeDb = 6.0f;
            float speed01 = 0.35f;
            float tiltDb = 0.0f;
            bool learnRef = false;
            float mix01 = 1.0f;
        };

        struct VisualSnapshot
        {
            std::array<float, numBands> inputDb = makeFilledArray (-90.0f);
            std::array<float, numBands> targetDb {};
            std::array<float, numBands> eqDb {};
            bool hasCustomRef = false;
            bool learning = false;
        };

        MasterAutoEq() noexcept
        {
            for (auto& v : publishedRefDb)
                v.store (0.0f, std::memory_order_relaxed);
            for (auto& v : visInputDb)
                v.store (-90.0f, std::memory_order_relaxed);
            for (auto& v : visTargetDb)
                v.store (0.0f, std::memory_order_relaxed);
            for (auto& v : visEqDb)
                v.store (0.0f, std::memory_order_relaxed);
            initStaticTables (48000.0);
        }

        static constexpr const char* targetModeName (int mode) noexcept
        {
            switch (mode)
            {
                case 0: return "Reference";
                case 1: return "Pink";
                case 2: return "Brown";
                case 3: return "White";
                case 4: return "Blue";
                case 5: return "Orange";
                case 6: return "Green";
                case 7: return "Gray";
                default: return "Pink";
            }
        }

        /** Constant-Q (proportional-bandwidth) target dB curve relative to 1 kHz. */
        static float computeNoiseTargetDb (TargetMode mode, float freqHz) noexcept
        {
            const float f = std::max (20.0f, freqHz);
            const float o = std::log2 (f / 1000.0f);

            switch (mode)
            {
                case TargetMode::reference:
                case TargetMode::pink:
                    // S(f) ~ 1/f (-3.01 dB/oct PSD) -> flat equal energy per octave.
                    return 0.0f;

                case TargetMode::brown:
                    // S(f) ~ 1/f^2 (-6.02 dB/oct PSD) -> -3.01 dB/oct constant-Q.
                    return std::clamp (-3.0103f * o, -18.0f, 18.0f);

                case TargetMode::white:
                    // S(f) ~ const (0 dB/oct PSD) -> +3.01 dB/oct constant-Q.
                    return std::clamp (3.0103f * o, -18.0f, 18.0f);

                case TargetMode::blue:
                    // S(f) ~ f (+3.01 dB/oct PSD) -> +6.02 dB/oct constant-Q, softly bounded.
                    return 18.0f * std::tanh ((6.0206f * o) / 18.0f);

                case TargetMode::orange:
                {
                    // Warm amber mastering slope between Pink and Brown (-1.5 dB/oct constant-Q)
                    // with gentle low-mid body and presence tame around 3.8 kHz.
                    const float warmOct = std::log2 (f / 220.0f) / 0.85f;
                    const float harshOct = std::log2 (f / 3800.0f) / 0.65f;
                    const float warmBell = 1.5f * std::exp (-0.5f * warmOct * warmOct);
                    const float harshDip = -2.0f * std::exp (-0.5f * harshOct * harshOct);
                    return std::clamp (-1.5f * o + warmBell + harshDip, -16.0f, 16.0f);
                }

                case TargetMode::green:
                {
                    // Nature mid-centered noise around 500 Hz, smooth roll-off at extremes.
                    const float d = std::log2 (f / 500.0f);
                    return std::clamp (-2.6f * d * d, -18.0f, 0.0f);
                }

                case TargetMode::gray:
                {
                    // Psychoacoustic equal-loudness (inverted ISO 226 ~65-phon contour):
                    // lifts sub-bass & top air while dipping peak ear sensitivity at 3.4 kHz.
                    const float loOct = std::max (0.0f, std::log2 (260.0f / f));
                    const float subLift = 1.87f * loOct * loOct + 2.2f * loOct;
                    const float earOct = std::log2 (f / 3400.0f) / 0.72f;
                    const float earDip = -5.4f * std::exp (-0.5f * earOct * earOct);
                    const float airOct = std::max (0.0f, std::log2 (f / 7500.0f));
                    const float airLift = 4.2f * airOct * airOct;
                    return std::clamp (subLift + earDip + airLift, -14.0f, 16.0f);
                }

                case TargetMode::count:
                    break;
            }
            return 0.0f;
        }

        /** Offline analysis of a mono or stereo reference buffer into a mean-centered
            32-band constant-Q spectrum (dB). Safe to call from message/worker threads. */
        static bool analyzeReferenceBuffer (const float* left, const float* right,
                                            std::size_t numFrames, double srcSampleRate,
                                            std::array<float, numBands>& outCurveDb) noexcept
        {
            outCurveDb.fill (0.0f);
            if (left == nullptr || numFrames == 0 || ! (srcSampleRate > 1000.0))
                return false;

            // Local precomputed geometry (no heap allocation).
            std::array<std::size_t, fftSize> localBitRev {};
            std::array<float, fftSize / 2> localCos {};
            std::array<float, fftSize / 2> localSin {};
            std::array<float, fftSize> localWin {};
            std::array<std::size_t, numBands> kStart {};
            std::array<std::size_t, numBands> kEnd {};
            std::array<float, numBands> widthScale {};

            constexpr double pi = 3.14159265358979323846;
            constexpr double twoPi = 2.0 * pi;

            for (std::size_t i = 0; i < fftSize; ++i)
            {
                std::size_t rev = 0;
                std::size_t x = i;
                for (std::size_t b = 0; b < log2Fft; ++b)
                {
                    rev = (rev << 1) | (x & 1u);
                    x >>= 1;
                }
                localBitRev[i] = rev;
            }

            for (std::size_t k = 0; k < fftSize / 2; ++k)
            {
                const double angle = -twoPi * static_cast<double> (k) / static_cast<double> (fftSize);
                localCos[k] = static_cast<float> (std::cos (angle));
                localSin[k] = static_cast<float> (std::sin (angle));
            }

            for (std::size_t n = 0; n < fftSize; ++n)
                localWin[n] = static_cast<float> (
                    0.5 * (1.0 - std::cos (twoPi * static_cast<double> (n) / static_cast<double> (fftSize))));

            const double binHz = srcSampleRate / static_cast<double> (fftSize);
            constexpr double fMin = 30.0;
            const double fMax = std::min (18000.0, srcSampleRate * 0.45);
            const double logRatio = std::log (std::max (2.0, fMax / fMin));
            for (std::size_t b = 0; b < numBands; ++b)
            {
                const double t0 = static_cast<double> (b) / static_cast<double> (numBands);
                const double t1 = static_cast<double> (b + 1) / static_cast<double> (numBands);
                const double loHz = fMin * std::exp (logRatio * t0);
                const double hiHz = fMin * std::exp (logRatio * t1);
                const std::size_t k0 = std::clamp<std::size_t> (
                    static_cast<std::size_t> (std::floor (loHz / binHz)), 1u, numBins - 1u);
                const std::size_t k1 = std::clamp<std::size_t> (
                    static_cast<std::size_t> (std::ceil (hiHz / binHz)), k0 + 1u, numBins);
                kStart[b] = k0;
                kEnd[b] = k1;
                widthScale[b] = static_cast<float> (std::max (1.0, (hiHz - loHz) / binHz));
            }

            const std::size_t maxFrames = 256;
            const std::size_t hop = (numFrames > fftSize)
                                        ? std::max<std::size_t> (1u, (numFrames - fftSize) / maxFrames)
                                        : fftSize;
            const std::size_t frameCount = (numFrames <= fftSize)
                                               ? 1u
                                               : std::min<std::size_t> (maxFrames, (numFrames - fftSize) / hop + 1u);

            std::array<double, numBands> accumPow {};
            std::array<float, fftSize> re {};
            std::array<float, fftSize> im {};
            std::array<float, fftSize> reR {};
            std::array<float, fftSize> imR {};
            const bool stereo = (right != nullptr);

            double totalEnergy = 0.0;
            for (std::size_t fIdx = 0; fIdx < frameCount; ++fIdx)
            {
                const std::size_t start = (numFrames <= fftSize) ? 0u : (fIdx * hop);
                for (std::size_t n = 0; n < fftSize; ++n)
                {
                    const std::size_t idx = start + n;
                    float l = 0.0f;
                    float r = 0.0f;
                    if (idx < numFrames)
                    {
                        l = std::isfinite (left[idx]) ? left[idx] : 0.0f;
                        r = stereo ? (std::isfinite (right[idx]) ? right[idx] : 0.0f) : l;
                    }
                    re[n] = l * localWin[n];
                    im[n] = 0.0f;
                    if (stereo)
                    {
                        reR[n] = r * localWin[n];
                        imR[n] = 0.0f;
                    }
                }

                runFftStatic (re, im, localBitRev, localCos, localSin, false);
                if (stereo)
                    runFftStatic (reR, imR, localBitRev, localCos, localSin, false);

                for (std::size_t b = 0; b < numBands; ++b)
                {
                    double sumPow = 0.0;
                    const std::size_t k0 = kStart[b];
                    const std::size_t k1 = kEnd[b];
                    const std::size_t cnt = std::max<std::size_t> (1u, k1 - k0);
                    for (std::size_t k = k0; k < k1; ++k)
                    {
                        double p = static_cast<double> (re[k]) * static_cast<double> (re[k])
                                   + static_cast<double> (im[k]) * static_cast<double> (im[k]);
                        if (stereo)
                            p = 0.5 * (p + static_cast<double> (reR[k]) * static_cast<double> (reR[k])
                                       + static_cast<double> (imR[k]) * static_cast<double> (imR[k]));
                        sumPow += p;
                    }
                    const double bandPow = (sumPow / static_cast<double> (cnt)) * static_cast<double> (widthScale[b]);
                    accumPow[b] += bandPow;
                    totalEnergy += bandPow;
                }
            }

            if (! std::isfinite (totalEnergy) || totalEnergy < 1.0e-12)
                return false;

            std::array<float, numBands> rawDb {};
            float peakDb = -120.0f;
            const double invFrames = 1.0 / static_cast<double> (frameCount);
            for (std::size_t b = 0; b < numBands; ++b)
            {
                const double p = std::max (1.0e-18, accumPow[b] * invFrames);
                rawDb[b] = static_cast<float> (10.0 * std::log10 (p));
                if (rawDb[b] > peakDb)
                    peakDb = rawDb[b];
            }

            float meanSum = 0.0f;
            std::size_t activeCount = 0;
            const float floorDb = peakDb - 40.0f;
            for (std::size_t b = 0; b < numBands; ++b)
            {
                if (rawDb[b] >= floorDb)
                {
                    meanSum += rawDb[b];
                    ++activeCount;
                }
            }
            const float meanDb = activeCount > 0 ? (meanSum / static_cast<float> (activeCount)) : peakDb;
            for (std::size_t b = 0; b < numBands; ++b)
                outCurveDb[b] = std::clamp (rawDb[b] - meanDb, -24.0f, 24.0f);

            return true;
        }

        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 1000.0 ? sampleRateIn : 48000.0;
            initStaticTables (sampleRate);
            reset();
        }

        void reset() noexcept
        {
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                inRing[ch].fill (0.0f);
                outRing[ch].fill (0.0f);
                dryRing[ch].fill (0.0f);
                scRing[ch].fill (0.0f);
                specRe[ch].fill (0.0f);
                specIm[ch].fill (0.0f);
                scRe[ch].fill (0.0f);
                scIm[ch].fill (0.0f);
            }
            trackedInputPow.fill (0.0);
            trackedScPow.fill (0.0);
            learnAccumPow.fill (0.0);
            smoothedEqDb.fill (0.0f);
            for (auto& v : visInputDb)
                v.store (-90.0f, std::memory_order_relaxed);
            for (auto& v : visTargetDb)
                v.store (0.0f, std::memory_order_relaxed);
            for (auto& v : visEqDb)
                v.store (0.0f, std::memory_order_relaxed);
            learningAtomic.store (false, std::memory_order_relaxed);
            ringPos = 0;
            dryPos = 0;
            hopCounter = 0;
            learnFrameCount = 0;
            wasLearning = false;
            lastSyncedRefGen = refGenAtomic.load (std::memory_order_acquire) - 1u;
        }

        int getLatencySamples() const noexcept { return static_cast<int> (fftSize); }

        void setCustomReferenceCurve (const std::array<float, numBands>& curveDb) noexcept
        {
            for (std::size_t b = 0; b < numBands; ++b)
            {
                const float clamped = std::isfinite (curveDb[b]) ? std::clamp (curveDb[b], -24.0f, 24.0f) : 0.0f;
                publishedRefDb[b].store (clamped, std::memory_order_relaxed);
                visTargetDb[b].store (clamped, std::memory_order_relaxed);
            }
            hasCustomRefAtomic.store (true, std::memory_order_release);
            refGenAtomic.fetch_add (1u, std::memory_order_release);
        }

        void clearCustomReference() noexcept
        {
            for (std::size_t b = 0; b < numBands; ++b)
                publishedRefDb[b].store (0.0f, std::memory_order_relaxed);
            hasCustomRefAtomic.store (false, std::memory_order_release);
            refGenAtomic.fetch_add (1u, std::memory_order_release);
        }

        bool hasCustomReference() const noexcept
        {
            return hasCustomRefAtomic.load (std::memory_order_acquire);
        }

        std::array<float, numBands> getCustomReferenceCurve() const noexcept
        {
            std::array<float, numBands> out {};
            for (std::size_t b = 0; b < numBands; ++b)
                out[b] = publishedRefDb[b].load (std::memory_order_relaxed);
            return out;
        }

        std::array<float, numBands> getNoiseTargetCurve (int mode) const noexcept
        {
            const auto idx = static_cast<std::size_t> (std::clamp (mode, 0, static_cast<int> (TargetMode::count) - 1));
            return noiseTargets[idx];
        }

        VisualSnapshot getVisualSnapshot() const noexcept
        {
            VisualSnapshot snap;
            for (std::size_t b = 0; b < numBands; ++b)
            {
                snap.inputDb[b] = visInputDb[b].load (std::memory_order_relaxed);
                snap.targetDb[b] = visTargetDb[b].load (std::memory_order_relaxed);
                snap.eqDb[b] = visEqDb[b].load (std::memory_order_relaxed);
            }
            snap.hasCustomRef = hasCustomRefAtomic.load (std::memory_order_relaxed);
            snap.learning = learningAtomic.load (std::memory_order_relaxed);
            return snap;
        }

        void processBlock (float* left, float* right, int numSamples,
                           const float* scLeft, const float* scRight,
                           const Settings& s) noexcept
        {
            if (left == nullptr || numSamples <= 0)
                return;

            const bool stereo = (right != nullptr);
            const bool hasSc = (scLeft != nullptr);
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

                if (hasSc)
                {
                    const float sL = std::isfinite (scLeft[i]) ? scLeft[i] : 0.0f;
                    const float sR = (scRight != nullptr && std::isfinite (scRight[i])) ? scRight[i] : sL;
                    scRing[0][ringPos] = sL;
                    scRing[1][ringPos] = sR;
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
                    processFrame (stereo, hasSc, s);
                }

                if (s.learnRef)
                {
                    left[i] = alignedDryL;
                    if (stereo)
                        right[i] = alignedDryR;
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
        static constexpr std::array<float, numBands> makeFilledArray (float value) noexcept
        {
            std::array<float, numBands> out {};
            for (std::size_t i = 0; i < numBands; ++i)
                out[i] = value;
            return out;
        }

        void initStaticTables (double sr) noexcept
        {
            constexpr double pi = 3.14159265358979323846;
            constexpr double twoPi = 2.0 * pi;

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

            const double binHz = sr / static_cast<double> (fftSize);
            constexpr double fMin = 30.0;
            const double fMax = std::min (18000.0, sr * 0.45);
            const double logRatio = std::log (std::max (2.0, fMax / fMin));

            for (std::size_t b = 0; b < numBands; ++b)
            {
                const double t0 = static_cast<double> (b) / static_cast<double> (numBands);
                const double t1 = static_cast<double> (b + 1) / static_cast<double> (numBands);
                const double loHz = fMin * std::exp (logRatio * t0);
                const double hiHz = fMin * std::exp (logRatio * t1);
                const double fcHz = std::sqrt (loHz * hiHz);
                bandLoHz[b] = static_cast<float> (loHz);
                bandHiHz[b] = static_cast<float> (hiHz);
                bandCenterHz[b] = static_cast<float> (fcHz);
                bandLogTilt[b] = static_cast<float> (std::log2 (std::max (20.0, fcHz) / 1000.0) / 3.0);

                const std::size_t k0 = std::clamp<std::size_t> (
                    static_cast<std::size_t> (std::floor (loHz / binHz)), 1u, numBins - 1u);
                const std::size_t k1 = std::clamp<std::size_t> (
                    static_cast<std::size_t> (std::ceil (hiHz / binHz)), k0 + 1u, numBins);
                bandBinStart[b] = k0;
                bandBinEnd[b] = k1;
                bandWidthScale[b] = static_cast<float> (std::max (1.0, (hiHz - loHz) / binHz));
            }

            // Precompute log-frequency linear interpolation weights from 32 bands to every FFT bin.
            const double logFMin = std::log (std::max (1.0, static_cast<double> (bandCenterHz[0])));
            const double logFMax = std::log (std::max (2.0, static_cast<double> (bandCenterHz[numBands - 1])));
            const double logSpan = std::max (1.0e-6, logFMax - logFMin);
            for (std::size_t k = 0; k < numBins; ++k)
            {
                const double fk = std::max (1.0, static_cast<double> (k) * binHz);
                const double norm = std::clamp ((std::log (fk) - logFMin) / logSpan, 0.0, 1.0);
                const double pos = norm * static_cast<double> (numBands - 1);
                const auto idx = std::min<std::size_t> (numBands - 2u, static_cast<std::size_t> (pos));
                binBandIdx[k] = idx;
                binBandFrac[k] = static_cast<float> (pos - static_cast<double> (idx));
            }

            // Precompute and mean-center all 8 target mode curves (index 0 = pink fallback).
            for (std::size_t m = 0; m < static_cast<std::size_t> (TargetMode::count); ++m)
            {
                float sum = 0.0f;
                for (std::size_t b = 0; b < numBands; ++b)
                {
                    const float val = computeNoiseTargetDb (static_cast<TargetMode> (m), bandCenterHz[b]);
                    noiseTargets[m][b] = val;
                    sum += val;
                }
                const float mean = sum / static_cast<float> (numBands);
                for (std::size_t b = 0; b < numBands; ++b)
                    noiseTargets[m][b] -= mean;
            }
        }

        static void runFftStatic (std::array<float, fftSize>& re, std::array<float, fftSize>& im,
                                  const std::array<std::size_t, fftSize>& rev,
                                  const std::array<float, fftSize / 2>& twCos,
                                  const std::array<float, fftSize / 2>& twSin,
                                  bool inverse) noexcept
        {
            for (std::size_t i = 0; i < fftSize; ++i)
            {
                const std::size_t j = rev[i];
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
                        const float wr = twCos[k * step];
                        const float wi = twSin[k * step] * sign;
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

        void processFrame (bool stereo, bool hasSc, const Settings& s) noexcept
        {
            const std::size_t chCount = stereo ? 2u : 1u;

            // 1. Sync custom reference curve if message thread published an update.
            const std::uint32_t gen = refGenAtomic.load (std::memory_order_acquire);
            if (gen != lastSyncedRefGen)
            {
                lastSyncedRefGen = gen;
                for (std::size_t b = 0; b < numBands; ++b)
                    customRefDb[b] = publishedRefDb[b].load (std::memory_order_relaxed);
            }

            // 2. Window + forward FFT main input (and optional sidechain).
            for (std::size_t ch = 0; ch < chCount; ++ch)
            {
                for (std::size_t n = 0; n < fftSize; ++n)
                {
                    specRe[ch][n] = inRing[ch][(ringPos + n) % fftSize] * window[n];
                    specIm[ch][n] = 0.0f;
                }
                runFftStatic (specRe[ch], specIm[ch], bitRev, twiddleCos, twiddleSin, false);
            }

            if (hasSc)
            {
                for (std::size_t ch = 0; ch < chCount; ++ch)
                {
                    for (std::size_t n = 0; n < fftSize; ++n)
                    {
                        scRe[ch][n] = scRing[ch][(ringPos + n) % fftSize] * window[n];
                        scIm[ch][n] = 0.0f;
                    }
                    runFftStatic (scRe[ch], scIm[ch], bitRev, twiddleCos, twiddleSin, false);
                }
            }

            // 3. Measure 32-band constant-Q power and smooth over time.
            const float speed = std::clamp (s.speed01, 0.0f, 1.0f);
            const double hopSec = static_cast<double> (hopSize) / sampleRate;
            const double tauSec = 2.4 * std::pow (0.05, static_cast<double> (speed));
            const double alpha = 1.0 - std::exp (-hopSec / std::max (0.02, tauSec));
            // Normalize FFT power to physical energy (sqrt-Hann rms^2 sum ≈ N/2).
            static constexpr double fftPowNorm = 2.0 / static_cast<double> (fftSize * fftSize);

            std::array<double, numBands> inputBandPow {};
            std::array<double, numBands> scBandPow {};

            for (std::size_t b = 0; b < numBands; ++b)
            {
                const std::size_t k0 = bandBinStart[b];
                const std::size_t k1 = bandBinEnd[b];
                const double invCnt = 1.0 / static_cast<double> (std::max<std::size_t> (1u, k1 - k0));
                const double wScale = static_cast<double> (bandWidthScale[b]) * fftPowNorm;

                double sumIn = 0.0;
                double sumSc = 0.0;
                for (std::size_t k = k0; k < k1; ++k)
                {
                    double pIn = static_cast<double> (specRe[0][k]) * static_cast<double> (specRe[0][k])
                                 + static_cast<double> (specIm[0][k]) * static_cast<double> (specIm[0][k]);
                    if (stereo)
                        pIn = 0.5 * (pIn + static_cast<double> (specRe[1][k]) * static_cast<double> (specRe[1][k])
                                     + static_cast<double> (specIm[1][k]) * static_cast<double> (specIm[1][k]));
                    sumIn += pIn;

                    if (hasSc)
                    {
                        double pSc = static_cast<double> (scRe[0][k]) * static_cast<double> (scRe[0][k])
                                     + static_cast<double> (scIm[0][k]) * static_cast<double> (scIm[0][k]);
                        if (stereo)
                            pSc = 0.5 * (pSc + static_cast<double> (scRe[1][k]) * static_cast<double> (scRe[1][k])
                                         + static_cast<double> (scIm[1][k]) * static_cast<double> (scIm[1][k]));
                        sumSc += pSc;
                    }
                }

                inputBandPow[b] = sumIn * invCnt * wScale;
                trackedInputPow[b] += alpha * (inputBandPow[b] - trackedInputPow[b]);
                if (! std::isfinite (trackedInputPow[b]) || trackedInputPow[b] < 1.0e-18)
                    trackedInputPow[b] = 0.0;

                if (hasSc)
                {
                    scBandPow[b] = sumSc * invCnt * wScale;
                    trackedScPow[b] += alpha * (scBandPow[b] - trackedScPow[b]);
                    if (! std::isfinite (trackedScPow[b]) || trackedScPow[b] < 1.0e-18)
                        trackedScPow[b] = 0.0;
                }
            }

            // 4. Learn Reference mode: accumulate clean spectrum and pass signal dry.
            if (s.learnRef)
            {
                if (! wasLearning)
                {
                    learnAccumPow.fill (0.0);
                    learnFrameCount = 0;
                    wasLearning = true;
                }
                for (std::size_t b = 0; b < numBands; ++b)
                    learnAccumPow[b] += hasSc ? scBandPow[b] : inputBandPow[b];
                ++learnFrameCount;

                std::array<float, numBands> rawLearnDb {};
                float peakDb = -120.0f;
                const double invFrames = 1.0 / static_cast<double> (std::max<std::size_t> (1u, learnFrameCount));
                for (std::size_t b = 0; b < numBands; ++b)
                {
                    const double p = std::max (1.0e-18, learnAccumPow[b] * invFrames);
                    rawLearnDb[b] = static_cast<float> (10.0 * std::log10 (p));
                    if (rawLearnDb[b] > peakDb)
                        peakDb = rawLearnDb[b];
                }
                float meanSum = 0.0f;
                std::size_t activeCnt = 0;
                for (std::size_t b = 0; b < numBands; ++b)
                {
                    if (rawLearnDb[b] >= peakDb - 40.0f)
                    {
                        meanSum += rawLearnDb[b];
                        ++activeCnt;
                    }
                }
                const float meanDb = activeCnt > 0 ? (meanSum / static_cast<float> (activeCnt)) : peakDb;
                for (std::size_t b = 0; b < numBands; ++b)
                {
                    customRefDb[b] = std::clamp (rawLearnDb[b] - meanDb, -24.0f, 24.0f);
                    publishedRefDb[b].store (customRefDb[b], std::memory_order_relaxed);
                    visInputDb[b].store (std::clamp (rawLearnDb[b], -90.0f, 0.0f), std::memory_order_relaxed);
                    visTargetDb[b].store (customRefDb[b], std::memory_order_relaxed);
                    visEqDb[b].store (0.0f, std::memory_order_relaxed);
                }
                hasCustomRefAtomic.store (true, std::memory_order_release);
                learningAtomic.store (true, std::memory_order_relaxed);
                smoothedEqDb.fill (0.0f);
                // Keep outRing continuously primed with unity COLA output so releasing
                // LEARN never drops to silence (~42.7 ms click/dropout).
                static constexpr float olaScaleLearn = 0.5f;
                for (std::size_t ch = 0; ch < chCount; ++ch)
                {
                    runFftStatic (specRe[ch], specIm[ch], bitRev, twiddleCos, twiddleSin, true);
                    for (std::size_t n = 0; n < fftSize; ++n)
                    {
                        const std::size_t dst = (ringPos + n) % fftSize;
                        outRing[ch][dst] += specRe[ch][n] * window[n] * olaScaleLearn;
                    }
                }
                return;
            }
            wasLearning = false;
            learningAtomic.store (false, std::memory_order_relaxed);

            // 5. Select target curve (Reference: custom -> live SC -> pink fallback; else noise color).
            const int modeIdx = std::clamp (s.targetMode, 0, static_cast<int> (TargetMode::count) - 1);
            const bool customRefReady = hasCustomRefAtomic.load (std::memory_order_relaxed);
            std::array<float, numBands> activeTarget {};

            if (modeIdx == static_cast<int> (TargetMode::reference))
            {
                if (customRefReady)
                {
                    activeTarget = customRefDb;
                }
                else if (hasSc)
                {
                    float scPeak = -120.0f;
                    std::array<float, numBands> scDb {};
                    for (std::size_t b = 0; b < numBands; ++b)
                    {
                        scDb[b] = static_cast<float> (10.0 * std::log10 (std::max (1.0e-18, trackedScPow[b])));
                        if (scDb[b] > scPeak)
                            scPeak = scDb[b];
                    }
                    float meanSum = 0.0f;
                    std::size_t cnt = 0;
                    for (std::size_t b = 0; b < numBands; ++b)
                    {
                        if (scDb[b] >= scPeak - 40.0f)
                        {
                            meanSum += scDb[b];
                            ++cnt;
                        }
                    }
                    const float scMean = cnt > 0 ? (meanSum / static_cast<float> (cnt)) : scPeak;
                    for (std::size_t b = 0; b < numBands; ++b)
                        activeTarget[b] = std::clamp (scDb[b] - scMean, -24.0f, 24.0f);
                }
                else
                {
                    activeTarget = noiseTargets[static_cast<std::size_t> (TargetMode::pink)];
                }
            }
            else
            {
                activeTarget = noiseTargets[static_cast<std::size_t> (modeIdx)];
            }

            const float tiltDb = std::clamp (s.tiltDb, -6.0f, 6.0f);
            for (std::size_t b = 0; b < numBands; ++b)
                activeTarget[b] += tiltDb * bandLogTilt[b];

            // 6. Compute noise-floor-weighted EQ delta between target and input.
            std::array<float, numBands> inDb {};
            float peakInDb = -120.0f;
            for (std::size_t b = 0; b < numBands; ++b)
            {
                inDb[b] = static_cast<float> (10.0 * std::log10 (std::max (1.0e-18, trackedInputPow[b])));
                if (inDb[b] > peakInDb)
                    peakInDb = inDb[b];
            }

            const float gateFloor = std::max (-68.0f, peakInDb - 34.0f);
            std::array<float, numBands> weights {};
            float wSum = 0.0f;
            float inWeighted = 0.0f;
            float tgtWeighted = 0.0f;
            for (std::size_t b = 0; b < numBands; ++b)
            {
                const float w = std::clamp ((inDb[b] - gateFloor) / 10.0f, 0.0f, 1.0f);
                weights[b] = w;
                wSum += w;
                inWeighted += w * inDb[b];
                tgtWeighted += w * activeTarget[b];
            }

            std::array<float, numBands> rawDelta {};
            if (wSum > 1.0e-4f)
            {
                const float inMean = inWeighted / wSum;
                const float tgtMean = tgtWeighted / wSum;
                for (std::size_t b = 0; b < numBands; ++b)
                    rawDelta[b] = ((activeTarget[b] - tgtMean) - (inDb[b] - inMean)) * weights[b];
            }

            // 7. Continuous frequency smoothing across bands (0..6 passes of [0.25, 0.5, 0.25]).
            const float smoothPos = std::clamp (s.smooth01, 0.0f, 1.0f) * 6.0f;
            const int fullPasses = static_cast<int> (std::floor (smoothPos));
            const float fracPass = smoothPos - static_cast<float> (fullPasses);
            std::array<float, numBands> smoothedDelta = rawDelta;
            std::array<float, numBands> scratch {};
            for (int p = 0; p < fullPasses; ++p)
            {
                for (std::size_t b = 0; b < numBands; ++b)
                {
                    const float lo = smoothedDelta[b > 0 ? (b - 1u) : 0u];
                    const float mid = smoothedDelta[b];
                    const float hi = smoothedDelta[b + 1u < numBands ? (b + 1u) : (numBands - 1u)];
                    scratch[b] = 0.25f * lo + 0.5f * mid + 0.25f * hi;
                }
                smoothedDelta = scratch;
            }
            if (fracPass > 1.0e-4f)
            {
                for (std::size_t b = 0; b < numBands; ++b)
                {
                    const float lo = smoothedDelta[b > 0 ? (b - 1u) : 0u];
                    const float mid = smoothedDelta[b];
                    const float hi = smoothedDelta[b + 1u < numBands ? (b + 1u) : (numBands - 1u)];
                    const float next = 0.25f * lo + 0.5f * mid + 0.25f * hi;
                    scratch[b] = mid + fracPass * (next - mid);
                }
                smoothedDelta = scratch;
            }

            // 8. Clamp to +/- maxRangeDb, scale by amount, normalize mean gain to 0 dB, and smooth hops.
            const float maxRange = std::clamp (s.maxRangeDb, 1.0f, 12.0f);
            const float amount = std::clamp (s.amount01, 0.0f, 1.0f);
            float gainWSum = 0.0f;
            for (std::size_t b = 0; b < numBands; ++b)
            {
                smoothedDelta[b] = std::clamp (smoothedDelta[b], -maxRange, maxRange) * amount;
                gainWSum += weights[b] * smoothedDelta[b];
            }
            const float gainOffset = (wSum > 1.0e-4f) ? (gainWSum / wSum) : 0.0f;
            const float hopAlpha = 0.12f + 0.33f * speed;
            for (std::size_t b = 0; b < numBands; ++b)
            {
                const float targetEq = std::clamp (smoothedDelta[b] - gainOffset, -maxRange, maxRange);
                smoothedEqDb[b] += hopAlpha * (targetEq - smoothedEqDb[b]);
                if (! std::isfinite (smoothedEqDb[b]))
                    smoothedEqDb[b] = 0.0f;

                visInputDb[b].store (std::clamp (inDb[b], -90.0f, 0.0f), std::memory_order_relaxed);
                visTargetDb[b].store (activeTarget[b], std::memory_order_relaxed);
                visEqDb[b].store (smoothedEqDb[b], std::memory_order_relaxed);
            }

            // 9. Apply linear-phase, stereo-linked gain curve across FFT bins + Hermitian mirror.
            for (std::size_t k = 0; k < numBins; ++k)
            {
                const std::size_t bi = binBandIdx[k];
                const float frac = binBandFrac[k];
                const float db = smoothedEqDb[bi] + frac * (smoothedEqDb[bi + 1u] - smoothedEqDb[bi]);
                const float gain = j37math::fastDbToGain (std::clamp (db, -18.0f, 18.0f));

                for (std::size_t ch = 0; ch < chCount; ++ch)
                {
                    specRe[ch][k] *= gain;
                    specIm[ch][k] *= gain;
                    if (k > 0 && k < fftSize / 2)
                    {
                        specRe[ch][fftSize - k] = specRe[ch][k];
                        specIm[ch][fftSize - k] = -specIm[ch][k];
                    }
                }
            }

            // 10. Inverse FFT + periodic sqrt-Hann COLA overlap-add.
            static constexpr float olaScale = 0.5f;
            for (std::size_t ch = 0; ch < chCount; ++ch)
            {
                runFftStatic (specRe[ch], specIm[ch], bitRev, twiddleCos, twiddleSin, true);
                for (std::size_t n = 0; n < fftSize; ++n)
                {
                    const std::size_t dst = (ringPos + n) % fftSize;
                    outRing[ch][dst] += specRe[ch][n] * window[n] * olaScale;
                }
            }
        }

        double sampleRate = 48000.0;
        std::array<std::size_t, fftSize> bitRev {};
        std::array<float, fftSize / 2> twiddleCos {};
        std::array<float, fftSize / 2> twiddleSin {};
        std::array<float, fftSize> window {};

        std::array<float, numBands> bandLoHz {};
        std::array<float, numBands> bandHiHz {};
        std::array<float, numBands> bandCenterHz {};
        std::array<float, numBands> bandLogTilt {};
        std::array<std::size_t, numBands> bandBinStart {};
        std::array<std::size_t, numBands> bandBinEnd {};
        std::array<float, numBands> bandWidthScale {};
        std::array<std::size_t, numBins> binBandIdx {};
        std::array<float, numBins> binBandFrac {};
        std::array<std::array<float, numBands>, static_cast<std::size_t> (TargetMode::count)> noiseTargets {};

        std::array<std::array<float, fftSize>, 2> inRing {};
        std::array<std::array<float, fftSize>, 2> outRing {};
        std::array<std::array<float, fftSize>, 2> dryRing {};
        std::array<std::array<float, fftSize>, 2> scRing {};
        std::array<std::array<float, fftSize>, 2> specRe {};
        std::array<std::array<float, fftSize>, 2> specIm {};
        std::array<std::array<float, fftSize>, 2> scRe {};
        std::array<std::array<float, fftSize>, 2> scIm {};

        std::array<double, numBands> trackedInputPow {};
        std::array<double, numBands> trackedScPow {};
        std::array<double, numBands> learnAccumPow {};
        std::array<float, numBands> customRefDb {};
        std::array<float, numBands> smoothedEqDb {};

        std::array<std::atomic<float>, numBands> publishedRefDb {};
        std::array<std::atomic<float>, numBands> visInputDb {};
        std::array<std::atomic<float>, numBands> visTargetDb {};
        std::array<std::atomic<float>, numBands> visEqDb {};
        std::atomic<bool> hasCustomRefAtomic { false };
        std::atomic<bool> learningAtomic { false };
        std::atomic<std::uint32_t> refGenAtomic { 1u };
        std::uint32_t lastSyncedRefGen = 0u;

        std::size_t ringPos = 0;
        std::size_t dryPos = 0;
        std::size_t hopCounter = 0;
        std::size_t learnFrameCount = 0;
        bool wasLearning = false;
    };
} // namespace j37dsp
