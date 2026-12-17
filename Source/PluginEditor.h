/*
  ==============================================================================
    MiBoX processor editor.
  ==============================================================================
*/

#pragma once

#include "GUI/TapeScene.h"
#include "PluginProcessor.h"
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_opengl/juce_opengl.h>

// melatonin_inspector is a third-party module, not JUCE, and the generated
// JuceHeader.h carried it because juce_generate_juce_header writes the
// linked targets into it. Named here, narrowed to the debug member below.
#if JUCE_DEBUG
#include <melatonin_inspector/melatonin_inspector.h>
#endif

// JUCE's module headers, the same modules the generated JuceHeader.h carried,
// narrowed to the ones this file uses. `using namespace juce` comes with them,
// which is what the unqualified names below relied on.
#if ! DONT_SET_USING_JUCE_NAMESPACE
using namespace juce;
#endif
#include <chrono>

#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <functional>
#include <vector>


// The panel's paint kit, its page table and the nine principles it paints with
// live in Source/GUI/PanelPaint.h and Source/GUI/PanelTabs.h, and they arrive
// here: the classes below count the principles, draw with the palettes and are
// handed the theme the palettes select on, so the header of the panel's paint
// kit is the one file the editor's own header has to include.
#include "GUI/DeckDust.h"
#include "GUI/PanelPaint.h"
#include "GUI/PhoneLayout.h"
#include "GUI/StatusBadge.h"

// The deck's OSC ring - a j37panel component like the parameter sheet below, so
// it comes after the paint kit it reads its palette through.
#include "GUI/OscRing.h"

// The diagnostic switch and the teardown watchdog, which the editor owns for the
// whole of its destruction - see teardownTrace below.
#include "Diagnostics/ShutdownWatchdog.h"

// The renderer boundary: SETTINGS offers the backends this build can actually
// switch to, and the header's caption reads the one that is running.
#include "GUI/RenderBackend.h"
#include "GUI/NativeRenderer.h"

// The parameter sheet: every parameter in one scrollable list, laid out by
// foleys_gui_magic from the processor's own tree. Built lazily on first open,
// because 111 attachments are not something an editor that never shows the
// sheet should pay for. Its header decides the J37_HAS_PARAMETER_SHEET probe;
// without the CPM dependency tree (the JUCE-only harness) the class is a stub
// with `available == false` and the editor does not offer the button.
#include "GUI/ParameterSheet.h"
#include "GUI/HelpSheet.h"
#include "GUI/MixBoxRackOverlay.h"
#include "GUI/PresetBrowserComponent.h"
#include "GUI/V4ShellLayout.h"

// The panel's tooltip window. juce::TooltipWindow shows the NEXT control's tip
// at once while one is on screen; DwellTooltipWindow applies the dwell on every
// change of control. See Source/GUI/TipDwell.h for the branch in JUCE that does
// it and what this fixes on the panel.
#include "GUI/DwellTooltipWindow.h"

// The USER theme's colour window: the fifth theme is DATA - j37panel::userPalette in
// PanelPaint.h - and this is where it is edited. Its own header explains why it is a
// desktop window rather than another page, and why it does not select the theme
// itself: the editor's callback does, so one palette edit is one applyTheme().
#include "GUI/UserThemeWindow.h"

// foleys_gui_magic (fetched by CPM in CMakeLists.txt) arrives through
// GUI/ParameterSheet.h above, which owns the module's probe and its one caller:
// the PARAMETERS sheet builds its controls from a ValueTree instead of another
// 200 lines of setBounds. A build without the dependency gets that header's
// stub, and the SETTINGS key is disabled rather than opening nothing.

class J37LookAndFeel final : public juce::LookAndFeel_V4 {
  public:
    // j37panel::ThemeChoice is j37panel::ThemeChoice, in Source/GUI/PanelPaint.h: the
    // palettes select on it, and a palette cannot be nested in the class that
    // paints with it - which is what every caller below was already reaching
    // through the class to name.

    // The bool entry point is kept because every paint routine in this file calls
    // it and the two DARK themes share every code path - this is the older,
    // coarser question ("is this a dark panel?"). setTheme() is the finer one.
    void setDarkTheme(bool shouldUseDarkTheme) noexcept {
        theme = shouldUseDarkTheme ? j37panel::ThemeChoice::charcoal : j37panel::ThemeChoice::ivory;
    }

    void setTheme(j37panel::ThemeChoice newTheme) noexcept { theme = newTheme; }
    j37panel::ThemeChoice getTheme() const noexcept { return theme; }
    void setCurrentTab(int newTab) noexcept { currentTab = newTab; }

    /** True when the selected palette is a dark one. Used by every drawing routine,
        which only ever needs to know dark-or-light rather than which dark.

        Derived from the palette's own panel colour rather than compared against
        ivory, for the same reason the editor derives its flag that way: the USER
        theme is whatever colours the user chose, so a light user palette has to
        answer "light" here the way the ivory panel does. The four stock themes are
        unchanged by the switch - their panel colours are 222, 54, 37 and 34 on this
        scale - and the two of them that are dark still share every dark code path. */
    bool isDarkTheme() const noexcept {
        return j37panel::paletteForTheme(theme).panel.getPerceivedBrightness() < 0.5f;
    }

    void setActivity(float newActivity) noexcept { activity = newActivity; }
    void setDrift(float newDrift) noexcept { drift = newDrift; }
    float phase() const noexcept { return animationPhase; }
    void advanceFrame(float elapsedSeconds) noexcept {
        constexpr float radiansPerSecond = 1.65f;
        animationPhase = std::fmod(animationPhase + radiansPerSecond * elapsedSeconds,
                                   juce::MathConstants<float>::twoPi);
    }

    // Toggle thumbs GLIDE between their stops instead of teleporting: the
    // editor's timer calls updateToggleAnimations() each frame, which eases
    // every tracked switch's position toward its target (a fast-attack
    // exponential glide, settled in about five frames). Toggles the L&F was
    // never told about sit at their true position, so nothing regresses.
    void noteToggle(void *key, bool isOn) {
        const float target = isOn ? 1.0f : 0.0f;
        auto &state = toggleGlides[key];
        if (!state.initialised || std::abs(target - state.position) > 0.5f)
            state.position = target; // first sight / programmatic jump: no spin
        state.target = target;
        state.initialised = true;
    }

    /** Registers which of the nine SOURCE knobs a slider IS, so drawRotarySlider
        can paint that machine's arc, its tracer and its indicator in that
        machine's own colour instead of the panel's single accent.

        The registration has to live HERE rather than in the control list, because
        this class draws every control on the panel and is handed nothing but the
        slider it is drawing - the paint routine has no access to the editor's
        array, and JUCE 9's Component carries no property bag to hang an index on.
        Nine pointers and a nine-step walk: no allocation at paint time, and the
        same answer whether the knob is drawn from the mixer or from a repaint
        nobody asked for. */
    void registerPrincipleKnob(juce::Slider &slider, int principle) noexcept {
        if (juce::isPositiveAndBelow(principle, principleCount))
            principleKnobs[static_cast<std::size_t>(principle)] = &slider;
    }

    /** The principle this slider IS, or -1 when it is not one of the nine. */
    int principleOf(juce::Slider &slider) const noexcept {
        for (int p = 0; p < principleCount; ++p)
            if (principleKnobs[static_cast<std::size_t>(p)] == &slider)
                return p;

        return -1;
    }

    void updateToggleAnimations(float elapsedSeconds) {
        constexpr float timeConstantSeconds = 0.060f;
        const auto coefficient = 1.0f - std::exp(-elapsedSeconds / timeConstantSeconds);
        for (auto &entry : toggleGlides) {
            auto &state = entry.second;
            state.position += (state.target - state.position) * coefficient;
            if (std::abs(state.target - state.position) < 0.005f)
                state.position = state.target;
        }
    }

    float toggleGlide(void *key, bool isOn) const {
        const auto it = toggleGlides.find(key);
        if (it == toggleGlides.end())
            return isOn ? 1.0f : 0.0f; // never noted: draw the honest state
        return it->second.position;
    }

    void drawRotarySlider(
        juce::Graphics &, int, int, int, int, float, float, float, juce::Slider &) override;
    void drawComboBox(juce::Graphics &,
                      int width,
                      int height,
                      bool isButtonDown,
                      int buttonX,
                      int buttonY,
                      int buttonW,
                      int buttonH,
                      juce::ComboBox &) override;

    /** Hardware rocker-switch drawing for the panel's on/off toggles. */
    void drawToggleButton(juce::Graphics &, juce::ToggleButton &, bool, bool) override;

    /** Caption drawing for the panel's text buttons.

        juce::TextButton has no per-button font, so the only way to keep a caption
        inside a fixed-width button is to draw the text here and size the font to
        the button's own width. The preset / A/B row is width-constrained at the
        minimum panel size, so a caption that grows ("A (LIVE) *") used to be
        ellipsised by the default Look and Feel.
    */
    void drawButtonText(juce::Graphics &, juce::TextButton &, bool, bool) override;

    juce::Font getComboBoxFont(juce::ComboBox &) override;
    juce::Font getPopupMenuFont() override;

    /** Where the ComboBox's value Label sits, and its font.

        juce::ComboBox paints its value with an internal juce::Label that this
        callback places - drawComboBox() draws only the field. Positioning the
        Label is what keeps the value printed exactly once; a custom
        drawComboBox that prints the text too shows it twice, slightly offset,
        which is the overlap that made the lists unreadable. */
    void positionComboBoxText(juce::ComboBox &, juce::Label &) override;

    /** The combo value Label's own paint: ink only, no fill. juce::ComboBox
        paints its value with an internal juce::Label, and a Label carrying the
        base LookAndFeel's opaque background would cover the field's drawn
        face - the flat card that made the workflow lists unreadable. */
    void drawLabel(juce::Graphics &, juce::Label &) override;

    // -----------------------------------------------------------------------
    //  THE CAMERA.
    //
    //  Every control on this panel was drawn as if the viewer were hovering
    //  exactly above it, looking straight down. That view does not exist: nobody
    //  ever looks at a console from directly overhead, because they are sitting
    //  in front of it. So the panel has a camera - one, placed above the
    //  panel's CENTRE and set back from its near edge - and each control asks
    //  where it falls in it. Two knobs on the same page are then seen at
    //  different angles, which is the only reason a row of hardware reads as
    //  hardware rather than as a row of discs printed on a board.
    // -----------------------------------------------------------------------

    /** What one control looks like from the camera. */
    struct Perspective {
        juce::Point<float> centre; ///< the control's own centre, in its own coordinates
        float squashX = 1.0f;      ///< horizontal foreshortening, shared across each row
        float squashY = 1.0f;      ///< down the panel: < 1 the nearer the near edge
        float tilt = 0.0f;         ///< 0 dead centre, 1 at a far corner: how edge-on
        float wall = 0.0f; ///< the side wall this angle makes visible, as a fraction of the radius
        float lean =
            0.0f; ///< -1 left of centre, +1 right: which way this control is turned to the light
    };

    /** Where the viewer is standing. Called from paint() with the whole editor.

        The panel's rectangle is stored in the space of its TOP-LEVEL component,
        which is the one space every control can be measured in: a control's own
        bounds always start at (0, 0), so they cannot say where it stands on the
        panel. See perspectiveFor().
    */
    void setPanelCamera(const juce::Component &panel) noexcept;

