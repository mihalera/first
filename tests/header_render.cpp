/*  ============================================================================
    The header's offscreen render: what the panel actually puts on the pixels.

    WHY THIS EXISTS. The machine-state badge - the lamp and the words STEREO /
    REAL TIME, or BYPASSED / DRY - has been wrong on screen three times while every
    geometric harness was green: a pill wider than the header, a pill a third of the
    header wide with the caption pushed into it, and a caption on a plate bigger than
    the caption. tests/layout/deck_dust_test.cpp measures the numbers those reports
    were about - the badge is the words plus the lamp's reach - and numbers were never
    the whole story: "the sign is crooked" is a claim about the rendering.

    So this harness renders. JUCE paints a component into a juce::Image through an
    ordinary Graphics with no window and no display, which is why the check can be an
    ordinary test binary: the editor is built the way a host builds it, its whole
    surface is painted into an image at three real window widths, and every claim
    below is made against the pixels that came out. There is no new UI framework here
    and no second implementation of the header to drift from the first.

    THE ONE THING THAT MAKES "NO PLATE" A PIXEL FACT. The header has a gradient, a
    grain layer and a live shimmer, so "compare it with the panel colour" is a
    guess with a tolerance. Instead the harness paints the SAME editor a second time
    in the same frame with the caption collapsed to nothing (Probe::collapseCaption)
    and subtracts: every pixel of the header's second row that changes between the
    two renders is a pixel the badge drew. The claim is that those pixels are the
    lamp's disc and bloom and the caption's own glyphs - and nothing else, at zero
    tolerance, anywhere in the row. A plate behind the words changes thousands of
    pixels that are neither; so does a pill wider than the sign.

    The claims are made per width on the main page - and per PALETTE and per
    TRANSLATION at the panel's minimum width, because the badge is measured from its
    words: a longer translation is a layout case, and a different palette is different
    ink on the same geometry. And on SETTINGS, where the badge used to stand down and
    now keeps the row, with the language selector below it on the page.

      plate  nothing is drawn in the badge's row but the lamp and the glyphs. Every
             pixel that differs between the two renders is inside the glyph ink or
             inside the lamp's disc and bloom - so there is no plate, no pill and no
             shadow, neither around the words nor in the gaps between them.
      fit    the caption's ink is inside its box on every side, so no glyph is
             clipped by the edge the words are drawn against, and the ink is tall
             enough to be glyphs rather than a smear.
      lamp   the lamp's disc is drawn and the gap between it and the first glyph is
             empty: the lamp does not sit on the words.
      row    the lamp starts after LEVELS ON/OFF ends and the badge ends inside the
             header, so the second row is shared rather than overdrawn.
      state  BYPASSED / DRY and STEREO / REAL TIME give the same lamp pixel and boxes
             measured from their own words, and switching back restores the first
             state's box exactly - no leftover of the previous width.

    The compact landscape phone is the other place the same failure lives. At 800 x 360
    the controls band is 266 px tall and every page's member band - the captions, lists,
    keys and readouts under the knobs - is solved inside 50 of them, so "caption on the
    next row's field" is an arithmetic slip away on any page, not only on the MACHINE
    page Codex reported. Each of the thirteen FX, RACK and SETUP pages is therefore
    rendered at that size in both themes and every caption is checked against every
    other caption and field: no two share a pixel, each caption ends above the field it
    names, and all of them live inside the band. Six of those renders are written out as
    PNGs (tests/render_evidence/, via J37_RENDER_EVIDENCE_DIR) so the claim can be looked
    at rather than only believed.

    Every claim has a negative control at the foot of this file: the same analysis is
    run against an image this harness deliberately damages - the plate painted back
    behind the words, a pill wider than the sign, a glyph clipped by the box, the lamp
    moved onto the first letter, the badge widened over LEVELS, the previous state's
    width left behind - and each control must FAIL the claim it targets. A check that
    cannot fail is not a check, and these are the reports the user actually made.

    Reads the panel through the friend declaration in PluginEditor.h
    (`J37HeaderRenderProbe`): the badge's box, the LEVELS switch, the caption's own
    text and the page on screen are facts the panel already uses, and a render test
    that re-derived them could agree with itself while disagreeing with the paint
    routine it is supposed to be checking.
   ============================================================================ */

#include <juce_gui_basics/juce_gui_basics.h>

#include "GUI/PanelTabs.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <array>
#include <cstdio>
#include <vector>

//==============================================================================
/*  The panel's own members, through the friend declaration in PluginEditor.h.

    Global scope on purpose: that is where the friend declaration names it, and the
    helpers below only alias it.
*/
struct J37HeaderRenderProbe
{
    explicit J37HeaderRenderProbe (FirstAudioProcessorEditor& e) : editor (e) {}

    /**  One press on GUIDE, as the button does it. */
    void pressGuide() { editor.toggleHelpSheet(); }

    bool guideOpen() const { return editor.helpSheet != nullptr && editor.helpSheet->isOpen(); }

    bool guideCoversEditor() const
    {
        return editor.helpSheet != nullptr
               && editor.helpSheet->getBounds() == editor.getLocalBounds();
    }

    /**  The sheet painted on its own, so the overlay can be checked without the
        panel it covers. */
    juce::Image guideShot() const
    {
        if (editor.helpSheet == nullptr || editor.helpSheet->getWidth() < 2)
            return {};

        auto& sheet = *editor.helpSheet;
        juce::Image image (juce::Image::ARGB, sheet.getWidth(), sheet.getHeight(), true);
        juce::Graphics g (image);
        sheet.paintEntireComponent (g, true);
        return image;
    }

    /**  How many distinct colours a sampled grid of the sheet holds. A painted
        illustration has hundreds; a rectangle filled with one brush has one. */
    static int colourCount (const juce::Image& image)
    {
        if (! image.isValid())
            return 0;

        juce::SortedSet<juce::uint32> seen;
        for (int y = 0; y < image.getHeight(); y += 7)
            for (int x = 0; x < image.getWidth(); x += 7)
                seen.add (image.getPixelAt (x, y).getARGB());

        return seen.size();
    }

    juce::Rectangle<int> badge() const { return editor.statusBadgeBounds(); }
    juce::Rectangle<int> levels() const { return editor.levelsButton.getBounds(); }
    /** Where the SETTINGS page put its LANGUAGE selector, so a claim can say the
        badge's row and the selector do not share a pixel. */
    juce::Rectangle<int> language() const { return editor.languageBox.getBounds(); }

    /**  The MACHINE page's ten type selectors in layout order, each with the caption
        label that names it. The labels are ordinary members of the editor, so this
        reads exactly the components the page paints - including whether they were
        ever ADDED to it, which is not something a placed rectangle can tell you. */
    struct TypeCell
    {
        juce::Label& label;
        juce::ComboBox& box;
    };

    std::array<TypeCell, 10> machineTypeCells() const
    {
        return {{{ editor.tapeTypeLabel, editor.tapeTypeBox },
                 { editor.valveTypeLabel, editor.valveTypeBox },
                 { editor.pentodeTypeLabel, editor.pentodeTypeBox },
                 { editor.triodeTypeLabel, editor.triodeTypeBox },
                 { editor.transistorTypeLabel, editor.transistorTypeBox },
                 { editor.transformerTypeLabel, editor.transformerTypeBox },
                 { editor.digitalTypeLabel, editor.digitalTypeBox },
                 { editor.vinylTypeLabel, editor.vinylTypeBox },
                 { editor.speedLabel, editor.speedBox },
                 { editor.vinylSpeedLabel, editor.vinylSpeedBox }}};
    }
    /**  One caption or field on the active page, named so a failure can say WHICH
        one, and carrying the index of the field it names (if it names one) so the
        claim can say the two are stacked rather than merely not overlapping.
        `namesField` marks a caption the panel pairs with a control through one
        placement call; a page where that caption has no field FAILS the claim, which
        is what stops a pairing change from leaving a caption unchecked. */
    struct PageItem
    {
        juce::Rectangle<int> bounds;
        juce::String name;
        bool caption = false;
        int fieldBelow = -1;
        bool namesField = false;
        const juce::Component* member = nullptr;
    };

    /**  A member caption and the control it names. The panel pairs the two through
        one placement call - placeSetting(), placeDeckSwitch() - and that pairing is
        not the member table's order: SETTINGS lists uiSoundsButton before
        uiSoundsLabel, so pairing a caption with whatever non-label came next in the
        table left UI SOUNDS' button unpaired and its straddle unchecked. The pairs
        are stated here instead, and a caption the harness does not know fails rather
        than passing unexamined. */
    struct MemberPair
    {
        juce::Label* caption;
        juce::Component* field;
    };

    std::vector<MemberPair> memberPairs() const
    {
        return {{ &editor.diPadLabel, &editor.diPadBox },
                { &editor.tracksLabel, &editor.tracksBox },
                { &editor.inputEqOrderLabel, &editor.inputEqOrderBox },
                { &editor.outputEqOrderLabel, &editor.outputEqOrderBox },
                { &editor.oversamplingLabel, &editor.oversamplingBox },
                { &editor.languageLabel, &editor.languageBox },
                { &editor.uiSoundsLabel, &editor.uiSoundsButton },
                { &editor.antiPhaseGuardLabel, &editor.antiPhaseGuardButton },
                { &editor.parameterSheetLabel, &editor.parameterSheetButton },
                { &editor.uiScaleLabel, &editor.uiScaleBox },
                { &editor.userThemeLabel, &editor.userThemeButton },
                { &editor.backendLabel, &editor.backendBox },
                { &editor.delayTypeLabel, &editor.delayTypeBox },
                { &editor.delaySyncLabel, &editor.delaySyncButton },
                { &editor.delayRateLabel, &editor.delayRateBox }};
    }

