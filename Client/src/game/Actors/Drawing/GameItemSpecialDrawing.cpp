#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Tables/ItemCode.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Math/X87.h"
#include "Render/ModelBatch.h"
#include "Models/IModelLibrary.h"
#include "Math/OriginalRetainedMath.h"
#include "Models/Skinning.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/GameItemGlowEffects.h"
#include "Actors/Drawing/ItemDrawing.h"
#include "Actors/Drawing/SkinnedMeshDraws.h"
#include "Particles/Sprites.h"
#include "Assets/TextureSlots.h"
#include "Tables/ModelSlot.h"
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <ratio>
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
constexpr std::int16_t Body = -1;
constexpr std::uint32_t Textured = 2;
constexpr float Slow = 0.0001f;
constexpr float Scroll = 0.0005f;
constexpr float PulseFrequency = 0.001f;
constexpr Render::TextureSlot ArmorChrome = Assets::TextureSlots::Bab2;
using Math::F32;
// Each pass's parameters are not stores. Only Store publishes the MOV and FSTP of 0x609640.
class ItemRenderer
{
public:
    ItemRenderer(Render::ModelBatch& batch, const Models::IModelLibrary& models, const DrawnObject& input,
                 float nativeClock, std::span<const Models::SkinnedMesh> meshes, const ItemSpecialDrawContext& context)
        : object(input), time(nativeClock), m_batch(batch), m_models(models),
          m_clock(
              std::chrono::duration_cast<Core::Duration>(std::chrono::duration<long double, std::milli>(nativeClock))),
          m_meshes(meshes), m_context(context)
    {
    }
    bool ModelHasMeshes() const
    {
        return !m_models.Find(Models::ModelId{object.model})->meshes.empty();
    }
    void Store()
    {
        if (m_context.publishedObject)
            *m_context.publishedObject = object;
    }
    void Color(glm::vec3 color)
    {
        object.color = color;
        Store();
    }
    void Unlit(std::int16_t mesh)
    {
        object.unlitMesh = mesh;
        Store();
    }
    float Product(float factor) const
    {
        return F32(static_cast<double>(time) * factor);
    }
    double WaveValue(float frequency, float amplitude, float bias = 0) const
    {
        const auto sine = Math::Detail::SineProductPC53(static_cast<double>(time) * frequency, amplitude);
        return sine ? *sine + bias : std::numeric_limits<double>::quiet_NaN();
    }
    float Wave(float frequency, float amplitude, float bias = 0) const
    {
        return F32(WaveValue(frequency, amplitude, bias));
    }
    Result Pass(std::int16_t mesh, std::uint32_t flags, std::optional<Render::TextureSlot> texture = {})
    {
        const auto result =
            DrawMeshPass(m_batch, m_models, object, m_clock, MeshesOnTheCpu(), mesh, flags, texture, &object.color);
        Store();
        return result;
    }
    // The default's RenderBody(flags), the one pass that may go as skinned draws.
    Result PlainBody(std::uint32_t flags)
    {
        const auto result = DrawMeshPass(m_batch, m_models, object, m_clock, m_meshes, Body, flags, std::nullopt,
                                         &object.color, std::nullopt, m_context.skin);
        Store();
        return result;
    }
    Result Layer(std::int16_t mesh, std::uint32_t flags, std::int16_t blend, float light, glm::vec2 uv,
                 std::optional<Render::TextureSlot> texture = {}, std::optional<float> alpha = {})
    {
        auto layer = object;
        layer.state.blendMesh = blend;
        layer.state.light = light;
        layer.state.uv = uv;
        if (alpha)
            layer.alpha = *alpha;
        const auto result =
            DrawMeshPass(m_batch, m_models, layer, m_clock, MeshesOnTheCpu(), mesh, flags, texture, &object.color);
        Store();
        return result;
    }
    Result Layer(std::int16_t mesh, std::uint32_t flags, std::int16_t blend,
                 std::optional<Render::TextureSlot> texture = {}, std::optional<float> alpha = {})
    {
        return Layer(mesh, flags, blend, object.state.light, object.state.uv, texture, alpha);
    }
    Result RandomMesh(std::int16_t mesh)
    {
        if (!m_context.random)
            return Core::Unexpected(std::string("609640: falta el CRT global de los UV"));
        // The first rand is V: the original's pushes go from right to left.
        const auto v = F32(static_cast<double>(m_context.random->Next() % 10) * 0.1f);
        const auto u = F32(static_cast<double>(m_context.random->Next() % 10) * 0.1f);
        return Layer(mesh, Textured, mesh, object.state.light, {u, v}, {}, 1.0f);
    }
    DrawnObject object;
    float time = 0;

private:
    // The meshes for a pass without the skin: those it left unskinned are skinned on the CPU first.
    [[nodiscard]] std::span<const Models::SkinnedMesh> MeshesOnTheCpu() const
    {
        if (m_context.skin != nullptr)
            m_context.skin->SkinOnTheCpu();
        return m_meshes;
    }

