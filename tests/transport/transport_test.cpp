// =============================================================================
//  Regression harness for the TRANSPORT: STOP, PLAY, START and SPINDOWN.
//
//  What is checked here is the GESTURE: what each key does to the machine, how
//  long it takes, and what the platter speed is while it does it - because the
//  gestures cannot be read out of the source. The machine as compiled looks
//  reasonable either way, and two defects were reported against it that were
//  invisible there:
//
//    1. STOP only made the machine QUIETER. Its ramp was a one-pole whose
//       coefficient was built from a number that read like a duration, so the
//       platter approached rest asymptotically, never actually arrived, and the
//       machine's output - which is gated by the platter - stayed audible.
//    2. The gestures did not follow the deck. TAPE SPEED, VINYL SPEED and the
//       session's tempo all moved what the machine SOUNDS like and none of them
//       moved what it DOES, so a 78 rpm platter ran down exactly like a 33 and a
//       30 ips deck came up exactly as fast as a 7.5.
//
//  A third reading is checked as an absence: START is a SPIN-UP and never a
//  brake. It was briefly made to re-cue (a short brake, then the spin-up) so that
//  the key would do something on a machine that was already running, and a key
//  that stops the deck before starting it is a different gesture wearing START's
//  name.
//
//  A fourth reading is the deck's answer to the HOST: START pressed on a DAW whose
//  transport is parked ARMS the key - the machine winds down and waits, and the
//  spin-up happens as the DAW rolls rather than a second and a half before it - so
//  a take starts with the machine engaging instead of with a pause's worth of
//  already-spent spin-up.
//
//  All of it is a property of the gesture over time, so it is checked by driving
//  the real rig frame by frame and watching `platter()` - the one number the
//  engine follows, and the multiplier on the machine's output. The struct is cut
//  verbatim out of Source/PluginProcessor.h by tests/transport/extract.py and
//  #included below, so this harness cannot drift from what the plugin compiles.
//
//  What a harness like this canNOT see: the JUCE half (the parameter, the host
//  notification, the panel's buttons). Those are checked by the build. What it
//  can see is everything that was wrong.
// =============================================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

#include "extracted_transport.inc"

#include "DSP/AntiPhaseDetector.h"
#include "DSP/RepitchStage.h"
#include "DSP/StereoWidth.h"
#include "DSP/TapeSaturationDrive.h"
#include "DSP/TapeTransportFrame.h"
#include "DSP/TrackBleed.h"

namespace
{
constexpr double kRate = 48000.0;

/** Adding one to a float many times drifts; the ramps are compared with this. */
constexpr float kEpsilon = 1.0e-4f;

int failures = 0;

void check (bool condition, const std::string& what)
{
    if (! condition)
    {
        std::printf ("  FAIL  %s\n", what.c_str());
        ++failures;
    }
}

std::string seconds (int frames, double rate = kRate)
{
    char text[64];
    std::snprintf (text, sizeof (text), "%d frames (%.3f s)", frames,
                   rate > 0.0 ? frames / rate : 0.0);
    return text;
}

/** A rig plus the bookkeeping a run needs: the rate, how far it has been
    advanced, and the DECK'S OWN SETTINGS the gestures are scaled by - the TAPE
    SPEED choice, the VINYL SPEED choice and the tempo. The defaults are the
    machine every documented duration is stated for (15 ips, 33 rpm, 120 BPM),
    where all three scales are exactly 1. The state constants are spelled out here
    rather than taken from the enum so that a renumbered enum is a compile error
    here, not a silent pass. */
struct Drive
{
    static constexpr int stop  = 0;
    static constexpr int play  = 1;
    static constexpr int start = 2;

    static constexpr int tape15    = 1;
    static constexpr int vinyl33   = 0;
    static constexpr double tempo120 = 120.0;

    TransportRig rig;
    double rate = kRate;
    int frames = 0;
    int tape = tape15;
    int vinyl = vinyl33;
    double tempo = tempo120;

    // What the panel's keys currently say, whether the momentary SPINDOWN is under
    // a finger, and whether the HOST's transport is rolling - the one input to the
    // rig that does not come from the deck. All three are remembered, because a
    // block is re-sent whenever one of them moves (see hostRolls below), which is
    // exactly what a parked DAW does to a machine nobody has touched.
    int state = play;
    bool held = false;
    bool hostRolling = true;

    explicit Drive (int stateToUse, bool heldNow = false, double sampleRate = kRate,
                    int tapeSpeed = tape15, int vinylSpeed = vinyl33,
                    double bpm = tempo120)
    {
        rate = sampleRate;
        tape = tapeSpeed;
        vinyl = vinylSpeed;
        tempo = bpm;
        rig.prepare (sampleRate);
        block (stateToUse, heldNow);
    }

    void block (int stateNow, bool heldNow = false)
    {
        state = stateNow;
        held = heldNow;
        rig.beginBlock (state, held, hostRolling, rate, tape, vinyl, tempo);
    }

    /** The host's transport rolls, or parks. The block is re-sent with whatever the
        keys currently say, because that is what the engine does every block: the
        DAW's state is read afresh and the panel's keys are read afresh beside it. */
    void hostRolls (bool rolling)
    {
        hostRolling = rolling;
        rig.beginBlock (state, held, hostRolling, rate, tape, vinyl, tempo);
    }

    void advance (int count)
    {
        for (int i = 0; i < count; ++i)
        {
            rig.advanceFrame();
            ++frames;
        }
    }

    void advanceSeconds (double value) { advance (static_cast<int> (value * rate)); }

