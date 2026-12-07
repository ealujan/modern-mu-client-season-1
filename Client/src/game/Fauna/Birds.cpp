#include "Fauna/Birds.h"
#include "Assets/ModelIds.h"
#include "Maps/MapId.h"
#include "Fauna/IBirdStepServices.h"
#include "Fauna/FaunaObject.h"
#include "Kernel/StepTime.h"

#include "Crt/CrtRandom.h"
#include "Tables/ModelSlot.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <cstring>
#include <span>
#include <system_error>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace Client::Fauna
{
namespace
{
using Assets::BatModel;
using Assets::BirdModel;
using Assets::ButterflyModel;
using Assets::CrowModel;
using Assets::Monster32Model;
using Assets::Monster34Model;
using Assets::RidingSpearModel;
using Maps::AtlansMap;
using Maps::DungeonMap;
using Maps::IcarusMap;
using Maps::IsBloodCastle;
using Maps::IsKalimaMap;
using Maps::LorenciaMap;
using Maps::LostTowerMap;
using Maps::NoriaMap;

constexpr std::size_t OrdinaryCount = 5;
constexpr std::size_t AtlansCount = 40;
constexpr std::size_t IcarusCount = 13;
constexpr std::size_t KalimaCount = 2;
constexpr Tables::ModelSlot SingleGlowModel = ButterflyModel;
constexpr Tables::ModelSlot DoubleGlowModel = CrowModel;
constexpr double LightStep = static_cast<double>(0.01f);
constexpr double RedFactor = static_cast<double>(0.2f);
constexpr double BlueFactor = static_cast<double>(0.4f);
} // namespace

std::size_t BirdStepCount(Maps::MapId map)
{
    // 0x446120 contract § Pool: the later draw visits 40, although fewer are processed here.
    if (map == AtlansMap)
        return AtlansCount;
    if (map == IcarusMap)
        return IcarusCount;
    if (IsKalimaMap(map))
        return KalimaCount;
    return OrdinaryCount;
}

void FinishOrdinaryBirdMotion(const BirdStepTail& bird, const Maps::MapId& map, const std::uint16_t& tileAttributes,
                              const Kernel::StepTime& time)
{
    if (bird.timer <= 0 && map == AtlansMap && tileAttributes == 1)
    {
        bird.angles.z = static_cast<float>(static_cast<double>(bird.angles.z) + 180.0);
        // 0x44691a: unordered keeps the turn; 360 is subtracted only once, also on equality.
        if (bird.angles.z >= 360)
            bird.angles.z = static_cast<float>(static_cast<double>(bird.angles.z) - 360.0);
        bird.timer = 10;
        bird.state = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(bird.state) + 1u);
    }
    if (bird.state >= 2)
        bird.alive = 0;
    if (time.ReferenceStep()) // 0x446962
        bird.timer = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(bird.timer) - 1u);
}

