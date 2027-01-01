// =============================================================================
//  Mix Box V4 theming: applyTheme(), workflow button states, and USER theme UI.
// =============================================================================

#include "PluginEditor.h"

#include "GUI/EditorPreferences.h"
#include "GUI/PanelPaint.h"

#include <algorithm>

using j37panel::liveThemeChoice;
using j37panel::paletteFor;
using j37panel::paletteForTheme;
using j37panel::shrinkingFont;

void FirstAudioProcessorEditor::applyTheme()
{
    liveThemeChoice = themeChoice;
    const auto& palette = paletteForTheme (themeChoice);
    darkTheme = palette.panel.getPerceivedBrightness() < 0.5f;

    customLookAndFeel.setTheme (themeChoice);
    inlineLookAndFeel.setTheme (themeChoice);
    if (presetBrowserOverlay != nullptr)
        presetBrowserOverlay->setDarkTheme (darkTheme);

    inputMeter.setDarkTheme (darkTheme);
    outputMeter.setDarkTheme (darkTheme);
    compressorMeterIn.setDarkTheme (darkTheme);
    compressorMeterOut.setDarkTheme (darkTheme);
    oscRing.setDarkTheme (darkTheme);
    oscRing.repaint();

    tapeScene.setPalette(j37panel::panelFaceTop(palette), palette.raised, palette.accent,
                         palette.knobFace.brighter(0.28f).withSaturation(0.55f));
    {
        TapeScene::TapeHardwareState hw;
        hw.themeChoice = themeChoice;
        hw.tapeType = juce::jlimit (0, 11, static_cast<int> (std::lround (v4ReadApvtsDenorm ("tape_type", 0.0f))));
        hw.speedIndex = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("speed", 1.0f))));
        hw.tracksIndex = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("tracks", 0.0f))));
        hw.drive = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("drive", 0.30f));
        hw.bias = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("bias", 0.42f));
        hw.flux = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("flux", 0.50f));
        hw.wear = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("wear", 0.0f));
        hw.mechanics = juce::jlimit (0.0f, 1.0f, v4ReadApvtsDenorm ("mechanics", 0.0f));
        hw.mixPct = juce::jlimit (0.0f, 100.0f, v4ReadApvtsDenorm ("core_tape_mix", 100.0f));
        hw.transportMode = currentTransportState();
        hw.spindown = audioProcessor.isSpindownHeld();
        tapeScene.setTapeHardwareState (hw);
    }

    rendererLabel.setColour (juce::Label::textColourId, palette.secondary);
    titleLabel.setColour (juce::Label::textColourId, palette.text);
    statusLabel.setColour (juce::Label::textColourId, palette.status);
    levelsButton.setColour (juce::ToggleButton::textColourId, palette.text);

    configureTextureWeights (panelTextureDrive, panelTextureGainReduction);
    rebuildPanelTextureLayers();

    buildLabel.setColour (juce::Label::textColourId, palette.secondary);
    tapeTypeLabel.setColour (juce::Label::textColourId, palette.secondary);
    speedLabel.setColour (juce::Label::textColourId, palette.secondary);

    for (auto& label : controlLabels)
        label.setColour (juce::Label::textColourId, palette.secondary);
    for (auto& label : autoTuneControlLabels)
        label.setColour (juce::Label::textColourId, palette.secondary);

    tuningTonicLabel.setColour (juce::Label::textColourId, palette.secondary);
    tuningModeLabel.setColour (juce::Label::textColourId, palette.secondary);
    languageLabel.setColour (juce::Label::textColourId, palette.secondary);
    bpmReadout.setColour (juce::Label::textColourId, palette.secondary);
    vinylTypeLabel.setColour (juce::Label::textColourId, palette.secondary);
    vinylSpeedLabel.setColour (juce::Label::textColourId, palette.secondary);
    valveTypeLabel.setColour (juce::Label::textColourId, palette.secondary);
    pentodeTypeLabel.setColour (juce::Label::textColourId, palette.secondary);
    triodeTypeLabel.setColour (juce::Label::textColourId, palette.secondary);
    transistorTypeLabel.setColour (juce::Label::textColourId, palette.secondary);
    transformerTypeLabel.setColour (juce::Label::textColourId, palette.secondary);
    digitalTypeLabel.setColour (juce::Label::textColourId, palette.secondary);
    diPadLabel.setColour (juce::Label::textColourId, palette.secondary);
    tracksLabel.setColour (juce::Label::textColourId, palette.secondary);
    riderAutoLabel.setColour (juce::Label::textColourId, palette.secondary);
    riderModeLabel.setColour (juce::Label::textColourId, palette.secondary);
    limiterModeLabel.setColour (juce::Label::textColourId, palette.secondary);
    clipperSoftLabel.setColour (juce::Label::textColourId, palette.secondary);
    clipperCurveLabel.setColour (juce::Label::textColourId, palette.secondary);
    vinylGenerationLabel.setColour (juce::Label::textColourId, palette.secondary);
    vinylTurntableLabel.setColour (juce::Label::textColourId, palette.secondary);
    vinylCartridgeLabel.setColour (juce::Label::textColourId, palette.secondary);
    delaySyncLabel.setColour (juce::Label::textColourId, palette.secondary);
    antiPhaseGuardLabel.setColour (juce::Label::textColourId, palette.secondary);
    reducedMotionLabel.setColour (juce::Label::textColourId, palette.secondary);
    uiSoundsLabel.setColour (juce::Label::textColourId, palette.secondary);
    parameterSheetLabel.setColour (juce::Label::textColourId, palette.secondary);
    uiScaleLabel.setColour (juce::Label::textColourId, palette.secondary);
    backendLabel.setColour (juce::Label::textColourId, palette.secondary);
    neuralStatusLabel.setColour (juce::Label::textColourId,
                                 audioProcessor.hasNeuralModel() ? palette.accent : palette.secondary);
    irStatusLabel.setColour (juce::Label::textColourId,
                             audioProcessor.hasIr() ? palette.accent : palette.secondary);
    noiseStatusLabel.setColour (juce::Label::textColourId,
                                audioProcessor.hasNoisePrint() ? palette.accent : palette.secondary);

    const auto inkKnob = [&palette] (juce::Slider& slider)
    {
        slider.setColour (juce::Slider::textBoxTextColourId, palette.text);
        slider.setColour (juce::Slider::textBoxBackgroundColourId, palette.readout);
        slider.setColour (juce::Slider::textBoxOutlineColourId, palette.border);
        slider.setColour (juce::Slider::thumbColourId, palette.accent);
    };

    for (auto& slider : controls)
        inkKnob (slider);
    for (auto& slider : autoTuneControls)
        inkKnob (slider);

    const auto styleCombo = [&palette] (juce::ComboBox& box)
    {
        box.setColour (juce::ComboBox::backgroundColourId, palette.raised);
        box.setColour (juce::ComboBox::outlineColourId, palette.border);
        box.setColour (juce::ComboBox::textColourId, palette.text);
        box.setColour (juce::ComboBox::arrowColourId, palette.accent);
        box.setColour (juce::ComboBox::focusedOutlineColourId, palette.accent);
    };

    styleCombo (tapeTypeBox);
    styleCombo (valveTypeBox);
    styleCombo (pentodeTypeBox);
    styleCombo (triodeTypeBox);
    styleCombo (transistorTypeBox);
    styleCombo (transformerTypeBox);
    styleCombo (digitalTypeBox);
    styleCombo (vinylTypeBox);
    styleCombo (vinylSpeedBox);
    styleCombo (speedBox);
    styleCombo (tuningTonicBox);
    styleCombo (tuningModeBox);
    styleCombo (languageBox);
    styleCombo (uiScaleBox);
    styleCombo (backendBox);
    styleCombo (oversamplingBox);
    styleCombo (delayTypeBox);

    const auto stylePopupMenu = [&palette] (juce::LookAndFeel& lf)
    {
        lf.setColour (juce::PopupMenu::backgroundColourId, palette.panel.brighter (0.08f));
        lf.setColour (juce::PopupMenu::textColourId, palette.text);
        lf.setColour (juce::PopupMenu::highlightedBackgroundColourId,
                      palette.accent.withAlpha (0.85f));
        lf.setColour (juce::PopupMenu::highlightedTextColourId, palette.readout);
    };
    stylePopupMenu (customLookAndFeel);
    stylePopupMenu (inlineLookAndFeel);

    customLookAndFeel.setColour (juce::ComboBox::textColourId, palette.text);
    inlineLookAndFeel.setColour (juce::ComboBox::textColourId, palette.text);

    const auto styleWorkflowButton = [&palette] (juce::TextButton& button, bool emphasised)
    {
        button.setColour (juce::TextButton::buttonColourId, palette.raised);
        button.setColour (juce::TextButton::buttonOnColourId, palette.accent);
        button.setColour (juce::TextButton::textColourOffId,
                          emphasised ? palette.text : palette.secondary);
        button.setColour (juce::TextButton::textColourOnId, palette.readout);
    };

    themeButton.setColour (juce::TextButton::buttonColourId, palette.raised);
    themeButton.setColour (juce::TextButton::textColourOffId, palette.text);

    const auto stylePickerButton = [&palette] (juce::TextButton& button)
    {
        button.setColour (juce::TextButton::buttonColourId, palette.raised);
        button.setColour (juce::TextButton::textColourOffId, palette.text);
        button.setColour (juce::TextButton::buttonOnColourId, palette.raised.darker (0.15f));
    };
    stylePickerButton (loadNeuralButton);
    stylePickerButton (clearNeuralButton);
    stylePickerButton (loadIrButton);
    stylePickerButton (clearIrButton);
    stylePickerButton (loadNoiseButton);
    stylePickerButton (clearNoiseButton);
    stylePickerButton (parameterSheetButton);
    stylePickerButton (guideButton);
    stylePickerButton (userThemeButton);
    stylePickerButton (randomButton);
    userThemeLabel.setColour (juce::Label::textColourId, palette.secondary);

    const auto styleInlineListValue = [&palette] (juce::ComboBox& box)
    {
        box.setColour (juce::ComboBox::textColourId, palette.text);
    };
    styleInlineListValue (diPadBox);
    styleInlineListValue (tracksBox);
    styleInlineListValue (riderModeBox);
    styleInlineListValue (limiterModeBox);
    styleInlineListValue (clipperCurveBox);
    styleInlineListValue (antiResModeBox);
    styleInlineListValue (gateModeBox);
    styleInlineListValue (utilMsModeBox);
    styleInlineListValue (ditherBitsBox);
    styleInlineListValue (ditherShapingBox);
    styleInlineListValue (vinylGenerationBox);
    styleInlineListValue (vinylTurntableBox);
    styleInlineListValue (vinylCartridgeBox);

    styleTransportButtons();
    styleSpindownButton();
    styleWorkflowButton (copyBButton, audioProcessor.getActiveCompareSlot() == 1);
    styleWorkflowButton (compareButton, false);
    styleWorkflowButton (undoButton, false);
    styleWorkflowButton (redoButton, false);
    styleWorkflowButton (presetBrowserButton, false);

    oversamplingLabel.setColour (juce::Label::textColourId, palette.secondary);
    delayTypeLabel.setColour (juce::Label::textColourId, palette.secondary);
    antiResModeLabel.setColour (juce::Label::textColourId, palette.secondary);
    antiResDeltaLabel.setColour (juce::Label::textColourId, palette.secondary);
    antiResDeltaButton.setColour (juce::ToggleButton::textColourId, palette.text);
    gateModeLabel.setColour (juce::Label::textColourId, palette.secondary);
    gateFlipLabel.setColour (juce::Label::textColourId, palette.secondary);
    gateFlipButton.setColour (juce::ToggleButton::textColourId, palette.text);
    utilMsModeLabel.setColour (juce::Label::textColourId, palette.secondary);
    utilInvertLButton.setColour (juce::ToggleButton::textColourId, palette.text);
    utilInvertRButton.setColour (juce::ToggleButton::textColourId, palette.text);
    utilMonoButton.setColour (juce::ToggleButton::textColourId, palette.text);
    utilSwapLrButton.setColour (juce::ToggleButton::textColourId, palette.text);
    utilDcBlockButton.setColour (juce::ToggleButton::textColourId, palette.text);
    stereoMultibandLabel.setColour (juce::Label::textColourId, palette.secondary);
    stereoMultibandButton.setColour (juce::ToggleButton::textColourId, palette.text);
    ditherOnLabel.setColour (juce::Label::textColourId, palette.secondary);
    ditherOnButton.setColour (juce::ToggleButton::textColourId, palette.text);
    ditherBitsLabel.setColour (juce::Label::textColourId, palette.secondary);
    ditherShapingLabel.setColour (juce::Label::textColourId, palette.secondary);
    dehumAdaptiveLabel.setColour (juce::Label::textColourId, palette.secondary);
    dehumAdaptiveButton.setColour (juce::ToggleButton::textColourId, palette.text);
    dehumDeltaLabel.setColour (juce::Label::textColourId, palette.secondary);
    dehumDeltaButton.setColour (juce::ToggleButton::textColourId, palette.text);
    denoiseLearnLabel.setColour (juce::Label::textColourId, palette.secondary);
    denoiseLearnButton.setColour (juce::ToggleButton::textColourId, palette.text);
    denoiseAdaptiveLabel.setColour (juce::Label::textColourId, palette.secondary);
    denoiseAdaptiveButton.setColour (juce::ToggleButton::textColourId, palette.text);
    denoiseDeltaLabel.setColour (juce::Label::textColourId, palette.secondary);
    denoiseDeltaButton.setColour (juce::ToggleButton::textColourId, palette.text);
    exciterOsLabel.setColour (juce::Label::textColourId, palette.secondary);
    styleInlineListValue (exciterOsBox);
    unmaskScSourceLabel.setColour (juce::Label::textColourId, palette.secondary);
    styleInlineListValue (unmaskScSourceBox);
    unmaskDeltaLabel.setColour (juce::Label::textColourId, palette.secondary);
    unmaskDeltaButton.setColour (juce::ToggleButton::textColourId, palette.text);
    voicesDoublerVoicesLabel.setColour (juce::Label::textColourId, palette.secondary);
    styleInlineListValue (voicesDoublerVoicesBox);
    voicesHarmModeLabel.setColour (juce::Label::textColourId, palette.secondary);
    styleInlineListValue (voicesHarmModeBox);
    spectralFreezeLabel.setColour (juce::Label::textColourId, palette.secondary);
    spectralFreezeButton.setColour (juce::ToggleButton::textColourId, palette.text);
    autoEqTargetLabel.setColour (juce::Label::textColourId, palette.secondary);
    styleInlineListValue (autoEqTargetBox);
    autoEqLearnButton.setColour (juce::ToggleButton::textColourId, palette.text);
    styleInlineListValue (assistProfileBox);
    refListenButton.setColour (juce::ToggleButton::textColourId, palette.text);
    refMatchButton.setColour (juce::ToggleButton::textColourId, palette.text);
    assistCaptureButton.setColour (juce::ToggleButton::textColourId, palette.text);

    harmonicsReadout.setColour (juce::Label::textColourId, palette.secondary);
    subfundLabel.setColour (juce::Label::textColourId, palette.accent);
    subfundReadout.setColour (juce::Label::textColourId, palette.secondary);
    antiPhaseLabel.setColour (juce::Label::textColourId, palette.accent);
    antiPhaseReadout.setColour (juce::Label::textColourId, palette.secondary);

    switch (themeChoice)
    {
        case j37panel::ThemeChoice::ivory:        themeButton.setButtonText ("IVORY");         break;
        case j37panel::ThemeChoice::charcoal:     themeButton.setButtonText ("CHARCOAL");      break;
        case j37panel::ThemeChoice::metal:        themeButton.setButtonText ("METAL");         break;
        case j37panel::ThemeChoice::whiteMonster: themeButton.setButtonText ("WHITE MONSTER"); break;
        case j37panel::ThemeChoice::user:         themeButton.setButtonText ("USER");          break;
        case j37panel::ThemeChoice::darkMetal:
        default:                                  themeButton.setButtonText ("DARK METAL");    break;
    }

    updateWorkflowButtons();
    refreshModeButtonCaption();
    styleV4ShellWidgets (palette);

    if (parameterSheet != nullptr)
    {
        const auto wasOpen = parameterSheet->isOpen();
        parameterSheet.reset();
        if (wasOpen)
            toggleParameterSheet();
    }

    if (helpSheet != nullptr)
    {
        const auto wasOpen = helpSheet->isOpen();
        helpSheet.reset();
        if (wasOpen)
            toggleHelpSheet();
    }

    repaint();
}

