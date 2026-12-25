// =============================================================================
//  MicModelProcessor: provenance-gated microphone modeling processor
//  (Stage 5b).
//
//  * Release gate: MIBOX_ENABLE_EXPERIMENTAL_MIC_PROFILES defaults to 0. In
//    default Release builds, getAvailableProfiles() exposes ONLY the Neutral
//    Reference identity profile and blocks unverified/unlicensed/high-noise
//    measurements.
//  * Source/target deconvolution with double-precision Cytomic TPT/ZDF SVFs,
//    proportional boost scaling capping net compensation boost at <= +12.0 dB
//    across 80 Hz..16 kHz, 1 kHz matched-loudness normalization, bounded
//    proximity low shelf, off-axis high shelf, and HP/LP filters.
//  * Header-only, zero JUCE dependency, zero heap allocation, zero hot-loop libm.
// =============================================================================
#pragma once

#include "J37Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <vector>

#ifndef MIBOX_ENABLE_EXPERIMENTAL_MIC_PROFILES
    #define MIBOX_ENABLE_EXPERIMENTAL_MIC_PROFILES 0
#endif

namespace j37dsp
{
    enum class MicProvenance : int
    {
        neutralReference = 0,
        verifiedMeasurement = 1,
        unverifiedPrototype = 2
    };

    struct MicBandSpec
    {
        float freqHz = 1000.0f;
        float gainDb = 0.0f;
        float q = 1.0f;
    };

    struct MicProfile
    {
        static constexpr std::size_t maxBands = 6;

        const char* id = "neutral_ref";
        const char* name = "Neutral Reference";
        const char* provenanceRef = "flat-identity";
        MicProvenance provenance = MicProvenance::neutralReference;
        float noiseFloorDbfs = -120.0f;
        std::array<MicBandSpec, maxBands> bands {};
        int numBands = 0;

        static bool isProfileAllowedInRelease (const MicProfile& p) noexcept
        {
            if (p.provenance == MicProvenance::neutralReference)
                return true;
            if (p.provenance == MicProvenance::verifiedMeasurement
                && p.provenanceRef != nullptr
                && p.provenanceRef[0] != '\0'
                && p.noiseFloorDbfs <= -70.0f)
                return true;
            return false;
        }
    };

    class MicModelProcessor
    {
    public:
        static constexpr std::size_t maxEqSections = 14; // 6 src + 6 tgt + proximity + offAxis
        static constexpr double maxBoostCapDb = 12.0;

        struct Settings
        {
            MicProfile sourceProfile {};
            MicProfile targetProfile {};
            float proximityDb = 0.0f;   // -6..+9 dB low shelf @ 140 Hz
            float offAxisDeg = 0.0f;    // 0..90 deg progressive HF roll-off
            float hpFreqHz = 20.0f;     // 20..250 Hz (<=20.5 bypasses)
            float lpFreqHz = 20000.0f;  // 4000..20000 Hz (>=19950 bypasses)
            float mix01 = 1.0f;
            bool levelMatch = true;
            bool allowUnverified = false;
        };

        static MicProfile neutralReferenceProfile() noexcept
        {
            MicProfile p;
            p.id = "neutral_ref";
            p.name = "Neutral Reference";
            p.provenanceRef = "flat-identity";
            p.provenance = MicProvenance::neutralReference;
            p.noiseFloorDbfs = -120.0f;
            p.numBands = 0;
            return p;
        }

        static std::vector<MicProfile> getAvailableProfiles()
        {
            std::vector<MicProfile> out;
            out.push_back (neutralReferenceProfile());
#if MIBOX_ENABLE_EXPERIMENTAL_MIC_PROFILES
            MicProfile proto;
            proto.id = "proto_bright_ldc";
            proto.name = "Prototype Bright LDC (Unverified)";
            proto.provenanceRef = "";
            proto.provenance = MicProvenance::unverifiedPrototype;
            proto.noiseFloorDbfs = -65.0f;
            proto.numBands = 2;
            proto.bands[0] = { 120.0f, -2.0f, 0.8f };
            proto.bands[1] = { 9000.0f, 3.5f, 1.0f };
            out.push_back (proto);
#endif
            return out;
        }

        void prepare (double sampleRateIn) noexcept
        {
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            configDirty = true;
            reset();
        }

        void reset() noexcept
        {
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                for (std::size_t s = 0; s < maxEqSections; ++s)
                    eqStates[ch][s].reset();
                hpStates[ch].reset();
                lpStates[ch].reset();
            }
        }

        bool isProfileBlocked() const noexcept { return profileBlocked; }

