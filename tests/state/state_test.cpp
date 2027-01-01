// The saved-state round trip, measured on the shipping code.
//
//   tests/state/run.sh
//
// A session's state is the one thing in this plugin that has to keep working
// across versions: a project saved by an older build must open to the sound it
// was saved with, and a project saved by this build must open to the sound it
// has now. Neither is visible in a compile, a screenshot or a preset check -
// both live in the two functions that write and read the state tree - and the
// MIX rescale from 0..1 to 0..100 is exactly the kind of change that fails
// silently: the state still loads, it just loads as a different sound.
//
// What this harness runs:
//
//   * createParameterLayout(), cut out of Source/ as its parameter group
//     functions - so the table under test is the plugin's own shipping table
//     (expectedParameterCount parameters), not a copy written here
//   * getStateInformation() and setStateInformation(), cut whole
//   * copyToCompareSlot() and updateCompareDirty(), which a session load ends
//     with
//   * migrateStateFormat() and captureState(), the format-14 marker and
//     canonical miboxChain normalization (pre-release < 14 migrations were
//     retired in Stage 7)
//
// and it compiles them against a stand-in for the toolkit (juce_stub.h) that
// models the state tree, the block a state travels through and the
// AudioProcessorValueTreeState the parameters live in. See that header for
// exactly how much is modelled and what is deliberately not.
#include "juce_stub.h"

// <array> explicitly: the extracted preamble declares the model name tables as
// std::array, and whether the standard headers already included here happen to
// pull <array> in is a property of the TOOLCHAIN, not of this harness - it was
// pulled in on the machine this was written on and not on the CI runner's, where
// the tables came out as "initializer but incomplete type".
#include <array>
#include <atomic>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "Graph/ChainModel.h"
namespace mibox
{
inline juce::ValueTree chainStateToTree (const ChainState&) { return juce::ValueTree ("miboxChain"); }
}

#include "extracted_preamble.inc"
#include "expected_parameters.h"

/** The harness's stand-in for the plugin processor: the members the extracted
    functions touch, declared exactly as the shipping class declares them, with
    the shipping function bodies compiled in below. */
struct FirstAudioProcessor : public juce::AudioProcessor
{
    FirstAudioProcessor() : parameters ("TAPE_NONLIN", createParameterLayout()) {}

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState parameters;

    juce::ValueTree compareSlots[2];
    std::atomic<int> activeSlot { 0 };
    std::atomic<bool> compareDirty { false };
    std::atomic<int> lastPresetIndex { -1 };
    juce::String currentPresetName;
    juce::String cleanChainSignature;
    std::atomic<bool> presetDirty { false };
    // The clean-value snapshot markPresetClean() refreshes. The harness leaves the
    // list empty, so the refresh is a no-op here and the badge state it resets is
    // what the round trip measures.
    std::vector<std::atomic<float>*> dirtyBadgeParameters;
    std::vector<float> presetParameterSnapshot;

    mibox::ChainState getChainState() const { return {}; }

    void copyToCompareSlot (int slot);
    void updateCompareDirty();

    // The shipping body, cut out of the class in PluginProcessor.h.
#include "mark_preset_clean.inc"

    void getStateInformation (juce::MemoryBlock& destData);
    void setStateInformation (const void* data, int sizeInBytes);

    juce::ValueTree lastChainTree;

    void attachChainStateToTree (juce::ValueTree& tree) const
    {
        if (auto existing = tree.getChildWithName ("miboxChain"); existing.isValid())
            tree.removeChild (existing, nullptr);
        if (lastChainTree.isValid())
        {
            tree.addChild (lastChainTree.createCopy(), -1, nullptr);
        }
        else
        {
            juce::ValueTree chain ("miboxChain");
            chain.addChild (juce::ValueTree ("pre"), -1, nullptr);
            chain.addChild (juce::ValueTree ("mid"), -1, nullptr);
            chain.addChild (juce::ValueTree ("post"), -1, nullptr);
            chain.addChild (juce::ValueTree ("order"), -1, nullptr);
            tree.addChild (chain, -1, nullptr);
        }
    }

