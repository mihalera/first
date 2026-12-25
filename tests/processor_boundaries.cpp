// Processor-level boundary checks against the real MiBoX processor and signal path.
#include "PluginProcessor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

namespace {
constexpr float guardValue = 12345.0f;

//  A guard sample is written as 12345.0f and has to come back untouched, so
//  the comparison is exact by construction. Comparing the representation says
//  that, and keeps -Wfloat-equal off a line that is doing precisely what it
//  warns about.
bool isGuard(float value) { return std::memcmp(&value, &guardValue, sizeof(value)) == 0; }

bool processGuardedBlock(FirstAudioProcessor &processor,
                         juce::MidiBuffer &midi,
                         int samples,
                         double sampleRate) {
    constexpr int guardSamples = 4;
    std::array<std::vector<float>, 2> storage{
        std::vector<float>(static_cast<std::size_t>(samples + 2 * guardSamples), guardValue),
        std::vector<float>(static_cast<std::size_t>(samples + 2 * guardSamples), guardValue)};
    std::array<float *, 2> channels{storage[0].data() + guardSamples,
                                    storage[1].data() + guardSamples};

    for (int sample = 0; sample < samples; ++sample) {
        const auto phase = juce::MathConstants<float>::twoPi * 440.0f * static_cast<float>(sample) /
                           static_cast<float>(sampleRate);
        channels[0][sample] = 0.2f * std::sin(phase);
        channels[1][sample] = 0.15f * std::cos(phase);
    }

    juce::AudioBuffer<float> buffer(channels.data(), 2, samples);
    processor.processBlock(buffer, midi);

    for (int channel = 0; channel < 2; ++channel) {
        for (int sample = 0; sample < samples; ++sample)
            if (!std::isfinite(channels[static_cast<std::size_t>(channel)][sample]))
                return false;

        for (int sample = 0; sample < guardSamples; ++sample) {
            if (!isGuard(storage[static_cast<std::size_t>(channel)]
                                [static_cast<std::size_t>(sample)]) ||
                !isGuard(storage[static_cast<std::size_t>(channel)]
                                [static_cast<std::size_t>(guardSamples + samples + sample)]))
                return false;
        }
    }

    return buffer.getNumChannels() == 2 && buffer.getNumSamples() == samples;
}

bool processEmptyBlock(FirstAudioProcessor &processor, juce::MidiBuffer &midi) {
    juce::AudioBuffer<float> empty(2, 0);
    processor.processBlock(empty, midi);
    return empty.getNumChannels() == 2 && empty.getNumSamples() == 0;
}

bool setParameter(FirstAudioProcessor &processor, const char *id, float value) {
    auto *parameter = processor.parameters.getParameter(id);
    if (parameter == nullptr)
        return false;

    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    return true;
}

bool parameterEquals(FirstAudioProcessor &processor, const char *id, float expected) {
    const auto *value = processor.parameters.getRawParameterValue(id);
    return value != nullptr && std::abs(value->load() - expected) < 1.0e-4f;
}

bool processRestoredBypass(FirstAudioProcessor &processor) {
    constexpr std::size_t sampleCount = 16;
    std::array<float, sampleCount> expectedLeft{};
    std::array<float, sampleCount> expectedRight{};
    juce::AudioBuffer<float> buffer(2, static_cast<int>(sampleCount));

    for (std::size_t sample = 0; sample < sampleCount; ++sample) {
        const auto value = static_cast<float>(sample) * 0.03125f - 0.25f;
        expectedLeft[sample] = value;
        expectedRight[sample] = -value;
        buffer.setSample(0, static_cast<int>(sample), expectedLeft[sample]);
        buffer.setSample(1, static_cast<int>(sample), expectedRight[sample]);
    }

    juce::MidiBuffer midi;
    processor.processBlock(buffer, midi);
    return std::memcmp(buffer.getReadPointer(0), expectedLeft.data(), sizeof(expectedLeft)) == 0 &&
           std::memcmp(buffer.getReadPointer(1), expectedRight.data(), sizeof(expectedRight)) == 0;
}

bool checkStateAcrossLifecycle() {
    auto saved = std::make_unique<FirstAudioProcessor>();
    if (!setParameter(*saved, "mix", 37.0f) || !setParameter(*saved, "bypass", 1.0f))
        return false;

    juce::MemoryBlock state;
    saved->getStateInformation(state);
    if (state.getSize() == 0)
        return false;

    auto restored = std::make_unique<FirstAudioProcessor>();
    restored->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    if (!parameterEquals(*restored, "mix", 37.0f) || !parameterEquals(*restored, "bypass", 1.0f))
        return false;

    // A restored host state must remain effective when the processor prepares,
    // releases, and prepares again at a new sample rate.
    restored->prepareToPlay(48000.0, 127);
    const auto firstRunPassed = processRestoredBypass(*restored);
    restored->releaseResources();

    restored->prepareToPlay(96000.0, 263);
    const auto secondRunPassed = processRestoredBypass(*restored);
    restored->releaseResources();

    return firstRunPassed && secondRunPassed && parameterEquals(*restored, "mix", 37.0f) &&
           parameterEquals(*restored, "bypass", 1.0f);
}
} // namespace