void FirstAudioProcessorEditor::styleV4ShellWidgets (const j37panel::UiPalette& palette)
{
    const auto styleBtn = [&palette] (juce::TextButton& btn)
    {
        btn.setColour (juce::TextButton::buttonColourId, palette.raised);
        btn.setColour (juce::TextButton::buttonOnColourId, palette.accent);
        btn.setColour (juce::TextButton::textColourOffId, palette.text);
        btn.setColour (juce::TextButton::textColourOnId, palette.readout);
    };

    const auto styleLinear = [&palette] (juce::Slider& s)
    {
        s.setColour (juce::Slider::trackColourId, palette.accent);
        s.setColour (juce::Slider::backgroundColourId, palette.panel.darker (0.18f));
        s.setColour (juce::Slider::thumbColourId, palette.text);
        s.setColour (juce::Slider::textBoxTextColourId, palette.text);
        s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    };

    styleBtn (v4EngineButton);
    styleBtn (v4AssistButton);
    styleBtn (v4SettingsButton);
    styleBtn (refLoadButton);
    styleBtn (refRewindButton);
    styleBtn (refClearButton);
    styleBtn (autoEqLoadRefButton);
    styleBtn (autoEqClearRefButton);
    styleBtn (assistAnalyzeButton);
    styleBtn (assistApplyButton);
    styleBtn (assistUndoButton);
    refSectionLabel.setColour (juce::Label::textColourId, palette.accent);
    refStatusLabel.setColour (juce::Label::textColourId, palette.text);
    assistSectionLabel.setColour (juce::Label::textColourId, palette.accent);
    assistProfileLabel.setColour (juce::Label::textColourId, palette.secondary);
    assistReportLabel.setColour (juce::Label::textColourId, palette.text);
    styleBtn (v4IoSheetButton);
    styleBtn (v4DrawerCloseButton);
    styleBtn (v4BackButton);
    styleBtn (v4MoveLeftButton);
    styleBtn (v4MoveRightButton);
    styleBtn (v4BypassInsertButton);
    styleBtn (v4ModuleAutoGainButton);
    styleBtn (v4RemoveInsertButton);
    styleBtn (v4ResetModuleButton);
    styleBtn (v4ModulePresetButton);
    styleBtn (v4ResetOrderButton);
    v4MonitorMonoButton.setColour (juce::TextButton::buttonColourId, palette.raised);
    v4MonitorMonoButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xfff59e0b));
    v4MonitorMonoButton.setColour (juce::TextButton::textColourOffId, palette.secondary);
    v4MonitorMonoButton.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff12100b));
    v4MonitorDimButton.setColour (juce::TextButton::buttonColourId, palette.raised);
    v4MonitorDimButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffef4444));
    v4MonitorDimButton.setColour (juce::TextButton::textColourOffId, palette.secondary);
    v4MonitorDimButton.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    styleBtn (v4RestoreChainButton);
    styleBtn (v4EqAddBandButton);
    styleBtn (v4EqRemoveBandButton);
    styleBtn (v4EqFlatButton);
    styleBtn (v4EqDynToggleButton);
    for (auto& b : v4CompModeButtons)
        styleBtn (b);
    styleBtn (v4PresetPrevButton);
    styleBtn (v4PresetNextButton);

    v4ThemeDrawerLabel.setColour (juce::Label::textColourId, palette.secondary);
    v4ModeDrawerLabel.setColour (juce::Label::textColourId, palette.secondary);
    v4GuideDrawerLabel.setColour (juce::Label::textColourId, palette.secondary);
    for (auto& lbl : v4InsertChoiceLabels)
        lbl.setColour (juce::Label::textColourId, palette.secondary);
    for (auto& lbl : v4EqControlLabels)
        lbl.setColour (juce::Label::textColourId, palette.secondary);

    for (auto& box : v4InsertChoiceBoxes)
    {
        box.setColour (juce::ComboBox::backgroundColourId, palette.raised);
        box.setColour (juce::ComboBox::textColourId, palette.text);
        box.setColour (juce::ComboBox::outlineColourId, palette.knobEdge.withAlpha (0.55f));
        box.setColour (juce::ComboBox::arrowColourId, palette.accent);
    }

    v4InsertToggleButton.setColour (juce::ToggleButton::textColourId, palette.text);

    for (auto& b : v4PickerCategoryButtons)
        styleBtn (b);
    for (auto& b : v4PickerZoneButtons)
        styleBtn (b);
    for (auto& b : v4PickerButtons)
        styleBtn (b);
    for (auto& b : v4CoreRestoreButtons)
        styleBtn (b);
    for (auto& b : v4SubViewButtons)
        styleBtn (b);

    v4PickerSearch.setColour (juce::TextEditor::backgroundColourId, palette.raised);
    v4PickerSearch.setColour (juce::TextEditor::textColourId, palette.text);
    v4PickerSearch.setColour (juce::TextEditor::outlineColourId, palette.knobEdge.withAlpha (0.55f));

    v4ModuleMixLabel.setColour (juce::Label::textColourId, palette.secondary);
    styleLinear (v4ModuleMixSlider);
    styleLinear (v4ModuleStLinkSlider);

    v4EqTypeBox.setColour (juce::ComboBox::backgroundColourId, palette.raised);
    v4EqTypeBox.setColour (juce::ComboBox::textColourId, palette.text);
    v4EqTypeBox.setColour (juce::ComboBox::outlineColourId, palette.knobEdge.withAlpha (0.55f));
    v4EqTypeBox.setColour (juce::ComboBox::arrowColourId, palette.accent);

    for (auto* eqS : { &v4EqFreqSlider, &v4EqGainSlider, &v4EqQSlider,
                       &v4EqDynSlider, &v4EqThreshSlider, &v4EqOutSlider })
    {
        styleLinear (*eqS);
        eqS->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        eqS->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }

    for (auto& lbl : v4InsertLabels)
        lbl.setColour (juce::Label::textColourId, palette.secondary);
    for (auto& s : v4InsertSliders)
    {
        styleLinear (s);
        s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }

    for (auto& lbl : v4MasterLabels)
        lbl.setColour (juce::Label::textColourId, palette.secondary);
    for (auto& s : v4MasterSliders)
    {
        styleLinear (s);
        s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }

    if (v4DicePopover != nullptr)
    {
        const auto popSurface = darkTheme ? palette.panel.brighter (0.06f) : palette.panel.brighter (0.03f);
        const auto popBorder = darkTheme ? juce::Colours::white.withAlpha (0.16f) : palette.border.withAlpha (0.60f);
        v4DicePopover->setPalette (popSurface, popBorder, palette.text, palette.secondary, palette.accent, darkTheme);
    }
    if (v4ModulePresetPopover != nullptr)
    {
        const auto popSurface = darkTheme ? palette.panel.brighter (0.06f) : palette.panel.brighter (0.03f);
        const auto popBorder = darkTheme ? juce::Colours::white.withAlpha (0.16f) : palette.border.withAlpha (0.60f);
        v4ModulePresetPopover->setPalette (popSurface, popBorder, palette.text, palette.secondary, palette.accent, darkTheme);
        if (v4ModulePresetPopoverOpen)
        {
            v4ModulePresetPopoverOpen = false;
            openV4ModulePresetMenu();
        }
    }

    if (v4RackStrip != nullptr)
    {
        const auto surface = (darkTheme ? palette.panel.darker (0.22f) : palette.panel.brighter (0.04f))
                                 .withAlpha (darkTheme ? 0.72f : 0.74f);
        const auto cardBg = (darkTheme ? palette.panel.brighter (0.06f) : palette.panel.darker (0.04f))
                                .withAlpha (darkTheme ? 0.78f : 0.80f);
        const auto cardSel = (darkTheme ? palette.raised.brighter (0.08f) : palette.raised.brighter (0.06f))
                                 .withAlpha (darkTheme ? 0.86f : 0.88f);
        const auto border = darkTheme ? juce::Colours::white.withAlpha (0.12f)
                                      : palette.border.withAlpha (0.40f);
        v4RackStrip->setPaletteColours (surface, cardBg, cardSel, border,
                                        palette.text, palette.secondary,
                                        (darkTheme ? palette.panel.brighter (0.08f) : palette.raised)
                                            .withAlpha (darkTheme ? 0.82f : 0.94f),
                                        palette.accent);
        syncV4RackFromProcessor();
    }

    if (v4EqView != nullptr)
    {
        const auto eqBg = darkTheme ? palette.background.darker (0.22f) : palette.panel.darker (0.05f);
        const auto grid = palette.knobEdge.withAlpha (darkTheme ? 0.35f : 0.25f);
        const auto zero = palette.secondary.withAlpha (0.55f);
        const auto eqAccent = darkTheme ? juce::Colour (0xff38bdf8) : juce::Colour (0xff0369a1);
        v4EqView->setPaletteColours (eqBg, grid, zero, eqAccent, eqBg);
    }

    if (v4ModuleVisualStage != nullptr && v4ModuleVisualStage->isVisible())
        refreshV4ModuleVisualStage();
}

