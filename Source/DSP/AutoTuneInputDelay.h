// =============================================================================
//  The delay that lines the corrector's audio up with the reading it is
//  corrected by.
//
//  Autotune computes a ratio from a reading of the note and applies that ratio
//  to the audio arriving NOW. The reading does not describe the audio arriving
//  now: it describes a window that ended about half a detector window plus half
//  a refresh interval ago (PitchTracker: a 42.7 ms window, one analysis every
//  21.3 ms, at the decimated rate). So the stage corrects the current sample
//  towards a target measured from a sample tens of milliseconds OLDER, and what
//  comes out is
//
//      out(t) = in(t) + (target - in(t - tau))
//
//  which is the input plus its own delayed negative. On a steady note both
//  terms are constants and the result is right. On a note whose pitch MOVES -
//  vibrato, a trill, a fast slide - the two terms disagree by the motion across
//  tau, and the disagreement is heard as the movement being AMPLIFIED: a +-30
//  cent vibrato at 5.5 Hz came out 94 cents peak to peak through the shipping
//  plugin (measured through processBlock, see tests/pitch).
//
//  The fix is not a filter. It is to apply the ratio to the audio the reading
//  was taken from: delay the frame by the detector's group delay before the
//  shifter sees it, so the ratio and the sample it lands on describe the same
//  instant. Then out(t) = in(t - tau) * target / in(t - tau) = target while the
//  gate is open, and the vibrato is corrected rather than magnified. Measured
//  through the same processBlock harness the 5.5 Hz figure falls from 94 to 54
//  cents peak to peak, and 8 Hz from 102 to 68, with the static note and the
//  glissando unchanged apart from the delay itself.
//
//  The delay is REAL latency and the plugin reports it: a corrector that
//  silently added 32 ms would put every other track in the session early, which
//  is a worse defect than the one being fixed. It is reported only while TUNE
//  AMOUNT is above zero, like the corrector's own lookahead, so a session that
//  does not use the stage still pays nothing.
//
//  The conventions of Source/DSP/ are stated in J37Math.h: this header includes
//  what it needs and names nothing of JUCE, so a harness can compile it against
//  a shim with no JUCE on its include path.
// =============================================================================
#pragma once

#include "PitchTracker.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

//==============================================================================
/**
    A fixed frame delay whose length is the pitch detector's group delay.

    One ring per channel, each exactly `delayFrames + 1` long, so the read and
    write cursors can never be the same cell. prepare() is the only allocating
    call; process() is a store, an index and a load.
*/
class AutoTuneInputDelay
{
public:
    static constexpr int maxChannels = 2;

    /** The detector's group delay in seconds, for a tracker analysing at
        `analysisRateHz`.

        Two halves, both derived from the tracker's own constants rather than
        written in twice:

          * where the ESTIMATE sits inside the analysis window. It is not the
            window's centre. YIN's difference function compares the older
            `differenceSize` frames of the window against the frames `tau`
            later, so the evidence it chooses on is centred about half a
            difference span before the window's END - `analysisSize -
            differenceSize / 2` frames back - rather than half a window
            (`analysisSize / 2`, which is what this used to say);
          * half a refresh interval, the average staleness of a reading held
            between analyses.

        The difference is not academic. Measured on a 5.5 Hz vibrato, the lag
        between the detector's reading and the pitch it describes is 41.5 ms at
        44.1 kHz (11025 Hz analysis) and 41.0 ms at 12000 Hz. Both halves of the
        window are stated in SECONDS, so this delay is the same 42.7 ms at every
        rate - 470 analysis frames at 44.1 kHz, 512 at 12 kHz, 538 at 88.2 kHz -
        rather than 46.4 ms at 44.1 kHz and 40.6 at 88.2 kHz, which is what a
        fixed 512-frame window and 256-frame refresh gave when the decimation
        moved the analysis rate. The old `0.5 * (window + refresh)` returned 384,
        so the corrector's audio was delayed 25 % less than the reading was
        stale: the ratio landed on audio the reading had already left, and the
        vibrato came out about twice as big as the delay accounts for (a +-30
        cent vibrato at 5.5 Hz measured 61.7 cents peak to peak at 44.1 kHz and
        45.4 at 48 kHz, where a correct alignment reads 47 and 24).
    */
    static double detectorDelaySeconds (float analysisRateHz) noexcept
    {
        if (! (analysisRateHz > 0.0f))
            return 0.0;

        const auto window = static_cast<double> (PitchTracker::analysisFramesFor (analysisRateHz));
        const auto refresh = static_cast<double> (PitchTracker::refreshFramesFor (analysisRateHz));
        const auto difference = window - refresh;
        return (window - 0.5 * difference + 0.5 * refresh) / static_cast<double> (analysisRateHz);
    }

