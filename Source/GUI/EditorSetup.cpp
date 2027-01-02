// =============================================================================
//  The editor's build: the 23 phases the constructor calls, in the order it calls
//  them, plus the decorative physics they start.
//
//  Moved out of PluginEditor.cpp - prose and all, by matching each definition's
//  exact text - because the file's other half is the panel's LIFETIME: the
//  constructor, the timer's tick, the layout arithmetic and the handful of
//  commands the panel sends back to the processor. What the panel is BUILT from is
//  this file, and reading it no longer means scrolling through resized().
//
//  The rule the phases were written under travels with them and is repeated in
//  PluginEditor.h: a phase may rely on the phases BEFORE it having run and on
//  nothing else. tests/layout/extract.py still holds both ends of that promise -
//  the header's declared order and the constructor's call sequence - and now reads
//  them out of the editor's own source across every file it is split into.
// =============================================================================

// The editor's own header: the class, the members and the palette type.
#include "PluginEditor.h"

// The panel vocabulary this file reads through, from the headers that hold
// it - the paint kit, the page table and the knob table.
#include "GUI/PanelContainers.h"
#include "GUI/PanelPaint.h"
#include "GUI/PanelText.h"
#include "GUI/PanelTranslations.h"
#include "GUI/AnimationTiming.h"
#include "DSP/DelayTime.h"

// The renderer probe setUpOpenGlRendering() reads. It used to reach this file
// through PluginEditor.cpp's include of it, which stopped being enough the day
// this phase moved here: a translation unit includes what its own text names.
#include "GUI/RenderBackend.h"
#include "GUI/NativeFrameSubmission.h"

// The machine-wide preferences file the renderer selector remembers its choice
// in - the same file the two file pickers remember their folders in.
#include "GUI/EditorPreferences.h"

// Only the names this file's own text uses: a header member that is not
// reachable from here should not look reachable.
using j37panel::controlSpecs;
using j37panel::maxStageDb;
using j37panel::minStageDb;
using j37panel::paletteFor;
using j37panel::parameterTooltipText;
using j37panel::principleOf;