void FirstAudioProcessorEditor::rememberPanelAppearance()
{
    j37panel::rememberThemeChoice (themeChoice);
    j37panel::rememberUserPalette (j37panel::userPalette);
}

void FirstAudioProcessorEditor::styleLabel (juce::Label& label,
                                            const juce::String& text,
                                            float size,
                                            juce::Colour colour,
                                            bool bold,
                                            juce::Justification justification)
{
    label.setText (text, juce::dontSendNotification);

    auto recorded = std::find_if (scaledLabels.begin(), scaledLabels.end(),
                                  [&label] (const ScaledLabelStyle& style)
                                  { return style.label == &label; });
    if (recorded == scaledLabels.end())
        scaledLabels.push_back ({ &label, size, bold });
    else
    {
        recorded->baseSize = size;
        recorded->bold = bold;
    }

    label.setFont (j37panel::panelFont (uiFontSize (size),
                                        bold ? juce::Font::bold : juce::Font::plain));
    label.setJustificationType (justification);
    label.setMinimumHorizontalScale (0.82f);
    label.setColour (juce::Label::textColourId, colour);
    label.setInterceptsMouseClicks (false, false);
}

void FirstAudioProcessorEditor::styleTransportButtons()
{
    const auto& palette = paletteFor (darkTheme);
    const auto state = lastShownTransport;

    const auto styleKey = [&palette] (juce::TextButton& button, bool isOn)
    {
        button.setToggleState (isOn, juce::dontSendNotification);
        button.setColour (juce::TextButton::buttonColourId, isOn ? palette.accent : palette.raised);
        button.setColour (juce::TextButton::buttonOnColourId, isOn ? palette.accent : palette.raised);
        button.setColour (juce::TextButton::textColourOffId, palette.text);
        button.setColour (juce::TextButton::textColourOnId, palette.text);
        button.repaint();
    };

    styleKey (transportStopButton, state == 0);
    styleKey (transportPlayButton, state == 1);
    styleKey (transportStartButton, state == 2);
}