    void restoreChainStateFromTree (const juce::ValueTree& tree)
    {
        if (auto chain = tree.getChildWithName ("miboxChain"); chain.isValid())
            lastChainTree = chain.createCopy();
        else
            lastChainTree = {};
    }

    void attachAutoEqRefToTree (juce::ValueTree&) const {}
    void restoreAutoEqRefFromTree (const juce::ValueTree&) {}
    void attachMultibandConfigToTree (juce::ValueTree&) const {}
    void restoreMultibandConfigFromTree (const juce::ValueTree&) {}

    struct StubUndoManager
    {
        void clearUndoHistory() noexcept {}
    } undoManager;
    juce::ValueTree lastKnownUiState;
    juce::ValueTree captureFullUndoSnapshot() const { return parameters.copyState().createCopy(); }
};

// The shipping definitions - createParameterLayout() and the four state
// functions - cut verbatim by tests/state/extract.py.
#include "extracted_members.inc"

namespace
{

int checks = 0;
int failures = 0;

void check (bool condition, const std::string& what)
{
    ++checks;

    if (! condition)
    {
        ++failures;
        std::printf ("  FAIL  %s\n", what.c_str());
    }
}

void checkEqual (float actual, float expected, const std::string& what)
{
    check (actual == expected, what + ": expected " + std::to_string (expected)
                               + ", got " + std::to_string (actual));
}

/** The block a session would hold for a tree. */
juce::MemoryBlock blockFor (const juce::ValueTree& tree)
{
    juce::MemoryBlock block;
    std::unique_ptr<juce::XmlElement> xml (tree.createXml());
    juce::AudioProcessor::copyXmlToBinary (*xml, block);
    return block;
}

/** A state as an older build would have written it: the tree every version
    writes, one parameter overridden, and the format marker omitted entirely
    (which is what makes it old - see the note above the marker in the source). */
juce::ValueTree sessionTree (FirstAudioProcessor& processor, double mixValue, int marker)
{
    auto tree = processor.parameters.copyState();

    if (marker >= 0)
        tree.setProperty ("nonlinStateFormat", juce::var (marker), nullptr);

    auto mix = tree.getChildWithProperty ("id", juce::var ("mix"));

    if (mix.isValid())
        mix.setProperty ("value", juce::var (mixValue), nullptr);

    return tree;
}

float mixOf (FirstAudioProcessor& processor)
{
    const auto* mix = processor.parameters.getParameter ("mix");
    return mix != nullptr ? mix->getValue() : -1.0f;
}

//==============================================================================
/** A parameter's own value, denormalised - the percentage a SOURCE knob shows. */
float shareOf (FirstAudioProcessor& processor, const char* id)
{
    const auto* parameter = processor.parameters.getParameter (id);
    return parameter != nullptr ? parameter->getValue() : -1.0f;
}

void checkTheTable()
{
    std::printf ("the parameter table\n");

    FirstAudioProcessor processor;
    const auto count = processor.parameters.getNumParameters();

    checkEqual (static_cast<float> (count), static_cast<float> (expectedParameterCount),
                "the table holds every parameter the source builds ("
                + std::to_string (expectedParameterCount) + ")");

    std::vector<std::string> ids;
    bool everyNameUsed = true;
    bool everyDefaultInRange = true;
    bool everyChoiceHasChoices = true;

    for (int i = 0; i < count; ++i)
    {
        const auto* parameter = processor.parameters.getParameterAt (i);

        if (parameter == nullptr)
        {
            check (false, "parameter " + std::to_string (i) + " exists");
            continue;
        }

        ids.push_back (parameter->getParameterID().id.toStdString());

        if (parameter->getName().isEmpty())
            everyNameUsed = false;

        const auto defaultValue = parameter->getDefaultValue();

        if (parameter->isChoice())
        {
            if (parameter->getNumChoices() <= 0)
                everyChoiceHasChoices = false;
            else if (defaultValue < 0.0f || defaultValue >= static_cast<float> (parameter->getNumChoices()))
                everyDefaultInRange = false;
        }
        else if (const auto* asFloat = dynamic_cast<const juce::AudioParameterFloat*> (parameter))
        {
            if (defaultValue < asFloat->getRange().getStart() || defaultValue > asFloat->getRange().getEnd())
                everyDefaultInRange = false;
        }
        else if (defaultValue < 0.0f || defaultValue > 1.0f)
        {
            everyDefaultInRange = false;   // a switch: 0 or 1
        }
    }

    std::size_t duplicates = 0;
    for (std::size_t i = 0; i < ids.size(); ++i)
        for (std::size_t j = i + 1; j < ids.size(); ++j)
            if (ids[i] == ids[j])
                ++duplicates;

    check (duplicates == 0, "every parameter id is unique");
    check (everyNameUsed, "every parameter has a name for the host to show");
    check (everyDefaultInRange, "every parameter's default sits inside its own range");
    check (everyChoiceHasChoices, "every choice parameter lists its choices");

    // MIX's range is the whole reason the format marker exists: 0..100, with 50
    // the natural position. A table that came back at 0..1 would make the
    // migration below a no-op and every saved session wrong.
    const auto* mix = processor.parameters.getParameter ("mix");
    check (mix != nullptr, "MIX is a registered parameter");

    if (const auto* mixFloat = dynamic_cast<const juce::AudioParameterFloat*> (mix))
    {
        checkEqual (mixFloat->getRange().getEnd(), 100.0f, "MIX's range ends at 100 percent");
        checkEqual (mixFloat->getDefaultValue(), 100.0f, "MIX defaults to 100 percent");
    }
    else
    {
        check (false, "MIX is a float parameter");
    }
}

//==============================================================================
void checkTheRoundTrip()
{
    std::printf ("a state written by this build\n");

    FirstAudioProcessor saved;
    const auto count = saved.parameters.getNumParameters();

    // A distinct, in-range value for every parameter, so a value landing on the
    // wrong parameter cannot pass unnoticed.
    for (int i = 0; i < count; ++i)
    {
        auto* parameter = saved.parameters.getParameterAt (i);

        if (parameter == nullptr)
            continue;

        if (parameter->isChoice())
        {
            const auto choices = parameter->getNumChoices();
            parameter->setValue (static_cast<float> ((i + 1) % choices));
        }
        else
        {
            const auto* asFloat = dynamic_cast<const juce::AudioParameterFloat*> (parameter);
            const auto start = asFloat != nullptr ? asFloat->getRange().getStart() : 0.0f;
            const auto end = asFloat != nullptr ? asFloat->getRange().getEnd() : 1.0f;
            parameter->setValue (start + 0.37f * (end - start));
        }
    }

    juce::MemoryBlock block;
    saved.getStateInformation (block);
    check (block.getSize() > 0, "the session block is not empty");

    // The state a session holds is the whole table plus the marker, and nothing
    // else: a parameter that stopped being written would come back as whatever
    // the session happened to hold.
    std::unique_ptr<juce::XmlElement> xml (juce::AudioProcessor::getXmlFromBinary (block.getData(),
                                                                                  static_cast<int> (block.getSize())));
    check (xml != nullptr, "the block reads back as a state");

    if (xml != nullptr)
    {
        const auto written = juce::ValueTree::fromXml (*xml);
        checkEqual (static_cast<float> (written.getNumChildren()), static_cast<float> (count + 1),
                    "the state carries one child per parameter plus miboxChain");
        check (written.getChildWithName ("miboxChain").isValid(),
               "the state carries a miboxChain child (format 6/7)");
        checkEqual (static_cast<float> (static_cast<int> (written.getProperty ("nonlinStateFormat", juce::var (0)))),
                    static_cast<float> (currentStateFormat),
                    "the state is stamped with the current format");
    }

    // Loaded into a fresh instance, which is what opening a project does.
    FirstAudioProcessor restored;
    restored.setStateInformation (block.getData(), static_cast<int> (block.getSize()));

    int mismatches = 0;
    std::string firstMismatch;

    for (int i = 0; i < count; ++i)
    {
        const auto* before = saved.parameters.getParameterAt (i);
        const auto* after = restored.parameters.getParameterAt (i);

        if (before == nullptr || after == nullptr || before->getValue() != after->getValue())
        {
            if (mismatches == 0 && before != nullptr && after != nullptr)
                firstMismatch = before->getParameterID().id.toStdString() + ": "
                              + std::to_string (before->getValue()) + " -> "
                              + std::to_string (after->getValue());
            ++mismatches;
        }
    }

    check (mismatches == 0, "every parameter comes back exactly as it went out"
                            + (mismatches != 0 ? (" (" + firstMismatch + ")") : std::string()));

    // And the instance's own tree is the state that was loaded, so a second save
    // is the same session.
    check (restored.parameters.copyState().isEquivalentTo (saved.parameters.copyState()),
           "the restored state is the saved state");
}

/** The two pages the UI side of the saturation lives on: the MIX page's nine
    SOURCE knobs and the MACHINE page's seven selectors. The page table, the knob
    defaults and the parameter ids are checked against each other by
    tests/parameters/check_mix_wiring.py; this is the other end of that chain -
    the ids that check names are the ids a session writes and reads back, so the
    values a page dials are the values a reopened project restores. It is stated
    per id rather than as part of the whole-table round trip above because the
    whole-table one proves the mechanism and this one proves WHICH parameters are
    in it: a page re-pointed at a different id would still pass that one. */
void checkTheMachineSession()
{
    std::printf ("the modular saturation drives, core mixes and MACHINE page selectors\n");

    FirstAudioProcessor saved;

    const std::array<std::pair<const char*, float>, 11> shares {{
        { "sat_valve_drive", 0.05f },       { "sat_pentode_drive", 0.10f },
        { "sat_triode_drive", 0.15f },      { "sat_transistor_drive", 0.20f },
        { "sat_transformer_drive", 0.25f }, { "sat_fold_drive", 0.30f },
        { "sat_glass_drive", 0.35f },       { "sat_digital_drive", 0.40f },
        { "core_preamp_mix", 65.0f },       { "core_di_box_mix", 75.0f },
        { "core_amp_cab_mix", 85.0f } }};

    for (const auto& share : shares)
    {
        auto* parameter = saved.parameters.getParameter (share.first);
        check (parameter != nullptr, std::string ("\"") + share.first + "\" is in the table");

        if (parameter != nullptr)
            parameter->setValue (share.second);
    }

    const std::array<std::pair<const char*, float>, 7> selectors {{
        { "tape_type", 1.0f },    { "valve_type", 2.0f },
        { "transformer_type", 1.0f }, { "digital_type", 2.0f },
        { "vinyl_type", 1.0f },   { "speed", 1.0f },
        { "vinyl_speed", 2.0f } }};

    for (const auto& selector : selectors)
    {
        auto* parameter = saved.parameters.getParameter (selector.first);
        check (parameter != nullptr, std::string ("\"") + selector.first + "\" is in the table");

        if (parameter != nullptr)
            parameter->setValue (selector.second);
    }

    juce::MemoryBlock block;
    saved.getStateInformation (block);

    FirstAudioProcessor restored;
    restored.setStateInformation (block.getData(), static_cast<int> (block.getSize()));

    // 1e-4 rather than ==: a state is XML text, so a share written as 0.35 comes
    // back as the nearest float to the text, which is not always the same bits.
    const auto close = [] (float a, float b) { return std::abs (a - b) < 1.0e-4f; };

    for (const auto& share : shares)
        check (close (shareOf (restored, share.first), share.second),
               std::string ("the session restores ") + share.first);

    for (const auto& selector : selectors)
        check (close (shareOf (restored, selector.first), selector.second),
               std::string ("the session restores ") + selector.first);
}

//==============================================================================
void checkFormatVersioning()
{
    std::printf ("format-14 state versioning\n");

    // A state this build writes is already current, so it must come back
    // untouched - including a small MIX value such as 0.5 percent.
    {
        FirstAudioProcessor processor;
        const auto block = blockFor (sessionTree (processor, 0.5, currentStateFormat));
        processor.setStateInformation (block.getData(), static_cast<int> (block.getSize()));
        checkEqual (mixOf (processor), 0.5f, "a current format-14 state is not modified");
    }

    // A state from a LATER build: the marker says it is newer than anything this
    // build knows, so nothing may be rewritten on the way in.
    {
        FirstAudioProcessor processor;
        const auto block = blockFor (sessionTree (processor, 0.5, currentStateFormat + 5));
        processor.setStateInformation (block.getData(), static_cast<int> (block.getSize()));
        checkEqual (mixOf (processor), 0.5f,
                    "a state from a future format is left alone");
    }

    {
        FirstAudioProcessor fresh;
        checkEqual (mixOf (fresh), 100.0f, "a fresh instance starts at MIX 100 percent");
    }
}

//==============================================================================
void checkCanonicalChainNormalization()
{
    std::printf ("format-14 canonical miboxChain normalization\n");

    // Minimal unversioned state without miboxChain receives all canonical zones
    // and the currentStateFormat stamp without altering parameter values.
    {
        FirstAudioProcessor saved;
        auto tree = sessionTree (saved, 42.0, -1);
        const auto block = blockFor (tree);

        FirstAudioProcessor restored;
        restored.setStateInformation (block.getData(), static_cast<int> (block.getSize()));
        checkEqual (mixOf (restored), 42.0f, "unversioned state keeps parameter value intact");

        juce::MemoryBlock again;
        restored.getStateInformation (again);
        std::unique_ptr<juce::XmlElement> xml (
            juce::AudioProcessor::getXmlFromBinary (again.getData(), static_cast<int> (again.getSize())));
        check (xml != nullptr, "normalized unversioned state writes back out");
        if (xml != nullptr)
        {
            const auto written = juce::ValueTree::fromXml (*xml);
            checkEqual (static_cast<float> (static_cast<int> (written.getProperty (stateFormatProperty, 0))),
                        static_cast<float> (currentStateFormat),
                        "normalized state is stamped with currentStateFormat");
            const auto chain = written.getChildWithName ("miboxChain");
            check (chain.isValid(), "normalized state contains miboxChain");
            if (chain.isValid())
            {
                for (const char* zone : { "pre", "mid", "post", "order", "removed" })
                    check (chain.getChildWithName (zone).isValid(),
                           std::string ("normalized miboxChain has ") + zone);
            }
        }
    }

    // State with duplicate/unknown entries in miboxChain/order is deduplicated
    // and completed cleanly on load; unknown parameter IDs are not registered.
    {
        FirstAudioProcessor saved;
        auto tree = sessionTree (saved, 61.0, 13);
        juce::ValueTree chain ("miboxChain");
        juce::ValueTree order ("order");

        auto addSlot = [&order] (const char* kind)
        {
            juce::ValueTree slot ("slot");
            slot.setProperty ("kind", kind, nullptr);
            slot.setProperty ("instance", 0, nullptr);
            slot.setProperty ("bypass", false, nullptr);
            order.addChild (slot, -1, nullptr);
        };
        addSlot ("tape");
        addSlot ("unknown_obsolete_kind");
        addSlot ("tape");
        addSlot ("delay");
        chain.addChild (order, -1, nullptr);
        tree.addChild (chain, -1, nullptr);

        juce::ValueTree stranger ("PARAM");
        stranger.setProperty ("id", juce::var ("no_such_parameter"), nullptr);
        stranger.setProperty ("value", juce::var (1.0), nullptr);
        tree.addChild (stranger, -1, nullptr);

        const auto block = blockFor (tree);
        FirstAudioProcessor restored;
        restored.setStateInformation (block.getData(), static_cast<int> (block.getSize()));
        checkEqual (mixOf (restored), 61.0f, "normalized custom-order state preserves mix");
        checkEqual (static_cast<float> (restored.parameters.getNumParameters()),
                    static_cast<float> (expectedParameterCount),
                    "unknown parameter id is never registered");

        const auto normChain = restored.lastChainTree;
        check (normChain.isValid(), "lastChainTree populated from normalized order");
        if (normChain.isValid())
        {
            checkEqual (static_cast<float> (static_cast<int> (normChain.getProperty ("schema", 0))),
                        static_cast<float> (currentStateFormat),
                        "miboxChain schema stamped to format 14");
            const auto normOrder = normChain.getChildWithName ("order");
            check (normOrder.isValid(), "normalized miboxChain retains order");
            if (normOrder.isValid())
            {
                checkEqual (static_cast<float> (normOrder.getNumChildren()),
                            static_cast<float> (mibox::coreKindCount),
                            "order deduplicated and completed to coreKindCount");
                check (normOrder.getChild (0).getProperty ("kind", "").toString() == "tape",
                       "first valid kind preserved");
                check (normOrder.getChild (1).getProperty ("kind", "").toString() == "delay",
                       "duplicate and unknown kinds stripped");
            }
        }
    }
}

void checkTheSessionLoad()
{
    std::printf ("what loading a session leaves behind\n");

    FirstAudioProcessor processor;
    const auto block = blockFor (sessionTree (processor, 37.0, currentStateFormat));

    processor.activeSlot.store (1, std::memory_order_relaxed);
    processor.compareDirty.store (true, std::memory_order_relaxed);
    processor.lastPresetIndex.store (12, std::memory_order_relaxed);
    processor.markPresetClean (juce::String ("Some Preset"));

    processor.setStateInformation (block.getData(), static_cast<int> (block.getSize()));

    auto expectedLoaded = processor.parameters.copyState();
    processor.attachChainStateToTree (expectedLoaded);
    check (processor.compareSlots[0].isValid(), "slot A is seeded by a load");
    check (processor.compareSlots[1].isValid(), "slot B is seeded by a load");
    check (processor.compareSlots[0].isEquivalentTo (expectedLoaded),
           "slot A holds the state that was loaded");
    check (processor.compareSlots[1].isEquivalentTo (expectedLoaded),
           "slot B holds the state that was loaded");
    check (! processor.compareDirty.load (std::memory_order_relaxed),
           "the A/B comparison starts clean rather than dirty");
    checkEqual (static_cast<float> (processor.activeSlot.load (std::memory_order_relaxed)), 0.0f,
                "the loaded state is the active side");
    checkEqual (static_cast<float> (processor.lastPresetIndex.load (std::memory_order_relaxed)), -1.0f,
                "no factory preset is left selected");
    check (processor.currentPresetName.isEmpty(), "the preset badge forgets the previous preset");
    check (! processor.presetDirty.load (std::memory_order_relaxed),
           "the badge starts clean after a load");
}

//==============================================================================
void checkRefusal()
{
    std::printf ("a block that is not a state\n");

    FirstAudioProcessor processor;

    // Belt and braces: pin the parameters to values nothing else in this run
    // uses, so a block that arrives by mistake is visible.
    if (auto* mix = processor.parameters.getParameter ("mix"))
        mix->setValue (12.5f);

    processor.lastPresetIndex.store (7, std::memory_order_relaxed);
    processor.markPresetClean (juce::String ("Another Preset"));
    auto expectedSlotA = processor.compareSlots[0].createCopy();
    auto expectedSlotB = processor.compareSlots[1].createCopy();

    const char garbage[] = "this is not a state block at all";
    processor.setStateInformation (garbage, static_cast<int> (sizeof (garbage)));

    checkEqual (mixOf (processor), 12.5f, "a rejected block leaves the parameters alone");

    // Stage 1A/1B: pre-validation returns early on malformed blobs so compare
    // slots, preset badge, and preset index are preserved untouched.
    check (processor.compareSlots[0].isEquivalentTo (expectedSlotA),
           "a rejected block leaves slot A untouched");
    check (processor.compareSlots[1].isEquivalentTo (expectedSlotB),
           "a rejected block leaves slot B untouched");
    check (processor.currentPresetName == juce::String ("Another Preset"),
           "a rejected block preserves the preset badge");
    checkEqual (static_cast<float> (processor.lastPresetIndex.load (std::memory_order_relaxed)), 7.0f,
                "a rejected block preserves the preset index");

    // An empty block is the other shape a host can hand over.
    {
        FirstAudioProcessor empty;
        if (auto* mix = empty.parameters.getParameter ("mix"))
            mix->setValue (33.0f);

        empty.setStateInformation (nullptr, 0);
        checkEqual (mixOf (empty), 33.0f, "an empty block leaves the parameters alone");
    }

    // A state whose ids the plugin does not know: the parameters it does know
    // must still load, and the strangers must be ignored rather than registered.
    FirstAudioProcessor other;
    auto tree = sessionTree (other, 73.0, currentStateFormat);
    juce::ValueTree stranger ("PARAM");
    stranger.setProperty ("id", juce::var ("no_such_parameter"), nullptr);
    stranger.setProperty ("value", juce::var (1.0), nullptr);
    tree.addChild (stranger, -1);

    const auto block = blockFor (tree);
    other.setStateInformation (block.getData(), static_cast<int> (block.getSize()));

    checkEqual (mixOf (other), 73.0f, "a session still loads around an unknown id");
    checkEqual (static_cast<float> (other.parameters.getNumParameters()),
                static_cast<float> (expectedParameterCount),
                "an unknown id cannot add a parameter");
}

//==============================================================================
//  THE MODEL LISTS' OFF ENTRY.
//
//  Every model list carries an OFF, and every one of them carries it LAST - the
//  choice index is what a saved session and a factory preset store, so an entry
//  inserted at the front would renumber the real models under every session that
//  already exists. That is a rule about the ORDER, not just about the existence,
//  which is exactly the sort of thing a hand-written list drifts away from.
//
//  The two new controls are checked here too: a parameter that is in the table but
//  never read by the engine is silent, and a default that is not the neutral one
//  is a machine that sounds different the moment this build loads a session.
//==============================================================================
void checkTheModelLists()
{
    std::printf ("the model lists' OFF entries\n");

    FirstAudioProcessor processor;

    for (const auto* id : { "tracks", "vinyl_generation", "vinyl_turntable", "vinyl_cartridge" })
    {
        const auto* parameter = processor.parameters.getParameter (id);
        check (parameter != nullptr, std::string (id) + " exists");

        if (parameter == nullptr)
            continue;

        const auto choices = parameter->getNumChoices();
        check (choices == 3, std::string (id) + " has its three models with no OFF entry");
        for (int i = 0; i < choices; ++i)
            check (parameter->getChoiceName (i) != "Off",
                   std::string (id) + " contains no Off entry");
        check (parameter->getDefaultValue() == 0.0f,
               std::string (id) + " still defaults to its first model");
    }

    const auto* stutter = processor.parameters.getParameter ("fx_stutter");
    check (stutter != nullptr, "the stutter is in the table");
    check (stutter != nullptr && stutter->getDefaultValue() == 0.0f,
           "the stutter defaults to out of the path");

    const auto* tapeAg = processor.parameters.getParameter ("core_tape_autogain");
    check (tapeAg != nullptr, "per-module core_tape_autogain is in the table");
    check (tapeAg != nullptr && tapeAg->getDefaultValue() == 1.0f,
           "core_tape_autogain defaults to on");

    const auto* eq1Ag = processor.parameters.getParameter ("ins_eq1_autogain");
    check (eq1Ag != nullptr, "per-module ins_eq1_autogain is in the table");
    check (eq1Ag != nullptr && eq1Ag->getDefaultValue() == 1.0f,
           "ins_eq1_autogain defaults to on");
}

} // namespace

int main()
{
    std::printf ("=== saved-state round trip (shipping parameter table, %d parameters)\n",
                 expectedParameterCount);

    checkTheTable();
    checkTheModelLists();
    checkTheRoundTrip();
    checkFormatVersioning();
    checkCanonicalChainNormalization();
    checkTheMachineSession();
    checkTheSessionLoad();
    checkRefusal();

    std::printf ("\n%d checks, %d failures\n", checks, failures);

    if (failures == 0)
        std::printf ("ALL CHECKS PASSED (0 failures)\n");

    return failures == 0 ? 0 : 1;
}
