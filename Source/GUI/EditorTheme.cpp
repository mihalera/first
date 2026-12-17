// =============================================================================
//  The panel's theme: the one function that applies a theme, and the styling
//  helpers it drives.
//
//  Moved out of PluginEditor.cpp, prose and all. It is here rather than with the
//  paint routines because it is the DECISION - which theme, which palette, which
//  colour on which widget - and paint() is the drawing that follows from it.
//
//  tests/theme/check_theme_wiring.py hangs off applyTheme(): it reads every widget
//  declared in PluginEditor.h, follows the calls applyTheme() makes (one helper at
//  a time until nothing new appears) and fails on a widget the theme never reaches.
//  It reads the editor's own source as ONE text across the files the editor is
//  split into, so a helper that lives here and a widget styled from there are the
//  same graph it always was.
// =============================================================================

// The editor's own header: the class, the members and the palette type.
#include "PluginEditor.h"

// The panel vocabulary this file reads through, from the headers that hold
// it - the paint kit, the page table and the knob table.
#include "GUI/PanelPaint.h"

// The machine-wide preferences: rememberPanelAppearance() below writes the theme
// choice and the USER palette there, which is what makes the panel a host closed
// and re-created come back on the one it was left on.
#include "GUI/EditorPreferences.h"

#include <algorithm>

// Only the names this file's own text uses: a header member that is not
// reachable from here should not look reachable.
using j37panel::liveThemeChoice;
using j37panel::paletteFor;
using j37panel::paletteForTheme;
using j37panel::shrinkingFont;

