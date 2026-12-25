// =============================================================================
//  DspAssistant: strictly off-thread feature analyzer, bounded rule-based
//  suggestion engine (Vocal / Instrument / Mastering), loudness-matched preview
//  diff, parameter-lock enforcement, and single-step undo (Stage 6).
//
//  NEVER call AudioFeatureAnalyzer or generateSuggestion() on the audio thread.
//  Header-only, zero JUCE dependency.
// =============================================================================
#pragma once

#include "../Graph/WorkflowLibrary.h"
#include "J37Math.h"
#include "OptionalLibraries.h"

#if J37_HAS_POCKETFFT
    #include <pocketfft_hdronly.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstddef>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace mibox
{
    enum class AssistantProfile : int
    {
        vocal = 0,
        instrument = 1,
        mastering = 2
    };

    struct AudioFeatureReport
    {
        float integratedLufs = -70.0f;
        float shortTermMaxLufs = -70.0f;
        float lraLu = 0.0f;
        float samplePeakDbfs = -100.0f;
        float truePeakDbtp = -100.0f;
        float rmsDbfs = -100.0f;
        float crestFactorDb = 0.0f;
        float stereoCorrelation = 1.0f;
        float stereoWidthRatio = 0.0f;
        float spectralTiltDbPerOct = 0.0f;
        float subEnergyDb = -100.0f;
        float mudEnergyDb = -100.0f;
        float harshEnergyDb = -100.0f;
        float sibilanceDb = -100.0f;
        float peakResonanceHz = 0.0f;
        float peakResonanceProminenceDb = 0.0f;
        double analysisWallMs = 0.0;
    };

    struct ParameterDelta
    {
        std::string paramId;
        float beforeValue = 0.0f;
        float afterValue = 0.0f;
        float maxDeltaCap = 0.0f;
        std::string reason;
    };

    struct AssistantSuggestion
    {
        AssistantProfile profile = AssistantProfile::mastering;
        AudioFeatureReport report {};
        std::vector<ParameterDelta> deltas;
        float previewMakeupDb = 0.0f;

        std::string formatDiff() const
        {
            std::ostringstream oss;
            const char* pName = (profile == AssistantProfile::vocal) ? "Vocal"
                              : (profile == AssistantProfile::instrument) ? "Instrument"
                                                                          : "Mastering";
            oss << "MiBoX Assistant [" << pName << "] "
                << "(I=" << std::fixed << std::setprecision (1) << report.integratedLufs << " LUFS, "
                << "TP=" << report.truePeakDbtp << " dBTP, "
                << "Crest=" << report.crestFactorDb << " dB, "
                << "Corr=" << std::setprecision (2) << report.stereoCorrelation << ")\n";
            if (deltas.empty())
            {
                oss << "  No adjustments recommended.\n";
            }
            else
            {
                for (const auto& d : deltas)
                {
                    oss << "  " << d.paramId << ": "
                        << std::setprecision (2) << d.beforeValue << " -> " << d.afterValue
                        << " (cap +/-" << d.maxDeltaCap << ") -- " << d.reason << '\n';
                }
            }
            oss << "  Preview makeup: " << std::setprecision (1) << previewMakeupDb << " dB\n";
            return oss.str();
        }
    };

    /** Off-thread streaming feature analyzer (< 2 s wall time, < 2 MB RSS on
        3-minute 48 kHz stereo audio). Never invoke from processBlock(). */
    class AudioFeatureAnalyzer
    {
    public:
        static constexpr std::size_t fftSize = 2048;
        static constexpr std::size_t numBins = fftSize / 2 + 1;
        static constexpr std::size_t maxWelchFrames = 128;

        void prepare (double sampleRateIn)
        {
            startTime = std::chrono::steady_clock::now();
            sampleRate = sampleRateIn > 1.0 ? sampleRateIn : 48000.0;
            initKWeighting (sampleRate);
            initWindowAndFft();

            totalFrames = 0;
            samplePeak = 0.0f;
            truePeak = 0.0f;
            sumSqTotal = 0.0;
            sumLL = 0.0;
            sumRR = 0.0;
            sumLR = 0.0;
            sumMidSq = 0.0;
            sumSideSq = 0.0;
            block100MsCount = 0;
            block100MsTarget = std::max<std::size_t> (1u, static_cast<std::size_t> (sampleRate * 0.1));
            block100MsEnergy = 0.0;
            momentaryEnergies.clear();
            shortTermWindow.clear();
            shortTermEnergies.clear();
            blockEnergies100ms.clear();
            welchPsd.fill (0.0);
            welchCount = 0;
            fftAccum.fill (0.0f);
            fftFill = 0;
            fftStrideFrames = 0;
            fftFramesSinceLast = 0;
            prevL = 0.0f;
            prevR = 0.0f;
            kState[0] = {};
            kState[1] = {};
        }

        void pushBlock (const float* left, const float* right, int numSamples)
        {
            if (left == nullptr || numSamples <= 0)
                return;

            const bool stereo = (right != nullptr);
            // Adaptive stride keeps <= ~128 Welch FFT frames across 3 minutes.
            const std::size_t targetStride = std::max<std::size_t> (
                fftSize, static_cast<std::size_t> (sampleRate * 1.4));

            for (int i = 0; i < numSamples; ++i)
            {
                const float l = std::isfinite (left[i]) ? left[i] : 0.0f;
                const float r = stereo ? (std::isfinite (right[i]) ? right[i] : 0.0f) : l;

                // Sample peak + lightweight 4x midpoint/cubic ISP proxy
                const float absL = std::abs (l);
                const float absR = std::abs (r);
                samplePeak = std::max (samplePeak, std::max (absL, absR));
                const float midL = 0.5f * std::abs (l + prevL);
                const float midR = 0.5f * std::abs (r + prevR);
                const float interpMax = std::max (std::max (absL, absR), std::max (midL, midR));
                truePeak = std::max (truePeak, interpMax);
                prevL = l;
                prevR = r;

                const double dl = static_cast<double> (l);
                const double dr = static_cast<double> (r);
                sumLL += dl * dl;
                sumRR += dr * dr;
                sumLR += dl * dr;
                sumSqTotal += 0.5 * (dl * dl + dr * dr);

                const double m = 0.5 * (dl + dr);
                const double sd = 0.5 * (dl - dr);
                sumMidSq += m * m;
                sumSideSq += sd * sd;

                // Exact BS.1770-4 K-weighting energy for 100 ms blocks
                const double kl = processK (kState[0], dl);
                const double kr = stereo ? processK (kState[1], dr) : kl;
                block100MsEnergy += kl * kl + kr * kr;

                if (++block100MsCount >= block100MsTarget)
                {
                    const double meanE = block100MsEnergy / static_cast<double> (block100MsTarget);
                    blockEnergies100ms.push_back (meanE);
                    block100MsEnergy = 0.0;
                    block100MsCount = 0;

                    if (blockEnergies100ms.size() >= 4u)
                    {
                        const std::size_t idx = blockEnergies100ms.size();
                        const double e4 = 0.25 * (blockEnergies100ms[idx - 1]
                                                + blockEnergies100ms[idx - 2]
                                                + blockEnergies100ms[idx - 3]
                                                + blockEnergies100ms[idx - 4]);
                        momentaryEnergies.push_back (e4);
                    }
                    if (blockEnergies100ms.size() >= 30u)
                    {
                        double e30 = 0.0;
                        const std::size_t idx = blockEnergies100ms.size();
                        for (std::size_t k = 0; k < 30u; ++k)
                            e30 += blockEnergies100ms[idx - 1u - k];
                        shortTermEnergies.push_back (e30 / 30.0);
                    }
                }

                // Strided Welch FFT frame capture (bounded <= maxWelchFrames)
                if (welchCount < maxWelchFrames)
                {
                    if (fftFill > 0 || fftFramesSinceLast >= targetStride || totalFrames == 0)
                    {
                        fftAccum[fftFill++] = static_cast<float> (m);
                        if (fftFill >= fftSize)
                        {
                            accumulateWelchFrame();
                            fftFill = 0;
                            fftFramesSinceLast = 0;
                        }
                    }
                    else
                    {
                        ++fftFramesSinceLast;
                    }
                }

                ++totalFrames;
            }
            (void) fftStrideFrames;
            (void) shortTermWindow;
        }

        AudioFeatureReport finalize()
        {
            AudioFeatureReport r;
            if (totalFrames == 0)
                return r;

            const double invN = 1.0 / static_cast<double> (totalFrames);
            const double rms = std::sqrt (sumSqTotal * invN);
            r.rmsDbfs = j37math::fastGainToDb (static_cast<float> (rms), -100.0f);
            r.samplePeakDbfs = j37math::fastGainToDb (samplePeak, -100.0f);
            r.truePeakDbtp = j37math::fastGainToDb (truePeak, -100.0f);
            r.crestFactorDb = std::max (0.0f, r.samplePeakDbfs - r.rmsDbfs);

            if ((sumLL + sumRR) > 1.0e-18)
                r.stereoCorrelation = std::clamp (
                    static_cast<float> (sumLR / std::sqrt (sumLL * sumRR + 1.0e-24)), -1.0f, 1.0f);
            r.stereoWidthRatio = static_cast<float> (
                std::sqrt (sumSideSq / std::max (sumMidSq, 1.0e-18)));

            // ITU-R BS.1770-4 gated integrated loudness & LRA
            if (! momentaryEnergies.empty())
            {
                const double absGateLin = std::pow (10.0, (-70.0 + 0.691) / 10.0);
                double absSum = 0.0;
                std::size_t absCnt = 0;
                for (double e : momentaryEnergies)
                {
                    if (e > absGateLin)
                    {
                        absSum += e;
                        ++absCnt;
                    }
                }
                if (absCnt > 0)
                {
                    const double relGateLin = (absSum / static_cast<double> (absCnt)) * 0.1; // -10 LU
                    double relSum = 0.0;
                    std::size_t relCnt = 0;
                    for (double e : momentaryEnergies)
                    {
                        if (e > relGateLin)
                        {
                            relSum += e;
                            ++relCnt;
                        }
                    }
                    if (relCnt > 0)
                        r.integratedLufs = static_cast<float> (
                            -0.691 + 10.0 * std::log10 (std::max (1.0e-18, relSum / static_cast<double> (relCnt))));
                }
            }

            if (! shortTermEnergies.empty())
            {
                std::vector<double> stLufs;
                stLufs.reserve (shortTermEnergies.size());
                double maxSt = 0.0;
                for (double e : shortTermEnergies)
                {
                    maxSt = std::max (maxSt, e);
                    if (e > 1.0e-8)
                        stLufs.push_back (-0.691 + 10.0 * std::log10 (e));
                }
                r.shortTermMaxLufs = static_cast<float> (
                    -0.691 + 10.0 * std::log10 (std::max (1.0e-18, maxSt)));
                if (stLufs.size() >= 4u)
                {
                    std::sort (stLufs.begin(), stLufs.end());
                    const std::size_t iLo = static_cast<std::size_t> (static_cast<double> (stLufs.size() - 1u) * 0.10);
                    const std::size_t iHi = static_cast<std::size_t> (static_cast<double> (stLufs.size() - 1u) * 0.95);
                    r.lraLu = static_cast<float> (std::max (0.0, stLufs[iHi] - stLufs[iLo]));
                }
            }

            // Welch PSD spectral metrics
            if (welchCount > 0)
            {
                const double invW = 1.0 / static_cast<double> (welchCount);
                const double binHz = sampleRate / static_cast<double> (fftSize);
                auto bandEnergy = [&] (double fLo, double fHi) -> double
                {
                    const std::size_t k0 = std::max<std::size_t> (1u, static_cast<std::size_t> (fLo / binHz));
                    const std::size_t k1 = std::min<std::size_t> (numBins - 1u, static_cast<std::size_t> (fHi / binHz));
                    if (k1 < k0)
                        return 1.0e-18;
                    double s = 0.0;
                    for (std::size_t k = k0; k <= k1; ++k)
                        s += welchPsd[k] * invW;
                    return std::max (1.0e-18, s / static_cast<double> (k1 - k0 + 1u));
                };

                const double eAll = bandEnergy (40.0, std::min (18000.0, 0.45 * sampleRate));
                const double eSub = bandEnergy (20.0, 60.0);
                const double eMud = bandEnergy (200.0, 500.0);
                const double eMid = bandEnergy (500.0, 2000.0);
                const double eHarsh = bandEnergy (2500.0, 5000.0);
                const double eSib = bandEnergy (5000.0, 10000.0);

                r.subEnergyDb = static_cast<float> (10.0 * std::log10 (eSub / eAll));
                r.mudEnergyDb = static_cast<float> (10.0 * std::log10 (eMud / eMid));
                r.harshEnergyDb = static_cast<float> (10.0 * std::log10 (eHarsh / eMid));
                r.sibilanceDb = static_cast<float> (10.0 * std::log10 (eSib / eMid));

                // Linear regression spectral tilt across log2(freq) from 100 Hz..10 kHz
                const std::size_t kStart = std::max<std::size_t> (1u, static_cast<std::size_t> (100.0 / binHz));
                const std::size_t kEnd = std::min<std::size_t> (numBins - 1u, static_cast<std::size_t> (10000.0 / binHz));
                double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
                double cnt = 0.0;
                double maxDb = -180.0;
                double maxHz = 0.0;
                double sumDb = 0.0;
                for (std::size_t k = kStart; k <= kEnd; ++k)
                {
                    const double hz = static_cast<double> (k) * binHz;
                    const double x = std::log2 (hz);
                    const double y = 10.0 * std::log10 (std::max (1.0e-18, welchPsd[k] * invW));
                    sx += x; sy += y; sxx += x * x; sxy += x * y; cnt += 1.0;
                    sumDb += y;
                    if (y > maxDb) { maxDb = y; maxHz = hz; }
                }
                const double denom = cnt * sxx - sx * sx;
                if (cnt > 2.0 && std::abs (denom) > 1.0e-9)
                    r.spectralTiltDbPerOct = static_cast<float> ((cnt * sxy - sx * sy) / denom);
                if (cnt > 0.0)
                {
                    r.peakResonanceHz = static_cast<float> (maxHz);
                    r.peakResonanceProminenceDb = static_cast<float> (maxDb - (sumDb / cnt));
                }
            }

            const auto endTime = std::chrono::steady_clock::now();
            r.analysisWallMs = std::chrono::duration<double, std::milli> (endTime - startTime).count();
            return r;
        }

        static AudioFeatureReport analyzeBuffer (const float* left, const float* right,
                                                 int numSamples, double sampleRate)
        {
            AudioFeatureAnalyzer analyzer;
            analyzer.prepare (sampleRate);
            analyzer.pushBlock (left, right, numSamples);
            return analyzer.finalize();
        }

    private:
        struct BiquadCoeffs { double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0; };
        struct KState { double s1x1 = 0.0, s1x2 = 0.0, s1y1 = 0.0, s1y2 = 0.0, s2x1 = 0.0, s2x2 = 0.0, s2y1 = 0.0, s2y2 = 0.0; };

        void initKWeighting (double sr) noexcept
        {
            constexpr double pi = 3.14159265358979323846;
            // Stage 1: ITU-R BS.1770 high-shelf (+4 dB @ 1681.97 Hz, Q = 0.707175)
            {
                const double f0 = 1681.974450955533;
                const double db = 3.999843853973347;
                const double q = 0.7071752369554196;
                const double k = std::tan (pi * f0 / sr);
                const double vh = std::pow (10.0, db / 20.0);
                const double vb = std::pow (vh, 0.4996667741545416);
                const double a0 = 1.0 + k / q + k * k;
                shelf.b0 = (vh + vb * k / q + k * k) / a0;
                shelf.b1 = 2.0 * (k * k - vh) / a0;
                shelf.b2 = (vh - vb * k / q + k * k) / a0;
                shelf.a1 = 2.0 * (k * k - 1.0) / a0;
                shelf.a2 = (1.0 - k / q + k * k) / a0;
            }
            // Stage 2: RLB high-pass (38.135 Hz, Q = 0.500327)
            {
                const double f0 = 38.13547087602444;
                const double q = 0.5003270373238773;
                const double k = std::tan (pi * f0 / sr);
                const double a0 = 1.0 + k / q + k * k;
                hp.b0 = 1.0 / a0;
                hp.b1 = -2.0 / a0;
                hp.b2 = 1.0 / a0;
                hp.a1 = 2.0 * (k * k - 1.0) / a0;
                hp.a2 = (1.0 - k / q + k * k) / a0;
            }
        }

        double processK (KState& st, double x) const noexcept
        {
            const double y1 = shelf.b0 * x + shelf.b1 * st.s1x1 + shelf.b2 * st.s1x2
                            - shelf.a1 * st.s1y1 - shelf.a2 * st.s1y2;
            st.s1x2 = st.s1x1; st.s1x1 = x;
            st.s1y2 = st.s1y1; st.s1y1 = y1;
            const double y2 = hp.b0 * y1 + hp.b1 * st.s2x1 + hp.b2 * st.s2x2
                            - hp.a1 * st.s2y1 - hp.a2 * st.s2y2;
            st.s2x2 = st.s2x1; st.s2x1 = y1;
            st.s2y2 = st.s2y1; st.s2y1 = y2;
            return y2;
        }

        void initWindowAndFft() noexcept
        {
            constexpr double pi = 3.14159265358979323846;
            for (std::size_t n = 0; n < fftSize; ++n)
                window[n] = static_cast<float> (0.5 * (1.0 - std::cos (2.0 * pi * static_cast<double> (n)
                                                                       / static_cast<double> (fftSize))));
#if ! J37_HAS_POCKETFFT
            for (std::size_t i = 0; i < fftSize; ++i)
            {
                std::size_t rev = 0, x = i;
                for (std::size_t b = 0; b < 11u; ++b)
                {
                    rev = (rev << 1) | (x & 1u);
                    x >>= 1;
                }
                bitRev[i] = rev;
            }
            for (std::size_t k = 0; k < fftSize / 2; ++k)
            {
                const double a = -2.0 * pi * static_cast<double> (k) / static_cast<double> (fftSize);
                twCos[k] = static_cast<float> (std::cos (a));
                twSin[k] = static_cast<float> (std::sin (a));
            }
#endif
        }

        void accumulateWelchFrame()
        {
            for (std::size_t n = 0; n < fftSize; ++n)
                fftWork[n] = fftAccum[n] * window[n];

#if J37_HAS_POCKETFFT
            std::array<std::complex<double>, numBins> spec {};
            std::array<double, fftSize> inD {};
            for (std::size_t n = 0; n < fftSize; ++n)
                inD[n] = static_cast<double> (fftWork[n]);
            const pocketfft::shape_t shape { fftSize };
            const pocketfft::stride_t strideIn { sizeof (double) };
            const pocketfft::stride_t strideOut { sizeof (std::complex<double>) };
            pocketfft::r2c (shape, strideIn, strideOut, 0, pocketfft::FORWARD, inD.data(), spec.data(), 1.0);
            for (std::size_t k = 0; k < numBins; ++k)
                welchPsd[k] += std::norm (spec[k]);
#else
            std::array<float, fftSize> re = fftWork;
            std::array<float, fftSize> im {};
            for (std::size_t i = 0; i < fftSize; ++i)
            {
                const std::size_t j = bitRev[i];
                if (i < j)
                    std::swap (re[i], re[j]);
            }
            for (std::size_t len = 2; len <= fftSize; len <<= 1)
            {
                const std::size_t half = len >> 1;
                const std::size_t step = fftSize / len;
                for (std::size_t i = 0; i < fftSize; i += len)
                {
                    for (std::size_t k = 0; k < half; ++k)
                    {
                        const float wr = twCos[k * step];
                        const float wi = twSin[k * step];
                        const std::size_t i1 = i + k;
                        const std::size_t i2 = i1 + half;
                        const float tr = wr * re[i2] - wi * im[i2];
                        const float ti = wr * im[i2] + wi * re[i2];
                        re[i2] = re[i1] - tr;
                        im[i2] = im[i1] - ti;
                        re[i1] += tr;
                        im[i1] += ti;
                    }
                }
            }
            for (std::size_t k = 0; k < numBins; ++k)
                welchPsd[k] += static_cast<double> (re[k]) * static_cast<double> (re[k])
                             + static_cast<double> (im[k]) * static_cast<double> (im[k]);
#endif
            ++welchCount;
        }

        std::chrono::steady_clock::time_point startTime {};
        double sampleRate = 48000.0;
        BiquadCoeffs shelf {}, hp {};
        std::array<KState, 2> kState {};
        std::size_t totalFrames = 0;
        float samplePeak = 0.0f;
        float truePeak = 0.0f;
        float prevL = 0.0f;
        float prevR = 0.0f;
        double sumSqTotal = 0.0;
        double sumLL = 0.0, sumRR = 0.0, sumLR = 0.0;
        double sumMidSq = 0.0, sumSideSq = 0.0;

        std::size_t block100MsCount = 0;
        std::size_t block100MsTarget = 4800;
        double block100MsEnergy = 0.0;
        std::vector<double> blockEnergies100ms;
        std::vector<double> momentaryEnergies;
        std::vector<double> shortTermWindow;
        std::vector<double> shortTermEnergies;

        std::array<float, fftSize> window {};
        std::array<float, fftSize> fftAccum {};
        std::array<float, fftSize> fftWork {};
        std::array<double, numBins> welchPsd {};
#if ! J37_HAS_POCKETFFT
        std::array<std::size_t, fftSize> bitRev {};
        std::array<float, fftSize / 2> twCos {};
        std::array<float, fftSize / 2> twSin {};
#endif
        std::size_t fftFill = 0;
        std::size_t fftStrideFrames = 0;
        std::size_t fftFramesSinceLast = 0;
        std::size_t welchCount = 0;
    };

    class DspAssistant
    {
    public:
        static AssistantSuggestion generateSuggestion (const AudioFeatureReport& report,
                                                       AssistantProfile profile,
                                                       const ChainSnapshot& currentState,
                                                       const std::set<std::string>& lockedParams)
        {
            AssistantSuggestion s;
            s.profile = profile;
            s.report = report;

            auto getParam = [&] (const std::string& id, float fallback) -> float
            {
                const auto it = currentState.params.find (id);
                return (it != currentState.params.end()) ? it->second : fallback;
            };

            auto propose = [&] (const std::string& id, float before, float target,
                                float maxCap, const char* reason)
            {
                if (lockedParams.find (id) != lockedParams.end())
                    return;
                const float clampedDelta = std::clamp (target - before, -maxCap, maxCap);
                const float after = before + clampedDelta;
                if (std::abs (after - before) < 1.0e-3f)
                    return;
                s.deltas.push_back ({ id, before, after, maxCap, reason });
            };

            if (profile == AssistantProfile::vocal)
            {
                propose ("eq_hpf_hz", getParam ("eq_hpf_hz", 30.0f), 85.0f, 90.0f,
                         "Remove sub-vocal rumble below 85 Hz");
                if (report.mudEnergyDb > 3.0f)
                {
                    const float before = getParam ("eq_mud_gain_db", 0.0f);
                    propose ("eq_mud_gain_db", before, before - 3.0f, 4.5f,
                             "Trim low-mid mud buildup (200-500 Hz)");
                }
                if (report.sibilanceDb > -4.0f)
                    propose ("deesser_amount", getParam ("deesser_amount", 0.0f), 0.35f, 0.55f,
                             "Control elevated sibilance (5-10 kHz)");
                if (report.crestFactorDb > 12.0f)
                    propose ("comp_ratio", getParam ("comp_ratio", 1.5f), 3.0f, 2.5f,
                             "Smooth vocal dynamics");
            }
            else if (profile == AssistantProfile::instrument)
            {
                if (report.subEnergyDb > -6.0f)
                    propose ("eq_hpf_hz", getParam ("eq_hpf_hz", 25.0f), 75.0f, 95.0f,
                             "Tighten excess sub energy (<60 Hz)");
                if (report.harshEnergyDb > 2.0f)
                {
                    const float before = getParam ("eq_harsh_gain_db", 0.0f);
                    propose ("eq_harsh_gain_db", before, before - 2.5f, 4.5f,
                             "Soften upper-mid harshness (2.5-5 kHz)");
                }
                if (report.peakResonanceProminenceDb > 6.0f)
                {
                    const float before = getParam ("eq_res_gain_db", 0.0f);
                    propose ("eq_res_gain_db", before, before - 3.0f, 4.5f,
                             "Attenuate prominent tonal resonance");
                }
                if (report.crestFactorDb > 14.0f)
                    propose ("comp_ratio", getParam ("comp_ratio", 1.5f), 2.5f, 2.5f,
                             "Gentle bus dynamics control");
            }
            else // mastering
            {
                const float tiltDelta = -(report.spectralTiltDbPerOct + 3.0f);
                if (std::abs (tiltDelta) > 1.5f)
                {
                    const float before = getParam ("eq_air_gain_db", 0.0f);
                    propose ("eq_air_gain_db", before, before + std::clamp (tiltDelta, -3.0f, 3.0f),
                             4.5f, "Balance spectral tilt toward -3 dB/oct target");
                }
                if (report.stereoCorrelation < 0.25f)
                {
                    const float before = getParam ("stereo_width", 1.0f);
                    propose ("stereo_width", before, before - 0.20f, 0.25f,
                             "Improve mono compatibility (low correlation)");
                }
                propose ("limiter_ceiling_db", getParam ("limiter_ceiling_db", -0.3f), -1.0f, 1.0f,
                         "Set safe -1.0 dBTP streaming ceiling");
                const float neededPush = std::clamp (-14.0f - report.integratedLufs, -4.5f, 4.5f);
                if (std::abs (neededPush) > 0.5f)
                {
                    const float before = getParam ("limiter_drive_db", 0.0f);
                    propose ("limiter_drive_db", before, before + neededPush, 4.5f,
                             "Move integrated loudness toward -14 LUFS");
                }
            }

            // Estimate loudness-matched preview makeup (clamped [-6, +6 dB]).
            s.previewMakeupDb = std::clamp (-14.0f - report.integratedLufs, -6.0f, 6.0f);
            return s;
        }
    };

    class AssistantSession
    {
    public:
        bool apply (ChainSnapshot& liveState, const AssistantSuggestion& suggestion,
                    const std::set<std::string>& lockedParams)
        {
            undoSnapshot = liveState;
            hasUndo = true;
            for (const auto& d : suggestion.deltas)
            {
                if (lockedParams.find (d.paramId) != lockedParams.end())
                    continue;
                liveState.params[d.paramId] = d.afterValue;
            }
            return true;
        }

        bool undo (ChainSnapshot& liveState)
        {
            if (! hasUndo)
                return false;
            liveState = undoSnapshot;
            hasUndo = false;
            return true;
        }

        bool canUndo() const noexcept { return hasUndo; }

    private:
        ChainSnapshot undoSnapshot;
        bool hasUndo = false;
    };
} // namespace mibox
