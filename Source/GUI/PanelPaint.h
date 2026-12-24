// =============================================================================
//  The panel's paint kit: five palettes, the drawing helpers that shape the
//  vintage furniture, and the two formatters the meters read.
//
//  Moved out of PluginEditor.cpp whole, prose and all, by matching its exact text
//  - so a typo would have failed the move rather than changed the panel. Several
//  things had to travel with it or change shape, and each is a fact about headers
//  rather than about painting:
//
//    * Every definition below is `inline`. In the .cpp these names were in an
//      anonymous namespace - one copy per translation unit, internal linkage -
//      and in a header that would leave `liveThemeChoice` a different object in
//      every one of them: the theme the look-and-feel sets would not be the one
//      the panel reads.
//    * `ThemeChoice` came out of J37LookAndFeel to sit beside the palettes that
//      select on it. A palette cannot be nested inside the class that paints with
//      it, and every caller was already reaching through the class to name it.
//    * `principleCount` and the melatonin_blur probe came with the kit: the nine
//      principles are the colours here before they are anything else, and the
//      paint routines are what use that module.
//
//  What the paint routines are HANDED - the panel's page table - is
//  Source/GUI/PanelTabs.h, a header of its own: nothing in either needs the other,
//  which is what made them two files instead of one.
// =============================================================================
//
//  The kit does not include JUCE itself: it names juce::Colour, juce::Graphics,
//  juce::Rectangle and juce::Font, which its includer has already declared. The
//  plugin's own module headers are the ones that do (see PluginEditor.h), which is
//  also what keeps this header free of the plugin's build settings.
// =============================================================================
#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>

// JUCE's module headers, the same modules the generated JuceHeader.h carried,
// narrowed to the ones this file uses. `using namespace juce` comes with them,
// which is what the unqualified names below relied on.
#if ! DONT_SET_USING_JUCE_NAMESPACE
using namespace juce;
#endif
#include "GUI/PanelAssets.h"
#include <array>
#include <cmath>
#include <cstddef>

// melatonin_blur (fetched by CPM in CMakeLists.txt). Fast shadow and gradient
// blurring for JUCE Components. Available to the paint routines below, which
// draw the panel's soft analog shading by hand today; the include is conditional
// so a build without the module on its include path still compiles.
#if __has_include(<melatonin_blur/melatonin_blur.h>)
#include <melatonin_blur/melatonin_blur.h>
#define J37_HAS_MELATONIN_BLUR 1
#else
#define J37_HAS_MELATONIN_BLUR 0
#endif

// The nine saturation principles, in the order the SOURCE knobs, the colours
// and the MIX page's bar all use them: tape, valve, pentode, triode,
// transistor, fold, glass, transformer, digital - the same order
// SaturationCore::setWeights takes them in. Declared once here, ABOVE
// everything that needs it, because three separate pieces of the panel count
// the same nine: the LookAndFeel, which
// paints a knob in its machine's colour and has to hold one pointer per
// principle; the editor's MixBar, whose strip is a fixed nine cells; and the
// nine SOURCE registrations themselves. One number, so none of the three can
// drift from the others.
inline constexpr int principleCount = 9;

