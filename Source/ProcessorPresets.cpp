// =============================================================================
//  The presets: the factory table, the preset box's own files, the A/B compare
//  slots, and the whole-state undo they all go through.
//
//  Moved out of PluginProcessor.cpp by matching its exact text, in three spans that
//  kept their order: the state-swap action and the two functions it swaps state
//  through, the FactoryPresets table, and the code that indexes it. Nothing was
//  retyped; the prose came with the code because in this repository the note that
//  explains why a thing is shaped the way it is IS part of the thing.
//
//  What the move cost is the include list and nothing else. The state-format
//  helpers the preset writer stamps a file with are shared with the processor's own
//  save/load, so they are Source/ProcessorStateFormat.h; the table's entry points
//  are declared in Source/ProcessorPresets.h for the constructor's debug audit; and
//  FactoryPresetIndex.h - the generated list of preset files - is read here rather
//  than there, because this is where the table that reads it lives.
// =============================================================================
#include "PluginProcessor.h"
#include "ProcessorPresets.h"
#include "ProcessorStateFormat.h"

// The two generated headers from the build, included in this order because the
// second one names the first: BinaryData.h is juce_add_binary_data's accessors (one
// symbol pair per preset JSON), and FactoryPresetIndex.h is the list CMake writes
// from the same FACTORY_PRESET_FILES in the order the preset box shows them. Both
// are read HERE rather than in the processor, because the table built from them is
// here - the generated index does not include BinaryData.h itself, so the order is
// load-bearing rather than stylistic.
#include <BinaryData.h>
#include <FactoryPresetIndex.h>

#include <map>
#include <vector>

//==============================================================================
//  Full-state undo. Preset applications and A/B recalls are recorded as one
//  UndoableAction each that swaps the whole APVTS state tree, so a single Ctrl+Z
//  brings back exactly what was on screen before. Individual knob moves are not
//  booked into the history (the A/B slots and double-click reset cover those),
//  which keeps the undo stack meaningful instead of thousands of micro-steps.
//==============================================================================
namespace
{
    class StateSwapAction final : public juce::UndoableAction
    {
    public:
        StateSwapAction (FirstAudioProcessor& ownerIn,
                         const juce::ValueTree& stateBefore,
                         const juce::ValueTree& stateAfter,
                         int slotBeforeIn = -1,
                         int slotAfterIn = -1,
                         bool skipInitialPerformIn = false)
            : owner (ownerIn), before (stateBefore), after (stateAfter),
              slotBefore (slotBeforeIn), slotAfter (slotAfterIn),
              skipInitialPerform (skipInitialPerformIn) {}

        bool perform() override
        {
            if (skipInitialPerform)
            {
                skipInitialPerform = false;
                return true;
            }
            owner.replaceParameterState (after);
            if (slotAfter >= 0)
            {
                owner.setActiveCompareSlotRaw (slotAfter);
                owner.updateCompareDirty();
            }
            return true;
        }
        bool undo() override
        {
            skipInitialPerform = false;
            owner.replaceParameterState (before);
            if (slotBefore >= 0)
            {
                owner.setActiveCompareSlotRaw (slotBefore);
                owner.updateCompareDirty();
            }
            return true;
        }

        int getSizeInUnits() override
        {
            return (int) (sizeof (*this) + (std::size_t) before.getNumChildren() * 128);
        }

    private:
        FirstAudioProcessor& owner;
        juce::ValueTree before, after;
        int slotBefore = -1;
        int slotAfter = -1;
        bool skipInitialPerform = false;
    };
}

juce::ValueTree FirstAudioProcessor::captureFullUndoSnapshot()
{
    auto state = parameters.copyState().createCopy();
    attachChainStateToTree (state);
    attachAutoEqRefToTree (state);
    attachMultibandConfigToTree (state);
    return state;
}

void FirstAudioProcessor::beginUndoableEdit (const juce::String& actionName)
{
    if (undoEditDepth == 0)
    {
        undoPendingBefore = captureFullUndoSnapshot();
        undoPendingName = actionName.isNotEmpty() ? actionName : juce::String ("Parameter Edit");
    }
    ++undoEditDepth;
}