void FirstAudioProcessorEditor::applyTheme() {
    // The live enum comes FIRST, before anything reads a palette: paletteFor(bool) -
    // the older entry point every legacy draw helper still calls - answers from
    // liveThemeChoice, so setting it after the palette lookup would leave the first
    // read of a theme switch describing the previous theme.
    liveThemeChoice = themeChoice;

    const auto &palette = paletteForTheme(themeChoice);

    // Dark-or-light is DERIVED from the palette rather than from which slot the
    // choice sits in. The four stock themes answer exactly what the old
    // `themeChoice != ivory` said - their panel colours are 222, 54, 37 and 34 on the
    // perceived-brightness scale - and USER answers for the colours the user picked,
    // which is what lets a light user palette get the ivory panel's texture doses and
    // meter ink instead of a light panel drawn with a dark panel's shading.
    darkTheme = palette.panel.getPerceivedBrightness() < 0.5f;

    customLookAndFeel.setTheme(themeChoice);
    // The in-tab look and feel carries its own theme for the same reason the
    // deck's does: it reads the palette live at paint time, so the lists and the
    // pill switches recolour on the same frame as everything else.
    inlineLookAndFeel.setTheme(themeChoice);
    if (mixBoxRackOverlay != nullptr)
        mixBoxRackOverlay->setDarkTheme(darkTheme);
    if (presetBrowserOverlay != nullptr)
        presetBrowserOverlay->setDarkTheme(darkTheme);

    inputMeter.setDarkTheme(darkTheme);
    outputMeter.setDarkTheme(darkTheme);
    // The deck's OSC ring takes the same flag and reads its palette live, so a
    // theme switch recolours it on the next frame like everything else.
    oscRing.setDarkTheme(darkTheme);
    oscRing.repaint();

    //  The 3D transport reads the same active palette as the panel - and its
    //  window's ground is the TOP of the panel's face gradient rather than the
    //  flat `panel` colour: the scene sits high on the deck, where the face is
    //  `panel.brighter(0.10f)`, so a flat panel fill made the window a dark slab
    //  in the two dark themes (54,46,35 against a 73,66,57 plate in CHARCOAL).
    tapeScene.setPalette(j37panel::panelFaceTop(palette), palette.raised, palette.accent,
                         palette.knobFace.brighter(0.28f).withSaturation(0.55f));
    {
        //  The motes' positions and radii belong to j37panel::dust::World; the colour
        //  is the panel's, and it is the one thing a theme switch has to re-ink.
        const juce::SpinLock::ScopedLockType lock(renderOrbsLock);
        for (std::size_t i = 0; i < decorativeOrbCount; ++i)
            renderOrbs[i].colour =
                palette.accent.withAlpha(0.25f + static_cast<float>(i) * 0.04f);
    }

    brandLabel.setColour(juce::Label::textColourId, palette.accent);
    rendererLabel.setColour(juce::Label::textColourId, palette.secondary);
    titleLabel.setColour(juce::Label::textColourId, palette.text);
    statusLabel.setColour(juce::Label::textColourId, palette.status);
    levelsButton.setColour (juce::ToggleButton::textColourId, palette.text);

    // Texture doses depend on light versus dark, so update the shared weights
    // immediately when changing to the new palette.
    configureTextureWeights(panelTextureDrive, panelTextureGainReduction);
    rebuildPanelTextureLayers();
    deckHeadingLabel.setColour(juce::Label::textColourId, palette.accent);
    buildLabel.setColour(juce::Label::textColourId, palette.secondary);
    tapeTypeLabel.setColour(juce::Label::textColourId, palette.secondary);
    speedLabel.setColour(juce::Label::textColourId, palette.secondary);
    deckHintLabel.setColour(juce::Label::textColourId, palette.secondary);
    controlsHeadingLabel.setColour(juce::Label::textColourId, palette.accent);
    controlsHintLabel.setColour(juce::Label::textColourId, palette.secondary);
    sectionCaptionLabel.setColour(juce::Label::textColourId, palette.secondary);
    // The mix bar keeps its OWN dark flag rather than reading one: it is painted
    // from a child component, and a child cannot ask which theme the editor is on
    // without being told. Three lines of state instead of a wrong colour on a
    // theme the user just cycled.
    mixBar.setDarkTheme(darkTheme);
    presetArtworkBadge.repaint();
    metersHeadingLabel.setColour(juce::Label::textColourId, palette.accent);
    metersHintLabel.setColour(juce::Label::textColourId, palette.secondary);

    for (auto &label : controlLabels)
        label.setColour(juce::Label::textColourId, palette.secondary);

    // The COMP page's six captions are the same captions as the strip's - the same
    // 9 pt bold font, the same centred caption band, the same job - but they are a
    // separate array, and the constructor that builds them sets their text and
    // their font and never their ink. Unstyled, a juce::Label reads
    // Label::textColourId off the Look and Feel, which is LookAndFeel_V4's DARK
    // colour scheme whatever panel is showing: THRESH, RATIO, ATTACK, RELEASE,
    // MAKEUP and MIX were six white captions on an ivory panel, which is the
    // "font is not connected to the theme" on the COMP page.
    for (auto &label : compressorControlLabels)
        label.setColour(juce::Label::textColourId, palette.secondary);

    // Three captions the constructor inked and nothing re-inked: TUNE AMOUNT is a
    // knob page's caption now (the loop above places it in the knob strip), and the
    // TONIC and MODE captions are its peers - the two pages used to share one tab.
    // All three follow the panel like every other caption on it, instead of
    // keeping the ivory panel's ink on charcoal.
    for (auto &label : autoTuneControlLabels)
        label.setColour(juce::Label::textColourId, palette.secondary);

    tuningTonicLabel.setColour(juce::Label::textColourId, palette.secondary);
    tuningModeLabel.setColour(juce::Label::textColourId, palette.secondary);

    // The deck's and the tabs' remaining captions. Every label the constructor
    // styles with paletteFor(false) has to be re-inked here as well, or a theme
    // switch leaves it in the previous panel's colour - the six type selectors,
    // the machine readouts and the tab-member captions all kept ivory-brown text
    // on the charcoal and metal panels until this block existed.
    languageLabel.setColour(juce::Label::textColourId, palette.secondary);
    bpmLabel.setColour(juce::Label::textColourId, palette.accent);
    bpmReadout.setColour(juce::Label::textColourId, palette.secondary);
    vinylTypeLabel.setColour(juce::Label::textColourId, palette.secondary);
    vinylSpeedLabel.setColour(juce::Label::textColourId, palette.secondary);
    valveTypeLabel.setColour(juce::Label::textColourId, palette.secondary);
    pentodeTypeLabel.setColour(juce::Label::textColourId, palette.secondary);
    triodeTypeLabel.setColour(juce::Label::textColourId, palette.secondary);
    transistorTypeLabel.setColour(juce::Label::textColourId, palette.secondary);
    transformerTypeLabel.setColour(juce::Label::textColourId, palette.secondary);
    digitalTypeLabel.setColour(juce::Label::textColourId, palette.secondary);
    diPadLabel.setColour(juce::Label::textColourId, palette.secondary);
    tracksLabel.setColour(juce::Label::textColourId, palette.secondary);
    inputEqOrderLabel.setColour(juce::Label::textColourId, palette.secondary);
    outputEqOrderLabel.setColour(juce::Label::textColourId, palette.secondary);
    vinylGenerationLabel.setColour(juce::Label::textColourId, palette.secondary);
    vinylTurntableLabel.setColour(juce::Label::textColourId, palette.secondary);
    vinylCartridgeLabel.setColour(juce::Label::textColourId, palette.secondary);
    delaySyncLabel.setColour(juce::Label::textColourId, palette.secondary);
    antiPhaseGuardLabel.setColour(juce::Label::textColourId, palette.secondary);
    // The two captions the SETTINGS sheet gained when its controls became one
    // captioned grid: without this they keep the ivory ink on every other theme.
    uiSoundsLabel.setColour(juce::Label::textColourId, palette.secondary);
    parameterSheetLabel.setColour(juce::Label::textColourId, palette.secondary);
    uiScaleLabel.setColour(juce::Label::textColourId, palette.secondary);
    // The renderer selector's caption is a settings row's caption like LANGUAGE's -
    // unstyled it would keep the ivory ink on the charcoal and metal panels.
    backendLabel.setColour(juce::Label::textColourId, palette.secondary);
    neuralStatusLabel.setColour(juce::Label::textColourId, palette.secondary);
    // The IR readout re-inks itself in refreshIrStatus() on every change; this
    // covers the theme switch, which repaints without a status change.
    irStatusLabel.setColour(juce::Label::textColourId,
                            audioProcessor.hasIr() ? palette.accent : palette.secondary);
    // ... and the noise-print readout is the third of the same shape: it re-inks
    // itself on every change in refreshNoiseStatus(), and this is the theme
    // switch, which repaints without one.
    noiseStatusLabel.setColour(juce::Label::textColourId,
                               audioProcessor.hasNoisePrint() ? palette.accent : palette.secondary);

    // The tab buttons carry the theme, and styleTabButtons() reads currentTab as well,
    // so the selected tab keeps its accent highlight across a theme switch.
    styleTabButtons();

    // Every knob on the panel, not just the knob strip's. The COMP page's six and
    // the AUTOTUNE page's TUNE AMOUNT are their own arrays - they carry their own
    // parameter ids, ranges and text formatting - so a loop over `controls` alone
    // left their READOUTS unstyled, and an unstyled juce::Slider text box takes its
    // ink from the Look and Feel's colour scheme, which is V4's dark one on every
    // panel: those two pages printed their values in the same white as the labels
    // around them. One dose over all three groups, so the two cannot drift apart
    // again - and the AUTOTUNE and COMP pages read like the rest of the deck.
    const auto inkKnob = [&palette](juce::Slider &slider) {
        slider.setColour(juce::Slider::textBoxTextColourId, palette.text);
        slider.setColour(juce::Slider::textBoxBackgroundColourId, palette.readout);
        slider.setColour(juce::Slider::textBoxOutlineColourId, palette.border);
        slider.setColour(juce::Slider::thumbColourId, palette.accent);
    };

    for (auto &slider : controls)
        inkKnob(slider);

    for (auto &slider : compressorControls)
        inkKnob(slider);

    for (auto &slider : autoTuneControls)
        inkKnob(slider);

    const auto styleCombo = [&palette](juce::ComboBox &box) {
        box.setColour(juce::ComboBox::backgroundColourId, palette.raised);
        box.setColour(juce::ComboBox::outlineColourId, palette.border);
        box.setColour(juce::ComboBox::textColourId, palette.text);
        box.setColour(juce::ComboBox::arrowColourId, palette.accent);
        box.setColour(juce::ComboBox::focusedOutlineColourId, palette.accent);
    };
    styleCombo(tapeTypeBox);
    styleCombo(phonePageBox);
    styleCombo(valveTypeBox);
    styleCombo(pentodeTypeBox);
    styleCombo(triodeTypeBox);
    styleCombo(transistorTypeBox);
    styleCombo(transformerTypeBox);
    styleCombo(digitalTypeBox);
    styleCombo(vinylTypeBox);
    styleCombo(vinylSpeedBox);
    styleCombo(speedBox);
    // TONIC and MODE are deck lists now (see their construction), so they take the
    // same raised field, border and accent arrow as SPEED rather than the flat
    // in-tab list treatment.
    styleCombo(tuningTonicBox);
    styleCombo(tuningModeBox);
    styleCombo(presetBox);
    // The user-preset combo is the seventh ComboBox and was the one left out of this
    // list - and of the one in applyTheme() below - so it kept LookAndFeel_V4's light
    // default background on a dark panel and never followed the theme toggle.
    styleCombo(userPresetBox);
    // The language selector is drawn by the deck Look and Feel (which overrides
    // captions, not combo backgrounds), so like the user-preset list it needs its
    // palette colours set here or it keeps the base Look and Feel's own grey -
    // a box that matched nothing else on the panel. This styling block runs AFTER
    // applyLanguage above, so the box's text colour set there is overwritten by
    // this call with the palette's own text colour - the intended end state, and
    // the reason applyLanguage re-inks textColourId itself is only to colour the
    // window BETWEEN those two moments.
    styleCombo(languageBox);
    styleCombo(uiScaleBox);
    // The renderer selector is the settings band's fourth combo and follows the
    // same palette as the three above it.
    styleCombo(backendBox);

    // The lists' popup menus paint through the LookAndFeel_V4 item drawing, which
    // reads THESE colour ids off the attached LookAndFeel - at theme time there is
    // no PopupMenu object to style directly, so both LookAndFeels carry the palette
    // and whichever box opens a menu uses its own. A dark panel without them opened
    // the base look's light menu, whose black text on the menu's black selection
    // highlight was unreadable (the complaint behind "text is not readable").
    const auto stylePopupMenu = [&palette](juce::LookAndFeel &lf) {
        lf.setColour(juce::PopupMenu::backgroundColourId, palette.panel.brighter(0.08f));
        lf.setColour(juce::PopupMenu::textColourId, palette.text);
        lf.setColour(juce::PopupMenu::highlightedBackgroundColourId,
                     palette.accent.withAlpha(0.85f));
        lf.setColour(juce::PopupMenu::highlightedTextColourId, palette.readout);
    };
    stylePopupMenu(customLookAndFeel);
    stylePopupMenu(inlineLookAndFeel);

    // The nothing-selected placeholder - the "Factory..." and "User..." the two
    // preset lists show before anything has been chosen - is drawn by
    // LookAndFeel_V2::drawComboBoxTextWhenNothingSelected, which reads
    // ComboBox::textColourId off the LOOK AND FEEL's own colour map and never off
    // the box it is drawing, so no per-box setColour can reach it. Unstyled it
    // followed V4's dark scheme and printed those two captions white: on the ivory
    // panel they were the first words a user reads and the ones they could not
    // read. Same reasoning as the popup menu above it - style the Look and Feel,
    // because there is no component to style. Set by NAME, on each of the two,
    // because tests/theme/check_theme_wiring.py reads exactly this statement to
    // hold the two in step.
    customLookAndFeel.setColour(juce::ComboBox::textColourId, palette.text);
    inlineLookAndFeel.setColour(juce::ComboBox::textColourId, palette.text);

    const auto styleWorkflowButton = [&palette](juce::TextButton &button, bool emphasised) {
        button.setColour(juce::TextButton::buttonColourId, palette.raised);
        button.setColour(juce::TextButton::buttonOnColourId, palette.accent);
        button.setColour(juce::TextButton::textColourOffId,
                         emphasised ? palette.text : palette.secondary);
        button.setColour(juce::TextButton::textColourOnId, palette.readout);
    };

    // bypassButton is a ToggleButton drawn by J37LookAndFeel::drawToggleButton.
    themeButton.setColour(juce::TextButton::buttonColourId, palette.raised);
    themeButton.setColour(juce::TextButton::textColourOffId, palette.text);

    // The model and IR pickers' four buttons. Their constructor says it re-inks
    // them per theme "in applyTheme()" and nothing here did, so on charcoal and
    // metal they kept the ivory panel's raised face and its dark ink - a light pill
    // with dark text on a black panel, on the one page whose whole point is that
    // the two pickers read as devices rather than as unstyled widgets. They carry
    // the same raised-face pill the workflow buttons do, from the same palette.
    const auto stylePickerButton = [&palette](juce::TextButton &button) {
        button.setColour(juce::TextButton::buttonColourId, palette.raised);
        button.setColour(juce::TextButton::textColourOffId, palette.text);
        button.setColour(juce::TextButton::buttonOnColourId, palette.raised.darker(0.15f));
    };
    stylePickerButton(loadNeuralButton);
    stylePickerButton(clearNeuralButton);
    stylePickerButton(loadIrButton);
    stylePickerButton(clearIrButton);
    stylePickerButton(loadNoiseButton);
    stylePickerButton(clearNoiseButton);
    stylePickerButton(parameterSheetButton);
    stylePickerButton(guideButton);
    // The USER theme's editor key is an interface preference like PARAMETERS beside
    // it, and it takes the same raised pill. Without this line the key would keep the
    // constructor's ivory face on every dark panel - the exact defect the picker
    // buttons above were collected here to fix.
    stylePickerButton(userThemeButton);
    // RND is a TextButton like THEME, so it is inked here; GLUE COMP is a
    // ToggleButton and draws itself through J37LookAndFeel::drawToggleButton.
    stylePickerButton(randomButton);
    userThemeLabel.setColour(juce::Label::textColourId, palette.secondary);

    styleCombo(oversamplingBox);
    styleCombo(instrumentBox);
    // The seven tab-member lists deliberately do NOT go through styleCombo: they
    // are drawn by J37InlineLookAndFeel, which reads the palette live and has
    // its own, flatter treatment. Styling their field would fight it. The VALUE
    // colour and font below are not part of that treatment either - juce::ComboBox
    // paints its value with an internal Label reading ComboBox::textColourId, and
    // an unstyled list kept the base LookAndFeel's BLACK value on the dark panels:
    // DI PAD, TRACKS, ORDER and the vinyl trio were simply unreadable. The font is
    // set through the same Label, so the in-tab lists use the flat field's own
    // compact size instead of whatever V4 scales to the box.
    const auto styleInlineListValue = [&palette](juce::ComboBox &box) {
        box.setColour(juce::ComboBox::textColourId, palette.text);
    };
    styleInlineListValue(diPadBox);
    styleInlineListValue(tracksBox);
    styleInlineListValue(inputEqOrderBox);
    styleInlineListValue(outputEqOrderBox);
    styleInlineListValue(vinylGenerationBox);
    styleInlineListValue(vinylTurntableBox);
    styleInlineListValue(vinylCartridgeBox);
    // The delay trio is on the deck Look and Feel (see its construction), so it
    // follows styleCombo like every other deck list.
    styleCombo(delayTypeBox);
    styleCombo(delayRateBox);
    // The transport keys and the spindown button are TextButtons, not combos, so
    // they take their colours from styleTransportButtons() / styleSpindownButton(),
    // which read the palette AND the live state - that is what makes the active key
    // stay highlighted across a theme switch.
    styleTransportButtons();
    styleSpindownButton();
    // modeCycleButton is a TextButton whose colours styleWorkflowButton-style
    // calls do not own; it reads the palette through the look and feel, and its
    // caption is refreshed by refreshModeButtonCaption() below.
    styleCombo(userPresetBox);
    styleWorkflowButton(copyAButton, audioProcessor.getActiveCompareSlot() == 0);
    styleWorkflowButton(copyBButton, audioProcessor.getActiveCompareSlot() == 1);
    styleWorkflowButton(compareButton, false);
    styleWorkflowButton(undoButton, false);
    styleWorkflowButton(redoButton, false);
    styleWorkflowButton(savePresetButton, false);
    styleWorkflowButton(rackStudioButton, false);
    styleWorkflowButton(presetBrowserButton, false);
    styleWorkflowButton(deletePresetButton, false);
    styleWorkflowButton(phoneActionsButton, false);
    // polarityButton and autoGainButton are drawn by J37LookAndFeel::drawToggleButton
    // and need no per-theme colour calls here.
    presetHeadingLabel.setColour(juce::Label::textColourId, palette.secondary);
    oversamplingLabel.setColour(juce::Label::textColourId, palette.secondary);
    instrumentLabel.setColour(juce::Label::textColourId, palette.secondary);
    transportLabel.setColour(juce::Label::textColourId, palette.secondary);
    spindownLabel.setColour(juce::Label::textColourId, palette.secondary);
    delayTypeLabel.setColour(juce::Label::textColourId, palette.secondary);
    delayRateLabel.setColour(juce::Label::textColourId, palette.secondary);
    compareBadgeLabel.setColour(juce::Label::textColourId, audioProcessor.isCompareDirty()
                                                               ? palette.accent
                                                               : palette.secondary);

    compressorLabel.setColour(juce::Label::textColourId, palette.accent);
    compressorReadout.setColour(juce::Label::textColourId, palette.secondary);
    harmonicsLabel.setColour(juce::Label::textColourId, palette.accent);
    harmonicsReadout.setColour(juce::Label::textColourId, palette.secondary);
    subfundLabel.setColour(juce::Label::textColourId, palette.accent);
    subfundReadout.setColour(juce::Label::textColourId, palette.secondary);
    antiPhaseLabel.setColour(juce::Label::textColourId, palette.accent);
    antiPhaseReadout.setColour(juce::Label::textColourId, palette.secondary);
    metersHeadingLabel.setColour(juce::Label::textColourId, palette.accent);
    metersHintLabel.setColour(juce::Label::textColourId, palette.secondary);
    compressorMeterIn.setDarkTheme(darkTheme);
    compressorMeterOut.setDarkTheme(darkTheme);

    // The caption names the theme you are ON, and the tooltip says what the next
    // press will do - so the label can never be read as "press this to become X"
    // when it is already X.
    switch (themeChoice) {
    case j37panel::ThemeChoice::ivory:
        themeButton.setButtonText("IVORY");
        break;
    case j37panel::ThemeChoice::charcoal:
        themeButton.setButtonText("CHARCOAL");
        break;
    case j37panel::ThemeChoice::metal:
        themeButton.setButtonText("METAL");
        break;
    case j37panel::ThemeChoice::whiteMonster:
        themeButton.setButtonText("WHITE MONSTER");
        break;
    case j37panel::ThemeChoice::user:
        // The caption is the theme's NAME, not its state: USER is a palette the user
        // owns, and a caption that changed with every edit ("USER (3 EDITS)") would
        // turn a theme name into a counter.
        themeButton.setButtonText("USER");
        break;
    case j37panel::ThemeChoice::darkMetal:
    default:
        themeButton.setButtonText("DARK METAL");
        break;
    }

    updateWorkflowButtons();
    // The mode button's colours read the palette (see refreshModeButtonCaption),
    // so a theme switch must re-run it - the caption is unchanged, the ink is not.
    refreshModeButtonCaption();
    styleV4ShellWidgets(palette);

    // The sheet's stylesheet carries the palette it was built with, so a theme
    // switch rebuilds it rather than leaving the old colours under the new
    // panel. Rebuilt only if it had been opened; the next open builds it anyway.
    if (parameterSheet != nullptr) {
        const auto wasOpen = parameterSheet->isOpen();
        parameterSheet.reset();
        if (wasOpen)
            toggleParameterSheet();
    }

    if (helpSheet != nullptr) {
        const auto wasOpen = helpSheet->isOpen();
        helpSheet.reset();
        if (wasOpen)
            toggleHelpSheet();
    }

    repaint();
}

