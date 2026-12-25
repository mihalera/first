// =============================================================================
//  The transient designer: attack and sustain shaping on the finished signal.
//
//  Measured on signal by tests/dsp/subfund_test.cpp, which includes this header
//  rather than a copy cut out of PluginProcessor.h. The conventions of
//  Source/DSP/ are stated in J37Math.h.
// =============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

//==============================================================================
/**
    TransientShaper - attack and sustain shaping, the studio's transient designer.

    This is a DIFFERENT mechanism from every other stage in the plugin, and the
    distinction is the whole reason it earns a place beside the saturators. A
    saturation curve is memoryless-and-monotone: it looks at the instant's level
    and bends it. A transient shaper looks at the signal's ENVELOPE - the fast
    and slow views of its level - and changes how the signal's own amplitude
    moves over time. It can make a drum hit sharper without adding a harmonic,
    and soften a pick without removing one; nothing else in the chain can do
    that, because everything else operates on the waveform rather than on its
    envelope.

    The mechanism is two envelope followers on the same signal, one fast and one
    slow, and the difference between them is the transient: on a rising edge the
    fast follower runs ahead of the slow one (a positive difference), and on a
    decaying tail it falls behind (a negative one). Two independent controls
    scale those two halves of the difference:

      ATTACK  > 0 boosts the leading edge of each event (punch, snap, click);
              < 0 softens it (rounder, less percussive).
      SUSTAIN > 0 lifts what follows the edge (body, ring, room);
              < 0 shortens it (tighter, more staccato).

    The applied gain is DETECTOR-DRIVEN, not signal-multiplied: it is derived
    from the envelope difference and then smoothed, so the effect is a slow, gain
    like ride on the envelope rather than a waveshaper, and it adds no harmonics
    of its own. That is what makes it usable AFTER the tape stage - a shaper here
    would re-distort the signal the machine just coloured, whereas an envelope
    shaper only moves its level, so the tape's character survives intact.

    Single-instance-per-channel: it carries signal-dependent envelope state, and
    a shared instance would make the right channel's punch depend on the left's.
    Discrete single-sample state only - no allocation, no lookahead - so it stays
    realtime-safe on the audio thread.
*/
struct TransientShaper
{
    // -----------------------------------------------------------------------
    //  Envelope state. `fastEnvelope` tracks the waveform's own instantaneous
    //  magnitude; `slowEnvelope` averages it over the detector's slow window.
    //  The slow one is the reference the fast one is compared against, so the
    //  DIFFERENCE between them is what the two controls act on.
    // -----------------------------------------------------------------------
    float fastEnvelope = 0.0f;
    float slowEnvelope = 0.0f;

    // The smoothed gain the stage applied last sample. It is smoothed so a step
    // in the detector cannot become a step in the waveform - the same discipline
    // every other gain in the chain follows, and the reason this stage does not
    // click when TWO controls are swept at once.
    float appliedGain = 1.0f;

    /** The per-channel state a rate change or a bypass has to let go of. */
    void reset() noexcept
    {
        fastEnvelope = 0.0f;
        slowEnvelope = 0.0f;
        appliedGain = 1.0f;
    }

