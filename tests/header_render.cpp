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
    void toggleHelpSheet() { editor.toggleHelpSheet(); }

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
    bool isEqViewVisible() const { return editor.v4EqView != nullptr && editor.v4EqView->isVisible(); }
    bool isEqDockedVisible() const { return editor.v4EqTypeBox.isVisible(); }
    int rackEntryCount() const noexcept { return static_cast<int> (editor.v4RackEntries.size()); }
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
                || kind == mibox::ModuleKind::satTransformer
                || kind == mibox::ModuleKind::satFold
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
        static constexpr int expectedKnobs[8] { 7, 5, 4, 4, 3, 8, 8, 8 };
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
    setParamRaw ("valve_type", 6.0f); // Off (empty sockets)
    probe.selectEntry (probe.rackEntryCount() - 1);
    saveEvidence (evidenceDir, "v4-charcoal-valve-off.png", renderComponent (*editor));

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

    // Tape across themes, stocks, tracks, wear & Off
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

    setParamRaw ("tape_type", 12.0f); // Off bare reels
    probe.useTheme (j37panel::ThemeChoice::user);
    probe.selectEntry (0);
    saveEvidence (evidenceDir, "v4-user-tape-off.png", renderComponent (*editor));
    setParamRaw ("tape_type", 0.0f);
    setParamRaw ("drive", 0.30f);
    setParamRaw ("wear", 0.0f);
    setParamRaw ("tracks", 0.0f);

    // Vinyl across themes, disc models, faults & Off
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
    setParamRaw ("vinyl_type", 6.0f); // Off bare slipmat
    probe.selectEntry (3);
    probe.setSubView (3, 1);
    saveEvidence (evidenceDir, "v4-metal-vinyl-off.png", renderComponent (*editor));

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
    const auto portA = renderComponent (*editor);
    expect (imageHasContent (portA), "phonePortrait Screen A renders");
    saveEvidence (evidenceDir, "v4-phonePortraitA.png", portA);

    probe.selectEntry (1, true);
    expect (! probe.bounds().showRackStrip && probe.bounds().showModuleCanvas,
            "phonePortrait Screen B shows full-bleed module detail");
    expect (probe.isBackButtonVisible(), "phonePortrait Screen B shows < CHAIN button");
    const auto portB = renderComponent (*editor);
    expect (imageHasContent (portB), "phonePortrait Screen B renders");
    saveEvidence (evidenceDir, "v4-phonePortraitB.png", portB);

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

    std::printf ("\nV4 MIX BOX RENDER  %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