namespace j37panel {
inline constexpr const char* uiFontFamily =
    "Inter, SF Pro Display, Bahnschrift, Segoe UI, Helvetica Neue, Roboto, Arial, sans-serif";

inline const juce::String& resolvedUiTypeface()
{
    static const juce::String chosen = []() -> juce::String
    {
        const auto installed = juce::Font::findAllTypefaceNames();
        constexpr const char* candidates[] = {
            "Inter",
            "SF Pro Display",
            "Bahnschrift",
            "Segoe UI Variable",
            "Segoe UI",
            "Helvetica Neue",
            "Roboto",
            "Arial"
        };
        for (const char* name : candidates)
            if (installed.contains (name, true))
                return name;
        return juce::Font::getDefaultSansSerifFontName();
    }();
    return chosen;
}

inline juce::Font panelFont (float height, int style = juce::Font::plain)
{
    return juce::Font (juce::FontOptions (resolvedUiTypeface(), height, style));
}

inline juce::Font numericFont (float height, int style = juce::Font::plain)
{
    return juce::Font (juce::FontOptions (resolvedUiTypeface(), height, style)
                           .withFeatureEnabled (juce::FontFeatureTag ("tnum")));
}

inline juce::Colour readableAccentInk (juce::Colour accent, bool darkTheme) noexcept
{
    return darkTheme ? accent.brighter (0.15f) : accent.darker (0.42f);
}

/** The front-panel choices, moved here from J37LookAndFeel.

    `user` is the sixth and it is a different kind of entry from the other five: they
    select a palette that is a constant in this file, and it selects `userPalette`
    below, which the USER THEME window edits while the panel is open. It sits in the
    same enum, in the same cycle and behind the same paletteForTheme() lookup on
    purpose - a user palette that needed a second code path through the theme would
    be a fifth theme wearing a sixth name.

    `whiteMonster` is the light panel that balances the set, and it sits BEFORE `user`
    because `user` is the last stop in the cycle by design: the four stock themes are
    the machine's own paints and USER is the one the user owns, so the cycle has to
    finish on the palette they edit rather than on a stock one after it.
*/
enum class ThemeChoice { ivory = 0, charcoal = 1, metal = 2, darkMetal = 3, whiteMonster = 4, user = 5 };

/** The name a theme is stored and printed by.

    These two live HERE, beside the enum, rather than in the preferences file that
    happens to persist the answer: a name is a property of the theme - it is the
    word the panel prints and the settings file keeps - so it belongs with the
    choices it names. Source/GUI/EditorPreferences.h calls them; nothing in this
    header reads a file, and nothing else needs to know how a theme is written
    down in order to ask what the theme is called.
*/
inline const char* themeChoiceName (ThemeChoice theme) noexcept
{
    switch (theme)
    {
        case ThemeChoice::charcoal:     return "CHARCOAL";
        case ThemeChoice::metal:        return "METAL";
        case ThemeChoice::darkMetal:    return "DARK METAL";
        case ThemeChoice::whiteMonster: return "WHITE MONSTER";
        case ThemeChoice::user:         return "USER";
        case ThemeChoice::ivory:
        default:                        return "IVORY";
    }
}

inline ThemeChoice themeChoiceFromName (const juce::String& name) noexcept
{
    // Nothing stored (a fresh install) and a name this build no longer knows (a theme
    // removed by a later version) mean the same thing: open on the default panel.
    for (const auto theme : {ThemeChoice::ivory,
                             ThemeChoice::charcoal,
                             ThemeChoice::metal,
                             ThemeChoice::darkMetal,
                             ThemeChoice::whiteMonster,
                             ThemeChoice::user})
    {
        if (name.equalsIgnoreCase (themeChoiceName (theme)))
            return theme;
    }

    return ThemeChoice::ivory;
}

// Symmetric decibel range shared by the input and output trims, matching the
// processor's parameter layout exactly.
inline constexpr double minStageDb = -32.0;
inline constexpr double maxStageDb = 32.0;

struct UiPalette {
    juce::Colour background;
    juce::Colour panel;
    juce::Colour raised;
    juce::Colour border;
    juce::Colour accent;
    juce::Colour text;
    juce::Colour secondary;
    juce::Colour knobFace;
    juce::Colour knobHighlight;
    juce::Colour knobEdge;
    juce::Colour readout;
    juce::Colour gaugeFace;
    juce::Colour gaugeInk;
    juce::Colour needle;
    juce::Colour status;
};

// NOTE: this struct is aggregate-initialised positionally below, so the field order here
// and the order of the colour literals in each palette must stay in step. `card` used to
// sit third and was never read, which meant every colour after it was one field adrift of
// its name; it has been removed and the literals below follow this order exactly.
// If you add a field, add it at the end and append its literal to both palettes.

inline const UiPalette ivoryPalette{
    juce::Colour::fromRGB(197, 184, 157), // background
    juce::Colour::fromRGB(222, 210, 187), // panel
    juce::Colour::fromRGB(231, 220, 197), // raised
    juce::Colour::fromRGB(111, 97, 73),   // border
    juce::Colour::fromRGB(122, 76, 26),   // accent (WCAG 2.2 AA >= 4.5:1 on panel)
    juce::Colour::fromRGB(45, 38, 29),    // text
    juce::Colour::fromRGB(98, 87, 68),    // secondary (WCAG 2.2 AA >= 4.5:1 on panel)
    juce::Colour::fromRGB(179, 162, 130), // knobFace
    juce::Colour::fromRGB(217, 203, 176), // knobHighlight
    juce::Colour::fromRGB(93, 78, 55),    // knobEdge
    juce::Colour::fromRGB(245, 238, 222), // readout
    juce::Colour::fromRGB(239, 229, 203), // gaugeFace
    juce::Colour::fromRGB(49, 43, 33),    // gaugeInk
    juce::Colour::fromRGB(132, 47, 37),   // needle
    juce::Colour::fromRGB(44, 92, 54)     // status (WCAG 2.2 AA >= 4.5:1 on panel)
};

inline const UiPalette charcoalPalette{
    juce::Colour::fromRGB(28, 25, 21),    // background
    juce::Colour::fromRGB(54, 46, 35),    // panel
    juce::Colour::fromRGB(84, 70, 50),    // raised
    juce::Colour::fromRGB(144, 117, 72),  // border
    juce::Colour::fromRGB(211, 166, 83),  // accent
    juce::Colour::fromRGB(244, 231, 204), // text
    juce::Colour::fromRGB(204, 188, 156), // secondary (WCAG 2.2 AA >= 4.5:1 on raised)
    juce::Colour::fromRGB(89, 72, 51),    // knobFace
    juce::Colour::fromRGB(126, 105, 73),  // knobHighlight
    juce::Colour::fromRGB(209, 172, 103), // knobEdge
    juce::Colour::fromRGB(35, 30, 24),    // readout
    juce::Colour::fromRGB(226, 210, 173), // gaugeFace
    juce::Colour::fromRGB(48, 39, 28),    // gaugeInk
    juce::Colour::fromRGB(235, 118, 98),  // needle (WCAG 2.2 AA >= 5.0:1 on dark charcoal)
    juce::Colour::fromRGB(122, 174, 128)  // status
};

// ------------------------------------------------------------------
//  The METAL theme: brushed steel rather than wood or paper. It remains
//  separate from the added DARK METAL palette below.
//
//  The palette is built around that: the chassis is a NEUTRAL grey rather
//  than a warm one, the accent is a cool cyan rather than gold or amber,
//  and the "metal" itself comes from the contrast between the raised
//  surfaces and the recesses rather than from a warm colour. Every colour
//  is deliberately desaturated - a metal panel gets its depth from its
//  lighting, not from its pigment - which is also what keeps the accent
//  reading as an indicator lamp rather than as a decoration.
//
//  Its dark palette feeds the same dark/light drawing paths as charcoal;
//  the exact colours are still selected by ThemeChoice.
// ------------------------------------------------------------------
//  The METAL palette evokes a rack unit: a graphite chassis, machined
//  aluminium lettering plates, a signal-green indicator lamp, and a pale
//  gauge face set into the dark panel.
inline const UiPalette metalPalette{
    juce::Colour::fromRGB(11, 15, 20),    // background - deep studio obsidian slate
    juce::Colour::fromRGB(20, 26, 35),    // panel - cool anodized dark slate
    juce::Colour::fromRGB(30, 39, 51),    // raised - machined studio card
    juce::Colour::fromRGB(88, 106, 128),  // border - crisp hairline slate edge (WCAG AA >= 3.2:1)
    juce::Colour::fromRGB(52, 211, 153),  // accent - studio emerald green
    juce::Colour::fromRGB(236, 242, 248), // text - crisp studio white
    juce::Colour::fromRGB(142, 158, 178), // secondary - cool slate label (WCAG AA >= 6.4:1)
    juce::Colour::fromRGB(26, 33, 44),    // knobFace
    juce::Colour::fromRGB(54, 66, 82),    // knobHighlight - satin sheen
    juce::Colour::fromRGB(168, 184, 202), // knobEdge - machined rim
    juce::Colour::fromRGB(13, 18, 24),    // readout - recessed dark well
    juce::Colour::fromRGB(214, 222, 232), // gaugeFace
    juce::Colour::fromRGB(22, 26, 32),    // gaugeInk
    juce::Colour::fromRGB(245, 158, 11),  // needle - studio amber
    juce::Colour::fromRGB(52, 211, 153)   // status - studio emerald
};

// A new dark theme, distinct from both the warm charcoal console and the
// cool graphite Metal rack panel. This uses deep indigo and restrained
// electric violet accents, while preserving high-contrast readable text.
inline const UiPalette darkMetalPalette{
    juce::Colour::fromRGB(17, 16, 25),    // background - midnight blue-black
    juce::Colour::fromRGB(34, 31, 48),    // panel - dark indigo
    juce::Colour::fromRGB(55, 49, 75),    // raised - violet slate
    juce::Colour::fromRGB(113, 97, 157),  // border
    juce::Colour::fromRGB(177, 133, 255), // accent - electric violet
    juce::Colour::fromRGB(242, 237, 255), // text
    juce::Colour::fromRGB(184, 174, 211), // secondary
    juce::Colour::fromRGB(49, 43, 69),    // knobFace
    juce::Colour::fromRGB(105, 91, 143),  // knobHighlight
    juce::Colour::fromRGB(199, 180, 244), // knobEdge
    juce::Colour::fromRGB(13, 12, 20),    // readout
    juce::Colour::fromRGB(216, 208, 239), // gaugeFace
    juce::Colour::fromRGB(29, 25, 40),    // gaugeInk
    juce::Colour::fromRGB(255, 125, 174), // needle - rose
    juce::Colour::fromRGB(163, 224, 191)  // status - mint
};

// ------------------------------------------------------------------
//  The WHITE MONSTER theme: the light panel that balances the set.
//
//  A stock theme, not a starting point - it IS in the THEME key's cycle and in
//  the front-panel group of the USER window's starting points. It exists because
//  the four themes before it are three darks and one light, and a light theme is
//  the one thing a person at a desk in a bright room reaches for; IVORY is warm
//  cream and vintage, so what was missing was a COOL, bright modern panel rather
//  than a second warm one.
//
//  Built the way its name reads: a near-white brushed chassis with machined grey
//  edges, and ONE saturated voice - an acid green indicator - the way the METAL
//  panel has its signal green. Every other colour is desaturated so that green is
//  the only thing that reads as a pigment, and the ink is near-black rather than
//  grey, because a light panel is judged on whether its lettering is READABLE.
//
//  It answers "light" to the dark-or-light question (its panel colour is 240 on
//  the perceived-brightness scale), so it draws with the ivory panel's texture
//  doses and meter ink - see the derivation in EditorTheme.cpp.
// ------------------------------------------------------------------
inline const UiPalette whiteMonsterPalette{
    juce::Colour::fromRGB(205, 209, 214), // background - the desk under the panel
    juce::Colour::fromRGB(238, 240, 243), // panel - white chassis
    juce::Colour::fromRGB(252, 253, 255), // raised - the bright white plate
    juce::Colour::fromRGB(128, 136, 145), // border - machined grey edge
    juce::Colour::fromRGB(14, 120, 42),   // accent - studio green tuned for WCAG 2.2 AA (>= 4.7:1)
    juce::Colour::fromRGB(28, 32, 37),    // text - near-black lettering
    juce::Colour::fromRGB(86, 94, 102),   // secondary (>= 5.5:1 on panel)
    juce::Colour::fromRGB(224, 228, 233), // knobFace
    juce::Colour::fromRGB(253, 254, 255), // knobHighlight - the white sheen
    juce::Colour::fromRGB(148, 156, 165), // knobEdge - machined ring
    juce::Colour::fromRGB(246, 248, 251), // readout - the pale window
    juce::Colour::fromRGB(252, 253, 255), // gaugeFace
    juce::Colour::fromRGB(38, 42, 47),    // gaugeInk
    juce::Colour::fromRGB(198, 44, 38),   // needle - a red the pale face cannot swallow
    juce::Colour::fromRGB(20, 120, 48)    // status - green family, WCAG 2.2 AA >= 4.7:1
};

// ------------------------------------------------------------------
//  Seven more starting points for the USER palette.
//
//  These are not front-panel themes and they are not in the THEME key's cycle:
//  they exist so that the colour window opens on a choice rather than on a
//  blank sheet. A user who wants "something like that" can take one of these
//  in one press and then move individual colours, which is the way people
//  actually pick a palette - broadly first, then by detail.
//
//  Each is a complete fifteen-colour palette built around one idea, and each
//  is a genuinely different room rather than the same grey at seven
//  brightnesses: OXBLOOD is a deep oxblood console with bone lettering,
//  BRASS is a warm brown-and-gold machine, TEAL is a cold dark instrument
//  with a mint lamp, SEPIA is paper and ink for people who want the panel to
//  look like a manual page, COBALT is a deep-blue console with an ice lamp,
//  PLUM is a purple machine with a magenta voice, and FOREST is a dark green
//  panel with a lime indicator. Twelve in all, so the band is three clean rows
//  of four.
// ------------------------------------------------------------------
inline const UiPalette oxbloodPalette{
    juce::Colour::fromRGB(26, 14, 16),    // background - oxblood black
    juce::Colour::fromRGB(58, 24, 27),    // panel - pressed wine
    juce::Colour::fromRGB(88, 38, 42),    // raised
    juce::Colour::fromRGB(152, 74, 72),   // border
    juce::Colour::fromRGB(226, 138, 96),  // accent - ember orange against the wine
    juce::Colour::fromRGB(246, 229, 219), // text - bone
    juce::Colour::fromRGB(196, 156, 148), // secondary
    juce::Colour::fromRGB(74, 32, 36),    // knobFace
    juce::Colour::fromRGB(122, 60, 62),   // knobHighlight
    juce::Colour::fromRGB(226, 178, 160), // knobEdge
    juce::Colour::fromRGB(15, 8, 9),      // readout
    juce::Colour::fromRGB(232, 214, 202), // gaugeFace
    juce::Colour::fromRGB(52, 22, 24),    // gaugeInk
    juce::Colour::fromRGB(255, 166, 112), // needle
    juce::Colour::fromRGB(150, 214, 168)  // status
};

inline const UiPalette brassPalette{
    juce::Colour::fromRGB(31, 26, 18),    // background - dark walnut
    juce::Colour::fromRGB(66, 55, 36),    // panel - old brass plate
    juce::Colour::fromRGB(96, 80, 52),    // raised
    juce::Colour::fromRGB(158, 129, 78),  // border
    juce::Colour::fromRGB(240, 196, 106), // accent - polished brass
    juce::Colour::fromRGB(247, 236, 210), // text
    juce::Colour::fromRGB(203, 184, 143), // secondary
    juce::Colour::fromRGB(80, 66, 44),    // knobFace
    juce::Colour::fromRGB(134, 112, 74),  // knobHighlight
    juce::Colour::fromRGB(228, 198, 138), // knobEdge
    juce::Colour::fromRGB(22, 18, 12),    // readout
    juce::Colour::fromRGB(238, 226, 197), // gaugeFace
    juce::Colour::fromRGB(52, 43, 28),    // gaugeInk
    juce::Colour::fromRGB(198, 74, 58),   // needle - a red the brass cannot swallow
    juce::Colour::fromRGB(126, 186, 132)  // status
};

inline const UiPalette tealPalette{
    juce::Colour::fromRGB(9, 24, 26),     // background - deep instrument teal
    juce::Colour::fromRGB(19, 47, 50),    // panel
    juce::Colour::fromRGB(31, 68, 71),    // raised
    juce::Colour::fromRGB(78, 132, 133),  // border
    juce::Colour::fromRGB(120, 236, 206), // accent - phosphor mint
    juce::Colour::fromRGB(226, 246, 243), // text
    juce::Colour::fromRGB(151, 190, 187), // secondary
    juce::Colour::fromRGB(26, 58, 61),    // knobFace
    juce::Colour::fromRGB(70, 116, 118),  // knobHighlight
    juce::Colour::fromRGB(168, 214, 208), // knobEdge
    juce::Colour::fromRGB(4, 13, 14),     // readout
    juce::Colour::fromRGB(198, 236, 231), // gaugeFace
    juce::Colour::fromRGB(16, 40, 42),    // gaugeInk
    juce::Colour::fromRGB(255, 138, 122), // needle - warm, so it reads against the mint
    juce::Colour::fromRGB(120, 236, 206)  // status
};

inline const UiPalette sepiaPalette{
    juce::Colour::fromRGB(206, 188, 152), // background - aged paper
    juce::Colour::fromRGB(226, 210, 176), // panel
    juce::Colour::fromRGB(238, 224, 194), // raised
    juce::Colour::fromRGB(122, 100, 68),  // border
    juce::Colour::fromRGB(146, 74, 40),   // accent - ox-gall ink stamp
    juce::Colour::fromRGB(46, 35, 22),    // text
    juce::Colour::fromRGB(112, 92, 64),   // secondary
    juce::Colour::fromRGB(196, 176, 138), // knobFace
    juce::Colour::fromRGB(230, 216, 186), // knobHighlight
    juce::Colour::fromRGB(104, 84, 56),   // knobEdge
    juce::Colour::fromRGB(248, 240, 222), // readout
    juce::Colour::fromRGB(240, 230, 204), // gaugeFace
    juce::Colour::fromRGB(52, 40, 26),    // gaugeInk
    juce::Colour::fromRGB(138, 44, 30),   // needle
    juce::Colour::fromRGB(74, 116, 78)    // status
};

inline const UiPalette cobaltPalette{
    juce::Colour::fromRGB(8, 16, 34),     // background - deep navy
    juce::Colour::fromRGB(18, 34, 62),    // panel - blue console
    juce::Colour::fromRGB(30, 52, 88),    // raised
    juce::Colour::fromRGB(66, 98, 146),   // border
    juce::Colour::fromRGB(106, 178, 255), // accent - ice blue
    juce::Colour::fromRGB(226, 236, 250), // text
    juce::Colour::fromRGB(150, 172, 204), // secondary
    juce::Colour::fromRGB(26, 46, 78),    // knobFace
    juce::Colour::fromRGB(62, 96, 146),   // knobHighlight
    juce::Colour::fromRGB(156, 186, 224), // knobEdge
    juce::Colour::fromRGB(5, 10, 22),     // readout
    juce::Colour::fromRGB(206, 222, 244), // gaugeFace
    juce::Colour::fromRGB(16, 30, 54),    // gaugeInk
    juce::Colour::fromRGB(255, 138, 96),  // needle - warm, to read against the blue
    juce::Colour::fromRGB(120, 220, 170)  // status
};

inline const UiPalette plumPalette{
    juce::Colour::fromRGB(22, 12, 26),    // background - deep aubergine
    juce::Colour::fromRGB(42, 24, 50),    // panel - purple console
    juce::Colour::fromRGB(64, 38, 74),    // raised
    juce::Colour::fromRGB(108, 70, 120),  // border
    juce::Colour::fromRGB(226, 120, 255), // accent - magenta
    juce::Colour::fromRGB(244, 232, 250), // text
    juce::Colour::fromRGB(190, 164, 206), // secondary
    juce::Colour::fromRGB(54, 32, 64),    // knobFace
    juce::Colour::fromRGB(96, 62, 110),   // knobHighlight
    juce::Colour::fromRGB(200, 168, 214), // knobEdge
    juce::Colour::fromRGB(12, 6, 15),     // readout
    juce::Colour::fromRGB(226, 212, 234), // gaugeFace
    juce::Colour::fromRGB(38, 22, 46),    // gaugeInk
    juce::Colour::fromRGB(255, 150, 110), // needle
    juce::Colour::fromRGB(150, 220, 180)  // status
};

inline const UiPalette forestPalette{
    juce::Colour::fromRGB(12, 22, 16),    // background - deep green
    juce::Colour::fromRGB(24, 44, 32),    // panel - forest console
    juce::Colour::fromRGB(38, 66, 48),    // raised
    juce::Colour::fromRGB(78, 110, 84),   // border
    juce::Colour::fromRGB(150, 224, 96),  // accent - lime
    juce::Colour::fromRGB(232, 244, 232), // text
    juce::Colour::fromRGB(164, 192, 166), // secondary
    juce::Colour::fromRGB(32, 56, 40),    // knobFace
    juce::Colour::fromRGB(66, 102, 74),   // knobHighlight
    juce::Colour::fromRGB(170, 204, 172), // knobEdge
    juce::Colour::fromRGB(6, 12, 9),      // readout
    juce::Colour::fromRGB(214, 234, 214), // gaugeFace
    juce::Colour::fromRGB(22, 40, 28),    // gaugeInk
    juce::Colour::fromRGB(236, 110, 84),  // needle
    juce::Colour::fromRGB(150, 224, 96)   // status
};

/** One named starting point for the USER palette.

    A starting point is the whole look, so it carries the surface as well as the
    colours: a preset that only re-inked the panel would leave a brass palette on
    the charcoal bakelite surface it was on. `background` names an entry of
    j37panel::assets::backgroundChoices (Source/GUI/PanelAssets.h) and is applied
    through the same callback a backdrop key uses.
*/
struct UiPalettePreset
{
    const char *name;
    const UiPalette *palette;
    const char *background;
};

// The order is the order the keys are drawn in: the five front-panel themes
// first, because a user who likes the panel they are on wants its palette, then
// the seven rooms of their own. Twelve keys, so the band is three rows of four.
inline constexpr UiPalettePreset userThemePresets[] = {
    { "DARK METAL",   &darkMetalPalette,     "DARK METAL" },
    { "METAL",        &metalPalette,        "METAL" },
    { "CHARCOAL",     &charcoalPalette,     "CHARCOAL" },
    { "IVORY",        &ivoryPalette,        "IVORY" },
    //  WHITE MONSTER has a palette but no material tile of its own: the atlas stops
    //  at four stock surfaces, so its key takes the generic chassis texture rather
    //  than claiming a tile index that belongs to another theme.
    { "WHITE MONSTER", &whiteMonsterPalette, "PANEL" },
    { "OXBLOOD",      &oxbloodPalette,      "DARK METAL" },
    { "BRASS",        &brassPalette,        "METAL" },
    { "TEAL",         &tealPalette,         "DARK METAL" },
    { "SEPIA",        &sepiaPalette,        "IVORY" },
    { "COBALT",       &cobaltPalette,       "DARK METAL" },
    { "PLUM",         &plumPalette,         "DARK METAL" },
    { "FOREST",       &forestPalette,       "DARK METAL" },
};

inline constexpr int userThemePresetCount =
    static_cast<int> (sizeof (userThemePresets) / sizeof (userThemePresets[0]));

// ------------------------------------------------------------------
//  The USER palette: the one palette that is DATA rather than a constant.
//
//  `userThemeSeed` is what RESET restores and what the first session of the
//  USER theme starts from - DARK METAL, because that is the palette a user who
//  opens a colour editor has already chosen to look at, and because seeding from
//  ivory would make the first edit a jump into the dark.
//
//  `userPalette` is mutable and global for the same reason `liveThemeChoice` is:
//  the paint routines under Source/GUI/ ask paletteFor() for the active palette,
//  and a palette carried on the editor could not answer them. Nothing on the
//  audio thread reads either - the panel is painted on the message thread, and
//  the editor's own copy is what the window edits.
//
//  It is not saved to the session, a preset or a state file: a front-panel colour
//  is a property of the person at the desk, not of the take, so a session must not
//  carry it to another machine and a preset must not be able to change it. It IS
//  remembered, though - for the person, in the machine-wide preferences file the
//  renderer and the folders live in (Source/GUI/EditorPreferences.h) - because a
//  host destroys and re-creates an editor whenever its window closes, and a desk
//  left on USER has to come back on USER and on the colours it was left on rather
//  than on the seed. The theme button's own choice is remembered the same way.
// ------------------------------------------------------------------
inline const UiPalette userThemeSeed = darkMetalPalette;
inline UiPalette userPalette = userThemeSeed;

// The live choice, kept in step with the editor's by applyTheme(). It lives
// in the anonymous namespace beside the palettes so both lookups share it.
inline j37panel::ThemeChoice liveThemeChoice = j37panel::ThemeChoice::ivory;

//  The five-theme lookup. `paletteFor(bool)` below is kept for existing
//  paint calls; this is the one place each theme selects its palette.
// The parameter is j37panel::ThemeChoice itself: a second, local enum
// with the same enumerators compiled on its own and then could not accept
// the look-and-feel's member (two distinct types), which is what broke
// drawToggleButton. One enum, declared once in the header.
//
// This one is DEFINED FIRST, and the order is load-bearing: both of these
// are free functions in the anonymous namespace, so each may only use what
// is declared above it. Written the other way round, paletteFor could not
// see the lookup or the live choice, and the failure reads as if the
// functions did not exist at all.
inline const UiPalette &paletteForTheme(j37panel::ThemeChoice theme) {
    switch (theme) {
    case j37panel::ThemeChoice::user:
        return userPalette;
    case j37panel::ThemeChoice::whiteMonster:
        return whiteMonsterPalette;
    case j37panel::ThemeChoice::darkMetal:
        return darkMetalPalette;
    case j37panel::ThemeChoice::metal:
        return metalPalette;
    case j37panel::ThemeChoice::charcoal:
        return charcoalPalette;
    case j37panel::ThemeChoice::ivory:
    default:
        return ivoryPalette;
    }
}

// The bool overload remains the funnel for legacy draw helpers. The live theme
// enum selects the exact palette; this flag is retained for source compatibility.
//
// No `const` on this one: it is a free function, not a member, and a cv-
// qualifier on a non-member function is a hard error ("cannot have
// cv-qualifier") rather than something to be ignored.
inline const UiPalette &paletteFor(bool darkTheme) noexcept {
    const auto theme = liveThemeChoice;
    juce::ignoreUnused(darkTheme);
    return paletteForTheme(theme);
}

// -----------------------------------------------------------------------
//  The nine principles, each with its own colour.
//
//  The SOURCE knobs replaced one sweep and one spread with nine NAMED
//  machines, and a row of nine identical knobs reads as nine copies of
//  one control. A hue per principle fixes that for the price of a table: the
//  arc, the tracer and the MIX page's bar all speak it, so the colour IS
//  the name - the user learns "coral is the valve" once, and the nine
//  knobs stop being nine strangers.
//
//  The hues are spread around the wheel but held to one family: warm brass
//  and coral for the two machines that are mostly about heat, cool teal and
//  violet for the two that are about a surface and a groove, the rest as the
//  mid-tones between them. Each is desaturated enough to sit on charcoal or
//  metal without glowing and dark enough to read on ivory, so the same
//  nine colours work on all three themes - the dark ones get a small lift
//  and the light one a small sink, because one pigment needs opposite
//  treatment on opposite grounds.
// -----------------------------------------------------------------------
inline juce::Colour principleColour(int principle, bool darkTheme) noexcept {
    static constexpr juce::uint32 hues[principleCount]{
        0xffe0a53c, // TAPE        - brass
        0xffe0603f, // VALVE       - hot coral
        0xffe08a3c, // PENTODE     - amber
        0xffd9527f, // TRIODE      - rose
        0xff3fae9e, // TRANSISTOR  - teal
        0xff8a74e0, // FOLD        - violet
        0xffbfd0d8, // GLASS       - pale steel
        0xffa8b84a, // TRANSFORMER - olive
        0xff3f9fe0  // DIGITAL     - blue
    };

    const auto base = juce::Colour(hues[juce::jlimit(0, principleCount - 1, principle)]);
    return darkTheme ? base.brighter(0.16f) : base.darker(0.08f);
}

// The parameter ids the nine SOURCE knobs bind to, in principleColour's
// order. The MIX page's bar reads them in this order too, so a re-order
// here moves a colour with its machine rather than orphaning one.
inline constexpr std::array<const char *, principleCount> principleParameterIds{
    "drive",        "sat_valve_drive",   "sat_pentode_drive", "sat_triode_drive",
    "sat_transistor_drive", "sat_fold_drive", "sat_glass_drive", "sat_transformer_drive",
    "sat_digital_drive"};

/** The principle index of a parameter id, or -1 if it is not one of the
    nine SOURCE knobs. Used once, where the sliders are built, to stamp the
    index onto each of them as a component property. */
inline int principleOf(const juce::String &id) noexcept {
    for (int p = 0; p < principleCount; ++p)
        if (id == principleParameterIds[static_cast<std::size_t>(p)])
            return p;

    return -1;
}

// Shading for the cylindrical switch bodies (drawToggleButton, both look
// and feels). The switch is a cylinder lying along its own length, lit
// from above: a point on the projected face has its surface normal tilted
// by the cross-section angle a, so the light it catches is cos(a) - the
// brightness peaks just ABOVE the centreline (where the curvature faces
// the lamp), falls to the rim on top, and dies into shadow underneath.
// That profile is painted twice: once as the barrel's gradient, once as a
// thin specular line riding the same falloff - which is what turns a
// filled shape into something that reads as machined metal.
inline void fillCylinderBarrel(juce::Graphics &g,
                               const juce::Rectangle<float> &barrel,
                               juce::Colour face,
                               juce::Colour edge,
                               float lean = 0.0f) {
    if (barrel.getWidth() < 2.0f || barrel.getHeight() < 2.0f)
        return;

    // The barrel: cosine shading down the height, one-sided because the
    // light sits above the machine. The silhouette is the full capsule
    // (radius = half the height), which IS the cylinder's projection.
    juce::ColourGradient shading(edge, barrel.getCentreX(), barrel.getY(), edge.darker(0.35f),
                                 barrel.getCentreX(), barrel.getBottom(), false);
    shading.addColour(0.30, face.brighter(0.30f));
    shading.addColour(0.62, face);
    g.setGradientFill(shading);
    g.fillRoundedRectangle(barrel, barrel.getHeight() * 0.5f);

    // The specular: a thin bright line along the barrel's length, riding
    // above the centreline. It is the single strongest cue that the
    // surface is curved rather than flat. `lean` slides it along the
    // barrel's length, which is what the camera's angle asks for: a
    // control the viewer is looking at from its left catches its lamp
    // nearer the middle, and one seen from its right nearer the far end.
    const auto streak =
        juce::Rectangle<float>(barrel.getX() + barrel.getWidth() * (0.06f + 0.10f * lean),
                               barrel.getY() + barrel.getHeight() * 0.12f,
                               barrel.getWidth() * (0.88f - 0.20f * std::abs(lean)),
                               juce::jmin(barrel.getHeight() * 0.16f, 3.5f));
    juce::ColourGradient specular(face.brighter(0.60f).withAlpha(0.65f), streak.getX(),
                                  streak.getY(), face.brighter(0.60f).withAlpha(0.0f),
                                  streak.getX(), streak.getBottom(), false);
    g.setGradientFill(specular);
    g.fillRoundedRectangle(streak, streak.getHeight() * 0.5f);
}

// -----------------------------------------------------------------------
//  A cap lit by the panel's one lamp.
//
//  Radial shading on its own is what makes a knob read as a PRINTED DISC.
//  The falloff says "round", but the TERMINATOR - the band where the surface
//  turns away from the light and stops catching it - is missing, and without
//  that band the eye has no second edge to read and the form goes flat. So
//  this fills the same ellipse in four terms a photograph of a machined part
//  would show, each doing something a radial gradient cannot:
//
//    body       radial, centred ABOVE AND LEFT of the cap's middle, because
//               that is where the lamp is; a gradient centred on the cap
//               itself lights it evenly and reads as paint
//    terminator LINEAR across the cap, falling into shadow down and right.
//               A linear gradient filled into an ellipse is clipped BY the
//               ellipse, so the two models combine with no mask and no
//               second path - the whole trick is one fill call
//    specular   a hard bright core inside a soft one, where the dome faces
//               the lamp square on. The soft blob alone is a smudge; the
//               core inside it is the reflection of the light source
//    bounce     the light the panel throws back up into the cap's underside.
//               This is the term that sells a part as SOLID rather than as
//               a circle: a shadow side that dies to pure black is the
//               single most common reason a rendered knob looks drawn
//
//  `gloss` scales the three lighting terms and nothing else, so a hovered
//  knob gets the same shading brighter rather than a second drawing path.
// -----------------------------------------------------------------------
inline void fillLitDome(juce::Graphics &g,
                        juce::Point<float> centre,
                        float radius,
                        juce::Colour body,
                        juce::Colour highlight,
                        juce::Colour shadow,
                        float gloss = 1.0f) {
    if (radius < 0.75f)
        return;

    juce::ColourGradient dome(highlight, centre.x - radius * 0.32f, centre.y - radius * 0.38f,
                              shadow, centre.x + radius * 0.86f, centre.y + radius * 0.86f, true);
    dome.addColour(0.34f, body.brighter(0.10f));
    dome.addColour(0.70f, body);
    dome.addColour(0.94f, body.darker(0.20f));
    g.setGradientFill(dome);
    g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);