//  OVERSAMPLING is a host parameter and AUTOTUNE is a host parameter, so the
//  two can move in any order - including while a note is playing. A factor
//  change selects a different engine slot, and the alignment delay that slot
//  owns used to start empty: the corrector was handed a detector window of
//  zeros and the plugin went silent for 33-37 ms (measured through processBlock)
//  on material that never stopped. The new slot's ring is now primed from the
//  old one's history, so the switch may click with the oversampler's own filter
//  flush (it does, with AUTOTUNE off as well) but it must not MUTE.
struct ToneRenderer {
    std::unique_ptr<FirstAudioProcessor> processorPtr = std::make_unique<FirstAudioProcessor>();
    FirstAudioProcessor& processor = *processorPtr;
    juce::MidiBuffer midi;
    std::vector<float> rendered;
    double phase = 0.0;
    double rate = 48000.0;

    void render(int samples) {
        juce::AudioBuffer<float> buffer(2, samples);

        for (int n = 0; n < samples; ++n) {
            phase += juce::MathConstants<double>::twoPi * 440.0 / rate;
            const auto value = static_cast<float>(0.2 * std::sin(phase));
            buffer.setSample(0, n, value);
            buffer.setSample(1, n, value);
        }

        processor.processBlock(buffer, midi);
        rendered.insert(rendered.end(), buffer.getReadPointer(0),
                        buffer.getReadPointer(0) + samples);
    }
};

/** The longest run of samples below -80 dBFS from `from` on. `finite` reports
    whether every sample in the window was a number at all. */
int longestSilentRun(const std::vector<float>& signal, std::size_t from, bool& finite) {
    int run = 0;
    int longest = 0;

    for (std::size_t n = from; n < signal.size(); ++n) {
        if (!std::isfinite(signal[n])) {
            finite = false;
            return longest;
        }

        run = std::abs(signal[n]) < 1.0e-4f ? run + 1 : 0;
        longest = std::max(longest, run);
    }

    return longest;
}

/** Peak-to-peak pitch excursion in cents, from upward zero crossings. */
double excursionCents(const std::vector<float> &signal, double sampleRate, std::size_t skip) {
    std::vector<double> values;
    double previous = 0.0;
    double lastCross = -1.0;

    for (std::size_t i = 1; i < signal.size(); ++i) {
        const auto now = static_cast<double>(signal[i]);

        if (previous < 0.0 && now >= 0.0) {
            const auto cross = static_cast<double>(i - 1) + (-previous / (now - previous));

            if (lastCross >= 0.0 && i > skip) {
                const auto delta = (cross - lastCross) / sampleRate;
                if (delta > 0.0)
                    values.push_back(1200.0 * std::log2(1.0 / delta / 440.0));
            }

            lastCross = cross;
        }

        previous = now;
    }

    if (values.size() < 16)
        return -1.0;

    std::sort(values.begin(), values.end());
    const auto at = [&](double p) {
        return values[std::min(values.size() - 1,
                               static_cast<std::size_t>(p * static_cast<double>(values.size() - 1)))];
    };
    return at(0.98) - at(0.02);
}

