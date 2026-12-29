// =============================================================================
//  The parameter table: the 23 groups createParameterLayout() is built from, and
//  the four range constants they are built with.
//
//  Moved out of PluginProcessor.cpp, prose and all, by matching its exact text. The
//  table is 1,300 lines of what is essentially DATA - one registration per
//  parameter, each with the note that says what it does - and it was sitting in the
//  middle of the signal path, which is the file a reader opens to find out what the
//  machine does to the audio.
//
//  Nothing about the table changed, and that is the whole safety argument: a saved
//  session, a factory preset and a host's automation all address parameters by name,
//  and the order the groups are called in IS the table's order. The groups keep
//  their bodies, their order and their call order.
//
//  Two things had to travel with it, both of them things only it used:
//
//    * createParameterLayout() itself. It is declared in PluginProcessor.h (the
//      constructor's initialiser list calls it), so it needs no header of its own -
//      just this file, where the groups it calls are.
//    * minTrack, maxTrack, minInputDb and maxInputDb, the four range constants. They
//      were in the processor's file-local namespace and read by nothing after the
//      table left, so they left with it - which is what keeps this a move rather
//      than a copy: a constant in two files is two constants.
//
//  tests/state/extract.py cuts the groups, the constants and createParameterLayout()
//  out of THIS file and compiles them, and counts the parameters they build (111) -
//  so a group that stops being extracted is a failing check rather than a table that
//  quietly holds fewer parameters than the plugin has.
// =============================================================================
#include "PluginProcessor.h"

namespace
{
    constexpr float minTrack = 0.0f;
    constexpr float maxTrack = 1.0f;

    // Symmetric decibel range shared by the input and output stage controls.
    constexpr float minInputDb = -32.0f;
    constexpr float maxInputDb = 32.0f;
}

//==============================================================================
//  The parameter table, built in groups.
//
//  createParameterLayout() used to be one 1,100-line function: 111 parameters,
//  the full comment for each, and nothing between them to say where the deck ended
//  and the vinyl stage began. It is now a short function that calls one function
//  per group, so a group can be read on its own and a new parameter has an obvious
//  place to go.
//
//  The split is a move, not a rewrite: every line of every group is the text that
//  was already here, at the same indentation, and the groups are called in the
//  order the parameters were declared in - so the parameter list, and with it every
//  saved session and preset, is unchanged.
//
//  tests/state/extract.py cuts these functions out by name and compiles them
//  verbatim against a stub of the toolkit, which is how the saved-state round trip
//  is checked without JUCE. Renaming one, or adding a group without registering it
//  there, fails that harness loudly rather than quietly leaving a parameter
//  unmeasured.
//==============================================================================
namespace
{
    using ParamLayout = juce::AudioProcessorValueTreeState::ParameterLayout;

    // Knob taper only. This skew shapes how knob travel maps onto the parameter value;
    // it has nothing to do with the sound. The analogue nonlinearity lives in the DSP
    // itself (the power curves and the stacked tanh stages in processBlock), which are
    // deliberately NOT linearised - see the note there.
    //
    // The skew is centred low so the gentle end of each control gets more travel, which
    // is where an analogue control is actually judged, while still reaching its maximum.
    juce::NormalisableRange<float> percentageRange (float centre)
    {
        juce::NormalisableRange<float> range (minTrack, maxTrack, 0.001f);
        range.setSkewForCentre (centre);
        return range;
    }

