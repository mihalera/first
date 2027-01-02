// =============================================================================
//  Mix Box V4 Shell Geometry Solver (P2 / P7 / P9).
//
//  Pure header-only, JUCE-free layout arithmetic that solves the V4 Mix Box
//  window bands for all five UiFormFactor modes:
//    * desktopLarge    (>= 1440 x 1000)
//    * desktopStandard (>= 1100 x 720)
//    * desktopCompact  (780 x 664 floor; 40 px I/O rail)
//    * phoneLandscape  (800 x 360 / 915 x 412; left chain rail + split canvas)
//    * phonePortrait   (390 x 844; master-detail drill-down)
//
//  Directly testable in standalone layout harnesses with zero JUCE dependency.
// =============================================================================
#pragma once

#include "GUI/FormFactor.h"

#include <algorithm>

namespace mibox::ui
{
    struct RectI
    {
        int x = 0;
        int y = 0;
        int w = 0;
        int h = 0;

        constexpr int right() const noexcept { return x + w; }
        constexpr int bottom() const noexcept { return y + h; }
        constexpr bool empty() const noexcept { return w <= 0 || h <= 0; }
    };

    struct V4ShellBounds
    {
        UiFormFactor formFactor = UiFormFactor::desktopStandard;
        UiDesignTokens tokens {};

        RectI outer {};
        RectI topBar {};
        RectI rackStrip {};
        RectI pickerBar {};
        RectI mainRow {};
        RectI moduleCanvas {};
        RectI canvasHeader {};
        RectI canvasBody {};
        RectI ioPanel {};
        RectI masterStrip {};
        RectI portraitQuickBar {};
        RectI drawerOverlay {};

        bool showRackStrip = true;
        bool showModuleCanvas = true;
        bool showIoPanel = true;
        bool ioIsCompactRail = false;
    };