std::optional<glm::vec3> BirdGlowLight(Tables::ModelSlot model, Crt::CrtRandom& random)
{
    if (model != SingleGlowModel && model != DoubleGlowModel)
        return std::nullopt;
    // 0x446b60 contract § AE/BC: the second product uses the retained q, not the first F32 store.
    const int base = model == SingleGlowModel ? 64 : 128;
    const double q = static_cast<double>((random.Next() % 32) + base) * LightStep;
    if (model == SingleGlowModel)
    {
        const auto blue = static_cast<float>(q * BlueFactor);
        return glm::vec3{static_cast<float>(q * RedFactor), blue, blue};
    }
    return glm::vec3{static_cast<float>(q), static_cast<float>(q * RedFactor), 0};
}
namespace
{
// Approved PC53/RN profile: the binding sets RN and compiles without fast-math/FMA. The volatile store forces the
// binary64 rounding per operation, also with extended evaluation.
double Round53(double value)
{
    volatile double rounded = value;
    return rounded;
}
float StoreFloat(double value)
{
    return static_cast<float>(Round53(value));
}

// The fields of FaunaObject (the 0x446120 contract) that the step reads and writes on the record's bytes, through
// memcpy, so the borrowed view is never read as another type.
enum Field : std::size_t
{
    Active = offsetof(FaunaObject, active),
    Model = offsetof(FaunaObject, model),
    Counter = offsetof(FaunaObject, counter),
    BodyScale = offsetof(FaunaObject, bodyScale),
    Position = offsetof(FaunaObject, position),
    Angles = offsetof(FaunaObject, angles),
    HiddenMesh = offsetof(FaunaObject, hiddenMesh),
    Timer = offsetof(FaunaObject, timer),
    BlendMesh = offsetof(FaunaObject, blendMesh),
    Phase = offsetof(FaunaObject, phase),
    Scale = offsetof(FaunaObject, scale),
    Size = offsetof(FaunaObject, size),
    TurnRate = offsetof(FaunaObject, turnRate),
    VertexLight = offsetof(FaunaObject, vertexLight),
    Light = offsetof(FaunaObject, light),
    MotionState = offsetof(FaunaObject, motionState),
    Action = offsetof(FaunaObject, action),
    AlphaMode = offsetof(FaunaObject, alphaMode),
    AlphaTarget = offsetof(FaunaObject, alphaTarget),
    Alpha = offsetof(FaunaObject, alpha),
};
constexpr std::size_t Y = sizeof(float);
constexpr std::size_t Z = 2 * sizeof(float);
template <typename T> T Read(BirdRecord bird, std::size_t field)
{
    T value;
    std::memcpy(&value, bird.data() + field, sizeof value);
    return value;
}
template <typename T> void Write(BirdRecord bird, std::size_t field, const T& value)
{
    std::memcpy(bird.data() + field, &value, sizeof value);
}
void Byte(BirdRecord bird, Field field, std::uint8_t value)
{
    Write(bird, field, value);
}
std::int32_t Decrement(std::int32_t value)
{
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(value) - 1u);
}
std::error_code Prefix(IBirdStepServices& s)
{
    if (s.Mode() == 0)
        return {};
    const glm::vec3& cachedActor = s.ActorPosition();
    if (s.Time().Chance(40, s.Random())) // 0x44613e
    {
        const int x = s.Random() % 600 - 200;
        const float px = StoreFloat(static_cast<double>(x) + s.ActorPosition().x);
        const int y = s.Random() % 400 + 200;
        const auto& actor = s.ActorPosition();
        const glm::vec3 position{px, StoreFloat(static_cast<double>(y) + actor.y),
                                 StoreFloat(static_cast<double>(actor.z) + 300)};
        if (auto error = s.PrefixEffect(position))
            return error;
        if (auto error = s.Audio(0x42, nullptr))
            return error;
    }
    return s.PrefixLight(cachedActor.x, cachedActor.y);
}
std::error_code GenericBirth(BirdRecord b, IBirdStepServices& s)
{
    Byte(b, AlphaMode, 1);
    Write(b, BodyScale, 0.8f);
    Write(b, Size, 10.0f);
    Write(b, HiddenMesh, std::int32_t{-1});
    Write(b, BlendMesh, std::int32_t{-1});
    Write(b, Phase, StoreFloat((s.Random() % 314) * static_cast<double>(0.01f)));
    const int x = s.Random() % 1024 - 512;
    Write(b, Position, StoreFloat(x + static_cast<double>(s.ActorPosition().x)));
    const int y = s.Random() % 1024 - 512;
    const auto& actor = s.ActorPosition();
    Write(b, Position + Y, StoreFloat(y + static_cast<double>(actor.y)));
    Write(b, Position + Z, actor.z);
    const float height = StoreFloat(s.Height(Read<float>(b, Position), Read<float>(b, Position + Y)));
    const int z = s.Random() % 200 + 150;
    Write(b, Angles, glm::vec3{0});
    Write(b, Position + Z, StoreFloat(static_cast<double>(height) + z));
    return {};
}
std::error_code OrdinaryBirth(BirdRecord b, std::int32_t index, Maps::MapId map, IBirdStepServices& s)
{
    std::fill(b.begin(), b.end(), std::byte{0});
    Byte(b, Active, 1);
    Write(b, Scale, 1.0f);
    Byte(b, VertexLight, 1);
    Write(b, Timer, std::int32_t{0});
    Write(b, Counter, std::int32_t{0});
    Write(b, Light, glm::vec3{0.5f});
    Write(b, Alpha, 0.0f);
    Write(b, AlphaTarget, 1.0f);
    Write(b, TurnRate, 13.0f);
    Byte(b, MotionState, 0);
    Byte(b, Action, 0);
    std::int16_t model = 0;
    if (map == LorenciaMap)
        model = Tables::SignedWord(BirdModel);
    else if (map == DungeonMap || map == LostTowerMap)
        model = Tables::SignedWord(BatModel);
    else if (map == NoriaMap)
    {
        model = Tables::SignedWord(ButterflyModel);
        Write(b, Scale, 0.3f);
        Byte(b, VertexLight, 0);
        Write(b, Light, glm::vec3{1});
    }
    else if (IsBloodCastle(map))
        model = Tables::SignedWord(CrowModel);
    Write(b, Model, model);
    if (model == 0)
    {
        for (auto handler : {BirdHandler::SpawnIcarus, BirdHandler::SpawnAtlans, BirdHandler::SpawnKalima})
        {
            const auto result = s.Call(handler, b, index);
            if (result.error)
                return result.error;
            if (result.value == 1)
                return {};
            if (result.value != 0)
                break;
        }
    }
    return GenericBirth(b, s);
}
std::error_code SpecialBirth(BirdRecord b, IBirdStepServices& s)
{
    if (!s.Time().Chance(300, s.Random())) // 0x4462e1
        return {};
    Byte(b, Active, 1);
    if (auto error = s.PrepareSpecial())
        return error;
    Write(b, Model, Tables::SignedWord(Monster32Model));
    const int speed = s.Random() % 3 + 6;
    Write(b, Alpha, 1.0f);
    Write(b, AlphaTarget, 1.0f);
    Write(b, Scale, 0.5f);
    Byte(b, VertexLight, 1);
    Byte(b, AlphaMode, 0);
    Write(b, Counter, std::int32_t{0});
    Write(b, HiddenMesh, std::int32_t{-1});
    Write(b, BlendMesh, std::int32_t{-1});
    Write(b, BodyScale, StoreFloat(speed * static_cast<double>(0.1f)));
    Write(b, Timer, s.Random() % 128 + 128);
    const int phase = s.Random() % 10;
    Write(b, Angles, 0.0f);
    const int mode = s.Mode();
    Write(b, Angles + Y, 0.0f);
    Write(b, Angles + Z, -90.0f);
    Write(b, Phase, StoreFloat(phase * static_cast<double>(0.1f)));
    if (mode == 3)
        Write(b, Counter, std::int32_t{1});
    const int x = s.Random() % 600 - 100;
    Write(b, Position, StoreFloat(x + static_cast<double>(s.ActorPosition().x)));
    const int y = s.Random() % 400 + 200;
    const auto& actor = s.ActorPosition();
    Write(b, Position + Y, StoreFloat(y + static_cast<double>(actor.y)));
    Write(b, Position + Z, StoreFloat(static_cast<double>(actor.z) + 300));
    return {};
}
std::error_code SpecialMotion(BirdRecord b, IBirdStepServices& s)
{
    const auto& time = s.Time();
    if (auto error = s.Rotation(b))
        return error;
    const glm::vec3 vector{StoreFloat(static_cast<double>(Read<float>(b, BodyScale)) * 40), 0, 0};
    const auto delta = s.Transform(b, vector);
    Write(b, Position, StoreFloat(static_cast<double>(Read<float>(b, Position)) + time.Rate(delta.x))); // 0x44675d
    Write(b, Position + Y,
          StoreFloat(static_cast<double>(Read<float>(b, Position + Y)) + time.Rate(delta.y))); // 0x446767
    Write(b, Position + Z,
          StoreFloat(static_cast<double>(Read<float>(b, Position + Z)) + time.Rate(delta.z))); // 0x44677c
    const auto height = s.Height(Read<float>(b, Position), Read<float>(b, Position + Y));
    Write(b, Position + Z, StoreFloat(height + 300));
    const float sine = s.SinSpill(Read<float>(b, Phase));
    const double wave = Round53(s.Wave(sine) * 100.0);
    const auto timer = time.ReferenceStep() ? Decrement(Read<std::int32_t>(b, Timer)) // 0x4467c0
                                            : Read<std::int32_t>(b, Timer);
    Write(b, Timer, timer);
    const double lowered = Round53(static_cast<double>(Read<float>(b, Position + Z)) - wave);
    Write(b, Position + Z, StoreFloat(lowered + 100.0));
    const double phaseStep =
        time.Rate(Round53(static_cast<double>(Read<float>(b, BodyScale)) * static_cast<double>(0.05f))); // 0x4467e3
    Write(b, Phase, StoreFloat(phaseStep + Read<float>(b, Phase)));
    if (timer <= 0)
        Byte(b, Active, 0);
    if (time.Chance(128, s.Random())) // 0x4467fe
        return s.Audio(0x14e, nullptr);
    return {};
}
std::error_code OrdinaryAudio(BirdRecord b, std::int32_t tile, IBirdStepServices& s)
{
    const auto& actor = s.ActorPosition();
    if (!s.AudioDistance(Read<glm::vec3>(b, Position), actor))
        return {};
    const Tables::ModelSlot model{Read<std::int16_t>(b, Model)};
    const auto& time = s.Time();
    if (model == BirdModel)
    {
        if (time.Chance(512, s.Random())) // 0x4469a8
            if (auto error = s.Audio(0xc, b.data()))
                return error;
        if (time.Chance(512, s.Random())) // 0x4469ca
            return s.Audio(0xd, b.data());
    }
    else if (model == BatModel)
    {
        if (time.Chance(256, s.Random())) // 0x4469ec
            return s.Audio(0xe, b.data());
    }
    else if (model == CrowModel && s.TileAttributes(tile) == 1)
    {
        if (time.Chance(128, s.Random())) // 0x446a1c
            return s.Audio(0x8a, b.data());
    }
    return {};
}
std::error_code OrdinaryMotion(BirdRecord b, std::int32_t index, std::int32_t tile, IBirdStepServices& s)
{
    const Tables::ModelSlot model{Read<std::int16_t>(b, Model)};
    std::optional<BirdHandler> handler;
    switch (Number(model))
    {
    case Number(BirdModel):
    case Number(CrowModel):
        handler = BirdHandler::MoveBirdOrCrow;
        break;
    case Number(ButterflyModel):
        handler = BirdHandler::MoveButterfly;
        break;
    case Number(BatModel):
        handler = BirdHandler::MoveBat;
        break;
    case Number(RidingSpearModel):
        handler = BirdHandler::MoveRidingSpear;
        break;
    case Number(Monster34Model):
        handler = BirdHandler::MoveMonster34;
        break;
    default:
        break;
    }
    if (handler)
        if (auto error = s.Call(*handler, b, index).error)
            return error;
    if (auto error = s.Call(BirdHandler::CommonMotion, b, index).error)
        return error;
    auto alive = Read<std::uint8_t>(b, Active);
    auto state = Read<std::int32_t>(b, Counter);
    auto timer = Read<std::int32_t>(b, Timer);
    auto angles = Read<glm::vec3>(b, Angles);
    // Avoids map/tile queries that the original does not reach.
    const Maps::MapId map = timer <= 0 ? s.Map() : Maps::MapId{};
    const std::uint16_t attributes = timer <= 0 && map == AtlansMap ? s.TileAttributes(tile) : 0;
    FinishOrdinaryBirdMotion({alive, state, timer, angles}, map, attributes, s.Time());
    Byte(b, Active, alive);
    Write(b, Counter, state);
    Write(b, Timer, timer);
    Write(b, Angles, angles);
    return OrdinaryAudio(b, tile, s);
}
std::error_code Update(BirdRecord b, std::int32_t index, std::int32_t tile, IBirdStepServices& s)
{
    const Tables::ModelSlot model{Read<std::int16_t>(b, Model)};
    const auto borrowed = s.BorrowModel(Tables::SignedWord(model));
    if (!borrowed.identity || !borrowed.action)
        return std::make_error_code(std::errc::bad_address);
    const float factor = model == Monster32Model || model == Monster34Model ? 0.5f : 1.0f;
    const bool special = s.Mode() != 0 && model == Monster32Model;
    if (special)
        if (auto error = s.Call(BirdHandler::SelectAction, b, 7).error)
            return error;
    *borrowed.action = Read<std::uint8_t>(b, Action);
    if (auto error = s.Pose(borrowed, b, s.Time().Rate(factor))) // 0x446717, 0x44685a
        return error;
    return special ? SpecialMotion(b, s) : OrdinaryMotion(b, index, tile, s);
}
bool SpawnAllowed(Maps::MapId map, std::int32_t tile, IBirdStepServices& s)
{
    if (map == AtlansMap)
    {
        const auto attributes = s.TileAttributes(tile);
        return attributes == 0 || attributes == 2;
    }
    return map == LorenciaMap || map == DungeonMap || map == NoriaMap || map == LostTowerMap || map == IcarusMap ||
           IsBloodCastle(map) || IsKalimaMap(map);
}
} // namespace

