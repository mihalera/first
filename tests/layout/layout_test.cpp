// The knob strip's layout, checked without a renderer.
//
// The strip lays a page's knobs out by arithmetic alone: the editor layout
// becomes a grid, the grid becomes a column count and a tile, and the tile
// becomes the disc drawRotarySlider is handed. Every one of those steps is a
// pure function of the panel size, so every one of them can be run and measured
// here - on the panel's four corner sizes, on all twenty-two pages, against the
// toolkit's own geometry - without a window, a GPU or a JUCE.
//
// What it checks is what the panel actually shows: that every knob gets a tile
// that stands inside its page and above the member band, that no two tiles
// overlap, that the strip is centred in the space it has, that the disc is
// drawable at the editor's 780 x 664 floor, that the indicator's tip stops
// between the cap's turning rings instead of on one of them, that every list's
// value text keeps clear of its field's left wall and that the inset grows with
// the window, and - the two that catch a layout drifting away from the paint
// routine - that the tile's height is the solved ideal and that the disc the
// solver scored is the disc the paint routine draws.
//
// The toolkit geometry it measures against, from JUCE 9.0.3 (unchanged in 9.0.4:
// no LookAndFeel file differs between the two tags, which is the thing to check
// again on the next bump before trusting these numbers):
//   * LookAndFeel_V2::getSliderLayout keeps a 16 px value box at the slider's
//     foot (jmin (getTextBoxHeight(), height - 15)); the knob sliders ask for 16
//     and sit in a tile tall enough to give them the full 16.
//   * Rotaries are neither isHorizontal() nor isVertical() (juce_Slider.cpp), so
//     no thumb indent is taken off either axis.
//   * drawRotarySlider then keeps 6 px a side round itself, and the paint area
//     it solves the cap, the groove and the marks inside is what is left.
// So a tile of w x h becomes a paint area of (w - 22) x (h - 46): the caption
// band inside the cell (18 px) plus the value box (16) plus the 6 px a side (12)
// comes off the height, and 10 px of cell inset plus those 6 px come off the
// width. That is the 46 px of chrome and the 24 px difference the solver is
// written in terms of.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

// ---- the toolkit, stubbed down to what the extracted code touches -----------
namespace j37_stub
{
    template <typename T> T jmin (T a, T b) { return std::min (a, b); }
    template <typename T> T jmin (T a, T b, T c) { return jmin (jmin (a, b), c); }
    template <typename T> T jmax (T a, T b) { return std::max (a, b); }
    template <typename T> T jmax (T a, T b, T c) { return jmax (jmax (a, b), c); }
    template <typename T> T jlimit (T lo, T hi, T v) { return std::min (hi, std::max (lo, v)); }
    inline int roundToInt (float value) { return static_cast<int> (std::lround (value)); }

    template <typename T>
    struct Rect
    {
        T x = 0, y = 0, w = 0, h = 0;
        Rect() = default;
        Rect (T x_, T y_, T w_, T h_) : x (x_), y (y_), w (w_), h (h_) {}
        T getX() const { return x; }
        T getY() const { return y; }
        T getWidth() const { return w; }
        T getHeight() const { return h; }
        T getRight() const { return x + w; }
        T getBottom() const { return y + h; }
        Rect reduced (T d) const { return { x + d, y + d, w - 2 * d, h - 2 * d }; }
        Rect reduced (T dx, T dy) const { return { x + dx, y + dy, w - 2 * dx, h - 2 * dy }; }
        Rect removeFromTop (T d) { auto r = *this; r.h = d; y += d; h -= d; return r; }
        Rect removeFromBottom (T d) { auto r = *this; r.y = y + h - d; r.h = d; h -= d; return r; }
        Rect removeFromRight (T d) { auto r = *this; r.x = x + w - d; r.w = d; w -= d; return r; }
    };
}

namespace juce
{
    using j37_stub::jmin; using j37_stub::jmax; using j37_stub::jlimit;
    using j37_stub::roundToInt;
    template <typename T> using Rectangle = j37_stub::Rect<T>;
}

// ---- the plugin's radial budget, the shipping header ----------------------
//
// It used to be cut out of PluginEditor.cpp and pasted in here. It is
// Source/GUI/KnobMetrics.h now - the editor's strip solver and the LookAndFeel's
// paint routine both call it, so it could not stay file-local - and this harness
// compiles the header the plugin compiles rather than a copy of its text. The
// header names juce::jmin / jmax / jlimit and does not include JUCE itself, which
// is exactly why the stub above is enough to compile it: the same arrangement the
// DSP headers have, stated in Source/DSP/J37Math.h.
#include "GUI/KnobMetrics.h"

// The deck's vertical rhythm. JUCE-free on purpose: this is the arithmetic that
// used to put a 30 px combo box inside a 32 px band and over the captions of the
// row below it, and it is the only part of that fix a harness can see.
#include "GUI/DeckBands.h"
#include "GUI/PhoneLayout.h"
#include "GUI/AnimationTiming.h"

// The spectrum curve's arithmetic, which is checked here for the reason the knob
// metrics are: what it can get wrong is not a crash, it is a curve that draws
// smoothly, plausibly and upside down. No JUCE is involved - the header is plain
// arithmetic on floats - so the same harness that measures the knobs can measure
// this without a window.
#include "GUI/SpectrumMetrics.h"

using j37panel::computeKnobMetrics;
using j37panel::KnobMetrics;
using j37spectrum::ceilingDb;
using j37spectrum::floorDb;
using j37spectrum::levelToY;

#include "constants.inc"
#include "band_height.inc"

// The lists' text inset, cut verbatim out of Source/ like the knob's radial
// budget: a pure function of the field it is written in and the panel it stands
// on, so the padding every list uses is measurable here at every window size.
#include "combo_text.inc"

struct EditorLayout
{
    juce::Rectangle<int> header, deck, controls, meters;
};

// The three things the layout writes its results into: a caption Label, a
// control, and the one field of a tab page the placement reads.
struct StubLabel
{
    juce::Rectangle<int> bounds;
    void setBounds (int x, int y, int w, int h) { bounds = { x, y, w, h }; }
};

struct StubSlider
{
    juce::Rectangle<int> bounds;
    void setBounds (juce::Rectangle<int> r) { bounds = r; }
};