void FirstAudioProcessorEditor::styleSpindownButton()
{
    const auto& palette = paletteFor (darkTheme);
    const auto held = lastShownSpindown;

    const auto heldColour = palette.needle;
    spindownButton.setColour (juce::TextButton::buttonColourId, held ? heldColour : palette.raised);
    spindownButton.setColour (juce::TextButton::buttonOnColourId, held ? heldColour : palette.raised);
    spindownButton.setColour (juce::TextButton::textColourOffId,
                              held ? palette.readout : palette.secondary);
    spindownButton.setColour (juce::TextButton::textColourOnId,
                              held ? palette.readout : palette.secondary);
    spindownButton.repaint();
}

void FirstAudioProcessorEditor::updateWorkflowButtons()
{
    const auto activeSlot = audioProcessor.getActiveCompareSlot();
    const auto dirty = audioProcessor.isCompareDirty();
    copyBButton.getProperties().set ("mibox_ab_slot", activeSlot);
    copyBButton.getProperties().set ("mibox_ab_dirty", dirty);
    copyBButton.setButtonText (activeSlot == 1 ? "B (LIVE)" : "COPY B");
    copyBButton.repaint();

    compareButton.getProperties().set ("mibox_ab_slot", activeSlot);
    compareButton.getProperties().set ("mibox_ab_dirty", dirty);
    compareButton.setButtonText (activeSlot == 0 ? "A / B" : "B / A");
    compareButton.repaint();

    auto& undoManager = audioProcessor.getUndoManager();
    undoButton.setEnabled (undoManager.canUndo());
    redoButton.setEnabled (undoManager.canRedo());
}