void FirstAudioProcessorEditor::styleV4ShellWidgets(const j37panel::UiPalette &palette) {
    const auto styleBtn = [&palette](juce::TextButton &btn) {
        btn.setColour(juce::TextButton::buttonColourId, palette.raised);
        btn.setColour(juce::TextButton::buttonOnColourId, palette.accent);
        btn.setColour(juce::TextButton::textColourOffId, palette.text);
        btn.setColour(juce::TextButton::textColourOnId, palette.readout);
    };

    const auto styleLinear = [&palette](juce::Slider &s) {
        s.setColour(juce::Slider::trackColourId, palette.accent);
        s.setColour(juce::Slider::backgroundColourId, palette.panel.darker(0.18f));
        s.setColour(juce::Slider::thumbColourId, palette.text);
        s.setColour(juce::Slider::textBoxTextColourId, palette.text);
        s.setColour(juce::Slider::textBoxBackgroundColourId, palette.raised);
        s.setColour(juce::Slider::textBoxOutlineColourId, palette.knobEdge.withAlpha(0.45f));
    };

    styleBtn(v4EngineButton);
    styleBtn(v4SettingsButton);
    styleBtn(v4IoSheetButton);
    styleBtn(v4DrawerCloseButton);
    styleBtn(v4BackButton);
    styleBtn(v4MoveLeftButton);
    styleBtn(v4MoveRightButton);
    styleBtn(v4BypassInsertButton);
    styleBtn(v4RemoveInsertButton);
    styleBtn(v4ResetModuleButton);
    styleBtn(v4ResetOrderButton);
    styleBtn(v4EqAddBandButton);
    styleBtn(v4EqRemoveBandButton);
    styleBtn(v4EqFlatButton);

    for (auto &b : v4PickerZoneButtons)
        styleBtn(b);
    for (auto &b : v4PickerButtons)
        styleBtn(b);
    for (auto &b : v4SubViewButtons)
        styleBtn(b);

    v4PickerSearch.setColour(juce::TextEditor::backgroundColourId, palette.raised);
    v4PickerSearch.setColour(juce::TextEditor::textColourId, palette.text);
    v4PickerSearch.setColour(juce::TextEditor::outlineColourId, palette.knobEdge.withAlpha(0.55f));

    v4ModuleMixLabel.setColour(juce::Label::textColourId, palette.secondary);
    styleLinear(v4ModuleMixSlider);

    v4EqTypeBox.setColour(juce::ComboBox::backgroundColourId, palette.raised);
    v4EqTypeBox.setColour(juce::ComboBox::textColourId, palette.text);
    v4EqTypeBox.setColour(juce::ComboBox::outlineColourId, palette.knobEdge.withAlpha(0.55f));
    v4EqTypeBox.setColour(juce::ComboBox::arrowColourId, palette.accent);

    styleLinear(v4EqFreqSlider);
    styleLinear(v4EqGainSlider);
    styleLinear(v4EqQSlider);
    styleLinear(v4EqOutSlider);

    for (auto &lbl : v4InsertLabels)
        lbl.setColour(juce::Label::textColourId, palette.secondary);
    for (auto &s : v4InsertSliders)
        styleLinear(s);

    for (auto &lbl : v4MasterLabels)
        lbl.setColour(juce::Label::textColourId, palette.secondary);
    for (auto &s : v4MasterSliders)
        styleLinear(s);

    if (v4RackStrip != nullptr) {
        const auto surface = darkTheme ? palette.panel.darker(0.08f) : palette.panel.brighter(0.04f);
        const auto cardBg = darkTheme ? palette.raised : palette.panel.darker(0.04f);
        const auto cardSel = darkTheme ? palette.raised.brighter(0.12f) : palette.raised.brighter(0.06f);
        const auto border = palette.knobEdge.withAlpha(darkTheme ? 0.65f : 0.45f);
        v4RackStrip->setPaletteColours(surface, cardBg, cardSel, border,
                                       palette.text, palette.secondary, palette.raised);
    }

    if (v4EqView != nullptr) {
        const auto eqBg = darkTheme ? palette.background.darker(0.22f) : palette.panel.darker(0.05f);
        const auto grid = palette.knobEdge.withAlpha(darkTheme ? 0.35f : 0.25f);
        const auto zero = palette.secondary.withAlpha(0.55f);
        v4EqView->setPaletteColours(eqBg, grid, zero, palette.accent, eqBg);
    }
}

