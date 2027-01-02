// =============================================================================
//  Mix Box V4 offscreen render & interaction verification harness.
//
//  Renders the real shipping FirstAudioProcessorEditor headlessly across all
//  6 themes, EN/UK translations, all 5 UiFormFactor modes, all 10 core
//  containers, Parametric EQ insert, drag-drop reorder, ALL grid expansion,
//  floating ENGINE/SETTINGS/I/O drawers, PresetBrowserOverlay, and HelpSheet.
// =============================================================================

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "GUI/EditorPreferences.h"
#include "GUI/ModuleMiniPresets.h"
#include "GUI/PanelContainers.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

struct MixBoxRenderProbe
{
    explicit MixBoxRenderProbe (FirstAudioProcessorEditor& e) : editor (e) {}

    j37panel::ThemeChoice theme() const noexcept { return editor.themeChoice; }
    void useTheme (j37panel::ThemeChoice choice)
    {
        editor.themeChoice = choice;
        editor.applyTheme();
    }

    void useUserPalette (const j37panel::UiPalette& p)
    {
        j37panel::userPalette = p;
        editor.applyTheme();
    }

    void useLanguage (int lang) { editor.applyLanguage (lang); }
    void selectEntry (int idx, bool detail = false) { editor.selectV4RackEntry (idx, detail); }
    void setSubView (int containerIdx, int sub)
    {
        editor.v4SubViewPerContainer[static_cast<std::size_t> (containerIdx)] = sub;
        editor.updateV4SelectionWidgets();
        editor.resized();
    }
    void addInsert (mibox::ModuleKind kind) { editor.addV4Insert (kind); }
    void removeSelectedInsert() { editor.removeV4SelectedInsert(); }
    void removeModuleAt (int idx) { editor.removeV4ModuleAt (idx); }
    void restoreCoreModule (mibox::ModuleKind kind) { editor.restoreV4CoreModule (kind); }
    void toggleBypassAt (int idx) { editor.toggleV4BypassAt (idx); }
    void reorder (int from, int to) { editor.reorderV4Card (from, to); }
    void resetOrder() { editor.resetV4CoreOrder(); }
    void toggleDrawer (int kind) { editor.toggleV4Drawer (kind); }
    void toggleAll (bool expand)
    {
        editor.v4AllExpanded = expand;
        if (editor.v4RackStrip != nullptr)
            editor.v4RackStrip->setExpandedAll (expand);
        editor.resized();
    }
    void togglePicker (bool open)
    {
        editor.v4PickerOpen = open;
        editor.resized();
    }
    void setPickerCategory (int cat)
    {
        editor.v4PickerCategory = cat;
        if (cat >= 0 && cat < static_cast<int> (editor.v4PickerCategoryButtons.size()))
            editor.v4PickerCategoryButtons[static_cast<std::size_t> (cat)].setToggleState (
                true, juce::dontSendNotification);
        editor.resized();
    }
    void setDiceMode (int modeInt)
    {
        editor.diceMode = static_cast<FirstAudioProcessorEditor::DiceMode> (modeInt);
        editor.syncDiceButtonVisualState();
    }
    void runDiceMode (int modeInt)
    {
        setDiceMode (modeInt);
        editor.randomiseAllParametersWithMode (editor.diceMode);
    }
    void openDicePopover (bool pinned) { editor.openDicePopover (pinned); }
    void closeDicePopover() { editor.closeDicePopover(); }
    bool isDicePopoverVisible() const
    {
        return editor.v4DicePopover != nullptr && editor.v4DicePopover->isVisible();
    }
    bool isDicePopoverPinned() const
    {
        return editor.v4DicePopover != nullptr && editor.v4DicePopover->isPinned();
    }
    void togglePresetBrowser() { editor.togglePresetBrowser(); }
    bool hasInitialV4Layout() const
    {
        return ! editor.v4Bounds.topBar.empty()
               && ! editor.v4Bounds.rackStrip.empty()
               && ! editor.v4Bounds.moduleCanvas.empty()
               && ! editor.v4Bounds.masterStrip.empty()
               && editor.v4RackStrip != nullptr
               && editor.v4RackStrip->isVisible()
               && ! editor.v4RackStrip->getBounds().isEmpty()
               && editor.titleLabel.isVisible()
               && ! editor.titleLabel.getBounds().isEmpty();
    }
    bool isPortraitQuickBarPopulated() const
    {
        if (editor.v4Bounds.portraitQuickBar.empty())
            return false;
        const auto qb = juce::Rectangle<int> (
            editor.v4Bounds.portraitQuickBar.x, editor.v4Bounds.portraitQuickBar.y,
            editor.v4Bounds.portraitQuickBar.w, editor.v4Bounds.portraitQuickBar.h);
        for (const juce::Component* c : { static_cast<const juce::Component*> (&editor.compareButton),
                                          static_cast<const juce::Component*> (&editor.undoButton),
                                          static_cast<const juce::Component*> (&editor.redoButton),
                                          static_cast<const juce::Component*> (&editor.randomButton),
                                          static_cast<const juce::Component*> (&editor.deltaButton),
                                          static_cast<const juce::Component*> (&editor.v4AssistButton) })
        {
            if (! c->isVisible() || ! qb.contains (c->getBounds()))
                return false;
        }
        return true;
    }
    bool isModulePresetButtonVisible() const { return editor.v4ModulePresetButton.isVisible(); }
    bool isUndoRedoVisible() const { return editor.undoButton.isVisible() && editor.redoButton.isVisible(); }
    bool isMoveButtonsVisible() const
    {
        return editor.v4MoveLeftButton.isVisible() && editor.v4MoveRightButton.isVisible();
    }
    bool isPickerTouchScrollEnabled() const
    {
        return editor.v4PickerViewport.getScrollOnDragMode()
               == juce::Viewport::ScrollOnDragMode::nonHover;
    }
    void openModulePresetPopover() { editor.openV4ModulePresetMenu(); }
    void closeModulePresetPopover() { editor.closeV4ModulePresetPopover(); }
    bool isModulePresetPopoverInsideBounds() const
    {
        if (editor.v4ModulePresetPopover == nullptr || ! editor.v4ModulePresetPopover->isVisible())
            return false;
        return editor.getLocalBounds().contains (editor.v4ModulePresetPopover->getBounds());
    }
    void toggleHelpSheet() { editor.toggleHelpSheet(); }
    void applyMiniPreset (int idx) { editor.applyV4ModuleMiniPreset (idx); }
    void cycleMiniPreset() { editor.cycleV4ModuleMiniPreset(); }
    void openMiniPresetPopover() { editor.openV4ModulePresetMenu(); }
    void closeMiniPresetPopover() { editor.closeV4ModulePresetPopover(); }
    bool isMiniPresetPopoverOpen() const noexcept { return editor.v4ModulePresetPopoverOpen; }
    bool isMiniPresetPopoverVisible() const noexcept { return editor.v4ModulePresetPopover != nullptr && editor.v4ModulePresetPopover->isVisible(); }
    void setLanguage (int langIdx) { editor.applyLanguage (langIdx); }
    juce::String miniPresetPillText() const { return editor.v4ModulePresetButton.getButtonText(); }

    juce::String spindownCaption() const { return editor.spindownButton.getButtonText(); }
    juce::String transportStatusWord() const { return editor.currentTransportStatusWord(); }
    void setTransportChoice (int state)
    {
        if (auto* p = editor.audioProcessor.parameters.getParameter ("transport"))
            p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (state)));
        editor.repaint();
    }
    void setSpindownHold (bool held)
    {
        editor.audioProcessor.setSpindownHeld (held);
        editor.repaint();
    }
    bool isTapeSceneVisible() const { return editor.tapeScene.isVisible(); }
    juce::Component* stageComponent() const { return editor.v4ModuleVisualStage.get(); }
    TapeScene& tapeSceneComponent() { return editor.tapeScene; }
    void sendStageMove (juce::Point<float> pos)
    {
        auto* c = editor.v4ModuleVisualStage.get();
        if (c == nullptr)
            return;
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent move (src, pos, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, now, pos, now, 0, false);
        c->mouseMove (move);
    }
    void sendStageDoubleClick (juce::Point<float> pos)
    {
        auto* c = editor.v4ModuleVisualStage.get();
        if (c == nullptr)
            return;
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const juce::ModifierKeys mods (juce::ModifierKeys::leftButtonModifier);
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent e1 (src, pos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, now, pos, now, 1, false);
        c->mouseDown (e1);
        c->mouseUp (e1);
        const juce::MouseEvent e2 (src, pos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, now, pos, now, 2, false);
        c->mouseDown (e2);
        c->mouseUp (e2);
        c->mouseDoubleClick (e2);
    }
    void sendDeckMove (juce::Point<float> pos)
    {
        auto& c = editor.tapeScene;
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent move (src, pos, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, pos, now, 0, false);
        c.mouseMove (move);
    }
    void sendDeckDoubleClick (juce::Point<float> pos)
    {
        auto& c = editor.tapeScene;
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const juce::ModifierKeys mods (juce::ModifierKeys::leftButtonModifier);
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent e1 (src, pos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, pos, now, 1, false);
        c.mouseDown (e1);
        c.mouseUp (e1);
        const juce::MouseEvent e2 (src, pos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, pos, now, 2, false);
        c.mouseDown (e2);
        c.mouseUp (e2);
        c.mouseDoubleClick (e2);
    }
    void sendStageClick (juce::Point<float> pos, bool rightClick = false)
    {
        auto* c = editor.v4ModuleVisualStage.get();
        if (c == nullptr)
            return;
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const juce::ModifierKeys mods (rightClick ? juce::ModifierKeys::rightButtonModifier
                                                  : juce::ModifierKeys::leftButtonModifier);
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent down (src, pos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, now, pos, now, 1, false);
        c->mouseDown (down);
        c->mouseUp (down);
    }
    void sendStageDrag (juce::Point<float> startPos, juce::Point<float> endPos)
    {
        auto* c = editor.v4ModuleVisualStage.get();
        if (c == nullptr)
            return;
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const juce::ModifierKeys mods (juce::ModifierKeys::leftButtonModifier);
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent down (src, startPos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, now, startPos, now, 1, false);
        const juce::MouseEvent drag (src, endPos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, now, startPos, now, 1, true);
        const juce::MouseEvent up (src, endPos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, now, startPos, now, 1, true);
        c->mouseDown (down);
        c->mouseDrag (drag);
        c->mouseUp (up);
    }
    void sendDeckClick (juce::Point<float> pos)
    {
        auto& c = editor.tapeScene;
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const juce::ModifierKeys mods (juce::ModifierKeys::leftButtonModifier);
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent down (src, pos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, pos, now, 1, false);
        c.mouseDown (down);
        c.mouseUp (down);
    }
    void sendDeckDrag (juce::Point<float> startPos, juce::Point<float> endPos)
    {
        auto& c = editor.tapeScene;
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const juce::ModifierKeys mods (juce::ModifierKeys::leftButtonModifier);
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent down (src, startPos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, startPos, now, 1, false);
        const juce::MouseEvent drag (src, endPos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, startPos, now, 1, true);
        const juce::MouseEvent up (src, endPos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, startPos, now, 1, true);
        c.mouseDown (down);
        c.mouseDrag (drag);
        c.mouseUp (up);
    }
    bool isEqViewVisible() const { return editor.v4EqView != nullptr && editor.v4EqView->isVisible(); }
    bool isEqDockedVisible() const { return editor.v4EqTypeBox.isVisible(); }
    int rackEntryCount() const noexcept { return static_cast<int> (editor.v4RackEntries.size()); }
    int findRackEntry (mibox::ModuleKind kind) const noexcept
    {
        for (int i = 0; i < static_cast<int> (editor.v4RackEntries.size()); ++i)
            if (editor.v4RackEntries[static_cast<std::size_t> (i)].entry.kind == kind)
                return i;
        return -1;
    }
    bool isPickerSearchVisible() const { return editor.v4PickerSearch.isVisible(); }
    bool isDrawerBackdropVisible() const
    {
        return editor.v4DrawerBackdrop != nullptr && editor.v4DrawerBackdrop->isVisible();
    }
    bool isPolarityVisible() const { return editor.polarityButton.isVisible(); }
    bool isOscRingVisible() const { return editor.oscRing.isVisible(); }
    bool isDitherControlsVisible() const
    {
        return editor.ditherOnButton.isVisible()
               && editor.ditherBitsBox.isVisible()
               && editor.ditherShapingBox.isVisible();
    }
    bool isThemeButtonVisible() const { return editor.themeButton.isVisible(); }
    bool isLanguageBoxVisible() const { return editor.languageBox.isVisible(); }
    bool isReducedMotionVisible() const { return editor.reducedMotionButton.isVisible(); }
    void clickReducedMotion (bool on)
    {
        editor.reducedMotionButton.setToggleState (on, juce::sendNotificationSync);
    }
    double masterWidthValue() const { return editor.v4MasterSliders[3].getValue(); }
    juce::String masterWidthText() const
    {
        return editor.v4MasterSliders[3].getTextFromValue (editor.v4MasterSliders[3].getValue());
    }
    bool isMasterStripFourControls() const
    {
        for (std::size_t i = 0; i < 4; ++i)
        {
            if (! editor.v4MasterSliders[i].isVisible())
                return false;
            if (i > 0 && editor.v4MasterSliders[i].getX() < editor.v4MasterSliders[i - 1].getRight())
                return false;
        }
        return true;
    }
    bool areModuleHeaderCapsulesClean() const
    {
        const auto ag = editor.v4ModuleAutoGainButton.getBounds();
        const auto sl = editor.v4ModuleStLinkSlider.getBounds();
        const auto mx = editor.v4ModuleMixSlider.getBounds();
        return editor.v4ModuleAutoGainButton.isVisible()
               && editor.v4ModuleStLinkSlider.isVisible()
               && editor.v4ModuleMixSlider.isVisible()
               && ! ag.isEmpty() && ! sl.isEmpty() && ! mx.isEmpty()
               && ! ag.intersects (sl) && ! sl.intersects (mx) && ! ag.intersects (mx);
    }
    void setModuleAutoGain (bool on)
    {
        editor.v4ModuleAutoGainButton.setToggleState (on, juce::sendNotificationSync);
        editor.repaint();
    }
    void setModuleStLink (double pct)
    {
        editor.v4ModuleStLinkSlider.setValue (pct, juce::sendNotificationSync);
        editor.repaint();
    }
    void clickCompMode (int mode)
    {
        const auto idx = static_cast<std::size_t> (juce::jlimit (0, 7, mode));
        if (editor.v4CompModeButtons[idx].onClick)
            editor.v4CompModeButtons[idx].onClick();
    }
    int activeInsertParamCount() const noexcept
    {
        return static_cast<int> (editor.v4ActiveInsertParamIds.size());
    }
    int selectedRackIndex() const noexcept { return editor.v4SelectedIndex; }
    bool sendRackKey (const juce::KeyPress& key)
    {
        return editor.v4RackStrip != nullptr && editor.v4RackStrip->handleCardKeyPress (key);
    }
    bool sendEditorKey (const juce::KeyPress& key)
    {
        return editor.keyPressed (key);
    }
    void refreshStatus() { editor.refreshStatusLabel (false); }
    void seedLiveDemoMeters()
    {
        editor.inputMeter.setActive (true);
        editor.outputMeter.setActive (true);
        editor.compressorMeterOut.setActive (true);
        for (int i = 0; i < 40; ++i)
        {
            // Force fresh first-frame 1/60 s step so ballistic smoothers converge quickly
            editor.inputMeter.setActive (false);
            editor.inputMeter.setActive (true);
            editor.inputMeter.setLoudness (-4.2f, -15.4f, -16.1f, -14.0f, -14.5f, false);

            editor.outputMeter.setActive (false);
            editor.outputMeter.setActive (true);
            editor.outputMeter.setLoudness (-1.4f, -12.8f, -14.1f, -11.5f, -12.0f, false);

            editor.compressorMeterOut.setActive (false);
            editor.compressorMeterOut.setActive (true);
            editor.compressorMeterOut.setReduction (-1.8f, 0.65f);
        }
        editor.tapeScene.setAudioState (0.72f, 0.55f, 0.25f, 0.05f, 1.0f, 0.78f);
        editor.tapeScene.setHudTelemetry (
            juce::String::fromUTF8 ("PLAYING  \xc2\xb7  15 IPS  \xc2\xb7  J37  \xc2\xb7  120 BPM"),
            1.8f, 0.4f);
    }
    juce::String statusLabelText() const { return editor.statusLabel.getText(); }
    bool isPresetBrowserVisible() const
    {
        return editor.presetBrowserOverlay != nullptr && editor.presetBrowserOverlay->isVisible();
    }
    bool isHelpSheetOpen() const
    {
        return editor.helpSheet != nullptr && editor.helpSheet->isOpen();
    }
    bool isBackButtonVisible() const { return editor.v4BackButton.isVisible(); }
    const mibox::ui::V4ShellBounds& bounds() const noexcept { return editor.v4Bounds; }

  private:
    FirstAudioProcessorEditor& editor;
};

