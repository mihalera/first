// =============================================================================
//  Mix Box V4 timer tick: telemetry, file-loader status, OSC ring, 3D scene,
//  chain synchronization, and bounded animated surface repaints.
// =============================================================================

#include "PluginEditor.h"

#include "GUI/AnimationTiming.h"
#include "GUI/EditorPreferences.h"
#include "GUI/PanelPaint.h"
#include "GUI/PanelText.h"
#include "GUI/PanelTranslations.h"

#include <cmath>

using j37panel::paletteFor;

void FirstAudioProcessorEditor::refreshNeuralStatus()
{
    const auto modelRate = audioProcessor.getNeuralModelRate();
    const auto engineRate = audioProcessor.getEngineSampleRate();
    const auto modelKilo = juce::roundToInt (modelRate / 1000.0);
    const auto rateTag = modelRate > 1.0 && std::abs (modelRate - engineRate) > 1.0
                             ? juce::String (" @ ") + juce::String (modelKilo) + "K"
                             : juce::String();

    const auto& modelName = audioProcessor.getLoadedNeuralName();
    const auto status = neuralStatusReason.isNotEmpty()
                            ? xlat ("INVALID MODEL") + " (" + xlat (neuralStatusReason) + ")"
                        : audioProcessor.hasNeuralModel() && modelName.isNotEmpty()
                            ? juce::String ("MODEL: ") + modelName + rateTag
                            : xlat ("NO MODEL");

    const auto neuralTooltip = neuralStatusDetail.isNotEmpty() ? xlat (neuralStatusDetail)
                                                               : xlat (neuralStatusReason);
    if (status == lastShownNeuralStatus && neuralTooltip == lastShownNeuralTooltip)
        return;

    lastShownNeuralStatus = status;
    lastShownNeuralTooltip = neuralTooltip;
    neuralStatusLabel.setTooltip (neuralTooltip);
    neuralStatusLabel.setText (status, juce::dontSendNotification);
    neuralStatusLabel.setColour (juce::Label::textColourId,
                                 audioProcessor.hasNeuralModel()
                                     ? paletteFor (darkTheme).accent
                                     : paletteFor (darkTheme).secondary);
}

void FirstAudioProcessorEditor::refreshIrStatus()
{
    const auto& irName = audioProcessor.getLoadedIrName();
    const auto status = irStatusReason.isNotEmpty()
                            ? xlat ("INVALID IR") + " (" + xlat (irStatusReason) + ")"
                        : audioProcessor.hasIr() && irName.isNotEmpty()
                            ? juce::String ("IR: ") + irName
                            : xlat ("NO IR");

    const auto irTooltip = irStatusDetail.isNotEmpty() ? xlat (irStatusDetail)
                                                       : xlat (irStatusReason);
    if (status == lastShownIrStatus && irTooltip == lastShownIrTooltip)
        return;

    lastShownIrStatus = status;
    lastShownIrTooltip = irTooltip;
    irStatusLabel.setTooltip (irTooltip);
    irStatusLabel.setText (status, juce::dontSendNotification);
    irStatusLabel.setColour (juce::Label::textColourId,
                             audioProcessor.hasIr()
                                 ? paletteFor (darkTheme).accent
                                 : paletteFor (darkTheme).secondary);
}

void FirstAudioProcessorEditor::refreshNoiseStatus()
{
    if (! audioProcessor.isNoiseLoading())
        noiseStatusReason = audioProcessor.getNoiseError();

    const auto status = noiseStatusReason.isNotEmpty()
                            ? xlat ("INVALID PRINT") + " (" + xlat (noiseStatusReason) + ")"
                        : audioProcessor.isNoiseLoading() ? xlat ("LOADING PRINT")
                        : audioProcessor.hasNoisePrint()  ? audioProcessor.getNoiseFileName()
                                                          : xlat ("NO PRINT");

    if (status == lastShownNoiseStatus)
        return;

    lastShownNoiseStatus = status;
    noiseStatusLabel.setText (status, juce::dontSendNotification);
    noiseStatusLabel.setColour (juce::Label::textColourId,
                                audioProcessor.hasNoisePrint()
                                    ? paletteFor (darkTheme).accent
                                    : paletteFor (darkTheme).secondary);
}

