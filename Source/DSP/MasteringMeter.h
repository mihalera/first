// =============================================================================
//  MASTERING METER — off-thread ITU-R BS.1770 / EBU R128 loudness meter
//  (M / S / I LUFS, LRA, 4x true peak hold, phase correlation, history ring).
//
//  Real-time contract:
//    * Audio thread calls ONLY pushStereoFrame() / pushBlock(), which writes
//      into a fixed-capacity power-of-two lock-free SPSC ring (zero allocs,
//      zero locks, zero libm calls; drops gracefully if consumer lags).
//    * Off-thread consumer (editor timer or offline bounce) calls
//      drainAndCompute(), feeding ThirdParty/libebur128 initialized with
//      EBUR128_MODE_HISTOGRAM (strictly O(1) bounded memory) when available,
//      or the exact ITU-R BS.1770 K-weighted + Bs1770TruePeakDetector fallback
//      in standalone harnesses.
// =============================================================================
#pragma once

#include "J37Math.h"
#include "LimiterProcessor.h"
#include "LoudnessMeter.h"
#include "OptionalLibraries.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#if J37_HAS_EBUR128
 #include <ebur128.h>
#endif

namespace j37dsp
{

class MasteringMeter
{
public:
    static constexpr std::size_t ringCapacity = 16384u; // power of two (~341 ms @ 48 kHz)
    static constexpr std::size_t ringMask = ringCapacity - 1u;
    static constexpr std::size_t historyCapacity = 128u;
    static constexpr std::size_t drainChunkFrames = 256u;
    static constexpr std::size_t histBins = 1000u; // 0.1 LU resolution (-70..+30 LUFS)

    struct Snapshot
    {
        float momentaryLufs = -70.0f;
        float shortTermLufs = -70.0f;
        float integratedLufs = -70.0f;
        float lraLu = 0.0f;
        float truePeakDbTp = -70.0f;
        float correlation = 1.0f;
    };

    MasteringMeter() = default;

    ~MasteringMeter()
    {
        destroyEbur128();
    }

    MasteringMeter (const MasteringMeter&) = delete;
    MasteringMeter& operator= (const MasteringMeter&) = delete;

    /** Off-thread prepare (allocates libebur128 state with EBUR128_MODE_HISTOGRAM). */
    void prepare (double sr)
    {
        sampleRate = std::max (8000.0, sr);
        readIdx.store (0u, std::memory_order_relaxed);
        writeIdx.store (0u, std::memory_order_relaxed);
        pendingReset.store (false, std::memory_order_relaxed);
        pendingPeakReset.store (false, std::memory_order_relaxed);

        destroyEbur128();
#if J37_HAS_EBUR128
        constexpr int mode = EBUR128_MODE_M
                             | EBUR128_MODE_S
                             | EBUR128_MODE_I
                             | EBUR128_MODE_LRA
                             | EBUR128_MODE_TRUE_PEAK
                             | EBUR128_MODE_HISTOGRAM;
        eburState = ebur128_init (2u, static_cast<unsigned long> (std::lround (sampleRate)), mode);
#endif
        prepareFallbackState();
        resetStats();
    }

    /** Requests a full meter reset on the next drainAndCompute() call (lock-free). */
    void reset() noexcept
    {
        pendingReset.store (true, std::memory_order_release);
    }

    /** Requests a true-peak hold reset on the next drainAndCompute() call. */
    void resetPeakHold() noexcept
    {
        pendingPeakReset.store (true, std::memory_order_release);
    }

    /** Audio thread: lock-free, allocation-free single stereo frame push. */
    void pushStereoFrame (float left, float right) noexcept
    {
        const std::size_t w = writeIdx.load (std::memory_order_relaxed);
        const std::size_t next = (w + 1u) & ringMask;
        if (next == readIdx.load (std::memory_order_acquire))
            return; // consumer lagged: drop frame cleanly instead of blocking

        ringL[w] = std::isfinite (left) ? left : 0.0f;
        ringR[w] = std::isfinite (right) ? right : 0.0f;
        writeIdx.store (next, std::memory_order_release);
    }

    /** Audio thread: lock-free block push. */
    void pushBlock (const float* left, const float* right, int numChannels, int numSamples) noexcept
    {
        if (left == nullptr || numSamples <= 0)
            return;
        const bool stereo = (numChannels >= 2 && right != nullptr);
        for (int i = 0; i < numSamples; ++i)
            pushStereoFrame (left[i], stereo ? right[i] : left[i]);
    }