void FirstAudioProcessorEditor::rememberPanelAppearance() {
    // Both halves of "which panel the desk is wearing" go out together: the theme the
    // user chose and the colours USER actually holds. Kept here rather than in
    // applyTheme() because a palette drag calls that one per mouse-move, and writing
    // the settings file on every move of a colour slider would be a disk write per
    // frame. The callers are the theme key (a discrete choice) and the destructor (the
    // last moment before a host's closed window takes the editor with it).
    j37panel::rememberThemeChoice(themeChoice);
    j37panel::rememberUserPalette(j37panel::userPalette);
}

//==============================================================================
// The shared label look: text, font size and weight, colour, alignment, and no
// mouse interception so a caption never steals a click from the control under it.
// This is a member function, not a constructor-local lambda, because resized()
// styles the knob-grid section captions too and a lambda declared in the
// constructor is out of scope there - which is what broke the Linux, Windows and
// macOS builds with C2065.
void FirstAudioProcessorEditor::styleLabel(juce::Label &label,
                                           const juce::String &text,
                                           float size,
                                           juce::Colour colour,
                                           bool bold,
                                           juce::Justification justification) {
    // The small captions beside the engine switches and under the member rows
    // used to render a size (or two) larger than the control they name, which is
    // what read as off on this panel - a caption should sit UNDER its control,
    // not beside it. One size down from what the call site asks for, with a
    // slight squeeze floor so a long caption ellipsises instead of spilling into
    // the neighbour's cell.
    label.setText(text, juce::dontSendNotification);

    // Remember the CALL-SITE size, not the scaled one. A scale change re-applies
    // every caption from this record; storing the already-scaled point size would
    // compound the factor each time the user moved the selector.
    auto recorded = std::find_if(scaledLabels.begin(), scaledLabels.end(),
                                 [&label](const ScaledLabelStyle &style) {
                                     return style.label == &label;
                                 });
    if (recorded == scaledLabels.end())
        scaledLabels.push_back({&label, size, bold});
    else {
        recorded->baseSize = size;
        recorded->bold = bold;
    }

    label.setFont (j37panel::panelFont (uiFontSize (size),
                                        bold ? juce::Font::bold : juce::Font::plain));
    label.setJustificationType(justification);
    label.setMinimumHorizontalScale(0.82f);
    label.setColour(juce::Label::textColourId, colour);
    label.setInterceptsMouseClicks(false, false);
}

