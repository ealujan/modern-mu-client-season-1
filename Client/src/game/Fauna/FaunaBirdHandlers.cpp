#include "Assets/ModelIds.h"
#include "Maps/MapId.h"
#include "Models/IModelLibrary.h"
#include "Fauna/FaunaStep.h"

#include "Math/Angles.h"
#include "Math/X87.h"
#include "Models/Cloth.h"
#include "Math/OriginalRetainedMath.h"
#include "Math/OriginalRotation.h"
#include "Fauna/FaunaMotion.h"
#include "Fauna/FaunaObject.h"
#include "Fauna/FaunaState.h"
#include "Math/Ftol.h"
#include "Fauna/IBirdStepServices.h"
#include "Kernel/StepTime.h"
#include "Tables/ModelSlot.h"

#include <glm/ext/vector_float3.hpp>

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <system_error>

namespace Client::Fauna
{
namespace
{
using Assets::ButterflyModel;
using Assets::Fish02Model;
using Assets::RidingSpearModel;
using Math::FullTurn;
constexpr Tables::ModelSlot IcarusBird = Assets::Monster32Model;
constexpr Tables::ModelSlot KalimaBird = Assets::Monster34Model;
constexpr std::int32_t AtlansBirdKinds = 2;
using Math::F32;
std::int32_t Random(FaunaStepContext& c)
{
    return c.cloth.random.Next();
}
std::error_code Unsupported()
{
    return std::make_error_code(std::errc::function_not_supported);
}
using Maps::IsKalimaMap;
double Distance(const glm::vec3& a, const glm::vec3& b)
{
    const double x = static_cast<double>(a.x) - b.x, y = static_cast<double>(a.y) - b.y;
    return std::sqrt(x * x + y * y);
}
std::int32_t ReadSteps(FaunaStepContext& c)
{
    const auto steps = c.cloth.logicSteps;
    Models::CloseTheStepCounter(c.cloth, c.cloth.random);
    return steps;
}
std::error_code Prepare(FaunaStepContext& c, std::int32_t model)
{
    if (c.effects.prepare)
        return c.effects.prepare(model);
    return c.models.SkeletonOf(Models::ModelId{static_cast<std::uint16_t>(model + 0x152)}) != nullptr
               ? std::error_code{}
               : Unsupported();
}
void Select(FaunaStepContext& c, FaunaObject& b, std::uint8_t action)
{
    if (const auto* model = c.models.SkeletonOf(Models::ModelId{static_cast<std::uint16_t>(b.model)}))
        SetFaunaAction(b, *model, action);
}
std::error_code Effect(FaunaStepContext& c, FaunaObject& b, std::int32_t type, std::int32_t subtype, float scale)
{
    if (!c.effects.effect)
        return Unsupported();
    auto result = c.effects.effect({type, b.position, b.position, b.angles, subtype, &b, scale, -1, 0, 0, -1});
    return result.HasValue() ? std::error_code{} : result.Error();
}
std::error_code SpawnIcarus(FaunaStepContext& c, FaunaObject& b, std::int32_t index)
{
    if (index < 3)
    {
        b.active = 1;
        if (auto error = Prepare(c, 0x1f))
            return error;
        b.model = Tables::SignedWord(IcarusBird);
        b.bodyScale = F32((Random(c) % 3 + 6) * static_cast<double>(0.05f));
        b.alpha = b.alphaTarget = 1;
        b.scale = F32((Random(c) % 10 + 10) * static_cast<double>(0.02f));
        const auto turn = Random(c) % 10 + 10;
        b.vertexLight = 1;
        b.alphaMode = 0;
        b.counter = 0;
        b.action = 7;
        b.hiddenMesh = b.blendMesh = -1;
        b.turnRate = F32(turn * static_cast<double>(0.05f));
        Select(c, b, 7);
        b.angles.x = b.angles.y = 0;
        b.angles.z = static_cast<float>(Random(c) % FullTurn);
        b.position.x = F32((Random(c) % 4000 - 2000) + static_cast<double>(c.heroPosition.x));
        b.position.y = F32((Random(c) % 4000 - 2000) + static_cast<double>(c.heroPosition.y));
        b.position.z = F32(static_cast<double>(c.heroPosition.z) - 600);
        return {};
    }
    b.light = glm::vec3(1);
    b.model = Tables::SignedWord(RidingSpearModel);
    b.scale = 2.2f;
    b.vertexLight = 0;
    b.timer = 9600;
    b.motionState = 2;
    b.alphaMode = 1;
    b.bodyScale = 0.8f;
    b.size = 10;
    b.hiddenMesh = b.blendMesh = -1;
    b.phase = F32((Random(c) % 314) * static_cast<double>(0.01f));
    b.position.x = F32((Random(c) % 1024 - 512) + static_cast<double>(c.heroPosition.x));
    b.position.y = F32((Random(c) % 1024 - 512) + static_cast<double>(c.heroPosition.y));
    b.position.z = c.heroPosition.z;
    if (auto error =
            Effect(c, b, 0x10f, c.map >= Maps::FirstBloodCastleMap && c.map <= Maps::LastBloodCastleMap ? 3 : 1, 25))
        return error;
    b.angles = glm::vec3(0);
    b.angles.z = static_cast<float>(Random(c) % FullTurn);
    return {};
}
std::int16_t AtlansBirdModel(std::int32_t draw)
{
    return static_cast<std::int16_t>(draw % AtlansBirdKinds + Number(Fish02Model));
}
void SpawnAtlans(FaunaStepContext& c, FaunaObject& b)
{
    if (static_cast<double>(c.heroPosition.y) * static_cast<double>(0.01f) >= 128)
    {
        b.active = 0;
        return;
    }
    b.model = AtlansBirdModel(Random(c));
    b.turnRate = 15;
    b.alphaMode = 1;
    b.bodyScale = .8f;
    b.size = 10;
    b.hiddenMesh = b.blendMesh = -1;
    b.phase = F32((Random(c) % 314) * static_cast<double>(0.01f));
    b.scale = Random(c) % 100 < 90 ? .3f : .25f;
    b.vertexLight = 0;
    b.angles = glm::vec3(0);
    b.light = glm::vec3(1);
    b.position.x = F32((Random(c) % 1024 - 512) + static_cast<double>(c.heroPosition.x));
    b.position.y = F32((Random(c) % 1024 - 512) + static_cast<double>(c.heroPosition.y));
    b.position.z = c.heroPosition.z;
    const float height = F32(FaunaHeight(c, b.position.x, b.position.y));
    b.position.z = F32(static_cast<double>(height) + (Random(c) % 200 + 150));
}
std::error_code SpawnKalima(FaunaStepContext& c, FaunaObject& b)
{
    if (ReadSteps(c) % 100 != 0)
    {
        b.active = 0;
        return {};
    }
    b.active = 1;
    if (auto error = Prepare(c, 0x21))
        return error;
    b.model = Tables::SignedWord(KalimaBird);
    b.bodyScale = F32((Random(c) % 3 + 6) * static_cast<double>(.05f) + 2.5);
    b.alpha = b.alphaTarget = 1;
    b.scale = F32((Random(c) % 10 + 10) * static_cast<double>(.04f));
    const auto turn = Random(c) % 3;
    b.vertexLight = 1;
    b.alphaMode = 0;
    b.counter = 0;
    b.hiddenMesh = 5;
    b.blendMesh = -1;
    b.timer = 200;
    b.action = 2;
    b.turnRate = static_cast<float>(turn) - 1.5f;
    Select(c, b, 2);
    b.angles.x = b.angles.y = 0;
    b.angles.z = static_cast<float>(90 - Random(c) % 30 - 180);
    const float x = F32(static_cast<double>(c.heroPosition.x) - 1000);
    b.position.x = F32(static_cast<double>(x) - Random(c) % 200);
    b.position.y = F32((static_cast<double>(c.heroPosition.y) - 500) + Random(c) % 200);
    b.position.z = F32(static_cast<double>(c.heroPosition.z) - 800);
    return {};
}
void MoveButterfly(FaunaStepContext& c, FaunaObject& b)
{
    const auto& time = FaunaTime(c);
    if (time.Chance(32, c.cloth.random)) // 0x445a94
    {
        b.angles.z = static_cast<float>(Random(c) % FullTurn);
        b.vertical = static_cast<float>(Random(c) % 15 - 7);
    }
    b.vertical = F32(time.Rate((Random(c) % 15 - 7) * static_cast<double>(.2f)) + b.vertical); // 0x445afa
    const double h = FaunaHeight(c, b.position.x, b.position.y);
    constexpr float Settle = .8f; // 0x6b8a38
    if (h + 50 > b.position.z)
        b.vertical = F32(static_cast<double>(b.vertical) * time.Decay(Settle) + time.Rate(1.0)); // 0x445b2c, 0x445b32
    if (!(h + 300 >= b.position.z))
        b.vertical = F32(static_cast<double>(b.vertical) * time.Decay(Settle) - time.Rate(1.0));   // 0x445b54, 0x445b5a
    b.position.z = F32(time.Rate((Random(c) % 15 - 7) * static_cast<double>(.3f)) + b.position.z); // 0x445b7c
}
void TakeOff(FaunaObject& b)
{
    b.motionState = 3;
    b.scale = 1.1f;
    b.vertical = 20;
    b.action = 0;
}
void MoveBirdOrCrow(FaunaStepContext& c, FaunaObject& b)
{
    const auto& time = FaunaTime(c);
    if (b.motionState == 0)
    {
        if (Math::FtolLow(c.worldTime) % 8192 < 2048)
        {
            const double distance = Distance(b.position, c.heroPosition);
            if (distance >= 200 && distance <= 400)
                b.motionState = 1;
        }
        b.scale = 1;
        const double z =
            static_cast<double>(b.position.z) + time.Rate(static_cast<double>(Random(c) % 16 - 8)); // 0x445c2f
        b.position.z = F32(z);
        if (!(z >= 200))
            b.vertical = 10;
        else if (z > 600)
            b.vertical = -10;
    }
    if (b.motionState == 1)
    {
        b.vertical = -20;
        if (FaunaHeight(c, b.position.x, b.position.y) > b.position.z)
            TakeOff(b);
    }
    if (b.motionState == 2 && (c.heroAction >= 13 || time.Chance(256, c.cloth.random))) // 0x445cce
        TakeOff(b);
    if (b.motionState == 3)
    {
        b.position.z =
            F32(static_cast<double>(b.position.z) + time.Rate(static_cast<double>(Random(c) % 16 - 8))); // 0x445d28
        constexpr float Shrink = .005f;
        const double scale = static_cast<double>(b.scale) - static_cast<double>(time.Rate(Shrink)); // 0x445d34
        b.scale = F32(scale);
        if (!(scale > 1))
            b.motionState = 0;
    }
}
void MoveMonster34(FaunaStepContext& c, FaunaObject& b)
{
    const auto& time = FaunaTime(c);
    b.angles.z = F32(static_cast<double>(b.angles.z) + time.Rate(b.turnRate)); // 0x439aaa
    if (time.Chance(5, c.cloth.random))                                        // 0x439ab3
        b.turnRate = -b.turnRate;
    if (b.timer < 20)
    {
        constexpr float Fade = std::bit_cast<float>(0x3f555555U);           // 0x6b8b98
        b.alpha = F32(static_cast<double>(b.alpha) * time.Decay(Fade));     // 0x439ae4
        b.scale = F32(static_cast<double>(b.scale) + time.Rate(.5));        // 0x439af6
        b.angles.x = F32(static_cast<double>(b.angles.x) + time.Rate(2.0)); // 0x439b05
    }
    if (b.timer < 0)
        b.active = 0;
}
void MoveRidingSpear(FaunaStepContext& c, FaunaObject& b, std::int32_t index)
{
    const auto& time = FaunaTime(c);
    const auto steps = ReadSteps(c);
    const auto sine = Math::Detail::SineProductPC53(b.angles.z, b.scale);
    const auto cosine = Math::Detail::CosineProductPC53(b.angles.z, b.scale);
    if (sine)
        b.position.x = F32(time.Rate(*sine) + b.position.x); // 0x445e1c
    if (cosine)
        b.position.y = F32(static_cast<double>(b.position.y) - time.Rate(*cosine)); // 0x445e2d
    const auto a = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(steps) +
                                               5161U * static_cast<std::uint32_t>(index) + 17732U);
    const auto z = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(steps) +
                                               41273U * static_cast<std::uint32_t>(index) + 34571U);
    // Both transcendentals stay retained in the original; the portable profile declares its limit.
    const auto wave =
        Math::Detail::SineCosineProductPC53(static_cast<double>(a) * .0003f, static_cast<double>(z) * .0003f);
    if (wave)
        b.angles.z = F32(time.Rate(*wave * .01f) + b.angles.z); // 0x445e58
    if (Distance(b.position, c.heroPosition) >= 1500)
        b.active = 0;
    if (time.Chance(5120, c.cloth.random)) // 0x445e8f
        b.active = 0;
    if (c.map >= Maps::FirstBloodCastleMap && c.map <= Maps::LastBloodCastleMap && b.timer <= 0)
        b.active = 0;
}
void CommonMotion(FaunaStepContext& c, FaunaObject& b, std::int32_t index)
{
    if (b.motionState == 2)
        return;
    const auto& time = FaunaTime(c);
    if (Tables::ModelSlot{b.model} != ButterflyModel || Random(c) % 4 == 0)
        SteerFauna(b, static_cast<std::size_t>(index), c.fauna.Birds(), time);
    b.matrix = Math::OriginalAngleMatrix(b.angles);
    float length;
    if (c.map == Maps::AtlansMap)
    {
        if (!(b.phase >= 5))
        {
            length = F32((Random(c) % 16 + (index < 35 ? 8 : 16)) * static_cast<double>(b.scale));
            b.turnRate = 15;
        }
        else
        {
            length = F32((Random(c) % 32 + 32) * static_cast<double>(b.scale));
            b.turnRate = 5;
        }
        const double phase = static_cast<double>(b.phase) + static_cast<double>(time.Rate(.1f)); // 0x446006
        b.phase = F32(phase);
        if (phase >= 10)
            b.phase = 0;
    }
    else
        length = F32(static_cast<double>(b.scale) * 25);
    const auto delta = Math::OriginalVectorRotate({length, 0, b.vertical}, b.matrix);
    const bool calm = FliesCalmly(Tables::ModelSlot{b.model});
    const double newX =
        static_cast<double>(calm ? time.CalmRate(delta.x) : time.Rate(delta.x)) + b.position.x; // 0x44605b
    b.position.x = F32(newX);
    b.position.y =
        F32(static_cast<double>(calm ? time.CalmRate(delta.y) : time.Rate(delta.y)) + b.position.y); // 0x446069
    b.position.z =
        F32(static_cast<double>(calm ? time.CalmRate(delta.z) : time.Rate(delta.z)) + b.position.z); // 0x446072
    b.aheadX = F32(static_cast<double>(delta.x) * 3 + newX);
    b.aheadY = F32(static_cast<double>(delta.y) * 3 + b.position.y);
    const double dx = newX - c.heroPosition.x, dy = static_cast<double>(b.position.y) - c.heroPosition.y;
    const float distance = F32(std::sqrt(dx * dx + dy * dy));
    const float limit = Tables::ModelSlot{b.model} == IcarusBird   ? 4000.0f
                        : Tables::ModelSlot{b.model} == KalimaBird ? 3000.0f
                                                                   : 1500.0f;
    if (Tables::ModelSlot{b.model} != IcarusBird && Tables::ModelSlot{b.model} != KalimaBird &&
        time.Chance(512, c.cloth.random)) // 0x4460e9
        b.active = 0;
    if (distance >= limit)
        b.active = 0;
}
} // namespace
Fauna::BirdCallResult RunFaunaBirdHandler(FaunaStepContext& c, Fauna::BirdHandler handler, FaunaObject& b,
                                          std::int32_t index)
{
    switch (handler)
    {
    case Fauna::BirdHandler::SpawnIcarus:
        if (c.map != Maps::IcarusMap)
            return {0, {}};
        return {1, SpawnIcarus(c, b, index)};
    case Fauna::BirdHandler::SpawnAtlans:
        if (c.map != Maps::AtlansMap)
            return {0, {}};
        SpawnAtlans(c, b);
        return {1, {}};
    case Fauna::BirdHandler::SpawnKalima:
        if (!IsKalimaMap(c.map))
            return {0, {}};
        return {1, SpawnKalima(c, b)};
    case Fauna::BirdHandler::MoveBat:
        b.position.z = F32(FaunaHeight(c, b.position.x, b.position.y));
        b.position.z = F32(static_cast<double>(b.position.z) - FaunaWave(FaunaSine(b.phase)) * 150 + 350);
        b.phase = F32(static_cast<double>(b.phase) + static_cast<double>(FaunaTime(c).Rate(.2f))); // 0x445a75
        break;
    case Fauna::BirdHandler::MoveButterfly:
        MoveButterfly(c, b);
        break;
    case Fauna::BirdHandler::MoveBirdOrCrow:
        MoveBirdOrCrow(c, b);
        break;
    case Fauna::BirdHandler::MoveRidingSpear:
        MoveRidingSpear(c, b, index);
        break;
    case Fauna::BirdHandler::MoveMonster34:
        MoveMonster34(c, b);
        break;
    case Fauna::BirdHandler::CommonMotion:
        CommonMotion(c, b, index);
        break;
    case Fauna::BirdHandler::Finalize:
        FinalizeFauna(b, FaunaTime(c));
        break;
    case Fauna::BirdHandler::SelectAction:
        Select(c, b, static_cast<std::uint8_t>(index));
        break;
    }
    return {0, {}};
}
} // namespace Client::Fauna