    // The terminator: transparent across the lit half, then two darkening
    // stops down the shadow half. Two rather than one, because a single
    // ramp reads as a vignette painted on the cap and a two-stage ramp
    // reads as the curve of a surface.
    juce::ColourGradient turn(juce::Colours::transparentBlack, centre.x - radius * 0.85f,
                              centre.y - radius * 0.85f, shadow.withAlpha(0.46f * gloss),
                              centre.x + radius * 0.95f, centre.y + radius * 0.95f, false);
    turn.addColour(0.48f, juce::Colours::transparentBlack);
    turn.addColour(0.74f, shadow.withAlpha(0.14f * gloss));
    g.setGradientFill(turn);
    g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);

    // The specular core.
    const auto hotRadius = juce::jmax(0.6f, radius * 0.28f);
    const auto hotX = centre.x - radius * 0.38f;
    const auto hotY = centre.y - radius * 0.44f;
    juce::ColourGradient spec(highlight.withAlpha(0.50f * gloss), hotX, hotY,
                              highlight.withAlpha(0.0f), hotX + hotRadius, hotY + hotRadius, true);
    g.setGradientFill(spec);
    g.fillEllipse(hotX - hotRadius, hotY - hotRadius, hotRadius * 2.0f, hotRadius * 2.0f);

    // The bounce, low and to the right - the one term that must NOT sit
    // where the light does, or it stops reading as reflected light and
    // starts reading as a second highlight.
    const auto bounceRadius = juce::jmax(0.6f, radius * 0.54f);
    const auto bounceX = centre.x + radius * 0.34f;
    const auto bounceY = centre.y + radius * 0.44f;
    juce::ColourGradient bounce(highlight.withAlpha(0.20f * gloss), bounceX, bounceY,
                                highlight.withAlpha(0.0f), bounceX - bounceRadius,
                                bounceY - bounceRadius, true);
    g.setGradientFill(bounce);
    g.fillEllipse(bounceX - bounceRadius, bounceY - bounceRadius, bounceRadius * 2.0f,
                  bounceRadius * 2.0f);
}

