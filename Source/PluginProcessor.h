/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_opengl/juce_opengl.h>

// JUCE's module headers, the same modules the generated JuceHeader.h carried,
// narrowed to the ones this file uses. `using namespace juce` comes with them,
// which is what the unqualified names below relied on.
#if ! DONT_SET_USING_JUCE_NAMESPACE
using namespace juce;
#endif


// Which optional libraries this build actually has - chowdsp's math and DSP utils,
// RTNeural, xsimd and the four real-time-safe third-party utilities - is decided in
// ONE place now, Source/DSP/OptionalLibraries.h, and reported as the J37_HAS_*
// macros. It moved out of this file because the stages that read those macros live
// in headers of their own and are compiled by harnesses that have neither JUCE nor
// the libraries on their include path: a header that branches on a macro has to be
// able to find the file that decides it. What it defines is J37_HAS_CHOWDSP_MATH,
// J37_HAS_RTNEURAL, J37_HAS_XSIMD, J37_HAS_RWQ and J37_HAS_POCKETFFT - and every one
// of them is read by a stage, which tests/linkline/check_linkline.py checks. The last of those is
// read by Source/DSP/SpectrumAnalyser.h - the one stage that needs a library this
// repository does not vendor JUCE-side - and it is included below with the rest of
// the engine's stages, because its bands travel in the telemetry frame this file
// declares.
//
// It is included at exactly this point because Source/DSP/J37Math.h below reads the
// first of them and Source/DSP/NeuralStage.h reads the third.
#include "DSP/AutoGainCompensator.h"
#include "DSP/GateProcessor.h"
#include "DSP/LoFiHoldClock.h"
#include "DSP/MultibandPhaseGuard.h"
#include "DSP/ModelTypeList.h"
#include "DSP/StereoDelayFeedback.h"
#include "DSP/SafetyLimiter.h"
#include "DSP/StereoOffsetBuffer.h"
#include "DSP/OptionalLibraries.h"
#include "DSP/Oversampler.h"
#include "DSP/ParameterSnapshot.h"
#include "DSP/RiderProcessor.h"
#include "DSP/LimiterProcessor.h"
#include "DSP/AntiResonantProcessor.h"
#include "DSP/ClipperProcessor.h"
#include "DSP/DeHumProcessor.h"
#include "DSP/DitherProcessor.h"
#include "DSP/DspAssistant.h"
#include "DSP/ExciterProcessor.h"
#include "DSP/MasterAutoEq.h"
#include "DSP/MasteringMeter.h"
#include "DSP/ReferenceAbBuffer.h"
#include "DSP/SpectralBlur.h"
#include "DSP/SpectralDenoise.h"
#include "DSP/StereoControl.h"
#include "DSP/UnmaskProcessor.h"
#include "DSP/UtilityProcessor.h"
#include "DSP/VocalVoices.h"

// The OSC codec and its address map (Source/Net). They are JUCE-free headers, so
// including them here costs nothing to a harness and buys the processor one thing:
// the module's outgoing messages are built by the SAME Surface the receiving half
// will one day route with, so the addresses the panel publishes are not a second
// copy of the map. See the banner in PluginProcessor.cpp for what is still missing
// before the surface is switched on as a listener.
#include "Net/OscSurface.h"

// The OSC ring's ball, shared with the editor's widget. JUCE-free, fixed-step and
// small enough for the audio thread: the engine and the panel step the same code,
// so the note does not change character when the window does.
#include "OscBall.h"

// The OSC module's struck voice. A six-mode resonator bank rather than a sine:
// JUCE-free and allocation-free, so the harness can render it and the audio
// thread can run it without knowing about either.
#include "DSP/ModalVoice.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

// The scalar math bridge every DSP stage calls. Moved out of this file, so the
// harnesses can include it directly instead of having its text cut out of here;
// Source/DSP/J37Math.h states the conventions the rest of Source/DSP/ follows.
// It is included at exactly this point because it reads J37_HAS_CHOWDSP_MATH,
// which Source/DSP/OptionalLibraries.h above decides.
#include "DSP/J37Math.h"

//==============================================================================
/**
    TAPE TYPE's stock list, in one place, for the three places that need it.

    The control is described three times over: the choice parameter the host reads
    and the panel's attachment is bound to, the combo box that draws the names, and
    the engine's switch that implements them. Only the last two are on screen, so a
    disagreement between the parameter and the combo box hides from every angle that
    is easy to check - the panel draws all twelve, the engine implements all twelve,
    the DSP harness passes because it renders the engine directly rather than going
    through the parameter, and the build is clean because a short choice list is
    perfectly legal C++.

    That is not a hypothetical. The parameter declared eight while the panel and the
    engine had twelve, and because ComboBoxAttachment clamps the selection to the
    number of choices the parameter itself declares, the four newest stocks were
    listed on the panel, implemented in the engine, and impossible to select.

    So the names live here, once, and the parameter and the panel both build their
    lists from them; the two can no longer be written out of step. tapeStockCount is
    the count they agree on and the array below is sized to it, so adding a name
    without bumping the count - or bumping the count without adding a name - is a
    compile error rather than a stock that cannot be selected.

    The third list, the engine's switch, is checked at run time instead: C++ cannot
    count case labels. See the jassert that guards it.
*/
inline constexpr int tapeStockCount = 13;

inline constexpr std::array<const char*, tapeStockCount> tapeStockNames
{
    "J37", "Ampex 456", "Studer A800", "Chrome", "Type 111", "GP9",
    "Quantegy 499", "RTM SM911", "SM 468", "888", "815", "811",
    // The OFF entry, and it is deliberately LAST rather than first.
    //
    // A model list is indexed by NUMBER everywhere - the parameter, the
    // presets, the saved sessions, the engine's switch - so inserting an entry
    // at the front would renumber all twelve real stocks and silently load a
    // different tape into every existing session and factory preset. Appending
    // costs nothing but a scroll to the bottom of the list, and it is the only
    // ordering that keeps the existing twelve where they were.
    //
    // What OFF means is per-family, but it is always the same idea: the stage
    // does not exist. On a TAPE model list it makes the machine a pure
    // solid-state amplifier with no magnetic medium in it at all.
    "Off"
};

/** The index of the OFF entry in every model list. Named, because the engine
    tests for it in six different switches and a bare 12 would be a magic number
    that silently stops being right the moment a model is appended. */
inline constexpr int modelOffIndex = tapeStockCount - 1;

static_assert (j37model::namesAreComplete (tapeStockNames),
               "tapeStockCount and tapeStockNames must describe the same number of tape stocks");

/**
    The same list as the juce::StringArray that both sides of the control need.

    A function rather than a constant because juce::StringArray is not a literal
    type, and because the constructor takes one; the names above remain the single
    source of truth and this is only the conversion. In the header rather than in
    either .cpp because the parameter is built in the processor and the combo box in
    the editor, and the whole point is that neither of them owns a copy.
*/
inline juce::StringArray tapeStockNameList() { return j37model::toStringArray (tapeStockNames); }


// The saturation core and the four type lists that voice its non-tape principles.
// Moved out of this file, so the harnesses include it directly instead of having
// its text cut out of here.
#include "DSP/SaturationCore.h"

// The vinyl type list - the count, the names and their completeness check -
// lives in its own header now (Source/DSP/VinylTypes.h), because the
// engine's switch caches clamp to its count and a header under Source/DSP/
// cannot include this one. The prose explaining why vinyl is the odd
// family moved with it.
#include "DSP/VinylTypes.h"


// The amplifier's behaviour around the clipping curve - sag, presence, the
// cabinet and the bias shift. Moved out of this file, prose and all: Source/DSP/
// is where its code and the note explaining it now live together.
#include "DSP/AmpVoicing.h"
#include "DSP/SaturationModuleStage.h"

// The transient designer. Moved out of this file; measured on signal by
// tests/dsp/subfund_test.cpp, which includes the header directly.
#include "DSP/TransientShaper.h"

// The creative effects rack, and the multiband compressor that replaces the
// conventional single-band one on the finished signal. The rack is one stage
// holding twenty-five, each a header of its own under Source/DSP/Fx/; the
// compressor is a single class because its three bands share one set of controls.
// Neither names JUCE, which is what lets tests/fx render through them as they
// ship.
#include "DSP/FxRack.h"
#include "DSP/Fx/FxDynamics.h"


// The neural stage, and with it the rate bridge it HOLDS and the optional-library
// probes it is compiled under: the header includes both itself, so this file no
// longer has to put the bridge ahead of the stage that holds one. It is the last
// struct the DSP harness still had to cut by text, and it is compiled in two shapes
// - tests/dsp/ includes it with J37_HAS_RTNEURAL 0 (the pass-through) and
// tests/neural/ with it 1, against a stand-in for RTNeural's own API.
#include "DSP/NeuralStage.h"


// The IR cabinet stage: one convolution per channel against a user-loaded impulse
// response. Moved out of this file, prose and all: Source/DSP/ is where its code and
// the note explaining it now live together. It is also the header that says, in the
// directory's own terms, which JUCE modules its includer has to have - and the header
// that made tests/dsp/check_headers_juce.sh grow juce_dsp and juce_audio_formats.
#include "DSP/IrStage.h"

// The input stage: the preamp, the distortion and the DI box. Moved out of this
// file, prose and all: Source/DSP/ is where its code and the note explaining it
// now live together.
#include "DSP/InputStage.h"

// The tape condition: FLUX, WEAR and MECHANICS, the three slow facts about the
// machine. Moved out of this file, prose and all: Source/DSP/ is where its code
// and the note explaining it now live together.
#include "DSP/TapeCondition.h"

// The room. Dattorro's plate against el-visio/dattorro-verb, wrapped in
// Source/DSP/: the tank runs at the rate its delay lengths were chosen at and the
// wrapper carries the signal across. Prose and all, it lives there now.
#include "DSP/DattorroRoom.h"

// The vinyl stage: surface noise, rumble and the RIAA playback curve. Moved out
// of this file, so the harnesses can include it directly instead of having its
// text cut out of here.
#include "DSP/VinylStage.h"

// The vinyl stage's user noise print: the WAV decoder (Source/DSP/NoiseDecoder.*)
// and the background loader that feeds the two stages above it. Moved out of this
// file for the same reason, and it is the header that names the ONE JUCE module
// it needs (juce_core) rather than inheriting it: everything else it uses is std.
#include "DSP/NoiseLoader.h"

// The equaliser: three tone bands, a high-pass and a low-pass. Moved out of this
// file, prose and all: Source/DSP/ is where its code and the note explaining it
// now live together.
#include "DSP/ThreeBandEq.h"

// The sample clock and the smoother that reads it: the one place where JUCE's
// SmoothedValue has to advance exactly once per SAMPLE rather than once per read.
// Moved out of this file, prose and all.
#include "DSP/SampleSmoother.h"

// The glue compressor. Moved out of this file; measured on signal by
// tests/dsp/subfund_test.cpp, which includes the header directly.
#include "DSP/GlueCompressor.h"
#include "DSP/GlueOperatingPoints.h"
#include "DSP/MixCrossfader.h"
#include "DSP/TapeOutputStage.h"
#include "DSP/TapeTransportFrame.h"


// The conventional feed-forward compressor on the finished signal, separate
// from GlueCompressor down to its detector state. Moved out of this file, prose
// and all.

// The K-weighted loudness meter. Moved out of this file; measured on signal by
// tests/dsp/loudness_test.cpp, which includes the header directly.
#include "DSP/LoudnessMeter.h"

// The subharmonic generator: the undertone series beneath the programme. Moved out
// of this file, so the harness can include it directly instead of having its text
// cut out of here.
#include "DSP/SubharmonicGenerator.h"

// The harmonic analyser. Moved out of this file, prose and all: Source/DSP/ is where
// its code and the note explaining it now live together.
#include "DSP/HarmonicAnalyser.h"

// The spectrum analyser, which reads the same shaper output the harmonic balance
// above is measured on and reports it as a curve instead of two ratios. It pulls
// pocketfft in when the build has it (see the probe in Source/DSP/
// OptionalLibraries.h), which is one more header in every translation unit that
// includes this one - measured at about 0.6 s of -fsyntax-only on the machine this
// was written on, against the 2.0 s the three JUCE modules above already cost.
#include "DSP/SpectrumAnalyser.h"

//==============================================================================
// The pitch tracker: the note the autotune stage corrects towards. Moved out of
// this file, so tests/pitch/ can include it directly instead of having its text
// cut out of here.
#include "DSP/PitchTracker.h"

// The autotune stage's audio path: signalsmith-stretch's phase vocoder when the
// build has it, the granular shifter when it does not. Moved out for the same
// reason as the tracker above.
#include "DSP/CorrectorStage.h"
#include "DSP/AutoTuneInputDelay.h"
#include "Graph/ChainStateCodec.h"
#include "Graph/InsertRackEngine.h"
#include "Graph/ModulationEngine.h"

// The transport rig: one capstan, three keys and a power cut. Moved out of this
// file, so tests/transport/ can include it directly instead of having its text cut
// out of here.
#include "DSP/TransportRig.h"

// The repitch stage: what the machine made, played back at the platter's speed.
// Moved out for the same reason as the rig above.
#include "DSP/RepitchStage.h"

