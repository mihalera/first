// =============================================================================
//  VOCAL VOICES — VocalDoubler (4-voice micro-pitch + ADT delay + LFO),
//  VocalHarmony (diatonic/manual/MIDI 4-voice harmony), and VocalDimension
//  (micro-pitch stereo shimmer + Side air shelf + LR4 mono-safe low end).
//
//  Real-time safe: zero heap allocations on audio thread, zero locks, zero
//  per-sample sin/cos/pow/log10 calls (uses j37math fast helpers and triangle
//  LFOs).
// =============================================================================
#pragma once

#include "J37Math.h"
#include "RealtimePitchShifter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace j37dsp
{

// =============================================================================
//  VocalDoubler — up to 4 ADT/micro-pitch doubling voices.
// =============================================================================
class VocalDoubler
{
public:
    static constexpr std::size_t maxVoices = 4u;

    struct VoiceParams
    {
        float detuneCents = 0.0f; // -50..+50 cents
        float delayMs = 15.0f;    // 0..40 ms
        float pan = 0.0f;         // -1..+1
        float level = 0.5f;       // 0..1
        bool enabled = true;
    };

    struct Settings
    {
        std::array<VoiceParams, maxVoices> voices {{
            { -11.0f, 12.0f, -0.80f, 0.55f, true  },
            {  11.0f, 19.0f,  0.80f, 0.55f, true  },
            { -19.0f, 26.0f, -0.45f, 0.35f, false },
            {  19.0f, 33.0f,  0.45f, 0.35f, false }
        }};
        float lfoRateHz = 0.35f;
        float lfoDepthMs = 0.8f;
        float mix01 = 0.0f;
    };

    VocalDoubler()
    {
        prepare (48000.0);
    }

    void prepare (double sr)
    {
        sampleRate = std::max (8000.0, sr);
        const int maxPeriod = static_cast<int> (std::ceil (sampleRate / 45.0));
        const std::size_t delayCap = std::max<std::size_t> (
            64u, static_cast<std::size_t> (std::ceil (sampleRate * 0.055)) + 8u);
        for (std::size_t v = 0; v < maxVoices; ++v)
        {
            shifters[v].prepare (maxPeriod);
            delayRings[v].assign (delayCap, 0.0f);
            lfoPhases[v] = static_cast<float> (v) * 0.25f;
        }
        reset();
    }

    void reset() noexcept
    {
        for (std::size_t v = 0; v < maxVoices; ++v)
        {
            shifters[v].reset();
            std::fill (delayRings[v].begin(), delayRings[v].end(), 0.0f);
            lfoPhases[v] = static_cast<float> (v) * 0.25f;
            tiltLp[v] = 0.0f;
        }
        writeIdx = 0u;
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, int periodHint = 0) noexcept
    {
        const float dryL = std::isfinite (left) ? left : 0.0f;
        const float dryR = (numChannels >= 2) ? (std::isfinite (right) ? right : 0.0f) : dryL;
        const float mix = std::clamp (s.mix01, 0.0f, 1.0f);
        if (mix <= 1.0e-5f || delayRings[0].empty())
            return;

        const float monoIn = 0.5f * (dryL + dryR);
        const std::size_t cap = delayRings[0].size();
        const float srF = static_cast<float> (sampleRate);
        const float lfoInc = std::clamp (s.lfoRateHz, 0.05f, 4.0f) / srF;
        const float depthSamples = std::clamp (s.lfoDepthMs, 0.0f, 4.0f) * 0.001f * srF;

        float wetL = 0.0f;
        float wetR = 0.0f;
        int activeCount = 0;

        for (std::size_t v = 0; v < maxVoices; ++v)
        {
            const auto& vp = s.voices[v];
            if (! vp.enabled || vp.level <= 1.0e-5f)
                continue;
            ++activeCount;

            // Pitch shift mono input by micro-detune ratio.
            const float ratio = j37math::fastExp2 (std::clamp (vp.detuneCents, -50.0f, 50.0f) / 1200.0f);
            const float shifted = shifters[v].process (monoIn, ratio, periodHint);

            auto& ring = delayRings[v];
            ring[writeIdx] = shifted;

            // Triangle LFO (zero std::sin calls in audio loop).
            lfoPhases[v] += lfoInc;
            if (lfoPhases[v] >= 1.0f) lfoPhases[v] -= 1.0f;
            const float tri = 4.0f * std::abs (lfoPhases[v] - 0.5f) - 1.0f;

            const float baseDelay = std::clamp (vp.delayMs, 0.0f, 40.0f) * 0.001f * srF;
            const float delSamples = std::clamp (baseDelay + tri * depthSamples, 0.0f,
                                                 static_cast<float> (cap - 2u));
            const float rPos = static_cast<float> (writeIdx) - delSamples;
            const float wrapped = (rPos < 0.0f) ? (rPos + static_cast<float> (cap)) : rPos;
            const auto i0 = static_cast<std::size_t> (wrapped) % cap;
            const auto i1 = (i0 + 1u) % cap;
            const float frac = wrapped - std::floor (wrapped);
            float sample = ring[i0] + frac * (ring[i1] - ring[i0]);

            // Subtle high-frequency smoothing tilt for ADT warmth.
            tiltLp[v] += 0.35f * (sample - tiltLp[v]);
            if (std::abs (tiltLp[v]) < 1.0e-18f) tiltLp[v] = 0.0f;
            sample = 0.75f * sample + 0.25f * tiltLp[v];

            const float p = 0.5f * (std::clamp (vp.pan, -1.0f, 1.0f) + 1.0f);
            const float lv = std::clamp (vp.level, 0.0f, 1.0f);
            wetL += sample * lv * (1.0f - p);
            wetR += sample * lv * p;
        }

        writeIdx = (writeIdx + 1u) % cap;

        if (activeCount > 0)
        {
            const float norm = 1.0f / std::sqrt (static_cast<float> (activeCount));
            wetL *= norm;
            wetR *= norm;
        }

        if (numChannels >= 2)
        {
            left = dryL + wetL * mix;
            right = dryR + wetR * mix;
        }
        else
        {
            left = dryL + 0.5f * (wetL + wetR) * mix;
        }
    }

private:
    double sampleRate = 48000.0;
    std::array<RealtimePitchShifter, maxVoices> shifters {};
    std::array<std::vector<float>, maxVoices> delayRings {};
    std::array<float, maxVoices> lfoPhases { 0.0f, 0.25f, 0.5f, 0.75f };
    std::array<float, maxVoices> tiltLp { 0.0f, 0.0f, 0.0f, 0.0f };
    std::size_t writeIdx = 0u;
};

// =============================================================================
//  VocalHarmony — up to 4 diatonic, manual, or MIDI-driven harmony voices.
// =============================================================================
class VocalHarmony
{
public:
    static constexpr std::size_t maxVoices = 4u;

    enum class ScaleMode : int
    {
        chromatic = 0,
        major = 1,
        naturalMinor = 2,
        harmonicMinor = 3,
        dorian = 4,
        mixolydian = 5,
        pentatonicMajor = 6,
        pentatonicMinor = 7
    };

    enum class Mode : int
    {
        diatonic = 0,
        manual = 1,
        midi = 2
    };

    struct VoiceParams
    {
        int degreeOffset = 2;       // diatonic scale steps (-7..+7); 2 = 3rd up
        float manualSemitones = 4.0f;
        float pan = 0.0f;
        float level = 0.6f;
        bool enabled = false;
    };

    struct Settings
    {
        Mode mode = Mode::diatonic;
        ScaleMode scale = ScaleMode::major;
        int tonicSemitone = 0; // 0 = C .. 11 = B
        bool fallbackToDiatonic = false;
        std::array<VoiceParams, maxVoices> voices {{
            {  2,  4.0f, -0.65f, 0.60f, true  },
            {  4,  7.0f,  0.65f, 0.50f, false },
            { -2, -5.0f, -0.35f, 0.45f, false },
            { -5, -8.0f,  0.35f, 0.40f, false }
        }};
        float mix01 = 0.0f;
    };

    VocalHarmony()
    {
        prepare (48000.0);
    }

    void prepare (double sr)
    {
        sampleRate = std::max (8000.0, sr);
        const int maxPeriod = static_cast<int> (std::ceil (sampleRate / 45.0));
        for (std::size_t v = 0; v < maxVoices; ++v)
            shifters[v].prepare (maxPeriod);
        reset();
    }

    void reset() noexcept
    {
        for (auto& sh : shifters)
            sh.reset();
        clearMidiNotes();
    }

    void noteOn (int midiNote, float velocity) noexcept
    {
        if (velocity <= 0.0f)
        {
            noteOff (midiNote);
            return;
        }
        const int clamped = std::clamp (midiNote, 24, 108);
        for (auto& slot : midiSlots)
        {
            if (slot.active && slot.note == clamped)
            {
                slot.velocity = std::clamp (velocity, 0.0f, 1.0f);
                return;
            }
        }
        for (auto& slot : midiSlots)
        {
            if (! slot.active)
            {
                slot = { clamped, std::clamp (velocity, 0.0f, 1.0f), true };
                return;
            }
        }
    }

    void noteOff (int midiNote) noexcept
    {
        for (auto& slot : midiSlots)
            if (slot.active && slot.note == midiNote)
                slot.active = false;
    }

    void clearMidiNotes() noexcept
    {
        for (auto& slot : midiSlots)
            slot = {};
    }

    static float diatonicRatio (float detectedHz, int tonicSemitone,
                                ScaleMode scale, int degreeOffset) noexcept
    {
        if (! std::isfinite (detectedHz) || detectedHz <= 20.0f)
            return 1.0f;

        static constexpr int scaleChrom[12] = { 0,1,2,3,4,5,6,7,8,9,10,11 };
        static constexpr int scaleMaj[7]    = { 0,2,4,5,7,9,11 };
        static constexpr int scaleMin[7]    = { 0,2,3,5,7,8,10 };
        static constexpr int scaleHarm[7]   = { 0,2,3,5,7,8,11 };
        static constexpr int scaleDor[7]    = { 0,2,3,5,7,9,10 };
        static constexpr int scaleMix[7]    = { 0,2,4,5,7,9,10 };
        static constexpr int scalePentaM[5] = { 0,2,4,7,9 };
        static constexpr int scalePentam[5] = { 0,3,5,7,10 };

        const int* notes = scaleMaj;
        int len = 7;
        switch (scale)
        {
            case ScaleMode::chromatic:       notes = scaleChrom;  len = 12; break;
            case ScaleMode::major:           notes = scaleMaj;    len = 7;  break;
            case ScaleMode::naturalMinor:    notes = scaleMin;    len = 7;  break;
            case ScaleMode::harmonicMinor:   notes = scaleHarm;   len = 7;  break;
            case ScaleMode::dorian:          notes = scaleDor;    len = 7;  break;
            case ScaleMode::mixolydian:      notes = scaleMix;    len = 7;  break;
            case ScaleMode::pentatonicMajor: notes = scalePentaM; len = 5;  break;
            case ScaleMode::pentatonicMinor: notes = scalePentam; len = 5;  break;
        }

        const int tonic = ((tonicSemitone % 12) + 12) % 12;
        const float midi = 69.0f + 12.0f * j37math::fastLog2 (detectedHz / 440.0f);
        const int midiInt = static_cast<int> (std::lround (midi));
        const int rel = ((midiInt - tonic) % 12 + 12) % 12;

        // Nearest scale degree inside octave.
        int bestIdx = 0;
        int bestDist = 99;
        for (int i = 0; i < len; ++i)
        {
            const int d = std::abs (rel - notes[i]);
            if (d < bestDist) { bestDist = d; bestIdx = i; }
        }

        const int targetDegree = bestIdx + degreeOffset;
        int octShift = 0;
        int wrapped = targetDegree;
        while (wrapped < 0)    { wrapped += len; --octShift; }
        while (wrapped >= len) { wrapped -= len; ++octShift; }

        const int semitoneDelta = (notes[wrapped] + octShift * 12) - notes[bestIdx];
        const float ratio = j37math::fastExp2 (static_cast<float> (semitoneDelta) / 12.0f);
        return std::clamp (ratio, 0.5f, 2.0f);
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, float detectedHz, int periodHint = 0) noexcept
    {
        const float dryL = std::isfinite (left) ? left : 0.0f;
        const float dryR = (numChannels >= 2) ? (std::isfinite (right) ? right : 0.0f) : dryL;
        const float mix = std::clamp (s.mix01, 0.0f, 1.0f);
        if (mix <= 1.0e-5f)
            return;

        const float monoIn = 0.5f * (dryL + dryR);
        float wetL = 0.0f;
        float wetR = 0.0f;
        int activeCount = 0;

        bool anyMidiActive = false;
        for (const auto& slot : midiSlots)
            if (slot.active) { anyMidiActive = true; break; }

        const bool useMidi = (s.mode == Mode::midi) && (anyMidiActive || ! s.fallbackToDiatonic);

        for (std::size_t v = 0; v < maxVoices; ++v)
        {
            const auto& vp = s.voices[v];
            float ratio = 1.0f;
            float lv = 0.0f;
            float pan = vp.pan;

            if (useMidi)
            {
                const auto& slot = midiSlots[v];
                if (! slot.active || detectedHz <= 20.0f)
                    continue;
                const float targetHz = 440.0f * j37math::fastExp2 (
                    (static_cast<float> (slot.note) - 69.0f) / 12.0f);
                ratio = std::clamp (targetHz / detectedHz, 0.5f, 2.0f);
                lv = slot.velocity * 0.7f;
                pan = (v % 2u == 0u) ? -0.55f : 0.55f;
            }
            else
            {
                if (! vp.enabled || vp.level <= 1.0e-5f)
                    continue;
                if (s.mode == Mode::manual)
                    ratio = std::clamp (j37math::fastExp2 (vp.manualSemitones / 12.0f), 0.5f, 2.0f);
                else
                    ratio = diatonicRatio (detectedHz, s.tonicSemitone, s.scale, vp.degreeOffset);
                lv = std::clamp (vp.level, 0.0f, 1.0f);
            }

            const float shifted = shifters[v].process (monoIn, ratio, periodHint);
            const float p = 0.5f * (std::clamp (pan, -1.0f, 1.0f) + 1.0f);
            wetL += shifted * lv * (1.0f - p);
            wetR += shifted * lv * p;
            ++activeCount;
        }

        if (activeCount > 0)
        {
            const float norm = 1.0f / std::sqrt (static_cast<float> (activeCount));
            wetL *= norm;
            wetR *= norm;
        }

        if (numChannels >= 2)
        {
            left = dryL + wetL * mix;
            right = dryR + wetR * mix;
        }
        else
        {
            left = dryL + 0.5f * (wetL + wetR) * mix;
        }
    }

private:
    struct MidiSlot
    {
        int note = 60;
        float velocity = 0.0f;
        bool active = false;
    };

    double sampleRate = 48000.0;
    std::array<RealtimePitchShifter, maxVoices> shifters {};
    std::array<MidiSlot, maxVoices> midiSlots {};
};

// =============================================================================
//  VocalDimension — wide stereo shimmer with LR4 mono-safe low cutoff.
// =============================================================================
class VocalDimension
{
public:
    struct Settings
    {
        float amount01 = 0.0f;
        float bassMonoHz = 180.0f;
        float detuneCents = 9.0f;
        float airGainDb = 2.0f;
    };

    VocalDimension()
    {
        prepare (48000.0);
    }

    void prepare (double sr)
    {
        sampleRate = std::max (8000.0, sr);
        const int maxPeriod = static_cast<int> (std::ceil (sampleRate / 45.0));
        shiftL.prepare (maxPeriod);
        shiftR.prepare (maxPeriod);
        const std::size_t cap = std::max<std::size_t> (
            64u, static_cast<std::size_t> (std::ceil (sampleRate * 0.030)) + 4u);
        chorusL.assign (cap, 0.0f);
        chorusR.assign (cap, 0.0f);
        airLpAlpha = static_cast<float> (1.0 - std::exp (-6.283185307179586 * 2200.0 / sampleRate));
        cachedBassMonoHz = -1.0f;
        reset();
    }

    void reset() noexcept
    {
        shiftL.reset();
        shiftR.reset();
        std::fill (chorusL.begin(), chorusL.end(), 0.0f);
        std::fill (chorusR.begin(), chorusR.end(), 0.0f);
        writeIdx = 0u;
        lfoPhase = 0.0f;
        airLpState = 0.0f;
        sLp1.reset(); sLp2.reset(); sHp1.reset(); sHp2.reset();
        mAp.reset();
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, int periodHint = 0) noexcept
    {
        const float amount = std::clamp (s.amount01, 0.0f, 1.0f);
        if (numChannels < 2 || amount <= 1.0e-5f || chorusL.empty())
            return;

        const float dryL = std::isfinite (left) ? left : 0.0f;
        const float dryR = std::isfinite (right) ? right : 0.0f;
        const float monoIn = 0.5f * (dryL + dryR);
        const float srF = static_cast<float> (sampleRate);
        const std::size_t cap = chorusL.size();

        const float cents = std::clamp (s.detuneCents, 0.0f, 25.0f);
        const float mpL = shiftL.process (monoIn, j37math::fastExp2 (-cents / 1200.0f), periodHint);
        const float mpR = shiftR.process (monoIn, j37math::fastExp2 ( cents / 1200.0f), periodHint);

        chorusL[writeIdx] = mpL;
        chorusR[writeIdx] = mpR;

        lfoPhase += 0.45f / srF;
        if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;
        const float tri = 4.0f * std::abs (lfoPhase - 0.5f) - 1.0f;
        const float delL = std::clamp ((0.011f + 0.002f * tri) * srF, 0.0f, static_cast<float> (cap - 2u));
        const float delR = std::clamp ((0.017f - 0.002f * tri) * srF, 0.0f, static_cast<float> (cap - 2u));

        const auto readRing = [&] (const std::vector<float>& ring, float delay) noexcept
        {
            const float rp = static_cast<float> (writeIdx) - delay;
            const float w = (rp < 0.0f) ? (rp + static_cast<float> (cap)) : rp;
            const auto i0 = static_cast<std::size_t> (w) % cap;
            const auto i1 = (i0 + 1u) % cap;
            return ring[i0] + (w - std::floor (w)) * (ring[i1] - ring[i0]);
        };

        const float cL = readRing (chorusL, delL);
        const float cR = readRing (chorusR, delR);
        writeIdx = (writeIdx + 1u) % cap;

        float outL = dryL + (cL - dryL) * amount * 0.65f;
        float outR = dryR + (cR - dryR) * amount * 0.65f;

        // Mono-safe low end + subtle Side air lift.
        const double mid = 0.5 * static_cast<double> (outL + outR);
        double side = 0.5 * static_cast<double> (outL - outR);

        constexpr double pi = 3.14159265358979323846;
        const float clampedMonoHz = std::clamp (s.bassMonoHz, 40.0f, 400.0f);
        if (std::abs (clampedMonoHz - cachedBassMonoHz) > 0.25f)
        {
            const double fc = std::min (static_cast<double> (clampedMonoHz), sampleRate * 0.40);
            cachedBassMonoG = std::tan (pi * fc / sampleRate);
            cachedBassMonoHz = clampedMonoHz;
        }
        const double g = cachedBassMonoG;

        double d1 = 0.0, sHpTmp = 0.0, sHp = 0.0;
        sHp1.process (side, g, d1, sHpTmp);
        sHp2.process (sHpTmp, g, d1, sHp);
        const double midAp = mAp.processAllpass (mid, g);

        float sideF = static_cast<float> (sHp);
        airLpState += airLpAlpha * (sideF - airLpState);
        if (std::abs (airLpState) < 1.0e-18f) airLpState = 0.0f;
        const float sideAir = sideF - airLpState;
        const float airMul = j37math::fastDbToGain (std::clamp (s.airGainDb, 0.0f, 6.0f) * amount);
        sideF = airLpState + sideAir * airMul;

        left = static_cast<float> (midAp) + sideF;
        right = static_cast<float> (midAp) - sideF;
    }

private:
    struct Bw2Svf
    {
        double s1 = 0.0, s2 = 0.0;
        void reset() noexcept { s1 = 0.0; s2 = 0.0; }
        void process (double x, double g, double& lp, double& hp) noexcept
        {
            constexpr double k = 1.4142135623730950488;
            const double a1 = 1.0 / (1.0 + g * (g + k));
            const double a2 = g * a1;
            const double a3 = g * a2;
            const double v3 = x - s2;
            const double v1 = a1 * s1 + a2 * v3;
            const double v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0 * v1 - s1;
            s2 = 2.0 * v2 - s2;
            if (! std::isfinite (s1) || std::abs (s1) < 1.0e-20) s1 = 0.0;
            if (! std::isfinite (s2) || std::abs (s2) < 1.0e-20) s2 = 0.0;
            lp = v2;
            hp = x - k * v1 - v2;
        }
        double processAllpass (double x, double g) noexcept
        {
            constexpr double k = 1.4142135623730950488;
            const double a1 = 1.0 / (1.0 + g * (g + k));
            const double a2 = g * a1;
            const double a3 = g * a2;
            const double v3 = x - s2;
            const double v1 = a1 * s1 + a2 * v3;
            const double v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0 * v1 - s1;
            s2 = 2.0 * v2 - s2;
            if (! std::isfinite (s1) || std::abs (s1) < 1.0e-20) s1 = 0.0;
            if (! std::isfinite (s2) || std::abs (s2) < 1.0e-20) s2 = 0.0;
            return x - 2.0 * k * v1;
        }
    };

    double sampleRate = 48000.0;
    RealtimePitchShifter shiftL;
    RealtimePitchShifter shiftR;
    std::vector<float> chorusL;
    std::vector<float> chorusR;
    std::size_t writeIdx = 0u;
    float lfoPhase = 0.0f;
    float airLpState = 0.0f;
    float airLpAlpha = 0.25f;
    float cachedBassMonoHz = -1.0f;
    double cachedBassMonoG = 0.01;
    Bw2Svf sLp1, sLp2, sHp1, sHp2, mAp;
};

} // namespace j37dsp