inline juce::String formatDb(float value) {
    // Round to one decimal BEFORE formatting, so a value like -0.04 (which is just
    // the meter's jitter floor) prints as "0.0 dB" instead of the crooked-looking
    // "-0.0 dB".
    const auto rounded = std::round(value * 10.0f) * 0.1f + 0.0f;
    return juce::String(rounded, 1) + " dB";
}

// Returns the largest font up to `maxHeight` at which `text` still fits inside
// `availableWidth`. Captions in a switch or a fixed-width label are laid out in
// code, not by a layout engine, so a caption that grows (or a host that swaps in
// a wider default font) silently truncates or ellipsises - and a truncated
// caption is what made the rocker switches look broken. Measuring the string
// against the space it actually has keeps the text whole instead.
inline juce::Font shrinkingFont(const juce::String &text,
                                float maxHeight,
                                int fontStyle,
                                float availableWidth) {
    const auto makeFont = [fontStyle](float height) { return panelFont (height, fontStyle); };

    if (availableWidth <= 0.0f || text.isEmpty())
        return makeFont(maxHeight);

    auto font = makeFont(maxHeight);

    // A safety margin for side bearing. A flat 1 px was not enough: on the narrow
    // workflow buttons (SAVE / DEL / UNDO / REDO, 38-44 px wide) a caption measured
    // as "just fitting" and then still came out as "SA..." / "D..." / "UN...",
    // because the real rendered string is a little wider than the arrangement
    // reports. The margin is now a share of the available width with a 3 px floor.
    const auto available =
        juce::jmax(1.0f, availableWidth - juce::jmax(3.0f, availableWidth * 0.08f));
    const auto measured = juce::GlyphArrangement::getStringWidth(font, text);

    if (measured > available) {
        // Scale once by the measured ratio rather than stepping down in fixed
        // decrements: one measurement, and the result is the exact size that
        // just fits instead of the next coarser size down.
        const auto ratio = available / measured;
        const auto scaled = maxHeight * juce::jlimit(0.55f, 1.0f, ratio);
        font = makeFont(scaled);
    }

    return font;
}