constexpr int stubKnobCount = 8;
StubLabel controlLabels[stubKnobCount];
StubSlider controls[stubKnobCount];

struct ActiveTabStub
{
    std::array<int, stubKnobCount> controls {};
    int count = 0;
};
ActiveTabStub activeTab;

// The COMP page's six knobs are the compressor's own - built beside the meters
// they belong to, not listed in the tab table - so the harness carries the
// second pair of arrays the editor does, and the same flag that tells the strip
// which pair a slot addresses.
constexpr int stubCompressorCount = 6;
std::array<StubLabel, stubCompressorCount> compressorControlLabels;
std::array<StubSlider, stubCompressorCount> compressorControls;
bool compressorTab = false;

// The AUTOTUNE page's own knobs, the other widgets the tab table cannot hold:
// depth, speed, range, octave, tolerance and gate. There is no pill switch: the
// strip is handed six knobs and TUNE AMOUNT at zero is off.
constexpr int stubAutotuneCount = 6;
std::array<StubLabel, stubAutotuneCount> autoTuneControlLabels;
std::array<StubSlider, stubAutotuneCount> autoTuneControls;
bool autotuneTab = false;

// ---- the plugin's layout chain, cut verbatim out of Source/ ----------------
juce::Rectangle<int> localBounds;
juce::Rectangle<int> getLocalBounds() { return localBounds; }

EditorLayout editorLayoutOf (int W, int H)
{
    localBounds = { 0, 0, W, H };
    bool levelsVisible = true;
#include "editor_layout.inc"
}

// Where a page's knobs come from. A page either declares them in the tab table,
// or owns them itself - COMP's six are the compressor's, built beside the meters
// they belong to, and AUTOTUNE's six are its depth, speed, range, octave,
// tolerance and gate, built with its switch. A page that owns widgets can ALSO
// list knobs in its tab row: COMP's row names UPWARD, which is placed after the
// compressor's six just as it is in the editor.
enum class Knobs { table, compressor, autotune };

struct Page
{
    const char* name;
    int knobs;              // every knob on the page, own and table-listed
    bool band;
    Knobs source = Knobs::table;
    int ownKnobs = 0;       // the widgets the page builds itself, outside the table
};

struct Built
{
    std::vector<juce::Rectangle<int>> cells;     // the tile the layout gave the knob
    std::vector<juce::Rectangle<int>> sliders;   // the rectangle the toolkit paints in
    juce::Rectangle<int> grid;
    int areaHeight = 0, columns = 0, rows = 0, memberRow = 0;
    float score = 0.0f;
};

Built buildPage (const juce::Rectangle<int>& controlsBand, const Page& page)
{
    // The tab table's count on a page that owns widgets too is what is left
    // after those: COMP lists UPWARD in the table and owns its six compressor
    // knobs, so its row contributes one slot and the page seven in all.
    const auto ownKnobCount = page.source == Knobs::table ? 0 : page.ownKnobs;
    const auto tabControlCount = page.knobs - ownKnobCount;
    const auto memberRows = page.band ? 1 : 0;
    compressorTab = page.source == Knobs::compressor;
    autotuneTab = page.source == Knobs::autotune;
    activeTab.count = tabControlCount;
    for (int i = 0; i < tabControlCount; ++i)
        activeTab.controls[static_cast<std::size_t> (i)] = i;
    EditorLayout layout;
    layout.controls = controlsBand;

#include "grid.inc"
#include "knob_count.inc"
#include "band.inc"
#include "member_row.inc"
#include "solver.inc"

    // The score the solver settled on, read straight out of its own scope: the
    // check below is that the paint routine draws the disc it promised.
    const auto solvedScore = knobScore;

#include "placement.inc"

    Built built;
    built.grid = grid;
    built.areaHeight = knobAreaHeight;
    // The band's top edge, from the editor's own expression rather than from the
    // harness's copy of the height: the check below is that the strip stops
    // exactly where the band begins, which is the one place the two could drift.
    built.memberRow = memberRowY;
    built.columns = knobColumns;
    built.rows = knobRows;
    built.score = solvedScore;

    for (int i = 0; i < knobCount; ++i)
    {
        juce::Rectangle<int> slider;

        if (i < ownKnobCount)
            slider = compressorTab ? compressorControls[static_cast<std::size_t> (i)].bounds
                                   : autoTuneControls[static_cast<std::size_t> (i)].bounds;
        else
            slider = controls[activeTab.controls[static_cast<std::size_t> (i - ownKnobCount)]]
                         .bounds;

        built.sliders.push_back (slider);
        // Back from the rectangle the toolkit sizes to the TILE the layout placed:
        // the cell reduced by 5, then 8 px of caption clearance off its top.
        built.cells.push_back (juce::Rectangle<int> (slider.getX() - 5, slider.getY() - 13,
                                                     slider.getWidth() + 10,
                                                     slider.getHeight() + 18));
    }

    return built;
}

// The camera's side wall, from J37LookAndFeel::perspectiveFor / setPanelCamera(*this).
float wallFor (float absX, float absY, int W, int H)
{
    const float dx = juce::jlimit (-1.0f, 1.0f, (absX - W * 0.5f) / std::max (1.0f, W * 0.5f));
    const float dy = juce::jlimit (-1.0f, 1.0f, (absY - H * 0.5f) / std::max (1.0f, H * 0.5f));
    return j37panel::computeKnobPerspective (dx, dy).wall;
}

// The deck's fields - SPEED, the type selectors, the presets - are 30 px tall at
// every window size (see the deck-row table in Source/), which is the height the
// list checks below are measured at.
constexpr int deckFieldHeight = 30;

// Where the face's r-th turning ring stands, as a fraction of the cap radius:
// ring r is cut at radius * (knobGrooveFirst + r * knobGrooveStride / steps), the
// loop in drawRotarySlider the knobGroove* numbers are cut out of. The indicator
// is measured against the same ladder - which is the point, because both are
// drawn from the same `radius` under the same camera transform.
float grooveFraction (int ring)
{
    return knobGrooveFirst + static_cast<float> (ring) * knobGrooveStride / knobGrooveSteps;
}