void FirstAudioProcessor::commitUndoableEdit()
{
    if (undoEditDepth <= 0)
        return;

    --undoEditDepth;
    if (undoEditDepth > 0 || ! undoPendingBefore.isValid())
        return;

    auto stateAfter = captureFullUndoSnapshot();
    auto stateBefore = undoPendingBefore;
    const auto name = undoPendingName;
    undoPendingBefore = {};
    undoPendingName = {};

    if (! stateAfter.isEquivalentTo (stateBefore))
    {
        undoManager.beginNewTransaction (name);
        undoManager.perform (new StateSwapAction (*this, stateBefore, stateAfter, -1, -1, true));
    }
    lastKnownUiState = stateAfter.createCopy();
    updateActiveCompareSlot();
}

void FirstAudioProcessor::commitPendingUiSnapshotIfChanged (const juce::String& actionName)
{
    if (undoEditDepth > 0)
        return;

    auto current = captureFullUndoSnapshot();
    if (! lastKnownUiState.isValid())
    {
        lastKnownUiState = current.createCopy();
        return;
    }

    if (! current.isEquivalentTo (lastKnownUiState))
    {
        const auto name = actionName.isNotEmpty() ? actionName : juce::String ("Parameter Edit");
        undoManager.beginNewTransaction (name);
        undoManager.perform (new StateSwapAction (*this, lastKnownUiState, current, -1, -1, true));
        lastKnownUiState = current.createCopy();
        updateActiveCompareSlot();
    }
}

void FirstAudioProcessor::replaceParameterState (const juce::ValueTree& newState)
{
    if (! newState.isValid())
        return;

    if (newState.getChildWithName (mibox::chainRootId).isValid())
        restoreChainStateFromTree (newState);
    restoreAutoEqRefFromTree (newState);
    restoreMultibandConfigFromTree (newState);

    // replaceState pushes every parameter change to the host and the editor, so the
    // UI, the DAW automation display and the engine all agree after a swap.
    parameters.replaceState (newState.createCopy());

    if (undoEditDepth == 0)
    {
        lastKnownUiState = captureFullUndoSnapshot();
        updateActiveCompareSlot();
    }

    // A state swap can include the oversampling switch, but this method runs on the
    // MESSAGE thread while the audio callback may be reading the active slot. Do
    // not select it here: processBlock already compares the (now replaced) raw
    // parameter with currentOversampling at the top of every callback, and selects
    // the prepared slot there before any audio is rendered. That keeps one owner
    // for currentOversampling and its stages, and the reported latency follows on
    // the same block boundary as the switch. The RAW value is the choice index;
    // getValue() returns the normalised 0..1 form, which for a choice parameter
    // would round the 4x entry down to 2x.
}

void FirstAudioProcessor::applyStateWithUndo (const juce::ValueTree& targetState,
                                              const juce::String& transactionName)
{
    if (! targetState.isValid())
        return;

    auto stateBefore = parameters.copyState().createCopy();
    attachChainStateToTree (stateBefore);
    attachAutoEqRefToTree (stateBefore);
    attachMultibandConfigToTree (stateBefore);
    auto stateAfter = juce::ValueTree (targetState).createCopy();
    if (! stateAfter.getChildWithName (mibox::chainRootId).isValid())
        attachChainStateToTree (stateAfter);

    undoManager.beginNewTransaction (transactionName);
    undoManager.perform (new StateSwapAction (*this, stateBefore, stateAfter));
    lastKnownUiState = captureFullUndoSnapshot();
}

void FirstAudioProcessor::applyChainStateWithUndo (const mibox::ChainState& next,
                                                   const juce::String& actionName)
{
    auto stateAfter = captureFullUndoSnapshot();
    if (auto existing = stateAfter.getChildWithName (mibox::chainRootId); existing.isValid())
        stateAfter.removeChild (existing, nullptr);
    stateAfter.addChild (mibox::chainStateToTree (next), -1, nullptr);
    applyStateWithUndo (stateAfter, actionName);
}