void FirstAudioProcessorEditor::openUserThemeWindow()
{
    if (userThemeWindow == nullptr)
    {
        userThemeWindow = std::make_unique<j37panel::UserThemeWindow> (
            j37panel::userPalette, j37panel::assets::activeBackground,
            j37panel::activePatinaEnabled);

        userThemeWindow->onPaletteChanged = [this] (const j37panel::UiPalette& edited)
        {
            j37panel::userPalette = edited;
            themeChoice = j37panel::ThemeChoice::user;
            applyTheme();
        };

        userThemeWindow->onBackgroundChanged = [this] (const juce::String& name)
        {
            j37panel::assets::activeBackground = name;
            j37panel::rememberBackground (name);
            rebuildPanelTextureLayers();
            repaint();
        };

        userThemeWindow->onPatinaChanged = [this] (bool enabled)
        {
            j37panel::activePatinaEnabled = enabled;
            j37panel::rememberPatinaEnabled (enabled);
            repaint();
        };

        const auto editor = getScreenBounds();
        userThemeWindow->setTopLeftPosition (
            editor.getX() + juce::jmax (0, (editor.getWidth() - userThemeWindow->getWidth()) / 2),
            editor.getY() + 48);

        userThemeWindow->show();
        return;
    }

    userThemeWindow->setPalette (j37panel::userPalette);
    userThemeWindow->setBackground (j37panel::assets::activeBackground);
    userThemeWindow->setPatinaEnabled (j37panel::activePatinaEnabled);
    userThemeWindow->show();
}