    Render::ModelBatch& m_batch;
    const Models::IModelLibrary& m_models;
    Core::Duration m_clock;
    std::span<const Models::SkinnedMesh> m_meshes;
    const ItemSpecialDrawContext& m_context;
};
Result ChromeWeapon(ItemRenderer& draw)
{
    const Tables::ModelSlot type{draw.object.model};
    if (auto result = draw.Layer(0, type == ItemModels::DivineScepterOfArchangel ? 2u : 0xau,
                                 type == ItemModels::DivineScepterOfArchangel ? -1 : 0);
        !result.HasValue())
        return result;
    auto uv = draw.object.state.uv;
    uv.y = draw.Product(type == ItemModels::DivineSwordOfArchangel ? Slow : -Slow);
    const auto alpha = (type == ItemModels::DivineStaffOfArchangel || type == ItemModels::DivineCrossbowOfArchangel)
                           ? 1
                           : draw.object.alpha;
    if (auto result = draw.Layer(0, 0x12, 0, draw.object.state.light, uv, ChromeTextureSlot, alpha); !result.HasValue())
        return result;
    if (type != ItemModels::DivineScepterOfArchangel)
        return draw.Layer(1, Textured, type == ItemModels::DivineSwordOfArchangel ? 0 : -1);
    return {};
}
Result DrawArmorChrome(ItemRenderer& draw)
{
    const auto color = draw.object.color;
    switch (draw.object.model & 0x1ff)
    {
    case 0x26:
        draw.Color({F32(static_cast<double>(color.r) * 0.85f), F32(static_cast<double>(color.g) * 0.85f),
                    F32(static_cast<double>(color.b) * 1.2f)});
        break;
    case 0x29:
        draw.Color({F32(static_cast<double>(color.r) * 0.3f), F32(static_cast<double>(color.g) * 0.8f), color.g});
        break;
    default:
        break;
    }
    if (auto result = draw.Pass(Body, 6, ArmorChrome); !result.HasValue())
        return result;
    draw.Color(color);
    return draw.Pass(Body, Textured);
}
Result Staff(ItemRenderer& draw)
{
    auto& state = draw.object.state;
    switch (Number(Tables::ModelSlot{draw.object.model}))
    {
    case Number(ItemModels::BattleScepter):
        state.light = draw.Wave(PulseFrequency, 0.6f, 0.4f);
        draw.Store();
        if (auto result = draw.Pass(Body, Textured); !result.HasValue())
            return result;
        return draw.Layer(0, Textured, 0);
    case Number(ItemModels::MasterScepter):
        if (auto result = draw.Pass(Body, Textured); !result.HasValue())
            return result;
        draw.Color({0.1f, 0.3f, 1});
        state.blendMesh = 0;
        state.light = draw.Wave(PulseFrequency, 0.6f, 0.4f);
        draw.Store();
        if (auto result = draw.Layer(0, Textured, 0); !result.HasValue())
            return result;
        draw.Color({0.6f, 0.8f, 1});
        state.blendMesh = 1;
        state.light = 1;
        draw.Store();
        return draw.Layer(1, Textured, 1, 1, {state.uv.x, draw.Product(0.0003f)}, ChromeTextureSlot);
    case Number(ItemModels::GreatScepter):
        state.light = 1;
        state.hiddenMesh = 2;
        state.blendMesh = 2;
        draw.Store();
        if (auto result = draw.Pass(Body, Textured); !result.HasValue())
            return result;
        return draw.Layer(2, Textured, 2, 1, glm::vec2(draw.Product(Scroll)));
    default:
        state.light = 1;
        state.uv.x = draw.Product(0.0008f);
        draw.Store();
        if (auto result = draw.Pass(Body, Textured); !result.HasValue())
            return result;
        state.light = draw.Wave(PulseFrequency, 0.3f, 0.7f);
        draw.Store();
        return draw.Layer(1, 0x44, 0, state.light, {0, state.uv.y});
    }
}
Result Sword(ItemRenderer& draw)
{
    if (auto result = draw.Pass(Body, Textured); !result.HasValue())
        return result;
    if (Tables::ModelSlot{draw.object.model} == ItemModels::KnightBlade)
    {
        if (auto result = draw.Layer(2, Textured, 2, draw.Wave(0.0008f, 0.7f, 0.5f), draw.object.state.uv);
            !result.HasValue())
            return result;
        if (auto result = draw.Layer(1, Textured, 1); !result.HasValue())
            return result;
        // glColor3f does not write model+0x48; RenderMesh keeps its authority over the color.
        return draw.Layer(3, 0x44, 3, draw.object.state.light, {draw.Product(Slow), draw.Product(Scroll)});
    }
    if (auto result = draw.Layer(0, Textured, 0, draw.object.state.light, glm::vec2(draw.Product(Scroll)), {}, 1.0f);
        !result.HasValue())
        return result;
    draw.object.state.hiddenMesh = 0;
    draw.Store();
    draw.Unlit(1);
    return draw.Layer(1, Textured, -1, draw.object.state.light, {draw.object.state.uv.x, draw.Product(Scroll)});
}
Result BrightGroup(ItemRenderer& draw)
{
    draw.Color(glm::vec3(0.7f));
    draw.Unlit(0);
    if (auto result = draw.Pass(0, Textured); !result.HasValue())
        return result;
    const Tables::ModelSlot type{draw.object.model};
    if (type == ItemModels::BoneBlade)
    {
        draw.Color({1, 0.7f, 0.4f});
        const auto offset = F32(static_cast<double>(ItemClockWord(draw.time) % 4000) * 0.0004f - 0.7f);
        if (auto result = draw.Layer(0, 0x42, draw.object.state.blendMesh, draw.object.state.light,
                                     {offset, draw.object.state.uv.y}, Render::TextureSlot{0x6b3});
            !result.HasValue())
            return result;
        draw.Color(glm::vec3(0.7f));
    }
    else
    {
        const auto period = type == ItemModels::GrandViperStaff ? 2000 : 4000;
        const auto offset = F32(static_cast<double>(ItemClockWord(draw.time) % period) * 0.0002f - 0.3f);
        if (auto result = draw.Layer(
                0, 0x42, draw.object.state.blendMesh, draw.object.state.light, glm::vec2(offset),
                Render::TextureSlot{static_cast<std::uint16_t>(type == ItemModels::GrandViperStaff ? 0x6b4 : 0x6b2)});
            !result.HasValue())
            return result;
    }
    draw.Unlit(-1);
    return {};
}
Result Bow(ItemRenderer& draw)
{
    const auto uv = draw.object.state.uv;
    const auto light = draw.object.state.light;
    if (Tables::ModelSlot{draw.object.model} == ItemModels::GreatReignCrossbow)
    {
        const auto color = draw.object.color;
        draw.Color({F32(static_cast<double>(color.r) * 0.8f), 0, F32(static_cast<double>(color.b) * 0.8f)});
        if (auto result = draw.Layer(0, 0x12, 0, light, {draw.Product(-0.0002f), uv.y}, ChromeTextureSlot, 1.0f);
            !result.HasValue())
            return result;
        draw.Color(color);
        if (auto result = draw.Layer(0, 0x44, 0, ArmorChrome, 1.0f); !result.HasValue())
            return result;
        draw.Color(color);
        return draw.Pass(Body, Textured);
    }
    const auto pulse = draw.Wave(0.002f, 0.3f, 0.5f);
    for (const auto mesh : {std::int16_t{0}, std::int16_t{1}, std::int16_t{2}, std::int16_t{6}})
        if (auto result = draw.Layer(mesh, Textured, -1, {}, 1.0f); !result.HasValue())
            return result;
    if (auto result = draw.Layer(3, Textured, 3, pulse, uv, {}, 1.0f); !result.HasValue())
        return result;
    if (auto result = draw.Layer(4, Textured, 4, pulse, uv, {}, 1.0f); !result.HasValue())
        return result;
    return draw.Layer(5, Textured, -1, {}, 1.0f);
}
Result Orb(ItemRenderer& draw, const ItemSpecialDrawContext& context)
{
    const auto uv = draw.object.state.uv;
    draw.Unlit(1);
    if (auto result = draw.Layer(1, Textured, -1, draw.object.state.light, {uv.x, draw.Product(Scroll)}, {}, 1.0f);
        !result.HasValue())
        return result;
    draw.Unlit(-1);
    if (Tables::ModelSlot{draw.object.model} == ItemModels::LostMap)
        return draw.Layer(0, Textured, -1, {}, 1.0f);
    draw.Color({1, 0.5f, 0});
    if (!context.pulse)
        return Core::Unexpected(std::string("60a444: falta el pulso global 6c9de4/6c9de8"));
    auto& pulse = *context.pulse;
    if (pulse.x > 1)
        pulse = {1, -0.01f};
    else if (!(pulse.x >= 0.01f))
        pulse = {0.01f, 0.01f};
    if (auto result = draw.Layer(2, Textured, 2, pulse.x, uv, {}, 1.0f); !result.HasValue())
        return result;
    pulse.x = F32(static_cast<double>(pulse.x) + pulse.y);
    draw.Color(glm::vec3(1));
    if (auto result = draw.Layer(0, Textured, -1, {}, 1.0f); !result.HasValue())
        return result;
    return draw.Layer(0, 0x44, -1, {}, 0.3f);
}
Result Shield(ItemRenderer& draw, std::uint32_t flags)
{
    if (auto result = draw.Pass(Body, flags); !result.HasValue())
        return result;
    if (Tables::ModelSlot{draw.object.model} == ItemModels::StaffOfKundun)
    {
        if (auto result = draw.Layer(1, 0x44, 1, 0.2f, draw.object.state.uv); !result.HasValue())
            return result;
        if (auto result = draw.Layer(0, 0x42, 0, draw.Wave(0.005f, 1), draw.object.state.uv); !result.HasValue())
            return result;
        return draw.Layer(0, 0x1040, 0);
    }
    if (auto result = draw.Layer(1, 0x42, 1, 1, draw.object.state.uv); !result.HasValue())
        return result;
    return draw.Layer(3, 0x42, 3, 1, draw.object.state.uv);
}
Result Wing(ItemRenderer& draw)
{
    const auto color = draw.object.color;
    const auto uv = draw.object.state.uv;
    const auto light = draw.object.state.light;
    if (Tables::ModelSlot{draw.object.model} == ItemModels::GrandSoulShield)
    {
        draw.Color(color * 0.3f);
        if (auto result = draw.Layer(2, 1, -1, {}, 1.0f); !result.HasValue())
            return result;
        draw.Color(color);
        if (auto result = draw.Layer(2, 0x44, 2, light, {uv.x, draw.Product(0.01f)}, ChromeTextureSlot, 1.0f);
            !result.HasValue())
            return result;
        if (auto result = draw.Layer(0, Textured, -1, {}, 1.0f); !result.HasValue())
            return result;
        if (auto result = draw.RandomMesh(1); !result.HasValue())
            return result;
        draw.Color(glm::vec3(F32(draw.WaveValue(PulseFrequency, 0.4f, 0.6f) * color.r)));
        return draw.Layer(2, 0x42, 2, light, {draw.Product(Slow), draw.Product(Scroll)}, {}, 1.0f);
    }
    if (auto result = draw.Layer(1, Textured, -1, {}, 0.8f); !result.HasValue())
        return result;
    if (auto result = draw.Layer(3, Textured, -1, {}, 0.5f); !result.HasValue())
        return result;
    if (auto result = draw.Layer(0, Textured, -1, {}, 1.0f); !result.HasValue())
        return result;
    if (auto result = draw.Layer(2, Textured, 2, light, {draw.Product(Scroll), uv.y}, {}, 1.0f); !result.HasValue())
        return result;
    return draw.RandomMesh(3);
}
Result SpecialArmor(ItemRenderer& draw, const ItemSpecialDrawContext& context)
{
    if (Tables::ModelSlot{draw.object.model} == ItemModels::PlateArmor)
    {
        if (!context.privateBoneOrigin)
            return Core::Unexpected(std::string("60acd9: falta la matriz privada del casco"));
        const auto position = context.privateBoneOrigin();
        if (!position.HasValue())
            return Core::Unexpected(position.Error());
        if (!context.objectLight)
            return Core::Unexpected(std::string("60ad23: falta la luz retenida del objeto"));
        *context.objectLight = {0.4f, 0.6f, 0.8f};
        if (!context.sprites)
            return Core::Unexpected(std::string("60ad3d: falta el pool de sprites del casco"));
        context.sprites->Create(0x5ac, position.Value(), 6, *context.objectLight, 0.5f, 0);
        const auto pulse = draw.WaveValue(0.05f, 0.4f, 0.9f);
        *context.objectLight = {F32(pulse * 0.3f), F32(pulse * 0.5f), F32(pulse * 0.8f)};
        context.sprites->Create(0x5ac, position.Value(), 2, *context.objectLight, 0, 0);
    }
    const auto color = draw.object.color;
    draw.Color({0.9f, 0.7f, 1});
    if (auto result = draw.Pass(0, Textured); !result.HasValue())
        return result;
    if (auto result = draw.Layer(0, 0x44, 1, Render::TextureSlot{0x68f}); !result.HasValue())
        return result;
    if (auto result = draw.Layer(0, 0x48, 1, Render::TextureSlot{0x68f}); !result.HasValue())
        return result;
    draw.Color(color);
    return {};
}
Result PurpleHelper(ItemRenderer& draw)
{
    draw.Color({0.8f, 0.6f, 1});
    if (auto result = draw.Layer(Body, 0x44, draw.object.state.blendMesh, 0.5f, draw.object.state.uv, ArmorChrome);
        !result.HasValue())
        return result;
    draw.Color(glm::vec3(1));
    return draw.Pass(Body, Textured);
}