namespace
{
void configureControlSlider (juce::Slider& slider, const juce::String& id)
{
    if (id == "input" || id == "output") {
        slider.setRange(minStageDb, maxStageDb, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "delay_time") {
        slider.setRange(0.0, 1000.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
    } else if (id == "delay_lowcut" || id == "reverb_lowcut") {
        slider.setRange(20.0, 1000.0, 1.0);
        slider.setSkewFactorFromMidPoint(id == "delay_lowcut" ? 80.0 : 120.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "reverb_predelay") {
        slider.setRange(0.0, 100.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" ms");
    } else if (id == "reverb_width") {
        slider.setRange(0.0, 2.0, 0.001);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.textFromValueFunction = [] (double value)
        { return juce::String(juce::roundToInt(value * 100.0)) + " %"; };
        slider.valueFromTextFunction = [] (const juce::String& text)
        { return juce::jlimit(0.0, 2.0, text.getDoubleValue() / 100.0); };
    } else if (id == "mix") {
        slider.setRange(0.0, 100.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.textFromValueFunction = [] (double value)
        { return juce::String(juce::roundToInt(value)) + " %"; };
        slider.valueFromTextFunction = [] (const juce::String& text)
        { return juce::jlimit(0.0, 100.0, text.getDoubleValue()); };
    } else if (id == "st_offset") {
        slider.setRange(-500.0, 500.0, 1.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" us");
    } else if (id == "transient_attack_time") {
        slider.setRange(0.1, 100.0, 0.1);
        slider.setSkewFactorFromMidPoint(2.0);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" ms");
    } else if (id == "transient_release_time") {
        slider.setRange(5.0, 500.0, 1.0);
        slider.setSkewFactorFromMidPoint(120.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" ms");
    } else if (id == "transient_attack" || id == "transient_sustain") {
        slider.setRange(-1.0, 1.0, 0.001);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.textFromValueFunction = [] (double value)
        { return juce::String(juce::roundToInt(value * 100.0)) + " %"; };
        slider.valueFromTextFunction = [] (const juce::String& text)
        { return juce::jlimit(-1.0, 1.0, text.getDoubleValue() / 100.0); };
    } else if (id == "rider_gain") {
        slider.setRange(-24.0, 24.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "rider_target") {
        slider.setRange(-48.0, 0.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "rider_range") {
        slider.setRange(0.0, 24.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "limiter_gain" || id == "clipper_drive") {
        slider.setRange(0.0, 24.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "limiter_ceiling") {
        slider.setRange(-12.0, 0.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "limiter_release") {
        slider.setRange(10.0, 500.0, 1.0);
        slider.setSkewFactorFromMidPoint(100.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" ms");
    } else if (id == "limiter_lookahead") {
        slider.setRange(0.0, 5.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" ms");
    } else if (id == "clipper_ceiling") {
        slider.setRange(-18.0, 0.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "clipper_out") {
        slider.setRange(-18.0, 18.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "anti_res_low_freq") {
        slider.setRange(40.0, 2000.0, 1.0);
        slider.setSkewFactorFromMidPoint(300.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "anti_res_high_freq") {
        slider.setRange(1000.0, 20000.0, 1.0);
        slider.setSkewFactorFromMidPoint(5000.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "anti_res_attack") {
        slider.setRange(1.0, 80.0, 0.5);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" ms");
    } else if (id == "anti_res_release") {
        slider.setRange(20.0, 400.0, 1.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" ms");
    } else if (id == "gate_threshold") {
        slider.setRange(-80.0, 0.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "gate_range") {
        slider.setRange(-90.0, 0.0, 0.5);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "gate_hysteresis") {
        slider.setRange(0.0, 24.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "gate_attack") {
        slider.setRange(0.05, 100.0, 0.05);
        slider.setSkewFactorFromMidPoint(5.0);
        slider.setNumDecimalPlacesToDisplay(2);
        slider.setTextValueSuffix(" ms");
    } else if (id == "gate_hold") {
        slider.setRange(0.0, 500.0, 1.0);
        slider.setSkewFactorFromMidPoint(50.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" ms");
    } else if (id == "gate_release") {
        slider.setRange(5.0, 2000.0, 1.0);
        slider.setSkewFactorFromMidPoint(150.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" ms");
    } else if (id == "gate_sc_hpf") {
        slider.setRange(20.0, 2000.0, 1.0);
        slider.setSkewFactorFromMidPoint(200.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "gate_sc_lpf") {
        slider.setRange(500.0, 20000.0, 1.0);
        slider.setSkewFactorFromMidPoint(4000.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "gate_lookahead") {
        slider.setRange(0.0, 10.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" ms");
    } else if (id == "util_trim") {
        slider.setRange(-48.0, 48.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "util_pan" || id == "util_balance") {
        slider.setRange(-100.0, 100.0, 0.5);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" %");
    } else if (id == "stereo_low_width" || id == "stereo_mid_width" || id == "stereo_high_width") {
        slider.setRange(0.0, 200.0, 0.5);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" %");
    } else if (id == "stereo_low_split") {
        slider.setRange(40.0, 2000.0, 1.0);
        slider.setSkewFactorFromMidPoint(250.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "stereo_high_split") {
        slider.setRange(500.0, 16000.0, 1.0);
        slider.setSkewFactorFromMidPoint(3500.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "stereo_bass_mono") {
        slider.setRange(0.0, 400.0, 1.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "stereo_min_corr") {
        slider.setRange(-1.0, 1.0, 0.01);
        slider.setNumDecimalPlacesToDisplay(2);
    } else if (id == "dehum_freq") {
        slider.setRange(45.0, 65.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "dehum_harmonics") {
        slider.setRange(1.0, 8.0, 1.0);
        slider.setNumDecimalPlacesToDisplay(0);
    } else if (id == "dehum_depth") {
        slider.setRange(0.0, 30.0, 0.5);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "dehum_q") {
        slider.setRange(6.0, 60.0, 0.5);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" Q");
    } else if (id == "denoise_reduction") {
        slider.setRange(0.0, 24.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "denoise_sensitivity") {
        slider.setRange(0.25, 3.0, 0.01);
        slider.setNumDecimalPlacesToDisplay(2);
        slider.setTextValueSuffix(" x");
    } else if (id == "denoise_smooth") {
        slider.setRange(0.0, 98.0, 0.5);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" %");
    } else if (id == "exciter_freq") {
        slider.setRange(1500.0, 10000.0, 10.0);
        slider.setSkewFactorFromMidPoint(3500.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "exciter_trim") {
        slider.setRange(-12.0, 12.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "unmask_max_cut") {
        slider.setRange(0.0, 24.0, 0.5);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "unmask_sensitivity") {
        slider.setRange(-60.0, 0.0, 0.5);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "unmask_attack") {
        slider.setRange(0.5, 250.0, 0.5);
        slider.setSkewFactorFromMidPoint(15.0);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" ms");
    } else if (id == "unmask_release") {
        slider.setRange(5.0, 1000.0, 1.0);
        slider.setSkewFactorFromMidPoint(120.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" ms");
    } else if (id == "unmask_low_freq") {
        slider.setRange(40.0, 2000.0, 1.0);
        slider.setSkewFactorFromMidPoint(250.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "unmask_high_freq") {
        slider.setRange(1000.0, 18000.0, 1.0);
        slider.setSkewFactorFromMidPoint(5000.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "voices_doubler_detune") {
        slider.setRange(0.0, 50.0, 0.5);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" ct");
    } else if (id == "voices_doubler_delay") {
        slider.setRange(2.0, 35.0, 0.5);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" ms");
    } else if (id == "voices_harm_interval") {
        slider.setRange(-12.0, 12.0, 1.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" st");
    } else if (id == "voices_dim_air") {
        slider.setRange(0.0, 6.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "reverb_duck_thresh") {
        slider.setRange(-48.0, 0.0, 0.5);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "spectral_tilt") {
        slider.setRange(-100.0, 100.0, 1.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" %");
    } else if (id == "spectral_lowcut") {
        slider.setRange(20.0, 1000.0, 1.0);
        slider.setSkewFactorFromMidPoint(180.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "spectral_highcut") {
        slider.setRange(1000.0, 20000.0, 10.0);
        slider.setSkewFactorFromMidPoint(6000.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(" Hz");
    } else if (id == "autoeq_range") {
        slider.setRange(1.0, 12.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else if (id == "autoeq_tilt") {
        slider.setRange(-6.0, 6.0, 0.1);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTextValueSuffix(" dB");
    } else {
        slider.setRange(0.0, 1.0, 0.001);
        slider.textFromValueFunction = [] (double value)
        { return juce::String(juce::roundToInt(value * 100.0)) + " %"; };
        slider.valueFromTextFunction = [] (const juce::String& text)
        { return juce::jlimit(0.0, 1.0, text.getDoubleValue() / 100.0); };
    }
}
}

#include <algorithm>
#include <iterator>
#include <vector>

void FirstAudioProcessorEditor::setUpWindowAndSize() {
    setWantsKeyboardFocus(true);
    setResizable(true, true);

    // The editor is deliberately sized in logical units. JUCE and the host apply
    // display scaling when mapping component coordinates to physical pixels, so
    // the layout below works entirely in logical bounds.
    //
    // Sizing has TWO independent jobs, and confusing them is what left the editor unable
    // to fit on a laptop screen:
    //
    //   1. The FLOOR is the layout's own minimum, derived from the fixed furniture in
    //      getEditorLayout() and the six bands of controls in the deck. The deck needs
    //      752 px of width, which is 780 px of window once the 14 px outer padding is
    //      added; vertically it is the header, the deck and the space the knob grid
    //      needs for its three rows.
    //
    //   2. The OPENING size is the last size the user chose, or the preferred size
    //      before they have chosen one, CLAMPED TO THE SCREEN IT OPENS ON. A fixed
    //      size fits a 27" monitor and nothing smaller, and the host is under no
    //      obligation to shrink the window for us. So the display the editor lands
    //      on decides: the requested size when there is room, and the work area
    //      minus a frame allowance when there is not, centred so the whole panel is
    //      reachable instead of hanging off the bottom edge.
    //
    //   3. The FLOOR IS ALSO CLAMPED TO THE SCREEN, which is the part that was
    //      missing and the reason the window stopped fitting. Clamping the OPENING
    //      size was never enough: setResizeLimits is what the host reads when IT
    //      sizes the window, and what the user cannot drag below afterwards. So a
    //      768 px laptop - a work area of roughly 1366 x 728 - was handed a floor
    //      of 816, and a window that could not be made small enough to live on the
    //      screen no matter which of the two rules was applied. A window you cannot
    //      see is worse than a tight one, so the floor yields: below the layout's
    //      own minimum the panel gets cramped, which it is written to survive, and
    //      above it nothing changes at all.
    // The height is 664 because the layout adds up to exactly that: 28 of outer
    // padding, the 84 px header, an 8 px gap, the deck at its 236 px minimum,
    // another 8 px gap, and the control grid's own 300. It was 772, and the
    // hundred and eight came almost entirely from the deck refusing to be
    // shorter than its preferred 278 - which is what left a 1366x768 laptop,
    // with a work area of about 728 and 664 usable after the frame allowance,
    // unable to open the window at all. Every one of those terms is now a real
    // minimum something needs rather than a number that was written once.
    constexpr int minEditorWidth = 780;
    constexpr int minEditorHeight = 664;
    // The preferred size follows the panel's own stop. The FLOOR does not: it is
    // the layout's real minimum, and scaling it would let the 75 % choice open
    // below the width the six deck bands need.
    const auto preferredEditorWidth = juce::roundToInt (1180.0f * uiScale());
    const auto preferredEditorHeight = juce::roundToInt (760.0f * uiScale());

    // The user's own last size wins over the layout's preferred one, but only after
    // the floor and the screen have had their say below: a size remembered on a
    // large display must not put the window off the edge of a smaller one.
    const auto rememberedSize = j37panel::rememberedEditorSize();

    // The horizontal margin keeps the frame off the edge of the display. The vertical
    // one covers a decorated window's title bar and border, which sit OUTSIDE the size
    // requested here - on Windows and GNOME that is another 30-45 px of screen the
    // work area has to have room for, and over-reserving it is how a window that
    // "fits" ends up smaller than it needs to be. It was 48 a side, which spent 96 px
    // of a 728 px work area on margins the frame does not actually use.
#if defined (__ANDROID__)
    constexpr int screenMarginX = 8;
    constexpr int screenMarginY = 8;
#else
    constexpr int screenMarginX = 16;
    constexpr int screenMarginY = 32;
#endif

    const auto &displays = juce::Desktop::getInstance().getDisplays();
    juce::Rectangle<int> workArea;

    // The display under the mouse is the one the user is looking at, and the host will
    // almost certainly put the editor near it. The other two cases are the mouse sitting
    // outside every known display (a KVM switch, a locked session) and a headless build
    // with no displays at all - in both of them there is nothing sensible to clamp to, so
    // the remembered size (or the preferred one when none is stored) is used unchanged.
    // The Point<float> overload: the Point<int> one is deprecated, and Clang says so on
    // every macOS build. Same screen, same result - only the coordinate type differs.
    if (const auto *display =
            displays.getDisplayForPoint(juce::Desktop::getMousePosition().toFloat()))
        workArea = display->userBounds.toNearestInt();
    else if (const auto *primary = displays.getPrimaryDisplay())
        workArea = primary->userBounds.toNearestInt();
    else
        workArea = displays.getTotalBounds(true);

    if (workArea.isEmpty()) {
#if defined (__ANDROID__)
        // Android may create the standalone editor before its Activity has
        // published display metrics. Do not request the desktop default in that
        // window: it can exceed the phone's content view before the first resize.
        setResizeLimits (1, 1, 1500, 1180);
        setSize (360, 800);
#else
        setResizeLimits(minEditorWidth, minEditorHeight, 1500, 1180);
        setSize(rememberedSize ? juce::jlimit (minEditorWidth, 1500, rememberedSize->x)
                               : preferredEditorWidth,
                rememberedSize ? juce::jlimit (minEditorHeight, 1180, rememberedSize->y)
                               : preferredEditorHeight);
#endif
    } else {
        // toNearestInt() above already rounded, so subtracting the margin afterwards
        // cannot leave the window half a pixel - or a whole one - over the edge.
        const auto fittingWidth = workArea.getWidth() - 2 * screenMarginX;
        const auto fittingHeight = workArea.getHeight() - 2 * screenMarginY;

        // The floor this screen can actually honour, and the size it opens at. Both
        // read from the same two numbers, so the window cannot open at a size its
        // own limits would refuse - the version of this that clamped only the
        // opening size and left the floor alone was the bug, not a near miss of it.
        const auto floorWidth = juce::jmax(1, juce::jmin(minEditorWidth, fittingWidth));
        const auto floorHeight = juce::jmax(1, juce::jmin(minEditorHeight, fittingHeight));
        const auto requestedWidth = rememberedSize ? rememberedSize->x : preferredEditorWidth;
        const auto requestedHeight = rememberedSize ? rememberedSize->y : preferredEditorHeight;
        const auto maximumOpeningWidth = juce::jmax(floorWidth, juce::jmin(1500, fittingWidth));
        const auto maximumOpeningHeight = juce::jmax(floorHeight, juce::jmin(1180, fittingHeight));
        const auto openingWidth = juce::jlimit(floorWidth, maximumOpeningWidth, requestedWidth);
        const auto openingHeight = juce::jlimit(floorHeight, maximumOpeningHeight, requestedHeight);

        setResizeLimits(floorWidth, floorHeight, 1500, 1180);
        setSize(openingWidth, openingHeight);

        // Centred only when the screen forced a different size. At the requested size
        // the host decides where the editor goes, and re-centring it here would fight
        // the DAW's own window management.
        if (openingWidth != requestedWidth || openingHeight != requestedHeight)
            centreWithSize(openingWidth, openingHeight);
    }
}

float FirstAudioProcessorEditor::uiFontSize (float baseSize) const noexcept
{
    const auto base = juce::jmax (9.0f, baseSize - 0.5f);
    return juce::jmax (8.0f, base * uiScale());
}

void FirstAudioProcessorEditor::applyUiScaleToLabels()
{
    for (auto &style : scaledLabels)
        if (style.label != nullptr)
            style.label->setFont (j37panel::panelFont (
                uiFontSize (style.baseSize), style.bold ? juce::Font::bold : juce::Font::plain));

    const auto knobFont = j37panel::panelFont (uiFontSize (10.0f), juce::Font::bold);
    for (auto &label : controlLabels)
        label.setFont (knobFont);

    // The display face is deliberately not a styleLabel(): it keeps Georgia's
    // fallback chain. Its own base is 30 pt, with no one-point engraving offset.
    titleLabel.setFont (juce::Font (juce::FontOptions (
        "Georgia, Times New Roman, Times, serif", 30.0f * uiScale(), juce::Font::bold)));
}

void FirstAudioProcessorEditor::applyUiScale (int percent)
{
    const auto found = std::find (j37panel::uiScaleStops.begin(),
                                  j37panel::uiScaleStops.end(), percent);
    const auto applied = found != j37panel::uiScaleStops.end() ? *found : 100;

    uiScalePercent = applied;
    j37panel::rememberUiScale (applied);

    // The combo can be the caller; keeping it in step costs one comparison and
    // makes the function safe to call from a restored preference as well.
    const auto selected = static_cast<int> (
        std::distance (j37panel::uiScaleStops.begin(),
                       std::find (j37panel::uiScaleStops.begin(),
                                  j37panel::uiScaleStops.end(), applied)));
    if (uiScaleBox.getSelectedId() != selected + 1)
        uiScaleBox.setSelectedId (selected + 1, juce::dontSendNotification);

    auto wantedWidth = juce::roundToInt (1180.0f * uiScale());
    auto wantedHeight = juce::roundToInt (760.0f * uiScale());

    // The same work-area clamp the opening size uses. A scale stop is a request,
    // not a promise that the host's display is large enough for it; opening a
    // 1325 px editor on a 1366 px laptop would put its right edge under the host's
    // own chrome, which is worse than honouring a smaller stop.
    constexpr int screenMarginX = 16;
    constexpr int screenMarginY = 32;
    const auto &displays = juce::Desktop::getInstance().getDisplays();
    juce::Rectangle<int> workArea;

    if (const auto *display = displays.getDisplayForRect (getScreenBounds()))
        workArea = display->userBounds.toNearestInt();
    else if (const auto *primary = displays.getPrimaryDisplay())
        workArea = primary->userBounds.toNearestInt();

    auto minWidth = 780;
    auto minHeight = 664;

    if (! workArea.isEmpty())
    {
        // The same yielding floor setUpWindowAndSize() applies: on a screen too
        // small for the layout's 780 x 664 minimum, a cramped visible window is
        // better than one whose bottom edge is off-screen.
        const auto fittingWidth = juce::jmax (1, workArea.getWidth() - 2 * screenMarginX);
        const auto fittingHeight = juce::jmax (1, workArea.getHeight() - 2 * screenMarginY);

        minWidth = juce::jmin (minWidth, fittingWidth);
        minHeight = juce::jmin (minHeight, fittingHeight);
        wantedWidth = juce::jmin (wantedWidth, fittingWidth);
        wantedHeight = juce::jmin (wantedHeight, fittingHeight);
    }

    // setResizeLimits() already owns the 1500 x 1180 ceiling; this clamp keeps the
    // call valid even when a host has handed the editor a smaller parent.
    wantedWidth = juce::jlimit (minWidth, 1500, wantedWidth);
    wantedHeight = juce::jlimit (minHeight, 1180, wantedHeight);

    applyUiScaleToLabels();

    if (getWidth() != wantedWidth || getHeight() != wantedHeight)
        setSize (wantedWidth, wantedHeight);
    else
        repaint();
}

void FirstAudioProcessorEditor::createDebugInspector() {
#if JUCE_DEBUG
    // The Melatonin component inspector, debug builds only. It is created after
    // the whole panel exists so it can walk the finished component tree; it
    // opens lazily and stays invisible unless asked for.
    inspector = std::make_unique<melatonin::Inspector>(*this, false);
#endif
}

void FirstAudioProcessorEditor::setUpLanguageAndTuning() {
    // ---------------------------------------------------------------------
    //  The language selector.
    //
    //  A ComboBox bound straight to the "language" parameter, so choosing a
    //  language is an ordinary parameter change: it is saved with the session,
    //  restored with it, and undone with everything else. There is no separate
    //  preferences file to keep in step with the host's idea of the project.
    //
    //  The listener is what makes the change take effect immediately. The
    //  parameter is what makes it survive a restart; the two are different jobs
    //  and either alone would be wrong - a parameter with no listener would
    //  store the choice and never act on it, and a listener with no parameter
    //  would apply it and forget it.
    // ---------------------------------------------------------------------
    languageBox.addItem(xlat("LANGUAGE_ENGLISH"), 1);
    languageBox.addItem(xlat("LANGUAGE_UKRAINIAN"), 2);
    languageBox.setLookAndFeel(&customLookAndFeel);
    languageLabel.setVisible(false);
    languageBox.setVisible(false);

    languageAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "language", languageBox);

    // The stored value arrives AFTER the constructor on a session load, so the
    // language is applied here from the parameter rather than assumed to be
    // English - otherwise a session saved in Ukrainian would open with
    // Ukrainian in the parameter and English on screen.
    if (auto *languageParameter = dynamic_cast<juce::AudioParameterChoice *>(
            audioProcessor.parameters.getParameter("language"))) {
        applyLanguage(languageParameter->getIndex());
    } else {
        applyLanguage(0);
    }

    languageBox.onChange = [this] {
        if (auto *languageParam = dynamic_cast<juce::AudioParameterChoice *>(
                audioProcessor.parameters.getParameter("language")))
            applyLanguage(languageParam->getIndex());
    };

    // The caption is an all-caps engraving like every other caption on the panel,
    // while the keyed string carries ordinary words ("Language"); the case is
    // applied here rather than in the table, which keeps the lookup key stable
    // and the translation readable.
    styleLabel(languageLabel, xlat("LANGUAGE_CAPTION").toUpperCase(), 10.0f,
               paletteFor(false).secondary, true, juce::Justification::left);
    addAndMakeVisible(languageLabel);
    addAndMakeVisible(languageBox);

    // AUTOTUNE's key and scale select the correction grid; the correction itself
    // remains opt-in and its amount continuously automatable.
    tuningTonicBox.addItemList(
        juce::StringArray{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, 1);
    tuningModeBox.addItemList(juce::StringArray{"Chromatic", "Major", "Minor", "Dorian",
                                                "Pentatonic Major", "Pentatonic Minor"},
                              1);
    // TONIC and MODE are DECK controls: the OSC ring on the deck and the
    // corrector on the AUTOTUNE page both read them, so they belong on the
    // machine rather than inside one tab. They use the deck's list style for
    // the same reason the stock and speed selectors do.
    tuningTonicBox.setLookAndFeel(&customLookAndFeel);
    tuningModeBox.setLookAndFeel(&customLookAndFeel);
    tuningTonicAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            audioProcessor.parameters, "tuning_tonic", tuningTonicBox);
    tuningModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "tuning_mode", tuningModeBox);
    // Six rotaries, laid out by the knob strip like every other page's controls -
    // see the AUTOTUNE branch in resized(). They are built through one helper
    // because they are one kind of control: a percentage, cents, semitone or
    // octave readout in the caption band, the toolkit's rotary, and an attachment
    // by id. The helper also keeps the range, the readout and the parameter's own
    // range in one place, so a knob cannot be added with a percentage readout over
    // a cents parameter. There is no on/off switch: TUNE AMOUNT at zero is off.
    const auto setupTuneKnob = [this] (int index, const char* id, const char* caption,
                                       double minimum, double maximum, double interval,
                                       const char* tip, auto textFrom, auto valueFrom)
    {
        const auto slot = static_cast<std::size_t> (index);
        auto& slider = autoTuneControls[slot];
        auto& label = autoTuneControlLabels[slot];

        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        // 16 px for the readout, as on the deck's knobs - see the note there.
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 78, 16);
        slider.setRange(minimum, maximum, interval);
        slider.setMouseDragSensitivity(280);
        slider.setVelocityBasedMode(false);
        slider.setVelocityModeParameters(0.6, 1, 0.08, true, juce::ModifierKeys::shiftModifier);
        slider.setScrollWheelEnabled(true);
        slider.setLookAndFeel(&customLookAndFeel);
        slider.setTitle(caption);
        slider.onDragStart = [this, caption] { audioProcessor.beginUndoableEdit (juce::String ("Adjust ") + caption); };
        slider.onDragEnd = [this] { audioProcessor.commitUndoableEdit(); };
        autoTuneAttachments[slot] =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                audioProcessor.parameters, id, slider);
        slider.textFromValueFunction = textFrom;
        slider.valueFromTextFunction = valueFrom;
        if (auto* p = audioProcessor.parameters.getParameter(id))
            slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
        slider.updateText();

        // Centred, and click-through, because these captions are knob-page
        // captions: the strip places them in the tile's caption band like every
        // other page's labels.
        styleLabel(label, caption, 9.0f, paletteFor(false).secondary, true,
                   juce::Justification::centred);
        label.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(label);
        addAndMakeVisible(slider);
        setTip(slider, tip);
    };

    const auto percentText = [] (double value)
    {
        return juce::String (juce::roundToInt (value * 100.0)) + "%";
    };
    const auto percentValue = [] (const juce::String& text)
    {
        return juce::jlimit (0.0, 1.0, text.getDoubleValue() / 100.0);
    };

    setupTuneKnob (0, "autotune_amount", "TUNE AMOUNT", 0.0, 1.0, 0.001,
                   "TUNE AMOUNT - the depth of the correction and the only on/off: "
                   "0 is the untouched signal and takes the whole stage, detector "
                   "included, out of the path; 100 is the full pull the current "
                   "RANGE allows. It does not change the retune speed - SPEED owns "
                   "that - so a deep, natural correction is possible without the "
                   "snap. Default 0 percent (off).",
                   percentText, percentValue);
    setupTuneKnob (1, "autotune_speed", "SPEED", 0.0, 1.0, 0.001,
                   "SPEED - how quickly the correction glides to its new pitch, "
                   "independent of TUNE AMOUNT. 0 percent is a slow, transparent "
                   "100 ms glide; 50 percent is about 13 ms; 100 percent is a 1 ms "
                   "snap. Slower settings are what keep consonants and vibrato from "
                   "being smeared. Default 50 percent.",
                   percentText, percentValue);
    setupTuneKnob (2, "autotune_range", "RANGE", 1.0, 12.0, 1.0,
                   "RANGE - how far, in semitones, the corrector may pull a reading "
                   "toward the note the key asks for. 1 is the classic grip: a note "
                   "is moved onto the grid, never transposed. Larger values let a "
                   "scale's nearest note (or a deliberately heavy correction) be "
                   "reached; 12 is the whole octave. Default 1 semitone.",
                   [] (double value) { return juce::String (juce::roundToInt (value)) + " st"; },
                   [] (const juce::String& text)
                   { return juce::jlimit (1.0, 12.0, static_cast<double> (juce::roundToInt (text.getDoubleValue()))); });
    setupTuneKnob (3, "autotune_octave", "OCTAVE", -1.0, 1.0, 1.0,
                   "OCTAVE - transposes the corrected result by whole octaves, after "
                   "RANGE has taken its grip. 0 leaves the note where the scale puts "
                   "it; +1 and -1 move it one octave up or down. TUNE AMOUNT scales "
                   "the transposition like every other pull. Default 0.",
                   [] (double value)
                   {
                       const auto octaves = juce::roundToInt (value);
                       return juce::String (octaves > 0 ? "+" : "") + juce::String (octaves) + " oct";
                   },
                   [] (const juce::String& text)
                   { return juce::jlimit (-1.0, 1.0, static_cast<double> (juce::roundToInt (text.getDoubleValue()))); });
    setupTuneKnob (4, "autotune_tolerance", "TOLERANCE", 0.0, 50.0, 0.5,
                   "TOLERANCE - the dead zone around the target note, in cents. A "
                   "reading inside it is left bit-for-bit alone, which keeps the "
                   "human part of the performance. 0 corrects every reading, 10 is "
                   "the default and 50 lets a wide vibrato through. Default 10 cents.",
                   [] (double value) { return juce::String (juce::roundToInt (value)) + " ct"; },
                   [] (const juce::String& text) { return juce::jlimit (0.0, 50.0, text.getDoubleValue()); });
    setupTuneKnob (5, "autotune_gate", "GATE", 0.0, 1.0, 0.001,
                   "GATE - how confident the pitch detector must be before the "
                   "corrector trusts a reading. Higher settings leave breath, noise "
                   "and ambiguous chords alone; lower settings follow quiet or "
                   "noisy notes but can chase a reading that is not a pitch. "
                   "Default 50 percent.",
                   percentText, percentValue);

    styleLabel(tuningTonicLabel, "TONIC", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::centredLeft);
    styleLabel(tuningModeLabel, "MODE", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::centredLeft);
    addAndMakeVisible(tuningTonicLabel);
    addAndMakeVisible(tuningModeLabel);
    addAndMakeVisible(tuningTonicBox);
    addAndMakeVisible(tuningModeBox);

    // TONIC and MODE are on the deck now: the OSC ring there and the corrector
    // here read the same key, and the ring must not depend on which tab is open.
    // Keyed on the English sentence like every other tip, so a translation is one
    // line in the table.
    setTip(tuningTonicBox, "TONIC - the key the scale is built on: the note the "
                           "corrector treats as home when MODE is anything but "
                           "CHROMATIC. On CHROMATIC it changes nothing, because "
                           "every semitone is already in the scale. It only matters "
                           "while TUNE AMOUNT is above zero. Default C.");
    setTip(tuningModeBox, "MODE - which notes the corrector is allowed to land on. "
                          "CHROMATIC is every semitone and is the default: a note is "
                          "pulled to the nearest one and nowhere else. MAJOR, MINOR, "
                          "DORIAN and the two pentatonics let a reading travel up to "
                          "RANGE semitones to the nearest note the chosen scale "
                          "contains, so the correction follows the key rather than "
                          "the grid. It has no effect while TUNE AMOUNT is zero. "
                          "Default Chromatic.");
}

void FirstAudioProcessorEditor::setUpTooltips() {
    // Tooltips use DwellTooltipWindow's single 350 ms dwell on every control change;
    // the base class delay is zero to avoid stacking a second timeout.
    tooltipWindow->setMillisecondsBeforeTipAppears(0);
}

void FirstAudioProcessorEditor::stylePanelLabels() {
    titleLabel.setText("MiBoX", juce::dontSendNotification);
    titleLabel.setFont(juce::Font(
        juce::FontOptions("Georgia, Times New Roman, Times, serif", 30.0f * uiScale(),
                          juce::Font::bold)));
    titleLabel.setJustificationType(juce::Justification::left);
    titleLabel.setInterceptsMouseClicks(false, false);

    styleLabel(rendererLabel, j37::render::backendCaption(), 9.5f, paletteFor(false).secondary,
               true, juce::Justification::centredRight);
    styleLabel(statusLabel, "STEREO / REAL TIME", 9.0f, paletteFor(false).status, true,
               juce::Justification::centred);

#ifdef J37_BUILD_COMMIT
    const juce::String buildId(J37_BUILD_COMMIT);
#else
    const juce::String buildId("unknown");
#endif
    styleLabel(buildLabel, "BUILD " + buildId, 8.0f, paletteFor(false).secondary, true,
               juce::Justification::centredRight);
    styleLabel(tapeTypeLabel, "TAPE", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    styleLabel(valveTypeLabel, "VALVE", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    styleLabel(pentodeTypeLabel, "PENTODE", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    styleLabel(triodeTypeLabel, "TRIODE", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    styleLabel(transistorTypeLabel, "TRANSISTOR", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    styleLabel(transformerTypeLabel, "XFMR", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    styleLabel(digitalTypeLabel, "DIGITAL", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    styleLabel(vinylTypeLabel, "VINYL", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    styleLabel(vinylSpeedLabel, "RPM", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    styleLabel(speedLabel, "SPEED", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    styleLabel(bpmReadout, xlat("-"), 8.0f, paletteFor(false).secondary, false,
               juce::Justification::centredLeft);
    levelsButton.setColour (juce::ToggleButton::textColourId, paletteFor (false).text);
    styleLabel(harmonicsReadout, xlat("even / odd"), 8.0f, paletteFor(false).secondary, false,
               juce::Justification::centredLeft);
    styleLabel(subfundLabel, "SUBFUND TRACK", 9.0f, paletteFor(false).accent, true,
               juce::Justification::centredLeft);
    styleLabel(subfundReadout, xlat("idle"), 8.0f, paletteFor(false).secondary, false,
               juce::Justification::centredLeft);
    styleLabel(antiPhaseLabel, "ANTI-PHASE", 9.0f, paletteFor(false).accent, true,
               juce::Justification::centredLeft);
    styleLabel(antiPhaseReadout, xlat("clean"), 8.0f, paletteFor(false).secondary, false,
               juce::Justification::centredLeft);

    addAndMakeVisible(antiPhaseLabel);
    addAndMakeVisible(antiPhaseReadout);
    addAndMakeVisible(rendererLabel);
    addAndMakeVisible(titleLabel);
    addAndMakeVisible(statusLabel);
    addAndMakeVisible(buildLabel);
    addAndMakeVisible(tapeTypeLabel);
    addAndMakeVisible(valveTypeLabel);
    addAndMakeVisible(pentodeTypeLabel);
    addAndMakeVisible(triodeTypeLabel);
    addAndMakeVisible(transistorTypeLabel);
    addAndMakeVisible(transformerTypeLabel);
    addAndMakeVisible(digitalTypeLabel);
    addAndMakeVisible(vinylTypeLabel);
    addAndMakeVisible(vinylSpeedLabel);
    addAndMakeVisible(speedLabel);
    addAndMakeVisible(harmonicsReadout);
    addAndMakeVisible(bpmReadout);
    addAndMakeVisible(subfundLabel);
    addAndMakeVisible(subfundReadout);
}

void FirstAudioProcessorEditor::setUpControlStrip() {
    // The three arrays the strip below works from, DERIVED from the table above
    // so they cannot disagree with it. Each is sized by controlCount, so a
    // table that is too short or too long is a compile error rather than a silent
    // out-of-bounds read.
    juce::StringArray controlIds;
    juce::StringArray controlNames;
    std::array<double, controlCount> defaultValues{};

    for (std::size_t i = 0; i < controlCount; ++i) {
        controlIds.add(controlSpecs[i].id);
        controlNames.add(controlSpecs[i].caption);
        defaultValues[i] = controlSpecs[i].defaultValue;
    }

    // Compile-time proof that PanelContainers.h partitions all 105 controls
    // exactly once (replacing the redundant ControlSpec::tab column that had
    // drifted on the 7 BASIC vs MACHINE rows).
    static_assert (j37panel::containersCoverAllControls<controlCount> (j37panel::containerSpecs),
                   "containerSpecs must cover every control index 0..104 exactly once");

    for (std::size_t i = 0; i < controlCount; ++i) {
        auto &slider = controls[i];
        slider.setName(controlNames[static_cast<int>(i)]);
        slider.setComponentID(controlIds[static_cast<int>(i)]);
        slider.setSliderStyle(controlIds[static_cast<int>(i)] == "rider_gain"
                                  ? juce::Slider::LinearHorizontal
                                  : juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                   juce::MathConstants<float>::pi * 2.75f, true);
        // The readout band under the knob is 16 px, not the 18 it used to be, for
        // the reason the knob's own rectangle is measured from: a knob draws in
        // the space the slider has left after its readout, so two pixels off every
        // cell's readout is two pixels onto every knob on every page - and on the
        // pages whose rows are short (MACHINE holds seven selectors in two rows) that
        // is the difference between a scale the ticks have room for and one they
        // do not. The readout itself is unaffected: the font it holds is smaller
        // than the band either way.
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 16);
        slider.setTextBoxIsEditable(true);
        // Direct 1:1 hardware drag normally; Shift engages JUCE fine velocity mode.
        slider.setMouseDragSensitivity(280);
        slider.setVelocityBasedMode(false);
        slider.setVelocityModeParameters(0.6, 1, 0.08, true, juce::ModifierKeys::shiftModifier);
        slider.setPopupDisplayEnabled(true, true, this);
        slider.setScrollWheelEnabled(true);
        slider.setDoubleClickReturnValue(true, defaultValues[i]);
        slider.setTitle(controlNames[static_cast<int>(i)]);
        slider.setLookAndFeel(&customLookAndFeel);
        slider.setColour(juce::Slider::textBoxOutlineColourId, paletteFor(false).border);

        // A SOURCE knob is registered with the LookAndFeel as that machine's own
        // control, so drawRotarySlider can paint its arc, its tracer and its
        // indicator in that machine's colour without knowing anything about the
        // control list. Every other knob is simply never registered and keeps
        // the panel's accent.
        const auto principle = principleOf(controlIds[static_cast<int>(i)]);
        if (principle >= 0)
            customLookAndFeel.registerPrincipleKnob(slider, principle);

        setTippedSentence(slider, parameterTooltipText(controlIds[static_cast<int>(i)]),
                          " Hold Shift for fine control, mouse wheel for small "
                          "steps, double-click to reset.");

        controlLabels[i].setText(controlNames[static_cast<int>(i)], juce::dontSendNotification);
        controlLabels[i].setComponentID(controlIds[static_cast<int>(i)]);
        controlLabels[i].setLookAndFeel(&customLookAndFeel);
        controlLabels[i].setFont (j37panel::panelFont (9.5f, juce::Font::bold));
        controlLabels[i].setJustificationType(juce::Justification::centred);
        controlLabels[i].setInterceptsMouseClicks(false, false);

        addAndMakeVisible(controlLabels[i]);
        addAndMakeVisible(slider);
        controlAttachments[i] =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                audioProcessor.parameters, controlIds[static_cast<int>(i)], slider);
        slider.addMouseListener (&knobContextMenu, false);
        const auto &id = controlIds[static_cast<int>(i)];
        const auto ctrlTitle = controlNames[static_cast<int>(i)];
        slider.onDragStart = [this, ctrlTitle] { audioProcessor.beginUndoableEdit ("Adjust " + ctrlTitle); };
        slider.onDragEnd = [this] { audioProcessor.commitUndoableEdit(); };
        configureControlSlider(slider, id);
        slider.updateText();
    }
}

void FirstAudioProcessorEditor::setUpDeckSelectors() {
    // ---------------------------------------------------------------------
    //  OSC, the ring at the right of the type row.
    //
    //  It is a DECK control like the selectors it stands beside, so it is built
    //  here rather than in a phase of its own: the constructor's phases are
    //  checked against the header's list by tests/layout, and a widget that
    //  needs one is a widget that belongs beside an existing one.
    //
    //  The callback is the whole module in three lines - the wall hit becomes the
    //  engine's note and its level (relaxed stores, realtime-safe) and a packet
    //  on the wire built by the codec in Source/Net. It publishes rather than
    //  being asked to: the hit is the event, and the panel is the only thing that
    //  knows it happened.
    // ---------------------------------------------------------------------
    addAndMakeVisible(oscRing);
    // The ring hands over the SECTOR, not the pitch: the sector is a position in
    // the key it is drawing, and the key can change without the ball moving. The
    // MIDI note is asked of the ring, which is the one object that knows both.
    oscRing.onLanded = [this](int sector, float impactGain) {
        audioProcessor.setOscNote(oscRing.noteAt(sector), true, impactGain);
        audioProcessor.publishOscState(true);
    };
    //  A press on the ring is a control being used, so it answers with the same
    //  click as the switch beside it. Only a press that actually shoves the ball
    //  fires it (the widget does nothing while the module is off).
    oscRing.onPress = [this] { uiSounds.trigger (UiSoundEngine::Voice::click); };
    // Seat the ring on the key it is drawing, then on the SECTOR and the BALL
    // the engine is sounding: while this editor did not exist the engine kept
    // bouncing on its own clock, so opening the window must not jump the ball back
    // to where the previous window left it. Then publish the ring's note back, so
    // a key change while no panel existed has already retuned the engine and the
    // two agree before the first frame.
    oscRing.setKey (audioProcessor.getTuningTonic(), audioProcessor.getTuningMode());
    oscRing.setSector (audioProcessor.getOscSector());
    oscRing.setBallState (audioProcessor.getOscBallState());
    audioProcessor.setOscNote(oscRing.noteAt(oscRing.sector()), false, 0.80f);
    setTip(oscRing, "OSC's note ring: the ball falls under gravity and bounces "
                    "around the INSIDE of the disc, and the angle it hits the "
                    "edge at is the note the module plays - a harder hit is a "
                    "louder note. The ring holds the notes of the selected KEY - "
                    "the deck's TONIC and MODE - across three octaves, C3 "
                    "to B5, so every contact is in key and a run of bounces has a "
                    "register as well as a pitch. Press the ring to shove the ball "
                    "back across the disc. The note is generated into the INPUT, "
                    "so the machine you have dialled is what you hear it through; "
                    "the OSC switch in the header mutes the generator and freezes "
                    "the ball.");

    // The same tapeStockNameList() the choice parameter is built from, so the panel
    // cannot offer a stock the parameter would refuse to select. It did once: the
    // panel drew twelve and the parameter accepted eight, so the last four were
    // drawn, implemented and unreachable. The default row is overwritten by the
    // attachment below, which syncs the box to the parameter.
    tapeTypeBox.addItemList(tapeStockNameList(), 1);
    tapeTypeBox.setComponentID("mibox.tape_stock");
    valveTypeBox.addItemList(valveTypeNameList(), 1);
    valveTypeBox.setComponentID("mibox.valve");
    pentodeTypeBox.addItemList(pentodeTypeNameList(), 1);
    pentodeTypeBox.setComponentID("mibox.pentode");
    triodeTypeBox.addItemList(triodeTypeNameList(), 1);
    triodeTypeBox.setComponentID("mibox.triode");
    transistorTypeBox.addItemList(transistorTypeNameList(), 1);
    transistorTypeBox.setComponentID("mibox.transistor");
    transformerTypeBox.addItemList(transformerTypeNameList(), 1);
    transformerTypeBox.setComponentID("mibox.transformer");
    digitalTypeBox.addItemList(digitalTypeNameList(), 1);
    digitalTypeBox.setComponentID("mibox.digital");
    vinylTypeBox.addItemList(vinylTypeNameList(), 1);
    vinylTypeBox.setComponentID("mibox.vinyl");
    //  The lists carry the same entries, in the same order, as the choice
    //  parameters beside them.
    vinylSpeedBox.addItemList(juce::StringArray{"33 RPM", "45 RPM", "78 RPM"}, 1);
    speedBox.addItemList(juce::StringArray{"7.5 ips", "15 ips", "30 ips"}, 1);
    tapeTypeBox.setTextWhenNothingSelected("Select tape");
    speedBox.setTextWhenNothingSelected("Select speed");
    setTip(tapeTypeBox, "Tape formula. Each stock bends the sound differently: "
                        "J37 is soft and classic, Ampex and Studer are hotter, "
                        "Chrome and Type 111 are cleaner, GP9 and 499 are dense "
                        "modern formulas, SM911 is the broadcast reference, "
                        "SM 468 is high-output low-noise, 888 is the hot thick "
                        "vintage stock, 815 is dark and dense, 811 is the clean "
                        "open mastering stock. The formula also shapes the glue "
                        "compressors' timing.");
    setTip(speedBox, "Transport speed. 7.5 ips is dark and loose, 15 ips is the "
                     "classic studio speed, 30 ips keeps the most top end and "
                     "the tightest glue. Speed also shapes the glue timing.");
    setTip(valveTypeBox, "VALVE TYPE - the voice of the VALVE principle. Only "
                         "audible in proportion to how much VALVE is in the "
                         "BLEND: a 12AX7 runs cold and tight, an EL34 or 6L6 "
                         "is fatter and more compressed, a 300B is the softest "
                         "and most even, a KT88 has the widest drift.");
    setTip(transformerTypeBox, "TRANSFORMER TYPE - the voice of the TRANSFORMER "
                               "principle. Only audible in proportion to how much "
                               "TRANSFORMER is in the BLEND: the types set how "
                               "fast the core tracks and how early it starts to "
                               "saturate - a nickel core bends earlier, steel "
                               "later and harder.");
    setTip(digitalTypeBox, "DIGITAL TYPE - the voice of the DIGITAL principle. "
                           "Only audible in proportion to how much DIGITAL is in "
                           "the BLEND: the types shorten the word length and "
                           "deepen the sample-and-hold, from a 16-bit ceiling to "
                           "full bit-crush.");
    setTip(vinylTypeBox, "VINYL TYPE - the record itself, not the machine: how it "
                         "was pressed and how worn it is. Audible whenever VINYL "
                         "is up, and independent of the BLEND. Shellac 78 plays "
                         "with loud surface between every note, a dubplate is a "
                         "fresh loud lacquer, a half-speed master is nearly "
                         "silent between the grooves. The speed of the motor is "
                         "VINYL SPEED.");
    setTip(vinylSpeedBox, "VINYL SPEED - the speed of the turntable's motor, not "
                          "of the record: the VINYL TYPE describes the disc, this "
                          "describes what drives it. Each speed carries its own "
                          "wow rate and depth, so the same record wanders "
                          "differently at 33 and 45, and a 78's wind-up motor "
                          "wobbles hardest. 33 RPM is the default.");
    setTip(pentodeTypeBox, "PENTODE TYPE - the voice of the PENTODE principle. "
                           "Only audible in proportion to how much PENTODE is "
                           "in the mix: an EF86 arrives at its knee soonest and "
                           "stays the most odd-dominant, a 6SJ7 is the softest, "
                           "a 6AU6 the sharpest.");
    setTip(triodeTypeBox, "TRIODE TYPE - the voice of the TRIODE principle. "
                          "Only audible in proportion to how much TRIODE is in "
                          "the mix: a 12AT7 bends earlier and cooler, a 6SN7 is "
                          "the warmest and most even, a 2A3 bends latest of all.");
    setTip(transistorTypeBox, "TRANSISTOR TYPE - the voice of the TRANSISTOR "
                              "principle. Only audible in proportion to how much "
                              "TRANSISTOR is in the mix: the germanium types "
                              "(AC128, OC71, AF126) cross the notch late and "
                              "gritty, the silicon 2N3906 crosses it cleanly.");

    setTip(subfundLabel, "SUBFUND TRACK - the pitch the subharmonic generator is "
                         "currently locked to. It only tracks while the machine "
                         "is fed a clean enough fundamental; 'idle - no note "
                         "tracked' means the input did not give it one.");
    setTip(antiPhaseLabel, "ANTI-PHASE - how much of the stereo pair cancels when "
                           "the channels are summed to mono. 'clean' is safe; a "
                           "percentage warns that a mono fold-down will lose "
                           "bass or body. It watches the OUTPUT side, so output "
                           "stage switches move it too.");
    setTip(tapeTypeLabel, "TAPE - the formula the machine's saturation is built "
                          "from. Each stock bends harmonics, compression and "
                          "noise differently. The selector below is where it is "
                          "chosen.");
    tapeTypeBox.setLookAndFeel(&customLookAndFeel);
    valveTypeBox.setLookAndFeel(&customLookAndFeel);
    pentodeTypeBox.setLookAndFeel(&customLookAndFeel);
    triodeTypeBox.setLookAndFeel(&customLookAndFeel);
    transistorTypeBox.setLookAndFeel(&customLookAndFeel);
    transformerTypeBox.setLookAndFeel(&customLookAndFeel);
    digitalTypeBox.setLookAndFeel(&customLookAndFeel);
    vinylTypeBox.setLookAndFeel(&customLookAndFeel);
    vinylSpeedBox.setLookAndFeel(&customLookAndFeel);
    speedBox.setLookAndFeel(&customLookAndFeel);
}

void FirstAudioProcessorEditor::setUpTopSwitches() {
    bypassButton.setClickingTogglesState(true);
    bypassButton.setButtonText("BYPASS");
    bypassButton.setLookAndFeel(&customLookAndFeel);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "bypass", bypassButton);

    deltaButton.setClickingTogglesState(true);
    deltaButton.setLookAndFeel(&customLookAndFeel);
    deltaAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "delta", deltaButton);
    addAndMakeVisible(deltaButton);

    themeButton.setLookAndFeel(&customLookAndFeel);
    setTip(themeButton, "Cycle the front panel: IVORY, CHARCOAL, METAL, DARK METAL, "
                        "WHITE MONSTER, then USER. "
                        "The button names the panel you are on; pressing it moves "
                        "to the next one. USER is the palette you edit yourself, in "
                        "the colour window SETTINGS opens.");
    themeButton.onClick = [this] {
        switch (themeChoice) {
        case j37panel::ThemeChoice::ivory:
            themeChoice = j37panel::ThemeChoice::charcoal;
            break;
        case j37panel::ThemeChoice::charcoal:
            themeChoice = j37panel::ThemeChoice::metal;
            break;
        case j37panel::ThemeChoice::metal:
            themeChoice = j37panel::ThemeChoice::darkMetal;
            break;
        case j37panel::ThemeChoice::darkMetal:
            themeChoice = j37panel::ThemeChoice::whiteMonster;
            break;
        case j37panel::ThemeChoice::whiteMonster:
            themeChoice = j37panel::ThemeChoice::user;
            break;
        case j37panel::ThemeChoice::user:
        default:
            themeChoice = j37panel::ThemeChoice::ivory;
            break;
        }
        applyTheme();
        // The choice is written the moment it is made, so a panel left on USER - or
        // any other - comes back on that panel the next time the host builds an editor
        // rather than on the editor's own default of IVORY.
        rememberPanelAppearance();
    };

    // ---------------------------------------------------------------
    //  USER THEME - the colour window's only entry point.
    //
    //  The header's THEME key above CYCLES the six panels, USER included; this key
    //  opens the editor for the one of them that is data. Both routes matter: cycling
    //  onto USER is how a palette chosen in a previous visit is reselected, and this
    //  key is how it is changed.
    //
    //  It is inked here with paletteFor(false) because the constructor always builds
    //  the ivory panel, and re-inked in applyTheme() with stylePickerButton() for the
    //  same reason every other picker button is - see that list. The caption beside it
    //  is placed by placeTabMembers() with the rest of the SETTINGS band.
    // ---------------------------------------------------------------
    userThemeButton.setLookAndFeel(&inlineLookAndFeel);
    userThemeButton.setColour(juce::TextButton::buttonColourId, paletteFor(false).raised);
    userThemeButton.setColour(juce::TextButton::textColourOffId, paletteFor(false).text);
    userThemeButton.setColour(juce::TextButton::buttonOnColourId,
                              paletteFor(false).raised.darker(0.15f));
    setTip(userThemeButton,
           "USER THEME - opens the colour window: a band of starting points at the "
           "top, then one row for every colour the panel is painted from. Press a "
           "starting point to take that whole palette, then change individual "
           "colours - and the panel switches to USER on the same frame, with the "
           "swatch you are dragging already showing the result. USER also sits in "
           "the THEME key's cycle, so a palette you like is one press away "
           "afterwards; RESET in the window restores the seed palette (DARK METAL) "
           "and CLOSE hides the window without losing it.");
    userThemeButton.onClick = [this] { openUserThemeWindow(); };
    styleLabel(userThemeLabel, "USER THEME", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    addAndMakeVisible(userThemeButton);
    addAndMakeVisible(userThemeLabel);

    // ---------------------------------------------------------------
    //  Output-stage switches: polarity invert and auto gain.
    // ---------------------------------------------------------------
    setTip(bypassButton, "Hard bypass: the tape engine and both glue compressors are "
                         "switched out. The switch is ramped, so toggling it never clicks.");
    setTip(deltaButton, "DELTA listen: the output becomes the finished signal minus the "
                        "machine's own dry signal, so you hear ONLY what the machine "
                        "adds - harmonics, glue, transport wander. MIX keeps its meaning; "
                        "digital silence means the machine is being transparent. The "
                        "switch is ramped, and BYPASS fades the difference out rather "
                        "than snapping back to the dry signal. Turn it off before you "
                        "print.");
    polarityButton.setClickingTogglesState(true);
    setTip(polarityButton, "Inverts the output polarity (180-degree phase flip). "
                           "Use it to correct an inverted source or to align two "
                           "machines feeding the same bus.");
    polarityButton.setLookAndFeel(&customLookAndFeel);
    polarityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "polarity", polarityButton);
    addAndMakeVisible(polarityButton);

    // ---------------------------------------------------------------------
    //  OSC - the note generator on the deck.
    //
    //  It sits with BYPASS / DELTA / POLARITY / AUTO GAIN because it is the same
    //  KIND of thing: a switch that changes what the whole machine is doing
    //  rather than a knob on one stage of it. What it switches is the note
    //  generator on the deck - the ring at the right of the type row - and, with
    //  it, the publishing of every wall hit as an OSC message.
    //
    //  It is NOT the ring's power in the panel sense: with the switch off the
    //  ring is still there and still visible. It mutes what the engine generates,
    //  which is what keeps a generator out of a session that never asked for one.
    // ---------------------------------------------------------------------
    oscButton.setClickingTogglesState(true);
    // The caption names the RING rather than the wire protocol: the panel already
    // says OSC on the parameter sheet's own page, and the header is where the user
    // asked for the ring's own name.
    oscButton.setButtonText("OSCRing");
    setTip(oscButton, "OSCRing - the deck's note generator. ON, the ball falls under "
                      "gravity and bounces around INSIDE the ring on the type row - "
                      "the notes of the selected TONIC and MODE across three "
                      "octaves - and the edge it hits plays that note into the "
                      "machine's INPUT and publishes it as /mibox/osc/note over "
                      "OSC to 127.0.0.1:9000, as a MIDI note number. A harder hit "
                      "is a louder note. OFF, the ball freezes and nothing is "
                      "generated. The note enters the chain, so INPUT, the machine "
                      "and OUTPUT all shape it like any other source.");
    oscButton.setLookAndFeel(&customLookAndFeel);
    oscAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "osc_on", oscButton);
    addAndMakeVisible(oscButton);

    levelsButton.setComponentID ("mibox.btn.levels");
    levelsButton.setClickingTogglesState (true);
    levelsButton.setToggleState (levelsVisible, juce::dontSendNotification);
    levelsButton.setColour (juce::ToggleButton::textColourId, paletteFor (false).text);
    levelsButton.setLookAndFeel (&customLookAndFeel);
    setTip (levelsButton, "LEVELS - show or hide the input, output and compressor meters. "
                         "Hiding them gives the controls panel more room.");
    levelsButton.onClick = [this]
    {
        setLevelsVisible (levelsButton.getToggleState());
    };
    addAndMakeVisible (levelsButton);

    // Drawer toggles keep a crisp recessed capsule in OFF state so they never read as bare labels
    for (auto* drawerToggle : { &polarityButton, &oscButton })
        drawerToggle->getProperties().set ("mibox_capsule_toggle", true);

    randomButton.setTitle ("Randomize parameters");
    delaySyncButton.setTitle ("Delay tempo sync");
    uiSoundsButton.setTitle ("UI sounds");
    antiPhaseGuardButton.setTitle ("Anti-phase guard");
    reducedMotionButton.setTitle ("Reduced motion");

    // ---------------------------------------------------------------------
    //  RND - another machine, drawn at random.
    // ---------------------------------------------------------------------
    randomButton.setLookAndFeel(&customLookAndFeel);
    setTip(randomButton, "RND (Dice) - click to randomise using the active mode. "
                         "Hover over the die to open the mode selector (SUBTLE, "
                         "CREATIVE, CHAOS, ALL+MAX); keep hovering briefly to pin it. "
                         "Safety, engine, and output controls stay protected.");
    randomButton.onClick = [this] {
        closeDicePopover();
        randomiseAllParameters();
    };
    randomButton.addMouseListener (&v4DiceHoverBridge, false);
    addMouseListener (&v4DiceHoverBridge, true);
    addAndMakeVisible(randomButton);

    v4DicePopover = std::make_unique<mibox::ui::DiceModePopover>();
    v4DicePopover->onSelectMode = [this] (int modeInt)
    {
        diceMode = static_cast<DiceMode> (juce::jlimit (0, 3, modeInt));
        syncDiceButtonVisualState();
        closeDicePopover();
    };
    v4DicePopover->onRequestClose = [this] { closeDicePopover(); };
    addChildComponent (*v4DicePopover);
    syncDiceButtonVisualState();
}

void FirstAudioProcessorEditor::setUpOversamplingAndInstrument() {
    // ---------------------------------------------------------------
    //  Oversampling switch on the panel. The parameter has always been
    //  host-visible; without a control it could only be reached from the
    //  DAW's own parameter list, which is not how a premium plugin works.
    // ---------------------------------------------------------------
    styleLabel(oversamplingLabel, "OVERSAMPLING", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    addAndMakeVisible(oversamplingLabel);
    oversamplingBox.addItemList(juce::StringArray{"Off", "2x", "4x", "8x"}, 1);
    setTip(oversamplingBox, "Internal rate of the tape engine. 2x, 4x and 8x reduce the "
                            "aliasing of the magnetic shaper; the added filter delay "
                            "is reported to the host, so DAW PDC compensates.");
    oversamplingBox.setLookAndFeel(&customLookAndFeel);
    oversamplingAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            audioProcessor.parameters, "oversampling", oversamplingBox);
    addAndMakeVisible(oversamplingBox);
}

void FirstAudioProcessorEditor::setUpVinylSelectors() {
    // ---------------------------------------------------------------
    //  The three vinyl selectors: what was cut, what plays it, what reads it.
    //
    //  They are the same idea as TAPE TYPE and VINYL TYPE, one level up: the
    //  record TYPE says what was pressed, these say how it was cut, which deck
    //  it is on and which cartridge is in the arm. All three use the IN-TAB look
    //  and feel rather than the deck's, because they live inside a tab - see
    //  J37InlineLookAndFeel for why that is a different drawing and not a smaller
    //  copy of the same one.
    // ---------------------------------------------------------------
    const auto setUpVinylSelector = [this](juce::Label &label, juce::ComboBox &box,
                                           const juce::String &caption,
                                           const juce::StringArray &items, const juce::String &tip,
                                           const juce::String &parameterID) {
        styleLabel(label, caption, 9.0f, paletteFor(false).secondary, true,
                   juce::Justification::left);
        addAndMakeVisible(label);
        box.addItemList(items, 1);
        setTip(box, tip);
        // The flat field is painted by the inline Look and Feel, but the VALUE
        // is painted by juce::ComboBox's internal Label reading
        // ComboBox::textColourId - unstyled, that stayed the base LookAndFeel's
        // black on the dark panels, which is what made these lists unreadable.
        // applyTheme() re-inks it on every theme switch; this call is what makes
        // the very first paint legible.
        box.setColour(juce::ComboBox::textColourId, paletteFor(false).text);
        box.setLookAndFeel(&inlineLookAndFeel);
        addAndMakeVisible(box);
        juce::ignoreUnused(parameterID);
    };

    setUpVinylSelector(vinylGenerationLabel, vinylGenerationBox, "GENERATION",
                       juce::StringArray{"Lacquer", "Direct", "Printed"},
                       "How the record was cut and pressed. LAQUER is the reference "
                       "cut - almost none of the cutter head's own colour, loud and "
                       "clean. DIRECT is a direct-metal master, cleaner still, with "
                       "the most top end and the quietest surface of the three. "
                       "PRINTED is the pressing you actually buy: a copy of a copy, "
                       "so the top end is duller, the surface noisier and the bass a "
                       "little fuller. It also scales this stage's own noise, so a "
                       "printed record is not merely darker - it is dirtier.",
                       "vinyl_generation");

    setUpVinylSelector(vinylTurntableLabel, vinylTurntableBox, "TURNTABLE",
                       juce::StringArray{"Belt", "Direct", "Idler"},
                       "What drives the platter. BELT is an audiophile belt-drive: "
                       "the elastic belt isolates the motor, so the drive is smooth "
                       "and quiet but marginally less steady. DIRECT is a high-torque "
                       "direct-drive DJ deck: the speed is locked solid. IDLER is a "
                       "vintage idler-wheel deck, where the motor bears on the inside "
                       "of the platter through a rubber wheel and couples its own "
                       "rumble straight into the groove. Each scales the stage's "
                       "wander and its stability, so the same record wanders "
                       "differently on each deck.",
                       "vinyl_turntable");

    setUpVinylSelector(vinylCartridgeLabel, vinylCartridgeBox, "CARTRIDGE",
                       juce::StringArray{"MM", "MC", "DJ"},
                       "What reads the groove, and the largest single difference of "
                       "the three selectors. MM is a moving magnet: warm, soft on "
                       "top, broad. MC is a moving coil: more detail, a brighter and "
                       "tighter top, and a lower output - so it carries more hiss "
                       "with it. DJ is a Concorde-style DJ cart: heavier, hotter, "
                       "tracks harder, with more surface noise and a firm bottom. "
                       "Each is a gain pair plus its own noise multipliers, which is "
                       "why it sounds like a different cartridge rather than like a "
                       "tone knob.",
                       "vinyl_cartridge");

    vinylGenerationAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            audioProcessor.parameters, "vinyl_generation", vinylGenerationBox);
    vinylTurntableAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            audioProcessor.parameters, "vinyl_turntable", vinylTurntableBox);
    vinylCartridgeAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            audioProcessor.parameters, "vinyl_cartridge", vinylCartridgeBox);
}

void FirstAudioProcessorEditor::setUpTransportRow() {
    // ---------------------------------------------------------------
    //  Transport: STOP / PLAY / START, plus the momentary SPINDOWN hold.
    //
    //  Three buttons, not a combo. A tape machine's transport is a row of keys
    //  and the gesture matters: START and STOP are momentary, PLAY is where the
    //  machine rests. The three drive the `transport` choice through
    //  setTransportState(), and the engine writes that same parameter back when
    //  START settles into PLAY, so the lit key always matches the engine.
    //
    //  STOP-to-PLAY is handled as a TOGGLE on the same key: pressing STOP while
    //  running stops, pressing STOP again starts, which is what a single transport
    //  key does on a deck. START is the engagement gesture and nothing else: it
    //  drives the capstan UP, and a machine already at speed has nothing left to
    //  engage, so the state settles on PLAY. It never brakes first - a key that
    //  stopped the machine before starting it would be a re-cue, not a start.
    // ---------------------------------------------------------------
    setTip(transportStopButton, "STOP - brakes the capstan to rest and leaves it "
                                "there. A machine that is not moving passes nothing, so "
                                "the output goes silent: no tape, no dry input, no hiss, "
                                "no delay tail. Pressing it again spins the machine "
                                "back up to PLAY.");
    setTip(transportPlayButton, "PLAY - normal running. This is where the machine rests, "
                                "and where START settles by itself.");
    setTip(transportStartButton, "START - the engagement gesture: the capstan comes up "
                                 "over about a second, the way a deck sounds when you "
                                 "hit play on a take, and the control settles on PLAY "
                                 "when the platter reaches speed. It is a spin-up and "
                                 "nothing else - catching the machine mid-coast it brings "
                                 "it back up, and on a machine already running there is "
                                 "nothing left to engage, so it lands on PLAY. Its "
                                 "timing follows the deck: tape speed, turntable speed "
                                 "for the run-down, and the session's tempo.\n\n"
                                 "Pressed while the DAW is not rolling it is ARMED "
                                 "instead: the machine winds down and waits, and the "
                                 "take engages the moment the host rolls - so pressing "
                                 "START before the DAW starts does not spend the "
                                 "spin-up on a pause. Press PLAY or STOP to take the "
                                 "key back.");

    for (auto *button : {&transportStopButton, &transportPlayButton, &transportStartButton}) {
        button->setLookAndFeel(&customLookAndFeel);
        addAndMakeVisible(*button);
    }

    transportStopButton.onClick = [this] {
        // Toggle on the same key: STOP stops, and a second press starts. That is
        // the "Start is Stop and vice versa" behaviour, and it keeps the key
        // useful whichever state the machine is in.
        const auto state = currentTransportState();
        if (state == 0)
            audioProcessor.setTransportState(2); // stopped -> spin up (START)
        else
            audioProcessor.setTransportState(0); // running -> stop
    };
    transportPlayButton.onClick = [this] { audioProcessor.setTransportState(1); };
    transportStartButton.onClick = [this] { audioProcessor.setTransportState(2); };

    // SPINDOWN: a momentary hold, so its hold edges come from the button's own
    // mouseDown/mouseUp rather than onClick. setSpindownHeld() writes both the
    // engine atomic and the host-visible parameter, so an automation lane and a
    // finger on this button are the same event.
    spindownButton.setLookAndFeel(&customLookAndFeel);
    spindownButton.setComponentID("mibox.btn.spindown");
    setTip(spindownButton, "Hold to cut the platter's power: the machine winds down "
                           "over about a second and a half, and comes back up when you "
                           "release it. A hold also brings the platter up if the "
                           "machine was stopped, so the gesture always has something "
                           "to act on.");
    spindownButton.onHoldChanged = [this](bool held) {
        audioProcessor.setSpindownHeld(held);
        lastShownSpindown = held;
        styleSpindownButton();
    };
    addAndMakeVisible(spindownButton);
}

void FirstAudioProcessorEditor::setUpDelayRow() {
    // ---------------------------------------------------------------
    //  DELAY TYPE - which machine the second head behaves as.
    //
    //  Three discrete machines rather than a scale: TAPE loses top end on every
    //  pass because the repeat is re-recorded, BBD is darker still with clock
    //  noise and a bandwidth that narrows as the delay lengthens, and MODERN is
    //  clean and full-bandwidth. A combo, because there is no meaningful point
    //  between them.
    // ---------------------------------------------------------------
    styleLabel(delayTypeLabel, "DLY TYPE", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    addAndMakeVisible(delayTypeLabel);
    addAndMakeVisible(delaySyncLabel);
    delayTypeBox.addItemList(juce::StringArray{"Tape", "BBD", "Modern"}, 1);
    setTip(delayTypeBox, "What the second head's repeats sound like. TAPE loses "
                         "top end on every pass, because the repeat is recorded "
                         "onto the tape and played back through the same losses "
                         "the main path has. BBD is a bucket-brigade chip: darker "
                         "still, with clock noise on the repeats and a bandwidth "
                         "that narrows as the delay lengthens - which is what the "
                         "technology physically does. MODERN is a clean digital "
                         "delay with full bandwidth.");
    delayTypeBox.setLookAndFeel(&customLookAndFeel);
    delayTypeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "delay_type", delayTypeBox);
    addAndMakeVisible(delayTypeBox);

    // ---------------------------------------------------------------
    //  DELAY SYNC + RATE - the second head locked to the host's tempo.
    //
    //  SYNC switches between a free time in milliseconds (what a real head
    //  spacing gives) and a note value derived from the host's tempo. With SYNC
    //  on, the repeat lands on the beat whatever the session is at, and follows a
    //  tempo change without the user touching anything - the plugin reads the
    //  tempo from the playhead every block.
    //
    //  RATE is the note value. The list is the one a delay is actually used with:
    //  the straight divisions, the two common triplets, and the dotted quarter,
    //  which is the one that gives the classic off-beat repeat.
    // ---------------------------------------------------------------
    delaySyncButton.setButtonText ({});
    delaySyncButton.setClickingTogglesState(true);
    setTip(delaySyncButton, "SYNC - lock the delay to the host's tempo. With SYNC on, "
                            "the DELAY knob steps through 14 musical note values "
                            "(1/32 through 1/1) locked to the session BPM. With SYNC "
                            "off, DELAY is a free time in milliseconds.");
    delaySyncButton.setLookAndFeel(&customLookAndFeel);
    delaySyncButton.onClick = [this]
    {
        if (delaySyncButton.getToggleState())
        {
            const int divIdx = j37delay::syncDivisionIndexFromDelayMs (
                static_cast<float> (controls[23].getValue()));
            controls[23].setValue (j37delay::syncDivisionSnappedDelayMs (divIdx),
                                   juce::sendNotificationSync);
        }
        controls[23].updateText();
        if (v4ModuleVisualStage != nullptr && v4ModuleVisualStage->isVisible())
            refreshV4ModuleVisualStage();
        repaint();
    };
    delaySyncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "delay_sync", delaySyncButton);
    addAndMakeVisible(delaySyncButton);

    controls[23].textFromValueFunction = [this] (double value)
    {
        if (delaySyncButton.getToggleState())
        {
            const int idx = j37delay::syncDivisionIndexFromDelayMs (static_cast<float> (value));
            return juce::String (j37delay::syncDivisionLabel (idx));
        }
        return juce::String (value, 1) + " ms";
    };
    controls[23].valueFromTextFunction = [this] (const juce::String& text)
    {
        if (delaySyncButton.getToggleState())
        {
            const auto t = text.trim().toUpperCase();
            for (int i = 0; i < j37delay::numSyncDivisions; ++i)
                if (t == j37delay::syncDivisionLabel (i))
                    return static_cast<double> (j37delay::syncDivisionSnappedDelayMs (i));
        }
        return juce::jlimit (0.0, 1000.0, text.getDoubleValue());
    };

    styleLabel(delaySyncLabel, "SYNC DELAY", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
}

void FirstAudioProcessorEditor::setUpModeSwitches() {
    // ---------------------------------------------------------------
    //  The two whole-machine modes.
    //
    //  MODERN re-voices the deck for a well-maintained 1990s machine: the head
    //  losses move out of the audio band, the floor drops, the magnetic memory
    //  thins. LO-FI is the deliberate degradation - a hard 3.2 kHz limit and a
    //  sample-and-hold quantisation, applied after the protection chain so the
    //  fault survives to the output.
    //
    //  They are mutually exclusive by design: a machine cannot be both, and the
    //  engine resolves MODERN first when both are set. These handlers make the
    //  exclusivity visible on the panel rather than leaving the user to discover
    //  it by ear - turning one on releases the other, so the two lamps can never
    //  both be lit.
    // ---------------------------------------------------------------
    // One button cycles OFF -> LO-FI -> MODERN -> OFF. The two modes are
    // mutually exclusive by design, so a single state holder is honest in a way
    // two toggles plus exclusivity code never quite was: the caption always
    // names the mode that is live, and no sequence of clicks can leave both
    // engaged. The two parameters are written directly (a ButtonAttachment per
    // side would fight the cycle); the engine reads them as it always did.
    setTip(modeCycleButton, "The whole-machine mode, cycling OFF - LO-FI - "
                            "MODERN. LO-FI is the deliberate degradation: a hard "
                            "3.2 kHz bandwidth limit and sample-and-hold "
                            "quantisation on the finished sample. MODERN "
                            "re-voices the machine for a well-maintained 1990s "
                            "deck: head losses out of the audio band, a lower "
                            "noise floor, thinner magnetic memory. They are "
                            "mutually exclusive by design, so one button holds "
                            "the state.");
    modeCycleButton.setLookAndFeel(&customLookAndFeel);
    modeCycleButton.onClick = [this] {
        const auto modernOn = isModeOn("modern_mode");
        const auto lofiOn = isModeOn("lofi_mode");

        auto nextModern = false;
        auto nextLofi = false;
        if (!modernOn && !lofiOn) {
            nextLofi = true;
        } // OFF -> LO-FI
        else if (lofiOn) {
            nextModern = true;
        } // LO-FI -> MODERN
        /* MODERN -> OFF */ // stays both false

        audioProcessor.parameters.getParameterAsValue("modern_mode").setValue(nextModern);
        audioProcessor.parameters.getParameterAsValue("lofi_mode").setValue(nextLofi);
        refreshModeButtonCaption();
    };
    addAndMakeVisible(modeCycleButton);
    refreshModeButtonCaption();
}

void FirstAudioProcessorEditor::setUpSettingsSwitches() {
    // ---------------------------------------------------------------
    //  UI SOUNDS - the panel's own interface clicks.
    //
    //  A host-visible parameter, so the choice survives in the session and can
    //  be automated - and so the engine, the preset system and this switch all
    //  agree by construction rather than by being kept in step by hand. The
    //  editor reads it every frame and enables its sound engine from it.
    //
    //  It is OFF by default and deliberately quiet about being on: the engine
    //  is its own audio device, so a click never reaches the plugin's output,
    //  the DAW's meters or a render. See UiSoundEngine for why that is a hard
    //  requirement rather than a nicety.
    // ---------------------------------------------------------------
    uiSoundsButton.setClickingTogglesState(true);
    setTip(uiSoundsButton, "UI SOUNDS - the panel's own interface clicks: switches "
                           "click, keys thump, knobs tick as they cross a step. They "
                           "are synthesised and play on a SEPARATE audio device, so "
                           "they never reach the plugin's output, the DAW's meters or "
                           "a render. Off by default; a studio at 3 a.m. does not "
                           "want its interface ticking.");
    uiSoundsButton.setLookAndFeel(&customLookAndFeel);
    uiSoundsAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "ui_sounds", uiSoundsButton);
    addAndMakeVisible(uiSoundsButton);
    // The caption lives above the plate, like every other cell on SETTINGS: the
    // switch itself shows its state, so a caption drawn twice was the old shape.
    styleLabel(uiSoundsLabel, "UI SOUNDS", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    addAndMakeVisible(uiSoundsLabel);

    // ---------------------------------------------------------------
    //  The anti-phase guard's switch.
    //
    //  The deck already reports the guard: the ANTI-PHASE readout beside the
    //  transport says "clean" while it is idle and a percentage while it is
    //  working, because a fault that only exists after a mono fold-down is
    //  otherwise invisible. What the readout could not do is give the user a way
    //  to say "I know - pass it through": a deliberately inverted source, a
    //  mid/side rig, an out-of-phase effect chain, all of them legitimate, all of
    //  them things the guard would quietly rotate away.
    //
    //  A host-visible parameter like UI SOUNDS, so the choice is stored in the
    //  session, automated, and undone with everything else. It is deliberately
    //  NOT presettable: a factory preset must not be able to lower a safety net.
    // ---------------------------------------------------------------
    antiPhaseGuardButton.setClickingTogglesState(true);
    setTip(antiPhaseGuardButton, "ANTI-PHASE GUARD - the output protection that "
                                 "rotates a stereo pair whose sides are in "
                                 "opposite polarity back toward mono, so a "
                                 "mono fold-down (a club PA, a phone, a mono "
                                 "mastering check) still has a centre and a "
                                 "low end. Leave it on unless the reversal is "
                                 "deliberate: off, the pair passes through "
                                 "exactly as it arrives.");
    antiPhaseGuardButton.setLookAndFeel(&customLookAndFeel);
    antiPhaseGuardAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            audioProcessor.parameters, "anti_phase_guard", antiPhaseGuardButton);
    addAndMakeVisible(antiPhaseGuardButton);
    styleLabel(antiPhaseGuardLabel, "ANTI-PHASE", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    addAndMakeVisible(antiPhaseGuardLabel);

    // ---------------------------------------------------------------
    //  PARAMETERS - the parameter sheet's only entry point, in the fourth cell
    //  of SETTINGS's second band.
    //
    //  The sheet is the other view of the plugin: every parameter, grouped as
    //  the processor declares it, for finding a control the panel has on a page
    //  the user is not looking at. It is built by foleys_gui_magic - the sheet's
    //  own header explains why the declarative tree is the right shape for a
    //  surface whose contents are the parameter tree itself.
    //
    //  The button is disabled rather than hidden when the module is absent (a
    //  pruned checkout, or the JUCE-only harness): a page whose controls shift
    //  about depending on which libraries were fetched is harder to read than
    //  one dead key, and the tooltip says which build this is.
    // ---------------------------------------------------------------
    parameterSheetButton.setLookAndFeel(&inlineLookAndFeel);
    // Keyed, because the caption is the string the key used to carry: it has to
    // follow the language table like the key's own text does (see the language
    // refresh in PluginEditor.cpp).
    styleLabel(parameterSheetLabel, xlat("PARAMETERS"), 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    addAndMakeVisible(parameterSheetLabel);
    // The key says what it DOES, the caption above it says what it opens: the
    // plate used to repeat the caption, which on a grid of captioned cells read
    // as one cell labelled twice.
    parameterSheetButton.setButtonText(xlat("OPEN"));
    parameterSheetButton.setColour(juce::TextButton::buttonColourId, paletteFor(false).raised);
    parameterSheetButton.setColour(juce::TextButton::textColourOffId, paletteFor(false).text);
    parameterSheetButton.setColour(juce::TextButton::buttonOnColourId,
                                   paletteFor(false).raised.darker(0.15f));
    parameterSheetButton.setEnabled(j37panel::ParameterSheet::available);
    setTip(parameterSheetButton,
           j37panel::ParameterSheet::available
               ? "PARAMETERS - opens the sheet: every parameter the plugin "
                 "exposes, grouped by the processor's own parameter tree, in one "
                 "scrollable list. The panel shows modular rack cards and focused "
                 "editors for playing the machine; the sheet is for finding a "
                 "control by name, and every row is a live attachment rather "
                 "than a copy of the value. Escape or CLOSE returns to the panel."
               : "PARAMETERS - this build has no parameter sheet: the "
                 "foleys_gui_magic dependency was not fetched, so the sheet was "
                 "compiled out.");
    parameterSheetButton.onClick = [this] { toggleParameterSheet(); };
    addAndMakeVisible(parameterSheetButton);

    // ---------------------------------------------------------------
    //  GUIDE - opens the guide sheet: the signal path diagram and the four
    //  help scenes. It belongs to the HEADER, beside the title, and the
    //  placement lives in placeHeader(): the sheet is documentation about the
    //  machine rather than one of its preferences, and a page of settings is
    //  not where a reader looks for the manual. Always present: every image is
    //  optional and the sheet falls back to captions when an asset is absent.
    // ---------------------------------------------------------------
    guideButton.setLookAndFeel(&customLookAndFeel);
    guideButton.setButtonText(xlat("GUIDE"));
    setTip(guideButton, "GUIDE - opens the guide sheet: the signal path diagram, "
                        "A/B comparison, the preset workflow and loading a model or "
                        "impulse response. Escape or CLOSE returns to the panel.");
    guideButton.onClick = [this] { toggleHelpSheet(); };
    addAndMakeVisible(guideButton);

    styleLabel(reducedMotionLabel, xlat("REDUCED MOTION"), 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    addAndMakeVisible(reducedMotionLabel);
    reducedMotionButton.setLookAndFeel(&customLookAndFeel);
    reducedMotionButton.setToggleState(j37panel::activeReducedMotion, juce::dontSendNotification);
    setTip(reducedMotionButton, "REDUCED MOTION - freezes decorative UI animation while "
                                "keeping audio meters and transport status live.");
    reducedMotionButton.onClick = [this] {
        j37panel::activeReducedMotion = reducedMotionButton.getToggleState();
        j37panel::rememberReducedMotion(j37panel::activeReducedMotion);
        repaint();
    };
    addAndMakeVisible(reducedMotionButton);

    // ---------------------------------------------------------------
    //  UI SCALE - the panel's working size, in SETTINGS's second band.
    //
    //  Six stops rather than a slider: the layout has a real floor (the six deck
    //  bands need 780 px) and a real ceiling (1500 x 1180), and a continuous control
    //  would spend most of its travel in sizes the host cannot show. Every stop is
    //  remembered, and so is a manually dragged window size: a host that tears the
    //  editor down and builds it again comes back at the size the user last left it at.
    // ---------------------------------------------------------------
    for (std::size_t i = 0; i < j37panel::uiScaleStops.size(); ++i)
        uiScaleBox.addItem (juce::String (j37panel::uiScaleStops[i]) + " %",
                            static_cast<int> (i) + 1);

    {
        const auto selected = std::find (j37panel::uiScaleStops.begin(),
                                         j37panel::uiScaleStops.end(), uiScalePercent);
        const auto selectedIndex = selected != j37panel::uiScaleStops.end()
                                       ? static_cast<int> (std::distance (
                                             j37panel::uiScaleStops.begin(), selected))
                                       : 2;
        uiScaleBox.setSelectedId (selectedIndex + 1, juce::dontSendNotification);
    }

    uiScaleBox.setLookAndFeel (&customLookAndFeel);
    setTip (uiScaleBox, "UI SCALE - the panel's working size. The layout is "
                        "responsive, so a stop makes the controls and their captions "
                        "larger (or smaller) without changing the sound or the "
                        "session. The chosen stop and the window's last size are both "
                        "remembered for this machine; a manual resize survives closing "
                        "and reopening the editor, and a display that cannot fit it "
                        "brings the window back to the largest size it can actually "
                        "show. 75 % is the compact stop, 125 % the roomy one.");
    uiScaleBox.onChange = [this] {
        const auto index = uiScaleBox.getSelectedId() - 1;
        if (index >= 0 && index < static_cast<int> (j37panel::uiScaleStops.size()))
            applyUiScale (j37panel::uiScaleStops[static_cast<std::size_t> (index)]);
    };
    styleLabel (uiScaleLabel, "UI SCALE", 9.0f, paletteFor (false).secondary, true,
                juce::Justification::left);
    addAndMakeVisible (uiScaleLabel);
    addAndMakeVisible (uiScaleBox);

    // ---------------------------------------------------------------
    //  BACKEND - which renderer draws the panel's transport, in SETTINGS's
    //  first band beside OVERSAMPLING and USER THEME.
    //
    //  The header already names the renderer that is RUNNING; this is the only
    //  place the user can say what it should run. The list includes every
    //  backend this build can honour and omits unavailable adapters.
    //
    //  The choice is stored in the editor's preferences file rather than in a
    //  parameter: it describes the machine's renderer, not the sound, so a
    //  session opened on another computer must not carry it - and it must
    //  survive the host closing and re-creating the editor.
    // ---------------------------------------------------------------
    for (const auto backend : j37::render::allBackends) {
        if (backend != j37::render::Backend::autoDetect
            && ! j37::render::isBackendSelectable (backend))
            continue;

        backendBox.addItem (j37::render::backendName (backend),
                            j37::render::backendChoiceId (backend));
    }

    renderBackendChoice = j37panel::rememberedRenderBackend();
    backendBox.setSelectedId (j37::render::backendChoiceId (renderBackendChoice),
                              juce::dontSendNotification);
    backendBox.setLookAndFeel(&customLookAndFeel);
    setTip(backendBox, "BACKEND - which renderer draws the panel's 3D transport. "
                       "AUTO runs the renderer this build was configured for. "
                       "Other available renderers are listed here; CPU uses JUCE's "
                       "software painter and can help when a graphics driver, remote "
                       "session or VM has problems. The choice is remembered for "
                       "this machine, not saved in the session.");
    backendBox.onChange = [this] {
        const auto chosen = j37::render::backendFromChoiceId (backendBox.getSelectedId());
        j37panel::rememberRenderBackend(chosen);
        applyRenderBackend(chosen);
    };
    styleLabel(backendLabel, "BACKEND", 9.0f, paletteFor(false).secondary, true,
               juce::Justification::left);
    addAndMakeVisible(backendLabel);
    addAndMakeVisible(backendBox);

    // The caption follows the choice that will actually run, not the wish: a
    // stored OPENGL on a build whose scene has no GL path reads BACKEND CPU, the
    // same answer setUpOpenGlRendering() acts on.
    rendererLabel.setText(j37::render::backendCaption(renderBackendChoice),
                          juce::dontSendNotification);
}

void FirstAudioProcessorEditor::toggleParameterSheet() {
    if (!j37panel::ParameterSheet::available)
        return;

    // Built on first use and kept: creating 147 parameter attachments is a
    // message-thread job worth doing once, not on every open.
    if (parameterSheet == nullptr) {
        parameterSheet = std::make_unique<j37panel::ParameterSheet>(
            audioProcessor, paletteForTheme(themeChoice));
        addAndMakeVisible(*parameterSheet);
    }

    if (parameterSheet->isOpen()) {
        parameterSheet->close();
        return;
    }

    // Covers the whole editor, including the tab bar it was opened from: the
    // sheet is a different view of the plugin, not a fourth band on SETTINGS.
    parameterSheet->setBounds(getLocalBounds());
    parameterSheet->toFront(true);
    parameterSheet->open();
}

void FirstAudioProcessorEditor::toggleHelpSheet() {
    if (helpSheet == nullptr) {
        helpSheet = std::make_unique<j37panel::HelpSheet>(paletteForTheme(themeChoice));
        //  addChildComponent, NOT addAndMakeVisible: the sheet's own open() is what
        //  makes it visible, and it is the only thing that also gives it the editor's
        //  bounds. Adding it visible made the isOpen() test below fire immediately -
        //  the first press of GUIDE built the sheet and closed it again, so the sheet
        //  only ever appeared on a second press (or not at all after a theme change,
        //  which rebuilds it).
        addChildComponent(*helpSheet);
    }

    if (helpSheet->isOpen()) {
        helpSheet->close();
        return;
    }

    helpSheet->setBounds(getLocalBounds());
    helpSheet->toFront(true);
    helpSheet->open();
}

void FirstAudioProcessorEditor::togglePresetBrowser() {
    closeV4ModulePresetPopover();
    closeDicePopover();
    if (presetBrowserOverlay == nullptr) {
        mibox::ui::PresetBrowserOverlay::Callbacks cb;
        cb.onPickFactory = [this](int index) {
            audioProcessor.applyFactoryPreset(index);
            invalidateTransientSelectionState();
            lastShownUserPreset.clear();
            updateWorkflowButtons();
            refreshV4PresetPillCaption();
            syncV4RackFromProcessor();
            updateV4SelectionWidgets();
            syncV4ActiveControlsFromApvts();
            if (v4SelectedIsEq() && v4SelectedIndex >= 0
                && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
                loadV4EqFromApvts (v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance);
            refreshV4ModuleVisualStage();
            if (presetBrowserOverlay != nullptr)
                presetBrowserOverlay->setVisible(false);
        };
        cb.onPickUser = [this](const juce::String &name) {
            if (audioProcessor.applyUserPreset(name)) {
                invalidateTransientSelectionState();
                lastShownUserPreset = name;
                updateWorkflowButtons();
                refreshV4PresetPillCaption();
                syncV4RackFromProcessor();
                updateV4SelectionWidgets();
                syncV4ActiveControlsFromApvts();
                if (v4SelectedIsEq() && v4SelectedIndex >= 0
                    && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
                    loadV4EqFromApvts (v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance);
                refreshV4ModuleVisualStage();
                if (presetBrowserOverlay != nullptr)
                    presetBrowserOverlay->setVisible(false);
            }
        };
        cb.onSaveUser = [this] {
            if (savePresetWindow != nullptr) {
                savePresetWindow->exitModalState(0);
                savePresetWindow.reset();
            }
            auto *window = new juce::AlertWindow(
                xlat("Save user preset"), xlat("Name this machine state:"),
                juce::MessageBoxIconType::NoIcon);
            window->addTextEditor("preset_name", audioProcessor.getCurrentPresetName(), xlat("Name:"));
            window->addButton(xlat("Save"), 1, juce::KeyPress(juce::KeyPress::returnKey));
            window->addButton(xlat("Cancel"), 0, juce::KeyPress(juce::KeyPress::escapeKey));
            savePresetWindow.reset(window);

            window->enterModalState(
                true, juce::ModalCallbackFunction::create([this, window](int result) {
                    if (savePresetWindow.get() != window)
                        return;
                    const auto chosen = window->getTextEditorContents("preset_name");
                    savePresetWindow.reset();
                    if (result == 1 && chosen.trim().isNotEmpty()) {
                        if (audioProcessor.saveUserPreset(chosen)) {
                            refreshV4PresetPillCaption();
                            if (presetBrowserOverlay != nullptr)
                                presetBrowserOverlay->refresh();
                        }
                    }
                }),
                false);
        };
        cb.onDeleteUser = [this] {
            const auto name = audioProcessor.getCurrentPresetName();
            if (name.isNotEmpty() && audioProcessor.deleteUserPreset(name)) {
                refreshV4PresetPillCaption();
                if (presetBrowserOverlay != nullptr)
                    presetBrowserOverlay->refresh();
            }
        };
        cb.onRandomise = [this] { randomiseAllParameters(); };
        cb.onClose = [this] {
            if (presetBrowserOverlay != nullptr)
                presetBrowserOverlay->setVisible(false);
            if (v4PresetFocusReturn != nullptr)
            {
                v4PresetFocusReturn->grabKeyboardFocus();
                v4PresetFocusReturn = nullptr;
            }
        };
        presetBrowserOverlay =
            std::make_unique<mibox::ui::PresetBrowserOverlay>(audioProcessor, std::move(cb));
        presetBrowserOverlay->setLookAndFeel(&customLookAndFeel);
        addChildComponent(*presetBrowserOverlay);
    }

    if (presetBrowserOverlay->isVisible()) {
        presetBrowserOverlay->setVisible(false);
        if (v4PresetFocusReturn != nullptr)
        {
            v4PresetFocusReturn->grabKeyboardFocus();
            v4PresetFocusReturn = nullptr;
        }
        return;
    }

    v4PresetFocusReturn = &presetBrowserButton;
    presetBrowserOverlay->setDarkTheme(darkTheme);
    presetBrowserOverlay->refresh();
    presetBrowserOverlay->setBounds(getLocalBounds());
    presetBrowserOverlay->setVisible(true);
    presetBrowserOverlay->toFront(true);
    presetBrowserOverlay->focusSearch();
}

void FirstAudioProcessorEditor::setUpModelButtons() {
    // ---------------------------------------------------------------
    //  The neural model picker, on the MODELS tab beside the NEURAL knob.
    //  It has no parameter and no attachment: a model is data read from a file,
    //  not a value a session or a preset carries, so the two buttons drive the
    //  processor directly and the status label reports what the stage holds.
    // ---------------------------------------------------------------
    loadNeuralButton.setLookAndFeel(&inlineLookAndFeel);
    clearNeuralButton.setLookAndFeel(&inlineLookAndFeel);
    // "Currently black" (the user's screenshot of the model picker): these two
    // are TextButtons whose colours were never set, so the inline Look and
    // Feel's unstyled defaults ran - a near-black slab on every theme. They get
    // the SAME raised-face pill the workflow buttons carry, re-inked per theme
    // in applyTheme().
    loadNeuralButton.setColour(juce::TextButton::buttonColourId, paletteFor(false).raised);
    loadNeuralButton.setColour(juce::TextButton::textColourOffId, paletteFor(false).text);
    loadNeuralButton.setColour(juce::TextButton::buttonOnColourId,
                               paletteFor(false).raised.darker(0.15f));
    clearNeuralButton.setColour(juce::TextButton::buttonColourId, paletteFor(false).raised);
    clearNeuralButton.setColour(juce::TextButton::textColourOffId, paletteFor(false).text);
    clearNeuralButton.setColour(juce::TextButton::buttonOnColourId,
                                paletteFor(false).raised.darker(0.15f));
    setTip(loadNeuralButton, "LOAD MODEL - reads a neural model and installs it as "
                             "the plugin's optional learned nonlinearity. Both wire "
                             "formats are read: RTNeural's own JSON and the .nam files "
                             "NeuralAmpModeler writes - the LSTM, WaveNet, ConvNet, "
                             "Linear and Sequential architectures through the two "
                             "engines behind the stage. The network runs per channel, "
                             "after the tape stage. NEURAL sets how much of its "
                             "output reaches the signal, and a load that succeeds "
                             "opens NEURAL to full while it is still closed, so the "
                             "new model is heard at once. A file the stage refuses "
                             "leaves the previous model in place and says why on the "
                             "readout above these keys - hover it for the engine's "
                             "own sentence. The picker reopens in the folder the last "
                             "model came from. A .nam or JSON model can also be "
                             "dropped straight onto this key. Loading a model does "
                             "not change any other parameter and is not saved with "
                             "the session.");
    setTip(clearNeuralButton, "CLEAR - releases the loaded model, returning the NEURAL "
                              "stage to its transparent pass-through.");
    loadNeuralButton.onClick = [this] { loadNeuralModelFromFile(); };
    loadNeuralButton.acceptsFiles = [](const juce::StringArray& files) {
        if (files.size() != 1)
            return false;

        const auto file = juce::File(files[0]);
        return file.hasFileExtension("nam") || file.hasFileExtension("json")
            || file.hasFileExtension("rtn");
    };
    loadNeuralButton.onFileDropped = [this](const juce::File& file) {
        if (! neuralFileChooser.active)
            loadNeuralModelFile(file);
    };
    clearNeuralButton.onClick = [this] {
        // The processor clears its own model NAME with the model (see
        // clearNeuralModel), so the readout cannot name a stage that is empty.
        audioProcessor.clearNeuralModel();
        // A refusal belongs to the file that was refused, so clearing the stage
        // clears the reason with it: "NO MODEL" is the truth again afterwards.
        neuralStatusReason = {};
        neuralStatusDetail = {};
        refreshNeuralStatus();
    };
    addAndMakeVisible(loadNeuralButton);
    addAndMakeVisible(clearNeuralButton);

    styleLabel(neuralStatusLabel, "NO MODEL", 8.5f, paletteFor(false).secondary, false,
               juce::Justification::centred);
    //  The readout keeps its mouse events: it is a TooltipClient, and the
    //  engine's own sentence about a refused file is shown as its tooltip. What
    //  keeps it from ever eating a click on the key below is the layout - the
    //  caption line and the key line are separate rectangles in
    //  placeTabMembers(), five pixels apart - not a disabled hit test, which
    //  would also disable the tip.
    addAndMakeVisible(neuralStatusLabel);

    // ---------------------------------------------------------------
    //  The IR picker rides the MODELS page's member band, under the IR MIX
    //  knob it belongs to: LOAD IR / CLEAR IR / status, styled and tipped
    //  exactly like the model picker beside it. An IR is data read from a
    //  file for the same reason a model is - no parameter, no attachment.
    // ---------------------------------------------------------------
    loadIrButton.setLookAndFeel(&inlineLookAndFeel);
    clearIrButton.setLookAndFeel(&inlineLookAndFeel);
    loadIrButton.setColour(juce::TextButton::buttonColourId, paletteFor(false).raised);
    loadIrButton.setColour(juce::TextButton::textColourOffId, paletteFor(false).text);
    loadIrButton.setColour(juce::TextButton::buttonOnColourId,
                           paletteFor(false).raised.darker(0.15f));
    clearIrButton.setColour(juce::TextButton::buttonColourId, paletteFor(false).raised);
    clearIrButton.setColour(juce::TextButton::textColourOffId, paletteFor(false).text);
    clearIrButton.setColour(juce::TextButton::buttonOnColourId,
                            paletteFor(false).raised.darker(0.15f));
    setTip(loadIrButton, "LOAD IR - reads an impulse response (a WAV or AIFF "
                         "capture of a cabinet, a room or any other space) and "
                         "convolves the finished signal with it. IR MIX sets how "
                         "much of the convolved signal is blended in, and a load "
                         "that succeeds opens IR MIX to full while it is still "
                         "closed, so the capture is heard at once. The picker "
                         "reopens in the folder the last impulse response came "
                         "from. A WAV or AIFF can also be dropped straight onto "
                         "this key. Loading an IR does not change any other "
                         "parameter and is not saved with the session.");
    setTip(clearIrButton, "CLEAR IR - releases the loaded impulse response, "
                          "returning the IR stage to its transparent "
                          "pass-through.");
    loadIrButton.onClick = [this] { loadIrFromFile(); };
    loadIrButton.acceptsFiles = [](const juce::StringArray& files) {
        if (files.size() != 1)
            return false;

        const auto file = juce::File(files[0]);
        return file.hasFileExtension("wav") || file.hasFileExtension("aif")
            || file.hasFileExtension("aiff");
    };
    loadIrButton.onFileDropped = [this](const juce::File& file) {
        if (! irFileChooser.active)
            loadIrFile(file);
    };
    clearIrButton.onClick = [this] {
        audioProcessor.clearIr();   // clears the processor's IR name with the stage
        irStatusReason = {};
        irStatusDetail = {};
        refreshIrStatus();
    };
    addAndMakeVisible(loadIrButton);
    addAndMakeVisible(clearIrButton);

    styleLabel(irStatusLabel, "NO IR", 8.5f, paletteFor(false).secondary, false,
               juce::Justification::centred);
    addAndMakeVisible(irStatusLabel);   // keeps its tooltip; see the note on the model readout

    // ---------------------------------------------------------------
    //  The VINYL page's noise-print picker, in the band under its three knobs.
    //  A print is the record's own SURFACE as a file - a WAV recording of a real
    //  pressing, which replaces the surface the stage synthesises - so the third
    //  file-fed picker is built here, beside the other two, and styled, tipped
    //  and wired the same way: a raise-face pill rather than a parameter, and a
    //  status readout that reports what the stage actually holds.
    // ---------------------------------------------------------------
    loadNoiseButton.setLookAndFeel(&inlineLookAndFeel);
    clearNoiseButton.setLookAndFeel(&inlineLookAndFeel);
    loadNoiseButton.setColour(juce::TextButton::buttonColourId, paletteFor(false).raised);
    loadNoiseButton.setColour(juce::TextButton::textColourOffId, paletteFor(false).text);
    loadNoiseButton.setColour(juce::TextButton::buttonOnColourId,
                              paletteFor(false).raised.darker(0.15f));
    clearNoiseButton.setColour(juce::TextButton::buttonColourId, paletteFor(false).raised);
    clearNoiseButton.setColour(juce::TextButton::textColourOffId, paletteFor(false).text);
    clearNoiseButton.setColour(juce::TextButton::buttonOnColourId,
                               paletteFor(false).raised.darker(0.15f));
    setTip(loadNoiseButton, "LOAD PRINT - reads a WAV recording of a record's "
                            "surface - a noise print, in the sense a record "
                            "collector means it - and plays it as the VINYL "
                            "stage's surface. A loaded print REPLACES the "
                            "surface the stage synthesises, and the FAULTS "
                            "- CRACKLE, DUST, CLICKS, SCRATCH, WARP and "
                            "ELECTRICAL - keep working over it, because those "
                            "are the deck and the damage rather than the "
                            "surface. The file's own level is kept, so NOISE "
                            "and VINYL MIX are what set how much of it is in "
                            "the output; the decode runs on a background "
                            "thread and the audio thread never waits for it. "
                            "The picker reopens in the folder the last print "
                            "came from, a WAV can also be dropped straight onto "
                            "this key, and a print is not saved with the session.");
    setTip(clearNoiseButton, "CLEAR PRINT - releases the loaded print, and the "
                             "VINYL stage goes back to synthesising its own "
                             "surface.");
    loadNoiseButton.onClick = [this] { loadNoisePrintFromFile(); };
    loadNoiseButton.acceptsFiles = [](const juce::StringArray& files) {
        return files.size() == 1 && juce::File(files[0]).hasFileExtension("wav");
    };
    loadNoiseButton.onFileDropped = [this](const juce::File& file) {
        if (! noiseFileChooser.active)
            loadNoisePrintFile(file);
    };
    clearNoiseButton.onClick = [this] {
        audioProcessor.clearNoiseFile();
        // A refusal belongs to the file that was refused, so releasing the stage
        // releases the reason with it - the same rule the other two pickers
        // follow, and it is what makes "NO PRINT" the truth again afterwards.
        noiseStatusReason = {};
        refreshNoiseStatus();
    };
    addAndMakeVisible(loadNoiseButton);
    addAndMakeVisible(clearNoiseButton);

    styleLabel(noiseStatusLabel, "NO PRINT", 8.5f, paletteFor(false).secondary, false,
               juce::Justification::centred);
    addAndMakeVisible(noiseStatusLabel);   // see the note on the model readout
}

void FirstAudioProcessorEditor::setUpInlineLists() {
    // ---------------------------------------------------------------
    //  The remaining choice lists: the DI pad, the track layout and the two
    //  EQ orders. All four are lists rather than knobs because their values are
    //  discrete settings, not points on a scale - and all four use the IN-TAB
    //  look and feel, because that is what a list inside a tab is drawn with.
    // ---------------------------------------------------------------
    const auto setUpInlineList = [this](juce::Label &label, juce::ComboBox &box,
                                        const juce::String &caption, const juce::StringArray &items,
                                        const juce::String &tip) {
        styleLabel(label, caption, 9.0f, paletteFor(false).secondary, true,
                   juce::Justification::left);
        addAndMakeVisible(label);
        box.addItemList(items, 1);
        setTip(box, tip);
        // The flat field is painted by the inline Look and Feel, but the VALUE
        // is painted by juce::ComboBox's internal Label reading
        // ComboBox::textColourId - unstyled, that stayed the base LookAndFeel's
        // black on the dark panels, which is what made these lists unreadable.
        // applyTheme() re-inks it on every theme switch; this call is what makes
        // the very first paint legible.
        box.setColour(juce::ComboBox::textColourId, paletteFor(false).text);
        box.setLookAndFeel(&inlineLookAndFeel);
        addAndMakeVisible(box);
    };

    setUpInlineList(diPadLabel, diPadBox, "DI PAD",
                    juce::StringArray{"0 dB", "-10 dB", "-20 dB", "-30 dB"},
                    "The DI box's input pad, applied BEFORE its transformer. A pad "
                    "is a switch rather than a level trim because that is the "
                    "decision it makes: a hot source (an active synth, a boosted "
                    "pedal) can be plugged in without driving the box's own core "
                    "into saturation. 0 dB is no pad.");

    setUpInlineList(tracksLabel, tracksBox, "TRACKS", juce::StringArray{"2", "2+3", "3"},
                    "The machine's track layout, which is geometry rather than "
                    "taste. 2 is a stereo deck: two tracks each with half the "
                    "tape, the most low end per channel and no adjacent track to "
                    "leak from. 2+3 is a four-track deck used as two on tracks 2 "
                    "and 3: a whole track's worth of tape between the channels, "
                    "so the widest spacing and the least crosstalk. 3 is a "
                    "three-track deck: narrower tracks, so less low end and a "
                    "higher noise floor for the same tape, with the most bleed "
                    "between the heads.");


    diPadAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "di_pad", diPadBox);
    tracksAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "tracks", tracksBox);

    riderAutoLabel.setText("AUTO RIDE", juce::dontSendNotification);
    riderAutoLabel.setFont(j37panel::panelFont(9.5f, juce::Font::bold));
    riderAutoLabel.setColour(juce::Label::textColourId, paletteFor(false).secondary);
    riderAutoLabel.setJustificationType(juce::Justification::centredLeft);
    riderAutoLabel.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(riderAutoLabel);

    riderAutoButton.setButtonText("AUTO RIDE");
    riderAutoButton.setClickingTogglesState(true);
    riderAutoButton.getProperties().set("mibox_capsule_toggle", true);
    riderAutoButton.setLookAndFeel(&customLookAndFeel);
    riderAutoButton.onClick = [this] { resized(); repaint(); };
    setTip(riderAutoButton, parameterTooltipText("rider_auto"));
    addAndMakeVisible(riderAutoButton);
    riderAutoAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "rider_auto", riderAutoButton);

    setUpInlineList(riderModeLabel, riderModeBox, "MEASURE",
                    juce::StringArray{"RMS", "LUFS", "Peak", "VU"},
                    parameterTooltipText("rider_mode"));
    riderModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "rider_mode", riderModeBox);

    setUpInlineList(limiterModeLabel, limiterModeBox, "MODE",
                    juce::StringArray{"Transparent", "Punch", "True Peak"},
                    parameterTooltipText("limiter_mode"));
    limiterModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "limiter_mode", limiterModeBox);

    clipperSoftLabel.setFont(j37panel::panelFont(9.5f, juce::Font::bold));
    clipperSoftLabel.setColour(juce::Label::textColourId, paletteFor(false).secondary);
    clipperSoftLabel.setJustificationType(juce::Justification::centredLeft);
    clipperSoftLabel.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(clipperSoftLabel);

    clipperSoftButton.setButtonText("SOFT MODE");
    clipperSoftButton.setClickingTogglesState(true);
    clipperSoftButton.getProperties().set("mibox_capsule_toggle", true);
    clipperSoftButton.setLookAndFeel(&customLookAndFeel);
    clipperSoftButton.onClick = [this] { resized(); repaint(); };
    setTip(clipperSoftButton, parameterTooltipText("clipper_soft_mode"));
    addAndMakeVisible(clipperSoftButton);
    clipperSoftAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "clipper_soft_mode", clipperSoftButton);

    setUpInlineList(clipperCurveLabel, clipperCurveBox, "CURVE",
                    juce::StringArray{"Tanh", "Cubic", "Arctan", "Quintic"},
                    parameterTooltipText("clipper_curve"));
    clipperCurveAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "clipper_curve", clipperCurveBox);

    setUpInlineList(antiResModeLabel, antiResModeBox, "MODE",
                    juce::StringArray{"Soft", "Hard"},
                    parameterTooltipText("anti_res_mode"));
    antiResModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "anti_res_mode", antiResModeBox);

    antiResDeltaLabel.setFont(j37panel::panelFont(9.5f, juce::Font::bold));
    antiResDeltaLabel.setColour(juce::Label::textColourId, paletteFor(false).secondary);
    antiResDeltaLabel.setJustificationType(juce::Justification::centredLeft);
    antiResDeltaLabel.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(antiResDeltaLabel);

    antiResDeltaButton.setButtonText("DELTA");
    antiResDeltaButton.setClickingTogglesState(true);
    antiResDeltaButton.getProperties().set("mibox_capsule_toggle", true);
    antiResDeltaButton.setLookAndFeel(&customLookAndFeel);
    antiResDeltaButton.onClick = [this] {
        if (v4ModuleVisualStage != nullptr && v4ModuleVisualStage->isVisible())
            refreshV4ModuleVisualStage();
        repaint();
    };
    setTip(antiResDeltaButton, parameterTooltipText("anti_res_delta"));
    addAndMakeVisible(antiResDeltaButton);
    antiResDeltaAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "anti_res_delta", antiResDeltaButton);

    setUpInlineList(gateModeLabel, gateModeBox, "MODE",
                    juce::StringArray{"Gate", "Expander", "Duck"},
                    parameterTooltipText("gate_mode"));
    gateModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "gate_mode", gateModeBox);

    gateFlipLabel.setFont(j37panel::panelFont(9.5f, juce::Font::bold));
    gateFlipLabel.setColour(juce::Label::textColourId, paletteFor(false).secondary);
    gateFlipLabel.setJustificationType(juce::Justification::centredLeft);
    gateFlipLabel.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(gateFlipLabel);

    gateFlipButton.setButtonText("FLIP");
    gateFlipButton.setClickingTogglesState(true);
    gateFlipButton.getProperties().set("mibox_capsule_toggle", true);
    gateFlipButton.setLookAndFeel(&customLookAndFeel);
    gateFlipButton.onClick = [this] {
        if (v4ModuleVisualStage != nullptr && v4ModuleVisualStage->isVisible())
            refreshV4ModuleVisualStage();
        repaint();
    };
    setTip(gateFlipButton, parameterTooltipText("gate_flip"));
    addAndMakeVisible(gateFlipButton);
    gateFlipAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.parameters, "gate_flip", gateFlipButton);

    auto initCapsuleToggle = [this] (juce::ToggleButton& btn, const char* text, const char* paramId)
    {
        btn.setButtonText (juce::String::fromUTF8 (text));
        btn.setClickingTogglesState (true);
        btn.getProperties().set ("mibox_capsule_toggle", true);
        btn.setLookAndFeel (&customLookAndFeel);
        btn.onClick = [this] {
            if (v4ModuleVisualStage != nullptr && v4ModuleVisualStage->isVisible())
                refreshV4ModuleVisualStage();
            repaint();
        };
        setTip (btn, parameterTooltipText (paramId));
        addAndMakeVisible (btn);
    };

    setUpInlineList (utilMsModeLabel, utilMsModeBox, "M/S MODE",
                     juce::StringArray { "Normal", "L/R -> M/S", "M/S -> L/R" },
                     parameterTooltipText ("util_ms_mode"));
    utilMsModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.parameters, "util_ms_mode", utilMsModeBox);

    initCapsuleToggle (utilInvertLButton, "\xc3\x98 L", "util_invert_l");
    utilInvertLAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "util_invert_l", utilInvertLButton);
    initCapsuleToggle (utilInvertRButton, "\xc3\x98 R", "util_invert_r");
    utilInvertRAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "util_invert_r", utilInvertRButton);
    initCapsuleToggle (utilMonoButton, "MONO", "util_mono");
    utilMonoAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "util_mono", utilMonoButton);
    initCapsuleToggle (utilSwapLrButton, "SWAP", "util_swap_lr");
    utilSwapLrAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "util_swap_lr", utilSwapLrButton);
    initCapsuleToggle (utilDcBlockButton, "DC", "util_dc_block");
    utilDcBlockAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "util_dc_block", utilDcBlockButton);

    stereoMultibandLabel.setFont (j37panel::panelFont (9.5f, juce::Font::bold));
    stereoMultibandLabel.setColour (juce::Label::textColourId, paletteFor (false).secondary);
    stereoMultibandLabel.setJustificationType (juce::Justification::centredLeft);
    stereoMultibandLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (stereoMultibandLabel);
    initCapsuleToggle (stereoMultibandButton, "MULTIBAND", "stereo_multiband");
    stereoMultibandAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "stereo_multiband", stereoMultibandButton);

    ditherOnLabel.setText (xlat ("DITHER"), juce::dontSendNotification);
    ditherOnLabel.setFont (j37panel::panelFont (9.5f, juce::Font::bold));
    ditherOnLabel.setColour (juce::Label::textColourId, paletteFor (false).secondary);
    ditherOnLabel.setJustificationType (juce::Justification::centredLeft);
    ditherOnLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (ditherOnLabel);
    initCapsuleToggle (ditherOnButton, "", "dither_on");
    ditherOnAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "dither_on", ditherOnButton);

    setUpInlineList (ditherBitsLabel, ditherBitsBox, "BITS",
                     juce::StringArray { "16-bit", "24-bit" },
                     parameterTooltipText ("dither_bits"));
    ditherBitsAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.parameters, "dither_bits", ditherBitsBox);

    setUpInlineList (ditherShapingLabel, ditherShapingBox, "SHAPING",
                     juce::StringArray { "None", "TPDF", "HP-TPDF", "Lipshitz", "F-Weighted" },
                     parameterTooltipText ("dither_shaping"));
    ditherShapingAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.parameters, "dither_shaping", ditherShapingBox);

    auto initAuxToggle = [this, &initCapsuleToggle] (juce::Label& lbl, juce::ToggleButton& btn,
                                                     const char* caption, const char* id,
                                                     std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>& att)
    {
        lbl.setText (caption, juce::dontSendNotification);
        lbl.setFont (j37panel::panelFont (9.5f, juce::Font::bold));
        lbl.setColour (juce::Label::textColourId, paletteFor (false).secondary);
        lbl.setJustificationType (juce::Justification::centredLeft);
        lbl.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (lbl);
        initCapsuleToggle (btn, caption, id);
        att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
            audioProcessor.parameters, id, btn);
    };
    initAuxToggle (dehumAdaptiveLabel, dehumAdaptiveButton, "ADAPT", "dehum_adaptive", dehumAdaptiveAttachment);
    initAuxToggle (dehumDeltaLabel, dehumDeltaButton, "DELTA", "dehum_delta", dehumDeltaAttachment);
    initAuxToggle (denoiseLearnLabel, denoiseLearnButton, "LEARN", "denoise_learn", denoiseLearnAttachment);
    initAuxToggle (denoiseAdaptiveLabel, denoiseAdaptiveButton, "ADAPT", "denoise_adaptive", denoiseAdaptiveAttachment);
    initAuxToggle (denoiseDeltaLabel, denoiseDeltaButton, "DELTA", "denoise_delta", denoiseDeltaAttachment);

    setUpInlineList (exciterOsLabel, exciterOsBox, "OS",
                     juce::StringArray { "1x", "2x", "4x" },
                     parameterTooltipText ("exciter_os"));
    exciterOsAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.parameters, "exciter_os", exciterOsBox);

    setUpInlineList (unmaskScSourceLabel, unmaskScSourceBox, "SOURCE",
                     juce::StringArray { "Ext SC", "Self" },
                     parameterTooltipText ("unmask_sc_source"));
    unmaskScSourceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.parameters, "unmask_sc_source", unmaskScSourceBox);
    initAuxToggle (unmaskDeltaLabel, unmaskDeltaButton, "DELTA", "unmask_delta", unmaskDeltaAttachment);

    setUpInlineList (voicesDoublerVoicesLabel, voicesDoublerVoicesBox, "VOICES",
                     juce::StringArray { "2 Voices", "4 Voices" },
                     parameterTooltipText ("voices_doubler_voices"));
    voicesDoublerVoicesAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.parameters, "voices_doubler_voices", voicesDoublerVoicesBox);

