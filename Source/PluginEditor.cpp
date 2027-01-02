#include "PluginProcessor.h"

#include <BinaryData.h>
#include "PluginEditor.h"

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#if JUCE_DEBUG
#include <melatonin_inspector/melatonin_inspector.h>
#endif

#include "GUI/EditorPreferences.h"
#include "GUI/PanelAssets.h"
#include "GUI/PanelPaint.h"
#include "GUI/PanelText.h"
#include "GUI/PanelTranslations.h"
#include "GUI/RenderBackend.h"

using j37panel::paletteFor;

namespace
{
    juce::File rememberedFolder (const juce::String& key)
    {
        const auto stored = j37panel::editorPreferences().getValue (key);
        if (stored.isNotEmpty())
        {
            const juce::File dir (stored);
            if (dir.isDirectory())
                return dir;
        }
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    }

    void rememberFolder (const juce::String& key, const juce::File& file)
    {
        const auto dir = file.isDirectory() ? file : file.getParentDirectory();
        if (dir.isDirectory())
        {
            j37panel::editorPreferences().setValue (key, dir.getFullPathName());
            j37panel::editorPreferences().saveIfNeeded();
        }
    }
}

//==============================================================================
//  Interface sounds
//==============================================================================
void FirstAudioProcessorEditor::attachInterfaceSounds()
{
    attachButtonSounds();
    attachSliderSounds();
    attachComboBoxSounds();
}

void FirstAudioProcessorEditor::attachButtonSounds()
{
    const auto attachVoice = [this] (juce::Button& button, UiSoundEngine::Voice voice, bool recordUndo)
    {
        const auto previous = button.onClick;
        button.onClick = [this, voice, previous, recordUndo]
        {
            uiSounds.trigger (voice);
            if (previous != nullptr)
                previous();
            if (recordUndo)
                audioProcessor.commitPendingUiSnapshotIfChanged ("Toggle Option");
        };
    };

    const std::array<juce::Button*, 14> stateButtons { {
        &bypassButton, &deltaButton, &polarityButton, &oscButton,
        &levelsButton, &modeCycleButton, &delaySyncButton, &themeButton, &copyBButton,
        &compareButton, &undoButton, &redoButton, &presetBrowserButton,
        &v4ModuleAutoGainButton
    } };
    for (auto* button : stateButtons)
    {
        const bool isUndoableToggle = (button == &polarityButton || button == &delaySyncButton);
        attachVoice (*button, UiSoundEngine::Voice::click, isUndoableToggle);
    }

    const std::array<juce::Button*, 4> transportKeys { {
        &transportStopButton, &transportPlayButton, &transportStartButton, &spindownButton
    } };
    for (auto* button : transportKeys)
        attachVoice (*button, UiSoundEngine::Voice::press, false);

    const auto utilityButtons = std::to_array<juce::Button*> ({
        &uiSoundsButton, &antiPhaseGuardButton, &reducedMotionButton, &parameterSheetButton,
        &userThemeButton, &loadNeuralButton, &clearNeuralButton, &loadIrButton,
        &clearIrButton, &loadNoiseButton, &clearNoiseButton,
        &v4EngineButton, &v4AssistButton, &v4SettingsButton, &v4IoSheetButton, &v4DrawerCloseButton,
        &antiResDeltaButton, &gateFlipButton, &v4EqDynToggleButton,
        &dehumAdaptiveButton, &dehumDeltaButton,
        &denoiseLearnButton, &denoiseAdaptiveButton, &denoiseDeltaButton,
        &unmaskDeltaButton, &spectralFreezeButton,
        &autoEqLearnButton, &autoEqLoadRefButton, &autoEqClearRefButton,
        &refLoadButton, &refListenButton, &refMatchButton, &refRewindButton, &refClearButton,
        &assistCaptureButton, &assistAnalyzeButton, &assistApplyButton, &assistUndoButton
    });
    for (auto* button : utilityButtons)
    {
        const bool isParamToggle = (button == &antiResDeltaButton || button == &gateFlipButton
                                    || button == &dehumAdaptiveButton || button == &dehumDeltaButton
                                    || button == &denoiseLearnButton || button == &denoiseAdaptiveButton
                                    || button == &denoiseDeltaButton || button == &unmaskDeltaButton
                                    || button == &spectralFreezeButton || button == &autoEqLearnButton);
        attachVoice (*button, UiSoundEngine::Voice::click, isParamToggle);
    }
    for (auto& b : v4CompModeButtons)
        attachVoice (b, UiSoundEngine::Voice::click, false);
}

void FirstAudioProcessorEditor::attachSliderSounds()
{
    for (auto& slider : controls)
    {
        slider.onValueChange = [this]
        {
            if (uiSoundTickCountdown > 0)
            {
                --uiSoundTickCountdown;
                return;
            }
            uiSoundTickCountdown = uiSoundTickGateFrames;
            uiSounds.trigger (UiSoundEngine::Voice::detent);
        };
    }
}

void FirstAudioProcessorEditor::attachComboBoxSounds()
{
    const auto playClick = [this] { uiSounds.trigger (UiSoundEngine::Voice::click); };

    for (auto* box : { &tapeTypeBox, &valveTypeBox, &pentodeTypeBox, &triodeTypeBox,
                       &transistorTypeBox, &transformerTypeBox, &digitalTypeBox,
                       &vinylTypeBox, &vinylSpeedBox, &speedBox,
                       &oversamplingBox, &delayTypeBox, &antiResModeBox, &gateModeBox,
                       &exciterOsBox, &unmaskScSourceBox, &voicesDoublerVoicesBox,
                       &voicesHarmModeBox, &autoEqTargetBox, &assistProfileBox,
                       &vinylGenerationBox, &vinylTurntableBox, &vinylCartridgeBox,
                       &v4InsertChoiceBoxes[0], &v4InsertChoiceBoxes[1],
                       &v4InsertChoiceBoxes[2] })
    {
        if (box != nullptr)
        {
            const auto previous = box->onChange;
            box->onChange = [this, playClick, previous]
            {
                if (previous != nullptr)
                    previous();
                audioProcessor.commitPendingUiSnapshotIfChanged ("Change Selection");
                playClick();
            };
        }
    }
}

//==============================================================================
//  Tooltips & Language
//==============================================================================
void FirstAudioProcessorEditor::setTip (juce::SettableTooltipClient& component,
                                        const juce::String& english)
{
    tooltipSources.push_back ({ &component, english, {} });
    component.setTooltip (xlat (english));
}

void FirstAudioProcessorEditor::setTippedSentence (juce::SettableTooltipClient& component,
                                                   const juce::String& englishSentence,
                                                   const juce::String& englishHints)
{
    tooltipSources.push_back ({ &component, englishSentence, englishHints });
    component.setTooltip (xlat (englishSentence) + xlat (englishHints));
}

void FirstAudioProcessorEditor::updateTooltips()
{
    for (const auto& source : tooltipSources)
        if (source.component != nullptr)
            source.component->setTooltip (xlat (source.english) + xlat (source.englishHints));
}