void FirstAudioProcessorEditor::refreshModeButtonCaption()
{
    const auto modernOn = isModeOn ("modern_mode");
    const auto lofiOn = isModeOn ("lofi_mode");
    const auto nextText = xlat (modernOn ? "MODE: MODERN"
                                : lofiOn ? "MODE: LO-FI"
                                         : "MODE: OFF");
    const auto& palette = paletteFor (darkTheme);
    const auto modeOn = modernOn || lofiOn;
    if (modeCycleButton.getButtonText() == nextText
        && modeCycleButton.getToggleState() == modeOn
        && modeCycleButton.findColour (juce::TextButton::textColourOffId) == palette.text)
    {
        return;
    }

    modeCycleButton.setButtonText (nextText);
    modeCycleButton.setToggleState (modeOn, juce::dontSendNotification);

    modeCycleButton.setColour (juce::TextButton::buttonColourId,
                               modeOn ? palette.accent : palette.raised);
    modeCycleButton.setColour (juce::TextButton::buttonOnColourId,
                               modeOn ? palette.accent : palette.raised);
    modeCycleButton.setColour (juce::TextButton::textColourOffId, palette.text);
    modeCycleButton.setColour (juce::TextButton::textColourOnId, palette.text);
}

int FirstAudioProcessorEditor::currentTransportState() const
{
    if (auto* parameter = audioProcessor.parameters.getParameter ("transport"))
        return juce::jlimit (0, 2,
                             juce::roundToInt (parameter->convertFrom0to1 (parameter->getValue())));
    return 1;
}

juce::String FirstAudioProcessorEditor::currentTransportStatusWord() const
{
    if (audioProcessor.isSpindownHeld() || spindownButton.isDown()
        || audioProcessor.getSpindownRamp() < 0.99f)
        return "SPINDOWN";

    const int state = currentTransportState();
    if (state == 2 || audioProcessor.isTransportArmedForHost())
        return "START";
    if (state == 1)
        return "PLAY";
    return "STOP";
}

void FirstAudioProcessorEditor::repaintAnimatedSurfaces()
{
    // Static rotary knobs and toggles repaint directly on value, hover, press, or theme change;
    // avoid wasteful 60 Hz full-surface repaints over unchanged hardware controls.
}

void FirstAudioProcessorEditor::serviceGraphicsAndNativeScene (bool touchLayout)
{
    if (openGLAttachAttemptsLeft > 0)
    {
        --openGLAttachAttemptsLeft;
        if (openGLContext.isAttached())
        {
            openGLAttachAttemptsLeft = 0;
        }
        else
        {
            openGLContext.attachTo (*this);
            if (openGLContext.isAttached())
                openGLAttachAttemptsLeft = 0;
        }
    }

    if (! touchLayout && openGLContext.isAttached())
        tapeScene.serviceContextAttachment();

    if (! touchLayout && nativeSceneAttachAttemptsLeft > 0)
    {
        --nativeSceneAttachAttemptsLeft;
        if (nativeRenderer == nullptr)
            setUpNativeScene();
        if (nativeRenderer != nullptr)
            nativeSceneAttachAttemptsLeft = 0;
    }

    if (! touchLayout && nativeRenderer != nullptr && nativeRenderer->hasFatalFailure())
        shutDownNativeScene();

    if (! touchLayout && nativeRenderer != nullptr)
        submitNativeSceneFrame();
}