BirdStepResult StepBirds(std::span<BirdRecord> birds, IBirdStepServices& services)
{
    BirdStepResult result{};
    if (birds.size() < 40)
    {
        result.error = std::make_error_code(std::errc::invalid_argument);
        return result;
    }
    if (auto error = Prefix(services))
    {
        result.error = error;
        return result;
    }
    const auto& actor = services.ActorPosition();
    const auto y = services.ConvertTileCoordinate(Round53(static_cast<double>(actor.y) * static_cast<double>(0.01f)));
    const auto x = services.ConvertTileCoordinate(Round53(static_cast<double>(actor.x) * static_cast<double>(0.01f)));
    const auto tile = services.TileIndex(x, y);
    auto map = services.Map();
    for (std::size_t i = 0; i < 40; ++i)
    {
        bool gate = true;
        if (IsKalimaMap(map))
        {
            gate = services.Time().Chance(10, services.Random()); // 0x446293
            if (i >= 2)
                break; // The terminal draw precedes the limit, 0x446289..0x4462aa.
            map = services.Map();
        }
        else if (i >= BirdStepCount(map))
            break;
        ++result.visited;
        const auto bird = birds[i];
        const auto index = static_cast<std::int32_t>(i);
        if (Read<std::uint8_t>(bird, Active) == 0 && gate)
        {
            if (services.Mode() != 0)
                result.error = SpecialBirth(bird, services);
            else if (SpawnAllowed(map, tile, services))
                result.error = OrdinaryBirth(bird, index, map, services);
            if (result.error)
                return result;
            map = services.Map();
        }
        if (Read<std::uint8_t>(bird, Active) == 0)
            continue;
        result.error = Update(bird, index, tile, services);
        if (result.error)
            return result;
        result.error = services.Call(BirdHandler::Finalize, bird, index).error;
        if (result.error)
            return result;
        ++result.finalized;
        map = services.Map();
    }
    return result;
}

} // namespace Client::Fauna