Result PulsingSword(ItemRenderer& draw)
{
    if (auto result = draw.Layer(3, Textured, -1, {}, 1.0f); !result.HasValue())
        return result;
    if (auto result = draw.Layer(1, Textured, -1, {}, 1.0f); !result.HasValue())
        return result;
    if (auto result =
            draw.Layer(1, Textured, 1, draw.object.state.light, draw.object.state.uv, {}, draw.Wave(0.01f, 1));
        !result.HasValue())
        return result;
    if (auto result = draw.Layer(0, 6, 0, draw.object.state.light,
                                 {draw.object.state.uv.x, draw.Product(PulseFrequency)}, ChromeTextureSlot, 1.0f);
        !result.HasValue())
        return result;
    draw.Color(glm::vec3(F32(draw.WaveValue(PulseFrequency, 1, 1) * 0.5f * draw.object.color.r)));
    return draw.Layer(2, 0x42, 2, draw.object.state.light, {draw.Product(Slow), draw.Product(-Scroll)}, {}, 1.0f);
}

Result ScrollingSpear(ItemRenderer& draw, std::uint32_t flags)
{
    if (auto result = draw.Pass(Body, flags); !result.HasValue())
        return result;
    return draw.Layer(1, Textured, 1, draw.object.state.light, {draw.Product(Slow), draw.Product(Scroll)}, {}, 1.0f);
}

