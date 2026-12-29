/*
  ==============================================================================
    SceneModelSlots - the parts of the deck that can be a 3D model, and what
    stands in for each until one is there.

    This table is the contract between the model assets (`Assets/models/README.md`), the
    exporter (`Assets/models/export_model.py`) and the scene: one row per slot,
    and a row is the only place a slot's name, symbol, purpose, triangle budget
    and fallback are written down. A model is used when its bytes decode; when
    they are absent or refused, the scene keeps the procedural builder the row
    names, which is the same rule the optional panel art follows - a missing
    asset costs the polish, never the panel.

    The names are storage names, not marketing names: the exporter writes
    `Assets/models/<symbol>.j37mesh`, CMake embeds it as `BinaryData::<symbol>`,
    and the scene asks for the slot by `symbol`. Keep them in step or a model
    will ship and never be drawn.
  ==============================================================================
*/

#pragma once

#include <array>
#include <cstdint>

namespace j37::render::scene {

struct ModelSlot
{
    /** Stable storage name: the file is `<symbol>.j37mesh` and the BinaryData
        symbol is `<symbol>`. */
    const char* symbol;

    /** What the part is, for a reviewer reading the table. */
    const char* purpose;

    /** Triangles the part may spend. The fourteen budgets sum to 25 900 across
        Tape (6), Vinyl Turntable (4) and Vacuum Tubes (4). */
    std::uint32_t triangleBudget;

    /** The shipping builder that draws the part when no model decodes. A slot
        whose fallback says `planned` has no procedural stand-in yet and must
        not be wired into the scene before one exists. */
    const char* fallback;
};

inline constexpr std::array<ModelSlot, 14> modelSlots {{
    { "model_reel_flange", "NAB 3-window reel flange, trident hub and lock lugs",
      2400, "TapeScene::buildReel()" },
    { "model_tape_pack",   "The wound tape roll between the flanges",
      400,  "TapeScene::buildTapePack()" },
    { "model_head_block",  "Reproduce head bridge, pole pieces and mounting plate",
      1200, "TapeScene::buildHead()" },
    { "model_guide_roller", "Precision flanged chrome guide roller and capstan",
      800,  "TapeScene::buildGuideRoller()" },
    { "model_chassis_panel", "Deck face plate, rails and the transport cut-outs",
      2000, "the layout boxes in SceneLayout.h" },
    { "model_control_bank", "Knob bodies and keycaps standing in front of the deck",
      1500, "TapeScene::buildControlBank()" },
    { "model_vinyl_plinth", "Direct-drive turntable plinth, feet, buttons, fader and pedestal",
      3200, "ModuleVisualStage::paintVinylStage()" },
    { "model_vinyl_platter", "Beveled aluminum turntable platter and spindle",
      2400, "ModuleVisualStage::paintVinylStage()" },
    { "model_vinyl_disc", "12-inch vinyl record with rim, playing surface and label step",
      2000, "ModuleVisualStage::paintVinylStage()" },
    { "model_vinyl_tonearm", "Gimbal bearing, counterweight, S-wand, headshell and cartridge",
      2400, "ModuleVisualStage::paintVinylStage()" },
    { "model_valve_socket", "Tube base, machined collar, mounting flange and 9 pins",
      1800, "ModuleVisualStage::paintSaturationStage()" },
    { "model_valve_internals", "Twin ribbed anodes, mica spacers, support rods and getter halo",
      2400, "ModuleVisualStage::paintSaturationStage()" },
    { "model_valve_heater", "Twin tungsten filaments and glowing upper/lower heater tips",
      1000, "ModuleVisualStage::paintSaturationStage()" },
    { "model_valve_glass", "Borosilicate glass envelope dome and evacuation tip",
      2400, "ModuleVisualStage::paintSaturationStage()" },
}};

/** Total triangles the fourteen slots may spend, derived from the rows so the
    budget and the table cannot drift apart. */
inline constexpr std::uint32_t modelTriangleBudget()
{
    std::uint32_t total = 0;

    for (const auto& slot : modelSlots)
        total += slot.triangleBudget;

    return total;
}

} // namespace j37::render::scene