void FirstAudioProcessorEditor::styleTransportButtons() {
    const auto &palette = paletteFor(darkTheme);
    const auto state = lastShownTransport;

    const auto styleKey = [&palette](juce::TextButton &button, bool isOn) {
        button.setColour(juce::TextButton::buttonColourId, isOn ? palette.accent : palette.raised);
        button.setColour(juce::TextButton::buttonOnColourId,
                         isOn ? palette.accent : palette.raised);
        button.setColour(juce::TextButton::textColourOffId, isOn ? palette.readout : palette.text);
        button.setColour(juce::TextButton::textColourOnId, isOn ? palette.readout : palette.text);
        button.repaint();
    };

    // STOP is lit when the machine is at rest; PLAY when it is running; START while
    // the capstan is climbing - which is the one moment the other two are both
    // wrong: the machine is neither at rest nor up to speed yet.
    styleKey(transportStopButton, state == 0);
    styleKey(transportPlayButton, state == 1);
    styleKey(transportStartButton, state == 2);
}

void FirstAudioProcessorEditor::styleSpindownButton() {
    const auto &palette = paletteFor(darkTheme);
    const auto held = lastShownSpindown;

    // Held uses the needle colour rather than the accent: a spindown is a deliberate
    // fault (the platter is being starved of power), and the panel's one other red is
    // the meter needle, which is the same idea - something is being pushed.
    const auto heldColour = palette.needle;
    spindownButton.setColour(juce::TextButton::buttonColourId, held ? heldColour : palette.raised);
    spindownButton.setColour(juce::TextButton::buttonOnColourId,
                             held ? heldColour : palette.raised);
    spindownButton.setColour(juce::TextButton::textColourOffId,
                             held ? palette.readout : palette.secondary);
    spindownButton.setColour(juce::TextButton::textColourOnId,
                             held ? palette.readout : palette.secondary);
    spindownButton.repaint();
}