// What drawRotarySlider is handed for one knob: the slider's rectangle less the
// toolkit's value box, less the 6 px it keeps round itself.
KnobMetrics metricsFor (const juce::Rectangle<int>& slider, int W, int H)
{
    const int textBox = std::min (16, slider.getHeight() - 15);
    const float paintW = static_cast<float> (slider.getWidth()) - 12.0f;
    const float paintH = static_cast<float> (slider.getHeight() - textBox) - 12.0f;
    const float centreX = static_cast<float> (slider.getX())
                          + static_cast<float> (slider.getWidth()) * 0.5f;
    const float centreY = static_cast<float> (slider.getY())
                          + static_cast<float> (slider.getHeight() - textBox) * 0.5f;
    return computeKnobMetrics (paintW, paintH, wallFor (centreX, centreY, W, H));
}

// ---- the pages and the panel sizes ----------------------------------------
// Every page's knob count, in the order the tab table declares them, and whether
// the page reserves a member band under its knobs (see the memberRows list in
// resized()).
const Page pages[] = {
    { "MACHINE", 7, true }, { "FRONT END", 5, true }, { "SATURATION", 2, false },
    { "CHARACTER", 3, true }, { "NOISE", 6, false }, { "RECORD", 5, false },
    { "VINYL", 3, false }, { "MIX", 7, true }, { "SUB FUND", 3, false },
    { "DELAY", 7, true }, { "REVERB", 6, false }, { "DYN", 3, false },
    { "OUT EQ", 6, true }, { "IN EQ", 6, true }, { "MODELS", 2, true },
    { "SETTINGS", 0, true },
    // The two pages that own their knobs. AUTOTUNE's six take the whole page,
    // as there is no switch left to put in a member band; COMP's six take it too,
    // as its meters live in their own panel beside the grid - and its page row
    // adds UPWARD, so the strip places seven knobs there.
    { "AUTOTUNE", 6, false, Knobs::autotune, 6 },
    { "COMP", 7, false, Knobs::compressor, 6 },
    // The RACK family's four pages, which the table grew after this list was
    // written. They were the only pages nothing measured, and they are seven
    // knobs each - the widest row the strip has to break in two.
    { "DRIVE", 7, false }, { "SHAPE", 7, false },
    { "MOTION", 7, false }, { "PITCH", 5, false },
};

int failures = 0;

void check (bool ok, const char* what, const char* page, int W, int H)
{
    if (! ok)
    {
        std::printf ("  FAIL [%s %dx%d] %s\n", page, W, H, what);
        ++failures;
    }
}

void checkHorizontalKnobConsistency()
{
    constexpr float dy = 0.25f;
    const auto left = j37panel::computeKnobPerspective (-0.85f, dy);
    const auto right = j37panel::computeKnobPerspective (0.85f, dy);
    const auto leftFace = computeKnobMetrics (180.0f, 180.0f, left.wall).radius * left.squashX;
    const auto rightFace = computeKnobMetrics (180.0f, 180.0f, right.wall).radius * right.squashX;

    check (std::abs (leftFace - rightFace) < 1.0e-5f,
           "knobs in the same row keep the same width across the panel",
           "CAMERA", 1280, 800);
    check (left.lean < 0.0f && right.lean > 0.0f,
           "the camera still leans left and right for directional lighting",
           "CAMERA", 1280, 800);
}

// A knob strip is one row of the same hardware at different distances, so what
// depth changes is the SIZE of a knob, never its shape. The camera used to read
// foreshortening from the vertical distance alone, which made the bottom row of a
// tall page 1.45 times as wide as it was tall with a cap a fifth smaller than the
// row above - the shape a user reports as "the lower knobs are wider".
void checkCameraDepth()
{
    const auto below = j37panel::computeKnobPerspective (0.0f, 0.8f);
    const auto right = j37panel::computeKnobPerspective (0.8f, 0.0f);

    check (std::abs (below.squashY - right.squashY) < 1.0e-5f
               && std::abs (below.wall - right.wall) < 1.0e-5f,
           "a knob as far below the centre as another is to the side is seen at the same angle",
           "CAMERA", 1280, 800);

    auto widest = 0.0f;
    for (auto depth = 0.0f; depth <= 1.0f; depth += 0.05f)
    {
        const auto view = j37panel::computeKnobPerspective (0.0f, depth);
        const auto aspect = view.squashX / view.squashY;
        if (aspect > widest)
            widest = aspect;
    }

    check (widest <= 1.2f,
           "no knob in the strip is drawn more than a fifth wider than it is tall",
           "CAMERA", 1280, 800);
}

// The strip the page used to ride: four fixed columns of the grid's full rows.
// Kept here to print what the solve bought, page by page - not asserted on.
struct Old { int rows; std::vector<juce::Rectangle<int>> cells; };

Old solveOld (const juce::Rectangle<int>& grid, const Page& page)
{
    constexpr int tabColumns = 4;
    Old old;
    const int rows = (page.knobs + tabColumns - 1) / tabColumns;
    const int area = page.knobs > 0 && page.band ? grid.getHeight() - memberBandHeight
                                                 : grid.getHeight();
    const int rowHeight = rows > 0 ? area / rows : 0;
    const int cellWidth = grid.getWidth() / tabColumns;
    old.rows = rows;

    for (int slot = 0; slot < page.knobs; ++slot)
    {
        const int row = slot / tabColumns, column = slot % tabColumns;
        old.cells.push_back (juce::Rectangle<int> (
            grid.getX() + column * cellWidth,
            grid.getY() + row * rowHeight,
            column == tabColumns - 1
                ? grid.getRight() - (grid.getX() + column * cellWidth) : cellWidth,
            row == rows - 1 && ! page.band
                ? grid.getBottom() - (grid.getY() + row * rowHeight) : rowHeight));
    }

    return old;
}

// The AUTOTUNE page's own placement, which the strip replaced: the tune amount
// rode a 30 px band beside the pill, so the toolkit kept a 15 px value box out of
// the control and handed its art a paint area three pixels deep.
// Kept to print what taking the page onto the strip bought - not asserted on.
float oldAutotuneDisc (const juce::Rectangle<int>& grid, int W, int H)
{
    constexpr int tabColumns = 4;
    const int cellWidth = grid.getWidth() / tabColumns;
    const juce::Rectangle<int> slider (grid.getX() + cellWidth + 12, grid.getY() + 20,
                                       cellWidth - 24, 30);
    return metricsFor (slider, W, H).radius * 2.0f;
}

