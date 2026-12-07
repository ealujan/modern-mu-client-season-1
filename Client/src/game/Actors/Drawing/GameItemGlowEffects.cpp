#include "Actors/Drawing/GameItemGlowEffects.h"

#include "Tables/ItemCode.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Math/Ftol.h"
#include "Math/X87.h"
#include "Math/OriginalRetainedMath.h"
#include "Math/OriginalRotation.h"
#include "Models/Shine.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Kernel/JointRequest.h"
#include "Kernel/WorldObject.h"
#include "Particles/Sprites.h"
#include "Tables/ModelSlot.h"

#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float2.hpp>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ratio>
#include <span>
#include <string>

namespace Client::Actors::Drawing
{
// 0x69fd3c: the callers keep EAX, not a host int32 conversion.
std::int32_t ItemClockWord(float time)
{
    return Math::FtolLow(static_cast<double>(time));
}
namespace
{
namespace ItemModels = Tables::ItemModels;

using Result = Core::Expected<void, std::string>;
using Math::F32;
float Time(Core::Duration clock, const ItemDrawContext& context)
{
    if (context.special && context.special->worldClock)
        return *context.special->worldClock;
    return static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(clock).count());
}
Core::Expected<double, std::string> Wave(float time, float frequency, float multiplier, float offset)
{
    const auto value = Math::Detail::SineProductPC53(static_cast<double>(time) * frequency, multiplier);
    if (!value)
        return Core::Unexpected(std::string("60b3d0: fase del brillo fuera del perfil portable"));
    return *value + offset;
}
void Publish(const DrawnObject& object, const ItemDrawContext& context, std::optional<float> alpha)
{
    if (context.special && context.special->publishedObject)
    {
        *context.special->publishedObject = object;
        if (alpha)
            context.special->publishedObject->alpha = *alpha;
    }
    if (context.modelState && object.unlitMesh)
        context.modelState->unlitMeshes[static_cast<std::int16_t>(object.model)] =
            static_cast<std::int8_t>(*object.unlitMesh);
}
Core::Expected<glm::vec3, std::string> Point(const DrawnObject& object, const ItemDrawContext& context,
                                             std::size_t bone, const glm::vec3& offset, bool translated)
{
    if (!context.poseBones)
        return Core::Unexpected(std::string("4ec110: falta el préstamo de huesos retenidos del brillo"));
    const auto bones = context.poseBones();
    if (bone >= bones.size())
        return Core::Unexpected(std::string("4ec110: el hueso del brillo excede el scratch retenido"));
    const auto matrix = Math::OriginalMatrixOf(bones[bone]);
    if (translated)
        return Math::OriginalTransformPosition(matrix, offset, object.transform.scale, object.transform.position);
    auto result = Math::OriginalVectorTransform(offset, matrix);
    for (int component = 0; component < 3; ++component)
        result[component] = F32(static_cast<double>(result[component]) + object.transform.position[component]);
    return result;
}
Result Sprite(const ItemDrawContext& context, std::uint16_t texture, const glm::vec3& position, float scale,
              const glm::vec3& light)
{
    if (!context.special || !context.special->sprites)
        return Core::Unexpected(std::string("5491e0: falta el pool de sprites del brillo"));
    static_cast<void>(context.special->sprites->Create(texture, position, scale, light, 0, 0));
    return {};
}
Result SmallGlow(DrawnObject& object, float time, const ItemDrawContext& context)
{
    const bool second = object.model == 0x2247;
    if (second)
    {
        object.unlitMesh = std::int16_t{0}; // 0x60bf3e: model+0x88 before FSIN, object+0x70 and the bones and pool.
        Publish(object, context, {});
    }
    const auto wave = Wave(time, 0.002f, 0.35f, 0.65f);
    if (!wave.HasValue())
        return Core::Unexpected(wave.Error());
    const float pulse = F32(wave.Value()); // 0x60be4f/0x60bf68: the store comes before the color's products.
    if (second)
    {
        const auto clockInteger = ItemClockWord(-time);
        object.state.uv.y = F32(static_cast<double>(clockInteger % 4000) * 0.00025f);
        Publish(object, context, {});
    }
    const auto point = Point(object, context, 0, second ? glm::vec3(0, -5, -15) : glm::vec3(0, 0, 15), false);
    if (!point.HasValue())
        return Core::Unexpected(point.Error());
    const float low = F32(static_cast<double>(pulse) * 0.32f);
    const float high = F32(static_cast<double>(pulse) * 2);
    return Sprite(context, 0x5c6, point.Value(), F32(static_cast<double>(pulse) * 0.8f + (second ? 2.5f : 2.0f)),
                  second ? glm::vec3(high, low, low) : glm::vec3(low, low, high));
}
Result PairedGlow(const DrawnObject& object, float time, const ItemDrawContext& context)
{
    const auto wave = Wave(time, 0.002f, 0.35f, 0.65f);
    if (!wave.HasValue())
        return Core::Unexpected(wave.Error());
    const auto pulse = wave.Value();
    const glm::vec3 light{F32(pulse * 2), F32(pulse * 0.32f), F32(pulse * 0.32f)};
    const std::size_t first = Tables::ModelSlot{object.model} == ItemModels::DevilsKey ? 1 : 9;
    for (std::size_t bone = first; bone < first + 2; ++bone)
    {
        const auto point = Point(object, context, bone, {}, false);
        if (!point.HasValue())
            return Core::Unexpected(point.Error());
        if (auto result = Sprite(context, 0x5c6, point.Value(), F32(pulse * 0.8f), light); !result.HasValue())
            return result;
    }
    return {};
}
Result Joint(const DrawnObject& object, const ItemDrawContext& context, glm::vec3& first, glm::vec3& second,
             std::int32_t type, std::int32_t subtype, float scale)
{
    if (!context.createJoint)
        return Core::Unexpected(std::string("530860: falta el creador de joints del brillo"));
    auto angles = object.transform.angles;
    const Kernel::JointRequest request{type, first, second, angles, subtype, context.ownerContext, scale, -1, 0, 0, -1};
    return context.createJoint(request);
}
Result BeamPair(const DrawnObject& object, const ItemDrawContext& context, std::size_t firstBone,
                std::size_t secondBone, float size)
{
    const auto a = Point(object, context, firstBone, {}, true);
    if (!a.HasValue())
        return Core::Unexpected(a.Error());
    const auto b = Point(object, context, secondBone, {}, true);
    if (!b.HasValue())
        return Core::Unexpected(b.Error());
    auto first = a.Value(), second = b.Value();
    if (auto result = Joint(object, context, first, second, 0x614, 14, size); !result.HasValue())
        return result;
    if (auto result = Joint(object, context, second, first, 0x613, 4, F32(static_cast<double>(size) + 5));
        !result.HasValue())
        return result;
    return Sprite(context, 0x62b, second, F32(static_cast<double>(size) * 0.035714287f), {0.6f, 0.3f, 0.8f});
}
Result HelperBeams(const DrawnObject& object, float time, const ItemDrawContext& context)
{
    const auto wave = Wave(time, 0.004f, 1, 1);
    if (!wave.HasValue())
        return Core::Unexpected(wave.Error());
    const float size = F32(wave.Value() * 0.3f * 10 + 20);
    for (std::size_t first = 30; first > 25; --first)
        if (auto result = BeamPair(object, context, first, first - 8, size); !result.HasValue())
            return result;
    for (std::size_t first = 7, second = 11; first > 2; --first, ++second)
        if (auto result = BeamPair(object, context, second, first, size); !result.HasValue())
            return result;
    return {};
}
Result StateLight(DrawnObject& object, float time, const ItemDrawContext& context)
{
    std::optional<Core::Expected<double, std::string>> light;
    if (Tables::ModelSlot{object.model} == ItemModels::WingsOfSoul)
        light = Wave(time, 0.001f, 1, 1.1f);
    else if (Tables::ModelSlot{object.model} == ItemModels::WingsOfDragon)
        light = Wave(time, 0.001f, 0.25f, 0.25f);
    else if (Tables::ModelSlot{object.model} == ItemModels::StaffOfKundun)
        light = Wave(time, 0.004f, 0.3f, 0.7f);
    else if (Tables::ModelSlot{object.model} == ItemModels::RedSpiritHelm ||
             Tables::ModelSlot{object.model} == ItemModels::RedSpiritPants)
        light = Wave(time, 0.001f, 0.4f, 0.6f);
    if (light)
    {
        if (!light->HasValue())
            return Core::Unexpected(light->Error());
        object.state.light = F32(light->Value());
        Publish(object, context, {});
    }
    if (Tables::ModelSlot{object.model} == ItemModels::DivineHelm ||
        Tables::ModelSlot{object.model} == ItemModels::DivineGloves ||
        Tables::ModelSlot{object.model} == ItemModels::DivineBoots)
    {
        object.state.light = 1;
        Publish(object, context, {});
    }
    return {};
}
} // namespace
ItemShineClock ItemShineClockOf(Models::ShinePass pass, Core::Duration clock)
{
    const float time = static_cast<float>(std::chrono::duration<double, std::milli>(clock).count());
    ItemShineClock shine;
    shine.word = ItemClockWord(time);
    shine.t = F32(static_cast<double>(shine.word % 10000) * 0.0001f);
    if (pass != Models::ShinePass::Chrome4 && pass != Models::ShinePass::Chrome5)
        return shine;
    // CoreDuration is finite and bounded: both arguments are within |a| < 2^63.
    shine.chrome4Cosine = F32(*Math::Detail::CosineProductPC53(static_cast<double>(time) * 0.001f, 1));
    shine.chrome4Sine = F32(*Math::Detail::SineProductPC53(static_cast<double>(time) * 0.002f, 1));
    return shine;
}