    /**  The member Labels that report a value instead of naming a control: a readout
        is a field of the page, not a caption over one. */
    std::vector<juce::Label*> memberReadouts() const
    {
        return { &editor.neuralStatusLabel, &editor.irStatusLabel, &editor.noiseStatusLabel };
    }

    /**  The active page's captions and fields: the member band's labels, lists, keys
        and readouts, read through tabMemberComponents() - the list resized() hides
        and shows by - plus the page's knob captions. Reading the panel's own table
        is what stops this harness from checking a second copy of the page that the
        panel does not draw, which is exactly how the MACHINE page rendered ten
        lists under seven names. */
    std::vector<PageItem> pageFurniture() const
    {
        std::vector<PageItem> items;
        const auto pairs = memberPairs();
        const auto readouts = memberReadouts();

        for (auto* member : editor.tabMemberComponents())
            addMember (member, readouts, items);

        //  The field a caption names is the control the panel placed it over, never
        //  the member that happened to follow it in the table.
        pairCaptionsWithFields (items, pairs);

        //  The knobs' own captions. They are placed by the tile solver (never by
        //  the member band), so they are captions with no field of their own here -
        //  a knob's paint area is not furniture that can be checked as a box - but
        //  a knob caption that walked into a member band would still be printed on
        //  top of a list, which is the failure this whole claim is about.
        addCaptions (editor.controlLabels, items);
        addCaptions (editor.autoTuneControlLabels, items);
        addCaptions (editor.compressorControlLabels, items);

        return items;
    }

    /**  One member of the page's table, as the item the claim checks: a caption
        (whose field pairCaptionsWithFields fills in), a readout, or a field. */
    static void addMember (juce::Component* member,
                           const std::vector<juce::Label*>& readouts,
                           std::vector<PageItem>& items)
    {
        if (member == nullptr || ! member->isVisible() || member->getBounds().isEmpty())
            return;

        const auto bounds = member->getBounds();
        auto* label = dynamic_cast<juce::Label*> (member);

        if (label == nullptr)
        {
            items.push_back ({ bounds, juce::String ("field"), false, -1, false, member });
            return;
        }

        const auto text = label->getText();

        if (isReadout (readouts, label))
        {
            items.push_back ({ bounds,
                               text.isNotEmpty() ? text : juce::String ("readout"),
                               false, -1, false, member });
            return;
        }

        //  Every other member Label is a caption that names a control. One with no
        //  pair on record is not quietly treated as free-standing: it is marked as
        //  naming a field, so the claim refuses it instead of skipping it.
        items.push_back ({ bounds,
                           text.isNotEmpty() ? text : juce::String ("caption"),
                           true, -1, true, member });
    }

    /**  Point each caption at the item its paired control became. The pair is the
        panel's own placement pairing, so a re-ordered member table cannot break it;
        a caption whose control is not on this page stays unpaired, and the claim
        then refuses it rather than skipping its straddle. */
    static void pairCaptionsWithFields (std::vector<PageItem>& items,
                                        const std::vector<MemberPair>& pairs)
    {
        for (const auto& pair : pairs)
        {
            const auto caption = indexOf (items, pair.caption);
            const auto field = indexOf (items, pair.field);

            if (caption >= 0 && field >= 0)
                items[static_cast<std::size_t> (caption)].fieldBelow = field;
        }
    }

    /**  The item a member became, or -1 when the member is not on this page. */
    static int indexOf (const std::vector<PageItem>& items, const juce::Component* member)
    {
        for (std::size_t i = 0; i < items.size(); ++i)
            if (items[i].member == member)
                return static_cast<int> (i);

        return -1;
    }

    static bool isReadout (const std::vector<juce::Label*>& readouts, const juce::Label* label)
    {
        for (auto* readout : readouts)
            if (readout == label)
                return true;

        return false;
    }

    /**  The visible captions of one knob table (the panel's, or a page's own). */
    template <std::size_t size>
    static void addCaptions (const std::array<juce::Label, size>& labels,
                             std::vector<PageItem>& items)
    {
        for (const auto& label : labels)
        {
            if (! label.isVisible() || label.getBounds().isEmpty())
                continue;

            items.push_back ({ label.getBounds(), label.getText(), true, -1, false, &label });
        }
    }

    juce::Rectangle<int> header() const { return editor.getEditorLayout().header; }
    /**  The controls band the page's captions and fields have to live inside. */
    juce::Rectangle<int> controlsBand() const { return editor.getEditorLayout().controls; }
    /**  The last cell of the header's switch grid. The grid must END clear of the
        card's countersunk corner screw, or the key's rounded end runs under it. */
    juce::Rectangle<int> lastSwitchKey() const { return editor.glueButton.getBounds(); }
    /**  The brand strip and the renderer caption share the header's first row; the
        caption must never walk over the strip when the switch grid grows. */
    juce::Rectangle<int> brandStrip() const { return editor.brandLabel.getBounds(); }
    juce::Rectangle<int> rendererCaption() const { return editor.rendererLabel.getBounds(); }
    bool rendererCaptionVisible() const { return editor.rendererLabel.isVisible(); }
    /**  The LEVELS grid's two rows: the loudness meters and the compressor ladders. */
    juce::Rectangle<int> loudnessCell() const { return editor.inputMeter.getBounds(); }
    juce::Rectangle<int> ladderCell() const { return editor.compressorMeterIn.getBounds(); }
    const j37panel::UiPalette& palette() const { return j37panel::paletteFor (editor.darkTheme); }
    bool badgeShown() const { return editor.statusLabel.isVisible(); }
    juce::String caption() const { return editor.statusLabel.getText(); }
    juce::Font captionFont() const { return editor.statusLabel.getFont(); }
    int tab() const { return editor.currentTab; }
    void openPage (int page) { editor.setCurrentTab (page); }

    /**  The caption, through the two calls the panel's timer makes for it. The timer
        itself cannot be used here: it returns immediately unless the editor is on a
        desktop (`isShowing()`), and this harness deliberately has no window. These
        are the same two lines the timer runs - set the words, re-measure the badge -
        so the harness cannot produce a box the panel would not. */
    void showCaption (const juce::String& text)
    {
        editor.statusLabel.setText (text, juce::dontSendNotification);
        editor.placeStatusBadge();
    }

    /**  The caption collapsed to nothing, for the second render: the same frame with
        no badge in it. Its text is left alone, so a later placeStatusBadge() puts the
        badge back exactly where it was. */
    void collapseCaption() { editor.statusLabel.setBounds (0, 0, 0, 0); }
    void restoreCaption() { editor.placeStatusBadge(); }

    /**  A palette and a language, applied the way the panel applies them. Both are
        live properties of the editor rather than of its construction, and the badge's
        geometry comes from MEASURED text - so a translation is a layout case (a
        longer caption in the same row) and a palette is different ink on the same
        geometry. Neither writes a preference: persisting belongs to the handlers the
        user drives, not to these two. */
    j37panel::ThemeChoice theme() const { return editor.themeChoice; }

    void useTheme (j37panel::ThemeChoice choice)
    {
        editor.themeChoice = choice;
        editor.applyTheme();
    }

    void useLanguage (int languageIndex) { editor.applyLanguage (languageIndex); }

    /**  The USER palette is a global the editor copies at applyTheme() time, so a
        harness that does not set it renders whatever palette this machine's owner
        saved. The matrix sets its own, and the run puts this one back. */
    void useUserPalette (const j37panel::UiPalette& palette) { j37panel::userPalette = palette; }

    /**  The panel's live shimmer - the dots that drift eight times a second over the
        surface. It is a clock, not the badge, and two paints in different steps differ
        in those dots and in nothing else, so it is read and written here to take the
        clock out of the measurement. */
    float shimmer() const { return editor.panelTextureWeights.shimmer; }
    void setShimmer (float value) { editor.panelTextureWeights.shimmer = value; }