    /** Frames advanced before `done` holds, or -1 if it never did within `limit`
        seconds. Checked before each advance, so a predicate already true costs
        nothing. */
    template <typename Predicate>
    int advanceUntil (double limitSeconds, Predicate done)
    {
        const int limit = static_cast<int> (limitSeconds * rate);

        for (int i = 0; i <= limit; ++i)
        {
            if (done (rig))
                return i;

            rig.advanceFrame();
            ++frames;
        }

        return -1;
    }
};

/** True when `frames` is the number of frames `gestureSeconds` should take.

    The tolerance is 10 ms because the ramps are single-precision: adding a step of
    about 1e-5 to a float near 1.0 rounds on every frame, and over the tens of
    thousands of frames a gesture lasts that accumulates to a millisecond or two
    either side. Which is fine - a gesture is a duration a performer feels, not a
    sample count - but it is not fine to pretend the arithmetic is exact, because
    then the harness fails on its own rounding rather than on the machine. What
    10 ms will not tolerate is a ramp of the wrong SHAPE: the one-pole this
    replaced took roughly 4 s to reach rest from a documented 350 ms, and the
    spin-up "about a second" was a seven-second creep.
*/
bool isGesture (int frames, float gestureSeconds)
{
    const double actual = frames / kRate;
    return frames >= 0 && std::abs (actual - gestureSeconds) <= 0.01;
}

// -----------------------------------------------------------------------------
//  PLAY is the steady state.
// -----------------------------------------------------------------------------
void testPlayIsSteady()
{
    std::printf ("PLAY is a steady state\n");

    Drive drive (Drive::play);
    drive.advanceSeconds (2.0);

    check (std::abs (drive.rig.platter() - 1.0f) < kEpsilon,
           "PLAY leaves the platter at speed");
    check (drive.rig.atSpeed(), "PLAY is at speed, so the level compensator measures it");
    check (drive.rig.state == Drive::play, "PLAY leaves the state where it was put");
    check (drive.rig.takeRequestedState() == -1,
           "PLAY asks the host for nothing - it is already the state");
}

// -----------------------------------------------------------------------------
//  STOP is the report. It has to REACH rest, and it has to STAY there.
// -----------------------------------------------------------------------------
void testStopCoastsToRestAndStays()
{
    std::printf ("STOP coasts to rest, and stays there\n");

    Drive drive (Drive::play);
    drive.advanceSeconds (1.0);
    drive.block (Drive::stop);

    const int coasted = drive.advanceUntil (2.0, [] (const TransportRig& rig)
                                            { return rig.platter() <= 0.0f; });

    check (coasted >= 0, "STOP reaches rest instead of approaching it");
    check (isGesture (coasted, TransportRig::stopCoastSeconds),
           "STOP takes the " + std::to_string (TransportRig::stopCoastSeconds)
               + " s it documents, not a time constant: " + seconds (coasted));
    check (drive.rig.ramp == 0.0f, "the capstan lands on exactly 0, not on 0.0003");
    check (drive.rig.platter() == 0.0f, "the platter is exactly at rest");

    // The engine's output is gated by this number - the MIX crossfade multiplies
    // BOTH its legs by it - so an exactly-zero platter is what makes STOP silence
    // rather than a quieter machine. If this ever drifts off zero, the bug is back.
    drive.advanceSeconds (4.0);
    check (drive.rig.platter() == 0.0f, "STOP leaves the machine at rest: it does not creep back up");
    check (drive.rig.takeRequestedState() == -1, "STOP asks the host for nothing - it IS the state");

    // Held at rest: a stopped machine that is stopped again is still stopped.
    drive.block (Drive::stop);
    drive.advanceSeconds (1.0);
    check (drive.rig.platter() == 0.0f, "STOP on a stopped machine is a no-op, not a second bump");
}

void testStopIsLinearInTime()
{
    std::printf ("the coast is linear in time, so the duration means what it says\n");

    Drive drive (Drive::play);
    drive.advanceSeconds (0.5);
    drive.block (Drive::stop);

    const int half = drive.advanceUntil (2.0, [] (const TransportRig& rig)
                                         { return rig.platter() <= 0.5f; });

    // A one-pole - the shape that shipped, and the shape the doc comment above the
    // durations warns about - reaches half speed after 0.69 time constants and then
    // crawls. A linear ramp reaches it exactly halfway through.
    check (half >= 0 && isGesture (half, TransportRig::stopCoastSeconds * 0.5f),
           "half speed arrives halfway through the coast: " + seconds (half));
}

// -----------------------------------------------------------------------------
//  START on a machine at rest: the engagement gesture.
// -----------------------------------------------------------------------------
void testStartFromRest()
{
    std::printf ("START from rest spins up and settles into PLAY\n");

    Drive drive (Drive::play);
    drive.block (Drive::stop);
    drive.advanceUntil (2.0, [] (const TransportRig& rig) { return rig.platter() <= 0.0f; });
    check (drive.rig.platter() == 0.0f, "the machine is genuinely at rest before START");

    drive.block (Drive::start);

    const int spinUp = drive.advanceUntil (3.0, [] (const TransportRig& rig)
                                          { return rig.platter() >= 1.0f; });

    check (spinUp >= 0, "START brings the platter back to speed");
    check (isGesture (spinUp, TransportRig::startSpinUpSeconds),
           "the spin-up takes the " + std::to_string (TransportRig::startSpinUpSeconds)
               + " s it documents: " + seconds (spinUp));
    check (drive.rig.state == Drive::play, "the state says PLAY once the capstan arrives");
    check (drive.rig.takeRequestedState() == Drive::play,
           "START asks the host to follow it into PLAY");
    check (drive.rig.takeRequestedState() == -1, "that request is taken exactly once");

    // The parameter still reads START until the editor's timer writes the new
    // state back. Those blocks must NOT be read as a fresh press, or the machine
    // re-cues every block and never settles.
    for (int i = 0; i < 400; ++i)
    {
        drive.block (Drive::start);
        drive.advanceSeconds (0.05);
    }

    check (drive.rig.platter() == 1.0f, "a parameter still reading START does not re-cue the machine");
    check (drive.rig.state == Drive::play, "and it does not ask the host again");
    check (drive.rig.takeRequestedState() == -1, "no second request is published");
}

// -----------------------------------------------------------------------------
//  START is a SPIN-UP. It is never a brake, and it is never a no-op the machine
//  can be left sitting in.
// -----------------------------------------------------------------------------
void testStartOnRunningMachine()
{
    std::printf ("START on a running machine engages nothing and settles into PLAY\n");

    Drive drive (Drive::play);
    drive.advanceSeconds (1.0);
    drive.block (Drive::start);

    // The gesture drives the capstan UP, so a machine already at speed has
    // nothing left to do. What must NOT happen is the re-cue this replaced: a
    // short brake to rest and then the spin-up, which turned the key into a
    // different gesture. Nor may the state be left sitting on START.
    float lowest = drive.rig.platter();

    for (int frame = 0; frame < static_cast<int> (0.5 * kRate); ++frame)
    {
        drive.rig.advanceFrame();
        ++drive.frames;
        lowest = std::min (lowest, drive.rig.platter());
    }

    check (drive.rig.platter() == 1.0f, "START leaves a running machine running");
    check (lowest == 1.0f, "and it does not brake it first: there is no re-cue");
    check (drive.rig.state == Drive::play, "the state settles into PLAY, it does not sit on START");
    check (drive.rig.takeRequestedState() == Drive::play, "and that is published to the host");
    check (drive.rig.takeRequestedState() == -1, "exactly once");
}

void testStartCatchesACoast()
{
    std::printf ("START during a STOP coast brings the machine back UP\n");

    Drive drive (Drive::play);
    drive.advanceSeconds (0.5);
    drive.block (Drive::stop);
    drive.advanceSeconds (0.3);

    const float platterAtPress = drive.rig.platter();
    check (platterAtPress > 0.0f && platterAtPress < 1.0f,
           "the test starts mid-coast, with the platter partway down");

    drive.block (Drive::start);

    // From here the platter only goes one way: UP. The time it takes is the
    // distance it has left at the spin-up's own rate, which is what makes the
    // spin-up and the catch the SAME gesture rather than two special cases.
    float lowest = platterAtPress;
    int recovered = -1;

    for (int frame = 0; frame <= static_cast<int> (2.0 * kRate); ++frame)
    {
        if (drive.rig.platter() >= 1.0f)
        {
            recovered = frame;
            break;
        }

        drive.rig.advanceFrame();
        ++drive.frames;
        lowest = std::min (lowest, drive.rig.platter());
    }

    check (recovered >= 0, "START brings the coasting machine back to speed");
    check (lowest >= platterAtPress - kEpsilon,
           "and never brakes on the way: the platter only rises");
    check (std::abs (recovered / kRate - (1.0f - platterAtPress) * TransportRig::startSpinUpSeconds) <= 0.01,
           "it comes back at the spin-up's documented rate: " + seconds (recovered)
               + " from " + std::to_string (platterAtPress) + " platter, against "
               + std::to_string ((1.0f - platterAtPress) * TransportRig::startSpinUpSeconds) + " s");
    check (drive.rig.state == Drive::play, "and the state arrives at PLAY");
    check (drive.rig.takeRequestedState() == Drive::play, "with the host told once");
}

// -----------------------------------------------------------------------------
//  START waits for the HOST.
//
//  A take begins when the DAW rolls, so START pressed on a parked transport is
//  the key being HELD FOR it: the machine winds down to rest and waits, the lit
//  key stays on START, and nothing is published to the host until the DAW moves
//  and the ordinary spin-up runs. The whole gesture is invisible in the source -
//  it is what the machine does over the seconds either side of the host starting
//  - which is why it is checked here rather than read.
// -----------------------------------------------------------------------------
void testStartArmsOnAParkedDaw()
{
    std::printf ("START on a parked DAW arms the key instead of spinning up\n");

    Drive drive (Drive::play);
    drive.hostRolls (false);
    drive.advanceSeconds (1.0);
    check (drive.rig.atSpeed(), "the machine is running when the key is pressed");

    drive.block (Drive::start);

    // The coast to rest is STOP's, because stopping is what is being done to the
    // machine; the reason differs, and that is what the flag carries.
    const int coasted = drive.advanceUntil (2.0, [] (const TransportRig& rig)
                                            { return rig.platter() <= 0.0f; });
    check (coasted >= 0, "the armed machine comes to rest");
    check (isGesture (coasted, TransportRig::stopCoastSeconds),
           "at STOP's own rate, because that is the gesture being performed on it: "
               + seconds (coasted));
    check (drive.rig.armedForHost, "and the key is armed for the host");

    drive.advanceSeconds (5.0);
    check (drive.rig.platter() == 0.0f, "it WAITS there: the arm does not time out");
    check (drive.rig.state == Drive::stop,
           "the machine is at rest, which is what the capstan is doing");
    check (drive.rig.takeRequestedState() == -1,
           "an armed key asks the host for nothing - the parameter already says START");

    // The DAW rolls. The key was never released, so this is the press.
    drive.hostRolls (true);

    const int spinUp = drive.advanceUntil (3.0, [] (const TransportRig& rig)
                                           { return rig.platter() >= 1.0f; });
    check (spinUp >= 0, "the DAW rolling runs the START the key was holding");
    check (isGesture (spinUp, TransportRig::startSpinUpSeconds),
           "and it is the documented spin-up, not a fast catch-up: " + seconds (spinUp));
    check (! drive.rig.armedForHost, "the arm is spent once the machine is up");
    check (drive.rig.state == Drive::play, "and the transport settles on PLAY");
    check (drive.rig.takeRequestedState() == Drive::play,
           "the armed START publishes PLAY like any other START");
}

void testArmedStartResumesWhereTheCoastStopped()
{
    std::printf ("an armed START whose host rolls mid-coast comes back from where it got to\n");

    Drive drive (Drive::play);
    drive.hostRolls (false);
    drive.advanceSeconds (1.0);
    drive.block (Drive::start);

    const int half = drive.advanceUntil (2.0, [] (const TransportRig& rig)
                                         { return rig.platter() <= 0.5f; });
    check (half >= 0, "the parked key brakes the machine");

    drive.hostRolls (true);

    // The spin-up is a RATE, so a machine caught at half speed arrives in half
    // the documented time - the same arithmetic a START that catches a coast does.
    const int back = drive.advanceUntil (3.0, [] (const TransportRig& rig)
                                         { return rig.platter() >= 1.0f; });
    check (back >= 0, "the host rolling brings it back up");
    check (isGesture (back, TransportRig::startSpinUpSeconds * 0.5f),
           "from the platter the coast had reached, at the spin-up's own rate: "
               + seconds (back));
    check (drive.rig.state == Drive::play, "and it arrives at PLAY");
}

void testArmedStartFollowsTheHostBackDown()
{
    std::printf ("a host that parks again during the arm's spin-up is waited for again\n");

    Drive drive (Drive::play);
    drive.hostRolls (false);
    drive.block (Drive::stop);
    drive.advanceUntil (2.0, [] (const TransportRig& rig) { return rig.platter() <= 0.0f; });
    drive.block (Drive::start);
    check (drive.rig.armedForHost, "START waits on a parked DAW even from rest");

    drive.hostRolls (true);

    const int climbing = drive.advanceUntil (3.0, [] (const TransportRig& rig)
                                             { return rig.platter() >= 0.3f; });
    check (climbing >= 0, "the host rolling starts the spin-up");

    drive.hostRolls (false);

    const int down = drive.advanceUntil (2.0, [] (const TransportRig& rig)
                                         { return rig.platter() <= 0.0f; });
    check (down >= 0, "and the host parking takes the machine back down");
    check (drive.rig.armedForHost, "the key is waiting again rather than running it out");
    check (drive.rig.state != Drive::play, "and it is not sitting on PLAY with the machine stopped");
    check (drive.rig.takeRequestedState() == -1,
           "nor was the host ever told the take had started");
}

void testAParkedHostOnlyHoldsStart()
{
    std::printf ("only START waits for the host: PLAY and STOP mean what they always did\n");

    // STOP on a parked DAW is still STOP - and a second press is still the spin-up
    // this machine's one transport key does. The arm is START's own behaviour.
    Drive stopped (Drive::play);
    stopped.hostRolls (false);
    stopped.block (Drive::stop);
    stopped.advanceUntil (2.0, [] (const TransportRig& rig) { return rig.platter() <= 0.0f; });
    check (! stopped.rig.armedForHost, "STOP is not an arm");
    stopped.block (Drive::start);
    check (stopped.rig.armedForHost, "and the START it toggles into IS one, with the DAW parked");

    // PLAY takes the key back and runs the machine: it is not a request to the DAW
    // but a statement about the deck.
    Drive played (Drive::play);
    played.hostRolls (false);
    played.block (Drive::start);
    played.advanceUntil (2.0, [] (const TransportRig& rig) { return rig.platter() <= 0.0f; });
    check (played.rig.armedForHost, "START is armed");

    played.block (Drive::play);
    check (! played.rig.armedForHost, "PLAY takes the key back");

    const int up = played.advanceUntil (2.0, [] (const TransportRig& rig)
                                        { return rig.platter() >= 1.0f; });
    check (up >= 0, "and runs the machine without waiting for the host");
    check (isGesture (up, TransportRig::playRelockSeconds),
           "at PLAY's own re-lock rate: " + seconds (up));

    Drive stoppedAgain (Drive::play);
    stoppedAgain.hostRolls (false);
    stoppedAgain.block (Drive::start);
    stoppedAgain.advanceUntil (2.0, [] (const TransportRig& rig) { return rig.platter() <= 0.0f; });
    stoppedAgain.block (Drive::stop);
    check (! stoppedAgain.rig.armedForHost, "STOP takes the key back too");
    stoppedAgain.advanceSeconds (3.0);
    check (stoppedAgain.rig.platter() == 0.0f, "and leaves the machine at rest");
}

void testAHeldSpindownOutranksTheArm()
{
    std::printf ("a held SPINDOWN is a hand on the machine and keeps its gesture while armed\n");

    Drive drive (Drive::play);
    drive.hostRolls (false);
    drive.block (Drive::start);
    drive.advanceUntil (2.0, [] (const TransportRig& rig) { return rig.platter() <= 0.0f; });
    check (drive.rig.armedForHost, "START is waiting for the host");

    // The finger goes on. A hold is a manual power cut rather than a transport
    // request, so it takes the machine over: the key the DAW was holding is driven
    // instead, the platter comes up, and the cut has something to cut.
    drive.block (Drive::start, true);
    check (! drive.rig.armedForHost, "a held SPINDOWN takes the machine over");

    const int up = drive.advanceUntil (3.0, [] (const TransportRig& rig)
                                        { return rig.platter() >= 1.0f; });
    check (up >= 0, "and brings the platter up, exactly as it does from STOP");

    // Driving the key is driving it for real, so the take announces itself as PLAY
    // - and the editor's timer writes that back to the parameter, which is what
    // the harness does here. Without that the key would read as still-starting for
    // the rest of the run, which is not what a session does.
    check (drive.rig.takeRequestedState() == Drive::play,
           "the take it drove announces itself as PLAY");
    drive.block (Drive::play, true);

    const int down = drive.advanceUntil (6.0, [] (const TransportRig& rig)
                                          { return rig.platter() <= 0.0f; });
    check (down >= 0, "then the cut runs the platter down, because that is the gesture");

    // The finger comes off, and the machine does what releasing a hold does from
    // STOP: comes back up. The arm is gone for good by then - the parameter is PLAY
    // and the take has been announced.
    drive.block (Drive::play, false);
    const int back = drive.advanceUntil (3.0, [] (const TransportRig& rig)
                                          { return rig.platter() >= 1.0f; });
    check (back >= 0, "releasing the hold brings the platter back up, as it always did");
    check (! drive.rig.armedForHost, "with no arm left over once the key has been driven");
}

// -----------------------------------------------------------------------------
//  The deck's own settings move the gestures.
//
//  One machine per set of settings, measured the same way every other gesture in
//  this file is: drive it and count the frames. The expected time is the
//  documented second times the scale table's entry, so a scale that stops being
//  applied - or one applied to the wrong gesture - fails here rather than being
//  heard as "the 78 does not feel longer than the 33".
// -----------------------------------------------------------------------------
constexpr int kTapeSpeeds[3] { 0, 1, 2 };        // 7.5 / 15 / 30 ips
constexpr int kVinylSpeeds[3] { 0, 1, 2 };       // 33 / 45 / 78 rpm
const char* const kTapeNames[3] { "7.5 ips", "15 ips", "30 ips" };
const char* const kVinylNames[3] { "33 rpm", "45 rpm", "78 rpm" };

std::string scaleName (const char* const label, const char* const name, float scale)
{
    char text[64];
    std::snprintf (text, sizeof (text), "%.2f x (%s)", scale, name);
    return std::string (label) + " " + text;
}

/** Seconds a STOP coast takes on the machine these settings describe, or -1. */
double stopCoastOn (int tapeSpeed, int vinylSpeed, double bpm)
{
    Drive drive (Drive::play, false, kRate, tapeSpeed, vinylSpeed, bpm);
    drive.advanceSeconds (0.5);
    drive.block (Drive::stop);

    const int coasted = drive.advanceUntil (8.0, [] (const TransportRig& rig)
                                            { return rig.platter() <= 0.0f; });
    return coasted < 0 ? -1.0 : coasted / kRate;
}

/** Frames a START from rest takes on the machine these settings describe. */
int spinUpOn (int tapeSpeed, int vinylSpeed, double bpm)
{
    Drive drive (Drive::play, false, kRate, tapeSpeed, vinylSpeed, bpm);
    drive.block (Drive::stop);
    drive.advanceUntil (8.0, [] (const TransportRig& rig) { return rig.platter() <= 0.0f; });
    drive.block (Drive::start);

    return drive.advanceUntil (8.0, [] (const TransportRig& rig) { return rig.platter() >= 1.0f; });
}

/** Frames a PLAY re-lock takes from rest on the machine these settings describe. */
int relockOn (int tapeSpeed, int vinylSpeed, double bpm)
{
    Drive drive (Drive::play, false, kRate, tapeSpeed, vinylSpeed, bpm);
    drive.block (Drive::stop);
    drive.advanceUntil (8.0, [] (const TransportRig& rig) { return rig.platter() <= 0.0f; });
    drive.block (Drive::play);

    return drive.advanceUntil (8.0, [] (const TransportRig& rig) { return rig.platter() >= 1.0f; });
}

/** Seconds a SPINDOWN run-down takes on the machine these settings describe. */
double spindownCoastOn (int tapeSpeed, int vinylSpeed, double bpm)
{
    Drive drive (Drive::play, false, kRate, tapeSpeed, vinylSpeed, bpm);
    drive.advanceSeconds (0.5);
    drive.block (Drive::play, true);

    const int down = drive.advanceUntil (8.0, [] (const TransportRig& rig)
                                         { return rig.platter() <= 0.0f; });
    return down < 0 ? -1.0 : down / kRate;
}

/** Seconds a SPINDOWN release takes to bring the platter back. */
double spindownReturnOn (int tapeSpeed, int vinylSpeed, double bpm)
{
    Drive drive (Drive::play, false, kRate, tapeSpeed, vinylSpeed, bpm);
    drive.advanceSeconds (0.5);
    drive.block (Drive::play, true);
    drive.advanceUntil (8.0, [] (const TransportRig& rig) { return rig.platter() <= 0.0f; });
    drive.block (Drive::play, false);

    const int back = drive.advanceUntil (8.0, [] (const TransportRig& rig)
                                         { return rig.platter() >= 1.0f; });
    return back < 0 ? -1.0 : back / kRate;
}

void testTapeSpeedScalesTheCapstan()
{
    std::printf ("TAPE SPEED scales START, STOP and PLAY, and not the platter\n");

    for (const int tape : kTapeSpeeds)
    {
        const float scale = TransportRig::tapeSpeedScales[tape];
        const std::string at = scaleName ("", kTapeNames[tape], scale);

        const double coast = stopCoastOn (tape, Drive::vinyl33, Drive::tempo120);
        check (coast > 0.0 && std::abs (coast - TransportRig::stopCoastSeconds * scale) <= 0.01,
               "STOP coasts in " + std::to_string (TransportRig::stopCoastSeconds * scale)
                   + " s at" + at + ": " + std::to_string (coast) + " s");

        const int spinUp = spinUpOn (tape, Drive::vinyl33, Drive::tempo120);
        check (isGesture (spinUp, TransportRig::startSpinUpSeconds * scale),
               "START comes up in " + std::to_string (TransportRig::startSpinUpSeconds * scale)
                   + " s at" + at + ": " + seconds (spinUp));

        const int relock = relockOn (tape, Drive::vinyl33, Drive::tempo120);
        check (relock >= 0 && std::abs (relock / kRate - TransportRig::playRelockSeconds * scale) <= 0.01,
               "PLAY re-locks in " + std::to_string (TransportRig::playRelockSeconds * scale)
                   + " s at" + at + ": " + seconds (relock));
    }

    // The two selectors scale different halves of the machine. A tape speed that
    // also moved the platter (or a turntable that moved the capstan) would make
    // the couple inseparable, and the panel's two rate selectors would be one.
    const double defaultDown = spindownCoastOn (Drive::tape15, Drive::vinyl33, Drive::tempo120);
    const double slowTapeDown = spindownCoastOn (2, Drive::vinyl33, Drive::tempo120);
    check (std::abs (defaultDown - TransportRig::spindownCoastSeconds) <= 0.01
               && std::abs (slowTapeDown - defaultDown) <= 0.01,
           "the tape speed leaves SPINDOWN alone: it is the platter's gesture");
}

void testVinylSpeedScalesThePlatter()
{
    std::printf ("VINYL SPEED scales SPINDOWN, and not the capstan\n");

    for (const int vinyl : kVinylSpeeds)
    {
        const float scale = TransportRig::vinylSpeedScales[vinyl];
        const std::string at = scaleName ("", kVinylNames[vinyl], scale);

        const double down = spindownCoastOn (Drive::tape15, vinyl, Drive::tempo120);
        check (down > 0.0 && std::abs (down - TransportRig::spindownCoastSeconds * scale) <= 0.01,
               "the run-down takes " + std::to_string (TransportRig::spindownCoastSeconds * scale)
                   + " s at" + at + ": " + std::to_string (down) + " s");

        const double back = spindownReturnOn (Drive::tape15, vinyl, Drive::tempo120);
        check (back > 0.0 && std::abs (back - TransportRig::spindownReturnSeconds * scale) <= 0.01,
               "and the power comes back in " + std::to_string (TransportRig::spindownReturnSeconds * scale)
                   + " s at" + at + ": " + std::to_string (back) + " s");
    }

    const double defaultCoast = stopCoastOn (Drive::tape15, Drive::vinyl33, Drive::tempo120);
    const double shellacCoast = stopCoastOn (Drive::tape15, 2, Drive::tempo120);
    check (std::abs (defaultCoast - TransportRig::stopCoastSeconds) <= 0.01
               && std::abs (shellacCoast - defaultCoast) <= 0.01,
           "the turntable speed leaves STOP alone: it is the capstan's gesture");
}

void testTempoScalesEveryGesture()
{
    std::printf ("the tempo scales every gesture, anchored at 120 BPM\n");

    struct Case { double bpm; float scale; const char* what; };
    const Case cases[] {
        { 120.0, 1.0f, "the anchor" },
        { 60.0, 2.0f, "half the tempo, twice the gesture" },
        { 240.0, 0.5f, "double the tempo, half the gesture" },
        { 90.0, 120.0 / 90.0, "in between" },
        { 20.0, 2.0f, "clamped at the slow end" },
        { 480.0, 0.5f, "clamped at the fast end" },
        { 0.0, 1.0f, "no host tempo at all" }
    };

    for (const auto& testCase : cases)
    {
        char label[32];
        std::snprintf (label, sizeof (label), " at %.0f BPM", testCase.bpm);
        const std::string at = label;

        check (std::abs (TransportRig::tempoScaleFor (testCase.bpm) - testCase.scale) <= 1.0e-6f,
               std::string ("the tempo scale is ") + std::to_string (testCase.scale) + at
                   + " - " + testCase.what);

        if (testCase.bpm <= 1.0)
            continue;                  // a tempo a host did not supply is the anchor only

        const double coast = stopCoastOn (Drive::tape15, Drive::vinyl33, testCase.bpm);
        check (coast > 0.0 && std::abs (coast - TransportRig::stopCoastSeconds * testCase.scale) <= 0.01,
               "STOP coasts in " + std::to_string (TransportRig::stopCoastSeconds * testCase.scale)
                   + " s" + at + ": " + std::to_string (coast) + " s");

        const int spinUp = spinUpOn (Drive::tape15, Drive::vinyl33, testCase.bpm);
        check (isGesture (spinUp, TransportRig::startSpinUpSeconds * testCase.scale),
               "START comes up in " + std::to_string (TransportRig::startSpinUpSeconds * testCase.scale)
                   + " s" + at + ": " + seconds (spinUp));

        const double down = spindownCoastOn (Drive::tape15, Drive::vinyl33, testCase.bpm);
        check (down > 0.0 && std::abs (down - TransportRig::spindownCoastSeconds * testCase.scale) <= 0.01,
               "and the power cut runs down in " + std::to_string (TransportRig::spindownCoastSeconds * testCase.scale)
                   + " s" + at + ": " + std::to_string (down) + " s");
    }
}

void testTheSettingsCompose()
{
    std::printf ("the three settings compose on the one machine\n");

    // The corner the panel can actually be put in: the slowest tempo of the range
    // and the heaviest machine on the shelf, all at once. The gesture has to be
    // the product of the two scales and stay a gesture.
    const float tempoScale = TransportRig::tempoScaleFor (60.0);
    const float capstan = TransportRig::tapeSpeedScales[2] * tempoScale;
    const float platter = TransportRig::vinylSpeedScales[2] * tempoScale;

    const double coast = stopCoastOn (2, 2, 60.0);
    check (coast > 0.0 && std::abs (coast - TransportRig::stopCoastSeconds * capstan) <= 0.01,
           "a 30 ips machine at 60 BPM coasts in " + std::to_string (TransportRig::stopCoastSeconds * capstan)
               + " s: " + std::to_string (coast) + " s");

    const double down = spindownCoastOn (2, 2, 60.0);
    check (down > 0.0 && std::abs (down - TransportRig::spindownCoastSeconds * platter) <= 0.01,
           "a 78 at 60 BPM runs down in " + std::to_string (TransportRig::spindownCoastSeconds * platter)
               + " s: " + std::to_string (down) + " s");
    check (down <= 6.0, "and the longest corner is still a gesture rather than a stall");
}

// -----------------------------------------------------------------------------
//  SPINDOWN: the momentary hold.
// -----------------------------------------------------------------------------
void testSpindownRunsThePlatterDown()
{
    std::printf ("SPINDOWN runs the platter down and releases it back\n");

    Drive drive (Drive::play);
    drive.advanceSeconds (0.5);
    drive.block (Drive::play, true);                    // the button goes down

    const int down = drive.advanceUntil (3.0, [] (const TransportRig& rig)
                                         { return rig.platter() <= 0.0f; });

    check (down >= 0, "holding SPINDOWN takes the platter all the way down");
    check (isGesture (down, TransportRig::spindownCoastSeconds),
           "the run-down takes the " + std::to_string (TransportRig::spindownCoastSeconds)
               + " s it documents: " + seconds (down));
    check (drive.rig.spindown == 0.0f, "the run-down lands on exactly 0");
    check (drive.rig.state == Drive::play,
           "a hold is an effect ON the transport, not a fourth state: the state is untouched");
    check (drive.rig.takeRequestedState() == -1,
           "and a hold on a running machine asks the host for nothing");

    drive.block (Drive::play, false);                   // release
    const int back = drive.advanceUntil (3.0, [] (const TransportRig& rig)
                                         { return rig.platter() >= 1.0f; });

    check (isGesture (back, TransportRig::spindownReturnSeconds),
           "releasing it brings the platter back in " + std::to_string (TransportRig::spindownReturnSeconds)
               + " s: " + seconds (back));
    check (drive.rig.ramp == 1.0f,
           "and it comes back by restoring the RUN-DOWN, not by restarting the capstan");
}

void testSpindownFromStopBringsItUp()
{
    std::printf ("SPINDOWN on a stopped machine brings the platter up, then cuts it\n");

    Drive drive (Drive::play);
    drive.block (Drive::stop);
    drive.advanceUntil (2.0, [] (const TransportRig& rig) { return rig.platter() <= 0.0f; });

    drive.block (Drive::stop, true);                    // the button goes down

    const int rose = drive.advanceUntil (1.5, [] (const TransportRig& rig)
                                         { return rig.platter() >= 1.0f; });

    check (rose >= 0, "the held button puts the platter in motion: the gesture has something to cut");
    check (isGesture (rose, TransportRig::playRelockSeconds),
           "it comes up in the " + std::to_string (TransportRig::playRelockSeconds)
               + " s a re-lock takes: " + seconds (rose));
    check (drive.rig.platter() == 1.0f,
           "and it arrives AT SPEED before the power goes - a cut is only a cut on a machine that runs");
    check (drive.rig.takeRequestedState() == -1,
           "the machine is still STOP while the button is held: the parameter follows on release");

    // The engine re-reads the rig every block, so the next block is where the cut
    // starts - the run-down is held at 1 while the capstan is still coming up.
    drive.block (Drive::stop, true);

    const int cut = drive.advanceUntil (3.0, [] (const TransportRig& rig)
                                        { return rig.platter() <= 0.0f; });
    check (isGesture (cut, TransportRig::spindownCoastSeconds),
           "and the cut itself is the documented run-down: " + seconds (cut));

    drive.block (Drive::stop, false);                   // release

    check (drive.rig.state == Drive::play,
           "releasing the hold on a stopped machine leaves the machine RUNNING");
    check (drive.rig.takeRequestedState() == Drive::play,
           "the machine tells the host about that, once");
    check (drive.advanceUntil (3.0, [] (const TransportRig& rig)
                               { return rig.platter() >= 1.0f; }) >= 0,
           "and the platter stays up afterwards");
}

// -----------------------------------------------------------------------------
//  The invariants the engine leans on.
// -----------------------------------------------------------------------------
void testEngineFacingProperties()
{
    std::printf ("the properties the engine reads the rig through\n");

    // `atSpeed()` is what keeps the level compensator from measuring a machine
    // that is not running. Every state that is not full speed has to answer false.
    Drive hold (Drive::play);
    hold.advanceSeconds (0.25);
    hold.block (Drive::play, true);
    hold.advanceSeconds (0.23);

    check (std::abs (hold.rig.platter() - hold.rig.ramp * hold.rig.spindown) < kEpsilon,
           "the platter is the capstan times the run-down, and nothing else");
    check (! hold.rig.atSpeed(),
           "a machine running down is not at speed: the compensator leaves it alone");

    Drive coast (Drive::play);
    coast.advanceSeconds (0.25);
    coast.block (Drive::stop);
    coast.advanceSeconds (0.25);

    check (! coast.rig.atSpeed(), "neither is a machine coasting to a stop");
    check (coast.rig.platter() > 0.0f, "and it is still moving at this point");

    // The platter only ever goes one way while a gesture is running: a machine
    // that stepped back up mid-coast would read as a stutter, not as a stop.
    float previous = coast.rig.platter();
    bool monotone = true;

    for (int frame = 0; frame < 40000 && coast.rig.platter() > 0.0f; ++frame)
    {
        coast.rig.advanceFrame();

        if (coast.rig.platter() > previous)
            monotone = false;

        previous = coast.rig.platter();
    }

    check (monotone, "a STOP coast never steps back up");
    check (coast.rig.atSpeed() == false && coast.rig.platter() == 0.0f,
           "and it ends at rest, which is not at speed");

    // A machine brought back up has to be at speed again, or the compensator would
    // never resume once the take restarts.
    Drive running (Drive::play);
    running.advanceSeconds (1.0);
    check (running.rig.atSpeed(), "a machine at speed says so, so the compensator resumes");
}

void testDurationsAndScalesAreSane()
{
    std::printf ("the documented gestures, and the scales that move them, are sane\n");

    const float gestures[] = { TransportRig::stopCoastSeconds, TransportRig::startSpinUpSeconds,
                               TransportRig::playRelockSeconds,  TransportRig::spindownCoastSeconds,
                               TransportRig::spindownReturnSeconds };

    for (const float duration : gestures)
        check (duration >= 0.05f && duration <= 3.0f,
               "a default-machine gesture is between 50 ms and 3 s: " + std::to_string (duration));

    check (TransportRig::spindownCoastSeconds > TransportRig::stopCoastSeconds,
           "the power cut coasts longer than STOP does - the tail IS the effect");
    check (TransportRig::spindownReturnSeconds < TransportRig::spindownCoastSeconds,
           "and it comes back up faster than it ran down");

    // The anchors are what make the seconds above the truth for a fresh instance -
    // 15 ips, 33 rpm, 120 BPM - so they are checked as identities, not as ranges:
    // on the default machine every scale is exactly 1, and the default machine is
    // the one the tips, the parameter's comment and the README quote.
    check (TransportRig::tapeSpeedScales[1] == 1.0f, "15 ips is the tape anchor: scale 1");
    check (TransportRig::vinylSpeedScales[0] == 1.0f, "33 rpm is the platter anchor: scale 1");
    check (TransportRig::tempoScaleFor (120.0) == 1.0f, "120 BPM is the tempo anchor: scale 1");
    check (TransportRig::tempoScaleFor (0.0) == 1.0f,
           "a host that supplies no tempo leaves the anchor alone");
    check (TransportRig::tempoScaleFor (-20.0) == 1.0f, "and so does a nonsense one");

    // Both tables climb with the speed, and the slowest machine is genuinely
    // lighter and quicker than the anchor.
    for (int index = 1; index < 3; ++index)
    {
        check (TransportRig::tapeSpeedScales[index] > TransportRig::tapeSpeedScales[index - 1],
               "a faster tape is a heavier transport, not a lighter one");
        check (TransportRig::vinylSpeedScales[index] > TransportRig::vinylSpeedScales[index - 1],
               "a faster platter coasts longer, not shorter");
    }

    check (TransportRig::tapeSpeedScales[0] < 1.0f && TransportRig::tapeSpeedScales[2] > 1.0f,
           "the tape table straddles its anchor");
    check (TransportRig::vinylSpeedScales[2] > 1.0f,
           "and the platter table climbs away from its own");

    // The corners of the three selectors together, which is what a user can put
    // the panel into: the longest gesture is the 78's run-down at a slow tempo on
    // a heavy deck, the shortest a re-lock at a fast one. Neither may leave the
    // range a transport is playable in - a gesture is not a stall, and it is not
    // a click.
    const float slow = TransportRig::tempoScaleFor (60.0);
    const float fast = TransportRig::tempoScaleFor (240.0);
    const float longest = std::max (TransportRig::startSpinUpSeconds * TransportRig::tapeSpeedScales[2] * slow,
                                    TransportRig::spindownCoastSeconds * TransportRig::vinylSpeedScales[2] * slow);
    const float shortest = std::min (TransportRig::playRelockSeconds * TransportRig::tapeSpeedScales[0] * fast,
                                     TransportRig::spindownReturnSeconds * TransportRig::vinylSpeedScales[0] * fast);

    check (longest <= 6.0f, "the heaviest machine at a slow tempo is still a gesture: "
                                + std::to_string (longest) + " s");
    check (shortest >= 0.05f, "and the lightest at a fast one is not a click: "
                                  + std::to_string (shortest) + " s");

    // The ramps are per-frame at the ENGINE's rate, so the gestures have to land in
    // the same wall-clock time at any supported rate.
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Drive drive (Drive::play, false, rate);
        drive.advanceSeconds (0.25);
        drive.block (Drive::stop);

        const int coasted = drive.advanceUntil (2.0, [] (const TransportRig& rig)
                                                { return rig.platter() <= 0.0f; });
        const double actual = coasted / rate;

        check (coasted >= 0 && std::abs (actual - TransportRig::stopCoastSeconds) <= 0.01,
               "STOP takes the same wall-clock time at " + std::to_string (static_cast<int> (rate))
                   + " Hz: " + seconds (coasted, rate));
    }
}

