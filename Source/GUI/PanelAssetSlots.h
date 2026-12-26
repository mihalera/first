/*  ============================================================================
    The panel's optional art slots, in one table.

    WHY THIS EXISTS. The panel is drawn from code: every knob, plate, screw and
    grain line is arithmetic and palette colours. That is what makes it scale and
    theme, and it is also why a set of hand-drawn textures and marks can be added
    later without touching any of the drawing - as long as the build, the loader
    and the documentation all agree on WHAT a file is called and WHERE it is used.

    This header is that agreement. It is JUCE-free so tests/assets/check_assets.py
    can read it without a compiler, and Source/GUI/PanelAssets.h is the only code
    that turns a slot into a juce::Image.

    ADDING A SLOT is three things:
      1. a row in the table below (name, file, symbol, size, purpose);
      2. one call at the place that draws it - assets::cachedImage (slot.symbol);
      3. the file dropped into Assets/. Nothing is fetched, nothing is generated,
         and a build with no Assets/ directory behaves exactly as before, because
         every call site falls back to the drawn panel when the image is invalid.

    WHY PNG HERE: the panel materials are raster art; six surfaces share one
    atlas, nine small alpha glyphs share another, and the factory preset artwork
    shares a third. All use one cached loader. Art needing unlimited scale can use
    the Drawable loader from the README.
  ============================================================================ */
#pragma once

#include <cstring>

