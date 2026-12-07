#pragma once

#include "Data/Models/ModelFiles.h"
#include "GameApi.h"
#include "Models/ModelId.h"
#include "Tables/ItemCode.h"
#include "Tables/ModelSlot.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

// As the original loads them: 0x60dbe0 (load step 1 of 0x61ccb0) and 0x60ff50 (step 3)
// (Client/docs/research/06-render-escenas-y-ui.md, "El modelo en el binario"). Each row is a call to 0x60da30, in the
// original's order and with its address: the tables come from emulating both loaders on main.exe c32bbd5f.
namespace Client::Tables
{
// The skeleton (0x60e90d).
inline constexpr ModelSlot PlayerSkeletonModel{0x20a};
// The same slot, as a model library is asked for it.
inline constexpr Models::ModelId PlayerSkeletonModelId = ModelIdOf(PlayerSkeletonModel);
// Whether an actor's type word (+0x2) is a player's.
[[nodiscard]] constexpr bool IsPlayerType(std::uint16_t type) noexcept
{
    return ModelSlot{type} == PlayerSkeletonModel;
}
// Shadow01.bmd, the shadow 0x50ba30 draws under each character (0x60f2f4).
inline constexpr ModelSlot PlayerShadowModel{0x20b};
// 0x489d models of 0xe0 bytes (0x60dc23).
inline constexpr std::size_t ModelTableSize = 0x489d;

// The helms 0x50ba30 draws with their mask in class 4: the model + 0x328b, 0x60dbe0's MaskHelmMale01, 06, 07, 09
// and 10.
inline constexpr std::uint16_t MaskHelmOffset = 0x328b;
inline constexpr std::array<std::uint16_t, 5> HelmsWithMask{
    Word(ItemModels::BronzeHelm), Word(ModelOf(ItemCodeOf(ItemGroup::Helms, 5))),
    Word(ModelOf(ItemCodeOf(ItemGroup::Helms, 6))), Word(ModelOf(ItemCodeOf(ItemGroup::Helms, 8))),
    Word(ItemModels::PlateHelm)};

// The 213 loads of 0x60dbe0 in the Data\ mode: Player.bmd, each class's parts, the equipment's and Shadow01.bmd. All
// are in the lab's Data\.
[[nodiscard]] GAME_API std::span<const Data::Models::ModelFile> PlayerModelFiles();

// The 243 of 0x60ff50, each a different model: weapons, shields, items and Player\'s four pets (Helper01 to 04). The
// lab lacks only the three giftbox (09), which the original skips silently.
[[nodiscard]] GAME_API std::span<const Data::Models::ModelFile> ItemModelFiles();

// The 106 loads of 0x615700 in the Data branch, in native order. ManyFlag is optional and may be missing.
[[nodiscard]] GAME_API std::span<const Data::Models::ModelFile> SkillModelFiles();

struct ModelMesh
{
    ModelSlot model{};
    std::uint16_t mesh = 0;

    friend bool operator==(const ModelMesh&, const ModelMesh&) = default;
};

// The five meshes whose byte +0 0x60ff50 turns on at the end (0x6117fd..0x611847), so 0x4ecc30 runs no shine passes
// on them: mesh 1 of Spear01, Sword11, Mace07 and MagicBox07 and mesh 2 of Staff07.
inline constexpr std::array<ModelMesh, 5> MeshesWithoutShine{{
    {ItemModels::LightSpear, 1},          // Spear01
    {ItemModels::LightSaber, 1},          // Sword11
    {ItemModels::StaffOfRessurection, 2}, // Staff07
    {ItemModels::ChaosDragonAxe, 1},      // Mace07
    {ItemModels::MagicBox07, 1},          // MagicBox07
}};
} // namespace Client::Tables