    setUpInlineList (voicesHarmModeLabel, voicesHarmModeBox, "MODE",
                     juce::StringArray { "Diatonic", "Manual", "MIDI" },
                     parameterTooltipText ("voices_harm_mode"));
    voicesHarmModeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.parameters, "voices_harm_mode", voicesHarmModeBox);

    initAuxToggle (spectralFreezeLabel, spectralFreezeButton, "FREEZE", "spectral_freeze", spectralFreezeAttachment);

    setUpInlineList (autoEqTargetLabel, autoEqTargetBox, "TARGET",
                     juce::StringArray { "Reference", "Pink", "Brown", "White", "Blue", "Orange", "Green", "Gray" },
                     parameterTooltipText ("autoeq_target"));
    autoEqTargetAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.parameters, "autoeq_target", autoEqTargetBox);

    autoEqLearnButton.setClickingTogglesState (true);
    autoEqLearnButton.setButtonText (xlat ("LEARN REF"));
    autoEqLearnButton.setTooltip (xlat (parameterTooltipText ("autoeq_learn")));
    autoEqLearnButton.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (autoEqLearnButton);
    autoEqLearnAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.parameters, "autoeq_learn", autoEqLearnButton);

    autoEqLoadRefButton.setButtonText (xlat ("LOAD REF"));
    autoEqLoadRefButton.setTooltip (xlat ("Load an audio reference track (WAV, AIFF, FLAC, MP3, OGG) to match."));
    autoEqLoadRefButton.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (autoEqLoadRefButton);
    autoEqLoadRefButton.onClick = [this] { loadAutoEqRefFromFile(); };

    autoEqClearRefButton.setButtonText (xlat ("CLEAR"));
    autoEqClearRefButton.setTooltip (xlat ("Clear the loaded or learned AutoEQ reference curve."));
    autoEqClearRefButton.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (autoEqClearRefButton);
    autoEqClearRefButton.onClick = [this]
    {
        audioProcessor.clearAutoEqReference();
        refreshV4ModuleVisualStage();
    };

    //  The four corner switches. The corner knobs already bypass themselves at
    //  the ends of their travel, but that is a fallback rather than a control:
    //  a user who wants the equaliser's high-pass gone has to find the knob's
    //  end stop, and then cannot tell the filter from one sitting at its
    //  bypass. These are explicit answers, and they are pill switches
    //  because they are state, like the mode button.
}