namespace
{
    int checks = 0;
    int failures = 0;

    void expect (bool ok, const juce::String& message)
    {
        ++checks;
        if (! ok)
        {
            ++failures;
            std::fprintf (stderr, "  FAIL  %s\n", message.toRawUTF8());
        }
    }

    juce::Image renderComponent (juce::Component& c)
    {
        juce::Image img (juce::Image::ARGB, juce::jmax (1, c.getWidth()),
                         juce::jmax (1, c.getHeight()), true);
        juce::Graphics g (img);
        c.paintEntireComponent (g, true);
        return img;
    }

    bool imageHasContent (const juce::Image& img)
    {
        if (! img.isValid() || img.getWidth() < 16 || img.getHeight() < 16)
            return false;
        const auto first = img.getPixelAt (8, 8);
        int diffs = 0;
        for (int y = 0; y < img.getHeight(); y += 7)
            for (int x = 0; x < img.getWidth(); x += 11)
                if (img.getPixelAt (x, y) != first)
                    ++diffs;
        return diffs > 20;
    }

    void saveEvidence (const juce::String& dirPath, const juce::String& fileName,
                       const juce::Image& img)
    {
        if (dirPath.isEmpty())
            return;
        juce::File dir (dirPath);
        dir.createDirectory();
        juce::FileOutputStream out (dir.getChildFile (fileName));
        if (out.openedOk())
        {
            out.setPosition (0);
            out.truncate();
            juce::PNGImageFormat png;
            png.writeImageToStream (img, out);
        }
    }