Result PulsingStaff(ItemRenderer& draw, std::uint32_t flags)
{
    {
        const auto red = draw.object.color.r;
        if (auto result = draw.Pass(Body, flags); !result.HasValue())
            return result;
        draw.Color(glm::vec3(F32(draw.WaveValue(PulseFrequency, 0.5f, 0.3f) * red)));
        return draw.Layer(2, Textured, 2, draw.object.state.light,
                          {draw.Product(PulseFrequency), draw.Product(-Scroll)}, {}, 1.0f);
    }
}

Result PetChrome(ItemRenderer& draw, std::uint32_t flags)
{
    const Tables::ModelSlot type{draw.object.model};
    if (auto result = draw.Pass(Body, flags); !result.HasValue())
        return result;
    draw.Color(type == ItemModels::DarkHorse ? glm::vec3{0.8f, 0.4f, 0.1f} : glm::vec3{0.3f, 0.8f, 1});
    return draw.Pass(type == ItemModels::DarkHorse ? Body : 0, 0x44);
}

Result TranslucentSword(ItemRenderer& draw)
{
    draw.Color(glm::vec3(1));
    if (auto result = draw.Pass(Body, Textured); !result.HasValue())
        return result;
    if (auto result = draw.Layer(0, Textured, 0, draw.object.state.light, glm::vec2(draw.object.state.uv.x));
        !result.HasValue())
        return result;
    {
        const auto pulse = draw.WaveValue(0.0015f, 0.03f, 0.3f);
        draw.Color({F32(pulse), F32(pulse), F32(pulse + 0.1f)});
    }
    if (auto result = draw.Layer(2, Textured, -2, draw.object.state.light, glm::vec2(draw.object.state.uv.x));
        !result.HasValue())
        return result;
    draw.object.alpha = 0.5f;
    draw.Store();
    draw.Color({0.4f, 0.4f, 0.8f});
    return draw.Layer(1, Textured, -2, draw.object.state.light, glm::vec2(draw.object.state.uv.x));
}

