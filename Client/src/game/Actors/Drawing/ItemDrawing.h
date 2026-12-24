#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "GameApi.h"
#include "Maps/MapId.h"
#include "Render/ModelBatch.h"
#include "Math/HalfLifeMath.h"
#include "Models/IModelLibrary.h"
#include "Models/ObjectState.h"
#include "Models/Pose.h"
#include "Models/Skinning.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Tables/ModelSlot.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>

namespace Client::Kernel
{
struct ActorState;
class StepTime;
} // namespace Client::Kernel

namespace Client::Models
{
struct ClothWorld;
} // namespace Client::Models

namespace Client::Actors::Drawing
{
class CharacterCloth;
class PosePalette;

// 0x60b3d0: body and options on the bones and meshes the caller published, without posing again.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawItemFromMeshes(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& object,
                   Core::Duration frameClock, std::span<const Models::SkinnedMesh> meshes, std::uint8_t level,
                   std::uint8_t excellent, std::uint8_t ancient, const ItemDrawContext& context = {});

// What 0x60cf70 reads from the object that owns the part, and the two fields it writes.
struct ItemPartOwner
{
    std::uint16_t type = 0;                         // +2: 0xc5 outlines only its first mesh
    Models::ObjectTransform transform;              // +0xc, +0x10, +0x1c
    std::span<const Math::BoneTransform> bones;     // +0x120
    glm::vec3 light{1.0f};                          // +0x3b4
    float alpha = 1.0f;                             // +0x174
    std::int16_t hiddenMesh = Models::NoHiddenMesh; // +0x58, the outline only
    std::int16_t blendMesh = Models::NoBlendMesh;   // +0x64
    float* blendMeshLight = nullptr;                // +0x68: read, and written by the class 4 helm
    glm::vec3* storedLight = nullptr;               // the light the 0x121b case writes (0x60ad23)
    glm::vec2 uv{};                                 // +0x6c, +0x70
    std::uint32_t stateFlags = 0;                   // +0x78: 0x60b3d0's state; no outline with 0x4000
    bool vertexLight = false;                       // +0xe8
    std::span<const ObjectOutlinePass> outline;     // empty when the mode is not 1
    float boneScale = 1.0f;                         // 0x6c881c by the mode
    // The object's cloths (+0x190) and its parts' (+0x18 of each record), with the wind, the counter and the rand()
    // they read. Without both, the parts go without their cloth.
    CharacterCloth* cloths = nullptr;
    Models::ClothWorld* clothWorld = nullptr;
    // Whose share of the five steps each part's cloth frame takes (ADR 0030); without it, the original's.
    const Kernel::StepTime* time = nullptr;
    // The palette of `bones` that the parts drawn as skinned draws share; without it, each part adds its own.
    PosePalette* palette = nullptr;
};

struct ItemPart
{
    std::uint16_t model = 0;
    std::uint8_t level = 0;
    std::uint8_t excellent = 0;
    std::uint8_t ancient = 0;
    std::uint8_t skin = 0; // model + 0x98
    // k of the record +0x1f8 + k * 0x20 the part comes from: its cloth (0x60d18b). None for a part without a record.
    std::optional<std::size_t> record{};
};

// 0x60cf70. With the part's record and the owner's cloths, its cloth (0x60d18b..0x60d425, PartCloth): one frame of it,
// which releases the object's cloths with it when it is released. The outline, the skin and the draw read the record
// the grid wrote.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawItemPart(Render::ModelBatch& batch, const Models::IModelLibrary& models, const ItemPartOwner& owner,
             const ItemPart& part, Core::Duration frameClock, const ItemDrawContext& context,
             const std::function<void(const glm::vec3&)>& onPartBox);

// +0x1f8 + k * 0x20: the head, the helm, the armor, the pants, the gloves and the boots. Without a model, no part.
using WornParts = std::array<std::optional<ItemPart>, 6>;

// 0x50d3dc..0x50d4f5: from the boots to the head, the class skin in each model, the class 4 helm and each record's
// cloth.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawWornParts(Render::ModelBatch& batch, const Models::IModelLibrary& models, const ItemPartOwner& owner,
              const WornParts& parts, std::uint8_t characterClass, Core::Duration frameClock,
              const ItemDrawContext& context, const std::function<void(const glm::vec3&)>& onPartBox);