    /** The panel-wide monitors: the two trims, bypass, DELTA listen, polarity and
        the AUTO GAIN switch. Everything here acts on the finished signal rather than
        on one stage of the machine.
    */
    void addMonitorControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "input", 1 }, "Input",
                                                                juce::NormalisableRange<float> (minInputDb, maxInputDb, 0.1f),
                                                                0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "output", 1 }, "Output",
                                                                juce::NormalisableRange<float> (minInputDb, maxInputDb, 0.1f),
                                                                0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 },
                                                                "Bypass", false));
        // DELTA listen: when on, the output becomes wet minus the machine's own dry
        // signal - only what the machine itself adds (harmonics, glue, transport
        // wander) is heard. The reference is the input after the INPUT trim and the
        // input glue compressor, scaled by the same stage gain the wet leg gets, so
        // every gain in the machine cancels in the subtraction: MIX 0 monitors as
        // silence, which is its own sanity check. Both legs are formed on the SAME
        // frame further up in this very loop, so the difference is phase-perfect at
        // every oversampling factor with no compensation delay of its own. The
        // mode is ramped, so pressing DELTA is a fade between two monitor positions
        // rather than a step, and a bypassed machine fades the difference to silence
        // over the BYPASS ramp instead of snapping back to the dry signal.
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "delta", 1 },
                                                                "Delta Listen", false));
        // POLARITY INVERT: a mastering staple. A full polarity flip on the output, so a
        // 180-degree mis-wiring between two sources can be corrected without re-patching.
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "polarity", 1 },
                                                                "Polarity Invert", false));
    }

    /** The subharmonic generator, the stereo width control and the anti-phase
        guard's switch.
    */
    void addSubFundAndWidthControls (ParamLayout& layout)
    {
        // SUBFUND: the subharmonic generator. Every other stage here makes overtones - a
        // 100 Hz note gains 200, 300, 400 Hz. This one produces the subharmonic series:
        // an 8-stage downward harmonic cascade (1/2, 1/3, 1/4, 1/5, 1/6, 1/7, 1/8, 1/9)
        // with analogue saturation in the other direction. When the fundamental frequency
        // permits, up to 8 subharmonics are synthesized; stages falling below the audible
        // threshold (< 14-22 Hz) are smoothly attenuated to prevent subsonic DC rumble.
        // See SubharmonicGenerator.
        //
        // Defaults to OFF: it is a colour, not a correction, and a plugin should not add
        // subharmonic weight to every session that has not asked for it.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "subfund", 1 },
                                                                "Sub-Fundamental",
                                                                juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
                                                                0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        // WIDTH at 50 percent is natural stereo width. It scales SIDE from 0x
        // (dual mono) through 1x (natural) to 2x (extra-wide), preserving MID.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "stereo_width", 1 },
                                                                "Stereo Width",
                                                                juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
                                                                0.5f,
                                                                juce::AudioParameterFloatAttributes()
                                                                    .withLabel ("%")
                                                                    .withStringFromValueFunction ([] (float v, int) {
                                                                        return juce::String (v * 100.0f, 0);
                                                                    })
                                                                    .withValueFromStringFunction ([] (const juce::String& text) {
                                                                        return text.getFloatValue() / 100.0f;
                                                                    })));

        // -------------------------------------------------------------------------
        //  The anti-phase guard's switch.
        //
        //  The guard catches the one fault that is INAUDIBLE where it is created and
        //  catastrophic where it lands: two sides in opposite polarity sound like a
        //  wide stereo image until something sums them, and then the centre and the
        //  low end disappear. It is on by default and should stay on - but "should"
        //  is not "cannot be turned off": a user with a genuinely phase-inverted
        //  source (a mis-wired cable they intend to keep, a creative mid/side rig, a
        //  deliberate out-of-phase effect chain) needs the plugin to pass it through
        //  untouched rather than quietly narrow the image over a second.
        //
        //  A parameter rather than a member of the editor for the same reason the
        //  language is one: it is saved with the session, restored with it and
        //  undone with it, and there is no second settings store to keep in step
        //  with the host's idea of the project. It is deliberately NOT presettable -
        //  it is a protection, not a sound, and a factory preset must not be able to
        //  switch a safety net off behind the user's back (see
        //  intentionallyNotPresettable in the constructor).
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "anti_phase_guard", 1 },
                                                                "Anti-Phase Guard", true));
    }

    /** The deck itself: the stock and the speed, the instrument voicing, the drive
        and bias of the record head, the oversampling switch, the brightness macro,
        the transport modulation, MIX, the track model and the speed/eq macro.
    */
    void addDeckControls (ParamLayout& layout)
    {
        // Every parameter carries a versioned ParameterID. The plain-String constructor
        // the controls below used before is deprecated in JUCE 9 and, more importantly,
        // it leaves the parameter unversioned, so a host has no way to tell a future
        // meaning change from the current one. The id strings are unchanged, so saved
        // sessions and presets resolve exactly as before.
        // The stocks come from tapeStockNames in PluginProcessor.h, which the panel's
        // combo box reads too. Spelling them out here separately is how the two drifted
        // apart once already - see the note on that list for what that looked like.
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "tape_type", 1 }, "Tape Type",
                                                                tapeStockNameList(),
                                                                0));
        //  OFF is appended LAST, like every other model list's: the choice index
        //  IS the preset ABI, so inserting an entry would load a different speed
        //  into every saved session. OFF means the speed is not modelled at all -
        //  the machine keeps its reference response whatever the capstan is doing,
        //  which is the state the three speeds are heard against.
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "speed", 1 }, "Speed",
                                                                juce::StringArray { "7.5 ips", "15 ips", "30 ips", "Off" },
                                                                1));

        // DRIVE defaults to the studio-default 30 percent: an audible but polite
        // thickening that leaves a mastered mix believable. The old 42 read "hot out
        // of the box" and made every fresh instance fight the mix it was dropped on.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "drive", 1 }, "Drive", percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        // BIAS defaults to 42 percent, close to the flattest, most transparent part
        // of the transfer curve: a fresh instance is audibly neutral until the user
        // asks for the edge (low) or the warmth (high). The old 36 sat on the edgy
        // slope, so "doing nothing" was never actually nothing.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "bias", 1 }, "Bias", percentageRange (0.40f), 0.42f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        // OVERSAMPLING: a host-visible quality switch. OFF keeps the latency at zero;
        // 2x/4x run the tape engine at a higher internal rate so the magnetic shaper
        // aliases far less, and the added filter delay is reported to the host.
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "oversampling", 1 },
                                                                "Oversampling",
                                                                juce::StringArray { "Off", "2x", "4x", "8x" },
                                                                0));

        // The parameter ID stays "tone" so existing saved sessions still resolve it; only the
        // name shown in the host and on the panel is BRIGHTNESS. Artists reach for brightness
        // first, and "tone" is vague enough that it reads as a different thing (tilt, midrange,
        // character) depending on who is looking at it.
        // BRIGHTNESS defaults to its neutral pivot. With the tilt design the middle
        // of the travel now leaves the spectral balance untouched, and 58 would print
        // a +4 dB smile on every fresh instance before the user touched anything.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "tone", 1 }, "Brightness", percentageRange (0.50f), 0.50f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "wow", 1 }, "Wow", percentageRange (0.35f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "flutter", 1 }, "Flutter", percentageRange (0.35f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // MIX is a true crossfade from 0 % (pure dry) to 100 % (pure wet), default 50 %.
        //
        // The range is 0..100 so the stored number is the percentage the panel shows.
        // Two consequences are handled elsewhere and one is not handled here at all:
        //
        //   - Saved states and presets are migrated on load, by migrateStateFormat().
        //   - Factory presets store raw values, which is what the tree expects.
        //   - AUTOMATION LANES ALREADY WRITTEN IN A SAVED PROJECT cannot be migrated
        //     from inside the plugin. The host owns those numbers and hands them over
        //     already scaled, so an old lane spanning 0..1 now sweeps 0%..1% and the
        //     effect all but vanishes. The ParameterID version below is the only
        //     signal a host gets that this parameter's meaning changed, and it is why
        //     it is spelled { "mix", 1 } rather than left as a bare id: hosts that
        //     support parameter mapping use it to offer a conversion. They are not
        //     obliged to, so opening an old project may need MIX re-recorded or the
        //     lane scaled by hand. That is a deliberate, documented limitation -
        //     there is no portable way for a plugin to rescale its own automation.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "mix", 1 }, "Mix",
                                                                juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
                                                                100.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // -------------------------------------------------------------------------
        //  MODELED TRACKS - the track layout of the machine.
        //
        //  A tape machine is not one wide track: it is a number of narrow parallel
        //  tracks on the same tape, recorded by a head with that many gaps and read
        //  by the same. Which layout the machine has changes the sound in ways that
        //  are not a trim, because they are geometric:
        //
        //    2      a stereo deck: two tracks, one per channel, each with the full
        //           width of its half of the tape. The most low end per channel and
        //           the least crosstalk - there is nothing adjacent to leak from.
        //
        //    2+3    a FOUR-track deck used as two, on tracks 2 and 3. There is a
        //           whole track's worth of tape between the two channels, so the
        //           spacing is the widest of the three and the channels are the most
        //           separated - but the two unused tracks (1 and 4) still carry the
        //           guard band and its own fringing, which is why this is not the
        //           same thing as "2 with more separation".
        //
        //    3      a three-track deck: three narrow tracks, so each one is NARROWER
        //           than either layout above. A narrower track has less low end and
        //           a noticeably higher noise floor for the same tape, and the two
        //           adjacent tracks are close enough that the head's fringing field
        //           reaches them - so the crosstalk is the highest of the three.
        //
        //  The model applies three things, all of them consequences of the geometry:
        //
        //    - the track WIDTH, which scales the low end and the noise floor
        //    - the CROSSTALK between the two channels, from the head's fringing
        //    - the SPACING, which is what the crosstalk's own delay/phase depends on
        //
        //  Default 2, which is the two-track stereo deck every earlier build assumed,
        //  so an existing session loads the machine it was saved with.
        // -------------------------------------------------------------------------
        //  OFF is appended LAST, like every other model list's (see
        //  tapeStockNames): the choice index IS the preset ABI, so inserting an
        //  entry at the front would silently load a different layout into every
        //  saved session. OFF means the geometry is not modelled at all - no
        //  width loss, no crosstalk, no spacing delay - which is the reference
        //  state for hearing what the track layout contributes.
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "tracks", 1 },
                                                                "Modeled Tracks",
                                                                juce::StringArray { "2", "2+3", "3", "Off" },
                                                                0));

        // TONE is the added macro: a crossfade BETWEEN TAPE SETTINGS rather than between
        // dry and wet. At 0 % the transport behaves like the classic slow machine - soft
        // head damping, gentle roll-off, warmer wow. At 100 % it behaves like the fast
        // machine - open top end, wider head-gap pole, tighter flutter. Everything the
        // SPEED switch and the head electronics set is blended between those two states,
        // which is exactly how the machine's own speed/eq macro behaves on the hardware.
        // The ID is "character" because "tone" is already taken by Brightness above.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "character", 1 }, "Tone", percentageRange (0.50f), 0.50f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
    }

    /** The second playback head: its spacing, how much of it is returned and where
        the feedback goes.
    */
    void addTapeDelayControls (ParamLayout& layout)
    {
        // -------------------------------------------------------------------------
        //  Tape delay.
        //
        //  A second playback head spaced away from the record head, which is what a
        //  spare head on a real deck IS: the tape takes time to travel between them,
        //  so the same signal comes back a fixed interval later. The interval is set
        //  by the gap and the speed, which is why the control is in milliseconds.
        //
        //  The range is short on purpose. This is not a dub delay: at 15 ips a real
        //  head spacing gives tens of milliseconds, and the point is the slap and the
        //  comb colour a second head adds to a tape sound, not an echo unit. Default
        //  0 - a fresh instance has no second head engaged.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "delay_time", 1 }, "Delay",
                                                                juce::NormalisableRange<float> (0.0f, 1000.0f, 0.1f),
                                                                0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("ms")));
        // How much of the delayed signal is returned. 0 leaves the delay inaudible
        // even with a time set, so the two controls cannot fight: TIME says where the
        // head is, LEVEL says how loud its output is.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "delay_feedback", 1 }, "Delay Level",
                                                                percentageRange (0.40f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // -------------------------------------------------------------------------
        //  PING-PONG - where the second head's feedback goes.
        //
        //  At 0 the repeat is written back into its OWN channel, so the echoes stay
        //  where they started: a normal tape slap. At 100 the repeat is written into
        //  the OTHER channel, so each pass arrives on the opposite side and the
        //  echoes alternate left, right, left - the classic ping-pong.
        //
        //  In between it is a genuine crossfade rather than a switch: the feedback is
        //  split between the two lines in proportion to the control, so the echoes
        //  MOVE across the image as the knob turns instead of jumping. The two
        //  partial writes always sum to the same amount, which is why the total
        //  energy - and therefore the decay of the repeats - does not change as the
        //  control sweeps. Only their position does.
        //
        //  It is not a second delay unit. It is the SAME head, read on the other side
        //  of the machine, which is what ping-pong physically is when two heads are
        //  wired across a stereo pair.
        //
        //  Default 0 - every earlier build behaved this way, so an existing session
        //  loads the delay it was saved with.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "delay_pingpong", 1 }, "Ping-Pong",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // -------------------------------------------------------------------------
        //  DELAY TONE - the colour of the repeats, independent of the machine.
        //
        //  The character switch sets what the repeats ARE (tape, BBD, modern);
        //  TONE says where their energy sits. It is a tilt around 2.5 kHz: at 50
        //  percent the two legs are equal and the control is neutral, above it
        //  the repeats lean dark, below it they lean bright. This is the one
        //  colour control that means the same thing on all three machines - the
        //  old damping was tied to the tape's own tone and could not brighten a
        //  BBD or a modern repeat.
        //
        //  Default 50 - the neutral position, so an existing session loads the
        //  repeats it had.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "delay_tone", 1 }, "Delay Tone",
                                                                percentageRange (0.50f), 0.50f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // -------------------------------------------------------------------------
        //  LOW CUT - a high-pass at the head of the repeat path.
        //
        //  Feedback accumulates whatever is in the loop, and low frequencies
        //  accumulate most: a long delay with feedback turns a bass note into a
        //  rising cloud. 80 Hz is below the fundamental of most programme and
        //  above the rumble a desk does not want to repeat. The range reaches 500
        //  Hz for a deliberately thin, telephone-like echo.
        //
        //  Default 80 Hz.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "delay_lowcut", 1 }, "Delay Low Cut",
                                                                juce::NormalisableRange<float> (20.0f, 1000.0f, 1.0f),
                                                                80.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("Hz")));

        // -------------------------------------------------------------------------
        //  DLY DAMP - a low-pass in the FEEDBACK path only.
        //
        //  LOW CUT removes the bottom before the first repeat; this removes the
        //  top of every pass after it. The distinction matters: DLY TONE is an
        //  output tilt and deliberately sits outside the loop so a bright setting
        //  cannot lift the feedback above unity. DAMP is inside the loop, so a
        //  long MODERN or BBD delay can lose its edge instead of stacking into a
        //  metallic ring, while the first repeat keeps the colour the user dialled.
        //
        //  Default 0 - fully open, so a session saved before this control loads
        //  the repeat it had.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "delay_damp", 1 }, "Delay Damping",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
    }

    /** The inter-channel tape offset and the machine's noise floor.
    */
    void addOffsetAndNoiseControls (ParamLayout& layout)
    {
        // -------------------------------------------------------------------------
        //  Stereo tape offset (ST OFFSET).
        //
        //  On a real stereo deck the two tracks are recorded by separate head gaps a
        //  fraction of a millimetre apart, and the tape skews slightly across them.
        //  The result is that the two channels are not perfectly time-aligned: one
        //  lags the other by a few tens of microseconds. It is a small effect and it
        //  is a large part of why a tape bounce sounds wide rather than merely
        //  equalised.
        //
        //  The control sets that inter-channel delay directly in microseconds,
        //  positive meaning the right channel lags. It is kept well under a
        //  millisecond so it reads as width and never as an echo or a phase fault.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "st_offset", 1 }, "ST Offset",
                                                                juce::NormalisableRange<float> (-500.0f, 500.0f, 1.0f),
                                                                0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("us")));

        // -------------------------------------------------------------------------
        //  Noise floor level.
        //
        //  TAPE TYPE sets the machine's own hiss floor as part of its character and
        //  that is untouched. This is a trim ON TOP of it, so the floor can be lifted
        //  for effect (a deliberately dirty bounce) or pulled to a clinical black
        //  without changing which stock is loaded. 50 percent is exactly the
        //  formula's own floor - the neutral position, not a change.
        // -------------------------------------------------------------------------
        // NOISE is the MIX of every noise source the machine makes: how much of the
        // noise section sits in the final output, exactly as MIX is how much of the
        // tape section does. NOISE LVL is the level of the sources themselves - it
        // trims the tape floor and the vinyl noise together, because they are one
        // noise department rather than two.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "noise", 1 }, "Noise Mix",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "noise_lvl", 1 }, "Noise Level",
                                                                percentageRange (0.50f), 1.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
    }

    /** The transport itself - STOP / PLAY / START and the momentary spindown -
        plus the panel's own interface clicks.
    */
    void addTransportControls (ParamLayout& layout)
    {
        //  Transport state: STOP / PLAY / START.
        //
        //  Three states rather than a play/stop pair, because a tape deck has three:
        //
        //    STOP  - the capstan is braked to rest and stays there. A machine that
        //            is not moving passes nothing, so the plugin is SILENT: no tape,
        //            no dry input, no hiss, no delay tail. Pressing STOP again spins
        //            the machine back up.
        //    PLAY  - normal running, which is where START settles.
        //    START - the engagement gesture: the capstan comes up to speed over
        //            about 1.1 s and the state advances to PLAY by itself. It is a
        //            SPIN-UP and nothing else: pressed on a machine that is already
        //            running there is nothing left to drive, so the state settles
        //            straight into PLAY - no brake first, which would make the key
        //            a re-cue rather than a start. The durations live in
        //            TransportRig, with the reason they are durations rather than
        //            one-pole time constants, and with the TAPE SPEED / VINYL SPEED
        //            / tempo scales that move them with the deck's own settings.
        //            Pressed while the HOST's transport is parked it ARMS the key
        //            instead of running it - the machine waits at rest until the
        //            DAW rolls - because a take belongs to the DAW and a spin-up
        //            spent on a pause is a spin-up wasted. The state stays START
        //            while it waits, which is what keeps the key lit; the engine
        //            publishes the arm beside it so the panel can say so (see
        //            armedForHost in TransportRig).
        //
        //  What the transport moves is the machine's LEVEL, its modulation and its
        //  speed response (the same character mapping the SPEED control uses), all
        //  following one number - the platter's speed - and the programme's PITCH
        //  moves with it, because the repitch stage reads the finished frame back
        //  at that same number: a coast walks the material down through the
        //  octaves and a spin-up walks it back. STOP is still a coast to silence,
        //  since the gate is what stops the sound, but it is a DJ-style bend on
        //  the way there rather than the fade it used to be.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "transport", 1 }, "Transport",
                                                                juce::StringArray { "Stop", "Play", "Start" },
                                                                1));

        // -------------------------------------------------------------------------
        //  SPINDOWN - the momentary hold, exposed as a host-visible parameter.
        //
        //  A bool rather than a fourth entry in the transport choice, because it
        //  ACTS on the transport rather than replacing it: held, the platter runs
        //  down under the current transport, and released, it spins back up and the
        //  transport settles into Play. As a parameter it can be automated (a
        //  spindown at the end of a section is a real production move /
        //  and it survives in the preset state, which is what makes the editor's
        //  momentary button and a saved automation lane the same thing.
        //
        //  The editor's button writes it through the attached ButtonAttachment, so
        //  the button and the host cannot disagree about whether it is held.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "spindown", 1 },
                                                                "Spindown", false));

        // -------------------------------------------------------------------------
        //  UI SOUNDS - the panel's own interface clicks.
        //
        //  A host-visible parameter rather than a private editor flag, so the choice
        //  survives in the session and in a preset, and so it is automatable like
        //  every other setting. The editor reads it and enables its sound engine.
        //
        //  Default OFF. A plugin that starts ticking the moment a window opens is a
        //  plugin that gets uninstalled, and this is a studio tool - the sounds are
        //  there for the people who want a hardware feel, not imposed on the people
        //  who do not.
        //
        //  It lives on the SETTINGS tab beside GL and OVERSAMPLING, because it is
        //  the same KIND of switch: an engine-level preference rather than a control
        //  that shapes the sound.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "ui_sounds", 1 },
                                                                "UI Sounds", false));

        // -------------------------------------------------------------------------
        //  OSC - the note generator on the deck, and the module's own switch.
        //
        //  The panel's ring picks a note by where the ball lands; while this switch
        //  is ON the engine synthesises that note and feeds it into the machine's
        //  INPUT - not onto the output - so the tape, the mix and the output stage
        //  the user has dialled are what shape it. With the switch off the ring is
        //  still on the panel but parks on the note it last played, and nothing is
        //  generated.
        //
        //  ON is also what publishes the module over OSC: every landing is sent as
        //  /mibox/osc/note, encoded by the codec in Source/Net and addressed through
        //  its Surface, so the address the panel publishes is the map's own. Like
        //  BYPASS and DELTA it is a listening state rather than a property of a
        //  sound, so no factory preset states it (see intentionallyNotPresettable).
        //
        //  The switch sits in the header's switch row, beside BYPASS / DELTA /
        //  POLARITY / AUTO GAIN, because that is where the machine's whole-state
        //  switches live on this panel.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "osc_on", 1 },
                                                                "OSC", false));
    }

    /** The musical reference and the optional pitch correction that quantises
        towards it.
    */
    void addTuningControls (ParamLayout& layout)
    {
        // Musical reference and optional pitch correction. The correction is deliberately
        // opt-in through TUNE AMOUNT and uses the selected key as a quantisation grid; at
        // zero amount the detector remains idle and the signal is bit-for-bit unchanged by
        // this stage. There is no separate on/off: zero IS off.
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "tuning_tonic", 1 },
                                                                  "Tonic",
                                                                  juce::StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" },
                                                                  0));
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "tuning_mode", 1 },
                                                                  "Mode",
                                                                  juce::StringArray { "Chromatic", "Major", "Minor", "Dorian", "Pentatonic Major", "Pentatonic Minor" },
                                                                  0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "autotune_amount", 1 },
                                                                  "Auto Tune Amount",
                                                                  juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
                                                                  0.0f));

        // SPEED is the time constant of the correction, separate from its depth.
        // Coupling the two (as this stage used to) meant the only way to get a
        // deeper pull was also to make it faster, which is exactly how a corrector
        // starts to sound like a synthesizer. 50 percent is about 13 ms at 48 kHz;
        // 100 percent is a 1 ms snap and 0 percent a 100 ms glide.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "autotune_speed", 1 },
                                                                  "Auto Tune Speed",
                                                                  percentageRange (0.50f), 0.50f,
                                                                  juce::AudioParameterFloatAttributes().withLabel ("%")));

        // TOLERANCE is the dead zone around the target, in cents. At the default
        // 10 cents a reading that is already close enough is left bit-for-bit
        // alone, which is what keeps a performance human; 0 corrects everything
        // and 50 lets a wide vibrato through untouched.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "autotune_tolerance", 1 },
                                                                  "Auto Tune Tolerance",
                                                                  juce::NormalisableRange<float> (0.0f, 50.0f, 0.5f),
                                                                  10.0f,
                                                                  juce::AudioParameterFloatAttributes().withLabel ("ct")));

        // GATE is the confidence the detector must reach before correction is
        // trusted. Raising it leaves breath, noise and ambiguous chords alone at
        // the cost of missing quiet notes; lowering it follows more material but
        // can chase a reading that is not a pitch.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "autotune_gate", 1 },
                                                                  "Auto Tune Gate",
                                                                  percentageRange (0.50f), 0.50f,
                                                                  juce::AudioParameterFloatAttributes().withLabel ("%")));

        // RANGE is the corrector's grip: how far, in semitones, it may pull a
        // reading toward the note the key asks for. One semitone is the default
        // and the classic behaviour - a corrector lands a note on the grid rather
        // than transposing it - while larger values let a scale (or a deliberately
        // heavy correction) travel further. Twelve is the whole octave.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "autotune_range", 1 },
                                                                  "Auto Tune Range",
                                                                  juce::NormalisableRange<float> (1.0f, 12.0f, 1.0f),
                                                                  1.0f,
                                                                  juce::AudioParameterFloatAttributes().withLabel ("st")));

        // OCTAVE transposes the corrected result by whole octaves, after RANGE has
        // taken its grip. It is separate from RANGE because the two answer
        // different questions: RANGE is how far off the target a reading may be,
        // OCTAVE is where the target sits. Zero is no transposition. One octave
        // either way is what the granular shifter can read (0.5..2); a wider
        // control would be a number that silently stops moving.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "autotune_octave", 1 },
                                                                  "Auto Tune Octave",
                                                                  juce::NormalisableRange<float> (-1.0f, 1.0f, 1.0f),
                                                                  0.0f,
                                                                  juce::AudioParameterFloatAttributes().withLabel ("oct")));
    }

    /** The interface language.
    */
    void addLanguageControl (ParamLayout& layout)
    {
        // -------------------------------------------------------------------------
        //  Language.
        //
        //  A parameter rather than a member of the editor for one reason that
        //  matters: persistence. A language held in the editor is lost the moment the
        //  user closes the plugin, and a plugin that forgets how to speak Ukrainian
        //  every time it is reopened is not a translation. As a parameter it is saved
        //  with the session, restored with it, and carried by the host's own state
        //  handling - no ApplicationProperties, no separate settings file, and
        //  nothing to keep in step with the host's idea of the project.
        //
        //  It is deliberately NOT part of a preset: a factory preset is a sound, and
        //  the person who loads it may not read the language it was written in. It is
        //  listed as intentionally not presettable for the same reason ui_sounds is.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "language", 1 },
                                                                  "Language",
                                                                  juce::StringArray { "English",
                                                                      juce::CharPointer_UTF8 ("\xd0\xa3\xd0\xba\xd1\x80\xd0\xb0\xd1\x97\xd0\xbd\xd1\x81\xd1\x8c\xd0\xba\xd0\xb0") },
                                                                  0));
    }

    /** The eight dedicated saturation modules (VALVE, PENTODE, TRIODE,
        TRANSISTOR, TRANSFORMER, FOLD, GLASS, DIGITAL): each owns its own
        DRIVE, BIAS, and TONE controls independently of the TAPE deck.
    */
    void addSaturationMixControls (ParamLayout& layout)
    {
        const auto pct = juce::AudioParameterFloatAttributes().withLabel ("%");

        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_valve_drive", 1 }, "Valve Drive", percentageRange (0.35f), 0.35f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_valve_bias", 1 }, "Valve Bias", percentageRange (0.50f), 0.50f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_valve_tone", 1 }, "Valve Tone", percentageRange (0.50f), 0.50f, pct));

        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_pentode_drive", 1 }, "Pentode Drive", percentageRange (0.35f), 0.35f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_pentode_bias", 1 }, "Pentode Bias", percentageRange (0.50f), 0.50f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_pentode_tone", 1 }, "Pentode Tone", percentageRange (0.50f), 0.50f, pct));

        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_triode_drive", 1 }, "Triode Drive", percentageRange (0.35f), 0.35f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_triode_bias", 1 }, "Triode Bias", percentageRange (0.50f), 0.50f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_triode_tone", 1 }, "Triode Tone", percentageRange (0.50f), 0.50f, pct));

        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_transistor_drive", 1 }, "Transistor Drive", percentageRange (0.35f), 0.35f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_transistor_bias", 1 }, "Transistor Bias", percentageRange (0.50f), 0.50f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_transistor_tone", 1 }, "Transistor Tone", percentageRange (0.50f), 0.50f, pct));

        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_transformer_drive", 1 }, "Transformer Drive", percentageRange (0.35f), 0.35f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_transformer_bias", 1 }, "Transformer Bias", percentageRange (0.50f), 0.50f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_transformer_tone", 1 }, "Transformer Tone", percentageRange (0.50f), 0.50f, pct));

        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_fold_drive", 1 }, "Fold Drive", percentageRange (0.35f), 0.35f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_fold_bias", 1 }, "Fold Bias", percentageRange (0.50f), 0.50f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_fold_tone", 1 }, "Fold Tone", percentageRange (0.50f), 0.50f, pct));

        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_glass_drive", 1 }, "Glass Drive", percentageRange (0.35f), 0.35f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_glass_bias", 1 }, "Glass Bias", percentageRange (0.50f), 0.50f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_glass_tone", 1 }, "Glass Tone", percentageRange (0.50f), 0.50f, pct));

        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_digital_drive", 1 }, "Digital Drive", percentageRange (0.35f), 0.35f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_digital_bias", 1 }, "Digital Bias", percentageRange (0.50f), 0.50f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sat_digital_tone", 1 }, "Digital Tone", percentageRange (0.50f), 0.50f, pct));
    }

    /** The guitar-amplifier features - SAG, PRESENCE, CABINET and AMP BIAS.
    */
    void addAmpVoicingControls (ParamLayout& layout)
    {
        // -------------------------------------------------------------------------
        //  Guitar-amplifier features. See AmpVoicing for what each one is.
        //
        //  They are OFF by default: the plugin is calibrated as a tape machine, and an
        //  amp's cabinet and sag on a mastering bus would be a surprise rather than a
        //  feature. They are there for the sources that want them.
        // -------------------------------------------------------------------------
        // SAG: how much the supply droops under sustained demand. 0 is a stiff,
        // regulated supply (no give at all); 100 is a small amp being leaned on hard.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sag", 1 }, "Sag",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        // PRESENCE: the feedback network's top-end lift, applied after the clipping.
        // 50 percent is the flat, neutral position; above it sharpens, below it
        // darkens the way a lower presence setting does on a real amp.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "presence", 1 }, "Presence",
                                                                percentageRange (0.50f), 0.50f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        // CABINET: the speaker and its box. 0 is the raw amp output (a DI, essentially);
        // 100 is a closed 4x12. Default 0 so the tape machine is unchanged.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "cabinet", 1 }, "Cabinet",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        // AMP BIAS: the input stage's DC operating point. Cold is tight and crossover-
        // distorted, hot is fat and compressed. 50 percent is the neutral centre, so
        // the control is a character sweep rather than a one-way effect.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "amp_bias", 1 }, "Amp Bias",
                                                                percentageRange (0.50f), 0.50f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
    }

    /** The input stage in front of the machine.
    */
    void addPreampControl (ParamLayout& layout)
    {
        // =========================================================================
        //  PREAMP - the input stage in front of the machine.
        //
        //  A separate gain stage, not another drive: a real chain has a microphone
        //  preamp before the recorder, and its character is its own. It is placed
        //  BEFORE the tape so the machine hears the level the preamp delivers, which
        //  is exactly what the INPUT control already does - except this one has the
        //  preamp's own colour: a valve-ish soft clip and a low-cut from the input
        //  transformer, so driving it does not just add level, it adds a stage.
        //
        //  Default 0 - no preamp engaged, so the machine is unchanged.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "preamp", 1 }, "Preamp",
                                                                percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
    }

    /** The DI box at the very front of the chain: how much of it is engaged, how
        hard it loads the source, its transformer and its pad.
    */
    void addDiBoxControls (ParamLayout& layout)
    {
        // =========================================================================
        //  THE DI BOX.
        //
        //  A DI box is not a preamp and not a gain stage: it is the box a guitar or
        //  a synth is plugged into BEFORE anything else. It takes an unbalanced,
        //  high-impedance, instrument-level signal and hands a balanced,
        //  low-impedance, mic-level one to the desk.
        //
        //  It is FIRST in this plugin's chain for exactly that reason - which also
        //  means it changes what everything after it hears, so the preamp, the
        //  saturation curve and the glue stages all respond to a loaded or padded
        //  signal differently. That is how the hardware behaves.
        //
        //  Four controls, and each is one of the four things a real DI actually does:
        //
        //    DI      how much of the box is engaged at all (0 = a straight wire)
        //    LOAD    how heavily it loads the source, which damps that source's own
        //            top-end resonance - the single largest reason two DI boxes sound
        //            different on the same guitar
        //    TRANS   its transformer's own colour: a small low-end bloom and a
        //            slight softness on top
        //    PAD     -0..-30 dB BEFORE the transformer, so a hot source can be plugged
        //            in without driving the box's core - a decision, not a level trim
        //
        //  There is deliberately no separate ground-lift switch: the ground loop is
        //  folded into the DI amount, because a DI with a bad earth hums and one with
        //  a lifted ground does not, and that is a property of the box rather than a
        //  separate control. The hum it can make is discussed with the stage itself.
        //
        //  All four default to OFF/neutral, so a fresh instance has no DI in the
        //  path and the machine is unchanged.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "di", 1 }, "DI",
                                                                percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "di_load", 1 }, "DI Load",
                                                                percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "di_transformer", 1 }, "DI XFMR",
                                                                percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "di_pad", 1 }, "DI Pad",
                                                                juce::StringArray { "0 dB", "-10 dB", "-20 dB", "-30 dB" },
                                                                0));
    }

    /** FLUX, WEAR and MECHANICS: what the record head puts on the tape, the state
        of the tape and heads, and the state of the transport's moving parts.
    */
    void addMediaWearControls (ParamLayout& layout)
    {
        // =========================================================================
        //  FLUX - the magnetic flux the record head actually puts on the tape.
        //
        //  On a real deck the bias current and the record-head gap together decide how
        //  DEEP the magnetism goes into the oxide. More flux means the medium is
        //  driven further from its rest state, which raises the low-frequency output
        //  and lowers the noise floor, but also widens the hysteresis loop - so the
        //  same signal is remembered more strongly and comes back with more low end
        //  and a softer top. Less flux is thin, quiet and bright.
        //
        //  It is a different axis from DRIVE: DRIVE is how hard the signal is pushed
        //  into the curve, FLUX is how much of the medium's depth is used. On the
        //  hardware the two interact, and they do here too - FLUX scales the
        //  hysteresis memory and the low-frequency shelf, DRIVE scales the curve.
        //
        //  50 percent is the calibrated, neutral flux.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "flux", 1 }, "Flux",
                                                                percentageRange (0.50f), 0.50f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // =========================================================================
        //  WEAR - how worn the tape and the heads are.
        //
        //  A used machine is not a broken one: the heads have a slightly rounded gap,
        //  the tape has lost some oxide at the edges, and the contact is less even.
        //  The audible result is a gentle loss of top end, a little extra modulation
        //  noise (the contact is no longer uniform), and a very slight compression of
        //  the high frequencies - not distortion, but DULLING.
        //
        //  It is deliberately a slow, subtle control: at 100 percent it should read as
        //  "an old machine" rather than "a fault". Default 0 - a fresh head and new
        //  tape.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "wear", 1 }, "Wear",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // =========================================================================
        //  MECHANICS - the state of the transport's moving parts.
        //
        //  WOW and FLUTTER set how much pitch modulation there is; MECHANICS decides
        //  how WELL the mechanism is holding it. At 0 the capstan, the pinch roller
        //  and the reel motors are all in good order, so the modulation is smooth and
        //  periodic. At 100 the bearings are dry, the belt is slack and the reel has a
        //  flat spot: the modulation becomes irregular, with a slow random drift on top
        //  of the periodic wow and an occasional slip.
        //
        //  In other words it is the difference between a studio deck's gentle flutter
        //  and a tired consumer machine's wobble. Default 0.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "mechanics", 1 }, "Mechanics",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
    }

    /** The room the machine is in.
    */
    void addReverbControls (ParamLayout& layout)
    {
        // =========================================================================
        //  REVERB - the room the machine is in.
        //
        //  Tape machines lived in rooms, and the room is part of the sound of a
        //  recording made on one. This is a small-to-medium plate/room hybrid placed
        //  AFTER the machine, so the reverb is of the processed signal rather than
        //  feeding back into the saturation - which keeps it clean and predictable.
        //
        //  Default 0 - dry, no room.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "reverb", 1 }, "Reverb",
                                                                percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        // How long the reverb's tail runs. A separate control because decay and level
        // are genuinely independent decisions on a real reverb.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "reverb_size", 1 }, "Reverb Size",
                                                                percentageRange (0.50f), 0.40f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // How far ahead of the tail the room starts. The tank has its own
        // pre-delay, but it is measured in 48 kHz samples; this one is kept at
        // the session rate, so 20 ms is 20 ms at every sample rate and a sweep
        // is interpolated rather than stepping an integer tap.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "reverb_predelay", 1 }, "Reverb Pre-Delay",
                                                                juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
                                                                20.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("ms")));

        // The tail's colour, independent of its length. 0 is an open plate and
        // 100 a dark, absorbent room; 45 is the coefficient the old SIZE 40 %
        // produced, which is why the default keeps an existing sound.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "reverb_damp", 1 }, "Reverb Damping",
                                                                percentageRange (0.50f), 0.45f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // The stereo image of the wet pair: 0 collapses the room to mono, 100 is
        // the tank's own two taps and 200 doubles the side signal. It is a trim
        // on the pair, not a second tank.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "reverb_width", 1 }, "Reverb Width",
                                                                juce::NormalisableRange<float> (0.0f, 2.0f, 0.001f),
                                                                1.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("x")));

        // The room's input high-pass. It used to be fixed at 120 Hz, which is the
        // right default for a full mix but too high for a bass or a cello: a room
        // that never hears the fundamental cannot put that note in a space. The
        // control reaches down to 20 Hz (the room hears everything) and up to
        // 500 Hz (a thin, bright plate). Default 120 Hz keeps every existing
        // preset and session sounding as it did.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "reverb_lowcut", 1 }, "Reverb Low Cut",
                                                                juce::NormalisableRange<float> (20.0f, 1000.0f, 1.0f, 0.35f),
                                                                120.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "reverb_duck", 1 }, "Reverb Duck",
            percentageRange (0.50f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "reverb_duck_thresh", 1 }, "Reverb Duck Threshold",
            juce::NormalisableRange<float> (-48.0f, 0.0f, 0.5f), -24.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
    }

    /** The delay's character, the hard-clipping stage in front of the machine and
        the two alternative-machine switches.
    */
    void addColourControls (ParamLayout& layout)
    {
        // =========================================================================
        //  DELAY TYPE - which kind of delay the second head behaves as.
        //
        //  DELAY and DLY LVL set the time and the level; this sets the CHARACTER of
        //  the repeats, and the three are genuinely different machines:
        //
        //    TAPE  - the original behaviour: each pass round the loop loses top end,
        //            because the repeat is recorded onto the tape and played back.
        //    BBD   - a bucket-brigade chip, the analogue delay of the era. Darker
        //            still, with a slight aliasing/clock noise on the repeats and a
        //            bandwidth that narrows as the delay lengthens.
        //    MODERN- a clean digital delay: full bandwidth, no loss, repeats that
        //            stack without getting dull.
        //
        //  Default TAPE, which is what every earlier build did.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "delay_type", 1 }, "Delay Type",
                                                                juce::StringArray { "Tape", "BBD", "Modern" },
                                                                0));

        // =========================================================================
        //  DISTORTION - a hard-clipping stage in front of the machine.
        //
        //  Where the saturation core bends, this breaks: a diode-clipper style hard
        //  knee with a pre-gain, which is the sound of a distortion pedal rather than
        //  an overdriven recorder. It is deliberately placed BEFORE the tape so the
        //  machine can smooth what it produces - which is what makes a distorted
        //  signal recorded to tape sound like a record rather than a pedal.
        //
        //  Default 0 - off.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "distortion", 1 }, "Distortion",
                                                                percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // =========================================================================
        //  MODES - the two "alternative machine" switches.
        //
        //  MODERN re-voices the whole machine for a modern, clean, wide-bandwidth
        //  sound: the head losses open up, the noise floor drops, the hysteresis
        //  memory thins out and the glue stages tighten. It is the difference between
        //  a 1970s deck and a well-maintained 1990s one.
        //
        //  LO-FI goes the other way and then further: it narrows the bandwidth hard,
        //  adds a bit-crush style quantisation, brings up the noise and the transport
        //  instability, and rolls off both ends. It is the deliberate degradation
        //  mode - an effect, not a calibration.
        //
        //  Both are off by default, and they are mutually exclusive by design: turning
        //  one on releases the other, because a machine cannot be both.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "modern_mode", 1 },
                                                                "Modern", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "lofi_mode", 1 },
                                                                "Lo-Fi", false));
    }

    /** The record-playing end of the chain: the surface noise, the four physical
        faults, the generation, the turntable and the cartridge.
    */
    void addVinylControls (ParamLayout& layout)
    {
        // =========================================================================
        //  VINYL - the record-playing end of the chain.
        //
        //  A turntable adds three things that nothing else in this plugin does, and
        //  they are what "vinyl" means as a sound:
        //
        //    SURFACE - the crackle and the rumble of a record surface. The crackle is
        //              impulse noise (ticks), not hiss; the rumble is a low-frequency
        //              thump from the bearing and the motor.
        //    RUMBLE  - how much of that low-frequency noise there is.
        //    WARMTH  - the RIAA playback curve's low-end lift and top-end roll-off,
        //              which is what makes vinyl read as warm rather than merely noisy.
        //
        //  SURFACE is the overall amount; at 0 the whole vinyl stage is bypassed.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "vinyl", 1 }, "Vinyl",
                                                                percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "vinyl_crackle", 1 }, "Crackle",
                                                                percentageRange (0.45f), 0.5f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "vinyl_rumble", 1 }, "Rumble",
                                                                percentageRange (0.45f), 0.35f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        // VINYL SPEED - the turntable's speed, which is a transport property rather
        // than a disc property: the type selectors describe the record, this describes
        // the motor driving it. Each speed carries its own wow rate and depth, so the
        // same record wanders differently at 33 and 45.
        //  OFF is appended LAST for the same reason SPEED's is: the index is the
        //  preset ABI. OFF means the platter's rotation is not modelled - no
        //  wander, no platter-locked fault rate of its own - so the disc's own
        //  faults are heard without the motor's signature on top of them.
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "vinyl_speed", 1 }, "Vinyl Speed",
                                                                juce::StringArray { "33 RPM", "45 RPM", "78 RPM", "Off" },
                                                                0));

        // -------------------------------------------------------------------------
        //  The four physical faults of a record and a turntable.
        //
        //  VINYL is the overall amount of the record-playing end; CRACKLE and RUMBLE
        //  are its two classic noise sources. These four are the REST of what goes
        //  wrong, and each is a genuinely different mechanism rather than another
        //  amount of noise:
        //
        //    DUST       fine particulate in the groove - a continuous granular
        //               texture that follows the programme, so a loud passage
        //               sounds dirtier than a quiet one.
        //    SCRATCH    a deep groove wound crossed once per revolution - PERIODIC
        //               damage, heard as a repeating thud rather than as a hiss.
        //    WARP       the record is not flat - the level breathes at the platter
        //               rate as the stylus rides up and down.
        //    ELECTRICAL the cartridge, the cable and the earth loop - mains hum at
        //               the supply frequency plus its harmonic, and earth static.
        //
        //  All four default to 0: they are faults, not calibrations, and a fresh
        //  instance must play the record clean until the user asks for the damage.
        //  They live under the VINYL stage, so VINYL 0 bypasses them with it.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "vinyl_dust", 1 }, "Dust",
                                                                percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "vinyl_scratch", 1 }, "Scratch",
                                                                percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "vinyl_warp", 1 }, "Warp",
                                                                percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "vinyl_electrical", 1 }, "Electrical",
                                                                percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // -------------------------------------------------------------------------
        //  CLICKS - the sharp, discrete groove faults.
        //
        //  CRACKLE is the fine surface texture and DUST is the grit in the groove;
        //  CLICKS is the third and loudest class of record damage: an actual ridge
        //  or pit that the stylus hits as a single hard transient. Where a crackle
        //  tick is a few milliseconds of noise, a click is a fast bipolar IMPACT -
        //  a full-bandwidth spike with almost no ringing - which is why it reads as
        //  "a click" rather than as more crackle.
        //
        //  Above half the travel a fraction of the clicks becomes PERIODIC, locked to
        //  the platter, so a badly pressed record ticks in time rather than at
        //  random. That is the difference between a dirty record and a broken one.
        //
        //  Default 0 - a clean pressing has no clicks.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "vinyl_clicks", 1 }, "Clicks",
                                                                percentageRange (0.45f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // -------------------------------------------------------------------------
        //  GENERATION - how the record was cut and pressed.
        //
        //  Three stages of the same thing, in the order a record is actually made:
        //
        //    LAQUER   the reference cut. Almost none of the cutter head's own colour,
        //             loud and clean - what the mastering engineer actually heard.
        //    DIRECT   a direct-metal master: cut straight to a metal mother rather
        //             than a lacquer, so it is cleaner still, with the most top end
        //             and the quietest surface of the three.
        //    PRINTED  a stamper pressing - the record you buy. Every generation
        //             between the cut and this copy has taken something: the top end
        //             is duller, the surface is noisier, and the bass is a little
        //             fuller because that is what survives.
        //
        //  The choice sets the stage's own top-band loss and bottom-band lift, and
        //  scales the noise it makes - so a PRINTED record is not merely darker, it
        //  is noisier, which is what actually distinguishes the two.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "vinyl_generation", 1 },
                                                                "Generation",
                                                                juce::StringArray { "Lacquer", "Direct", "Printed", "Off" },
                                                                0));

        // -------------------------------------------------------------------------
        //  TURNTABLE - what drives the platter.
        //
        //  BELT   an audiophile belt-drive: the motor is isolated from the platter by
        //         an elastic belt, so the drive is smooth and quiet but marginally
        //         less steady, and the platter takes a moment to settle. The quieter,
        //         gentler answer.
        //    DIRECT a high-torque direct-drive DJ deck: the platter IS the motor, so
        //         the speed is rock-steady and the pitch is locked. What chasing and
        //         scratching needs.
        //    IDLER  a vintage idler-wheel deck: the motor bears on the inside of the
        //         platter through a rubber wheel, which couples the drive's own
        //         rumble straight into the groove. Warmer and noticeably less stable
        //         than either of the other two.
        //
        //  It scales the stage's speed wander and its stability, so the same record
        //  wanders differently on each deck - which is the point of the control.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "vinyl_turntable", 1 },
                                                                "Turntable",
                                                                juce::StringArray { "Belt", "Direct", "Idler", "Off" },
                                                                0));

        // -------------------------------------------------------------------------
        //  CARTRIDGE - what reads the groove, and the largest single difference of
        //  the three selectors.
        //
        //    MM   moving magnet: warm, slightly soft on top, broad and gentle. The
        //         forgiving answer.
        //    MC   moving coil: more detail and a brighter, tighter top, with a lower
        //         output so it needs more gain - and carries more hiss with it. The
        //         revealing answer.
        //    DJ   a Concorde-style DJ cart: heavier, hotter, tracks harder, with a
        //         little more surface noise and a firm bottom. The loud answer.
        //
        //  It applies a gain PAIR (top and bottom) plus its own noise multipliers,
        //  which is why it sounds like a different cartridge rather than a tone knob.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "vinyl_cartridge", 1 },
                                                                "Cartridge",
                                                                juce::StringArray { "MM", "MC", "DJ", "Off" },
                                                                0));
    }

    /** The five model switches, one per saturation principle plus vinyl. Each is
        built from its own single-sourced name list in PluginProcessor.h.
    */
    void addTypeSwitchControls (ParamLayout& layout)
    {
        // -------------------------------------------------------------------------
        //  The five type switches, one per saturation principle plus vinyl.
        //
        //  Each is built from its own single-sourced name list in PluginProcessor.h -
        //  the same list the panel's combo box reads - so the parameter and the panel
        //  cannot drift the way tape's two copies once did. The engine's switch is
        //  guarded by a jassert, because C++ cannot count case labels.
        //
        //  VALVE / AMP / TRANSFORMER / DIGITAL re-voice their core's existing curve,
        //  so they only mean anything when their principle is actually in the BLEND.
        //  VINYL re-voices the VinylStage at the end of the chain, so it is audible
        //  whenever VINYL is up, and says nothing about the blend at all.
        // -------------------------------------------------------------------------
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "valve_type", 1 }, "Valve Type",
                                                                valveTypeNameList(),
                                                                0));
        //  The three valve-family circuits each carry their own voice list, on
        //  exactly the pattern VALVE established: the type sets the curve's own
        //  constants and OFF removes the principle from the mixture entirely.
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "pentode_type", 1 }, "Pentode Type",
                                                                pentodeTypeNameList(),
                                                                0));
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "triode_type", 1 }, "Triode Type",
                                                                triodeTypeNameList(),
                                                                0));
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "transistor_type", 1 }, "Transistor Type",
                                                                transistorTypeNameList(),
                                                                0));
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "transformer_type", 1 }, "Transformer Type",
                                                                transformerTypeNameList(),
                                                                0));
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "digital_type", 1 }, "Digital Type",
                                                                digitalTypeNameList(),
                                                                0));
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "vinyl_type", 1 }, "Vinyl Type",
                                                                vinylTypeNameList(),
                                                                0));
    }

    /** The tempo-locked delay: the sync switch and the note value it selects.
    */
    void addDelaySyncControls (ParamLayout& layout)
    {
        // =========================================================================
        //  DELAY RATE - the second head locked to the host's tempo.
        //
        //  DELAY is a free-running time in milliseconds, which is what a real head
        //  spacing gives you. A DELAY that follows the music is a different tool, and
        //  it needs the host's tempo rather than a number the user typed: the plugin
        //  reads it from the playhead every block.
        //
        //  SYNC switches between the two. When it is on, RATE selects a note value
        //  and the time is derived from the tempo - so the repeat lands on the beat
        //  whatever the session is at, and follows a tempo change without the user
        //  touching anything.
        //
        //  The note values are the ones a delay is actually used with: straight
        //  divisions from a whole note down to a sixteenth, the two common triplets,
        //  and the dotted eighth - which is the one that gives the classic
        //  off-beat repeat.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "delay_sync", 1 },
                                                                "Delay Sync", false));
    }

    /** The transient shaper's attack, sustain and mix.
    */
    void addTransientControls (ParamLayout& layout)
    {
        // =========================================================================
        //  TRANSIENT SHAPER - attack and sustain, the studio's transient designer.
        //
        //  Every other stage in this plugin changes the WAVEFORM: the saturation core
        //  bends it, the head losses filter it, the delay repeats it. This one changes
        //  the signal's ENVELOPE - how its own amplitude moves over time - which is a
        //  different axis entirely, and the only way to get punch or tightness without
        //  touching the harmonics the machine just produced. It runs AFTER the tape
        //  stage for that reason, on the finished signal, so it shapes what the machine
        //  made rather than feeding a shaper into the nonlinearity.
        //
        //  ATTACK and SUSTAIN are deliberately centred on 0 (no effect) rather than on
        //  a 0..100 sweep, because both are two-sided: negative shortens, positive
        //  lengthens. 0 % is the neutral that leaves the stage transparent, so an
        //  existing session - which has neither control - loads unchanged.
        //
        //  TRANSIENT MIX is how much of the shaped signal is in the output, exactly
        //  like VINYL MIX or MIX itself: it crossfades to the unshaped signal, so the
        //  stage can be A/B'd and blended rather than switched.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "transient_attack", 1 },
                                                                "Transient Attack",
                                                                juce::NormalisableRange<float> (-1.0f, 1.0f, 0.001f),
                                                                0.0f));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "transient_sustain", 1 },
                                                                "Transient Sustain",
                                                                juce::NormalisableRange<float> (-1.0f, 1.0f, 0.001f),
                                                                0.0f));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "transient_mix", 1 },
                                                                "Transient Mix",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        // The detector's two time constants, in milliseconds. ATTACK TIME is the
        // fast follower's climb (the ~2 ms pole the stage shipped with): a shorter
        // time catches a sharper edge, a longer one averages the edge away.
        // RELEASE TIME is the slow reference follower (the ~120 ms pole): it sets
        // how long a hit counts as "programme" against which the next edge is
        // read, so it decides what counts as sustain. Both defaults are the old
        // hard-coded values, so a session that predates the knobs is unchanged.
        // The skews centre each knob on its old default.
        auto attackTimeRange = juce::NormalisableRange<float> (0.1f, 100.0f, 0.1f);
        attackTimeRange.setSkewForCentre (2.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "transient_attack_time", 1 },
                                                                "Transient Attack Time",
                                                                attackTimeRange, 2.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("ms")));
        auto releaseTimeRange = juce::NormalisableRange<float> (5.0f, 500.0f, 1.0f);
        releaseTimeRange.setSkewForCentre (120.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "transient_release_time", 1 },
                                                                "Transient Release Time",
                                                                releaseTimeRange, 120.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("ms")));
    }

    /** The wet/dry positions of the learned-model and impulse-response stages.
    */
    void addModelMixControls (ParamLayout& layout)
    {
        // =========================================================================
        //  NEURAL stage - a learned model run as a per-channel nonlinearity.
        //
        //  NEURAL MIX is the wet/dry position, and it defaults to 0: with no model
        //  loaded the stage is inert anyway, but defaulting the MIX to 0 as well means
        //  even a session that unexpectedly carries a model still loads to exactly the
        //  sound an earlier build made. The model itself is not a parameter - it is
        //  data, loaded from the editor - so the parameter set never has to change
        //  when a model is swapped.
        // =========================================================================
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "neural_mix", 1 },
                                                                "Neural Mix",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));

        // IR MIX: the wet/dry position of the impulse-response stage, for the same
        // reasons NEURAL is one: the stage is installed from a file rather than
        // voiced by a knob, it defaults to ABSENT, and a preset that does not
        // state it must load to the stage being out of the path rather than to
        // whatever the session had blended in. Registered beside NEURAL; the
        // load-from-file bits (the IR itself) are editor business, not parameters.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "ir_mix", 1 },
                                                                "IR Mix",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
    }

    /** The creative effects rack: twenty-five pedals between the machine and the
        protection chain, and the upward stage of the multiband compressor.

        ONE CONTROL PER STAGE, and that is a design decision rather than a
        shortcut. Every one of these effects is a musical gesture before it is a
        parameter set - a chorus is a chorus at its own rate and depth, a fuzz is
        not a fuzz with its bias exposed - so each stage owns its RATE, its
        FEEDBACK and the shape of its mapping, and the register exposes the one
        thing a player actually reaches for: how much of it. 0 is out of the path,
        not "bypassed in code": Source/DSP/FxRack.h does not call a stage whose
        amount is zero, so an untouched rack is bit-for-bit the signal it was
        handed.

        SPEED is the exception to the 0 default, and deliberately: it is a
        three-position control (half / 1x / double) laid out across a continuous
        knob, so 0.5 IS its neutral position. A preset that does not state it loads
        to 1x, which is a bit-exact pass-through.

        The multiband compressor keeps the six COMP controls it already had -
        threshold, ratio, attack, release, makeup and mix are now three band
        compressors' shared settings - and gains UPWARD here: how far the quiet end
        of the programme is lifted toward the -30 dBFS ceiling stated in
        Source/DSP/Fx/FxDynamics.h.
    */
    void addEffectsRackControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_wah", 1 },
                                                                "Wah",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_bitcrusher", 1 },
                                                                "Bitcrusher",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_rate_crusher", 1 },
                                                                "Rate Crusher",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_ring_mod", 1 },
                                                                "Ring Mod",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_octaver", 1 },
                                                                "Octaver",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_pitch", 1 },
                                                                "Pitch Shift",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_comb", 1 },
                                                                "Comb",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_formant", 1 },
                                                                "Formant",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_de_harsh", 1 },
                                                                "De-Harsh",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_de_box", 1 },
                                                                "De-Box",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_mouth_declick", 1 },
                                                                "Mouth De-Click",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_anti_spike", 1 },
                                                                "Anti-Spike",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_de_esser", 1 },
                                                                "De-Esser",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_chorus", 1 },
                                                                "Chorus",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_flanger", 1 },
                                                                "Flanger",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_phaser", 1 },
                                                                "Phaser",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_tremolo", 1 },
                                                                "Tremolo",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_vibrato", 1 },
                                                                "Vibrato",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_rotary", 1 },
                                                                "Rotary",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_vocoder", 1 },
                                                                "Vocoder",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_granular", 1 },
                                                                "Granular",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_spectral", 1 },
                                                                "Spectral Blur",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "spectral_tilt", 1 },
                                                                "Spectral Tilt",
                                                                juce::NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        juce::NormalisableRange<float> spectralLowCutRange (20.0f, 1000.0f, 1.0f);
        spectralLowCutRange.setSkewForCentre (160.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "spectral_lowcut", 1 },
                                                                "Spectral Low Cut",
                                                                spectralLowCutRange, 80.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        juce::NormalisableRange<float> spectralHighCutRange (1000.0f, 20000.0f, 10.0f);
        spectralHighCutRange.setSkewForCentre (5000.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "spectral_highcut", 1 },
                                                                "Spectral High Cut",
                                                                spectralHighCutRange, 16000.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "spectral_width", 1 },
                                                                "Spectral Width",
                                                                percentageRange (0.50f), 0.75f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "spectral_freeze", 1 },
                                                               "Spectral Freeze", false));
        // STUTTER: the transport catching and repeating the slice it just played.
        // It is a rate effect rather than a distortion, so it sits with SPEED and
        // GRAIN on the PITCH page; one knob, 0 is out of the path, higher is a
        // shorter slice repeated more times. See Source/DSP/Fx/FxStutter.h.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_stutter", 1 },
                                                                "Stutter",
                                                                percentageRange (0.50f), 0.0f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "fx_speed", 1 },
                                                                "Speed",
                                                                percentageRange (0.50f), 0.5f,
                                                                juce::AudioParameterFloatAttributes().withLabel ("%")));
    }


    void addRiderControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "rider_gain", 1 }, "Rider Gain",
            juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "rider_target", 1 }, "Rider Target",
            juce::NormalisableRange<float> (-48.0f, 0.0f, 0.1f), -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "rider_speed", 1 }, "Rider Speed",
            percentageRange (0.50f), 0.50f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "rider_range", 1 }, "Rider Range",
            juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f), 12.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "rider_auto", 1 }, "Rider Auto", false));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "rider_mode", 1 }, "Rider Mode",
            juce::StringArray { "RMS", "LUFS", "Peak", "VU" }, 0));
    }

    void addLimiterControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "limiter_gain", 1 }, "Limiter Gain",
            juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "limiter_ceiling", 1 }, "Limiter Ceiling",
            juce::NormalisableRange<float> (-12.0f, 0.0f, 0.1f), -0.3f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "limiter_release", 1 }, "Limiter Release",
            juce::NormalisableRange<float> (10.0f, 500.0f, 1.0f, 0.45f), 80.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "limiter_lookahead", 1 }, "Limiter Lookahead",
            juce::NormalisableRange<float> (0.0f, 5.0f, 0.1f), 1.5f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "limiter_mode", 1 }, "Limiter Mode",
            juce::StringArray { "Transparent", "Punch", "True Peak" }, 0));
    }

    void addClipperControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "clipper_drive", 1 }, "Clipper Drive",
            juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "clipper_ceiling", 1 }, "Clipper Ceiling",
            juce::NormalisableRange<float> (-18.0f, 0.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "clipper_knee", 1 }, "Clipper Softness",
            percentageRange (0.50f), 0.50f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "clipper_out", 1 }, "Clipper Output",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "clipper_soft_mode", 1 }, "Clipper Soft Mode", false));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "clipper_curve", 1 }, "Clipper Curve",
            juce::StringArray { "Tanh", "Cubic", "Arctan", "Quintic" }, 0));
    }

    void addCoreMixControls (ParamLayout& layout)
    {
        const auto mixRange = juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f);
        const auto mixPct = juce::AudioParameterFloatAttributes().withLabel ("%");
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_tape_mix", 1 }, "Core Tape Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_delay_mix", 1 }, "Core Delay Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_dynamics_mix", 1 }, "Core Dynamics Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_autotune_mix", 1 }, "Core Autotune Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_space_mix", 1 }, "Core Space Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_vinyl_mix", 1 }, "Core Vinyl Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_preamp_mix", 1 }, "Core Preamp Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_di_box_mix", 1 }, "Core DI Box Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_valve_mix", 1 }, "Core Valve Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_pentode_mix", 1 }, "Core Pentode Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_triode_mix", 1 }, "Core Triode Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_transistor_mix", 1 }, "Core Transistor Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_transformer_mix", 1 }, "Core Transformer Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_fold_mix", 1 }, "Core Fold Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_glass_mix", 1 }, "Core Glass Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_digital_mix", 1 }, "Core Digital Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_amp_cab_mix", 1 }, "Core Amp / Neural Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_chorus_mix", 1 }, "Core Chorus Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_flanger_mix", 1 }, "Core Flanger Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_phaser_mix", 1 }, "Core Phaser Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_tremolo_mix", 1 }, "Core Tremolo Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_vibrato_mix", 1 }, "Core Vibrato Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_rotary_mix", 1 }, "Core Rotary Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_wah_mix", 1 }, "Core Wah Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_comb_mix", 1 }, "Core Comb Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_formant_mix", 1 }, "Core Formant Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_spectral_mix", 1 }, "Core Spectral Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_crusher_mix", 1 }, "Core Crusher Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_ring_mod_mix", 1 }, "Core Ring Mod Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_pitch_mix", 1 }, "Core Pitch Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_vocoder_mix", 1 }, "Core Vocoder Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_granular_mix", 1 }, "Core Granular Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_rider_mix", 1 }, "Core Rider Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_cleanup_mix", 1 }, "Core Cleanup Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_limiter_mix", 1 }, "Core Limiter Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_clipper_mix", 1 }, "Core Clipper Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_subfund_mix", 1 }, "Core Subfund Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_anti_resonant_mix", 1 }, "Core Anti-Resonant Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_gate_mix", 1 }, "Core Gate Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_utility_mix", 1 }, "Core Utility Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_stereo_control_mix", 1 }, "Core Stereo Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_exciter_mix", 1 }, "Core Exciter Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_unmask_mix", 1 }, "Core Unmask Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_vocal_voices_mix", 1 }, "Core Voices Mix", mixRange, 100.0f, mixPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_master_autoeq_mix", 1 }, "Core AutoEQ Mix", mixRange, 100.0f, mixPct));
    }

    void addCoreAutoGainControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_tape_autogain", 1 }, "Core Tape Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_delay_autogain", 1 }, "Core Delay Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_dynamics_autogain", 1 }, "Core Dynamics Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_autotune_autogain", 1 }, "Core Autotune Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_space_autogain", 1 }, "Core Space Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_vinyl_autogain", 1 }, "Core Vinyl Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_preamp_autogain", 1 }, "Core Preamp Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_di_box_autogain", 1 }, "Core DI Box Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_sat_valve_autogain", 1 }, "Core Valve Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_sat_pentode_autogain", 1 }, "Core Pentode Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_sat_triode_autogain", 1 }, "Core Triode Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_sat_transistor_autogain", 1 }, "Core Transistor Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_sat_transformer_autogain", 1 }, "Core Transformer Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_sat_fold_autogain", 1 }, "Core Fold Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_sat_glass_autogain", 1 }, "Core Glass Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_sat_digital_autogain", 1 }, "Core Digital Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_amp_cab_autogain", 1 }, "Core Amp / Neural Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_chorus_autogain", 1 }, "Core Chorus Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_flanger_autogain", 1 }, "Core Flanger Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_phaser_autogain", 1 }, "Core Phaser Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_tremolo_autogain", 1 }, "Core Tremolo Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_vibrato_autogain", 1 }, "Core Vibrato Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_rotary_autogain", 1 }, "Core Rotary Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_wah_autogain", 1 }, "Core Wah Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_comb_autogain", 1 }, "Core Comb Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_formant_autogain", 1 }, "Core Formant Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_spectral_autogain", 1 }, "Core Spectral Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_crusher_autogain", 1 }, "Core Crusher Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_ring_mod_autogain", 1 }, "Core Ring Mod Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_pitch_autogain", 1 }, "Core Pitch Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_vocoder_autogain", 1 }, "Core Vocoder Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_fx_granular_autogain", 1 }, "Core Granular Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_rider_autogain", 1 }, "Core Rider Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_cleanup_autogain", 1 }, "Core Cleanup Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_limiter_autogain", 1 }, "Core Limiter Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_clipper_autogain", 1 }, "Core Clipper Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_subfund_autogain", 1 }, "Core Subfund Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_anti_resonant_autogain", 1 }, "Core Anti-Resonant Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_gate_autogain", 1 }, "Core Gate Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_utility_autogain", 1 }, "Core Utility Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_stereo_control_autogain", 1 }, "Core Stereo Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_exciter_autogain", 1 }, "Core Exciter Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_unmask_autogain", 1 }, "Core Unmask Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_vocal_voices_autogain", 1 }, "Core Voices Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "core_master_autoeq_autogain", 1 }, "Core AutoEQ Auto Gain", false));
    }

    void addCoreStLinkControls (ParamLayout& layout)
    {
        const juce::NormalisableRange<float> linkRange (0.0f, 100.0f, 0.1f);
        const auto linkPct = juce::AudioParameterFloatAttributes().withLabel ("%");
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_tape_st_link", 1 }, "Core Tape ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_delay_st_link", 1 }, "Core Delay ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_dynamics_st_link", 1 }, "Core Dynamics ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_autotune_st_link", 1 }, "Core Autotune ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_space_st_link", 1 }, "Core Space ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_vinyl_st_link", 1 }, "Core Vinyl ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_preamp_st_link", 1 }, "Core Preamp ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_di_box_st_link", 1 }, "Core DI Box ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_valve_st_link", 1 }, "Core Valve ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_pentode_st_link", 1 }, "Core Pentode ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_triode_st_link", 1 }, "Core Triode ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_transistor_st_link", 1 }, "Core Transistor ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_transformer_st_link", 1 }, "Core Transformer ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_fold_st_link", 1 }, "Core Fold ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_glass_st_link", 1 }, "Core Glass ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_sat_digital_st_link", 1 }, "Core Digital ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_amp_cab_st_link", 1 }, "Core Amp / Neural ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_chorus_st_link", 1 }, "Core Chorus ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_flanger_st_link", 1 }, "Core Flanger ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_phaser_st_link", 1 }, "Core Phaser ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_tremolo_st_link", 1 }, "Core Tremolo ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_vibrato_st_link", 1 }, "Core Vibrato ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_rotary_st_link", 1 }, "Core Rotary ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_wah_st_link", 1 }, "Core Wah ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_comb_st_link", 1 }, "Core Comb ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_formant_st_link", 1 }, "Core Formant ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_spectral_st_link", 1 }, "Core Spectral ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_crusher_st_link", 1 }, "Core Crusher ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_ring_mod_st_link", 1 }, "Core Ring Mod ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_pitch_st_link", 1 }, "Core Pitch ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_vocoder_st_link", 1 }, "Core Vocoder ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_fx_granular_st_link", 1 }, "Core Granular ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_rider_st_link", 1 }, "Core Rider ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_cleanup_st_link", 1 }, "Core Cleanup ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_limiter_st_link", 1 }, "Core Limiter ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_clipper_st_link", 1 }, "Core Clipper ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_subfund_st_link", 1 }, "Core Subfund ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_anti_resonant_st_link", 1 }, "Core Anti-Resonant ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_gate_st_link", 1 }, "Core Gate ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_utility_st_link", 1 }, "Core Utility ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_stereo_control_st_link", 1 }, "Core Stereo ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_exciter_st_link", 1 }, "Core Exciter ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_unmask_st_link", 1 }, "Core Unmask ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_vocal_voices_st_link", 1 }, "Core Voices ST Link", linkRange, 100.0f, linkPct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "core_master_autoeq_st_link", 1 }, "Core AutoEQ ST Link", linkRange, 100.0f, linkPct));
    }

    void addMasterAutoEqControls (ParamLayout& layout)
    {
        const auto pct = juce::AudioParameterFloatAttributes().withLabel ("%");
        const auto db = juce::AudioParameterFloatAttributes().withLabel ("dB");
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "autoeq_amount", 1 }, "AutoEQ Amount",
            percentageRange (0.50f), 0.0f, pct));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "autoeq_target", 1 }, "AutoEQ Target",
            juce::StringArray { "Reference", "Pink", "Brown", "White", "Blue", "Orange", "Green", "Gray" }, 1));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "autoeq_smooth", 1 }, "AutoEQ Smooth",
            percentageRange (0.50f), 0.45f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "autoeq_range", 1 }, "AutoEQ Max Range",
            juce::NormalisableRange<float> (1.0f, 12.0f, 0.1f), 6.0f, db));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "autoeq_speed", 1 }, "AutoEQ Speed",
            percentageRange (0.50f), 0.35f, pct));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "autoeq_tilt", 1 }, "AutoEQ Tilt",
            juce::NormalisableRange<float> (-6.0f, 6.0f, 0.1f), 0.0f, db));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "autoeq_learn", 1 }, "AutoEQ Learn Ref", false));
    }

    void addAntiResonantControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "anti_res_depth", 1 }, "Anti-Res Depth",
            percentageRange (0.50f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "anti_res_sharpness", 1 }, "Anti-Res Sharpness",
            percentageRange (0.50f), 0.55f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "anti_res_selectivity", 1 }, "Anti-Res Selectivity",
            percentageRange (0.50f), 0.50f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        juce::NormalisableRange<float> lowRange (40.0f, 2000.0f, 1.0f);
        lowRange.setSkewForCentre (300.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "anti_res_low_freq", 1 }, "Anti-Res Low Freq",
            lowRange, 200.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        juce::NormalisableRange<float> highRange (1000.0f, 20000.0f, 1.0f);
        highRange.setSkewForCentre (5000.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "anti_res_high_freq", 1 }, "Anti-Res High Freq",
            highRange, 12000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "anti_res_attack", 1 }, "Anti-Res Attack",
            juce::NormalisableRange<float> (1.0f, 80.0f, 0.5f), 12.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "anti_res_release", 1 }, "Anti-Res Release",
            juce::NormalisableRange<float> (20.0f, 400.0f, 1.0f), 120.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "anti_res_mode", 1 }, "Anti-Res Mode",
            juce::StringArray { "Soft", "Hard" }, 0));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "anti_res_delta", 1 }, "Anti-Res Delta", false));
    }

    void addGateControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "gate_threshold", 1 }, "Gate Threshold",
            juce::NormalisableRange<float> (-80.0f, 0.0f, 0.1f), -80.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "gate_range", 1 }, "Gate Range",
            juce::NormalisableRange<float> (-90.0f, 0.0f, 0.5f), -60.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "gate_hysteresis", 1 }, "Gate Hysteresis",
            juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f), 4.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        juce::NormalisableRange<float> attRange (0.05f, 100.0f, 0.05f);
        attRange.setSkewForCentre (5.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "gate_attack", 1 }, "Gate Attack",
            attRange, 0.5f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        juce::NormalisableRange<float> holdRange (0.0f, 500.0f, 1.0f);
        holdRange.setSkewForCentre (50.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "gate_hold", 1 }, "Gate Hold",
            holdRange, 20.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        juce::NormalisableRange<float> relRange (5.0f, 2000.0f, 1.0f);
        relRange.setSkewForCentre (150.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "gate_release", 1 }, "Gate Release",
            relRange, 80.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        juce::NormalisableRange<float> hpfRange (20.0f, 2000.0f, 1.0f);
        hpfRange.setSkewForCentre (200.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "gate_sc_hpf", 1 }, "Gate SC HPF",
            hpfRange, 20.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        juce::NormalisableRange<float> lpfRange (500.0f, 20000.0f, 1.0f);
        lpfRange.setSkewForCentre (4000.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "gate_sc_lpf", 1 }, "Gate SC LPF",
            lpfRange, 20000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "gate_lookahead", 1 }, "Gate Lookahead",
            juce::NormalisableRange<float> (0.0f, 10.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "gate_mode", 1 }, "Gate Mode",
            juce::StringArray { "Gate", "Expander", "Duck" }, 0));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "gate_flip", 1 }, "Gate Flip", false));
    }

    void addUtilityControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "util_trim", 1 }, "Utility Trim",
            juce::NormalisableRange<float> (-48.0f, 48.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "util_pan", 1 }, "Utility Pan",
            juce::NormalisableRange<float> (-100.0f, 100.0f, 0.5f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "util_balance", 1 }, "Utility Balance",
            juce::NormalisableRange<float> (-100.0f, 100.0f, 0.5f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "util_invert_l", 1 }, "Utility Invert L", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "util_invert_r", 1 }, "Utility Invert R", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "util_mono", 1 }, "Utility Mono", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "util_swap_lr", 1 }, "Utility Swap L/R", false));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "util_ms_mode", 1 }, "Utility M/S Mode",
            juce::StringArray { "Normal", "L/R -> M/S", "M/S -> L/R" }, 0));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "util_dc_block", 1 }, "Utility DC Block", false));
    }

    void addStereoControlControls (ParamLayout& layout)
    {
        const auto widthRange = juce::NormalisableRange<float> (0.0f, 200.0f, 0.5f);
        const auto pctAttr = juce::AudioParameterFloatAttributes().withLabel ("%");
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "stereo_low_width", 1 }, "Stereo Low Width", widthRange, 100.0f, pctAttr));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "stereo_mid_width", 1 }, "Stereo Mid Width", widthRange, 100.0f, pctAttr));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "stereo_high_width", 1 }, "Stereo High Width", widthRange, 100.0f, pctAttr));
        juce::NormalisableRange<float> lowSplit (40.0f, 2000.0f, 1.0f);
        lowSplit.setSkewForCentre (250.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "stereo_low_split", 1 }, "Stereo Low Split", lowSplit, 250.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        juce::NormalisableRange<float> highSplit (500.0f, 16000.0f, 1.0f);
        highSplit.setSkewForCentre (3500.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "stereo_high_split", 1 }, "Stereo High Split", highSplit, 3500.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "stereo_bass_mono", 1 }, "Stereo Bass Mono",
            juce::NormalisableRange<float> (0.0f, 400.0f, 1.0f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "stereo_min_corr", 1 }, "Stereo Min Corr",
            juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), -1.0f));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "stereo_multiband", 1 }, "Stereo Multiband", false));
    }

    void addDitherControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "dither_on", 1 }, "Dither On", false));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "dither_bits", 1 }, "Dither Bit Depth",
            juce::StringArray { "16-bit", "24-bit" }, 1));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "dither_shaping", 1 }, "Dither Shaping",
            juce::StringArray { "None", "TPDF", "HP-TPDF", "Lipshitz", "F-Weighted" }, 1));
    }

    void addDeHumControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "dehum_freq", 1 }, "De-Hum Frequency",
            juce::NormalisableRange<float> (45.0f, 65.0f, 0.1f), 50.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "dehum_harmonics", 1 }, "De-Hum Harmonics",
            juce::NormalisableRange<float> (1.0f, 8.0f, 1.0f), 6.0f));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "dehum_amount", 1 }, "De-Hum Amount",
            percentageRange (0.50f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "dehum_depth", 1 }, "De-Hum Max Depth",
            juce::NormalisableRange<float> (0.0f, 30.0f, 0.5f), 24.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "dehum_q", 1 }, "De-Hum Q",
            juce::NormalisableRange<float> (6.0f, 60.0f, 0.5f), 28.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "dehum_adaptive", 1 }, "De-Hum Adaptive Tracking", true));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "dehum_delta", 1 }, "De-Hum Delta", false));
    }

    void addDenoiseControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "denoise_reduction", 1 }, "Denoise Reduction",
            juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "denoise_sensitivity", 1 }, "Denoise Sensitivity",
            juce::NormalisableRange<float> (0.25f, 3.0f, 0.01f), 1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("x")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "denoise_smooth", 1 }, "Denoise Smoothing",
            juce::NormalisableRange<float> (0.0f, 98.0f, 0.5f), 85.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "denoise_learn", 1 }, "Denoise Learn Noise", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "denoise_adaptive", 1 }, "Denoise Adaptive Floor", true));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "denoise_delta", 1 }, "Denoise Delta", false));
    }

    void addExciterControls (ParamLayout& layout)
    {
        juce::NormalisableRange<float> freqRange (1500.0f, 10000.0f, 10.0f);
        freqRange.setSkewForCentre (3500.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "exciter_freq", 1 }, "Exciter Freq",
            freqRange, 3500.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "exciter_drive", 1 }, "Exciter Drive",
            percentageRange (0.45f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "exciter_harmonics", 1 }, "Exciter Harmonics",
            percentageRange (0.50f), 0.50f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "exciter_trim", 1 }, "Exciter Output Trim",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "exciter_os", 1 }, "Exciter Oversampling",
            juce::StringArray { "1x", "2x", "4x" }, 1));
    }

    void addUnmaskControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "unmask_amount", 1 }, "Unmask Amount",
            percentageRange (0.50f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "unmask_max_cut", 1 }, "Unmask Max Cut",
            juce::NormalisableRange<float> (0.0f, 24.0f, 0.5f), 12.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "unmask_sensitivity", 1 }, "Unmask Sensitivity",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f), -24.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        juce::NormalisableRange<float> attRange (0.5f, 250.0f, 0.5f);
        attRange.setSkewForCentre (15.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "unmask_attack", 1 }, "Unmask Attack",
            attRange, 5.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        juce::NormalisableRange<float> relRange (5.0f, 1000.0f, 1.0f);
        relRange.setSkewForCentre (120.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "unmask_release", 1 }, "Unmask Release",
            relRange, 120.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        juce::NormalisableRange<float> lowRange (40.0f, 2000.0f, 1.0f);
        lowRange.setSkewForCentre (250.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "unmask_low_freq", 1 }, "Unmask Low Freq",
            lowRange, 80.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        juce::NormalisableRange<float> highRange (1000.0f, 18000.0f, 1.0f);
        highRange.setSkewForCentre (5000.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "unmask_high_freq", 1 }, "Unmask High Freq",
            highRange, 12000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "unmask_sc_source", 1 }, "Unmask Sidechain",
            juce::StringArray { "Ext SC", "Self" }, 0));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "unmask_delta", 1 }, "Unmask Delta", false));
    }

    void addVocalVoicesControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "voices_doubler_mix", 1 }, "Voices Doubler",
            percentageRange (0.50f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "voices_doubler_detune", 1 }, "Doubler Detune",
            juce::NormalisableRange<float> (0.0f, 50.0f, 0.5f), 11.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ct")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "voices_doubler_delay", 1 }, "Doubler Delay",
            juce::NormalisableRange<float> (2.0f, 35.0f, 0.5f), 15.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "voices_doubler_voices", 1 }, "Doubler Voices",
            juce::StringArray { "2 Voices", "4 Voices" }, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "voices_harm_mix", 1 }, "Voices Harmony",
            percentageRange (0.50f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "voices_harm_mode", 1 }, "Harmony Mode",
            juce::StringArray { "Diatonic", "Manual", "MIDI" }, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "voices_harm_interval", 1 }, "Harmony Interval",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 1.0f), 4.0f,
            juce::AudioParameterFloatAttributes().withLabel ("st")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "voices_harm_spread", 1 }, "Harmony Spread",
            percentageRange (0.50f), 0.65f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "voices_dim_amount", 1 }, "Voices Dimension",
            percentageRange (0.50f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "voices_dim_air", 1 }, "Dimension Air",
            juce::NormalisableRange<float> (0.0f, 6.0f, 0.1f), 2.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
    }

    void addInsertEffectControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_thresh", 1 }, "Insert Comp 1 Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_ratio", 1 }, "Insert Comp 1 Ratio",
            juce::NormalisableRange<float> (1.0f, 20.0f, 0.1f),
            2.0f,
            juce::AudioParameterFloatAttributes().withLabel (":1")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_attack", 1 }, "Insert Comp 1 Attack",
            juce::NormalisableRange<float> (0.1f, 100.0f, 0.1f),
            10.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_release", 1 }, "Insert Comp 1 Release",
            juce::NormalisableRange<float> (10.0f, 1000.0f, 1.0f),
            120.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_makeup", 1 }, "Insert Comp 1 Makeup",
            juce::NormalisableRange<float> (-12.0f, 24.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_upward", 1 }, "Insert Comp 1 Upward",
            percentageRange (0.50f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp1_mode", 1 }, "Insert Comp 1 Mode",
            juce::StringArray { "VCA", "FET", "OPTO", "TUBE", "BUS", "CLEAN", "MULTIBAND", "OTT" }, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_mix", 1 }, "Insert Comp 1 Mix",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
            100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "ins_comp1_autogain", 1 }, "Insert Comp 1 Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_st_link", 1 }, "Insert Comp 1 ST Link",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_knee", 1 }, "Insert Comp 1 Knee",
            juce::NormalisableRange<float> (0.0f, 24.0f, 0.5f), 3.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_sc_hpf", 1 }, "Insert Comp 1 SC HPF",
            juce::NormalisableRange<float> (0.0f, 400.0f, 1.0f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_lookahead", 1 }, "Insert Comp 1 Lookahead",
            juce::NormalisableRange<float> (0.0f, 5.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_input", 1 }, "Insert Comp 1 Input",
            juce::NormalisableRange<float> (-12.0f, 24.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_peak_red", 1 }, "Insert Comp 1 Peak Red",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_emphasis", 1 }, "Insert Comp 1 Emphasis",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "ins_comp1_opto_limit", 1 }, "Insert Comp 1 Opto Limit", false));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp1_fet_ratio", 1 }, "Insert Comp 1 FET Ratio",
            juce::StringArray { "4:1", "8:1", "12:1", "20:1", "ALL" }, 0));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp1_tube_tc", 1 }, "Insert Comp 1 Tube TC",
            juce::StringArray { "1 (0.2ms/0.3s)", "2 (0.2ms/0.8s)", "3 (0.4ms/2.0s)",
                                "4 (0.8ms/5.0s)", "5 (Auto Fast)", "6 (Auto Slow)" }, 0));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp1_bus_ratio", 1 }, "Insert Comp 1 Bus Ratio",
            juce::StringArray { "2:1", "4:1", "10:1" }, 1));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp1_bus_attack", 1 }, "Insert Comp 1 Bus Attack",
            juce::StringArray { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 4));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp1_bus_release", 1 }, "Insert Comp 1 Bus Release",
            juce::StringArray { "0.1 s", "0.3 s", "0.6 s", "1.2 s", "AUTO" }, 4));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp1_ch_mode", 1 }, "Insert Comp 1 Channel Mode",
            juce::StringArray { "Linked", "Dual Mono", "Mid-Side" }, 0));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "ins_comp1_auto_rel", 1 }, "Insert Comp 1 Auto Release", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_mb_range", 1 }, "Insert Comp 1 MB Range",
            juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f), 24.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_ott_time", 1 }, "Insert Comp 1 OTT Time",
            juce::NormalisableRange<float> (25.0f, 400.0f, 1.0f), 100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_ott_down", 1 }, "Insert Comp 1 OTT Down",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_ott_low", 1 }, "Insert Comp 1 OTT Low",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_ott_mid", 1 }, "Insert Comp 1 OTT Mid",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp1_ott_high", 1 }, "Insert Comp 1 OTT High",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_thresh", 1 }, "Insert Comp 2 Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_ratio", 1 }, "Insert Comp 2 Ratio",
            juce::NormalisableRange<float> (1.0f, 20.0f, 0.1f),
            2.0f,
            juce::AudioParameterFloatAttributes().withLabel (":1")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_attack", 1 }, "Insert Comp 2 Attack",
            juce::NormalisableRange<float> (0.1f, 100.0f, 0.1f),
            10.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_release", 1 }, "Insert Comp 2 Release",
            juce::NormalisableRange<float> (10.0f, 1000.0f, 1.0f),
            120.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_makeup", 1 }, "Insert Comp 2 Makeup",
            juce::NormalisableRange<float> (-12.0f, 24.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_upward", 1 }, "Insert Comp 2 Upward",
            percentageRange (0.50f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp2_mode", 1 }, "Insert Comp 2 Mode",
            juce::StringArray { "VCA", "FET", "OPTO", "TUBE", "BUS", "CLEAN", "MULTIBAND", "OTT" }, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_mix", 1 }, "Insert Comp 2 Mix",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
            100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "ins_comp2_autogain", 1 }, "Insert Comp 2 Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_st_link", 1 }, "Insert Comp 2 ST Link",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_knee", 1 }, "Insert Comp 2 Knee",
            juce::NormalisableRange<float> (0.0f, 24.0f, 0.5f), 3.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_sc_hpf", 1 }, "Insert Comp 2 SC HPF",
            juce::NormalisableRange<float> (0.0f, 400.0f, 1.0f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_lookahead", 1 }, "Insert Comp 2 Lookahead",
            juce::NormalisableRange<float> (0.0f, 5.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_input", 1 }, "Insert Comp 2 Input",
            juce::NormalisableRange<float> (-12.0f, 24.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_peak_red", 1 }, "Insert Comp 2 Peak Red",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_emphasis", 1 }, "Insert Comp 2 Emphasis",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "ins_comp2_opto_limit", 1 }, "Insert Comp 2 Opto Limit", false));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp2_fet_ratio", 1 }, "Insert Comp 2 FET Ratio",
            juce::StringArray { "4:1", "8:1", "12:1", "20:1", "ALL" }, 0));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp2_tube_tc", 1 }, "Insert Comp 2 Tube TC",
            juce::StringArray { "1 (0.2ms/0.3s)", "2 (0.2ms/0.8s)", "3 (0.4ms/2.0s)",
                                "4 (0.8ms/5.0s)", "5 (Auto Fast)", "6 (Auto Slow)" }, 0));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp2_bus_ratio", 1 }, "Insert Comp 2 Bus Ratio",
            juce::StringArray { "2:1", "4:1", "10:1" }, 1));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp2_bus_attack", 1 }, "Insert Comp 2 Bus Attack",
            juce::StringArray { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 4));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp2_bus_release", 1 }, "Insert Comp 2 Bus Release",
            juce::StringArray { "0.1 s", "0.3 s", "0.6 s", "1.2 s", "AUTO" }, 4));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_comp2_ch_mode", 1 }, "Insert Comp 2 Channel Mode",
            juce::StringArray { "Linked", "Dual Mono", "Mid-Side" }, 0));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "ins_comp2_auto_rel", 1 }, "Insert Comp 2 Auto Release", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_mb_range", 1 }, "Insert Comp 2 MB Range",
            juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f), 24.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_ott_time", 1 }, "Insert Comp 2 OTT Time",
            juce::NormalisableRange<float> (25.0f, 400.0f, 1.0f), 100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_ott_down", 1 }, "Insert Comp 2 OTT Down",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_ott_low", 1 }, "Insert Comp 2 OTT Low",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_ott_mid", 1 }, "Insert Comp 2 OTT Mid",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_comp2_ott_high", 1 }, "Insert Comp 2 OTT High",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_filter1_cutoff", 1 }, "Insert Filter 1 Cutoff",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            18000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_filter1_resonance", 1 }, "Insert Filter 1 Resonance",
            juce::NormalisableRange<float> (0.5f, 10.0f, 0.01f),
            0.71f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_filter1_mode", 1 }, "Insert Filter 1 Mode",
            juce::StringArray {"LP", "HP", "BP"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_filter1_mix", 1 }, "Insert Filter 1 Mix",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
            100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "ins_filter1_autogain", 1 }, "Insert Filter 1 Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_filter1_st_link", 1 }, "Insert Filter 1 ST Link",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_filter2_cutoff", 1 }, "Insert Filter 2 Cutoff",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            18000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_filter2_resonance", 1 }, "Insert Filter 2 Resonance",
            juce::NormalisableRange<float> (0.5f, 10.0f, 0.01f),
            0.71f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_filter2_mode", 1 }, "Insert Filter 2 Mode",
            juce::StringArray {"LP", "HP", "BP"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_filter2_mix", 1 }, "Insert Filter 2 Mix",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
            100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "ins_filter2_autogain", 1 }, "Insert Filter 2 Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_filter2_st_link", 1 }, "Insert Filter 2 ST Link",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
    }

    void addInsertEqControls (ParamLayout& layout)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b1_freq", 1 }, "Insert EQ 1 B1 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            30.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b1_gain", 1 }, "Insert EQ 1 B1 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b1_q", 1 }, "Insert EQ 1 B1 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            0.71f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq1_b1_type", 1 }, "Insert EQ 1 B1 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b1_dyn_range", 1 }, "Insert EQ 1 B1 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b1_dyn_thresh", 1 }, "Insert EQ 1 B1 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b2_freq", 1 }, "Insert EQ 1 B2 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            80.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b2_gain", 1 }, "Insert EQ 1 B2 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b2_q", 1 }, "Insert EQ 1 B2 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            0.71f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq1_b2_type", 1 }, "Insert EQ 1 B2 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b2_dyn_range", 1 }, "Insert EQ 1 B2 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b2_dyn_thresh", 1 }, "Insert EQ 1 B2 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b3_freq", 1 }, "Insert EQ 1 B3 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1200.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b3_gain", 1 }, "Insert EQ 1 B3 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b3_q", 1 }, "Insert EQ 1 B3 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.4f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq1_b3_type", 1 }, "Insert EQ 1 B3 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b3_dyn_range", 1 }, "Insert EQ 1 B3 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b3_dyn_thresh", 1 }, "Insert EQ 1 B3 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b4_freq", 1 }, "Insert EQ 1 B4 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            8000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b4_gain", 1 }, "Insert EQ 1 B4 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b4_q", 1 }, "Insert EQ 1 B4 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            0.71f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq1_b4_type", 1 }, "Insert EQ 1 B4 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b4_dyn_range", 1 }, "Insert EQ 1 B4 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b4_dyn_thresh", 1 }, "Insert EQ 1 B4 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b5_freq", 1 }, "Insert EQ 1 B5 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            18000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b5_gain", 1 }, "Insert EQ 1 B5 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b5_q", 1 }, "Insert EQ 1 B5 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            0.71f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq1_b5_type", 1 }, "Insert EQ 1 B5 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b5_dyn_range", 1 }, "Insert EQ 1 B5 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b5_dyn_thresh", 1 }, "Insert EQ 1 B5 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b6_freq", 1 }, "Insert EQ 1 B6 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b6_gain", 1 }, "Insert EQ 1 B6 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b6_q", 1 }, "Insert EQ 1 B6 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq1_b6_type", 1 }, "Insert EQ 1 B6 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b6_dyn_range", 1 }, "Insert EQ 1 B6 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b6_dyn_thresh", 1 }, "Insert EQ 1 B6 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b7_freq", 1 }, "Insert EQ 1 B7 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b7_gain", 1 }, "Insert EQ 1 B7 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b7_q", 1 }, "Insert EQ 1 B7 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq1_b7_type", 1 }, "Insert EQ 1 B7 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b7_dyn_range", 1 }, "Insert EQ 1 B7 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b7_dyn_thresh", 1 }, "Insert EQ 1 B7 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b8_freq", 1 }, "Insert EQ 1 B8 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b8_gain", 1 }, "Insert EQ 1 B8 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b8_q", 1 }, "Insert EQ 1 B8 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq1_b8_type", 1 }, "Insert EQ 1 B8 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b8_dyn_range", 1 }, "Insert EQ 1 B8 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b8_dyn_thresh", 1 }, "Insert EQ 1 B8 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b9_freq", 1 }, "Insert EQ 1 B9 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b9_gain", 1 }, "Insert EQ 1 B9 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b9_q", 1 }, "Insert EQ 1 B9 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq1_b9_type", 1 }, "Insert EQ 1 B9 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b9_dyn_range", 1 }, "Insert EQ 1 B9 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b9_dyn_thresh", 1 }, "Insert EQ 1 B9 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b10_freq", 1 }, "Insert EQ 1 B10 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b10_gain", 1 }, "Insert EQ 1 B10 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b10_q", 1 }, "Insert EQ 1 B10 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq1_b10_type", 1 }, "Insert EQ 1 B10 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b10_dyn_range", 1 }, "Insert EQ 1 B10 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b10_dyn_thresh", 1 }, "Insert EQ 1 B10 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b11_freq", 1 }, "Insert EQ 1 B11 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b11_gain", 1 }, "Insert EQ 1 B11 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b11_q", 1 }, "Insert EQ 1 B11 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq1_b11_type", 1 }, "Insert EQ 1 B11 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b11_dyn_range", 1 }, "Insert EQ 1 B11 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b11_dyn_thresh", 1 }, "Insert EQ 1 B11 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b12_freq", 1 }, "Insert EQ 1 B12 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b12_gain", 1 }, "Insert EQ 1 B12 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b12_q", 1 }, "Insert EQ 1 B12 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq1_b12_type", 1 }, "Insert EQ 1 B12 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b12_dyn_range", 1 }, "Insert EQ 1 B12 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_b12_dyn_thresh", 1 }, "Insert EQ 1 B12 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_mix", 1 }, "Insert EQ 1 Mix",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
            100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "ins_eq1_autogain", 1 }, "Insert EQ 1 Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_st_link", 1 }, "Insert EQ 1 ST Link",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq1_out_gain", 1 }, "Insert EQ 1 Out Gain",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b1_freq", 1 }, "Insert EQ 2 B1 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            30.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b1_gain", 1 }, "Insert EQ 2 B1 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b1_q", 1 }, "Insert EQ 2 B1 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            0.71f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq2_b1_type", 1 }, "Insert EQ 2 B1 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b1_dyn_range", 1 }, "Insert EQ 2 B1 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b1_dyn_thresh", 1 }, "Insert EQ 2 B1 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b2_freq", 1 }, "Insert EQ 2 B2 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            80.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b2_gain", 1 }, "Insert EQ 2 B2 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b2_q", 1 }, "Insert EQ 2 B2 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            0.71f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq2_b2_type", 1 }, "Insert EQ 2 B2 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b2_dyn_range", 1 }, "Insert EQ 2 B2 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b2_dyn_thresh", 1 }, "Insert EQ 2 B2 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b3_freq", 1 }, "Insert EQ 2 B3 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1200.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b3_gain", 1 }, "Insert EQ 2 B3 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b3_q", 1 }, "Insert EQ 2 B3 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.4f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq2_b3_type", 1 }, "Insert EQ 2 B3 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b3_dyn_range", 1 }, "Insert EQ 2 B3 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b3_dyn_thresh", 1 }, "Insert EQ 2 B3 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b4_freq", 1 }, "Insert EQ 2 B4 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            8000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b4_gain", 1 }, "Insert EQ 2 B4 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b4_q", 1 }, "Insert EQ 2 B4 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            0.71f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq2_b4_type", 1 }, "Insert EQ 2 B4 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b4_dyn_range", 1 }, "Insert EQ 2 B4 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b4_dyn_thresh", 1 }, "Insert EQ 2 B4 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b5_freq", 1 }, "Insert EQ 2 B5 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            18000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b5_gain", 1 }, "Insert EQ 2 B5 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b5_q", 1 }, "Insert EQ 2 B5 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            0.71f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq2_b5_type", 1 }, "Insert EQ 2 B5 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b5_dyn_range", 1 }, "Insert EQ 2 B5 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b5_dyn_thresh", 1 }, "Insert EQ 2 B5 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b6_freq", 1 }, "Insert EQ 2 B6 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b6_gain", 1 }, "Insert EQ 2 B6 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b6_q", 1 }, "Insert EQ 2 B6 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq2_b6_type", 1 }, "Insert EQ 2 B6 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b6_dyn_range", 1 }, "Insert EQ 2 B6 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b6_dyn_thresh", 1 }, "Insert EQ 2 B6 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b7_freq", 1 }, "Insert EQ 2 B7 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b7_gain", 1 }, "Insert EQ 2 B7 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b7_q", 1 }, "Insert EQ 2 B7 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq2_b7_type", 1 }, "Insert EQ 2 B7 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b7_dyn_range", 1 }, "Insert EQ 2 B7 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b7_dyn_thresh", 1 }, "Insert EQ 2 B7 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b8_freq", 1 }, "Insert EQ 2 B8 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b8_gain", 1 }, "Insert EQ 2 B8 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b8_q", 1 }, "Insert EQ 2 B8 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq2_b8_type", 1 }, "Insert EQ 2 B8 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b8_dyn_range", 1 }, "Insert EQ 2 B8 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b8_dyn_thresh", 1 }, "Insert EQ 2 B8 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b9_freq", 1 }, "Insert EQ 2 B9 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b9_gain", 1 }, "Insert EQ 2 B9 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b9_q", 1 }, "Insert EQ 2 B9 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq2_b9_type", 1 }, "Insert EQ 2 B9 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b9_dyn_range", 1 }, "Insert EQ 2 B9 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b9_dyn_thresh", 1 }, "Insert EQ 2 B9 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b10_freq", 1 }, "Insert EQ 2 B10 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b10_gain", 1 }, "Insert EQ 2 B10 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b10_q", 1 }, "Insert EQ 2 B10 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq2_b10_type", 1 }, "Insert EQ 2 B10 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b10_dyn_range", 1 }, "Insert EQ 2 B10 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b10_dyn_thresh", 1 }, "Insert EQ 2 B10 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b11_freq", 1 }, "Insert EQ 2 B11 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b11_gain", 1 }, "Insert EQ 2 B11 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b11_q", 1 }, "Insert EQ 2 B11 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq2_b11_type", 1 }, "Insert EQ 2 B11 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b11_dyn_range", 1 }, "Insert EQ 2 B11 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b11_dyn_thresh", 1 }, "Insert EQ 2 B11 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b12_freq", 1 }, "Insert EQ 2 B12 Freq",
            juce::NormalisableRange<float> (20.0f, 20000.0f, 1.0f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Hz")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b12_gain", 1 }, "Insert EQ 2 B12 Gain",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b12_q", 1 }, "Insert EQ 2 B12 Q",
            juce::NormalisableRange<float> (0.1f, 18.0f, 0.01f),
            1.0f,
            juce::AudioParameterFloatAttributes().withLabel ("Q")));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { "ins_eq2_b12_type", 1 }, "Insert EQ 2 B12 Type",
            juce::StringArray {"BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH"}, 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b12_dyn_range", 1 }, "Insert EQ 2 B12 Dyn Range",
            juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_b12_dyn_thresh", 1 }, "Insert EQ 2 B12 Dyn Thresh",
            juce::NormalisableRange<float> (-60.0f, 0.0f, 0.5f),
            -18.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_mix", 1 }, "Insert EQ 2 Mix",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
            100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { "ins_eq2_autogain", 1 }, "Insert EQ 2 Auto Gain", false));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_st_link", 1 }, "Insert EQ 2 ST Link",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "ins_eq2_out_gain", 1 }, "Insert EQ 2 Out Gain",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
    }

} // namespace

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout FirstAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // One call per group, in the order the parameters were declared in before the
    // split - the order IS the table, so it cannot be shuffled without changing what
    // a saved session and a preset mean.
    addMonitorControls (layout);
    addSubFundAndWidthControls (layout);
    addDeckControls (layout);
    addTapeDelayControls (layout);
    addOffsetAndNoiseControls (layout);
    addTransportControls (layout);
    addTuningControls (layout);
    addLanguageControl (layout);
    addSaturationMixControls (layout);
    addAmpVoicingControls (layout);
    addPreampControl (layout);
    addDiBoxControls (layout);
    addMediaWearControls (layout);
    addReverbControls (layout);
    addColourControls (layout);
    addVinylControls (layout);
    addTypeSwitchControls (layout);
    addDelaySyncControls (layout);
    addTransientControls (layout);
    addModelMixControls (layout);
    addEffectsRackControls (layout);
    addRiderControls (layout);
    addLimiterControls (layout);
    addClipperControls (layout);
    addAntiResonantControls (layout);
    addGateControls (layout);
    addUtilityControls (layout);
    addStereoControlControls (layout);
    addDitherControls (layout);
    addDeHumControls (layout);
    addDenoiseControls (layout);
    addExciterControls (layout);
    addUnmaskControls (layout);
    addVocalVoicesControls (layout);
    addMasterAutoEqControls (layout);
    addCoreMixControls (layout);
    addCoreAutoGainControls (layout);
    addCoreStLinkControls (layout);
    addInsertEffectControls (layout);
    addInsertEqControls (layout);

    return layout;
}