// =============================================================================
//  THE REPITCH STAGE.
//
//  The rig above says where the transport goes. This says what the machine
//  SOUNDS like while it goes there: the stage the engine runs on the finished
//  frame, reading it back at the platter's own speed. Three claims are worth
//  checking, and each one is what a listener would hear if it broke:
//
//    1. at speed nothing changes. The stage is a delay line, so a fault here is
//       heard as latency or as a doubled signal rather than as a pitch;
//    2. a gesture bends the pitch BY the platter's speed - a coast is the
//       platter's own curve read as a pitch - and the bend is deep enough to be
//       the gesture rather than a colour;
//    3. the delay a bend costs is bounded, and the servo gives it back, so the
//       plugin does not sit a quarter of a second behind the host afterwards.
//
//  All three are read off the shipped struct, driven frame by frame with the
//  same `platter()` the engine hands it - so this is the machine's pitch, not a
//  restatement of it.
// =============================================================================

/** A sine at the harness rate, with its own phase, so the frequency of the
    OUTPUT can be MEASURED by its crossings rather than assumed to be the
    input's. */
struct Sine
{
    double phase = 0.0;
    double step = 0.0;

    explicit Sine (double hz, double rate = kRate) : step (hz / rate) {}

    float next() noexcept
    {
        phase += step;
        if (phase >= 1.0)
            phase -= 1.0;

        return static_cast<float> (std::sin (phase * 2.0 * 3.14159265358979323846));
    }
};

