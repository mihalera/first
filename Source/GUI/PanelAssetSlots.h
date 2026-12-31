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

    {"tape_stock_swatches", "tape_stock_swatches.png", "tape_stock_swatches_png", 936, 128,
     "Twelve 78x128 tape-stock label swatches in tapeStockNames order. "
     "The selector ID remains the source of the chosen tile."},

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

    {"dice_icon", "dice_icon.png", "dice_icon_png", 128, 128,
     "Monochrome alpha isometric gaming die icon for the Top Bar randomize button, "
     "tinted by the active theme ink colour with a procedural vector die fallback."},

    {"studio_backdrop", "studio_backdrop.png", "studio_backdrop_png", 1280, 800,
     "Photorealistic shallow-depth-of-field mastering studio control room background "
     "composited beneath smoked-glass Mix Box V4 surfaces with solid-surface fallback."},

    {"studio_backdrop_light", "studio_backdrop_light.png", "studio_backdrop_light_png", 1280, 800,
     "Photorealistic sunlit Scandinavian mastering studio control room background "
     "composited beneath frosted-glass light themes (Ivory and White Monster)."},

    {"tape_3d_themes", "tape_3d_themes.png", "tape_3d_themes_png", 2304, 768,
     "Six 768x384 Blender Cycles OptiX 3/4 MiBoX MD-4 field recorder decks in ThemeChoice "
     "order with shadow-catcher alpha, VU meters, LCD, and recessed clear reel bay."},

    {"tape_3d_ribbon", "tape_3d_ribbon.png", "tape_3d_ribbon_png", 2304, 384,
     "Three 768x384 Cycles holdout 3D magnetic tape ribbons (ferric rust, dark high-bias, and chrome) "
     "spanning twin reels behind the acrylic door."},

    {"tape_3d_reels_studer", "tape_3d_reels_studer.png", "tape_3d_reels_studer_png", 2048, 512,
     "Eight 512x256 Cycles holdout 3D perspective rotation frames (4x2 grid) of twin "
     "6-window brushed Studer NAB reels."},

    {"tape_3d_reels_ampex", "tape_3d_reels_ampex.png", "tape_3d_reels_ampex_png", 2048, 512,
     "Eight 512x256 Cycles holdout 3D perspective rotation frames (4x2 grid) of twin "
     "3-window matte-black CNC Ampex NAB reels."},

    {"tape_3d_reels_vintage", "tape_3d_reels_vintage.png", "tape_3d_reels_vintage_png", 2048, 512,
     "Eight 512x256 Cycles holdout 3D perspective rotation frames (4x2 grid) of twin "
     "3-spoke brushed champagne-gold vintage mastering NAB reels."},

    {"vinyl_3d_themes", "vinyl_3d_themes.png", "vinyl_3d_themes_png", 2304, 864,
     "Six 768x432 Blender Cycles OptiX 3/4 MiBoX TT-120 direct-drive turntable plinths in ThemeChoice "
     "order with 3D strobe dots, pitch fader, and unbranded charcoal slipmat."},

    {"vinyl_3d_discs", "vinyl_3d_discs.png", "vinyl_3d_discs_png", 3072, 320,
     "Six 512x320 Cycles holdout 3D pressings matching vinyl_type order: LP, Single 45 "
     "w/ 3D spider adapter, Shellac 78, Worn, Dubplate, Half-Speed w/ puck."},

    {"vinyl_3d_parts", "vinyl_3d_parts.png", "vinyl_3d_parts_png", 1152, 768,
     "Six 384x384 Cycles holdout tonearm, headshell, cartridge, and turned stainless "
     "center spindle occlusion cutouts in ThemeChoice order."},

    {"vinyl_3d_cartridges", "vinyl_3d_cartridges.png", "vinyl_3d_cartridges_png", 1152, 384,
     "Three 384x384 Cycles holdout tonearm cartridge loadouts matching vinyl_cartridge: "
     "MM green-guard, MC crimson/gold, and DJ Concorde blue/chrome."},

    {"valves_3d_chassis", "valves_3d_chassis.png", "valves_3d_chassis_png", 1680, 640,
     "Six 560x320 Blender Cycles OptiX 3/4 Class-A 18W stereo tube amp chassis decks "
     "in ThemeChoice order with shadow-catcher alpha, round VU meters, and empty sockets."},

    {"valves_3d_models", "valves_3d_models.png", "valves_3d_models_png", 3920, 640,
     "Fourteen 560x320 Cycles OptiX 5-tube perspective glass vacuum tube loadouts (7x2 grid) "
     "with a unique 3D loadout for every Valve, Pentode, and Triode model."},

    {"valves_3d_glow", "valves_3d_glow.png", "valves_3d_glow_png", 1960, 320,
     "Fourteen 280x160 straight-alpha RGBA pure Cycles emissive filament glow passes (7x2 grid) "
     "composited live according to drive, bias, output level, and tone."},

    {"preamp_3d_themes", "preamp_3d_themes.png", "preamp_3d_themes_png", 1680, 640,
     "Six 560x320 Blender Cycles OptiX 3/4 MiBoX 1073 Class-A desktop mic preamps in ThemeChoice order."},

    {"preamp_3d_controls", "preamp_3d_controls.png", "preamp_3d_controls_png", 1536, 256,
     "Six 256x256 Cycles holdout Marconi burgundy gain knob rotation frames spanning 20..70 dB."},

    {"dibox_3d_themes", "dibox_3d_themes.png", "dibox_3d_themes_png", 1680, 640,
     "Six 560x320 Blender Cycles OptiX 3/4 MiBoX RN-DI active direct boxes in ThemeChoice order."},

    {"dibox_3d_states", "dibox_3d_states.png", "dibox_3d_states_png", 3360, 320,
     "Six 560x320 Cycles holdout DI Box state overlays: INPUT TRS plug, THRU TRS plug, "
     "PAD up/down toggle, and top XFMR/GND off/on toggle."},

    {"xfmr_3d_themes", "xfmr_3d_themes.png", "xfmr_3d_themes_png", 1680, 640,
     "Six 560x320 Blender Cycles OptiX 3/4 dual transformer chassis decks in ThemeChoice order."},

    {"xfmr_3d_models", "xfmr_3d_models.png", "xfmr_3d_models_png", 2800, 320,
     "Five 560x320 Cycles holdout transformer loadouts matching transformer_type: "
     "Jensen JT-11P, Cinemag CM-7510, Lundahl LL1544, OEP A262, and Sowter 4381."},

    {"transistor_3d_themes", "transistor_3d_themes.png", "transistor_3d_themes_png", 1680, 640,
     "Six 560x320 Blender Cycles OptiX 3/4 discrete Class-A heatsink transistor decks in ThemeChoice order."},

    {"transistor_3d_models", "transistor_3d_models.png", "transistor_3d_models_png", 2240, 320,
     "Four 560x320 Cycles holdout semiconductor loadouts matching transistor_type: "
     "AC128 TO-3/TO-5, OC71 black-glass, AF126 gold star-clip, and 2N3906 TO-220/TO-92."},

    {"ampcab_3d_themes", "ampcab_3d_themes.png", "ampcab_3d_themes_png", 1680, 640,
     "Six 560x320 Blender Cycles OptiX 3/4 Custom 50W tube head + 4x12 half-stack rigs in ThemeChoice order."},

    {"ampcab_3d_head", "ampcab_3d_head.png", "ampcab_3d_head_png", 1680, 640,
     "Six 560x320 Blender Cycles OptiX 3/4 standalone 50W tube amp heads in ThemeChoice order."},

    {"ampcab_3d_combo", "ampcab_3d_combo.png", "ampcab_3d_combo_png", 1680, 640,
     "Six 560x320 Blender Cycles OptiX 3/4 Custom 50W tube head + 2x12 combo rigs in ThemeChoice order."},

    {"ampcab_3d_glow", "ampcab_3d_glow.png", "ampcab_3d_glow_png", 840, 160,
     "Three 280x160 straight-alpha RGBA pure Cycles emissive power-tube & jewel glow passes "
     "for Head-only, 2x12 Combo, and 4x12 Half-Stack rigs."},

    {"tape_3d_reels_revox", "tape_3d_reels_revox.png", "tape_3d_reels_revox_png", 2048, 512,
     "Eight 512x256 Cycles holdout 3D perspective rotation frames (4x2 grid) of twin "
     "3-window warm bronze-titanium Revox NAB reels."},

    {"tape_3d_reels_basf", "tape_3d_reels_basf.png", "tape_3d_reels_basf_png", 2048, 512,
     "Eight 512x256 Cycles holdout 3D perspective rotation frames (4x2 grid) of twin "
     "6-window anodized cobalt-gunmetal BASF mastering NAB reels."},

    {"tape_3d_reels_master", "tape_3d_reels_master.png", "tape_3d_reels_master_png", 2048, 512,
     "Eight 512x256 Cycles holdout 3D perspective rotation frames (4x2 grid) of twin "
     "3-window satin-silver crimson-ring mastering NAB reels."},

    {"tape_3d_states", "tape_3d_states.png", "tape_3d_states_png", 3072, 384,
     "Four 768x384 Cycles holdout 3D deck overlays: 2-track, 2+3 sync, 3-track brass "
     "headblock bridges, and 30 IPS knurled capstan flywheel."},

    {"vinyl_3d_drives", "vinyl_3d_drives.png", "vinyl_3d_drives_png", 2304, 432,
     "Three 768x432 Cycles holdout 3D turntable drive hardware overlays matching "
     "vinyl_turntable: Belt-Drive pulley/belt, Direct-Drive quartz hood, Idler-Drive brass rim."},

    {"vinyl_3d_clamps", "vinyl_3d_clamps.png", "vinyl_3d_clamps_png", 1536, 320,
     "Three 512x320 Cycles holdout 3D record stabilizer clamps matching vinyl_generation: "
     "Lacquer silver ring, Direct-Metal heavy brass puck, Printed carbon-steel clamp."},

    {"valves_3d_variants", "valves_3d_variants.png", "valves_3d_variants_png", 2800, 320,
     "Five 560x320 Cycles holdout tube-amp chassis variants: Valve guard rails, Pentode RF "
     "shields, Triode brass damping rings, hot Bias toggle, and Bright tone toggle."},

    {"preamp_3d_toggles", "preamp_3d_toggles.png", "preamp_3d_toggles_png", 1680, 320,
     "Three 560x320 Cycles holdout preamp overlays: Neutrik male XLR mic cable, Distortion "
     "amber toggle, and heavy crunch crimson toggle."},

    {"ampcab_3d_mics", "ampcab_3d_mics.png", "ampcab_3d_mics_png", 2240, 320,
     "Four 560x320 Cycles holdout studio mic overlays: 4x12 SM57, 4x12 Royer R-121 ribbon, "
     "4x12 dual-mic blend, and 2x12 combo close SM57."},

    {"fold_3d_themes", "fold_3d_themes.png", "fold_3d_themes_png", 1680, 640,
     "Six 560x320 Blender Cycles OptiX 3/4 MiBoX WF-259 West-Coast wavefolders in ThemeChoice order."},

    {"fold_3d_states", "fold_3d_states.png", "fold_3d_states_png", 2240, 320,
     "Four 560x320 Cycles holdout wavefolder banana patch-cable and bias-offset overlays."},

    {"glass_3d_themes", "glass_3d_themes.png", "glass_3d_themes_png", 1680, 640,
     "Six 560x320 Blender Cycles OptiX 3/4 MiBoX CR-1 optical crystal prism saturators in ThemeChoice order."},

    {"glass_3d_glow", "glass_3d_glow.png", "glass_3d_glow_png", 840, 160,
     "Three 280x160 straight-alpha RGBA pure Cycles emissive crystal prism dispersion glow passes."},

    {"digital_3d_themes", "digital_3d_themes.png", "digital_3d_themes_png", 1680, 640,
     "Six 560x320 Blender Cycles OptiX 3/4 MiBoX AD-12 vintage PCM converters in ThemeChoice order."},

    {"digital_3d_models", "digital_3d_models.png", "digital_3d_models_png", 2800, 320,
     "Five 560x320 Cycles holdout 3D DAC/IC bay loadouts matching digital_type: "
     "16-bit R-2R, 12-bit EPROM, 8-bit DIP-40, Bit Crush pins, and Sample Hold turret."},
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