    /** Off-thread consumer (editor timer or offline bounce): drains SPSC ring
        and publishes updated loudness/true-peak/correlation snapshots. */
    void drainAndCompute() noexcept
    {
        if (pendingReset.exchange (false, std::memory_order_acq_rel))
        {
            const std::size_t w = writeIdx.load (std::memory_order_acquire);
            readIdx.store (w, std::memory_order_release);
#if J37_HAS_EBUR128
            destroyEbur128();
            constexpr int mode = EBUR128_MODE_M
                                 | EBUR128_MODE_S
                                 | EBUR128_MODE_I
                                 | EBUR128_MODE_LRA
                                 | EBUR128_MODE_TRUE_PEAK
                                 | EBUR128_MODE_HISTOGRAM;
            eburState = ebur128_init (2u, static_cast<unsigned long> (std::lround (sampleRate)), mode);
#endif
            prepareFallbackState();
            resetStats();
            return;
        }

        if (pendingPeakReset.exchange (false, std::memory_order_acq_rel))
        {
            heldTruePeakLin = 0.0f;
            truePeakDbTp.store (-70.0f, std::memory_order_relaxed);
        }

        std::array<float, drainChunkFrames * 2u> interleaved {};
        std::size_t r = readIdx.load (std::memory_order_relaxed);
        const std::size_t w = writeIdx.load (std::memory_order_acquire);
        bool processedAny = false;

        while (r != w)
        {
            std::size_t count = 0u;
            while (r != w && count < drainChunkFrames)
            {
                const float l = ringL[r];
                const float ri = ringR[r];
                interleaved[count * 2u] = l;
                interleaved[count * 2u + 1u] = ri;

                const double dl = static_cast<double> (l);
                const double dr = static_cast<double> (ri);
                corrLR += corrAlpha * (dl * dr - corrLR);
                corrLL += corrAlpha * (dl * dl - corrLL);
                corrRR += corrAlpha * (dr * dr - corrRR);
                if (std::abs (corrLR) < 1.0e-22) corrLR = 0.0;
                if (corrLL < 1.0e-22) corrLL = 0.0;
                if (corrRR < 1.0e-22) corrRR = 0.0;

                r = (r + 1u) & ringMask;
                ++count;
            }
            readIdx.store (r, std::memory_order_release);
            processedAny = true;

#if J37_HAS_EBUR128
            if (eburState != nullptr)
                ebur128_add_frames_float (eburState, interleaved.data(), count);
#else
            feedFallbackChunk (interleaved.data(), count);
#endif
        }

        if (! processedAny)
            return;

        float mLufs = -70.0f;
        float sLufs = -70.0f;
        float iLufs = -70.0f;
        float lra = 0.0f;
        float tpLin = heldTruePeakLin;

#if J37_HAS_EBUR128
        if (eburState != nullptr)
        {
            double val = -70.0;
            if (ebur128_loudness_momentary (eburState, &val) == EBUR128_SUCCESS && std::isfinite (val))
                mLufs = static_cast<float> (std::max (-70.0, val));
            if (ebur128_loudness_shortterm (eburState, &val) == EBUR128_SUCCESS && std::isfinite (val))
                sLufs = static_cast<float> (std::max (-70.0, val));
            if (ebur128_loudness_global (eburState, &val) == EBUR128_SUCCESS && std::isfinite (val))
                iLufs = static_cast<float> (std::max (-70.0, val));
            if (ebur128_loudness_range (eburState, &val) == EBUR128_SUCCESS && std::isfinite (val))
                lra = static_cast<float> (std::max (0.0, val));
            double tp0 = 0.0, tp1 = 0.0;
            ebur128_true_peak (eburState, 0u, &tp0);
            ebur128_true_peak (eburState, 1u, &tp1);
            tpLin = std::max (tpLin, static_cast<float> (std::max (tp0, tp1)));
        }
#else
        readFallbackMetrics (mLufs, sLufs, iLufs, lra, tpLin);
#endif

        heldTruePeakLin = tpLin;
        const float tpDb = j37math::fastGainToDb (std::max (1.0e-6f, tpLin), -70.0f);
        const double denom = std::sqrt (corrLL * corrRR);
        const float corr = (denom > 1.0e-12)
                               ? static_cast<float> (std::clamp (corrLR / denom, -1.0, 1.0))
                               : 1.0f;

        momentaryLufs.store (mLufs, std::memory_order_relaxed);
        shortTermLufs.store (sLufs, std::memory_order_relaxed);
        integratedLufs.store (iLufs, std::memory_order_relaxed);
        lraLu.store (lra, std::memory_order_relaxed);
        truePeakDbTp.store (tpDb, std::memory_order_relaxed);
        correlation.store (corr, std::memory_order_relaxed);

        const std::size_t hIdx = historyWriteIdx.load (std::memory_order_relaxed);
        shortTermHistory[hIdx % historyCapacity] = sLufs;
        historyWriteIdx.store ((hIdx + 1u) % historyCapacity, std::memory_order_release);
    }