/** Positive-going crossings over the frames it has been fed, as a frequency.
    The window is the measurement: a coast is a moving pitch, so a count says
    what the pitch was over that span - which is why the expectations below are
    built from the platter's own average over the same span. */
struct Crossings
{
    int frames = 0;
    int crossings = 0;
    float previous = 0.0f;

    void push (float sample) noexcept
    {
        ++frames;

        if (previous <= 0.0f && sample > 0.0f)
            ++crossings;

        previous = sample;
    }

    double hz (double rate = kRate) const noexcept
    {
        return frames > 0 ? crossings * rate / frames : 0.0;
    }
};

void testRepitchIsIdentityAtSpeed()
{
    std::printf ("at speed the repitch stage is the identity, frame for frame\n");

    RepitchStage stage;
    stage.prepare (kRate);

    std::vector<float> input, output;
    Sine sine (220.0);

    for (int frame = 0; frame < 9600; ++frame)
    {
        const auto sample = sine.next();
        input.push_back (sample);

        std::array<float, 2> frameData { sample, sample * 0.5f };
        stage.processFrame (frameData, 2, 1.0f);
        output.push_back (frameData[0]);
    }

    int mismatches = 0;
    for (std::size_t index = 0; index < output.size(); ++index)
        if (output[index] != input[index])
            ++mismatches;

    check (mismatches == 0,
           "a machine at speed passes every frame through untouched, with no shift at all");
    check (stage.slackFrames() <= 1.5f,
           "and the read head stands one frame behind the write head, not a line's worth: "
               + std::to_string (stage.slackFrames()) + " frames");

    // The second channel rides the same heads on its own buffer.
    RepitchStage stereo;
    stereo.prepare (kRate);
    Sine left (220.0), right (330.0);
    float worstRight = 0.0f;

    for (int frame = 0; frame < 4800; ++frame)
    {
        const auto leftSample = left.next();
        const auto rightSample = right.next();
        std::array<float, 2> frameData { leftSample, rightSample };
        stereo.processFrame (frameData, 2, 1.0f);

        if (frame > 100)
            worstRight = std::max (worstRight, std::abs (frameData[1] - rightSample));
    }

    check (worstRight == 0.0f, "and the right channel is not reading the left channel's tape");
}