void FirstAudioProcessorEditor::styleTabButtons() {
    const auto &palette = paletteFor(darkTheme);

    for (int tab = 0; tab < numTabs; ++tab) {
        auto &button = tabButtons[static_cast<std::size_t>(tab)];
        const auto isOn = tab == currentTab;

        button.setColour(juce::TextButton::buttonColourId, isOn ? palette.accent : palette.raised);
        button.setColour(juce::TextButton::buttonOnColourId,
                         isOn ? palette.accent : palette.raised);
        button.setColour(juce::TextButton::textColourOffId,
                         isOn ? palette.readout : palette.secondary);
        button.setColour(juce::TextButton::textColourOnId,
                         isOn ? palette.readout : palette.secondary);
        button.repaint();
    }

    // The family buttons style themselves like the tab buttons do - pressed when
    // their slice of the bar is on screen - so the two levels read as one system.
    // Called from styleTabButtons rather than from setTabFamily, so a THEME cycle
    // repaints them too.
    const std::array<juce::TextButton *, tabFamilyCount> familyButtons{
        &tabFamilyTapeButton, &tabFamilyFxButton, &tabFamilyRackButton,
        &tabFamilySetupButton};
    for (std::size_t f = 0; f < familyButtons.size(); ++f) {
        const auto isOn = static_cast<int>(f) == currentTabFamily;
        familyButtons[f]->setColour(juce::TextButton::buttonColourId,
                                    isOn ? palette.accent : palette.raised);
        familyButtons[f]->setColour(juce::TextButton::buttonOnColourId,
                                    isOn ? palette.accent : palette.raised);
        familyButtons[f]->setColour(juce::TextButton::textColourOffId,
                                    isOn ? palette.readout : palette.secondary);
        familyButtons[f]->setColour(juce::TextButton::textColourOnId,
                                    isOn ? palette.readout : palette.secondary);
        familyButtons[f]->repaint();
    }
}