//==============================================================================
//  Factory presets.
//
//  Twenty starting points: the eighteen sounding machines, plus the two range
//  endpoints the machine is checked against - MINIMUM is the plugin doing the
//  least it can (MIX at zero, so the tape path is out of the signal entirely and the
//  output is the input), and MAXIMUM is every control at the top of its range, which
//  is the honest way to find out what the machine does when it is pushed hardest. Each
//  returns the full parameter map it represents - nothing is patched onto the user's
//  current state beyond the listed values, so a preset changes the machine, not the
//  session.
//
//  The two endpoints are listed SECOND, directly under DEFAULT TAPE, rather than
//  parked at the end of the list. They are reference points, not sounds anybody
//  reaches for while working, and the list is otherwise a set of things to listen
//  to; keeping the references next to the neutral machine they bracket means the
//  sounding presets read as one uninterrupted list with the calibration around it.
//  They are also the two presets a tester wants first, and at the end of twenty they
//  are the two easiest to forget exist.
//
//  The order here and the row order in the table below are ONE list written twice,
//  and they are index-aligned by hand. Changing one without the other hands the
//  panel a name for a different machine, which is the same class of bug as a
//  mismatched choice count: nothing fails, the list just quietly lies.
//==============================================================================
//  The factory presets.
//
//  These used to be a 160-field struct plus twenty-six rows of hand-written
//  C++ initialisers - about 590 lines of numbers, in the same file as the
//  processor, where a new preset meant retyping a row of positional floats and
//  recompiling. They are now twenty-six JSON files under Source/Presets/Factory,
//  compiled into the binary, and this is the whole of what knows how to read
//  them.
//
//  Three things fell out of the move, each of them a bug the old table could
//  have and these files cannot:
//
//    1. THE LIST IS WRITTEN ONCE. FactoryPresetIndex.h is generated by CMake
//       from the same list that feeds juce_add_binary_data, so the preset box,
//       the undo label, the dirty badge and the JSON files cannot disagree about
//       which file is preset 3. That disagreement was real: twenty names over a
//       twenty-six row table, and the box, the label and the badge all index by
//       POSITION, so six rows loaded as whichever preset the selection happened
//       to name.
//
//    2. THE NAME IS DATA TOO. It lives in the file under "name", so renaming a
//       preset is editing that file, not a list in a different one. There is no
//       second list of names left to fall out of step with the files.
//
//    3. A MALFORMED VALUE IS VISIBLE. A key that is not a number is the failure
//       this file used to be able to have quietly: a value silently dropped, so
//       the preset loaded "mostly". It cannot be silent here - see
//       isSentinelValue() below, which the debug audit turns into an assert that
//       names the key.
//==============================================================================
namespace FactoryPresets
{
    // One parse per process, not one per call.
    //
    // factoryPresetValues() is called in a loop by the debug audit and once per
    // preset click; parsing twenty-six JSON objects on each of those is work
    // done for nothing. The cache is a function-local static, so it is built on
    // first use and its initialisation is thread-safe without a mutex (C++11
    // guarantees this for function-local statics). The reference returned is to
    // storage that outlives every caller.
    struct Preset
    {
        juce::String name;
        juce::String category;
        juce::StringArray tags;
        bool usesInserts = false;
        bool usesCustomOrder = false;
        juce::StringArray activeModules;
        std::map<juce::String, float> values;
    };

    // The value written in place of anything that was not a number. Chosen to be
    // outside every parameter's range, so even if the audit below is compiled out
    // the parameter rejects it and the control ends up at a legal value rather
    // than at a nonsense one.
    inline constexpr float notANumber = -1.0e9f;

    // External linkage, deliberately: the declaration this definition is paired
    // with is in Source/ProcessorPresets.h, and the caller is the constructor in
    // PluginProcessor.cpp. See the note on that declaration - inline here would
    // be emitted in this file only and would leave the Debug link unresolved.
    bool isSentinelValue (float value) noexcept
    {
        // Compared as int, not float: the sentinel is exactly representable, so
        // the comparison is exact, and -Wfloat-equal is right to object to a
        // float == in a codebase that has it on.
        return static_cast<int> (value) == static_cast<int> (notANumber);
    }

