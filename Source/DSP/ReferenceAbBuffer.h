// =============================================================================
//  REFERENCE A/B — off-thread reference audio loader & click-free,
//  loudness- and latency-matched A/B toggle.
//
//  Real-time contract:
//    * loadFromSamples() and loadFromWavMemory() run off the audio thread,
//      measure integrated LUFS via LoudnessMeter, publish an immutable
//      ReferenceTrack via atomic pointer swap, and retain prior tracks in an
//      off-thread retired list (never freed on the audio thread).
//    * processFrame() is strictly real-time safe: zero heap allocations, zero
//      locks, zero libm calls. Uses pre-allocated latency alignment rings and a
//      10 ms linear crossfade.
// =============================================================================
#pragma once

#include "J37Math.h"
#include "LoudnessMeter.h"
#include "NoiseDecoder.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <memory>
#include <vector>

namespace j37dsp
{

class ReferenceAbBuffer
{
public:
    struct ReferenceTrack
    {
        std::vector<float> left;
        std::vector<float> right;
        double sampleRate = 48000.0;
        float integratedLufs = -14.0f;

        std::size_t frameCount() const noexcept
        {
            return std::min (left.size(), right.size());
        }
    };

    ReferenceAbBuffer() = default;

    ~ReferenceAbBuffer()
    {
        activeTrack.store (nullptr, std::memory_order_relaxed);
    }

    ReferenceAbBuffer (const ReferenceAbBuffer&) = delete;
    ReferenceAbBuffer& operator= (const ReferenceAbBuffer&) = delete;

    /** Off-thread prepare: pre-allocates and page-touches latency alignment rings. */
    void prepare (double sr, int maxLatencySamples = 4096)
    {
        sampleRate = std::max (8000.0, sr);
        const std::size_t cap = std::max<std::size_t> (
            256u, static_cast<std::size_t> (std::max (0, maxLatencySamples)) + 16u);
        mixDelayL.assign (cap, 0.0f);
        mixDelayR.assign (cap, 0.0f);
        writeIdx = 0u;
        fadeStepPerSample = 1.0f / std::max (1.0f, static_cast<float> (sampleRate * 0.010));
        matchSmoothAlpha = 1.0f - std::exp (-1.0f / std::max (1.0f, static_cast<float> (sampleRate * 0.030)));
        reset();
    }

    void reset() noexcept
    {
        std::fill (mixDelayL.begin(), mixDelayL.end(), 0.0f);
        std::fill (mixDelayR.begin(), mixDelayR.end(), 0.0f);
        writeIdx = 0u;
        playPos = 0u;
        fade01 = 0.0f;
        curMatchGain = 1.0f;
    }

    void clear()
    {
        activeTrack.store (nullptr, std::memory_order_release);
    }

    /** Off-thread load from raw float buffers with linear resampling if needed. */
    bool loadFromSamples (const float* inL, const float* inR, std::size_t count,
                          double srcRate, double targetRate)
    {
        if (inL == nullptr || count == 0u || srcRate <= 0.0 || targetRate <= 0.0)
            return false;

        auto track = std::make_unique<ReferenceTrack>();
        track->sampleRate = targetRate;

        const double ratio = srcRate / targetRate;
        const std::size_t outCount = (std::abs (srcRate - targetRate) < 1.0)
                                         ? count
                                         : std::max<std::size_t> (
                                               1u, static_cast<std::size_t> (std::llround (static_cast<double> (count) / ratio)));
        track->left.resize (outCount);
        track->right.resize (outCount);

        if (std::abs (srcRate - targetRate) < 1.0)
        {
            for (std::size_t i = 0; i < count; ++i)
            {
                track->left[i] = std::isfinite (inL[i]) ? inL[i] : 0.0f;
                const float rv = (inR != nullptr) ? inR[i] : inL[i];
                track->right[i] = std::isfinite (rv) ? rv : 0.0f;
            }
        }
        else
        {
            for (std::size_t i = 0; i < outCount; ++i)
            {
                const double pos = static_cast<double> (i) * ratio;
                const std::size_t i0 = std::min (count - 1u, static_cast<std::size_t> (pos));
                const std::size_t i1 = std::min (count - 1u, i0 + 1u);
                const float frac = static_cast<float> (pos - static_cast<double> (i0));
                const float l0 = std::isfinite (inL[i0]) ? inL[i0] : 0.0f;
                const float l1 = std::isfinite (inL[i1]) ? inL[i1] : 0.0f;
                const float r0 = (inR != nullptr && std::isfinite (inR[i0])) ? inR[i0] : l0;
                const float r1 = (inR != nullptr && std::isfinite (inR[i1])) ? inR[i1] : l1;
                track->left[i] = l0 + frac * (l1 - l0);
                track->right[i] = r0 + frac * (r1 - r0);
            }
        }

        track->integratedLufs = measureMeanLufs (track->left, track->right, targetRate);
        publishTrack (std::move (track));
        return true;
    }