void testRepitchBendsByThePlatter()
{
    std::printf ("a coast bends the pitch down by the platter's own speed\n");

    Drive drive (Drive::play);
    drive.advanceSeconds (0.25);

    RepitchStage stage;
    stage.prepare (kRate);

    Sine sine (220.0);

    // A quarter of a second of PLAY first, so the stage is settled, and then a
    // third of the STOP coast - which is the part the engine's gate still
    // passes. The expected pitch is the platter's AVERAGE over exactly those
    // frames: read rate and platter are the same number, so the pitch is the
    // platter's own curve, not a curve of this stage's invention.
    for (int frame = 0; frame < static_cast<int> (kRate * 0.25); ++frame)
    {
        drive.advance (1);
        const auto sample = sine.next();
        std::array<float, 2> frameData { sample, sample };
        stage.processFrame (frameData, 2, drive.rig.platter());
    }

    drive.block (Drive::stop);

    Crossings crossings;
    double platterSum = 0.0;
    const int window = static_cast<int> (kRate * 0.35);

    for (int frame = 0; frame < window; ++frame)
    {
        drive.advance (1);
        const auto platter = drive.rig.platter();
        platterSum += platter;

        const auto sample = sine.next();
        std::array<float, 2> frameData { sample, sample };
        stage.processFrame (frameData, 2, platter);
        crossings.push (frameData[0]);
    }

    const auto expected = 220.0 * platterSum / window;
    const auto measured = crossings.hz();

    check (std::abs (measured - expected) <= expected * 0.04,
           "the coast's pitch is the platter's average speed: expected " + std::to_string (expected)
               + " Hz, heard " + std::to_string (measured) + " Hz");
    check (measured < 205.0,
           "and the bend is real: the coast is already below the input's 220 Hz ("
               + std::to_string (measured) + " Hz)");

    // The slack the bend spent is the delay it now owes - and it has to be
    // THERE, or the stage was not reading slower than the write head at all.
    const auto slack = stage.slackFrames();
    check (slack > static_cast<float> (kRate) * 0.05f,
           "a coast that slow leaves the read head behind the write head: "
               + seconds (static_cast<int> (slack)));
    check (slack < static_cast<float> (kRate) * RepitchStage::hardCapSeconds,
           "and the slack stays inside the stage's own cap");
}

