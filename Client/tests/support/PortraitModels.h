#pragma once

#include "Data/Models/Model.h"
#include "Kernel/CharacterAppearance.h"
#include "Math/HalfLifeMath.h"
#include "Models/IModelLibrary.h"
#include "Models/ModelId.h"
#include "Models/Skeleton.h"
#include "Pets/DarkHorse.h"
#include "Render/TextureSlot.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"
#include "support/PlayerActors.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

// The models of what a letter's portrait draws, shared by the portrait's tests and the helps' recording (tooltips
// Task 7).
namespace Client::Tests
{
// The Dark Knight's class byte, whose armor is drawn.
inline constexpr std::uint8_t PortraitClass = 1 << 5;

// What the portrait draws: Player.bmd with one bone and one key per action, the dark horse (0xbf) with its seven
// actions of 10 keys on one bone, and a triangle for the horse, the shadow (0x20b) and the Dark Knight's armor.

class PortraitModels final : public Models::IModelLibrary
{
public:
    PortraitModels()
    {
        Models::SkeletonBone body;
        body.actions.assign(PlayerActionCount, {Models::BoneKey{}});
        m_player.bones.push_back(body);
        m_player.actions.assign(PlayerActionCount, {.keyCount = 1});
        constexpr std::size_t HorseActions = 7;
        constexpr std::int16_t HorseKeys = 10;
        Models::SkeletonBone horse;
        Models::BoneKey still;
        still.rotation = Math::AngleQuaternion({0.0f, 0.0f, 0.0f});
        horse.actions.assign(HorseActions,
                             std::vector<Models::BoneKey>(static_cast<std::size_t>(HorseKeys), still));
        m_horse.bones.push_back(horse);
        m_horse.actions.assign(HorseActions, {.repeats = true, .speed = 0.0f, .keyCount = HorseKeys});
        Data::Models::Mesh mesh;
        mesh.vertices = {{0, {0, 0, 0}}, {0, {1, 0, 0}}, {0, {0, 1, 0}}};
        mesh.normals = {{0, {0, 0, 1}, 0}};
        mesh.texCoords = {{0, 0}};
        mesh.triangles = {{3, {0, 1, 2, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}};
        mesh.textureName = "retrato.jpg";
        m_triangle.meshes.push_back(mesh);
    }

    [[nodiscard]] const Data::Models::Model* Find(Models::ModelId model) const override
    {
        const bool drawn = model == Tables::ModelIdOf(Pets::DarkHorseModel) ||
                           model == Tables::ModelIdOf(Tables::PlayerShadowModel) ||
                           model.Value() == Kernel::ClassPartModel(Kernel::BodyPart::Armor, PortraitClass);
        return drawn ? &m_triangle : nullptr;
    }
    [[nodiscard]] const Models::Skeleton* SkeletonOf(Models::ModelId model) const override
    {
        if (model == Tables::ModelIdOf(Tables::PlayerSkeletonModel))
            return &m_player;
        return model == Tables::ModelIdOf(Pets::DarkHorseModel) ? &m_horse : nullptr;
    }
    [[nodiscard]] std::span<const Render::TextureSlot>
    MeshTextures(Models::ModelId /*model*/) const override
    {
        return m_textures;
    }

private:
    Models::Skeleton m_player;
    Models::Skeleton m_horse;
    Data::Models::Model m_triangle;
    std::array<Render::TextureSlot, 1> m_textures{Render::TextureSlot{0x300}};
};
} // namespace Client::Tests