glm::vec2 ItemShineTexCoords(Models::ShinePass pass, const glm::vec3& normal, const ItemShineClock& clock)
{
    const std::int32_t word = clock.word;
    const float t = clock.t;
    const double nx = normal.x, ny = normal.y, nz = normal.z;
    using Models::ShinePass;
    switch (pass)
    {
    case ShinePass::Shiny:
        return {F32(nz * 0.5f + 0.2f), F32((ny + 1) * 0.5f)};
    case ShinePass::Chrome:
        return {F32(nz * 0.5f + t), F32(ny * 0.5f + static_cast<double>(t) * 2)};
    case ShinePass::Chrome2:
    {
        const float f = F32(static_cast<double>(word % 5000) * 0.00024f - 0.4f);
        return {F32((nz + nx) * 0.8f + static_cast<double>(f) * 2), F32(nx + ny + static_cast<double>(f) * 3)};
    }
    case ShinePass::Chrome3:
    {
        const double dot = nz * -0.8f + nx * 0 + ny * -0.1f;
        return {F32(dot), F32(1 - dot)};
    }
    case ShinePass::Chrome4:
    {
        const float c = clock.chrome4Cosine;
        const float sine = clock.chrome4Sine;
        const double sum = static_cast<double>(c) * nx + static_cast<double>(sine) * ny + nz;
        const float u = F32(sum); // 0x4ed1fb: a spill the last FADD reads again.
        return {F32(static_cast<double>(sine) * 3 + ny * 0.5f + u),
                F32((1 - sum) - (nz * 0.5f + static_cast<double>(t) * 3))};
    }
    case ShinePass::Chrome5:
    {
        // 0x4ed25e..0x4ed2b2: v subtracts nz · 2.5f (0x6b89a8) and t; u adds s · 5f (0x6b87f8) and ny · 3f to the
        // spill.
        const float c = clock.chrome4Cosine;
        const float sine = clock.chrome4Sine;
        const double sum = static_cast<double>(c) * nx + static_cast<double>(sine) * ny + nz;
        const float u = F32(sum); // 0x4ed26e: a spill the last FADD reads again.
        return {F32(static_cast<double>(sine) * 5 + ny * 3 + u), F32((1 - sum) - (nz * 2.5f + static_cast<double>(t)))};
    }
    }
    return {};
}