    // Mix Box V4 live shell inspection helpers (P2-P5, P7-P9)
    bool isV4ShellActive() const noexcept { return editor.v4ShellActive; }
    void setV4ShellActive (bool active)
    {
        editor.v4ShellActive = active;
        editor.resized();
        editor.repaint();
    }
    const mibox::ui::V4ShellBounds& v4Bounds() const noexcept { return editor.v4Bounds; }
    bool v4RackStripVisible() const noexcept
    {
        return editor.v4RackStrip != nullptr && editor.v4RackStrip->isVisible();
    }
    bool v4AddButtonVisible() const noexcept
    {
        return editor.v4RackStrip != nullptr && editor.v4RackStrip->isAddButtonVisible();
    }
    juce::Rectangle<int> v4AddButtonBounds() const noexcept
    {
        return editor.v4RackStrip != nullptr ? editor.v4RackStrip->getAddButtonBounds()
                                             : juce::Rectangle<int>{};
    }
    void v4SelectEntry (int idx, bool openDetail = false)
    {
        editor.selectV4RackEntry (idx, openDetail);
    }
    void v4SetPortraitDetail (bool open)
    {
        editor.v4PortraitDetailOpen = open;
        editor.resized();
        editor.repaint();
    }
    void v4AddEqInsert() { editor.addV4Insert (mibox::ModuleKind::insertEq); }
    void v4RemoveSelectedInsert() { editor.removeV4SelectedInsert(); }
    void v4ReorderCard (int fromIdx, int toIdx) { editor.reorderV4Card (fromIdx, toIdx); }
    void v4SetExpandedAll (bool expanded)
    {
        editor.v4AllExpanded = expanded;
        if (editor.v4RackStrip != nullptr)
            editor.v4RackStrip->setExpandedAll (expanded);
        editor.resized();
        editor.repaint();
    }
    bool v4IsExpandedAll() const noexcept
    {
        return editor.v4RackStrip != nullptr && editor.v4RackStrip->isExpandedAll();
    }
    int v4CardCount() const noexcept
    {
        return editor.v4RackStrip != nullptr
                   ? static_cast<int> (editor.v4RackStrip->getCardCount())
                   : 0;
    }
    bool v4IoSheetWidgetsVisible() const noexcept
    {
        return editor.inputMeter.isVisible() && editor.outputMeter.isVisible()
               && editor.compressorMeterIn.isVisible() && editor.compressorMeterOut.isVisible();
    }
    bool v4EqVisible() const noexcept
    {
        return editor.v4EqView != nullptr && editor.v4EqView->isVisible()
               && editor.v4EqTypeBox.isVisible();
    }
    bool v4TapeSceneVisible() const noexcept { return editor.tapeScene.isVisible(); }
    void v4ToggleDrawer (int which) { editor.toggleV4Drawer (which); }
    int v4ActiveDrawer() const noexcept { return editor.v4ActiveDrawer; }
    bool v4EngineDrawerWidgetsVisible() const noexcept
    {
        return editor.polarityButton.isVisible() && editor.autoGainButton.isVisible()
               && editor.oversamplingBox.isVisible();
    }
    bool v4SettingsDrawerWidgetsVisible() const noexcept
    {
        return editor.themeButton.isVisible() && editor.userThemeButton.isVisible()
               && editor.languageBox.isVisible() && editor.uiScaleBox.isVisible();
    }

    FirstAudioProcessorEditor& editor;
};