    /**
        One sample through the shaper.

        `attackAmount` and `sustainAmount` are -1..1: negative softens or shortens,
        positive sharpens or lifts. `fastCoefficient` and `slowCoefficient` are
        the two detector poles, built per block from the engine rate; `gainCoefficient`
        smooths the applied gain. All three are block-rate constants so the loop
        does no exp() work of its own.

        At both amounts zero this returns the input unchanged, bit for bit - the
        envelopes still run, so turning the control back up does not restart them
        from rest, but the gain stays exactly 1 and the stage is transparent.
    */
    float process (float x, float attackAmount, float sustainAmount,
                   float fastCoefficient, float slowCoefficient,
                   float gainCoefficient) noexcept
    {
        // A non-finite frame is not a transient, and the two followers below have
        // no way back from one: `envelope += (magnitude - envelope) * pole` is NaN
        // for every sample after a NaN has landed in it, so a single bad frame used
        // to leave the stage shaping NOTHING for the rest of the session - silently,
        // because the gain stays bounded and the audio still passes. The frame is
        // dropped and the state left exactly where it was, so the next real sample
        // resumes the detector it had rather than restarting it.
        if (! std::isfinite (x))
            return 0.0f;

        const float magnitude = std::abs (x);

        // Both followers share the same 4:1 attack/release asymmetry ratio so
        // stationary zero-transient audio settles to fastEnvelope == slowEnvelope
        // (zero DC bias in the transient signal) while keeping release times true.
        const float fastPole = magnitude > fastEnvelope ? std::min (1.0f, fastCoefficient * 4.0f)
                                                        : fastCoefficient;
        const float slowPole = magnitude > slowEnvelope ? std::min (1.0f, slowCoefficient * 4.0f)
                                                        : slowCoefficient;
        fastEnvelope += (magnitude - fastEnvelope) * fastPole;
        slowEnvelope += (magnitude - slowEnvelope) * slowPole;
        if (std::abs (fastEnvelope) < 1.0e-18f) fastEnvelope = 0.0f;
        if (std::abs (slowEnvelope) < 1.0e-18f) slowEnvelope = 0.0f;

        // The transient: positive while an edge is rising, negative on the tail.
        // Normalised by the slow envelope (floored so a silent passage does not
        // divide by nothing) so the reading is a RATIO of the event to the
        // programme, not an absolute level - a quiet hi-hat and a loud snare
        // produce the same number, which is what makes the control usable.
        const float reference = juce::jmax (slowEnvelope, 1.0e-6f);
        const float transient = (fastEnvelope - slowEnvelope) / reference;

        // The two halves are shaped independently. `jmax`/`jmin` split the
        // signed transient into its positive (attack) and negative (sustain)
        // parts, so ATTACK never touches a decay and SUSTAIN never touches an
        // edge - which is what makes the two controls mean what their names say.
        const float attackPart = juce::jmax (0.0f, transient);
        const float sustainPart = juce::jmin (0.0f, transient);

        // A bounded gain: +/-1 on either control is at most about 3x/+10 dB of
        // lift and about a quarter of the original on a full cut, so the stage
        // can be dramatic without ever being able to invert or blow up the
        // signal. The clamp is the safety net the whole chain relies on.
        //
        // The two halves are ADDED and SUBTRACTED, and the asymmetry is the whole
        // of it. `attackPart` is the positive half of the transient and
        // `sustainPart` the negative one, so adding the second with its own sign
        // means SUSTAIN +1 shrinks the tail - the control named for the thing it
        // does, doing its exact opposite. Subtracting a term that is already
        // negative is what makes the name true: +1 lifts what follows the edge,
        // -1 shortens it. ATTACK needs no correction, because its part is the
        // positive one and positive is the direction +1 is meant to push.
        const float shaping = 1.0f
                            + attackPart * attackAmount * 2.0f
                            - sustainPart * sustainAmount * 2.0f;
        const float target = juce::jlimit (0.25f, 4.0f, shaping);

        appliedGain += (target - appliedGain) * gainCoefficient;
        return x * appliedGain;
    }
};

//==============================================================================
/** Upgraded stereo transient shaper with linked/dual detection (stereoLink01),
    dynamic lookahead (0-5 ms), TPT 1-pole sidechain HPF, and optional 2/3-band
    double-precision Linkwitz-Riley 4th-order split (phase-matched allpass on
    the 3-band high path so neutral sum stays flat within <= 0.01 dB). */
class StereoTransientShaper
{
public:
    struct Settings
    {
        float attack = 0.0f;
        float sustain = 0.0f;
        std::array<float, 3> bandAttack { 0.0f, 0.0f, 0.0f };
        std::array<float, 3> bandSustain { 0.0f, 0.0f, 0.0f };
        int bandCount = 1; // 1, 2, or 3
        float lowSplitHz = 250.0f;
        float highSplitHz = 3500.0f;
        float stereoLink01 = 1.0f;
        float lookaheadMs = 0.0f;
        float scHpfHz = 0.0f;
        float fastMs = 5.0f;
        float slowMs = 80.0f;
        float gainSmoothMs = 4.0f;
    };

    struct BlockCoeffs
    {
        float fastAlpha = 0.004f;
        float slowAlpha = 0.00025f;
        float gainAlpha = 0.005f;
        float scHpfG = 0.0f;
        bool scHpfEnabled = false;
        double lowSplitG = 0.0;
        double highSplitG = 0.0;
        int lookaheadSamples = 0;
    };