void FirstAudioProcessorEditor::refreshStatusLabel (bool bypassed)
{
    const auto& statusPalette = paletteFor (darkTheme);
    juce::String statusText;
    if (bypassed)
    {
        statusText = xlat ("BYPASSED / DRY");
    }
    else if (audioProcessor.lastLoadError().isNotEmpty())
    {
        statusText = xlat ("LOAD FAILED") + "  " + xlat (audioProcessor.lastLoadError());
    }
    else if (audioProcessor.getChainCompatibilityWarning().isNotEmpty())
    {
        statusText = xlat ("SOME SLOTS REQUIRE A NEWER BUILD");
    }
    else if (auto* irMixParam = audioProcessor.parameters.getRawParameterValue ("ir_mix");
             irMixParam != nullptr && irMixParam->load() >= 0.5f && ! audioProcessor.hasIr())
    {
        statusText = xlat ("NO IR LOADED");
    }
    else
    {
        const juce::String reasonKey (audioProcessor.quietOrIdleReason());
        if (reasonKey == "waiting for host")
            statusText = xlat ("WAITING FOR HOST");
        else if (reasonKey == "machine stopped")
            statusText = xlat ("MACHINE STOPPED");
        else if (reasonKey == "limiter working")
            statusText = xlat ("LIMITER WORKING");
        else
            statusText = xlat ("STEREO / REAL TIME");
    }

    statusLabel.setText (statusText, juce::dontSendNotification);
    const bool hasWarning = ! bypassed
                            && (audioProcessor.lastLoadError().isNotEmpty()
                                || audioProcessor.getChainCompatibilityWarning().isNotEmpty());
    statusLabel.setColour (juce::Label::textColourId,
                           bypassed ? statusPalette.secondary
                                    : (hasWarning ? statusPalette.needle : statusPalette.status));
}

