/*
  ==============================================================================
    MiBoX processor editor — Mix Box V4 Modular UI Shell.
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

#if JUCE_DEBUG
#include <melatonin_inspector/melatonin_inspector.h>
#endif

#if ! DONT_SET_USING_JUCE_NAMESPACE
using namespace juce;
#endif

#include <array>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <vector>

#include "Diagnostics/ShutdownWatchdog.h"
#include "GUI/DiceModePopover.h"
#include "GUI/ModuleMiniPresetPopover.h"
#include "GUI/DwellTooltipWindow.h"
#include "GUI/FormFactor.h"
#include "GUI/HelpSheet.h"
#include "GUI/NativeRenderer.h"
#include "GUI/OscRing.h"
#include "GUI/PanelContainers.h"
#include "GUI/PanelPaint.h"
#include "GUI/PanelText.h"
#include "GUI/ParameterSheet.h"
#include "GUI/ModuleVisualStage.h"
#include "GUI/ParametricEqComponent.h"
#include "GUI/PresetBrowserComponent.h"
#include "GUI/RackStripComponent.h"
#include "GUI/RenderBackend.h"
#include "GUI/UserThemeWindow.h"
#include "GUI/V4ShellLayout.h"

class MixBoxLookAndFeel final : public juce::LookAndFeel_V4
{
  public:
    void setDarkTheme (bool shouldUseDarkTheme) noexcept
    {
        theme = shouldUseDarkTheme ? j37panel::ThemeChoice::charcoal : j37panel::ThemeChoice::ivory;
    }

    void setTheme (j37panel::ThemeChoice newTheme) noexcept { theme = newTheme; }
    j37panel::ThemeChoice getTheme() const noexcept { return theme; }

    bool isDarkTheme() const noexcept
    {
        return j37panel::paletteForTheme (theme).panel.getPerceivedBrightness() < 0.5f;
    }

    void setPanelHeight (int height) noexcept { panelHeight = height; }

    void registerPrincipleKnob (juce::Slider& slider, int principle) noexcept
    {
        if (juce::isPositiveAndBelow (principle, principleCount))
            principleKnobs[static_cast<std::size_t> (principle)] = &slider;
    }

    int principleOf (juce::Slider& slider) const noexcept
    {
        for (int p = 0; p < principleCount; ++p)
            if (principleKnobs[static_cast<std::size_t> (p)] == &slider)
                return p;
        return -1;
    }

    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float,
                           juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;

  private:
    j37panel::ThemeChoice theme = j37panel::ThemeChoice::ivory;
    int panelHeight = 760;
    std::array<juce::Slider*, principleCount> principleKnobs{};
};

class MixBoxInlineLookAndFeel final : public juce::LookAndFeel_V4
{
  public:
    void setTheme (j37panel::ThemeChoice newTheme) noexcept { theme = newTheme; }
    void setDarkTheme (bool shouldUseDarkTheme) noexcept
    {
        theme = shouldUseDarkTheme ? j37panel::ThemeChoice::charcoal : j37panel::ThemeChoice::ivory;
    }

    void setPanelHeight (int height) noexcept { panelHeight = height; }
    void setPanelBounds (const juce::Component& panel) noexcept { panelHeight = panel.getHeight(); }

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;

  private:
    j37panel::ThemeChoice theme = j37panel::ThemeChoice::ivory;
    int panelHeight = 760;
};

class FirstAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
  public:
    explicit FirstAudioProcessorEditor (FirstAudioProcessor&);
    ~FirstAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;

  private:
    class FileDropButton final : public juce::TextButton,
                                 public juce::FileDragAndDropTarget
    {
      public:
        using juce::TextButton::TextButton;

        std::function<bool (const juce::StringArray&)> acceptsFiles;
        std::function<void (const juce::File&)> onFileDropped;

        bool isInterestedInFileDrag (const juce::StringArray& files) override
        {
            return acceptsFiles != nullptr && acceptsFiles (files);
        }

        void fileDragEnter (const juce::StringArray&, int, int) override { setDragActive (true); }
        void fileDragExit (const juce::StringArray&) override { setDragActive (false); }

        void filesDropped (const juce::StringArray& files, int, int) override
        {
            setDragActive (false);
            if (! files.isEmpty() && onFileDropped != nullptr)
                onFileDropped (juce::File (files[0]));
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            if (! dragActive)
                return;
            g.setColour (findColour (juce::TextButton::textColourOffId));
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 4.0f, 2.0f);
        }

      private:
        void setDragActive (bool shouldBeActive)
        {
            if (dragActive == shouldBeActive)
                return;
            dragActive = shouldBeActive;
            repaint();
        }

        bool dragActive = false;
    };

    class LevelMeter final : public juce::Component
    {
      public:
        LevelMeter (juce::String meterTitle, juce::String meterSubtitle);

        void setLoudness (float peakDbIn, float rmsDbIn, float lufsIn,
                          float vuDbIn, float combinedDbIn, bool clipping);
        void setDarkTheme (bool shouldUseDarkTheme) noexcept { darkTheme = shouldUseDarkTheme; }
        void setActive (bool shouldBeActive);
        float getPeakHoldDb() const noexcept { return peakHoldDb; }
        float getDisplayedRms() const noexcept { return displayedRms; }
        float getDisplayedLufs() const noexcept { return displayedLufs; }
        bool isClipping() const noexcept { return clipping; }
        static float textScaleForWidth (int width);
        void paint (juce::Graphics&) override;

      private:
        juce::String title;
        juce::String subtitle;
        bool darkTheme = false;
        bool active = true;

        float peakDb = -70.0f;
        float rmsDb = -70.0f;
        float lufs = -70.0f;
        float vuDb = -70.0f;
        float combinedDb = -70.0f;
        bool clipping = false;

        float displayedRms = -70.0f;
        float displayedLufs = -70.0f;
        float displayedVu = -70.0f;
        float displayedCombined = -70.0f;
        float peakHoldDb = -70.0f;
        float peakHoldTime = 0.0f;
        std::chrono::steady_clock::time_point lastUpdate{};
    };

    class CompressorMeter final : public juce::Component
    {
      public:
        CompressorMeter (juce::String meterTitle, juce::String stageCaption);
        void setDarkTheme (bool shouldUseDarkTheme) noexcept { darkTheme = shouldUseDarkTheme; }
        void setActive (bool shouldBeActive);
        void setReduction (float reductionDb, float activity);
        float getDisplayedDb() const noexcept { return displayedDb; }
        void paint (juce::Graphics&) override;

      private:
        juce::String title;
        juce::String caption;
        bool darkTheme = false;
        bool active = true;
        float displayedDb = 0.0f;
        float activity = 0.0f;
        std::chrono::steady_clock::time_point lastUpdate{};
    };

    class SpindownButton final : public juce::TextButton
    {
      public:
        using juce::TextButton::TextButton;
        std::function<void (bool)> onHoldChanged;

        void mouseDown (const juce::MouseEvent& e) override
        {
            juce::TextButton::mouseDown (e);
            if (onHoldChanged != nullptr)
                onHoldChanged (true);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            juce::TextButton::mouseUp (e);
            if (onHoldChanged != nullptr)
                onHoldChanged (false);
        }
    };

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

    struct V4RackItem
    {
        mibox::ChainEntry entry;
        mibox::InsertZone zone = mibox::InsertZone::mid;
    };

    struct V4DrawerBackdrop final : public juce::Component
    {
        juce::Rectangle<int> cardBounds;
        juce::Colour fillColour{ 0xff1b212b };
        juce::Colour borderColour{ 0xff34d399 };
        juce::Colour titleColour{ 0xff34d399 };
        juce::String titleText;
        bool darkBackdrop = true;
        std::function<void()> onDismiss;

        V4DrawerBackdrop()
        {
            setInterceptsMouseClicks (true, false);
            setFocusContainerType (juce::Component::FocusContainerType::focusContainer);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! cardBounds.contains (e.getPosition()) && onDismiss)
                onDismiss();
        }

        void paint (juce::Graphics& g) override
        {
            // Translucent studio backdrop scrim separating floating sheet from background rack
            g.fillAll (darkBackdrop ? juce::Colour (0x7806080d) : juce::Colour (0x481a202c));

            const auto rf = (cardBounds.isEmpty() ? getLocalBounds() : cardBounds).toFloat();

            // Multi-layer soft elevation shadow beneath floating Surface 3 card
            for (int i = 3; i >= 1; --i)
            {
                const float spread = static_cast<float> (i) * 4.5f;
                const float drop = static_cast<float> (i) * 3.0f;
                g.setColour (juce::Colours::black.withAlpha (0.20f / static_cast<float> (i)));
                g.fillRoundedRectangle (rf.expanded (spread).translated (0.0f, drop), 10.0f + spread * 0.4f);
            }

            g.setColour (fillColour);
            g.fillRoundedRectangle (rf, 10.0f);

            // Top specular highlight hairline
            if (darkBackdrop)
            {
                g.setColour (juce::Colours::white.withAlpha (0.07f));
                g.drawHorizontalLine (juce::roundToInt (rf.getY() + 1.0f),
                                      rf.getX() + 10.0f, rf.getRight() - 10.0f);
            }

            g.setColour (borderColour);
            g.drawRoundedRectangle (rf.reduced (0.5f), 10.0f, 1.15f);

            // Crisp header title + subtle horizontal divider rule
            g.setColour (titleColour);
            g.setFont (j37panel::panelFont (12.0f, juce::Font::bold));
            g.drawText (titleText, juce::roundToInt (rf.getX()) + 16, juce::roundToInt (rf.getY()) + 11,
                        juce::roundToInt (rf.getWidth()) - 96, 26,
                        juce::Justification::centredLeft, true);

            g.setColour (borderColour.withAlpha (0.22f));
            g.drawHorizontalLine (juce::roundToInt (rf.getY()) + 44,
                                  rf.getX() + 14.0f, rf.getRight() - 14.0f);
        }
    };

    struct ScaledLabelStyle
    {
        juce::Label* label = nullptr;
        float baseSize = 9.0f;
        bool bold = false;
    };

    struct TooltipSource
    {
        juce::SettableTooltipClient* component;
        juce::String english;
        juce::String englishHints;
    };

    struct PanelTextureWeights
    {
        float grain = 0.0f;
        float shimmer = 0.0f;
        float wear = 0.0f;
    };

    class UiSoundEngine final : private juce::AudioIODeviceCallback
    {
      public:
        UiSoundEngine();
        ~UiSoundEngine() override;

        enum class Voice { click, detent, press, release };

        void setEnabled (bool shouldBeEnabled) noexcept { enabled = shouldBeEnabled; }
        bool isEnabled() const noexcept { return enabled; }
        void setBrightness (float newBrightness) noexcept
        {
            brightness = juce::jlimit (0.0f, 1.0f, newBrightness);
        }
        void trigger (Voice voice) noexcept;

      private:
        void audioDeviceIOCallbackWithContext (
            const float* const* inputChannelData, int numInputChannels,
            float* const* outputChannelData, int numOutputChannels, int numSamples,
            const juce::AudioIODeviceCallbackContext& context) override;
        void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
        void audioDeviceStopped() override;

        std::atomic<float> pendingAmplitude{ 0.0f };
        std::atomic<float> pendingPitch{ 300.0f };
        std::atomic<float> pendingDecay{ 12.0f };
        std::atomic<float> pendingClick{ 0.5f };
        std::atomic<float> pendingClickDecay{ 2.5f };
        std::atomic<float> pendingNoise{ 0.35f };
        std::atomic<float> pendingPingRatio{ 4.3f };
        std::atomic<float> pendingPan{ 0.0f };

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

        std::atomic<bool> enabled{ false };
        std::atomic<float> brightness{ 0.5f };
        juce::Random random;
        juce::AudioDeviceManager deviceManager;
        bool deviceOpen = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UiSoundEngine)
    };

    friend struct MixBoxRenderProbe;

    // Lifecycle & theme
    enum class DiceMode : int { subtle = 0, creative = 1, chaos = 2, fullRack = 3 };

    void timerCallback() override;
    void applyTheme();
    void randomiseAllParameters();
    void randomiseAllParametersWithMode (DiceMode mode);
    void openDicePopover (bool pinImmediately = false);
    void closeDicePopover();
    void updateDicePopoverState();
    void syncDiceButtonVisualState();
    void applyUiScale (int percent);
    float uiScale() const noexcept { return static_cast<float> (uiScalePercent) / 100.0f; }
    float uiFontSize (float baseSize) const noexcept;
    void applyUiScaleToLabels();
    void rememberPanelAppearance();
    void openUserThemeWindow();

    // Constructor phases
    void setUpWindowAndSize();
    void createDebugInspector();
    void setUpLanguageAndTuning();
    void setUpTooltips();
    void stylePanelLabels();
    void setUpControlStrip();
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
    void setUpWorkflowButtons();
    void setUpSceneAndMeters();
    void setUpV4Shell();
    void updateLevelsVisibility();
    void setLevelsVisible (bool visible);
    void setUpOpenGlRendering();
    void finishConstruction();

    // Rendering & native scene
    void setUpNativeScene();
    void shutDownNativeScene();
    void submitNativeSceneFrame();
    void serviceGraphicsAndNativeScene (bool touchLayout);
    j37::render::NativeRenderer::Config nativeSceneConfig() const;
    void applyRenderBackend (j37::render::Backend backend);
    void repaintAnimatedSurfaces();
    void configureTextureWeights (float drive, float gainReduction);
    void rebuildPanelTextureLayers();

    // Styling, tooltips & language
    void styleLabel (juce::Label& label, const juce::String& text, float size,
                     juce::Colour colour, bool bold, juce::Justification justification);
    void setTip (juce::SettableTooltipClient& component, const juce::String& english);
    void setTippedSentence (juce::SettableTooltipClient& component,
                            const juce::String& englishSentence,
                            const juce::String& englishHints);
    void updateTooltips();
    void applyLanguage (int languageIndex);
    void updateWorkflowButtons();
    bool keyPressed (const juce::KeyPress&) override;

    // Overlays
    void toggleParameterSheet();
    void toggleHelpSheet();
    void togglePresetBrowser();

    // Mix Box V4 shell
    void layoutV4Shell();
    void paintV4Shell (juce::Graphics& g);
    void syncV4RackFromProcessor();
    juce::String computeCardStatusNote (const V4RackItem& item) const;
    void selectV4RackEntry (int index, bool openPortraitDetail = false);
    void toggleV4BypassAt (int index);
    void toggleV4SoloAt (int index);
    void copyV4ModuleSettingsAt (int index);
    void pasteV4ModuleSettingsAt (int index);
    bool canPasteV4ModuleSettingsAt (int index) const;
    void duplicateV4InsertAt (int index);
    bool canDuplicateV4InsertAt (int index) const;
    void openV4ModulePresetMenu();
    void closeV4ModulePresetPopover();
    void positionV4ModulePresetPopover();
    void refreshV4ModulePresetPillCaption();
    void applyV4ModuleMiniPreset (int presetIndex);
    void cycleV4ModuleMiniPreset();
    void performEditorUndo();
    void performEditorRedo();
    void invalidateTransientSelectionState();
    std::vector<juce::String> collectV4ModuleParamKeys (mibox::ModuleKind kind, int instance) const;
    void addV4Insert (mibox::ModuleKind kind);
    void removeV4ModuleAt (int index);
    void restoreV4CoreModule (mibox::ModuleKind kind);
    void removeV4SelectedInsert();
    void moveV4Selected (int delta);
    void reorderV4Card (int fromIdx, int toIdx);
    void resetV4CoreOrder();
    void resetV4SelectedModule();
    void resetV4SelectedModuleInternal (bool preserveHeaderParams = false);
    void toggleV4Drawer (int drawerKind);
    void updateV4SelectionWidgets();
    void syncV4ActiveControlsFromApvts();
    void loadV4EqFromApvts (int instance);
    void pushV4EqToApvts (const mibox::ParametricEqParams& next);
    void syncV4EqDockedControls();
    void applyV4EqDockedControls();
    void configureV4InsertSliders (mibox::ModuleKind kind, int instance);
    void syncV4MbBandSlidersFromConfig (int instance);
    void refreshV4ModuleVisualStage (
        const FirstAudioProcessor::TelemetryFrame* preDrainedTelemetry = nullptr);
    juce::String v4SelectedMixParamId() const;
    juce::String v4SelectedAutoGainParamId() const;
    juce::String v4SelectedStLinkParamId() const;
    float v4ReadApvtsDenorm (const juce::String& id, float fallback) const;
    void v4SetApvtsDenorm (const juce::String& id, float value);
    void v4BeginGesture (const juce::String& id);
    void v4EndGesture (const juce::String& id);
    void v4ResetApvtsToDefault (const juce::String& id);
    void styleV4ShellWidgets (const j37panel::UiPalette& palette);
    bool v4SelectedIsInsert() const noexcept;
    bool v4SelectedIsEq() const noexcept;
    void refreshV4PresetPillCaption();

    // File loaders
    void loadNeuralModelFromFile();
    void loadNeuralModelFile (const juce::File& file);
    void refreshNeuralStatus();
    void loadIrFromFile();
    void loadIrFile (const juce::File& file);
    void refreshIrStatus();
    void loadNoisePrintFromFile();
    void loadAutoEqRefFromFile();
    void loadAutoEqRefFile (const juce::File& file);
    void loadNoisePrintFile (const juce::File& file);
    void refreshNoiseStatus();
    void openStageMix (const juce::String& parameterId);

    // Transport & modes
    int currentTransportState() const;
    juce::String currentTransportStatusWord() const;
    void styleTransportButtons();
    void styleSpindownButton();
    void refreshModeButtonCaption();
    void refreshStatusLabel (bool bypassed);
    bool isModeOn (const juce::String& parameterID) const
    {
        const auto value = audioProcessor.parameters.getParameterAsValue (parameterID);
        const auto underlying = value.getValue();
        return underlying.isBool() && static_cast<bool> (underlying);
    }

    // Interface sounds
    void attachInterfaceSounds();
    void attachButtonSounds();
    void attachSliderSounds();
    void attachComboBoxSounds();

    // Declared FIRST so teardownTrace is destroyed LAST.
    j37diag::TeardownScope teardownTrace;

    FirstAudioProcessor& audioProcessor;
    MixBoxLookAndFeel customLookAndFeel;
    MixBoxInlineLookAndFeel inlineLookAndFeel;
    juce::SharedResourcePointer<j37panel::DwellTooltipWindow> tooltipWindow;
    std::vector<TooltipSource> tooltipSources;

    // V4 Shell widgets & state
    std::unique_ptr<V4DrawerBackdrop> v4DrawerBackdrop;
    juce::TextButton v4EngineButton{ "ENGINE" };
    juce::TextButton v4AssistButton{ "ASSIST" };
    juce::TextButton v4SettingsButton{ "SETTINGS" };
    juce::TextButton v4IoSheetButton{ "I/O" };
    juce::TextButton v4DrawerCloseButton{ "CLOSE" };

    // Batch 4: Reference A/B & DSP Assistant floating drawer (v4ActiveDrawer == 4)
    juce::Label refSectionLabel;
    juce::TextButton refLoadButton{ "LOAD REF" };
    juce::ToggleButton refListenButton{ "LISTEN REF" };
    juce::ToggleButton refMatchButton{ "LUFS MATCH" };
    juce::TextButton refRewindButton{ "REWIND" };
    juce::TextButton refClearButton{ "CLEAR" };
    juce::Label refStatusLabel;
    std::unique_ptr<juce::FileChooser> referenceFileChooser;

    juce::Label assistSectionLabel;
    juce::Label assistProfileLabel;
    juce::ComboBox assistProfileBox;
    juce::ToggleButton assistCaptureButton{ "CAPTURE" };
    juce::TextButton assistAnalyzeButton{ "ANALYZE" };
    juce::TextButton assistApplyButton{ "APPLY" };
    juce::TextButton assistUndoButton{ "UNDO" };
    juce::Label assistReportLabel;
    mibox::AssistantSuggestion lastAssistantSuggestion {};
    bool hasAssistantSuggestion = false;
    juce::TextButton v4PresetPrevButton{ "<" };
    juce::TextButton v4PresetNextButton{ ">" };
    juce::Label v4ThemeDrawerLabel;
    juce::Label v4ModeDrawerLabel;
    juce::Label v4GuideDrawerLabel;
    std::unique_ptr<mibox::ui::RackStripComponent> v4RackStrip;
    juce::TextEditor v4PickerSearch;
    std::array<juce::TextButton, 6> v4PickerCategoryButtons;
    int v4PickerCategory = 0; // 0=ALL, 1=SAT, 2=MOD, 3=FILTER, 4=FX, 5=INS
    std::array<juce::TextButton, 3> v4PickerZoneButtons;
    mibox::InsertZone v4PickerTargetZone = mibox::InsertZone::post;
    std::array<juce::TextButton, 3> v4PickerButtons;
    std::array<juce::TextButton, j37panel::numContainers> v4CoreRestoreButtons;
    juce::Viewport v4PickerViewport;
    juce::Component v4PickerContent;
    juce::TextButton v4BackButton{ "< CHAIN" };
    std::array<juce::TextButton, j37panel::maxContainerSubViews> v4SubViewButtons;
    juce::Slider v4ModuleMixSlider;
    juce::Label v4ModuleMixLabel{ {}, "MIX" };
    juce::Slider v4ModuleStLinkSlider;
    juce::TextButton v4ModuleAutoGainButton{ "AUTO GAIN" };
    juce::TextButton v4MoveLeftButton{ "<" };
    juce::TextButton v4MoveRightButton{ ">" };
    juce::TextButton v4BypassInsertButton{ "BYPASS" };
    juce::TextButton v4RemoveInsertButton{ "REMOVE" };
    juce::TextButton v4ResetModuleButton{ "RESET" };
    juce::TextButton v4ModulePresetButton{ "PRESETS" };
    juce::TextButton v4ResetOrderButton{ "RESET ORDER" };
    juce::TextButton v4MonitorMonoButton{ "MONO" };
    juce::TextButton v4MonitorDimButton{ "DIM" };
    std::unique_ptr<mibox::ui::ParametricEqComponent> v4EqView;
    std::unique_ptr<mibox::ui::ModuleVisualStage> v4ModuleVisualStage;
    juce::ComboBox v4EqTypeBox;
    juce::TextButton v4EqAddBandButton{ "+ BAND" };
    juce::TextButton v4EqRemoveBandButton{ "- BAND" };
    juce::TextButton v4EqFlatButton{ "FLAT" };
    juce::TextButton v4EqDynToggleButton{ "DYN" };
    std::array<juce::Label, 6> v4EqControlLabels;
    juce::Slider v4EqFreqSlider;
    juce::Slider v4EqGainSlider;
    juce::Slider v4EqQSlider;
    juce::Slider v4EqDynSlider;
    juce::Slider v4EqThreshSlider;
    juce::Slider v4EqOutSlider;
    std::array<juce::Label, 8> v4InsertLabels;
    std::array<juce::Slider, 8> v4InsertSliders;
    std::vector<juce::String> v4ActiveInsertParamIds;
    std::array<juce::Label, 3> v4InsertChoiceLabels;
    std::array<juce::ComboBox, 3> v4InsertChoiceBoxes;
    std::array<juce::String, 3> v4InsertChoiceParamIds;
    int v4ActiveInsertChoiceCount = 0;
    int v4LastCompModeShown = -1;
    std::array<int, 2> v4CompMbSelectedBand { 0, 0 };
    std::array<bool, 2> v4CompMbLinkAll { false, false };
    juce::ToggleButton v4InsertToggleButton{ "LIMIT" };
    juce::String v4InsertToggleParamId;
    std::array<juce::TextButton, 8> v4CompModeButtons;
    std::array<juce::Label, 4> v4MasterLabels;
    std::array<juce::Slider, 4> v4MasterSliders;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4>
        v4MasterAttachments;
    std::vector<V4RackItem> v4RackEntries;
    int v4SelectedIndex = 0; // 01 · TAPE on open
    std::array<int, j37panel::numContainers> v4SubViewPerContainer{};
    bool v4PickerOpen = false;
    bool v4AllExpanded = false;
    bool v4PortraitDetailOpen = false;
    int v4ActiveDrawer = 0; // 0 = closed, 1 = ENGINE, 2 = SETTINGS, 3 = I/O
    juce::Component::SafePointer<juce::Component> v4DrawerFocusReturn;
    juce::Component::SafePointer<juce::Component> v4PresetFocusReturn;
    bool v4UpdatingDockedEq = false;
    bool v4LastDelaySyncShown = false;
    int v4LastDelayBpmTenths = -1;
    mibox::ui::V4ShellBounds v4Bounds{};
    juce::String v4LastChainSignature;

    // Module Solo state (restores prior bypass states when un-soloed)
    bool v4SoloActive = false;
    mibox::ModuleKind v4SoloKind = mibox::ModuleKind::tape;
    int v4SoloInstance = 0;
    std::vector<mibox::ModuleKind> v4PreSoloBypassedCore;
    struct SavedInsertBypass { mibox::ModuleKind kind; int instance; bool bypass; };
    std::vector<SavedInsertBypass> v4PreSoloInsertBypass;

    // Module Settings Clipboard (parameter suffix -> denorm value, portable across instances)
    bool v4HasCopiedModule = false;
    mibox::ModuleKind v4CopiedModuleKind = mibox::ModuleKind::tape;
    std::vector<std::pair<juce::String, float>> v4CopiedModuleParams;

    // Tracks last-applied mini-preset index per (ModuleKind, instance) for checkmarks & right-click cycle
    std::map<std::pair<mibox::ModuleKind, int>, int> v4LastMiniPresetIndex;
    std::unique_ptr<mibox::ui::ModuleMiniPresetPopover> v4ModulePresetPopover;
    bool v4ModulePresetPopoverOpen = false;

    struct ModulePresetMouseBridge final : public juce::MouseListener
    {
        std::function<void()> onRightClick;
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu() && onRightClick)
                onRightClick();
        }
    };
    ModulePresetMouseBridge v4ModulePresetMouseBridge;

    // Universal right-click context menu & exact value entry for all knobs/sliders
    struct KnobContextMenuHandler final : public juce::MouseListener
    {
        double copiedValue = 0.0;
        bool hasCopiedValue = false;
        std::function<void (const juce::String&)> onBeginEdit;
        std::function<void()> onEndEdit;
        std::function<void (const juce::String&)> onInstantEdit;
        bool wheelUndoPending = false;
        double lastWheelMs = 0.0;

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            auto* slider = dynamic_cast<juce::Slider*> (e.eventComponent);
            if (slider == nullptr || ! onInstantEdit)
                return;
            juce::Component::SafePointer<juce::Slider> safeSlider (slider);
            juce::MessageManager::callAsync ([this, safeSlider]
            {
                if (safeSlider != nullptr && onInstantEdit)
                    onInstantEdit ("Reset Parameter");
            });
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails&) override
        {
            if (dynamic_cast<juce::Slider*> (e.eventComponent) == nullptr)
                return;
            wheelUndoPending = true;
            lastWheelMs = juce::Time::getMillisecondCounterHiRes();
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu())
                return;
            auto* slider = dynamic_cast<juce::Slider*> (e.eventComponent);
            if (slider == nullptr || ! slider->isEnabled())
                return;

            juce::PopupMenu menu;
            menu.addItem (1, "Enter Exact Value...");
            menu.addItem (2, "Reset to Default", slider->isDoubleClickReturnEnabled());
            menu.addSeparator();
            menu.addItem (3, "Copy Value");
            menu.addItem (4, "Paste Value", hasCopiedValue);

            juce::Component::SafePointer<juce::Slider> safeSlider (slider);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (slider),
                                [this, safeSlider] (int result)
                                {
                                    if (safeSlider == nullptr)
                                        return;
                                    if (result == 1)
                                    {
                                        auto editorComp = std::make_unique<juce::TextEditor>();
                                        editorComp->setSize (130, 26);
                                        editorComp->setText (safeSlider->getTextFromValue (safeSlider->getValue()), false);
                                        editorComp->selectAll();
                                        auto* edPtr = editorComp.get();
                                        edPtr->onReturnKey = [this, safeSlider, edPtr]
                                        {
                                            if (safeSlider != nullptr)
                                            {
                                                if (onBeginEdit) onBeginEdit ("Edit " + safeSlider->getTitle());
                                                const double parsed = safeSlider->getValueFromText (edPtr->getText());
                                                safeSlider->setValue (juce::jlimit (safeSlider->getMinimum(),
                                                                                    safeSlider->getMaximum(), parsed),
                                                                      juce::sendNotificationSync);
                                                if (onEndEdit) onEndEdit();
                                            }
                                            if (auto* box = edPtr->findParentComponentOfClass<juce::CallOutBox>())
                                                box->dismiss();
                                        };
                                        edPtr->onEscapeKey = [edPtr]
                                        {
                                            if (auto* box = edPtr->findParentComponentOfClass<juce::CallOutBox>())
                                                box->dismiss();
                                        };
                                        auto& callout = juce::CallOutBox::launchAsynchronously (
                                            std::move (editorComp), safeSlider->getScreenBounds(), nullptr);
                                        callout.setDismissalMouseClicksAreAlwaysConsumed (true);
                                        edPtr->grabKeyboardFocus();
                                    }
                                    else if (result == 2 && safeSlider->isDoubleClickReturnEnabled())
                                    {
                                        if (onBeginEdit) onBeginEdit ("Reset " + safeSlider->getTitle());
                                        safeSlider->setValue (safeSlider->getDoubleClickReturnValue(),
                                                              juce::sendNotificationSync);
                                        if (onEndEdit) onEndEdit();
                                    }
                                    else if (result == 3)
                                    {
                                        copiedValue = safeSlider->getValue();
                                        hasCopiedValue = true;
                                    }
                                    else if (result == 4 && hasCopiedValue)
                                    {
                                        if (onBeginEdit) onBeginEdit ("Paste " + safeSlider->getTitle());
                                        safeSlider->setValue (juce::jlimit (safeSlider->getMinimum(),
                                                                            safeSlider->getMaximum(), copiedValue),
                                                              juce::sendNotificationSync);
                                        if (onEndEdit) onEndEdit();
                                    }
                                });
        }
    };
    KnobContextMenuHandler knobContextMenu;
    juce::TextButton v4RestoreChainButton{ "RESTORE DEFAULT CHAIN" };

    // Core parameter controls
    static constexpr int autoTuneControlCount = 6;
    std::array<juce::Slider, autoTuneControlCount> autoTuneControls;
    std::array<juce::Label, autoTuneControlCount> autoTuneControlLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>,
               autoTuneControlCount> autoTuneAttachments;

    std::array<juce::Slider, controlCount> controls;
    std::array<juce::Label, controlCount> controlLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, controlCount>
        controlAttachments;

    // Core container selectors, toggles & file loaders
    juce::Label languageLabel{ {}, "LANGUAGE" };
    juce::ComboBox languageBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> languageAttachment;

    juce::ComboBox tuningTonicBox;
    juce::ComboBox tuningModeBox;
    juce::Label tuningTonicLabel;
    juce::Label tuningModeLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> tuningTonicAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> tuningModeAttachment;

    juce::ComboBox tapeTypeBox;
    juce::ComboBox valveTypeBox;
    juce::ComboBox pentodeTypeBox;
    juce::ComboBox triodeTypeBox;
    juce::ComboBox transistorTypeBox;
    juce::ComboBox transformerTypeBox;
    juce::ComboBox digitalTypeBox;
    juce::ComboBox vinylTypeBox;
    juce::ComboBox vinylSpeedBox;
    juce::ComboBox speedBox;

    juce::ComboBox vinylGenerationBox;
    juce::ComboBox vinylTurntableBox;
    juce::ComboBox vinylCartridgeBox;
    juce::Label vinylGenerationLabel;
    juce::Label vinylTurntableLabel;
    juce::Label vinylCartridgeLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> vinylGenerationAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> vinylTurntableAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> vinylCartridgeAttachment;

    juce::Label backendLabel;
    juce::ComboBox backendBox;
    j37::render::Backend renderBackendChoice = j37::render::Backend::autoDetect;

    juce::ToggleButton uiSoundsButton;
    juce::Label uiSoundsLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> uiSoundsAttachment;

    juce::ToggleButton antiPhaseGuardButton;
    juce::Label antiPhaseGuardLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> antiPhaseGuardAttachment;


    juce::ToggleButton reducedMotionButton;
    juce::Label reducedMotionLabel;

    juce::TextButton parameterSheetButton{ "OPEN" };
    juce::Label parameterSheetLabel;
    std::unique_ptr<j37panel::ParameterSheet> parameterSheet;

    juce::TextButton guideButton{ "GUIDE" };
    juce::TextButton presetBrowserButton{ "FACTORY STATE" };
    std::unique_ptr<j37panel::HelpSheet> helpSheet;
    std::unique_ptr<mibox::ui::PresetBrowserOverlay> presetBrowserOverlay;

    AsyncFileChooser neuralFileChooser;
    AsyncFileChooser irFileChooser;
    AsyncFileChooser noiseFileChooser;
    AsyncFileChooser autoEqRefFileChooser;

    FileDropButton loadNeuralButton{ "LOAD MODEL" };
    juce::TextButton clearNeuralButton{ "CLEAR" };
    juce::Label neuralStatusLabel;
    juce::String lastShownNeuralStatus;
    juce::String lastShownNeuralTooltip;
    juce::String neuralStatusReason;
    juce::String neuralStatusDetail;

    FileDropButton loadIrButton{ "LOAD IR" };
    juce::TextButton clearIrButton{ "CLEAR IR" };
    juce::Label irStatusLabel;
    juce::String lastShownIrStatus;
    juce::String lastShownIrTooltip;
    juce::String irStatusReason;
    juce::String irStatusDetail;

    FileDropButton loadNoiseButton{ "LOAD PRINT" };
    juce::TextButton clearNoiseButton{ "CLEAR PRINT" };
    juce::Label noiseStatusLabel;
    juce::String lastShownNoiseStatus;
    juce::String lastTransportStatusWord;
    juce::String noiseStatusReason;

    juce::ComboBox diPadBox;
    juce::ComboBox tracksBox;
    juce::Label diPadLabel;
    juce::Label tracksLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> diPadAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> tracksAttachment;

    juce::Label riderAutoLabel;
    juce::ToggleButton riderAutoButton{ "AUTO RIDE" };
    juce::Label riderModeLabel;
    juce::ComboBox riderModeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> riderAutoAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> riderModeAttachment;

    juce::Label limiterModeLabel;
    juce::ComboBox limiterModeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> limiterModeAttachment;

    juce::Label clipperSoftLabel;
    juce::ToggleButton clipperSoftButton{ "SOFT MODE" };
    juce::Label clipperCurveLabel;
    juce::ComboBox clipperCurveBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> clipperSoftAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> clipperCurveAttachment;

    juce::Label antiResModeLabel;
    juce::ComboBox antiResModeBox;
    juce::Label antiResDeltaLabel;
    juce::ToggleButton antiResDeltaButton{ "DELTA" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> antiResModeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> antiResDeltaAttachment;

    juce::Label gateModeLabel;
    juce::ComboBox gateModeBox;
    juce::Label gateFlipLabel;
    juce::ToggleButton gateFlipButton{ "FLIP" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> gateModeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> gateFlipAttachment;

    juce::Label utilMsModeLabel;
    juce::ComboBox utilMsModeBox;
    juce::ToggleButton utilInvertLButton{ juce::String::fromUTF8 ("\xc3\x98 L") };
    juce::ToggleButton utilInvertRButton{ juce::String::fromUTF8 ("\xc3\x98 R") };
    juce::ToggleButton utilMonoButton{ "MONO" };
    juce::ToggleButton utilSwapLrButton{ "SWAP" };
    juce::ToggleButton utilDcBlockButton{ "DC" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> utilMsModeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> utilInvertLAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> utilInvertRAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> utilMonoAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> utilSwapLrAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> utilDcBlockAttachment;

    juce::Label stereoMultibandLabel;
    juce::ToggleButton stereoMultibandButton{ "MULTIBAND" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> stereoMultibandAttachment;

    juce::Label ditherOnLabel;
    juce::ToggleButton ditherOnButton{ "ACTIVE" };
    juce::Label ditherBitsLabel;
    juce::ComboBox ditherBitsBox;
    juce::Label ditherShapingLabel;
    juce::ComboBox ditherShapingBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ditherOnAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ditherBitsAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ditherShapingAttachment;

    juce::Label dehumAdaptiveLabel;
    juce::ToggleButton dehumAdaptiveButton{ "ADAPT" };
    juce::Label dehumDeltaLabel;
    juce::ToggleButton dehumDeltaButton{ "DELTA" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> dehumAdaptiveAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> dehumDeltaAttachment;

    juce::Label denoiseLearnLabel;
    juce::ToggleButton denoiseLearnButton{ "LEARN" };
    juce::Label denoiseAdaptiveLabel;
    juce::ToggleButton denoiseAdaptiveButton{ "ADAPT" };
    juce::Label denoiseDeltaLabel;
    juce::ToggleButton denoiseDeltaButton{ "DELTA" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> denoiseLearnAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> denoiseAdaptiveAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> denoiseDeltaAttachment;

    juce::Label exciterOsLabel;
    juce::ComboBox exciterOsBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> exciterOsAttachment;

    juce::Label unmaskScSourceLabel;
    juce::ComboBox unmaskScSourceBox;
    juce::Label unmaskDeltaLabel;
    juce::ToggleButton unmaskDeltaButton{ "DELTA" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> unmaskScSourceAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> unmaskDeltaAttachment;

    juce::Label voicesDoublerVoicesLabel;
    juce::ComboBox voicesDoublerVoicesBox;
    juce::Label voicesHarmModeLabel;
    juce::ComboBox voicesHarmModeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> voicesDoublerVoicesAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> voicesHarmModeAttachment;

    juce::Label spectralFreezeLabel;
    juce::ToggleButton spectralFreezeButton{ "FREEZE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> spectralFreezeAttachment;

    juce::Label autoEqTargetLabel;
    juce::ComboBox autoEqTargetBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> autoEqTargetAttachment;
    juce::ToggleButton autoEqLearnButton{ "LEARN REF" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoEqLearnAttachment;
    juce::TextButton autoEqLoadRefButton{ "LOAD REF" };
    juce::TextButton autoEqClearRefButton{ "CLEAR" };


    juce::TextButton transportStopButton{ "STOP" };
    juce::TextButton transportPlayButton{ "PLAY" };
    juce::TextButton transportStartButton{ "START" };
    SpindownButton spindownButton{ "SPINDOWN" };

    juce::ToggleButton bypassButton{ "BYPASS" };
    juce::ToggleButton deltaButton{ "DELTA" };
    juce::TextButton themeButton{ "DARK THEME" };
    juce::TextButton userThemeButton{ "COLOURS" };
    juce::Label userThemeLabel;
    std::unique_ptr<j37panel::UserThemeWindow> userThemeWindow;

#if JUCE_DEBUG
    std::unique_ptr<melatonin::Inspector> inspector;
#endif

    juce::TextButton copyBButton{ "COPY B" };
    juce::TextButton compareButton{ "A/B" };
    juce::TextButton undoButton{ "UNDO" };
    juce::TextButton redoButton{ "REDO" };
    juce::ToggleButton polarityButton{ "POLARITY" };
    juce::ToggleButton oscButton{ "OSCRing" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> oscAttachment;
    juce::ToggleButton levelsButton{ "LEVELS" };
    bool levelsVisible = true;
    juce::TextButton randomButton{ "RND" };
    std::unique_ptr<mibox::ui::DiceModePopover> v4DicePopover;
    DiceMode diceMode = DiceMode::creative;
    bool v4DicePopoverOpen = false;
    bool v4DicePopoverPinned = false;
    double v4DiceHoverStartMs = 0.0;
    double v4DiceLeaveStartMs = 0.0;

    struct DiceHoverBridge final : public juce::MouseListener
    {
        FirstAudioProcessorEditor& owner;
        explicit DiceHoverBridge (FirstAudioProcessorEditor& o) : owner (o) {}

        void mouseEnter (const juce::MouseEvent& e) override
        {
            if (e.eventComponent == &owner.randomButton && ! e.source.isTouch())
                owner.openDicePopover (false);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.eventComponent == &owner.randomButton && e.mods.isRightButtonDown())
            {
                owner.openDicePopover (true);
                return;
            }
            if (owner.v4DicePopoverOpen && owner.v4DicePopover != nullptr)
            {
                const auto posInEditor = e.getEventRelativeTo (&owner).getPosition();
                if (! owner.v4DicePopover->getBounds().contains (posInEditor)
                    && ! owner.randomButton.getBounds().contains (posInEditor))
                    owner.closeDicePopover();
            }
            if (owner.v4ModulePresetPopoverOpen && owner.v4ModulePresetPopover != nullptr)
            {
                const auto posInEditor = e.getEventRelativeTo (&owner).getPosition();
                if (! owner.v4ModulePresetPopover->getBounds().contains (posInEditor)
                    && ! owner.v4ModulePresetButton.getBounds().contains (posInEditor))
                    owner.closeV4ModulePresetPopover();
            }
        }
    };
    DiceHoverBridge v4DiceHoverBridge { *this };

    j37panel::OscRing oscRing;
    bool oscPublishedOn = false;

    juce::ComboBox oversamplingBox;
    juce::Label oversamplingLabel;
    juce::ComboBox delayTypeBox;
    juce::Label delayTypeLabel;
    juce::Label delaySyncLabel;
    juce::ToggleButton delaySyncButton{ "SYNC DELAY" };
    juce::TextButton modeCycleButton{ "MODE: OFF" };

    int compareMirrorTick = 0;
    int animationPaintTick = 0;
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
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> transistorTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> transformerTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> digitalTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> vinylTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> vinylSpeedAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> speedAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> delayTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> delaySyncAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> oversamplingAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> deltaAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> polarityAttachment;

    juce::Label rendererLabel;
    juce::Label titleLabel;
    juce::Label statusLabel;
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

    juce::Label harmonicsReadout;
    bool titleIconSet = false;
    juce::Label bpmReadout;
    juce::Label subfundLabel;
    juce::Label subfundReadout;
    juce::Label antiPhaseLabel;
    juce::Label antiPhaseReadout;
    juce::String lastShownAntiPhase;

    LevelMeter inputMeter{ "INPUT", "" };
    LevelMeter outputMeter{ "OUTPUT", "" };
    CompressorMeter compressorMeterIn{ "COMP GR", "insert compressors" };
    CompressorMeter compressorMeterOut{ "TOTAL GR", "dynamics & limiter" };

    float glowAmount = 0.0f;
    float driftAmount = 0.5f;
    float animPhase = 0.0f;
    bool currentBypassDisplay = false;

    j37panel::ThemeChoice themeChoice = j37panel::ThemeChoice::ivory;
    bool darkTheme = false;
    int uiScalePercent = 100;
    std::vector<ScaledLabelStyle> scaledLabels;
    juce::Label uiScaleLabel;
    juce::ComboBox uiScaleBox;

    int lastShownTransport = -1;
    bool lastShownSpindown = false;
    std::chrono::steady_clock::time_point lastAnimationFrame{};
    float smoothedMachineSpeed = 1.0f;

    juce::OpenGLContext openGLContext;
    int openGLAttachAttemptsLeft = 0;
    int nativeSceneAttachAttemptsLeft = 0;
    bool renderSetupComplete = false;
    bool phoneLayoutActive = false;
    std::unique_ptr<j37::render::NativeRenderer> nativeRenderer;
    juce::uint64 lastSceneUniformRevision = 0;
    int appliedSwapInterval = -1;
    int lastPublishedOscSector = -1;

    PanelTextureWeights panelTextureWeights;
    float panelTextureDrive = 0.0f;
    float panelTextureGainReduction = 0.0f;
    juce::Image panelTextureImage;

    TapeScene tapeScene;
    float sceneDrive = 0.0f;
    std::unique_ptr<juce::AlertWindow> savePresetWindow;

    UiSoundEngine uiSounds;
    bool lastShownUiSoundEnabled = false;
    int uiSoundTickCountdown = 0;
    static constexpr int uiSoundTickGateFrames = 3;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FirstAudioProcessorEditor)
};