/** A +-30 cent 5.5 Hz vibrato on a 440 Hz sine, through the real processBlock with
    TUNE AMOUNT up or down, and the excursion that comes out. */
double vibratoExcursion(double sampleRate, float amount) {
    constexpr int block = 512;
    auto processorPtr = std::make_unique<FirstAudioProcessor>();
    auto& processor = *processorPtr;
    juce::MidiBuffer midi;
    processor.setPlayConfigDetails(2, 2, sampleRate, block);
    processor.prepareToPlay(sampleRate, block);

    setParameter(processor, "bypass", 0.0f);
    setParameter(processor, "mix", 100.0f);
    setParameter(processor, "autotune_amount", amount);
    setParameter(processor, "autotune_gate", 30.0f);
    setParameter(processor, "autotune_tolerance", 0.0f);
    setParameter(processor, "autotune_speed", 100.0f);

    const auto total = static_cast<int>(2.5 * sampleRate);
    std::vector<float> rendered;
    rendered.reserve(static_cast<std::size_t>(total));

    double lfo = 0.0;
    double phase = 0.0;

    for (int start = 0; start < total; start += block) {
        const auto count = std::min(block, total - start);
        juce::AudioBuffer<float> buffer(2, count);

        for (int i = 0; i < count; ++i) {
            lfo += juce::MathConstants<double>::twoPi * 5.5 / sampleRate;
            const auto hz = 440.0 * std::pow(2.0, 30.0 * std::sin(lfo) / 1200.0);
            phase += juce::MathConstants<double>::twoPi * hz / sampleRate;
            const auto value = static_cast<float>(0.25 * std::sin(phase));
            buffer.setSample(0, i, value);
            buffer.setSample(1, i, value);
        }

        processor.processBlock(buffer, midi);
        rendered.insert(rendered.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + count);
    }

    return excursionCents(rendered, sampleRate, static_cast<std::size_t>(sampleRate));
}

/** The vibration of a note must come out SMALLER than it went in, at every session
    rate - not only at the ones whose analysis rate happens to line up.

    The stage delays the audio it corrects by the detector's group delay so the ratio
    lands on the samples the reading was taken from. That delay was 25 % shorter than
    the lag the detector actually has (384 analysis frames against a measured 497),
    so the ratio landed on audio the reading had already left - and a +-30 cent 5.5 Hz
    vibrato came out 61.7 cents peak to peak at 44.1 kHz (no reduction at all, the
    input's own excursion) while 48 kHz read 45.4 by luck of where its analysis rate
    put the mismatch. With the delay matched to the measured lag: 49.6 and 26.9.

    The next rate-dependent defect was the detector's own WINDOW: 512 analysis
    frames and a 256-frame refresh is 42.7 ms and 21.3 ms only at the 12 kHz
    target. At 44.1 kHz the decimation lands at 11025 Hz, so the same frame counts
    were a 46.4 ms window and a 23.2 ms refresh, and at 88.2 kHz (12600 Hz) a
    40.6 ms window and a 20.3 ms refresh - and those two are exactly the rates
    that read worse than the rest. Stating both in seconds makes the geometry
    rate-independent: the same test reads 35.6 at 44.1 kHz and 19.3 at 88.2 kHz
    against 49.4 and 33.2, with 48, 96 and 192 unchanged because those analyse at
    exactly 12 kHz. The threshold below is 0.75 of the free excursion rather than
    0.9, so the frames-based geometry (49.4 at 44.1 kHz, 0.83) fails this check.
*/
bool checkVibratoIsCorrectedAtEverySessionRate() {
    for (const auto sampleRate : {44100.0, 48000.0, 88200.0, 96000.0, 192000.0}) {
        const auto free = vibratoExcursion(sampleRate, 0.0f);
        const auto engaged = vibratoExcursion(sampleRate, 100.0f);

        std::cout << "  " << static_cast<int>(sampleRate) << " Hz: a +-30 cent 5.5 Hz vibrato "
                  << free << " ct free, " << engaged << " ct with TUNE AMOUNT at 100 %\n";

        if (!(free > 40.0 && engaged > 0.0 && engaged < free * 0.75)) {
            std::cerr << "the engaged corrector did not reduce the vibrato at "
                      << static_cast<int>(sampleRate) << " Hz\n";
            return false;
        }
    }

    return true;
}