void testRepitchSpindownBendsDeep()
{
    std::printf ("a spindown walks the programme down through the octaves\n");

    Drive drive (Drive::play);
    drive.advanceSeconds (0.25);
    drive.block (Drive::play, true);          // the power cut, held

    RepitchStage stage;
    stage.prepare (kRate);

    Sine sine (220.0);

    // Run the run-down until the platter is at a third of speed, then measure over
    // the next tenth of a second - a third of 220 Hz is 73, an octave and a half
    // down, and it is still inside the range where the read follows the platter
    // rather than eating the slack under the gate.
    const int guard = static_cast<int> (kRate * 4.0);
    int frames = 0;

    while (frames < guard && drive.rig.platter() > 0.35f)
    {
        drive.advance (1);
        ++frames;

        const auto sample = sine.next();
        std::array<float, 2> frameData { sample, sample };
        stage.processFrame (frameData, 2, drive.rig.platter());
    }

    check (frames < guard, "a held spindown reaches a quarter speed within its own gesture");

    Crossings crossings;
    double platterSum = 0.0;
    const int window = static_cast<int> (kRate * 0.10);

    for (int frame = 0; frame < window; ++frame)
    {
        drive.advance (1);
        const auto platter = drive.rig.platter();
        platterSum += platter;

        const auto sample = sine.next();
        std::array<float, 2> frameData { sample, sample };
        stage.processFrame (frameData, 2, platter);
        crossings.push (frameData[0]);
    }

    const auto expected = 220.0 * platterSum / window;
    const auto measured = crossings.hz();

    check (expected < 90.0, "an octave and a half down, the expectation is under 90 Hz: "
                                + std::to_string (expected) + " Hz");
    check (std::abs (measured - expected) <= expected * 0.15,
           "and the spindown's pitch is the platter's speed there too: expected "
               + std::to_string (expected) + " Hz, heard " + std::to_string (measured) + " Hz");
    check (measured > 0.0, "the tape is still moving that slowly, so it still makes a pitch");
}

void testRepitchReturnsToSyncAfterAGesture()
{
    std::printf ("a gesture's delay is bounded, and the servo gives it back\n");

    // A full cycle: PLAY, STOP to rest, START again, and then let it run. Nothing
    // here is exotic - it is the sequence the panel's own keys invite - and what
    // it costs is a delay, which is the one thing this stage must not keep.
    Drive drive (Drive::play);
    drive.advanceSeconds (0.25);

    RepitchStage stage;
    stage.prepare (kRate);

    Sine sine (220.0);
    float worstSlack = 0.0f;
    float worstStep = 0.0f;
    float previousRate = stage.rate;
    bool rateInRange = true;

    const auto run = [&] (double seconds)
    {
        const int count = static_cast<int> (seconds * kRate);

        for (int frame = 0; frame < count; ++frame)
        {
            drive.advance (1);
            worstSlack = std::max (worstSlack, stage.slackFrames());

            const auto sample = sine.next();
            std::array<float, 2> frameData { sample, sample };
            stage.processFrame (frameData, 2, drive.rig.platter());

            const auto step = std::abs (stage.rate - previousRate);
            worstStep = std::max (worstStep, step);
            previousRate = stage.rate;

            if (stage.rate < 0.0f || stage.rate > 1.0f + RepitchStage::maxPullUp + 1.0e-4f)
                rateInRange = false;
        }
    };

    run (0.25);                    // settle at speed
    drive.block (Drive::stop);
    run (1.0);                     // coast to rest and sit there
    drive.block (Drive::start);
    run (1.5);                     // spin up; the rig settles into PLAY

    // The servo's own deadline. What a spin-up spends is around four tenths of
    // a second of slack, and the pull is a small one - over a second of it the
    // residue must be most of the way gone, not creeping.
    const auto afterTheSpinUp = stage.slackFrames();
    run (4.0);
    const auto afterThePull = stage.slackFrames();

    check (afterTheSpinUp > static_cast<float> (kRate) * 0.1f,
           "a spin-up really does spend the slack (the bend is the delay): "
               + seconds (static_cast<int> (afterTheSpinUp)));
    check (afterThePull < afterTheSpinUp * 0.2f,
           "and four seconds of servo takes four fifths of it back: "
               + seconds (static_cast<int> (afterThePull)) + " from "
               + seconds (static_cast<int> (afterTheSpinUp)));

    run (10.0);                    // the exponential tail of the pull, to the frame

    check (rateInRange, "the read head never runs backwards and never past its own pull-up limit");
    check (worstSlack <= static_cast<float> (kRate) * RepitchStage::hardCapSeconds + 1.0f,
           "the slack stays under the stage's cap through a whole cycle: "
               + seconds (static_cast<int> (worstSlack)));
    // The rate's one pole is 15 ms, so the largest rate change the stage can make
    // in one frame - a full 1.4 of travel, from the silent eat to a bend - is
    // about 0.002. A rate that STEPPED would land its whole travel in one frame,
    // which is the fault this reads for.
    check (worstStep <= 0.0025f,
           "and the read rate is a glide rather than a step (worst step per frame: "
               + std::to_string (worstStep) + ")");

    const auto slack = stage.slackFrames();
    check (slack <= static_cast<float> (kRate) * 0.005f,
           "after the gesture the read head is back within 5 ms of the write head: "
               + seconds (static_cast<int> (slack)));
    check (std::abs (stage.rate - 1.0f) < 1.0e-3f,
           "and the read is at speed, not still pulling: " + std::to_string (stage.rate));

    // The identity is the whole point of the servo: once the slack is back, at
    // speed the stage must be transparent again - a plugin that stayed slightly
    // fast for the rest of the session would be worse than the delay it fixed.
    // The output is checked against the input DELAYED by whatever the stage still
    // owes, because a frame or two of slack is the interpolation's own floor: a
    // lingering PITCH would show up as a mismatch at every lag, and a lingering
    // pull as an output that is sharp of 220 Hz.
    const auto owed = static_cast<int> (std::lround (slack));
    std::vector<float> input;
    std::vector<float> output;
    Sine settled (220.0);

    for (int frame = 0; frame < static_cast<int> (kRate * 0.5); ++frame)
    {
        const auto sample = settled.next();
        input.push_back (sample);

        std::array<float, 2> frameData { sample, sample };
        stage.processFrame (frameData, 2, drive.rig.platter());
        output.push_back (frameData[0]);
    }

    // The tolerance is the interpolator's own business: the read stands at a
    // fractional frame, so it reads between two samples, which is a fixed phase
    // and a fixed few percent of the top octave - not a pitch. A LINGERING PITCH
    // would show up two orders of magnitude larger than this over half a second,
    // because the phase error accumulates; a lingering delay as a growing
    // mismatch at every frame.
    float worst = 0.0f;
    for (std::size_t index = static_cast<std::size_t> (juce::jmax (0, owed)); index < output.size(); ++index)
        worst = std::max (worst, std::abs (output[index]
                                           - input[index - static_cast<std::size_t> (juce::jmax (0, owed))]));

    check (worst <= 0.01f,
           "and with the slack back in, at speed the stage is transparent again (worst sample: "
               + std::to_string (worst) + ")");

    Crossings settledCrossings;
    for (const auto sample : output)
        settledCrossings.push (sample);

    check (std::abs (settledCrossings.hz() - 220.0) < 1.0,
           "with no pitch of its own left: " + std::to_string (settledCrossings.hz()) + " Hz");
}

void testRepitchSurvivesANonFinitePlatter()
{
    std::puts ("a non-finite platter cannot take the read head off the ring");

    RepitchStage stage;
    stage.prepare (kRate);

    std::array<float, 2> frame { 0.5f, -0.5f };
    for (int i = 0; i < 16; ++i)
        stage.processFrame (frame, 2, 1.0f);

    const auto nan = std::numeric_limits<float>::quiet_NaN();
    int nonFinite = 0;

    for (int i = 0; i < 256; ++i)
    {
        std::array<float, 2> bad { 0.25f, 0.25f };
        stage.processFrame (bad, 2, nan);

        if (! std::isfinite (bad[0]) || ! std::isfinite (bad[1]))
            ++nonFinite;
    }

    check (nonFinite == 0,
           "says the platter is NaN and every frame still comes back finite ("
           + std::to_string (nonFinite) + " of 256 non-finite)");
    check (std::isfinite (stage.rate),
           "and the read head's rate stays finite (" + std::to_string (stage.rate) + ")");

    std::array<float, 2> after { 0.5f, -0.5f };
    stage.processFrame (after, 2, 1.0f);
    check (std::isfinite (after[0]) && std::isfinite (after[1]),
           "and the stage still plays once the platter is finite again");
}

// The transport's frame arithmetic, which used to live inline in the middle of
// processOneSample: three numbers with no name inside a 1,700-line function. It
// is a pure function now, so its promises are checked directly instead of being
// inferred from a rendered buffer.
// =============================================================================
//  A non-finite platter is not a speed. It used to be smoothed into the read
//  head's rate, then into its POSITION, whose cast to int is undefined; the
//  index ran off the ring and the harness segfaulted. The stage keeps the rate
//  it was already turning at instead, so a bad number cannot take the head off
//  the tape and the stage keeps playing afterwards.
// =============================================================================
void testTheTransportFrame()
{
    // At speed with no load the machine is exactly itself: full pass, no error.
    {
        const auto frame = j37dsp::tapeTransportFrame (1.0f, 0.0f, 2.0f, 3.0f, 0.0f);
        check (std::abs (frame.platterSpeed - 1.0f) < kEpsilon,
               "transport frame: at speed the platter IS the speed");
        check (std::abs (frame.speedError - 1.0f) < kEpsilon,
               "transport frame: at speed with no load the tape is not running slow");
        check (std::abs (frame.platterGate - 1.0f) < kEpsilon,
               "transport frame: at speed the gate passes everything");
    }

    // At rest the gate is shut - that is what makes STOP silence rather than a
    // fade - and the machine term keeps kTransportLoadReach of its travel, so a
    // coast loses its drive instead of falling off a cliff.
    {
        const auto frame = j37dsp::tapeTransportFrame (0.0f, 0.5f, 2.0f, 3.0f, 0.0f);
        check (std::abs (frame.platterGate) < kEpsilon,
               "transport frame: at rest the gate is shut");
        // 0.3 is the number the machine's report was tuned around, written out rather
        // than read back from the constant: a test that derives its expectation from
        // the value under test cannot notice that value changing.
        check (std::abs (frame.speedError - 0.3f) < kEpsilon,
               "transport frame: at rest the machine keeps only its load reach");
        check (std::abs (frame.spindown - 0.5f) < kEpsilon,
               "transport frame: the run-down is published as it was handed in");
    }

    // The load term multiplies the error: a loaded transport runs slower than an
    // unloaded one at the same platter speed.
    {
        const auto unloaded = j37dsp::tapeTransportFrame (1.0f, 0.0f, 2.0f, 3.0f, 0.0f);
        const auto loaded = j37dsp::tapeTransportFrame (1.0f, 0.0f, 2.0f, 3.0f, 0.1f);
        check (loaded.speedError < unloaded.speedError,
               "transport frame: load makes the tape run slower");
        check (std::abs (loaded.speedError - 0.9f) < kEpsilon,
               "transport frame: load scales the error by 1 - load");
    }

    // Half speed with the shipping exponents: the gate follows the platter
    // raised to its own exponent, and the machine term the pitch exponent.
    {
        const auto frame = j37dsp::tapeTransportFrame (0.5f, 0.0f, 2.0f, 3.0f, 0.0f);
        check (std::abs (frame.platterGate - 0.125f) < kEpsilon,
               "transport frame: the gate is the platter to the gate exponent");
        check (std::abs (frame.speedError - 0.475f) < kEpsilon,
               "transport frame: the machine term follows the pitch exponent");
    }

    // Monotone: faster platter, more sound through the gate. A gate that dipped
    // in the middle would be heard as a wobble during any gesture.
    {
        float previous = -1.0f;
        bool monotone = true;

        for (int step = 0; step <= 20; ++step)
        {
            const auto speed = static_cast<float> (step) / 20.0f;
            const auto gate = j37dsp::tapeTransportFrame (speed, 0.0f, 2.0f, 3.0f, 0.0f).platterGate;
            monotone = monotone && gate >= previous;
            previous = gate;
        }

        check (monotone, "transport frame: the gate never falls while the platter speeds up");
    }
}