    /** Off-thread load from an in-memory WAV buffer (reuses NoiseDecoder.h / dr_wav). */
    NoiseDecodeOutcome loadFromWavMemory (const void* data, std::size_t sizeBytes, double targetRate)
    {
        NoisePrint print;
        const auto res = decodeWavMemory (data, sizeBytes, print, targetRate);
        if (res.status != NoiseDecodeStatus::ok || print.empty())
            return res;

        auto track = std::make_unique<ReferenceTrack>();
        track->sampleRate = targetRate > 0.0 ? targetRate : print.sampleRate;
        track->left = std::move (print.left);
        track->right = std::move (print.right);
        track->integratedLufs = measureMeanLufs (track->left, track->right, track->sampleRate);
        publishTrack (std::move (track));
        return res;
    }

    /** Off-thread playback cursor reset. */
    void rewind() noexcept
    {
        rewindRequested.store (true, std::memory_order_release);
    }

    bool hasTrack() const noexcept
    {
        return activeTrack.load (std::memory_order_acquire) != nullptr;
    }

    float getTrackLufs() const noexcept
    {
        const auto* t = activeTrack.load (std::memory_order_acquire);
        return t != nullptr ? t->integratedLufs : -70.0f;
    }

    /** Audio-thread frame processing: aligns mix by latencyAlignSamples and
        crossfades cleanly to the reference track when listenReference is true. */
    void processFrame (float& mixL, float& mixR, int numChannels,
                       bool listenReference, bool loudnessMatch,
                       float liveMixLufs, int latencyAlignSamples) noexcept
    {
        const std::size_t cap = mixDelayL.size();
        if (cap < 2u)
            return;

        const float inL = std::isfinite (mixL) ? mixL : 0.0f;
        const float inR = (numChannels >= 2) ? (std::isfinite (mixR) ? mixR : 0.0f) : inL;

        mixDelayL[writeIdx] = inL;
        mixDelayR[writeIdx] = inR;
        const std::size_t lag = static_cast<std::size_t> (
            std::clamp (latencyAlignSamples, 0, static_cast<int> (cap) - 1));
        const std::size_t readIdx = (writeIdx + cap - lag) % cap;
        const float delL = mixDelayL[readIdx];
        const float delR = mixDelayR[readIdx];
        writeIdx = (writeIdx + 1u) % cap;

        if (rewindRequested.exchange (false, std::memory_order_acq_rel))
            playPos = 0u;

        const auto* track = activeTrack.load (std::memory_order_acquire);
        const float targetFade = (listenReference && track != nullptr && track->frameCount() > 0u)
                                     ? 1.0f
                                     : 0.0f;

        if (fade01 < targetFade)
            fade01 = std::min (targetFade, fade01 + fadeStepPerSample);
        else if (fade01 > targetFade)
            fade01 = std::max (targetFade, fade01 - fadeStepPerSample);

        if (fade01 <= 1.0e-6f || track == nullptr || track->frameCount() == 0u)
        {
            mixL = delL;
            if (numChannels >= 2)
                mixR = delR;
            return;
        }

        const std::size_t nFrames = track->frameCount();
        const std::size_t idx = playPos % nFrames;
        playPos = (idx + 1u) % nFrames;

        const float targetMatch = loudnessMatch
                                      ? j37math::fastDbToGain (
                                            std::clamp (liveMixLufs - track->integratedLufs, -24.0f, 24.0f))
                                      : 1.0f;
        curMatchGain += matchSmoothAlpha * (targetMatch - curMatchGain);

        const float refL = track->left[idx] * curMatchGain;
        const float refR = track->right[idx] * curMatchGain;

        mixL = delL + (refL - delL) * fade01;
        if (numChannels >= 2)
            mixR = delR + (refR - delR) * fade01;
    }

private:
    void publishTrack (std::unique_ptr<ReferenceTrack> next)
    {
        auto* raw = next.get();
        ownedTracks.push_back (std::move (next));
        activeTrack.store (raw, std::memory_order_release);
    }

    static float measureMeanLufs (const std::vector<float>& l, const std::vector<float>& r,
                                  double sr) noexcept
    {
        const std::size_t n = std::min (l.size(), r.size());
        if (n == 0u)
            return -70.0f;
        LoudnessMeter meter;
        meter.prepare (sr);
        meter.reset();
        const float winCoeff = LoudnessMeter::makeWindowCoefficient (static_cast<float> (sr));
        double sumPower = 0.0;
        const std::size_t skip = std::min (n / 4u, static_cast<std::size_t> (sr * 0.2));
        std::size_t counted = 0u;
        for (std::size_t i = 0; i < n; ++i)
        {
            const float ms = meter.processFramePower (l[i], r[i], winCoeff);
            if (i >= skip)
            {
                sumPower += static_cast<double> (ms);
                ++counted;
            }
        }
        if (counted == 0u)
            return -70.0f;
        const double avg = sumPower / static_cast<double> (counted);
        return static_cast<float> (
            std::max (-70.0, -0.691 + 10.0 * std::log10 (std::max (1.0e-12, avg))));
    }

    double sampleRate = 48000.0;
    std::vector<float> mixDelayL;
    std::vector<float> mixDelayR;
    std::size_t writeIdx = 0u;
    std::size_t playPos = 0u;
    float fade01 = 0.0f;
    float fadeStepPerSample = 0.002f;
    float curMatchGain = 1.0f;
    float matchSmoothAlpha = 0.0007f;

    std::atomic<const ReferenceTrack*> activeTrack { nullptr };
    std::atomic<bool> rewindRequested { false };
    std::vector<std::unique_ptr<ReferenceTrack>> ownedTracks;
};

} // namespace j37dsp