    inline V4ShellBounds computeV4ShellBounds (int width, int height,
                                               bool levelsVisible,
                                               bool pickerOpen,
                                               bool allExpanded,
                                               bool portraitDetailOpen,
                                               SafeAreaInsets safeArea = {}) noexcept
    {
        V4ShellBounds b {};
        const int W = std::max (320, width);
        const int H = std::max (240, height);
        b.formFactor = resolveFormFactor (W, H);
        b.tokens = tokensForFormFactor (b.formFactor);

        const int safeL = std::clamp (safeArea.left, 0, W / 4);
        const int safeR = std::clamp (safeArea.right, 0, W / 4);
        const int safeT = std::clamp (safeArea.top, 0, H / 4);
        const int safeB = std::clamp (safeArea.bottom, 0, H / 3);
        const int pad = (b.formFactor == UiFormFactor::phonePortrait
                         || b.formFactor == UiFormFactor::phoneLandscape)
                            ? 6 : 8;
        const int gap = b.tokens.cardGap;
        b.outer = { pad + safeL,
                    pad + safeT,
                    std::max (1, W - pad * 2 - safeL - safeR),
                    std::max (1, H - pad * 2 - safeT - safeB) };

        int y = b.outer.y;
        int availH = b.outer.h;

        // 1. Top Bar (52 standard, 46 compact, 40 phoneLandscape, 48 phonePortrait)
        const int topH = std::min (b.tokens.topBarHeight, std::max (32, availH / 5));
        b.topBar = { b.outer.x, y, b.outer.w, topH };
        y += topH + gap;
        availH = std::max (1, b.outer.bottom() - y);

        // 2. Fixed Master Strip (bottom: 56 desktop/portrait, 44 phoneLandscape)
        const int masterH = std::min (b.tokens.masterBarHeight, std::max (40, availH / 5));
        b.masterStrip = { b.outer.x, b.outer.bottom() - masterH, b.outer.w, masterH };
        const int bodyBottom = std::max (y + 1, b.masterStrip.y - gap);
        int bodyH = std::max (1, bodyBottom - y);

        // 3. Form-factor specific middle bands
        if (b.formFactor == UiFormFactor::phonePortrait)
        {
            // Master-Detail Drill-Down (§7.4):
            // Screen A = vertical chain overview (+ picker above Master)
            // Screen B = full-screen Module Canvas sheet
            b.showIoPanel = false;
            b.ioIsCompactRail = false;
            if (! portraitDetailOpen)
            {
                b.showRackStrip = true;
                b.showModuleCanvas = false;
                const int quickH = 40;
                if (bodyH > quickH + gap + 64)
                {
                    b.portraitQuickBar = { b.outer.x, bodyBottom - quickH, b.outer.w, quickH };
                    bodyH = std::max (1, b.portraitQuickBar.y - gap - y);
                }
                const int contentBottom = y + bodyH;
                if (pickerOpen)
                {
                    const int pickH = std::min (280, (bodyH * 56) / 100);
                    b.pickerBar = { b.outer.x, contentBottom - pickH, b.outer.w, pickH };
                    b.rackStrip = { b.outer.x, y, b.outer.w, std::max (48, bodyH - pickH - gap) };
                }
                else
                {
                    b.rackStrip = { b.outer.x, y, b.outer.w, bodyH };
                }
            }
            else
            {
                b.showRackStrip = false;
                b.showModuleCanvas = true;
                b.moduleCanvas = { b.outer.x, y, b.outer.w, bodyH };
            }
        }
        else if (b.formFactor == UiFormFactor::phoneLandscape)
        {
            // Two-Column Split (§7.4): Left Chain Rail (180-200 px) | Right Module Canvas
            b.showRackStrip = true;
            b.showModuleCanvas = true;
            b.showIoPanel = false;
            b.ioIsCompactRail = false;
            const int railW = std::min (b.tokens.landscapeChainRailWidth, b.outer.w / 3);
            b.rackStrip = { b.outer.x, y, railW, bodyH };
            const int canvasX = b.rackStrip.right() + gap;
            const int canvasW = std::max (1, b.outer.right() - canvasX);
            int canvasY = y;
            int canvasH = bodyH;
            if (pickerOpen)
            {
                const int pickH = 112;
                b.pickerBar = { canvasX, canvasY, canvasW, pickH };
                canvasY += pickH + gap;
                canvasH = std::max (1, bodyBottom - canvasY);
            }
            b.moduleCanvas = { canvasX, canvasY, canvasW, canvasH };
        }
        else
        {
            // Desktop shells: Top Bar -> Unified Rack Strip -> (Module Canvas | I/O Panel) -> Master
            b.showRackStrip = true;
            b.showModuleCanvas = true;
            const int stripH = allExpanded
                ? std::min (220, std::max (b.tokens.rackStripHeight, bodyH / 2))
                : b.tokens.rackStripHeight;
            b.rackStrip = { b.outer.x, y, b.outer.w, std::min (stripH, std::max (56, bodyH / 2)) };
            y = b.rackStrip.bottom() + gap;

            if (pickerOpen)
            {
                const int pickH = 108;
                b.pickerBar = { b.outer.x, y, b.outer.w, pickH };
                y = b.pickerBar.bottom() + gap;
            }

            const int mainH = std::max (1, bodyBottom - y);
            b.mainRow = { b.outer.x, y, b.outer.w, mainH };

            if (levelsVisible && b.formFactor != UiFormFactor::desktopCompact)
            {
                b.showIoPanel = true;
                b.ioIsCompactRail = false;
                const int ioW = std::min (b.tokens.ioPanelWidth, b.outer.w / 3);
                b.ioPanel = { b.outer.right() - ioW, y, ioW, mainH };
                b.moduleCanvas = { b.outer.x, y, std::max (1, b.ioPanel.x - b.outer.x - gap), mainH };
            }
            else if (levelsVisible && b.formFactor == UiFormFactor::desktopCompact)
            {
                b.showIoPanel = true;
                b.ioIsCompactRail = true;
                const int railW = 40;
                b.ioPanel = { b.outer.right() - railW, y, railW, mainH };
                b.moduleCanvas = { b.outer.x, y, std::max (1, b.ioPanel.x - b.outer.x - gap), mainH };
            }
            else
            {
                b.showIoPanel = false;
                b.ioIsCompactRail = false;
                b.moduleCanvas = b.mainRow;
            }
        }

        // 4. Split Module Canvas into Header + Body
        if (b.showModuleCanvas && ! b.moduleCanvas.empty())
        {
            const int hdrH = (b.formFactor == UiFormFactor::phonePortrait)
                                 ? 44
                                 : ((b.formFactor == UiFormFactor::phoneLandscape) ? 34 : 38);
            const int innerPad = 10;
            b.canvasHeader = {
                b.moduleCanvas.x + innerPad,
                b.moduleCanvas.y + 6,
                std::max (1, b.moduleCanvas.w - innerPad * 2),
                std::min (hdrH, std::max (24, b.moduleCanvas.h / 4))
            };
            const int bodyTop = b.canvasHeader.bottom() + 6;
            b.canvasBody = {
                b.moduleCanvas.x + innerPad,
                bodyTop,
                std::max (1, b.moduleCanvas.w - innerPad * 2),
                std::max (1, b.moduleCanvas.bottom() - innerPad - bodyTop)
            };
        }

        // 5. Floating Surface-3 Drawer Overlay (ENGINE / SETTINGS)
        const int drawerW = std::min (b.outer.w - 16,
                                      b.formFactor == UiFormFactor::phonePortrait ? b.outer.w - 8 : 540);
        const int drawerH = std::min (b.outer.h - b.topBar.h - 24,
                                      b.formFactor == UiFormFactor::phonePortrait ? b.outer.h - b.topBar.h - 16 : 340);
        b.drawerOverlay = {
            b.outer.right() - drawerW - 4,
            b.topBar.bottom() + 4,
            std::max (200, drawerW),
            std::max (180, drawerH)
        };

        return b;
    }

