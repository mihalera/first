// =============================================================================
//  Frame-synchronized clock for the LO-FI sample-and-hold stage.
// =============================================================================
#pragma once
#include <algorithm>
#include <cmath>

struct LofiHoldClock
{
    bool beginFrame (int holdFrames) noexcept
    {
        if (--countdown > 0)
            return false;

        countdown = std::max (1, holdFrames);
        return true;
    }

    void reset() noexcept { countdown = 0; }

    /** The hold the LO-FI mode means, for an engine running at `engineRate`.
        The mode's reduction is four samples at 48 kHz - 83 microseconds, an
        11 kHz hold rate - and that is a TIME, not a sample count. A fixed four
        was measured to change the mode with the engine rate: at a 48 kHz
        session the aliasing the mode is named for sat 17.6 dB below the tone,
        and with oversampling at 8x it was 71.6 dB down - the grit was gone and
        only the 3.2 kHz band limit was left. At 1x and 48 kHz this returns 4,
        so the reference render is untouched. */
    static int samplesForEngineRate (float engineRate) noexcept
    {
        const auto rate = engineRate > 1.0f ? engineRate : 48000.0f;
        return std::max (1, static_cast<int> (std::lround (4.0 * rate / 48000.0)));
    }

private:
    int countdown = 0;
};