// A screw head, countersunk into the plate. It used to be a dot with a
// diagonal through it, and a dot with a line through it reads as a HOLE -
// which is the opposite of what a screw is. This is four terms: the dark
// countersink the head sits down in, the head lit from the same up-and-left
// as every other surface here, the rim pair that closes it into a cylinder,
// and a cross whose flutes each carry a lit lip, because a groove with a lit
// lip has depth and a groove painted flat does not.
inline void drawScrew(juce::Graphics &g, float x, float y, const UiPalette &palette) {
    // The hand-drawn screw is the fallback; when the hardware_details atlas is
    // present, its first tile (hardware.screw) is the same head at higher
    // fidelity. Tinted by the panel's metal so it follows the theme.
    const auto &atlas = j37panel::assets::cachedImage("hardware_details_png");
    if (atlas.isValid() && atlas.getWidth() >= 64 && atlas.getHeight() >= 64)
    {
        g.setColour(palette.knobEdge);
        g.drawImage(atlas, juce::roundToInt(x - 4.0f), juce::roundToInt(y - 4.0f), 8, 8,
                    0, 0, 64, 64, true);
        return;
    }

    const auto r = 3.2f;
    const auto reach = r * 0.66f;

    g.setColour(juce::Colours::black.withAlpha(0.26f));
    g.fillEllipse(x - r - 1.1f, y - r - 1.1f, (r + 1.1f) * 2.0f, (r + 1.1f) * 2.0f);

    juce::ColourGradient head(palette.panel.brighter(0.32f), x, y - r, palette.panel.darker(0.48f),
                              x, y + r, false);
    head.addColour(0.42f, palette.panel);
    g.setGradientFill(head);
    g.fillEllipse(x - r, y - r, r * 2.0f, r * 2.0f);

    g.setColour(palette.border.withAlpha(0.50f));
    g.drawLine(x - reach, y - r + 0.5f, x + reach, y - r + 0.5f, 0.8f);
    g.setColour(palette.panel.darker(0.55f).withAlpha(0.70f));
    g.drawLine(x - reach, y + r - 0.5f, x + reach, y + r - 0.5f, 0.8f);

    g.setColour(palette.panel.darker(0.62f).withAlpha(0.90f));
    g.drawLine(x - reach, y - reach, x + reach, y + reach, 1.2f);
    g.drawLine(x - reach, y + reach, x + reach, y - reach, 1.2f);
    g.setColour(palette.panel.brighter(0.40f).withAlpha(0.45f));
    g.drawLine(x - reach, y - reach - 0.9f, x + reach, y + reach - 0.9f, 0.7f);
}