    static constexpr std::size_t minLookaheadCapacity = 2048;

    static std::size_t requiredCapacityFor (double sr) noexcept
    {
        const double rate = std::max (8000.0, sr);
        return std::max (minLookaheadCapacity,
                         static_cast<std::size_t> (std::ceil (rate * 0.0055)) + 16u);
    }

    static int lookaheadSamplesFor (double sr, float lookaheadMs) noexcept
    {
        const double rate = std::max (8000.0, sr);
        const double lookSec = static_cast<double> (std::clamp (lookaheadMs, 0.0f, 5.0f)) * 0.001;
        const int maxLag = static_cast<int> (requiredCapacityFor (rate)) - 2;
        return std::clamp (static_cast<int> (std::lround (lookSec * rate)), 0, maxLag);
    }

    StereoTransientShaper()
    {
        prepare (48000.0);
    }

    void prepare (double sr)
    {
        sampleRate = std::max (8000.0, sr);
        const std::size_t cap = requiredCapacityFor (sampleRate);
        delayL.assign (cap, 0.0f);
        delayR.assign (cap, 0.0f);
        reset();
    }

    std::size_t getBufferCapacity() const noexcept { return delayL.size(); }

    void reset() noexcept
    {
        std::fill (delayL.begin(), delayL.end(), 0.0f);
        std::fill (delayR.begin(), delayR.end(), 0.0f);
        writeIdx = 0;
        scHpfState = { 0.0f, 0.0f };
        for (auto& b : bands)
            b.reset();
        for (auto& c : crossovers)
            c.reset();
    }

    static BlockCoeffs computeBlockCoeffs (double sr, const Settings& s) noexcept
    {
        constexpr double pi = 3.14159265358979323846;
        const double rate = std::max (8000.0, sr);
        const float rateF = static_cast<float> (rate);

        BlockCoeffs c;
        c.fastAlpha = onePoleAlpha (rateF, std::max (0.1f, s.fastMs) * 0.001f);
        c.slowAlpha = onePoleAlpha (rateF, std::max (1.0f, s.slowMs) * 0.001f);
        c.gainAlpha = onePoleAlpha (rateF, std::max (0.1f, s.gainSmoothMs) * 0.001f);
        c.lookaheadSamples = lookaheadSamplesFor (rate, s.lookaheadMs);

        if (s.scHpfHz >= 20.0f)
        {
            const double fc = std::min (static_cast<double> (std::clamp (s.scHpfHz, 20.0f, 500.0f)),
                                        rate * 0.40);
            c.scHpfG = static_cast<float> (std::tan (pi * fc / rate));
            c.scHpfEnabled = true;
        }

        const double lowFc = std::min (static_cast<double> (std::clamp (s.lowSplitHz, 40.0f, 2000.0f)),
                                       rate * 0.40);
        const double highFc = std::min (
            std::max (lowFc * 1.5, static_cast<double> (std::clamp (s.highSplitHz, 500.0f, 16000.0f))),
            rate * 0.42);
        c.lowSplitG = std::tan (pi * lowFc / rate);
        c.highSplitG = std::tan (pi * highFc / rate);
        return c;
    }