    /** What one control looks like from the camera.

        @param bounds   the control's rectangle, in the CONTROL's own coordinates
        @param control  the control being drawn - its place in the component tree
                        is what locates it on the panel, never its own size
    */
    Perspective perspectiveFor(juce::Rectangle<float> bounds,
                               const juce::Component &control) const noexcept;

  private:
    /** A component's top-left corner in its top-level component's space.

        The panel and every control go through this, so a control nested inside a
        tab page lands at the same position on the panel as one that is a direct
        child of the editor. */
    static juce::Point<float> offsetToTopLevel(const juce::Component &component) noexcept;

    j37panel::ThemeChoice theme = j37panel::ThemeChoice::ivory;
    int currentTab = 0;
    float activity = 0.0f;              ///< Compressor activity, drives the glow around the knobs.
    juce::Rectangle<float> cameraPanel; ///< The panel, in its top-level component's space.
    const juce::Component *cameraRoot =
        nullptr; ///< The top-level component the camera was measured in.

    // Per-toggle glide state for the sliding thumbs (see noteToggle above).
    struct ToggleGlide {
        float position = 0.0f;
        float target = 0.0f;
        bool initialised = false;
    };
    std::map<void *, ToggleGlide> toggleGlides;
    std::array<juce::Slider *, principleCount> principleKnobs{};
    float drift = 0.0f; ///< Transport drift, drives the fine wobble in the ticks.
    float animationPhase = 0.0f;
    bool flatGaugeMode = true; ///< P4: modern flat 270-degree Gauge (no perspective squash).
};

namespace mibox
{
    using MixBoxLookAndFeel = ::J37LookAndFeel;
}

//==============================================================================
/**
    The IN-TAB look and feel: a second, deliberately different design for the
    lists and the on/off switches that live INSIDE a tab rather than on the deck.

    Why a second LookAndFeel rather than the same one at a smaller size. The
    deck's controls are drawn as the front panel of a machine - a rocker switch
    with a sliding thumb and a lamp, a combo with a heavy recessed bezel. That is
    right for the deck, which IS the machine. Inside a tab the same drawing is
    wrong for three reasons:

      1. SCALE. A tab cell is a knob-sized square. A rocker drawn at that size
         has a 10 px track and a caption that no longer fits, which is exactly
         the crowding the tabs exist to avoid.

      2. ROLE. A switch on the deck is a machine state (BYPASS, POLARITY); a
         switch in a tab is a MODE of the thing beside it (a type selector, a
         list). They should not look like the same kind of control.

      3. LEGIBILITY. A tab's list is read while looking at knobs, so it has to
         read as a compact, flat field with a clear value - like a settings row
         in software - not as a hardware rocker.

    So the in-tab style is deliberately FLATTER and more typographic:

      - lists are a single recessed row with the value left-aligned and a
        slim caret on the right, and the popup menu keeps the panel's colours;
      - on/off switches are a small pill with a sliding dot and an ON/OFF
        word, drawn at whatever size the cell gives them;
      - both use the SAME palette as the rest of the panel, so the tab still
        belongs to the plugin - it is a different drawing, not a different skin.

    It carries its own theme flag for the same reason the deck's does: the
    colours are read live at paint time, so a theme switch recolours everything
    on the same frame with no per-control bookkeeping.
*/
class J37InlineLookAndFeel final : public juce::LookAndFeel_V4 {
  public:
    void setTheme(j37panel::ThemeChoice newTheme) noexcept { theme = newTheme; }
    void setDarkTheme(bool shouldUseDarkTheme) noexcept {
        theme = shouldUseDarkTheme ? j37panel::ThemeChoice::charcoal : j37panel::ThemeChoice::ivory;
    }

    /** The list drawing: a flat recessed field. */
    void drawComboBox(juce::Graphics &,
                      int width,
                      int height,
                      bool isButtonDown,
                      int buttonX,
                      int buttonY,
                      int buttonW,
                      int buttonH,
                      juce::ComboBox &) override;

    /** The popup's own geometry, so the in-tab lists open a compact menu rather
        than the deck's tall rows. */
    juce::Font getComboBoxFont(juce::ComboBox &) override;
    juce::Font getPopupMenuFont() override;

    /** Value placement for the in-tab lists: left-aligned like a settings row,
        clear of the caret (see J37LookAndFeel's note for why this exists). */
    void positionComboBoxText(juce::ComboBox &, juce::Label &) override;

    /** The panel's own height, so an in-tab list's text inset can follow the
        window exactly as a deck list's does. The two list styles are drawn by
        two look-and-feels and the inset is solved from the panel, so both of
        them have to be told how tall it is - set from paint(), where the deck's
        own camera is set, for the same reason: it is the panel's size that
        decides, and the panel has one size at paint time. */
    void setPanelBounds(const juce::Component &panel) noexcept { panelHeight = panel.getHeight(); }

    /** Ink-only value Label paint, matching the deck style's (no fill card). */
    void drawLabel(juce::Graphics &, juce::Label &) override;

    /** The tab's on/off control, drawn on the SAME plate as its lists and keys.

        It used to be a small pill floating in a cell whose neighbours were a
        30 px recessed list and a 30 px key, so a page with three kinds of control
        showed three different sizes on one row - and the pill's own 16 px track
        read as the smallest thing on the page. One plate, one inset, three kinds
        of content: that is what makes a tab read as one instrument.
    */
    void drawToggleButton(juce::Graphics &, juce::ToggleButton &, bool, bool) override;

    /** The tab's keys (LOAD MODEL, PARAMETERS, USER THEME) on the same plate as
        its lists and switches. Without these two overrides a juce::TextButton
        inside a tab was drawn by LookAndFeel_V4's default - a flat blue-grey
        slab, at a different inset and a different corner radius from the field
        beside it. */
    void drawButtonBackground(juce::Graphics &,
                              juce::Button &,
                              const juce::Colour &backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;
    void drawButtonText(juce::Graphics &, juce::TextButton &, bool, bool) override;

  private:
    j37panel::ThemeChoice theme = j37panel::ThemeChoice::ivory;
    int panelHeight = 0; ///< The panel the lists stand on; 0 until the first paint.
};

// The panel's two counts and its text - the knob table and the sentence every
// parameter shows - are Source/GUI/PanelText.h: `controlCount` and the table that
// is one row per control are one list seen twice, and this header is included here
// because the class below sizes its sliders, labels and attachments from the count.
#include "GUI/PanelText.h"

// -----------------------------------------------------------------------------
//  The preset list, and the one thing a plain ComboBox cannot do.
//
//  juce::ComboBox reports a change only when the id CHANGES: choosing the entry
//  that is already selected sends nothing at all. That is exactly the gesture the
//  deck needs, though - a preset that has been edited (the badge says so) is put
//  back by picking it again from the list - and a stock ComboBox made that
//  gesture silently do nothing, so the only way back to a factory sound was to
//  choose another preset first and then return.
//
//  showPopup() is virtual (juce_ComboBox.h), so this class shows the same list
//  itself and reports EVERY pick - including the one that was already selected -
//  to one callback. The box's own selection is written without a notification:
//  the callback is the single path, so a preset cannot be applied twice.
// -----------------------------------------------------------------------------
class PresetComboBox final : public juce::ComboBox
{
  public:
    /** Called with the picked item's id, every time the list is used. */
    std::function<void (int)> onItemPicked;

    void showPopup() override
    {
        if (! isEnabled() || getNumItems() == 0)
            return;

        const auto selectedId = getSelectedId();

        juce::PopupMenu menu;
        for (int i = 0; i < getNumItems(); ++i)
        {
            const auto id = getItemId (i);
            menu.addItem (id, getItemText (i), true, id == selectedId);
        }

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                                .withMinimumWidth (getWidth()),
                            [safe = SafePointer<PresetComboBox> (this)] (int result)
                            {
                                if (safe == nullptr)
                                    return;

                                safe->hidePopup();

                                if (result <= 0)
                                    return;

                                safe->setSelectedId (result, juce::dontSendNotification);

                                if (safe->onItemPicked != nullptr)
                                    safe->onItemPicked (result);
                            });
    }
};

class FirstAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer {
  public:
    explicit FirstAudioProcessorEditor(FirstAudioProcessor &);
    ~FirstAudioProcessorEditor() override;

    void paint(juce::Graphics &) override;
    void resized() override;

    /** The standalone's title bar is drawn by JUCE, not by Windows, so the icon
        the executable carries never reaches it. This is where the panel hands
        the window the brand mark the rest of the desktop already shows. */
    void parentHierarchyChanged() override;

  private:
    /** A load key that is also a file drop target. The three file pickers already
        own the validation, the status line and the folder memory; this only gives
        the same path a second entrance, so a model or an IR can be dropped on the
        key that loads it instead of walking a chooser. */
    class FileDropButton final : public juce::TextButton,
                                 public juce::FileDragAndDropTarget {
      public:
        using juce::TextButton::TextButton;

        /** Whether this key wants the dragged files. Set with the same extension
            test the chooser uses, so a dropped folder or a .txt neither lights
            the key nor reaches the loader. */
        std::function<bool(const juce::StringArray &)> acceptsFiles;
        std::function<void(const juce::File &)> onFileDropped;

        bool isInterestedInFileDrag (const juce::StringArray &files) override {
            return acceptsFiles != nullptr && acceptsFiles(files);
        }

        void fileDragEnter (const juce::StringArray &, int, int) override {
            setDragActive(true);
        }

        void fileDragExit (const juce::StringArray &) override {
            setDragActive(false);
        }

        void filesDropped (const juce::StringArray &files, int, int) override {
            setDragActive(false);

            if (! files.isEmpty() && onFileDropped != nullptr)
                onFileDropped(juce::File(files[0]));
        }

        void paintOverChildren (juce::Graphics &g) override {
            if (! dragActive)
                return;

            // The ring is drawn in the button's own text colour, so it follows
            // every theme and every inked caption without a second palette rule.
            g.setColour(findColour(juce::TextButton::textColourOffId));
            g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(2.0f), 4.0f, 2.0f);
        }

      private:
        void setDragActive (bool shouldBeActive) {
            if (dragActive == shouldBeActive)
                return;

            dragActive = shouldBeActive;
            repaint();
        }