namespace j37panel::assets {

struct Slot
{
    const char* name;    // what the documentation and the manifest call it
    const char* file;    // the file name in Assets/
    const char* symbol;  // the BinaryData symbol name (dots become underscores)
    int width;           // recommended pixel size; not enforced, but checked when present
    int height;
    const char* purpose;
};

inline constexpr Slot slots[] = {
    {"panel_texture", "panel_texture.png", "panel_texture_png", 1024, 512,
     "The generic chassis texture retained as a fallback when the theme-indexed "
     "panel_materials atlas is absent."},

    {"panel_materials", "panel_materials.png", "panel_materials_png", 3072, 256,
     "Six 512 px wide theme materials in ThemeChoice order: ivory paper, charcoal "
     "bakelite, brushed steel, anodized graphite, white enamel, user-neutral fibre."},

    {"brand_mark", "brand_mark.png", "brand_mark_png", 256, 256,
     "The product mark: a reel, a monogram, a drawn logo. Drawn in the USER THEME "
     "window's header today; it is the one slot meant to be read as a signature."},

    {"window_icon", "window_icon.png", "window_icon_png", 64, 64,
     "The title-bar and taskbar icon of the USER THEME window. Square, and it "
     "should read at 16 px."},

    {"factory_preset_art", "factory_preset_art.png", "factory_preset_art_png", 2432, 64,
     "Thirty-eight 64 px preset artwork tiles in the exact FACTORY_PRESET_FILES "
     "order from CMakeLists.txt; selected in the deck's current-preset badge."},

    {"ui_icons", "ui_icons.png", "ui_icons_png", 512, 832,
     "One hundred four named, alpha-masked navigation, control, workflow, file, "
     "status, audio and platform glyphs; indices are in asset_catalog.json."},

    {"parameter_glyphs", "parameter_glyphs.png", "parameter_glyphs_png", 512, 1472,
     "One hundred seventy-eight alpha glyphs in controlSpecs order, one for every plugin control; "
     "all are tintable for active, disabled and high-contrast states."},

    {"machine_models", "machine_models.png", "machine_models_png", 512, 512,
     "Fifty-two machine, model and OFF glyphs generated from the processor's "
     "tape, valve, transformer, digital and vinyl name tables."},

    {"meter_status", "meter_status.png", "meter_status_png", 512, 256,
     "Thirty-two meter, signal, phase, frequency-band and health-state glyphs."},

    {"preset_categories", "preset_categories.png", "preset_categories_png", 512, 64,
     "Eight preset category glyphs: mixing, mastering, drums, vocals, bass, "
     "guitar, keys and creative."},

    {"hardware_details", "hardware_details.png", "hardware_details_png", 256, 256,
     "Sixteen panel-detail glyphs for screws, washers, vents, labels, jacks, "
     "switches, scales, seams, reels and lamps."},

    {"brand_lockups", "brand_lockups.png", "brand_lockups_png", 512, 128,
     "Four 128 px brand variants: square mark, horizontal wordmark, monochrome "
     "mark and reversed mark."},

    {"help_illustrations", "help_illustrations.png", "help_illustrations_png", 1024, 576,
     "Four 512x288 help scenes: signal path, A/B comparison, preset workflow, "
     "and loading a model or impulse response."},

    {"signal_path", "signal_path.png", "signal_path_png", 1600, 500,
     "Full-width MiBoX signal-flow diagram for the user guide."},

    {"knob_caps", "knob_caps.png", "knob_caps_png", 512, 256,
     "Eight 128 px static cap faces: bakelite, knurled aluminium, aged ivory, rubber, "
     "chrome, oxblood pedal, cast steel and clear acrylic. JUCE keeps the shadow, "
     "camera transform, scale ticks and moving pointer."},

    {"level_scale", "level_scale.png", "level_scale_png", 512, 256,
     "One transparent -20 to +3 dB scale for the live AVG-driven VU needle. It does "
     "not claim to be a second peak scale; PEAK, RMS, LUFS and VU remain separate readouts."},

    {"deck_plate", "deck_plate.png", "deck_plate_png", 2048, 512,
     "Transparent silkscreen calibration marks and mounting details over the existing "
     "deck surface; controls and labels stay code-drawn above it."},

    {"rack_pedals", "rack_pedals.png", "rack_pedals_png", 2048, 512,
     "Four low-contrast, transparent pedal-board treatments in live RACK page order: "
     "DRIVE, SHAPE, MOTION, PITCH."},

    {"tape_stock_swatches", "tape_stock_swatches.png", "tape_stock_swatches_png", 1014, 128,
     "Thirteen 78x128 tape-stock label swatches in tapeStockNames order, including "
     "Off last. The selector ID remains the source of the chosen tile."},

    {"tube_glow_maps", "tube_glow_maps.png", "tube_glow_maps_png", 512, 256,
     "Four alpha tube-heater drawings for the valve, pentode and triode source knobs; "
     "their decorative brightness follows the visible UI control amount only."},

    {"vu_needle_profile", "vu_needle_profile.png", "vu_needle_profile_png", 256, 64,
     "A static side-lit galvanometer needle and shadow sprite, transformed by the "
     "meter's current AVG value. A vector needle remains the fallback."},

    {"wear_and_patina", "wear_and_patina.png", "wear_and_patina_png", 1024, 1024,
     "Seamless sparse hairline wear and dust texture, overlaid at low opacity when "
     "the persisted USER THEME patina preference is enabled."},

    {"spindown_blur", "spindown_blur.png", "spindown_blur_png", 256, 256,
     "Transparent radial motion streaks over the software reel, faded by the existing "
     "smoothed transport speed. The native scene renderer remains untouched."},

    {"deck_studio_hero", "deck_studio_hero.png", "deck_studio_hero_png", 1280, 440,
     "Photorealistic brushed-aluminum horizontal twin-reel tape deck studio render "
     "composited in TapeScene with seamless obsidian edge feathering and procedural fallback."},

    {"dice_icon", "dice_icon.png", "dice_icon_png", 128, 128,
     "Monochrome alpha isometric gaming die icon for the Top Bar randomize button, "
     "tinted by the active theme ink colour with a procedural vector die fallback."},

    {"studio_backdrop", "studio_backdrop.png", "studio_backdrop_png", 1280, 800,
     "Photorealistic shallow-depth-of-field mastering studio control room background "
     "composited beneath smoked-glass Mix Box V4 surfaces with solid-surface fallback."},

    {"studio_backdrop_light", "studio_backdrop_light.png", "studio_backdrop_light_png", 1280, 800,
     "Photorealistic sunlit Scandinavian mastering studio control room background "
     "composited beneath frosted-glass light themes (Ivory and White Monster)."},

    {"saturation_tubes_hero", "saturation_tubes_hero.png", "saturation_tubes_hero_png", 1280, 440,
     "Photorealistic triple glowing vacuum-tube studio amplifier render composited inside "
     "03 SATURATION ModuleVisualStage with live waveshaper transfer curve overlay."},

    {"vinyl_deck_hero", "vinyl_deck_hero.png", "vinyl_deck_hero_png", 1280, 440,
     "Photorealistic brushed-aluminum direct-drive turntable platter and titanium tonearm "
     "studio render composited inside VINYL ModuleVisualStage."},

    {"deck_studio_hero_light", "deck_studio_hero_light.png", "deck_studio_hero_light_png", 1280, 500,
     "Daylight Scandinavian brushed-aluminum twin-reel tape deck studio render "
     "composited in TapeScene for light themes (Ivory and White Monster)."},

    {"saturation_tubes_hero_light", "saturation_tubes_hero_light.png", "saturation_tubes_hero_light_png", 1280, 440,
     "Daylight Scandinavian triple vacuum-tube studio render composited inside "
     "tube saturation ModuleVisualStage for light themes."},

    {"vinyl_deck_hero_light", "vinyl_deck_hero_light.png", "vinyl_deck_hero_light_png", 1280, 440,
     "Daylight Scandinavian brushed-aluminum direct-drive turntable studio render "
     "composited inside VINYL ModuleVisualStage for light themes."},
};

inline constexpr int slotCount = static_cast<int> (sizeof (slots) / sizeof (slots[0]));

/** The slot with this name, or nullptr. Used by the loader's assertion and by
    the assets check; the draw sites name their slot by its symbol directly. */
inline const Slot* findSlot (const char* name)
{
    for (int i = 0; i < slotCount; ++i)
        if (std::strcmp (slots[i].name, name) == 0 || std::strcmp (slots[i].file, name) == 0)
            return &slots[i];

    return nullptr;
}

} // namespace j37panel::assets
