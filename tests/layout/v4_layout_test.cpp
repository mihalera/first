// =============================================================================
//  Mix Box V4 pure C++20 layout & geometry harness (zero JUCE dependency).
//
//  Tests the shipping headers directly:
//    - Source/GUI/FormFactor.h
//    - Source/GUI/V4ShellLayout.h
//    - Source/GUI/PanelContainers.h
//    - Source/GUI/SpectrumMetrics.h
//    - Source/GUI/AnimationTiming.h
// =============================================================================

#include "GUI/AnimationTiming.h"
#include "GUI/FormFactor.h"
#include "GUI/PanelContainers.h"
#include "GUI/SpectrumMetrics.h"
#include "GUI/V4ShellLayout.h"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace
{
    int failures = 0;

    void check (bool condition, const char* msg)
    {
        if (! condition)
        {
            std::fprintf (stderr, "FAIL: %s\n", msg);
            ++failures;
        }
    }

    bool inside (mibox::ui::RectI inner, mibox::ui::RectI outer) noexcept
    {
        if (inner.empty())
            return true;
        return inner.x >= outer.x && inner.y >= outer.y
               && inner.right() <= outer.right() && inner.bottom() <= outer.bottom();
    }

    bool overlaps (mibox::ui::RectI a, mibox::ui::RectI b) noexcept
    {
        if (a.empty() || b.empty())
            return false;
        return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
    }

    void checkShellInvariants (int w, int h, bool phoneOverride,
                               mibox::ui::UiFormFactor expectedFf,
                               const char* label)
    {
        j37panel::phoneLayoutRenderOverride = phoneOverride;
        const auto ff = mibox::ui::resolveFormFactor (w, h);
        check (ff == expectedFf, label);

        const mibox::ui::RectI window { 0, 0, w, h };

        for (bool levels : { true, false })
        for (bool picker : { false, true })
        for (bool allExp : { false, true })
        for (bool detail : { false, true })
        {
            const auto b = mibox::ui::computeV4ShellBounds (w, h, levels, picker, allExp, detail);
            check (inside (b.topBar, window), "topBar stays inside window");
            check (inside (b.masterStrip, window), "masterStrip stays inside window");
            check (! b.topBar.empty(), "topBar non-empty");
            check (! b.masterStrip.empty(), "masterStrip non-empty");
            check (! overlaps (b.topBar, b.masterStrip), "topBar and masterStrip disjoint");

            if (b.showRackStrip)
            {
                check (! b.rackStrip.empty(), "visible rackStrip non-empty");
                check (inside (b.rackStrip, window), "rackStrip inside window");
                check (! overlaps (b.rackStrip, b.topBar), "rackStrip clears topBar");
                check (! overlaps (b.rackStrip, b.masterStrip), "rackStrip clears masterStrip");
            }

            if (picker && ! b.pickerBar.empty())
            {
                check (inside (b.pickerBar, window), "pickerBar inside window");
                check (! overlaps (b.pickerBar, b.topBar), "pickerBar clears topBar");
                check (! overlaps (b.pickerBar, b.masterStrip), "pickerBar clears masterStrip");
            }

            if (b.showModuleCanvas)
            {
                check (! b.moduleCanvas.empty(), "visible moduleCanvas non-empty");
                check (inside (b.moduleCanvas, window), "moduleCanvas inside window");
                check (inside (b.canvasHeader, b.moduleCanvas), "canvasHeader inside moduleCanvas");
                check (inside (b.canvasBody, b.moduleCanvas), "canvasBody inside moduleCanvas");
                check (! overlaps (b.canvasHeader, b.canvasBody), "canvasHeader clears canvasBody");
                check (! overlaps (b.moduleCanvas, b.topBar), "moduleCanvas clears topBar");
                check (! overlaps (b.moduleCanvas, b.masterStrip), "moduleCanvas clears masterStrip");
                if (b.showRackStrip)
                    check (! overlaps (b.moduleCanvas, b.rackStrip), "moduleCanvas clears rackStrip");
                if (b.showIoPanel)
                    check (! overlaps (b.moduleCanvas, b.ioPanel), "moduleCanvas clears ioPanel");
            }

            if (b.showIoPanel)
            {
                check (! b.ioPanel.empty(), "visible ioPanel non-empty");
                check (inside (b.ioPanel, window), "ioPanel inside window");
                check (! overlaps (b.ioPanel, b.topBar), "ioPanel clears topBar");
                check (! overlaps (b.ioPanel, b.masterStrip), "ioPanel clears masterStrip");
            }

            check (inside (b.drawerOverlay, window), "drawerOverlay inside window");
            check (! b.drawerOverlay.empty(), "drawerOverlay non-empty");
        }
        j37panel::phoneLayoutRenderOverride = false;
    }

    void checkContainers()
    {
        constexpr std::size_t expectedControls = 177; // matches PanelText.h controlCount
        static_assert (j37panel::numContainers == 45, "Mix Box V4 has 45 core containers");
        static_assert (j37panel::containersCoverAllControls<expectedControls> (j37panel::containerSpecs),
                       "All 177 core controls must belong to exactly one V4 container or globalControlIndices");
        static_assert (j37panel::containerSpecs[2].subViewCount == 0,
                       "REVERB (space) is unified with no sub-view tabs");
        static_assert (j37panel::containerSpecs[33].subViewCount == 3,
                       "CLEANUP has 3 tabs: RESTORE, DE-HUM, and DE-NOISE");
        check (j37panel::containersCoverAllControls<expectedControls> (j37panel::containerSpecs),
               "containersCoverAllControls()");

        std::array<int, expectedControls> seen {};
        for (const auto idx : j37panel::globalControlIndices)
        {
            check (idx < seen.size(), "global control index within 0..177");
            if (idx < seen.size())
                ++seen[idx];
        }
        for (std::size_t c = 0; c < j37panel::numContainers; ++c)
        {
            const auto& spec = j37panel::containerSpecs[c];
            check (spec.name != nullptr && spec.name[0] != '\0', "container has non-empty name");
            check (spec.stageBadge != nullptr && spec.stageBadge[0] != '\0', "container has badge");
            for (std::size_t i = 0; i < spec.count; ++i)
            {
                const auto idx = spec.controls[i];
                check (idx < seen.size(), "control index within 0..177");
                if (idx < seen.size())
                    ++seen[idx];
            }
        }
        for (std::size_t i = 0; i < seen.size(); ++i)
            check (seen[i] == 1, "each control appears in exactly one container");
    }

    void checkTokensAndTouchFloors()
    {
        using namespace mibox::ui;
        const auto tLarge = tokensForFormFactor (UiFormFactor::desktopLarge);
        const auto tStd = tokensForFormFactor (UiFormFactor::desktopStandard);
        const auto tCompact = tokensForFormFactor (UiFormFactor::desktopCompact);
        const auto tPort = tokensForFormFactor (UiFormFactor::phonePortrait);
        const auto tLand = tokensForFormFactor (UiFormFactor::phoneLandscape);

        check (tLarge.gaugeSize >= tStd.gaugeSize, "large gauge >= standard gauge");
        check (tCompact.ioPanelWidth <= 48, "compact desktop collapses I/O to narrow rail");
        check (tPort.minTouchTarget >= 44, "portrait touch target >= 44 px");
        check (tLand.minTouchTarget >= 40, "landscape touch target >= 40 px");
        check (tPort.eqNodeHitRadius >= 22, "portrait EQ node hit radius >= 22 px");
    }

    void checkSpectrumAndTiming()
    {
        std::array<float, 24> floorBands {};
        floorBands.fill (j37spectrum::floorDb - 20.0f);
        const auto ptsFloor = j37spectrum::curve (floorBands, 200.0f, 80.0f);
        check (ptsFloor.front().y >= 79.0f, "floor dB maps to bottom edge (y == height)");

        std::array<float, 24> ceilBands {};
        ceilBands.fill (12.0f);
        const auto ptsCeil = j37spectrum::curve (ceilBands, 200.0f, 80.0f);
        check (ptsCeil.front().y <= 1.0f, "ceiling dB clamps to top edge (y == 0)");

        check (j37panel::paintIntervalTicksFor (true) <= j37panel::paintIntervalTicksFor (false),
               "moving animation repaints at least as often as idle");
        check (j37panel::swapIntervalFor (true) >= 1, "moving animation uses vsync");
    }

    void checkRotaryGridAndStageSolvers()
    {
        // Compact 780x664 canvas body (~700 px wide, ~200 px left for 10 TAPE knobs) -> balanced 5 + 5!
        const auto g10 = mibox::ui::solveRotaryGrid (700, 200, 10, true);
        check (g10.rows == 2 && g10.cols == 5, "10 knobs at compact 700x200 form a balanced 5+5 grid");
        check (g10.cellH >= 80, "10 knobs at compact 700x200 get >= 80 px cell height");

        // 7 DELAY knobs at compact 700 px -> balanced 4 + 3 (no lonely orphan 1!)
        const auto g7 = mibox::ui::solveRotaryGrid (700, 190, 7, true);
        check (g7.rows == 1 || (g7.rows == 2 && g7.cols == 4),
               "7 knobs at compact 700 px form 1 row or balanced 4+3");

        // Very short height with 10 knobs -> visual stage yields gracefully to 0 so knobs stay readable
        const int stageTight = mibox::ui::solveVisualStageHeight (700, 170, 10, 30, 42, 104, 168, true);
        check (stageTight == 0, "visual stage hides gracefully when compact body cannot fit stage + knobs");

        // Roomy standard desktop -> stage displays at healthy height
        const int stageRoomy = mibox::ui::solveVisualStageHeight (900, 480, 10, 0, 61, 156, 290, false);
        check (stageRoomy >= 156 && stageRoomy <= 290, "visual stage shows at full height on standard desktop");

        // Phone landscape short body (7 Delay knobs in ~560x106) -> 1 horizontal row of large knobs
        const auto gLand7 = mibox::ui::solveRotaryGrid (560, 106, 7, true);
        check (gLand7.rows == 1 && gLand7.cols == 7 && gLand7.cellH >= 100,
               "7 knobs in phone landscape short body use 1 row of >= 100 px tall cells");

        // Safe-area insets (Android notch + gesture bar) respected cleanly in portrait Screen A
        const bool prevOverride = j37panel::phoneLayoutRenderOverride;
        j37panel::phoneLayoutRenderOverride = true;
        const auto bSafe = mibox::ui::computeV4ShellBounds (
            390, 844, true, false, false, false, { 44, 34, 8, 8 });
        j37panel::phoneLayoutRenderOverride = prevOverride;
        check (bSafe.formFactor == mibox::ui::UiFormFactor::phonePortrait,
               "390x844 with override resolves phonePortrait");
        check (bSafe.topBar.y >= 44, "safeArea top inset clears status bar / notch");
        check (bSafe.masterStrip.bottom() <= 844 - 34, "safeArea bottom inset clears gesture bar");
        check (bSafe.outer.x >= 8 && bSafe.outer.right() <= 390 - 8,
               "safeArea horizontal insets keep outer bounds inside cutout");
        check (! bSafe.portraitQuickBar.empty()
                   && bSafe.portraitQuickBar.y >= bSafe.rackStrip.bottom()
                   && bSafe.portraitQuickBar.bottom() <= bSafe.masterStrip.y,
               "portraitQuickBar sits cleanly between rackStrip and masterStrip");
    }
}

int main()
{
    checkShellInvariants (1440, 1000, false, mibox::ui::UiFormFactor::desktopLarge, "desktopLarge");
    checkShellInvariants (1180, 760,  false, mibox::ui::UiFormFactor::desktopStandard, "desktopStandard");
    checkShellInvariants (780,  664,  false, mibox::ui::UiFormFactor::desktopCompact, "desktopCompact");
    checkShellInvariants (390,  844,  true,  mibox::ui::UiFormFactor::phonePortrait, "phonePortrait");
    checkShellInvariants (800,  360,  true,  mibox::ui::UiFormFactor::phoneLandscape, "phoneLandscape 800x360");
    checkShellInvariants (915,  412,  true,  mibox::ui::UiFormFactor::phoneLandscape, "phoneLandscape 915x412");

    checkContainers();
    checkTokensAndTouchFloors();
    checkSpectrumAndTiming();
    checkRotaryGridAndStageSolvers();

    if (failures > 0)
    {
        std::fprintf (stderr, "v4_layout_test: %d failure(s)\n", failures);
        return 1;
    }

    std::printf ("v4_layout_test: all Mix Box V4 layout, form-factor, container and metric checks passed\n");
    return 0;
}