    // `static` because this is a definition with no earlier declaration in the
    // translation unit, and Clang's -Wmissing-prototypes counts that as a missing
    // prototype even inside an anonymous namespace - the linkage is already
    // internal, so this only states what the namespace already meant.
    static const std::vector<Preset>& all()
    {
        static const std::vector<Preset> parsed = []
        {
            std::vector<Preset> result;
            result.reserve (juce::numElementsInArray (FactoryPresetIndex::entries));

            for (const auto& entry : FactoryPresetIndex::entries)
            {
                Preset preset;

                // The name is read separately because it is the one field with a
                // type of its own: everything else in the file is a number
                // destined for a parameter.
                const auto text = juce::String::createStringFromData (entry.data, entry.size);
                const auto parsedJson = juce::JSON::parse (text);

                if (const auto* object = parsedJson.getDynamicObject())
                {
                    preset.name = object->getProperty ("name").toString();
                    preset.category = object->getProperty ("category").toString();

                    if (const auto* tagArray = object->getProperty ("tags").getArray())
                    {
                        for (const auto& tagVar : *tagArray)
                        {
                            const auto t = tagVar.toString().trim();
                            if (t.isNotEmpty())
                                preset.tags.addIfNotAlreadyThere (t);
                        }
                    }

                    if (object->hasProperty ("chain"))
                    {
                        if (const auto* chainObj = object->getProperty ("chain").getDynamicObject())
                        {
                            const auto hasAny = [chainObj] (const char* zone)
                            {
                                const auto* arr = chainObj->getProperty (zone).getArray();
                                return arr != nullptr && ! arr->isEmpty();
                            };
                            preset.usesInserts = hasAny ("pre") || hasAny ("mid") || hasAny ("post");
                            const auto* orderArr = chainObj->getProperty ("coreOrder").getArray();
                            preset.usesCustomOrder = orderArr != nullptr && ! orderArr->isEmpty();
                            if (const auto* activeArr = chainObj->getProperty ("activeModules").getArray())
                                for (const auto& m : *activeArr)
                                    preset.activeModules.add (m.toString());
                        }
                    }

                    // getProperties(), not getPropertyNames(): a NamedValueSet is
                    // what a DynamicObject actually holds, and iterating it yields
                    // the name and the value together, so the two cannot be read
                    // out of step.
                    for (const auto& property : object->getProperties())
                    {
                        // toString(): a NamedValueSet names its entries with
                        // juce::Identifier, and comparing one of those to a string
                        // literal is ambiguous rather than merely wrong. The
                        // preset's keys are strings everywhere else, so this is
                        // where that conversion belongs.
                        const auto propertyName = property.name.toString();

                        if (propertyName == "name" || propertyName == "category"
                            || propertyName == "tags" || propertyName == "chain")
                            continue;

                        // A value that is not a number is a typo in a key, and a
                        // typo in a key is precisely the bug this file used to
                        // have. It is not skipped quietly; it is recorded, and the
                        // audit in the constructor fails on it by name.
                        const auto value = property.value;

                        if (value.isInt() || value.isInt64() || value.isDouble() || value.isBool())
                            preset.values.emplace (propertyName, static_cast<float> (value));
                        else
                            preset.values.emplace (propertyName, notANumber);
                    }
                }

                result.push_back (std::move (preset));
            }

            return result;
        }();

        return parsed;
    }

    // Same reason as isSentinelValue above: called from PluginProcessor.cpp's
    // constructor, so it needs external linkage to be emitted at all.
    int count()
    {
        return static_cast<int> (all().size());
    }
}

int FirstAudioProcessor::numFactoryPresets()
{
    return FactoryPresets::count();
}

juce::StringArray FirstAudioProcessor::getPresetNames()
{
    // Read from the data rather than written beside it. The names come back in
    // the ORDER of the files, because the preset box, the undo label and the
    // dirty badge all index by position - which is what used to break.
    juce::StringArray names;

    for (const auto& preset : FactoryPresets::all())
        names.add (preset.name);

    return names;
}

FirstAudioProcessor::FactoryPresetMeta FirstAudioProcessor::getFactoryPresetMeta (int index)
{
    const auto& presets = FactoryPresets::all();
    if (presets.empty() || index < 0 || index >= static_cast<int> (presets.size()))
        return {};

    const auto& p = presets[static_cast<std::size_t> (index)];
    return { p.name, p.category, p.tags, p.usesInserts, p.usesCustomOrder };
}

juce::StringArray FirstAudioProcessor::getAllPresetCategories()
{
    juce::StringArray categories;
    for (const auto& p : FactoryPresets::all())
        if (p.category.isNotEmpty())
            categories.addIfNotAlreadyThere (p.category, true);
    categories.sort (true);
    return categories;
}

juce::StringArray FirstAudioProcessor::getAllPresetTags()
{
    juce::StringArray tags;
    for (const auto& p : FactoryPresets::all())
        for (const auto& t : p.tags)
            tags.addIfNotAlreadyThere (t, true);
    tags.sort (true);
    return tags;
}

