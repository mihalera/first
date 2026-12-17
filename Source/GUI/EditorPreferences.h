/*
  ============================================================================
    EditorPreferences - the editor's MACHINE-WIDE preferences.

    Not the session. What lives here describes the COMPUTER rather than the mix:
    the folders the file pickers reopen in, the renderer the panel was last told
    to draw with, the UI scale and the editor window's last size, and the front
    panel it was left on - the theme choice and the USER palette the COLOURS
    window edits. Those have to outlive an editor (a host
    closes and re-creates one), they must not travel in a session to a machine
    that cannot honour them, and a preset must never be able to change them.

    The theme choice is what the USER panel needed to survive a close and reopen:
    the editor's own member defaults to IVORY, so a host that destroyed and
    re-created the editor dropped a desk that had been left on USER back onto
    IVORY. Remembering it here is the same answer the renderer already had.

    ONE PropertiesFile for all of them, deliberately. Two `static PropertiesFile`
    objects for the same file are two caches of one file, and each save writes its
    own cache over the other's keys - so a second accessor is not a convenience,
    it is a way to lose the first one's settings. The function-local static in an
    inline function is one instance across every translation unit.

    The renderer and the theme are stored as NAMES rather than enum ordinals so
    the file stays readable and an enum reordering cannot silently select a
    different backend or panel.
  ============================================================================
*/

#pragma once

#include "GUI/RenderBackend.h"

// ThemeChoice, UiPalette and the seed palette live in PanelPaint.h; the field table
// that (de)serialises a palette is UserThemeWindow.h's. The theme and the USER
// palette are preferences of the same kind as the renderer - which panel the desk is
// wearing, not what the mix is - so their store belongs in this file.
#include "GUI/UserThemeWindow.h"

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_graphics/juce_graphics.h>

// JUCE's module headers, the same modules the generated JuceHeader.h carried,
// narrowed to the ones this file uses. `using namespace juce` comes with them,
// which is what the unqualified names below relied on.
#if ! DONT_SET_USING_JUCE_NAMESPACE
using namespace juce;
#endif

#include <algorithm>
#include <array>
#include <optional>