void FirstAudioProcessorEditor::setUpWorkflowButtons() {
    const auto workflowButtonSetup = [&](juce::TextButton &button, const juce::String &tip) {
        setTip(button, tip);
        button.setLookAndFeel(&customLookAndFeel);
        addAndMakeVisible(button);
    };

    workflowButtonSetup(presetBrowserButton, "Open the unified preset browser with categories, "
                                             "tags and instant search.");
    presetBrowserButton.onClick = [this] { togglePresetBrowser(); };

    workflowButtonSetup(copyBButton, "Store the current settings in slot B.");
    copyBButton.setComponentID("mibox.btn.copy_ab");
    workflowButtonSetup(compareButton, "Toggle between slots A and B to compare settings "
                                       "with identical level, bypass state and oversampling.");
    compareButton.setComponentID("mibox.btn.ab_toggle");
    workflowButtonSetup(undoButton, "Undo the last change (Ctrl+Z).");
    workflowButtonSetup(redoButton, "Redo an undone change (Ctrl+Shift+Z / Ctrl+Y).");

    copyBButton.onClick = [this] {
        audioProcessor.copyToCompareSlot (1 - audioProcessor.getActiveCompareSlot());
        updateWorkflowButtons();
    };
    compareButton.onClick = [this] {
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
    };
    undoButton.onClick = [this] { performEditorUndo(); };
    redoButton.onClick = [this] { performEditorRedo(); };

    addAndMakeVisible(tapeTypeBox);
    addAndMakeVisible(valveTypeBox);
    addAndMakeVisible(pentodeTypeBox);
    addAndMakeVisible(triodeTypeBox);
    addAndMakeVisible(transistorTypeBox);
    addAndMakeVisible(transformerTypeBox);
    addAndMakeVisible(digitalTypeBox);
    addAndMakeVisible(vinylTypeBox);
    addAndMakeVisible(vinylSpeedBox);
    addAndMakeVisible(speedBox);
    addAndMakeVisible(bypassButton);
    addAndMakeVisible(themeButton);
    tapeTypeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "tape_type", tapeTypeBox);
    valveTypeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "valve_type", valveTypeBox);
    pentodeTypeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "pentode_type", pentodeTypeBox);
    triodeTypeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "triode_type", triodeTypeBox);
    transistorTypeAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            audioProcessor.parameters, "transistor_type", transistorTypeBox);
    transformerTypeAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            audioProcessor.parameters, "transformer_type", transformerTypeBox);
    digitalTypeAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            audioProcessor.parameters, "digital_type", digitalTypeBox);
    vinylTypeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "vinyl_type", vinylTypeBox);
    vinylSpeedAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "vinyl_speed", vinylSpeedBox);
    speedAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.parameters, "speed", speedBox);
}

