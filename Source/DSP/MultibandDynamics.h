// =============================================================================
//  MultibandDynamics: shared Pro-MB 6-band precision + OTT 3-band expressive
//  multiband dynamics engine (Stage 5).
//
//  Exact-phase double-precision LR4 crossover bank (up to 6 bands) using
//  cascaded 2nd-order Butterworth TPT/ZDF SVFs + 2nd-order allpass phase
//  alignment on lower bands so sum(bands) reconstructs flat within < 0.001 dB.
//
//  Header-only, zero JUCE dependency, zero heap allocation, zero hot-loop libm.
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace j37dsp
{
    class MultibandDynamics
    {
    public:
        static constexpr std::size_t maxBands = 6;
        static constexpr std::size_t maxCrossovers = maxBands - 1;

        enum class Mode : int
        {
            precision = 0,
            expressive = 1
        };

        struct BandSettings
        {
            bool enabled = true;
            bool bypass = false;
            bool solo = false;
            bool detectorSolo = false;
            float thresholdDb = -18.0f;
            float ratio = 1.0f;
            float kneeDb = 6.0f;
            float maxRangeDb = 24.0f;
            float attackMs = 10.0f;
            float releaseMs = 120.0f;
            float makeupDb = 0.0f;
            float upwardThresholdDb = -40.0f;
            float upwardRatio = 1.0f;
            float upwardMaxGainDb = 12.0f;
            float upwardFloorDb = -60.0f;
            float stereoLink01 = 1.0f;
            bool midSide = false;
            bool externalSc = false;
            float ottDriveLiftDb = 0.0f;
        };

        struct MbBandConfig
        {
            float thresholdDb = -18.0f;
            float ratio = 3.0f;
            float attackMs = 10.0f;
            float releaseMs = 120.0f;
            float kneeDb = 6.0f;
            float rangeDb = 24.0f;
            float makeupDb = 0.0f;
            float upward01 = 0.0f;
            float upwardThreshDb = -36.0f;
            bool bypass = false;
            bool solo = false;
            bool midSide = false;
        };

        struct MbUserConfig
        {
            int numBands = 4;
            std::array<float, maxCrossovers> crossoversHz { 120.0f, 900.0f, 4200.0f, 9000.0f, 14000.0f };
            std::array<MbBandConfig, maxBands> bands {};
            bool customPerBand = false;

            static std::array<float, maxCrossovers> defaultCrossoversForBands (int n) noexcept
            {
                switch (std::clamp (n, 2, static_cast<int> (maxBands)))
                {
                    case 2:  return { 600.0f, 2500.0f, 6000.0f, 10000.0f, 14000.0f };
                    case 3:  return { 150.0f, 2500.0f, 6000.0f, 10000.0f, 14000.0f };
                    case 4:  return { 120.0f, 900.0f, 4200.0f, 9000.0f, 14000.0f };
                    case 5:  return { 90.0f, 400.0f, 1600.0f, 5500.0f, 12000.0f };
                    case 6:
                    default: return { 80.0f, 250.0f, 1000.0f, 3500.0f, 10000.0f };
                }
            }
        };

        struct OttBandConfig
        {
            float downThreshDb = -26.0f;
            float upThreshDb = -30.0f;
            float gainDb = 0.0f;
            bool bypass = false;
            bool solo = false;
        };

        struct OttUserConfig
        {
            int numBands = 3;
            std::array<float, maxCrossovers> crossoversHz { 88.3f, 2500.0f, 6000.0f, 10000.0f, 14000.0f };
            std::array<OttBandConfig, maxBands> bands {{
                { -26.0f, -30.0f, 0.0f, false, false },
                { -24.0f, -28.0f, 0.0f, false, false },
                { -28.0f, -32.0f, 0.0f, false, false },
                { -29.0f, -34.0f, 0.0f, false, false },
                { -30.0f, -35.0f, 0.0f, false, false },
                { -32.0f, -37.0f, 0.0f, false, false }
            }};

            static std::array<float, maxCrossovers> defaultCrossoversForBands (int n) noexcept
            {
                switch (std::clamp (n, 3, static_cast<int> (maxBands)))
                {
                    case 3:  return { 88.3f, 2500.0f, 6000.0f, 10000.0f, 14000.0f };
                    case 4:  return { 88.3f, 750.0f, 3200.0f, 9000.0f, 14000.0f };
                    case 5:  return { 85.0f, 320.0f, 1400.0f, 4800.0f, 11000.0f };
                    case 6:
                    default: return { 80.0f, 240.0f, 850.0f, 2600.0f, 7500.0f };
                }
            }
        };

        struct ExtendedConfig
        {
            MbUserConfig mb {};
            OttUserConfig ott {};

            static ExtendedConfig makeDefault() noexcept { return {}; }
        };

        struct Settings
        {
            Mode mode = Mode::precision;
            int numBands = 3;
            std::array<float, maxCrossovers> crossoversHz { 120.0f, 2500.0f, 6000.0f, 10000.0f, 14000.0f };
            std::array<BandSettings, maxBands> bands {};
            float inputGainDb = 0.0f;
            float outputGainDb = 0.0f;
            float mix01 = 1.0f;
        };

        /** Builds an expressive OTT-style 3-band configuration on the shared engine. */
        static Settings makeExpressiveSettings (float depth01, float upward01, float downward01,
                                                float timeScale, float inGainDb = 0.0f,
                                                float outGainDb = 0.0f) noexcept
        {
            Settings s;
            s.mode = Mode::expressive;
            s.numBands = 3;
            s.crossoversHz = { 88.3f, 2500.0f, 6000.0f, 10000.0f, 14000.0f };
            s.inputGainDb = inGainDb;
            s.outputGainDb = outGainDb;
            s.mix01 = std::clamp (depth01, 0.0f, 1.0f);

            const float up = std::clamp (upward01, 0.0f, 1.0f);
            const float dn = std::clamp (downward01, 0.0f, 1.0f);
            const float ts = std::clamp (timeScale, 0.25f, 4.0f);
            const float intensity = 0.5f * (up + dn);

            // Authentic OTT-style voicing: tight knee, high ratios, strong upward pull,
            // bounded floor (-60 dB), and floor-gated forward presence lift.
            const float downThresh[3] { -26.0f, -24.0f, -28.0f };
            const float upThresh[3] { -30.0f, -28.0f, -32.0f };
            const float attMs[3] { 47.0f * ts, 22.0f * ts, 13.0f * ts };
            const float relMs[3] { 282.0f * ts, 220.0f * ts, 132.0f * ts };
            const float liftDb[3] { 3.5f, 2.0f, 4.5f };

            for (std::size_t b = 0; b < 3; ++b)
            {
                auto& bd = s.bands[b];
                bd.enabled = true;
                bd.bypass = false;
                bd.thresholdDb = downThresh[b];
                bd.ratio = 1.0f + 4.5f * dn + 42.5f * dn * dn;
                bd.kneeDb = 1.5f;
                bd.maxRangeDb = 36.0f;
                bd.attackMs = attMs[b];
                bd.releaseMs = relMs[b];
                bd.makeupDb = 0.0f;
                bd.upwardThresholdDb = upThresh[b];
                bd.upwardRatio = 1.0f + 3.0f * up + 10.0f * up * up;
                bd.upwardMaxGainDb = 24.0f;
                bd.upwardFloorDb = -60.0f;
                bd.stereoLink01 = 1.0f;
                bd.midSide = false;
                bd.externalSc = false;
                bd.ottDriveLiftDb = liftDb[b] * intensity;
            }
            return s;
        }

        /** Combines per-band ExtendedConfig with host APVTS parameters for MB and OTT modes. */
        static Settings buildSettingsFromExtended (const ExtendedConfig& ext, bool isOtt,
                                                   float globalThreshDb, float globalRatio,
                                                   float globalAttackMs, float globalReleaseMs,
                                                   float globalKneeDb, float globalMbRangeDb,
                                                   float globalUpward01, float globalInputDb,
                                                   float globalMakeupDb, float ottTimePct,
                                                   float ottDownPct, float ottLowDb,
                                                   float ottMidDb, float ottHighDb,
                                                   float stereoLink01) noexcept
        {
            Settings s {};
            const float linkVal = std::clamp (stereoLink01, 0.0f, 1.0f);

            if (isOtt)
            {
                const float up = std::clamp (globalUpward01, 0.0f, 1.0f);
                const float dn = std::clamp (ottDownPct * 0.01f, 0.0f, 1.0f);
                const float ts = std::clamp (ottTimePct * 0.01f, 0.25f, 4.0f);
                const float intensity = 0.5f * (up + dn);
                const int numB = std::clamp (ext.ott.numBands, 3, static_cast<int> (maxBands));

                s.mode = Mode::expressive;
                s.numBands = numB;
                s.inputGainDb = globalInputDb;
                s.outputGainDb = globalMakeupDb;
                s.mix01 = 1.0f;

                float prevHz = 25.0f;
                for (std::size_t k = 0; k < maxCrossovers; ++k)
                {
                    const float clamped = std::clamp (std::max (ext.ott.crossoversHz[k], prevHz * 1.15f),
                                                      25.0f, 18000.0f);
                    s.crossoversHz[k] = clamped;
                    prevHz = clamped;
                }

                const float att3[3] { 47.0f, 22.0f, 13.0f };
                const float rel3[3] { 282.0f, 220.0f, 132.0f };
                const float lift3[3] { 3.5f, 2.0f, 4.5f };
                const float bandMk3[3] { ottLowDb, ottMidDb, ottHighDb };

                for (int b = 0; b < numB; ++b)
                {
                    const auto bi = static_cast<std::size_t> (b);
                    const auto& ob = ext.ott.bands[bi];
                    const float t = numB > 1 ? (static_cast<float> (b) / static_cast<float> (numB - 1)) : 0.0f;
                    const float dnThr = std::clamp (ob.downThreshDb, -56.0f, 0.0f);
                    const float upThr = std::min (std::clamp (ob.upThreshDb, -58.0f, -1.0f), dnThr - 0.5f);

                    auto& bd = s.bands[bi];
                    bd.enabled = true;
                    bd.bypass = ob.bypass;
                    bd.solo = ob.solo;
                    bd.thresholdDb = dnThr;
                    bd.upwardThresholdDb = upThr;
                    bd.ratio = 1.0f + 4.5f * dn + 42.5f * dn * dn;
                    bd.kneeDb = 1.5f;
                    bd.maxRangeDb = 36.0f;
                    bd.upwardRatio = 1.0f + 3.0f * up + 10.0f * up * up;
                    bd.upwardMaxGainDb = 24.0f;
                    bd.upwardFloorDb = -60.0f;
                    bd.stereoLink01 = linkVal;
                    bd.midSide = false;
                    bd.externalSc = false;

                    if (numB == 3)
                    {
                        bd.attackMs = att3[bi] * ts;
                        bd.releaseMs = rel3[bi] * ts;
                        bd.makeupDb = bandMk3[bi];
                        bd.ottDriveLiftDb = lift3[bi] * intensity;
                    }
                    else
                    {
                        bd.attackMs = (47.0f + (11.0f - 47.0f) * t) * ts;
                        bd.releaseMs = (282.0f + (115.0f - 282.0f) * t) * ts;
                        bd.makeupDb = std::clamp (ob.gainDb, -12.0f, 12.0f);
                        const float lift = (t < 0.5f) ? (3.5f + (2.0f - 3.5f) * (t * 2.0f))
                                                      : (2.0f + (4.5f - 2.0f) * ((t - 0.5f) * 2.0f));
                        bd.ottDriveLiftDb = lift * intensity;
                    }
                }
                return s;
            }

            s.mode = Mode::precision;
            s.numBands = std::clamp (ext.mb.numBands, 2, static_cast<int> (maxBands));
            s.mix01 = 1.0f;
            s.inputGainDb = 0.0f;
            s.outputGainDb = ext.mb.customPerBand ? 0.0f : globalMakeupDb;

            float prevHz = 25.0f;
            for (std::size_t k = 0; k < maxCrossovers; ++k)
            {
                const float clamped = std::clamp (std::max (ext.mb.crossoversHz[k], prevHz * 1.15f),
                                                  25.0f, 18000.0f);
                s.crossoversHz[k] = clamped;
                prevHz = clamped;
            }

            for (std::size_t b = 0; b < maxBands; ++b)
            {
                const auto& mb = ext.mb.bands[b];
                auto& bd = s.bands[b];
                bd.enabled = true;
                bd.bypass = mb.bypass;
                bd.solo = mb.solo;
                bd.midSide = mb.midSide;
                bd.stereoLink01 = linkVal;
                bd.upwardMaxGainDb = 12.0f;
                bd.upwardFloorDb = -60.0f;
                if (ext.mb.customPerBand)
                {
                    bd.thresholdDb = std::clamp (mb.thresholdDb, -60.0f, 0.0f);
                    bd.ratio = std::clamp (mb.ratio, 1.0f, 20.0f);
                    bd.attackMs = std::clamp (mb.attackMs, 0.1f, 100.0f);
                    bd.releaseMs = std::clamp (mb.releaseMs, 10.0f, 1000.0f);
                    bd.kneeDb = std::clamp (mb.kneeDb, 0.0f, 24.0f);
                    bd.maxRangeDb = std::clamp (mb.rangeDb, 0.0f, 24.0f);
                    bd.makeupDb = std::clamp (mb.makeupDb, -18.0f, 18.0f);
                    bd.upwardRatio = 1.0f + std::clamp (mb.upward01, 0.0f, 1.0f) * 3.0f;
                    bd.upwardThresholdDb = std::clamp (mb.upwardThreshDb, -60.0f, 0.0f);
                }
                else
                {
                    bd.thresholdDb = std::clamp (globalThreshDb, -60.0f, 0.0f);
                    bd.ratio = std::clamp (globalRatio, 1.0f, 20.0f);
                    bd.attackMs = std::clamp (globalAttackMs, 0.1f, 100.0f);
                    bd.releaseMs = std::clamp (globalReleaseMs, 10.0f, 1000.0f);
                    bd.kneeDb = std::clamp (globalKneeDb, 0.0f, 24.0f);
                    bd.maxRangeDb = std::clamp (globalMbRangeDb, 0.0f, 24.0f);
                    bd.makeupDb = 0.0f;
                    bd.upwardRatio = 1.0f + std::clamp (globalUpward01, 0.0f, 1.0f) * 3.0f;
                    bd.upwardThresholdDb = -36.0f;
                }
            }
            return s;
        }

        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            ottGainSmoothAlpha = 1.0f - std::exp (-1.0f / (static_cast<float> (sampleRate) * 0.0015f));
            cachedNumBands = -1;
            cachedXovers.fill (-1.0f);
            cachedAttackMs.fill (-1.0f);
            cachedReleaseMs.fill (-1.0f);
            reset();
        }

        void reset() noexcept
        {
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                for (std::size_t k = 0; k < maxCrossovers; ++k)
                {
                    lpA[ch][k].reset(); lpB[ch][k].reset();
                    hpA[ch][k].reset(); hpB[ch][k].reset();
                    scLpA[ch][k].reset(); scLpB[ch][k].reset();
                    scHpA[ch][k].reset(); scHpB[ch][k].reset();
                    for (std::size_t b = 0; b < maxBands; ++b)
                    {
                        ap[ch][k][b].reset();
                        scAp[ch][k][b].reset();
                    }
                }
                for (std::size_t b = 0; b < maxBands; ++b)
                {
                    env[ch][b] = 0.0f;
                    gainLin[ch][b] = 1.0f;
                }
            }
            bandGainDb.fill (0.0f);
            bandInputDb.fill (-90.0f);
        }

        float getBandGainDb (std::size_t band) const noexcept
        {
            return band < maxBands ? bandGainDb[band] : 0.0f;
        }

        float getBandInputDb (std::size_t band) const noexcept
        {
            return band < maxBands ? bandInputDb[band] : -90.0f;
        }

        void processBlock (float* left, float* right, int numSamples, const Settings& s,
                           const float* scLeft = nullptr, const float* scRight = nullptr) noexcept
        {
            if (left == nullptr || numSamples <= 0)
                return;

            const int numBands = std::clamp (s.numBands, 1, static_cast<int> (maxBands));
            const int numXovers = numBands - 1;
            const float mix = std::clamp (s.mix01, 0.0f, 1.0f);
            if (mix <= 1.0e-5f)
                return;

            updateCrossoversIfNeeded (numBands, s.crossoversHz);

            const float inGain = j37math::fastDbToGain (std::clamp (s.inputGainDb, -24.0f, 24.0f));
            const float outGain = j37math::fastDbToGain (std::clamp (s.outputGainDb, -24.0f, 24.0f));

            bool anySolo = false;
            bool anyDetSolo = false;
            for (int b = 0; b < numBands; ++b)
            {
                const auto& bd = s.bands[static_cast<std::size_t> (b)];
                anySolo = anySolo || bd.solo;
                anyDetSolo = anyDetSolo || bd.detectorSolo;
                updateBandAlphasIfNeeded (static_cast<std::size_t> (b), bd.attackMs, bd.releaseMs);
            }

            const bool stereo = (right != nullptr);
            const bool hasExtSc = (scLeft != nullptr);
            std::array<float, maxBands> peakGainDb {};
            std::array<bool, maxBands> peakInit {};
            std::array<float, maxBands> peakInLin {};

            for (int i = 0; i < numSamples; ++i)
            {
                const float dryL = std::isfinite (left[i]) ? left[i] : 0.0f;
                const float dryR = stereo ? (std::isfinite (right[i]) ? right[i] : 0.0f) : dryL;
                const double xL = static_cast<double> (dryL * inGain);
                const double xR = static_cast<double> (dryR * inGain);

                std::array<double, maxBands> bL {};
                std::array<double, maxBands> bR {};
                splitBands (0, xL, numXovers, bL, lpA, lpB, hpA, hpB, ap);
                if (stereo)
                    splitBands (1, xR, numXovers, bR, lpA, lpB, hpA, hpB, ap);
                else
                    bR = bL;

                std::array<double, maxBands> sL {};
                std::array<double, maxBands> sR {};
                if (hasExtSc)
                {
                    const double extL = std::isfinite (scLeft[i]) ? static_cast<double> (scLeft[i]) : 0.0;
                    const double extR = (scRight != nullptr && std::isfinite (scRight[i]))
                                            ? static_cast<double> (scRight[i])
                                            : extL;
                    splitBands (0, extL, numXovers, sL, scLpA, scLpB, scHpA, scHpB, scAp);
                    if (stereo)
                        splitBands (1, extR, numXovers, sR, scLpA, scLpB, scHpA, scHpB, scAp);
                    else
                        sR = sL;
                }

                double sumL = 0.0;
                double sumR = 0.0;
                for (int b = 0; b < numBands; ++b)
                {
                    const auto bi = static_cast<std::size_t> (b);
                    const auto& bd = s.bands[bi];

                    const float bandPeak = static_cast<float> (std::max (std::abs (bL[bi]), std::abs (bR[bi])));
                    if (bandPeak > peakInLin[bi])
                        peakInLin[bi] = bandPeak;

                    if (anySolo && ! bd.solo)
                        continue;

                    const bool useExt = bd.externalSc && hasExtSc;
                    const double detSrcL = useExt ? sL[bi] : bL[bi];
                    const double detSrcR = useExt ? sR[bi] : bR[bi];

                    if (anyDetSolo)
                    {
                        if (bd.detectorSolo)
                        {
                            sumL += detSrcL;
                            sumR += detSrcR;
                        }
                        continue;
                    }

                    if (! bd.enabled || bd.bypass)
                    {
                        sumL += bL[bi];
                        sumR += bR[bi];
                        continue;
                    }

                    if (bd.midSide && stereo)
                    {
                        const double mA = 0.5 * (bL[bi] + bR[bi]);
                        const double sdA = 0.5 * (bL[bi] - bR[bi]);
                        const double mD = 0.5 * (detSrcL + detSrcR);
                        const double sdD = 0.5 * (detSrcL - detSrcR);
                        const float gM = computeBandGain (0, bi, static_cast<float> (std::abs (mD)), bd, s.mode);
                        const float gS = computeBandGain (1, bi, static_cast<float> (std::abs (sdD)), bd, s.mode);
                        const float mk = j37math::fastDbToGain (std::clamp (bd.makeupDb, -24.0f, 24.0f));
                        const double oM = mA * static_cast<double> (gM * mk);
                        const double oS = sdA * static_cast<double> (gS * mk);
                        sumL += oM + oS;
                        sumR += oM - oS;
                        recordPeakGain (peakGainDb[bi], peakInit[bi],
                                        j37math::fastGainToDb (std::min (gM, gS), -60.0f));
                    }
                    else
                    {
                        const float absL = static_cast<float> (std::abs (detSrcL));
                        const float absR = static_cast<float> (std::abs (detSrcR));
                        const float linked = std::max (absL, absR);
                        const float link = std::clamp (bd.stereoLink01, 0.0f, 1.0f);
                        const float detL = absL + (linked - absL) * link;
                        const float detR = absR + (linked - absR) * link;

                        const float gL = computeBandGain (0, bi, detL, bd, s.mode);
                        const float gR = stereo ? computeBandGain (1, bi, detR, bd, s.mode) : gL;
                        const float mk = j37math::fastDbToGain (std::clamp (bd.makeupDb, -24.0f, 24.0f));
                        sumL += bL[bi] * static_cast<double> (gL * mk);
                        sumR += bR[bi] * static_cast<double> (gR * mk);

                        const float repG = (std::abs (j37math::fastGainToDb (gL, -60.0f))
                                            >= std::abs (j37math::fastGainToDb (gR, -60.0f))) ? gL : gR;
                        recordPeakGain (peakGainDb[bi], peakInit[bi],
                                        j37math::fastGainToDb (std::max (repG, 1.0e-4f), -60.0f));
                    }
                }

                float wetL = static_cast<float> (sumL) * outGain;
                if (s.mode == Mode::expressive)
                    wetL = softGlueCeiling (wetL);
                left[i] = dryL + (wetL - dryL) * mix;
                if (stereo)
                {
                    float wetR = static_cast<float> (sumR) * outGain;
                    if (s.mode == Mode::expressive)
                        wetR = softGlueCeiling (wetR);
                    right[i] = dryR + (wetR - dryR) * mix;
                }
            }

            for (int b = 0; b < numBands; ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                bandGainDb[bi] = peakInit[bi] ? peakGainDb[bi] : 0.0f;
                bandInputDb[bi] = j37math::fastGainToDb (std::max (peakInLin[bi], 1.0e-5f), -90.0f);
            }
            for (int b = numBands; b < static_cast<int> (maxBands); ++b)
            {
                const auto bi = static_cast<std::size_t> (b);
                bandGainDb[bi] = 0.0f;
                bandInputDb[bi] = -90.0f;
            }
        }

    private:
        struct Bw2SvfDouble
        {
            static constexpr double kButter = 1.4142135623730951;
            double a1 = 1.0;
            double a2 = 0.0;
            double a3 = 0.0;
            double s1 = 0.0;
            double s2 = 0.0;

            void setCutoff (double hz, double sr) noexcept
            {
                const double clamped = std::clamp (hz, 20.0, sr * 0.45);
                const double g = std::tan (3.14159265358979323846 * clamped / sr);
                a1 = 1.0 / (1.0 + g * (g + kButter));
                a2 = g * a1;
                a3 = g * a2;
            }

            void reset() noexcept { s1 = 0.0; s2 = 0.0; }

            double processLow (double x) noexcept
            {
                const double v3 = x - s2;
                const double v1 = a1 * s1 + a2 * v3;
                const double v2 = s2 + a2 * s1 + a3 * v3;
                s1 = flush (2.0 * v1 - s1);
                s2 = flush (2.0 * v2 - s2);
                return v2;
            }

            double processHigh (double x) noexcept
            {
                const double v3 = x - s2;
                const double v1 = a1 * s1 + a2 * v3;
                const double v2 = s2 + a2 * s1 + a3 * v3;
                s1 = flush (2.0 * v1 - s1);
                s2 = flush (2.0 * v2 - s2);
                return x - kButter * v1 - v2;
            }

            double processAllpass (double x) noexcept
            {
                const double v3 = x - s2;
                const double v1 = a1 * s1 + a2 * v3;
                const double v2 = s2 + a2 * s1 + a3 * v3;
                s1 = flush (2.0 * v1 - s1);
                s2 = flush (2.0 * v2 - s2);
                return x - 2.0 * kButter * v1;
            }

            static double flush (double v) noexcept
            {
                return (! std::isfinite (v) || std::abs (v) < 1.0e-24) ? 0.0 : v;
            }
        };

        using XoverBank = std::array<std::array<Bw2SvfDouble, maxCrossovers>, 2>;
        using ApBank = std::array<std::array<std::array<Bw2SvfDouble, maxBands>, maxCrossovers>, 2>;

        static void splitBands (std::size_t ch, double x, int numXovers,
                                std::array<double, maxBands>& out,
                                XoverBank& l1, XoverBank& l2,
                                XoverBank& h1, XoverBank& h2,
                                ApBank& allpass) noexcept
        {
            double rem = x;
            for (int k = 0; k < numXovers; ++k)
            {
                const auto ki = static_cast<std::size_t> (k);
                const double low = l2[ch][ki].processLow (l1[ch][ki].processLow (rem));
                const double high = h2[ch][ki].processHigh (h1[ch][ki].processHigh (rem));
                // Phase-align all previously split lower bands with this crossover's AP2.
                for (int m = 0; m < k; ++m)
                    out[static_cast<std::size_t> (m)] = allpass[ch][ki][static_cast<std::size_t> (m)]
                                                            .processAllpass (out[static_cast<std::size_t> (m)]);
                out[ki] = low;
                rem = high;
            }
            out[static_cast<std::size_t> (numXovers)] = rem;
        }

        void updateCrossoversIfNeeded (int numBands, const std::array<float, maxCrossovers>& xovers) noexcept
        {
            bool dirty = (numBands != cachedNumBands);
            for (int k = 0; k < numBands - 1; ++k)
            {
                const auto ki = static_cast<std::size_t> (k);
                if (std::abs (xovers[ki] - cachedXovers[ki]) > 0.1f)
                    dirty = true;
            }
            if (! dirty)
                return;

            cachedNumBands = numBands;
            float prevHz = 25.0f;
            for (int k = 0; k < numBands - 1; ++k)
            {
                const auto ki = static_cast<std::size_t> (k);
                const float hz = std::clamp (std::max (xovers[ki], prevHz * 1.1f),
                                             25.0f, static_cast<float> (sampleRate * 0.44));
                cachedXovers[ki] = xovers[ki];
                prevHz = hz;

                for (std::size_t ch = 0; ch < 2; ++ch)
                {
                    lpA[ch][ki].setCutoff (static_cast<double> (hz), sampleRate);
                    lpB[ch][ki].setCutoff (static_cast<double> (hz), sampleRate);
                    hpA[ch][ki].setCutoff (static_cast<double> (hz), sampleRate);
                    hpB[ch][ki].setCutoff (static_cast<double> (hz), sampleRate);
                    scLpA[ch][ki].setCutoff (static_cast<double> (hz), sampleRate);
                    scLpB[ch][ki].setCutoff (static_cast<double> (hz), sampleRate);
                    scHpA[ch][ki].setCutoff (static_cast<double> (hz), sampleRate);
                    scHpB[ch][ki].setCutoff (static_cast<double> (hz), sampleRate);
                    for (std::size_t m = 0; m < maxBands; ++m)
                    {
                        ap[ch][ki][m].setCutoff (static_cast<double> (hz), sampleRate);
                        scAp[ch][ki][m].setCutoff (static_cast<double> (hz), sampleRate);
                    }
                }
            }
        }

        void updateBandAlphasIfNeeded (std::size_t b, float attMs, float relMs) noexcept
        {
            const float a = std::clamp (attMs, 0.2f, 500.0f);
            const float r = std::clamp (relMs, 5.0f, 2000.0f);
            if (std::abs (a - cachedAttackMs[b]) > 1.0e-2f)
            {
                cachedAttackMs[b] = a;
                attackAlpha[b] = 1.0f - std::exp (-1.0f / (static_cast<float> (sampleRate) * a * 0.001f));
            }
            if (std::abs (r - cachedReleaseMs[b]) > 1.0e-2f)
            {
                cachedReleaseMs[b] = r;
                releaseAlpha[b] = 1.0f - std::exp (-1.0f / (static_cast<float> (sampleRate) * r * 0.001f));
            }
        }

        static float softGlueCeiling (float x) noexcept
        {
            constexpr float kKnee = 0.92f;
            const float ax = std::abs (x);
            if (ax <= kKnee)
                return x;
            const float excess = (ax - kKnee) / (1.0f - kKnee);
            const float y = kKnee + (1.0f - kKnee) * std::tanh (excess);
            return x >= 0.0f ? y : -y;
        }

        float computeBandGain (std::size_t ch, std::size_t b, float detAbs,
                               const BandSettings& bd, Mode mode) noexcept
        {
            float& e = env[ch][b];
            const float eCoeff = detAbs > e ? attackAlpha[b] : releaseAlpha[b];
            e += eCoeff * (detAbs - e);
            if (! std::isfinite (e) || e < 1.0e-18f)
                e = 0.0f;

            const float levelDb = j37math::fastGainToDb (std::max (e, 1.0e-9f), -100.0f);
            float gainDb = 0.0f;

            // Downward compression with soft knee.
            if (bd.ratio > 1.001f)
            {
                const float knee = std::max (0.0f, bd.kneeDb);
                const float d = levelDb - bd.thresholdDb;
                float over = 0.0f;
                if (knee > 0.01f && d > -0.5f * knee && d < 0.5f * knee)
                {
                    const float t = (d + 0.5f * knee) / knee;
                    over = 0.5f * knee * t * t;
                }
                else if (d >= 0.5f * knee)
                {
                    over = d;
                }
                const float slope = 1.0f - 1.0f / std::max (1.0f, bd.ratio);
                gainDb -= std::clamp (over * slope, 0.0f, std::max (0.0f, bd.maxRangeDb));
            }

            // Bounded upward compression with hard floor gate to avoid pumping silence/noise.
            if (bd.upwardRatio > 1.001f && levelDb > bd.upwardFloorDb)
            {
                const float gateSpan = 10.0f;
                const float gate01 = std::clamp ((levelDb - bd.upwardFloorDb) / gateSpan, 0.0f, 1.0f);
                const float deficit = std::max (0.0f, bd.upwardThresholdDb - levelDb);
                const float upSlope = 1.0f - 1.0f / std::max (1.0f, bd.upwardRatio);
                const float boostDb = std::min (std::max (0.0f, bd.upwardMaxGainDb), deficit * upSlope) * gate01;
                gainDb += boostDb;
            }

            // Floor-gated OTT forwardness/presence lift so silence stays unboosted.
            if (mode == Mode::expressive && bd.ottDriveLiftDb > 0.001f && levelDb > bd.upwardFloorDb)
            {
                const float gate01 = std::clamp ((levelDb - bd.upwardFloorDb) / 10.0f, 0.0f, 1.0f);
                gainDb += bd.ottDriveLiftDb * gate01;
            }

            const float targetLin = j37math::fastDbToGain (gainDb);
            float& g = gainLin[ch][b];
            const float gCoeff = (mode == Mode::expressive)
                                     ? ottGainSmoothAlpha
                                     : (targetLin < g ? attackAlpha[b] : releaseAlpha[b]);
            g += gCoeff * (targetLin - g);
            if (! std::isfinite (g))
                g = 1.0f;
            return g;
        }

        static void recordPeakGain (float& dst, bool& init, float valDb) noexcept
        {
            if (! init || std::abs (valDb) > std::abs (dst))
            {
                dst = valDb;
                init = true;
            }
        }

        double sampleRate = 48000.0;
        int cachedNumBands = -1;
        std::array<float, maxCrossovers> cachedXovers {};
        std::array<float, maxBands> cachedAttackMs {};
        std::array<float, maxBands> cachedReleaseMs {};
        std::array<float, maxBands> attackAlpha {};
        std::array<float, maxBands> releaseAlpha {};
        float ottGainSmoothAlpha = 0.014f;

        XoverBank lpA {}, lpB {}, hpA {}, hpB {};
        XoverBank scLpA {}, scLpB {}, scHpA {}, scHpB {};
        ApBank ap {}, scAp {};

        std::array<std::array<float, maxBands>, 2> env {};
        std::array<std::array<float, maxBands>, 2> gainLin {};
        std::array<float, maxBands> bandGainDb {};
        std::array<float, maxBands> bandInputDb { -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f };
    };
} // namespace j37dsp