/** The colour at the TOP of every panel's face gradient.

    A panel is not a flat `palette.panel`: its face runs from
    `panel.brighter(0.10f)` under the lamp down to `panel.darker(0.10f)` at the
    foot, and anything that has to match a panel without being painted by
    drawPanel() - the deck's 3D transport window is the one such surface - has to
    start from that same colour. It used to take the flat `palette.panel` and sat
    about twenty levels darker than the plate it was set into, which read as a
    black inset in the dark themes.
*/
inline juce::Colour panelFaceTop (const UiPalette &palette) noexcept {
    return palette.panel.brighter (0.10f);
}

inline void drawPanel(juce::Graphics &g,
                      juce::Rectangle<int> area,
                      const UiPalette &palette,
                      float cornerSize) {
    const auto rect = area.toFloat();

    // Skip a panel the clip cannot reach. Without this every repaint rebuilds
    // all five gradients and re-fills all five panels however small the dirty
    // rectangle was, because the geometry and the gradient setup are paid for
    // whether or not the rasteriser then clips the result away. That fixed cost
    // per repaint is what the panel's 30 Hz desktop animation pays, and attaching a
    // context makes every one of those repaints a render of this component.
    if (!rect.intersects(g.getClipBounds().toFloat()))
        return;

    // ------------------------------------------------------------------
    //  Drop shadow. The light source is up-and-left, consistently with the
    //  knob highlights and the screw slots, so the shadow falls down-and-
    //  right.
    //
    //  melatonin_blur draws this as one real Gaussian-ish shadow rather than a
    //  stack of three flat rounded rectangles, which is what makes the panel
    //  read as sitting ABOVE the chassis instead of being outlined on it. The
    //  library caches the blurred mask against its path and radius, so the
    //  cost is one blur the first time and a blit on every frame after - which
    //  is why it is affordable on desktop's 30 Hz repaint. The compact Android
    //  panel uses this at 60 Hz. Without the
    //  module the hand-drawn approximation below is unchanged.
    // ------------------------------------------------------------------
#if J37_HAS_MELATONIN_BLUR
    {
        // Same API the knob halo uses: setters, then render against a Path. A
        // rounded rectangle is built as a path so the proven render(g, Path)
        // overload is the one called, and the shadow is cached against it.
        melatonin::DropShadow panelShadow;
        panelShadow.setColor(juce::Colours::black.withAlpha(0.30f));
        panelShadow.setRadius(cornerSize + 2.0f);

        juce::Path panelPath;
        panelPath.addRoundedRectangle(rect.getX(), rect.getY(), rect.getWidth(), rect.getHeight(),
                                      cornerSize);
        panelShadow.render(g, panelPath);
    }
#else
    for (int layer = 3; layer >= 1; --layer) {
        // Shadows fall DOWN only. A previous pass biased the offset upward
        // (spread * 0.6 on x with spread on y was fine, but callers placed
        // captions flush with panel bottoms), so the layer stack printed as a
        // displaced halo AROUND text sitting near the edge - the "shifted
        // shadow" the panel showed under labels. Small, strictly downward,
        // tight alpha: a suggestion of depth, never a second object.
        const auto spread = static_cast<float>(layer) * 1.2f;
        g.setColour(juce::Colours::black.withAlpha(0.035f));
        g.fillRoundedRectangle(rect.translated(0.0f, spread).expanded(spread * 0.4f),
                               cornerSize + spread * 0.4f);
    }
#endif

    // The face: a subtle vertical gradient, brighter at the top because that
    // is where the light lands.
    juce::ColourGradient fill(panelFaceTop (palette), rect.getX(), rect.getY(),
                              palette.panel.darker(0.10f), rect.getX(), rect.getBottom(), false);
    g.setGradientFill(fill);
    g.fillRoundedRectangle(rect, cornerSize);

    // The corner sheen. The lamp is up and LEFT, so the face is brightest at
    // its top-left corner and falls away to the bottom-right; the vertical
    // gradient above only says "top", so this one term is what stops a panel
    // reading as a flat sheet of colour. It is one translucent ellipse clipped
    // to the panel's own rounded shape, drawn after the fill and before the
    // edges, so the sheen sits UNDER the lip rather than on it. (saveState /
    // restoreState are the pair JUCE 9's removed GraphicsStateSaver wrapped.)
    g.saveState();
    g.reduceClipRegion(rect.toNearestInt());
    g.setColour(palette.panel.brighter(0.18f).withAlpha(0.16f));
    g.fillEllipse(rect.getX() - rect.getWidth() * 0.35f, rect.getY() - rect.getHeight() * 0.85f,
                  rect.getWidth() * 1.7f, rect.getHeight() * 1.5f);
    g.restoreState();

    // The top-edge highlight: one pixel, inset past the corners so it does not
    // fight the rounded edge. This is what makes the panel read as RAISED.
    g.setColour(palette.panel.brighter(0.30f).withAlpha(0.55f));
    g.drawLine(rect.getX() + cornerSize, rect.getY() + 0.5f, rect.getRight() - cornerSize,
               rect.getY() + 0.5f, 1.0f);

    // ...and its partner on the LEFT edge, dimmer and running only the upper
    // two thirds: the same lamp catches both, and a panel lit only from above
    // looks like a printed card rather than a milled plate.
    g.setColour(palette.panel.brighter(0.26f).withAlpha(0.34f));
    g.drawLine(rect.getX() + 0.5f, rect.getY() + cornerSize, rect.getX() + 0.5f,
               rect.getY() + rect.getHeight() * 0.68f, 1.0f);

    // The occlusion along the bottom inside edge: the panel is proud of the
    // chassis, so its own lower lip casts a short shadow onto its own face.
    // Three one-pixel lines at falling alpha, because a single hard line at
    // this weight reads as a border rather than as shade.
    for (int line = 0; line < 3; ++line) {
        g.setColour(juce::Colours::black.withAlpha(0.05f - 0.014f * static_cast<float>(line)));
        g.drawLine(rect.getX() + cornerSize,
                   rect.getBottom() - 1.5f - static_cast<float>(line) * 1.2f,
                   rect.getRight() - cornerSize,
                   rect.getBottom() - 1.5f - static_cast<float>(line) * 1.2f, 1.0f);
    }

    // The outline, and an inner seam. The seam is darker than the face rather
    // than lighter - it is the shadow the panel casts on the chassis, so it
    // belongs on the inside of the border.
    g.setColour(palette.border);
    g.drawRoundedRectangle(rect.reduced(0.5f), cornerSize, 1.0f);
    g.setColour(palette.panel.darker(0.35f).withAlpha(0.7f));
    g.drawRoundedRectangle(rect.reduced(3.0f), juce::jmax(1.0f, cornerSize - 2.0f), 0.7f);
}