void FirstAudioProcessorEditor::setUpSceneAndMeters() {
    // The 3D transport goes in FIRST, so it is the bottom-most child. It is a
    // child component rather than part of this editor's own painting because it
    // needs a custom renderer and this editor's context is a component painter -
    // see Source/GUI/TapeScene.h. It sits in the strip resized() keeps clear of
    // every control, so nothing here can end up drawn on top of it.
    addAndMakeVisible(tapeScene);
    tapeScene.onBeginGesture = [this] (const juce::String& id) { v4BeginGesture (id); };
    tapeScene.onSetParam = [this] (const juce::String& id, float value)
    {
        v4SetApvtsDenorm (id, value);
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
        hw.transportMode = juce::jlimit (0, 2, static_cast<int> (std::lround (v4ReadApvtsDenorm ("transport", 1.0f))));
        hw.spindown = v4ReadApvtsDenorm ("spindown", 0.0f) >= 0.5f;
        hw.bypassed = audioProcessor.getChainState().isCoreBypassed (mibox::ModuleKind::tape);
        tapeScene.setTapeHardwareState (hw);
    };
    tapeScene.onToggleBypass = [this]
    {
        for (int i = 0; i < static_cast<int> (v4RackEntries.size()); ++i)
        {
            if (v4RackEntries[static_cast<std::size_t> (i)].entry.kind == mibox::ModuleKind::tape)
            {
                toggleV4BypassAt (i);
                break;
            }
        }
    };
    tapeScene.onEndGesture = [this] (const juce::String& id) { v4EndGesture (id); };
    tapeScene.onResetParam = [this] (const juce::String& id) { v4ResetApvtsToDefault (id); };
    tapeScene.onTransportSelect = [this] (int mode)
    {
        v4BeginGesture ("transport");
        v4SetApvtsDenorm ("transport", static_cast<float> (juce::jlimit (0, 2, mode)));
        v4EndGesture ("transport");
        repaint();
    };
    tapeScene.onSpindownHold = [this] (bool held)
    {
        v4BeginGesture ("spindown");
        v4SetApvtsDenorm ("spindown", held ? 1.0f : 0.0f);
        v4EndGesture ("spindown");
        repaint();
    };

    addAndMakeVisible(inputMeter);
    addAndMakeVisible(outputMeter);
    addAndMakeVisible(compressorMeterIn);
    addAndMakeVisible(compressorMeterOut);
    applyTheme();
}