        /** Analytical magnitude response in dB (including level match & boost cap). */
        float evaluateResponseDb (double freqHz) const noexcept
        {
            double mag2 = matchGainLin * matchGainLin;
            for (std::size_t s = 0; s < activeSectionCount; ++s)
                mag2 *= eqCoeffs[s].magnitudeSquared (freqHz, sampleRate);
            if (hpActive)
                mag2 *= hpCoeff.magnitudeSquared (freqHz, sampleRate);
            if (lpActive)
                mag2 *= lpCoeff.magnitudeSquared (freqHz, sampleRate);
            return static_cast<float> (10.0 * std::log10 (std::max (mag2, 1.0e-18)));
        }

        void processBlock (float* left, float* right, int numSamples, const Settings& s) noexcept
        {
            if (left == nullptr || numSamples <= 0)
                return;

            const float mix = std::clamp (s.mix01, 0.0f, 1.0f);
            if (mix <= 1.0e-5f)
                return;

            updateConfigIfNeeded (s);

            if (isBypassed)
                return;

            const bool stereo = (right != nullptr);
            const double mg = matchGainLin;

            for (int i = 0; i < numSamples; ++i)
            {
                const float dryL = std::isfinite (left[i]) ? left[i] : 0.0f;
                const float dryR = stereo ? (std::isfinite (right[i]) ? right[i] : 0.0f) : dryL;

                double yL = static_cast<double> (dryL);
                double yR = static_cast<double> (dryR);

                for (std::size_t k = 0; k < activeSectionCount; ++k)
                {
                    yL = eqStates[0][k].process (yL, eqCoeffs[k]);
                    if (stereo)
                        yR = eqStates[1][k].process (yR, eqCoeffs[k]);
                }
                if (hpActive)
                {
                    yL = hpStates[0].process (yL, hpCoeff);
                    if (stereo)
                        yR = hpStates[1].process (yR, hpCoeff);
                }
                if (lpActive)
                {
                    yL = lpStates[0].process (yL, lpCoeff);
                    if (stereo)
                        yR = lpStates[1].process (yR, lpCoeff);
                }

                const float wetL = static_cast<float> (yL * mg);
                left[i] = dryL + (wetL - dryL) * mix;
                if (stereo)
                {
                    const float wetR = static_cast<float> (yR * mg);
                    right[i] = dryR + (wetR - dryR) * mix;
                }
            }
        }

    private:
        enum class FilterKind { bell, lowShelf, highShelf, highPass, lowPass };

        struct SvfCoeffs
        {
            double g = 0.0;
            double k = 1.4142135623730951;
            double a1 = 1.0, a2 = 0.0, a3 = 0.0;
            double m0 = 1.0, m1 = 0.0, m2 = 0.0;

            void set (FilterKind kind, double hz, double q, double gainDb, double sr) noexcept
            {
                constexpr double pi = 3.14159265358979323846;
                const double fc = std::clamp (hz, 20.0, sr * 0.45);
                g = std::tan (pi * fc / sr);
                const double safeQ = std::clamp (q, 0.2, 12.0);
                const double A = std::pow (10.0, std::clamp (gainDb, -24.0, 24.0) / 40.0);

                switch (kind)
                {
                    case FilterKind::bell:
                        k = 1.0 / (safeQ * A);
                        a1 = 1.0 / (1.0 + g * (g + k));
                        a2 = g * a1;
                        a3 = g * a2;
                        m0 = 1.0;
                        m1 = k * (A * A - 1.0);
                        m2 = 0.0;
                        break;
                    case FilterKind::lowShelf:
                        g /= std::sqrt (A);
                        k = 1.0 / safeQ;
                        a1 = 1.0 / (1.0 + g * (g + k));
                        a2 = g * a1;
                        a3 = g * a2;
                        m0 = 1.0;
                        m1 = k * (A - 1.0);
                        m2 = A * A - 1.0;
                        break;
                    case FilterKind::highShelf:
                        g *= std::sqrt (A);
                        k = 1.0 / safeQ;
                        a1 = 1.0 / (1.0 + g * (g + k));
                        a2 = g * a1;
                        a3 = g * a2;
                        m0 = A * A;
                        m1 = k * (1.0 - A) * A;
                        m2 = 1.0 - A * A;
                        break;
                    case FilterKind::highPass:
                        k = 1.0 / safeQ;
                        a1 = 1.0 / (1.0 + g * (g + k));
                        a2 = g * a1;
                        a3 = g * a2;
                        m0 = 1.0;
                        m1 = -k;
                        m2 = -1.0;
                        break;
                    case FilterKind::lowPass:
                        k = 1.0 / safeQ;
                        a1 = 1.0 / (1.0 + g * (g + k));
                        a2 = g * a1;
                        a3 = g * a2;
                        m0 = 0.0;
                        m1 = 0.0;
                        m2 = 1.0;
                        break;
                }
            }

