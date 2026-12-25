// =============================================================================
//  DITHER — 16/24-bit TPDF dither and selectable psychoacoustic noise shaping
//  (None, TPDF, High-Pass TPDF, 3-tap Lipshitz, 5-tap F-Weighted).
//
//  Real-time safe: zero allocations, zero locks, zero std::rand(), zero global
//  mutable state. Uses a deterministic per-instance xorshift64* PRNG.
//  Bit-exact passthrough when enabled == false.
// =============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace j37dsp
{

class DitherProcessor
{
public:
    enum class BitDepth : int
    {
        bit16 = 16,
        bit24 = 24
    };

    enum class ShapingMode : int
    {
        none = 0,
        tpdf = 1,
        highPassTpdf = 2,
        lipshitz = 3,
        fWeighted = 4
    };

    struct Settings
    {
        BitDepth bitDepth = BitDepth::bit24;
        ShapingMode shaping = ShapingMode::tpdf;
        bool enabled = false;
    };

    DitherProcessor() noexcept
    {
        setSeed (0x9e3779b97f4a7c15ULL);
        reset();
    }

    void setSeed (std::uint64_t seed) noexcept
    {
        const std::uint64_t base = (seed != 0u) ? seed : 0x9e3779b97f4a7c15ULL;
        rngState[0] = base;
        rngState[1] = base ^ 0xd1b54a32d192ed03ULL;
    }

    void reset() noexcept
    {
        prevNoise = { 0.0, 0.0 };
        for (auto& h : errHist)
            h.fill (0.0);
    }

    void processFrame (float& left, float& right, int numChannels, const Settings& s) noexcept
    {
        if (! s.enabled)
            return;

        const double scale = (s.bitDepth == BitDepth::bit16) ? 32768.0 : 8388608.0;
        const double invScale = 1.0 / scale;

        left = processSample (0, left, scale, invScale, s.shaping);
        if (numChannels >= 2)
            right = processSample (1, right, scale, invScale, s.shaping);
    }

private:
    double nextUniform (std::size_t ch) noexcept
    {
        std::uint64_t x = rngState[ch];
        x ^= x >> 12;
        x ^= x << 25;
        x ^= x >> 27;
        rngState[ch] = x;
        const std::uint64_t r = x * 2685821657736338717ULL;
        // Map top 53 bits to [0.0, 1.0).
        return static_cast<double> (r >> 11) * (1.0 / 9007199254740992.0);
    }

    float processSample (std::size_t ch, float input, double scale, double invScale,
                         ShapingMode mode) noexcept
    {
        if (! std::isfinite (input))
            return 0.0f;

        const double xLsb = std::clamp (static_cast<double> (input) * scale, -scale, scale - 1.0);
        auto& e = errHist[ch];

        double fb = 0.0;
        switch (mode)
        {
            case ShapingMode::lipshitz:
                fb = 1.623 * e[0] - 0.982 * e[1] + 0.109 * e[2];
                break;
            case ShapingMode::fWeighted:
                fb = 1.537 * e[0] - 0.836 * e[1] + 0.068 * e[2] + 0.157 * e[3] - 0.056 * e[4];
                break;
            case ShapingMode::none:
            case ShapingMode::tpdf:
            case ShapingMode::highPassTpdf:
                fb = 0.0;
                break;
        }
        fb = std::clamp (fb, -4.0, 4.0);

        double dither = 0.0;
        if (mode == ShapingMode::highPassTpdf)
        {
            const double u = nextUniform (ch);
            dither = u - prevNoise[ch];
            prevNoise[ch] = u;
        }
        else if (mode != ShapingMode::none)
        {
            dither = nextUniform (ch) - nextUniform (ch);
        }

        const double preQuant = xLsb + fb + dither;
        const double q = std::clamp (std::rint (preQuant), -scale, scale - 1.0);
        const double err = std::clamp (q - (xLsb + fb), -4.0, 4.0);

        e[4] = e[3];
        e[3] = e[2];
        e[2] = e[1];
        e[1] = e[0];
        e[0] = err;

        return static_cast<float> (q * invScale);
    }

    std::array<std::uint64_t, 2> rngState { 0x9e3779b97f4a7c15ULL, 0x517cc1b727220a95ULL };
    std::array<double, 2> prevNoise { 0.0, 0.0 };
    std::array<std::array<double, 5>, 2> errHist {};
};

} // namespace j37dsp