Core::Expected<void, std::string> PrepareItemGlowEffects(DrawnObject& object, Core::Duration clock, std::uint8_t level,
                                                         const ItemDrawContext& context,
                                                         std::optional<float>& storedAlpha)
{
    const float time = Time(clock, context);
    if (object.model == 0x2246 || object.model == 0x2247)
        return SmallGlow(object, time, context);
    if (Tables::ModelSlot{object.model} == ItemModels::DevilsKey ||
        Tables::ModelSlot{object.model} == ItemModels::DevilsInvitation)
        return PairedGlow(object, time, context);
    if (Tables::ModelSlot{object.model} == ItemModels::Rena)
    {
        const auto wave = Wave(time, 0.002f, 0.25f, 0.75f);
        if (!wave.HasValue())
            return Core::Unexpected(wave.Error());
        return Sprite(context, 0x5c6, object.transform.position, 2.5f,
                      {F32(wave.Value()), F32(wave.Value() * 0.5f), 0});
    }
    if (Tables::ModelSlot{object.model} == ItemModels::WingsOfDarkness)
        return HelperBeams(object, time, context);
    if (Tables::ModelSlot{object.model} == ItemModels::DevilsEye)
    {
        const auto wave = Wave(time, 0.002f, 10, 15.65f);
        if (!wave.HasValue())
            return Core::Unexpected(wave.Error());
        object.state.blendMesh = 1;
        object.state.light = F32(wave.Value());
        storedAlpha = 2.0f;
        object.state.uv.y = F32(static_cast<double>(ItemClockWord(time) % 2000) * 0.0005f);
        if (context.special && context.special->objectLight)
            *context.special->objectLight = glm::vec3(F32(wave.Value() * 0.2f));
        Publish(object, context, storedAlpha);
    }
    if (Tables::ModelSlot{object.model} == ItemModels::SiegePotion ||
        Tables::ModelSlot{object.model} == ItemModels::ContractSummon)
    {
        if (level == 0)
            object.state.hiddenMesh = 1;
        else if (level == 1)
            object.state.hiddenMesh = 0;
        Publish(object, context, storedAlpha);
    }
    if (Tables::ModelSlot{object.model} == ItemModels::OrderGuardianLifeStone)
    {
        object.state.hiddenMesh = 1;
        Publish(object, context, storedAlpha);
    }
    if (object.model == 0x224c)
    {
        object.state.blendMesh = 1;
        Publish(object, context, storedAlpha);
    }
    return StateLight(object, time, context);
}
} // namespace Client::Actors::Drawing
