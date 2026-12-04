/*
  ==============================================================================
    SceneModelSlots - the parts of the deck that can be a 3D model, and what
    stands in for each until one is there.

    This table is the contract between the plan (`docs/3d-model-plan.md`), the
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

    /** Triangles the part may spend. The six budgets sum to 6 500, which is
        156 000 bytes of geometry - about a fifth of one 512 px RGBA panel
        image, and the reason a model is cheaper than the art it replaces. */
    std::uint32_t triangleBudget;

    /** The shipping builder that draws the part when no model decodes. A slot
        whose fallback says `planned` has no procedural stand-in yet and must
        not be wired into the scene before one exists. */
    const char* fallback;
};

inline constexpr std::array<ModelSlot, 6> modelSlots {{
    { "model_reel_flange", "Reel flange, hub and winding spokes",
      1200, "TapeScene::buildReel()" },
    { "model_tape_pack",   "The wound tape roll between the flanges",
      400,  "TapeScene::buildTapePack()" },
    { "model_head_block",  "Reproduce head, shield can and mounting plate",
      800,  "TapeScene::buildHead()" },
    { "model_guide_roller", "Guide roller and capstan beside the head",
      600,  "planned: a three-segment cylinder drawn like the head" },
    { "model_chassis_panel", "Deck face plate, rails and the transport cut-outs",
      2000, "the layout boxes in SceneLayout.h" },
    { "model_control_bank", "Knob bodies and keycaps standing in front of the deck",
      1500, "TapeScene::buildControlBank()" },
}};

/** Total triangles the six slots may spend, derived from the rows so the plan's
    budget and the table cannot drift apart. */
inline constexpr std::uint32_t modelTriangleBudget()
{
    std::uint32_t total = 0;

    for (const auto& slot : modelSlots)
        total += slot.triangleBudget;

    return total;
}

} // namespace j37::render::scene