void FirstAudioProcessorEditor::applyLanguage (int languageIndex)
{
    const char* text = nullptr;
    int size = 0;

    if (languageIndex == 1)
    {
        text = BinaryData::uk_txt;
        size = BinaryData::uk_txtSize;
    }
    else
    {
        text = BinaryData::en_txt;
        size = BinaryData::en_txtSize;
    }

    juce::LocalisedStrings::setCurrentMappings (
        new juce::LocalisedStrings (juce::String::createStringFromData (text, size), false));

    languageBox.changeItemText (1, xlat ("LANGUAGE_ENGLISH"));
    languageBox.changeItemText (2, xlat ("LANGUAGE_UKRAINIAN"));
    languageBox.setSelectedId (juce::jlimit (1, 2, languageIndex + 1),
                               juce::dontSendNotification);
    languageBox.setColour (juce::ComboBox::textColourId, paletteFor (darkTheme).text);
    languageBox.repaint();

    languageLabel.setText (xlat ("LANGUAGE_CAPTION").toUpperCase(), juce::dontSendNotification);
    reducedMotionLabel.setText (xlat ("REDUCED MOTION"), juce::dontSendNotification);
    parameterSheetButton.setButtonText (xlat ("OPEN"));
    parameterSheetLabel.setText (xlat ("PARAMETERS").toUpperCase(), juce::dontSendNotification);
    v4EngineButton.setButtonText (xlat ("ENGINE"));
    v4AssistButton.setButtonText (xlat ("ASSIST"));
    v4SettingsButton.setButtonText (xlat ("SETTINGS"));
    v4DrawerCloseButton.setButtonText (xlat ("CLOSE"));
    v4BackButton.setButtonText (xlat ("< CHAIN"));
    v4BypassInsertButton.setButtonText (xlat ("BYPASS"));
    v4ModuleAutoGainButton.setButtonText (xlat ("AUTO GAIN"));
    v4RemoveInsertButton.setButtonText (xlat ("REMOVE"));
    v4ResetModuleButton.setButtonText (xlat ("RESET"));
    v4ResetOrderButton.setButtonText (xlat ("RESET ORDER"));
    v4RestoreChainButton.setButtonText (xlat ("RESTORE DEFAULT CHAIN"));
    v4ThemeDrawerLabel.setText (xlat ("THEME"), juce::dontSendNotification);
    v4ModeDrawerLabel.setText (xlat ("MODE"), juce::dontSendNotification);
    v4GuideDrawerLabel.setText (xlat ("HELP"), juce::dontSendNotification);
    if (v4SelectedIsInsert())
    {
        const auto& entry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
        if (! v4SelectedIsEq())
            configureV4InsertSliders (entry.kind, entry.instance);
    }
    bypassButton.setButtonText (xlat ("BYPASS"));
    levelsButton.setButtonText (xlat ("LEVELS"));
    guideButton.setButtonText (xlat ("GUIDE"));
    for (std::size_t c = 0; c < j37panel::numContainers; ++c)
        v4CoreRestoreButtons[c].setButtonText (
            juce::String ("+ ") + xlat (j37panel::containerSpecs[c].name));
    parameterSheet.reset();
    refreshModeButtonCaption();
    syncDiceButtonVisualState();
    constexpr const char* pickerCatLabels[6] { "ALL", "SAT", "MOD", "FILTER", "FX", "INS" };
    for (std::size_t cat = 0; cat < v4PickerCategoryButtons.size(); ++cat)
        v4PickerCategoryButtons[cat].setButtonText (xlat (pickerCatLabels[cat]));
    lastShownNeuralStatus = {};
    lastShownIrStatus = {};
    lastShownNoiseStatus = {};
    lastShownAntiPhase = {};
    antiPhaseReadout.setText (xlat ("clean"), juce::dontSendNotification);

    updateTooltips();
    syncV4RackFromProcessor();
    updateV4SelectionWidgets();
    refreshV4ModulePresetPillCaption();
    if (v4ModulePresetPopover != nullptr)
        v4ModulePresetPopover->setLabels (xlat ("RESET TO DEFAULT"),
                                          xlat ("Click to audition"),
                                          xlat ("ALL"));
    refreshV4PresetPillCaption();
    refreshStatusLabel (currentBypassDisplay);
    resized();
    repaint();
}

//==============================================================================
//  File Loaders (Neural Model / IR Cabinet / Surface-Noise Print)
//==============================================================================
void FirstAudioProcessorEditor::openStageMix (const juce::String& parameterId)
{
    if (auto* parameter = audioProcessor.parameters.getParameter (parameterId))
        if (parameter->getValue() <= 1.0e-6f)
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (1.0f);
            parameter->endChangeGesture();
        }
}

void FirstAudioProcessorEditor::loadNeuralModelFromFile()
{
    if (neuralFileChooser.active)
        return;

    auto chooser = std::make_shared<juce::FileChooser> (
        xlat ("Load a neural model"),
        rememberedFolder ("lastModelFolder"),
        "*.json;*.rtn;*.nam;*");
    neuralFileChooser.chooser = chooser;
    neuralFileChooser.active = true;

    const auto browserFlags = juce::FileBrowserComponent::openMode
                            | juce::FileBrowserComponent::canSelectFiles;

    chooser->launchAsync (browserFlags,
        [safeThis = juce::Component::SafePointer<FirstAudioProcessorEditor> (this), chooser]
        (const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;
        auto& editor = *safeThis;
        if (editor.neuralFileChooser.chooser != chooser)
            return;
        editor.neuralFileChooser = {};
        const auto file = fc.getResult();
        if (! file.existsAsFile())
            return;
        editor.loadNeuralModelFile (file);
    });
}

void FirstAudioProcessorEditor::loadNeuralModelFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return;

    const auto previousName = audioProcessor.getLoadedNeuralName();
    audioProcessor.setLoadedNeuralName (file.getFileNameWithoutExtension());
    rememberFolder ("lastModelFolder", file);

    const auto isNam = file.hasFileExtension (".nam");
    const auto text = file.loadFileAsString();
    const bool loaded = isNam ? audioProcessor.loadNamModel (text)
                              : audioProcessor.loadNeuralModel (text);

    if (! loaded)
    {
        audioProcessor.setLoadedNeuralName (previousName);
        neuralStatusReason = audioProcessor.lastLoadError();
        neuralStatusDetail = audioProcessor.lastLoadDetail();
        lastShownNeuralStatus = {};
        refreshNeuralStatus();
        return;
    }

    neuralStatusReason = {};
    neuralStatusDetail = {};
    lastShownNeuralStatus = {};
    openStageMix ("neural_mix");
    refreshNeuralStatus();
}

void FirstAudioProcessorEditor::loadIrFromFile()
{
    if (irFileChooser.active)
        return;

    auto chooser = std::make_shared<juce::FileChooser> (
        xlat ("Load an impulse response"),
        rememberedFolder ("lastIrFolder"),
        "*.wav;*.aif;*.aiff;*");
    irFileChooser.chooser = chooser;
    irFileChooser.active = true;

    const auto browserFlags = juce::FileBrowserComponent::openMode
                            | juce::FileBrowserComponent::canSelectFiles;

    chooser->launchAsync (browserFlags,
        [safeThis = juce::Component::SafePointer<FirstAudioProcessorEditor> (this), chooser]
        (const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;
        auto& editor = *safeThis;
        if (editor.irFileChooser.chooser != chooser)
            return;
        editor.irFileChooser = {};
        const auto file = fc.getResult();
        if (! file.existsAsFile())
            return;
        editor.loadIrFile (file);
    });
}

