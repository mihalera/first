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
    const auto attachVoice = [this] (juce::Button& button, UiSoundEngine::Voice voice)
    {
        const auto previous = button.onClick;
        button.onClick = [this, voice, previous]
        {
            uiSounds.trigger (voice);
            if (previous != nullptr)
                previous();
        };
    };

    const std::array<juce::Button*, 15> stateButtons { {
        &bypassButton, &deltaButton, &polarityButton, &autoGainButton, &oscButton, &glueButton,
        &levelsButton, &modeCycleButton, &delaySyncButton, &themeButton, &copyBButton,
        &compareButton, &undoButton, &redoButton, &presetBrowserButton
    } };
    for (auto* button : stateButtons)
        attachVoice (*button, UiSoundEngine::Voice::click);

    const std::array<juce::Button*, 4> transportKeys { {
        &transportStopButton, &transportPlayButton, &transportStartButton, &spindownButton
    } };
    for (auto* button : transportKeys)
        attachVoice (*button, UiSoundEngine::Voice::press);

    const std::array<juce::Button*, 19> utilityButtons { {
        &uiSoundsButton, &antiPhaseGuardButton, &reducedMotionButton, &parameterSheetButton,
        &userThemeButton, &inputEqHpButton, &inputEqLpButton, &outputEqHpButton,
        &outputEqLpButton, &loadNeuralButton, &clearNeuralButton, &loadIrButton,
        &clearIrButton, &loadNoiseButton, &clearNoiseButton,
        &v4EngineButton, &v4SettingsButton, &v4IoSheetButton, &v4DrawerCloseButton
    } };
    for (auto* button : utilityButtons)
        attachVoice (*button, UiSoundEngine::Voice::click);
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
                       &vinylTypeBox, &vinylSpeedBox, &speedBox, &instrumentBox,
                       &oversamplingBox, &delayTypeBox, &delayRateBox,
                       &vinylGenerationBox, &vinylTurntableBox, &vinylCartridgeBox })
    {
        if (box != nullptr)
        {
            const auto previous = box->onChange;
            box->onChange = [playClick, previous]
            {
                if (previous != nullptr)
                    previous();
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
    v4SettingsButton.setButtonText (xlat ("SETTINGS"));
    v4DrawerCloseButton.setButtonText (xlat ("CLOSE"));
    v4BackButton.setButtonText (xlat ("< CHAIN"));
    v4BypassInsertButton.setButtonText (xlat ("BYPASS"));
    v4RemoveInsertButton.setButtonText (xlat ("REMOVE"));
    v4ResetModuleButton.setButtonText (xlat ("RESET"));
    v4ResetOrderButton.setButtonText (xlat ("RESET ORDER"));
    v4RestoreChainButton.setButtonText (xlat ("RESTORE DEFAULT CHAIN"));
    v4ThemeDrawerLabel.setText (xlat ("THEME"), juce::dontSendNotification);
    v4ModeDrawerLabel.setText (xlat ("MODE"), juce::dontSendNotification);
    v4GuideDrawerLabel.setText (xlat ("HELP"), juce::dontSendNotification);
    v4InsertModeLabel.setText (xlat ("MODE"), juce::dontSendNotification);
    v4InsertToggleButton.setButtonText (xlat ("PING-PONG"));
    bypassButton.setButtonText (xlat ("BYPASS"));
    levelsButton.setButtonText (xlat ("LEVELS"));
    guideButton.setButtonText (xlat ("GUIDE"));
    for (std::size_t c = 0; c < j37panel::numContainers; ++c)
        v4CoreRestoreButtons[c].setButtonText (
            juce::String ("+ ") + xlat (j37panel::containerSpecs[c].name));
    parameterSheet.reset();
    refreshModeButtonCaption();
    lastShownNeuralStatus = {};
    lastShownIrStatus = {};
    lastShownNoiseStatus = {};

    updateTooltips();
    syncV4RackFromProcessor();
    updateV4SelectionWidgets();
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
    setUpEqCornerSwitches();
    setUpWorkflowButtons();
    setUpSceneAndMeters();
    setUpV4Shell();
    updateLevelsVisibility();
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
    neuralFileChooser = {};
    irFileChooser = {};
    noiseFileChooser = {};

    guard.phase ("editor dtor: clear look-and-feels");
    for (auto& slider : controls)
        slider.setLookAndFeel (nullptr);
    for (auto& slider : compressorControls)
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
    autoGainButton.setLookAndFeel (nullptr);
    oscButton.setLookAndFeel (nullptr);
    glueButton.setLookAndFeel (nullptr);
    levelsButton.setLookAndFeel (nullptr);
    oversamplingBox.setLookAndFeel (nullptr);
    instrumentBox.setLookAndFeel (nullptr);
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
    inputEqOrderBox.setLookAndFeel (nullptr);
    outputEqOrderBox.setLookAndFeel (nullptr);
    inputEqHpButton.setLookAndFeel (nullptr);
    inputEqLpButton.setLookAndFeel (nullptr);
    outputEqHpButton.setLookAndFeel (nullptr);
    outputEqLpButton.setLookAndFeel (nullptr);
    transportStopButton.setLookAndFeel (nullptr);
    transportPlayButton.setLookAndFeel (nullptr);
    transportStartButton.setLookAndFeel (nullptr);
    spindownButton.setLookAndFeel (nullptr);
    delayTypeBox.setLookAndFeel (nullptr);
    delayRateBox.setLookAndFeel (nullptr);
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
    v4SettingsButton.setLookAndFeel (nullptr);
    v4IoSheetButton.setLookAndFeel (nullptr);
    v4DrawerCloseButton.setLookAndFeel (nullptr);
    for (auto& b : v4PickerZoneButtons)
        b.setLookAndFeel (nullptr);
    v4BackButton.setLookAndFeel (nullptr);
    v4MoveLeftButton.setLookAndFeel (nullptr);
    v4MoveRightButton.setLookAndFeel (nullptr);
    v4BypassInsertButton.setLookAndFeel (nullptr);
    v4RemoveInsertButton.setLookAndFeel (nullptr);
    v4ResetModuleButton.setLookAndFeel (nullptr);
    v4ResetOrderButton.setLookAndFeel (nullptr);
    v4RestoreChainButton.setLookAndFeel (nullptr);
    v4EqTypeBox.setLookAndFeel (nullptr);
    v4EqAddBandButton.setLookAndFeel (nullptr);
    v4EqRemoveBandButton.setLookAndFeel (nullptr);
    v4EqFlatButton.setLookAndFeel (nullptr);
    for (auto& b : v4PickerButtons)
        b.setLookAndFeel (nullptr);
    for (auto& b : v4CoreRestoreButtons)
        b.setLookAndFeel (nullptr);
    for (auto& b : v4SubViewButtons)
        b.setLookAndFeel (nullptr);
    v4ModuleMixSlider.setLookAndFeel (nullptr);
    v4EqFreqSlider.setLookAndFeel (nullptr);
    v4EqGainSlider.setLookAndFeel (nullptr);
    v4EqQSlider.setLookAndFeel (nullptr);
    v4EqOutSlider.setLookAndFeel (nullptr);
    v4PresetPrevButton.setLookAndFeel (nullptr);
    v4PresetNextButton.setLookAndFeel (nullptr);
    v4InsertModeBox.setLookAndFeel (nullptr);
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
}

bool FirstAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    const auto commandDown = key.getModifiers().isCommandDown();
    if (commandDown && (key.isKeyCode ('P') || key.isKeyCode ('F')))
    {
        togglePresetBrowser();
        return true;
    }
    if (key == juce::KeyPress::escapeKey)
    {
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
    if (commandDown && key.isKeyCode ('Y'))
    {
        audioProcessor.getUndoManager().redo();
        updateWorkflowButtons();
        return true;
    }
    if (commandDown && key.isKeyCode ('Z'))
    {
        if (key.getModifiers().isShiftDown())
            audioProcessor.getUndoManager().redo();
        else
            audioProcessor.getUndoManager().undo();
        updateWorkflowButtons();
        return true;
    }

    // Number keys 1..9 and 0 jump straight to rack slots 0..9 when no modifier is held.
    if (! commandDown && ! key.getModifiers().isShiftDown())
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

void FirstAudioProcessorEditor::randomiseAllParameters()
{
    auto& random = juce::Random::getSystemRandom();

    const std::array<const char*, 10> untouchedIds {
        "bypass", "delta", "polarity", "auto_gain", "osc_on", "glue_on",
        "transport", "spindown", "ui_sounds", "language"
    };

    std::array<juce::AudioProcessorParameter*, untouchedIds.size()> untouched{};
    for (std::size_t i = 0; i < untouchedIds.size(); ++i)
        untouched[i] = audioProcessor.parameters.getParameter (untouchedIds[i]);

    for (auto* parameter : audioProcessor.getParameters())
    {
        if (parameter == nullptr)
            continue;
        if (std::find (untouched.begin(), untouched.end(), parameter) != untouched.end())
            continue;

        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (random.nextFloat());
        parameter->endChangeGesture();
    }
}