// The COMP page's own placement, which the strip replaced: six cells across the
// grid's width and every slider as tall as the whole grid, so the toolkit drew
// the cap at the top of a very tall rectangle and put the readout at its foot.
// Kept to print what taking the page onto the strip bought - not asserted on.
float oldCompressorDisc (const juce::Rectangle<int>& grid, int W, int H, int knobs)
{
    const int cellWidth = grid.getWidth() / knobs;
    float disc = 0.0f;

    for (int i = 0; i < knobs; ++i)
    {
        const juce::Rectangle<int> slider (grid.getX() + i * cellWidth + 4,
                                           grid.getY() + 26,
                                           cellWidth - 8,
                                           grid.getHeight() - 22);
        disc = std::max (disc, metricsFor (slider, W, H).radius * 2.0f);
    }

    return disc;
}

// ---- the deck's six bands -------------------------------------------------
//
// The deck is elastic between 236 and 278 px (see getEditorLayout), and the rows
// inside it are captions over controls. The band table it replaced placed a 15 +
// 30 px row inside a 32 px band, so at the floor every control overhung its band
// by eleven pixels and printed over the next row's captions - the user's "the
// lists are on top of the labels". So every height in that range is walked here:
// the bands have to stay ordered and inside the deck, and each one has to be at
// least as tall as the row the deck's placement gives it.
void checkDeckBands()
{
    using j37panel::DeckBands;

    auto inside = true, ordered = true, rowsFit = true, referenceExact = true;
    auto smallest = 1.0e9f, largest = 0.0f;

    for (int height = DeckBands::minimumHeight; height <= DeckBands::referenceHeight; ++height)
    {
        const auto bands = DeckBands::solve (height);

        if (bands.bottom() > height - DeckBands::bottomInset)
            inside = false;

        for (int band = 0; band < DeckBands::bandCount; ++band)
        {
            const auto top = bands.top[static_cast<std::size_t> (band)];
            const auto tall = bands.height[static_cast<std::size_t> (band)];

            if (top < 0 || top + tall > height)
                inside = false;

            if (band > 0)
            {
                const auto previousBottom =
                    bands.top[static_cast<std::size_t> (band - 1)]
                    + bands.height[static_cast<std::size_t> (band - 1)];
                if (top <= previousBottom)
                    ordered = false;
            }

            // The three control rows hold a caption and a control; the others hold
            // what their own constant says. A row taller than its band is the bug.
            if (band == DeckBands::readouts || band == DeckBands::types
                || band == DeckBands::transport)
                if (tall < bands.captionHeight + bands.controlHeight)
                    rowsFit = false;
        }

        smallest = std::min (smallest, static_cast<float> (bands.controlHeight));
        largest = std::max (largest, static_cast<float> (bands.controlHeight));
    }

    // At the height the panel was designed at, the solve must give back the
    // numbers that were drawn by hand: a 30 px control under a 15 px caption.
    const auto atReference = DeckBands::solve (DeckBands::referenceHeight);
    if (atReference.controlHeight != 30 || atReference.captionHeight != 15)
        referenceExact = false;

    // And at the floor it must not have gone below the smallest readable row.
    const auto atFloor = DeckBands::solve (DeckBands::minimumHeight);
    const auto floorHolds = atFloor.controlHeight >= 24 && atFloor.bottom() <= DeckBands::minimumHeight;

    std::printf ("\ndeck bands: controls %.0f..%.0f px, floor bottom %d of %d\n",
                 smallest, largest, atFloor.bottom(), DeckBands::minimumHeight);

    check (inside, "the bands stay inside the deck and clear its bottom inset at every height",
           "DECK", 0, 0);
    check (ordered, "no band overlaps the one above it", "DECK", 0, 0);
    check (rowsFit, "every control row's band is tall enough for its caption and control",
           "DECK", 0, 0);
    check (referenceExact, "the reference deck still draws the 30 px control under a 15 px caption",
           "DECK", 0, 0);
    check (floorHolds, "the deck's floor keeps a 24 px control and still fits", "DECK", 0, 0);
}

void checkPhoneLayoutSelection()
{
    check (j37panel::usesPhoneLayout (360, 800),
           "360 px portrait uses the phone layout", "PHONE", 360, 800);
    check (j37panel::usesPhoneLayout (600, 800),
           "600 px portrait uses the phone layout", "PHONE", 600, 800);
    check (j37panel::usesPhoneLayout (800, 800),
           "800 px portrait is the widest phone page", "PHONE", 800, 800);
    check (! j37panel::usesPhoneLayout (801, 800),
           "801 px portrait keeps the desktop layout", "PHONE", 801, 800);
    check (j37panel::usesPhoneLayout (800, 360),
           "800 x 360 landscape uses the phone layout", "PHONE", 800, 360);
    check (j37panel::usesPhoneLayout (915, 412),
           "915 x 412 landscape uses the phone layout", "PHONE", 915, 412);
    check (j37panel::usesPhoneLayout (1280, 720),
           "1280 x 720 is still a phone landscape", "PHONE", 1280, 720);
    check (j37panel::usesPhoneLayout (1440, 720),
           "1440 x 720 is the widest phone landscape", "PHONE", 1440, 720);
    check (! j37panel::usesPhoneLayout (1441, 720),
           "1441 x 720 keeps the desktop layout", "PHONE", 1441, 720);
    check (! j37panel::usesPhoneLayout (1280, 800),
           "a landscape window taller than 720 px keeps the desktop layout", "PHONE", 1280, 800);
}