void FirstAudioProcessorEditor::loadIrFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return;

    const auto previousName = audioProcessor.getLoadedIrName();
    audioProcessor.setLoadedIrName (file.getFileNameWithoutExtension());
    rememberFolder ("lastIrFolder", file);

    if (! audioProcessor.loadIrFile (file))
    {
        audioProcessor.setLoadedIrName (previousName);
        irStatusReason = audioProcessor.lastLoadError();
        irStatusDetail = audioProcessor.lastLoadDetail();
        lastShownIrStatus = {};
        refreshIrStatus();
        return;
    }

    irStatusReason = {};
    irStatusDetail = {};
    lastShownIrStatus = {};
    openStageMix ("ir_mix");
    refreshIrStatus();
}

void FirstAudioProcessorEditor::loadAutoEqRefFromFile()
{
    if (autoEqRefFileChooser.active)
        return;

    auto chooser = std::make_shared<juce::FileChooser> (
        xlat ("Load a reference track"),
        rememberedFolder ("lastAutoEqRefFolder"),
        "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    autoEqRefFileChooser.chooser = chooser;
    autoEqRefFileChooser.active = true;

    const auto browserFlags = juce::FileBrowserComponent::openMode
                            | juce::FileBrowserComponent::canSelectFiles;

    chooser->launchAsync (browserFlags,
        [safeThis = juce::Component::SafePointer<FirstAudioProcessorEditor> (this), chooser]
        (const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;
        auto& editor = *safeThis;
        if (editor.autoEqRefFileChooser.chooser != chooser)
            return;
        editor.autoEqRefFileChooser = {};
        const auto file = fc.getResult();
        if (! file.existsAsFile())
            return;
        editor.loadAutoEqRefFile (file);
    });
}

void FirstAudioProcessorEditor::loadAutoEqRefFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return;
    rememberFolder ("lastAutoEqRefFolder", file);
    if (audioProcessor.loadAutoEqReferenceFile (file))
    {
        if (auto* p = audioProcessor.parameters.getParameter ("autoeq_target"))
            p->setValueNotifyingHost (0.0f); // Switch to Reference target
        refreshV4ModuleVisualStage();
    }
}

void FirstAudioProcessorEditor::loadNoisePrintFromFile()
{
    if (noiseFileChooser.active)
        return;

    auto chooser = std::make_shared<juce::FileChooser> (
        xlat ("Load a surface-noise print"),
        rememberedFolder ("lastNoiseFolder"),
        "*.wav;*");
    noiseFileChooser.chooser = chooser;
    noiseFileChooser.active = true;

    const auto browserFlags = juce::FileBrowserComponent::openMode
                            | juce::FileBrowserComponent::canSelectFiles;

    chooser->launchAsync (browserFlags,
        [safeThis = juce::Component::SafePointer<FirstAudioProcessorEditor> (this), chooser]
        (const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;
        auto& editor = *safeThis;
        if (editor.noiseFileChooser.chooser != chooser)
            return;
        editor.noiseFileChooser = {};
        const auto file = fc.getResult();
        if (! file.existsAsFile())
            return;
        editor.loadNoisePrintFile (file);
    });
}

void FirstAudioProcessorEditor::loadNoisePrintFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return;

    rememberFolder ("lastNoiseFolder", file);
    audioProcessor.loadNoiseFile (file);
    noiseStatusReason = {};
    lastShownNoiseStatus = {};
    refreshNoiseStatus();
}

//==============================================================================
//  Meter Rail Visibility
//==============================================================================
void FirstAudioProcessorEditor::setLevelsVisible (bool visible)
{
    if (levelsVisible == visible)
        return;

    levelsVisible = visible;
    j37panel::rememberMetersVisible (visible);
    resized();
    repaint();
}

void FirstAudioProcessorEditor::updateLevelsVisibility()
{
    const auto touchLayout = mibox::ui::isTouchFormFactor (
        mibox::ui::resolveFormFactor (getWidth(), getHeight()));
    const auto showMeters = levelsVisible && ! touchLayout;

    const std::array<juce::Component*, 4> meters { {
        &inputMeter, &outputMeter, &compressorMeterIn, &compressorMeterOut
    } };
    for (auto* meter : meters)
        meter->setVisible (showMeters);
}

//==============================================================================
//  Constructor & Destructor
//==============================================================================
FirstAudioProcessorEditor::FirstAudioProcessorEditor (FirstAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    j37diag::note ("editor: constructor begin");

    themeChoice = j37panel::rememberedThemeChoice();
    levelsVisible = j37panel::rememberedMetersVisible();
    j37panel::userPalette = j37panel::rememberedUserPalette();
    j37panel::assets::activeBackground = j37panel::rememberedBackground();
    j37panel::activePatinaEnabled = j37panel::rememberedPatinaEnabled();
    j37panel::activeReducedMotion = j37panel::rememberedReducedMotion();
    uiScalePercent = j37panel::rememberedUiScale();

    audioProcessor.setOscPanelOpen (true);

    setUpWindowAndSize();
    createDebugInspector();
    setUpLanguageAndTuning();
    setUpTooltips();
    stylePanelLabels();
    setUpControlStrip();
    setUpDeckSelectors();
    setUpTopSwitches();
    setUpOversamplingAndInstrument();
    setUpVinylSelectors();
    setUpTransportRow();
    setUpDelayRow();
    setUpModeSwitches();
    setUpSettingsSwitches();
    setUpModelButtons();
    setUpInlineLists();
    setUpWorkflowButtons();
    setUpSceneAndMeters();
    setUpV4Shell();
    updateLevelsVisibility();
    applyUiScaleToLabels();
    if (getWidth() > 0 && getHeight() > 0)
        resized();
    setUpOpenGlRendering();
    finishConstruction();

    j37diag::note ("editor: constructor end, the window is ready to paint");
}