void FirstAudioProcessorEditor::updateWorkflowButtons() {
    // The A/B buttons carry the active side on their text, so the panel always says
    // which slot is live without needing a separate readout.
    const auto activeSlot = audioProcessor.getActiveCompareSlot();
    copyAButton.setButtonText(activeSlot == 0 ? "A (LIVE)" : "COPY A");
    copyBButton.setButtonText(activeSlot == 1 ? "B (LIVE)" : "COPY B");
    compareButton.setButtonText(activeSlot == 0 ? "A/B: B" : "A/B: A");

    // An edited dot on the inactive slot's caption: when the two stored slots differ,
    // the side you are NOT hearing has something different on it.
    const auto dirty = audioProcessor.isCompareDirty();
    copyAButton.setButtonText(copyAButton.getButtonText() + (dirty && activeSlot != 0 ? " *" : ""));
    copyBButton.setButtonText(copyBButton.getButtonText() + (dirty && activeSlot != 1 ? " *" : ""));

    auto &undoManager = audioProcessor.getUndoManager();
    undoButton.setEnabled(undoManager.canUndo());
    redoButton.setEnabled(undoManager.canRedo());

    // The toggles draw themselves through J37LookAndFeel::drawToggleButton, which
    // reads the palette live, so theme and state changes recolour on the same frame
    // without any per-colour bookkeeping here.

    // Short captions: the badge sits at the right end of the preset row, where the
    // old "A/B MATCHED" could push into the redo button on a narrow panel.
    compareBadgeLabel.setText(dirty ? "EDITED" : "MATCHED", juce::dontSendNotification);

    const auto presetName = audioProcessor.getCurrentPresetName();
    const auto presetIsDirty = audioProcessor.isPresetDirty();
    const auto presetBadgeText =
        presetName.isEmpty()
            ? "FACTORY STATE"
            : (presetIsDirty ? "PRESET: " + presetName + " (EDITED)" : "PRESET: " + presetName);
    presetBadgeLabel.setText(presetBadgeText, juce::dontSendNotification);
    // Re-fit on every caption change, not just on resize: a user can name a preset
    // anything at all, and the badge must shrink to fit rather than clip at the edge.
    presetBadgeLabel.setFont(shrinkingFont(presetBadgeText, 8.0f, juce::Font::plain,
                                           static_cast<float>(presetBadgeLabel.getWidth()) - 4.0f));
    presetBadgeLabel.setColour(juce::Label::textColourId, presetIsDirty
                                                              ? paletteFor(darkTheme).accent
                                                              : paletteFor(darkTheme).secondary);
}