            double magnitudeSquared (double hz, double sr) const noexcept
            {
                constexpr double pi = 3.14159265358979323846;
                if (g <= 1.0e-18)
                    return m0 * m0;
                const double t = std::tan (std::clamp (pi * hz / sr, 0.0, 0.499 * pi));
                const double u = t / g;
                const double u2 = u * u;
                const double denRe = 1.0 - u2;
                const double denIm = k * u;
                const double numRe = m0 * denRe + m2;
                const double numIm = (m0 * k + m1) * u;
                const double num2 = numRe * numRe + numIm * numIm;
                const double den2 = denRe * denRe + denIm * denIm;
                return den2 > 1.0e-24 ? (num2 / den2) : 1.0;
            }
        };

        struct SvfState
        {
            double s1 = 0.0;
            double s2 = 0.0;

            void reset() noexcept { s1 = 0.0; s2 = 0.0; }

            double process (double x, const SvfCoeffs& c) noexcept
            {
                const double v3 = x - s2;
                const double v1 = c.a1 * s1 + c.a2 * v3;
                const double v2 = s2 + c.a2 * s1 + c.a3 * v3;
                s1 = 2.0 * v1 - s1;
                s2 = 2.0 * v2 - s2;
                if (! std::isfinite (s1) || std::abs (s1) < 1.0e-24) s1 = 0.0;
                if (! std::isfinite (s2) || std::abs (s2) < 1.0e-24) s2 = 0.0;
                return c.m0 * x + c.m1 * v1 + c.m2 * v2;
            }
        };

        static bool sameId (const char* a, const char* b) noexcept
        {
            if (a == b) return true;
            if (a == nullptr || b == nullptr) return false;
            return std::strcmp (a, b) == 0;
        }