FirstAudioProcessorEditor::~FirstAudioProcessorEditor()
{
    teardownTrace.begin();

    auto& guard = j37diag::shutdownWatchdog();
    if (j37diag::enabled())
    {
        j37diag::recordThread (j37diag::ThreadSlot::message);
        j37diag::note ("editor dtor: begin");
    }

    j37panel::rememberEditorSize ({ getWidth(), getHeight() });
    rememberPanelAppearance();

    audioProcessor.setOscBallState (oscRing.ballState());
    audioProcessor.setOscPanelOpen (false);
    audioProcessor.setAutoTuneMonitorActive (false);
    audioProcessor.setSubfundMonitorActive (false);

    guard.phase ("editor dtor: stop the timer");
    stopTimer();

    guard.phase ("editor dtor: shut down the native scene");
    shutDownNativeScene();

    guard.phase ("editor dtor: detach the deck's context");
    tapeScene.setSceneEnabled (false);

    guard.phase ("editor dtor: detach the panel's context");
    openGLContext.detach();
    appliedSwapInterval = -1;
    guard.phase ("editor dtor: contexts released");

    guard.phase ("editor dtor: release file choosers");
    neuralFileChooser.reset();
    irFileChooser.reset();
    noiseFileChooser.reset();
    randomButton.removeMouseListener (&v4DiceHoverBridge);
    removeMouseListener (&v4DiceHoverBridge);
    for (auto& s : controls)
        s.removeMouseListener (&knobContextMenu);
    for (auto& s : v4InsertSliders)
        s.removeMouseListener (&knobContextMenu);
    for (auto& s : v4MasterSliders)
        s.removeMouseListener (&knobContextMenu);
    v4ModuleMixSlider.removeMouseListener (&knobContextMenu);
    v4ModuleStLinkSlider.removeMouseListener (&knobContextMenu);
    neuralFileChooser = {};
    irFileChooser = {};
    noiseFileChooser = {};

    guard.phase ("editor dtor: clear look-and-feels");
    for (auto& slider : controls)
        slider.setLookAndFeel (nullptr);
    for (auto& slider : autoTuneControls)
        slider.setLookAndFeel (nullptr);

    tapeTypeBox.setLookAndFeel (nullptr);
    valveTypeBox.setLookAndFeel (nullptr);
    transformerTypeBox.setLookAndFeel (nullptr);
    digitalTypeBox.setLookAndFeel (nullptr);
    vinylTypeBox.setLookAndFeel (nullptr);
    vinylSpeedBox.setLookAndFeel (nullptr);
    speedBox.setLookAndFeel (nullptr);
    bypassButton.setLookAndFeel (nullptr);
    deltaButton.setLookAndFeel (nullptr);
    themeButton.setLookAndFeel (nullptr);
    copyBButton.setLookAndFeel (nullptr);
    compareButton.setLookAndFeel (nullptr);
    undoButton.setLookAndFeel (nullptr);
    redoButton.setLookAndFeel (nullptr);
    polarityButton.setLookAndFeel (nullptr);
    oscButton.setLookAndFeel (nullptr);
    levelsButton.setLookAndFeel (nullptr);
    oversamplingBox.setLookAndFeel (nullptr);
    pentodeTypeBox.setLookAndFeel (nullptr);
    triodeTypeBox.setLookAndFeel (nullptr);
    transistorTypeBox.setLookAndFeel (nullptr);
    vinylGenerationBox.setLookAndFeel (nullptr);
    vinylTurntableBox.setLookAndFeel (nullptr);
    vinylCartridgeBox.setLookAndFeel (nullptr);
    uiSoundsButton.setLookAndFeel (nullptr);
    antiPhaseGuardButton.setLookAndFeel (nullptr);
    reducedMotionButton.setLookAndFeel (nullptr);
    diPadBox.setLookAndFeel (nullptr);
    tracksBox.setLookAndFeel (nullptr);
    riderAutoButton.setLookAndFeel (nullptr);
    riderModeBox.setLookAndFeel (nullptr);
    limiterModeBox.setLookAndFeel (nullptr);
    clipperSoftButton.setLookAndFeel (nullptr);
    clipperCurveBox.setLookAndFeel (nullptr);
    antiResModeBox.setLookAndFeel (nullptr);
    antiResDeltaButton.setLookAndFeel (nullptr);
    gateModeBox.setLookAndFeel (nullptr);
    gateFlipButton.setLookAndFeel (nullptr);
    dehumAdaptiveButton.setLookAndFeel (nullptr);
    dehumDeltaButton.setLookAndFeel (nullptr);
    denoiseLearnButton.setLookAndFeel (nullptr);
    denoiseAdaptiveButton.setLookAndFeel (nullptr);
    denoiseDeltaButton.setLookAndFeel (nullptr);
    exciterOsBox.setLookAndFeel (nullptr);
    unmaskScSourceBox.setLookAndFeel (nullptr);
    unmaskDeltaButton.setLookAndFeel (nullptr);
    spectralFreezeButton.setLookAndFeel (nullptr);
    autoEqTargetBox.setLookAndFeel (nullptr);
    autoEqLearnButton.setLookAndFeel (nullptr);
    autoEqLoadRefButton.setLookAndFeel (nullptr);
    autoEqClearRefButton.setLookAndFeel (nullptr);
    voicesDoublerVoicesBox.setLookAndFeel (nullptr);
    voicesHarmModeBox.setLookAndFeel (nullptr);
    transportStopButton.setLookAndFeel (nullptr);
    transportPlayButton.setLookAndFeel (nullptr);
    transportStartButton.setLookAndFeel (nullptr);
    spindownButton.setLookAndFeel (nullptr);
    delayTypeBox.setLookAndFeel (nullptr);
    delaySyncButton.setLookAndFeel (nullptr);
    modeCycleButton.setLookAndFeel (nullptr);
    presetBrowserButton.setLookAndFeel (nullptr);
    parameterSheetButton.setLookAndFeel (nullptr);
    userThemeButton.setLookAndFeel (nullptr);
    guideButton.setLookAndFeel (nullptr);
    randomButton.setLookAndFeel (nullptr);
    languageBox.setLookAndFeel (nullptr);
    uiScaleBox.setLookAndFeel (nullptr);
    backendBox.setLookAndFeel (nullptr);
    tuningTonicBox.setLookAndFeel (nullptr);
    tuningModeBox.setLookAndFeel (nullptr);
    loadNeuralButton.setLookAndFeel (nullptr);
    clearNeuralButton.setLookAndFeel (nullptr);
    loadIrButton.setLookAndFeel (nullptr);
    clearIrButton.setLookAndFeel (nullptr);
    loadNoiseButton.setLookAndFeel (nullptr);
    clearNoiseButton.setLookAndFeel (nullptr);

    v4EngineButton.setLookAndFeel (nullptr);
    v4AssistButton.setLookAndFeel (nullptr);
    v4SettingsButton.setLookAndFeel (nullptr);
    refLoadButton.setLookAndFeel (nullptr);
    refListenButton.setLookAndFeel (nullptr);
    refMatchButton.setLookAndFeel (nullptr);
    refRewindButton.setLookAndFeel (nullptr);
    refClearButton.setLookAndFeel (nullptr);
    assistProfileBox.setLookAndFeel (nullptr);
    assistCaptureButton.setLookAndFeel (nullptr);
    assistAnalyzeButton.setLookAndFeel (nullptr);
    assistApplyButton.setLookAndFeel (nullptr);
    assistUndoButton.setLookAndFeel (nullptr);
    v4IoSheetButton.setLookAndFeel (nullptr);
    v4DrawerCloseButton.setLookAndFeel (nullptr);
    for (auto& b : v4PickerCategoryButtons)
        b.setLookAndFeel (nullptr);
    for (auto& b : v4PickerZoneButtons)
        b.setLookAndFeel (nullptr);
    v4BackButton.setLookAndFeel (nullptr);
    v4MoveLeftButton.setLookAndFeel (nullptr);
    v4MoveRightButton.setLookAndFeel (nullptr);
    v4BypassInsertButton.setLookAndFeel (nullptr);
    v4RemoveInsertButton.setLookAndFeel (nullptr);
    v4ResetModuleButton.setLookAndFeel (nullptr);
    // Remove from v4ModulePresetButton before destroying v4ModulePresetMouseBridge
    v4ModulePresetButton.removeMouseListener (&v4ModulePresetMouseBridge);
    v4ModulePresetButton.setLookAndFeel (nullptr);
    v4ResetOrderButton.setLookAndFeel (nullptr);
    v4MonitorMonoButton.setLookAndFeel (nullptr);
    v4MonitorDimButton.setLookAndFeel (nullptr);
    v4RestoreChainButton.setLookAndFeel (nullptr);
    v4EqTypeBox.setLookAndFeel (nullptr);
    v4EqAddBandButton.setLookAndFeel (nullptr);
    v4EqRemoveBandButton.setLookAndFeel (nullptr);
    v4EqFlatButton.setLookAndFeel (nullptr);
    v4EqDynToggleButton.setLookAndFeel (nullptr);
    for (auto& b : v4CompModeButtons)
        b.setLookAndFeel (nullptr);
    for (auto& b : v4PickerButtons)
        b.setLookAndFeel (nullptr);
    for (auto& b : v4CoreRestoreButtons)
        b.setLookAndFeel (nullptr);
    for (auto& b : v4SubViewButtons)
        b.setLookAndFeel (nullptr);
    v4ModuleMixSlider.setLookAndFeel (nullptr);
    v4ModuleStLinkSlider.setLookAndFeel (nullptr);
    v4ModuleAutoGainButton.setLookAndFeel (nullptr);
    v4EqFreqSlider.setLookAndFeel (nullptr);
    v4EqGainSlider.setLookAndFeel (nullptr);
    v4EqQSlider.setLookAndFeel (nullptr);
    v4EqDynSlider.setLookAndFeel (nullptr);
    v4EqThreshSlider.setLookAndFeel (nullptr);
    v4EqOutSlider.setLookAndFeel (nullptr);
    v4PresetPrevButton.setLookAndFeel (nullptr);
    v4PresetNextButton.setLookAndFeel (nullptr);
    for (auto& box : v4InsertChoiceBoxes)
        box.setLookAndFeel (nullptr);
    v4InsertToggleButton.setLookAndFeel (nullptr);
    for (auto& s : v4InsertSliders)
        s.setLookAndFeel (nullptr);
    for (auto& s : v4MasterSliders)
        s.setLookAndFeel (nullptr);
    if (presetBrowserOverlay != nullptr)
        presetBrowserOverlay->setLookAndFeel (nullptr);

    guard.phase ("editor dtor: look-and-feels cleared");

    if (savePresetWindow != nullptr)
        savePresetWindow->exitModalState (0);
    savePresetWindow.reset();

#if JUCE_DEBUG
    inspector.reset();
#endif

    guard.phase ("editor dtor: body done, members follow");
}