std::vector<int> FirstAudioProcessor::searchFactoryPresets (const juce::String& query,
                                                            const juce::String& categoryFilter,
                                                            const juce::String& tagFilter)
{
    std::vector<int> matches;
    const auto& presets = FactoryPresets::all();
    const auto q = query.trim().toLowerCase();
    const auto cat = categoryFilter.trim();
    const auto tag = tagFilter.trim();

    for (std::size_t i = 0; i < presets.size(); ++i)
    {
        const auto& p = presets[i];
        if (cat.isNotEmpty() && ! p.category.equalsIgnoreCase (cat))
            continue;

        if (tag.isNotEmpty())
        {
            bool hasTag = false;
            for (const auto& t : p.tags)
                if (t.equalsIgnoreCase (tag))
                    hasTag = true;
            if (! hasTag)
                continue;
        }

        if (q.isNotEmpty())
        {
            bool hit = p.name.toLowerCase().contains (q)
                       || p.category.toLowerCase().contains (q);
            if (! hit)
            {
                for (const auto& t : p.tags)
                {
                    if (t.toLowerCase().contains (q))
                    {
                        hit = true;
                        break;
                    }
                }
            }
            if (! hit)
                continue;
        }

        matches.push_back (static_cast<int> (i));
    }

    return matches;
}

std::map<juce::String, float> FirstAudioProcessor::factoryPresetValues (int index)
{
    const auto& presets = FactoryPresets::all();
    if (presets.empty())
        return {};

    // size() is unsigned and index is signed, and jmax/jlimit are templates that
    // will not mix the two - so the bound is converted once, here, rather than
    // at three call sites.
    const auto last = juce::jmax (1, static_cast<int> (presets.size())) - 1;
    const auto clamped = juce::jlimit (0, last, index);

    return presets[static_cast<std::size_t> (clamped)].values;
}


void FirstAudioProcessor::applyFactoryPreset (int index)
{
    const auto clampedIndex = juce::jlimit (0, FactoryPresets::count() - 1, index);
    const auto& values = factoryPresetValues (clampedIndex);
    if (values.empty())
        return;

    // Start from current state, reset all presettable parameters to default so
    // unlisted fields (e.g. transient_attack_time / transient_release_time) never
    // leak across factory presets, while preserving session-level preferences.
    auto target = captureFullUndoSnapshot();
    const auto idProperty = juce::Identifier ("id");
    const auto valueProperty = juce::Identifier ("value");

    auto isSessionPref = [] (const juce::String& id) -> bool
    {
        return id == "ui_theme" || id == "language" || id == "ui_scale"
               || id == "ui_sounds" || id == "reduced_motion" || id == "oversampling"
               || id == "bypass" || id == "delta" || id == "anti_phase_guard"
               || id == "transport" || id == "osc_on" || id == "spindown";
    };
    for (int i = 0; i < target.getNumChildren(); ++i)
    {
        auto child = target.getChild (i);
        if (! child.hasProperty (idProperty))
            continue;
        const auto pid = child.getProperty (idProperty).toString();
        if (isSessionPref (pid) || pid.startsWith ("ins_"))
            continue;
        if (auto* p = parameters.getParameter (pid))
            child.setProperty (valueProperty, p->convertFrom0to1 (p->getDefaultValue()), nullptr);
    }

    for (const auto& valuePair : values)
    {
        // The lookup is only a guard against an id the plugin does not have; the
        // value itself goes in RAW. The tree stores denormalised values, so
        // normalising here and writing the result made every factory preset load
        // the wrong setting: a -3 dB INPUT came back as 0.45 dB, and once MIX became
        // a 0..100 percentage, 100 came back as 1.0 - i.e. 1%, which is why the
        // factory presets had all but gone dry.
        if (parameters.getParameter (valuePair.first) != nullptr)
        {
            for (int i = 0; i < target.getNumChildren(); ++i)
            {
                auto parameterChild = target.getChild (i);
                if (parameterChild.hasProperty (idProperty)
                    && parameterChild.getProperty (idProperty).toString() == valuePair.first)
                {
                    parameterChild.setProperty (valueProperty, valuePair.second, nullptr);
                    break;
                }
            }
        }
    }

    if (auto existing = target.getChildWithName (mibox::chainRootId); existing.isValid())
        target.removeChild (existing, nullptr);
    {
        auto chain = mibox::makeDefaultChainState();
        const auto& presetList = FactoryPresets::all();
        for (const auto& moduleName : presetList[static_cast<std::size_t> (clampedIndex)].activeModules)
        {
            mibox::ModuleKind kind = mibox::ModuleKind::tape;
            if (mibox::parseModuleKind (moduleName.toRawUTF8(), kind))
                chain.removedCore.erase (std::remove (chain.removedCore.begin(), chain.removedCore.end(), kind),
                                         chain.removedCore.end());
        }
        target.addChild (mibox::chainStateToTree (chain), -1, nullptr);
    }

    applyStateWithUndo (target, "Preset: " + getPresetNames()[clampedIndex]);
    lastPresetIndex.store (clampedIndex, std::memory_order_relaxed);
    markPresetClean (getPresetNames()[clampedIndex]);
}