    Snapshot getSnapshot() const noexcept
    {
        return {
            momentaryLufs.load (std::memory_order_relaxed),
            shortTermLufs.load (std::memory_order_relaxed),
            integratedLufs.load (std::memory_order_relaxed),
            lraLu.load (std::memory_order_relaxed),
            truePeakDbTp.load (std::memory_order_relaxed),
            correlation.load (std::memory_order_relaxed)
        };
    }

    std::size_t copyHistory (float* dst, std::size_t maxCount) const noexcept
    {
        if (dst == nullptr || maxCount == 0u)
            return 0u;
        const std::size_t count = std::min (maxCount, historyCapacity);
        const std::size_t head = historyWriteIdx.load (std::memory_order_acquire) % historyCapacity;
        const std::size_t start = (head + historyCapacity - count) % historyCapacity;
        for (std::size_t i = 0; i < count; ++i)
            dst[i] = shortTermHistory[(start + i) % historyCapacity];
        return count;
    }

    static constexpr bool usesLibEbur128() noexcept { return J37_HAS_EBUR128 != 0; }

private:
    void destroyEbur128() noexcept
    {
#if J37_HAS_EBUR128
        if (eburState != nullptr)
        {
            ebur128_destroy (&eburState);
            eburState = nullptr;
        }
#endif
    }

    void resetStats() noexcept
    {
        heldTruePeakLin = 0.0f;
        corrLR = 0.0;
        corrLL = 0.0;
        corrRR = 0.0;
        momentaryLufs.store (-70.0f, std::memory_order_relaxed);
        shortTermLufs.store (-70.0f, std::memory_order_relaxed);
        integratedLufs.store (-70.0f, std::memory_order_relaxed);
        lraLu.store (0.0f, std::memory_order_relaxed);
        truePeakDbTp.store (-70.0f, std::memory_order_relaxed);
        correlation.store (1.0f, std::memory_order_relaxed);
        shortTermHistory.fill (-70.0f);
        historyWriteIdx.store (0u, std::memory_order_relaxed);
    }

    void prepareFallbackState() noexcept
    {
        corrAlpha = 1.0 - std::exp (-1.0 / (0.100 * sampleRate));
        fbMomentaryCoeff = LoudnessMeter::makeWindowCoefficient (static_cast<float> (sampleRate));
        fbShortCoeff = std::exp (-1.0f / (static_cast<float> (sampleRate) * 3.0f));
        fbMomentaryMeter.prepare (sampleRate);
        fbMomentaryMeter.reset();
        fbShortMeter.prepare (sampleRate);
        fbShortMeter.reset();
        fbTpL.reset();
        fbTpR.reset();
        fbHistogram.fill (0u);
        fbShortHist.fill (0u);
        fbTotalCount = 0u;
        fbShortCount = 0u;
        fbLastM = -70.0f;
        fbLastS = -70.0f;
        fbHopSamples = std::max<std::size_t> (1u, static_cast<std::size_t> (std::lround (sampleRate * 0.1)));
        fbHopAccum = 0u;
    }

    void feedFallbackChunk (const float* interleaved, std::size_t frames) noexcept
    {
        for (std::size_t i = 0; i < frames; ++i)
        {
            const float l = interleaved[i * 2u];
            const float r = interleaved[i * 2u + 1u];
            fbLastM = fbMomentaryMeter.processFrame (l, r, fbMomentaryCoeff);
            fbLastS = fbShortMeter.processFrame (l, r, fbShortCoeff);
            const float tp = std::max (fbTpL.pushAndMeasure (l, false),
                                       fbTpR.pushAndMeasure (r, false));
            heldTruePeakLin = std::max (heldTruePeakLin, tp);

            ++fbHopAccum;
            if (fbHopAccum >= fbHopSamples)
            {
                fbHopAccum = 0u;
                if (fbLastM > -70.0f)
                {
                    const int bin = std::clamp (static_cast<int> ((fbLastM + 70.0f) * 10.0f),
                                                0, static_cast<int> (histBins) - 1);
                    ++fbHistogram[static_cast<std::size_t> (bin)];
                    ++fbTotalCount;
                }
                if (fbLastS > -70.0f)
                {
                    const int sBin = std::clamp (static_cast<int> ((fbLastS + 70.0f) * 10.0f),
                                                 0, static_cast<int> (histBins) - 1);
                    ++fbShortHist[static_cast<std::size_t> (sBin)];
                    ++fbShortCount;
                }
            }
        }
    }