bool checkSwitchWhileEngagedKeepsTheStageFed() {
    constexpr int block = 512;

    ToneRenderer rig;
    rig.processor.setPlayConfigDetails(2, 2, rig.rate, block);
    rig.processor.prepareToPlay(rig.rate, block);

    if (!setParameter(rig.processor, "bypass", 0.0f) ||
        !setParameter(rig.processor, "mix", 100.0f) ||
        !setParameter(rig.processor, "autotune_amount", 100.0f) ||
        !setParameter(rig.processor, "autotune_gate", 30.0f) ||
        !setParameter(rig.processor, "autotune_tolerance", 0.0f) ||
        !setParameter(rig.processor, "autotune_speed", 100.0f))
        return false;

    // Settle: the stage's own delay is real, so the first block's worth of output
    // is the line filling up, which is not what this check is about.
    for (int b = 0; b < 40; ++b)
        rig.render(block);

    const auto settled = rig.rendered.size();

    for (const auto factor : {1.0f, 2.0f, 3.0f}) {
        if (!setParameter(rig.processor, "oversampling", factor))
            return false;

        for (int b = 0; b < 40; ++b)
            rig.render(block);
    }

    bool finite = true;
    const auto longestSilence = longestSilentRun(rig.rendered, settled, finite);

    // The old slot left an empty 1536-frame ring; a mute of one host block or
    // more is the defect coming back.
    if (!finite || longestSilence >= block) {
        std::cerr << "oversampling switch muted the engaged corrector for " << longestSilence
                  << " frames\n";
        return false;
    }

    return true;
}

bool checkProcessBlockBypassedAndCorruptState() {
    auto processorPtr = std::make_unique<FirstAudioProcessor>();
    auto& processor = *processorPtr;
    processor.prepareToPlay(48000.0, 256);

    if (!setParameter(processor, "mix", 42.0f))
        return false;

    // Corrupt / malformed binary state must leave existing state untouched.
    const char garbage[] = "not-a-valid-juce-xml-state-blob";
    processor.setStateInformation(garbage, static_cast<int>(sizeof(garbage)));
    if (!parameterEquals(processor, "mix", 42.0f)) {
        std::cerr << "corrupt setStateInformation modified existing mix parameter\n";
        return false;
    }

    // Valid XML with wrong ValueTree root tag must also be rejected cleanly.
    const juce::String wrongRoot = "<WRONG_ROOT foo=\"bar\"/>";
    juce::MemoryBlock wrongBlob;
    juce::AudioProcessor::copyXmlToBinary(*juce::parseXML(wrongRoot), wrongBlob);
    processor.setStateInformation(wrongBlob.getData(), static_cast<int>(wrongBlob.getSize()));
    if (!parameterEquals(processor, "mix", 42.0f)) {
        std::cerr << "wrong-root setStateInformation modified existing mix parameter\n";
        return false;
    }

    // processBlockBypassed() must pass audio through bit-exact.
    constexpr int frames = 64;
    juce::AudioBuffer<float> buffer(2, frames);
    juce::AudioBuffer<float> expected(2, frames);
    for (int i = 0; i < frames; ++i) {
        const float l = static_cast<float>(i) * 0.01f - 0.3f;
        const float r = -l * 0.5f;
        buffer.setSample(0, i, l);
        buffer.setSample(1, i, r);
        expected.setSample(0, i, l);
        expected.setSample(1, i, r);
    }
    juce::MidiBuffer midi;
    processor.processBlockBypassed(buffer, midi);
    if (std::memcmp(buffer.getReadPointer(0), expected.getReadPointer(0),
                    sizeof(float) * frames) != 0 ||
        std::memcmp(buffer.getReadPointer(1), expected.getReadPointer(1),
                    sizeof(float) * frames) != 0) {
        std::cerr << "processBlockBypassed altered audio\n";
        return false;
    }

    // Dynamic getTailLengthSeconds(): 0.0 when bypassed, positive when active.
    if (!setParameter(processor, "bypass", 1.0f) || std::abs(processor.getTailLengthSeconds()) > 1e-12) {
        std::cerr << "getTailLengthSeconds did not return 0.0 while bypassed\n";
        return false;
    }
    if (!setParameter(processor, "bypass", 0.0f) || processor.getTailLengthSeconds() <= 0.0) {
        std::cerr << "getTailLengthSeconds did not return positive tail while active\n";
        return false;
    }

    // Offline render (isNonRealtime) synchronous flush without throwing/allocating.
    processor.setNonRealtime(true);
    processor.processBlock(buffer, midi);
    processor.setNonRealtime(false);

    return true;
}