//  The paint and swap intervals are chosen per frame from the machine's state.
void checkAnimationRates()
{
    // The paint interval is chosen per frame from the machine's state, so the
    // promise is a pair of rates rather than a rate per platform: a moving panel
    // is painted on every tick and a resting one on every third.
    check (j37panel::editorTimerHz == 60
               && j37panel::editorTimerHz
                      / j37panel::activeAnimationPaintIntervalTicks == 60
               && j37panel::editorTimerHz
                      / j37panel::idleAnimationPaintIntervalTicks == 20,
           "a moving panel paints at 60 Hz and a resting one at 20 Hz", "ANIMATION", 60, 1);

    // The swap interval is the other half of the same decision. 1 is v-sync, and
    // it is also what adaptive sync (G-Sync / FreeSync / Adaptive-Sync) paces
    // around; 0 is a resting panel that presents nothing rather than blocking on
    // a swap of an unchanged frame. A larger interval must never be chosen: it
    // locks the swap to a multiple of the refresh and takes the panel off the
    // variable-refresh range.
    check (j37panel::swapIntervalFor (true) == 1
               && j37panel::swapIntervalFor (false) == 0
               && j37panel::paintIntervalTicksFor (true)
                      == j37panel::activeAnimationPaintIntervalTicks
               && j37panel::paintIntervalTicksFor (false)
                      == j37panel::idleAnimationPaintIntervalTicks,
           "a moving panel is display-locked and a resting one presents nothing",
           "ANIMATION", 60, 1);
    check (j37panel::panelIsAnimating (false, false, false, 0.0f, 0.0f) == false
               && j37panel::panelIsAnimating (true, false, false, 0.0f, 0.0f)
               && j37panel::panelIsAnimating (false, false, true, 0.0f, 0.0f)
               && j37panel::panelIsAnimating (false, false, false, 0.5f, 0.0f),
           "the transport, an armed START, and live activity all count as moving",
           "ANIMATION", 60, 1);
}

void checkPhonePageGeometry()
{
    const auto assertInside = [] (const j37panel::PhoneLayoutRectangle& area,
                                  int width, int height, const char* name)
    {
        check (area.x >= 0 && area.y >= 0 && area.width >= 0 && area.height >= 0
                   && area.x + area.width <= width && area.y + area.height <= height,
               name, "PHONE", width, height);
    };

    for (const auto& size : { std::array<int, 2> { 360, 800 },
                              std::array<int, 2> { 412, 915 },
                              std::array<int, 2> { 320, 480 } })
    {
        const auto width = size[0];
        const auto height = size[1];
        const auto layout = j37panel::computePhoneEditorLayout (width, height);
        assertInside (layout.header, width, height, "phone header stays inside the display");
        assertInside (layout.deck, width, height, "phone deck stays inside the display");
        assertInside (layout.controls, width, height, "phone controls stay inside the display");
        if (width > height)
        {
            check (layout.deck.y >= layout.header.y + layout.header.height,
                   "landscape deck follows the header", "PHONE", width, height);
            check (layout.controls.y == layout.deck.y
                       && layout.controls.x >= layout.deck.x + layout.deck.width,
                   "landscape controls sit beside the deck", "PHONE", width, height);
            check (layout.controls.width >= 300
                       && layout.controls.height == layout.deck.height,
                   "landscape preserves a useful control workspace", "PHONE", width, height);
        }
        else
        {
            check (layout.deck.y >= layout.header.y + layout.header.height,
                   "portrait deck follows the header", "PHONE", width, height);
            check (layout.controls.y >= layout.deck.y + layout.deck.height,
                   "portrait controls follow the deck", "PHONE", width, height);
            check (layout.controls.width == width - 2 * j37panel::phoneLayoutInset,
                   "portrait controls use the full inset width", "PHONE", width, height);
        }
    }

    const auto compact = j37panel::computePhoneEditorLayout (360, 800);
    check (compact.controls.height >= 580,
           "portrait phone keeps a tall control workspace", "PHONE", 360, 800);

    const auto landscape = j37panel::computePhoneEditorLayout (800, 360);
    check (landscape.controls.width >= 500 && landscape.controls.height >= 250,
           "landscape phone keeps a wide, usable control workspace", "PHONE", 800, 360);
}

static bool landscapeTabsFit (const j37panel::PhoneTabStripLayout& tabs,
                              const j37panel::PhoneLayoutRectangle& controls)
{
    return tabs.families.width > 0 && tabs.families.height == 22
           && tabs.pages.width > 0 && tabs.pages.height == 22
           && tabs.families.x >= controls.x
           && tabs.pages.x + tabs.pages.width <= controls.x + controls.width
           && tabs.families.y >= controls.y
           && tabs.pages.y >= tabs.families.y + tabs.families.height;
}

static bool tabsStayAboveWorkspace (const j37panel::PhoneTabStripLayout& tabs,
                                    const j37panel::PhoneLayoutRectangle& controls)
{
    return tabs.pages.y + tabs.pages.height <= controls.y + controls.height;
}

static bool ringFitsDeck (const j37panel::PhoneLayoutRectangle& ring,
                          const j37panel::PhoneLayoutRectangle& deck, int minimumWidth)
{
    return ring.width >= minimumWidth && ring.width == ring.height
           && ring.x >= deck.x && ring.x + ring.width <= deck.x + deck.width
           && ring.y >= deck.y && ring.y + ring.height <= deck.y + deck.height;
}

void checkPhoneLandscapeChrome()
{
    for (const auto& size : { std::array<int, 2> { 800, 360 },
                              std::array<int, 2> { 915, 412 } })
    {
        const auto phone = j37panel::computePhoneEditorLayout (size[0], size[1]);
        const auto tabs = j37panel::computePhoneLandscapeTabStrip (phone.controls);
        const auto ring = j37panel::computePhoneOscRingBounds (phone.deck, true);

        check (j37panel::isPhoneLandscape (size[0], size[1]),
               "landscape layout uses visible family and page tabs", "PHONE",
               size[0], size[1]);
        check (landscapeTabsFit (tabs, phone.controls),
               "landscape family and page tabs fit in separate rows", "PHONE",
               size[0], size[1]);
        check (tabsStayAboveWorkspace (tabs, phone.controls),
               "landscape page tabs stay above the controls workspace", "PHONE",
               size[0], size[1]);
        check (ringFitsDeck (ring, phone.deck, 48),
               "landscape OSC ring fits inside the deck", "PHONE", size[0], size[1]);
    }

    for (const auto& size : { std::array<int, 2> { 360, 800 },
                              std::array<int, 2> { 412, 915 } })
    {
        const auto phone = j37panel::computePhoneEditorLayout (size[0], size[1]);
        const auto ring = j37panel::computePhoneOscRingBounds (phone.deck, false);
        check (ringFitsDeck (ring, phone.deck, 68),
               "portrait OSC ring fits beside the deck controls", "PHONE",
               size[0], size[1]);
    }
}