    double relativeLuminance (juce::Colour c) noexcept
    {
        auto lin = [] (double v) noexcept
        {
            return v <= 0.03928 ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4);
        };
        const double r = lin (c.getFloatRed());
        const double g = lin (c.getFloatGreen());
        const double b = lin (c.getFloatBlue());
        return 0.2126 * r + 0.7152 * g + 0.0722 * b;
    }

    double contrastRatio (juce::Colour a, juce::Colour b) noexcept
    {
        const double l1 = relativeLuminance (a);
        const double l2 = relativeLuminance (b);
        return (std::max (l1, l2) + 0.05) / (std::min (l1, l2) + 0.05);
    }

    juce::String themeName (j37panel::ThemeChoice c)
    {
        switch (c)
        {
            case j37panel::ThemeChoice::ivory:        return "ivory";
            case j37panel::ThemeChoice::charcoal:     return "charcoal";
            case j37panel::ThemeChoice::metal:        return "metal";
            case j37panel::ThemeChoice::darkMetal:    return "darkMetal";
            case j37panel::ThemeChoice::whiteMonster: return "whiteMonster";
            case j37panel::ThemeChoice::user:         return "user";
        }
        return "unknown";
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const auto evidenceDir = juce::SystemStats::getEnvironmentVariable (
        "J37_RENDER_EVIDENCE_DIR", {});

    FirstAudioProcessor processor;
    std::unique_ptr<FirstAudioProcessorEditor> editor (
        dynamic_cast<FirstAudioProcessorEditor*> (processor.createEditor()));
    expect (editor != nullptr, "createEditor() returns FirstAudioProcessorEditor");
    if (editor == nullptr)
        return 1;

    MixBoxRenderProbe probe (*editor);

    // 0. Initial launch layout regression (Standalone/hosts that do not send a second resize)
    expect (probe.hasInitialV4Layout(),
            "editor constructs with full V4 layout bounds before any external resize");
    {
        const auto launchImg = editor->createComponentSnapshot (editor->getLocalBounds());
        expect (launchImg.isValid() && launchImg.getWidth() > 0 && launchImg.getHeight() > 0,
                "initial launch snapshot has valid non-zero dimensions");
        if (launchImg.isValid() && launchImg.getWidth() > 0 && launchImg.getHeight() > 0)
        {
            // Confirm top bar, rack strip, inspector, and master strip are not blank/flat
            int distinctSamples = 0;
            const auto refPx = launchImg.getPixelAt (launchImg.getWidth() / 2,
                                                     launchImg.getHeight() / 2);
            for (int sy = 0; sy < 8; ++sy)
            {
                const int py = juce::jlimit (0, launchImg.getHeight() - 1,
                                             (launchImg.getHeight() * (sy * 2 + 1)) / 16);
                for (int sx = 0; sx < 8; ++sx)
                {
                    const int px = juce::jlimit (0, launchImg.getWidth() - 1,
                                                 (launchImg.getWidth() * (sx * 2 + 1)) / 16);
                    const auto c = launchImg.getPixelAt (px, py);
                    if (std::abs (int (c.getRed()) - int (refPx.getRed()))
                            + std::abs (int (c.getGreen()) - int (refPx.getGreen()))
                            + std::abs (int (c.getBlue()) - int (refPx.getBlue())) > 18)
                        ++distinctSamples;
                }
            }
            expect (distinctSamples >= 12,
                    "initial launch snapshot renders full UI panels rather than bare backdrop");
            saveEvidence (evidenceDir, "ux_initial_launch.png", launchImg);
        }
    }

    const auto originalTheme = probe.theme();
    const auto originalUserPalette = j37panel::userPalette;
    const bool originalReducedMotion = j37panel::activeReducedMotion;
    const auto originalW = editor->getWidth();
    const auto originalH = editor->getHeight();

    // 1. Verify SPINDOWN caption contract (never renamed to BRAKE) & Master WIDTH binding
    expect (probe.spindownCaption() == "SPINDOWN",
            "SPINDOWN button keeps its SPINDOWN caption");
    expect (std::abs (probe.masterWidthValue() - 0.5) < 0.05
                && probe.masterWidthText().contains ("50"),
            "Master Strip WIDTH is bound to stereo_width (50 %)");

    // 1b. WCAG 2.2 AA contrast audit across all 5 stock palettes
    const j37panel::ThemeChoice stockThemes[] = {
        j37panel::ThemeChoice::ivory,
        j37panel::ThemeChoice::charcoal,
        j37panel::ThemeChoice::metal,
        j37panel::ThemeChoice::darkMetal,
        j37panel::ThemeChoice::whiteMonster
    };
    for (const auto th : stockThemes)
    {
        const auto& p = j37panel::paletteForTheme (th);
        const auto name = themeName (th);
        expect (contrastRatio (p.text, p.panel) >= 4.5,
                "WCAG AA text/panel >= 4.5:1 on " + name);
        expect (contrastRatio (p.text, p.raised) >= 4.5,
                "WCAG AA text/raised >= 4.5:1 on " + name);
        expect (contrastRatio (p.secondary, p.panel) >= 4.5,
                "WCAG AA secondary/panel >= 4.5:1 on " + name);
        expect (contrastRatio (p.accent, p.panel) >= 3.0,
                "WCAG AA accent/panel >= 3.0:1 on " + name);
        expect (contrastRatio (p.accent, p.raised) >= 3.0,
                "WCAG AA accent/raised >= 3.0:1 on " + name);
    }

    // 2. All 6 themes x 2 languages (EN/UK) at desktopStandard (1180x760)
    const j37panel::ThemeChoice allThemes[] = {
        j37panel::ThemeChoice::ivory,
        j37panel::ThemeChoice::charcoal,
        j37panel::ThemeChoice::metal,
        j37panel::ThemeChoice::darkMetal,
        j37panel::ThemeChoice::whiteMonster,
        j37panel::ThemeChoice::user
    };

    auto customUserPal = j37panel::paletteForTheme (j37panel::ThemeChoice::ivory);
    customUserPal.accent = juce::Colour (0xff2f7f5f);
    probe.useUserPalette (customUserPal);

    j37panel::phoneLayoutRenderOverride = false;
    editor->setSize (1180, 760);

    for (const auto th : allThemes)
    {
        for (int lang = 0; lang < 2; ++lang)
        {
            probe.useTheme (th);
            probe.useLanguage (lang);
            const auto img = renderComponent (*editor);
            expect (imageHasContent (img),
                    "theme " + themeName (th) + (lang == 0 ? "/en" : "/uk") + " renders content");
        }
    }

    // 3. Studio Metal & Dark Metal desktop evidence + all 10 core containers & sub-views
    probe.useLanguage (0);
    probe.useTheme (j37panel::ThemeChoice::metal);
    editor->setSize (1180, 760);
    probe.selectEntry (1); // 02 · TAPE
    saveEvidence (evidenceDir, "v4-desktopStandard-metal-tape.png", renderComponent (*editor));
    probe.seedLiveDemoMeters();
    saveEvidence (evidenceDir, "v4-desktopStandard-metal-live.png", renderComponent (*editor));

    probe.useTheme (j37panel::ThemeChoice::darkMetal);
    editor->setSize (1180, 760);
    probe.selectEntry (0); // 01 · TAPE

    expect (probe.isTapeSceneVisible(), "01 · TAPE shows 3D TapeScene inside module canvas");
    expect (! probe.isEqViewVisible(), "01 · TAPE does NOT show Graph EQ");
    expect (probe.isMasterStripFourControls(), "Master Strip shows 4 ordered controls (INPUT, MIX, OUTPUT, WIDTH)");
    expect (probe.areModuleHeaderCapsulesClean(), "AUTO GAIN, ST LINK, and MIX capsules are visible without overlap");
    saveEvidence (evidenceDir, "v4-desktopStandard-darkMetal-tape.png", renderComponent (*editor));
    probe.setModuleAutoGain (true);
    probe.setModuleStLink (65.0);
    saveEvidence (evidenceDir, "v4-desktopStandard-darkMetal-tape-ag-on.png", renderComponent (*editor));
    probe.setModuleAutoGain (false);
    probe.setModuleStLink (100.0);

    // Default chain boots cleanly with the 6 base core modules (optional front-end/sat/amp+neural/fx added via '+').
    expect (probe.rackEntryCount() == static_cast<int> (mibox::baseCoreKindCount),
            "default chain starts with the 6 base core modules");

    // Verify hover-activated, dwell-pinned DiceModePopover opens cleanly below the Dice icon
    probe.openDicePopover (false);
    expect (probe.isDicePopoverVisible() && ! probe.isDicePopoverPinned(),
            "DiceModePopover opens unpinned on hover");
    probe.openDicePopover (true);
    expect (probe.isDicePopoverVisible() && probe.isDicePopoverPinned(),
            "DiceModePopover pins after dwell");
    saveEvidence (evidenceDir, "v4-dice-popover-open.png", renderComponent (*editor));
    probe.closeDicePopover();
    expect (! probe.isDicePopoverVisible(), "DiceModePopover closes cleanly");

    for (int c = 0; c < static_cast<int> (mibox::baseCoreKindCount); ++c)
    {
        probe.selectEntry (c);
        const auto& spec = j37panel::containerSpecs[static_cast<std::size_t> (c)];
        const int subCount = juce::jmax (1, static_cast<int> (spec.subViewCount));
        for (int s = 0; s < subCount; ++s)
        {
            if (spec.subViewCount > 0)
                probe.setSubView (c, s);
            const bool shouldShowTape = (c == static_cast<int> (mibox::ModuleKind::tape));
            expect (probe.isTapeSceneVisible() == shouldShowTape,
                    juce::String ("container ") + spec.name + " TapeScene visibility matches");
            const auto rendered = renderComponent (*editor);
            expect (imageHasContent (rendered),
                    juce::String ("container ") + spec.name + " sub " + juce::String (s) + " renders");
            if (s == 0 && (c == 1 || c == 2 || c == 3 || c == 4 || c == 5))
            {
                saveEvidence (evidenceDir,
                              "v4-module-" + juce::String (spec.id) + ".png", rendered);
            }
            if (c == 3 && s == 1)
            {
                if (auto* vp = processor.parameters.getParameter ("vinyl"))
                    vp->setValueNotifyingHost (vp->convertTo0to1 (0.65f));
                probe.selectEntry (3);
                saveEvidence (evidenceDir, "v4-module-vinyl-deck.png", renderComponent (*editor));
                if (auto* vp = processor.parameters.getParameter ("vinyl"))
                    vp->setValueNotifyingHost (vp->convertTo0to1 (0.0f));
            }
        }
    }

    // 3b. Open '+' picker showing ALL categorized optional modules + MOD filtered category
    probe.togglePicker (true);
    expect (probe.isPickerSearchVisible(), "insert picker opens search field");
    probe.setPickerCategory (0);
    saveEvidence (evidenceDir, "v4-picker-open.png", renderComponent (*editor));
    probe.setPickerCategory (2); // MOD
    saveEvidence (evidenceDir, "v4-picker-mod.png", renderComponent (*editor));
    probe.setPickerCategory (0);
    probe.togglePicker (false);

    // 3c. Mount & verify every dedicated optional module (PREAMP, DI BOX, sat_*, AMP / NEURAL, 15 FX modules)
    for (int k = static_cast<int> (mibox::baseCoreKindCount);
         k < static_cast<int> (mibox::coreKindCount); ++k)
    {
        const auto kind = static_cast<mibox::ModuleKind> (k);
        const auto& spec = j37panel::containerSpecs[static_cast<std::size_t> (k)];
        probe.restoreCoreModule (kind);
        const int addedIdx = probe.rackEntryCount() - 1;
        probe.selectEntry (addedIdx);
        const int subCount = juce::jmax (1, static_cast<int> (spec.subViewCount));
        auto setParamDenorm = [&] (const char* id, float denorm)
        {
            if (auto* p = processor.parameters.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (denorm));
        };
        if (kind == mibox::ModuleKind::limiter)
        {
            setParamDenorm ("limiter_gain", 6.0f);
            setParamDenorm ("limiter_ceiling", -1.0f);
            probe.selectEntry (addedIdx);
        }
        else if (kind == mibox::ModuleKind::clipper)
        {
            setParamDenorm ("clipper_soft_mode", 1.0f);
            setParamDenorm ("clipper_drive", 6.0f);
            setParamDenorm ("clipper_ceiling", -3.0f);
            setParamDenorm ("clipper_knee", 0.65f);
            probe.selectEntry (addedIdx);
        }
        for (int s = 0; s < subCount; ++s)
        {
            if (spec.subViewCount > 0)
                probe.setSubView (k, s);
            const auto rendered = renderComponent (*editor);
            expect (imageHasContent (rendered),
                    juce::String ("optional module ") + spec.name + " sub " + juce::String (s) + " renders cleanly");
            if (kind == mibox::ModuleKind::preamp
                || kind == mibox::ModuleKind::diBox
                || kind == mibox::ModuleKind::satValve
                || kind == mibox::ModuleKind::satPentode
                || kind == mibox::ModuleKind::satTriode
                || kind == mibox::ModuleKind::satTransformer
                || kind == mibox::ModuleKind::satFold
                || kind == mibox::ModuleKind::satGlass
                || kind == mibox::ModuleKind::satDigital
                || kind == mibox::ModuleKind::ampCab
                || kind == mibox::ModuleKind::fxChorus
                || kind == mibox::ModuleKind::fxPitch
                || kind == mibox::ModuleKind::fxGranular
                || kind == mibox::ModuleKind::fxVocoder
                || kind == mibox::ModuleKind::fxSpectral
                || kind == mibox::ModuleKind::masterAutoEq
                || kind == mibox::ModuleKind::rider
                || kind == mibox::ModuleKind::cleanup
                || kind == mibox::ModuleKind::limiter
                || kind == mibox::ModuleKind::clipper)
            {
                const auto suffix = (kind == mibox::ModuleKind::ampCab && s == 1) ? "-neural" : "";
                saveEvidence (evidenceDir, "v4-module-" + juce::String (spec.id) + suffix + ".png", rendered);
            }
        }
        probe.removeModuleAt (addedIdx);
    }
    probe.selectEntry (0); // back to 01 · TAPE

    // 3d. Exercise all 4 DiceMode levels on a fresh processor state & confirm protected params + fullRack=32
    {
        auto* bypassP = processor.parameters.getParameter ("bypass");
        auto* outP = processor.parameters.getParameter ("output");
        const float origBypass = bypassP != nullptr ? bypassP->getValue() : 0.0f;
        const float origOut = outP != nullptr ? outP->getValue() : 0.5f;

        probe.runDiceMode (0); // subtle
        expect (probe.rackEntryCount() == static_cast<int> (mibox::baseCoreKindCount),
                "DiceMode::subtle keeps active module count unchanged");
        probe.runDiceMode (1); // creative
        expect (probe.rackEntryCount() >= static_cast<int> (mibox::baseCoreKindCount) + 2,
                "DiceMode::creative adds optional modules");
        expect (processor.isCustomCoreOrder(),
                "DiceMode::creative randomizes module order");
        probe.runDiceMode (2); // chaos
        expect (probe.rackEntryCount() >= static_cast<int> (mibox::baseCoreKindCount) + 6,
                "DiceMode::chaos adds 6+ optional modules");
        expect (processor.isCustomCoreOrder(),
                "DiceMode::chaos randomizes module order");
        probe.runDiceMode (3); // fullRack
        expect (probe.rackEntryCount() == static_cast<int> (mibox::coreKindCount),
                "DiceMode::fullRack activates all 33 core modules");
        expect (processor.isCustomCoreOrder(),
                "DiceMode::fullRack randomizes module order");
        {
            std::vector<float> mixes;
            float minMix = 100.0f, maxMix = 0.0f;
            for (std::size_t c = 0; c < mibox::coreKindCount; ++c)
            {
                const auto mid = juce::String ("core_")
                                 + mibox::moduleKindName (static_cast<mibox::ModuleKind> (c)) + "_mix";
                if (auto* raw = processor.parameters.getRawParameterValue (mid))
                {
                    const float v = raw->load();
                    mixes.push_back (v);
                    minMix = std::min (minMix, v);
                    maxMix = std::max (maxMix, v);
                }
            }
            expect (mixes.size() == mibox::coreKindCount && (maxMix - minMix) > 10.0f,
                    "DiceMode::fullRack randomizes core_*_mix across active modules");
        }
        expect (bypassP == nullptr || std::abs (bypassP->getValue() - origBypass) < 1e-6f,
                "DiceMode never flips bypass");
        expect (outP == nullptr || std::abs (outP->getValue() - origOut) < 1e-5f,
                "DiceMode protects output gain");

        // Verify live transport status word across STOP / PLAY / START / SPINDOWN
        probe.setSpindownHold (false);
        probe.setTransportChoice (0);
        expect (probe.transportStatusWord() == "STOP", "transport pill shows STOP");
        probe.setTransportChoice (1);
        expect (probe.transportStatusWord() == "PLAY", "transport pill shows PLAY");
        probe.setTransportChoice (2);
        expect (probe.transportStatusWord() == "START", "transport pill shows START");
        probe.setSpindownHold (true);
        expect (probe.transportStatusWord() == "SPINDOWN", "transport pill shows SPINDOWN");
        probe.setSpindownHold (false);
        probe.setTransportChoice (1);

        // Reset back to clean default chain & factory state for subsequent captures
        processor.setChainState (mibox::makeDefaultChainState());
        processor.applyFactoryPreset (0);
        probe.setDiceMode (1); // back to CREATIVE
        probe.selectEntry (0);
    }

    // 4. Add Parametric EQ, COMP, & Filter inserts, verify Graph EQ & 3D Insert knobs render
    probe.addInsert (mibox::ModuleKind::insertFilter);
    saveEvidence (evidenceDir, "v4-module-insert-filter.png", renderComponent (*editor));
    probe.removeSelectedInsert();

    probe.addInsert (mibox::ModuleKind::insertComp);
    {
        static constexpr const char* modeFiles[8] {
            "vca", "fet", "opto", "tube", "bus", "clean", "mb", "ott"
        };
        static constexpr int expectedKnobs[8] { 7, 5, 4, 4, 3, 8, 8, 5 };
        for (int m = 0; m < 8; ++m)
        {
            probe.clickCompMode (m);
            expect (probe.activeInsertParamCount() == expectedKnobs[m],
                    juce::String ("COMP mode ") + modeFiles[m] + " shows expected analog knob count");
            const auto rendered = renderComponent (*editor);
            expect (imageHasContent (rendered),
                    juce::String ("COMP mode ") + modeFiles[m] + " renders content");
            saveEvidence (evidenceDir,
                          juce::String ("v4-module-ins_comp-") + modeFiles[m] + ".png",
                          rendered);
            if (m == 0)
                saveEvidence (evidenceDir, "v4-module-ins_comp.png", rendered);
        }
    }
    probe.removeSelectedInsert();

    // Capture pure DYNAMICS (Transient Shaper, 0 sub-tabs)
    probe.selectEntry (4);
    saveEvidence (evidenceDir, "v4-module-dynamics.png", renderComponent (*editor));
    probe.selectEntry (0);

    probe.addInsert (mibox::ModuleKind::insertEq);
    if (auto* b2g = processor.parameters.getRawParameterValue ("ins_eq1_b2_gain")) b2g->store (3.5f);
    if (auto* b2d = processor.parameters.getRawParameterValue ("ins_eq1_b2_dyn_range")) b2d->store (-9.0f);
    if (auto* b3g = processor.parameters.getRawParameterValue ("ins_eq1_b3_gain")) b3g->store (-2.0f);
    if (auto* b3d = processor.parameters.getRawParameterValue ("ins_eq1_b3_dyn_range")) b3d->store (8.5f);
    probe.selectEntry (probe.rackEntryCount() - 1);
    expect (probe.isEqViewVisible(), "EQ insert opens ParametricEqComponent");
    expect (probe.isEqDockedVisible(), "EQ insert shows docked band controls");
    const auto eqImg = renderComponent (*editor);
    expect (imageHasContent (eqImg), "EQ insert renders");
    saveEvidence (evidenceDir, "v4-desktopStandard-darkMetal-eq.png", eqImg);

    probe.reorder (0, 2);
    expect (processor.isCustomCoreOrder(), "drag-drop reorder activates custom core order");
    probe.resetOrder();
    expect (! processor.isCustomCoreOrder(), "resetOrder restores default core order");

    // Clean up insert before drawer checks
    probe.selectEntry (probe.rackEntryCount() - 1);
    probe.removeSelectedInsert();
    probe.selectEntry (0); // back to 01 · TAPE

    // 4b. Universal module removal & restore on core containers (e.g. VINYL at index 3)
    const int baseCount = probe.rackEntryCount();
    probe.removeModuleAt (3); // remove VINYL
    expect (probe.rackEntryCount() == baseCount - 1,
            "removing a core container shrinks the active rack strip");
    expect (processor.hasRemovedCoreModules(),
            "processor records removed core module in ChainState");
    probe.restoreCoreModule (mibox::ModuleKind::vinyl);
    expect (probe.rackEntryCount() == baseCount && ! processor.hasRemovedCoreModules(),
            "restoring removed core container returns it to the rack strip");
    probe.selectEntry (0); // back to 01 · TAPE

    // 5. ALL grid expansion, keyboard navigation & searchable insert picker
    probe.selectEntry (0);
    expect (probe.sendRackKey (juce::KeyPress (juce::KeyPress::rightKey)),
            "RackStrip Right arrow key handled");
    expect (probe.selectedRackIndex() == 1,
            "RackStrip Right arrow advances selection from slot 0 to slot 1");
    probe.selectEntry (0);

    probe.toggleAll (true);
    expect (imageHasContent (renderComponent (*editor)), "ALL expanded grid renders");
    probe.toggleAll (false);

    probe.togglePicker (true);
    expect (probe.isPickerSearchVisible(), "insert picker opens search field");
    expect (imageHasContent (renderComponent (*editor)), "insert picker renders");
    probe.togglePicker (false);

    // 6. Floating Surface-3 drawers (ENGINE & SETTINGS)
    probe.toggleDrawer (1);
    expect (probe.isDrawerBackdropVisible(), "ENGINE drawer shows opaque backdrop");
    expect (probe.isPolarityVisible(), "ENGINE drawer shows POLARITY pill toggle");
    expect (probe.isOscRingVisible(), "ENGINE drawer shows OscRing");
    expect (probe.isDitherControlsVisible(), "ENGINE drawer shows DITHER controls");
    const auto engImg = renderComponent (*editor);
    expect (imageHasContent (engImg), "ENGINE drawer renders");
    saveEvidence (evidenceDir, "v4-desktopStandard-darkMetal-engine.png", engImg);

    probe.toggleDrawer (2);
    expect (probe.isDrawerBackdropVisible(), "SETTINGS drawer shows opaque backdrop");
    expect (probe.isThemeButtonVisible(), "SETTINGS drawer shows THEME button");
    expect (probe.isLanguageBoxVisible(), "SETTINGS drawer shows LANGUAGE selector");
    expect (probe.isReducedMotionVisible(), "SETTINGS drawer shows REDUCED MOTION toggle");
    probe.clickReducedMotion (true);
    expect (j37panel::activeReducedMotion, "REDUCED MOTION toggle enables reduced motion");
    probe.clickReducedMotion (false);
    expect (! j37panel::activeReducedMotion, "REDUCED MOTION toggle disables reduced motion");
    const auto setImg = renderComponent (*editor);
    expect (imageHasContent (setImg), "SETTINGS drawer renders");
    saveEvidence (evidenceDir, "v4-desktopStandard-darkMetal-settings.png", setImg);
    probe.toggleDrawer (4);
    expect (probe.isDrawerBackdropVisible(), "ASSIST & REF drawer shows opaque backdrop");
    const auto astImg = renderComponent (*editor);
    expect (imageHasContent (astImg), "ASSIST & REF drawer renders");
    saveEvidence (evidenceDir, "v4-desktopStandard-darkMetal-assist.png", astImg);
    probe.toggleDrawer (0);

    // 6b. Cycles 3D hardware theme & parameter variation verification captures
    auto setParamRaw = [&] (const char* id, float denorm) {
        if (auto* p = processor.parameters.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (denorm));
    };

    // Valves / Pentode / Triode across themes & models
    probe.useTheme (j37panel::ThemeChoice::darkMetal);
    probe.restoreCoreModule (mibox::ModuleKind::satValve);
    probe.selectEntry (probe.rackEntryCount() - 1);
    setParamRaw ("valve_type", 4.0f); // 300B
    setParamRaw ("sat_valve_drive", 0.88f);
    setParamRaw ("sat_valve_tone", 0.72f);
    setParamRaw ("sat_valve_bias", 0.70f);
    probe.selectEntry (probe.rackEntryCount() - 1);
    saveEvidence (evidenceDir, "v4-desktopStandard-darkMetal-valve-300B.png", renderComponent (*editor));

    probe.useTheme (j37panel::ThemeChoice::ivory);
    setParamRaw ("valve_type", 0.0f); // 12AX7
    setParamRaw ("sat_valve_drive", 0.25f);
    setParamRaw ("sat_valve_tone", 0.35f);
    setParamRaw ("sat_valve_bias", 0.25f);
    probe.selectEntry (probe.rackEntryCount() - 1);
    saveEvidence (evidenceDir, "v4-light-ivory-valve-12AX7.png", renderComponent (*editor));

    probe.useTheme (j37panel::ThemeChoice::charcoal);
    setParamRaw ("valve_type", 2.0f); // EL34
    probe.selectEntry (probe.rackEntryCount() - 1);
    saveEvidence (evidenceDir, "v4-charcoal-valve-el34.png", renderComponent (*editor));

    probe.useTheme (j37panel::ThemeChoice::whiteMonster);
    setParamRaw ("valve_type", 5.0f); // KT88
    setParamRaw ("sat_valve_drive", 0.72f);
    probe.selectEntry (probe.rackEntryCount() - 1);
    saveEvidence (evidenceDir, "v4-light-whiteMonster-valve.png", renderComponent (*editor));
    setParamRaw ("valve_type", 0.0f);
    setParamRaw ("sat_valve_drive", 0.35f);
    setParamRaw ("sat_valve_tone", 0.50f);
    setParamRaw ("sat_valve_bias", 0.50f);
    probe.removeModuleAt (probe.rackEntryCount() - 1);

    // Extra 3D hardware variability captures (Tape BASF 30IPS 3-trk, Vinyl Belt+Direct clamp, Fold cables, Glass glow, Digital S&H, AmpCab Ribbon)
    probe.useTheme (j37panel::ThemeChoice::darkMetal);
    setParamRaw ("tape_type", 6.0f);  // BASF cobalt 6-window
    setParamRaw ("tracks", 2.0f);     // 3-track brass bridge
    setParamRaw ("speed", 2.0f);      // 30 IPS brass flywheel
    probe.selectEntry (0);
    saveEvidence (evidenceDir, "v4-3d-tape-basf-30ips-3trk.png", renderComponent (*editor));
    setParamRaw ("tape_type", 0.0f);
    setParamRaw ("tracks", 0.0f);
    setParamRaw ("speed", 1.0f);

    setParamRaw ("vinyl_type", 0.0f);
    setParamRaw ("vinyl_turntable", 0.0f); // Belt-Drive exposed pulley + belt
    setParamRaw ("vinyl_generation", 1.0f); // Direct-Metal heavy brass weight puck
    probe.selectEntry (3);
    saveEvidence (evidenceDir, "v4-3d-vinyl-belt-brassclamp.png", renderComponent (*editor));
    setParamRaw ("vinyl_turntable", 2.0f); // Idler-Drive brass rim + speed lever
    setParamRaw ("vinyl_generation", 2.0f); // Printed carbon clamp
    probe.selectEntry (3);
    saveEvidence (evidenceDir, "v4-3d-vinyl-idler-carbonclamp.png", renderComponent (*editor));
    setParamRaw ("vinyl_turntable", 0.0f);
    setParamRaw ("vinyl_generation", 0.0f);

    probe.restoreCoreModule (mibox::ModuleKind::satFold);
    probe.selectEntry (probe.rackEntryCount() - 1);
    setParamRaw ("sat_fold_drive", 0.90f);
    setParamRaw ("sat_fold_bias", 0.85f);
    probe.selectEntry (probe.rackEntryCount() - 1);
    saveEvidence (evidenceDir, "v4-3d-fold-highdrive-patched.png", renderComponent (*editor));
    probe.removeModuleAt (probe.rackEntryCount() - 1);

    probe.restoreCoreModule (mibox::ModuleKind::satGlass);
    probe.selectEntry (probe.rackEntryCount() - 1);
    setParamRaw ("sat_glass_drive", 0.85f);
    setParamRaw ("sat_glass_tone", 0.15f); // violet-amber prism glow
    probe.selectEntry (probe.rackEntryCount() - 1);
    saveEvidence (evidenceDir, "v4-3d-glass-prism-violet.png", renderComponent (*editor));
    probe.removeModuleAt (probe.rackEntryCount() - 1);

    probe.restoreCoreModule (mibox::ModuleKind::satDigital);
    probe.selectEntry (probe.rackEntryCount() - 1);
    setParamRaw ("digital_type", 4.0f); // Sample Hold cyan clock turret
    setParamRaw ("sat_digital_drive", 0.72f);
    probe.selectEntry (probe.rackEntryCount() - 1);
    saveEvidence (evidenceDir, "v4-3d-digital-samplehold.png", renderComponent (*editor));
    probe.removeModuleAt (probe.rackEntryCount() - 1);

    probe.restoreCoreModule (mibox::ModuleKind::ampCab);
    probe.selectEntry (probe.rackEntryCount() - 1);
    probe.setSubView (static_cast<int> (mibox::ModuleKind::ampCab), 0);
    setParamRaw ("cabinet", 1.0f);    // 4x12 stack
    setParamRaw ("presence", 0.15f);  // Royer R-121 Ribbon mic
    setParamRaw ("amp", 0.80f);
    probe.selectEntry (probe.rackEntryCount() - 1);
    saveEvidence (evidenceDir, "v4-3d-ampcab-stack-ribbon.png", renderComponent (*editor));
    probe.removeModuleAt (probe.rackEntryCount() - 1);

    probe.restoreCoreModule (mibox::ModuleKind::preamp);
    probe.selectEntry (probe.rackEntryCount() - 1);
    setParamRaw ("preamp", 0.78f);
    setParamRaw ("distortion", 0.82f);
    probe.selectEntry (probe.rackEntryCount() - 1);
    saveEvidence (evidenceDir, "v4-3d-preamp-xlr-drive.png", renderComponent (*editor));
    probe.removeModuleAt (probe.rackEntryCount() - 1);
    probe.selectEntry (0);

    // Tape across themes, stocks, tracks & wear
    probe.selectEntry (0);
    setParamRaw ("tape_type", 0.0f);
    setParamRaw ("drive", 0.30f);
    setParamRaw ("wear", 0.0f);
    setParamRaw ("tracks", 0.0f);
    probe.useTheme (j37panel::ThemeChoice::whiteMonster);
    saveEvidence (evidenceDir, "v4-light-whiteMonster-tape.png", renderComponent (*editor));

    setParamRaw ("tape_type", 1.0f); // Ampex 456
    setParamRaw ("drive", 0.78f);
    setParamRaw ("wear", 0.75f);
    probe.useTheme (j37panel::ThemeChoice::ivory);
    probe.selectEntry (0);
    saveEvidence (evidenceDir, "v4-light-ivory-tape-ampex.png", renderComponent (*editor));

    setParamRaw ("tape_type", 3.0f); // Chrome
    setParamRaw ("tracks", 2.0f); // 3 tracks
    probe.useTheme (j37panel::ThemeChoice::metal);
    probe.selectEntry (0);
    saveEvidence (evidenceDir, "v4-metal-tape-chrome.png", renderComponent (*editor));

    setParamRaw ("tape_type", 9.0f); // 888
    probe.useTheme (j37panel::ThemeChoice::user);
    probe.selectEntry (0);
    saveEvidence (evidenceDir, "v4-user-tape-888.png", renderComponent (*editor));
    setParamRaw ("tape_type", 0.0f);
    setParamRaw ("drive", 0.30f);
    setParamRaw ("wear", 0.0f);
    setParamRaw ("tracks", 0.0f);

    // Vinyl across themes, disc models & faults
    setParamRaw ("vinyl", 0.65f);
    probe.useTheme (j37panel::ThemeChoice::ivory);
    setParamRaw ("vinyl_type", 1.0f); // Single 45 + yellow adapter
    setParamRaw ("vinyl_speed", 1.0f); // 45 RPM
    setParamRaw ("vinyl_turntable", 1.0f); // Direct
    probe.selectEntry (3);
    probe.setSubView (3, 1);
    saveEvidence (evidenceDir, "v4-light-ivory-vinyl-45.png", renderComponent (*editor));

    probe.useTheme (j37panel::ThemeChoice::user);
    setParamRaw ("vinyl_type", 2.0f); // Shellac 78
    setParamRaw ("vinyl_speed", 2.0f); // 78 RPM
    setParamRaw ("vinyl_dust", 0.85f);
    setParamRaw ("vinyl_scratch", 0.85f);
    probe.selectEntry (3);
    probe.setSubView (3, 1);
    saveEvidence (evidenceDir, "v4-user-vinyl-shellac78.png", renderComponent (*editor));

    probe.useTheme (j37panel::ThemeChoice::whiteMonster);
    setParamRaw ("vinyl_type", 4.0f); // Dubplate
    setParamRaw ("vinyl_cartridge", 2.0f); // DJ
    setParamRaw ("vinyl_dust", 0.0f);
    setParamRaw ("vinyl_scratch", 0.0f);
    probe.selectEntry (3);
    probe.setSubView (3, 1);
    saveEvidence (evidenceDir, "v4-whiteMonster-vinyl-dubplate.png", renderComponent (*editor));

    probe.useTheme (j37panel::ThemeChoice::metal);
    setParamRaw ("vinyl_type", 5.0f); // Half-Speed Master
    probe.selectEntry (3);
    probe.setSubView (3, 1);
    saveEvidence (evidenceDir, "v4-metal-vinyl-halfspeed.png", renderComponent (*editor));

    setParamRaw ("vinyl", 0.0f);
    setParamRaw ("vinyl_type", 0.0f);
    setParamRaw ("vinyl_speed", 0.0f);
    setParamRaw ("vinyl_turntable", 0.0f);
    setParamRaw ("vinyl_cartridge", 0.0f);

    probe.useTheme (j37panel::ThemeChoice::darkMetal);
    probe.useLanguage (1); // Ukrainian
    probe.selectEntry (0);
    saveEvidence (evidenceDir, "v4-uk-darkMetal-tape.png", renderComponent (*editor));
    probe.openDicePopover (true);
    saveEvidence (evidenceDir, "v4-uk-dice-popover.png", renderComponent (*editor));
    probe.closeDicePopover();
    probe.toggleDrawer (1);
    saveEvidence (evidenceDir, "v4-uk-darkMetal-engine.png", renderComponent (*editor));
    probe.toggleDrawer (0);
    probe.useLanguage (0); // Back to English

    // 6b. Compatibility warning surfacing for future/unknown chain slots (§6.2)
    {
        auto futureTree = processor.parameters.copyState().createCopy();
        if (auto existing = futureTree.getChildWithName (mibox::chainRootId); existing.isValid())
            futureTree.removeChild (existing, nullptr);
        juce::ValueTree badChain (mibox::chainRootId);
        juce::ValueTree midList (mibox::zoneMidId);
        juce::ValueTree futureSlot (mibox::slotNodeId);
        futureSlot.setProperty ("kind", "future_synth_v9", nullptr);
        futureSlot.setProperty ("instance", 1, nullptr);
        midList.addChild (futureSlot, -1, nullptr);
        badChain.addChild (midList, -1, nullptr);
        futureTree.addChild (badChain, -1, nullptr);
        processor.restoreChainStateFromTree (futureTree);
        probe.refreshStatus();
        expect (probe.statusLabelText().containsIgnoreCase ("NEWER BUILD"),
                "statusLabel surfaces newer-build chain compatibility warning");

        // Restore clean default chain state
        auto cleanTree = processor.parameters.copyState().createCopy();
        if (auto existing = cleanTree.getChildWithName (mibox::chainRootId); existing.isValid())
            cleanTree.removeChild (existing, nullptr);
        cleanTree.addChild (mibox::chainStateToTree (mibox::makeDefaultChainState()), -1, nullptr);
        processor.restoreChainStateFromTree (cleanTree);
        probe.refreshStatus();
    }

    // 7. PresetBrowserOverlay & HelpSheet
    probe.togglePresetBrowser();
    expect (probe.isPresetBrowserVisible(), "PresetBrowserOverlay opens");
    const auto presetImg = renderComponent (*editor);
    expect (imageHasContent (presetImg), "PresetBrowserOverlay renders");
    saveEvidence (evidenceDir, "v4-desktopStandard-darkMetal-preset.png", presetImg);
    probe.togglePresetBrowser();

    probe.toggleHelpSheet();
    expect (probe.isHelpSheetOpen(), "HelpSheet opens");
    expect (imageHasContent (renderComponent (*editor)), "HelpSheet renders");
    probe.toggleHelpSheet();

    // 8. All 5 UiFormFactor sizes
    editor->setSize (1440, 1000);
    expect (probe.bounds().formFactor == mibox::ui::UiFormFactor::desktopLarge,
            "1440x1000 resolves desktopLarge");
    expect (imageHasContent (renderComponent (*editor)), "desktopLarge renders");

    editor->setSize (780, 664);
    expect (probe.bounds().formFactor == mibox::ui::UiFormFactor::desktopCompact,
            "780x664 resolves desktopCompact");
    expect (probe.bounds().ioIsCompactRail, "desktopCompact collapses I/O to rail");
    const auto compactImg = renderComponent (*editor);
    expect (imageHasContent (compactImg), "desktopCompact renders");
    saveEvidence (evidenceDir, "v4-desktopCompact.png", compactImg);

    probe.togglePicker (true);
    saveEvidence (evidenceDir, "v4-desktopCompact-picker.png", renderComponent (*editor));
    probe.togglePicker (false);

    probe.selectEntry (1); // 02 · DELAY (7 knobs at 780x664)
    saveEvidence (evidenceDir, "v4-desktopCompact-delay.png", renderComponent (*editor));
    probe.selectEntry (0);

    j37panel::phoneLayoutRenderOverride = true;
    editor->setSize (390, 844);
    expect (probe.bounds().formFactor == mibox::ui::UiFormFactor::phonePortrait,
            "390x844 resolves phonePortrait");
    expect (probe.bounds().showRackStrip && ! probe.bounds().showModuleCanvas,
            "phonePortrait Screen A shows chain overview");
    expect (probe.isPortraitQuickBarPopulated(),
            "phonePortrait Screen A shows A/B, Undo/Redo, Dice, Delta, Assist in thumb quick bar");
    const auto portA = renderComponent (*editor);
    expect (imageHasContent (portA), "phonePortrait Screen A renders");
    saveEvidence (evidenceDir, "v4-phonePortraitA.png", portA);

    probe.togglePicker (true);
    expect (probe.isPickerTouchScrollEnabled(),
            "module picker viewport enables touch finger drag scrolling");
    const auto portAPicker = renderComponent (*editor);
    expect (imageHasContent (portAPicker), "phonePortrait Screen A with picker renders");
    saveEvidence (evidenceDir, "v4-phonePortraitA-picker.png", portAPicker);
    probe.togglePicker (false);

    probe.selectEntry (1, true);
    expect (! probe.bounds().showRackStrip && probe.bounds().showModuleCanvas,
            "phonePortrait Screen B shows full-bleed module detail");
    expect (probe.isBackButtonVisible(), "phonePortrait Screen B shows < CHAIN button");
    expect (probe.isModulePresetButtonVisible(),
            "phonePortrait Screen B shows mini-preset pill button");
    expect (probe.isUndoRedoVisible(),
            "phonePortrait Screen B shows Undo and Redo buttons");
    expect (probe.isMoveButtonsVisible(),
            "phonePortrait Screen B shows one-tap module reorder (< / >) buttons");
    const auto portB = renderComponent (*editor);
    expect (imageHasContent (portB), "phonePortrait Screen B renders");
    saveEvidence (evidenceDir, "v4-phonePortraitB.png", portB);

    probe.openModulePresetPopover();
    expect (probe.isModulePresetPopoverInsideBounds(),
            "phonePortrait Screen B mini-preset popover stays inside viewport bounds");
    const auto portBPop = renderComponent (*editor);
    expect (imageHasContent (portBPop), "phonePortrait Screen B mini-preset popover renders");
    saveEvidence (evidenceDir, "v4-phonePortraitB-popover.png", portBPop);
    probe.closeModulePresetPopover();

    editor->setSize (800, 360);
    expect (probe.bounds().formFactor == mibox::ui::UiFormFactor::phoneLandscape,
            "800x360 resolves phoneLandscape");
    const auto land800 = renderComponent (*editor);
    expect (imageHasContent (land800), "phoneLandscape 800x360 renders");
    saveEvidence (evidenceDir, "v4-phoneLandscape.png", land800);

    editor->setSize (915, 412);
    expect (probe.bounds().formFactor == mibox::ui::UiFormFactor::phoneLandscape,
            "915x412 resolves phoneLandscape");
    expect (imageHasContent (renderComponent (*editor)), "phoneLandscape 915x412 renders");

    // Restore workstation preferences
    j37panel::phoneLayoutRenderOverride = false;
    j37panel::activeReducedMotion = originalReducedMotion;
    j37panel::rememberReducedMotion (originalReducedMotion);
    probe.useTheme (originalTheme);
    probe.useUserPalette (originalUserPalette);
    editor->setSize (originalW, originalH);

    // 7. Interactive direct-manipulation smoke checks (ModuleVisualStage + TapeScene)
    {
        auto readDenorm = [&] (const char* id) -> float
        {
            if (auto* raw = processor.parameters.getRawParameterValue (id))
                return raw->load();
            return 0.0f;
        };

        // 7a. TapeScene: clicking reels cycles tape_type; dragging reels updates drive; clicking STOP key updates transport
        probe.selectEntry (0);
        {
            const auto& deck = probe.tapeSceneComponent();
            const float dw = static_cast<float> (deck.getWidth());
            const float dh = static_cast<float> (deck.getHeight());
            const float showHudH = (dh >= 112.0f && dw >= 340.0f) ? 28.0f : 4.0f;
            const auto box = juce::Rectangle<float> (2.0f, 0.0f, juce::jmax (64.0f, dw - 4.0f), juce::jmax (44.0f, dh - showHudH + 8.0f));
            const float aspect = static_cast<float> (j37::hw3d::kTapeTileW) / static_cast<float> (j37::hw3d::kTapeTileH);
            float aw = box.getWidth(), ah = aw / aspect;
            if (ah > box.getHeight()) { ah = box.getHeight(); aw = ah * aspect; }
            const auto dst = juce::Rectangle<float> (box.getCentreX() - aw * 0.5f, box.getCentreY() - ah * 0.5f, aw, ah);
            const juce::Point<float> reelPt (
                dst.getX() + 0.5f * (j37::hw3d::kTapeReelCrop.u0 + j37::hw3d::kTapeReelCrop.u1) * aw,
                dst.getY() + 0.5f * (j37::hw3d::kTapeReelCrop.v0 + j37::hw3d::kTapeReelCrop.v1) * ah);
            const int tapeBefore = static_cast<int> (std::lround (readDenorm ("tape_type")));
            probe.sendDeckClick (reelPt);
            const int tapeAfter = static_cast<int> (std::lround (readDenorm ("tape_type")));
            expect (tapeAfter == (tapeBefore + 1) % 12, "TapeScene reel click cycles tape_type");

            const float driveBefore = readDenorm ("drive");
            probe.sendDeckDrag (reelPt, reelPt + juce::Point<float> (0.0f, -60.0f));
            expect (readDenorm ("drive") > driveBefore + 0.1f, "TapeScene reel vertical drag raises drive");

            const auto k0 = j37::hw3d::kTapeKeyLeds[0];
            probe.sendDeckClick ({ dst.getX() + k0.x * aw, dst.getY() + k0.y * ah });
            expect (static_cast<int> (std::lround (readDenorm ("transport"))) == 0,
                    "TapeScene STOP key click sets transport=0");
            probe.setTransportChoice (1);
        }

        // 7b. insertFilter: drag updates cutoff & resonance
        probe.addInsert (mibox::ModuleKind::insertFilter);
        if (auto* st = probe.stageComponent())
        {
            const float sw = static_cast<float> (st->getWidth());
            const float sh = static_cast<float> (st->getHeight());
            const float cutBefore = readDenorm ("ins_filter1_cutoff");
            const float resBefore = readDenorm ("ins_filter1_resonance");
            probe.sendStageDrag ({ sw * 0.25f, sh * 0.65f }, { sw * 0.72f, sh * 0.25f });
            const float cutAfter = readDenorm ("ins_filter1_cutoff");
            expect (cutAfter < cutBefore && cutAfter > 500.0f && cutAfter < 6000.0f,
                    "insertFilter drag updates cutoff");
            expect (readDenorm ("ins_filter1_resonance") > resBefore, "insertFilter drag updates resonance");
        }
        probe.removeSelectedInsert();

        // 7c. limiter: vertical drag updates limiter_gain
        {
            probe.restoreCoreModule (mibox::ModuleKind::limiter);
            const int idx = probe.rackEntryCount() - 1;
            probe.selectEntry (idx);
            if (auto* st = probe.stageComponent())
            {
                const float gBefore = readDenorm ("limiter_gain");
                const float cx = static_cast<float> (st->getWidth()) * 0.45f;
                const float cy = static_cast<float> (st->getHeight()) * 0.55f;
                probe.sendStageDrag ({ cx, cy }, { cx, cy - 45.0f });
                expect (readDenorm ("limiter_gain") > gBefore + 1.0f, "limiter drag updates limiter_gain");
            }
            probe.removeModuleAt (idx);
        }

        // 7d. utility: clicking MONO pill toggles util_mono
        {
            probe.restoreCoreModule (mibox::ModuleKind::utility);
            const int idx = probe.rackEntryCount() - 1;
            probe.selectEntry (idx);
            if (auto* st = probe.stageComponent())
            {
                const auto frame = st->getLocalBounds().toFloat().reduced (0.5f);
                const auto plot = frame.reduced (12.0f, 10.0f);
                const auto area = plot.withTrimmedBottom (24.0f).reduced (16.0f, 10.0f);
                const float barH = juce::jlimit (10.0f, 16.0f, area.getHeight() * 0.22f);
                const float pillY = juce::jmin (area.getBottom() - 18.0f, area.getY() + 2.0f + barH * 3.0f + 24.0f);
                const float pw = (area.getWidth() - 30.0f) / 6.0f;
                const float monoX = area.getX() + 2.0f * (pw + 6.0f) + pw * 0.5f;
                const float monoBefore = readDenorm ("util_mono");
                probe.sendStageClick ({ monoX, pillY + 8.0f });
                expect (std::abs (readDenorm ("util_mono") - monoBefore) > 0.5f,
                        "utility MONO pill click toggles util_mono");
            }
            probe.removeModuleAt (idx);
        }

        // 7e. autotune: clicking a chromatic key sets tuning_tonic
        {
            probe.restoreCoreModule (mibox::ModuleKind::autotune);
            const int idx = probe.rackEntryCount() - 1;
            probe.selectEntry (idx);
            if (auto* st = probe.stageComponent())
            {
                const auto frame = st->getLocalBounds().toFloat().reduced (0.5f);
                const auto plot = frame.reduced (12.0f, 10.0f);
                const auto area = plot.withTrimmedBottom (20.0f).reduced (8.0f, 4.0f);
                const auto topRow = area.withHeight (juce::jmin (56.0f, area.getHeight() * 0.56f));
                const auto keys = area.withTrimmedTop (topRow.getHeight() + 6.0f)
                                      .withHeight (juce::jmin (30.0f, area.getHeight() * 0.36f));
                const float kw = (keys.getWidth() - 33.0f) / 12.0f;
                const float gKeyX = keys.getX() + 7.0f * (kw + 3.0f) + kw * 0.5f;
                probe.sendStageClick ({ gKeyX, keys.getCentreY() });
                expect (static_cast<int> (std::lround (readDenorm ("tuning_tonic"))) == 7,
                        "autotune key click sets tuning_tonic=G (7)");
            }
            probe.removeModuleAt (idx);
        }

        // 7f. vinyl: clicking speed LED #2 sets vinyl_speed=2 (78 RPM)
        {
            probe.selectEntry (3); // VINYL is base module index 3
            if (auto* st = probe.stageComponent())
            {
                const auto frame = st->getLocalBounds().toFloat().reduced (0.5f);
                const auto artBox = frame.withTrimmedBottom (14.0f).reduced (2.0f, 0.0f);
                const float aspect = static_cast<float> (j37::hw3d::kVinylTileW) / static_cast<float> (j37::hw3d::kVinylTileH);
                float dw = artBox.getWidth(), dh = dw / aspect;
                if (dh > artBox.getHeight()) { dh = artBox.getHeight(); dw = dh * aspect; }
                const auto dst = juce::Rectangle<float> (artBox.getCentreX() - dw * 0.5f, artBox.getCentreY() - dh * 0.5f, dw, dh);
                const auto lp = j37::hw3d::kVinylSpeedLeds[2];
                probe.sendStageClick ({ dst.getX() + lp.x * dw, dst.getY() + lp.y * dh });
                expect (static_cast<int> (std::lround (readDenorm ("vinyl_speed"))) == 2,
                        "vinyl 78 RPM LED click sets vinyl_speed=2");
            }
        }

        // 7g. satValve: clicking 3D tubes swaps valve_type & dragging updates sat_valve_drive
        {
            probe.restoreCoreModule (mibox::ModuleKind::satValve);
            const int idx = probe.rackEntryCount() - 1;
            probe.selectEntry (idx);
            if (auto* st = probe.stageComponent())
            {
                const auto frame = st->getLocalBounds().toFloat().reduced (0.5f);
                const auto stageRow = frame.withTrimmedBottom (14.0f).reduced (4.0f, 0.0f);
                const float curveW = juce::jlimit (100.0f, 152.0f, stageRow.getWidth() * 0.22f);
                const float aspect = static_cast<float> (j37::hw3d::kValveTileW) / static_cast<float> (j37::hw3d::kValveTileH);
                float artH = stageRow.getHeight(), artW = artH * aspect;
                if (artW > stageRow.getWidth() - curveW - 14.0f) { artW = stageRow.getWidth() - curveW - 14.0f; artH = artW / aspect; }
                const float startX = stageRow.getCentreX() - (artW + 14.0f + curveW) * 0.5f;
                const juce::Point<float> tubePt (startX + artW * 0.5f, stageRow.getCentreY());
                const int vBefore = static_cast<int> (std::lround (readDenorm ("valve_type")));
                probe.sendStageClick (tubePt);
                expect (static_cast<int> (std::lround (readDenorm ("valve_type"))) == (vBefore + 1) % 6,
                        "satValve tube click cycles valve_type");
                const float dBefore = readDenorm ("sat_valve_drive");
                probe.sendStageDrag (tubePt, tubePt + juce::Point<float> (0.0f, -50.0f));
                expect (readDenorm ("sat_valve_drive") > dBefore + 0.1f,
                        "satValve tube drag raises sat_valve_drive");
            }
            probe.removeModuleAt (idx);
        }

        // 7h. insertComp MB & OTT direct-manipulation + dark/light visual captures
        {
            editor->setSize (1160, 720);
            probe.useTheme (j37panel::ThemeChoice::darkMetal);
            probe.addInsert (mibox::ModuleKind::insertComp);

            // Seed lively MB state so visual evidence clearly shows bands, curves & thresholds
            setParamRaw ("ins_comp1_mode", 6.0f);
            auto mbCfg = j37dsp::MultibandDynamics::ExtendedConfig::makeDefault();
            mbCfg.mb.numBands = 4;
            mbCfg.mb.customPerBand = true;
            mbCfg.mb.bands[0].thresholdDb = -20.0f;
            mbCfg.mb.bands[1].thresholdDb = -26.0f;
            mbCfg.mb.bands[1].makeupDb = 2.5f;
            mbCfg.mb.bands[2].thresholdDb = -18.0f;
            mbCfg.mb.bands[3].thresholdDb = -24.0f;
            mbCfg.mb.bands[3].makeupDb = -1.5f;
            processor.setInsertCompMultibandConfig (1, mbCfg);
            probe.selectEntry (probe.selectedRackIndex());
            saveEvidence (evidenceDir, "v4-desktopStandard-darkMetal-comp-mb.png", renderComponent (*editor));

            probe.useTheme (j37panel::ThemeChoice::ivory);
            saveEvidence (evidenceDir, "v4-light-ivory-comp-mb.png", renderComponent (*editor));
            probe.useTheme (j37panel::ThemeChoice::darkMetal);

            if (auto* st = probe.stageComponent())
            {
                const auto plot = st->getLocalBounds().toFloat().reduced (0.5f).reduced (12.0f, 10.0f);
                const auto area = plot.withTrimmedBottom (22.0f).reduced (2.0f, 0.0f);
                const auto canvas = juce::Rectangle<float> (area.getX(), area.getY() + 23.0f,
                                                            area.getWidth(), area.getHeight() - 23.0f);
                // Click band count "6" pill on top bar (RST=30, gap 4, LINK=38, gap 4, M/S=32, gap 6, then 6..3)
                const float cnt6X = area.getRight() - 34.0f - 42.0f - 38.0f - 9.5f;
                probe.sendStageClick ({ cnt6X, area.getY() + 9.0f });
                expect (processor.getInsertCompMultibandConfig (1).mb.numBands == 6,
                        "MB clicking band-count '6' pill switches to 6 bands");
                // Click M/S pill on top bar
                const float msX = area.getRight() - 34.0f - 42.0f - 16.0f;
                probe.sendStageClick ({ msX, area.getY() + 9.0f });
                expect (processor.getInsertCompMultibandConfig (1).mb.bands[0].midSide,
                        "MB clicking 'M/S' pill toggles band mid/side");
                // Click B1 Solo badge inside first band
                probe.sendStageClick ({ canvas.getX() + 11.0f, canvas.getY() + 11.0f });
                expect (processor.getInsertCompMultibandConfig (1).mb.bands[0].solo,
                        "MB clicking B1 'S' badge toggles band solo");
                // Drag inside band 1 to adjust its threshold
                const float thrBefore = processor.getInsertCompMultibandConfig (1).mb.bands[0].thresholdDb;
                probe.sendStageDrag ({ canvas.getX() + 28.0f, canvas.getCentreY() },
                                     { canvas.getX() + 28.0f, canvas.getY() + canvas.getHeight() * 0.25f });
                expect (processor.getInsertCompMultibandConfig (1).mb.bands[0].thresholdDb > thrBefore + 2.0f,
                        "MB vertical drag raises band threshold");
            }

            // Switch to OTT (mode 7) — 3-band streamlined 5-knob layout
            setParamRaw ("ins_comp1_mode", 7.0f);
            setParamRaw ("ins_comp1_upward", 0.65f);
            setParamRaw ("ins_comp1_ott_down", 70.0f);
            setParamRaw ("ins_comp1_ott_low", 3.5f);
            setParamRaw ("ins_comp1_ott_mid", -1.5f);
            setParamRaw ("ins_comp1_ott_high", 4.0f);
            probe.selectEntry (probe.selectedRackIndex());
            saveEvidence (evidenceDir, "v4-desktopStandard-darkMetal-comp-ott.png", renderComponent (*editor));

            probe.useTheme (j37panel::ThemeChoice::ivory);
            saveEvidence (evidenceDir, "v4-light-ivory-comp-ott.png", renderComponent (*editor));
            probe.useTheme (j37panel::ThemeChoice::darkMetal);

            if (auto* st = probe.stageComponent())
            {
                const auto plot = st->getLocalBounds().toFloat().reduced (0.5f).reduced (12.0f, 10.0f);
                const auto area = plot.withTrimmedBottom (22.0f).reduced (2.0f, 0.0f);
                const float lx = area.getX() + 36.0f + 5.0f;
                const float pillsEnd = lx + 4.0f * 21.0f;
                const float xoZoneL = pillsEnd + 8.0f;
                const float xoZoneR = area.getRight() - 32.0f - 8.0f;
                const float availW = xoZoneR - xoZoneL;
                const float pillW = juce::jlimit (28.0f, 56.0f, (availW - 5.0f) * 0.5f);
                const float xo0X = xoZoneL + (availW - (pillW * 2.0f + 5.0f)) * 0.5f + pillW * 0.5f;

                const auto body = juce::Rectangle<float> (area.getX(), area.getY() + 24.0f,
                                                          area.getWidth(), area.getHeight() - 24.0f);
                const float rowH = (body.getHeight() - 10.0f) / 3.0f;
                const float leftW = juce::jlimit (76.0f, 102.0f, body.getWidth() * 0.16f);
                const float rightW = juce::jlimit (80.0f, 130.0f, body.getWidth() * 0.21f);
                // Drag LOW/MID crossover pill right
                const float xo0Before = processor.getInsertCompMultibandConfig (1).ott.crossoversHz[0];
                const juce::Point<float> xo0Pt (xo0X, area.getY() + 9.0f);
                probe.sendStageDrag (xo0Pt, xo0Pt + juce::Point<float> (45.0f, 0.0f));
                expect (processor.getInsertCompMultibandConfig (1).ott.crossoversHz[0] > xo0Before * 1.2f,
                        "OTT dragging LOW/MID crossover pill raises frequency");
                // Click MID row (vr=1) Solo badge
                const float midY = body.getY() + rowH + 5.0f + rowH * 0.5f;
                probe.sendStageClick ({ body.getX() + leftW - 27.0f, midY });
                expect (processor.getInsertCompMultibandConfig (1).ott.bands[1].solo,
                        "OTT clicking MID 'S' badge toggles solo");
                // Click MID band output gain fader right
                const float midGainX = body.getRight() - rightW * 0.22f;
                probe.sendStageClick ({ midGainX, midY });
                expect (readDenorm ("ins_comp1_ott_mid") > 3.0f,
                        "OTT clicking MID band gain fader sets positive gain");

                // Click OTT '6' band-count pill to expand to 6 bands & save evidence
                const float cnt6X = lx + 3.0f * 21.0f + 9.5f;
                probe.sendStageClick ({ cnt6X, area.getY() + 9.0f });
                expect (processor.getInsertCompMultibandConfig (1).ott.numBands == 6,
                        "OTT clicking band-count '6' pill switches to 6 bands");
                saveEvidence (evidenceDir, "v4-desktopStandard-darkMetal-comp-ott-6band.png", renderComponent (*editor));
                probe.useTheme (j37panel::ThemeChoice::ivory);
                saveEvidence (evidenceDir, "v4-light-ivory-comp-ott-6band.png", renderComponent (*editor));
                probe.useTheme (j37panel::ThemeChoice::darkMetal);
            }

            probe.removeSelectedInsert();
            probe.useTheme (originalTheme);
            editor->setSize (originalW, originalH);
        }

        // Regression tests: UTF-8 hints, model-swap param preservation, 2-way 3D power toggles
        {
            const auto savedTheme = probe.theme();
            const int savedW = editor->getWidth();
            const int savedH = editor->getHeight();
            probe.useTheme (j37panel::ThemeChoice::darkMetal);
            editor->setSize (1160, 740);
            probe.seedLiveDemoMeters();

            auto setP = [&] (const char* id, float val) {
                if (auto* p = processor.parameters.getParameter (id))
                    p->setValueNotifyingHost (p->convertTo0to1 (val));
            };
            auto readP = [&] (const char* id) -> float {
                if (auto* p = processor.parameters.getParameter (id))
                    return p->convertFrom0to1 (p->getValue());
                return 0.0f;
            };

            auto renderCompOnBg = [] (juce::Component& c, juce::Colour bg) -> juce::Image {
                juce::Image img (juce::Image::ARGB, juce::jmax (1, c.getWidth()),
                                 juce::jmax (1, c.getHeight()), true);
                juce::Graphics g (img);
                g.fillAll (bg);
                c.paintEntireComponent (g, true);
                return img;
            };
            const auto darkBg = j37panel::paletteFor (true).panel;
            const auto lightBg = j37panel::paletteFor (false).panel;

            // Restore optional 3D hardware core modules so every hardware power toggle is verified
            probe.restoreCoreModule (mibox::ModuleKind::satValve);
            probe.restoreCoreModule (mibox::ModuleKind::ampCab);
            probe.restoreCoreModule (mibox::ModuleKind::satGlass);
            probe.restoreCoreModule (mibox::ModuleKind::preamp);
            probe.restoreCoreModule (mibox::ModuleKind::diBox);
            probe.restoreCoreModule (mibox::ModuleKind::satTransformer);
            probe.restoreCoreModule (mibox::ModuleKind::satTransistor);
            probe.restoreCoreModule (mibox::ModuleKind::satFold);
            probe.restoreCoreModule (mibox::ModuleKind::satDigital);

            // 1. Tape deck: double-click reel swaps model WITHOUT resetting drive/bias; power switch toggles bypass
            {
                const int tapeIdx = probe.findRackEntry (mibox::ModuleKind::tape);
                probe.selectEntry (tapeIdx);
                setP ("drive", 0.77f);
                setP ("bias", 0.23f);
                const float beforeTape = readP ("tape_type");
                auto& deck = probe.tapeSceneComponent();
                const auto w = static_cast<float> (deck.getWidth());
                const auto h = static_cast<float> (deck.getHeight());
                const bool showHud = h >= 112.0f && w >= 340.0f;
                const float stageH = h - (showHud ? 28.0f : 4.0f);
                float dw = juce::jmax (64.0f, w - 4.0f);
                float dh = dw / 2.0f;
                if (dh > juce::jmax (44.0f, stageH + 8.0f))
                {
                    dh = juce::jmax (44.0f, stageH + 8.0f);
                    dw = dh * 2.0f;
                }
                const juce::Rectangle<float> dst (2.0f + (w - 4.0f - dw) * 0.5f,
                                                  (stageH + 8.0f - dh) * 0.5f, dw, dh);
                const juce::Point<float> reelPt (dst.getX() + 0.50f * dw, dst.getY() + 0.28f * dh);
                const juce::Point<float> pwrPt (dst.getX() + 0.700f * dw, dst.getY() + 0.770f * dh);

                probe.sendDeckMove (reelPt);
                saveEvidence (evidenceDir, "power_tape_hover_hint.png", renderCompOnBg (deck, darkBg));

                probe.sendDeckDoubleClick (reelPt);
                expect (std::abs (readP ("tape_type") - beforeTape) > 0.5f,
                        "Tape double-click on reels swaps tape model");
                expect (std::abs (readP ("drive") - 0.77f) < 0.01f,
                        "Tape double-click on reels preserves drive");
                expect (std::abs (readP ("bias") - 0.23f) < 0.01f,
                        "Tape double-click on reels preserves bias");

                probe.sendDeckMove ({ 4.0f, 4.0f });
                saveEvidence (evidenceDir, "power_tape_on.png", renderCompOnBg (deck, darkBg));

                const bool wasByp = processor.getChainState().isCoreBypassed (mibox::ModuleKind::tape);
                probe.sendDeckClick (pwrPt);
                expect (processor.getChainState().isCoreBypassed (mibox::ModuleKind::tape) != wasByp,
                        "Tape 3D power switch toggles bypass OFF");
                saveEvidence (evidenceDir, "power_tape_off.png", renderCompOnBg (deck, darkBg));
                probe.sendDeckClick (pwrPt);
                expect (processor.getChainState().isCoreBypassed (mibox::ModuleKind::tape) == wasByp,
                        "Tape 3D power switch toggles bypass back ON");
            }

            // Helper to compute artDst for saturation/preamp/diBox stages (matches ModuleVisualStage)
            auto satArtDst = [] (juce::Component& c) -> juce::Rectangle<float> {
                const auto frame = c.getLocalBounds().toFloat().reduced (0.5f);
                const auto stageRow = frame.withTrimmedBottom (14.0f).reduced (4.0f, 0.0f);
                const float curveW = juce::jlimit (100.0f, 152.0f, stageRow.getWidth() * 0.22f);
                const float tileAspect = 560.0f / 320.0f;
                const float maxArtW = stageRow.getWidth() - curveW - 14.0f;
                float artH = stageRow.getHeight();
                float artW = artH * tileAspect;
                if (artW > maxArtW) { artW = maxArtW; artH = artW / tileAspect; }
                const float pairW = artW + 14.0f + curveW;
                const float startX = stageRow.getCentreX() - pairW * 0.5f;
                return { startX, stageRow.getCentreY() - artH * 0.5f, artW, artH };
            };

            // 2. Valve 3D stage: hover hint (clean ·), double-click preserves drive, power toggle ON/OFF
            {
                const int idx = probe.findRackEntry (mibox::ModuleKind::satValve);
                if (idx >= 0)
                {
                    probe.selectEntry (idx);
                    setP ("sat_valve_drive", 0.82f);
                    probe.selectEntry (idx);
                    if (auto* st = probe.stageComponent())
                    {
                        const auto dst = satArtDst (*st);
                        const juce::Point<float> bodyPt (dst.getX() + 0.50f * dst.getWidth(),
                                                         dst.getY() + 0.45f * dst.getHeight());
                        const juce::Point<float> pwrPt (dst.getX() + 0.228f * dst.getWidth(),
                                                        dst.getY() + 0.680f * dst.getHeight());

                        probe.sendStageMove (bodyPt);
                        saveEvidence (evidenceDir, "power_valve_hover_hint.png", renderCompOnBg (*st, darkBg));

                        const float beforeModel = readP ("valve_type");
                        probe.sendStageDoubleClick (bodyPt);
                        expect (std::abs (readP ("valve_type") - beforeModel) > 0.5f,
                                "Valve double-click swaps tube model");
                        expect (std::abs (readP ("sat_valve_drive") - 0.82f) < 0.01f,
                                "Valve double-click preserves sat_valve_drive");

                        probe.sendStageMove ({ 2.0f, 2.0f });
                        saveEvidence (evidenceDir, "power_valve_on.png", renderCompOnBg (*st, darkBg));

                        const bool wasByp = processor.getChainState().isCoreBypassed (mibox::ModuleKind::satValve);
                        probe.sendStageClick (pwrPt);
                        expect (processor.getChainState().isCoreBypassed (mibox::ModuleKind::satValve) != wasByp,
                                "Valve 3D power switch toggles bypass OFF");
                        saveEvidence (evidenceDir, "power_valve_off.png", renderCompOnBg (*st, darkBg));
                        probe.sendStageClick (pwrPt);
                        expect (processor.getChainState().isCoreBypassed (mibox::ModuleKind::satValve) == wasByp,
                                "Valve 3D power switch toggles bypass back ON");
                    }
                }
            }

            // 3. AmpCab ON/OFF renders
            {
                const int idx = probe.findRackEntry (mibox::ModuleKind::ampCab);
                if (idx >= 0)
                {
                    probe.selectEntry (idx);
                    setP ("amp", 0.78f);
                    setP ("cabinet", 0.0f); // Head
                    probe.selectEntry (idx);
                    if (auto* st = probe.stageComponent())
                    {
                        const auto frame = st->getLocalBounds().toFloat().reduced (0.5f);
                        const auto artBox = frame.withTrimmedBottom (8.0f).reduced (2.0f, 0.0f);
                        float dh = artBox.getHeight(), dw = dh * (560.0f / 320.0f);
                        if (dw > artBox.getWidth()) { dw = artBox.getWidth(); dh = dw / (560.0f / 320.0f); }
                        const juce::Rectangle<float> dst (artBox.getCentreX() - dw * 0.5f,
                                                          artBox.getCentreY() - dh * 0.5f, dw, dh);
                        saveEvidence (evidenceDir, "power_ampcab_on.png", renderCompOnBg (*st, darkBg));
                        probe.sendStageClick ({ dst.getX() + 0.66f * dw, dst.getY() + 0.625f * dh });
                        expect (processor.getChainState().isCoreBypassed (mibox::ModuleKind::ampCab),
                                "AmpCab 3D PWR switch toggles bypass OFF");
                        saveEvidence (evidenceDir, "power_ampcab_off.png", renderCompOnBg (*st, darkBg));
                        probe.sendStageClick ({ dst.getX() + 0.66f * dw, dst.getY() + 0.625f * dh });
                    }
                }
            }

            // 4. Glass ON/OFF renders
            {
                const int idx = probe.findRackEntry (mibox::ModuleKind::satGlass);
                if (idx >= 0)
                {
                    probe.selectEntry (idx);
                    setP ("sat_glass_drive", 0.85f);
                    probe.selectEntry (idx);
                    if (auto* st = probe.stageComponent())
                    {
                        const auto dst = satArtDst (*st);
                        saveEvidence (evidenceDir, "power_glass_on.png", renderCompOnBg (*st, darkBg));
                        probe.sendStageClick ({ dst.getX() + 0.629f * dst.getWidth(),
                                                dst.getY() + 0.686f * dst.getHeight() });
                        expect (processor.getChainState().isCoreBypassed (mibox::ModuleKind::satGlass),
                                "Glass 3D pilot jewel toggles bypass OFF");
                        saveEvidence (evidenceDir, "power_glass_off.png", renderCompOnBg (*st, darkBg));
                        probe.sendStageClick ({ dst.getX() + 0.629f * dst.getWidth(),
                                                dst.getY() + 0.686f * dst.getHeight() });
                    }
                }
            }

            // 5. Vinyl ON/OFF renders
            {
                const int idx = probe.findRackEntry (mibox::ModuleKind::vinyl);
                if (idx >= 0)
                {
                    probe.selectEntry (idx);
                    if (auto* st = probe.stageComponent())
                    {
                        const auto frame = st->getLocalBounds().toFloat().reduced (0.5f);
                        const auto artBox = frame.withTrimmedBottom (14.0f).reduced (2.0f, 0.0f);
                        float dw = artBox.getWidth(), dh = dw / (768.0f / 432.0f);
                        if (dh > artBox.getHeight()) { dh = artBox.getHeight(); dw = dh * (768.0f / 432.0f); }
                        const juce::Rectangle<float> dst (artBox.getCentreX() - dw * 0.5f,
                                                          artBox.getCentreY() - dh * 0.5f, dw, dh);
                        saveEvidence (evidenceDir, "power_vinyl_on.png", renderCompOnBg (*st, darkBg));
                        probe.sendStageClick ({ dst.getX() + 0.158f * dw, dst.getY() + 0.600f * dh });
                        expect (processor.getChainState().isCoreBypassed (mibox::ModuleKind::vinyl),
                                "Vinyl 3D START/STOP button toggles bypass OFF");
                        saveEvidence (evidenceDir, "power_vinyl_off.png", renderCompOnBg (*st, darkBg));
                        probe.sendStageClick ({ dst.getX() + 0.158f * dw, dst.getY() + 0.600f * dh });
                    }
                }
            }

            // 6. Verify Valve in Ivory light theme too (checks light theme contrast of hint pill)
            {
                const int idx = probe.findRackEntry (mibox::ModuleKind::satValve);
                if (idx >= 0)
                {
                    probe.useTheme (j37panel::ThemeChoice::ivory);
                    probe.selectEntry (idx);
                    if (auto* st = probe.stageComponent())
                    {
                        const auto dst = satArtDst (*st);
                        probe.sendStageMove ({ dst.getX() + 0.50f * dst.getWidth(),
                                               dst.getY() + 0.45f * dst.getHeight() });
                        saveEvidence (evidenceDir, "power_valve_hover_ivory.png", renderCompOnBg (*st, lightBg));
                    }
                }
            }

            probe.useTheme (savedTheme);
            editor->setSize (savedW, savedH);
        }

        // Regression tests & evidence renders for the 8 studio UX & workflow upgrades
        {
            const auto savedTheme = probe.theme();
            const int savedW = editor->getWidth();
            const int savedH = editor->getHeight();
            probe.useTheme (j37panel::ThemeChoice::darkMetal);
            editor->setSize (1160, 740);
            probe.seedLiveDemoMeters();

            // 1. DAW-safe shortcuts: Alt+B bypass, Alt+S solo/un-solo, Alt+M/Alt+D monitor, bare letters ignored
            const int startIdx = probe.findRackEntry (mibox::ModuleKind::tape);
            probe.selectEntry (startIdx);
            const bool initByp = processor.getChainState().isCoreBypassed (mibox::ModuleKind::tape);
            // Bare 'b' at editor root MUST NOT bypass (DAW-safe!)
            probe.sendEditorKey (juce::KeyPress ('b'));
            expect (processor.getChainState().isCoreBypassed (mibox::ModuleKind::tape) == initByp,
                    "Bare 'b' at editor root does NOT steal shortcut / toggle bypass");
            // Alt+B toggles bypass
            probe.sendEditorKey (juce::KeyPress ('b', juce::ModifierKeys::altModifier, 0));
            expect (processor.getChainState().isCoreBypassed (mibox::ModuleKind::tape) != initByp,
                    "Alt+B toggles bypass on selected module");
            probe.sendEditorKey (juce::KeyPress ('b', juce::ModifierKeys::altModifier, 0));
            expect (processor.getChainState().isCoreBypassed (mibox::ModuleKind::tape) == initByp,
                    "Alt+B toggles bypass back ON");

            // Alt+M / Alt+D toggle monitor MONO and DIM
            const bool monoBefore = processor.isMonitorMono();
            probe.sendEditorKey (juce::KeyPress ('m', juce::ModifierKeys::altModifier, 0));
            expect (processor.isMonitorMono() != monoBefore, "Alt+M toggles monitor MONO");
            const bool dimBefore = processor.isMonitorDim();
            probe.sendEditorKey (juce::KeyPress ('d', juce::ModifierKeys::altModifier, 0));
            expect (processor.isMonitorDim() != dimBefore, "Alt+D toggles monitor DIM");

            // 2. AudioProcessor monitor MONO sums L+R and DIM attenuates by -12 dB
            {
                processor.prepareToPlay (48000.0, 256);
                processor.setMonitorMono (true);
                processor.setMonitorDim (true);
                juce::AudioBuffer<float> buf (2, 512);
                for (int s = 0; s < 512; ++s)
                {
                    buf.setSample (0, s, 0.8f);
                    buf.setSample (1, s, 0.0f);
                }
                processor.applyOutputMonitorControls (buf);
                // After 5 ms ramp (240 samples at 48kHz), sample 500 should be ~0.4 * 0.25118864 = ~0.1005
                const float lEnd = buf.getSample (0, 500);
                const float rEnd = buf.getSample (1, 500);
                expect (std::abs (lEnd - rEnd) < 1.0e-4f, "Monitor MONO sums L+R identically");
                expect (std::abs (lEnd - (0.4f * 0.25118864f)) < 0.005f, "Monitor DIM attenuates by -12 dB");
                processor.setMonitorMono (false);
                processor.setMonitorDim (false);
            }

            // 3. Alt+S solo isolates active module and un-solos restoring prior bypass mask
            const int vinylIdx = probe.findRackEntry (mibox::ModuleKind::vinyl);
            if (vinylIdx >= 0 && startIdx >= 0 && vinylIdx != startIdx)
            {
                probe.sendDeckMove ({ 4.0f, 4.0f });
                probe.selectEntry (startIdx);
                probe.sendEditorKey (juce::KeyPress ('s', juce::ModifierKeys::altModifier, 0));
                expect (processor.getChainState().isCoreBypassed (mibox::ModuleKind::vinyl),
                        "Alt+S solo bypasses other modules");
                expect (! processor.getChainState().isCoreBypassed (mibox::ModuleKind::tape),
                        "Alt+S solo keeps target module active");
                // Capture desktop screenshot with SOLO + glowing amber MONO / coral DIM engaged
                if (! processor.isMonitorMono())
                    probe.sendEditorKey (juce::KeyPress ('m', juce::ModifierKeys::altModifier, 0));
                if (! processor.isMonitorDim())
                    probe.sendEditorKey (juce::KeyPress ('d', juce::ModifierKeys::altModifier, 0));
                saveEvidence (evidenceDir, "ux_desktop_solo_full.png", renderComponent (*editor));
                probe.sendEditorKey (juce::KeyPress ('m', juce::ModifierKeys::altModifier, 0));
                probe.sendEditorKey (juce::KeyPress ('d', juce::ModifierKeys::altModifier, 0));
                probe.sendEditorKey (juce::KeyPress ('s', juce::ModifierKeys::altModifier, 0));
                expect (! processor.getChainState().isCoreBypassed (mibox::ModuleKind::vinyl),
                        "Alt+S un-solo restores other modules");
            }

            // 3b. Verify A/B copy-to-other clears dirty flag and module mini-presets are populated
            processor.copyToCompareSlot (1 - processor.getActiveCompareSlot());
            expect (! processor.isCompareDirty(), "Copying active A/B slot to opposite slot clears dirty flag");
            expect (mibox::ui::hasModuleMiniPresets (mibox::ModuleKind::tape), "Tape has local mini-presets");
            expect (mibox::ui::hasModuleMiniPresets (mibox::ModuleKind::insertComp), "Comp has local mini-presets");

            // 3c. Verify 100% of all 48 ModuleKinds have curated mini-presets
            for (int mk = 0; mk <= static_cast<int> (mibox::ModuleKind::insertFilter); ++mk)
                expect (mibox::ui::hasModuleMiniPresets (static_cast<mibox::ModuleKind> (mk)),
                        "ModuleKind " + juce::String (mk) + " has mini-presets");

            // 3d. Verify Ctrl+Z / Ctrl+Shift+Z on parameter edits (gesture undo/redo)
            {
                auto* driveParam = processor.parameters.getParameter ("drive");
                expect (driveParam != nullptr, "drive param exists for undo test");
                if (driveParam != nullptr)
                {
                    const float beforeDrive = driveParam->getValue();
                    const float editedDrive = beforeDrive > 0.5f ? 0.15f : 0.85f;
                    processor.beginUndoableEdit ("Adjust DRIVE");
                    driveParam->setValueNotifyingHost (editedDrive);
                    processor.commitUndoableEdit();
                    expect (std::abs (driveParam->getValue() - editedDrive) < 0.01f,
                            "DRIVE updated before Ctrl+Z");
                    probe.sendEditorKey (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 26));
                    expect (std::abs (driveParam->getValue() - beforeDrive) < 0.01f,
                            "Ctrl+Z reverts knob edit");
                    probe.sendEditorKey (juce::KeyPress (
                        'Z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0));
                    expect (std::abs (driveParam->getValue() - editedDrive) < 0.01f,
                            "Ctrl+Shift+Z reapplies knob edit");
                    // Restore original value cleanly
                    probe.sendEditorKey (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 26));
                }
            }

            // 3e. Verify Ctrl+Z / Ctrl+Shift+Z on module mini-preset (single atomic undo step)
            {
                const int tapeIdx = probe.findRackEntry (mibox::ModuleKind::tape);
                probe.selectEntry (tapeIdx);
                const float driveBefore = processor.parameters.getRawParameterValue ("drive")->load();
                const float wearBefore = processor.parameters.getRawParameterValue ("wear")->load();
                probe.applyMiniPreset (6); // Lo-Fi Cassette 7.5 IPS: drive=0.62, wear=0.55
                expect (std::abs (processor.parameters.getRawParameterValue ("wear")->load() - 0.55f) < 0.02f,
                        "Mini-preset applies wear=0.55");
                probe.sendEditorKey (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 26));
                expect (std::abs (processor.parameters.getRawParameterValue ("drive")->load() - driveBefore) < 0.02f
                        && std::abs (processor.parameters.getRawParameterValue ("wear")->load() - wearBefore) < 0.02f,
                        "Ctrl+Z reverts entire mini-preset in one step");
                probe.sendEditorKey (juce::KeyPress (
                    'Z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0));
                expect (std::abs (processor.parameters.getRawParameterValue ("wear")->load() - 0.55f) < 0.02f,
                        "Ctrl+Shift+Z reapplies mini-preset");
                probe.sendEditorKey (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 26));
            }

            // 3f. Verify expanded 65 factory presets load & undo cleanly + capture Preset Browser PNG
            {
                expect (FirstAudioProcessor::numFactoryPresets() == 65,
                        "Factory preset bank expanded to 65 presets");
                int modernPopIdx = -1, streamingIdx = -1, dialogIdx = -1;
                for (int pi = 0; pi < FirstAudioProcessor::numFactoryPresets(); ++pi)
                {
                    const auto pname = FirstAudioProcessor::getFactoryPresetMeta (pi).name;
                    if (pname == "Modern Pop Lead") modernPopIdx = pi;
                    else if (pname == "Streaming -1 dBTP") streamingIdx = pi;
                    else if (pname == "Dialog Rescue") dialogIdx = pi;
                }
                expect (modernPopIdx >= 0 && streamingIdx >= 0 && dialogIdx >= 0,
                        "New studio factory presets exist in bank");
                if (modernPopIdx >= 0)
                {
                    processor.applyFactoryPreset (modernPopIdx);
                    expect (processor.parameters.getRawParameterValue ("rider_auto")->load() > 0.5f,
                            "Modern Pop Lead activates rider_auto");
                    probe.sendEditorKey (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 26));
                }
                if (streamingIdx >= 0)
                {
                    processor.applyFactoryPreset (streamingIdx);
                    expect (std::abs (processor.parameters.getRawParameterValue ("limiter_ceiling")->load() - (-1.0f)) < 0.05f,
                            "Streaming -1 dBTP sets limiter_ceiling = -1.0");
                }
                probe.togglePresetBrowser();
                saveEvidence (evidenceDir, "ux_preset_browser_65.png", renderComponent (*editor));
                probe.togglePresetBrowser();
                processor.applyFactoryPreset (0);
            }

            // 4. Graphic module & Parametric EQ BYPASSED dimming renders + Studio Mini-Preset Popover renders
            probe.addInsert (mibox::ModuleKind::insertComp);
            const int compIdx = probe.findRackEntry (mibox::ModuleKind::insertComp);
            if (compIdx >= 0)
            {
                probe.selectEntry (compIdx);
                probe.applyMiniPreset (1); // Opto Smooth Vocal
                probe.openMiniPresetPopover();
                expect (probe.isMiniPresetPopoverOpen() && probe.isMiniPresetPopoverVisible(),
                        "Studio mini-preset popover opens & is visible on COMP");
                expect (probe.miniPresetPillText() == "Opto Smooth Vocal",
                        "Active mini-preset name displays in header pill");
                // Regression (P0 #1): applying a mini-preset while open MUST keep popover open & visible!
                probe.applyMiniPreset (3); // SSL Bus Glue
                expect (probe.isMiniPresetPopoverOpen() && probe.isMiniPresetPopoverVisible(),
                        "Mini-preset popover stays open & visible after live audition");
                probe.applyMiniPreset (1);
                saveEvidence (evidenceDir, "ux_mini_preset_popover_dark.png", renderComponent (*editor));
                probe.sendEditorKey (juce::KeyPress (juce::KeyPress::escapeKey));
                expect (! probe.isMiniPresetPopoverOpen(), "Escape closes mini-preset popover");

                probe.toggleBypassAt (compIdx);
                saveEvidence (evidenceDir, "ux_comp_bypassed.png", renderComponent (*editor));
                probe.toggleBypassAt (compIdx);
                probe.removeSelectedInsert();
            }

            probe.addInsert (mibox::ModuleKind::insertEq);
            const int eqIdx = probe.findRackEntry (mibox::ModuleKind::insertEq);
            if (eqIdx >= 0)
            {
                probe.selectEntry (eqIdx);
                probe.toggleBypassAt (eqIdx);
                saveEvidence (evidenceDir, "ux_eq_bypassed.png", renderComponent (*editor));
                probe.toggleBypassAt (eqIdx);
                probe.removeSelectedInsert();
            }

            // 5. Light Ivory full-shell screenshot + open Tape mini-preset popover render + Ukrainian footer render
            probe.useTheme (j37panel::ThemeChoice::ivory);
            probe.selectEntry (probe.findRackEntry (mibox::ModuleKind::tape));
            probe.applyMiniPreset (1); // Warm Master 30 IPS
            probe.openMiniPresetPopover();
            saveEvidence (evidenceDir, "ux_mini_preset_popover_ivory.png", renderComponent (*editor));
            probe.closeMiniPresetPopover();
            saveEvidence (evidenceDir, "ux_light_ivory_full.png", renderComponent (*editor));

            // Ukrainian localization regression: preset load preserves language=1 & footer button fits
            if (auto* lp = processor.parameters.getParameter ("language"))
            {
                const float prevLang = lp->getValue();
                lp->setValueNotifyingHost (lp->convertTo0to1 (1.0f));
                processor.applyFactoryPreset (1);
                expect (std::lround (processor.parameters.getRawParameterValue ("language")->load()) == 1,
                        "applyFactoryPreset preserves Ukrainian language setting");
                probe.setLanguage (1);
                probe.openMiniPresetPopover();
                saveEvidence (evidenceDir, "ux_mini_preset_popover_uk.png", renderComponent (*editor));
                probe.closeMiniPresetPopover();
                probe.setLanguage (0);
                lp->setValueNotifyingHost (prevLang);
            }

            // 6. DSP & State Bug-Fix Regressions
            {
                // 6a. Limiter Punch mode must NOT double-attenuate below ceiling under +12 dB drive
                j37dsp::LimiterProcessor lim;
                lim.prepare (48000.0);
                j37dsp::LimiterProcessor::Settings ls {};
                ls.mode = j37dsp::LimiterProcessor::Mode::punch;
                ls.inputGainDb = 12.0f;
                ls.ceilingDb = -1.0f;
                ls.lookaheadMs = 1.5f;
                ls.releaseMs = 80.0f;
                const auto limCoeffs = j37dsp::LimiterProcessor::computeBlockCoeffs (48000.0, ls);
                const float ceilLin = std::pow (10.0f, -1.0f / 20.0f);
                float maxOut = 0.0f;
                for (int s = 0; s < 4096; ++s)
                {
                    float l = 0.5f * std::sin (2.0f * 3.14159265f * 200.0f * static_cast<float> (s) / 48000.0f);
                    float r = l;
                    lim.processFrame (l, r, 2, ls, 1.0f, limCoeffs);
                    if (s > 1024)
                        maxOut = std::max (maxOut, std::abs (l));
                }
                expect (maxOut <= ceilLin + 0.01f && maxOut >= ceilLin * 0.78f,
                        "Limiter Punch mode tracks ceiling cleanly under +12 dB drive");

                // 6b. DitherProcessor Lipshitz noise shaping must suppress DC/low-freq error (1-H(1) = 0.25)
                j37dsp::DitherProcessor dith;
                dith.reset();
                j37dsp::DitherProcessor::Settings ds {};
                ds.enabled = true;
                ds.bitDepth = j37dsp::DitherProcessor::BitDepth::bit16;
                ds.shaping = j37dsp::DitherProcessor::ShapingMode::lipshitz;
                double sumSq = 0.0;
                double lowAvg = 0.0;
                const int N = 4096;
                for (int s = 0; s < N; ++s)
                {
                    float l = 0.0f, r = 0.0f;
                    dith.processFrame (l, r, 1, ds);
                    lowAvg = 0.99 * lowAvg + 0.01 * static_cast<double> (l);
                    if (s > 512)
                        sumSq += lowAvg * lowAvg;
                }
                // Unshaped 16-bit TPDF RMS ~ 2.49e-5; low-passed 1-H(z) Lipshitz should be far smaller
                const double lowRms = std::sqrt (sumSq / static_cast<double> (N - 512));
                expect (lowRms < 6.0e-6, "DitherProcessor Lipshitz suppresses low-frequency noise (correct sign)");

                // 6c. applyChainStateWithUndo preserves insertComp custom Multiband/OTT config
                auto mbCfg = processor.getInsertCompMultibandConfig (1);
                mbCfg.mb.numBands = 5;
                mbCfg.mb.customPerBand = true;
                processor.setInsertCompMultibandConfig (1, mbCfg);
                auto st = processor.getChainState();
                processor.applyChainStateWithUndo (st, "Test Chain Keep MB");
                expect (processor.getInsertCompMultibandConfig (1).mb.numBands == 5
                        && processor.getInsertCompMultibandConfig (1).mb.customPerBand,
                        "applyChainStateWithUndo preserves custom Multiband/OTT config");
            }

            processor.setMonitorMono (false);
            processor.setMonitorDim (false);
            probe.useTheme (savedTheme);
            editor->setSize (savedW, savedH);
        }

        probe.selectEntry (0);
    }

    std::printf ("\nV4 MIX BOX RENDER  %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