//==============================================================================
namespace
{

using Probe = J37HeaderRenderProbe;

int failures = 0;
int checks = 0;

void expect (bool ok, const juce::String& what)
{
    ++checks;

    if (! ok)
    {
        ++failures;
        std::printf ("FAIL  %s\n", what.toRawUTF8());
    }
}

juce::Colour pixel (const juce::Image& image, int x, int y)
{
    if (! image.getBounds().contains (x, y))
        return {};

    return image.getPixelAt (x, y);
}

int luma (juce::Colour c) noexcept
{
    return (c.getRed() * 299 + c.getGreen() * 587 + c.getBlue() * 114) / 1000;
}

int levelDifference (juce::Colour a, juce::Colour b) noexcept
{
    return juce::jmax (std::abs (a.getRed() - b.getRed()),
                       std::abs (a.getGreen() - b.getGreen()),
                       std::abs (a.getBlue() - b.getBlue()));
}

//==============================================================================
/*  One rendered state of the panel: the image plus everything the claims need to
    name a rectangle in it. */
struct Shot
{
    juce::Image image;
    juce::Rectangle<int> header;
    juce::Rectangle<int> badge;
    juce::Rectangle<int> caption;
    juce::Rectangle<int> levels;
    juce::String text;
    bool shown = false;
};

juce::Image paint (juce::Component& editor)
{
    juce::Image image (juce::Image::ARGB, juce::jmax (1, editor.getWidth()),
                       juce::jmax (1, editor.getHeight()), true);

    juce::Graphics g (image);
    editor.paintEntireComponent (g, true);

    return image;
}

Shot takeShot (juce::Component& editor, const Probe& probe)
{
    Shot shot;
    shot.image = paint (editor);
    shot.header = probe.header();
    shot.levels = probe.levels();
    shot.badge = probe.badge();
    shot.text = probe.caption();
    shot.shown = probe.badgeShown() && ! shot.badge.isEmpty();

    if (shot.shown)
        shot.caption = shot.badge.withTrimmedLeft (j37panel::badge::lampReach);

    return shot;
}

/** The badge's row: LEVELS ON/OFF ends on its left, the header's right edge on its
    right, and it is two pixels taller than the badge on each side, so a plate taller
    than the words cannot hide outside it. */
juce::Rectangle<int> badgeRow (const Shot& shot)
{
    const auto left = shot.levels.getRight() + 1;
    const auto right = shot.header.getRight() - 6;

    return {left, shot.badge.getY() - 2, juce::jmax (0, right - left), shot.badge.getHeight() + 4};
}

/** The caption's ink: pixels whose luminance is far from the box's dominant one. The
    box's own two levels are measured from the box, so this works on a light panel and
    on a dark one without a palette. */
juce::Rectangle<int> inkBounds (const juce::Image& image, juce::Rectangle<int> box)
{
    std::vector<int> histogram (256, 0);

    for (int y = box.getY(); y < box.getBottom(); ++y)
        for (int x = box.getX(); x < box.getRight(); ++x)
            ++histogram[static_cast<std::size_t> (luma (pixel (image, x, y)))];

    int background = 0;
    for (int i = 1; i < 256; ++i)
        if (histogram[static_cast<std::size_t> (i)]
            > histogram[static_cast<std::size_t> (background)])
            background = i;

    //  `far` is a macro in the Windows headers, so the other end of the box's
    //  contrast is named for what it is.
    int extreme = background;
    int offset = 0;
    for (int i = 0; i < 256; ++i)
        if (std::abs (i - background) > offset && histogram[static_cast<std::size_t> (i)] > 0)
        {
            offset = std::abs (i - background);
            extreme = i;
        }

    const auto threshold = juce::jmax (12, std::abs (extreme - background) / 3);

    juce::Rectangle<int> bounds;
    for (int y = box.getY(); y < box.getBottom(); ++y)
        for (int x = box.getX(); x < box.getRight(); ++x)
            if (std::abs (luma (pixel (image, x, y)) - background) > threshold)
                bounds = bounds.isEmpty()
                             ? juce::Rectangle<int> (x, y, 1, 1)
                             : bounds.getUnion (juce::Rectangle<int> (x, y, 1, 1));

    return bounds;
}

int inkCount (const juce::Image& image, juce::Rectangle<int> box, int background)
{
    int count = 0;

    for (int y = box.getY(); y < box.getBottom(); ++y)
        for (int x = box.getX(); x < box.getRight(); ++x)
            if (std::abs (luma (pixel (image, x, y)) - background) > 40)
                ++count;

    return count;
}

//==============================================================================
/*  The claims, each one a predicate so the negative controls can ask the same
    question of a damaged image. */

/** The badge's box in the form StatusBadge.h speaks: the shipped helpers below take
    this, so the test does not re-do the lamp's arithmetic. */
j37panel::badge::Box badgeBox (const Shot& shot)
{
    return {shot.badge.getX(), shot.badge.getY(), shot.badge.getWidth(), shot.badge.getHeight()};
}

/** Where the lamp is allowed to be: its disc and the bloom around it, with a pixel
    of air for the anti-aliasing on the ellipse's edge. lampReach is what the badge's
    width already reserves for exactly this. */
juce::Rectangle<int> lampBox (const Shot& shot)
{
    const auto radius = j37panel::badge::lampRadius + 2 * j37panel::badge::lampGlow + 1;
    const auto centreX = j37panel::badge::lampCentreX (badgeBox (shot));

    return {centreX - radius, shot.badge.getCentreY() - radius, radius * 2, radius * 2};
}

/** Everything the badge is allowed to paint in its row: its glyphs and its lamp. */
juce::Rectangle<int> drawnByBadge (const Shot& shot)
{
    return inkBounds (shot.image, shot.caption).expanded (1).getUnion (lampBox (shot).expanded (1));
}

/**  Plate: the badge's row contains the lamp and the glyphs and NOTHING else.

     `bare` is the same editor painted in the same frame with the caption collapsed,
     so every pixel that differs between the two is a pixel the badge put there. Each
     of them has to be inside the glyph ink or inside the lamp - a plate behind the
     words would change the whole row, and the gaps between the letters would be the
     first thing to give it away.

     `allowed` comes from the undamaged render: the negative controls pass the same
     rectangle, so a plate that covers the glyphs is measured against where the glyphs
     were. Returns the number of pixels drawn outside those two places. */
int strayDrawing (const Shot& shot, const juce::Image& bare, juce::Rectangle<int> allowed)
{
    if (! shot.shown)
        return -1;

    int drawn = 0;
    int stray = 0;
    juce::Rectangle<int> where;

    for (int y = badgeRow (shot).getY(); y < badgeRow (shot).getBottom(); ++y)
        for (int x = badgeRow (shot).getX(); x < badgeRow (shot).getRight(); ++x)
        {
            if (levelDifference (pixel (shot.image, x, y), pixel (bare, x, y)) == 0)
                continue;

            ++drawn;

            if (allowed.contains (x, y))
                continue;

            ++stray;
            where = where.isEmpty() ? juce::Rectangle<int> (x, y, 1, 1)
                                    : where.getUnion (juce::Rectangle<int> (x, y, 1, 1));
        }

    std::printf ("      the badge drew %d px in its row: %d of them outside the glyphs and the "
                 "lamp",
                 drawn, stray);

    if (stray > 0)
        std::printf (", from %d,%d to %d,%d", where.getX(), where.getY(), where.getRight(),
                     where.getBottom());

    std::printf ("\n");

    return stray;
}

/** Fit: glyphs on the pixels, inside the box, with air on every side. A caption too
    wide for its box is squeezed by drawFittedText and its ink runs into the right
    edge - which is what "the sign is cut off" looked like. The left edge is not
    required to have air: the pen starts there and a glyph's left bearing is allowed
    to be zero. */
bool glyphsFit (const Shot& shot)
{
    if (! shot.shown || shot.caption.isEmpty())
        return false;

    const auto ink = inkBounds (shot.image, shot.caption);

    if (ink.isEmpty() || ink.getWidth() <= 8 || ink.getHeight() < 5)
        return false;

    return ink.getX() >= shot.caption.getX() && ink.getRight() < shot.caption.getRight()
        && ink.getY() > shot.caption.getY() && ink.getBottom() < shot.caption.getBottom();
}

/** The box IS the measured text: placeStatusBadge() gives the label the width the
    panel measures for its own words, clamped to the room the row has. Comparing the
    box with that measurement - rather than with the ink - is what makes this hold on
    Windows and on Linux: JUCE's fitted text shrinks a caption into a box too narrow
    for it, so a squeezed caption can still have ink that fills the box (the ink check
    below) while the box has stopped being its words. */
bool captionIsMeasuredFromItsWords (const Shot& shot, const juce::Font& captionFont)
{
    if (! shot.shown || shot.caption.isEmpty())
        return false;

    const auto measured = juce::roundToInt (
        juce::GlyphArrangement::getStringWidth (captionFont, shot.text) + 1.0f);
    const auto ink = inkBounds (shot.image, shot.caption);

    return shot.caption.getWidth() == measured && ! ink.isEmpty()
        && measured - ink.getWidth() <= 4;
}

/** Lamp: a disc on the panel, and an empty gap between it and the first glyph. */
bool lampClearOfWords (const Shot& shot)
{
    if (! shot.shown)
        return false;

    const auto centre = lampBox (shot).getCentre();
    const auto panel = pixel (shot.image, shot.header.getRight() - 4, centre.y);

    if (levelDifference (pixel (shot.image, centre.x, centre.y), panel) <= 24)
        return false;

    const auto ink = inkBounds (shot.image, shot.caption);

    if (ink.isEmpty())
        return false;

    const auto discRight = j37panel::badge::lampDiscRight (badgeBox (shot));
    const auto gap = juce::Rectangle<int> (discRight, shot.badge.getY(), ink.getX() - discRight,
                                           shot.badge.getHeight());

    return ! gap.isEmpty() && inkCount (shot.image, gap, luma (panel)) == 0;
}

/** Row: after LEVELS, and inside the header. */
bool badgeIsAfterLevels (const Shot& shot)
{
    if (! shot.shown)
        return false;

    const auto lampLeft = shot.badge.getX() + j37panel::badge::lampGlow;

    return lampLeft > shot.levels.getRight() && shot.badge.getRight() <= shot.header.getRight() - 6;
}

//==============================================================================
/** Everything a rendered badge has to be, given its own text and box. */
void checkBadge (const Shot& shot, const juce::Image& bare, const juce::Font& captionFont,
                 const juce::String& where)
{
    const auto name = [&where] (const char* claim) { return juce::String (where) + ": " + claim; };

    expect (shot.shown, name ("the badge is on screen on the main page"));

    if (! shot.shown || shot.caption.isEmpty())
        return;

    const auto ink = inkBounds (shot.image, shot.caption);

    std::printf ("      %s: badge %dx%d at %d,%d, caption %dx%d, ink %dx%d at %d,%d\n",
                 where.toRawUTF8(), shot.badge.getWidth(), shot.badge.getHeight(),
                 shot.badge.getX(), shot.badge.getY(), shot.caption.getWidth(),
                 shot.caption.getHeight(), ink.getWidth(), ink.getHeight(), ink.getX(),
                 ink.getY());

    //  The caption is the badge, less the lamp's reach: StatusBadge.h is the one
    //  definition of that reach and the panel paints with the same header.
    expect (shot.badge.getWidth() == shot.caption.getWidth() + j37panel::badge::lampReach,
            name ("the badge is the caption plus the lamp's reach and nothing else"));

    expect (glyphsFit (shot), name ("every glyph is inside its box, none clipped"));
    expect (captionIsMeasuredFromItsWords (shot, captionFont),
            name ("the caption box is measured from this state's own words"));
    expect (lampClearOfWords (shot), name ("the lamp does not overlap the first glyph"));
    expect (badgeIsAfterLevels (shot),
            name ("the badge starts after LEVELS ON/OFF and ends inside the header"));
    expect (strayDrawing (shot, bare, drawnByBadge (shot)) == 0,
            name ("nothing is drawn in the badge's row but the lamp and the glyphs"));
}

//==============================================================================
/*  Damage, exactly as the panel looked when the user reported it: the plate this
    replaced was `palette.raised.darker (0.16f)` filled as a rounded rectangle over the
    whole of the badge's row - once a pill a third of the header wide. */
void paintPlate (Shot& shot, const j37panel::UiPalette& palette, int extraWidth)
{
    juce::Graphics g (shot.image);
    g.setColour (palette.raised.darker (0.16f));

    const auto plate = shot.badge.withWidth (shot.badge.getWidth() + extraWidth);
    g.fillRoundedRectangle (plate.toFloat(), 4.0f);
}

/*  Damage: the caption's last glyph pushed into the box's right edge - what a caption
    too wide for its box looks like after drawFittedText squeezes it. */
void clipCaption (Shot& shot)
{
    juce::Graphics g (shot.image);
    g.setColour (juce::Colours::white);
    g.fillRect (juce::Rectangle<int> (shot.caption.getRight() - 1, shot.caption.getY(), 1,
                                      shot.caption.getHeight()));
}

/*  Damage: the lamp drawn on top of the first letter. */
void lampOntoWords (Shot& shot)
{
    const auto ink = inkBounds (shot.image, shot.caption);

    juce::Graphics g (shot.image);
    g.setColour (juce::Colours::white);
    g.fillEllipse (static_cast<float> (ink.getX()) - 3.0f,
                   static_cast<float> (shot.badge.getCentreY()) - 3.0f, 7.0f, 7.0f);
}

/*  The panel's timer, without a window: the editor is never on the desktop here, so
    nothing pumps the message queue - and `runDispatchLoopUntil` is compiled out of a
    JUCE build without modal loops. Sleeping and then dispatching the timers that came
    due is what the message queue would have done, and it is enough for the layout,
    which resized() has already done. */
void pumpMessages (int milliseconds)
{
    for (int elapsed = 0; elapsed < milliseconds; elapsed += 16)
    {
        juce::Thread::sleep (16);
        juce::Timer::callPendingTimersSynchronously();
    }
}

struct WidthUnderTest
{
    const char* name;
    int width;
    int height;
};

/** A palette by the name the panel's own selector uses, for the log. */
juce::String themeName (j37panel::ThemeChoice choice)
{
    switch (choice)
    {
        case j37panel::ThemeChoice::ivory: return "ivory";
        case j37panel::ThemeChoice::charcoal: return "charcoal";
        case j37panel::ThemeChoice::metal: return "metal";
        case j37panel::ThemeChoice::darkMetal: return "darkMetal";
        case j37panel::ThemeChoice::whiteMonster: return "whiteMonster";
        case j37panel::ThemeChoice::user: return "user";
    }

    return "unknown";
}

/**  The LEVELS grid's rows. The loudness meters draw a fixed dial and five rows, so
     their row must be sized from that content rather than from a share of a tall
     panel - the empty framed card that used to sit above the dial was exactly
     that surplus. The compressor ladders take everything left over. */
void checkMeterRow (J37HeaderRenderProbe& probe, FirstAudioProcessorEditor& editor)
{
    const auto before = editor.getBounds();
    int tallCellHeight = 0;

    for (const auto height : { 664, 916, 1000 })
    {
        editor.setSize (1060, height);
        pumpMessages (90);

        const auto cell = probe.loudnessCell();
        const auto ladder = probe.ladderCell();

        std::printf ("\nmeters at 1060x%d: loudness cell %dx%d, ladder cell %dx%d\n", height,
                     cell.getWidth(), cell.getHeight(), ladder.getWidth(), ladder.getHeight());

        expect (cell.getHeight() <= 230,
                "meters: the loudness cell is no taller than its dial and rows draw");

        if (height == 916)
            tallCellHeight = cell.getHeight();
        else if (height == 1000)
            expect (cell.getHeight() == tallCellHeight,
                    "meters: a taller panel does not stretch the loudness cells, it grows the ladders");
    }

    editor.setSize (before.getWidth(), before.getHeight());
    pumpMessages (90);
}

/**  The guide sheet. Two things went wrong on the same screen: the first press on
     GUIDE built the overlay and then closed it again (addAndMakeVisible made it
     visible before toggleHelpSheet() asked whether it was open), and the overlay
     painted both illustrations through a white brush, which replaced every pixel of
     two opaque artworks with white - five blank rectangles where the diagram and
     the four scenes should be. */
void checkGuideSheet (J37HeaderRenderProbe& probe, FirstAudioProcessorEditor& editor)
{
    const auto before = editor.getBounds();
    editor.setSize (1060, 916);
    pumpMessages (90);

    probe.pressGuide();
    pumpMessages (90);

    expect (probe.guideOpen(), "guide: one press on GUIDE opens the sheet");
    expect (probe.guideCoversEditor(), "guide: the sheet covers the editor it belongs to");

    const auto shot = probe.guideShot();
    const auto colours = J37HeaderRenderProbe::colourCount (shot);

    std::printf ("\nguide sheet at 1060x916: %d x %d, %d distinct colours in a 7 px grid\n",
                 shot.getWidth(), shot.getHeight(), colours);

    expect (shot.getWidth() == editor.getWidth() && shot.getHeight() == editor.getHeight(),
            "guide: the sheet paints at the editor's size");
    expect (colours > 24, "guide: the sheet paints its artwork, not a brush over an opaque mask");

    probe.pressGuide();
    pumpMessages (60);
    expect (! probe.guideOpen(), "guide: a second press closes it");

    //  Closing the sheet and then picking any tab must not bring it back. A tab
    //  switch re-runs the editor's layout, and that layout sweeps every child
    //  visible before restoring the overlays - so the open/closed state has to be
    //  read before the sweep, not after it.
    probe.openPage (1);
    pumpMessages (90);
    expect (! probe.guideOpen(), "guide: picking a tab does not reopen a closed sheet");

    probe.openPage (0);
    pumpMessages (90);

    editor.setSize (before.getWidth(), before.getHeight());
    pumpMessages (90);
}

/**  The header's own hardware against what shares its corners: the last switch key
     against the countersunk screw, and the brand row's renderer caption against the
     brand strip at the three widths the harness already renders. */
void checkHeaderClearances (J37HeaderRenderProbe& probe, FirstAudioProcessorEditor& editor)
{
    const auto key = probe.lastSwitchKey();
    const auto header = probe.header();

    std::printf ("\nheader key row: last key ends %d px before the card edge\n",
                 header.getRight() - key.getRight());

    expect (key.getRight() <= header.getRight() - 13,
            "header: the last switch key ends clear of the corner screw");
    expect (! key.isEmpty() && header.contains (key),
            "header: the last switch key is a real cell inside the header");

    const auto before = editor.getBounds();

    for (const auto width : { 780, 850, 1060 })
    {
        editor.setSize (width, before.getHeight());
        pumpMessages (90);

        const auto strip = probe.brandStrip();
        const auto caption = probe.rendererCaption();
        const auto visible = probe.rendererCaptionVisible();

        std::printf ("\nheader %d px: renderer caption %s", width,
                     visible ? "shown" : "yielded");

        if (visible)
            std::printf (" at %d, brand strip ends %d, caption ends %d", caption.getX(),
                         strip.getRight(), caption.getRight());

        std::printf ("\n");

        expect (! visible || caption.getX() >= strip.getRight() + 4,
                "header: a shown renderer caption starts clear of the brand strip");
        expect (visible || width < 800,
                "header: the renderer caption is only yielded where it cannot fit");
    }

    editor.setSize (before.getWidth(), before.getHeight());
    pumpMessages (90);
}

/**  The MACHINE page's claim at any window: every TYPE caption clear of every
     TYPE list, and every list a real field. The finding on PR 448 was a caption
     and the NEXT row's list sharing pixels, so each label and list is checked
     against every cell, not only against its own partner. */
bool machineTypeRowsAreSeparated (J37HeaderRenderProbe& probe,
                                  FirstAudioProcessorEditor& editor,
                                  int& smallestField)
{
    const auto cells = probe.machineTypeCells();
    auto separated = static_cast<int> (cells.size()) == 10;
    smallestField = 1000;

    for (std::size_t i = 0; i < cells.size(); ++i)
    {
        const auto label = cells[i].label.getBounds();
        const auto box = cells[i].box.getBounds();
        smallestField = juce::jmin (smallestField, box.getHeight());

        separated = separated && cells[i].label.isVisible() && cells[i].box.isVisible()
                    && label.getHeight() > 0 && box.getHeight() > 0
                    && label.getBottom() <= box.getY()
                    && editor.getLocalBounds().contains (label)
                    && editor.getLocalBounds().contains (box);

        for (std::size_t j = 0; j < cells.size(); ++j)
        {
            if (i == j)
                continue;

            const auto otherLabel = cells[j].label.getBounds();
            const auto otherBox = cells[j].box.getBounds();

            separated = separated && ! label.intersects (otherLabel)
                        && ! label.intersects (otherBox)
                        && ! box.intersects (otherLabel)
                        && ! box.intersects (otherBox);
        }
    }

    return separated;
}

/**  The first item outside the controls band, if any: a caption or field that left
     the band is printed over whatever the band does not own. */
bool furnitureOutsideBand (const std::vector<J37HeaderRenderProbe::PageItem>& items,
                           juce::Rectangle<int> band, juce::String& reason)
{
    for (const auto& item : items)
    {
        if (band.contains (item.bounds))
            continue;

        reason = "\"" + item.name + "\" is outside the controls band at "
                 + item.bounds.toString();
        return true;
    }

    return false;
}

/**  The first pair of items sharing a pixel, if any. Codex's finding on MACHINE was
     a caption and the NEXT row's list, so every pair is checked - not only each
     caption against its own field. */
bool findSharedPixels (const std::vector<J37HeaderRenderProbe::PageItem>& items,
                       juce::String& reason)
{
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        for (std::size_t j = i + 1; j < items.size(); ++j)
        {
            if (! items[i].bounds.intersects (items[j].bounds))
                continue;

            reason = "\"" + items[i].name + "\" " + items[i].bounds.toString()
                     + " and \"" + items[j].name + "\" " + items[j].bounds.toString()
                     + " share pixels";
            return true;
        }
    }