void FirstAudioProcessorEditor::applyRenderBackend(j37::render::Backend backend) {
    renderBackendChoice = backend;
    rendererLabel.setText(j37::render::backendCaption(backend), juce::dontSendNotification);

    // TWO surfaces, two answers. The deck's renderer is the choice; the PANEL is
    // JUCE's own component painter and can be accelerated independently. Before
    // this split, choosing a native scene backend (or running a build configured
    // for one) left the whole 2D panel on the CPU because the panel followed the
    // deck. Only an explicit CPU choice now turns the panel's GL off.
    const auto running = j37::render::runningBackend(backend);
    const auto panelOnGpu = running != j37::render::Backend::cpu;
    const auto deckOnOpenGl = running == j37::render::Backend::openGL;

    // Whatever the user asked for wins: stop the startup retries, or they would
    // switch the accelerator back on seconds after the user chose CPU.
    openGLAttachAttemptsLeft = 0;
    nativeSceneAttachAttemptsLeft = 0;

    // The phone layout does not show the 3D deck. Keep its GPU surfaces detached
    // while narrow, then attach the selected renderer when the editor grows past
    // the phone breakpoint.
    if (j37panel::usesPhoneLayoutOnThisPlatform (getWidth(), getHeight())) {
        openGLContext.detach();
        tapeScene.setSceneEnabled(false);
        shutDownNativeScene();
        tapeScene.repaint();
        repaint();
        return;
    }

    if (panelOnGpu) {
        // The same context settings setUpOpenGlRendering() applies: a machine that
        // STARTED on CPU never ran that phase's block, and attaching a context
        // whose component painting is off would show a blank panel.
        juce::OpenGLPixelFormat pixelFormat;
        pixelFormat.multisamplingLevel = 4;
        openGLContext.setPixelFormat(pixelFormat);
        openGLContext.setMultisamplingEnabled(true);
        openGLContext.setComponentPaintingEnabled(true);
        openGLContext.setContinuousRepainting(false);
        openGLContext.setSwapInterval(j37panel::swapIntervalFor(true));
        openGLContext.attachTo(*this);
        // attachTo() returns void, so the documented way to find out whether the
        // context came up is to ask afterwards - and to keep the bounded retry
        // budget when the host has not created its peer yet.
        if (!openGLContext.isAttached())
            openGLAttachAttemptsLeft = 90;
    } else {
        openGLContext.detach();
    }

    // The scene owns a second context. A false scene detaches it and leaves the
    // component's own paint drawing the transport, so the strip is never empty.
    tapeScene.setSceneEnabled(deckOnOpenGl);

    // The native adapter gets the same treatment as that second context: it is
    // released for every choice that does not run through it (so switching to
    // CPU or OpenGL can never leave a second surface on the deck), and brought
    // up for the one that does.
    shutDownNativeScene();
    if (running != j37::render::Backend::cpu && !deckOnOpenGl) {
        setUpNativeScene();
        if (nativeRenderer == nullptr)
            nativeSceneAttachAttemptsLeft = 90;
    }

    tapeScene.repaint();
    repaint();
}

void FirstAudioProcessorEditor::setUpOpenGlRendering() {
    const auto running = j37::render::runningBackend(renderBackendChoice);
    nativeSceneAttachAttemptsLeft = 0;

    if (j37panel::usesPhoneLayoutOnThisPlatform (getWidth(), getHeight())) {
        tapeScene.setSceneEnabled(false);
        shutDownNativeScene();
        openGLContext.detach();
        openGLAttachAttemptsLeft = 0;
        renderSetupComplete = true;
        return;
    }

    // A native command renderer takes the deck's surface ONLY when its adapter
    // draws the full scene (hasNativeImplementation) - sokol does, so a SOKOL
    // build attaches it to tapeScene here. The others still implement
    // presentation only: attaching one would create a second surface over the
    // host UI and show nothing on it, so for those this stays a no-op and JUCE's
    // CPU painting keeps drawing the transport.
    if (running == j37::render::Backend::openGL)
        tapeScene.setSceneEnabled(true);
    else if (running != j37::render::Backend::cpu) {
        setUpNativeScene();
        if (nativeRenderer == nullptr)
            nativeSceneAttachAttemptsLeft = 90;
    } else {
        tapeScene.setSceneEnabled(false);
    }

    // The panel's context is NOT the deck's. A build configured for SOKOL can
    // still paint this window through JUCE's OpenGL component painter, and that
    // is the difference between "the deck has a fast path" and "the panel is
    // fully accelerated". The explicit CPU choice is the only one that refuses
    // it; on every other choice the attach is still best-effort and JUCE's
    // software painter takes over if the driver cannot create the context.
    if (running == j37::render::Backend::cpu) {
        renderSetupComplete = true;
        return;
    }

    juce::OpenGLPixelFormat pixelFormat;
    pixelFormat.multisamplingLevel = 4;
    openGLContext.setPixelFormat(pixelFormat);
    openGLContext.setMultisamplingEnabled(true);
    openGLContext.setComponentPaintingEnabled(true);
    openGLContext.setContinuousRepainting(false);
    openGLContext.setSwapInterval(j37panel::swapIntervalFor(true));
    openGLContext.attachTo(*this);
    openGLAttachAttemptsLeft = openGLContext.isAttached() ? 0 : 90;
    renderSetupComplete = true;
}

//==============================================================================
//  The native scene path
//
//  The adapter is attached to tapeScene rather than the editor: the deck's
//  bounds are the only region it draws, the rest of the panel keeps its normal
//  software paint, and a component with its own attached context is exactly the
//  arrangement TapeScene's own OpenGLContext already uses beside the editor's
//  panel context. The software transport stays UNDER it throughout - if the
//  adapter fails to come up, or its device is not ready, the flat deck is what
//  the user sees, with no blank rectangle.
//==============================================================================
j37::render::NativeRenderer::Config
FirstAudioProcessorEditor::nativeSceneConfig() const {
    j37::render::NativeRenderer::Config config;
    config.width = juce::jmax(1, tapeScene.getWidth());
    config.height = juce::jmax(1, tapeScene.getHeight());
    // Peer-local placement for the adapters that create a child surface; the
    // sokol adapter ignores it and attaches to tapeScene itself.
    config.positionX = tapeScene.getX();
    config.positionY = tapeScene.getY();
    // Display-locked: v-sync with the display's refresh, which is also what
    // G-Sync / FreeSync / Adaptive-Sync pace around (see AnimationTiming.h).
    config.vsyncInterval = j37panel::swapIntervalFor(true);
    return config;
}

void FirstAudioProcessorEditor::setUpNativeScene() {
    const auto running = j37::render::runningBackend(renderBackendChoice);

    // The capability probe is the whole gate. A backend whose adapter only
    // presents a cleared surface never reaches the deck's component, which is
    // what keeps PENDING entries harmless even when they are compiled in.
    if (!j37::render::hasNativeImplementation(running))
        return;

    // The phone layout intentionally has no 3D deck. Delay adapter creation
    // until the editor is wide enough to show it, avoiding an unused GPU surface.
    if (j37panel::usesPhoneLayoutOnThisPlatform (getWidth(), getHeight()))
        return;

    shutDownNativeScene();

    nativeRenderer = j37::render::createNativeRenderer(running);
    if (nativeRenderer == nullptr)
        return;

    if (!nativeRenderer->initialise(tapeScene, nativeSceneConfig())) {
        // The adapter left its reason in status(). Drop it and keep the
        // software transport - the same fallback the CPU backend draws.
        nativeRenderer.reset();
    }
}

void FirstAudioProcessorEditor::shutDownNativeScene() {
    if (nativeRenderer != nullptr) {
        // Two lines, because this is the one step that waits on another thread:
        // the adapter's shutdown detaches the context and the GL thread's
        // closing callback runs before it returns. If a report ever names this
        // phase and nothing after it, that wait is the one to look at.
        j37diag::shutdownWatchdog().phase("native scene: shutdown begin");
        nativeRenderer->shutdown();
        j37diag::shutdownWatchdog().phase("native scene: shutdown returned");
        nativeRenderer.reset();
    }
}

void FirstAudioProcessorEditor::submitNativeSceneFrame() {
    if (nativeRenderer == nullptr || !nativeRenderer->isPresentable())
        return;

    const auto width = tapeScene.getWidth();
    const auto height = tapeScene.getHeight();

    if (width <= 0 || height <= 0)
        return;

    // The frame is the adapter's whole view of the scene, but a palette or a
    // control bank can change what the uniforms MEAN without changing a byte of
    // them; the scene counts those writes so the adapter is told rather than
    // left to compare. Adapters that upload every block ignore the notice.
    const auto revision = tapeScene.uniformRevision();

    if (revision != lastSceneUniformRevision) {
        nativeRenderer->invalidateUniforms();
        lastSceneUniformRevision = revision;
    }

    // One call advances the deck's reels and lagged readouts and returns the
    // frame every backend draws from; submitSceneFrame validates it, hands the
    // adapter the copy and asks for the repaint that records it.
    const auto frame = tapeScene.advanceAndBuildFrame(width, height);
    j37::render::submitSceneFrame(*nativeRenderer, frame);
}

void FirstAudioProcessorEditor::finishConstruction() {
    // applyUiScaleToLabels() already ran right before the initial resized() in the
    // constructor so layoutV4Shell() can preserve the V4 titleLabel font.
    // The interface sounds are attached LAST, after every control they watch
    // exists AND after every existing onClick handler has been installed - so a
    // control's own handler is always the one that runs first and the sound
    // cannot replace it. See attachInterfaceSounds() for how each control's
    // voice is chosen.
    attachInterfaceSounds();

    startTimerHz(j37panel::editorTimerHz);
}

