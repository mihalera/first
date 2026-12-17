// =============================================================================
//  Multi-form-factor layout & design-token resolver (§7, §9.2-9.6).
//
//  Unifies desktop breakpoints and PhoneLayout.h handheld detection into one
//  explicit UiFormFactor enum, spacing/radius tokens, and touch-floor metrics.
//  Preserves phoneLayoutRenderOverride so desktop render harnesses test phone
//  portrait (390x844) and landscape (800x360, 915x412) headlessly.
// =============================================================================
#pragma once

namespace j37panel
{
    inline constexpr int phoneLayoutMaxWidth = 800;
    inline constexpr int phoneLandscapeMaxWidth = 1440;
    inline constexpr int phoneLandscapeMaxHeight = 720;

    constexpr bool usesPhoneLayout (int width, int height) noexcept
    {
        return width > 0 && height > 0
               && (width <= phoneLayoutMaxWidth
                   || (width <= phoneLandscapeMaxWidth
                       && height <= phoneLandscapeMaxHeight));
    }

#if defined (JUCE_ANDROID) || defined (JUCE_IOS)
    inline constexpr bool phoneLayoutPlatform = true;
#else
    inline constexpr bool phoneLayoutPlatform = false;
#endif

    // Render harness seam so desktop tests exercise phone portrait & landscape headlessly.
    inline bool phoneLayoutRenderOverride = false;

    inline bool usesPhoneLayoutOnThisPlatform (int width, int height) noexcept
    {
        return (phoneLayoutPlatform || phoneLayoutRenderOverride)
               && usesPhoneLayout (width, height);
    }

    constexpr bool isPhoneLandscape (int width, int height) noexcept
    {
        return width > height && height <= phoneLandscapeMaxHeight
               && width <= phoneLandscapeMaxWidth;
    }
}

namespace mibox::ui
{
    enum class UiFormFactor : int
    {
        desktopLarge = 0,    // >= 1440 x 1000
        desktopStandard = 1, // >= 1100 x 720
        desktopCompact = 2,  // floor down to 780 x 664
        phoneLandscape = 3,  // handheld (or override), w > h, h <= 720
        phonePortrait = 4    // handheld (or override), w <= 800, h >= w
    };

    struct SafeAreaInsets
    {
        int top = 0;
        int bottom = 0;
        int left = 0;
        int right = 0;
    };

    struct UiDesignTokens
    {
        // Spacing rhythm (4 px base)
        int spaceUnit = 4;
        int outerGap = 12;
        int cardGap = 8;

        // Concentric radii (10 -> 8 -> 6 px)
        int canvasRadius = 10;
        int cardRadius = 8;
        int pillRadius = 6;

        // Band heights & rail widths
        int topBarHeight = 52;
        int rackStripHeight = 84;
        int masterBarHeight = 56;
        int ioPanelWidth = 196;
        int landscapeChainRailWidth = 200;

        // Control & typography floors
        int gaugeSize = 56;
        int minTouchTarget = 28;
        float minCaptionPx = 10.0f;
        float minValuePx = 13.0f;
        int eqNodeHitRadius = 14;
    };

    inline UiFormFactor resolveFormFactor (int width, int height) noexcept
    {
        if (j37panel::usesPhoneLayoutOnThisPlatform (width, height))
        {
            return j37panel::isPhoneLandscape (width, height)
                       ? UiFormFactor::phoneLandscape
                       : UiFormFactor::phonePortrait;
        }

        if (width >= 1440 && height >= 1000)
            return UiFormFactor::desktopLarge;

        if (width >= 1100 && height >= 720)
            return UiFormFactor::desktopStandard;

        return UiFormFactor::desktopCompact;
    }

    constexpr bool isTouchFormFactor (UiFormFactor ff) noexcept
    {
        return ff == UiFormFactor::phonePortrait || ff == UiFormFactor::phoneLandscape;
    }

    constexpr UiDesignTokens tokensForFormFactor (UiFormFactor ff) noexcept
    {
        UiDesignTokens t {};
        switch (ff)
        {
            case UiFormFactor::desktopLarge:
                t.topBarHeight = 52;
                t.rackStripHeight = 98;
                t.masterBarHeight = 56;
                t.ioPanelWidth = 224;
                t.gaugeSize = 84;
                t.minTouchTarget = 28;
                t.minCaptionPx = 10.0f;
                t.minValuePx = 13.0f;
                t.eqNodeHitRadius = 14;
                break;

            case UiFormFactor::desktopStandard:
                t.topBarHeight = 50;
                t.rackStripHeight = 96;
                t.masterBarHeight = 56;
                t.ioPanelWidth = 204;
                t.gaugeSize = 64;
                t.minTouchTarget = 28;
                t.minCaptionPx = 10.0f;
                t.minValuePx = 13.0f;
                t.eqNodeHitRadius = 14;
                break;

            case UiFormFactor::desktopCompact:
                t.topBarHeight = 46;
                t.rackStripHeight = 74;
                t.masterBarHeight = 52;
                t.ioPanelWidth = 40; // collapses to rail + LEVELS overlay
                t.gaugeSize = 56;
                t.minTouchTarget = 28;
                t.minCaptionPx = 10.0f;
                t.minValuePx = 12.0f;
                t.eqNodeHitRadius = 14;
                break;

            case UiFormFactor::phoneLandscape:
                t.topBarHeight = 40;
                t.rackStripHeight = 0; // replaced by left vertical chain rail
                t.masterBarHeight = 44;
                t.ioPanelWidth = 0;    // opens as overlay sheet
                t.landscapeChainRailWidth = 200;
                t.gaugeSize = 48;
                t.minTouchTarget = 44;
                t.minCaptionPx = 11.0f;
                t.minValuePx = 14.0f;
                t.eqNodeHitRadius = 32;
                break;

            case UiFormFactor::phonePortrait:
                t.topBarHeight = 48;
                t.rackStripHeight = 0; // replaced by full-screen vertical Screen A
                t.masterBarHeight = 56;
                t.ioPanelWidth = 0;    // mini peak pill -> full-screen I/O sheet
                t.gaugeSize = 56;
                t.minTouchTarget = 48;
                t.minCaptionPx = 11.0f;
                t.minValuePx = 14.0f;
                t.eqNodeHitRadius = 32;
                break;
        }
        return t;
    }
}