// The drive arithmetic between the controls and the saturation curve: the numbers
// that decide how hard the head is run, which used to be six literals in the middle
// of a 1,400-line function. Literal expectations, not the constants under test.
void testTheSaturationDrive()
{
    // DRIVE at zero is unity into the head: the machine is clean at rest.
    check (std::abs (j37dsp::tapeDriveAmount (0.0f, 0.0f)) < kEpsilon,
           "saturation drive: DRIVE at zero and no squeeze is no drive at all");

    // Half DRIVE is 0.95 of head drive (0.5 * 1.9), a squeeze of 0.4 is 0.46
    // (0.4 * 1.15), and the two add.
    check (std::abs (j37dsp::tapeDriveAmount (0.5f, 0.0f) - 0.95f) < kEpsilon,
           "saturation drive: DRIVE scales the head by 1.9");
    check (std::abs (j37dsp::tapeDriveAmount (0.0f, 0.4f) - 0.46f) < kEpsilon,
           "saturation drive: the compressors' squeeze adds 1.15 per unit");
    check (std::abs (j37dsp::tapeDriveAmount (0.5f, 0.4f) - 1.41f) < kEpsilon,
           "saturation drive: the squeeze rides on top of DRIVE");

    // The curve's own drive: tape character, hysteresis at a quarter, squeeze at
    // three tenths - smaller than the head's share on purpose.
    check (std::abs (j37dsp::tapeShaperDrive (0.5f, 1.0f, 0.0f, 0.0f) - 0.5f) < kEpsilon,
           "saturation drive: the shaper takes the tape curve at face value");
    check (std::abs (j37dsp::tapeShaperDrive (0.0f, 1.0f, 0.5f, 0.0f) - 0.125f) < kEpsilon,
           "saturation drive: hysteresis reaches the curve at a quarter");
    check (std::abs (j37dsp::tapeShaperDrive (0.0f, 1.0f, 0.0f, 0.5f) - 0.15f) < kEpsilon,
           "saturation drive: the squeeze reaches the curve at three tenths");

    // The static trim: unity with DRIVE down, 0.84 with it fully up.
    check (std::abs (j37dsp::tapeDriveGainCompensation (0.0f) - 1.0f) < kEpsilon,
           "saturation drive: no DRIVE is no compensation");
    check (std::abs (j37dsp::tapeDriveGainCompensation (1.0f) - 0.84f) < kEpsilon,
           "saturation drive: full DRIVE trims 16 percent");

    // Pre-emphasis: unity at zero drive, and 1 + 0.5*1.2*0.84 = 1.504 at half.
    check (std::abs (j37dsp::tapePreDrive (1.0f, 0.0f, 1.0f, 1.0f) - 1.0f) < kEpsilon,
           "saturation drive: zero drive leaves the sample untouched");
    check (std::abs (j37dsp::tapePreDrive (1.0f, 0.5f, 0.84f, 1.0f) - 1.504f) < kEpsilon,
           "saturation drive: pre-emphasis scales the sample by 1.2 per unit of drive");

    // Sag: full gain with no envelope, 0.825 at full demand (1 - 0.5*0.35), and the
    // demand saturates at 1/3 of the envelope rather than ramping without end.
    check (std::abs (j37dsp::tapeSagGain (0.5f, 0.0f) - 1.0f) < kEpsilon,
           "saturation drive: an idle supply does not droop");
    check (std::abs (j37dsp::tapeSagGain (0.5f, 1.0f / 3.0f) - 0.825f) < kEpsilon,
           "saturation drive: full demand droops the gain by 0.175");
    check (std::abs (j37dsp::tapeSagGain (0.5f, 10.0f) - 0.825f) < kEpsilon,
           "saturation drive: the demand saturates instead of running away");
    check (std::abs (j37dsp::tapeSagGain (0.5f, -1.0f) - 1.0f) < kEpsilon,
           "saturation drive: a negative envelope cannot add gain");

    // The squeeze term: zero at no reduction, 6 dB for two 3 dB stages, capped at
    // 12, and a block that GAINED instead of reducing reads zero.
    check (std::abs (j37dsp::tapeSqueezeDb (0.0f, 0.0f)) < kEpsilon,
           "saturation drive: no gain reduction is no squeeze");
    check (std::abs (j37dsp::tapeSqueezeDb (-3.0f, -3.0f) - 6.0f) < kEpsilon,
           "saturation drive: the two glue stages' reductions add up");
    check (std::abs (j37dsp::tapeSqueezeDb (-20.0f, -20.0f) - 12.0f) < kEpsilon,
           "saturation drive: the squeeze is capped at 12 dB");
    check (std::abs (j37dsp::tapeSqueezeDb (2.0f, 0.0f)) < kEpsilon,
           "saturation drive: a stage that gained asks for no squeeze");

    // 1 - exp(-6 * 0.20) = 0.6988: a sixth of the way from clean toward fully hot
    // at 6 dB, monotone from there.
    check (std::abs (j37dsp::tapeSqueezeTarget (0.0f)) < kEpsilon,
           "saturation drive: the squeeze target starts at zero");
    check (std::abs (j37dsp::tapeSqueezeTarget (6.0f) - 0.6988f) < kEpsilon,
           "saturation drive: 6 dB of reduction asks for 0.6988 of squeeze");
    check (j37dsp::tapeSqueezeTarget (12.0f) > j37dsp::tapeSqueezeTarget (6.0f),
           "saturation drive: more reduction asks for more squeeze");
}

// The inter-track bleed: each channel pulled a fraction of the way toward the
// other track's delayed sample, plus the layout tables that set how much and how
// late. Also literal, and also checked in both directions.
void testTheTrackBleed()
{
    // No crosstalk is the identity - what a mono layout gets.
    {
        const auto frame = j37dsp::trackBleedFrame (0.5f, -0.25f, 0.9f, 0.9f, 0.0f);
        check (std::abs (frame.left - 0.5f) < kEpsilon && std::abs (frame.right + 0.25f) < kEpsilon,
               "track bleed: no crosstalk leaves both channels exactly as they were");
    }

    // 2-track at the shipping 0.020: a silent pair takes 1 % of what the other
    // track wrote, and each side takes the OTHER side's sample - the crossing.
    {
        const auto frame = j37dsp::trackBleedFrame (0.5f, -0.5f, 0.0f, 0.0f, 0.020f);
        check (std::abs (frame.left - 0.49f) < kEpsilon,
               "track bleed: the left channel moves toward the right track's level");
        check (std::abs (frame.right + 0.49f) < kEpsilon,
               "track bleed: the right channel moves toward the left track's level");
    }

    // 3-track leaks most (0.055): a neighbour at 1.0 on one side only.
    {
        const auto frame = j37dsp::trackBleedFrame (0.0f, 0.0f, 1.0f, 0.0f, 0.055f);
        check (std::abs (frame.left - 0.055f) < kEpsilon,
               "track bleed: the 3-track layout leaks 0.055 into the left channel");
        check (std::abs (frame.right) < kEpsilon,
               "track bleed: a silent neighbour contributes nothing to its own side");
    }

    // Symmetric: equal magnitudes in, equal magnitudes out - the image narrows
    // without either side gaining on the other.
    {
        const auto frame = j37dsp::trackBleedFrame (0.4f, -0.4f, -0.4f, 0.4f, 0.055f);
        check (std::abs (frame.left - (-frame.right)) < kEpsilon,
               "track bleed: the cross-feed is symmetric, so the image only narrows");
    }

    // A convex step: the extreme neighbour is approached, never overshot, so a
    // loud track cannot make the quiet one run away.
    {
        const auto frame = j37dsp::trackBleedFrame (0.0f, 0.0f, 1000.0f, -1000.0f, 0.055f);
        check (frame.left > 0.0f && frame.left < 1000.0f,
               "track bleed: the left channel lands between itself and its neighbour");
        check (frame.right < 0.0f && frame.right > -1000.0f,
               "track bleed: the right channel lands between itself and its neighbour");
        check (std::abs (frame.left - 55.0f) < 1.0e-2f,
               "track bleed: 5.5 percent of a 1000 neighbour is 55");
    }

    // The layout table itself, read back as numbers: three layouts, and the 2+3
    // deck is the one that leaks least because a whole track sits between.
    check (std::abs (j37dsp::kTrackCrosstalk[static_cast<std::size_t> (0)] - 0.020f) < kEpsilon
               && std::abs (j37dsp::kTrackCrosstalk[static_cast<std::size_t> (1)] - 0.010f) < kEpsilon
               && std::abs (j37dsp::kTrackCrosstalk[static_cast<std::size_t> (2)] - 0.055f) < kEpsilon,
           "track bleed: the crosstalk table is 0.020 / 0.010 / 0.055 by layout");
    check (j37dsp::kTrackCrosstalk[static_cast<std::size_t> (1)]
               < j37dsp::kTrackCrosstalk[static_cast<std::size_t> (0)]
               && j37dsp::kTrackCrosstalk[static_cast<std::size_t> (0)]
                      < j37dsp::kTrackCrosstalk[static_cast<std::size_t> (2)],
           "track bleed: the layout with a track between its channels leaks least");
    check (std::abs (j37dsp::kTrackSpacingMs[static_cast<std::size_t> (1)] - 0.042f) < kEpsilon,
           "track bleed: the 2+3 layout's leak arrives 0.042 ms late");
}