void FirstAudioProcessorEditor::setUpV4Shell() {
    v4DrawerBackdrop = std::make_unique<V4DrawerBackdrop>();
    v4DrawerBackdrop->onDismiss = [this] { toggleV4Drawer (0); };
    addChildComponent (*v4DrawerBackdrop);

    // 1. Floating drawer toggles in the Top Bar
    v4EngineButton.setButtonText (xlat ("ENGINE"));
    v4EngineButton.setClickingTogglesState (true);
    v4EngineButton.setLookAndFeel (&inlineLookAndFeel);
    v4EngineButton.onClick = [this] { toggleV4Drawer (1); };
    setTip (v4EngineButton,
            "Open the machine-wide Engine drawer (polarity, OSC ring, oversampling, dither, mode, guard, UI sounds).");
    addAndMakeVisible (v4EngineButton);

    v4AssistButton.setButtonText (xlat ("ASSIST"));
    v4AssistButton.setClickingTogglesState (true);
    v4AssistButton.setLookAndFeel (&inlineLookAndFeel);
    v4AssistButton.onClick = [this] { toggleV4Drawer (4); };
    setTip (v4AssistButton,
            "Open the Reference A/B and DSP Assistant drawer (loudness-matched reference monitor, audio capture, analyze, apply, undo).");
    addAndMakeVisible (v4AssistButton);

    auto initAssistBtn = [this] (juce::Button& b, const char* text, const char* tip)
    {
        b.setButtonText (xlat (text));
        b.setLookAndFeel (&inlineLookAndFeel);
        setTip (b, tip);
        addChildComponent (b);
    };
    auto initAssistLbl = [this] (juce::Label& l, const char* text, float size)
    {
        l.setText (xlat (text), juce::dontSendNotification);
        l.setFont (j37panel::panelFont (size, juce::Font::bold));
        l.setColour (juce::Label::textColourId, paletteFor (false).secondary);
        l.setInterceptsMouseClicks (false, false);
        addChildComponent (l);
    };

    initAssistLbl (refSectionLabel, "REFERENCE A/B", 10.5f);
    initAssistBtn (refLoadButton, "LOAD REF", "Load an audio reference track (WAV, AIFF, FLAC, MP3, OGG) off-thread.");
    refListenButton.setClickingTogglesState (true);
    initAssistBtn (refListenButton, "LISTEN REF", "Click-free 10 ms crossfade to the loaded reference track.");
    refMatchButton.setClickingTogglesState (true);
    refMatchButton.setToggleState (audioProcessor.isReferenceLoudnessMatch(), juce::dontSendNotification);
    initAssistBtn (refMatchButton, "LUFS MATCH", "Auto-matches reference loudness to the live output LUFS.");
    initAssistBtn (refRewindButton, "REWIND", "Rewind the reference track cursor to the start.");
    initAssistBtn (refClearButton, "CLEAR", "Unload the active reference track.");
    initAssistLbl (refStatusLabel, "NO REF LOADED", 9.5f);

    refLoadButton.onClick = [this]
    {
        referenceFileChooser = std::make_unique<juce::FileChooser> (
            xlat ("Select Reference Track"), juce::File {}, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        referenceFileChooser->launchAsync (chooserFlags, [this] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file.existsAsFile() && audioProcessor.loadReferenceFile (file))
                refStatusLabel.setText (audioProcessor.getReferenceFileName() + " ("
                                            + juce::String (audioProcessor.getReferenceTrackLufs(), 1) + " LUFS)",
                                        juce::dontSendNotification);
        });
    };
    refListenButton.onClick = [this]
    {
        audioProcessor.setReferenceListen (refListenButton.getToggleState());
    };
    refMatchButton.onClick = [this]
    {
        audioProcessor.setReferenceLoudnessMatch (refMatchButton.getToggleState());
    };
    refRewindButton.onClick = [this] { audioProcessor.rewindReferenceTrack(); };
    refClearButton.onClick = [this]
    {
        audioProcessor.clearReferenceTrack();
        refListenButton.setToggleState (false, juce::dontSendNotification);
        refStatusLabel.setText (xlat ("NO REF LOADED"), juce::dontSendNotification);
    };

    initAssistLbl (assistSectionLabel, "DSP ASSISTANT", 10.5f);
    initAssistLbl (assistProfileLabel, "PROFILE", 9.5f);
    assistProfileBox.addItemList (juce::StringArray { "Vocal", "Instrument", "Mastering" }, 1);
    assistProfileBox.setLookAndFeel (&inlineLookAndFeel);
    assistProfileBox.setSelectedItemIndex (2, juce::dontSendNotification);
    setTip (assistProfileBox, "Target rule profile for the off-thread DSP Assistant analyzer.");
    addChildComponent (assistProfileBox);

    assistCaptureButton.setClickingTogglesState (true);
    initAssistBtn (assistCaptureButton, "CAPTURE", "Capture up to 6 s of live audio into a lock-free ring for analysis.");
    initAssistBtn (assistAnalyzeButton, "ANALYZE", "Run off-thread BS.1770 + spectral analysis and propose bounded parameter tweaks.");
    initAssistBtn (assistApplyButton, "APPLY", "Apply the proposed bounded parameter changes to APVTS.");
    initAssistBtn (assistUndoButton, "UNDO", "Undo the last DSP Assistant apply step.");
    assistApplyButton.setEnabled (false);
    assistUndoButton.setEnabled (false);

    assistReportLabel.setText (xlat ("Capture audio and press ANALYZE."), juce::dontSendNotification);
    assistReportLabel.setFont (j37panel::numericFont (10.0f, juce::Font::plain));
    assistReportLabel.setColour (juce::Label::textColourId, paletteFor (false).text);
    assistReportLabel.setJustificationType (juce::Justification::topLeft);
    assistReportLabel.setInterceptsMouseClicks (false, false);
    addChildComponent (assistReportLabel);

    assistCaptureButton.onClick = [this]
    {
        if (assistCaptureButton.getToggleState())
        {
            audioProcessor.resetAssistantCapture();
            audioProcessor.setAssistantCapturing (true);
            assistReportLabel.setText (xlat ("Capturing live audio..."), juce::dontSendNotification);
        }
        else
        {
            audioProcessor.setAssistantCapturing (false);
            assistReportLabel.setText (
                juce::String (audioProcessor.getAssistantCapturedSeconds(), 1) + " s captured.",
                juce::dontSendNotification);
        }
    };
    assistAnalyzeButton.onClick = [this]
    {
        assistCaptureButton.setToggleState (false, juce::dontSendNotification);
        const int idx = juce::jlimit (0, 2, assistProfileBox.getSelectedItemIndex());
        const auto profile = static_cast<mibox::AssistantProfile> (idx);
        lastAssistantSuggestion = audioProcessor.analyzeCapturedAudio (profile);
        hasAssistantSuggestion = ! lastAssistantSuggestion.deltas.empty();
        assistApplyButton.setEnabled (hasAssistantSuggestion);
        assistReportLabel.setText (juce::String (lastAssistantSuggestion.formatDiff()),
                                   juce::dontSendNotification);
    };
    assistApplyButton.onClick = [this]
    {
        if (hasAssistantSuggestion && audioProcessor.applyAssistantSuggestion (lastAssistantSuggestion))
            assistUndoButton.setEnabled (audioProcessor.canUndoAssistant());
    };
    assistUndoButton.onClick = [this]
    {
        if (audioProcessor.undoAssistantSuggestion())
            assistUndoButton.setEnabled (audioProcessor.canUndoAssistant());
    };

    v4SettingsButton.setButtonText (xlat ("SETTINGS"));
    v4SettingsButton.setTitle ("Settings");
    v4SettingsButton.setComponentID ("mibox.btn.settings");
    v4SettingsButton.setClickingTogglesState (true);
    v4SettingsButton.setLookAndFeel (&inlineLookAndFeel);
    v4SettingsButton.onClick = [this] { toggleV4Drawer (2); };
    setTip (v4SettingsButton,
            "Open interface preferences (theme, custom colours, language, UI scale, parameters sheet, guide).");
    addAndMakeVisible (v4SettingsButton);

    presetBrowserButton.setComponentID ("mibox.btn.preset_pill");
    undoButton.setComponentID ("mibox.btn.undo");
    redoButton.setComponentID ("mibox.btn.redo");
    randomButton.setComponentID ("mibox.btn.random");
    transportStopButton.setComponentID ("mibox.btn.stop");
    transportPlayButton.setComponentID ("mibox.btn.play");
    transportStartButton.setComponentID ("mibox.btn.start");

    v4IoSheetButton.setButtonText ("I/O");
    v4IoSheetButton.setClickingTogglesState (true);
    v4IoSheetButton.setLookAndFeel (&inlineLookAndFeel);
    v4IoSheetButton.onClick = [this] { toggleV4Drawer (3); };
    setTip (v4IoSheetButton, "Open the full stereo input, output, and gain-reduction meters sheet.");
    addChildComponent (v4IoSheetButton);

    v4DrawerCloseButton.setButtonText (xlat ("CLOSE"));
    v4DrawerCloseButton.setLookAndFeel (&inlineLookAndFeel);
    v4DrawerCloseButton.onClick = [this] { toggleV4Drawer (0); };
    addChildComponent (v4DrawerCloseButton);

    // 2. Unified Rack Strip (PRE -> Core Containers -> MID -> POST + single pinned '+' + 'ALL')
    v4RackStrip = std::make_unique<mibox::ui::RackStripComponent> (
        mibox::ui::RackStripComponent::Callbacks {
            [this] (int idx) { selectV4RackEntry (idx, true); },
            [this] (int idx) { toggleV4BypassAt (idx); },
            [this] (int idx) { toggleV4SoloAt (idx); },
            [this] (int idx) { selectV4RackEntry (idx); resetV4SelectedModule(); },
            [this] (int idx) { copyV4ModuleSettingsAt (idx); },
            [this] (int idx) { pasteV4ModuleSettingsAt (idx); },
            [this] (int idx) { return canPasteV4ModuleSettingsAt (idx); },
            [this] (int idx) { duplicateV4InsertAt (idx); },
            [this] (int idx) { return canDuplicateV4InsertAt (idx); },
            [this] {
                v4PickerOpen = ! v4PickerOpen;
                if (v4PickerOpen)
                {
                    v4PickerSearch.setText ({}, juce::dontSendNotification);
                    resized();
                    v4PickerSearch.grabKeyboardFocus();
                }
                else
                {
                    resized();
                }
                repaint();
            },
            [this] {
                v4AllExpanded = ! v4AllExpanded;
                if (v4RackStrip != nullptr)
                    v4RackStrip->setExpandedAll (v4AllExpanded);
                resized();
                repaint();
            },
            [this] (int fromIdx, int toIdx) { reorderV4Card (fromIdx, toIdx); },
            [this] (int idx) { removeV4ModuleAt (idx); }
        });
    addAndMakeVisible (*v4RackStrip);

    // 3. Inline Searchable 6-type Insert Picker + Zone Selector (PRE / MID / POST)
    v4PickerSearch.setTitle ("Filter modules");
    v4PickerSearch.setTextToShowWhenEmpty ("Filter...", juce::Colour (0xff8a94a6));
    v4PickerSearch.onTextChange = [this] { resized(); repaint(); };
    v4PickerSearch.onEscapeKey = [this] {
        v4PickerOpen = false;
        resized();
        repaint();
    };
    addChildComponent (v4PickerSearch);

    constexpr const char* categoryNames[6] { "ALL", "SAT", "MOD", "FILTER", "FX", "INS" };
    for (std::size_t cat = 0; cat < v4PickerCategoryButtons.size(); ++cat)
    {
        v4PickerCategoryButtons[cat].setButtonText (xlat (categoryNames[cat]));
        v4PickerCategoryButtons[cat].setClickingTogglesState (true);
        v4PickerCategoryButtons[cat].setRadioGroupId (813);
        v4PickerCategoryButtons[cat].setLookAndFeel (&inlineLookAndFeel);
        v4PickerCategoryButtons[cat].setToggleState (static_cast<int> (cat) == v4PickerCategory,
                                                     juce::dontSendNotification);
        v4PickerCategoryButtons[cat].onClick = [this, nextCat = static_cast<int> (cat)]
        {
            v4PickerCategory = nextCat;
            resized();
            repaint();
        };
        addChildComponent (v4PickerCategoryButtons[cat]);
    }

    constexpr const char* zoneNames[3] { "PRE", "MID", "POST" };
    constexpr mibox::InsertZone zones[3] {
        mibox::InsertZone::pre, mibox::InsertZone::mid, mibox::InsertZone::post
    };
    for (std::size_t z = 0; z < 3; ++z)
    {
        v4PickerZoneButtons[z].setButtonText (zoneNames[z]);
        v4PickerZoneButtons[z].setClickingTogglesState (true);
        v4PickerZoneButtons[z].setRadioGroupId (812);
        v4PickerZoneButtons[z].setLookAndFeel (&inlineLookAndFeel);
        v4PickerZoneButtons[z].setToggleState (zones[z] == v4PickerTargetZone,
                                               juce::dontSendNotification);
        v4PickerZoneButtons[z].onClick = [this, target = zones[z]] {
            v4PickerTargetZone = target;
        };
        addChildComponent (v4PickerZoneButtons[z]);
    }
    constexpr const char* pickerNames[3] { "EQ", "COMP", "FILTER" };
    constexpr mibox::ModuleKind pickerKinds[3] {
        mibox::ModuleKind::insertEq,
        mibox::ModuleKind::insertComp,
        mibox::ModuleKind::insertFilter
    };
    v4PickerViewport.setViewedComponent (&v4PickerContent, false);
    v4PickerViewport.setScrollBarsShown (true, false);
    v4PickerViewport.setScrollBarThickness (5);
    v4PickerViewport.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::nonHover);
    addChildComponent (v4PickerViewport);
    for (std::size_t i = 0; i < 3; ++i)
    {
        v4PickerButtons[i].setButtonText (juce::String ("+ ") + pickerNames[i]);
        v4PickerButtons[i].setLookAndFeel (&inlineLookAndFeel);
        v4PickerButtons[i].onClick = [this, k = pickerKinds[i]] { addV4Insert (k); };
        v4PickerContent.addChildComponent (v4PickerButtons[i]);
    }
    for (std::size_t c = 0; c < j37panel::numContainers; ++c)
    {
        const auto kind = static_cast<mibox::ModuleKind> (c);
        v4CoreRestoreButtons[c].setButtonText (
            juce::String ("+ ") + xlat (j37panel::containerSpecs[c].name));
        v4CoreRestoreButtons[c].setLookAndFeel (&inlineLookAndFeel);
        v4CoreRestoreButtons[c].onClick = [this, kind] { restoreV4CoreModule (kind); };
        v4PickerContent.addChildComponent (v4CoreRestoreButtons[c]);
    }

    // 4. Module Canvas header controls
    v4BackButton.setButtonText (xlat ("< CHAIN"));
    v4BackButton.setLookAndFeel (&inlineLookAndFeel);
    v4BackButton.onClick = [this] {
        v4PortraitDetailOpen = false;
        resized();
        repaint();
    };
    addChildComponent (v4BackButton);

    for (std::size_t i = 0; i < v4SubViewButtons.size(); ++i)
    {
        v4SubViewButtons[i].setLookAndFeel (&inlineLookAndFeel);
        v4SubViewButtons[i].setClickingTogglesState (true);
        v4SubViewButtons[i].onClick = [this, sub = static_cast<int> (i)]
        {
            if (v4SelectedIndex < 0 || v4SelectedIndex >= static_cast<int> (v4RackEntries.size())
                || v4SelectedIsInsert())
                return;
            const auto kindIdx = static_cast<std::size_t> (
                v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.kind);
            if (kindIdx < v4SubViewPerContainer.size())
            {
                v4SubViewPerContainer[kindIdx] = sub;
                updateV4SelectionWidgets();
                resized();
                repaint();
            }
        };
        addChildComponent (v4SubViewButtons[i]);
    }

    v4ModuleMixLabel.setText (xlat ("MIX"), juce::dontSendNotification);
    v4ModuleMixLabel.setJustificationType (juce::Justification::centredRight);
    addChildComponent (v4ModuleMixLabel);

    v4ModuleMixSlider.setLookAndFeel (&customLookAndFeel);
    v4ModuleMixSlider.setComponentID ("mibox.slider.module_mix");
    v4ModuleMixSlider.setTitle ("Module wet/dry mix");
    v4ModuleMixSlider.setSliderStyle (juce::Slider::LinearBar);
    v4ModuleMixSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knobContextMenu.onBeginEdit = [this] (const juce::String& name) { audioProcessor.beginUndoableEdit (name); };
    knobContextMenu.onEndEdit = [this] { audioProcessor.commitUndoableEdit(); };
    knobContextMenu.onInstantEdit = [this] (const juce::String& name) { audioProcessor.commitPendingUiSnapshotIfChanged (name); };

    v4ModuleMixSlider.setRange (0.0, 100.0, 0.1);
    v4ModuleMixSlider.setValue (100.0, juce::dontSendNotification);
    v4ModuleMixSlider.setDoubleClickReturnValue (true, 100.0);
    v4ModuleMixSlider.setScrollWheelEnabled (true);
    v4ModuleMixSlider.setVelocityBasedMode (false);
    v4ModuleMixSlider.setVelocityModeParameters (0.6, 1, 0.08, true, juce::ModifierKeys::shiftModifier);
    v4ModuleMixSlider.setPopupDisplayEnabled (true, true, this);
    v4ModuleMixSlider.setTextValueSuffix ("%");
    v4ModuleMixSlider.addMouseListener (&knobContextMenu, false);
    v4ModuleMixSlider.onDragStart = [this] { v4BeginGesture (v4SelectedMixParamId()); };
    v4ModuleMixSlider.onValueChange = [this] {
        const float val = static_cast<float> (v4ModuleMixSlider.getValue());
        v4SetApvtsDenorm (v4SelectedMixParamId(), val);
        if (v4RackStrip != nullptr)
            v4RackStrip->updateCardMix (v4SelectedIndex, val);
    };
    v4ModuleMixSlider.onDragEnd = [this] { v4EndGesture (v4SelectedMixParamId()); };
    addChildComponent (v4ModuleMixSlider);

    v4ModuleStLinkSlider.setLookAndFeel (&customLookAndFeel);
    v4ModuleStLinkSlider.setComponentID ("mibox.slider.module_stlink");
    v4ModuleStLinkSlider.setTitle ("Module stereo channel link");
    v4ModuleStLinkSlider.setSliderStyle (juce::Slider::LinearBar);
    v4ModuleStLinkSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    v4ModuleStLinkSlider.setRange (0.0, 100.0, 0.1);
    v4ModuleStLinkSlider.setValue (100.0, juce::dontSendNotification);
    v4ModuleStLinkSlider.setDoubleClickReturnValue (true, 100.0);
    v4ModuleStLinkSlider.setScrollWheelEnabled (true);
    v4ModuleStLinkSlider.setVelocityBasedMode (false);
    v4ModuleStLinkSlider.setVelocityModeParameters (0.6, 1, 0.08, true, juce::ModifierKeys::shiftModifier);
    v4ModuleStLinkSlider.setPopupDisplayEnabled (true, true, this);
    v4ModuleStLinkSlider.setTextValueSuffix ("%");
    v4ModuleStLinkSlider.addMouseListener (&knobContextMenu, false);
    setTip (v4ModuleStLinkSlider, "Stereo channel link for this module: 100% linked stereo, 0% independent dual-mono (L/R).");
    v4ModuleStLinkSlider.onDragStart = [this] { v4BeginGesture (v4SelectedStLinkParamId()); };
    v4ModuleStLinkSlider.onValueChange = [this] {
        v4SetApvtsDenorm (v4SelectedStLinkParamId(), static_cast<float> (v4ModuleStLinkSlider.getValue()));
    };
    v4ModuleStLinkSlider.onDragEnd = [this] { v4EndGesture (v4SelectedStLinkParamId()); };
    addChildComponent (v4ModuleStLinkSlider);

    v4ModuleAutoGainButton.setButtonText (xlat ("AUTO GAIN"));
    v4ModuleAutoGainButton.setTitle ("Module auto gain");
    v4ModuleAutoGainButton.setComponentID ("mibox.btn.module_autogain");
    v4ModuleAutoGainButton.setClickingTogglesState (true);
    v4ModuleAutoGainButton.setLookAndFeel (&inlineLookAndFeel);
    setTip (v4ModuleAutoGainButton, "Match this module's output loudness to its input (ON/OFF).");
    v4ModuleAutoGainButton.onClick = [this]
    {
        const auto id = v4SelectedAutoGainParamId();
        v4BeginGesture (id);
        v4SetApvtsDenorm (id, v4ModuleAutoGainButton.getToggleState() ? 1.0f : 0.0f);
        v4EndGesture (id);
    };
    addChildComponent (v4ModuleAutoGainButton);

    v4MoveLeftButton.setButtonText ("<");
    v4MoveLeftButton.setTitle ("Move module earlier");
    v4MoveLeftButton.setComponentID ("mibox.btn.ghost");
    v4MoveLeftButton.setLookAndFeel (&inlineLookAndFeel);
    v4MoveLeftButton.onClick = [this] { moveV4Selected (-1); };
    setTip (v4MoveLeftButton, "Move selected module earlier in the chain.");
    addChildComponent (v4MoveLeftButton);

    v4MoveRightButton.setButtonText (">");
    v4MoveRightButton.setTitle ("Move module later");
    v4MoveRightButton.setComponentID ("mibox.btn.ghost");
    v4MoveRightButton.setLookAndFeel (&inlineLookAndFeel);
    v4MoveRightButton.onClick = [this] { moveV4Selected (1); };
    setTip (v4MoveRightButton, "Move selected module later in the chain.");
    addChildComponent (v4MoveRightButton);

    v4BypassInsertButton.setButtonText (xlat ("BYPASS"));
    v4BypassInsertButton.setComponentID ("mibox.btn.ghost");
    v4BypassInsertButton.setClickingTogglesState (true);
    v4BypassInsertButton.setLookAndFeel (&inlineLookAndFeel);
    v4BypassInsertButton.onClick = [this] { toggleV4BypassAt (v4SelectedIndex); };
    addChildComponent (v4BypassInsertButton);

    v4RemoveInsertButton.setButtonText (xlat ("REMOVE"));
    v4RemoveInsertButton.setComponentID ("mibox.btn.ghost");
    v4RemoveInsertButton.setLookAndFeel (&inlineLookAndFeel);
    v4RemoveInsertButton.onClick = [this] { removeV4SelectedInsert(); };
    addChildComponent (v4RemoveInsertButton);

    v4ResetModuleButton.setButtonText (xlat ("RESET"));
    v4ResetModuleButton.setComponentID ("mibox.btn.ghost");
    v4ResetModuleButton.setLookAndFeel (&inlineLookAndFeel);
    v4ResetModuleButton.onClick = [this] { resetV4SelectedModule(); };
    setTip (v4ResetModuleButton, "Reset the active module's controls to their default values.");
    addChildComponent (v4ResetModuleButton);

    v4ModulePresetButton.setButtonText (xlat ("PRESETS"));
    v4ModulePresetButton.setComponentID ("mibox.btn.module_preset_pill");
    v4ModulePresetButton.setLookAndFeel (&customLookAndFeel);
    v4ModulePresetButton.onClick = [this] { openV4ModulePresetMenu(); };
    v4ModulePresetMouseBridge.onRightClick = [this] { cycleV4ModuleMiniPreset(); };
    v4ModulePresetButton.addMouseListener (&v4ModulePresetMouseBridge, false);
    setTip (v4ModulePresetButton, "Module presets (left-click: menu, right-click: next preset).");
    addChildComponent (v4ModulePresetButton);

    v4ModulePresetPopover = std::make_unique<mibox::ui::ModuleMiniPresetPopover>();
    v4ModulePresetPopover->onSelectPreset = [this] (int presetIdx)
    {
        applyV4ModuleMiniPreset (presetIdx);
    };
    v4ModulePresetPopover->onResetModule = [this]
    {
        resetV4SelectedModule();
    };
    v4ModulePresetPopover->onRequestClose = [this]
    {
        closeV4ModulePresetPopover();
    };
    addChildComponent (*v4ModulePresetPopover);
    v4ModulePresetPopover->setVisible (false);

    v4MonitorMonoButton.setButtonText (xlat ("MONO"));
    v4MonitorMonoButton.setComponentID ("mibox.btn.ghost");
    v4MonitorMonoButton.setClickingTogglesState (true);
    v4MonitorMonoButton.setLookAndFeel (&inlineLookAndFeel);
    setTip (v4MonitorMonoButton, "Sum the monitor output to mono to check phase compatibility (Alt+M).");
    v4MonitorMonoButton.onClick = [this] {
        audioProcessor.setMonitorMono (v4MonitorMonoButton.getToggleState());
        v4MonitorMonoButton.repaint();
    };
    addAndMakeVisible (v4MonitorMonoButton);

    v4MonitorDimButton.setButtonText (xlat ("DIM"));
    v4MonitorDimButton.setComponentID ("mibox.btn.ghost");
    v4MonitorDimButton.setClickingTogglesState (true);
    v4MonitorDimButton.setLookAndFeel (&inlineLookAndFeel);
    setTip (v4MonitorDimButton, "Attenuate the monitor output by -12 dB without affecting meters (Alt+D).");
    v4MonitorDimButton.onClick = [this] {
        audioProcessor.setMonitorDim (v4MonitorDimButton.getToggleState());
        v4MonitorDimButton.repaint();
    };
    addAndMakeVisible (v4MonitorDimButton);

    v4ResetOrderButton.setButtonText (xlat ("RESET ORDER"));
    v4ResetOrderButton.setLookAndFeel (&inlineLookAndFeel);
    v4ResetOrderButton.onClick = [this] { resetV4CoreOrder(); };
    setTip (v4ResetOrderButton, "Restore the default 33-module core chain order.");
    addChildComponent (v4ResetOrderButton);

    v4RestoreChainButton.setButtonText (xlat ("RESTORE DEFAULT CHAIN"));
    v4RestoreChainButton.setLookAndFeel (&inlineLookAndFeel);
    v4RestoreChainButton.onClick = [this] { resetV4CoreOrder(); };
    addChildComponent (v4RestoreChainButton);

    // 5. Parametric EQ insert graph + touch-native docked selected-band controls
    v4EqView = std::make_unique<mibox::ui::ParametricEqComponent>();
    v4EqView->onToggleBypass = [this] { toggleV4BypassAt (v4SelectedIndex); };
    v4ModuleVisualStage = std::make_unique<mibox::ui::ModuleVisualStage>();
    v4ModuleVisualStage->onBeginGesture = [this] (const juce::String& id) { v4BeginGesture (id); };
    v4ModuleVisualStage->onSetParam = [this] (const juce::String& id, float value)
    {
        v4SetApvtsDenorm (id, value);
        refreshV4ModuleVisualStage();
    };
    v4ModuleVisualStage->onEndGesture = [this] (const juce::String& id) { v4EndGesture (id); };
    v4ModuleVisualStage->onResetParam = [this] (const juce::String& id)
    {
        v4ResetApvtsToDefault (id);
        refreshV4ModuleVisualStage();
    };
    v4ModuleVisualStage->onReadParam = [this] (const juce::String& id, float fallback)
    {
        return v4ReadApvtsDenorm (id, fallback);
    };
    v4ModuleVisualStage->onToggleBypass = [this]
    {
        toggleV4BypassAt (v4SelectedIndex);
    };
    v4ModuleVisualStage->onMultibandConfigChanged = [this] (
        int instance, const j37dsp::MultibandDynamics::ExtendedConfig& cfg,
        int selectedBand, bool linkAll)
    {
        audioProcessor.beginUndoableEdit ("Multiband Config");
        const auto idx = static_cast<std::size_t> (juce::jlimit (0, 1, instance - 1));
        v4CompMbSelectedBand[idx] = juce::jlimit (0, juce::jmax (0, cfg.mb.numBands - 1), selectedBand);
        v4CompMbLinkAll[idx] = linkAll;
        audioProcessor.setInsertCompMultibandConfig (instance, cfg);
        audioProcessor.commitUndoableEdit();
        if (v4LastCompModeShown == 6)
            syncV4MbBandSlidersFromConfig (instance);
        refreshV4ModuleVisualStage();
        repaint();
    };
    addChildComponent (*v4ModuleVisualStage);
    v4EqView->onGestureBegin = [this]
    {
        if (! v4SelectedIsEq() || v4EqView == nullptr)
            return;
        const int inst = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance;
        const int band = v4EqView->getSelectedBand() + 1;
        const auto bp = "ins_eq" + juce::String (inst) + "_b" + juce::String (band) + "_";
        v4BeginGesture (bp + "freq");
        v4BeginGesture (bp + "gain");
    };
    v4EqView->onGestureEnd = [this]
    {
        if (! v4SelectedIsEq() || v4EqView == nullptr)
            return;
        const int inst = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance;
        const int band = v4EqView->getSelectedBand() + 1;
        const auto bp = "ins_eq" + juce::String (inst) + "_b" + juce::String (band) + "_";
        v4EndGesture (bp + "freq");
        v4EndGesture (bp + "gain");
    };
    v4EqView->onSelectionChanged = [this] (int)
    {
        syncV4EqDockedControls();
    };
    v4EqView->onParamsChanged = [this] (const mibox::ParametricEqParams& next)
    {
        pushV4EqToApvts (next);
        syncV4EqDockedControls();
    };
    addChildComponent (*v4EqView);

    v4EqTypeBox.setLookAndFeel (&inlineLookAndFeel);
    v4EqTypeBox.addItemList ({ "BELL", "LOW SHELF", "HIGH SHELF", "HP", "LP", "NOTCH" }, 1);
    v4EqTypeBox.onChange = [this]
    {
        applyV4EqDockedControls();
        audioProcessor.commitPendingUiSnapshotIfChanged ("EQ Band Type");
    };
    addChildComponent (v4EqTypeBox);

    v4EqAddBandButton.setLookAndFeel (&inlineLookAndFeel);
    v4EqAddBandButton.onClick = [this] {
        if (v4EqView != nullptr)
        {
            audioProcessor.beginUndoableEdit ("Add EQ Band");
            if (v4EqView->addBandAt (1500.0f, 0.0f) >= 0)
                syncV4EqDockedControls();
            audioProcessor.commitUndoableEdit();
        }
    };
    addChildComponent (v4EqAddBandButton);

    v4EqRemoveBandButton.setLookAndFeel (&inlineLookAndFeel);
    v4EqRemoveBandButton.onClick = [this] {
        if (v4EqView != nullptr)
        {
            audioProcessor.beginUndoableEdit ("Remove EQ Band");
            if (v4EqView->removeBand (v4EqView->getSelectedBand()))
                syncV4EqDockedControls();
            audioProcessor.commitUndoableEdit();
        }
    };
    addChildComponent (v4EqRemoveBandButton);

    v4EqFlatButton.setLookAndFeel (&inlineLookAndFeel);
    v4EqFlatButton.onClick = [this] {
        if (v4EqView != nullptr)
        {
            audioProcessor.beginUndoableEdit ("Flatten EQ");
            v4EqView->resetFlat();
            audioProcessor.commitUndoableEdit();
        }
    };
    addChildComponent (v4EqFlatButton);

    v4EqDynToggleButton.setLookAndFeel (&inlineLookAndFeel);
    v4EqDynToggleButton.setClickingTogglesState (true);
    v4EqDynToggleButton.getProperties().set ("mibox_accent", static_cast<juce::int64> (0xfff59e0b));
    v4EqDynToggleButton.onClick = [this] {
        if (! v4SelectedIsEq() || v4EqView == nullptr)
            return;
        auto p = v4EqView->getParams();
        const int idx = juce::jlimit (0, juce::jmax (0, p.activeBands - 1), v4EqView->getSelectedBand());
        auto& b = p.bands[static_cast<std::size_t> (idx)];
        const bool hasGain = (b.type == mibox::EqBandType::bell
                              || b.type == mibox::EqBandType::lowShelf
                              || b.type == mibox::EqBandType::highShelf);
        if (! hasGain)
            return;
        const int inst = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance;
        const juce::String paramId = "ins_eq" + juce::String (inst) + "_b" + juce::String (idx + 1) + "_dyn_range";
        v4BeginGesture (paramId);
        b.dynRangeDb = v4EqDynToggleButton.getToggleState()
                           ? (std::abs (b.dynRangeDb) >= 0.05f ? b.dynRangeDb : -4.0f)
                           : 0.0f;
        v4EqView->setParams (p);
        pushV4EqToApvts (p);
        v4EndGesture (paramId);
        syncV4EqDockedControls();
        repaint();
    };
    addChildComponent (v4EqDynToggleButton);

    constexpr const char* eqCaptionKeys[6] { "FREQ", "GAIN", "Q", "DYN", "THR", "OUT" };
    for (std::size_t i = 0; i < 6; ++i)
    {
        v4EqControlLabels[i].setText (xlat (eqCaptionKeys[i]), juce::dontSendNotification);
        v4EqControlLabels[i].setJustificationType (juce::Justification::centredLeft);
        v4EqControlLabels[i].setFont (j37panel::panelFont (9.5f, juce::Font::bold));
        addChildComponent (v4EqControlLabels[i]);
    }

    const auto initEqKnob = [this] (juce::Slider& s, double lo, double hi, double step,
                                    const char* suffix)
    {
        s.setLookAndFeel (&customLookAndFeel);
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                               juce::MathConstants<float>::pi * 2.75f, true);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRange (lo, hi, step);
        s.setTextValueSuffix (suffix);
        s.setScrollWheelEnabled (true);
        s.setMouseDragSensitivity (260);
        s.setVelocityBasedMode (false);
        s.setVelocityModeParameters (0.6, 1, 0.08, true, juce::ModifierKeys::shiftModifier);
    };
    auto eqBandParam = [this] (const char* suffix) -> juce::String
    {
        if (! v4SelectedIsEq() || v4EqView == nullptr)
            return {};
        const int inst = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance;
        const int band = v4EqView->getSelectedBand() + 1;
        return "ins_eq" + juce::String (inst) + "_b" + juce::String (band) + "_" + suffix;
    };
    initEqKnob (v4EqFreqSlider, 20.0, 20000.0, 1.0, " Hz");
    v4EqFreqSlider.setSkewFactorFromMidPoint (1000.0);
    v4EqFreqSlider.setDoubleClickReturnValue (true, 1000.0);
    v4EqFreqSlider.onDragStart = [this, eqBandParam] { v4BeginGesture (eqBandParam ("freq")); };
    v4EqFreqSlider.onDragEnd = [this, eqBandParam] { v4EndGesture (eqBandParam ("freq")); };
    v4EqFreqSlider.onValueChange = [this] { applyV4EqDockedControls(); repaint(); };
    addChildComponent (v4EqFreqSlider);

    initEqKnob (v4EqGainSlider, -18.0, 18.0, 0.1, " dB");
    v4EqGainSlider.setDoubleClickReturnValue (true, 0.0);
    v4EqGainSlider.onDragStart = [this, eqBandParam] { v4BeginGesture (eqBandParam ("gain")); };
    v4EqGainSlider.onDragEnd = [this, eqBandParam] { v4EndGesture (eqBandParam ("gain")); };
    v4EqGainSlider.onValueChange = [this] { applyV4EqDockedControls(); repaint(); };
    addChildComponent (v4EqGainSlider);

    initEqKnob (v4EqQSlider, 0.1, 18.0, 0.01, " Q");
    v4EqQSlider.setSkewFactorFromMidPoint (1.5);
    v4EqQSlider.setDoubleClickReturnValue (true, 1.0);
    v4EqQSlider.onDragStart = [this, eqBandParam] { v4BeginGesture (eqBandParam ("q")); };
    v4EqQSlider.onDragEnd = [this, eqBandParam] { v4EndGesture (eqBandParam ("q")); };
    v4EqQSlider.onValueChange = [this] { applyV4EqDockedControls(); repaint(); };
    addChildComponent (v4EqQSlider);

    initEqKnob (v4EqDynSlider, -18.0, 18.0, 0.1, " dB");
    v4EqDynSlider.setDoubleClickReturnValue (true, 0.0);
    v4EqDynSlider.onDragStart = [this, eqBandParam] { v4BeginGesture (eqBandParam ("dyn_range")); };
    v4EqDynSlider.onDragEnd = [this, eqBandParam] { v4EndGesture (eqBandParam ("dyn_range")); };
    v4EqDynSlider.onValueChange = [this] { applyV4EqDockedControls(); repaint(); };
    addChildComponent (v4EqDynSlider);

    initEqKnob (v4EqThreshSlider, -60.0, 0.0, 0.5, " dB");
    v4EqThreshSlider.setDoubleClickReturnValue (true, -18.0);
    v4EqThreshSlider.onDragStart = [this, eqBandParam] { v4BeginGesture (eqBandParam ("dyn_thresh")); };
    v4EqThreshSlider.onDragEnd = [this, eqBandParam] { v4EndGesture (eqBandParam ("dyn_thresh")); };
    v4EqThreshSlider.onValueChange = [this] { applyV4EqDockedControls(); repaint(); };
    addChildComponent (v4EqThreshSlider);

    initEqKnob (v4EqOutSlider, -12.0, 12.0, 0.1, " dB");
    v4EqOutSlider.setDoubleClickReturnValue (true, 0.0);
    v4EqOutSlider.onDragStart = [this] {
        if (v4SelectedIsEq())
            v4BeginGesture ("ins_eq" + juce::String (v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance) + "_out_gain");
    };
    v4EqOutSlider.onDragEnd = [this] {
        if (v4SelectedIsEq())
            v4EndGesture ("ins_eq" + juce::String (v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance) + "_out_gain");
    };
    v4EqOutSlider.onValueChange = [this] { applyV4EqDockedControls(); repaint(); };
    addChildComponent (v4EqOutSlider);

    // 5b. Top-bar quick preset prev/next steppers + missing drawer captions
    auto stepPreset = [this] (int delta)
    {
        const int total = FirstAudioProcessor::numFactoryPresets();
        if (total <= 0)
            return;
        const int cur = audioProcessor.getLastPresetIndex();
        const int next = (cur < 0) ? 0 : ((cur + delta + total) % total);
        audioProcessor.applyFactoryPreset (next);
        invalidateTransientSelectionState();
        lastShownUserPreset.clear();
        updateWorkflowButtons();
        refreshV4PresetPillCaption();
        syncV4RackFromProcessor();
        updateV4SelectionWidgets();
        syncV4ActiveControlsFromApvts();
        if (v4SelectedIsEq() && v4SelectedIndex >= 0
            && v4SelectedIndex < static_cast<int> (v4RackEntries.size()))
            loadV4EqFromApvts (v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry.instance);
        refreshV4ModuleVisualStage();
        resized();
        repaint();
    };
    v4PresetPrevButton.setLookAndFeel (&customLookAndFeel);
    v4PresetPrevButton.setComponentID ("mibox.btn.preset_prev");
    v4PresetPrevButton.setTitle ("Previous preset");
    v4PresetPrevButton.setTooltip (xlat ("Previous preset"));
    v4PresetPrevButton.onClick = [stepPreset] { stepPreset (-1); };
    addAndMakeVisible (v4PresetPrevButton);

    v4PresetNextButton.setLookAndFeel (&customLookAndFeel);
    v4PresetNextButton.setComponentID ("mibox.btn.preset_next");
    v4PresetNextButton.setTitle ("Next preset");
    v4PresetNextButton.setTooltip (xlat ("Next preset"));
    v4PresetNextButton.onClick = [stepPreset] { stepPreset (1); };
    addAndMakeVisible (v4PresetNextButton);

    v4ThemeDrawerLabel.setText (xlat ("THEME"), juce::dontSendNotification);
    v4ThemeDrawerLabel.setFont (j37panel::panelFont (10.0f, juce::Font::bold));
    addChildComponent (v4ThemeDrawerLabel);

    v4ModeDrawerLabel.setText (xlat ("MODE"), juce::dontSendNotification);
    v4ModeDrawerLabel.setFont (j37panel::panelFont (10.0f, juce::Font::bold));
    addChildComponent (v4ModeDrawerLabel);

    v4GuideDrawerLabel.setText (xlat ("HELP"), juce::dontSendNotification);
    v4GuideDrawerLabel.setFont (j37panel::panelFont (10.0f, juce::Font::bold));
    addChildComponent (v4GuideDrawerLabel);

    // 6. 3D PBR rotary inspector + discrete mode/toggle controls for COMP / DRIVE / FILTER / DELAY / SPACE inserts
    for (std::size_t i = 0; i < v4InsertSliders.size(); ++i)
    {
        v4InsertLabels[i].setJustificationType (juce::Justification::centred);
        v4InsertLabels[i].setFont (j37panel::panelFont (10.5f, juce::Font::bold));
        addChildComponent (v4InsertLabels[i]);

        v4InsertSliders[i].setLookAndFeel (&customLookAndFeel);
        v4InsertSliders[i].setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        v4InsertSliders[i].setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                                juce::MathConstants<float>::pi * 2.75f, true);
        v4InsertSliders[i].setTextBoxStyle (juce::Slider::TextBoxBelow, false, 68, 19);
        v4InsertSliders[i].setTextBoxIsEditable (true);
        v4InsertSliders[i].setScrollWheelEnabled (true);
        v4InsertSliders[i].setMouseDragSensitivity (280);
        v4InsertSliders[i].setVelocityBasedMode (false);
        v4InsertSliders[i].setVelocityModeParameters (0.6, 1, 0.08, true, juce::ModifierKeys::shiftModifier);
        v4InsertSliders[i].setPopupDisplayEnabled (true, true, this);
        v4InsertSliders[i].addMouseListener (&knobContextMenu, false);
        v4InsertSliders[i].onDragStart = [this, i] {
            if (i < v4ActiveInsertParamIds.size())
                v4BeginGesture (v4ActiveInsertParamIds[i]);
        };
        v4InsertSliders[i].onValueChange = [this, i] {
            if (i < v4ActiveInsertParamIds.size())
            {
                const float val = static_cast<float> (v4InsertSliders[i].getValue());
                if (v4SelectedIsInsert() && v4LastCompModeShown == 6)
                {
                    const auto& entry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
                    if (entry.kind == mibox::ModuleKind::insertComp)
                    {
                        const int inst = entry.instance;
                        const auto idx = static_cast<std::size_t> (juce::jlimit (0, 1, inst - 1));
                        auto cfg = audioProcessor.getInsertCompMultibandConfig (inst);
                        if (! cfg.mb.customPerBand)
                        {
                            const auto pfx = "ins_comp" + juce::String (inst) + "_";
                            const float gThr = v4ReadApvtsDenorm (pfx + "thresh", -18.0f);
                            const float gRat = v4ReadApvtsDenorm (pfx + "ratio", 3.0f);
                            const float gAtt = v4ReadApvtsDenorm (pfx + "attack", 10.0f);
                            const float gRel = v4ReadApvtsDenorm (pfx + "release", 120.0f);
                            const float gKnee = v4ReadApvtsDenorm (pfx + "knee", 6.0f);
                            const float gRng = v4ReadApvtsDenorm (pfx + "mb_range", 24.0f);
                            const float gUp = v4ReadApvtsDenorm (pfx + "upward", 0.0f);
                            for (std::size_t b = 0; b < 6; ++b)
                            {
                                auto& bd = cfg.mb.bands[b];
                                bd.thresholdDb = gThr;
                                bd.ratio = gRat;
                                bd.attackMs = gAtt;
                                bd.releaseMs = gRel;
                                bd.kneeDb = gKnee;
                                bd.rangeDb = gRng;
                                bd.upward01 = gUp;
                                bd.makeupDb = 0.0f;
                            }
                            cfg.mb.customPerBand = true;
                        }
                        const int numB = juce::jlimit (2, 6, cfg.mb.numBands);
                        const int selB = juce::jlimit (0, numB - 1, v4CompMbSelectedBand[idx]);
                        auto applyTo = [i, val] (j37dsp::MultibandDynamics::MbBandConfig& bd)
                        {
                            switch (i)
                            {
                                case 0: bd.thresholdDb = juce::jlimit (-60.0f, 0.0f, val); break;
                                case 1: bd.ratio = juce::jlimit (1.0f, 20.0f, val); break;
                                case 2: bd.attackMs = juce::jlimit (0.1f, 100.0f, val); break;
                                case 3: bd.releaseMs = juce::jlimit (10.0f, 1000.0f, val); break;
                                case 4: bd.kneeDb = juce::jlimit (0.0f, 24.0f, val); break;
                                case 5: bd.rangeDb = juce::jlimit (0.0f, 24.0f, val); break;
                                case 6: bd.upward01 = juce::jlimit (0.0f, 1.0f, val); break;
                                case 7: bd.makeupDb = juce::jlimit (-18.0f, 18.0f, val); break;
                                default: break;
                            }
                        };
                        if (v4CompMbLinkAll[idx])
                        {
                            for (int b = 0; b < numB; ++b)
                                applyTo (cfg.mb.bands[static_cast<std::size_t> (b)]);
                        }
                        else
                        {
                            applyTo (cfg.mb.bands[static_cast<std::size_t> (selB)]);
                        }
                        audioProcessor.setInsertCompMultibandConfig (inst, cfg);
                        if (i < 7)
                            v4SetApvtsDenorm (v4ActiveInsertParamIds[i], val);
                        if (v4ModuleVisualStage != nullptr && v4ModuleVisualStage->isVisible())
                            refreshV4ModuleVisualStage();
                        return;
                    }
                }
                v4SetApvtsDenorm (v4ActiveInsertParamIds[i], val);
            }
        };
        v4InsertSliders[i].onDragEnd = [this, i] {
            if (i < v4ActiveInsertParamIds.size())
                v4EndGesture (v4ActiveInsertParamIds[i]);
        };
        addChildComponent (v4InsertSliders[i]);
    }

    for (std::size_t c = 0; c < v4InsertChoiceBoxes.size(); ++c)
    {
        v4InsertChoiceLabels[c].setText (xlat ("MODE"), juce::dontSendNotification);
        v4InsertChoiceLabels[c].setJustificationType (juce::Justification::centredLeft);
        v4InsertChoiceLabels[c].setFont (j37panel::panelFont (10.0f, juce::Font::bold));
        addChildComponent (v4InsertChoiceLabels[c]);

        v4InsertChoiceBoxes[c].setLookAndFeel (&inlineLookAndFeel);
        v4InsertChoiceBoxes[c].onChange = [this, c] {
            if (v4InsertChoiceParamIds[c].isNotEmpty() && v4InsertChoiceBoxes[c].getSelectedId() > 0)
            {
                const auto pid = v4InsertChoiceParamIds[c];
                v4BeginGesture (pid);
                v4SetApvtsDenorm (pid, static_cast<float> (v4InsertChoiceBoxes[c].getSelectedId() - 1));
                v4EndGesture (pid);
                if (v4ModuleVisualStage != nullptr && v4ModuleVisualStage->isVisible())
                    refreshV4ModuleVisualStage();
                repaint();
            }
        };
        addChildComponent (v4InsertChoiceBoxes[c]);
    }

    v4InsertToggleButton.setLookAndFeel (&customLookAndFeel);
    v4InsertToggleButton.setClickingTogglesState (true);
    v4InsertToggleButton.getProperties().set ("mibox_capsule_toggle", true);
    v4InsertToggleButton.onClick = [this] {
        if (v4InsertToggleParamId.isNotEmpty())
        {
            const auto pid = v4InsertToggleParamId;
            v4BeginGesture (pid);
            v4SetApvtsDenorm (pid, v4InsertToggleButton.getToggleState() ? 1.0f : 0.0f);
            v4EndGesture (pid);
            if (v4ModuleVisualStage != nullptr && v4ModuleVisualStage->isVisible())
                refreshV4ModuleVisualStage();
            repaint();
        }
    };
    addChildComponent (v4InsertToggleButton);

    static constexpr const char* compModeLabels[8] {
        "VCA", "FET", "OPTO", "TUBE", "BUS", "CLEAN", "MB", "OTT"
    };
    for (std::size_t m = 0; m < v4CompModeButtons.size(); ++m)
    {
        auto& btn = v4CompModeButtons[m];
        btn.setButtonText (compModeLabels[m]);
        btn.setLookAndFeel (&inlineLookAndFeel);
        btn.setClickingTogglesState (false);
        btn.onClick = [this, m] {
            if (! v4SelectedIsInsert())
                return;
            const auto& entry = v4RackEntries[static_cast<std::size_t> (v4SelectedIndex)].entry;
            if (entry.kind != mibox::ModuleKind::insertComp)
                return;
            const juce::String pfx = "ins_comp" + juce::String (entry.instance) + "_";
            const juce::String modeId = pfx + "mode";
            audioProcessor.beginUndoableEdit (juce::String ("Comp Mode: ") + compModeLabels[m]);
            v4BeginGesture (modeId);
            v4SetApvtsDenorm (modeId, static_cast<float> (m));
            v4EndGesture (modeId);
            if (m == 7 && v4ReadApvtsDenorm (pfx + "upward", 0.0f) < 0.01f)
            {
                v4BeginGesture (pfx + "upward");
                v4SetApvtsDenorm (pfx + "upward", 0.50f);
                v4EndGesture (pfx + "upward");
            }
            audioProcessor.commitUndoableEdit();
            for (std::size_t k = 0; k < v4CompModeButtons.size(); ++k)
                v4CompModeButtons[k].setToggleState (k == m, juce::dontSendNotification);
            configureV4InsertSliders (entry.kind, entry.instance);
            layoutV4Shell();
            if (v4ModuleVisualStage != nullptr && v4ModuleVisualStage->isVisible())
                refreshV4ModuleVisualStage();
            repaint();
        };
        addChildComponent (btn);
    }

    // 7. Always-visible Fixed Master Strip (INPUT, MIX, OUTPUT, WIDTH) wired live to APVTS
    constexpr const char* masterIds[4] { "input", "mix", "output", "stereo_width" };
    constexpr const char* masterNames[4] { "INPUT", "MIX", "OUTPUT", "WIDTH" };
    for (std::size_t i = 0; i < 4; ++i)
    {
        v4MasterLabels[i].setText (masterNames[i], juce::dontSendNotification);
        v4MasterLabels[i].setJustificationType (juce::Justification::centredLeft);
        v4MasterLabels[i].setFont (j37panel::panelFont (9.5f, juce::Font::bold));
        addAndMakeVisible (v4MasterLabels[i]);

        v4MasterSliders[i].setLookAndFeel (&customLookAndFeel);
        v4MasterSliders[i].setTitle (masterNames[i]);
        v4MasterSliders[i].setSliderStyle (juce::Slider::LinearHorizontal);
        v4MasterSliders[i].setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
        v4MasterSliders[i].setScrollWheelEnabled (true);
        v4MasterSliders[i].setMouseDragSensitivity (260);
        v4MasterSliders[i].setVelocityBasedMode (false);
        v4MasterSliders[i].setVelocityModeParameters (0.6, 1, 0.08, true, juce::ModifierKeys::shiftModifier);
        v4MasterSliders[i].setPopupDisplayEnabled (true, true, this);
        v4MasterSliders[i].addMouseListener (&knobContextMenu, false);
        const auto mName = juce::String (masterNames[i]);
        v4MasterSliders[i].onDragStart = [this, mName] { audioProcessor.beginUndoableEdit ("Adjust " + mName); };
        v4MasterSliders[i].onDragEnd = [this] { audioProcessor.commitUndoableEdit(); };
        setTippedSentence (v4MasterSliders[i], j37panel::parameterTooltipText (masterIds[i]),
                           " Hold Shift for fine control, mouse wheel for small steps, double-click to reset.");
        addAndMakeVisible (v4MasterSliders[i]);

        v4MasterAttachments[i]
            = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
                audioProcessor.parameters, masterIds[i], v4MasterSliders[i]);
        if (auto* mp = audioProcessor.parameters.getParameter (masterIds[i]))
            v4MasterSliders[i].setDoubleClickReturnValue (true, mp->convertFrom0to1 (mp->getDefaultValue()));
        v4MasterSliders[i].onValueChange = [this]
        {
            if (! v4Bounds.masterStrip.empty())
                repaint (v4Bounds.masterStrip.x, v4Bounds.masterStrip.y,
                         v4Bounds.masterStrip.w, v4Bounds.masterStrip.h);
        };

        if (i == 0 || i == 2)
        {
            v4MasterSliders[i].setNumDecimalPlacesToDisplay (1);
            v4MasterSliders[i].setTextValueSuffix (" dB");
        }
        else if (i == 1)
        {
            v4MasterSliders[i].setNumDecimalPlacesToDisplay (0);
            v4MasterSliders[i].textFromValueFunction = [] (double v)
            { return juce::String (juce::roundToInt (v)) + "%"; };
            v4MasterSliders[i].valueFromTextFunction = [] (const juce::String& t)
            { return juce::jlimit (0.0, 100.0, t.getDoubleValue()); };
        }
        else
        {
            v4MasterSliders[i].setNumDecimalPlacesToDisplay (0);
            v4MasterSliders[i].textFromValueFunction = [] (double v)
            { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
            v4MasterSliders[i].valueFromTextFunction = [] (const juce::String& t)
            { return juce::jlimit (0.0, 1.0, t.getDoubleValue() / 100.0); };
        }
        v4MasterSliders[i].updateText();
    }

    syncV4RackFromProcessor();
    refreshV4PresetPillCaption();
}