    /** Prepares the rings for a rate and a channel count. Allocates - so this is
        a prepareToPlay call, never an audio-thread one. */
    void prepare (double sampleRate, int channels, double delaySeconds)
    {
        const auto rate = sampleRate > 1.0 ? sampleRate : 48000.0;
        activeChannels = std::max (1, std::min (maxChannels, channels));
        delayFrames = std::max (1, static_cast<int> (
                                       std::lround (std::max (0.0, delaySeconds) * rate)));

        for (auto& ring : rings)
            ring.assign (static_cast<std::size_t> (delayFrames) + 1, 0.0f);

        write.fill (0);
    }

    void reset() noexcept
    {
        for (auto& ring : rings)
            std::fill (ring.begin(), ring.end(), 0.0f);

        write.fill (0);
    }

    bool isPrepared() const noexcept { return delayFrames > 0; }

    /** The sample `framesAgo` frames before the newest one written, interpolated
        between the two nearest cells. A read accessor for priming another ring
        (primeFrom below): it advances nothing and writes nothing. */
    float sampleAgo (int channel, double framesAgo) const noexcept
    {
        if (channel < 0 || channel >= activeChannels)
            return 0.0f;

        const auto& ring = rings[static_cast<std::size_t> (channel)];
        const auto size = static_cast<int> (ring.size());
        const auto span = static_cast<double> (size);

        // write[] is the cell the NEXT store goes to, so write - 1 is age zero.
        auto position = static_cast<double> (write[static_cast<std::size_t> (channel)])
                        - 1.0 - framesAgo;
        position -= std::floor (position / span) * span;

        const auto index = static_cast<int> (position);
        const auto fraction = position - static_cast<double> (index);
        const auto next = (index + 1) % size;

        return static_cast<float> (static_cast<double> (ring[static_cast<std::size_t> (index)]) * (1.0 - fraction)
                                   + static_cast<double> (ring[static_cast<std::size_t> (next)]) * fraction);
    }

    /** Fills this ring with another one's history, resampled in time.

        A factor change selects a different slot, and its ring starts empty - so
        the corrector is handed a detector window of zeros and the stage goes
        silent for one window (measured through processBlock: 33-37 ms of dropout
        at every switch, on material that never stopped). The two rings hold the
        same SPAN of history at different rates, so copying one into the other is
        a time resample, not a scale: at age a in frames of this ring the value is
        the other ring's sample at age a * (other.frames / this.frames).

        Allocation-free and O(delayFrames) - a hair under a millisecond even at
        the 8x engine rate - so it is safe in the audio callback that a host's
        OVERSAMPLING automation arrives on.
    */
    void primeFrom (const AutoTuneInputDelay& other, int channels) noexcept
    {
        if (delayFrames <= 0 || other.delayFrames <= 0)
        {
            reset();
            return;
        }

        const auto copyChannels = std::max (1, std::min (activeChannels,
                                                          std::min (channels, other.activeChannels)));
        const auto ratio = static_cast<double> (other.delayFrames)
                           / static_cast<double> (delayFrames);

        for (int channel = 0; channel < static_cast<int> (rings.size()); ++channel)
        {
            auto& ring = rings[static_cast<std::size_t> (channel)];

            if (channel >= copyChannels)
            {
                std::fill (ring.begin(), ring.end(), 0.0f);
                write[static_cast<std::size_t> (channel)] = 0;
                continue;
            }

            //  Cell j (j >= 1) is the sample that will be read `delayFrames`
            //  frames from now, i.e. the one from delayFrames - j + 1 frames ago.
            //  Cell 0 is the OLDEST sample: the cursor reaches it last, after
            //  delayFrames calls, which is exactly when it is due.
            for (int j = 1; j <= delayFrames; ++j)
            {
                const auto age = static_cast<double> (delayFrames - j + 1);
                ring[static_cast<std::size_t> (j)] = other.sampleAgo (channel, age * ratio);
            }

            ring[0] = other.sampleAgo (channel, static_cast<double> (delayFrames) * ratio);
            write[static_cast<std::size_t> (channel)] = 0;
        }
    }

    /** The delay in frames of the rate this was prepared at. The plugin adds it
        to the latency it reports while the stage is engaged. */
    int frames() const noexcept { return delayFrames; }

    /** One frame in, the same frame `frames()` earlier out. A channel outside the
        prepared set passes through untouched, so a caller that hands a mono frame
        to a prepared stereo delay does not read a stale second ring. */
    float process (int channel, float input) noexcept
    {
        if (delayFrames <= 0 || channel < 0 || channel >= activeChannels)
            return input;

        const auto index = static_cast<std::size_t> (channel);
        auto& ring = rings[index];
        const auto size = static_cast<int> (ring.size());
        const auto cursor = write[index];

        ring[static_cast<std::size_t> (cursor)] = std::isfinite (input) ? input : 0.0f;

        auto read = cursor - delayFrames;
        if (read < 0)
            read += size;

        const auto delayed = ring[static_cast<std::size_t> (read)];

        write[index] = (cursor + 1) % size;
        return delayed;
    }

private:
    std::array<std::vector<float>, maxChannels> rings;
    std::array<int, maxChannels> write { 0, 0 };
    int activeChannels = 1;
    int delayFrames = 0;
};
