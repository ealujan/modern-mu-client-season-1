#pragma once

#include "GameApi.h"
#include "Models/Shine.h"
#include "Render/SpriteVertex.h"
#include "Tables/ModelSlot.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>

// The color of each glow pass of a part or of what hangs, by its model, as 0x60b3d0 sets it before each RenderBody
// (Client/docs/research/06-render-escenas-y-ui.md, "Los pases de brillo"). 0x608e00, 0x6093d0 and 0x609560 look at a
// few models one by one and give the armors of groups 7 to 11 by their set; the colors come from emulating the three
// on the c32bbd5f main.exe for each model, with their arguments at 1.
namespace Client::Actors::Drawing
{
// The one of passes 0x44 and 0x48 (0x60b130 → 0x608e00, with the object's alpha at 1): one per item, ignoring the
// light. Almost all (1; 0.5; 0); the Male17 ones, (0.75; 0.65; 0.5).
[[nodiscard]] GAME_API Render::Color ShineColorOf(Tables::ModelSlot model);

// What 0x6093d0 (from 0x60b300) multiplies the base color by in passes 0x240 and 0x1040: almost all by 1, and the
// pass keeps the light times the level factor.
[[nodiscard]] GAME_API glm::vec3 MetalFactorOf(Tables::ModelSlot model);

// The set pass one, 0x840 (0x60b300 → 0x609560): (0.1; 0.6; 1), except the Legendary, Plate and Dark Phoenix parts
// (1; 0.7; 0.2).
[[nodiscard]] GAME_API Render::Color SetColorOf(Tables::ModelSlot model);

// The mesh 0x60b130 (passes 0x48 and 0x44) and 0x60b300 (0x240, 0x1040 and set) pass to RenderBody as hidden: 1 for
// the Legendary Staff and the Knight Blade and 0 for the Dark Reign Blade in all; and in those of 0x60b130, 2 for
// mace 7 and the object's (`objectHidden`, its +0x58) for the Rune Blade, the Dragon Spear, the Elemental Shield and
// the scepters. The rest, none (−1).
[[nodiscard]] GAME_API std::optional<std::size_t> PassHiddenMesh(Tables::ModelSlot model, Models::ShinePass pass,
                                                                 std::int16_t objectHidden);
} // namespace Client::Actors::Drawing