    void readFallbackMetrics (float& mOut, float& sOut, float& iOut, float& lraOut, float& tpOut) const noexcept
    {
        mOut = fbLastM;
        sOut = fbLastS;
        tpOut = heldTruePeakLin;

        // Integrated loudness with BS.1770 absolute (-70) and relative (-10 LU) gates.
        double absSum = 0.0;
        std::uint64_t absCount = 0u;
        for (std::size_t b = 0; b < histBins; ++b)
        {
            const std::uint64_t c = fbHistogram[b];
            if (c == 0u)
                continue;
            const double lufs = -70.0 + 0.1 * static_cast<double> (b);
            absSum += static_cast<double> (c) * std::pow (10.0, lufs * 0.1);
            absCount += c;
        }
        if (absCount > 0u)
        {
            const double absMeanLufs = 10.0 * std::log10 (std::max (1.0e-12, absSum / static_cast<double> (absCount)));
            const double relGate = absMeanLufs - 10.0;
            double relSum = 0.0;
            std::uint64_t relCount = 0u;
            for (std::size_t b = 0; b < histBins; ++b)
            {
                const std::uint64_t c = fbHistogram[b];
                if (c == 0u)
                    continue;
                const double lufs = -70.0 + 0.1 * static_cast<double> (b);
                if (lufs >= relGate)
                {
                    relSum += static_cast<double> (c) * std::pow (10.0, lufs * 0.1);
                    relCount += c;
                }
            }
            if (relCount > 0u)
                iOut = static_cast<float> (std::max (-70.0, 10.0 * std::log10 (std::max (1.0e-12, relSum / static_cast<double> (relCount)))));
        }

        // LRA: 95th - 10th percentile of gated short-term histogram.
        if (fbShortCount >= 2u)
        {
            const std::uint64_t p10Target = fbShortCount / 10u;
            const std::uint64_t p95Target = (fbShortCount * 95u) / 100u;
            std::uint64_t acc = 0u;
            double p10 = -70.0, p95 = -70.0;
            bool got10 = false, got95 = false;
            for (std::size_t b = 0; b < histBins; ++b)
            {
                acc += fbShortHist[b];
                const double lufs = -70.0 + 0.1 * static_cast<double> (b);
                if (! got10 && acc >= p10Target) { p10 = lufs; got10 = true; }
                if (! got95 && acc >= p95Target) { p95 = lufs; got95 = true; break; }
            }
            lraOut = static_cast<float> (std::max (0.0, p95 - p10));
        }
    }

    double sampleRate = 48000.0;
    double corrAlpha = 0.0002;
    double corrLR = 0.0;
    double corrLL = 0.0;
    double corrRR = 0.0;
    float heldTruePeakLin = 0.0f;

    std::array<float, ringCapacity> ringL {};
    std::array<float, ringCapacity> ringR {};
    std::atomic<std::size_t> readIdx { 0u };
    std::atomic<std::size_t> writeIdx { 0u };
    std::atomic<bool> pendingReset { false };
    std::atomic<bool> pendingPeakReset { false };

    std::atomic<float> momentaryLufs { -70.0f };
    std::atomic<float> shortTermLufs { -70.0f };
    std::atomic<float> integratedLufs { -70.0f };
    std::atomic<float> lraLu { 0.0f };
    std::atomic<float> truePeakDbTp { -70.0f };
    std::atomic<float> correlation { 1.0f };

    std::array<float, historyCapacity> shortTermHistory {};
    std::atomic<std::size_t> historyWriteIdx { 0u };

#if J37_HAS_EBUR128
    ebur128_state* eburState = nullptr;
#endif
    LoudnessMeter fbMomentaryMeter;
    LoudnessMeter fbShortMeter;
    float fbMomentaryCoeff = 0.9999f;
    float fbShortCoeff = 0.99999f;
    Bs1770TruePeakDetector fbTpL;
    Bs1770TruePeakDetector fbTpR;
    std::array<std::uint64_t, histBins> fbHistogram {};
    std::array<std::uint64_t, histBins> fbShortHist {};
    std::uint64_t fbTotalCount = 0u;
    std::uint64_t fbShortCount = 0u;
    std::size_t fbHopSamples = 4800u;
    std::size_t fbHopAccum = 0u;
    float fbLastM = -70.0f;
    float fbLastS = -70.0f;
};

} // namespace j37dsp