    return false;
}

/**  The first caption that names a control but has no field on this page: its
     straddle would go unchecked, which is the blind spot this claim closes. */
bool captionNamesNoField (const std::vector<J37HeaderRenderProbe::PageItem>& items,
                          juce::String& reason)
{
    for (const auto& item : items)
    {
        if (! item.namesField || item.fieldBelow >= 0)
            continue;

        reason = "the caption \"" + item.name + "\" " + item.bounds.toString()
                 + " names a control that is not on this page, so its straddle is unchecked";
        return true;
    }

    return false;
}

/**  The first caption whose bottom runs onto the top of the field it names. */
bool captionRunsOntoField (const std::vector<J37HeaderRenderProbe::PageItem>& items,
                           juce::String& reason)
{
    for (const auto& item : items)
    {
        if (item.fieldBelow < 0)
            continue;

        const auto& field = items[static_cast<std::size_t> (item.fieldBelow)];

        if (item.bounds.getBottom() <= field.bounds.getY())
            continue;

        reason = "the caption \"" + item.name + "\" " + item.bounds.toString()
                 + " runs onto its field at " + field.bounds.toString();
        return true;
    }

    return false;
}

/**  A phone page's claim on its captions and fields: no two of them share a pixel,
     every caption that names a field ends above that field rather than on it, and
     every one of them is inside the controls band - at the size where the bands are
     thinnest. `reason` names the first pair that fails. */
bool pageCaptionsAreClearOfFields (const std::vector<J37HeaderRenderProbe::PageItem>& items,
                                   juce::Rectangle<int> band, juce::String& reason)
{
    return ! furnitureOutsideBand (items, band, reason)
           && ! findSharedPixels (items, reason)
           && ! captionNamesNoField (items, reason)
           && ! captionRunsOntoField (items, reason);
}

/**  One evidence render, when the run was asked for them: `J37_RENDER_EVIDENCE_DIR`
     is empty on every ordinary run, and then nothing is written. The name carries the
     size and the theme, so a render in the repository says what it is. */
void writeEvidence (const juce::String& directoryPath, const juce::String& base,
                    const juce::String& theme, juce::Component& editor)
{
    if (directoryPath.isEmpty())
        return;

    juce::File directory (directoryPath);
    directory.createDirectory();

    juce::FileOutputStream stream (
        directory.getChildFile (base + "-800x360-" + theme + ".png"));
    juce::PNGImageFormat png;
    png.writeImageToStream (paint (editor), stream);
}

/**  The page's captions and fields, printed one per line so a log names the rectangles
     the claim was made of. */
void printPageItems (const std::vector<J37HeaderRenderProbe::PageItem>& items)
{
    for (const auto& item : items)
        std::printf ("\n      %-14s %s", item.name.toRawUTF8(),
                     item.bounds.toString().toRawUTF8());
}

/**  One page's evidence render, if the page is one of the three the run writes out:
     the densest band of each family - the delay's three lists under seven knobs, the
     rack's seven knobs, and SETTINGS' eight preference pairs, the one page with no
     knobs to share its grid. The file name carries the page, the size and the theme,
     so a render in the repository says what it is without a caption beside it. */
void writePageEvidence (const juce::String& directoryPath, const char* page,
                        const juce::String& theme, juce::Component& editor)
{
    const struct { const char* page; const char* file; } shots[] = {
        { "DELAY", "fx-delay" }, { "DRIVE", "rack-drive" },
        { "SETTINGS", "setup-settings" }
    };

    for (const auto& shot : shots)
    {
        if (juce::String (page) == shot.page)
            writeEvidence (directoryPath, shot.file, theme, editor);
    }
}


//==========================================================================
//  The compact landscape phone.
//
//  The handheld bands are chosen at compile time, so this Windows build used
//  to fall back to the desktop layout at 800 x 360 - the controls panel ended
//  up below the frame, where no page could be measured at all. The render
//  override asks the shipping layout for the phone bands at the same size
//  Android gives them, so this is the real MACHINE page at 800 x 360 and not a
//  re-derivation of its numbers.
//
//  Codex's finding on PR 448 was that a 22 px list floor, under a 15 px
//  caption and its gap, ran three pixels into the next row at the 38 px rows
//  this size leaves. The claim here is the one the finding made: every TYPE
//  caption is clear of every TYPE list, and every list is clear of every
//  caption - not merely that each pair is internally ordered.
//==========================================================================