namespace j37panel
{
/** The editor's one machine-wide preferences file. */
inline juce::PropertiesFile& editorPreferences()
{
    static juce::PropertiesFile settings ([] {
        juce::PropertiesFile::Options options;
        options.applicationName      = "MiBoX";
        options.folderName           = "MiBoX";
        options.filenameSuffix       = "settings";
        options.osxLibrarySubFolder  = "Application Support";
        options.commonToAllUsers     = false;
        options.ignoreCaseOfKeyNames = true;
        return options;
    }());

    return settings;
}

constexpr const char* renderBackendKey = "render_backend";

/** The panel's own working scale. This is deliberately a MACHINE preference rather
    than a session parameter: a 125 % panel is a fact about the screen and the eyes
    in front of it, not about the mix. Five stops are offered because a continuous
    zoom in a host-sized window is a resize fight waiting to happen - and the layout
    has a real floor, so a free slider would let the user pick a size the panel can
    no longer draw. 80 % is deliberately absent: it was close enough to 75 % that it
    only made the list longer, and it is the one stop users picked by accident. */
constexpr std::array<int, 5> uiScaleStops { 75, 90, 100, 110, 125 };
constexpr const char* uiScaleKey = "ui_scale";

inline int rememberedUiScale()
{
    const auto stored = editorPreferences().getIntValue (uiScaleKey, 100);
    return std::find (uiScaleStops.begin(), uiScaleStops.end(), stored) != uiScaleStops.end()
             ? stored : 100;
}

inline void rememberUiScale (int percent)
{
    if (std::find (uiScaleStops.begin(), uiScaleStops.end(), percent) == uiScaleStops.end())
        return;

    editorPreferences().setValue (uiScaleKey, percent);
    editorPreferences().saveIfNeeded();
}

/** The editor's window size, remembered across hosts that destroy and re-create
    the editor every time its window is closed. The size is a machine preference
    for the same reason the scale is: it describes the desk, not the mix, so it
    must not travel in a session or a preset. A stored size is clamped to the
    layout's limits and the screen by setUpWindowAndSize(); this store only
    answers whether there was one. */
constexpr const char* editorWidthKey = "editor_width";
constexpr const char* editorHeightKey = "editor_height";

inline std::optional<juce::Point<int>> rememberedEditorSize()
{
    const auto& preferences = editorPreferences();
    const auto width = preferences.getIntValue (editorWidthKey, 0);
    const auto height = preferences.getIntValue (editorHeightKey, 0);

    if (width <= 0 || height <= 0)
        return std::nullopt;

    return juce::Point<int> (width, height);
}

inline void rememberEditorSize (juce::Point<int> size)
{
    if (size.x <= 0 || size.y <= 0)
        return;

    editorPreferences().setValue (editorWidthKey, size.x);
    editorPreferences().setValue (editorHeightKey, size.y);
    editorPreferences().saveIfNeeded();
}

/** The renderer last chosen in SETTINGS, or AUTO when nothing is stored, the
    stored name is unknown, or the backend is not selectable in THIS build. */
inline j37::render::Backend rememberedRenderBackend()
{
    const auto stored = editorPreferences().getValue (renderBackendKey);

    for (const auto backend : j37::render::allBackends)
    {
        if (stored.equalsIgnoreCase (j37::render::backendName (backend))
            && j37::render::isBackendSelectable (backend))
            return backend;
    }

    return j37::render::Backend::autoDetect;
}

/** Stores a renderer the build can actually honour. A PENDING adapter is not
    written: the panel cannot run it, so remembering it would be remembering a
    wish and it would come back as a selection that does nothing. */
inline void rememberRenderBackend (j37::render::Backend backend)
{
    if (! j37::render::isBackendSelectable (backend))
        return;

    editorPreferences().setValue (renderBackendKey, j37::render::backendName (backend));
    editorPreferences().saveIfNeeded();
}

/** The front panel the desk was last left on. Stored by NAME, for the same reason the
    renderer is: the file stays readable and inserting a theme into ThemeChoice (as
    WHITE MONSTER once was) cannot silently select a different one. */
constexpr const char* panelThemeKey = "panel_theme";
constexpr const char* metersVisibleKey = "levels_visible";

inline bool rememberedMetersVisible()
{
    return editorPreferences().getBoolValue (metersVisibleKey, true);
}

inline void rememberMetersVisible (bool visible)
{
    editorPreferences().setValue (metersVisibleKey, visible);
    editorPreferences().saveIfNeeded();
}

// themeChoiceName() and themeChoiceFromName() are j37panel's, in PanelPaint.h: a
// theme's name belongs to the theme. This file only reads and writes them.

/** The panel the last editor was left on, or IVORY before anything is stored. */
inline j37panel::ThemeChoice rememberedThemeChoice()
{
    return themeChoiceFromName (editorPreferences().getValue (panelThemeKey));
}

/** Stores the panel the user just selected. */
inline void rememberThemeChoice (j37panel::ThemeChoice theme)
{
    editorPreferences().setValue (panelThemeKey, themeChoiceName (theme));
    editorPreferences().saveIfNeeded();
}

/** The USER palette, remembered so a desk left on USER comes back on the colours it
    was left on rather than on the seed. Its own key, so the theme choice and the
    colours cannot overwrite each other. */
constexpr const char* userPaletteKey = "user_palette";

inline j37panel::UiPalette rememberedUserPalette()
{
    const auto stored = editorPreferences().getValue (userPaletteKey);

    return stored.isEmpty() ? j37panel::userThemeSeed
                            : j37panel::deserializeUserPalette (stored, j37panel::userThemeSeed);
}

inline void rememberUserPalette (const j37panel::UiPalette& palette)
{
    editorPreferences().setValue (userPaletteKey, j37panel::serializeUserPalette (palette));
    editorPreferences().saveIfNeeded();
}

/** The surface the USER panel was given in COLOURS, by name. A machine preference
    for the same reason the theme is: which material the desk is wearing is not the
    mix, so it must not travel in a session or a preset. It is the USER panel's
    surface: a stock panel always wears its own theme's material (see
    rebuildPanelTextureLayers). An unknown stored name - one a later build dropped,
    "THEME" from before the four materials became keys, or none at all - comes back
    as the default entry. */
constexpr const char* panelBackgroundKey = "panel_background";

inline juce::String rememberedBackground()
{
    return j37panel::assets::backgroundChoiceFor (editorPreferences().getValue (panelBackgroundKey))
        .name;
}

inline void rememberBackground (const juce::String& name)
{
    editorPreferences().setValue (panelBackgroundKey,
                                 j37panel::assets::backgroundChoiceFor (name).name);
    editorPreferences().saveIfNeeded();
}

constexpr const char *panelPatinaKey = "panel_patina";

inline bool rememberedPatinaEnabled() {
    return editorPreferences().getBoolValue(panelPatinaKey, false);
}

inline void rememberPatinaEnabled(bool enabled) {
    editorPreferences().setValue(panelPatinaKey, enabled);
    editorPreferences().saveIfNeeded();
}

/** The live editor copy, loaded once during construction and changed by the theme pane. */
inline bool activePatinaEnabled = false;

constexpr const char* panelReducedMotionKey = "panel_reduced_motion";

inline bool rememberedReducedMotion()
{
    return editorPreferences().getBoolValue (panelReducedMotionKey, false);
}

inline void rememberReducedMotion (bool enabled)
{
    editorPreferences().setValue (panelReducedMotionKey, enabled);
    editorPreferences().saveIfNeeded();
}

/** Live Reduced Motion flag (§9.6): snaps decorative animation while keeping meters live. */
inline bool activeReducedMotion = false;

} // namespace j37panel