// +0x1f8 + k * 0x20 of the object: the parts with a model. The head keeps no level or options (+0x1fa..+0x1fc):
// 0x511290 zeroes them and only a name over 24 letters overwrites them (P-C352).
GAME_API WornParts WornPartsOf(const Kernel::ActorState& actor);

// 0x60cf70 in its mode 1: the two 0x60cd60 passes of each part (0x60d056..0x60d14c), with the scale of +0x94 and the
// colors by +0x88 (with 4, the NPC's: 0x60d069 and 0x60d0dd) and the second 0.02f (0x6b8b90) smaller; in maps 18 to 23,
// other colors and the scales by the object's (+0xc). They are not the body's (0x5ffdf0).
GAME_API std::array<ObjectOutlinePass, 2> PartOutlinePassesOf(const Kernel::ActorState& actor, Maps::MapId map);

// 0x50d3dc..0x50d4f5 on a player (0x50d4e0): its parts with 0x60cf70(c, model, part, &c+0x3b4, c+0x174, level · 8, +3,
// +4, 0, 0, 1, mode, 2), the character itself as their owner, on the body posed as DrawCharacter poses it. The place,
// the light, the alpha and the outline are `character`'s; the parts and the fields 0x60cf70 reads are `actor`'s, which
// keeps the +0x68 and the light the parts write.
GAME_API Core::Expected<void, std::string> DrawPlayerParts(Render::ModelBatch& batch,
                                                           const Models::IModelLibrary& models,
                                                           const DrawnCharacter& character, Kernel::ActorState& actor,
                                                           Core::Duration frameClock, const ItemDrawContext& context);

// 0x50d2aa..0x50d35e: a 0x20a with subtype 0xd1..0xd3 does not wear its six parts but the skeleton's whole body
// (`model`, the subtype: Skill\Skeleton01..03, which 0x615e36 loads), on the posed body, with 0x60cf70(c, subtype,
// NULL, &c+0x3b4, c+0x174, `level` · 8, 0, 0, 0, 0, 1, mode, 2): DrawItemPart with the character as DrawPlayerParts'
// owner, without a record (the NULL part skips the pants' cloth, 0x60d18b) and with `level` already extracted (>> 3 &
// 0xf), without excellent or set. With the alpha at 0.01 or below it does not pose either.
[[nodiscard]] Core::Expected<void, std::string>
DrawSkeletonBody(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnCharacter& character,
                 Kernel::ActorState& actor, Core::Duration frameClock, std::uint16_t model, std::uint8_t level,
                 const ItemDrawContext& context);

// 0x50d374..0x50d3d7: in Chaos Castle (18 to 23), a player (+0x88 at 1) does not wear its six parts but the Angel
// (0x1f7, Player\Angel), on the posed body, with 0x60cf70(c, 0x1f7, c+0x1f8, &c+0x3b4, c+0x174, 0, 0, 0, 0, 0, 1,
// mode, `flags`): DrawItemPart with the character as DrawPlayerParts' owner and level 0, and `flags` 2, or 6 for the
// hero, with mesh 0's chrome (0x609640, case 0x1f7). The record +0x1f8 has no cloth for 0x1f7 (0x60d18b makes it only
// for 0x1424, 0x1425 and 0x1428), so the part goes without it. Nobody writes 0x1f7's skin (+0x98 of the model: only the
// parts loop sets it on its own parts, and 0x60dbe0 leaves it at 0), so its skin_ mesh goes with skin 0. Without the
// model it draws nothing, like a part. `models` poses the body (0x20a) and `angelModels` has 0x1f7, with the textures
// of its load. With the alpha at 0.01 or below it does not pose either.
inline constexpr Tables::ModelSlot ChaosCastleBodyModel{0x1f7};
[[nodiscard]] Core::Expected<void, std::string>
DrawChaosCastleBody(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                    const Models::IModelLibrary& angelModels, const DrawnCharacter& character,
                    Kernel::ActorState& actor, Core::Duration frameClock, std::uint32_t flags,
                    const ItemDrawContext& context);
} // namespace Client::Actors::Drawing