void FirstAudioProcessorEditor::openUserThemeWindow() {
    if (userThemeWindow == nullptr) {
        userThemeWindow = std::make_unique<j37panel::UserThemeWindow>(
            j37panel::userPalette, j37panel::assets::activeBackground,
            j37panel::activePatinaEnabled);

        // ONE edit is ONE applyTheme. The order is load-bearing: the palette first,
        // because applyTheme() derives darkTheme FROM the palette (a user who picks a
        // light panel gets the ivory shading), and the theme choice second because
        // applyTheme() paints the theme it is told. The window does not switch the
        // theme itself - see its header for why that belongs here.
        //
        // The whole palette is re-applied on every drag event of a selector, not just
        // on release, because a colour editor whose result arrives on mouse-up is a
        // colour editor you cannot tune. That is also why it goes through applyTheme()
        // rather than a lighter "repaint the panel" path: one funnel is what keeps a
        // half-painted panel from existing for a frame, and the texture rebuild inside
        // it is the cached one.
        userThemeWindow->onPaletteChanged = [this](const j37panel::UiPalette &edited) {
            j37panel::userPalette = edited;
            themeChoice = j37panel::ThemeChoice::user;
            applyTheme();
        };

        // The backdrop is a MACHINE preference, not a colour of the palette: it is
        // remembered by name and rebuilt in place, without switching the panel to
        // USER. It is the USER panel's surface either way - a stock panel wears its
        // own theme's material - so a user on IVORY who presses a backdrop key stays
        // on IVORY and sees it the moment they take a starting point.
        userThemeWindow->onBackgroundChanged = [this](const juce::String &name) {
            j37panel::assets::activeBackground = name;
            j37panel::rememberBackground (name);
            rebuildPanelTextureLayers();
            repaint();
        };

        userThemeWindow->onPatinaChanged = [this](bool enabled) {
            j37panel::activePatinaEnabled = enabled;
            j37panel::rememberPatinaEnabled(enabled);
            repaint();
        };

        // Placed over the editor ONCE, at construction, and left where it is dragged
        // afterwards: a window that re-centred on every press would jump out from under
        // the pointer that pressed the key. The POSITION comes before the first show,
        // and the order is the whole point: a DocumentWindow is already on the desktop
        // the moment it exists (it is constructed with addToDesktop), so showing it
        // first puts a frame at the desktop origin for as long as it takes to move it
        // - which is the blank square that flashed before the pane appeared.
        const auto editor = getScreenBounds();
        userThemeWindow->setTopLeftPosition(
            editor.getX() + juce::jmax(0, (editor.getWidth() - userThemeWindow->getWidth()) / 2),
            editor.getY() + 48);

        userThemeWindow->show();

        return;
    }

    // The live palette, every press: the window keeps what it was last shown, and a
    // window left open across a RESET (or across a session in which the kit's palette
    // was replaced) would otherwise display colours the panel is not painted from.
    userThemeWindow->setPalette(j37panel::userPalette);
    userThemeWindow->setBackground(j37panel::assets::activeBackground);
    userThemeWindow->setPatinaEnabled(j37panel::activePatinaEnabled);
    userThemeWindow->show();
}