Result EffectChrome(ItemRenderer& draw, std::uint32_t flags)
{
    // 0x60a98d: a model loaded with zero meshes goes through the default, without the RGB stores.
    if (!draw.ModelHasMeshes())
        return draw.Pass(Body, flags);
    if (auto result = draw.Pass(Body, Textured); !result.HasValue())
        return result;
    if ((flags & 4) == 0)
        return {};
    draw.Color({0.75f, 0.55f, 0.5f});
    if (auto result = draw.Pass(0, 0x1040); !result.HasValue())
        return result;
    draw.Color(glm::vec3(1));
    return draw.Pass(0, 0x46);
}

Result SelectedHelper(ItemRenderer& draw)
{
    const Tables::ModelSlot type{draw.object.model};
    {
        const auto hidden = draw.object.state.hiddenMesh;
        if (hidden != 0 && hidden != 1)
            return {};
        const std::int16_t mesh = hidden == 1 ? 0 : 1;
        draw.Color(glm::vec3(1));
        if (auto result = draw.Layer(mesh, Textured, draw.object.state.blendMesh, {}, 1.0f); !result.HasValue())
            return result;
        if (type == ItemModels::ContractSummon)
            return {};
        draw.Color({0.1f, 0.5f, 1});
        if (auto result = draw.Layer(mesh, 0x48, draw.object.state.blendMesh, {}, 1.0f); !result.HasValue())
            return result;
        return draw.Layer(mesh, 0x44, draw.object.state.blendMesh, {}, 1.0f);
    }
}