void FirstAudioProcessorEditor::timerCallback()
{
    audioProcessor.flushPendingTransportHostSync();
    audioProcessor.drainMasteringMeter();

    if (! isShowing())
        return;

    const auto panelCovered = (parameterSheet != nullptr && parameterSheet->isOpen())
                              || (helpSheet != nullptr && helpSheet->isOpen())
                              || (presetBrowserOverlay != nullptr && presetBrowserOverlay->isVisible());
    const auto touchLayout = mibox::ui::isTouchFormFactor (
        mibox::ui::resolveFormFactor (getWidth(), getHeight()));
    const auto metersVisible = ! panelCovered && (inputMeter.isVisible() || outputMeter.isVisible());

    inputMeter.setActive (metersVisible);
    outputMeter.setActive (metersVisible);
    compressorMeterIn.setActive (metersVisible && compressorMeterIn.isVisible());
    compressorMeterOut.setActive (metersVisible && compressorMeterOut.isVisible());
    oscRing.setRedrawEnabled (! panelCovered && oscRing.isVisible());

    serviceGraphicsAndNativeScene (touchLayout);

    const auto telemetry = audioProcessor.getTelemetry();

    refreshNeuralStatus();
    refreshIrStatus();
    refreshNoiseStatus();

    if (metersVisible)
    {
        inputMeter.setLoudness (telemetry.inputPeakDb, telemetry.inputRmsDb, telemetry.inputLufs,
                                telemetry.inputVuDb, telemetry.inputCombinedDb,
                                telemetry.inputClipping);
        outputMeter.setLoudness (telemetry.outputPeakDb, telemetry.outputRmsDb,
                                 telemetry.outputLufs, telemetry.outputVuDb,
                                 telemetry.outputCombinedDb, telemetry.outputClipping);
        compressorMeterIn.setReduction (telemetry.inputGainReductionDb,
                                        telemetry.inputCompressorActivity);
        compressorMeterOut.setReduction (telemetry.outputGainReductionDb,
                                         telemetry.outputCompressorActivity);
        if (! v4Bounds.ioPanel.empty())
            repaint (v4Bounds.ioPanel.x, v4Bounds.ioPanel.bottom() - 60,
                     v4Bounds.ioPanel.w, 60);
    }

    const auto reduction = telemetry.inputGainReductionDb + telemetry.outputGainReductionDb;
    const auto activity = telemetry.compressorActivity;

    using Clock = std::chrono::steady_clock;
    const auto animationNow = Clock::now();
    const auto animationDelta
        = lastAnimationFrame == Clock::time_point{}
              ? 1.0f / static_cast<float> (j37panel::editorTimerHz)
              : juce::jlimit (0.0f, 0.25f,
                              std::chrono::duration<float> (animationNow - lastAnimationFrame).count());
    lastAnimationFrame = animationNow;
    if (! j37panel::activeReducedMotion)
        animPhase = std::fmod (animPhase + 1.65f * animationDelta, juce::MathConstants<float>::twoPi);

    const auto evenRatio = telemetry.evenHarmonicRatio;
    const auto oddRatio = telemetry.oddHarmonicRatio;
    harmonicsReadout.setText ("E " + juce::String (evenRatio * 100.0f, 1) + " %   O "
                                  + juce::String (oddRatio * 100.0f, 1) + " %",
                              juce::dontSendNotification);

    const auto& harmonicPalette = paletteFor (darkTheme);
    const auto totalHarmonics = evenRatio + oddRatio;
    const auto readoutColour = [&] (juce::Colour live, bool isLive)
    { return isLive ? live : harmonicPalette.secondary; };

    harmonicsReadout.setColour (juce::Label::textColourId,
                                readoutColour (evenRatio >= oddRatio ? harmonicPalette.status
                                                                     : harmonicPalette.needle,
                                               totalHarmonics >= 0.001f));

    const auto deckBpm = audioProcessor.getDeckTempoBpm();
    const auto deckBpmValid = audioProcessor.getDeckTempoValid();
    bpmReadout.setText (deckBpmValid
                            ? juce::String (deckBpm, 1) + " " + xlat ("BPM")
                            : juce::String (juce::roundToInt (deckBpm)) + " " + xlat ("BPM")
                                  + " (" + xlat ("default") + ")",
                        juce::dontSendNotification);
    bpmReadout.setColour (juce::Label::textColourId,
                          readoutColour (harmonicPalette.status, deckBpmValid));

    const auto trackedHz = telemetry.subfundTrackedHz;
    const auto confidence = telemetry.subfundConfidence;
    if (confidence < 0.05f || trackedHz <= 0.0f)
    {
        subfundReadout.setText (xlat ("idle - no note tracked"), juce::dontSendNotification);
        subfundReadout.setColour (juce::Label::textColourId,
                                  readoutColour (harmonicPalette.secondary, false));
    }
    else
    {
        subfundReadout.setText (juce::String (trackedHz, 1) + " Hz   "
                                    + juce::String (juce::roundToInt (confidence * 100.0f)) + " %",
                                juce::dontSendNotification);
        subfundReadout.setColour (
            juce::Label::textColourId,
            readoutColour (confidence > 0.75f ? harmonicPalette.status : harmonicPalette.needle,
                           true));
    }

    const auto antiPhaseNow = telemetry.antiPhaseAmount;
    const auto* antiPhaseGuardSetting = audioProcessor.parameters.getRawParameterValue ("anti_phase_guard");
    const auto antiPhaseGuardOn
        = antiPhaseGuardSetting == nullptr || antiPhaseGuardSetting->load() >= 0.5f;
    const auto antiPhaseText
        = ! antiPhaseGuardOn ? xlat ("off")
          : antiPhaseNow < 0.01f
              ? xlat ("clean")
              : juce::String (juce::roundToInt (antiPhaseNow * 100.0f)) + " "
                    + xlat ("% corrected");
    if (antiPhaseText != lastShownAntiPhase)
    {
        lastShownAntiPhase = antiPhaseText;
        antiPhaseReadout.setText (antiPhaseText, juce::dontSendNotification);
    }
    antiPhaseReadout.setColour (juce::Label::textColourId,
                                readoutColour (harmonicPalette.needle,
                                               antiPhaseGuardOn && antiPhaseNow >= 0.01f));

    const auto targetGlow = juce::jlimit (0.0f, 1.0f, activity * 0.7f + std::abs (reduction) / 6.0f);
    glowAmount += (targetGlow - glowAmount) * 0.18f;

    const auto drift = telemetry.transportDrift;
    driftAmount += (drift - driftAmount) * 0.25f;

    const auto bypassed = telemetry.bypassActive;
    currentBypassDisplay = bypassed;
    refreshStatusLabel (bypassed);

    const auto machineSpeed = telemetry.transportRamp;
    smoothedMachineSpeed += (machineSpeed - smoothedMachineSpeed) * 0.20f;

    const auto transportNow = currentTransportState();
    const auto spindownNow = audioProcessor.isSpindownHeld() || spindownButton.isDown();
    const auto waitingForHost = audioProcessor.isTransportArmedForHost();

    if (transportNow != lastShownTransport)
    {
        lastShownTransport = transportNow;
        styleTransportButtons();
    }
    if (spindownNow != lastShownSpindown)
    {
        lastShownSpindown = spindownNow;
        styleSpindownButton();
    }
    const auto statusWordNow = currentTransportStatusWord();
    if (statusWordNow != lastTransportStatusWord)
    {
        lastTransportStatusWord = statusWordNow;
        if (! v4Bounds.masterStrip.empty())
            repaint (v4Bounds.masterStrip.x, v4Bounds.masterStrip.y,
                     v4Bounds.masterStrip.w, v4Bounds.masterStrip.h);
    }
    refreshModeButtonCaption();

    const auto oscOn = audioProcessor.getOscEnabled();
    if (oscOn != oscPublishedOn)
    {
        oscPublishedOn = oscOn;
        audioProcessor.publishOscState (false);
        oscRing.setRunning (oscOn);
    }
    oscRing.setKey (audioProcessor.getTuningTonic(), audioProcessor.getTuningMode());
    oscRing.follow (audioProcessor.getOscBallState(), audioProcessor.getOscSector(),
                    animationDelta, j37panel::activeReducedMotion);

    const auto oscSectorNow = audioProcessor.getOscSector();
    if (oscSectorNow != lastPublishedOscSector)
    {
        lastPublishedOscSector = oscSectorNow;
        audioProcessor.publishOscState (true);
    }

    if (uiSoundTickCountdown > 0)
        --uiSoundTickCountdown;

    const auto uiSoundEnabled = audioProcessor.getUiSoundsEnabled();
    if (uiSoundEnabled != lastShownUiSoundEnabled)
    {
        lastShownUiSoundEnabled = uiSoundEnabled;
        uiSounds.setEnabled (uiSoundEnabled);
    }
    uiSounds.setBrightness (juce::jlimit (0.0f, 1.0f, glowAmount * 0.7f + activity * 0.3f));

    const auto popupIsOpen = juce::Component::getCurrentlyModalComponent() != nullptr;

    if (knobContextMenu.wheelUndoPending
        && juce::Time::getMillisecondCounterHiRes() - knobContextMenu.lastWheelMs >= 220.0)
    {
        knobContextMenu.wheelUndoPending = false;
        audioProcessor.commitPendingUiSnapshotIfChanged ("Adjust Parameter");
    }

    const auto canUndoNow = popupIsOpen ? lastShownCanUndo : audioProcessor.getUndoManager().canUndo();
    const auto canRedoNow = popupIsOpen ? lastShownCanRedo : audioProcessor.getUndoManager().canRedo();
    const auto slotNow = popupIsOpen ? lastShownSlot : audioProcessor.getActiveCompareSlot();
    const auto dirtyNow = popupIsOpen ? lastShownDirty : audioProcessor.isCompareDirty();
    if (slotNow != lastShownSlot || dirtyNow != lastShownDirty
        || canUndoNow != lastShownCanUndo || canRedoNow != lastShownCanRedo)
    {
        lastShownSlot = slotNow;
        lastShownDirty = dirtyNow;
        lastShownCanUndo = canUndoNow;
        lastShownCanRedo = canRedoNow;
        updateWorkflowButtons();
    }

    const auto userPresetNow = popupIsOpen ? lastShownUserPreset : audioProcessor.getCurrentPresetName();
    const auto presetDirtyNow = popupIsOpen ? lastShownPresetDirty : audioProcessor.isPresetDirty();
    if (userPresetNow != lastShownUserPreset || presetDirtyNow != lastShownPresetDirty)
    {
        lastShownUserPreset = userPresetNow;
        lastShownPresetDirty = presetDirtyNow;
        updateWorkflowButtons();
        refreshV4PresetPillCaption();
    }

    if (v4RackStrip != nullptr && ! popupIsOpen)
    {
        const auto st = audioProcessor.getChainState();
        juce::String sig;
        auto appendVec = [&] (const char* tag, const std::vector<mibox::ChainEntry>& v)
        {
            sig << tag;
            for (const auto& e : v)
                sig << static_cast<int> (e.kind) << ":" << e.instance << ":"
                    << (e.bypass ? 1 : 0) << ",";
        };
        appendVec ("P|", st.pre);
        appendVec ("O|", st.order);
        appendVec ("M|", st.mid);
        appendVec ("S|", st.post);
        sig << "R|";
        for (const auto k : st.removedCore)
            sig << static_cast<int> (k) << ",";
        sig << "B|";
        for (const auto k : st.bypassedCore)
            sig << static_cast<int> (k) << ",";
        if (sig != v4LastChainSignature)
        {
            syncV4RackFromProcessor();
            resized();
        }
    }

    updateDicePopoverState();

    if (isShowing() && ++compareMirrorTick >= j37panel::editorTimerHz / 5)
    {
        compareMirrorTick = 0;
        audioProcessor.updateActiveCompareSlot();
        if (v4RackStrip != nullptr && ! panelCovered)
        {
            for (std::size_t i = 0; i < v4RackEntries.size(); ++i)
                v4RackStrip->updateCardStatusNote (
                    static_cast<int> (i), computeCardStatusNote (v4RackEntries[i]));
        }
    }

    if (v4RackStrip != nullptr && ! panelCovered)
    {
        const float outAct = juce::jlimit (0.0f, 1.0f, (telemetry.outputCombinedDb + 48.0f) / 42.0f);
        for (std::size_t i = 0; i < v4RackEntries.size(); ++i)
        {
            const auto& e = v4RackEntries[i].entry;
            if (e.bypass)
            {
                v4RackStrip->updateCardActivity (static_cast<int> (i), 0.0f, false);
                continue;
            }
            float act = 0.0f;
            bool isGr = false;
            if (e.kind == mibox::ModuleKind::insertComp)
            {
                act = juce::jlimit (0.0f, 1.0f, audioProcessor.getInsertCompGainReductionDb (e.instance) / 18.0f);
                isGr = true;
            }
            else if (e.kind == mibox::ModuleKind::limiter)
            {
                act = juce::jlimit (0.0f, 1.0f, audioProcessor.getLimiterGrDb() / 12.0f);
                isGr = true;
            }
            else if (e.kind == mibox::ModuleKind::clipper)
            {
                act = juce::jlimit (0.0f, 1.0f, audioProcessor.getClipperClipDb() / 12.0f);
                isGr = true;
            }
            else if (e.kind == mibox::ModuleKind::gate)
            {
                act = juce::jlimit (0.0f, 1.0f, audioProcessor.getGateGrDb() / 24.0f);
                isGr = true;
            }
            else if (e.kind == mibox::ModuleKind::antiResonant)
            {
                act = juce::jlimit (0.0f, 1.0f, audioProcessor.getAntiResPeakReductionDb() / 12.0f);
                isGr = true;
            }
            else
            {
                const float mix01 = juce::jlimit (0.0f, 1.0f,
                                                  v4ReadApvtsDenorm (
                                                      e.kind == mibox::ModuleKind::tape
                                                          ? juce::String ("core_tape_mix")
                                                          : juce::String {},
                                                      100.0f) / 100.0f);
                act = outAct * mix01;
            }
            v4RackStrip->updateCardActivity (static_cast<int> (i), act, isGr);
        }
    }

    if (const auto* rawDrive = audioProcessor.parameters.getRawParameterValue ("drive"))
        sceneDrive = rawDrive->load();

    if (! panelCovered && v4EqView != nullptr && v4EqView->isVisible())
    {
        v4EqView->setSpectrumBandsDb (telemetry.spectrumBandsDb);
        if (v4SelectedIsEq())
        {
            const int eqInst = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance;
            v4EqView->setLiveDynGainDb (audioProcessor.getInsertEqLiveDynGainDb (eqInst));
        }
    }

    if (! panelCovered)
        syncV4ActiveControlsFromApvts();

    if (! panelCovered && v4ModuleVisualStage != nullptr && v4ModuleVisualStage->isVisible())
    {
        refreshV4ModuleVisualStage (&telemetry);
        v4ModuleVisualStage->tickAnimation (animationDelta, j37panel::activeReducedMotion);
    }

    tapeScene.setReducedMotion (j37panel::activeReducedMotion);
    if (! panelCovered && tapeScene.isVisible())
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
        hw.transportMode = transportNow;
        hw.spindown = spindownNow;
        hw.bypassed = audioProcessor.getChainState().isCoreBypassed (mibox::ModuleKind::tape);
        tapeScene.setTapeHardwareState (hw);

        tapeScene.setAudioState (
            juce::jlimit (0.0f, 1.0f, juce::jmap (telemetry.outputCombinedDb, -48.0f, 0.0f, 0.0f, 1.0f)),
            juce::jlimit (0.0f, 1.0f, sceneDrive),
            juce::jlimit (0.0f, 1.0f, std::abs (reduction) / 6.0f),
            juce::jlimit (-1.0f, 1.0f, (driftAmount - 0.5f) * 2.0f),
            juce::jlimit (0.0f, 1.0f, smoothedMachineSpeed),
            juce::jlimit (0.0f, 1.0f, audioProcessor.getOutputPeakLevel()));

        const juce::String trLabel = hw.bypassed ? "POWER OFF"
                                     : (transportNow == 0 ? "STOPPED"
                                        : (spindownNow ? "SPINDOWN" : "PLAYING"));
        const auto spTxt = speedBox.getText().isNotEmpty()
                               ? speedBox.getText().toUpperCase()
                               : juce::String ("15 IPS");
        const auto tpTxt = tapeTypeBox.getText().isNotEmpty()
                               ? tapeTypeBox.getText().toUpperCase()
                               : juce::String ("J37");
        const auto bpmTxt = juce::String (juce::roundToInt (deckBpm)) + " BPM";
        const bool narrowPortrait = touchLayout && getWidth() < 520;
        const auto sep = juce::String::fromUTF8 (narrowPortrait ? " \xc2\xb7 " : "  \xc2\xb7  ");
        const auto summary = narrowPortrait ? (spTxt + sep + tpTxt + sep + bpmTxt)
                                            : (trLabel + sep + spTxt + sep + tpTxt + sep + bpmTxt);
        tapeScene.setHudTelemetry (summary, evenRatio * 100.0f, oddRatio * 100.0f);
    }

    configureTextureWeights (sceneDrive, juce::jlimit (0.0f, 1.0f, std::abs (reduction) / 6.0f));

    const auto animationMoving = ! j37panel::activeReducedMotion
                                 && j37panel::panelIsAnimating (
                                     transportNow != 0, spindownNow, waitingForHost,
                                     activity, driftAmount);
    const auto animationPaintIntervalTicks = j37panel::paintIntervalTicksFor (animationMoving);

    if (openGLContext.isAttached())
    {
        const auto interval = j37panel::swapIntervalFor (animationMoving);
        if (interval != appliedSwapInterval)
        {
            appliedSwapInterval = interval;
            openGLContext.setSwapInterval (interval);
        }
    }
    if (! popupIsOpen && ! panelCovered && ++animationPaintTick >= animationPaintIntervalTicks)
    {
        animationPaintTick = 0;
        repaintAnimatedSurfaces();
    }
}