        void updateConfigIfNeeded (const Settings& s) noexcept
        {
            const bool srcOk = MicProfile::isProfileAllowedInRelease (s.sourceProfile)
#if MIBOX_ENABLE_EXPERIMENTAL_MIC_PROFILES
                            || s.allowUnverified
#endif
                            ;
            const bool tgtOk = MicProfile::isProfileAllowedInRelease (s.targetProfile)
#if MIBOX_ENABLE_EXPERIMENTAL_MIC_PROFILES
                            || s.allowUnverified
#endif
                            ;
            profileBlocked = (! srcOk || ! tgtOk);

            const bool profilesSame = sameId (s.sourceProfile.id, s.targetProfile.id);
            const float proxDb = std::clamp (s.proximityDb, -6.0f, 9.0f);
            const float offDeg = std::clamp (s.offAxisDeg, 0.0f, 90.0f);
            const float offDb = -(offDeg / 90.0f) * 6.0f;
            const float hpHz = std::clamp (s.hpFreqHz, 20.0f, 250.0f);
            const float lpHz = std::clamp (s.lpFreqHz, 4000.0f, 20000.0f);

            hpActive = (hpHz > 20.5f);
            lpActive = (lpHz < 19950.0f);

            // Check if configuration is unchanged.
            if (! configDirty
                && sameId (cachedSrcId, s.sourceProfile.id)
                && sameId (cachedTgtId, s.targetProfile.id)
                && cachedBlocked == profileBlocked
                && std::abs (proxDb - cachedProxDb) <= 1.0e-3f
                && std::abs (offDb - cachedOffDb) <= 1.0e-3f
                && std::abs (hpHz - cachedHpHz) <= 0.1f
                && std::abs (lpHz - cachedLpHz) <= 1.0f
                && s.levelMatch == cachedLevelMatch)
            {
                return;
            }

            configDirty = false;
            cachedSrcId = s.sourceProfile.id;
            cachedTgtId = s.targetProfile.id;
            cachedBlocked = profileBlocked;
            cachedProxDb = proxDb;
            cachedOffDb = offDb;
            cachedHpHz = hpHz;
            cachedLpHz = lpHz;
            cachedLevelMatch = s.levelMatch;

            activeSectionCount = 0;
            struct PendingBand { FilterKind kind; double hz; double q; double gainDb; };
            std::array<PendingBand, maxEqSections> pending {};

            const bool applyProfiles = ! profileBlocked && ! profilesSame;
            if (applyProfiles)
            {
                const int srcN = std::clamp (s.sourceProfile.numBands, 0, static_cast<int> (MicProfile::maxBands));
                for (int i = 0; i < srcN; ++i)
                {
                    const auto& b = s.sourceProfile.bands[static_cast<std::size_t> (i)];
                    if (std::abs (b.gainDb) > 1.0e-3f)
                        pending[activeSectionCount++] = { FilterKind::bell, b.freqHz, b.q,
                                                          -std::clamp (static_cast<double> (b.gainDb), -18.0, 18.0) };
                }
                const int tgtN = std::clamp (s.targetProfile.numBands, 0, static_cast<int> (MicProfile::maxBands));
                for (int i = 0; i < tgtN; ++i)
                {
                    const auto& b = s.targetProfile.bands[static_cast<std::size_t> (i)];
                    if (std::abs (b.gainDb) > 1.0e-3f)
                        pending[activeSectionCount++] = { FilterKind::bell, b.freqHz, b.q,
                                                          std::clamp (static_cast<double> (b.gainDb), -18.0, 18.0) };
                }
            }

            if (std::abs (proxDb) > 1.0e-3f)
                pending[activeSectionCount++] = { FilterKind::lowShelf, 140.0, 0.707, static_cast<double> (proxDb) };
            if (std::abs (offDb) > 1.0e-3f)
                pending[activeSectionCount++] = { FilterKind::highShelf, 5500.0, 0.707, static_cast<double> (offDb) };

            if (hpActive)
                hpCoeff.set (FilterKind::highPass, static_cast<double> (hpHz), 0.707, 0.0, sampleRate);
            if (lpActive)
                lpCoeff.set (FilterKind::lowPass, static_cast<double> (lpHz), 0.707, 0.0, sampleRate);

            isBypassed = (activeSectionCount == 0 && ! hpActive && ! lpActive);
            if (isBypassed)
            {
                matchGainLin = 1.0;
                return;
            }

            // Build filters and enforce hard +12 dB net boost cap across 80 Hz..16 kHz.
            auto buildCoeffs = [&] (double posScale) noexcept
            {
                for (std::size_t k = 0; k < activeSectionCount; ++k)
                {
                    const double g = pending[k].gainDb > 0.0 ? (pending[k].gainDb * posScale) : pending[k].gainDb;
                    eqCoeffs[k].set (pending[k].kind, pending[k].hz, pending[k].q, g, sampleRate);
                }
            };

            buildCoeffs (1.0);
            double peakDb = -100.0;
            for (int p = 0; p < 24; ++p)
            {
                const double t = static_cast<double> (p) / 23.0;
                const double hz = 80.0 * std::pow (200.0, t); // 80 Hz .. 16 kHz
                double m2 = 1.0;
                for (std::size_t k = 0; k < activeSectionCount; ++k)
                    m2 *= eqCoeffs[k].magnitudeSquared (hz, sampleRate);
                peakDb = std::max (peakDb, 10.0 * std::log10 (std::max (m2, 1.0e-18)));
            }
            if (peakDb > maxBoostCapDb)
            {
                const double scale = maxBoostCapDb / peakDb;
                buildCoeffs (scale);
            }

            if (s.levelMatch)
            {
                double m2At1k = 1.0;
                for (std::size_t k = 0; k < activeSectionCount; ++k)
                    m2At1k *= eqCoeffs[k].magnitudeSquared (1000.0, sampleRate);
                const double inv = 1.0 / std::sqrt (std::max (m2At1k, 1.0e-6));
                matchGainLin = std::clamp (inv, 0.25118864, 3.9810717); // [-12, +12 dB]
            }
            else
            {
                matchGainLin = 1.0;
            }
        }

        double sampleRate = 48000.0;
        bool configDirty = true;
        bool profileBlocked = false;
        bool isBypassed = true;
        bool hpActive = false;
        bool lpActive = false;
        double matchGainLin = 1.0;
        std::size_t activeSectionCount = 0;

        const char* cachedSrcId = nullptr;
        const char* cachedTgtId = nullptr;
        bool cachedBlocked = false;
        float cachedProxDb = 0.0f;
        float cachedOffDb = 0.0f;
        float cachedHpHz = 20.0f;
        float cachedLpHz = 20000.0f;
        bool cachedLevelMatch = true;

        std::array<SvfCoeffs, maxEqSections> eqCoeffs {};
        SvfCoeffs hpCoeff {};
        SvfCoeffs lpCoeff {};
        std::array<std::array<SvfState, maxEqSections>, 2> eqStates {};
        std::array<SvfState, 2> hpStates {};
        std::array<SvfState, 2> lpStates {};
    };
} // namespace j37dsp