Result BlueHelper(ItemRenderer& draw)
{
    draw.Color(glm::vec3(1));
    if (auto result = draw.Layer(0, Textured, draw.object.state.blendMesh, {}, 1.0f); !result.HasValue())
        return result;
    draw.Color({0, 0.5f, 1});
    return draw.Layer(1, 0x44, draw.object.state.blendMesh, {}, 1.0f);
}
Result Dispatch(ItemRenderer& draw, const ItemSpecialDrawContext& context)
{
    const Tables::ModelSlot type{draw.object.model};
    const auto flags = context.flags;
    switch (Number(type))
    {
    case Number(ItemModels::StormCrowArmor):
    case Number(ItemModels::StormCrowPants):
    case Number(ItemModels::StormCrowGloves):
    case Number(ItemModels::StormCrowBoots):
    case Number(ItemModels::ThunderHawkArmor):
    case Number(ItemModels::ThunderHawkPants):
    case Number(ItemModels::ThunderHawkGloves):
    case Number(ItemModels::ThunderHawkBoots):
    case Number(ItemModels::HurricaneArmor):
    case Number(ItemModels::HurricanePants):
    case Number(ItemModels::HurricaneGloves):
    case Number(ItemModels::HurricaneBoots):
        return DrawArmorChrome(draw);
    case Number(ItemModels::DivineSwordOfArchangel):
    case Number(ItemModels::DivineStaffOfArchangel):
    case Number(ItemModels::DivineCrossbowOfArchangel):
    case Number(ItemModels::DivineScepterOfArchangel):
        return ChromeWeapon(draw);
    case Number(ItemModels::BattleScepter):
    case Number(ItemModels::MasterScepter):
    case Number(ItemModels::GreatScepter):
    case Number(ItemModels::LordScepter):
        return Staff(draw);
    case Number(ItemModels::KnightBlade):
    case Number(ItemModels::DarkReignBlade):
        return Sword(draw);
    case Number(ItemModels::SylphWindBow):
    case Number(ItemModels::GrandViperStaff):
    case Number(ItemModels::SoleyScepter):
    case Number(ItemModels::BoneBlade):
        return BrightGroup(draw);
    case Number(ItemModels::GreatReignCrossbow):
    case Number(ItemModels::ArrowViperBow):
        return Bow(draw);
    case Number(ItemModels::LostMap):
    case Number(ItemModels::SymbolOfKundun):
        if (type == ItemModels::SymbolOfKundun)
            draw.Color(glm::vec3(1));
        return Orb(draw, context);
    case Number(ItemModels::StaffOfKundun):
    case Number(ItemModels::GreatLordScepter):
        return Shield(draw, flags);
    case Number(ItemModels::GrandSoulShield):
    case Number(ItemModels::ElementalShield):
        return Wing(draw);
    case Number(ItemModels::WingsOfDarkness):
        return PurpleHelper(draw);
    case Number(ItemModels::RuneBlade):
        return PulsingSword(draw);
    case Number(ItemModels::DragonSpear):
        return ScrollingSpear(draw, flags);
    case Number(ModelOf(ItemCodeOf(ItemGroup::Maces, 7))):
        return PulsingStaff(draw, flags);
    case Number(ItemModels::DarkHorse):
    case Number(ItemModels::DarkRaven):
        return PetChrome(draw, flags);
    case Number(ItemModels::ExplosionBlade):
        return TranslucentSword(draw);
    case Number(ItemModels::BattleBow):
        if ((flags & 0x100) != 0)
        {
            draw.Color(glm::vec3(0.1f));
            return draw.Pass(Body, flags - 0x100);
        }
        break;
    case Number(ChaosCastleBodyModel):
        return EffectChrome(draw, flags);
    case Number(ItemModels::SiegePotion):
    case Number(ItemModels::ContractSummon):
        return SelectedHelper(draw);
    case Number(ItemModels::OrderGuardianLifeStone):
        return BlueHelper(draw);
    default:
        break;
    }
    if (context.objectFlags == 0x102 &&
        (type == ItemModels::PlateHelm || type == ItemModels::PlateArmor || type == ItemModels::PlatePants ||
         type == ItemModels::PlateGloves || type == ItemModels::PlateBoots))
        return SpecialArmor(draw, context);
    return draw.PlainBody(flags);
}
} // namespace
Core::Expected<void, std::string> DrawSpecialItemMeshes(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                        const DrawnObject& object, Core::Duration frameClock,
                                                        std::span<const Models::SkinnedMesh> meshes,
                                                        const ItemSpecialDrawContext& context)
{
    const auto* model = models.Find(Models::ModelId{object.model});
    if (!model)
        return Core::Unexpected(std::format("609640: falta el modelo {:#x}", object.model));
    const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(frameClock).count();
    const float nativeClock = context.worldClock.value_or(static_cast<float>(milliseconds));
    using Milliseconds = std::chrono::duration<long double, std::milli>;
    constexpr auto LowestClock = std::chrono::duration_cast<Milliseconds>(Core::Duration::min()).count();
    constexpr auto HighestClock = std::chrono::duration_cast<Milliseconds>(Core::Duration::max()).count();
    if (!std::isfinite(nativeClock) || nativeClock < LowestClock || nativeClock > HighestClock)
        return Core::Unexpected(std::string("609640: reloj fuera del perfil portable"));
    ItemRenderer draw(batch, models, object, nativeClock, meshes, context);
    return Dispatch(draw, context);
}
} // namespace Client::Actors::Drawing