void FirstAudioProcessor::copyToCompareSlot (int slot)
{
    const auto slotIndex = juce::jlimit (0, 1, slot);
    const auto liveIndex = juce::jlimit (0, 1, activeSlot.load (std::memory_order_relaxed));
    auto tree = parameters.copyState().createCopy();
    attachChainStateToTree (tree);
    attachAutoEqRefToTree (tree);
    attachMultibandConfigToTree (tree);
    compareSlots[static_cast<std::size_t> (liveIndex)] = tree.createCopy();
    compareSlots[static_cast<std::size_t> (slotIndex)] = tree;
    updateCompareDirty();
}

void FirstAudioProcessor::toggleCompare()
{
    const auto prevSlot = activeSlot.load (std::memory_order_relaxed);
    const auto nextSlot = 1 - prevSlot;
    auto stateBefore = parameters.copyState().createCopy();
    attachChainStateToTree (stateBefore);
    attachAutoEqRefToTree (stateBefore);
    attachMultibandConfigToTree (stateBefore);
    auto stateAfter = compareSlots[static_cast<std::size_t> (nextSlot)].createCopy();
    if (! stateAfter.getChildWithName (mibox::chainRootId).isValid())
        attachChainStateToTree (stateAfter);
    undoManager.beginNewTransaction (nextSlot == 0 ? "Recall A" : "Recall B");
    undoManager.perform (new StateSwapAction (*this, stateBefore, stateAfter, prevSlot, nextSlot));
}

void FirstAudioProcessor::updateCompareDirty()
{
    const auto& slotA = compareSlots[0];
    const auto& slotB = compareSlots[1];
    const auto dirty = slotA.isValid() && slotB.isValid() && ! slotA.isEquivalentTo (slotB);
    compareDirty.store (dirty, std::memory_order_relaxed);
}

void FirstAudioProcessor::updateActiveCompareSlot()
{
    const auto slotIndex = static_cast<std::size_t> (
        juce::jlimit (0, 1, activeSlot.load (std::memory_order_relaxed)));

    auto liveState = parameters.copyState().createCopy();
    attachChainStateToTree (liveState);
    attachAutoEqRefToTree (liveState);
    attachMultibandConfigToTree (liveState);
    if (compareSlots[slotIndex].isEquivalentTo (liveState))
        return;

    compareSlots[slotIndex] = liveState;
    updateCompareDirty();
}

//==============================================================================
//  User presets.
//
//  A factory preset covers the machine's designed range; a user preset freezes the
//  whole machine exactly as it stands. Files are XML state trees (the same format
//  getStateInformation writes into a session) with a .miboxpreset extension, stored in
//  the per-user application data directory, so they survive plugin updates, are
//  shared by every instance and never depend on the session.
//==============================================================================
namespace
{
    juce::String sanitiseUserPresetName (const juce::String& name)
    {
        juce::String safe;
        for (const auto character : name.trim())
            if (character != '/' && character != '\\' && character != ':' && character != '?'
                && character != '*' && character != '"' && character != '<'
                && character != '>' && character != '|')
                safe += character;

        return safe.trim();
    }

    bool makeUserPresetFile (const juce::String& name, juce::String& safeName, juce::File& file)
    {
        safeName = sanitiseUserPresetName (name);
        if (safeName.isEmpty() || safeName == "." || safeName == "..")
            return false;

        auto directory = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                            .getChildFile ("MiBoX")
                            .getChildFile ("Presets");
        if (! directory.isDirectory() && ! directory.createDirectory().wasOk())
            return false;
        if (! directory.isDirectory())
            return false;

        file = directory.getChildFile (safeName + ".miboxpreset");
        return file.getParentDirectory().getFullPathName() == directory.getFullPathName();
    }
}