        bool dragActive = false;
    };

    class LevelMeter final : public juce::Component {
      public:
        LevelMeter(juce::String meterTitle, juce::String meterSubtitle);

        /** Feeds the four loudness views plus the equal-weighted combination, all in dB. */
        void setLoudness(float peakDbIn,
                         float rmsDbIn,
                         float lufsIn,
                         float vuDbIn,
                         float combinedDbIn,
                         bool clipping);

        void setDarkTheme(bool shouldUseDarkTheme) noexcept { darkTheme = shouldUseDarkTheme; }

        /** Stops the meter's ballistics and repaints while it cannot be seen.
            The editor calls this when the parameter sheet covers the panel; the
            meter keeps its last reading, so reopening the sheet does not make it
            jump through a stale history. */
        void setActive(bool shouldBeActive);

        /** The height this meter actually uses at a given cell width: the title
            block, the dial and the five readout rows. The editor sizes its row from
            this rather than from a fixed share of the panel, so a tall LEVELS panel
            stops leaving an empty framed card above a 60 px dial. */
        static int preferredHeightForWidth (int width);

        /** The type scale the paint routine uses, exposed so the preferred height is
            measured with the same numbers the paint will draw. */
        static float textScaleForWidth (int width);

        void paint(juce::Graphics &) override;

      private:
        juce::String title;
        juce::String subtitle;
        bool darkTheme = false;
        bool active = true;
        bool modernBarStyle = true; ///< P5 (§3.5): modern stereo bar pairs + peak hold + tabular rows.

        // The four independent loudness views, in dB. They are kept separately as well
        // as combined so the meter can show the spread between them: that spread is
        // itself useful information (a big peak-to-LUFS gap means a very dynamic signal).
        float peakDb = -70.0f;
        float rmsDb = -70.0f;
        float lufs = -70.0f;
        float vuDb = -70.0f;
        float combinedDb = -70.0f;
        bool clipping = false;

        // Smoothed display values, so the numbers move like a meter instead of flickering.
        float displayedRms = -70.0f;
        float displayedLufs = -70.0f;
        float displayedVu = -70.0f;
        float displayedCombined = -70.0f;
        float peakHoldDb = -70.0f;
        float peakHoldTime = 0.0f;
        std::chrono::steady_clock::time_point lastUpdate{};
    };

    /** Vertical gain-reduction bar for one glue compressor stage. */
    class CompressorMeter final : public juce::Component {
      public:
        CompressorMeter(juce::String meterTitle, juce::String stageCaption);
        void setDarkTheme(bool shouldUseDarkTheme) noexcept { darkTheme = shouldUseDarkTheme; }
        void setActive(bool shouldBeActive);
        void setReduction(float reductionDb, float activity);
        void paint(juce::Graphics &) override;

      private:
        juce::String title;
        juce::String caption;
        bool darkTheme = false;
        bool active = true;
        float displayedDb = 0.0f; // Smoothed reduction, always <= 0.
        float activity = 0.0f;
        std::chrono::steady_clock::time_point lastUpdate{};
    };

    /** The saturation mix, read as a strip: one recessed cell per principle,
        each filled from the bottom by that machine's share of the NORMALISED
        mix. Nine knobs show what was dialled; this shows what the core is
        actually running, which after normalisation is a different thing - and
        it shows it in the panel's own material rather than as a number to
        read. Lives in the member band under the MIX page's two rows. */
    class MixBar final : public juce::Component {
      public:
        MixBar() = default;

        /** The nine shares, already normalised by the caller to the same sum
            the core normalises to, in principleColour's order - plus the TOTAL
            those shares were normalised FROM, which is how hard the saturation
            is actually running. The nine cells always read 100 % between them,
            so without the total the strip would claim the mix is full even with
            every SOURCE knob at zero. */
        void setShares(const std::array<float, principleCount> &newShares, float newTotal);

        void setDarkTheme(bool shouldUseDarkTheme) noexcept {
            darkTheme = shouldUseDarkTheme;
            repaint();
        }

        void paint(juce::Graphics &) override;

      private:
        std::array<float, principleCount> shares{1.0f};
        float total = 1.0f; ///< the sum the shares were normalised FROM: the saturation amount
        bool darkTheme = false;
    };

    /** Small deck badge artwork for the active factory preset. The atlas and
        processor preset indices both follow CMake's FACTORY_PRESET_FILES order;
        non-factory states use the product mark as a stable fallback. */
    class PresetArtworkBadge final : public juce::Component {
      public:
        explicit PresetArtworkBadge (FirstAudioProcessor& p) : processor (p) {}
        void paint (juce::Graphics&) override;

      private:
        FirstAudioProcessor& processor;
    };

    struct RenderOrb {
        juce::Point<float> position;
        float radius = 0.0f;
        juce::Colour colour;
    };

    struct EditorLayout {
        juce::Rectangle<int> header;
        juce::Rectangle<int> deck;
        juce::Rectangle<int> controls;
        juce::Rectangle<int> meters;
    };

    /** What the knob strip's solve hands the bands that come after it: the grid the
        live page's knobs were laid out in, the member band's own cell width and top
        edge, and which page is live - the flags the member band, the visibility pass
        and the mix bar all read.

        It is a struct because those three used to be one body's LOCALS, so the knob
        strip's arithmetic was reachable from a place where the strip had not run yet.
        Passing the solved geometry is what makes that order a thing the compiler
        checks instead of a thing a comment promises. */
    struct ControlGeometry {
        juce::Rectangle<int> grid;
        int cellWidth = 0;
        int memberRowY = 0;
        bool settingsTab = false;
        bool autotuneTab = false;
        bool delayTab = false;
        bool characterTab = false;
        bool frontEndTab = false;
        bool vinylTab = false;
        bool shapersTab = false;
        bool inEqTab = false;
        bool outEqTab = false;
        bool basicTab = false;
        bool machineTab = false;
        bool mixTab = false;
        bool compressorTab = false;
    };

    // One hundred controls, split across twenty-three tab pages of at most one
    // row, in signal-flow order: consecutive slices of one chain, read
    // left to right. The page map lives in tabSpecs in the .cpp, and the three
    // large family buttons above the bar (TAPE / FX / SETUP) group those
    // pages.
    //
    // The grid sizes its own row count from the active tab, so it neither grows
    // nor jumps when the user switches tabs.
    //
    // The count this strip is sized by is `controlCount`, declared above the
    // class rather than inside it: the control table in the .cpp sizes itself
    // from the same number and is at file scope, so the count has to be visible
    // to both. See the note above it for what the count is, and for why the
    // arrays are sized from a name instead of a literal.
    // The MEMBER BAND's four columns - the strip a page's own combos and pills
    // are laid out in (see placeDeckSwitch). The knob strip above it does NOT use
    // this: its column count is solved per page from the space the page's knob
    // count leaves, because a knob's disc is capped by its cell's shorter side
    // and a fixed four columns made every page with six or seven knobs a pair of
    // half-height rows and half-size knobs.
    static constexpr int tabColumns = 4;
    // Twenty-two pages under three large families (TAPE / FX / SETUP).
    static constexpr int numTabs = 23;
    // The deck's dust population is the header's, so the two cannot drift apart:
    // the world in GUI/DeckDust.h is what the timer steps and this is how many
    // snapshots the paint routine copies out of it.
    static constexpr std::size_t decorativeOrbCount =
        static_cast<std::size_t>(j37panel::dust::orbCount);

    // Header grid dimensions for the two engine-switch rows and language selector.
    //  Six engine-switch columns remain intact; the LEVELS visibility switch takes
    //  the free third cell on the second row alongside THEME, RND and language.
    static constexpr int headerColumnCount = 6;
    static constexpr int headerColumnWidthMinimum = 62;
    //  GLUE COMP's caption and its state lamp share one label band. At 74 the
    //  caption ran under the lamp - the green dot landed in the last letter of
    //  OSCRING and GLUE COMP. 88 leaves the longest caption its own words and a
    //  clear gap before the lamp; the grid still ends well short of the GUIDE key
    //  at every supported width.
    static constexpr int headerColumnWidthMaximum = 88;
    static constexpr int headerColumnGap = 6;
    static int headerColumnWidthFor (int headerWidth) noexcept;

    //  The switch rows are six pixels taller than before. The offsets keep them
    //  inside the 84 px header with a clear gap before the status badge.
    static constexpr int headerSwitchHeight = 28;
    // The GUIDE key beside the title: one cell of the smallest grid.
    static constexpr int headerGuideKeyWidth = 62;
    static constexpr int headerRowOneOffset = 4;
    static constexpr int headerRowTwoOffset = 34;
    static constexpr int headerStatusOffset = 65;
    static constexpr int headerStatusHeight = 16;
    /** The renderer caption on the brand row, wide enough for the longest form the
        caption can take - "BACKEND  CPU (VULKAN PENDING)" - at its own 8.5 pt, and
        ending one gap before the switch grid so the two can never meet. */
    static constexpr int rendererCaptionWidth = 190;

    void timerCallback() override;
    void createDecorativePhysics();
    void applyTheme();

    /** RND's whole body: one normalized draw per parameter, so a choice lands on a
        whole entry and a switch on one of its two states without this having to
        know which control is which type. */
    void randomiseAllParameters();

    /** Applies one of j37panel::uiScaleStops and remembers it for this machine.
        The panel's layout is responsive, so a stop is a real window size rather
        than a transform applied to a window the host still believes is 100 %;
        labels that go through styleLabel() follow the same factor. */
    void applyUiScale (int percent);

    /** The factor the panel is currently drawn at, as a multiplier (1.0 = 100 %). */
    float uiScale() const noexcept { return static_cast<float> (uiScalePercent) / 100.0f; }

    /** The caption size styleLabel() would use for a base size at the current
        scale. One place, so a label recoloured after a scale change cannot keep
        a size from a different panel. */
    float uiFontSize (float baseSize) const noexcept;

    /** Re-applies the recorded base sizes after a scale change. */
    void applyUiScaleToLabels();

    /** Writes the panel's remembered appearance - the theme choice and the USER
        palette - to the machine-wide preferences file (Source/GUI/EditorPreferences.h).

        Called when the theme key is pressed, so a choice survives even without a
        teardown, and again from the destructor, which is the editor's last chance to
        catch a USER palette that was edited but never re-selected. Not in applyTheme():
        that runs on every colour drag, and a drag would then write the file per
        mouse-move. */
    void rememberPanelAppearance();

    /** Opens the USER THEME window, building it on first use (Source/GUI/UserThemeWindow.h).

        Not one of the constructor's phases: nothing in the panel is built from it, and
        the layout harness checks that the phase block and the constructor agree. The
        window is kept for the session and HIDDEN on close, so reopening it is a
        setVisible rather than fifteen fresh rows. */
    void openUserThemeWindow();
    EditorLayout getEditorLayout() const;

    // -------------------------------------------------------------------------
    //  The bands resized() places, in the order it calls them.
    //
    //  resized() was one 1,561-line body: the header's grid, the deck's seven bands,
    //  the tab bar, the knob strip's solve, the member band, the visibility pass, the
    //  meters and the DEBUG overlap sweep, with every local visible to all of them.
    //  It is one call per band now, and each band is a function handed what it reads -
    //  the rectangle it owns, or the geometry the strip solved - so a band can be read
    //  on its own and an edit to one cannot reach another's locals.
    //
    //  The order is the order the single body had, and two of those steps are load
    //  bearing rather than incidental:
    //
    //    * placeHeader() runs before placeTabMembers(): the header's grid places the
    //      LANGUAGE caption right-aligned, and the SETTINGS page's own branch puts it
    //      back to the left, which only means anything in that order.
    //    * verifyPanelHasNoOverlaps() runs LAST, on the bounds every band above has
    //      just written - see its own note.
    //
    //  Nothing was retyped on the way out: each band's statements are the same
    //  statements in the same order, which is what keeps the layout harness's seven
    //  cut fragments the panel's own arithmetic.
    // -------------------------------------------------------------------------
    void placeHeader(juce::Rectangle<int> header);
    void placeDeck(juce::Rectangle<int> deck);
    void placeControls(const EditorLayout &layout);
    void placeTabBar(const juce::Rectangle<int> &controlsPanel);

    /** Lays the live page's knob strip out and returns the geometry the bands below
        measure in. The one band that hands anything on. */
    ControlGeometry placeControlStrip(const EditorLayout &layout);

    void updateTabVisibility(const ControlGeometry &geometry);
    void placeTabMembers(const ControlGeometry &geometry);
    /** The MACHINE page's ten TYPE lists, placed by the room their own page has. */
    void placeMachineSelectors(const ControlGeometry &geometry);

    /** A tab member - a combo or a pill that is not a knob - in the member band's own
        cell arithmetic (the four columns above). It was a lambda inside resized(),
        which is why it is still called what that lambda was called. */
    void placeDeckSwitch(const ControlGeometry &geometry,
                         juce::Label &label,
                         juce::Component &box,
                         int column,
                         int columnsWide,
                         const juce::String &caption);

    void placeMeters(const EditorLayout &layout);
    void verifyPanelHasNoOverlaps() const;

    /** The rectangle the spectrum curve is drawn in: the MODELS page's member band,
        fourth column, in the geometry paint() draws that band with.

        ONE definition, called by paint() to draw into it and by the timer to
        INVALIDATE it. Two copies of this arithmetic is exactly how the status pill
        kept the old 92 px cell and overhung its own band by 72 px - the pill was
        drawn from one copy of the grid and invalidated from another. */
    juce::Rectangle<int> shapersSpectrumBounds() const;

    // -------------------------------------------------------------------------
    //  The constructor's phases, in the order it calls them.
    //
    //  The constructor was one 2,245-line function: the window's size, the whole
    //  panel's worth of controls, every attachment and every handler, with nothing
    //  between them to say where one part ended and the next began. Each phase
    //  below is one part of that build, moved out whole - the statements are the
    //  same statements in the same order, so the panel is built exactly as it was.
    //
    //  One rule holds the order together: a phase may rely on the phases BEFORE it
    //  having run, and on nothing else. Anything a later phase needs that an earlier
    //  one computed is reached through a member, or recomputed, exactly as the old
    //  single body did. Set the size first (setSize() runs resized()), read the
    //  control table second, attach the controllers third, and start the timer last.
    // -------------------------------------------------------------------------
    void setUpWindowAndSize();
    void createDebugInspector();
    void setUpLanguageAndTuning();
    void setUpTooltipsAndPhysics();
    void stylePanelLabels();
    void setUpControlStrip();
    void setUpTabButtons();
    void setUpDeckSelectors();
    void setUpTopSwitches();
    void setUpOversamplingAndInstrument();
    void setUpVinylSelectors();
    void setUpTransportRow();
    void setUpDelayRow();
    void setUpModeSwitches();
    void setUpSettingsSwitches();
    void setUpModelButtons();
    void setUpInlineLists();
    void setUpEqCornerSwitches();
    void setUpPresetBar();
    void addDeckControlsToPanel();
    void setUpSceneAndMeters();
    void setUpV4Shell();
    void updateLevelsVisibility();
    void setUpOpenGlRendering();
    void setLevelsVisible (bool visible);
    /** The last phase: the interface sounds are attached once every control they
        watch exists and every existing handler is installed, and the timer that
        polls them starts here. Called after setUpOpenGlRendering() rather than
        beside the other setup helpers below, because it closes the build. */
    void finishConstruction();

    /** Brings up the native scene adapter the build can honour (sokol today),
        attached to the deck component, or does nothing when the selected
        backend has no scene-capable adapter - in which case the CPU painter
        stays the deck's renderer, exactly as before. Called on the paths that
        used to early-return for every non-OpenGL backend. */
    void setUpNativeScene();

    /** Releases the native scene adapter, if one is up: the deck's surface
        returns to JUCE's software paint, which has been under it the whole
        time. Safe to call when there is none. */
    void shutDownNativeScene();

    /** Builds the deck's SceneFrame on the message thread and hands it to the
        native adapter. No-op when no adapter is presentable. */
    void submitNativeSceneFrame();
    void serviceGraphicsAndNativeScene (bool phoneLayout);

    /** The adapter's configuration for the deck's CURRENT bounds - shared by
        setup and resize so the swapchain size cannot drift from the component. */
    j37::render::NativeRenderer::Config nativeSceneConfig() const;

    /** Applies a renderer chosen on SETTINGS: the OpenGL scene and the panel's own
        context come up, or both are released and the software painter draws the
        transport. Also rewrites the header caption, because that caption is the
        user's only confirmation of what actually came up. */
    void applyRenderBackend(j37::render::Backend backend);

    /** Invalidates the surfaces the timer ANIMATES: the visible knobs, the panel's
        switches, the deck's own reel and particles, and the header's status lamp.

        Called from timerCallback() every second tick. The whole point is that it
        repaints a bounded set of rectangles rather than the editor: a whole-panel
        invalidation every frame is what used to bury an open combo popup under
        the panel's own repaints, and the panel's animated content is a small
        fraction of its area. */
    void repaintAnimatedSurfaces();

    /** The machine-state badge: the lamp's reach and the caption, and nothing behind
        them. Shared with repaintAnimatedSurfaces() so the lamp cannot be drawn on
        one rectangle and invalidated on another. */
    juce::Rectangle<int> statusBadgeBounds() const;

    /** The header's offscreen render harness (tests/header_render.cpp) paints this
        editor into a juce::Image and measures the badge on the pixels: the box, the
        LEVELS switch it follows, the caption's own text and the page on screen.
        Those are facts this panel already holds, and a render test that re-derived
        them could agree with itself while disagreeing with the paint routine it is
        checking - so the harness reads them here instead. A friend rather than more
        public surface: nothing outside a render test needs to reach the label. */
    friend struct J37HeaderRenderProbe;

    /** Sizes the caption to its own words, in the header's second row where LEVELS
        ON/OFF ends. It reads STEREO / REAL TIME or BYPASSED / DRY and a language
        switch changes both, so the badge is re-measured rather than handed the rest
        of the row. */
    void placeStatusBadge();

    /** The software reel's top-right corner while the 3D scene is not live. */
    juce::Rectangle<int> deckAnimationBounds() const;

    /** The rectangle the drifting dust is mapped into, repainted separately from the reel. */
    juce::Rectangle<int> deckParticleBounds() const;

    /** Invalidates every mote's own footprint. The dust crosses the whole deck now,
        so its corridor is no longer a cheap strip to repaint. The rectangle comes
        from j37panel::dust::orbInvalidation, which is also what paint() draws. */
    void repaintDeckParticles();

    // Shared by the constructor and by resized(): the knob-grid section captions
    // are created while laying out, so a constructor-local helper was out of scope
    // there and the build failed to compile (C2065 on `styleLabel`).
    void styleLabel(juce::Label &label,
                    const juce::String &text,
                    float size,
                    juce::Colour colour,
                    bool bold,
                    juce::Justification justification);

    // ---------------------------------------------------------------------
    //  Language and tooltips.
    //
    //  setTip() is what every tooltip in this panel goes through, rather than
    //  Component::setTooltip directly. It does two things: it translates the
    //  English through the current language table, and it REMEMBERS the English
    //  against the component. The remembering is the whole point - a tooltip is
    //  set once, in the constructor, and changing the language has to put the
    //  new text back on all thirty-three of them. Without the record there is
    //  nothing to re-apply from, because by then the English has been replaced
    //  by the translation and the original cannot be recovered from the
    //  component. So the English is kept, and updateTooltips() replays it.
    // ---------------------------------------------------------------------
    // juce::SettableTooltipClient, not juce::Component: setTooltip is on the
    // mixin, and Component itself has no such method. (TooltipClient alone is
    // not enough either - that is the read-only half, getTooltip with no
    // setter.) Every component this panel gives a tooltip to derives from
    // SettableTooltipClient.
    void setTip(juce::SettableTooltipClient &component, const juce::String &english);

    // The knob variant: registers the sentence alone (its translation key) and
    // shows it with the shared interaction hints appended, each half translated
    // independently so a language switch re-renders both.
    void setTippedSentence(juce::SettableTooltipClient &component,
                           const juce::String &englishSentence,
                           const juce::String &englishHints);
    void updateTooltips();

    /** Loads the translation table for `languageIndex` (0 = English, 1 = Ukrainian)
        from the embedded Source/Translations data, installs it as JUCE's current
        mappings, and re-applies every tooltip. */
    void applyLanguage(int languageIndex);

    // Tabs. The grid used to be one five-row block of all twenty-one knobs with three
    // small section captions floating in the gaps above rows 3 and 4 - which is to
    // say, on top of the rows of knobs above them. The captions are gone and the
    // three groups are real tabs, so only the active tab's controls are on screen
    // and each group has a whole grid to itself.
    void setCurrentTab(int newTab);

    /** A press on a tab button. A press on the page that is ALREADY showing
        freezes it instead of re-selecting it: see frozenTab. */
    void handleTabPress(int tab);

    /** True while the page on screen is frozen - its controls are disabled until
        the same tab is pressed again or another page is opened. */
    [[nodiscard]] bool isCurrentPageFrozen() const noexcept { return frozenTab == currentTab; }

    /** Re-applies the freeze to the page's controls, its switches and its caption.
        Called by setCurrentTab (which thaws first) and by handleTabPress. */
    void applyFrozenPage();

    /** The page members that are not knobs - the deck's selectors, the equaliser
        switches, the engine preferences and the three file loaders - in the same
        set updateTabVisibility() shows and hides. */
    std::vector<juce::Component*> tabMemberComponents();

    // The three tab families select the visible page range and its first page.
    /** Filters the tab bar to one family, and optionally opens that family's
        first page. A click on the family button passes `openFirstPage`, because
        a family press means "take me there": the page range test alone left the
        old page selected whenever it happened to sit inside the new family's
        index span, which is how SETUP stayed lit after pressing FX. */
    void setTabFamily (int newFamily, bool openFirstPage = false);
    void styleTabButtons();

    void refreshPresetList();
    void refreshUserPresetList();
    void updateWorkflowButtons();
    bool keyPressed(const juce::KeyPress &) override;

    /** Opens or closes the parameter sheet, building it on first use. Not one of
        the constructor's phases: nothing in the panel is built from it, and the
        layout harness checks that the phase block and the constructor agree. */
    void toggleParameterSheet();
    void toggleHelpSheet();
    void togglePresetBrowser();
    void toggleMixBoxRack();

    // =========================================================================
    //  Mix Box V4 Main UI Shell (P2-P5, P7-P9, P11).
    // =========================================================================
    void layoutV4Shell();
    void hideV4OnlyWidgets();
    void paintV4Shell (juce::Graphics& g);
    void syncV4RackFromProcessor();
    void selectV4RackEntry (int index, bool openPortraitDetail = false);
    void toggleV4BypassAt (int index);
    void addV4Insert (mibox::ModuleKind kind);
    void removeV4SelectedInsert();
    void moveV4Selected (int delta);
    void reorderV4Card (int fromIdx, int toIdx);
    void resetV4CoreOrder();
    void resetV4SelectedModule();
    void toggleV4Drawer (int drawerKind);
    void updateV4SelectionWidgets();
    void loadV4EqFromApvts (int instance);
    void pushV4EqToApvts (const mibox::ParametricEqParams& next);
    void syncV4EqDockedControls();
    void applyV4EqDockedControls();
    void configureV4InsertSliders (mibox::ModuleKind kind, int instance);
    juce::String v4SelectedMixParamId() const;
    float v4ReadApvtsDenorm (const juce::String& id, float fallback) const;
    void v4SetApvtsDenorm (const juce::String& id, float value);
    void v4BeginGesture (const juce::String& id);
    void v4EndGesture (const juce::String& id);
    void styleV4ShellWidgets (const j37panel::UiPalette& palette);
    bool v4SelectedIsInsert() const noexcept;
    bool v4SelectedIsEq() const noexcept;
    void refreshV4PresetPillCaption();

    struct V4RackItem
    {
        mibox::ChainEntry entry;
        mibox::InsertZone zone = mibox::InsertZone::mid;
    };

    struct V4DrawerBackdrop final : public juce::Component
    {
        juce::Colour fillColour { 0xff1b212b };
        juce::Colour borderColour { 0xff34d399 };
        juce::Colour titleColour { 0xff34d399 };
        juce::String titleText;

        void paint (juce::Graphics& g) override
        {
            auto rf = getLocalBounds().toFloat();
            g.setColour (fillColour);
            g.fillRoundedRectangle (rf, 10.0f);
            g.setColour (borderColour);
            g.drawRoundedRectangle (rf.reduced (0.5f), 10.0f, 1.25f);
            g.setColour (titleColour);
            g.setFont (j37panel::panelFont (12.0f, juce::Font::bold));
            g.drawText (titleText, 14, 12, getWidth() - 96, 26,
                        juce::Justification::centredLeft, true);
        }
    };

    bool v4ShellActive = true;
    std::unique_ptr<V4DrawerBackdrop> v4DrawerBackdrop;
    juce::TextButton v4EngineButton{"ENGINE"};
    juce::TextButton v4SettingsButton{"SETTINGS"};
    juce::TextButton v4IoSheetButton{"I/O"};
    juce::TextButton v4DrawerCloseButton{"CLOSE"};
    std::unique_ptr<mibox::ui::RackStripComponent> v4RackStrip;
    juce::TextEditor v4PickerSearch;
    std::array<juce::TextButton, 3> v4PickerZoneButtons;
    mibox::InsertZone v4PickerTargetZone = mibox::InsertZone::post;
    std::array<juce::TextButton, 6> v4PickerButtons;
    juce::TextButton v4BackButton{"< CHAIN"};
    std::array<juce::TextButton, j37panel::maxContainerSubViews> v4SubViewButtons;
    juce::Slider v4ModuleMixSlider;
    juce::Label v4ModuleMixLabel{{}, "MIX"};
    juce::TextButton v4MoveLeftButton{"<"};
    juce::TextButton v4MoveRightButton{">"};
    juce::TextButton v4BypassInsertButton{"BYPASS"};
    juce::TextButton v4RemoveInsertButton{"REMOVE"};
    juce::TextButton v4ResetModuleButton{"RESET"};
    juce::TextButton v4ResetOrderButton{"RESET ORDER"};
    std::unique_ptr<mibox::ui::ParametricEqComponent> v4EqView;
    juce::ComboBox v4EqTypeBox;
    juce::TextButton v4EqAddBandButton{"+ BAND"};
    juce::TextButton v4EqRemoveBandButton{"- BAND"};
    juce::TextButton v4EqFlatButton{"FLAT"};
    juce::Slider v4EqFreqSlider;
    juce::Slider v4EqGainSlider;
    juce::Slider v4EqQSlider;
    juce::Slider v4EqOutSlider;
    std::array<juce::Label, 6> v4InsertLabels;
    std::array<juce::Slider, 6> v4InsertSliders;
    std::vector<juce::String> v4ActiveInsertParamIds;
    std::array<juce::Label, 4> v4MasterLabels;
    std::array<juce::Slider, 4> v4MasterSliders;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4>
        v4MasterAttachments;
    std::vector<V4RackItem> v4RackEntries;
    int v4SelectedIndex = 1; // 02 · TAPE on open so the 3D metallic deck + tape controls shine immediately
    std::array<int, j37panel::numContainers> v4SubViewPerContainer{};
    bool v4PickerOpen = false;
    bool v4AllExpanded = false;
    bool v4PortraitDetailOpen = false;
    int v4ActiveDrawer = 0; // 0 = closed, 1 = ENGINE, 2 = SETTINGS
    bool v4UpdatingDockedEq = false;
    mibox::ui::V4ShellBounds v4Bounds{};
    juce::String v4LastChainSignature;

    // Declared FIRST so it is destroyed LAST, after every other member below has
    // gone: the teardown trace then covers the window's children, look-and-feels
    // and GL contexts, not only the destructor body. `begin()` is called at the
    // top of that body; nothing is armed before the editor starts being destroyed.
    j37diag::TeardownScope teardownTrace;

    FirstAudioProcessor &audioProcessor;
    PresetArtworkBadge presetArtworkBadge;
    J37LookAndFeel customLookAndFeel;
    // The second, deliberately different design for the lists and switches that
    // live INSIDE a tab. See the class comment for why it is a separate LookAndFeel
    // rather than the deck's at a smaller size.
    J37InlineLookAndFeel inlineLookAndFeel;

    // Tooltips (set with setTooltip on the workflow controls) only render while a
    // TooltipWindow instance exists; without one the calls are silent no-ops.
    // A shared instance is required for any setTooltip text to show, and it is the
    // PANEL's window rather than JUCE's: j37panel::DwellTooltipWindow applies the
    // third of a second on every change of control, where the base class applies
    // it only to the first (Source/GUI/TipDwell.h has the branch and the fix).
    // SharedResourcePointer default-constructs it; the window's own delay is set to
    // 0 in the editor's constructor so the dwell lives in exactly one place.
    juce::SharedResourcePointer<j37panel::DwellTooltipWindow> tooltipWindow;

    // component -> the English it was given, so updateTooltips() has something to
    // replay. A vector rather than a map: the order tooltips were set in is the
    // order they are refreshed in, and nothing here needs lookup by key.
    struct TooltipSource {
        juce::SettableTooltipClient *component;
        juce::String english;
        juce::String englishHints;
    };
    std::vector<TooltipSource> tooltipSources;

    juce::Label languageLabel{{}, "LANGUAGE"};
    juce::ComboBox languageBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> languageAttachment;
    juce::ComboBox tuningTonicBox;
    juce::ComboBox tuningModeBox;
    // AUTOTUNE owns six knobs: depth, speed, range, octave, tolerance and gate.
    // They are its own array, like the compressor's six, because they carry their
    // own ranges and readouts and are not part of the generic control table. There
    // is no switch: TUNE AMOUNT at zero is off.
    static constexpr int autoTuneControlCount = 6;
    std::array<juce::Slider, autoTuneControlCount> autoTuneControls;
    std::array<juce::Label, autoTuneControlCount> autoTuneControlLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>,
               autoTuneControlCount> autoTuneAttachments;
    std::array<juce::Slider, 6> compressorControls;
    std::array<juce::Label, 6> compressorControlLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 6>
        compressorAttachments;
    juce::Label tuningTonicLabel;
    juce::Label tuningModeLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> tuningTonicAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> tuningModeAttachment;

    std::array<juce::Slider, controlCount> controls;
    std::array<juce::Label, controlCount> controlLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, controlCount>
        controlAttachments;

    juce::ComboBox tapeTypeBox;
    juce::ComboBox valveTypeBox;
    // The three valve-family circuits' own voice lists: PENTODE, TRIODE and
    // TRANSISTOR each re-voice the curve their SOURCE knob blends in, exactly the
    // way VALVE TYPE voices the valve.
    juce::ComboBox pentodeTypeBox;
    juce::ComboBox triodeTypeBox;
    juce::ComboBox transistorTypeBox;
    juce::ComboBox transformerTypeBox;
    juce::ComboBox digitalTypeBox;
    juce::ComboBox vinylTypeBox;
    juce::ComboBox vinylSpeedBox;
    juce::ComboBox speedBox;
    juce::ComboBox instrumentBox;
    // The three selectors that describe how the record was made, what plays it
    // and what reads it. They sit on the VINYL tab beside the record's own
    // faults, because together they are the story of one record: what was cut,
    // what it is played on, what is reading it, and what is wrong with it.
    juce::ComboBox vinylGenerationBox;
    juce::ComboBox vinylTurntableBox;
    juce::ComboBox vinylCartridgeBox;
    juce::Label vinylGenerationLabel;
    juce::Label vinylTurntableLabel;
    juce::Label vinylCartridgeLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
        vinylGenerationAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
        vinylTurntableAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
        vinylCartridgeAttachment;
    // -----------------------------------------------------------------------
    //  The renderer selector, on SETTINGS's first band beside OVERSAMPLING and
    //  USER THEME.
    //
    //  The header's caption names what is RUNNING; this is the one place the user
    //  says what it should run. The list is the paths this build can honour rather
    //  than every name the enum has - RenderBackend.h owns that decision - and a
    //  staged native adapter is shown as PENDING, disabled, because a selectable
    //  entry that changed nothing would be the panel lying about a capability.
    //
    //  The choice is remembered in the editor's preferences file (Source/GUI/
    //  EditorPreferences.h), not in the session: it describes what this computer
    //  can draw with, not what the mix is.
    // -----------------------------------------------------------------------
    juce::Label backendLabel;
    juce::ComboBox backendBox;
    j37::render::Backend renderBackendChoice = j37::render::Backend::autoDetect;

    // The UI-sounds switch, on the SETTINGS tab beside the guard. The switch
    // carries no text of its own: the SETTINGS sheet is a grid of captioned
    // cells, so the name lives in `uiSoundsLabel` above it and the plate shows
    // the state, exactly like the guard beside it.
    juce::ToggleButton uiSoundsButton;
    juce::Label uiSoundsLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> uiSoundsAttachment;

    // The anti-phase guard's switch, on the SETTINGS tab with the other
    // engine-level preferences. The guard's own readout is in the deck, beside
    // the transport it belongs to; the SWITCH lives here because it is a
    // protection setting rather than a control that shapes the sound, and the
    // readout says so when it is off (see the deck readout in timerCallback).
    juce::ToggleButton antiPhaseGuardButton;
    juce::Label antiPhaseGuardLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> antiPhaseGuardAttachment;

    // PARAMETERS: the fourth cell of SETTINGS's second band. It opens the sheet
    // (Source/GUI/ParameterSheet.h) - the one place every parameter is visible
    // at once, grouped as the processor declares them rather than as the panel
    // paints them. It is an interface preference like the other three, so it
    // lives on this page; the sheet itself is a full-editor overlay and closes
    // on Escape, on its own CLOSE key, or on the button again.
    juce::TextButton parameterSheetButton{"OPEN"};
    juce::Label parameterSheetLabel;
    std::unique_ptr<j37panel::ParameterSheet> parameterSheet;

    // The guide sheet's key. It lives in the HEADER (placeHeader), beside the
    // title: the sheet documents the machine rather than setting it up.
    juce::TextButton guideButton{"GUIDE"};
    juce::TextButton rackStudioButton{"MIX BOX"};
    juce::TextButton presetBrowserButton{"BROWSE"};
    std::unique_ptr<j37panel::HelpSheet> helpSheet;
    std::unique_ptr<mibox::ui::PresetBrowserOverlay> presetBrowserOverlay;
    std::unique_ptr<mibox::ui::MixBoxRackOverlay> mixBoxRackOverlay;

    // -----------------------------------------------------------------------
    //  The asynchronous file pickers.
    //
    //  A juce::FileChooser owns a native dialog, so the editor keeps the one it
    //  launched: a second click while it is open must not stack another dialog
    //  on top, and the destructor has to be able to release a dialog whose
    //  editor has been closed under it. The handle is cleared (not just reset)
    //  when the callback arrives, which is what makes `active` false again.
    // -----------------------------------------------------------------------
    struct AsyncFileChooser
    {
        std::shared_ptr<juce::FileChooser> chooser;
        bool active = false;

        void reset() noexcept
        {
            chooser.reset();
            active = false;
        }
    };

    AsyncFileChooser neuralFileChooser;
    AsyncFileChooser irFileChooser;
    AsyncFileChooser noiseFileChooser;

    // -----------------------------------------------------------------------
    //  Neural model picker, on the DYNAMICS tab beside the NEURAL knob.
    //
    //  A model is a FILE, not a parameter: it never goes into a session, a
    //  preset or an automation lane, so there is no parameter and no attachment
    //  here. LOAD opens a file chooser, reads the JSON and hands the text to the
    //  processor; CLEAR releases it. The status label reports which of the two
    //  states the stage is in - "no model" or the loaded file's name - because
    //  the NEURAL knob alone cannot tell a user whether the stage is working.
    // -----------------------------------------------------------------------
    FileDropButton loadNeuralButton{"LOAD MODEL"};
    juce::TextButton clearNeuralButton{"CLEAR"};
    juce::Label neuralStatusLabel;
    void loadNeuralModelFromFile();
    void loadNeuralModelFile (const juce::File &file);
    void refreshNeuralStatus();
    juce::String lastShownNeuralStatus;
    // The tooltip that went with that text. Compared alongside it so a second
    // refused file with the same short reason still refreshes the sentence
    // behind it - see refreshNeuralStatus().
    juce::String lastShownNeuralTooltip;
    // Non-empty while the last load was REFUSED: the reason the processor gave,
    // held here so the readout keeps showing it. The timer refresh repaints the
    // label from the stage's own state, and without this hold a refused file
    // would read as a plain "NO MODEL" one frame after the picker said why.
    juce::String neuralStatusReason;
    // The engine's own sentence about that refusal (lastLoadDetail()), held for
    // the readout's tooltip. A reason the band can say in three words and the
    // explanation it should still be able to give somewhere are two strings.
    juce::String neuralStatusDetail;

    // The IR cabinet's picker: LOAD IR reads a WAV/AIFF impulse response into
    // the processor's convolvers, CLEAR IR releases it, and the status label
    // reports what the stage holds - the same three-widget shape as the
    // model picker beside it.
    FileDropButton loadIrButton{"LOAD IR"};
    juce::TextButton clearIrButton{"CLEAR IR"};
    juce::Label irStatusLabel;
    void loadIrFromFile();
    void loadIrFile (const juce::File &file);
    void refreshIrStatus();
    juce::String lastShownIrStatus;
    juce::String lastShownIrTooltip;   // see lastShownNeuralTooltip above
    juce::String irStatusReason; // see neuralStatusReason above
    juce::String irStatusDetail;  // see neuralStatusDetail above

    // The VINYL stage's noise-print picker, on the page whose knob is VINYL MIX: a
    // WAV recording of a real surface, which REPLACES the surface the stage
    // synthesises (see Source/DSP/VinylStage.h and Source/DSP/NoiseLoader.h). A
    // print is DATA like a model or an IR - no parameter, no attachment, nothing
    // a session or a preset carries - and its decode happens on the loader's own
    // thread, so even the load is asynchronous twice over: the chooser returns
    // before the file is read, and the processor returns from loadNoiseFile()
    // before it is decoded. The readout therefore polls for all three states,
    // including the one the other two pickers do not have - a decode in flight.
    FileDropButton loadNoiseButton{"LOAD PRINT"};
    juce::TextButton clearNoiseButton{"CLEAR PRINT"};
    juce::Label noiseStatusLabel;
    void loadNoisePrintFromFile();
    void loadNoisePrintFile (const juce::File &file);
    void refreshNoiseStatus();
    juce::String lastShownNoiseStatus;
    juce::String noiseStatusReason; // see neuralStatusReason above

    // Opens a file-fed stage's MIX to full after a load that succeeded, but only
    // while the blend is still fully closed; see the note on the definition.
    void openStageMix(const juce::String &parameterId);
    //  The loaded model's and IR's filenames are NOT stored here: they describe
    //  the stages, so the processor owns them (setLoadedNeuralName /
    //  getLoadedNeuralName and the IR pair). An editor member was wrong twice -
    //  a reopened window lost the name while the model kept playing, and a
    //  second editor on the same instance never saw the first one's load.

    // The remaining choice parameters: the DI pad, the machine's track layout,
    // and the two EQ orders. Each is a list rather than a knob because its
    // values are discrete machines/settings, not points on a scale - and each
    // uses the IN-TAB look and feel, because that is what a list inside a tab
    // is drawn with.
    juce::ComboBox diPadBox;
    juce::ComboBox tracksBox;
    juce::ComboBox inputEqOrderBox;
    juce::ComboBox outputEqOrderBox;
    juce::Label diPadLabel;
    juce::Label tracksLabel;
    juce::Label inputEqOrderLabel;
    juce::Label outputEqOrderLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> diPadAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> tracksAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> inputEqOrderAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> outputEqOrderAttachment;

    // The four corner switches: one per equaliser, one per filter. The corner
    // knobs already bypass themselves at the ends of their travel, but that is
    // a FALLBACK, not a control - a user who wants the equaliser's high-pass
    // gone has to find the knob's end stop to get it, and then cannot tell the
    // filter apart from a filter sitting at its bypass. These are the explicit
    // answer, and they are pill switches rather than knobs because they are
    // state, like GL and the mode button.
    juce::ToggleButton inputEqHpButton{"HP"};
    juce::ToggleButton inputEqLpButton{"LP"};
    juce::ToggleButton outputEqHpButton{"HP"};
    juce::ToggleButton outputEqLpButton{"LP"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> inputEqHpAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> inputEqLpAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> outputEqHpAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> outputEqLpAttachment;
    // Transport: STOP / PLAY / START as three buttons rather than a combo, because
    // the whole point of the gesture is that START and STOP are momentary presses
    // and PLAY is a resting state. A combo made the user open a menu to stop a
    // machine; three buttons make the deck behave like a deck.
    //
    // The buttons do NOT carry a ButtonAttachment: the transport is not a simple
    // on/off parameter, it is a three-way choice the engine also writes back to
    // (START settles into PLAY), and START-to-STOP is a TOGGLE on the same key.
    // The editor drives it through FirstAudioProcessor::setTransportState and
    // paints the active state from the parameter, so panel and engine agree.
    juce::TextButton transportStopButton{"STOP"};
    juce::TextButton transportPlayButton{"PLAY"};
    juce::TextButton transportStartButton{"START"};
    juce::Label transportLabel;
    // SPINDOWN - the momentary platter hold. Press and hold and the machine runs
    // down under the current transport; release and it spins back up. A button's
    // onClick is a click, so the press/release edges are read from its
    // mouseDown/mouseUp through a Button subclass below.
    class SpindownButton final : public juce::TextButton {
      public:
        // The member is brace-initialised with its caption ({ "SPINDOWN" }),
        // which needs TextButton's own constructors; a derived class without
        // this using-declaration has none of them and the initialiser does
        // not compile.
        using juce::TextButton::TextButton;

        std::function<void(bool)> onHoldChanged;
        void mouseDown(const juce::MouseEvent &e) override {
            juce::TextButton::mouseDown(e);
            if (onHoldChanged != nullptr)
                onHoldChanged(true);
        }
        void mouseUp(const juce::MouseEvent &e) override {
            juce::TextButton::mouseUp(e);
            if (onHoldChanged != nullptr)
                onHoldChanged(false);
        }
    };
    SpindownButton spindownButton{"SPINDOWN"};
    juce::Label spindownLabel;
    juce::ToggleButton bypassButton{"BYPASS"};
    juce::ToggleButton deltaButton{"DELTA"};
    juce::TextButton themeButton{"DARK THEME"};

    // -----------------------------------------------------------------------
    //  The USER theme's editor key, on SETTINGS's first band beside OVERSAMPLING.
    //
    //  The theme BUTTON in the header still cycles every theme, USER included - that
    //  is what "also in the normal list" means - so this key is not a second way to
    //  select a theme, it is the way to EDIT one. It lives on SETTINGS with the other
    //  interface preferences because the palette is a preference about the panel
    //  rather than a control of the machine, and because the header has no room for a
    //  sixth cell (see the header grid's clearance note in PluginEditor.cpp).
    //
    //  The window itself is built on first press and hidden on close, so it is a
    //  unique_ptr that outlives each visit - and a raw DocumentWindow that the editor
    //  owns, because a window that deleted itself would leave this handle pointing at
    //  freed memory on the next press.
    // -----------------------------------------------------------------------
    juce::TextButton userThemeButton{"COLOURS"};
    juce::Label userThemeLabel;
    std::unique_ptr<j37panel::UserThemeWindow> userThemeWindow;

#if JUCE_DEBUG
    // Melatonin's component inspector, debug builds only (the module is linked
    // by CMake in every config, but only this member and the editor include
    // compile it into the plugin). Created at the end of the constructor,
    // released first in the destructor so it never watches a dying tree.
    std::unique_ptr<melatonin::Inspector> inspector;
#endif

    // Premium workflow bar: oversampling switch, factory + user presets, A/B compare,
    // undo/redo, polarity and auto-gain switches. The factory list is the
    // PresetComboBox above, because re-picking the selected preset is how an
    // edited one is put back.
    PresetComboBox presetBox;
    juce::ComboBox userPresetBox;
    juce::TextButton savePresetButton{"SAVE"};
    juce::TextButton deletePresetButton{"DEL"};
    juce::TextButton copyAButton{"COPY A"};
    juce::TextButton copyBButton{"COPY B"};
    juce::TextButton compareButton{"A/B"};
    juce::TextButton undoButton{"UNDO"};
    juce::TextButton redoButton{"REDO"};
    juce::ToggleButton polarityButton{"POLARITY"};
    juce::ToggleButton autoGainButton{"AUTO GAIN"};
    // OSC - the note generator on the deck - takes the header's fifth switch cell:
    // it is a whole-machine switch like the four beside it, and the row's cells are
    // sized by the widest caption in it (POLARITY, AUTO GAIN), so a third short
    // caption costs the row nothing but the cell.
    juce::ToggleButton oscButton{"OSCRing"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> oscAttachment;
    //  GLUE COMP - the machine's two glue compressors, as one switch. It sits with
    //  the other whole-machine switches in the header, and its cell is the sixth:
    //  the two are the same kind of thing, not a knob on one stage.
    juce::ToggleButton glueButton{"GLUE COMP"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> glueAttachment;
    juce::ToggleButton levelsButton{"LEVELS"};
    bool levelsVisible = true;
    //  RANDOM - every sonic parameter drawn anew. It is a machine-level gesture,
    //  so it belongs in the header rather than in the preset chain: the preset
    //  chain says which stored machine you are on, and this says "another one".
    juce::TextButton randomButton{"RND"};

    // The ring the OSC switch belongs to, on the deck's type row - see placeDeck().
    j37panel::OscRing oscRing;

    // The module's state as the panel last saw it, so the timer publishes a change
    // to OSC exactly once rather than on every tick while it is on.
    bool oscPublishedOn = false;
    juce::ComboBox oversamplingBox;
    juce::Label oversamplingLabel;

    // DELAY TYPE - which machine the second head behaves as. A combo rather than a
    // knob because the three are discrete machines, not points on a scale.
    juce::ComboBox delayTypeBox;
    juce::Label delayTypeLabel;
    juce::Label delaySyncLabel;

    // Tempo sync: a switch plus the note value. A combo rather than a knob
    // because the note values are discrete and a knob through them would be a
    // scale the user has to learn.
    juce::ToggleButton delaySyncButton{"SYNC DELAY"};
    juce::ComboBox delayRateBox;
    juce::Label delayRateLabel;

    // The two whole-machine mode switches became ONE cycling button: OFF ->
    // LO-FI -> MODERN -> OFF. The modes are mutually exclusive by design and the
    // engine reads two bools, so the button is the only state holder on the panel
    // and writes both parameters itself (no attachment: a ButtonAttachment on
    // each side would fight the cycle).
    juce::TextButton modeCycleButton{"MODE: OFF"};
    juce::TextButton phoneActionsButton{"TOOLS"};
    juce::Label presetHeadingLabel;
    juce::Label compareBadgeLabel;
    juce::Label presetBadgeLabel;
    // A/B mirroring is throttled to roughly 5 Hz rather than run on every timer
    // frame, so the deep parameter-tree copy cannot compete with the audio thread
    // while a knob is being dragged.
    int compareMirrorTick = 0;

    // The 60 Hz timer invalidates desktop animation every second tick and Android
    // animation every tick. See repaintAnimatedSurfaces().
    int animationPaintTick = 0;
    int lastShownPreset = -2;
    int lastShownSlot = -1;
    bool lastShownDirty = false;
    bool lastShownCanUndo = false;
    bool lastShownCanRedo = false;
    juce::String lastShownUserPreset;
    bool lastShownPresetDirty = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> tapeTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> valveTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> pentodeTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> triodeTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
        transistorTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
        transformerTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> digitalTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> vinylTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> vinylSpeedAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> speedAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> instrumentAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> delayTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> delayRateAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> delaySyncAttachment;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> oversamplingAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> deltaAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> polarityAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoGainAttachment;

    juce::Label brandLabel;
    /** The renderer the panel is actually drawn with, printed on the brand row.
        A compile-time fact (RenderBackend.h), so it is set once in the constructor
        and never refreshed: a build cannot change its backend while it runs. */
    juce::Label rendererLabel;
    juce::Label titleLabel;
    juce::Label statusLabel;
    juce::Label deckHeadingLabel;
    /** The commit this binary was built from, shown at the top of the deck. */
    juce::Label buildLabel;
    juce::Label tapeTypeLabel;
    juce::Label valveTypeLabel;
    juce::Label pentodeTypeLabel;
    juce::Label triodeTypeLabel;
    juce::Label transistorTypeLabel;
    juce::Label transformerTypeLabel;
    juce::Label digitalTypeLabel;
    juce::Label vinylTypeLabel;
    juce::Label vinylSpeedLabel;
    juce::Label speedLabel;
    juce::Label instrumentLabel;
    juce::Label deckHintLabel;
    juce::Label controlsHeadingLabel;
    juce::Label controlsHintLabel;
    /** The active page's own subject, set from the page's subtitle in tabSubtitles
        every time the page changes. It is the section heading the knob row has
        always been missing: fifteen pages of bare knobs all look the same, and
        one line of text under the bar says what this page is FOR. */
    juce::Label sectionCaptionLabel;
    // The knob-grid tab pages, in the order tabSpecs lists them. Clicking one shows
    // that page's controls and hides every other knob. Only the active family's
    // buttons are on screen: the families themselves are the four buttons below,
    // so nine pages of tabs never fight for one row's width.
    std::array<juce::TextButton, numTabs> tabButtons;
    juce::ComboBox phonePageBox;
    int currentTab = 0;
    int currentTabFamily = 0;

    // A page whose tab is CLICKED WHILE IT IS ALREADY SELECTED is frozen: its knobs
    // are disabled on the spot, so a touch on the panel cannot move a parameter the
    // user has just parked. One page at a time - a second click on the same tab
    // thaws it, and switching pages thaws the one being left, because a frozen page
    // you can no longer see is a trap rather than a lock. Not part of the saved
    // state: it is a momentary panel affordance, like a held key.
    int frozenTab = -1;
    juce::TextButton tabFamilyTapeButton{"BOX"};
    juce::TextButton tabFamilyFxButton{"FX"};
    juce::TextButton tabFamilyRackButton{"RACK"};
    juce::TextButton tabFamilySetupButton{"SETUP"};
    // Twenty-three pages under four large families (BOX / FX / RACK / SETUP) - the
    // page is one subject and at most one row of knobs: IN EQ alone carried
    // six band knobs and three corner controls, DRIVE GAIN seven plus the DI
    // pad, and a page that scrolls is a page nobody dials. SETUP is always the
    // last family, because the engine switches are not part of the sound.
    static constexpr int tabFamilyCount = 4;
    static constexpr std::array<int, tabFamilyCount> tabFamilyTabCount{10, 6, 4, 3};
    juce::Label metersHeadingLabel;
    juce::Label metersHintLabel;
    juce::Label compressorLabel;
    juce::Label compressorReadout;

    // Live harmonic readout. This is the one place the panel reports what the analogue
    // model is actually doing to the signal rather than what it is receiving.
    juce::Label harmonicsLabel;
    juce::Label harmonicsReadout;
    bool titleIconSet = false;

    juce::Label bpmLabel;
    juce::Label bpmReadout;

    // Subharmonic tracking readout. The cascade reports the note it is locked to
    // and how solidly, so the panel can answer the one question a depth knob
    // cannot: is the stage actually generating, or is it idle because the
    // detector has not found a note? A depth of 60 % means nothing without it.
    juce::Label subfundLabel;
    juce::Label subfundReadout;

    // Anti-phase guard readout. The one fault the panel could not otherwise show:
    // a stereo pair whose sides oppose looks completely normal in stereo and then
    // cancels in mono, so the guard's own correction is published as a number the
    // user can watch. "clean" means the guard is idle, which is the healthy state.
    juce::Label antiPhaseLabel;
    juce::Label antiPhaseReadout;
    juce::String lastShownAntiPhase;

    // Four metering surfaces, arranged two by two:
    //   top row    - the INPUT and OUTPUT level VU meters
    //   bottom row - one gain-reduction meter per glue compressor stage
    // The meters are titled INPUT and OUTPUT and nothing else: the second line
    // used to repeat "LEVEL / dBFS" under both, which said the same thing twice
    // beside a card whose own heading already reads "dBFS / PEAK + RMS".
    LevelMeter inputMeter{"INPUT", ""};
    LevelMeter outputMeter{"OUTPUT", ""};
    CompressorMeter compressorMeterIn{"COMP IN", "after input trim"};
    CompressorMeter compressorMeterOut{"COMP OUT", "before output trim"};
    /** The MIX page's mix bar. A member rather than something paint() draws: it
        changes when a knob moves, so it repaints itself from the timer without
        touching the panel behind it. */
    MixBar mixBar;

    // Animated presentation state, advanced one step per editor frame.
    float glowPhase = 0.0f;
    float glowAmount = 0.0f;
    float driftAmount = 0.5f;
    float reelAngle = 0.0f;
    float reelSpeed = 0.0f;
    bool currentBypassDisplay = false;
    // The caption's own text, so a language switch or a bypass toggle re-measures it.
    juce::String lastShownStatusText;
    // paint() draws the neural picker's card behind the MODELS page's member
    // band's first column - the page whose NEURAL knob the picker belongs to.
    bool activeTabIsShapers = false;

    // The shaper's spectrum, which paint() draws in that band's FOURTH column - the
    // one cell on the page nothing else claims. Filled by the timer from the frame
    // the harmonic readout beside it is read from, so the curve and the ratio
    // describe the same block of audio.
    //
    // Twenty-four floats in one array rather than a member per band, and no
    // separate atomic per band: the frame is already the channel the audio thread
    // publishes through, and a curve is read as a whole or not at all.
    std::array<float, SpectrumAnalyser::bandCount> spectrumBandsDb{};
    //  What the MODELS page's curve is DRAWN from. The raw bands arrive at the
    //  telemetry rate, and a band that reads its floor for a frame in a quiet
    //  passage took the whole curve down with it - the flicker the user saw. The
    //  displayed curve rises quickly and falls slowly, so a transient is still
    //  immediate and a single empty frame cannot collapse the line.
    std::array<float, SpectrumAnalyser::bandCount> displayedSpectrumDb {
        [] {
            std::array<float, SpectrumAnalyser::bandCount> values {};
            values.fill (-72.0f);
            return values;
        }() };
    //  The curve's PEAK HOLD: each band's highest recent reading, rising with the
    //  measurement and falling at a fixed rate. A spectrum drawn from a single
    //  frame per tick is unreadable at the speed a transient goes by - the hold
    //  is what lets the eye see that the band was ever hit, and how hard, without
    //  freezing the live curve that says what is happening now.
    std::array<float, SpectrumAnalyser::bandCount> spectrumPeakDb {
        [] {
            std::array<float, SpectrumAnalyser::bandCount> values {};
            values.fill (-72.0f);
            return values;
        }() };

    // -----------------------------------------------------------------------
    //  The front panel's theme.
    //
    //  Five panels - ivory, charcoal, metal, dark metal and USER - so this is an
    //  enum rather than the bool it used to be. The bool survives as isDarkTheme()
    //  because every drawing routine only ever needs to know dark-or-light; it is
    //  DERIVED from the selected palette's own brightness in applyTheme() now, so the
    //  USER theme is dark or light according to the colours the user chose rather than
    //  according to which slot it sits in.
    // -----------------------------------------------------------------------
    j37panel::ThemeChoice themeChoice = j37panel::ThemeChoice::ivory;
    bool darkTheme = false; // derived from the active palette's panel colour

    // The panel's working scale, loaded from the machine preferences before the
    // first setUpWindowAndSize(). The combo on SETTINGS writes it back; nothing
    // in the session or a preset can change it.
    int uiScalePercent = 100;

    struct ScaledLabelStyle {
        juce::Label *label = nullptr;
        float baseSize = 9.0f;
        bool bold = false;
    };
    std::vector<ScaledLabelStyle> scaledLabels;

    juce::Label uiScaleLabel;
    juce::ComboBox uiScaleBox;
    // Transport presentation. `lastShownTransport` is the parameter index the
    // buttons were last painted for, so the three of them are only restyled when
    // the state actually changes; `lastShownSpindown` does the same for the
    // momentary button's lamp. `smoothedMachineSpeed` follows
    // getTransportRamp() with a display-only lag, which is what drives the reels.
    int lastShownTransport = -1;
    bool lastShownSpindown = false;
    juce::String lastShownMachineState;

    // The tick's own clock, read by EditorTimer.cpp to turn two refreshes into a
    // frame delta. It belongs to the EDITOR, not to the look and feel beside it:
    // the glide and the drift are what the tick ADVANCES, but the interval is
    // measured where the tick runs. The split into files is what made the
    // difference visible - as a member of the look and feel it was in scope for
    // nothing that reads it.
    std::chrono::steady_clock::time_point lastAnimationFrame{};
    // The hint bar's current text (empty when the pointer is over nothing), so
    // the per-frame poll only touches the label on an actual change.
    juce::String lastShownHoverHint;
    float smoothedMachineSpeed = 1.0f;

    // Which transport state is live, read from the parameter rather than tracked
    // locally, so an automation lane moving it repaints the panel.
    int currentTransportState() const;
    void styleTransportButtons();
    void styleSpindownButton();
    void refreshModeButtonCaption();

    // Where the deck's drifting particles are allowed to be, in HORIZONTAL and
    // VERTICAL bands. resized() writes them from the gap the switches row
    // actually left rather than from a pair of hard-coded coordinates, because
    // a coordinate is only correct at the width it was chosen for: the row
    // spreads with the panel, so the free space moves, and a fixed corridor
    // either clips the particles short or puts them on top of a control. An
    // empty horizontal range means there is nowhere free to put them and
    // paint() draws none.
    juce::Range<int> deckParticleCorridorX;
    juce::Range<int> deckParticleCorridorY;

    // Reads a BOOL parameter's current value. Written as a helper because the
    // obvious spelling does not compile: getParameterAsValue returns a
    // juce::var, not an optional, so it has no hasValue() and its getValue()
    // returns another var rather than a bool. Every reader wants the same
    // three things - the parameter exists, it is a bool, and it is on - and
    // answering that in one place is what keeps the mode button and the
    // attachment from disagreeing about the machine's state.
    bool isModeOn(const juce::String &parameterID) const {
        // getParameterAsValue hands back a juce::Value BY VALUE, and Value has
        // no conversion to var: its accessor is getValue(), which returns a var
        // by value. The local keeps that Value alive for the read.
        const auto value = audioProcessor.parameters.getParameterAsValue(parameterID);
        const auto underlying = value.getValue();

        return underlying.isBool() && static_cast<bool>(underlying);
    }

    // The deck's dust. It used to be a Box2D world of six bodies; JUCE's Box2D
    // allocates through juce_core, which put the animation out of reach of a
    // harness that has no JUCE, so the step lives in GUI/DeckDust.h and is
    // measured frame by frame in tests/layout.
    j37panel::dust::World dustWorld;
    std::array<RenderOrb, decorativeOrbCount> renderOrbs{};
    juce::SpinLock renderOrbsLock;
    juce::OpenGLContext openGLContext;
    int openGLAttachAttemptsLeft = 0;
    int nativeSceneAttachAttemptsLeft = 0;
    bool renderSetupComplete = false;
    bool phoneLayoutActive = false;

    // The native scene renderer (sokol today), attached to tapeScene and fed
    // one SceneFrame per timer tick. Null on every build without a scene-capable
    // adapter, which is every build today except -DJ37_RENDER_BACKEND=SOKOL.
    std::unique_ptr<j37::render::NativeRenderer> nativeRenderer;

    // The scene's appearance count at the last submitted frame. The scene bumps
    // it for the writes a uniform block cannot show - the palette and the control
    // bank - and a bump is what tells the adapter its cached uploads are stale.
    juce::uint64 lastSceneUniformRevision = 0;

    // The swap interval the panel's context is currently asking for, so the
    // per-frame sync policy only touches the context when its answer changes.
    // -1 means "nothing applied yet".
    int appliedSwapInterval = -1;

    // The OSC sector the wire was last told about: the engine dispatches the
    // notes, so the panel publishes on a sector change rather than per frame.
    int lastPublishedOscSector = -1;



    // =====================================================================
    //  The panel's arithmetic texture, 2D half. The GPU half lives in
    //  TapeScene (uTextureWeights); both read the same three doses.
    // =====================================================================
    struct PanelTextureWeights {
        float grain = 0.0f;   // static per-pixel tooth
        float shimmer = 0.0f; // live tape grain (drive + gain reduction)
        float wear = 0.0f;    // the slow wear blotches
    };

    PanelTextureWeights panelTextureWeights;
    float panelTextureDrive = 0.0f;
    float panelTextureGainReduction = 0.0f;

    static constexpr int panelShimmerDotCount = 220;

    /** The static layers (grain + wear) as one image, rebuilt on resize. */
    juce::Image panelTextureImage;

    /** Sets the three texture doses for BOTH renderers; called from the
        timer with the live drive and gain reduction. */
    void configureTextureWeights(float drive, float gainReduction);

    /** Rebuilds the static texture image (grain + wear) from the current
        size and palette; called from resized() and after a theme change. */
    void rebuildPanelTextureLayers();

    // The deck's 3D transport. A child component with its OWN context, because a
    // JUCE context is either a component painter or a custom renderer and never
    // both - and this editor's is already the component painter for the 2D
    // panel. It occupies the strip resized() keeps clear of every control, so it
    // never covers a knob, and it draws its own 2D reel and ribbon underneath
    // whenever no context came up. See Source/GUI/TapeScene.h.
    TapeScene tapeScene;

    /** The DRIVE parameter, normalised, read once per timer tick for the 3D
        transport's warmth. Kept here rather than sampled inside the scene so
        that the only thing crossing onto the GL thread is five plain floats. */
    float sceneDrive = 0.0f;

    std::unique_ptr<juce::AlertWindow> savePresetWindow;

    // -----------------------------------------------------------------------
    //  Interface sounds.
    //
    //  A plugin's editor is a piece of hardware as far as the user is concerned,
    //  and hardware answers when you touch it: a switch clicks, a knob's detent
    //  ticks, a key thumps. These are synthesised here rather than loaded as
    //  samples, for three reasons - no asset to ship or lose, no file I/O at
    //  editor construction, and a palette that can be shaped by code (the pitch
    //  of every sound rises with the machine's own activity, so the panel sounds
    //  like it is doing work rather than playing a fixed beep).
    //
    //  The player is deliberately SELF-CONTAINED: its own audio device, its own
    //  short buffer, its own timer. It never touches the plugin's audio thread,
    //  never goes through the host's output and therefore never appears in the
    //  rendered file or in the DAW's metering. That is a hard requirement, not a
    //  nicety - an interface click that leaked into the render would be a bug.
    //
    //  It is OFF by default. A plugin that starts making noise the moment a
    //  window opens is a plugin that gets uninstalled, and a user working at
    //  3 a.m. does not want their interface ticking. The switch is on the
    //  SETTINGS tab next to GL.
    // -----------------------------------------------------------------------
    class UiSoundEngine final : private juce::AudioIODeviceCallback {
      public:
        UiSoundEngine();
        ~UiSoundEngine() override;

        /** The four places in ONE interface sound. Every voice is the same soft
            wooden tick - a damped body, a short ping and a filtered noise
            transient - and they differ only in pitch, length and how much of the
            transient is heard, which is why the panel sounds like one panel
            rather than like four different gadgets. */
        enum class Voice {
            click,  ///< a switch: the brightest of the four, still short and dry
            detent, ///< a knob crossing a step: quieter and lower
            press,  ///< a momentary key going down: the lowest body
            release ///< ...and coming back up: a touch above press
        };

        void setEnabled(bool shouldBeEnabled) noexcept { enabled = shouldBeEnabled; }
        bool isEnabled() const noexcept { return enabled; }

        /** Sets the brightness/pitch scale, 0..1. The panel feeds it the machine's
            own activity, so a busy machine ticks at a slightly higher pitch. */
        void setBrightness(float newBrightness) noexcept {
            brightness = juce::jlimit(0.0f, 1.0f, newBrightness);
        }

        /** Plays a voice. Safe to call from the message thread at any rate. */
        void trigger(Voice voice) noexcept;

      private:
        void audioDeviceIOCallbackWithContext(
            const float *const *inputChannelData,
            int numInputChannels,
            float *const *outputChannelData,
            int numOutputChannels,
            int numSamples,
            const juce::AudioIODeviceCallbackContext &context) override;
        void audioDeviceAboutToStart(juce::AudioIODevice *device) override;
        void audioDeviceStopped() override;

        // The current hit, handed over from the message thread a field at a time.
        // Everything here is a parameter of the ONE tick: a body pitch and its
        // tail, a transient level and its (much shorter) tail, how much of the
        // transient is noise, how far the ping sits above the body, and where
        // the hit lands across the pair.
        std::atomic<float> pendingAmplitude{0.0f};
        std::atomic<float> pendingPitch{300.0f};
        std::atomic<float> pendingDecay{12.0f};
        std::atomic<float> pendingClick{0.5f};
        std::atomic<float> pendingClickDecay{2.5f};
        std::atomic<float> pendingNoise{0.35f};
        std::atomic<float> pendingPingRatio{4.3f};
        std::atomic<float> pendingPan{0.0f};

        // The render. Two phase accumulators (body and ping), two envelopes, the
        // attack ramp that keeps the onset from being a step, and the filtered
        // noise state - all owned by the device thread.
        float bodyPhase = 0.0f;
        float pingPhase = 0.0f;
        float bodyEnvelope = 0.0f;
        float clickEnvelope = 0.0f;
        float attack = 0.0f;
        float noiseLow = 0.0f;
        float noiseState = 0.0f;

        float bodyIncrement = 0.0f;
        float pingIncrement = 0.0f;
        float bodyDecayPerSample = 0.0f;
        float clickDecayPerSample = 0.0f;
        float noiseCoefficient = 0.0f;
        float attackStep = 0.0f;
        float clickLevel = 0.5f;
        float noiseShare = 0.35f;
        float pan = 0.0f;
        double deviceRate = 44100.0;

        std::atomic<bool> enabled{false};
        std::atomic<float> brightness{0.5f};

        // The per-hit humanisation. Written and read on the message thread only.
        juce::Random random;

        juce::AudioDeviceManager deviceManager;
        bool deviceOpen = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UiSoundEngine)
    };

    UiSoundEngine uiSounds;
    bool lastShownUiSoundEnabled = false;

    // The knob-detent gate. onValueChange fires on every real value change, and a
    // fast drag produces dozens a second - which would be a buzz rather than a
    // detent. The timer decrements this once per frame, so the gate is a number
    // of FRAMES rather than a wall-clock time and it costs nothing to check.
    int uiSoundTickCountdown = 0;
    static constexpr int uiSoundTickGateFrames = 3;

    /** Attaches the click/detent sounds to every control that should have them.
        Called once from the constructor, after the controls exist. */
    void attachInterfaceSounds();
    void attachButtonSounds();
    void attachSliderSounds();
    void attachComboBoxSounds();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FirstAudioProcessorEditor)
};