void FirstAudioProcessorEditor::parentHierarchyChanged()
{
    if (! titleIconSet)
        if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
        {
            if (const auto& mark = j37panel::assets::cachedImage ("brand_mark_png");
                mark.isValid())
            {
                window->setIcon (mark);
                titleIconSet = true;
            }
        }

    juce::AudioProcessorEditor::parentHierarchyChanged();

    if (v4Bounds.topBar.empty() && getWidth() > 0 && getHeight() > 0)
        resized();
}

void FirstAudioProcessorEditor::invalidateTransientSelectionState()
{
    closeV4ModulePresetPopover();
    closeDicePopover();
    v4LastMiniPresetIndex.clear();
    v4SoloActive = false;
    v4PreSoloBypassedCore.clear();
    v4PreSoloInsertBypass.clear();
    refreshV4ModulePresetPillCaption();
}

void FirstAudioProcessorEditor::performEditorUndo()
{
    if (audioProcessor.getUndoManager().canUndo())
        audioProcessor.getUndoManager().undo();
    invalidateTransientSelectionState();
    updateWorkflowButtons();
    syncV4RackFromProcessor();
    updateV4SelectionWidgets();
    syncV4ActiveControlsFromApvts();
    if (v4SelectedIsEq() && v4SelectedIndex >= 0
        && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
    {
        loadV4EqFromApvts (v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance);
    }
    refreshV4ModuleVisualStage();
    refreshV4PresetPillCaption();
    resized();
    repaint();
}

void FirstAudioProcessorEditor::performEditorRedo()
{
    if (audioProcessor.getUndoManager().canRedo())
        audioProcessor.getUndoManager().redo();
    invalidateTransientSelectionState();
    updateWorkflowButtons();
    syncV4RackFromProcessor();
    updateV4SelectionWidgets();
    syncV4ActiveControlsFromApvts();
    if (v4SelectedIsEq() && v4SelectedIndex >= 0
        && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
    {
        loadV4EqFromApvts (v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance);
    }
    refreshV4ModuleVisualStage();
    refreshV4PresetPillCaption();
    resized();
    repaint();
}

bool FirstAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    const bool textFocused = dynamic_cast<juce::TextEditor*> (
                                 juce::Component::getCurrentlyFocusedComponent()) != nullptr;
    const auto commandDown = key.getModifiers().isCommandDown();
    if (commandDown && (key.isKeyCode ('P') || key.isKeyCode ('F')))
    {
        togglePresetBrowser();
        return true;
    }
    if (key == juce::KeyPress::escapeKey)
    {
        if (v4ModulePresetPopoverOpen)
        {
            closeV4ModulePresetPopover();
            return true;
        }
        if (v4DicePopoverOpen)
        {
            closeDicePopover();
            return true;
        }
        if (presetBrowserOverlay != nullptr && presetBrowserOverlay->isVisible())
        {
            togglePresetBrowser();
            return true;
        }
        if (parameterSheet != nullptr && parameterSheet->isOpen())
        {
            parameterSheet->close();
            return true;
        }
        if (helpSheet != nullptr && helpSheet->isOpen())
        {
            helpSheet->close();
            return true;
        }
        if (v4ActiveDrawer != 0)
        {
            toggleV4Drawer (0);
            return true;
        }
        if (v4PickerOpen)
        {
            v4PickerOpen = false;
            resized();
            repaint();
            return true;
        }
        if (v4PortraitDetailOpen)
        {
            v4PortraitDetailOpen = false;
            resized();
            repaint();
            return true;
        }
    }

    // Never steal typing or native text undo/redo while any TextEditor holds focus.
    if (textFocused)
        return false;

    const auto keyCode = key.getKeyCode();
    const auto textChar = key.getTextCharacter();
    const bool isZ = key.isKeyCode ('Z') || key.isKeyCode ('z') || keyCode == 26
                     || textChar == 'z' || textChar == 'Z' || textChar == 26;
    const bool isY = key.isKeyCode ('Y') || key.isKeyCode ('y') || keyCode == 25
                     || textChar == 'y' || textChar == 'Y' || textChar == 25;
    if (commandDown && isY)
    {
        performEditorRedo();
        return true;
    }
    if (commandDown && isZ)
    {
        if (key.getModifiers().isShiftDown())
            performEditorRedo();
        else
            performEditorUndo();
        return true;
    }

    const auto altDown = key.getModifiers().isAltDown();
    const auto shiftDown = key.getModifiers().isShiftDown();

    // DAW-safe Alt-modified module & monitor shortcuts (never bare letters or Space)
    if (altDown && ! commandDown)
    {
        const int code = key.getKeyCode();
        if (code == 'B' || code == 'b')
        {
            toggleV4BypassAt (v4SelectedIndex);
            return true;
        }
        if (code == 'S' || code == 's')
        {
            toggleV4SoloAt (v4SelectedIndex);
            return true;
        }
        if (code == 'A' || code == 'a')
        {
            audioProcessor.toggleCompare();
            invalidateTransientSelectionState();
            updateWorkflowButtons();
            syncV4RackFromProcessor();
            updateV4SelectionWidgets();
            syncV4ActiveControlsFromApvts();
            if (v4SelectedIsEq() && v4SelectedIndex >= 0
                && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
                loadV4EqFromApvts (v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance);
            refreshV4ModuleVisualStage();
            return true;
        }
        if (code == 'R' || code == 'r')
        {
            resetV4SelectedModule();
            return true;
        }
        if (code == 'M' || code == 'm')
        {
            const bool next = ! audioProcessor.isMonitorMono();
            audioProcessor.setMonitorMono (next);
            v4MonitorMonoButton.setToggleState (next, juce::dontSendNotification);
            v4MonitorMonoButton.repaint();
            return true;
        }
        if (code == 'D' || code == 'd')
        {
            const bool next = ! audioProcessor.isMonitorDim();
            audioProcessor.setMonitorDim (next);
            v4MonitorDimButton.setToggleState (next, juce::dontSendNotification);
            v4MonitorDimButton.repaint();
            return true;
        }
    }

    // Arrow keys navigate rack modules; Shift+Arrow reorders the active module
    if (! commandDown && ! altDown && ! v4RackEntries.empty())
    {
        if (key.getKeyCode() == juce::KeyPress::leftKey)
        {
            if (shiftDown)
                moveV4Selected (-1);
            else if (v4SelectedIndex > 0)
                selectV4RackEntry (v4SelectedIndex - 1);
            return true;
        }
        if (key.getKeyCode() == juce::KeyPress::rightKey)
        {
            if (shiftDown)
                moveV4Selected (1);
            else if (v4SelectedIndex + 1 < static_cast<int> (v4RackEntries.size()))
                selectV4RackEntry (v4SelectedIndex + 1);
            return true;
        }
    }

    // Number keys 1..9 and 0 jump straight to rack slots 0..9 when no modifier is held.
    if (! commandDown && ! altDown && ! shiftDown)
    {
        const int code = key.getKeyCode();
        if (code >= '1' && code <= '9')
        {
            const int idx = code - '1';
            if (idx < static_cast<int> (v4RackEntries.size()))
            {
                selectV4RackEntry (idx);
                return true;
            }
        }
        else if (code == '0' && v4RackEntries.size() >= 10)
        {
            selectV4RackEntry (9);
            return true;
        }
    }

    return Component::keyPressed (key);
}

void FirstAudioProcessorEditor::resized()
{
    rebuildPanelTextureLayers();
    customLookAndFeel.setPanelHeight (getHeight());
    inlineLookAndFeel.setPanelHeight (getHeight());

    const auto touchLayout = mibox::ui::isTouchFormFactor (
        mibox::ui::resolveFormFactor (getWidth(), getHeight()));
    const auto touchChanged = touchLayout != phoneLayoutActive;
    phoneLayoutActive = touchLayout;

    layoutV4Shell();

    if (renderSetupComplete && touchChanged)
        applyRenderBackend (renderBackendChoice);
}

void FirstAudioProcessorEditor::syncDiceButtonVisualState()
{
    const int modeInt = static_cast<int> (diceMode);
    randomButton.getProperties().set ("mibox_dice_mode", modeInt);
    randomButton.repaint();
    if (presetBrowserOverlay != nullptr)
        presetBrowserOverlay->setDiceMode (modeInt);

    if (v4DicePopover != nullptr)
    {
        v4DicePopover->setSelectedMode (modeInt);
        v4DicePopover->setLabels (xlat ("DICE MODE"),
                                  xlat ("PINNED"),
                                  xlat ("SUBTLE"),
                                  xlat ("CREATIVE"),
                                  xlat ("CHAOS"),
                                  xlat ("ALL+MAX"));
    }
}

void FirstAudioProcessorEditor::openDicePopover (bool pinImmediately)
{
    if (v4DicePopover == nullptr || ! randomButton.isVisible())
        return;

    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    const bool wasOpen = v4DicePopoverOpen;
    v4DicePopoverOpen = true;
    v4DiceLeaveStartMs = 0.0;
    if (! wasOpen)
        v4DiceHoverStartMs = nowMs;
    if (pinImmediately)
        v4DicePopoverPinned = true;

    randomButton.setTooltip ({}); // Prevent tooltip overlapping the floating popover
    syncDiceButtonVisualState();
    v4DicePopover->setPinState (v4DicePopoverPinned, v4DicePopoverPinned ? 1.0f : 0.0f);

    const int popW = mibox::ui::DiceModePopover::preferredWidth;
    const int popH = mibox::ui::DiceModePopover::preferredHeight;
    const int anchorCenterX = randomButton.getBounds().getCentreX();
    const int popX = juce::jlimit (6, juce::jmax (6, getWidth() - popW - 6),
                                   anchorCenterX - popW + 26);
    const int popY = juce::jmin (juce::jmax (6, getHeight() - popH - 6),
                                 randomButton.getBottom() + 4);
    v4DicePopover->setBounds (popX, popY, popW, popH);
    v4DicePopover->setAnchorX (static_cast<float> (anchorCenterX - popX));
    v4DicePopover->setVisible (true);
    v4DicePopover->toFront (false);
}

void FirstAudioProcessorEditor::closeDicePopover()
{
    if (! v4DicePopoverOpen && (v4DicePopover == nullptr || ! v4DicePopover->isVisible()))
        return;

    v4DicePopoverOpen = false;
    v4DicePopoverPinned = false;
    v4DiceHoverStartMs = 0.0;
    v4DiceLeaveStartMs = 0.0;
    if (v4DicePopover != nullptr)
    {
        v4DicePopover->setPinState (false, 0.0f);
        v4DicePopover->setVisible (false);
    }
    randomButton.setTooltip (xlat ("RND (Dice) - click to randomise using the active mode. "
                                   "Hover over the die to open the mode selector (SUBTLE, "
                                   "CREATIVE, CHAOS, ALL+MAX); keep hovering briefly to pin it. "
                                   "Safety, engine, and output controls stay protected."));
}

void FirstAudioProcessorEditor::updateDicePopoverState()
{
    if (! v4DicePopoverOpen || v4DicePopover == nullptr)
        return;
    if (v4DicePopoverPinned)
        return;

    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    const auto screenPos = juce::Desktop::getInstance().getMainMouseSource().getScreenPosition().roundToInt();
    const auto localPos = getLocalPoint (nullptr, screenPos);
    const bool overDice = randomButton.getBounds().expanded (4, 6).contains (localPos);
    const bool overPop = v4DicePopover->getBounds().expanded (4, 6).contains (localPos);
    const bool insideBridge = (localPos.y >= randomButton.getY()
                               && localPos.y <= v4DicePopover->getY() + 10
                               && localPos.x >= juce::jmin (randomButton.getX(), v4DicePopover->getX())
                               && localPos.x <= juce::jmax (randomButton.getRight(), v4DicePopover->getRight()));

    if (overDice || overPop || insideBridge)
    {
        v4DiceLeaveStartMs = 0.0;
        if (v4DiceHoverStartMs <= 0.0)
            v4DiceHoverStartMs = nowMs;
        const float progress = static_cast<float> ((nowMs - v4DiceHoverStartMs) / 600.0);
        if (progress >= 1.0f)
        {
            v4DicePopoverPinned = true;
            v4DicePopover->setPinState (true, 1.0f);
        }
        else
        {
            v4DicePopover->setPinState (false, progress);
        }
    }
    else
    {
        if (v4DiceLeaveStartMs <= 0.0)
            v4DiceLeaveStartMs = nowMs;
        else if (nowMs - v4DiceLeaveStartMs >= 220.0)
            closeDicePopover();
    }
}

void FirstAudioProcessorEditor::randomiseAllParameters()
{
    randomiseAllParametersWithMode (diceMode);
}

void FirstAudioProcessorEditor::randomiseAllParametersWithMode (DiceMode mode)
{
    auto& random = juce::Random::getSystemRandom();

    const auto alwaysProtected = std::to_array<const char*> ({
        "bypass", "delta", "polarity", "osc_on",
        "transport", "spindown", "ui_sounds", "language", "lofi_mode",
        "modern_mode", "anti_phase_guard", "oversampling", "output",
        "util_invert_l", "util_invert_r", "util_mono", "util_swap_lr",
        "util_ms_mode", "util_dc_block", "dither_on", "dither_bits", "dither_shaping",
        "dehum_adaptive", "dehum_delta", "denoise_learn", "denoise_adaptive", "denoise_delta",
        "exciter_os", "unmask_sc_source", "unmask_delta", "voices_harm_mode", "spectral_freeze",
        "autoeq_target", "autoeq_learn"
    });
    const bool protectGlobalGain = (mode == DiceMode::subtle || mode == DiceMode::creative);

    const auto isProtectedId = [&] (const juce::String& id) -> bool
    {
        if (id.endsWith ("_autogain") || id.endsWith ("_st_link"))
            return true;
        for (const char* p : alwaysProtected)
            if (id == p)
                return true;
        if (protectGlobalGain && (id == "input" || id == "stereo_width"))
            return true;
        return false;
    };

    // Build parameter -> owning core ModuleKind lookup map
    auto ownerOfParam = [] (const juce::String& id) -> int
    {
        for (std::size_t c = 0; c < j37panel::numContainers; ++c)
        {
            const auto& spec = j37panel::containerSpecs[c];
            for (std::size_t k = 0; k < spec.count; ++k)
            {
                const auto cIdx = spec.controls[k];
                if (cIdx < controlCount && id == j37panel::controlSpecs[cIdx].id)
                    return static_cast<int> (c);
            }
            const auto mixId = juce::String ("core_") + mibox::moduleKindName (static_cast<mibox::ModuleKind> (c)) + "_mix";
            if (id == mixId)
                return static_cast<int> (c);
        }
        if (id == "tape_type" || id == "speed" || id == "tracks")
            return static_cast<int> (mibox::ModuleKind::tape);
        if (id.startsWith ("delay_"))
            return static_cast<int> (mibox::ModuleKind::delay);
        if (id.startsWith ("reverb_"))
            return static_cast<int> (mibox::ModuleKind::space);
        if (id.startsWith ("vinyl_"))
            return static_cast<int> (mibox::ModuleKind::vinyl);
        if (id.startsWith ("autotune_") || id.startsWith ("tuning_"))
            return static_cast<int> (mibox::ModuleKind::autotune);
        if (id == "di_pad")
            return static_cast<int> (mibox::ModuleKind::diBox);
        if (id.startsWith ("rider_"))
            return static_cast<int> (mibox::ModuleKind::rider);
        if (id.startsWith ("limiter_"))
            return static_cast<int> (mibox::ModuleKind::limiter);
        if (id.startsWith ("clipper_"))
            return static_cast<int> (mibox::ModuleKind::clipper);
        if (id.startsWith ("anti_res_"))
            return static_cast<int> (mibox::ModuleKind::antiResonant);
        if (id == "fx_de_esser" || id == "fx_de_harsh"
            || id == "fx_de_box" || id == "fx_mouth_declick" || id == "fx_anti_spike")
            return static_cast<int> (mibox::ModuleKind::cleanup);
        if (id.startsWith ("gate_"))
            return static_cast<int> (mibox::ModuleKind::gate);
        if (id.startsWith ("util_"))
            return static_cast<int> (mibox::ModuleKind::utility);
        if (id.startsWith ("stereo_"))
            return static_cast<int> (mibox::ModuleKind::stereoControl);
        if (id.startsWith ("dehum_") || id.startsWith ("denoise_"))
            return static_cast<int> (mibox::ModuleKind::cleanup);
        if (id.startsWith ("exciter_"))
            return static_cast<int> (mibox::ModuleKind::exciter);
        if (id.startsWith ("unmask_"))
            return static_cast<int> (mibox::ModuleKind::unmask);
        if (id.startsWith ("voices_"))
            return static_cast<int> (mibox::ModuleKind::vocalVoices);
        if (id.startsWith ("spectral_"))
            return static_cast<int> (mibox::ModuleKind::fxSpectral);
        if (id.startsWith ("autoeq_") || id == "core_master_autoeq_mix")
            return static_cast<int> (mibox::ModuleKind::masterAutoEq);
        if (id == "valve_type")       return static_cast<int> (mibox::ModuleKind::satValve);
        if (id == "pentode_type")     return static_cast<int> (mibox::ModuleKind::satPentode);
        if (id == "triode_type")      return static_cast<int> (mibox::ModuleKind::satTriode);
        if (id == "transistor_type")  return static_cast<int> (mibox::ModuleKind::satTransistor);
        if (id == "transformer_type") return static_cast<int> (mibox::ModuleKind::satTransformer);
        if (id == "digital_type")     return static_cast<int> (mibox::ModuleKind::satDigital);
        return -1;
    };

    // Update chain topology and randomize module order per mode
    auto shuffleEntries = [&random] (std::vector<mibox::ChainEntry>& list)
    {
        if (list.size() < 2)
            return;
        for (std::size_t i = list.size() - 1; i > 0; --i)
        {
            const auto j = static_cast<std::size_t> (random.nextInt (static_cast<int> (i + 1)));
            std::swap (list[i], list[j]);
        }
    };

    auto ensureActiveOrderChanged = [] (mibox::ChainState& chain)
    {
        std::vector<std::size_t> activePositions;
        activePositions.reserve (chain.order.size());
        bool isAscending = true;
        int prevKind = -1;
        for (std::size_t i = 0; i < chain.order.size(); ++i)
        {
            const auto k = chain.order[i].kind;
            if (! chain.isCoreRemoved (k))
            {
                activePositions.push_back (i);
                const int kv = static_cast<int> (k);
                if (kv < prevKind)
                    isAscending = false;
                prevKind = kv;
            }
        }
        if (isAscending && activePositions.size() >= 2)
            std::swap (chain.order[activePositions[0]], chain.order[activePositions[1]]);
    };

    auto makeCanonicalOrder = [] ()
    {
        std::vector<mibox::ChainEntry> order;
        order.reserve (mibox::coreKindCount);
        for (std::size_t c = 0; c < mibox::coreKindCount; ++c)
            order.push_back ({ static_cast<mibox::ModuleKind> (c), 0, false });
        return order;
    };

    mibox::ChainState nextChain = audioProcessor.getChainState();
    juce::String txName = "Dice Creative";
    if (mode == DiceMode::subtle)
    {
        txName = "Dice Subtle";
        if (! mibox::isValidCoreOrder (nextChain.order))
            nextChain.order = makeCanonicalOrder();
        std::vector<std::size_t> activePositions;
        for (std::size_t i = 0; i < nextChain.order.size(); ++i)
            if (mibox::isCoreKind (nextChain.order[i].kind)
                && ! nextChain.isCoreRemoved (nextChain.order[i].kind))
                activePositions.push_back (i);
        if (activePositions.size() >= 2)
        {
            const int swaps = 1 + random.nextInt (2);
            for (int s = 0; s < swaps; ++s)
            {
                const auto a = static_cast<std::size_t> (random.nextInt (static_cast<int> (activePositions.size())));
                auto b = static_cast<std::size_t> (random.nextInt (static_cast<int> (activePositions.size())));
                if (b == a) b = (a + 1) % activePositions.size();
                std::swap (nextChain.order[activePositions[a]], nextChain.order[activePositions[b]]);
            }
        }
    }
    else if (mode == DiceMode::fullRack)
    {
        txName = "Dice All+Max";
        nextChain.removedCore.clear();
        nextChain.bypassedCore.clear();
        nextChain.order = makeCanonicalOrder();
        shuffleEntries (nextChain.order);
        ensureActiveOrderChanged (nextChain);
        shuffleEntries (nextChain.pre);
        shuffleEntries (nextChain.mid);
        shuffleEntries (nextChain.post);
    }
    else if (mode == DiceMode::creative || mode == DiceMode::chaos)
    {
        txName = (mode == DiceMode::chaos) ? "Dice Chaos" : "Dice Creative";
        nextChain.removedCore.clear();
        nextChain.bypassedCore.clear();

        std::vector<mibox::ModuleKind> optionalPool;
        optionalPool.reserve (mibox::coreKindCount - mibox::baseCoreKindCount);
        for (std::size_t c = mibox::baseCoreKindCount; c < mibox::coreKindCount; ++c)
            optionalPool.push_back (static_cast<mibox::ModuleKind> (c));

        for (std::size_t i = optionalPool.size() - 1; i > 0; --i)
        {
            const auto j = static_cast<std::size_t> (random.nextInt (static_cast<int> (i + 1)));
            std::swap (optionalPool[i], optionalPool[j]);
        }

        const int activateCount = (mode == DiceMode::creative)
                                      ? (2 + random.nextInt (4))   // 2..5
                                      : (6 + random.nextInt (9));  // 6..14
        for (std::size_t i = static_cast<std::size_t> (activateCount); i < optionalPool.size(); ++i)
            nextChain.removedCore.push_back (optionalPool[i]);

        nextChain.order = makeCanonicalOrder();
        shuffleEntries (nextChain.order);
        ensureActiveOrderChanged (nextChain);
        if (mode == DiceMode::chaos)
        {
            shuffleEntries (nextChain.pre);
            shuffleEntries (nextChain.mid);
            shuffleEntries (nextChain.post);
        }
    }

    const float intensity = (mode == DiceMode::subtle)   ? 0.25f
                          : (mode == DiceMode::creative) ? 0.60f
                                                         : 1.0f;

    // Build ONE atomic target ValueTree so Undo and Redo restore both chain
    // topology and all randomized parameters in a single transaction.
    auto targetState = audioProcessor.parameters.copyState().createCopy();
    if (auto oldChain = targetState.getChildWithName (mibox::chainRootId); oldChain.isValid())
        targetState.removeChild (oldChain, nullptr);
    targetState.addChild (mibox::chainStateToTree (nextChain), -1, nullptr);

    auto setParamNorm = [&targetState] (juce::AudioProcessorParameterWithID* p, float norm)
    {
        const auto* ranged = dynamic_cast<const juce::RangedAudioParameter*> (p);
        if (ranged == nullptr)
            return;
        const float clamped = juce::jlimit (0.0f, 1.0f, norm);
        const float denorm = ranged->convertFrom0to1 (clamped);
        if (auto child = targetState.getChildWithProperty ("id", p->paramID); child.isValid())
            child.setProperty ("value", denorm, nullptr);
    };

    auto randomMixNorm = [&random] (DiceMode m) -> float
    {
        if (m == DiceMode::subtle)   return 0.35f + random.nextFloat() * 0.65f;
        if (m == DiceMode::creative) return 0.15f + random.nextFloat() * 0.85f;
        if (m == DiceMode::fullRack) return 0.25f + random.nextFloat() * 0.75f;
        return random.nextFloat();
    };

    auto isInsertActive = [&nextChain] (const juce::String& id) -> bool
    {
        auto checkVec = [&id] (const std::vector<mibox::ChainEntry>& list)
        {
            for (const auto& e : list)
            {
                if (! mibox::isInsertKind (e.kind) || e.bypass)
                    continue;
                const auto prefix = juce::String (mibox::moduleKindName (e.kind))
                                    + juce::String (e.instance) + "_";
                if (id.startsWith (prefix))
                    return true;
            }
            return false;
        };
        return checkVec (nextChain.pre) || checkVec (nextChain.mid) || checkVec (nextChain.post);
    };

    for (auto* baseParam : audioProcessor.getParameters())
    {
        auto* paramWithId = dynamic_cast<juce::AudioProcessorParameterWithID*> (baseParam);
        if (paramWithId == nullptr)
            continue;
        const auto id = paramWithId->paramID;
        if (isProtectedId (id))
            continue;
        if (id.startsWith ("ins_"))
        {
            if (isInsertActive (id))
            {
                if (id.endsWith ("_mix"))
                    setParamNorm (paramWithId, randomMixNorm (mode));
                else if (id.endsWith ("_dyn_range"))
                {
                    if (mode == DiceMode::subtle)
                        setParamNorm (paramWithId, 0.5f);
                    else if (mode == DiceMode::creative)
                        setParamNorm (paramWithId, 0.5f + (random.nextFloat() - 0.5f) * 0.35f);
                    else
                        setParamNorm (paramWithId, 0.5f + (random.nextFloat() - 0.5f) * 0.70f);
                }
                else if (mode == DiceMode::chaos || mode == DiceMode::fullRack)
                    setParamNorm (paramWithId, random.nextFloat());
                else
                {
                    const float defNorm = baseParam->getDefaultValue();
                    setParamNorm (paramWithId, defNorm + (random.nextFloat() - defNorm) * intensity);
                }
            }
            continue;
        }

        const int owner = ownerOfParam (id);
        const bool isCoreMix = id.startsWith ("core_") && id.endsWith ("_mix");
        const float defNorm = baseParam->getDefaultValue();

        if (owner >= 0 && mibox::isCoreKind (static_cast<mibox::ModuleKind> (owner)))
        {
            const auto kind = static_cast<mibox::ModuleKind> (owner);
            const bool active = ! nextChain.isCoreRemoved (kind) && ! nextChain.isCoreBypassed (kind);
            if (! active)
            {
                if (mibox::isOptionalCoreKind (kind) && ! isCoreMix)
                    setParamNorm (paramWithId, defNorm);
                continue;
            }
        }

        if (isCoreMix || id == "mix")
        {
            setParamNorm (paramWithId, randomMixNorm (mode));
            continue;
        }

        if (id == "rider_gain")
        {
            const float halfSpan = (mode == DiceMode::subtle || mode == DiceMode::creative) ? 0.125f : 0.25f;
            setParamNorm (paramWithId, 0.5f + (random.nextFloat() - 0.5f) * 2.0f * halfSpan);
            continue;
        }
        if (id == "limiter_gain" || id == "clipper_drive")
        {
            const float cap = (mode == DiceMode::subtle) ? 0.18f : (mode == DiceMode::creative ? 0.35f : 0.65f);
            setParamNorm (paramWithId, random.nextFloat() * cap);
            continue;
        }
        if (id == "clipper_out")
        {
            const float halfSpan = (mode == DiceMode::subtle || mode == DiceMode::creative) ? 0.14f : 0.28f;
            setParamNorm (paramWithId, 0.5f + (random.nextFloat() - 0.5f) * 2.0f * halfSpan);
            continue;
        }

        if (mode == DiceMode::subtle)
            setParamNorm (paramWithId, defNorm + (random.nextFloat() - 0.5f) * 2.0f * intensity);
        else if (mode == DiceMode::creative)
            setParamNorm (paramWithId, defNorm + (random.nextFloat() - defNorm) * intensity);
        else
            setParamNorm (paramWithId, random.nextFloat());
    }

    audioProcessor.applyStateWithUndo (targetState, txName);
    invalidateTransientSelectionState();
    syncV4RackFromProcessor();
    resized();
    repaint();
}