void checkPhoneKnobWorkspace()
{
    for (const auto& size : { std::array<int, 2> { 360, 800 },
                              std::array<int, 2> { 412, 915 },
                              std::array<int, 2> { 800, 360 },
                              std::array<int, 2> { 915, 412 } })
    {
        const auto width = size[0];
        const auto height = size[1];
        const auto phone = j37panel::computePhoneEditorLayout (width, height);
        const juce::Rectangle<int> controlsBand (phone.controls.x, phone.controls.y,
                                                  phone.controls.width, phone.controls.height);

        for (const auto& page : pages)
        {
            const auto built = buildPage (controlsBand, page);
            const auto memberBand = built.areaHeight != built.grid.getHeight()
                                      ? memberBandHeight : 0;
            const auto usableBottom = built.grid.getBottom() - memberBand;
            auto smallestDisc = std::numeric_limits<float>::max();

            for (const auto& slider : built.sliders)
            {
                const auto metrics = metricsFor (slider, width, height);
                smallestDisc = std::min (smallestDisc, metrics.radius * 2.0f);
                check (slider.getX() >= built.grid.getX()
                           && slider.getRight() <= built.grid.getRight()
                           && slider.getY() >= built.grid.getY()
                           && slider.getBottom() <= usableBottom,
                       "phone knob stays within its page workspace", page.name, width, height);
            }

            if (page.knobs > 0)
                check (smallestDisc > 12.0f, "phone knobs remain drawable", page.name, width, height);
        }
    }
}

void checkPhoneLayout()
{
    checkPhoneLayoutSelection();
    checkAnimationRates();
    checkPhonePageGeometry();
    checkPhoneLandscapeChrome();
    checkPhoneKnobWorkspace();
}