// The frame half of the anti-phase guard: the correlation envelope, the normaliser
// and the bounded engagement. Literal expectations, and the bound checked at both
// ends - a guard that let an inverted pair through is the bug this stage exists for.
void testTheAntiPhaseGuard()
{
    // Energy in the sum is positive, energy in the difference is negative, and a
    // pair split equally between them is zero.
    check (std::abs (j37dsp::antiPhaseFrameEnergy (1.0f, 0.0f) - 1.0f) < kEpsilon,
           "anti-phase: an in-phase pair puts its energy in the sum");
    check (std::abs (j37dsp::antiPhaseFrameEnergy (0.0f, 1.0f) + 1.0f) < kEpsilon,
           "anti-phase: an inverted pair puts its energy in the difference");
    check (std::abs (j37dsp::antiPhaseFrameEnergy (0.5f, 0.5f)) < kEpsilon,
           "anti-phase: a pair split evenly reads as no correlation either way");

    // The normaliser is the total energy: 1 for a full-scale in-phase pair, 0.5 for
    // a pair of two halves.
    check (std::abs (j37dsp::antiPhaseFrameMagnitude (1.0f, 0.0f) - 1.0f) < kEpsilon,
           "anti-phase: the normaliser is the frame's total energy");
    check (std::abs (j37dsp::antiPhaseFrameMagnitude (0.5f, 0.5f) - 0.5f) < kEpsilon,
           "anti-phase: half-scale sides carry half the magnitude");

    // Opposition: nothing for a healthy frame, all of it for a fully inverted pair,
    // 0.6 for three fifths (3 of 5), and the bound at both ends.
    check (std::abs (j37dsp::antiPhaseOpposition (1.0f, 1.0f)) < kEpsilon,
           "anti-phase: a frame with energy in the sum is not opposed at all");
    check (std::abs (j37dsp::antiPhaseOpposition (-1.0f, 1.0f) - 1.0f) < kEpsilon,
           "anti-phase: a fully inverted pair is opposed by 1");
    check (std::abs (j37dsp::antiPhaseOpposition (-3.0f, 5.0f) - 0.6f) < kEpsilon,
           "anti-phase: opposition is the ratio of difference energy to total");
    check (std::abs (j37dsp::antiPhaseOpposition (-20.0f, 1.0f) - 1.0f) < kEpsilon,
           "anti-phase: the opposition stops at 1, so the guard cannot over-rotate");
    check (std::abs (j37dsp::antiPhaseOpposition (0.0f, 0.0f)) < kEpsilon,
           "anti-phase: a silent frame is not opposed");
    check (std::abs (j37dsp::antiPhaseOpposition (-1.0f, 0.0f) - 1.0f) < kEpsilon,
           "anti-phase: the magnitude floor keeps a division by nothing out");

    // The one-poles, on a coefficient of 0.5: half the distance per frame.
    check (std::abs (j37dsp::antiPhaseTrackEnergy (0.0f, 1.0f, 0.5f) - 0.5f) < kEpsilon,
           "anti-phase: the energy envelope moves half way in one frame");
    check (std::abs (j37dsp::antiPhaseTrackEnergy (0.5f, 1.0f, 0.5f) - 0.75f) < kEpsilon,
           "anti-phase: the envelope is a one-pole, not a jump");
    check (std::abs (j37dsp::antiPhaseTrackMagnitude (0.0f, 1.0f, 0.5f) - 0.5f) < kEpsilon,
           "anti-phase: the normaliser smooths on the same pole");

    // ... and its floor: a frame of negative magnitude cannot drag the normaliser
    // to zero or below.
    {
        const float floored = j37dsp::antiPhaseTrackMagnitude (0.0f, -5.0f, 0.5f);
        check (floored > 0.0f && floored <= 1.0e-9f,
               "anti-phase: the normaliser is floored above zero");
    }

    // Engagement: on, it walks toward the opposition; off, it unwinds through the
    // same pole rather than switching (0.8 toward 1 is 0.9; 0.8 toward 0 is 0.4).
    check (std::abs (j37dsp::antiPhaseEngage (0.8f, 1.0f, 0.5f, true) - 0.9f) < kEpsilon,
           "anti-phase: the guard engages over its pole");
    check (std::abs (j37dsp::antiPhaseEngage (0.8f, 1.0f, 0.5f, false) - 0.4f) < kEpsilon,
           "anti-phase: switching the guard off unwinds it over the same pole");
    check (std::abs (j37dsp::antiPhaseEngage (0.0f, 0.0f, 0.5f, true)) < kEpsilon,
           "anti-phase: a clean frame is left exactly where it is");

    // The threshold: below 1e-5 the rotation is skipped, so a clean frame is bit
    // for bit the frame that arrived.
    check (! j37dsp::antiPhaseIsEngaged (1.0e-6f),
           "anti-phase: a correction of 1e-6 does not engage the bands");
    check (j37dsp::antiPhaseIsEngaged (1.0e-2f),
           "anti-phase: a real correction engages the bands");
}

// The width matrix and the track-width tilt that the medium imposes. Both pure, both
// literal, and both checked at their clamps.
void testTheStereoWidth()
{
    // The control's travel: 50 % is unity side, 100 % is twice it, and the end
    // stops clamp rather than running past the parameter's range.
    check (std::abs (j37dsp::stereoWidthFromControl (0.5f) - 1.0f) < kEpsilon,
           "width: 50 percent of the control is unity side");
    check (std::abs (j37dsp::stereoWidthFromControl (1.0f) - 2.0f) < kEpsilon,
           "width: full control is twice the side");
    check (std::abs (j37dsp::stereoWidthFromControl (1.5f) - 2.0f) < kEpsilon,
           "width: the control clamps at twice the side");
    check (std::abs (j37dsp::stereoWidthFromControl (-0.2f)) < kEpsilon,
           "width: a negative control clamps to mono");

    // Unity is the identity - the frame the tape produced, width untouched.
    {
        const auto frame = j37dsp::stereoWidthFrame (0.75f, -0.25f, 1.0f);
        check (std::abs (frame.left - 0.75f) < kEpsilon
                   && std::abs (frame.right + 0.25f) < kEpsilon,
               "width: a coefficient of 1 leaves the pair exactly as it was");
    }

    // Zero folds both sides onto the mid signal, which is 0.5 of the sum.
    {
        const auto frame = j37dsp::stereoWidthFrame (1.0f, 0.0f, 0.0f);
        check (std::abs (frame.left - 0.5f) < kEpsilon
                   && std::abs (frame.right - 0.5f) < kEpsilon,
               "width: a coefficient of 0 folds the pair to mono at 0.5 of the sum");
    }

    // Twice the side: a hard-left frame becomes 1.5 / -0.5 - the mid stays put and
    // the difference doubles.
    {
        const auto frame = j37dsp::stereoWidthFrame (1.0f, 0.0f, 2.0f);
        check (std::abs (frame.left - 1.5f) < kEpsilon
                   && std::abs (frame.right + 0.5f) < kEpsilon,
               "width: a coefficient of 2 doubles the side around the same mid");
    }

    // A fully inverted pair at unity stays inverted but finite: the matrix is not a
    // guard and must not quietly repair one.
    {
        const auto frame = j37dsp::stereoWidthFrame (1.0f, -1.0f, 1.0f);
        check (std::abs (frame.left - 1.0f) < kEpsilon
                   && std::abs (frame.right + 1.0f) < kEpsilon,
               "width: the matrix does not touch opposition - that is the guard's job");
    }

    // The track-width tilt: the reference layout is exactly 1.0, a three-track deck
    // (0.82) lands at 0.883, and both ends clamp.
    check (std::abs (j37dsp::trackWidthTilt (1.0f) - 1.0f) < kEpsilon,
           "width: the two-track reference layout tilts the bottom end by nothing");
    check (std::abs (j37dsp::trackWidthTilt (0.82f) - 0.883f) < kEpsilon,
           "width: a three-track deck tilts 0.883, not the full 0.82");
    check (std::abs (j37dsp::trackWidthTilt (0.5f) - 0.75f) < kEpsilon,
           "width: the narrowest tilt clamps at 0.75");
    check (std::abs (j37dsp::trackWidthTilt (2.0f) - 1.15f) < kEpsilon,
           "width: the widest tilt clamps at 1.15");
    check (j37dsp::trackWidthTilt (1.00f) > j37dsp::trackWidthTilt (0.82f),
           "width: a narrower track tilts the bottom end down");
}

int run()
{
    testPlayIsSteady();
    testStopCoastsToRestAndStays();
    testStopIsLinearInTime();
    testStartFromRest();
    testStartOnRunningMachine();
    testStartCatchesACoast();
    testStartArmsOnAParkedDaw();
    testArmedStartResumesWhereTheCoastStopped();
    testArmedStartFollowsTheHostBackDown();
    testAParkedHostOnlyHoldsStart();
    testAHeldSpindownOutranksTheArm();
    testSpindownRunsThePlatterDown();
    testSpindownFromStopBringsItUp();
    testTapeSpeedScalesTheCapstan();
    testVinylSpeedScalesThePlatter();
    testTempoScalesEveryGesture();
    testTheSettingsCompose();
    testEngineFacingProperties();
    testDurationsAndScalesAreSane();
    testRepitchIsIdentityAtSpeed();
    testRepitchBendsByThePlatter();
    testRepitchSpindownBendsDeep();
    testRepitchReturnsToSyncAfterAGesture();
    testRepitchSurvivesANonFinitePlatter();

    testTheTransportFrame();

    testTheSaturationDrive();
    testTheTrackBleed();

    testTheAntiPhaseGuard();
    testTheStereoWidth();

    if (failures == 0)
        std::printf ("TRANSPORT CHECK PASSED (0 failures)\n");
    else
        std::printf ("TRANSPORT CHECK FAILED (%d)\n", failures);

    return failures == 0 ? 0 : 1;
}
} // namespace

int main() { return run(); }
