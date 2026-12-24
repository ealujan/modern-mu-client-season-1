#include "Actors/Drawing/GameItemGlowSpecialDrawing.h"

#include "Tables/ItemCode.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Math/X87.h"
#include "Models/IModelLibrary.h"
#include "Math/OriginalRetainedMath.h"
#include "Models/Skinning.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Actors/Drawing/SkinnedMeshDraws.h"
#include "Kernel/WorldObject.h"
#include "Assets/TextureSlots.h"
#include "Tables/ModelSlot.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace Client::Actors::Drawing
{
namespace
{
namespace ItemModels = Tables::ItemModels;
using Tables::ItemCodeOf;
using Tables::ItemGroup;
using Tables::ModelOf;

using Result = Core::Expected<void, std::string>;
constexpr Render::TextureSlot ArmorChrome = Assets::TextureSlots::Bab2;
using Math::F32;
class EarlyItemRenderer
{
public:
    EarlyItemRenderer(Render::ModelBatch& batch, const Models::IModelLibrary& models, DrawnObject& input,
                      Core::Duration clock, std::span<const Models::SkinnedMesh> meshes,
                      const ItemDrawContext& drawContext)
        : object(input), context(drawContext), m_batch(batch), m_models(models), m_clock(clock), m_meshes(meshes)
    {
        time = drawContext.special && drawContext.special->worldClock
                   ? *drawContext.special->worldClock
                   : static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(clock).count());
    }
    void Store()
    {
        if (context.special && context.special->publishedObject)
            *context.special->publishedObject = object;
        if (context.modelState && object.unlitMesh)
            context.modelState->unlitMeshes[static_cast<std::int16_t>(object.model)] =
                static_cast<std::int8_t>(*object.unlitMesh);
    }
    void Color(const glm::vec3& value)
    {
        object.color = value;
        Store();
    }
    void Unlit(std::int16_t value)
    {
        object.unlitMesh = value;
        Store();
    }
    Result Pass(std::int16_t mesh, std::uint32_t flags, std::optional<Render::TextureSlot> texture = {},
                std::optional<float> alpha = {}, std::optional<std::int16_t> blend = {},
                std::optional<float> light = {})
    {
        auto layer = object;
        if (alpha)
            layer.alpha = *alpha;
        if (blend)
            layer.state.blendMesh = *blend;
        if (light)
            layer.state.light = *light;
        return DrawMeshPass(m_batch, m_models, layer, m_clock, m_meshes, mesh, flags, texture);
    }
    Core::Expected<double, std::string> Wave(float frequency, float multiplier, float offset)
    {
        const auto wave = Math::Detail::SineProductPC53(static_cast<double>(time) * frequency, multiplier);
        if (!wave)
            return Core::Unexpected(std::string("60b3d0: fase del pase especial fuera del perfil portable"));
        return *wave + offset;
    }
    DrawnObject& object;
    const ItemDrawContext& context;
    float time = 0;

private:
    Render::ModelBatch& m_batch;
    const Models::IModelLibrary& m_models;
    Core::Duration m_clock;
    std::span<const Models::SkinnedMesh> m_meshes;
};
Result Fenrir(EarlyItemRenderer& draw, int level)
{
    draw.Color(glm::vec3(1));
    draw.Unlit(0);
    if (auto result = draw.Pass(0, 2, {}, {}, std::int16_t{-1}); !result.HasValue())
        return result;
    if (level == 2 || level == 3)
    {
        if (auto result = draw.Pass(1, 2, {}, {}, std::int16_t{-1}); !result.HasValue())
            return result;
        if (level == 3)
            if (auto result = draw.Pass(2, 2, {}, {}, std::int16_t{-1}); !result.HasValue())
                return result;
        draw.Color({0.75f, 0.65f, 0.5f});
        if (auto result = draw.Pass(1, 0x44, ChromeTextureSlot, {}, std::int16_t{-1}); !result.HasValue())
            return result;
        if (level == 3)
            if (auto result = draw.Pass(2, 0x44, ChromeTextureSlot, {}, std::int16_t{-1}); !result.HasValue())
                return result;
    }
    draw.Unlit(-1);
    return {};
}
Result Scroll(EarlyItemRenderer& draw)
{
    draw.object.state.light = 1;
    draw.Store();
    const auto color = draw.object.color;
    draw.object.color = draw.object.vertexLight ? color : glm::vec3(1);
    if (auto result = draw.Pass(0, 2, {}, {}, std::int16_t{-1}); !result.HasValue())
        return result;
    draw.object.color = color;
    const auto wave = draw.Wave(0.001f, 0.5f, 0.5f);
    if (!wave.HasValue())
        return Core::Unexpected(wave.Error());
    draw.object.state.light = F32(wave.Value());
    draw.Store();
    if (auto result = draw.Pass(1, 0x42, {}, {}, std::int16_t{1}); !result.HasValue())
        return result;
    const auto result = draw.Pass(2, 0x42, {}, {}, std::int16_t{2}, F32(1.0 - draw.object.state.light));
    draw.object.color = color;
    return result;
}
Result EventItem(EarlyItemRenderer& draw, std::uint8_t packedLevel)
{
    const bool second = packedLevel == 15;
    draw.Color(second ? glm::vec3(0.5f, 0.3f, 0.2f) : glm::vec3(0.2f, 0.3f, 0.5f));
    if (auto result = draw.Pass(-1, 2); !result.HasValue())
        return result;
    draw.Color(second ? glm::vec3(1, 0.3f, 0.1f) : glm::vec3(0.1f, 0.3f, 1));
    if (auto result = draw.Pass(-1, 0x44); !result.HasValue())
        return result;
    return draw.Pass(-1, 0x48);
}
Result QuestColor(EarlyItemRenderer& draw, int level)
{
    if (level == 0)
        draw.Color({0, 0.5f, 1});
    else if (level == 1)
        draw.Color({1, 0.2f, 0});
    else if (level == 2)
        draw.Color({1, 0.8f, 0});
    else if (level == 3)
        draw.Color({0.6f, 0.8f, 0.4f});
    if (auto result = draw.Pass(-1, 8, ArmorChrome); !result.HasValue())
        return result;
    return draw.Pass(-1, 0x44, ArmorChrome);
}
Result RedBlueItem(EarlyItemRenderer& draw)
{
    draw.Color({0.9f, 0.1f, 0.1f});
    const auto wave = Math::Detail::SineProductPC53(static_cast<double>(draw.context.map) * 0.0001f, 1);
    if (!wave)
        return Core::Unexpected(std::string("60bd0f: fase de mapa inválida"));
    draw.object.state.uv = {F32(*wave), F32(static_cast<double>(draw.time) * -0.0005f)};
    draw.Unlit(0);
    if (auto result = draw.Pass(-1, 2, ChromeTextureSlot); !result.HasValue())
        return result;
    draw.Unlit(-1);
    draw.Color(glm::vec3(0.9f));
    return draw.Pass(-1, 2);
}
Result EarlyCase(EarlyItemRenderer& draw, int level, std::uint8_t packedLevel)
{
    switch (Number(Tables::ModelSlot{draw.object.model}))
    {
    case Number(ModelOf(ItemCodeOf(ItemGroup::Potions, 27))):
        return Fenrir(draw, level);
    case Number(ItemModels::ScrollOfFireBurst):
    case Number(ItemModels::ScrollOfSummon):
    case Number(ItemModels::ScrollOfCriticalDamage):
    case Number(ItemModels::ScrollOfElectricSpark):
        return Scroll(draw);
    case Number(ItemModels::Fruit):
        return QuestColor(draw, level);
    case Number(ItemModels::EventBloodCastle03):
        draw.Color(glm::vec3(0.9f));
        if (auto result = draw.Pass(-1, 2); !result.HasValue())
            return result;
        return draw.Pass(-1, 0x44, ArmorChrome, 0.5f);
    case Number(ItemModels::RingOfLordEvent00):
        draw.Color({0.3f, 0.8f, 1});
        if (auto result = draw.Pass(-1, 2, {}, {}, std::int16_t{-1}); !result.HasValue())
            return result;
        draw.Color({1, 0.8f, 0.3f});
        return draw.Pass(-1, 0x44, ArmorChrome, {}, std::int16_t{-1});
    case Number(ItemModels::MagicBox05):
        draw.Color({0.4f, 0.6f, 1});
        if (auto result = draw.Pass(-1, 1, {}, 1.0f, std::int16_t{0}, 1.0f); !result.HasValue())
            return result;
        return draw.Pass(-1, 0x44, {}, 1.0f, std::int16_t{0}, 1.0f);
    case Number(ItemModels::MagicBox04):
        return EventItem(draw, packedLevel);
    case Number(ItemModels::BloodBone):
        return RedBlueItem(draw);
    case Number(ItemModels::InvisibilityCloak):
    {
        draw.Color(glm::vec3(0.8f));
        const auto wave = draw.Wave(0.002f, 0.3f, 0.7f);
        if (!wave.HasValue())
            return Core::Unexpected(wave.Error());
        return draw.Pass(-1, 0x42, {}, 1.0f, std::int16_t{0}, F32(wave.Value()));
    }
    case Number(ItemModels::Spirit):
        if (auto result = draw.Pass(-1, 2); !result.HasValue())
            return result;
        if (level == 0 || level == 1)
        {
            if (level == 1)
                draw.Color({0.3f, 0.8f, 1});
            return draw.Pass(0, 0x42, {}, {}, std::int16_t{0});
        }
        return {};
    default:
        return {};
    }
}
} // namespace
Core::Expected<bool, std::string> DrawEarlyItemGlow(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                    DrawnObject& object, Core::Duration clock,
                                                    std::span<const Models::SkinnedMesh> meshes, int level,
                                                    std::uint8_t packedLevel, const ItemDrawContext& context)
{
    const Tables::ModelSlot type{object.model};
    const bool handled = type == ModelOf(ItemCodeOf(ItemGroup::Potions, 27)) ||
                         (type >= ItemModels::ScrollOfFireBurst && type <= ItemModels::ScrollOfElectricSpark) ||
                         type == ItemModels::Fruit || Number(type) == 0x2245 ||
                         (Number(type) == 0x2248 && level == 9) || (Number(type) == 0x2240 && level == 13) ||
                         (Number(type) == 0x223f && (packedLevel == 14 || packedLevel == 15)) ||
                         type == ItemModels::BloodBone || type == ItemModels::InvisibilityCloak ||
                         type == ItemModels::Spirit;
    if (!handled)
        return false;
    // Its passes go without the skin: the meshes it left are skinned on the CPU.
    if (context.special != nullptr && context.special->skin != nullptr)
        context.special->skin->SkinOnTheCpu();
    EarlyItemRenderer draw(batch, models, object, clock, meshes, context);
    const auto result = EarlyCase(draw, level, packedLevel);
    if (!result.HasValue())
        return Core::Unexpected(result.Error());
    return true;
}
} // namespace Client::Actors::Drawing