int main()
{
    checkDeckBands();
    checkHorizontalKnobConsistency();
    checkCameraDepth();
    checkPhoneLayout();

    // The editor's own resize limits, and two sizes inside them a session is
    // likely to sit at - wide, tall, and the two extremes of the floor.
    // 935 x 812 is a real CLAP window a user reported, between the floor and the
    // next corner: the size where six- and seven-knob pages used to collapse back
    // to one row, so it is checked beside the four corners.
    const int sizes[][2] = { { 780, 664 }, { 935, 812 }, { 1060, 916 }, { 1200, 823 },
                             { 1500, 1180 } };

    for (const auto& size : sizes)
    {
        const int W = size[0], H = size[1];
        const auto layout = editorLayoutOf (W, H);
        std::printf ("\n=== %d x %d   (the editor's limits are 780x664 .. 1500x1180)\n", W, H);

        for (const auto& page : pages)
        {
            const auto built = buildPage (layout.controls, page);
            // The band the strip must stay above: the same expression the editor
            // writes its member row from, so a page that reserves a band with no
            // knobs (SETTINGS) is not asked to leave room it does not have.
            const int band = built.areaHeight != built.grid.getHeight() ? memberBandHeight : 0;
            const int area = built.grid.getHeight() - band;
            const int areaBottom = built.grid.getBottom() - band;
            const int topAir = built.cells.empty() ? 0 : built.cells[0].getY() - built.grid.getY();
            const int bottomAir = built.cells.empty() ? 0 : areaBottom - built.cells.back().getBottom();

            if (page.knobs == 0)
            {
                std::printf ("  %-9s no knobs\n", page.name);
                continue;
            }

            float disc = 0.0f, smallestDisc = 1.0e9f;
            for (const auto& slider : built.sliders)
            {
                const auto metrics = metricsFor (slider, W, H);
                disc = std::max (disc, metrics.radius * 2.0f);
                smallestDisc = std::min (smallestDisc, metrics.radius * 2.0f);
            }

            float oldDisc = 0.0f;

            if (page.source == Knobs::compressor)
            {
                oldDisc = oldCompressorDisc (built.grid, W, H, page.ownKnobs);
            }
            else if (page.source == Knobs::autotune)
            {
                oldDisc = oldAutotuneDisc (built.grid, W, H);
            }
            else
            {
                const auto old = solveOld (built.grid, page);
                for (const auto& cell : old.cells)
                {
                    auto slider = cell.reduced (5);     // the old placement, as it was
                    slider.removeFromTop (8);
                    oldDisc = std::max (oldDisc, metricsFor (slider, W, H).radius * 2.0f);
                }
            }

            const int rows = (page.knobs + built.columns - 1) / built.columns;
            const int rowHeight = (area - (rows - 1) * knobRowGap) / rows;
            const int tileW = built.cells[0].getWidth(), tileH = built.cells[0].getHeight();
            const float paintWidth = static_cast<float> (tileW) - 22.0f;
            const float painted = computeKnobMetrics (paintWidth,
                                                      static_cast<float> (tileH) - 46.0f, 0.4f).radius;

            std::printf ("  %-9s knobs %d  cols %d rows %d  tile %3dx%-3d  air %3d/%3d"
                         " | disc %5.1f (was %5.1f) %+5.0f%%\n",
                         page.name, page.knobs, built.columns, built.rows, tileW, tileH,
                         topAir, bottomAir, disc, oldDisc,
                         oldDisc > 0.0f ? 100.0f * (disc / oldDisc - 1.0f) : 0.0f);

            // 1. Every knob got a tile; every tile is drawable and stands inside
            //    its page, above the member band; no two of them overlap.
            check (static_cast<int> (built.cells.size()) == page.knobs,
                   "every knob got a tile", page.name, W, H);
            check (smallestDisc >= 2.0f, "every disc is drawable (>= 2 px)", page.name, W, H);
            check (topAir >= 0 && bottomAir >= 0,
                   "no tile stands outside the knob area", page.name, W, H);
            check (band == 0 || built.memberRow == areaBottom,
                   "the knob area ends where the member band begins", page.name, W, H);
            check (std::abs (topAir - bottomAir) <= 1,
                   "the strip is centred in the area", page.name, W, H);
            check (tileH >= tileW + 24 || tileH == rowHeight,
                   "the tile is never shorter than its square form (unless the row is)",
                   page.name, W, H);

            //  The seven-knob RACK pages are the case the two-row preference
            //  exists for, and they are the ones with the room for it: no member
            //  band stands under their strip, so a split is drawable at every
            //  size measured here - the 780 x 664 floor included, where the user
            //  asked for two rows rather than a seven-wide line. Held here so the
            //  solver cannot quietly fall back to one row again.
            const bool rackSevenKnobs = std::strcmp (page.name, "DRIVE") == 0
                                        || std::strcmp (page.name, "SHAPE") == 0
                                        || std::strcmp (page.name, "MOTION") == 0;
            if (rackSevenKnobs)
                check (built.rows >= 2, "a seven-knob RACK page uses two rows", page.name, W, H);

            for (std::size_t i = 0; i < built.cells.size(); ++i)
                for (std::size_t j = i + 1; j < built.cells.size(); ++j)
                {
                    const auto& a = built.cells[i];
                    const auto& b = built.cells[j];
                    const bool disjoint = a.getRight() <= b.getX() || b.getRight() <= a.getX()
                                       || a.getBottom() <= b.getY() || b.getBottom() <= a.getY();
                    check (disjoint, "no two tiles overlap", page.name, W, H);
                }

            // 1b. ONE size for the whole page. A page whose tiles differ is a knob
            //     drawn larger than the ones beside it - the panel's most visible
            //     layout defect, and one every check above misses: a bigger tile is
            //     still a legal, non-overlapping, drawable tile. The report that
            //     started this was a single knob (ST LINK) standing visibly larger
            //     than its six neighbours, and this is the arithmetic that says
            //     whether the GRID did it or the widget did.
            {
                bool uniform = true;
                for (const auto& cell : built.cells)
                    uniform = uniform && cell.getWidth() == tileW && cell.getHeight() == tileH;

                check (uniform, "every knob on a page gets the same tile", page.name, W, H);
            }

            // 2. The tile's height is the SOLVED one: the smallest at which the
            //    cap stops growing, or the most the row can give. Never wasteful,
            //    never a pixel short of what the row was offering.
            if (tileH < rowHeight)
            {
                const auto taller = computeKnobMetrics (paintWidth,
                                                        static_cast<float> (tileH) - 45.0f, 0.4f).radius;
                check (taller <= painted, "the tile is no taller than its disc needs",
                       page.name, W, H);
            }

            if (tileH > 47)
            {
                const auto shorter = computeKnobMetrics (paintWidth,
                                                         static_cast<float> (tileH) - 47.0f, 0.4f).radius;
                check (shorter < painted || tileH == rowHeight,
                       "the tile is no shorter than its disc needs", page.name, W, H);
            }

            // 3. The disc the fast score promised is the disc the paint draws.
            check (std::abs (built.score - painted) < 0.001f,
                   "the scored disc equals the drawn one", page.name, W, H);

            // 4. The indicator stops BETWEEN the face's turning rings, not on one
            //    of them. Its rib used to run out to 0.86 of the cap where the
            //    outermost ring is cut at 0.871, so on every knob the tip and a
            //    division shared their last few pixels - the pointer looked like
            //    it was riding the scale, and on the small caps the COMP page's
            //    strip draws there was nothing between the two but the tip and the
            //    ring. Both numbers come out of the paint routine above, so a
            //    redrawn ladder moves this check instead of failing it, and the
            //    clearance is stated in ring spacings: the tip stands at least a
            //    quarter of one clear of every ring it is drawn among.
            float ringClearance = 1.0e9f;
            for (int ring = 1; ring <= knobGrooveRings; ++ring)
                ringClearance = std::min (ringClearance,
                                          std::abs (knobPointerLength - grooveFraction (ring)));

            check (knobPointerLength < grooveFraction (knobGrooveRings),
                   "the indicator stops inside the outermost turning ring", page.name, W, H);
            check (ringClearance >= 0.25f * knobGrooveStride / knobGrooveSteps,
                   "the indicator's tip stands clear of every turning ring",
                   page.name, W, H);

            // 5. ...and the indicator BEAD - the lit dot riding the end of the
            //    active arc - is painted after the cap, not before it. Nothing in
            //    the numbers says so, because it is the routine's order that
            //    decides it: the collar stands a few pixels inside the groove the
            //    bead rides, so a bead painted first came out with its inner half
            //    under the knob, which is exactly how it looked.
            check (knobBeadOverCap == 1,
                   "the indicator bead is drawn over the cap, not under it",
                   page.name, W, H);
        }

        // ---- the lists' value text ------------------------------------------
        //  Every list on the panel - the deck's fields and the tab pages' alike -
        //  places its value text through the one function cut out of the plugin,
        //  so the padding can be measured at this panel's size without a window.
        //  Three things have to hold: a digit never stands against the field's
        //  left wall, the inset grows with the panel instead of being the same
        //  number at 780 and at 1500, and BOTH list styles ask the same rule -
        //  a panel that pads one kind of list and walls the other is two panels.
        const auto deckInset = comboTextInset (deckFieldHeight, H);

        std::printf ("  %-9s list inset %d px (field %d, panel %d) | %d call site(s)\n",
                     "LISTS", deckInset, deckFieldHeight, H, comboTextInsetCallSites);

        // Three pixels is the REQUIREMENT, so it is written here as a number: the
        // plugin's own floor is read out of it below, and a check that compared the
        // inset against that floor would be asking the constant whether it agrees
        // with itself. What is being held to the three is the solved inset.
        constexpr int listTextMinimum = 3;

        // The smallest field on this panel is a member row's 28 px box and the
        // largest is a deck field at 30; the range below is wider than both, so the
        // rule is held to the requirement at sizes this panel does not have yet.
        for (int fieldHeight = 16; fieldHeight <= 44; ++fieldHeight)
        {
            check (comboTextInset (fieldHeight, H) >= listTextMinimum,
                   "a list's text keeps clear of its field's left wall", "LISTS", W, H);
            check (comboTextInset (fieldHeight, H) * 2 <= fieldHeight,
                   "a list's inset never takes more than half its field's height",
                   "LISTS", W, H);
        }

        check (comboTextMinimumInset >= listTextMinimum,
               "the plugin's own floor is at least the three pixels required",
               "LISTS", W, H);
        check (deckInset >= comboTextInset (deckFieldHeight, 664),
               "a list's inset never shrinks as the panel grows", "LISTS", W, H);
        check (H < 1180 || deckInset > comboTextInset (deckFieldHeight, 664),
               "a list's inset follows the window rather than a constant", "LISTS", W, H);
        check (comboTextInsetCallSites >= 2,
               "both list styles place their text through the one inset rule",
               "LISTS", W, H);
    }

    // ------------------------------------------------------------------------
    //  SPECTRUM: the curve the MODELS page draws in its member band's fourth
    //  column. Twenty-four readings and the box they have to fit in - which is
    //  what makes these claims testable here at every panel size, with no window
    //  and no renderer: the mapping is arithmetic, and the arithmetic is the part
    //  that can be wrong without looking wrong.
    // ------------------------------------------------------------------------
    {
        // Checked once rather than per panel size, and that is not a shortcut: what
        // is under test is a mapping from a dBFS reading into a box's own
        // coordinates, and it is a pure function of the two numbers it is handed.
        // The knob metrics above have to be measured at every size because the
        // panel's arithmetic CHANGES with them; this one is scale-invariant, which
        // is why the box dimensions are the loop's variable here instead. The
        // pageW/pageH passed to check() are the report's context, not the input.
        constexpr int bands = 24;
        constexpr int pageW = 1280;
        constexpr int pageH = 800;
        const auto boxW = 140.0f;   // the member cell at a mid-size panel
        const auto boxH = 50.0f;

        // The axis, at its two ends and past them. Past them is the case that
        // matters: a band reading -100 dBFS is a silent one, and it must land ON
        // the floor rather than above it or off the cell.
        check (std::abs (levelToY (ceilingDb, boxH) - 0.0f) < 1.0e-6f,
               "full scale maps to the top of the spectrum's box", "SPECTRUM", pageW, pageH);
        check (std::abs (levelToY (floorDb, boxH) - boxH) < 1.0e-6f,
               "the display floor maps to the bottom of the box", "SPECTRUM", pageW, pageH);
        check (levelToY (floorDb - 40.0f, boxH) == boxH,
               "a reading below the floor is CLAMPED onto it, not drawn past it",
               "SPECTRUM", pageW, pageH);
        check (levelToY (ceilingDb + 40.0f, boxH) == 0.0f,
               "a reading above full scale is clamped onto the ceiling", "SPECTRUM", pageW, pageH);

        // The same two ends at the shapes the box actually takes: the member cell
        // is clipped to something small on a narrow panel and is a wide flat strip
        // on a large one, and both ends have to hold at both.
        auto endsHoldAtEveryBox = true;
        for (const auto height : { 24.0f, 50.0f, 96.0f })
            if (levelToY (ceilingDb, height) != 0.0f || levelToY (floorDb, height) != height)
                endsHoldAtEveryBox = false;
        check (endsHoldAtEveryBox,
               "the ceiling and the floor land on the box's own edges at every cell size",
               "SPECTRUM", pageW, pageH);

        // Monotonic and ordered: quieter is lower, never higher, at every step.
        auto monotonic = true;
        auto previous = levelToY (ceilingDb, boxH);
        for (int step = 1; step <= 24; ++step)
        {
            const auto db = ceilingDb - static_cast<float> (step) * 3.0f;
            const auto y = levelToY (db, boxH);
            if (y < previous - 1.0e-6f)
                monotonic = false;
            previous = y;
        }
        check (monotonic, "the level axis never inverts: quieter always draws lower",
               "SPECTRUM", pageW, pageH);

        std::array<float, bands> readings {};
        for (int b = 0; b < bands; ++b)
            readings[static_cast<std::size_t> (b)] = -6.0f * static_cast<float> (b);

        const auto points = j37spectrum::curve (readings, boxW, boxH);
        auto inside = true;
        auto increasing = true;

        for (int b = 0; b < bands; ++b)
        {
            const auto& p = points[static_cast<std::size_t> (b)];
            if (p.x <= 0.0f || p.x >= boxW || p.y < 0.0f || p.y > boxH)
                inside = false;
            if (b > 0 && p.x <= points[static_cast<std::size_t> (b - 1)].x)
                increasing = false;
        }

        check (inside, "every curve point lies inside its cell, at this and every panel size",
               "SPECTRUM", pageW, pageH);
        check (increasing, "the curve runs left to right in band order",
               "SPECTRUM", pageW, pageH);

        // The same two at the widths the cell takes when the window is dragged: the
        // half-step inset is what keeps the stroke inside, and it has to remain an
        // inset however narrow the cell gets.
        auto insetAtEveryWidth = true;
        for (const auto width : { 12.0f, 60.0f, 400.0f })
        {
            const auto trial = j37spectrum::curve (readings, width, boxH);
            if (trial.front().x <= 0.0f || trial.back().x >= width)
                insetAtEveryWidth = false;
        }
        check (insetAtEveryWidth,
               "the first and last points stay inside the cell however narrow it is",
               "SPECTRUM", pageW, pageH);

        // The two degenerate readings a stopped machine produces: silence is a
        // flat line ON the floor, and a full-scale machine is a flat line on the
        // ceiling. Both are checked because both are what the user sees when
        // nothing is playing - and a curve that drew silence at half height would
        // read as programme.
        std::array<float, bands> silence {};
        silence.fill (floorDb - 30.0f);
        const auto silent = j37spectrum::curve (silence, boxW, boxH);

        auto flatOnFloor = true;
        for (const auto& p : silent)
            if (std::abs (p.y - boxH) > 1.0e-3f)
                flatOnFloor = false;

        check (flatOnFloor, "silence draws as a flat line on the floor, not at mid height",
               "SPECTRUM", pageW, pageH);
    }

    std::printf ("\n%s (%d failures)\n",
                 failures == 0 ? "LAYOUT CHECK PASSED" : "LAYOUT CHECK FAILED", failures);
    return failures == 0 ? 0 : 1;
}