juce::File FirstAudioProcessor::getUserPresetDirectory()
{
    auto directory = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("MiBoX")
                       .getChildFile ("Presets");
    if (! directory.isDirectory())
        directory.createDirectory();
    return directory;
}

juce::StringArray FirstAudioProcessor::getUserPresetNames() const
{
    juce::StringArray names;
    for (const auto& entry : getUserPresetDirectory().findChildFiles (juce::File::findFiles,
                                                                      false, "*.miboxpreset"))
        names.add (entry.getFileNameWithoutExtension());
    names.sort (true);
    return names;
}

void FirstAudioProcessor::getUserPresetFlags (const juce::String& name,
                                              bool& usesInserts,
                                              bool& usesCustomOrder) const
{
    usesInserts = false;
    usesCustomOrder = false;

    juce::String safeName;
    juce::File file;
    if (! makeUserPresetFile (name, safeName, file) || ! file.existsAsFile())
        return;

    const auto xml = juce::parseXML (file);
    if (xml == nullptr)
        return;

    const auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.isValid())
        return;

    const auto chainTree = tree.getChildWithName (mibox::chainRootId);
    if (! chainTree.isValid())
        return;

    const auto decoded = mibox::chainStateFromTree (chainTree);
    usesInserts = decoded.state.hasInserts();
    std::size_t expectedSlot = 0;
    for (const auto& entry : decoded.state.order)
    {
        if (mibox::isCoreKind (entry.kind) && expectedSlot < mibox::coreKindCount)
        {
            if (static_cast<int> (entry.kind) != mibox::canonicalAudioOrder[expectedSlot])
            {
                usesCustomOrder = true;
                break;
            }
            ++expectedSlot;
        }
    }
}

bool FirstAudioProcessor::saveUserPreset (const juce::String& name)
{
    juce::String safe;
    juce::File file;
    if (! makeUserPresetFile (name, safe, file))
        return false;

    // On Windows and macOS the filesystem matches names case-insensitively, so a
    // case-variant of an existing preset would silently overwrite it. Only an
    // exact-name match is treated as an intentional overwrite; anything that
    // differs by letter case alone is refused.
    for (const auto& existing : getUserPresetNames())
        if (existing != safe && existing.equalsIgnoreCase (safe))
            return false;

    // captureState stamps the saved-state format marker, so a preset this build
    // writes never has to be migrated again.
    auto state = captureState (parameters);
    attachChainStateToTree (state);
    attachAutoEqRefToTree (state);
    attachMultibandConfigToTree (state);
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    if (xml == nullptr)
        return false;

    const auto saved = xml->writeTo (file);
    if (saved)
        markPresetClean (safe);
    return saved;
}

bool FirstAudioProcessor::applyUserPreset (const juce::String& name)
{
    juce::String safeName;
    juce::File file;
    if (! makeUserPresetFile (name, safeName, file))
        return false;

    const auto xml = juce::parseXML (file);
    if (xml == nullptr)
        return false;

    auto restored = juce::ValueTree::fromXml (*xml);
    if (! restored.isValid())
        return false;

    // Brought up to the current saved-state format before it is applied, so a preset
    // written by an older build loads the setting the user actually saved. See the
    // format note at the top of this file: the old code decided whether to rescale
    // from the stored value, and every value this plugin can store is <= 1.0 at MIX's
    // old scale, so it rewrote 50% presets as 100% and a preset saved at 1% as 50%.
    // The marker makes it a decision about the FILE rather than about the number.
    migrateStateFormat (restored);

    applyStateWithUndo (restored, "User preset: " + safeName);
    lastPresetIndex.store (-1, std::memory_order_relaxed);
    markPresetClean (safeName);
    return true;
}

bool FirstAudioProcessor::deleteUserPreset (const juce::String& name)
{
    juce::String safeName;
    juce::File file;
    if (! makeUserPresetFile (name, safeName, file) || ! file.existsAsFile())
        return false;

    const auto deleted = file.deleteFile();
    if (deleted && currentPresetName.equalsIgnoreCase (safeName))
        markPresetClean ({ });
    return deleted;
}