    void processFrame (float& left, float& right, int numChannels,
                       const Settings& s, const BlockCoeffs& c) noexcept
    {
        const float inL = std::isfinite (left) ? left : 0.0f;
        const float inR = (numChannels >= 2) ? (std::isfinite (right) ? right : 0.0f) : inL;

        const std::size_t cap = delayL.size();
        if (cap < 4u)
            return;

        delayL[writeIdx] = inL;
        delayR[writeIdx] = inR;
        const std::size_t lag = static_cast<std::size_t> (
            std::clamp (c.lookaheadSamples, 0, static_cast<int> (cap) - 2));
        const std::size_t readIdx = (writeIdx + cap - lag) % cap;
        const float delL = delayL[readIdx];
        const float delR = delayR[readIdx];
        writeIdx = (writeIdx + 1u) % cap;

        const float link = std::clamp (s.stereoLink01, 0.0f, 1.0f);
        const int numBands = std::clamp (s.bandCount, 1, 3);

        if (numBands == 1)
        {
            float detL = inL;
            float detR = inR;
            if (c.scHpfEnabled)
            {
                detL = processOnePoleHpf (detL, c.scHpfG, scHpfState[0]);
                detR = (numChannels >= 2)
                           ? processOnePoleHpf (detR, c.scHpfG, scHpfState[1])
                           : detL;
            }
            float outL = delL;
            float outR = delR;
            bands[0].process (detL, detR, outL, outR, numChannels,
                              s.attack, s.sustain, link, c);
            left = outL;
            if (numChannels >= 2)
                right = outR;
            return;
        }

        // 2- or 3-band double-precision LR4 split on delayed audio.
        double loL = 0.0, hiL = 0.0, loR = 0.0, hiR = 0.0;
        crossovers[0].splitLr4 (static_cast<double> (delL), c.lowSplitG, loL, hiL);
        if (numChannels >= 2)
            crossovers[1].splitLr4 (static_cast<double> (delR), c.lowSplitG, loR, hiR);
        else
        {
            loR = loL;
            hiR = hiL;
        }

        if (numBands == 2)
        {
            float b0L = static_cast<float> (loL), b0R = static_cast<float> (loR);
            float b1L = static_cast<float> (hiL), b1R = static_cast<float> (hiR);
            bands[0].process (b0L, b0R, b0L, b0R, numChannels,
                              s.bandAttack[0], s.bandSustain[0], link, c);
            bands[1].process (b1L, b1R, b1L, b1R, numChannels,
                              s.bandAttack[1], s.bandSustain[1], link, c);
            left = b0L + b1L;
            if (numChannels >= 2)
                right = b0R + b1R;
            return;
        }

        // 3-band LR4: phase-match the low band with an allpass at highSplitG so
        // low + mid + high sum flat to within <= 0.01 dB.
        double midL = 0.0, highL = 0.0, midR = 0.0, highR = 0.0;
        crossovers[0].splitLr4High (hiL, c.highSplitG, midL, highL);
        const double loApL = crossovers[0].allpassLr4 (loL, c.highSplitG);

        double loApR = loApL;
        if (numChannels >= 2)
        {
            crossovers[1].splitLr4High (hiR, c.highSplitG, midR, highR);
            loApR = crossovers[1].allpassLr4 (loR, c.highSplitG);
        }
        else
        {
            midR = midL;
            highR = highL;
        }

        float b0L = static_cast<float> (loApL), b0R = static_cast<float> (loApR);
        float b1L = static_cast<float> (midL),  b1R = static_cast<float> (midR);
        float b2L = static_cast<float> (highL), b2R = static_cast<float> (highR);

        bands[0].process (b0L, b0R, b0L, b0R, numChannels,
                          s.bandAttack[0], s.bandSustain[0], link, c);
        bands[1].process (b1L, b1R, b1L, b1R, numChannels,
                          s.bandAttack[1], s.bandSustain[1], link, c);
        bands[2].process (b2L, b2R, b2L, b2R, numChannels,
                          s.bandAttack[2], s.bandSustain[2], link, c);

        left = b0L + b1L + b2L;
        if (numChannels >= 2)
            right = b0R + b1R + b2R;
    }

private:
    static float onePoleAlpha (float sr, float seconds) noexcept
    {
        const float s = std::max (1.0e-5f, seconds);
        return std::clamp (1.0f - std::exp (-1.0f / (sr * s)), 0.0f, 1.0f);
    }

    static float processOnePoleHpf (float x, float g, float& state) noexcept
    {
        const float v = (x - state) * (g / (1.0f + g));
        const float lp = v + state;
        state = lp + v;
        if (! std::isfinite (state) || std::abs (state) < 1.0e-18f)
            state = 0.0f;
        return x - lp;
    }

    struct BandState
    {
        std::array<float, 2> fastEnv { 0.0f, 0.0f };
        std::array<float, 2> slowEnv { 0.0f, 0.0f };
        std::array<float, 2> appliedGain { 1.0f, 1.0f };

        void reset() noexcept
        {
            fastEnv = { 0.0f, 0.0f };
            slowEnv = { 0.0f, 0.0f };
            appliedGain = { 1.0f, 1.0f };
        }