    struct RotaryGridPlan
    {
        int cols = 1;
        int rows = 1;
        int cellW = 1;
        int cellH = 1;
        int labelH = 17;
        int valueBoxH = 19;
        int padX = 4;
        int padY = 2;
    };

    inline RotaryGridPlan solveRotaryGrid (int areaW, int areaH, int count, bool compact) noexcept
    {
        RotaryGridPlan plan {};
        if (count <= 0 || areaW <= 0 || areaH <= 0)
            return plan;

        const int minCellW = (areaW < 420) ? 86 : (compact ? 96 : 108);
        const int maxCols = std::max (1, areaW / minCellW);

        if (compact && areaH < 148 && count <= 8 && (areaW / std::max (1, count)) >= 68)
        {
            plan.rows = 1;
            plan.cols = count;
        }
        else if (count <= maxCols && (count <= 7 || areaH < 155))
        {
            plan.rows = 1;
            plan.cols = count;
        }
        else if (count >= 8 && areaH >= 148 && (count + 1) / 2 <= maxCols)
        {
            plan.rows = 2;
            plan.cols = (count + 1) / 2;
        }
        else
        {
            plan.rows = std::max (1, (count + maxCols - 1) / maxCols);
            plan.cols = std::min (maxCols, (count + plan.rows - 1) / plan.rows);
        }

        plan.cols = std::max (1, plan.cols);
        plan.rows = std::max (1, plan.rows);
        plan.cellW = std::max (1, areaW / plan.cols);
        plan.cellH = std::max (1, areaH / plan.rows);

        if (plan.cellH < 66)
        {
            plan.labelH = 12;
            plan.valueBoxH = 14;
            plan.padX = 2;
            plan.padY = 1;
        }
        else if (compact || plan.cellH < 82)
        {
            plan.labelH = 14;
            plan.valueBoxH = 16;
            plan.padX = 3;
            plan.padY = 2;
        }
        else
        {
            plan.labelH = 17;
            plan.valueBoxH = 19;
            plan.padX = 4;
            plan.padY = 2;
        }

        return plan;
    }

    inline int solveVisualStageHeight (int bodyW,
                                       int bodyH,
                                       int knobCount,
                                       int reservedBottomH,
                                       int preferredPct,
                                       int minStageH,
                                       int maxStageH,
                                       bool compact) noexcept
    {
        if (bodyW <= 0 || bodyH <= 0)
            return 0;

        const int knobRows = solveRotaryGrid (bodyW,
                                              std::max (1, bodyH - reservedBottomH),
                                              std::max (1, knobCount),
                                              compact).rows;
        const int minKnobsH = knobRows * (compact ? 76 : 88);
        const int availForStage = bodyH - reservedBottomH - minKnobsH - 8;
        if (availForStage < minStageH)
            return 0;

        const int target = (bodyH * preferredPct) / 100;
        return std::clamp (target, minStageH, std::min (maxStageH, availForStage));
    }
}