void checkCompactPhone (J37HeaderRenderProbe& probe, FirstAudioProcessorEditor& editor)
{
    const auto evidenceDir = juce::SystemStats::getEnvironmentVariable (
        "J37_RENDER_EVIDENCE_DIR", {});
    const j37panel::ThemeChoice compactThemes[] = { j37panel::ThemeChoice::charcoal,
                                                    j37panel::ThemeChoice::darkMetal };

    j37panel::phoneLayoutRenderOverride = true;

    expect (j37panel::usesPhoneLayoutOnThisPlatform (800, 360),
            "compact machine: 800 x 360 selects the handheld bands");

    for (const auto choice : compactThemes)
    {
        probe.useTheme (choice);
        editor.setSize (800, 360);
        probe.openPage (j37panel::index_of_tab_named ("MACHINE"));
        pumpMessages (120);

        const auto where = "compact machine " + themeName (choice) + " 800x360";
        const auto cells = probe.machineTypeCells();

        expect (static_cast<int> (cells.size()) == 10,
                where + ": the page has ten selectors");

        int smallestField = 0;
        const auto separated = machineTypeRowsAreSeparated (probe, editor, smallestField);

        std::printf ("\n%s: first caption %s, first list %s, smallest list %d px\n",
                     where.toRawUTF8(),
                     cells.front().label.getBounds().toString().toRawUTF8(),
                     cells.front().box.getBounds().toString().toRawUTF8(), smallestField);

        expect (separated, where + ": every TYPE caption is clear of every TYPE list");
        expect (smallestField >= 14, where + ": every TYPE list is a real field");

        writeEvidence (evidenceDir, "machine", themeName (choice), editor);
    }

    //  The three remaining families at the same size. FX, RACK and SETUP all
    //  put captions and lists in the member band under their knobs, and that
    //  band is the arithmetic the MACHINE finding broke - so the claim is made
    //  on EVERY page of all three, in both themes, not only on the page that
    //  was reported. A page whose band runs out of room cannot hide here.
    {
        int pagesChecked = 0;

        for (const auto choice : compactThemes)
        {
            probe.useTheme (choice);

            for (int page = 0; page < static_cast<int> (j37panel::numTabPages); ++page)
            {
                const auto& spec = j37panel::tabSpecs[static_cast<std::size_t> (page)];

                //  BOX is the MACHINE page's own family and the block above.
                if (spec.family < 1)
                    continue;

                editor.setSize (800, 360);
                probe.openPage (page);
                pumpMessages (120);

                const auto items = probe.pageFurniture();
                const auto band = probe.controlsBand();
                const auto where = juce::String ("compact ") + spec.name + " "
                                   + themeName (choice) + " 800x360";
                juce::String reason;
                const auto separated = pageCaptionsAreClearOfFields (items, band, reason);

                std::printf ("\n%s: %d captions and fields", where.toRawUTF8(),
                             static_cast<int> (items.size()));
                printPageItems (items);
                std::printf ("\n");

                expect (! items.empty(),
                        where + ": the page places its own captions and fields");
                expect (separated, where + ": " + reason);
                ++pagesChecked;

                writePageEvidence (evidenceDir, spec.name, themeName (choice), editor);
            }
        }

        expect (pagesChecked == 13 * 2,
                "compact: every FX, RACK and SETUP page was checked in both themes");

        //  The negative controls: the claim above has to REFUSE the two things it
        //  is for, or it is only reporting that the harness can read rectangles.
        {
            juce::String why;

            const std::vector<J37HeaderRenderProbe::PageItem> stacked {
                { { 10, 10, 100, 17 }, "CAPTION", true, 1 },
                { { 12, 20, 90, 28 }, "CAPTION", false, -1 } };

            expect (! pageCaptionsAreClearOfFields (stacked, { 0, 0, 200, 100 }, why),
                    "control: a caption on its own field is refused by the page claim");

            const std::vector<J37HeaderRenderProbe::PageItem> crowded {
                { { 10, 10, 100, 17 }, "A", true, 1 },
                { { 12, 20, 90, 28 }, "A", false, -1 },
                { { 60, 35, 60, 17 }, "B", true, -1 } };

            why.clear();

            expect (! pageCaptionsAreClearOfFields (crowded, { 0, 0, 200, 100 }, why),
                    "control: a caption over the next row's field is refused");

            //  A caption whose control is not on the page is a pairing the harness
            //  cannot make, so the claim refuses it rather than leaving the straddle
            //  unexamined - the hole Codex found behind UI SOUNDS on SETTINGS.
            const std::vector<J37HeaderRenderProbe::PageItem> unpaired {
                { { 10, 10, 100, 17 }, "CAPTION", true, -1, true } };

            why.clear();

            expect (! pageCaptionsAreClearOfFields (unpaired, { 0, 0, 200, 100 }, why),
                    "control: a caption with no field on the page is refused");
        }
    }

    j37panel::phoneLayoutRenderOverride = false;
}

} // namespace