        float updateGain (std::size_t ch, float mag, float attackAmt, float sustainAmt,
                          const BlockCoeffs& c) noexcept
        {
            const float fastPole = (mag > fastEnv[ch]) ? std::min (1.0f, c.fastAlpha * 4.0f)
                                                       : c.fastAlpha;
            const float slowPole = (mag > slowEnv[ch]) ? std::min (1.0f, c.slowAlpha * 4.0f)
                                                       : c.slowAlpha;
            fastEnv[ch] += (mag - fastEnv[ch]) * fastPole;
            slowEnv[ch] += (mag - slowEnv[ch]) * slowPole;
            if (! std::isfinite (fastEnv[ch]) || std::abs (fastEnv[ch]) < 1.0e-18f)
                fastEnv[ch] = 0.0f;
            if (! std::isfinite (slowEnv[ch]) || std::abs (slowEnv[ch]) < 1.0e-18f)
                slowEnv[ch] = 0.0f;

            const float ref = std::max (slowEnv[ch], 1.0e-6f);
            const float trans = (fastEnv[ch] - slowEnv[ch]) / ref;
            const float attPart = std::max (0.0f, trans);
            const float susPart = std::min (0.0f, trans);
            const float shaping = 1.0f + attPart * attackAmt * 2.0f - susPart * sustainAmt * 2.0f;
            const float target = std::clamp (shaping, 0.25f, 4.0f);

            appliedGain[ch] += (target - appliedGain[ch]) * c.gainAlpha;
            if (! std::isfinite (appliedGain[ch]))
                appliedGain[ch] = 1.0f;
            return appliedGain[ch];
        }

        void process (float detL, float detR, float& outL, float& outR, int numChannels,
                      float attackAmt, float sustainAmt, float link,
                      const BlockCoeffs& c) noexcept
        {
            const float magL = std::abs (detL);
            const float magR = (numChannels >= 2) ? std::abs (detR) : magL;
            const float maxMag = std::max (magL, magR);
            const float dL = magL + link * (maxMag - magL);
            const float dR = magR + link * (maxMag - magR);

            const float gL = updateGain (0, dL, attackAmt, sustainAmt, c);
            const float gR = (numChannels >= 2)
                                 ? updateGain (1, dR, attackAmt, sustainAmt, c)
                                 : gL;
            const float gLink = std::min (gL, gR);
            const float fL = gL + link * (gLink - gL);
            const float fR = gR + link * (gLink - gR);

            outL *= fL;
            if (numChannels >= 2)
                outR *= fR;
        }
    };

    struct Bw2Svf
    {
        double s1 = 0.0;
        double s2 = 0.0;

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

    struct ChannelCrossovers
    {
        Bw2Svf lp1a, lp1b, hp1a, hp1b;
        Bw2Svf lp2a, lp2b, hp2a, hp2b;
        Bw2Svf ap;

        void reset() noexcept
        {
            lp1a.reset(); lp1b.reset(); hp1a.reset(); hp1b.reset();
            lp2a.reset(); lp2b.reset(); hp2a.reset(); hp2b.reset();
            ap.reset();
        }

        void splitLr4 (double x, double g, double& lo, double& hi) noexcept
        {
            double l1 = 0.0, dummy = 0.0, h1 = 0.0;
            lp1a.process (x, g, l1, dummy);
            lp1b.process (l1, g, lo, dummy);
            hp1a.process (x, g, dummy, h1);
            hp1b.process (h1, g, dummy, hi);
        }

        void splitLr4High (double x, double g, double& lo, double& hi) noexcept
        {
            double l1 = 0.0, dummy = 0.0, h1 = 0.0;
            lp2a.process (x, g, l1, dummy);
            lp2b.process (l1, g, lo, dummy);
            hp2a.process (x, g, dummy, h1);
            hp2b.process (h1, g, dummy, hi);
        }

        double allpassLr4 (double x, double g) noexcept
        {
            return ap.processAllpass (x, g);
        }
    };

    double sampleRate = 48000.0;
    std::vector<float> delayL;
    std::vector<float> delayR;
    std::size_t writeIdx = 0;
    std::array<float, 2> scHpfState { 0.0f, 0.0f };
    std::array<BandState, 3> bands {};
    std::array<ChannelCrossovers, 2> crossovers {};
};