int main() {
    auto processorPtr = std::make_unique<FirstAudioProcessor>();
    auto& processor = *processorPtr;
    juce::MidiBuffer midi;

    // Cover a zero-frame callback and non-power-of-two sizes with sentinels around
    // externally owned channel memory to detect writes past either end.
    processor.prepareToPlay(48000.0, 509);
    if (!processEmptyBlock(processor, midi)) {
        std::cerr << "zero-frame processBlock changed buffer dimensions\n";
        return 1;
    }

    for (const auto samples : {1, 257, 509}) {
        if (!processGuardedBlock(processor, midi, samples, 48000.0)) {
            std::cerr << "invalid output or buffer-boundary write at 48 kHz, block " << samples
                      << '\n';
            return 1;
        }
    }

    // Hosts renegotiate via prepareToPlay between callbacks. Re-prepare at a new
    // rate, then render blocks of both the old and a different prime size.
    processor.prepareToPlay(96000.0, 263);
    for (const auto samples : {1, 263}) {
        if (!processGuardedBlock(processor, midi, samples, 96000.0)) {
            std::cerr << "invalid output or buffer-boundary write at 96 kHz, block " << samples
                      << '\n';
            return 1;
        }
    }
    processor.releaseResources();

    // Preparation and teardown without a single audio callback is a valid host
    // lifecycle and must not depend on processing having initialized state.
    auto neverPlayedPtr = std::make_unique<FirstAudioProcessor>();
    auto& neverPlayed = *neverPlayedPtr;
    neverPlayed.prepareToPlay(44100.0, 127);
    neverPlayed.releaseResources();

    if (!checkStateAcrossLifecycle()) {
        std::cerr << "restored parameter state was lost or ineffective across prepare/release\n";
        return 1;
    }

    if (!checkProcessBlockBypassedAndCorruptState()) {
        std::cerr << "processBlockBypassed, corrupt state, tail length, or offline flush check failed\n";
        return 1;
    }

    if (!checkVibratoIsCorrectedAtEverySessionRate()) {
        std::cerr << "vibrato is not corrected at every session rate\n";
        return 1;
    }

    if (!checkSwitchWhileEngagedKeepsTheStageFed()) {
        std::cerr << "an OVERSAMPLING switch while AUTOTUNE is engaged did not keep the stage fed\n";
        return 1;
    }

    std::cout << "processor boundaries: empty, 1/257/509-frame blocks, 48->96 kHz, "
                 "prepare/release without playback, restored state across lifecycle, an "
                 "OVERSAMPLING switch under an engaged AUTOTUNE, and a vibrato corrected at "
                 "every session rate passed\n";
    return 0;
}