//==============================================================================
/**
    The tape machine. Signal flow, in order:

      input trim -> input glue compressor -> record head (bias + magnetic hysteresis)
      -> tape low-pass and head-gap loss -> tape noise floor and wow/flutter
      -> playback EQ tilt -> output glue compressor -> final gain compensation
      -> output trim -> stereo width
*/
class FirstAudioProcessor  : public juce::AudioProcessor,
                             private juce::Timer
{
public:
    //==============================================================================
    FirstAudioProcessor();
    ~FirstAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRateToUse, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    // AudioProcessor declares BOTH a float and a double processBlock in the headless
    // module. Overriding only the float one hid the double overload, which GCC reports
    // as -Woverloaded-virtual: the base virtual becomes unreachable by name. The using
    // declaration brings it back into scope; the double one is never called for a
    // float-only plugin, but hiding it is still a real interface change.
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

        /** The OSC module's oscillator: the note the deck's ring landed on, mixed into
        the machine's INPUT before any stage touches it - never onto the output, so
        it is the tape, the mix and the output trim the user dialled that shape it.

        Called from processTapeEngine after the BYPASS early-out, so a machine that
        is switched out generates nothing. Its state is the atomics and the counter
        declared beside `oscOnParam`, the modal voice and the ball physics below
        them; all of it belongs to the audio thread, except the ball handoff and
        `oscSector`, which are how the editor's clock passes the instrument over. */
    void mixOscillatorIntoInput (juce::dsp::AudioBlock<float>& block,
                                 float engineSampleRate, int channels);

    /** The engine's own physics clock, for the time when no editor exists.

        The ball's clock is normally the editor's timer, but the module must not
        stop when the window closes: this steps the same fixed-step physics from
        the state the editor handed over and publishes the note and the impact
        pulse the oscillator renders. Gravity, the walls and the spin come from
        Source/OscBall.h, which the editor includes too; a key change while the
        panel is closed retunes the note under the sector the engine last hit.

        Audio thread only, stepped once per block with the block's duration in
        seconds. mixOscillatorIntoInput() calls it only while no editor is on
        screen - that editor's own timer is the clock then - and it never sends
        anything on the OSC wire, which is the message thread's business. */
    void advanceOscBall (double seconds) noexcept;

    /** The tape engine proper; processBlock routes into this, oversampled or not. */
    void processTapeEngine (juce::dsp::AudioBlock<float>, juce::MidiBuffer&);

    /** One stage of processTapeEngine()'s setup: the host tempo and rolling
        read. Writes hostTempoBpm/hostTempoValid and returns the rolling
        default (true) unless the playhead supplies a parked position. */
    bool readHostTempo (bool& hostRolling) noexcept;

    /** One stage of the setup: rebuilds the tone coefficients only when
        TONE, the character or the engine rate moved since the last block. */
    void refreshToneCoefficientsIfNeeded (const j37params::Values& snapshot,
                                          float engineSampleRate) noexcept;

    /** One stage of the setup: publishes the corrector's latency when the
        engaged stages changed what it is, so the host number stays true. */
    void publishCorrectorLatencyIfChanged (float autoTuneStrength) noexcept;

    /** One stage of the setup: hands the rig's settled transport state to
        the editor timer atomics instead of calling the host from here. */
    void flushTransportStateRequest() noexcept;


    struct BlockContext
    {
        int samples = 0;
        int channels = 0;
        float sampleRate = 0.0f;
    };

    /** One block's worth of the tape machine: what processTapeEngine() works out before a
        sample is touched, and what the per-sample loop then reads and carries.

        This is the boundary that was a capture list. The loop was a 1,669-line lambda
        inside processTapeEngine() that captured 68 of that function's own locals by
        reference, so nothing - not a reader, not the compiler - could tell the block's
        setup from one sample's work; now the setup fills this in and the loop takes it as
        an argument, and `processOneSample` can be read on its own.

        Three things about it are deliberate:

          * **A field cannot be `const`.** The locals it replaces were mostly declared
            `const` (a block's coefficients do not change while it runs). What those
            promises are now is a rule of the split: the setup writes every field, once,
            before the loop starts, and the loop reads them - except the fifteen
            accumulators at the end of the struct, which are what the loop carries from
            sample to sample and are the only fields it writes.
          * **The fields are grouped by what they are**, not by the order the old
            declarations happened to be in: the block's frame, the controls the hot path
            reads, the machine's curves and levels, the two equalisers' mid-band
            coefficients, the glue pair's operating points, the meters' coefficients, and
            then the loop's own state.
          * **It holds values, not references**, so a block's state is one object with one
            lifetime: processTapeEngine()'s stack frame. Nothing here can outlive the block
            it describes, which is what makes passing it by reference into the machine
            safe. */
    struct EngineBlockContext
    {
        struct TrackGeometry
        {
            int bleedDelaySamples = 0;
            float crosstalk = 0.0f;
            float widthScale = 1.0f;
        };

        struct DelayConfig
        {
            float tone = 0.5f;
            float toneCoefficient = 0.5f;
            float feedbackHpR = 0.99f;
            float controlCoefficient = 0.001f;
            float damp = 0.0f;
            float feedbackDampCoefficient = 1.0f;
        };

        struct MachineConfig
        {
            float driveCurve = 0.0f;
            float flutterDepth = 0.0f;
            float flutterFreq = 0.0f;
            float headGapModulationMask = 0.0f;
            float loadInducedSpeedError = 0.0f;
            float platterPitchExponent = 0.0f;
            float speedBias = 0.0f;
            float tapeCurve = 0.0f;
            float tapeHiss = 0.0f;
            bool tapeTypeSwitching = false;
            float transportActivityGate = 0.0f;
            float twoPi = 0.0f;
            float wearWowCoupling = 0.0f;
            float wowDepth = 0.0f;
            float wowFreq = 0.0f;
        };

        struct MeterState
        {
            float inputLoudnessCoefficient = 0.0f;
            float outputLoudnessCoefficient = 0.0f;
            float vuBallisticCoefficient = 0.0f;
            bool clippingThisBlock = false;
            float currentInputLufs = -70.0f;
            float currentLufs = -70.0f;
            float driftAccumulator = 0.0f;
            std::array<float, 2> inputChainHistory {};
            bool inputClippingThisBlock = false;
            float inputEnvelopeActivity = 0.0f;
            float inputPeak = 0.0f;
            float inputPeakReductionDb = 0.0f;
            double inputSquares = 0.0;
            float outputPeak = 0.0f;
            double outputSquares = 0.0;
            float peakReductionDb = 0.0f;
        };

        // The block's own frame.
        float engineSampleRate = 1.0f;
        int activeChannels = 0;
        std::array<float*, 2> channelData {};
        const juce::MidiBuffer* midiMessages = nullptr;

        // Key top-level controls and block invariants.
        bool antiPhaseGuardOn = false;
        bool safetyGuardOn = false;
        bool autoGainEnabled = false;
        float autoTuneStrength = 0.0f;
        bool offsetRightChannel = false;
        float polaritySign = 1.0f;
        float platterGateExponent = 0.0f;
        float compensationCoefficient = 0.0f;
        float referenceBlockPower = 0.0f;

        // Domain-grouped per-block parameters and coefficients.
        TrackGeometry trackGeometry {};
        DelayConfig delay {};
        MachineConfig machine {};
        j37glueop::GlueOperatingPoints gluePoints {};
        j37dsp::RiderProcessor::Settings riderSettings {};
        float riderAutoAlpha = 0.0f;
        j37dsp::LimiterProcessor::Settings limiterSettings {};
        j37dsp::LimiterProcessor::BlockCoeffs limiterCoeffs {};
        j37dsp::ClipperProcessor::Settings clipperSettings {};
        j37dsp::ClipperProcessor::BlockCoeffs clipperCoeffs {};
        j37dsp::GateProcessor::Settings gateSettings {};
        j37dsp::GateProcessor::BlockCoeffs gateCoeffs {};
        j37dsp::UtilityProcessor::Settings utilitySettings {};
        j37dsp::UtilityProcessor::BlockCoeffs utilityCoeffs {};
        j37dsp::StereoControl::Settings stereoControlSettings {};
        j37dsp::StereoControl::BlockCoeffs stereoControlCoeffs {};
        j37dsp::DitherProcessor::Settings ditherSettings {};
        j37out::Setup outputStage {};
        MeterState meters {};
    };

    /** Shared values produced by the input stage for one audio frame. */
    struct SampleInputContext
    {
        std::array<float, 2> trimmedByChannel {};
        float detectorPower = 0.0f;
    };

    /** Per-sample smoother snapshot and transport frame advanced once per sample. */
    struct SampleFrameControls
    {
        float inputGain = 1.0f;
        float outputGain = 1.0f;
        bool loFiModeForFrame = false;
        float currentWidth = 0.5f;
        float mixNow = 1.0f;
        j37dsp::MixCrossfader::Gains mixGains {};
        float bypassMix = 1.0f;
        float deltaMix = 0.0f;
        float driveNow = 0.0f;
        float asymmetryNow = 0.0f;
        float diNow = 0.0f;
        float diLoadNow = 0.0f;
        float diTransformerNow = 0.0f;
        float distortionNow = 0.0f;
        float preampNow = 0.0f;
        j37dsp::TapeTransportFrame transport {};
        float glueShare = 1.0f;
        float linkNow = 1.0f;
        float coreTapeMix = 1.0f;
        float corePreampMix = 1.0f;
        float coreDiBoxMix = 1.0f;
        std::array<float, mibox::saturationFlavorCount> coreSatMix { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
        float coreAmpCabMix = 1.0f;
        float coreDelayMix = 1.0f;
        float coreDynamicsMix = 1.0f;
        std::array<float, mibox::fxModuleCount> coreFxMix {
            1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
            1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f
        };
        float coreRiderMix = 1.0f;
        float coreCleanupMix = 1.0f;
        float coreLimiterMix = 1.0f;
        float coreClipperMix = 1.0f;
        float coreSubfundMix = 1.0f;
        float coreGateMix = 1.0f;
        float coreUtilityMix = 1.0f;
        float coreStereoControlMix = 1.0f;
    };

    /** Linked and per-channel input glue state for one sample frame. */
    struct InputGlueFrame
    {
        SampleInputContext inputContext {};
        float linkedCompressionGain = 1.0f;
        float inputReductionDb = 0.0f;
        std::array<float, 2> perChannelReductionDb {};
    };

    /** Prepare the block frame, clear output-only channels, and honor the fast bypass path. */
    bool prepareTapeBlock (juce::dsp::AudioBlock<float>& block, EngineBlockContext& state,
                           int& numSamples, BlockContext& context);
    /** Read the host parameters once at the block boundary. */
    j37params::Values readTapeBlockParameters() const;
    /** Run the per-sample machine, then the post-machine stages in their original order. */
    void processTapeSamples (juce::dsp::AudioBlock<float>& block, EngineBlockContext& state,
                             int numSamples, const BlockContext& context);
    /** Fold block measurements into the slow saturation state and publish telemetry. */
    void finishTapeEngineBlock (EngineBlockContext& state, const BlockContext& context,
                                int numSamples, float squeezeDriveSmoothing);

    /** The machine: orchestrates one sample frame through the per-sample DSP stages. */
    void processOneSample (EngineBlockContext& state, int sample) noexcept;
    SampleFrameControls readSampleFrameControls (EngineBlockContext& state) noexcept;
    InputGlueFrame computeInputGlueFrame (EngineBlockContext& state, int sample,
                                          const SampleFrameControls& frame) noexcept;
    float processChannelFrontEnd (EngineBlockContext& state, int channel, int sample,
                                  const SampleFrameControls& frame,
                                  const InputGlueFrame& inputGlue,
                                  float& outMachineDryInput) noexcept;
    float processChannelModulationAndSaturation (EngineBlockContext& state, int channel, float input,
                                                 const SampleFrameControls& frame,
                                                 float& outUndertone,
                                                 float& outAfterSatAndAmp) noexcept;
    float processChannelTapeLossesAndPlayback (EngineBlockContext& state, int channel,
                                               float voicedCore) noexcept;
    float processChannelDelayAndCrossfade (EngineBlockContext& state, int channel, float dcBlocked,
                                           float machineDry, const SampleFrameControls& frame,
                                           std::array<float, 2>& delayFeedbackWriteFrame,
                                           std::array<float, 2>& delayWriteFrame) noexcept;
    void processPostTapeSyncAndAutoGain (EngineBlockContext& state, const SampleFrameControls& frame,
                                         const InputGlueFrame& inputGlue,
                                         std::array<float, 2>& tapeOutput,
                                         const std::array<float, 2>& machineDryInput,
                                         const std::array<float, 2>& undertoneOutput,
                                         std::array<float, 2>& outSignal,
                                         std::array<float, 2>& outMachineDry) noexcept;
    void processOutputEffectsAndProtection (EngineBlockContext& state, int sample,
                                            const SampleFrameControls& frame,
                                            std::array<float, 2>& outputSignal,
                                            const std::array<float, 2>& machineDry) noexcept;
    SampleInputContext prepareSampleInput (const EngineBlockContext& state, int sample,
                                           float inputGain) noexcept;
    void updateSampleLoudnessMeters (EngineBlockContext& state, int sample) noexcept;

    bool processBypassedBlock (juce::dsp::AudioBlock<float>&, const BlockContext&);
    bool processPostMachineStages (juce::dsp::AudioBlock<float>&, const BlockContext&,
                                   const juce::MidiBuffer* midiMessages = nullptr);
    bool processIrStage (juce::dsp::AudioBlock<float>&, int channels, int samples, float irMix);
    bool processReverbAndVinylStages (juce::dsp::AudioBlock<float>&, const BlockContext&,
                                      float irMix, bool irActive);
    void processPostEffectsSafetyLimiter (juce::dsp::AudioBlock<float>&, int channels, int samples);
    void processAutoTuneSample (float* stereoSamples, int channels, float rate) noexcept;
    void updateAutoTuneChannel (float* samples, int channel, PitchTracker& tracker,
                                int tonic, int mode, float amount, float tolerance,
                                float gateThreshold, float glide, float releaseGlide,
                                float stageRate);
    void publishBlockTelemetry (const BlockContext& context,
                                float inputPeak, float inputRms,
                                float outputPeak, float outputRms,
                                float inputPeakReductionDb, float peakReductionDb,
                                float inputEnvelopeActivity, float driftNow,
                                bool clipping, bool inputClipping,
                                float currentLufs, float currentInputLufs, float driveInto);
    static const std::array<int, 12>& scaleOffsetsForMode (int modeIndex) noexcept;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override;

        AudioProcessorParameter* getBypassParameter() const noexcept override
        {
            if (auto* p = parameters.getParameter ("bypass"))
                return const_cast<AudioProcessorParameter*> (static_cast<const AudioProcessorParameter*> (p));
            return nullptr;
        }

        const juce::String getName() const override;

        bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;
    bool isSidechainConnected() const noexcept
    {
        return sidechainConnectedPublished.load (std::memory_order_relaxed);
    }

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState parameters;

    //==============================================================================
    //  Premium workflow: oversampling, factory presets, A/B compare, undo/redo.

    /** Oversampling quality selector, shown to the host as a parameter too. */
    enum class OversamplingFactor : int
    {
        off = 0,
        x2  = 1,
        x4  = 2,
        x8  = 3
    };

    OversamplingFactor getOversamplingFactor() const noexcept
    {
        return currentOversampling;
    }

    /** Undo manager shared with the editor (wired to Ctrl+Z / Ctrl+Y there). */
    juce::UndoManager& getUndoManager() noexcept { return undoManager; }

    /** Number of factory presets, including the Minimum and Maximum range endpoints.
        Derived from the resource list, which CMake builds from the JSON files - so
        it cannot be 26 while the files say something else. */
    static int numFactoryPresets();

    struct FactoryPresetMeta
    {
        juce::String name;
        juce::String category;
        juce::StringArray tags;
        bool usesInserts = false;
        bool usesCustomOrder = false;
    };

    /** Display names of the factory presets, in order, read from the JSON files. */
    static juce::StringArray getPresetNames();

    /** Metadata (name, category, tags, insert flag) for factory preset `index`. */
    static FactoryPresetMeta getFactoryPresetMeta (int index);

    /** Distinct factory preset categories sorted alphabetically. */
    static juce::StringArray getAllPresetCategories();

    /** Distinct factory preset tags sorted alphabetically. */
    static juce::StringArray getAllPresetTags();

    /** Indices of factory presets matching text query (name/category/tags), optional
        category filter, and optional tag filter (case-insensitive). */
    static std::vector<int> searchFactoryPresets (const juce::String& query,
                                                  const juce::String& categoryFilter = {},
                                                  const juce::String& tagFilter = {});

    /** Applies factory preset `index` (0..numFactoryPresets()-1) with one undo transaction. */
    void applyFactoryPreset (int index);

    /** The index of the last factory preset the user (or a session load) selected. */
    int getLastPresetIndex() const noexcept { return lastPresetIndex.load (std::memory_order_relaxed); }

    //==============================================================================
    //  User presets - stored on disk next to the factory list.
    //
    //  A factory preset covers the machine's range; a USER preset freezes the whole
    //  machine exactly as it stands, including anything the factory list has no row
    //  for. Files live in <user app data>/MiBoX/Presets with a .miboxpreset
    //  extension, so they survive plugin updates and are shared by
    //  every instance.
    //==============================================================================

    /** Names of the user presets found on disk, sorted alphabetically. */
    juce::StringArray getUserPresetNames() const;

    /** Inspects a saved user preset for insert slots (`[+]`) and custom core order (`[ORDER]`). */
    void getUserPresetFlags (const juce::String& name,
                             bool& usesInserts,
                             bool& usesCustomOrder) const;

    /** Saves the current full machine state as a user preset. Returns true on success. */
    bool saveUserPreset (const juce::String& name);

    /** Recalls a user preset by name as one undoable transaction. Returns true on success. */
    bool applyUserPreset (const juce::String& name);

    /** Deletes a user preset file from disk. Returns true if the file existed. */
    bool deleteUserPreset (const juce::String& name);

    /** The user preset currently loaded, or an empty string when none is active. */
    juce::String getCurrentPresetName() const { return currentPresetName; }

    /** Mix Box modular insert engine (PRE / MID / POST zones, P6 / P6b). */
    mibox::InsertRackEngine& getInsertRackEngine() noexcept { return insertRackEngine; }
    const mibox::InsertRackEngine& getInsertRackEngine() const noexcept { return insertRackEngine; }

    void setChainState (const mibox::ChainState& next)
    {
        insertRackEngine.setChainState (next);
        updateAtomicCoreOrder (next.order);
        std::uint64_t muted = 0;
        for (const auto k : next.removedCore)
            if (mibox::isCoreKind (k))
                muted |= (std::uint64_t { 1 } << static_cast<unsigned> (k));
        for (const auto k : next.bypassedCore)
            if (mibox::isCoreKind (k))
                muted |= (std::uint64_t { 1 } << static_cast<unsigned> (k));
        mutedCoreMask.store (muted, std::memory_order_release);
        publishReportedLatency();
    }

    void applyChainStateWithUndo (const mibox::ChainState& next, const juce::String& actionName);

    const mibox::ChainState& getChainState() const noexcept
    {
        return insertRackEngine.getChainState();
    }

    bool isCustomCoreOrder() const noexcept
    {
        return customCoreOrderActive.load (std::memory_order_acquire);
    }

    bool hasRemovedCoreModules() const noexcept
    {
        return insertRackEngine.getChainState().hasRemovedCore();
    }

    void resetCoreOrder()
    {
        auto next = mibox::makeDefaultChainState();
        next.pre = insertRackEngine.getChainState().pre;
        next.mid = insertRackEngine.getChainState().mid;
        next.post = insertRackEngine.getChainState().post;
        setChainState (next);
    }

    juce::String getChainCompatibilityWarning() const { return chainCompatibilityWarning; }

    void attachChainStateToTree (juce::ValueTree& tree) const
    {
        if (auto existing = tree.getChildWithName (mibox::chainRootId); existing.isValid())
            tree.removeChild (existing, nullptr);
        tree.addChild (mibox::chainStateToTree (insertRackEngine.getChainState()), -1, nullptr);
    }

    void restoreChainStateFromTree (const juce::ValueTree& tree)
    {
        const auto decoded = mibox::chainStateFromTree (tree);
        chainCompatibilityWarning = decoded.skippedUnknownOrFutureSlot
            ? "Some slots from a newer MiBoX build were skipped."
            : juce::String {};
        setChainState (decoded.state);
    }

    /** True when the live state has drifted from the loaded (factory or user) preset. */
    bool isPresetDirty() const noexcept { return presetDirty.load (std::memory_order_relaxed); }

    /** Stores the current settings into slot A or B (0 = A, 1 = B). */
    void copyToCompareSlot (int slot);

    /** Recalls slot A or B (0 = A, 1 = B) and swaps the active side. */
    void toggleCompare();

    /** The A/B side that is currently live (0 = A, 1 = B). */
    int getActiveCompareSlot() const noexcept { return activeSlot.load (std::memory_order_relaxed); }

    /** Internal helper for undoable A/B compare swaps. */
    void setActiveCompareSlotRaw (int slot) noexcept
    {
        activeSlot.store (juce::jlimit (0, 1, slot), std::memory_order_relaxed);
    }

    /** True when the settings in the two slots differ (drives the edited dot). */
    bool isCompareDirty() const noexcept { return compareDirty.load (std::memory_order_relaxed); }

    /** Stores the current settings into whichever slot is currently live. */
    void updateActiveCompareSlot();

    /** Swaps the whole APVTS state. Public because the undoable StateSwapAction
        (an anonymous-namespace type in the .cpp, so it cannot be befriended) calls
        it from perform() / undo(); every other caller should go through the
        UndoManager instead. */
    void replaceParameterState (const juce::ValueTree& newState);

    /** Applies a state tree as a single undoable transaction. */
    void applyStateWithUndo (const juce::ValueTree& targetState, const juce::String& transactionName);

    /** Rebuilds the A/B dirty flag from the two stored slot states. */
    void updateCompareDirty();

    //==============================================================================
    //  Live telemetry published by the audio thread and consumed by the editor.
    //  Peaks are exchanged (consumed) by the meter; the rest are plain readings.
    float getInputPeakLevel() noexcept { return inputPeakLevel.exchange (0.0f, std::memory_order_relaxed); }
    float getInputRmsLevel() const noexcept { return inputRmsLevel.load (std::memory_order_relaxed); }
    float getOutputPeakLevel() noexcept { return outputPeakLevel.exchange (0.0f, std::memory_order_relaxed); }
    float getOutputRmsLevel() const noexcept { return outputRmsLevel.load (std::memory_order_relaxed); }

    // Input-side loudness, measured on the same four views as the output so the two
    // meters can be read against each other.
    float getInputPeakDb() const noexcept { return inputPeakDb.load (std::memory_order_relaxed); }
    float getInputRmsDb() const noexcept { return inputRmsDb.load (std::memory_order_relaxed); }
    float getInputLufs() const noexcept { return inputLufs.load (std::memory_order_relaxed); }
    float getInputVuDb() const noexcept { return inputVuDb.load (std::memory_order_relaxed); }
    float getInputCombinedDb() const noexcept { return inputCombinedDb.load (std::memory_order_relaxed); }
    bool isInputClipping() const noexcept { return inputClipping.load (std::memory_order_relaxed); }

    //==============================================================================
    //  Four-way loudness metering.
    //
    //  The meters panel shows the same signal four different ways, because each one
    //  answers a different question and no single scale is right for all of them:
    //
    //    RMS   - the honest electrical average, the engineer's baseline
    //    LUFS  - K-weighted, so it reflects perceived loudness rather than volts
    //    VU    - the classic 300 ms ballistic average, deliberately slower and forgiving
    //    dB    - peak dBFS, the only one that tells you about clipping
    //
    //  The combined reading weights each contribution equally (25 % each), which makes
    //  it deliberately blind to the weaknesses of any one scale: peak alone would jump
    //  on transients, LUFS alone would ignore them, VU alone would smooth too much.
    //==============================================================================
    float getOutputPeakDb() const noexcept { return outputPeakDb.load (std::memory_order_relaxed); }
    float getOutputRmsDb() const noexcept { return outputRmsDb.load (std::memory_order_relaxed); }
    float getOutputLufs() const noexcept { return outputLufs.load (std::memory_order_relaxed); }
    float getOutputVuDb() const noexcept { return outputVuDb.load (std::memory_order_relaxed); }

    /** Equal-weighted (25 % each) blend of the four loudness views, in dB. */
    float getOutputCombinedDb() const noexcept { return outputCombinedDb.load (std::memory_order_relaxed); }

    /** True while the output is clipping, for the meter's peak lamp. */
    bool isOutputClipping() const noexcept { return outputClipping.load (std::memory_order_relaxed); }

    //==============================================================================
    //  Harmonic character telemetry.
    //
    //  These report what the tape shaper is measurably producing, as ratios against the
    //  fundamental. They are the honest answer to "is this adding the right kind of
    //  distortion": even harmonics are warmth and body, odd harmonics are edge and
    //  density, and looking like analogue tape means having both with even content
    //  present rather than pure odd-order harshness.
    //==============================================================================
    float getEvenHarmonicRatio() const noexcept { return evenHarmonicRatio.load (std::memory_order_relaxed); }
    float getOddHarmonicRatio() const noexcept { return oddHarmonicRatio.load (std::memory_order_relaxed); }

    /** Gain reduction of the input stage compressor in dB (always <= 0). */
    float getInputGainReductionDb() const noexcept { return inputGainReductionDb.load (std::memory_order_relaxed); }

    /** Gain reduction of the output stage compressor in dB (always <= 0). */
    float getOutputGainReductionDb() const noexcept { return outputGainReductionDb.load (std::memory_order_relaxed); }

    /** Detector activity of the input stage compressor, 0..1, for its own meter. */
    float getInputCompressorActivity() const noexcept { return inputCompressorActivity.load (std::memory_order_relaxed); }

    /** Detector activity of the output stage compressor, 0..1, for its own meter. */
    float getOutputCompressorActivity() const noexcept { return outputCompressorActivity.load (std::memory_order_relaxed); }

    /** Total gain reduction of both glue stages in dB (always <= 0). */
    float getGainReductionDb() const noexcept
    {
        return juce::jlimit (-24.0f, 0.0f,
                             inputGainReductionDb.load (std::memory_order_relaxed)
                             + outputGainReductionDb.load (std::memory_order_relaxed));
    }

    /** Envelope of the tape glue compressors as a 0..1 linear activity value. */
    float getCompressorActivity() const noexcept { return compressorActivity.load (std::memory_order_relaxed); }

    /** Instantaneous transport drift (wow/flutter), normalised to 0..1 around 0.5. */
    float getTransportDrift() const noexcept { return transportDrift.load (std::memory_order_relaxed); }

    /** Tone macro (tape/speed character crossfade), 0..1, for the editor. */
    float getToneMacro() const noexcept { return characterParam != nullptr ? characterParam->load() : 0.0f; }

    /** Harmonic weight of the last block, 0..1, used for UI colour animation. */
    float getHarmonicCharacter() const noexcept { return harmonicCharacter.load (std::memory_order_relaxed); }

    /** Current gain reduction (dB, <= 0) for modular COMP insert 1 or 2. */
    float getInsertCompGainReductionDb (int instance) const noexcept
    {
        return insertRackEngine.getCompGainReductionDb (instance);
    }

    /** Per-band gain (dB) for modular COMP insert 1 or 2 in Multiband / OTT modes. */
    std::array<float, j37dsp::MultibandDynamics::maxBands> getInsertCompBandGrDb (int instance) const noexcept
    {
        return insertRackEngine.getCompBandGrDb (instance);
    }

    /** Live 24-band resonance reduction curve (dB, <= 0) from Anti-Resonant module. */
    std::array<float, j37dsp::AntiResonantProcessor::numVisualBands> getAntiResReductionBandsDb() const noexcept
    {
        return antiResonantProcessor.getLiveReductionBandsDb();
    }

    /** Peak instantaneous resonance cut (dB, <= 0) from Anti-Resonant module. */
    float getAntiResPeakReductionDb() const noexcept
    {
        return antiResonantProcessor.getLivePeakReductionDb();
    }

    /** Live tracked mains hum fundamental frequency (Hz) from DE-HUM module. */
    float getDeHumTrackedHz() const noexcept
    {
        return dehumTrackedHzPublished.load (std::memory_order_relaxed);
    }

    /** True once DENOISE has captured an explicit noise profile via LEARN. */
    bool isDenoiseProfileLearned() const noexcept
    {
        return denoiseProfileLearnedPublished.load (std::memory_order_relaxed);
    }

    /** Live 8-band dynamic spectral cuts (dB, <= 0) from UNMASK module. */
    std::array<float, j37dsp::UnmaskProcessor::numBands> getUnmaskBandCutsDb() const noexcept
    {
        std::array<float, j37dsp::UnmaskProcessor::numBands> out {};
        for (std::size_t b = 0; b < out.size(); ++b)
            out[b] = unmaskBandCutsPublished[b].load (std::memory_order_relaxed);
        return out;
    }

    /** True when UNMASK has an active sidechain detector feed. */
    bool isUnmaskSidechainActive() const noexcept
    {
        return unmaskSidechainActivePublished.load (std::memory_order_relaxed);
    }

    /** Live 24-band spectral blur/freeze cloud energy (dB, [-90..0]) from SPECTRAL BLUR. */
    std::array<float, j37dsp::SpectralBlur::numVisualBands> getSpectralCloudBandsDb() const noexcept
    {
        std::array<float, j37dsp::SpectralBlur::numVisualBands> out {};
        for (std::size_t b = 0; b < out.size(); ++b)
            out[b] = spectralCloudBandsDb[b].load (std::memory_order_relaxed);
        return out;
    }

    /** Live wet-tail ducking gain (0..1) from VOCAL SPACE module. */
    float getReverbDuckGain() const noexcept
    {
        return reverbDuckGainPublished.load (std::memory_order_relaxed);
    }

    // ---- Master AutoEQ (Reference or 7 noise-color targets) ----------------
    bool loadAutoEqReferenceFile (const juce::File& file);
    bool loadAutoEqReferenceSamples (const float* left, const float* right,
                                     std::size_t count, double srcRate,
                                     const juce::String& displayName);
    void clearAutoEqReference();
    void attachAutoEqRefToTree (juce::ValueTree& state) const;
    void restoreAutoEqRefFromTree (const juce::ValueTree& tree);
    bool hasAutoEqReference() const noexcept { return masterAutoEqProcessor.hasCustomReference(); }
    juce::String getAutoEqReferenceName() const;
    j37dsp::MasterAutoEq::VisualSnapshot getAutoEqVisualSnapshot() const noexcept
    {
        return masterAutoEqProcessor.getVisualSnapshot();
    }

    // ---- Reference A/B (off-thread load, click-free RT monitoring) ---------
    bool loadReferenceFile (const juce::File& file);
    bool loadReferenceSamples (const float* left, const float* right, std::size_t count,
                               double srcRate, const juce::String& displayName = {});
    void clearReferenceTrack();
    void rewindReferenceTrack() noexcept { referenceAb.rewind(); }
    void setReferenceListen (bool on) noexcept { referenceListen.store (on, std::memory_order_release); }
    bool isReferenceListen() const noexcept { return referenceListen.load (std::memory_order_acquire); }
    void setReferenceLoudnessMatch (bool on) noexcept { referenceLoudnessMatch.store (on, std::memory_order_release); }
    bool isReferenceLoudnessMatch() const noexcept { return referenceLoudnessMatch.load (std::memory_order_acquire); }
    bool hasReferenceTrack() const noexcept { return referenceAb.hasTrack(); }
    float getReferenceTrackLufs() const noexcept { return referenceAb.getTrackLufs(); }
    juce::String getReferenceFileName() const;

    // ---- DSP Assistant (strictly off-thread analysis, apply, 1-step undo) --
    void setAssistantCapturing (bool on) noexcept;
    bool isAssistantCapturing() const noexcept { return assistantCapturing.load (std::memory_order_acquire); }
    void resetAssistantCapture() noexcept;
    float getAssistantCapturedSeconds() const noexcept;
    mibox::AssistantSuggestion analyzeCapturedAudio (mibox::AssistantProfile profile);
    mibox::AssistantSuggestion analyzeBufferForAssistant (const float* left, const float* right,
                                                          int numSamples, double sr,
                                                          mibox::AssistantProfile profile);
    bool applyAssistantSuggestion (const mibox::AssistantSuggestion& suggestion);
    bool undoAssistantSuggestion();
    bool canUndoAssistant() const noexcept { return assistantHasUndo; }

    std::array<float, mibox::maxEqBands> getInsertEqLiveDynGainDb (int instance) const noexcept
    {
        return insertRackEngine.getInsertEqLiveDynGainDb (instance);
    }

    /** True when the last processed block was fully bypassed. */
    bool isBypassed() const noexcept { return bypassActive.load (std::memory_order_relaxed); }

    //==============================================================================
    //  Subharmonic tracking telemetry.
    //
    //  Reports what the undertone cascade is actually doing, which is the one
    //  thing about the stage a user cannot see from the panel: a depth knob at
    //  60 % tells you nothing if the detector has not locked onto a note, and
    //  until now there was no way to tell those two states apart.
    //==============================================================================

    /** The fundamental the cascade is locked to, in Hz. Zero when unlocked. */
    float getSubfundTrackedHz() const noexcept { return subfundTrackedHz.load (std::memory_order_relaxed); }

    /** The tempo the deck is running at, for the panel's BPM readout. The audio
        thread publishes both values atomically for message-thread readers. */
    double getDeckTempoBpm() const noexcept { return hostTempoBpm.load (std::memory_order_relaxed); }
    bool   getDeckTempoValid() const noexcept { return hostTempoValid.load (std::memory_order_relaxed); }
    int    getRequestedLatencySamples() const noexcept { return requestedLatencySamples.load (std::memory_order_acquire); }

    /** How solidly the detector is tracking, 0..1. Zero means nothing is being generated. */
    float getSubfundConfidence() const noexcept { return subfundConfidence.load (std::memory_order_relaxed); }

    //==============================================================================
    //  Transport control, from the editor.
    //
    //  The editor owns the momentary SPINDOWN button and must be able to drive the
    //  three-state transport without re-implementing the state machine. These are
    //  the two entry points it uses, and both are realtime-safe.
    //==============================================================================

    /** Sets the transport state. `state` is the transport AudioParameterChoice
        index (0 = Stop, 1 = Play, 2 = Start). Start is transient: it is armed
        here and the engine advances it to Play when the capstan arrives. */
    void setTransportState (int state);

    /** Flushes an engine-originated transport transition on a non-audio thread. */
    void flushPendingTransportHostSync();

    /** The momentary SPINDOWN hold. While held the machine runs down like a
        turntable whose power has been cut; on release it spins back up and the
        transport settles into Play. Both calls are safe to make from the message
        thread and are messages to the audio thread, never a lock on it. */
    void setSpindownHeld (bool shouldHold);

    /** True while spindown is held. For the panel's button lamp. */
    bool isSpindownHeld() const noexcept { return spindownHeld.load (std::memory_order_relaxed); }

    /** The platter speed the engine is actually running at, 0..1, as the product
        of the transport ramp and the spindown ramp. Published so the editor can
        spin its reels at the real speed rather than at a guess. */
    float getTransportRamp() const noexcept { return transportRampPublished.load (std::memory_order_relaxed); }

    /** True while the START key is armed against the host: it was pressed on a DAW
        whose transport was not rolling, so the machine is at rest WAITING for it
        rather than spinning up. The parameter still reads START while this is
        true, which is what makes the flag necessary - without it the panel could
        not tell a waiting key from a machine that is simply stopped. */
    bool isTransportArmedForHost() const noexcept
    {
        return transportArmedPublished.load (std::memory_order_relaxed);
    }

    /** The spindown run-down alone, 0..1, 1 = at speed. Lets the panel show the
        pitch falling away during a hold even while the transport itself is Play. */
    float getSpindownRamp() const noexcept { return spindownRampPublished.load (std::memory_order_relaxed); }

    /** The AUTO GAIN compensator's current correction, in dB of
        compensationGain (autoGainCompensator.getGain(), published once per
        block by the audio thread). Lets the panel say WHY the output is
        quieter or louder than the input when AUTO GAIN is restoring level:
        a positive number means the compensator is boosting, a negative one
        means it is cutting. */
    float getAutoGainDb() const noexcept
    {
        return autoGainDbPublished.load (std::memory_order_relaxed);
    }

    float getRiderMeasuredDb() const noexcept
    {
        return riderMeasuredDbPublished.load (std::memory_order_relaxed);
    }

    float getRiderGainDb() const noexcept
    {
        return riderGainDbPublished.load (std::memory_order_relaxed);
    }

    float getLimiterGrDb() const noexcept
    {
        return limiterModuleGrDbPublished.load (std::memory_order_relaxed);
    }

    float getLimiterOutDb() const noexcept
    {
        return limiterModuleOutDbPublished.load (std::memory_order_relaxed);
    }

    float getClipperClipDb() const noexcept
    {
        return clipperModuleClipDbPublished.load (std::memory_order_relaxed);
    }

    float getClipperInDb() const noexcept
    {
        return clipperModuleInDbPublished.load (std::memory_order_relaxed);
    }

    float getGateGrDb() const noexcept
    {
        return gateModuleGrDbPublished.load (std::memory_order_relaxed);
    }

    float getGateInputDb() const noexcept
    {
        return gateModuleInDbPublished.load (std::memory_order_relaxed);
    }

    int getGateOpenState() const noexcept
    {
        return gateModuleStatePublished.load (std::memory_order_relaxed);
    }

    float getStereoControlCorrelation() const noexcept
    {
        return stereoCtrlCorrelationPublished.load (std::memory_order_relaxed);
    }

    /** Drains the off-thread ITU-R BS.1770 / EBU R128 SPSC ring (never call on audio thread). */
    void drainMasteringMeter() noexcept
    {
        masteringMeter.drainAndCompute();
    }

    j37dsp::MasteringMeter::Snapshot getMasteringMeterSnapshot() const noexcept
    {
        return masteringMeter.getSnapshot();
    }

    /** The output safety limiter's current gain, 0..1 (1 = not limiting).
        Published once per block by the audio thread beside the gain it
        applied. Lets the panel say why the output is quieter: anything
        below 1.0 is the limiter catching a peak. Item 12. */
    float getLimiterGain() const noexcept
    {
        return limiterGainPublished.load (std::memory_order_relaxed);
    }

    /** Which reason the header status line should name: why the output is
        quieter than expected, or why nothing is happening. Priority order
        mirrors what a user reaching for this text is actually asking:
        bypassed, then START armed against a stopped host, then the machine
        at rest, then the limiter catching, then AUTO GAIN restoring.
        Empty when the chain is simply running.
        The return value is a KEY, not a sentence: the editor maps each key
        to its xlat() words (EditorTimer.cpp), the same split the neural and
        IR readouts use for their state words. Returning display text from
        here would put untranslatable strings behind a dynamic lookup no
        checker can see. Item 12. */
    const char* quietOrIdleReason() const noexcept
    {
        if (isBypassed())
            return "bypassed";
        if (isTransportArmedForHost())
            return "waiting for host";
        if (getTransportRamp() < 0.99f || getSpindownRamp() < 0.99f)
            return "machine stopped";
        if (getLimiterGain() < 0.999f)
            return "limiter working";
        if (std::abs (getAutoGainDb()) >= 0.1f)
            return "auto gain restoring";
        return "";
    }

    /** How hard the output anti-phase guard is currently working, 0..1. Zero means
        the stereo pair is healthy; a rising value means the two sides were found
        to be in opposition and are being pulled back into agreement, which is the
        one fault that would otherwise be inaudible in stereo and then cancel in
        mono. Published so the panel can show the guard acting. */
    float getAntiPhaseAmount() const noexcept { return antiPhaseAmount.load (std::memory_order_relaxed); }

    /** True when the panel's interface clicks are switched on. The editor reads
        this every frame and enables its own sound engine from it, so the switch
        on the SETTINGS tab, a preset and an automation lane all reach the sounds
        by the one route. */
    bool getUiSoundsEnabled() const noexcept
    {
        return uiSoundsParam != nullptr && uiSoundsParam->load() >= 0.5f;
    }

    //==============================================================================
    //  OSC, from the editor.
    //
    //  The deck's ring picks a note by where its ball lands. These are the two
    //  entry points that hit uses, and both run on the MESSAGE thread: one
    //  hands the note to the audio thread, the other puts it on the wire.
    //==============================================================================

    /** Publishes a new note for the oscillator: `midiNote` is an absolute MIDI
        note number, 0..127 (60 is C4). The ring no longer counts semitones inside
        one octave - it lays out the degrees of the selected TONIC and MODE across
        three octaves (see Source/GUI/OscRing.h), so the note it hands over is the
        note itself rather than a position in a twelve-slot wheel that would stop
        meaning anything above the first octave.

        The audio thread reads it as an atomic; `retrigger` is true when the ball
        has just HIT the wall, which starts a new modal strike so each impact is
        heard as its own note rather than as a pitch bend on the previous one.
        `impactGain` is the impact speed mapped to a level multiplier by the same
        header that ran the physics, so a hard wall hit is louder than a grazing
        one and the editor does not have to agree with the engine about a curve.

        Realtime-safe: four relaxed stores, no lock and no allocation. It is
        called from the ring's callback, which runs on the message thread, and
        never from the audio thread. */
    void setOscNote (int midiNote, bool retrigger, float impactGain) noexcept;

    /** Tells the module whether an editor is on screen and, with it, WHICH clock
        is stepping the ball.

        While the panel is open its timer is the clock: the ring steps the physics,
        picks the sector at each contact and calls setOscNote(), and the engine only
        renders the note it is handed. The window closing takes that clock away,
        but it must not take the module with it - the generator is part of the
        machine, not part of its window. So the engine takes over: it loads the
        ball state the editor handed over (setOscBallState) and advanceOscBall()
        keeps bouncing it, retuning from TONIC and MODE. Opening a window again
        stops the engine's clock and hands both the ball state and the sector to
        the new ring, so the panel shows what is actually sounding.

        Message thread only: the editor's constructor and destructor are the two
        callers. The flag is atomic because the audio thread reads it once per
        block, not because it is shared state. */
    void setOscPanelOpen (bool isOpen) noexcept
    {
        oscPanelOpen.store (isOpen, std::memory_order_relaxed);
    }

    /** The sector the ball last hit, 0..noteCount()-1. The editor seeds its live
        dot from this when it is built, so a window opened after a spell with no
        panel shows the note the engine has been playing. */
    int getOscSector() const noexcept
    {
        return oscSector.load (std::memory_order_relaxed);
    }

    /** The ball the engine is left with. The editor takes this when it opens and
        writes it back with setOscBallState() when it closes, so the two clocks
        continue one trajectory rather than each starting from its own idea of
        where the ball was. */
    j37::oscball::State getOscBallState() const noexcept
    {
        j37::oscball::State state;
        state.x = oscBallX.load (std::memory_order_relaxed);
        state.y = oscBallY.load (std::memory_order_relaxed);
        state.vx = oscBallVX.load (std::memory_order_relaxed);
        state.vy = oscBallVY.load (std::memory_order_relaxed);
        state.angle = oscBallAngle.load (std::memory_order_relaxed);
        state.angularVelocity = oscBallSpin.load (std::memory_order_relaxed);
        state.accumulator = oscBallAccumulator.load (std::memory_order_relaxed);
        state.randomState = oscBallRandom.load (std::memory_order_relaxed);
        return state;
    }

    /** Hands the editor's ball back to the engine. The pending flag is the release
        that tells the audio thread the eight relaxed values above it are complete;
        it is consumed once, on the first block after the window closes. */
    void setOscBallState (const j37::oscball::State& state) noexcept
    {
        oscBallX.store (state.x, std::memory_order_relaxed);
        oscBallY.store (state.y, std::memory_order_relaxed);
        oscBallVX.store (state.vx, std::memory_order_relaxed);
        oscBallVY.store (state.vy, std::memory_order_relaxed);
        oscBallAngle.store (state.angle, std::memory_order_relaxed);
        oscBallSpin.store (state.angularVelocity, std::memory_order_relaxed);
        oscBallAccumulator.store (state.accumulator, std::memory_order_relaxed);
        oscBallRandom.store (state.randomState, std::memory_order_relaxed);
        oscBallPending.store (true, std::memory_order_release);
    }

    /** True while the OSC module is switched on. The panel reads this every frame
        to decide whether the ring is bouncing, and the engine reads the parameter
        itself - this is the panel's view, not the machine's. */
    bool getOscEnabled() const noexcept
    {
        return oscOnParam != nullptr && oscOnParam->load() >= 0.5f;
    }

    /** The key the OSC ring lays its notes out in, 0..11 (C..B). The panel reads
        both this and the mode every frame so the ring follows the deck's
        TONIC and MODE selectors without a listener of its own. */
    int getTuningTonic() const noexcept
    {
        return tuningTonicParam != nullptr ? static_cast<int> (tuningTonicParam->load()) : 0;
    }

    /** The scale the OSC ring and the corrector share, 0..5: chromatic, major,
        minor, dorian, pentatonic major, pentatonic minor. */
    int getTuningMode() const noexcept
    {
        return tuningModeParam != nullptr ? static_cast<int> (tuningModeParam->load()) : 0;
    }

    /** Sends the current OSC module state as one OSC 1.0 packet - `/mibox/osc/on`
        or `/mibox/osc/note`, whichever changed - through the codec in Source/Net
        and out over UDP to the loopback address the processor names beside the
        socket. Fire-and-forget: nothing is
        listening here, no socket is ever bound, and a machine with no receiver
        sees no difference. Message thread only, like every other non-realtime
        entry point on this class. */
    void publishOscState (bool noteChanged);

    //==============================================================================
    //  Neural stage, from the editor.
    //
    //  A model is DATA, not a parameter: it is a file the user picks, and the
    //  engine has no business knowing where it came from. These are the two
    //  entry points the editor uses - install a model from its JSON text, and ask
    //  whether one is currently loaded - and both are safe to call from the
    //  message thread. The audio thread only ever reads the resulting model, so
    //  a load is a pointer swap behind the stage's own guard rather than a lock
    //  on the audio thread.
    //==============================================================================

    /** Installs a model from RTNeural's JSON text into both channels. Returns
        false and changes nothing when the text is empty, malformed, or the
        library is not in the build. */
    bool loadNeuralModel (const juce::String& modelJson);

    /** Loads a NeuralAmpModeler (.nam) model from its raw JSON text. NAM Core
        builds every architecture in that format - LSTM included - so this is
        the .nam loader; RTNeural loads only its own JSON format, through the
        entry point above. Returns false - leaving any previously loaded
        model untouched - when the text does not parse as a .nam file this
        build can play. */
    bool loadNamModel (const juce::String& namJson);

    /** Installs the impulse response `file` into the IR cabinet stage.
        Returns false when the file is not audio JUCE can decode. */
    bool loadIrFile (const juce::File& irFile);

    /** Releases the loaded impulse response. */
    void clearIr();

    /** Loads a WAV file as the VINYL stage's surface noise - a noise print, in
        the sense a record collector means it: the sound of a real surface,
        replacing the one the stage synthesises. Returns immediately and decodes
        on a background thread; ask isNoiseLoading() for progress and
        getNoiseError() for why a file produced nothing. Returns false only when
        the file does not exist, which is the one failure that is known
        synchronously. */
    bool loadNoiseFile (const juce::File& noiseFile);

    /** Goes back to the synthesised surface. */
    void clearNoiseFile();

    /** True while a print is being decoded. */
    bool isNoiseLoading() const noexcept { return noiseLoader.isLoading(); }

    /** True while a decoded print is playing. */
    bool hasNoisePrint() const noexcept { return noiseLoader.active() != nullptr; }

    /** The loaded file's name, or an empty string. */
    juce::String getNoiseFileName() const { return noiseLoader.loadedFileName(); }

    /** Why the last noise load produced no print, or an empty string. */
    juce::String getNoiseError() const { return noiseLoader.lastError(); }

    /** Frames in the loaded print, and the rate of the file it came from - both
        zero when nothing is loaded. The panel's readout of what is playing. */
    std::size_t getNoisePrintFrames() const noexcept { return noiseLoader.loadedFrames(); }
    double getNoisePrintSourceRate() const noexcept { return noiseLoader.loadedSourceRate(); }

    /** True while an impulse response is loaded. */
    bool hasIr() const noexcept { return irStages.front().hasIr; }

    /** Releases any installed model, returning the stage to the pass-through. */
    void clearNeuralModel();

    /** The rate the loaded model was trained at, in Hz - 0 when that is unknown,
        which is the case for every RTNeural JSON model (the format carries no
        rate) and for no model at all. A .nam file carries it, and the stage runs
        such a model at THIS rate whatever the engine is doing; see RateBridge. */
    double getNeuralModelRate() const noexcept
    {
        return neuralModelRate.load (std::memory_order_relaxed);
    }

    /** The rate the ENGINE is running at: the session's rate times the
        oversampling factor. Published because it is the rate a model would be run
        at if it were not being converted to its own, which is the comparison the
        panel makes when it says which rate a model is playing at. */
    double getEngineSampleRate() const noexcept
    {
        return neuralEngineRate.load (std::memory_order_relaxed);
    }

    /** The name of the model the NEURAL stage holds, for the panel's readout.

        Stored on the PROCESSOR rather than in the editor because it describes the
        stage, not the window: a second editor on the same instance, or a window
        closed and reopened, must read the same answer. It lives and dies with the
        load - clearNeuralModel() empties it - so it can never name a model the
        stage does not hold. Message thread only, like the loaders. */
    void setLoadedNeuralName (const juce::String& name) { loadedNeuralName = name; }
    const juce::String& getLoadedNeuralName() const noexcept { return loadedNeuralName; }

    /** The same for the IR stage. */
    void setLoadedIrName (const juce::String& name) { loadedIrName = name; }
    const juce::String& getLoadedIrName() const noexcept { return loadedIrName; }

    /** True when a model is INSTALLED and the stage can run it.

        Deliberately not isActive(): a host with the transport stopped may not run
        a block for a while, and the model a picker has just built is in the
        stage's pending slot until the next block adopts it. Reporting the audio
        thread's own answer here made a successful .nam load look like a refusal
        on the panel - "NO MODEL" while the model was already in hand. */
    bool hasNeuralModel() const noexcept { return neuralL.hasModel(); }

    /** Why the last load FAILED, in the few words the panel's readout can put
        after "INVALID". Empty after a successful load and before the first
        attempt. Written and read on the MESSAGE thread - the picker's callback
        is the only caller of the three loaders - so a plain String is enough
        and nothing here is visible to the audio thread. */
    const juce::String& lastLoadError() const noexcept { return lastLoadErrorMessage; }

    /** The full sentence behind lastLoadError(): what the engine itself said was
        wrong with the file. Shown as the readout's tooltip rather than in the
        label, because it is a sentence - "Model config is an unsupported version
        0.4.0." - and the band above the buttons is 17 px tall. Empty when there
        is nothing more to say than the short reason. */
    const juce::String& lastLoadDetail() const noexcept { return lastLoadDetailMessage; }

    //==============================================================================
    //  Audio -> UI telemetry.
    //
    //  One complete frame of metering, filled by the audio thread once per block
    //  and read by the editor on its timer. With the readerwriterqueue library on
    //  the include path the frame travels through a lock-free SPSC queue, so every
    //  field the editor sees belongs to the SAME block of audio; without it the
    //  frame is assembled from the individual atomics, which is what earlier builds
    //  did. Either way the editor has exactly one call to make.
    //
    //  The struct is public because the accessor returns it and the editor has to
    //  name the type; the queue and the mirror atomics are private, below.
    //==============================================================================
    struct TelemetryFrame
    {
        float inputPeakDb = -70.0f;
        float inputRmsDb = -70.0f;
        float inputLufs = -70.0f;
        float inputVuDb = -70.0f;
        float inputCombinedDb = -70.0f;
        bool  inputClipping = false;

        float outputPeakDb = -70.0f;
        float outputRmsDb = -70.0f;
        float outputLufs = -70.0f;
        float outputVuDb = -70.0f;
        float outputCombinedDb = -70.0f;
        bool  outputClipping = false;

        float inputGainReductionDb = 0.0f;
        float outputGainReductionDb = 0.0f;
        float inputCompressorActivity = 0.0f;
        float outputCompressorActivity = 0.0f;
        float compressorActivity = 0.0f;

        float transportDrift = 0.5f;
        float harmonicCharacter = 0.0f;
        float evenHarmonicRatio = 0.0f;
        float oddHarmonicRatio = 0.0f;

        /** The shaper's own output as a CURVE rather than a ratio: one entry per
            band, in dBFS, over the ladder SpectrumAnalyser::edgesHz describes.

            It is an array in the frame rather than one field per band for the
            reason the frame exists at all: the twenty-four readings belong to the
            same block of audio, and twenty-four separate atomics would be
            twenty-four chances to read the curve half updated. The floor value
            means "nothing there", so a build that carries no frames (no
            readerwriterqueue) shows a flat curve rather than no curve. */
        std::array<float, SpectrumAnalyser::bandCount> spectrumBandsDb {};
        float subfundTrackedHz = 0.0f;
        float subfundConfidence = 0.0f;
        float antiPhaseAmount = 0.0f;
        float transportRamp = 1.0f;
        float spindownRamp = 1.0f;
        float autoTuneDetectedHz = 0.0f;
        float autoTuneCentsOffset = 0.0f;
        bool  bypassActive = false;
    };

    /** The newest telemetry frame. Realtime-safe to call from the message thread:
        it drains the queue when the library is present and never blocks. */
    TelemetryFrame getTelemetry() const;

    /** True when the telemetry is carried by the lock-free queue rather than by
        the plain atomics - so the editor can say which path it is reading. */
    static constexpr bool hasLockFreeTelemetry() noexcept
    {
#if J37_HAS_RWQ
        return true;
#else
        return false;
#endif
    }

private:
#if DEBUG
    void auditFactoryPresets();
#endif
    /** Fills every cached raw-parameter pointer from one static id-to-member
        table; see the definition in PluginProcessor.cpp. */
    void cacheRawParameterPointers();
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    /** Rebuilds every time-domain constant from the current sample rate. */
    void resetSampleRateDependentState();

    /** Re-times every per-sample parameter smoother for the active engine rate. */
    void resetControlSmoothers (double engineRate, bool preserveCurrentValues);

    /** Seeds restored parameter-backed smoothers after a rate reset. */
    void seedControlSmoothers();

    /** Initializes the OSC voice and selects the prepared oversampling engine. */
    void prepareOscillatorAndOversampling (double sampleRateToUse, int samplesPerBlock);

    /** Resets block telemetry before a new stream starts. */
    void resetPreparedMachineState();

    /** Resets tape history and autotune state before the rate-dependent setup. */
    void resetPreparedTapeState();

    /** Resets convolution tails, rate-dependent buffers, and transport timing. */
    void prepareRateDependentPlaybackState (double sampleRateToUse, int samplesPerBlock);

    /** Resets the remaining per-rate DSP stages and parameter-backed smoothers. */
    void resetPreparedSignalStages (double sampleRateToUse);

    /** Prepares every engine-rate stage for each supported oversampling slot. */
    void prepareOversamplingStages (double sampleRateToUse, int preparedBlockSize);

    /** Prepares rate-dependent buffers and clears their per-session state. */
    void prepareRateDependentBuffers (double sampleRateToUse, int samplesPerBlock);

    /** Recomputes the cached tone filter coefficients for the current rate. */
    void updateToneCoefficients (float toneValue, float engineSampleRate);

    /** Rebuilds rate-dependent block coefficients from the current engine rate. */
    void configureBlockRateCoefficients (float engineSampleRate, float cabinetAmount);
    void publishTelemetryFrame (float inputPeakReductionDb, float peakReductionDb,
                                float inputEnvelopeActivity, float driveInto);

    /** Selects the prepared oversampling slot for the requested factor and reports
        latency. Allocation-free: all slots were prepared in prepareToPlay, so this
        is safe from processBlock. */
    void setOversamplingFactor (OversamplingFactor factor, int samplesPerBlock);

    /** Message-thread timer applies latency changes and polls the preset dirty badge. */
    void timerCallback() override;
    void updatePresetDirty() noexcept;

    /** Pure function of the parameter snapshot - the factory preset table. */
    static std::map<juce::String, float> factoryPresetValues (int index);

    /** Applies a raw value map through the APVTS, wrapped in one undo transaction. */
    void applyParameterValues (const std::map<juce::String, float>& values,
                               const juce::String& undoTransactionName);

    /** The directory user presets are read from and written to (created on demand). */
    static juce::File getUserPresetDirectory();

    /** Restores the badge to a clean, named preset state and snapshots parameters and chain. */
    void markPresetClean (const juce::String& name)
    {
        currentPresetName = name;
        for (std::size_t i = 0; i < dirtyBadgeParameters.size(); ++i)
            presetParameterSnapshot[i] = dirtyBadgeParameters[i]->load (std::memory_order_relaxed);
        cleanChainSignature = mibox::chainStateToTree (getChainState()).toXmlString();
        presetDirty.store (false, std::memory_order_relaxed);
    }

    // Cached parameter pointers: avoids repeated string lookups on the audio thread.
    std::atomic<float>* inputDbParam = nullptr;
    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* biasParam = nullptr;
    std::atomic<float>* toneParam = nullptr;
    std::atomic<float>* characterParam = nullptr;
    std::atomic<float>* wowParam = nullptr;
    std::atomic<float>* flutterParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    // The machine's track layout: 2 / 2+3 / 3. Read once per block like every
    // other choice, so the per-sample crosstalk branch is on a plain int.
    std::atomic<float>* tracksParam = nullptr;
    std::atomic<float>* outputDbParam = nullptr;
    std::atomic<float>* widthParam = nullptr;
    // The anti-phase guard's switch. Read once per block beside the width it
    // protects, never per sample: the guard's own pole is what makes it slow, so
    // the switch has no need to be instantaneous.
    std::atomic<float>* antiPhaseGuardParam = nullptr;
    std::atomic<float>* safetyGuardParam = nullptr;
    std::atomic<float>* bypassParam = nullptr;
    std::atomic<float>* deltaParam = nullptr;
    std::atomic<float>* oversamplingParam = nullptr;
    std::atomic<float>* tapeTypeParam = nullptr;
    std::atomic<float>* speedParam = nullptr;
    std::atomic<float>* polarityParam = nullptr;
    std::atomic<float>* autoGainParam = nullptr;

    // -----------------------------------------------------------------------
    //  OSC, the note generator on the deck.
    //
    //  The atomics below are the module's message-to-audio surface: the editor's
    //  timer writes them (the message thread) and the audio thread reads them once
    //  per block or once per hit. The voice and gate fields further down are owned
    //  by the audio thread alone and are never touched from outside it. `oscPulse`
    //  is a COUNTER rather than a bool on purpose - a bool can be missed if a hit
    //  arrives while the last one is still being read, and a counter only has to be
    //  compared with what was seen before.
    // -----------------------------------------------------------------------
    std::atomic<float>* oscOnParam = nullptr;
    std::atomic<int> oscNoteMidi { 60 };   // absolute MIDI note, 60 = C4
    std::atomic<int> oscPulse { 0 };       // bumped on every wall hit
    std::atomic<float> oscImpactGain { 0.80f };   // wall speed mapped to a level
    // True while an editor is on screen, i.e. while ITS timer is stepping the
    // ball. With no editor the engine's own clock runs the physics instead (see
    // advanceOscBall), so this chooses the clock - it is never a mute.
    std::atomic<bool> oscPanelOpen { false };

    // The sector the ball last hit. Written from both sides of the handoff:
    // setOscNote() stores it as the editor's ball hits, the engine stores it as
    // its own clock hits, and a new editor reads it for its live dot.
    std::atomic<int> oscSector { 0 };

    // The ball handoff. The editor writes all eight and then raises the pending
    // flag; the audio thread copies them into its own state once, so it never
    // reads a half-written trajectory. While the engine is bouncing it writes
    // the same eight back, which is what a new editor opens with.
    std::atomic<float> oscBallX { 0.0f };
    std::atomic<float> oscBallY { -0.62f };
    std::atomic<float> oscBallVX { 0.85f };
    std::atomic<float> oscBallVY { 0.0f };
    std::atomic<float> oscBallAngle { 0.35f };
    std::atomic<float> oscBallSpin { 2.20f };
    std::atomic<float> oscBallAccumulator { 0.0f };
    std::atomic<std::uint32_t> oscBallRandom { 0x9e3779b9u };
    std::atomic<bool> oscBallPending { false };

    // The engine's own ball, audio thread only. It runs only while no editor
    // exists; while one does, the state sits at whatever the editor last handed
    // over, so the take-over continues the same bounce rather than starting a new
    // one.
    j37::oscball::State oscBall;
    int oscSequencerTonic = -1;
    int oscSequencerMode = -1;
    j37dsp::ModalVoice oscVoice;            // the struck voice, audio thread only
    float oscGate = 0.0f;                  // click-free fade to the switch's state
    int oscSeenPulse = 0;                  // the last wall hit this block acted on

    // The module's own wire: a datagram socket that is never bound (so it can never
    // be a listener and never takes a port from anyone) and is written to only from
    // the message thread, plus the address map those writes are built from. See
    // Source/Net/OscSurface.h for what the map is for and why it is float-only.
    juce::DatagramSocket oscSocket { false };
    std::unique_ptr<j37::osc::Surface> oscSurface;
    std::atomic<float>* subFundamentalParam = nullptr;
    std::atomic<float>* delayTimeParam = nullptr;
    // The delay's LEVEL and its feedback are the same parameter by design, so
    // there is one member for both - see the read in processBlock.
    std::atomic<float>* delayFeedbackParam = nullptr;
    // PING-PONG's own control, read once per block like the rest of the delay.
    std::atomic<float>* delayPingPongParam = nullptr;
    // The repeat's tone and the low cut in its feedback path. Both are new
    // controls on the DELAY page; TONE at 50 percent is neutral and LOW CUT at
    // 80 Hz only removes sub-bass the old repeat path would have kept.
    std::atomic<float>* delayToneParam = nullptr;
    std::atomic<float>* delayLowCutParam = nullptr;
    // The feedback damper: a low-pass inside the repeat loop, separate from the
    // output-only DLY TONE, so a long delay can decay without turning metallic.
    std::atomic<float>* delayDampParam = nullptr;
    std::atomic<float>* stOffsetParam = nullptr;
    std::atomic<float>* noiseParam = nullptr;
    std::atomic<float>* transportParam = nullptr;
    std::atomic<float>* spindownParam = nullptr;
    // The panel's interface-sound switch. Read on the message thread by the
    // editor, but a parameter like every other setting so it survives in a
    // session and can be automated.
    std::atomic<float>* uiSoundsParam = nullptr;
    // The interface-language choice. No engine stage reads it (the editor reads
    // the parameter object itself), but the dirty-badge list tracks it, so it
    // is cached here like every other parameter rather than left null.
    std::atomic<float>* languageParam = nullptr;
    std::atomic<float>* tuningTonicParam = nullptr;
    std::atomic<float>* tuningModeParam = nullptr;
    // The corrector has no on/off parameter: TUNE AMOUNT is the switch, and zero
    // is off. The rest separate its depth from its reach and its feel: how fast
    // it travels, how far it may pull, where the target sits in octaves, how far
    // off a note may be before it is touched, and how confident the detector has
    // to be.
    std::atomic<float>* autoTuneAmountParam = nullptr;
    std::atomic<float>* autoTuneSpeedParam = nullptr;
    std::atomic<float>* autoTuneRangeParam = nullptr;
    std::atomic<float>* autoTuneOctaveParam = nullptr;
    std::atomic<float>* autoTuneToleranceParam = nullptr;
    std::atomic<float>* autoTuneGateParam = nullptr;
    // Dedicated modular saturation parameters (8 flavors: DRIVE, BIAS, TONE).
    std::array<std::atomic<float>*, mibox::saturationFlavorCount> satDriveParams {};
    std::array<std::atomic<float>*, mibox::saturationFlavorCount> satBiasParams {};
    std::array<std::atomic<float>*, mibox::saturationFlavorCount> satToneParams {};
    std::atomic<float>* sagParam = nullptr;
    std::atomic<float>* presenceParam = nullptr;
    std::atomic<float>* cabinetParam = nullptr;
    std::atomic<float>* ampBiasParam = nullptr;
    std::atomic<float>* preampParam = nullptr;

    // The DI box: engagement, input load, transformer colour and the pad choice.
    std::atomic<float>* diParam = nullptr;
    std::atomic<float>* diLoadParam = nullptr;
    std::atomic<float>* diTransformerParam = nullptr;
    std::atomic<float>* diPadParam = nullptr;
    std::atomic<float>* fluxParam = nullptr;
    std::atomic<float>* wearParam = nullptr;
    std::atomic<float>* mechanicsParam = nullptr;
    std::atomic<float>* reverbParam = nullptr;
    std::atomic<float>* reverbSizeParam = nullptr;
    std::atomic<float>* reverbPreDelayParam = nullptr;
    std::atomic<float>* reverbDampParam = nullptr;
    std::atomic<float>* reverbWidthParam = nullptr;
    std::atomic<float>* reverbLowCutParam = nullptr;
    std::atomic<float>* reverbDuckParam = nullptr;
    std::atomic<float>* reverbDuckThreshParam = nullptr;
    std::atomic<float>* delayTypeParam = nullptr;
    std::atomic<float>* distortionParam = nullptr;
    // These are the RAW parameter values, which JUCE stores as floats for every
    // parameter kind - including AudioParameterBool. So the type is
    // atomic<float> and the value is read as `>= 0.5f`, exactly like the bypass
    // and polarity switches above. Declaring them as atomic<bool> was a
    // reasonable guess that does not match the API.
    std::atomic<float>* modernModeParam = nullptr;
    std::atomic<float>* lofiModeParam = nullptr;
    std::atomic<float>* noiseLvlParam = nullptr;
    std::atomic<float>* vinylParam = nullptr;
    std::atomic<float>* vinylCrackleParam = nullptr;
    std::atomic<float>* vinylRumbleParam = nullptr;
    std::atomic<float>* vinylSpeedParam = nullptr;

    // The four physical faults of a record and a turntable. Read once per block
    // like every other control, so the per-sample vinyl loop branches on plain
    // floats rather than on atomics.
    std::atomic<float>* vinylDustParam = nullptr;
    std::atomic<float>* vinylScratchParam = nullptr;
    std::atomic<float>* vinylWarpParam = nullptr;
    std::atomic<float>* vinylElectricalParam = nullptr;

    // CLICKS, and the three selectors that describe how the record was made
    // (GENERATION), what plays it (TURNTABLE) and what reads it (CARTRIDGE).
    std::atomic<float>* vinylClicksParam = nullptr;
    std::atomic<float>* vinylGenerationParam = nullptr;
    std::atomic<float>* vinylTurntableParam = nullptr;
    std::atomic<float>* vinylCartridgeParam = nullptr;

    // The five type switches. Read once per block like every other choice, so the
    // per-sample loops branch on plain ints rather than on atomics.
    std::atomic<float>* valveTypeParam = nullptr;
    std::atomic<float>* pentodeTypeParam = nullptr;
    std::atomic<float>* triodeTypeParam = nullptr;
    std::atomic<float>* transistorTypeParam = nullptr;
    std::atomic<float>* transformerTypeParam = nullptr;
    std::atomic<float>* digitalTypeParam = nullptr;
    std::atomic<float>* vinylTypeParam = nullptr;
    std::atomic<float>* stLinkParam = nullptr;
    std::atomic<float>* delaySyncParam = nullptr;

    // The transient shaper's five controls and the neural stage's wet/dry. Read
    // once per block like every other control so the per-sample loop branches on
    // plain floats rather than on atomics.
    std::atomic<float>* transientAttackParam = nullptr;
    std::atomic<float>* transientSustainParam = nullptr;
    std::atomic<float>* transientMixParam = nullptr;
    std::atomic<float>* transientAttackTimeParam = nullptr;
    std::atomic<float>* transientReleaseTimeParam = nullptr;
    std::atomic<float>* neuralMixParam = nullptr;
    // The IR stage's wet/dry. Read once per block like every other control.
    std::atomic<float>* irMixParam = nullptr;

    // RIDER: manual volume fader + Wavebalance-style auto-loudness leveller.
    std::atomic<float>* riderGainParam = nullptr;
    std::atomic<float>* riderTargetParam = nullptr;
    std::atomic<float>* riderSpeedParam = nullptr;
    std::atomic<float>* riderRangeParam = nullptr;
    std::atomic<float>* riderAutoParam = nullptr;
    std::atomic<float>* riderModeParam = nullptr;

    // The creative effects rack's twenty-five amounts, and the UPWARD stage of
    // the multiband compressor. Read once per block into `fxTargets` (a plain
    // struct) rather than once per sample: the per-sample loop branches on the
    // rack's own smoothed copies, which is the same split every other control in
    // this engine uses. See Source/DSP/FxRack.h for the order and the contract.
    std::atomic<float>* fxWahParam = nullptr;
    std::atomic<float>* fxBitcrusherParam = nullptr;
    std::atomic<float>* fxRateCrusherParam = nullptr;
    std::atomic<float>* fxRingModParam = nullptr;
    std::atomic<float>* fxOctaverParam = nullptr;
    std::atomic<float>* fxPitchParam = nullptr;
    std::atomic<float>* fxCombParam = nullptr;
    std::atomic<float>* fxFormantParam = nullptr;
    std::atomic<float>* fxDeHarshParam = nullptr;
    std::atomic<float>* fxDeBoxParam = nullptr;
    std::atomic<float>* fxMouthDeClickParam = nullptr;
    std::atomic<float>* fxAntiSpikeParam = nullptr;
    std::atomic<float>* fxDeEsserParam = nullptr;
    std::atomic<float>* fxChorusParam = nullptr;
    std::atomic<float>* fxFlangerParam = nullptr;
    std::atomic<float>* fxPhaserParam = nullptr;
    std::atomic<float>* fxTremoloParam = nullptr;
    std::atomic<float>* fxVibratoParam = nullptr;
    std::atomic<float>* fxRotaryParam = nullptr;
    std::atomic<float>* fxVocoderParam = nullptr;
    std::atomic<float>* fxGranularParam = nullptr;
    std::atomic<float>* fxSpectralParam = nullptr;
    std::atomic<float>* spectralTiltParam = nullptr;
    std::atomic<float>* spectralLowCutParam = nullptr;
    std::atomic<float>* spectralHighCutParam = nullptr;
    std::atomic<float>* spectralWidthParam = nullptr;
    std::atomic<float>* spectralFreezeParam = nullptr;
    std::atomic<float>* fxStutterParam = nullptr;
    std::atomic<float>* fxSpeedParam = nullptr;
    std::atomic<float>* coreTapeMixParam = nullptr;
    std::atomic<float>* coreDelayMixParam = nullptr;
    std::atomic<float>* coreDynamicsMixParam = nullptr;
    std::array<std::atomic<float>*, mibox::fxModuleCount> coreFxMixParams {};
    std::atomic<float>* coreAutotuneMixParam = nullptr;
    std::atomic<float>* coreSpaceMixParam = nullptr;
    std::atomic<float>* coreVinylMixParam = nullptr;
    std::atomic<float>* corePreampMixParam = nullptr;
    std::atomic<float>* coreDiBoxMixParam = nullptr;
    std::array<std::atomic<float>*, mibox::saturationFlavorCount> coreSatMixParams {};
    std::atomic<float>* coreAmpCabMixParam = nullptr;
    std::atomic<float>* coreRiderMixParam = nullptr;
    std::atomic<float>* coreCleanupMixParam = nullptr;
    std::atomic<float>* coreLimiterMixParam = nullptr;
    std::atomic<float>* coreClipperMixParam = nullptr;
    std::atomic<float>* coreSubfundMixParam = nullptr;
    std::atomic<float>* coreAntiResMixParam = nullptr;
    std::atomic<float>* coreGateMixParam = nullptr;
    std::atomic<float>* gateThresholdParam = nullptr;
    std::atomic<float>* gateRangeParam = nullptr;
    std::atomic<float>* gateHysteresisParam = nullptr;
    std::atomic<float>* gateAttackParam = nullptr;
    std::atomic<float>* gateHoldParam = nullptr;
    std::atomic<float>* gateReleaseParam = nullptr;
    std::atomic<float>* gateScHpfParam = nullptr;
    std::atomic<float>* gateScLpfParam = nullptr;
    std::atomic<float>* gateLookaheadParam = nullptr;
    std::atomic<float>* gateModeParam = nullptr;
    std::atomic<float>* gateFlipParam = nullptr;
    std::atomic<float>* coreUtilityMixParam = nullptr;
    std::atomic<float>* utilTrimParam = nullptr;
    std::atomic<float>* utilPanParam = nullptr;
    std::atomic<float>* utilBalanceParam = nullptr;
    std::atomic<float>* utilInvertLParam = nullptr;
    std::atomic<float>* utilInvertRParam = nullptr;
    std::atomic<float>* utilMonoParam = nullptr;
    std::atomic<float>* utilSwapLrParam = nullptr;
    std::atomic<float>* utilMsModeParam = nullptr;
    std::atomic<float>* utilDcBlockParam = nullptr;
    std::atomic<float>* coreStereoControlMixParam = nullptr;
    std::atomic<float>* stereoLowWidthParam = nullptr;
    std::atomic<float>* stereoMidWidthParam = nullptr;
    std::atomic<float>* stereoHighWidthParam = nullptr;
    std::atomic<float>* stereoLowSplitParam = nullptr;
    std::atomic<float>* stereoHighSplitParam = nullptr;
    std::atomic<float>* stereoBassMonoParam = nullptr;
    std::atomic<float>* stereoMinCorrParam = nullptr;
    std::atomic<float>* stereoMultibandParam = nullptr;
    std::atomic<float>* ditherOnParam = nullptr;
    std::atomic<float>* ditherBitsParam = nullptr;
    std::atomic<float>* ditherShapingParam = nullptr;
    std::atomic<float>* dehumFreqParam = nullptr;
    std::atomic<float>* dehumHarmonicsParam = nullptr;
    std::atomic<float>* dehumAmountParam = nullptr;
    std::atomic<float>* dehumDepthParam = nullptr;
    std::atomic<float>* dehumQParam = nullptr;
    std::atomic<float>* dehumAdaptiveParam = nullptr;
    std::atomic<float>* dehumDeltaParam = nullptr;
    std::atomic<float>* denoiseReductionParam = nullptr;
    std::atomic<float>* denoiseSensitivityParam = nullptr;
    std::atomic<float>* denoiseSmoothParam = nullptr;
    std::atomic<float>* denoiseLearnParam = nullptr;
    std::atomic<float>* denoiseAdaptiveParam = nullptr;
    std::atomic<float>* denoiseDeltaParam = nullptr;
    std::atomic<float>* coreExciterMixParam = nullptr;
    std::atomic<float>* exciterFreqParam = nullptr;
    std::atomic<float>* exciterDriveParam = nullptr;
    std::atomic<float>* exciterHarmonicsParam = nullptr;
    std::atomic<float>* exciterTrimParam = nullptr;
    std::atomic<float>* exciterOsParam = nullptr;
    std::atomic<float>* coreUnmaskMixParam = nullptr;
    std::atomic<float>* unmaskAmountParam = nullptr;
    std::atomic<float>* unmaskMaxCutParam = nullptr;
    std::atomic<float>* unmaskSensitivityParam = nullptr;
    std::atomic<float>* unmaskAttackParam = nullptr;
    std::atomic<float>* unmaskReleaseParam = nullptr;
    std::atomic<float>* unmaskLowFreqParam = nullptr;
    std::atomic<float>* unmaskHighFreqParam = nullptr;
    std::atomic<float>* unmaskScSourceParam = nullptr;
    std::atomic<float>* unmaskDeltaParam = nullptr;
    std::atomic<float>* coreVocalVoicesMixParam = nullptr;
    std::atomic<float>* coreMasterAutoEqMixParam = nullptr;
    std::atomic<float>* autoEqAmountParam = nullptr;
    std::atomic<float>* autoEqTargetParam = nullptr;
    std::atomic<float>* autoEqSmoothParam = nullptr;
    std::atomic<float>* autoEqRangeParam = nullptr;
    std::atomic<float>* autoEqSpeedParam = nullptr;
    std::atomic<float>* autoEqTiltParam = nullptr;
    std::atomic<float>* autoEqLearnParam = nullptr;
    std::atomic<float>* voicesDoublerMixParam = nullptr;
    std::atomic<float>* voicesDoublerDetuneParam = nullptr;
    std::atomic<float>* voicesDoublerDelayParam = nullptr;
    std::atomic<float>* voicesDoublerVoicesParam = nullptr;
    std::atomic<float>* voicesHarmMixParam = nullptr;
    std::atomic<float>* voicesHarmModeParam = nullptr;
    std::atomic<float>* voicesHarmIntervalParam = nullptr;
    std::atomic<float>* voicesHarmSpreadParam = nullptr;
    std::atomic<float>* voicesDimAmountParam = nullptr;
    std::atomic<float>* voicesDimAirParam = nullptr;
    std::atomic<float>* antiResDepthParam = nullptr;
    std::atomic<float>* antiResSharpnessParam = nullptr;
    std::atomic<float>* antiResSelectivityParam = nullptr;
    std::atomic<float>* antiResLowFreqParam = nullptr;
    std::atomic<float>* antiResHighFreqParam = nullptr;
    std::atomic<float>* antiResAttackParam = nullptr;
    std::atomic<float>* antiResReleaseParam = nullptr;
    std::atomic<float>* antiResModeParam = nullptr;
    std::atomic<float>* antiResDeltaParam = nullptr;
    std::atomic<float>* limiterGainParam = nullptr;
    std::atomic<float>* limiterCeilingParam = nullptr;
    std::atomic<float>* limiterReleaseParam = nullptr;
    std::atomic<float>* limiterLookaheadParam = nullptr;
    std::atomic<float>* limiterModeParam = nullptr;
    std::atomic<float>* clipperDriveParam = nullptr;
    std::atomic<float>* clipperCeilingParam = nullptr;
    std::atomic<float>* clipperKneeParam = nullptr;
    std::atomic<float>* clipperOutParam = nullptr;
    std::atomic<float>* clipperSoftModeParam = nullptr;
    std::atomic<float>* clipperCurveParam = nullptr;
    // The two glue compressors' own switch, read once per block and turned into
    // a smoothed SHARE so switching them out is a fade of the squeeze rather
    // than a step in the level. See the note on addMonitorControls.
    std::atomic<float>* glueOnParam = nullptr;

    float sampleRate = 44100.0f;
    // Every smoother below is advanced exactly once at the top of each sample frame.
    // The values are then reused for both channels, so a stereo block cannot advance
    // a control ramp twice or leave it frozen at its initial coefficient.
    SampleClock sampleClock;
    SampleSmoother inputGainSmoothed { sampleClock, true };
    SampleSmoother outputGainSmoothed { sampleClock };
    // MIX is the control itself, not its inverse. What this returns is the MIX
    // position, and the crossfade in processTapeEngine is built from it directly -
    // dry = cos (angle), wet = sin (angle) - so 0 % is dry at unity and 100 % is
    // wet at unity. The 0.5 initial value is the neutral centre of the 0..1 space
    // the ramp is fed in after the percentage is scaled down.
    //
    // There is deliberately no invertOutput flag here, and there must not be one.
    // There used to be, and it was not a design decision: it was a patch over a
    // crossfade that had sin() on the dry side and cos() on the wet one, and the
    // two cancelled so the control happened to read correctly. Correcting the
    // expression to dry = cos, wet = sin - which is what an equal-power MIX is -
    // turned that patch into a second inversion and swapped the two ends of the
    // control: MIX 0 became fully wet and MIX 100 fully dry. The formula and the
    // flag were a pair that had to move together with nothing tying them together.
    // The formula is right on its own now, so there is no flag left to keep.
    SampleSmoother mixSmoothed { sampleClock, false, false, 0.5f };
    // 1 = both glue stages in the path, 0 = neither. Advanced once per frame like
    // every other smoother here, and read in both the input and the output stage's
    // gain expressions (the two stages share the switch).
    SampleSmoother glueShareSmoothed { sampleClock, false, false, 1.0f };
    SampleSmoother widthSmoothed { sampleClock };
    SampleSmoother bypassSmoothed { sampleClock };
    // DELTA listen is a monitor position rather than a level control, but it is
    // still a change of CONTENT, and a step change of content is a step in the
    // waveform - a click. Its target is the parameter, exactly like BYPASS's, and
    // its value is the crossfade between the two monitor positions further down.
    // Read once per SAMPLE next to bypassMix, for the same reason: one advance
    // per frame, shared by both channels.
    SampleSmoother deltaListenSmoothed { sampleClock };

    std::atomic<float> inputPeakLevel { 0.0f };
    std::atomic<float> inputRmsLevel { 0.0f };
    std::atomic<float> inputPeakDb { -70.0f };
    std::atomic<float> inputRmsDb { -70.0f };
    std::atomic<float> inputLufs { -70.0f };
    std::atomic<float> inputVuDb { -70.0f };
    std::atomic<float> inputCombinedDb { -70.0f };
    std::atomic<bool> inputClipping { false };
    std::atomic<float> outputPeakLevel { 0.0f };
    std::atomic<float> outputRmsLevel { 0.0f };
    std::atomic<float> outputPeakDb { -70.0f };
    std::atomic<float> outputRmsDb { -70.0f };
    std::atomic<float> outputLufs { -70.0f };
    std::atomic<float> outputVuDb { -70.0f };
    std::atomic<float> outputCombinedDb { -70.0f };
    std::atomic<bool> outputClipping { false };
    std::atomic<float> evenHarmonicRatio { 0.0f };
    std::atomic<float> oddHarmonicRatio { 0.0f };
    std::atomic<float> inputGainReductionDb { 0.0f };
    std::atomic<float> outputGainReductionDb { 0.0f };
    std::atomic<float> inputCompressorActivity { 0.0f };
    std::atomic<float> outputCompressorActivity { 0.0f };
    std::atomic<float> compressorActivity { 0.0f };
    std::atomic<float> transportDrift { 0.5f };
    std::atomic<float> harmonicCharacter { 0.0f };
    std::atomic<bool> bypassActive { false };

    // Subharmonic telemetry, published so the panel can show whether the cascade
    // is actually locked and to what. Without it the only way to tell a stage that
    // is tracking from one that is merely idling is to listen - and "is the
    // subfund doing anything" is exactly the question the readout should answer.
    std::atomic<float> subfundTrackedHz { 0.0f };
    std::atomic<float> subfundConfidence { 0.0f };

    // -----------------------------------------------------------------------
    //  Premium workflow state.
    // -----------------------------------------------------------------------
    // Oversampling engines, one per factor. The OFF entry exists so the editor
    // combo can always call setOversamplingFactor with an OwnedArray index without
    // special-casing; the dummy stage passes audio through bit-for-bit (and its
    // latency is zero, so no host compensation is needed).
    //  Every slot has the same surface the JUCE oversampler had; which filter
    //  chain is behind it is a build switch (`J37_OVERSAMPLER`) or, for the
    //  profile harness, a constructor argument. See Source/DSP/Oversampler.h.
    juce::OwnedArray<j37::Oversampler> oversamplers;
    OversamplingFactor currentOversampling = OversamplingFactor::off;

    // Every rate-dependent stage below exists once per factor, all prepared in
    // prepareToPlay. A factor change then selects a prepared slot instead of
    // calling prepare() from the audio callback: CorrectorStage, IrStage and
    // RepitchStage allocate in prepare(), and the previous code reached all three
    // from processBlock whenever OVERSAMPLING moved. Four small stages cost less
    // than an allocation on the audio thread and keep the switch click-free at the
    // same rate as well as at a new one.
    static constexpr std::size_t oversamplingFactorCount = 4;

    static constexpr std::size_t oversamplingSlot (OversamplingFactor factor) noexcept
    {
        const auto index = static_cast<int> (factor);
        const auto last = static_cast<int> (oversamplingFactorCount) - 1;
        return static_cast<std::size_t> (index < 0 ? 0 : (index > last ? last : index));
    }

    // The block size the engines were last prepared for, and the rate multiplier
    // of the ACTIVE engine. prepareToPlay prepares all four slots with these
    // numbers; processBlock only selects one, so lastBlockSize is never used to
    // rebuild anything on the audio thread.
    int lastBlockSize = 512;
    float oversamplingRateFactor = 1.0f;
    std::atomic<float> publishedOversamplingFactor { 1.0f };

    std::atomic<int> oversamplerLatencySamples { 0 };
    std::atomic<int> publishedCorrectorLatencySamples { 0 };
    std::atomic<int> publishedLimiterLatencySamples { 0 };
    std::atomic<int> publishedGateLatencySamples { 0 };
    std::atomic<int> requestedLatencySamples { 0 };
    std::atomic<bool> hostRollingPublished { false };
    bool lastPublishedLimiterActive = false;
    bool lastPublishedGateActive = false;
    void publishReportedLatency();


    // The two A/B slots hold full parameter states; the live side is the one the
    // engine is currently rendering. Slot recall swaps state, never sample data.
    juce::ValueTree compareSlots[2];
    std::atomic<int> activeSlot { 0 };
    std::atomic<bool> compareDirty { false };

    // Undo history for every parameter change the editor makes. Parameter gestures
    // from hosts are NOT recorded, so automation stays authoritative.
    juce::UndoManager undoManager;

    // The last factory preset selection, published so the editor combo can restore
    // its display after a preset or session change.
    std::atomic<int> lastPresetIndex { -1 };

    // User-preset bookkeeping. The message-thread timer compares cached raw
    // parameter atomics with the clean snapshot, avoiding APVTS listeners on the
    // host's parameter-automation path.
    juce::String currentPresetName;
    juce::String cleanChainSignature;
    std::vector<std::atomic<float>*> dirtyBadgeParameters;
    std::vector<float> presetParameterSnapshot;
    std::atomic<bool> presetDirty { false };

    // Per-channel tape state: 3-element hysteresis memory (current, previous, older)
    // plus a 3-element high-frequency memory holding the tape-medium pole, the
    // per-model head-damping pole and the TONE-macro head-gap pole, in chain order.
    std::array<float, 3> hystL {};
    std::array<float, 3> hystR {};
    std::array<float, 3> highFreqL {};
    std::array<float, 3> highFreqR {};

    // One-pole state for the hiss band-limit, per channel. Kept separate from the tape
    // filters so the noise colour cannot drift when the tone control moves.
    float hissLowPassL = 0.0f;
    float hissLowPassR = 0.0f;

    float wowPhaseL = 0.0f;
    float wowPhaseR = 0.0f;
    float flutterPhaseL = 0.0f;
    float flutterPhaseR = 0.0f;

    float previousTone = -1.0f;
    float previousToneSampleRate = -1.0f;
    float toneLpAc = 0.0f;

    // TONE macro machine state, cached by updateToneCoefficients(). These were used by
    // the .cpp without being declared here, which is what broke the build (C2065).
    //   previousCharacter - last seen TONE value, so the cache is rebuilt only on change
    //   headGapHz         - playback head-gap corner the macro fades between 24 kHz and 4.3 kHz
    //   preDriveGain      - slow-machine pre-bias lift folded into the record head drive
    //   flutterScale      - fast-machine shimmer multiplier on the flutter depth
    float previousCharacter = -1.0f;
    float headGapHz = 24000.0f;
    float preDriveGain = 1.0f;
    float flutterScale = 1.0f;

    // BRIGHTNESS playback TILT, cached with the other coefficients: a fixed 1.6 kHz
    // pivot low-passes the wet signal itself, and a matched gain PAIR follows the
    // Brightness control - the band above the pivot and the band below move in
    // opposite directions - removal is capped at a gentle ~4 dB while the
    // opposite band opens up to +15 dB - with BOTH gains exactly
    // unity at the 50 percent pivot. Both gains are per-sample scalars carried by
    // smoothers, so the tilt can never step the waveform.
    float toneShelfCoefficient = 0.5f;
    float toneShelfGain = 1.0f;   // gain applied to the band BELOW the pivot
    float toneShelfBoost = 1.0f;  // gain applied to the band ABOVE the pivot
    // One state per channel, like every other filter in the engine. As a single
    // float it was shared: the left channel filtered into it, and the right
    // channel then carried on from where the left had left off. That is
    // crosstalk rather than a stereo shelf - a signal on one side reappears on
    // the other 8 kHz up, half a frame late - and the shelf's attack and release
    // run at twice the rate in stereo that they run in mono.
    std::array<float, 2> toneShelfSplit {};  // pivot low-pass state, per channel

    // Smoothed copies of the two coefficients that MULTIPLY the signal from a control:
    // the BRIGHTNESS shelf gain and the TONE macro's record-head pre-bias. Their raw
    // values are rebuilt the instant either knob moves, and feeding a stepped gain
    // straight into the per-sample loop put a discontinuity into the waveform on every
    // block boundary while the knob was dragged - that was the crackle. These ramp over
    // 20 ms instead, so the control still feels immediate but never steps the signal.
    SampleSmoother toneShelfGainSmoothed { sampleClock, false, false, 1.0f };
    SampleSmoother toneShelfBoostSmoothed { sampleClock, false, false, 1.0f };
    SampleSmoother preDriveGainSmoothed { sampleClock, false, false, 1.0f };

    // The two arguments that shape the magnetic curve itself. BIAS was the loudest
    // control to move because its asymmetry term is a DC OFFSET added straight into the
    // tanh and then subtracted again at the output - stepping it does not just change
    // gain, it shifts the whole transfer curve, and the playback DC blocker downstream
    // then has to swallow the resulting step. That is why BIAS thumped far harder than
    // any linear control. Both arguments ramp over 20 ms like the other gains, so the
    // curve morphs continuously instead of jumping.
    SampleSmoother shaperDriveSmoothed { sampleClock };
    SampleSmoother shaperAsymmetrySmoothed { sampleClock };

    // The remaining control-derived coefficients of the tape path, ramped for the same
    // reason. Smoothing only the two shaper arguments was not enough: DRIVE still
    // multiplied the signal through driveAmount raw, BRIGHT still stepped the record
    // pole (toneLpAc), TONE still stepped both playback poles and the flutter depth,
    // and the hiss level still jumped. Each of those is a step in a multiplier or a
    // filter pole on every block boundary, which is the crackle that survived.
    SampleSmoother driveAmountSmoothed { sampleClock };
    SampleSmoother toneLpSmoothed { sampleClock };
    // A neutral mid-range initial value keeps the first wet block audible while the
    // rate- and parameter-dependent poles settle to their exact targets.
    SampleSmoother hfPostSmoothed { sampleClock, false, false, 0.5f };
    SampleSmoother headGapSmoothed { sampleClock, false, false, 0.5f };
    SampleSmoother flutterScaleSmoothed { sampleClock, false, false, 1.0f };
    SampleSmoother hissGainSmoothed { sampleClock };

    // The head-damping pole gets a SECOND, much slower ramp that is only used when the
    // tape formula changes. A control move wants the 20 ms feel; a formula switch moves
    // this pole by up to 6 kHz, and 20 ms of that is a fast sweep rather than a
    // crossfade. Both ramps track the same target, and the tape loop reads the switch
    // ramp only on the block where a change was detected, so ordinary knob movement
    // keeps its original responsiveness.
    SampleSmoother headDampingSwitchSmoothed { sampleClock, false, false, 0.5f };

    // -------------------------------------------------------------------------
    //  Tape-type change handling.
    //
    //  Switching tape formula is a MUCH bigger step than moving a control: the
    //  model offset moves the saturation curve, the bias asymmetry, the head-damping
    //  pole by up to 6 kHz, the hysteresis thickness and the noise floor all at once.
    //
    //  Two things are needed for that to crossfade instead of cracking:
    //
    //   1. A slower ramp than the 20 ms used for controls, so a 6 kHz pole move reads
    //      as a morph rather than a fast sweep. That is headDampingSwitchSmoothed above.
    //   2. The shaper's own memory cleared at the moment of the change. The hysteresis
    //      term feeds the previous shaped output back into a NON-LINEAR function, so
    //      even with every coefficient ramping perfectly, old memory inside a new
    //      curve is an instantaneous discontinuity. Ramping the coefficients cannot
    //      fix that; the state has to be let go of.
    //
    //  `activeTapeType` caches the last seen index so the change is detected exactly
    //  once, and negative means "nothing seen yet", so the very first block seeds
    //  itself instead of being treated as a switch. `tapeTypeChangeCountdown` holds the
    //  number of samples the slow ramp is allowed to run for, which is what keeps the
    //  switch ramp from affecting ordinary knob movement.
    // -------------------------------------------------------------------------
    int activeTapeType = -1;
    int tapeTypeChangeCountdown = 0;

    // One subharmonic generator per channel. They are NOT shared, because each one
    // commits to a flip from its own channel's waveform: running a single generator on
    // the mono sum would collapse the stereo image at exactly the octave the effect is
    // meant to add weight to.
    SubharmonicGenerator subharmonicL;
    SubharmonicGenerator subharmonicR;

    // The depth control is read per sample, so it ramps like every other gain. A raw
    // step here would put a discontinuity into an already phase-locked oscillator.
    SampleSmoother subFundamentalSmoothed { sampleClock };

    // Per-instance tape noise generator. Kept as an object member rather than a
    // thread_local static so that instances never share one stream and the output
    // is reproducible for a given instance.
    std::uint32_t noiseState = 0x1b873593u;

    // There is deliberately no noise-floor levelling state here. The hiss is a
    // constant band-limited floor; an earlier programme-tracking leveller made the
    // floor loudest in a pause, which is the opposite of what a noise floor should do.

    // Per-channel DC-blocker state for the wet path. The asymmetric shaper and its
    // bias offset leave a small DC component on the tape signal; on a real machine
    // the playback electronics are AC-coupled, so the model is too. Without this,
    // MIX at 100 % hands the limiter and soft clipper an off-centre waveform, which
    // clips asymmetrically and reads as harsh garbage instead of a warm signal.
    std::array<float, 2> dcBlockXState {};
    std::array<float, 2> dcBlockYState {};

    // Compressor-coupled saturation. The smoothed (0..1) amount the two glue stages
    // are currently squeezing drives extra drive into the magnetic shaper, so the
    // harder the compressors work, the harder the tape saturates - the way pushing
    // a hot, compressed signal into a real record head does. Audio-thread only.
    float squeezeSaturationDrive = 0.0f;

    // Two independent glue stages, each with its own detector envelope. The input
    // stage runs straight after the input trim, the output stage straight before
    // the output trim; neither reads the other's state.
    //
    // Each stage ALSO has a second, per-channel detector pair. ST LINK decides
    // which pair is used: at 100 % the shared detector above supplies one gain for
    // both sides (a stereo-linked bus compressor, and what every earlier build
    // did); below that the two per-channel detectors take over, crossfaded in, so
    // a loud left channel ducks only the left.
    //
    // The second pair is a separate object rather than two more fields on
    // GlueCompressor because the linked path must keep running even while the
    // unlinked one is in use - otherwise moving ST LINK would resume the shared
    // detector from a stale envelope and step the gain.
    GlueCompressor inputCompressor;
    GlueCompressor outputCompressor;
    std::array<GlueCompressor, 2> inputCompressorChannels;
    std::array<GlueCompressor, 2> outputCompressorChannels;
    // The single-band compressor that used to live here has moved into the
    // multiband stage: j37dsp::fx::MultibandCompressor is now what the COMP page
    // drives, and Source/DSP/StandardCompressor.h remains the single-band reference
    // its unit test (tests/unit) holds to.
    // The corrector's audio path. Two engines live behind it - see
    // Source/DSP/CorrectorStage.h - and which one this build has is decided by
    // OptionalLibraries.h, not here. It is prepared at the ENGINE's rate, since
    // that is the rate the stage is handed frames at, and one instance per
    // factor means an OVERSAMPLING change never prepares it on the audio thread.
    std::array<CorrectorStage, oversamplingFactorCount> correctors;
    // One YIN tracker per channel per factor: the estimate a corrector needs is
    // the pitch of the note in THIS channel, and a stereo mix's two notes are not
    // the same note. The tracker is only fed while the stage is switched on - see
    // processAutoTuneSample, which is the only caller - and its decimation is a
    // function of the engine rate, so it follows the corrector's slot.
    std::array<std::array<PitchTracker, 2>, oversamplingFactorCount> autoTuneTrackers;

    CorrectorStage& activeCorrector() noexcept
    {
        return correctors[oversamplingSlot (currentOversampling)];
    }

    std::array<PitchTracker, 2>& activeAutoTuneTrackers() noexcept
    {
        return autoTuneTrackers[oversamplingSlot (currentOversampling)];
    }
    //  The delay that lines the corrector's audio up with the reading it is
    //  corrected by - why it exists, and how long it is, is
    //  Source/DSP/AutoTuneInputDelay.h. One per oversampling slot because its
    //  length is measured in frames of the ENGINE's rate.
    std::array<AutoTuneInputDelay, oversamplingFactorCount> autoTuneInputDelays;

    AutoTuneInputDelay& activeAutoTuneInputDelay() noexcept
    {
        return autoTuneInputDelays[oversamplingSlot (currentOversampling)];
    }
    std::array<float, 2> autoTuneCorrectionSmoothed { 1.0f, 1.0f };
    std::array<float, 2> autoTuneRatiosForFrame { 1.0f, 1.0f };
    std::array<int, 2> autoTunePeriodHintsFor { 0, 0 };
    // The confidence gate's open/closed state, one per channel. It is what makes
    // the gate hysteretic: opening at GATE and closing five points below it stops
    // a note sitting near the threshold from switching the corrector in and out.
    std::array<bool, 2> autoTuneGateOpen { false, false };
    //  The last period the detector trusted, held through the gate's release. A
    //  fallback grain at a ratio that is still gliding back to unity moves the
    //  splice, and the one place that is audible is the last syllable before the
    //  gate closes. Keeping the last period keeps the splice phase-locked until
    //  the ratio has actually reached unity.
    std::array<int, 2> autoTuneLastPeriodHint { 0, 0 };
    juce::AudioBuffer<float> postFxScratch;

    // Measures the harmonics the tape shaper is actually producing, separating even from
    // odd. This is the observable signature of the analogue character and drives the
    // HARMONICS display.
    HarmonicAnalyser harmonicAnalyser;

    // Measures the same shaper output as a log-spaced spectrum, for the curve the
    // MODELS page draws. Prepared from the ENGINE's rate (see
    // updateNeuralSampleRates), so its band ladder follows the oversampling
    // switch, and fed one sample at a time from the channel-0 tap the harmonic
    // analyser is fed from - the transform only runs once per 512 frames.
    SpectrumAnalyser spectrumAnalyser;

    // Output safety limiter, the stage that keeps the signal below the soft clipper so it
    // almost never has to act. It is Source/DSP/SafetyLimiter.h - one peak detector, one
    // smoothed gain and one ceiling - and tests/limiter measures it on generated signal.
    // Keeping the detector and the gain separate is what gives the classic brick-wall
    // shape: instant catch, musical release.
    j37dsp::SafetyLimiter limiter;
    j37dsp::SafetyLimiter postEffectsLimiter;

    // Final gain compensation. The compensator holds the slow, programme-level
    // correction applied after the last compressor, driven by comparing the
    // reference power taken straight after the input trim (before the first
    // compressor) against the power the chain actually produced. It lives in
    // Source/DSP/AutoGainCompensator.h so tests/gain can measure it on signal;
    // its state is one float, so this costs the block state nothing.
    j37dsp::AutoGainCompensator autoGainCompensator;

    // Mix Box modular insert engine (PRE / MID / POST zones). Empty by default
    // so existing sessions remain bit-exact pass-through at zero CPU cost.
    mibox::InsertRackEngine insertRackEngine;
    int lastInsertLatencySamples = 0;

    struct MasterGraphRunState
    {
        FirstAudioProcessor* self = nullptr;
        juce::dsp::AudioBlock<float>* block = nullptr;
        EngineBlockContext* state = nullptr;
        const BlockContext* blockContext = nullptr;
        int numSamples = 0;
    };

    class PreZoneStageNode final : public mibox::ChainNode
    {
    public:
        explicit PreZoneStageNode (MasterGraphRunState& runIn) noexcept : run (runIn) {}
        void prepare (double, int, int) override {}
        void reset() noexcept override {}
        void process (mibox::ProcessContext& ctx) noexcept override
        {
            if (run.self != nullptr && run.state != nullptr
                && run.self->insertRackEngine.hasActivePre()
                && run.state->activeChannels > 0 && run.numSamples > 0)
                run.self->insertRackEngine.processPre (ctx);
        }
        int latencySamples() const noexcept override { return 0; }

    private:
        MasterGraphRunState& run;
    };

    class CoreEngineStageNode final : public mibox::ChainNode
    {
    public:
        explicit CoreEngineStageNode (MasterGraphRunState& runIn) noexcept : run (runIn) {}
        void prepare (double, int, int) override {}
        void reset() noexcept override {}
        void process (mibox::ProcessContext&) noexcept override
        {
            if (run.self != nullptr && run.state != nullptr)
                for (int sample = 0; sample < run.numSamples; ++sample)
                    run.self->processOneSample (*run.state, sample);
        }
        int latencySamples() const noexcept override { return 0; }

    private:
        MasterGraphRunState& run;
    };

    class PostMachineStageNode final : public mibox::ChainNode
    {
    public:
        explicit PostMachineStageNode (MasterGraphRunState& runIn) noexcept : run (runIn) {}
        void prepare (double, int, int) override {}
        void reset() noexcept override {}
        void process (mibox::ProcessContext& ctx) noexcept override
        {
            if (run.self != nullptr && run.block != nullptr && run.blockContext != nullptr)
                run.self->processPostMachineStages (*run.block, *run.blockContext, ctx.midi);
        }
        int latencySamples() const noexcept override { return 0; }

    private:
        MasterGraphRunState& run;
    };

    MasterGraphRunState activeMasterRunState;
    PreZoneStageNode preZoneStageNode { activeMasterRunState };
    CoreEngineStageNode coreEngineStageNode { activeMasterRunState };
    PostMachineStageNode postMachineStageNode { activeMasterRunState };
    mibox::ChainGraph masterChainGraph;
    mibox::ModulationEngine modulationEngine;
    std::atomic<bool> sidechainConnectedPublished { false };
    const juce::AudioBuffer<float>* activeSidechainBuffer = nullptr;
    juce::String chainCompatibilityWarning;

    // Per-container outer dry/wet smoothers (20 ms ramp, bit-exact at 100%).
    juce::LinearSmoothedValue<float> coreTapeMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreDelayMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreDynamicsMixSmoothed { 1.0f };
    std::array<juce::LinearSmoothedValue<float>, mibox::fxModuleCount> coreFxMixSmoothers {};
    juce::LinearSmoothedValue<float> coreAutotuneMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreSpaceMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreVinylMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> corePreampMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreDiBoxMixSmoothed { 1.0f };
    std::array<juce::LinearSmoothedValue<float>, mibox::saturationFlavorCount> coreSatMixSmoothers {};
    juce::LinearSmoothedValue<float> coreAmpCabMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreRiderMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreCleanupMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreLimiterMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreClipperMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreSubfundMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreGateMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreUtilityMixSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> coreStereoControlMixSmoothed { 1.0f };
    j37dsp::AntiResonantProcessor antiResonantProcessor;
    std::atomic<int> publishedAntiResLatencySamples { 0 };
    j37dsp::DeHumProcessor dehumProcessor;
    juce::AudioBuffer<float> dehumDryScratch;
    j37dsp::AdaptiveSpectralDenoise spectralDenoiseProcessor;
    std::atomic<int> publishedDenoiseLatencySamples { 0 };
    j37dsp::SpectralBlur spectralBlurProcessor;
    std::atomic<int> publishedSpectralLatencySamples { 0 };
    std::array<std::atomic<float>, j37dsp::SpectralBlur::numVisualBands> spectralCloudBandsDb {};
    bool spectralBlurWasActive = false;
    std::atomic<float> dehumTrackedHzPublished { 50.0f };
    std::atomic<bool> denoiseProfileLearnedPublished { false };
    j37dsp::ExciterProcessor exciterProcessor;
    std::atomic<int> publishedExciterLatencySamples { 0 };
    j37dsp::UnmaskProcessor unmaskProcessor;
    std::array<std::atomic<float>, j37dsp::UnmaskProcessor::numBands> unmaskBandCutsPublished {};
    std::atomic<bool> unmaskSidechainActivePublished { false };
    j37dsp::VocalDoubler vocalDoubler;
    j37dsp::VocalHarmony vocalHarmony;
    j37dsp::VocalDimension vocalDimension;
    j37dsp::MasterAutoEq masterAutoEqProcessor;
    std::atomic<int> publishedAutoEqLatencySamples { 0 };
    bool masterAutoEqWasActive = false;
    mutable juce::CriticalSection autoEqMetaLock;
    juce::String autoEqRefName;
    std::atomic<float> reverbDuckGainPublished { 1.0f };
    j37dsp::ReferenceAbBuffer referenceAb;
    std::atomic<bool> referenceListen { false };
    std::atomic<bool> referenceLoudnessMatch { true };
    int referenceFadeTailSamples = 0;
    mutable juce::CriticalSection referenceMetaLock;
    juce::String referenceFileName;
    std::vector<float> assistantCaptureL;
    std::vector<float> assistantCaptureR;
    std::atomic<bool> assistantCapturing { false };
    std::atomic<std::uint64_t> assistantCaptureCount { 0 };
    std::size_t assistantCaptureWritePos = 0;
    std::vector<std::pair<juce::String, float>> assistantUndoNormValues;
    bool assistantHasUndo = false;
    juce::AudioBuffer<float> coreAutotuneDryRing;
    int coreAutotuneDryWritePos = 0;
    juce::AudioBuffer<float> bypassDryScratch;
    juce::AudioBuffer<float> machineDryScratch;
    juce::LinearSmoothedValue<float> irMixPostSmoothed { 0.0f };
    juce::LinearSmoothedValue<float> reverbMixPostSmoothed { 0.0f };
    juce::LinearSmoothedValue<float> reverbSizePostSmoothed { 0.40f };
    juce::LinearSmoothedValue<float> vinylMixPostSmoothed { 0.0f };
    juce::LinearSmoothedValue<float> vinylCracklePostSmoothed { 0.50f };
    juce::LinearSmoothedValue<float> vinylRumblePostSmoothed { 0.35f };
    juce::LinearSmoothedValue<float> bypassPostSmoothed { 1.0f };
    juce::LinearSmoothedValue<float> deltaPostSmoothed { 0.0f };
    std::atomic<float> autoTuneDetectedHzPublished { 0.0f };
    std::atomic<float> autoTuneCentsPublished { 0.0f };

    // P11: lock-free atomic core order snapshot for custom free-chain routing.
    std::array<std::atomic<int>, mibox::coreKindCount> coreOrderKinds {};
    std::atomic<bool> customCoreOrderActive { false };
    std::atomic<std::uint64_t> mutedCoreMask { 0 };

    void updateAtomicCoreOrder (const std::vector<mibox::ChainEntry>& order) noexcept
    {
        if (order.empty() || ! mibox::isValidCoreOrder (order))
        {
            for (std::size_t i = 0; i < mibox::coreKindCount; ++i)
                coreOrderKinds[i].store (static_cast<int> (i), std::memory_order_relaxed);
            customCoreOrderActive.store (false, std::memory_order_release);
            return;
        }

        // Default audio order across all 33 core kinds (shared with ChainModel.h).
        std::size_t slot = 0;
        bool differsFromDefault = false;
        for (const auto& entry : order)
        {
            if (mibox::isCoreKind (entry.kind) && slot < mibox::coreKindCount)
            {
                const int k = static_cast<int> (entry.kind);
                coreOrderKinds[slot].store (k, std::memory_order_relaxed);
                if (k != mibox::canonicalAudioOrder[slot])
                    differsFromDefault = true;
                ++slot;
            }
        }
        customCoreOrderActive.store (differsFromDefault, std::memory_order_release);
    }

    void resetCoreMixSmoothers (double engineRate, bool preserveCurrent) noexcept
    {
        const auto muted = mutedCoreMask.load (std::memory_order_acquire);
        auto resetOne = [engineRate, preserveCurrent, muted] (juce::LinearSmoothedValue<float>& s,
                                                              const std::atomic<float>* p,
                                                              mibox::ModuleKind kind) noexcept
        {
            const bool isMuted = (muted & (std::uint64_t { 1 } << static_cast<unsigned> (kind))) != 0u;
            const float current = preserveCurrent
                                      ? s.getCurrentValue()
                                      : (isMuted ? 0.0f
                                                 : (p != nullptr
                                                        ? juce::jlimit (0.0f, 1.0f, p->load (std::memory_order_relaxed) * 0.01f)
                                                        : 1.0f));
            s.reset (engineRate > 0.0 ? engineRate : 48000.0, 0.02);
            s.setCurrentAndTargetValue (current);
        };
        resetOne (coreTapeMixSmoothed, coreTapeMixParam, mibox::ModuleKind::tape);
        resetOne (coreDelayMixSmoothed, coreDelayMixParam, mibox::ModuleKind::delay);
        resetOne (coreDynamicsMixSmoothed, coreDynamicsMixParam, mibox::ModuleKind::dynamics);
        for (std::size_t i = 0; i < mibox::fxModuleCount; ++i)
        {
            const auto kind = static_cast<mibox::ModuleKind> (
                static_cast<int> (mibox::ModuleKind::fxChorus) + static_cast<int> (i));
            resetOne (coreFxMixSmoothers[i], coreFxMixParams[i], kind);
        }
        resetOne (coreAutotuneMixSmoothed, coreAutotuneMixParam, mibox::ModuleKind::autotune);
        resetOne (coreSpaceMixSmoothed, coreSpaceMixParam, mibox::ModuleKind::space);
        resetOne (coreVinylMixSmoothed, coreVinylMixParam, mibox::ModuleKind::vinyl);
        resetOne (corePreampMixSmoothed, corePreampMixParam, mibox::ModuleKind::preamp);
        resetOne (coreDiBoxMixSmoothed, coreDiBoxMixParam, mibox::ModuleKind::diBox);
        for (std::size_t i = 0; i < mibox::saturationFlavorCount; ++i)
        {
            const auto kind = static_cast<mibox::ModuleKind> (
                static_cast<int> (mibox::ModuleKind::satValve) + static_cast<int> (i));
            resetOne (coreSatMixSmoothers[i], coreSatMixParams[i], kind);
        }
        resetOne (coreAmpCabMixSmoothed, coreAmpCabMixParam, mibox::ModuleKind::ampCab);
        resetOne (coreRiderMixSmoothed, coreRiderMixParam, mibox::ModuleKind::rider);
        resetOne (coreCleanupMixSmoothed, coreCleanupMixParam, mibox::ModuleKind::cleanup);
        resetOne (coreLimiterMixSmoothed, coreLimiterMixParam, mibox::ModuleKind::limiter);
        resetOne (coreClipperMixSmoothed, coreClipperMixParam, mibox::ModuleKind::clipper);
        resetOne (coreSubfundMixSmoothed, coreSubfundMixParam, mibox::ModuleKind::subfund);
        resetOne (coreGateMixSmoothed, coreGateMixParam, mibox::ModuleKind::gate);
        resetOne (coreUtilityMixSmoothed, coreUtilityMixParam, mibox::ModuleKind::utility);
        resetOne (coreStereoControlMixSmoothed, coreStereoControlMixParam, mibox::ModuleKind::stereoControl);
    }

    // K-weighted loudness, run on the plugin output and on the reference point so the
    // panel can show both ends of the chain on the same scale.
    LoudnessMeter outputLoudness;
    LoudnessMeter inputLoudness;

    // Classic 300 ms VU ballistic average, kept separate from the RMS so the VU meter
    // has the slow, forgiving movement that makes it useful for programme level.
    float vuAverage = 0.0f;
    float inputVuAverage = 0.0f;

    // -----------------------------------------------------------------------
    //  Playback head delay.
    //
    //  A fixed-size circular buffer per channel, sized in prepareToPlay for the
    //  longest time the control can ask for at the highest rate the engine runs
    //  at (250 ms at 8x oversampling of 192 kHz). Allocating it once and never
    //  resizing is what keeps the audio thread free of allocation: the delay time
    //  is a read offset into this buffer, not a change to its size.
    //
    //  The read position is smoothed, so sweeping the DELAY control glides like a
    //  tape head being moved rather than stepping the waveform.
    // -----------------------------------------------------------------------
    juce::AudioBuffer<float> delayBuffer;
    int delayWritePosition = 0;
    int delayBufferLength = 0;
    SampleSmoother delaySamplesSmoothed { sampleClock };
    // LEVEL and feedback are the same control, so one smoother drives both the
    // tap and the amount written back. It used to be two identical smoothers.
    SampleSmoother delayFeedbackSmoothed { sampleClock };

    // PING-PONG is smoothed for the same reason the feedback amount is: it
    // decides how much of the repeat is written into each of the two delay
    // lines, and a step there would be a step in the waveform. It is a genuine
    // crossfade between the two routings, so the echoes move across the image
    // as the control turns rather than jumping sides.
    SampleSmoother pingPongSmoothed { sampleClock };

    // The delay's own feedback path is damped: each repeat loses top end, the way
    // a real second head loses it through the same tape losses the main path has.
    // Without this the repeats stack into a bright metallic ring.
    std::array<float, 2> delayDampState {};
    float delayDampCoefficient = 0.35f;

    // The repeat's tone is a tilt around 2.5 kHz, and LOW CUT is a one-pole
    // high-pass at the head of the repeat path. Both keep per-channel state, and
    // both are neutral-ish at their defaults rather than switching the delay off.
    std::array<float, 2> delayToneLpState {};
    std::array<float, 2> delayHpXState {};
    std::array<float, 2> delayHpYState {};
    // The feedback damper's state is separate from the character stage's damping:
    // TAPE already has its own loss, while MODERN and BBD need this one to keep a
    // long repeat from turning into a bright ring.
    std::array<float, 2> delayFeedbackDampState {};
    float delayToneCurrent = 0.5f;
    float delayFeedbackHpRCurrent = 0.99f;

    // -----------------------------------------------------------------------
    //  Stereo tape offset.
    //
    //  A one-sample-capable fractional delay on one channel, driven by ST OFFSET.
    //  Separate histories keep either side correct when the control changes which
    //  channel is delayed. It is deliberately tiny - a few tens of microseconds -
    //  and it is what makes a tape bounce sit wide instead of merely being equalised wide.
    //
    //  A short linear-interpolating buffer rather than an all-pass: an all-pass
    //  would give the same group delay with less memory but would colour the
    //  phase differently across the band, and the whole point here is that the two
    //  channels differ by TIME, not by filter shape.
    // -----------------------------------------------------------------------
    StereoOffsetBuffer stOffsetBuffer;
    SampleSmoother stOffsetSamplesSmoothed { sampleClock };

    // -----------------------------------------------------------------------
    //  MODELED TRACKS: the head-to-head bleed.
    //
    //  One shared per-channel history per channel, because the bleed is what
    //  this channel's head picks up OUT OF THE OTHER ONE - so each channel needs
    //  to be able to read what the other channel wrote a few samples ago.
    //
    //  The buffer is deliberately tiny: the longest layout's spacing is a few
    //  hundredths of a millisecond, which is a handful of samples even at 8x
    //  oversampling of 192 kHz. A 256-sample ring is generous by two orders of
    //  magnitude, which is the point - it cannot overflow at any supported rate,
    //  so the index maths needs no bounds test beyond the modulo.
    //
    //  The two channels share ONE ring: they write into their own track's slice
    //  and read the other's, which is what makes the bleed symmetric. Two
    //  separate rings would let one side's leak arrive before the other's.
    // -----------------------------------------------------------------------
    static constexpr int tracksBleedBufferLength = 256;
    std::array<std::array<float, tracksBleedBufferLength>, 2> tracksBleedBuffer {};
    int tracksBleedWritePosition = 0;

    // -----------------------------------------------------------------------
    //  Transport state (STOP / PLAY / START), and SPINDOWN.
    //
    //  The capstan itself is `transport` - a TransportRig, documented above this
    //  class - because it is one piece of state that the engine, the panel and a
    //  saved session all have to agree about, and because its gesture is worth
    //  being able to exercise on its own (tests/transport compiles this struct
    //  out of this header and drives it).
    //
    //  What stays here is exactly what the MESSAGE thread touches: the momentary
    //  hold, and the one transition the engine asks the host to follow (START
    //  settling into PLAY, or a spindown released on a stopped machine).
    // -----------------------------------------------------------------------
    TransportRig transport;

    // -----------------------------------------------------------------------
    //  SPINDOWN.
    //
    //  A momentary hold, not a state: while the button is held the machine runs
    //  down like a turntable whose power has been cut, and when it is released
    //  the machine is simply stopped. That is a performance control rather than a
    //  transport setting, which is why it is not a fourth entry in the transport
    //  combo - it acts ON the transport rather than replacing it.
    //
    //  The run-down is deliberately slower than STOP's settle: a platter with
    //  mass does not stop instantly, and the whole point of the effect is the
    //  long tail as it winds down. It multiplies the transport, so a hold on a
    //  running machine runs it down and a hold on a stopped one brings it up
    //  first - either way the platter is what the gesture moves.
    //
    //  `spindownHeld` is written by the editor (message thread) and read by the
    //  engine (audio thread) every block, so it is an atomic. The ramp it feeds
    //  lives in the rig, which is engine-only state.
    // -----------------------------------------------------------------------
    std::atomic<bool> spindownHeld { false };
    std::atomic<bool> transportHostSyncRequested { false };
    std::atomic<int> transportHostSyncState { 1 };

    // -----------------------------------------------------------------------
    //  Output anti-phase prevention.
    //
    //  `antiPhaseProduct` is a slow correlation envelope of the two output
    //  channels' sum and difference: positive when the sides agree, negative when
    //  they oppose. `antiPhaseCorrection` is the 0..1 amount the guard rotates the
    //  pair's mid/side plane by - it is the SINE of the rotation, so it reaches a
    //  quarter turn (full recovery of an inverted pair) at 1 - and it only ever
    //  rises while the correlation is negative. `antiPhaseCoefficient` is its
    //  per-sample pole (see resetSampleRateDependentState).
    //
    //  `antiPhaseAmount` is published for the panel so the user can SEE the guard
    //  working rather than only hearing its absence. It reads 0 whenever the guard
    //  is switched off, which is the one thing the readout cannot say on its own.
    // -----------------------------------------------------------------------
    float antiPhaseProduct = 0.0f;
    float antiPhaseCorrection = 0.0f;
    float antiPhaseCoefficient = 0.0f;
    float antiPhaseProductMagnitude = 1.0e-3f;
    std::atomic<float> antiPhaseAmount { 0.0f };

    //  The rotation itself, per band. It holds both channels' Linkwitz-Riley
    //  crossovers and the six band envelopes, so it is prepared with the engine
    //  rate (see prepareToPlay) and reset with the rest of the per-rate state.
    //  Source/DSP/MultibandPhaseGuard.h has the rule; tests/phase measures it.
    j37dsp::MultibandPhaseGuard antiPhaseGuard;

    // -----------------------------------------------------------------------
    //  Audio -> UI telemetry stream.
    //
    //  Every meter and readout on the panel is a value the audio thread produces
    //  and the editor consumes. They used to be a dozen separate std::atomics,
    //  each published with its own relaxed store and each read with its own
    //  relaxed load - which works, but it means one frame of metering can be read
    //  while it is half updated (a new peak next to last block's RMS), and every
    //  new readout needs another atomic added to the class.
    //
    //  A lock-free SPSC QUEUE fixes both: the audio thread pushes ONE complete
    //  frame of telemetry per block, the editor pops the newest one, so the values
    //  on screen always belong to the same block of audio, and a new readout is a
    //  field on the struct rather than a new member. cameron314/readerwriterqueue
    //  is the library for exactly this; when it is not on the include path the
    //  engine falls back to the plain atomics that were already there, so a build
    //  without the library behaves exactly as before.
    //
    //  The struct and the accessor are PUBLIC (declared above, with the other
    //  getters) so the editor can name the type; the QUEUE and the mirror atomics
    //  are private here, because only this class publishes to them.
    // -----------------------------------------------------------------------
#if J37_HAS_RWQ
    /** The audio-to-UI queue. 32 frames is about a second of metering at 30 Hz
        of UI polling - far more than the editor ever needs, and small enough that
        the whole ring is cache-friendly. The producer never blocks: if the UI has
        not drained it the push simply fails and the frame is dropped, which is
        the correct behaviour for telemetry (an old meter reading is worthless). */
    // mutable: getTelemetry() is const and drains the queue to the newest
    // frame. Draining mutates the queue's internal read cursor but not the
    // machine's state, so the queue is mutable rather than the accessor.
    //
    // The queue's own alignas(8) is what trips C4324 ("structure was padded
    // due to alignment specifier") on every class that holds one. It is the
    // third-party header's choice, not ours - suppressed, not argued with.
    JUCE_BEGIN_IGNORE_WARNINGS_MSVC (4324)
    mutable moodycamel::ReaderWriterQueue<TelemetryFrame, 32> telemetryQueue;
    JUCE_END_IGNORE_WARNINGS_MSVC
#endif

    /** The most recent frame, published by the audio thread. The editor reads it
        through getTelemetry(), which drains the queue when the library is present
        and otherwise reads these fields directly. */
    std::atomic<float> telemetryInputPeakDb { -70.0f };
    std::atomic<float> telemetryOutputPeakDb { -70.0f };
    std::atomic<float> telemetryInputRmsDb { -70.0f };
    std::atomic<float> telemetryOutputRmsDb { -70.0f };
    std::atomic<float> telemetryAntiPhase { 0.0f };
    std::atomic<float> telemetryPlatter { 1.0f };

    // Published for the editor's reels and lamp. Written once per block by the
    // audio thread, read with a relaxed load by the UI, exactly like the other
    // telemetry on this class.
    std::atomic<float> transportRampPublished { 1.0f };
    std::atomic<float> spindownRampPublished { 1.0f };

    // Item 12: the two gains the panel needs to explain a quiet output.
    // Written once per block by the audio thread (compensationGain in
    // processOneSample, limiterGain beside it), read relaxed by the editor.
    std::atomic<float> autoGainDbPublished { 0.0f };
    std::atomic<float> limiterGainPublished { 1.0f };
    std::atomic<float> riderMeasuredDbPublished { -70.0f };
    std::atomic<float> riderGainDbPublished { 0.0f };
    std::atomic<float> limiterModuleGrDbPublished { 0.0f };
    std::atomic<float> limiterModuleOutDbPublished { -70.0f };
    std::atomic<float> clipperModuleClipDbPublished { 0.0f };
    std::atomic<float> clipperModuleInDbPublished { -70.0f };
    std::atomic<float> gateModuleGrDbPublished { 0.0f };
    std::atomic<float> gateModuleInDbPublished { -120.0f };
    std::atomic<int> gateModuleStatePublished { 2 };
    std::atomic<float> stereoCtrlCorrelationPublished { 1.0f };

    // True while the START key is armed against the host (see the arm in
    // TransportRig). Written once per block by the audio thread, beside the
    // request it publishes, and read with a relaxed load by the panel's deck
    // readout. While the engine is bypassed nothing writes it, so it holds the
    // last block's answer - which is the honest UI reading of a machine that is
    // not being run at all.
    std::atomic<bool> transportArmedPublished { false };

    // Noise floor trim, smoothed like every other control-derived gain so moving
    // the NOISE knob cannot step the hiss level.
    SampleSmoother noiseTrimSmoothed { sampleClock, false, false, 1.0f };

    // -----------------------------------------------------------------------
    //  Saturation blend.
    //
    //  One core and one amp voicing per channel. They are NOT shared: both hold
    //  signal-dependent state (the hysteresis memory and the three bias-drift
    //  followers), and running one instance across a stereo pair would make the
    //  right channel's character depend on the left's - crosstalk in the
    //  nonlinearity itself, which is the one place it cannot be tolerated.
    // -----------------------------------------------------------------------
    SaturationCore saturationL;
    SaturationCore saturationR;
    AmpVoicing ampL;
    AmpVoicing ampR;
    std::array<mibox::SaturationModuleStage, mibox::saturationFlavorCount> satStages {
        mibox::SaturationModuleStage (mibox::SaturationFlavor::valve),
        mibox::SaturationModuleStage (mibox::SaturationFlavor::pentode),
        mibox::SaturationModuleStage (mibox::SaturationFlavor::triode),
        mibox::SaturationModuleStage (mibox::SaturationFlavor::transistor),
        mibox::SaturationModuleStage (mibox::SaturationFlavor::transformer),
        mibox::SaturationModuleStage (mibox::SaturationFlavor::fold),
        mibox::SaturationModuleStage (mibox::SaturationFlavor::glass),
        mibox::SaturationModuleStage (mibox::SaturationFlavor::digital)
    };

    // ST LINK, ramped like every other control-derived coefficient: it scales the
    // gain difference between the linked and unlinked paths, and a step there is a
    // step in the waveform.
    SampleSmoother stLinkSmoothed { sampleClock, false, false, 1.0f };

    // -----------------------------------------------------------------------
    //  Tempo sync.
    //
    //  The host's tempo, read from the playhead once per block and cached here.
    //  It is NOT an atomic: it is written and read on the audio thread only, and
    //  the editor has no business seeing it - the panel shows the resulting note
    //  value, which is a parameter, not the tempo.
    //
    //  `hostTempoValid` records whether the host actually supplied a tempo this
    //  block. A host that offers no playhead, or one that is stopped and reports
    //  nothing, leaves the previous value in place rather than resetting to zero:
    //  falling back to 120 would make the delay jump every time the transport
    //  stopped, which is worse than holding the last known tempo.
    // -----------------------------------------------------------------------
    std::atomic<double> hostTempoBpm { 120.0 };
    std::atomic<bool> hostTempoValid { false };

    // The amp controls. PRESENCE and CABINET are coefficients rather than gains,
    // so they are smoothed for the same reason every other pole is: a stepped
    // pole is a discontinuity in the waveform.
    SampleSmoother sagSmoothed { sampleClock };
    SampleSmoother presenceSmoothed { sampleClock, false, false, 0.5f };
    SampleSmoother cabinetSmoothed { sampleClock };
    SampleSmoother ampBiasSmoothed { sampleClock, false, false, 0.5f };

    // Cabinet coefficients, built once per block from the rate. Two poles for the
    // roll-off and one for the resonance, so three numbers.
    float cabinetLowCoefficient = 0.5f;
    float cabinetPeakCoefficient = 0.02f;
    float presenceCoefficient = 0.5f;

    // -----------------------------------------------------------------------
    //  Block-rate envelope coefficients.
    //
    //  The SAG pair was rebuilt inside the per-sample loop, which cost two std::exp
    //  per sample per channel for values that cannot change within a block - both
    //  are functions of the sample rate alone. They are built next to the other
    //  block-rate coefficients in processTapeEngine and read as plain floats in the
    //  loop. The safety limiter's four moved with the stage: its header holds them
    //  now, and its own comment says why the catch/release asymmetry matters.
    // -----------------------------------------------------------------------
    float sagAttackCoefficient = 0.0f;
    float sagReleaseCoefficient = 0.0f;

    // -----------------------------------------------------------------------
    //  Preamp and distortion - the two gain stages in front of the machine.
    //  One per channel, because both carry signal-dependent bias state.
    // -----------------------------------------------------------------------
    InputStage inputStageL;
    InputStage inputStageR;

    SampleSmoother preampSmoothed { sampleClock };
    SampleSmoother distortionSmoothed { sampleClock };

    // -----------------------------------------------------------------------
    //  The DI box.
    //
    //  Three smoothed controls (engagement, load and transformer) and one
    //  block-rate value (the pad, which is a choice rather than a sweep and so
    //  needs no ramp). The three coefficients and the hum increment are built
    //  per block from the engine rate, like every other rate-dependent value.
    // -----------------------------------------------------------------------
    SampleSmoother diSmoothed { sampleClock };
    SampleSmoother diLoadSmoothed { sampleClock };
    SampleSmoother diTransformerSmoothed { sampleClock };
    float diPadDb = 0.0f;
    float diLoadCoefficient = 0.5f;
    float diTransformerCoefficient = 0.1f;
    float diHumIncrement = 0.0f;

    // The preamp's input-transformer low-cut, built once per block from the rate.
    float preampLowCutCoefficient = 0.5f;

    // -----------------------------------------------------------------------
    //  Tape condition: FLUX, WEAR and MECHANICS.
    // -----------------------------------------------------------------------
    TapeCondition tapeConditionL;
    TapeCondition tapeConditionR;

    SampleSmoother fluxSmoothed { sampleClock, false, false, 0.5f };
    SampleSmoother wearSmoothed { sampleClock };
    SampleSmoother mechanicsSmoothed { sampleClock };

    // The FLUX shelf and the WEAR loss, built once per block. Two frequencies
    // because the two mechanisms sit in different places: flux is a low shelf,
    // wear is a top-end loss.
    float fluxShelfCoefficient = 0.5f;
    float wearLossCoefficient = 0.5f;

    // The WEAR contact noise, folded into the wow/flutter modulation as an extra
    // slow irregularity. Kept separate from the MECHANICS drift because they are
    // different mechanisms: one is the medium, the other is the transport.
    float wearModulation = 0.0f;

    // -----------------------------------------------------------------------
    //  Reverb - one instance, two channels inside it. It is placed after the
    //  machine, so it is a single stereo processor rather than two mono ones,
    //  and it takes the frame rather than a channel: Dattorro's network is fed
    //  one signal and its width comes from the taps.
    // -----------------------------------------------------------------------
    std::array<DattorroRoom, oversamplingFactorCount> reverbs;

    DattorroRoom& activeReverb() noexcept
    {
        return reverbs[oversamplingSlot (currentOversampling)];
    }
    SampleSmoother reverbMixSmoothed { sampleClock };
    SampleSmoother reverbSizeSmoothed { sampleClock, false, false, 0.4f };

    // -----------------------------------------------------------------------
    //  Vinyl stage. One per channel, because the crackle and the rumble are
    //  uncorrelated between the two sides - sharing a generator would make the
    //  ticks appear in the centre of the image instead of on the surface.
    // -----------------------------------------------------------------------
    VinylStage vinylL;
    VinylStage vinylR;

    // -----------------------------------------------------------------------
    //  The user's noise print: the WAV file behind Source/DSP/NoiseLoader.h,
    //  decoded on its own thread and read by the two stages above through one
    //  atomic pointer per block. Nothing here is read or written on the audio
    //  thread except that pointer load.
    // -----------------------------------------------------------------------
    j37dsp::NoiseLoader noiseLoader;

    // -----------------------------------------------------------------------
    //  The two equalisers.
    //
    SampleSmoother vinylSmoothed { sampleClock };
    SampleSmoother noiseLvlSmoothed { sampleClock, false, false, 1.0f };
    SampleSmoother vinylCrackleSmoothed { sampleClock, false, false, 0.5f };
    SampleSmoother vinylRumbleSmoothed { sampleClock, false, false, 0.35f };

    float vinylRumbleCoefficient = 0.5f;
    float vinylWarmthCoefficient = 0.5f;

    // -----------------------------------------------------------------------
    //  Delay character (TAPE / BBD / MODERN) and the mode switches.
    //
    //  `delayTypeCached` mirrors the choice parameter so the per-sample loop can
    //  branch on an int rather than reading an atomic; `modernMode` and
    //  `lofiMode` are the two machine-voicing switches, read once per block.
    // -----------------------------------------------------------------------
    int delayTypeCached = 0;

    // The five type switches, cached per block for the same reason the delay's is:
    // the per-sample work below must branch on a register, not on an atomic. The
    // vinyl type also drives the per-block voice fields on the VinylStages, which
    // are written once here and only read in the loop.
    int valveTypeCached = 0;
    int pentodeTypeCached = 0;
    int triodeTypeCached = 0;
    int transistorTypeCached = 0;
    int transformerTypeCached = 0;
    int digitalTypeCached = 0;
    int vinylTypeCached = 0;
    bool modernMode = false;
    bool lofiMode = false;

    // The BBD delay's clock noise and its bandwidth state, per channel.
    // The BBD's clock-noise generator, per channel. A uint32_t LCG state like
    // `noiseState` and `vinylNoiseState` - it is an integer recurrence, not a
    // level, so float was simply the wrong type for it.
    std::uint32_t bbdNoiseStateL = 0x85ebca6bu;
    std::uint32_t bbdNoiseStateR = 0xc2b2ae35u;
    float bbdLowL = 0.0f;
    float bbdLowR = 0.0f;

    // The BBD's bandwidth coefficient, refreshed on a stride rather than per sample.
    // It has to follow the smoothed delay time, so it cannot be a block-rate constant
    // - but it does not need an std::exp per sample either. See the use site.
    float bbdLowCoefficient = 0.5f;
    int bbdCoefficientCountdown = 1;
    static constexpr int bbdCoefficientStride = 32;

    // The LO-FI mode's quantisation and bandwidth state, per channel. Its clock
    // produces one capture decision per frame for both channels.
    float lofiLowL = 0.0f;
    float lofiLowR = 0.0f;
    float lofiHoldL = 0.0f;
    float lofiHoldR = 0.0f;
    LofiHoldClock loFiHoldClock;

    // The LO-FI band limit and its sample-and-hold length, built once per block
    // from the rate so the mode sounds the same at 44.1 and 192 kHz.
    float lofiLowCoefficient = 0.5f;
    int lofiHoldSamples = 4;

    // The MODERN mode's voicing offsets, applied to the block-rate coefficients
    // rather than to the signal: a modern deck's head losses are further out of
    // the audio band and its floor is lower, so it is the COEFFICIENTS that move.
    float modernHeadGapScale = 1.0f;
    float modernHissScale = 1.0f;
    float modernHysteresisScale = 1.0f;

    // A second, independent noise generator for the vinyl stage. It is separate
    // from `noiseState` so that turning VINYL on cannot change the tape hiss
    // stream - the two are different sources and must stay uncorrelated.
    std::uint32_t vinylNoiseState = 0x9e3779b9u;

    // -----------------------------------------------------------------------
    //  Transient shaper - one per channel, because it carries envelope state.
    //
    //  It runs on the finished signal, after the tape nonlinearity, so what it
    //  shapes is the machine's output rather than something fed back into the
    //  curve. The three controls ramp like every other gain so dragging one
    //  cannot step the waveform, and the two detector poles are block-rate
    //  constants built from the engine rate.
    // -----------------------------------------------------------------------
    TransientShaper transientL;
    TransientShaper transientR;

    // -----------------------------------------------------------------------
    //  The creative effects rack, and the multiband compressor.
    //
    //  The rack runs per sample, between the transient shaper and the
    //  compressor, at the ENGINE rate - inside the oversampled region, which is
    //  what gives the nonlinear stages their headroom. The compressor is not
    //  part of it: it is the COMP page, it replaces the single-band stage that
    //  used to sit at the same point, and the signal path calls it directly with
    //  the settings the six existing COMP controls produce.
    // -----------------------------------------------------------------------
    std::array<std::unique_ptr<j37dsp::FxRack>, oversamplingFactorCount> fxRacks;

    j37dsp::FxRack& activeFxRack() noexcept
    {
        return *fxRacks[oversamplingSlot (currentOversampling)];
    }
    j37dsp::FxTargets fxTargets;

    SampleSmoother transientAttackSmoothed { sampleClock };
    SampleSmoother transientSustainSmoothed { sampleClock };
    SampleSmoother transientMixSmoothed { sampleClock, false, false, 0.0f };
    // The detector's two time constants, smoothed in milliseconds so a sweep
    // cannot step the poles mid-block. Seeded at the shipping defaults.
    SampleSmoother transientAttackTimeSmoothed { sampleClock, false, false, 2.0f };
    SampleSmoother transientReleaseTimeSmoothed { sampleClock, false, false, 120.0f };

    // The two envelope-detector poles and the applied-gain smoother, rebuilt
    // per block from the engine rate and the smoothed attack/release times.
    // The fast pole is the transient window (2 ms by default) and the slow one
    // is the release reference (120 ms by default): the gap between them is
    // what makes an edge read as an edge rather than as programme.
    float transientFastCoefficient = 0.0f;
    float transientSlowCoefficient = 0.0f;
    float transientGainCoefficient = 0.0f;

    // -----------------------------------------------------------------------
    //  Neural stage - one instance per channel, one model pointer shared because
    //  the MODEL is read-only at run time and the model object itself holds no
    //  per-channel state.
    //
    //  The per-channel state lives in NeuralStage itself (the input frame and the
    //  recurrent hidden state), so the two channels need two instances; but the
    //  loaded model is the same object, and sharing it is both correct and the
    //  point - it is data, not a voice.
    //
    //  `neuralModel` is owned here (public, so the editor can install one from a
    //  file) and the two stages below borrow it. `neuralMixSmoothed` is the
    //  wet/dry ramp.
    // -----------------------------------------------------------------------
    NeuralStage neuralL;
    NeuralStage neuralR;
    SampleSmoother neuralMixSmoothed { sampleClock, false, false, 0.0f };

    std::array<j37dsp::RiderProcessor, oversamplingFactorCount> riderProcessors;
    j37dsp::RiderProcessor& activeRiderProcessor() noexcept
    {
        return riderProcessors[oversamplingSlot (currentOversampling)];
    }

    std::array<j37dsp::LimiterProcessor, oversamplingFactorCount> limiterProcessors;
    j37dsp::LimiterProcessor& activeLimiterProcessor() noexcept
    {
        return limiterProcessors[oversamplingSlot (currentOversampling)];
    }

    std::array<j37dsp::ClipperProcessor, oversamplingFactorCount> clipperProcessors;
    j37dsp::ClipperProcessor& activeClipperProcessor() noexcept
    {
        return clipperProcessors[oversamplingSlot (currentOversampling)];
    }

    std::array<j37dsp::GateProcessor, oversamplingFactorCount> gateProcessors;
    j37dsp::GateProcessor& activeGateProcessor() noexcept
    {
        return gateProcessors[oversamplingSlot (currentOversampling)];
    }

    std::array<j37dsp::UtilityProcessor, oversamplingFactorCount> utilityProcessors;
    j37dsp::UtilityProcessor& activeUtilityProcessor() noexcept
    {
        return utilityProcessors[oversamplingSlot (currentOversampling)];
    }

    std::array<j37dsp::StereoControl, oversamplingFactorCount> stereoControlProcessors;
    j37dsp::StereoControl& activeStereoControlProcessor() noexcept
    {
        return stereoControlProcessors[oversamplingSlot (currentOversampling)];
    }

    std::array<j37dsp::DitherProcessor, oversamplingFactorCount> ditherProcessors;
    j37dsp::DitherProcessor& activeDitherProcessor() noexcept
    {
        return ditherProcessors[oversamplingSlot (currentOversampling)];
    }

    j37dsp::MasteringMeter masteringMeter;

    //  The rate the loaded model was trained at, and the rate the engine runs at.
    //  Atomics because either can be set from either thread - a model is loaded on
    //  the message thread, and the oversampling factor that moves the engine's
    //  rate is switched from the audio thread when its host parameter changes -
    //  and both are pushed to the stages by updateNeuralSampleRates(), which the
    //  stages then latch on the audio thread.
    std::atomic<double> neuralModelRate { 0.0 };
    // Seeded at the rate a session that has not been prepared yet is assumed to be
    // at, rather than at zero: the panel compares this against a loaded model's own
    // rate to decide whether to say anything, and a zero here would make every
    // model look like it was being converted until the first prepare.
    std::atomic<double> neuralEngineRate { 48000.0 };

    /** Hands the two rates to both neural stages. Called from the three places
        either number can have changed: a model load, prepareToPlay, and a change
        of oversampling factor. */
    void updateNeuralSampleRates();

    //  The IR cabinet stage: one convolution per channel against a user-loaded
    //  impulse response, blended by IR MIX (ir_mix) exactly the way NEURAL
    //  blends the model. The convolutions run on the FINISHED block after the
    //  per-sample loop, beside the reverb and the vinyl - the engine's own
    //  note there explains why a stage with a tail cannot live in that loop.
    std::array<IrStage, oversamplingFactorCount> irStages;
    SampleSmoother irMixSmoothed { sampleClock, false, false, 0.0f };

    IrStage& activeIrStage() noexcept
    {
        return irStages[oversamplingSlot (currentOversampling)];
    }

    //  The repitch stage: the one place the transport's speed changes the PITCH
    //  rather than the level. Prepared at the ENGINE rate, advanced once per
    //  frame; see the stage's own note above for what it does and why it is
    //  bounded the way it is.
    std::array<RepitchStage, oversamplingFactorCount> repitchStages;

    RepitchStage& activeRepitchStage() noexcept
    {
        return repitchStages[oversamplingSlot (currentOversampling)];
    }

    //  The reason the last file load failed, so the picker can say WHAT was
    //  wrong with the file instead of only that something was. Message thread
    //  only; see the accessor above for why no guard is needed.
    juce::String lastLoadErrorMessage;

    //  The engine's own explanation of that reason, for the readout's tooltip.
    juce::String lastLoadDetailMessage;

    //  The names the readouts print, owned here rather than by the editor - see
    //  the accessors above.
    juce::String loadedNeuralName;
    juce::String loadedIrName;

    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FirstAudioProcessor)
};

namespace mibox
{
    using MixBoxProcessor = ::FirstAudioProcessor;
    using EngineBlockContext = ::FirstAudioProcessor::EngineBlockContext;
}