/** True area-integrated (box-filter) RGBA downscaler with message-thread caching.
    Eliminates bilinear pixel-skipping and rim shimmer when JUCE's software or
    OpenGL 2D renderer scales down high-resolution artwork (such as the twin-reel
    deck hero, 3D dice icon, or studio backdrop) at any DPI scale factor. */
inline void drawSmoothImage(juce::Graphics& g,
                            const juce::Image& src,
                            juce::Rectangle<float> dest,
                            juce::RectanglePlacement placement) {
    if (!src.isValid() || src.getWidth() <= 0 || src.getHeight() <= 0
        || dest.getWidth() <= 0.5f || dest.getHeight() <= 0.5f)
        return;

    const float srcW = static_cast<float>(src.getWidth());
    const float srcH = static_cast<float>(src.getHeight());
    const auto transform = placement.getTransformToFit(
        juce::Rectangle<float>(0.0f, 0.0f, srcW, srcH), dest);
    const auto fitted = juce::Rectangle<float>(0.0f, 0.0f, srcW, srcH).transformedBy(transform);

    const float physScale = juce::jlimit(
        1.0f, 3.0f, static_cast<float>(g.getInternalContext().getPhysicalPixelScaleFactor()));
    const int targetW = juce::jlimit(4, 2560, juce::roundToInt(fitted.getWidth() * physScale));
    const int targetH = juce::jlimit(4, 1600, juce::roundToInt(fitted.getHeight() * physScale));

    // Only build an area-averaged mip when actually downscaling beyond bilinear's Nyquist limit
    if (src.getWidth() <= juce::roundToInt(static_cast<float>(targetW) * 1.08f)
        && src.getHeight() <= juce::roundToInt(static_cast<float>(targetH) * 1.08f)) {
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImage(src, dest, placement, false);
        return;
    }

    struct MipEntry {
        const void* srcTag = nullptr;
        int srcW = 0;
        int srcH = 0;
        int dstW = 0;
        int dstH = 0;
        juce::Image mip;
    };

    const void* tag = src.getPixelData().get();
    static std::vector<MipEntry> mipCache;
    for (const auto& entry : mipCache) {
        if (entry.srcTag == tag && entry.srcW == src.getWidth() && entry.srcH == src.getHeight()
            && entry.dstW == targetW && entry.dstH == targetH) {
            g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
            g.drawImage(entry.mip, dest, placement, false);
            return;
        }
    }

    // Exact area-integral premultiplied RGBA box filter over every contributing source pixel
    juce::Image mip(juce::Image::ARGB, targetW, targetH, true);
    const juce::Image::BitmapData srcData(src, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData dstData(mip, juce::Image::BitmapData::writeOnly);

    const float scaleX = srcW / static_cast<float>(targetW);
    const float scaleY = srcH / static_cast<float>(targetH);
    const int maxSx = src.getWidth() - 1;
    const int maxSy = src.getHeight() - 1;

    for (int dy = 0; dy < targetH; ++dy) {
        const float fy0 = static_cast<float>(dy) * scaleY;
        const float fy1 = static_cast<float>(dy + 1) * scaleY;
        const int sy0 = juce::jlimit(0, maxSy, static_cast<int>(std::floor(fy0)));
        const int sy1 = juce::jlimit(0, maxSy, static_cast<int>(std::ceil(fy1)) - 1);

        for (int dx = 0; dx < targetW; ++dx) {
            const float fx0 = static_cast<float>(dx) * scaleX;
            const float fx1 = static_cast<float>(dx + 1) * scaleX;
            const int sx0 = juce::jlimit(0, maxSx, static_cast<int>(std::floor(fx0)));
            const int sx1 = juce::jlimit(0, maxSx, static_cast<int>(std::ceil(fx1)) - 1);

            float rSum = 0.0f, gSum = 0.0f, bSum = 0.0f, aSum = 0.0f, wSum = 0.0f;
            for (int sy = sy0; sy <= sy1; ++sy) {
                const float wy = juce::jmin(fy1, static_cast<float>(sy + 1))
                                 - juce::jmax(fy0, static_cast<float>(sy));
                if (wy <= 0.0f)
                    continue;
                for (int sx = sx0; sx <= sx1; ++sx) {
                    const float wx = juce::jmin(fx1, static_cast<float>(sx + 1))
                                     - juce::jmax(fx0, static_cast<float>(sx));
                    if (wx <= 0.0f)
                        continue;
                    const float w = wx * wy;
                    const auto c = srcData.getPixelColour(sx, sy);
                    const float a = static_cast<float>(c.getAlpha()) * (1.0f / 255.0f);
                    const float wa = w * a;
                    rSum += static_cast<float>(c.getRed()) * wa;
                    gSum += static_cast<float>(c.getGreen()) * wa;
                    bSum += static_cast<float>(c.getBlue()) * wa;
                    aSum += wa;
                    wSum += w;
                }
            }

            if (wSum > 1e-5f && aSum > 1e-5f) {
                const float invA = 1.0f / aSum;
                const auto r8 = static_cast<juce::uint8>(juce::jlimit(0, 255, juce::roundToInt(rSum * invA)));
                const auto g8 = static_cast<juce::uint8>(juce::jlimit(0, 255, juce::roundToInt(gSum * invA)));
                const auto b8 = static_cast<juce::uint8>(juce::jlimit(0, 255, juce::roundToInt(bSum * invA)));
                const auto a8 = static_cast<juce::uint8>(juce::jlimit(0, 255, juce::roundToInt((aSum / wSum) * 255.0f)));
                dstData.setPixelColour(dx, dy, juce::Colour::fromRGBA(r8, g8, b8, a8));
            }
        }
    }

    if (mipCache.size() >= 24)
        mipCache.erase(mipCache.begin());
    mipCache.push_back({ tag, src.getWidth(), src.getHeight(), targetW, targetH, mip });

    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImage(mipCache.back().mip, dest, placement, false);
}
} // namespace j37panel