//==============================================================================
int main()
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    FirstAudioProcessor processor;
    processor.prepareToPlay (48000.0, 512);

    std::unique_ptr<juce::AudioProcessorEditor> owned (processor.createEditor());

    if (owned == nullptr)
    {
        std::printf ("FAIL  the processor built no editor\n");
        return 1;
    }

    auto* editor = dynamic_cast<FirstAudioProcessorEditor*> (owned.get());

    if (editor == nullptr)
    {
        std::printf ("FAIL  the processor's editor is not the panel\n");
        return 1;
    }

    Probe probe (*editor);

    /*  What this machine had before the run. The editor's DESTRUCTOR writes the theme
        choice, the USER palette and its own size into the machine-wide preferences (see
        ~FirstAudioProcessorEditor), so a harness that ends on `user` at the 780 x 664
        floor would edit the desk it ran on. These three are put back before the editor
        goes away. */
    const auto originalTheme = probe.theme();
    const auto originalWidth = editor->getWidth();
    const auto originalHeight = editor->getHeight();
    const auto originalUserPalette = j37panel::userPalette;

    //==========================================================================
    //  MIX BOX V4 LIVE MAIN SHELL VERIFICATION (Default launch state: v4ShellActive == true)
    //  Verifies Desktop Compact / Standard / Large, Phone Portrait (Screen A + B),
    //  Phone Landscape, Dark & Ivory themes, EN & UK translations, single pinned '+',
    //  3D metallic Tape Deck strictly inside 02 · TAPE, live EQ insert graph + docked
    //  touch controls, and floating ENGINE / SETTINGS drawers.
    //==========================================================================
    {
        std::printf ("\nV4 MIX BOX LIVE SHELL\n");
        expect (probe.isV4ShellActive(), "V4 shell: live editor defaults to V4 Mix Box shell");

        auto rectDisjoint = [] (mibox::ui::RectI a, mibox::ui::RectI b) noexcept
        {
            if (a.empty() || b.empty())
                return true;
            return a.right() <= b.x || b.right() <= a.x || a.bottom() <= b.y || b.bottom() <= a.y;
        };

        struct V4Viewport { const char* name; int w; int h; bool handheld; bool portraitDetail; };
        const V4Viewport viewports[] = {
            { "desktopCompact",  780,  664, false, false },
            { "desktopStandard", 1180, 760, false, false },
            { "desktopLarge",    1440, 1000, false, false },
            { "phonePortraitA",  390,  844, true,  false },
            { "phonePortraitB",  390,  844, true,  true  },
            { "phoneLandscape",  800,  360, true,  false },
            { "phoneLandscapeW", 915,  412, true,  false }
        };

        const auto evidenceDirEnv = juce::SystemStats::getEnvironmentVariable (
            "J37_RENDER_EVIDENCE_DIR", {});
        const auto saveEvidencePng = [&] (const juce::Image& img, const juce::String& fileName)
        {
            if (evidenceDirEnv.isEmpty() || ! img.isValid())
                return;
            juce::File dir (evidenceDirEnv);
            dir.createDirectory();
            auto target = dir.getChildFile (fileName);
            target.deleteFile();
            juce::FileOutputStream os (target);
            if (os.openedOk())
            {
                juce::PNGImageFormat png;
                png.writeImageToStream (img, os);
            }
        };

        for (const auto& vp : viewports)
        {
            j37panel::phoneLayoutRenderOverride = vp.handheld;
            probe.useTheme (vp.handheld ? j37panel::ThemeChoice::darkMetal
                                        : j37panel::ThemeChoice::ivory);
            probe.useLanguage (vp.handheld ? 1 : 0);
            editor->setSize (vp.w, vp.h);
            probe.v4SetPortraitDetail (vp.portraitDetail);
            pumpMessages (60);

            const auto b = probe.v4Bounds();
            const juce::String tag = juce::String ("V4 ") + vp.name;

            expect (! b.topBar.empty() && ! b.masterStrip.empty(),
                    tag + ": topBar and masterStrip are non-empty");
            expect (rectDisjoint (b.topBar, b.rackStrip), tag + ": topBar disjoint from rackStrip");
            expect (rectDisjoint (b.topBar, b.moduleCanvas), tag + ": topBar disjoint from moduleCanvas");
            expect (rectDisjoint (b.rackStrip, b.moduleCanvas), tag + ": rackStrip disjoint from moduleCanvas");
            expect (rectDisjoint (b.moduleCanvas, b.ioPanel), tag + ": moduleCanvas disjoint from ioPanel");
            expect (rectDisjoint (b.moduleCanvas, b.masterStrip), tag + ": moduleCanvas disjoint from masterStrip");

            if (b.showRackStrip)
            {
                expect (probe.v4RackStripVisible(), tag + ": unified Rack Strip visible");
                expect (probe.v4AddButtonVisible() && ! probe.v4AddButtonBounds().isEmpty(),
                        tag + ": single pinned '+' button is visible");
            }

            const auto shot = paint (*editor);
            const int distinct = Probe::colourCount (shot);
            std::printf ("      %-16s %dx%d  colours %d\n", vp.name, vp.w, vp.h, distinct);
            expect (distinct >= 12, tag + ": rendered pixels have multi-tone content");
            saveEvidencePng (shot, juce::String ("v4-") + vp.name + ".png");
        }

        // Desktop standard interactive checks: 02 · TAPE 3D deck exclusivity, EQ insert,
        // drag-and-drop reorder, ALL multi-row grid, ENGINE / SETTINGS / I/O drawers
        j37panel::phoneLayoutRenderOverride = false;
        probe.useTheme (j37panel::ThemeChoice::darkMetal);
        probe.useLanguage (0);
        editor->setSize (1180, 760);
        probe.v4SelectEntry (1, false); // 02 · TAPE
        pumpMessages (60);
        expect (probe.v4TapeSceneVisible(), "V4 shell: 02 · TAPE mounts metallic 3D TapeScene");
        saveEvidencePng (paint (*editor), "v4-desktopStandard-darkMetal-tape.png");

        probe.v4SelectEntry (0, false); // 01 · INPUT
        pumpMessages (40);
        expect (! probe.v4TapeSceneVisible(),
                "V4 shell: non-TAPE containers hide 3D TapeScene cleanly");

        const int beforeAdd = probe.v4CardCount();
        probe.v4AddEqInsert();
        pumpMessages (40);
        expect (probe.v4CardCount() == beforeAdd + 1, "V4 shell: adding EQ insert grows Rack Strip");
        expect (probe.v4EqVisible(), "V4 shell: EQ insert mounts ParametricEqComponent + docked bar");
        const auto eqShot = paint (*editor);
        expect (Probe::colourCount (eqShot) >= 16, "V4 shell: EQ insert paints visible response view");
        saveEvidencePng (eqShot, "v4-desktopStandard-darkMetal-eq.png");

        // Drag-and-drop insert from POST to PRE (index 0) and verify card stays live
        probe.v4ReorderCard (probe.v4CardCount() - 1, 0);
        pumpMessages (30);
        expect (probe.v4CardCount() == beforeAdd + 1, "V4 shell: drag-drop reorder preserves card count");

        // ALL multi-row grid expand
        probe.v4SetExpandedAll (true);
        pumpMessages (30);
        expect (probe.v4IsExpandedAll(), "V4 shell: ALL expand mode switches RackStrip to multi-row grid");
        saveEvidencePng (paint (*editor), "v4-desktopStandard-darkMetal-all.png");
        probe.v4SetExpandedAll (false);

        probe.v4RemoveSelectedInsert();

        probe.v4ToggleDrawer (1); // ENGINE
        pumpMessages (30);
        expect (probe.v4ActiveDrawer() == 1 && probe.v4EngineDrawerWidgetsVisible(),
                "V4 shell: ENGINE drawer opens with whole-machine switches");
        saveEvidencePng (paint (*editor), "v4-desktopStandard-darkMetal-engine.png");

        probe.v4ToggleDrawer (2); // SETTINGS
        pumpMessages (30);
        expect (probe.v4ActiveDrawer() == 2 && probe.v4SettingsDrawerWidgetsVisible(),
                "V4 shell: SETTINGS sheet opens with theme, language, and scale controls");

        probe.v4ToggleDrawer (3); // I/O Sheet
        pumpMessages (30);
        expect (probe.v4ActiveDrawer() == 3 && probe.v4IoSheetWidgetsVisible(),
                "V4 shell: I/O sheet opens with stereo meters and GR bars");

        probe.v4ToggleDrawer (0); // close
        pumpMessages (30);
        expect (probe.v4ActiveDrawer() == 0, "V4 shell: drawer closes cleanly");
    }

    // Legacy header/deck/machine/phone regression matrix runs with V4 shell temporarily toggled off
    // so every historical pixel guard stays active alongside the new V4 suite above.
    probe.setV4ShellActive (false);
    probe.useTheme (originalTheme);
    probe.useLanguage (0);
    pumpMessages (50);

    /*  One state of the panel, rendered twice: with the badge, and in the same frame
        with the caption collapsed. Both images come from the same editor, the same size
        and the same texture, so the panel's gradient, grain and material cancel out
        exactly and what is left is the badge. The live shimmer is switched off for the
        pair - it is a clock rather than the badge, and catching one 125 ms step with two
        whole-panel paints is a race this measurement does not need to run. */
    const auto renderState = [&]() {
        const auto shimmer = probe.shimmer();
        probe.setShimmer (0.0f);

        const auto withBadge = takeShot (*editor, probe);
        probe.collapseCaption();
        const auto bare = paint (*editor);
        probe.restoreCaption();

        probe.setShimmer (shimmer);

        return std::pair<Shot, juce::Image> {withBadge, bare};
    };

    /*  One caption, measured and checked: the two renders, the claims against them,
        and the shot back for a caller that wants to compare two states. */
    const auto shotFor = [&] (const juce::String& caption, const juce::String& where) {
        probe.showCaption (caption);
        auto [shot, bare] = renderState();
        checkBadge (shot, bare, probe.captionFont(), where);

        return shot;
    };

    //  The panel's minimum, the size it opens at, and a wide window: the badge sits in
    //  one row of all three, and the row is what the user reported on.
    const WidthUnderTest widths[] = {{"minimum", 780, 664}, {"typical", 1060, 916},
                                     {"wide", 1440, 1000}};

    Shot lastShot;
    juce::Image lastBare;

    for (const auto& size : widths)
    {
        editor->setSize (size.width, size.height);
        pumpMessages (200);

        //  The caption the panel opens on, stated rather than inherited: the timer is
        //  the panel's only writer and it returns while the editor is not on a desktop,
        //  so a render taken here would otherwise depend on what the constructor
        //  happened to leave in the label.
        probe.showCaption (xlat ("STEREO / REAL TIME"));

        std::printf ("\n%s %dx%d  badge shown %d  text \"%s\"\n", size.name, editor->getWidth(),
                     editor->getHeight(), static_cast<int> (probe.badgeShown()),
                     probe.caption().toRawUTF8());

        auto [shot, bare] = renderState();

        std::printf ("      levels %d,%d %dx%d  header %dx%d  row %d,%d %dx%d\n",
                     shot.levels.getX(), shot.levels.getY(), shot.levels.getWidth(),
                     shot.levels.getHeight(), shot.header.getWidth(), shot.header.getHeight(),
                     badgeRow (shot).getX(), badgeRow (shot).getY(), badgeRow (shot).getWidth(),
                     badgeRow (shot).getHeight());

        checkBadge (shot, bare, probe.captionFont(), size.name);

        lastShot = shot;
        lastBare = bare;
    }

    //  The two machine states, at the width the panel opens at. The words are the
    //  panel's own two captions from its own translation table, and they go through the
    //  timer's own two calls (see Probe::showCaption).
    editor->setSize (1060, 916);
    pumpMessages (200);

    const auto realTimeText = xlat ("STEREO / REAL TIME");
    const auto bypassText = xlat ("BYPASSED / DRY");

    const auto realTime = shotFor (realTimeText, "state: real time");
    const auto bypassed = shotFor (bypassText, "state: bypass");

    std::printf ("\nstate: bypass  text \"%s\"  badge %d,%d %dx%d\n", bypassed.text.toRawUTF8(),
                 bypassed.badge.getX(), bypassed.badge.getY(), bypassed.badge.getWidth(),
                 bypassed.badge.getHeight());

    expect (bypassed.text != realTime.text, "state: the caption follows the machine");
    expect (bypassed.caption.getWidth() != realTime.caption.getWidth(),
            "state: the two captions are different widths, so a leftover would show");
    expect (bypassed.badge.getX() == realTime.badge.getX()
                && bypassed.badge.getY() == realTime.badge.getY(),
            "state: both states put the lamp on the same pixel");

    const auto returned = shotFor (realTimeText, "state: back to real time");

    expect (returned.badge == realTime.badge,
            "state: switching back restores the first state's box, to the pixel");

    //  SETTINGS: the page the badge used to stand down on, because the language
    //  selector was placed in the same row. The pair lives in the page's own member
    //  band now, so the claims are the opposite ones: the badge is UP, it still ends
    //  inside the header, and its row neither contains nor overlaps the selector.
    const auto mainPage = probe.tab();

    probe.openPage (j37panel::index_of_tab_named ("SETTINGS"));
    pumpMessages (200);

    {
        const auto settings = takeShot (*editor, probe);

        std::printf ("\nsettings  badge shown %d  text \"%s\"\n",
                     static_cast<int> (probe.badgeShown()), probe.caption().toRawUTF8());

        expect (probe.tab() == j37panel::index_of_tab_named ("SETTINGS"),
                "settings: the page opened");
        expect (probe.badgeShown(),
                "settings: the badge stays up on the page that used to hide it");

        const auto row = juce::Rectangle<int> (settings.levels.getRight(), settings.levels.getY(),
                                               settings.header.getRight()
                                                   - settings.levels.getRight(),
                                               settings.levels.getHeight());
        expect (inkCount (settings.image, row,
                          luma (pixel (settings.image, settings.header.getRight() - 4,
                                       row.getCentreY())))
                    > 0,
                "settings: the badge paints its row, it is not an empty gap");
        expect (! row.intersects (probe.language()),
                "settings: the language selector is below the badge's row, not in it");
        expect (probe.badge().getRight() <= settings.header.getRight(),
                "settings: the badge still ends inside the header");
    }

    //==========================================================================
    //  The MACHINE page's TYPE row: a caption over every list.
    //
    //  The list and its caption are placed by one call, so the geometry cannot leave
    //  a list unnamed - but a caption that is never given a parent can still be laid
    //  out, given its words and made visible with every call succeeding, and the page
    //  then paints ten lists under seven names. That is what the user's render showed.
    //  The claim is therefore made of the pixels: every one of the ten captions has to
    //  be a child of the panel, visible, and leaving ink in its own strip above its
    //  list.
    //==========================================================================
    probe.openPage (j37panel::index_of_tab_named ("MACHINE"));
    editor->setSize (1060, 916);
    pumpMessages (200);

    {
        const auto machinePage = paint (*editor);
        const auto cells = probe.machineTypeCells();

        std::printf ("\nmachine  %dx%d\n", editor->getWidth(), editor->getHeight());
        expect (static_cast<int> (cells.size()) == 10,
                "machine: the page has ten type selectors");

        for (const auto& cell : cells)
        {
            auto& label = cell.label;
            auto& box = cell.box;
            const auto name = "machine: \"" + label.getText() + "\" ";

            //  A pixel of the cell that is outside the caption's own box, on the
            //  caption's row: the panel behind it, in whatever theme is loaded.
            const auto background = luma (pixel (machinePage, label.getX() - 3,
                                                 label.getBounds().getCentreY()));
            const auto ink = inkCount (machinePage, label.getBounds(), background);

            std::printf ("      %-16s label %dx%d at %d,%d  ink %d\n",
                         label.getText().toRawUTF8(), label.getWidth(), label.getHeight(),
                         label.getX(), label.getY(), ink);

            expect (label.getParentComponent() == editor,
                    name + "is a child of the panel, not an orphan");
            expect (label.isVisible(), name + "is visible on its page");
            expect (! label.getText().isEmpty(), name + "has words of its own");
            expect (label.getBottom() <= box.getY(), name + "sits above its list");
            expect (ink > 0, name + "paints in the strip above its list");
        }
    }

    probe.openPage (mainPage);
    pumpMessages (50);

    //  The palette the width loop rendered in. The controls below damage THAT shot,
    //  so their plate is drawn in the ink it already carries.
    const j37panel::UiPalette controlPalette = probe.palette();

    //==========================================================================
    //  EVERY palette and EVERY translation, at the panel's minimum width.
    //
    //  The badge is measured from its words, so a translation is a LAYOUT case - the
    //  longest caption in the tightest row - and a palette is different ink on the
    //  same geometry. The minimum width is where a caption that no longer fits is
    //  squeezed first, which is what the user saw as "the sign is cut off", so the
    //  matrix runs there rather than at a size that would flatter it.
    //==========================================================================
    const j37panel::ThemeChoice palettes[] = {
        j37panel::ThemeChoice::ivory,        j37panel::ThemeChoice::charcoal,
        j37panel::ThemeChoice::metal,        j37panel::ThemeChoice::darkMetal,
        j37panel::ThemeChoice::whiteMonster, j37panel::ThemeChoice::user};

    //  Back to the page the badge lives on, so the matrix below measures the same
    //  arrangement the first claims did.
    probe.openPage (mainPage);
    pumpMessages (50);

    //  A TEST-OWNED USER palette. The real one is whatever this machine's owner saved,
    //  and a valid but low-contrast choice would make the lamp claim measure their taste
    //  rather than the panel's geometry. This one is light on purpose (the stock USER
    //  default is not), with a status ink that is nothing like the ivory panel's.
    auto testUserPalette = j37panel::paletteForTheme (j37panel::ThemeChoice::ivory);
    testUserPalette.status = juce::Colour (0xff2f7f5f);
    probe.useUserPalette (testUserPalette);

    int matrixCases = 0;

    for (const auto choice : palettes)
        for (int language = 0; language < 2; ++language)
        {
            probe.useTheme (choice);
            probe.useLanguage (language);
            editor->setSize (780, 664);
            pumpMessages (50);

            const auto where = themeName (choice) + (language == 0 ? "/en" : "/uk");

            std::printf ("\n%s  %dx%d\n", where.toRawUTF8(), editor->getWidth(),
                         editor->getHeight());

            const auto realTimeHere = shotFor (xlat ("STEREO / REAL TIME"), where + " real time");
            const auto bypassHere = shotFor (xlat ("BYPASSED / DRY"), where + " bypass");

            expect (realTimeHere.badge.getX() == bypassHere.badge.getX()
                        && realTimeHere.badge.getY() == bypassHere.badge.getY(),
                    where + ": both states put the lamp on the same pixel");

            //  How much row the caption left over, printed so a translation that grows
            //  towards the edge is visible in the log before it ever fails.
            std::printf ("      captions %d px and %d px wide, %d px of row to the header edge\n",
                         realTimeHere.caption.getWidth(), bypassHere.caption.getWidth(),
                         realTimeHere.header.getRight() - 6 - realTimeHere.badge.getRight());

            ++matrixCases;
        }

    expect (matrixCases == 12, "the matrix covered every palette in both translations");

    //  The header's own hardware and the brand row, measured on the live editor.
    checkHeaderClearances (probe, *editor);

    //  The LEVELS grid against the content it holds.
    checkMeterRow (probe, *editor);

    //  The guide sheet: one press opens it, and it paints its artwork.
    checkGuideSheet (probe, *editor);

    //==========================================================================
    //  The negative controls. Each one damages a real render the way the panel
    //  looked when the report was made, and its claim has to REFUSE it.
    //==========================================================================
    std::printf ("\nnegative controls\n");

    {
        auto damaged = lastShot;
        paintPlate (damaged, controlPalette, 0);
        expect (strayDrawing (damaged, lastBare, drawnByBadge (lastShot)) > 0,
                "control: a plate behind the words is refused by the plate claim");
    }

    {
        auto damaged = lastShot;
        paintPlate (damaged, controlPalette, 40);
        expect (strayDrawing (damaged, lastBare, drawnByBadge (lastShot)) > 0,
                "control: a pill wider than the sign is refused by the plate claim");
    }

    {
        auto damaged = lastShot;
        clipCaption (damaged);
        expect (! glyphsFit (damaged), "control: a clipped glyph is refused by the fit claim");
    }

    {
        auto damaged = lastShot;
        lampOntoWords (damaged);
        expect (! lampClearOfWords (damaged),
                "control: a lamp on the first letter is refused by the lamp claim");
    }

    {
        auto damaged = lastShot;
        damaged.badge = damaged.badge.withX (damaged.levels.getRight() - 10);
        expect (! badgeIsAfterLevels (damaged),
                "control: a badge over LEVELS is refused by the row claim");
    }

    {
        auto damaged = lastShot;
        damaged.badge = damaged.badge.withWidth (damaged.badge.getWidth() + 40);
        expect (! captionIsMeasuredFromItsWords (damaged, probe.captionFont()),
                "control: a leftover width is refused by the measurement claim");
    }

    {
        //  The matrix above lives one step from this: the LONGEST translation in the
        //  TIGHTEST row. A caption longer than that row still fits nothing, so the
        //  fit claim has to refuse it there too - otherwise the matrix could be green
        //  in a case it cannot actually fail.
        const auto longest = xlat ("STEREO / REAL TIME");
        probe.showCaption (longest + " " + juce::String::repeatedString ("W", 30));

        const auto crowded = takeShot (*editor, probe);

        //  JUCE does not clip an over-long caption here, it SHRINKS it into the box the
        //  row left - so the failure the user saw is not "a cut glyph" but a box that no
        //  longer hugs its words, and that is the claim which has to refuse this.
        std::printf ("\ncontrol: a %d px box for a caption the row had to squeeze\n",
                     crowded.caption.getWidth());

        expect (! captionIsMeasuredFromItsWords (crowded, probe.captionFont()),
                "control: a caption wider than the tight row is refused by the measurement "
                "claim");

        probe.showCaption (longest);
    }

    checkCompactPhone (probe, *editor);

    //==========================================================================
    //  The desktop sizes the column solve has to hold: 3x4 at the 780/850 floor,
    //  5x2 at the preferred window. The claim is the same one, made on the real
    //  components at each size.
    //==========================================================================
    {
        const int desktopSizes[][2] = { { 780, 664 }, { 850, 664 }, { 1060, 916 } };

        for (const auto& size : desktopSizes)
        {
            probe.useTheme (j37panel::ThemeChoice::charcoal);
            editor->setSize (size[0], size[1]);
            probe.openPage (j37panel::index_of_tab_named ("MACHINE"));
            pumpMessages (120);

            int smallestField = 0;
            const auto separated = machineTypeRowsAreSeparated (probe, *editor, smallestField);
            const auto where = "machine " + juce::String (size[0]) + "x"
                               + juce::String (size[1]);

            std::printf ("\n%s: %s, smallest list %d px\n", where.toRawUTF8(),
                         separated ? "captions and lists clear" : "OVERLAP", smallestField);

            expect (separated, where + ": every TYPE caption is clear of every TYPE list");
        }
    }

    //  The desk is put back as it was found: the destructor below writes the theme, the
    //  USER palette and the size to machine-wide preferences, so these are returned to
    //  the values this machine had before the run.
    probe.setV4ShellActive (true);
    probe.useTheme (originalTheme);
    probe.useUserPalette (originalUserPalette);
    editor->setSize (originalWidth, originalHeight);

    std::printf ("\nHEADER RENDER  %d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
