#include "Events/Crywolf/CameraTour.h"
#include "Actors/In/ActionReply.h"
#include "Actors/ActorActions.h"
#include "Math/X87.h"
#include "Math/RoundedMath.h"
#include "Effects/ArrivalSparks.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ModelEffectArguments.h"
#include "Math/Angles.h"
#include "Math/FloatConstants.h"
#include "Protocol/Events/Events.h"
#include "Actors/ActorCreation.h"
#include "Actors/ActorMotion.h"
#include "Kernel/ActorState.h"
#include "Effects/ArrowEffects.h"
#include "Joints/FaunaJointCreation.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/JointRequest.h"
#include "Kernel/StepTime.h"
#include "Effects/ModelEffects.h"
#include "Particles/Particles.h"
#include "Kernel/CameraTour.h"
#include "Assets/FaunaModels.h"
#include "Monsters/MonsterCreation.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Math/Ftol.h"
#include "Terrain/TerrainDefines.h"
#include "Audio/SoundId.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>

namespace Client::Events::Crywolf
{
namespace
{
using Result = Core::Expected<void, std::string>;

// 0x4033d0 and 0x4033f0: the tour's stage and the one that undoes it.
constexpr std::int32_t TourStage = Protocol::Events::CrywolfSecondNoticeStage;
constexpr std::int32_t UndoStage = Protocol::Events::CrywolfReadyStage;
// 0x403400: 0x404c90(5000).
constexpr std::int32_t TourDelay = 5000;
// 0x403d60 and +0x14c at 0x403300: the script's first key.
constexpr std::int32_t FirstTourActor = 10000;
// 0x403912..0x403931 and 0x403770..0x403790: without the key among the 400, the last record looked at stays.
constexpr std::size_t LastRecord = 399;
// 0x6b86b4 and 0x6b86b0: the center of a cell.
constexpr double CellSize = Terrain::CellSizeAsDouble;
constexpr double CellCenter = 50.0;
// 0x6b86c0 (0.01f), with which 0x403760 goes back to the cell.
constexpr double Hundredth = Math::HundredthAsDouble;
// 0x6b86a8 (double), the degrees of 0x4036d0.
constexpr double Degrees = std::bit_cast<double>(0x404ca5ddb05cc3e9ull);
// 0x6b869c, 0x6b86bc, 0x6b86b8 and 0x6b86c4.
constexpr double FullTurn = Math::FullTurnAsDouble;
constexpr double HalfTurn = Math::HalfTurnAsDouble;
constexpr float TurnStep = 3.0f;
constexpr float LastActionFrame = 8.0f;
// 0x403a82..0x403a9c and 0x403d40: the cap of +0x150.
constexpr std::int32_t LastLevel = 4;
// 0x403ad0: the spawn sound with the sparks.
constexpr Audio::SoundId ArrivalSound{0x243};
// 0x4038b9, 0x403856 and 0x4039f0: the actions of 0x4ea030 (stand, walk) and the one that takes the speed.
constexpr std::uint8_t StandAction = 0;
constexpr std::uint8_t WalkAction = 2;
// The speeds of the legs (0x43960000 and 0x42200000) and of the actions (0xbf800000, 0x3e3851ec and 0x3e6872b0).
constexpr float FastLeg = 300.0f;
constexpr float SlowLeg = 40.0f;
constexpr float KeepSpeed = -1.0f;
constexpr float BarrierSpeed = std::bit_cast<float>(0x3e3851ecu);
constexpr float GuardSpeed = std::bit_cast<float>(0x3e6872b0u);

using Math::F32;

float CellCenterOf(std::int32_t cell)
{
    return F32(static_cast<double>(cell) * CellSize + CellCenter);
}

// 0x404c90(period): with +0x37, +0x148 at now; it fires with +0x148 + period <= now (signed), and then +0x37 at 1 and
// +0x140 one more.
bool TourTimerFires(Kernel::CameraTour& tour, std::uint32_t now, std::int32_t period)
{
    if (tour.timerRestart)
    {
        tour.timerStart = now;
        tour.timerRestart = false;
    }
    const auto due = static_cast<std::int32_t>(tour.timerStart + static_cast<std::uint32_t>(period));
    if (due > static_cast<std::int32_t>(now))
        return false;
    tour.timerRestart = true;
    ++tour.step;
    return true;
}

// 0x5fc800: the sum of the squares from 0 on the x87 (PC53), its root and, if it is not 0 (FCOM with C3, also NaN),
// each component divided and stored in float.
void Normalize(glm::vec3& vector)
{
    double sum = 0.0;
    for (int axis = 0; axis < 3; ++axis)
        sum += static_cast<double>(vector[axis]) * static_cast<double>(vector[axis]);
    const double length = std::sqrt(sum);
    if (length == 0.0 || std::isnan(length))
        return;
    for (int axis = 0; axis < 3; ++axis)
        vector[axis] = F32(static_cast<double>(vector[axis]) / length);
}

// 0x403d90(x, y, z, speed): the next leg, to the cell's center; +0x140 at 0 and the script stage one more.
void HeadTo(Kernel::CameraTour& tour, std::int32_t x, std::int32_t y, std::int32_t z, float speed)
{
    tour.step = 0;
    tour.moving = true;
    tour.begin = true;
    tour.speed = speed;
    ++tour.scriptStage;
    tour.target = {CellCenterOf(x), CellCenterOf(y), CellCenterOf(z)};
}

// 0x403430: with +0x34, at script stage 0 it leaves from the hero ([0x743a170] + 0x10) and goes to stage 1; the
// heading is target − start (in float) and the length its norm ((x² + y²) + z², on the x87).
void MeasureTheLeg(Kernel::CameraTour& tour, const Kernel::ActorState& hero)
{
    if (!tour.begin)
        return;
    if (tour.scriptStage == 0)
    {
        tour.start = hero.position;
        tour.scriptStage = 1;
    }
    tour.direction = {F32(static_cast<double>(tour.target.x) - static_cast<double>(tour.start.x)),
                      F32(static_cast<double>(tour.target.y) - static_cast<double>(tour.start.y)),
                      F32(static_cast<double>(tour.target.z) - static_cast<double>(tour.start.z))};
    const auto x = static_cast<double>(tour.direction.x);
    const auto y = static_cast<double>(tour.direction.y);
    const auto z = static_cast<double>(tour.direction.z);
    tour.distance = F32(std::sqrt((x * x + y * y) + z * z));
}

// 0x4034e0: with the camera on its way, 0x403430, the normalized heading and the position at travelled · heading +
// start; travelled adds +0x74. With the norm of travelled (from before) at the length or more, it arrives: the
// position and the start at the target, +0x36 at 1, +0x35 and travelled at 0. It returns whether the camera was on
// its way (the script waits).
bool MoveTheCamera(Kernel::CameraTour& tour, const Kernel::ActorState& hero, const Kernel::StepTime& time)
{
    if (!tour.moving)
        return false;
    MeasureTheLeg(tour, hero);
    tour.begin = false;
    Normalize(tour.direction);
    const auto travelled = static_cast<double>(tour.travelled);
    const double x = travelled * static_cast<double>(tour.direction.x);
    const double y = travelled * static_cast<double>(tour.direction.y);
    const double z = travelled * static_cast<double>(tour.direction.z);
    tour.position = {F32(x + static_cast<double>(tour.start.x)), F32(y + static_cast<double>(tour.start.y)),
                     F32(z + static_cast<double>(tour.start.z))};
    tour.travelled = F32(static_cast<double>(time.Rate(tour.speed)) + travelled); // 0x403533
    // 0x403539..0x403559: (z² + y²) + x², and FCOMP with C0 (less or NaN) stays on its way.
    const double length = std::sqrt((z * z + y * y) + x * x);
    if (!(length >= static_cast<double>(tour.distance)))
        return true;
    tour.position = tour.target;
    tour.arrived = true;
    tour.moving = false;
    tour.travelled = 0.0f;
    tour.start = tour.target;
    return true;
}

// The slot of a script key in +0x38 and +0x78 (key − 10000). The scripts' keys go from 10000 to 0x272b. The cap is a
// MuRet guard: 0x4037d7 and 0x403933 index without checking, and the scripts' keys never reach it.
Core::Expected<std::size_t, std::string> SlotOf(std::int32_t key, const char* address)
{
    constexpr std::int32_t ScriptSlots = 50;
    const std::int32_t slot = key - FirstTourActor;
    if (slot < 0 || slot >= ScriptSlots)
        return Core::Unexpected(std::format("{}: la clave {} cae fuera de +0x38 y +0x78 de CCameraMove", address, key));
    return static_cast<std::size_t>(slot);
}

// 0x403912..0x403931 and 0x403770..0x403790: the first alive one with the key (MOVSX); without it, record 399
// (Q-C1349).
Kernel::ActorState& ScriptActor(Kernel::WorldState& world, std::int32_t key)
{
    auto actors = world.Actors();
    for (std::size_t index = 0; index <= LastRecord; ++index)
    {
        if (actors[index].alive && static_cast<std::int16_t>(actors[index].key) == key)
            return actors[index];
    }
    return actors[LastRecord];
}

// 0x403d10, the model table of 0x4039f0 by type − 0x154; the other types take as model the dword of the sparks flag
// (0x403a93, [EBP + 0x1c]). No script uses them.
std::uint16_t ScriptModelOf(std::int32_t type, bool sparks)
{
    switch (type)
    {
    case 0x154:
        return 0x1ae;
    case 0x155:
        return 0x1b0;
    case 0x158:
        return 0x1ad;
    case 0x159:
        return 0x1af;
    case 0x15c:
        return 0x1b5;
    case 0x15d:
        return 0x1ab;
    default:
        return sparks ? 1 : 0;
    }
}

class TourScript
{
public:
    TourScript(const CameraTourContext& context, Kernel::CameraTour& tour) : m_context(context), m_tour(tour) {}

    // 0x4035f0: with the camera on its way (0x4034e0) nothing more; otherwise, the script's stage (+0x144, the table
    // 0x403644).
    Result Step()
    {
        Kernel::WorldState& world = m_context.world;
        if (MoveTheCamera(m_tour, world.Hero(), world.Time()))
            return {};
        switch (m_tour.scriptStage)
        {
        case 0:
            // 0x403e00: the first leg leaves from the hero (0x403430 with stage 0).
            HeadTo(m_tour, 0x71, 0xe8, 0, FastLeg);
            --m_tour.scriptStage;
            return {};
        case 1:
            return TheBarrier();
        case 2:
            return TheDefenders();
        case 3:
            return TheAltars();
        case 4:
            // 0x404b70.
            if (!m_tour.arrived)
                HeadTo(m_tour, 0x79, 0x57, 0, SlowLeg);
            else if (m_tour.step == 0)
                Wait(3000);
            else
                m_tour.arrived = false;
            return {};
        case 5:
            return TheEnd();
        default:
            return {};
        }
    }

private:
    void Wait(std::int32_t period)
    {
        static_cast<void>(TourTimerFires(m_tour, m_context.now, period));
    }

    // 0x4039f0(type, x, y, angle, advance, sparks, speed): the spawn 0x5141e0 with the key +0x14c, which goes up by
    // one; the key at +0x1f4 (word), the hands (+0x2b8 and +0x2d8) at 0xffff, the angle at +0x24 and +0x174 at 0. With
    // the speed at 0 or more (FCOMP without C0), that of action 2 of the model of 0x403d10 (+0x30 → +0x24). With the
    // sparks, the sound 0x243 and the joints and particles. With advance, +0x140 one more.
    Result Create(std::int32_t type, std::int32_t x, std::int32_t y, float angle, bool advance, bool sparks,
                  float speed)
    {
        const std::int32_t key = m_tour.nextActorKey;
        if (m_context.resources == nullptr)
            return Core::Unexpected(
                std::format("0x403a11: el alta 0x5141e0 del personaje {} del recorrido (tipo {:#x}) "
                            "sin los recursos de la entrada",
                            key, type));
        auto created = Monsters::CreateMonster(type, static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y), key,
                                               *m_context.resources);
        if (!created.HasValue())
            return Core::Unexpected(std::move(created).Error());
        auto actors = m_context.world.Actors();
        if (created.Value() >= actors.size())
            return Core::Unexpected(std::format("0x403a25: con los 400 personajes vivos, 0x5141e0 devuelve el registro "
                                                "400 y 0x4039f0 escribe la clave {} fuera del pool",
                                                key));
        Kernel::ActorState& actor = actors[created.Value()];
        actor.key = static_cast<std::uint16_t>(key);
        ++m_tour.nextActorKey;
        constexpr std::uint16_t NoItem = 0xffff;
        actor.hands[0].model = NoItem;
        actor.hands[1].model = NoItem;
        actor.angles.z = angle;
        actor.alpha = 0.0f;
        if (speed >= 0.0f)
        {
            Assets::FaunaModels* models = Kernel::FaunaModelsOf(*m_context.resources);
            if (models == nullptr)
                return Core::Unexpected(std::string("0x403abe: no fauna models (0x5769ad8)"));
            auto set = models->SetActionSpeed(ScriptModelOf(type, sparks), WalkAction, speed, "0x403abe");
            if (!set.HasValue())
                return set;
        }
        if (sparks)
        {
            // 0x403ad5: 0x41ed10(0x243, 0, 0) (CL10).
            m_context.world.RequestSound(ArrivalSound);
            if (auto emitted = Effects::CreateArrivalSparks(actor, m_context.world, m_context.random);
                !emitted.HasValue())
                return emitted;
        }
        if (advance)
            ++m_tour.step;
        return {};
    }

    std::int32_t TurnTowards(Kernel::ActorState& actor, std::size_t slot, std::int32_t x, std::int32_t y, float angle)
    {
        if (!m_tour.turning[slot])
        {
            // 0x403836: not turning, it walks.
            actor.byte38a = 1;
            m_tour.turning[slot] = false;
            return 0;
        }
        std::int32_t target = Math::FtolLow(AngleTo(actor, x, y));
        const std::int32_t current = Math::FtolLow(static_cast<double>(actor.angles.z));
        // 0x403808..0x40381d: FILD of the truncated angle − the requested one, FCOMP 180 without C0 or C3.
        if (static_cast<double>(target) - static_cast<double>(angle) > HalfTurn)
            target -= static_cast<std::int32_t>(FullTurn);
        const std::int32_t difference = target - current;
        actor.byte38a = 0;
        if (difference <= 3 && difference >= -3)
        {
            actor.byte38a = 1;
            m_tour.turning[slot] = false;
        }
        return difference;
    }

    Core::Expected<void, std::string> MoveForward(Kernel::ActorState& actor, std::int32_t key, std::uint16_t speed)
    {
        actor.baseMovementSpeed = speed;
        if (auto walked = SetAction(actor, WalkAction, 0x403860); !walked.HasValue())
            return Core::Unexpected(walked.Error());
        if (!m_context.height)
            return Core::Unexpected(std::format("0x403866: 0x508a80 mueve al personaje {} sin la altura", key));
        return Actors::UpdateActorPosition(actor,
                                           Actors::ActorMotionContext{.movementSpeed = m_context.world.MovementSpeed(),
                                                                      .map = m_context.world.CurrentMap(),
                                                                      .random = m_context.random,
                                                                      .height = m_context.height,
                                                                      .time = m_context.world.Time()}); // 0x403866
    }

    // 0x403760(key, x, y, angle, speed): on the cell (ftol(ftol(position) · 0.01f)), the cell's center, +0x38 at 1,
    // 0x4ea030(0) and true. Otherwise, while turning (+0x38), the angle to the cell (0x4036d0) against +0x24, both
    // truncated; with 3 or less of difference, it stops turning. With +0x38a, +0x386 with the speed, 0x4ea030(2) and
    // 0x508a80; otherwise, +0x24 ± 3 and 0x4ea030(0). False.
    Core::Expected<bool, std::string> Walk(std::int32_t key, std::int32_t x, std::int32_t y, float angle,
                                           std::uint16_t speed)
    {
        const auto slot = SlotOf(key, "0x4037d7");
        if (!slot.HasValue())
            return Core::Unexpected(slot.Error());
        Kernel::ActorState& actor = ScriptActor(m_context.world, key);
        const auto cellOf = [](float position)
        { return Math::FtolLow(static_cast<double>(Math::FtolLow(static_cast<double>(position))) * Hundredth); };
        if (cellOf(actor.position.x) == x && cellOf(actor.position.y) == y)
        {
            // 0x4038b3..0x4038ed.
            actor.position.x = CellCenterOf(x);
            actor.position.y = CellCenterOf(y);
            m_tour.turning[slot.Value()] = true;
            if (auto stood = SetAction(actor, StandAction, 0x4038e5); !stood.HasValue())
                return Core::Unexpected(stood.Error());
            return true;
        }
        const std::int32_t difference = TurnTowards(actor, slot.Value(), x, y, angle);
        if (actor.byte38a != 0)
        {
            if (auto moved = MoveForward(actor, key, speed); !moved.HasValue())
                return Core::Unexpected(moved.Error());
            return false;
        }
        const bool left = difference > 3 && difference <= static_cast<std::int32_t>(HalfTurn);
        const float turn = m_context.world.Time().Rate(TurnStep); // 0x403889, 0x403894
        actor.angles.z = F32(static_cast<double>(actor.angles.z) + static_cast<double>(left ? turn : -turn));
        if (auto stood = SetAction(actor, StandAction, 0x4038a0); !stood.HasValue())
            return Core::Unexpected(stood.Error());
        return false;
    }

    // 0x4036d0(character, x, y, angle): (position − cell center), with the center's x unrounded (it stays on the x87)
    // and the y in float, z 0; normalized (0x5fc800), acos of the y (0x69fc70) in degrees and, with x greater than 0,
    // 360 − that. The requested angle is not read.
    static double AngleTo(const Kernel::ActorState& actor, std::int32_t x, std::int32_t y)
    {
        const double centerX = static_cast<double>(x) * CellSize + CellCenter;
        const float centerY = CellCenterOf(y);
        glm::vec3 toward{F32(static_cast<double>(actor.position.x) - centerX),
                         F32(static_cast<double>(actor.position.y) - static_cast<double>(centerY)), 0.0f};
        Normalize(toward);
        const double angle = Math::RoundedAcos(static_cast<double>(toward.y)) * Degrees;
        return toward.x > 0.0f ? FullTurn - angle : angle;
    }

    // 0x403900(key, action, times, effect, advance): while +0x78 does not reach the times, with another action in
    // +0x111, it sets it (+0x114 at 0) and counts once; with the effect it creates the 0xed (0x518cf0). False. With the
    // times, advance sets +0x78 to 0 and +0x140 one more; true with +0x114 at 8 or more.
    Core::Expected<bool, std::string> Act(std::int32_t key, std::uint8_t action, std::int32_t times, bool effect,
                                          bool advance)
    {
        const auto slot = SlotOf(key, "0x403933");
        if (!slot.HasValue())
            return Core::Unexpected(slot.Error());
        Kernel::ActorState& actor = ScriptActor(m_context.world, key);
        std::int32_t& count = m_tour.actionCounts[slot.Value()];
        if (count != times)
        {
            if (actor.animation.action != action)
            {
                actor.animation.frame = 0.0f;
                actor.animation.action = action;
                ++count;
                if (effect)
                {
                    auto created = Effects::CreateTheArrowEffect(
                        Kernel::ModelEffectArguments{.type = 0xed,
                                                     .position = actor.position,
                                                     .angles = actor.angles,
                                                     .light = actor.light,
                                                     .subtype = 1,
                                                     .owner = &actor,
                                                     .key = static_cast<std::uint16_t>(actor.word8a)},
                        m_context.world, m_context.random);
                    if (!created.HasValue())
                        return Core::Unexpected(std::move(created).Error());
                }
            }
            return false;
        }
        if (advance)
        {
            count = 0;
            ++m_tour.step;
        }
        return actor.animation.frame >= LastActionFrame;
    }

    Result SetAction(Kernel::ActorState& actor, std::uint8_t action, std::uint32_t address)
    {
        if (m_context.resources == nullptr)
            return Core::Unexpected(std::format("{:#x}: 0x4ea030 sin los modelos de la entrada", address));
        return Actors::SetMonsterAction(actor, action, address, *m_context.resources);
    }

    // 0x403d40: +0x150 one more, up to 4.
    void RaiseTheLevel()
    {
        if (m_tour.level < LastLevel)
            ++m_tour.level;
    }

    // 0x403e30: the barrier and the guards at (0x72, 0xee) and the row of the 0xe3; then, to (0x72, 0xdc).
    Result TheBarrier()
    {
        if (!m_tour.arrived)
        {
            HeadTo(m_tour, 0x72, 0xdc, 0, SlowLeg);
            return {};
        }
        switch (m_tour.step)
        {
        case 0:
            return Create(0x15d, 0x72, 0xee, 0, true, true, BarrierSpeed);
        case 1:
            return Create(0x154, 0x71, 0xee, 0, true, true, GuardSpeed);
        case 2:
            return Create(0x154, 0x73, 0xee, 0, true, true, GuardSpeed);
        case 3:
        case 5:
        case 0xd:
        case 0x15:
        case 0x1d:
            Wait(1000);
            return {};
        case 4:
        {
            // 0x403ec0..0x403f0b: the three walk before checking whether they arrived.
            const auto first = Walk(10000, 0x72, 0xea, 0, 9);
            if (!first.HasValue())
                return Core::Unexpected(first.Error());
            const auto second = Walk(0x2711, 0x70, 0xe8, 0, 0xc);
            if (!second.HasValue())
                return Core::Unexpected(second.Error());
            const auto third = Walk(0x2712, 0x74, 0xe8, 0, 0xc);
            if (!third.HasValue())
                return Core::Unexpected(third.Error());
            if (first.Value() && second.Value() && third.Value())
                ++m_tour.step;
            return {};
        }
        case 6:
        case 0xe:
        {
            const bool first = m_tour.step == 6;
            const auto done = Act(first ? 0x2711 : 0x2712, 8, 1, false, false);
            if (!done.HasValue())
                return Core::Unexpected(done.Error());
            if (!done.Value())
                return {};
            return first ? Create(0x159, 0x6d, 0xe5, 0, true, true, KeepSpeed)
                         : Create(0x158, 0x72, 0xe5, 0, true, true, KeepSpeed);
        }
        case 7:
        case 9:
        case 0xb:
        case 0xf:
        case 0x11:
        case 0x13:
        case 0x17:
        case 0x19:
        case 0x1b:
            Wait(0x294);
            return {};
        case 8:
            return Create(0x159, 0x6e, 0xe6, 0, true, true, KeepSpeed);
        case 0xa:
            return Create(0x159, 0x70, 0xe6, 0, true, true, KeepSpeed);
        case 0xc:
            return Create(0x159, 0x71, 0xe5, 0, true, true, KeepSpeed);
        case 0x10:
            return Create(0x158, 0x73, 0xe6, 0, true, true, KeepSpeed);
        case 0x12:
            return Create(0x158, 0x75, 0xe6, 0, true, true, KeepSpeed);
        case 0x14:
            return Create(0x158, 0x76, 0xe5, 0, true, true, KeepSpeed);
        case 0x16:
        case 0x18:
        case 0x1a:
        case 0x1c:
        {
            // 0x404240..0x40426d: the row of the 0xe3 at 0x6e, 0x70, 0x72 and 0x74, and 0x403d40.
            const std::int32_t x = 0x6e + (m_tour.step - 0x16);
            if (auto created = Create(0x155, x, 0xe3, 0, true, true, KeepSpeed); !created.HasValue())
                return created;
            RaiseTheLevel();
            return {};
        }
        case 0x1e:
            return Discard(Act(10000, 8, 1, false, true));
        case 0x1f:
            Wait(2000);
            return {};
        default:
            m_tour.arrived = false;
            return {};
        }
    }

    Result CreateTheDefenders()
    {
        struct Spawn
        {
            std::int32_t type;
            std::int32_t x;
            std::int32_t y;
        };
        constexpr std::array<Spawn, 13> Spawns{{{0x15c, 0x6e, 0xf0},
                                                {0x15c, 0x72, 0xf0},
                                                {0x15c, 0x76, 0xf0},
                                                {0x155, 0x6e, 0xf2},
                                                {0x155, 0x70, 0xf2},
                                                {0x155, 0x72, 0xf2},
                                                {0x155, 0x74, 0xf2},
                                                {0x155, 0x76, 0xf2},
                                                {0x155, 0x6e, 0xf4},
                                                {0x155, 0x70, 0xf4},
                                                {0x155, 0x72, 0xf4},
                                                {0x155, 0x74, 0xf4},
                                                {0x155, 0x76, 0xf4}}};
        for (std::size_t index = 0; index < Spawns.size(); ++index)
        {
            // The last one advances and carries the sparks.
            const bool last = index + 1 == Spawns.size();
            const Spawn& spawn = Spawns[index];
            if (auto created = Create(spawn.type, spawn.x, spawn.y, 0, last, last, KeepSpeed); !created.HasValue())
                return created;
        }
        return {};
    }

    Result WalkTheDefenders()
    {
        struct Goal
        {
            std::int32_t key;
            std::int32_t x;
            std::int32_t y;
            std::uint16_t speed;
        };
        constexpr std::array<Goal, 28> Goals{
            {{10000, 0x72, 0xde, 9},    {0x2711, 0x6e, 0xde, 0xc}, {0x2712, 0x76, 0xde, 0xc},
             {0x2713, 0x6b, 0xdb, 0xc}, {0x2714, 0x6c, 0xdc, 0xc}, {0x2715, 0x6e, 0xdc, 0xc},
             {0x2716, 0x6f, 0xdb, 0xc}, {0x2717, 0x74, 0xdb, 0xc}, {0x2718, 0x75, 0xdc, 0xc},
             {0x2719, 0x77, 0xdc, 0xc}, {0x271a, 0x78, 0xdb, 0xc}, {0x271b, 0x6e, 0xd9, 0xc},
             {0x271c, 0x70, 0xd9, 0xc}, {0x271d, 0x72, 0xd9, 0xc}, {0x271e, 0x74, 0xd9, 0xc},
             {0x271f, 0x6e, 0xe3, 0xc}, {0x2720, 0x72, 0xe3, 0xc}, {0x2721, 0x76, 0xe3, 0xc},
             {0x2722, 0x6e, 0xe5, 0xc}, {0x2723, 0x70, 0xe5, 0xc}, {0x2724, 0x72, 0xe5, 0xc},
             {0x2725, 0x74, 0xe5, 0xc}, {0x2726, 0x76, 0xe5, 0xc}, {0x2727, 0x6e, 0xe7, 0xc},
             {0x2728, 0x70, 0xe7, 0xc}, {0x2729, 0x72, 0xe7, 0xc}, {0x272a, 0x74, 0xe7, 0xc},
             {0x272b, 0x76, 0xe7, 0xc}}};
        // The 28 walk before checking whether all arrived.
        bool all = true;
        for (const Goal& goal : Goals)
        {
            const auto arrived = Walk(goal.key, goal.x, goal.y, 0, goal.speed);
            if (!arrived.HasValue())
                return Core::Unexpected(arrived.Error());
            all = all && arrived.Value();
        }
        if (all)
            ++m_tour.step;
        return {};
    }

    // 0x4042c0: the defenders in rows 0xf0..0xf4, who walk to those of 0xd9..0xe7; then, to (0x72, 0xa0).
    Result TheDefenders()
    {
        if (!m_tour.arrived)
        {
            HeadTo(m_tour, 0x72, 0xa0, 0, FastLeg);
            return {};
        }
        switch (m_tour.step)
        {
        case 0:
            return CreateTheDefenders();
        case 1:
        case 3:
            Wait(1000);
            return {};
        case 2:
            return WalkTheDefenders();
        case 4:
            return Discard(Act(10000, 8, 1, false, true));
        case 5:
            Wait(0xa8c);
            return {};
        case 6:
            return Discard(Act(10000, 9, 1, false, true));
        case 7:
            Wait(3000);
            return {};
        default:
            m_tour.arrived = false;
            return {};
        }
    }

    // 0x404830: removes the script's ones (0x403d60) and goes back to key 10000; the 27 of the altars, without sparks;
    // then, to (0x79, 0x4b). Two of the spawns advance: +0x140 goes from 1 to 3.
    Result TheAltars()
    {
        if (!m_tour.arrived)
        {
            HeadTo(m_tour, 0x79, 0x4b, 0, FastLeg);
            return {};
        }
        if (m_tour.step == 0)
        {
            RemoveTheCameraTourActors(m_context.world, m_tour);
            m_tour.nextActorKey = FirstTourActor;
            ++m_tour.step;
            return {};
        }
        if (m_tour.step != 1)
        {
            m_tour.arrived = false;
            return {};
        }
        struct Spawn
        {
            std::int32_t type;
            std::int32_t x;
            std::int32_t y;
            bool advance;
        };
        constexpr std::array<Spawn, 27> Spawns{
            {{0x154, 0x6e, 0x4d, false}, {0x154, 0x7d, 0x4d, false}, {0x155, 0x5a, 0x25, false},
             {0x155, 0x6c, 0x49, false}, {0x155, 0x6d, 0x4b, false}, {0x155, 0x6e, 0x49, false},
             {0x155, 0x6f, 0x4b, false}, {0x155, 0x70, 0x49, false}, {0x155, 0x7b, 0x49, false},
             {0x155, 0x7c, 0x4b, false}, {0x155, 0x7d, 0x49, false}, {0x155, 0x7e, 0x4b, false},
             {0x155, 0x7f, 0x49, false}, {0x155, 0xb0, 0x14, false}, {0x155, 0x75, 0x4d, false},
             {0x155, 0x77, 0x4d, false}, {0x155, 0x79, 0x4d, true},  {0x154, 0x77, 0x53, false},
             {0x158, 0x76, 0x4f, false}, {0x158, 0x78, 0x4f, false}, {0x158, 0x77, 0x5a, false},
             {0x159, 0x74, 0x51, false}, {0x159, 0x77, 0x51, false}, {0x159, 0x7a, 0x51, false},
             {0x154, 0x77, 0x57, false}, {0x15c, 0x74, 0x5a, false}, {0x15c, 0x7a, 0x5a, true}}};
        for (const Spawn& spawn : Spawns)
        {
            if (auto created = Create(spawn.type, spawn.x, spawn.y, 0, spawn.advance, false, KeepSpeed);
                !created.HasValue())
                return created;
        }
        return {};
    }

    // 0x404bb0: the last two of the altars change to action 3 with the 0xed; then, the end: 0x403d60 and +0x158 at 1.
    Result TheEnd()
    {
        if (!m_tour.arrived)
        {
            RemoveTheCameraTourActors(m_context.world, m_tour);
            m_tour.skipped = true;
            return {};
        }
        switch (m_tour.step)
        {
        case 0:
            Wait(2000);
            return {};
        case 1:
            if (auto acted = Discard(Act(0x2729, 3, 1, true, false)); !acted.HasValue())
                return acted;
            return Discard(Act(0x272a, 3, 1, true, true));
        case 2:
            Wait(4000);
            return {};
        default:
            m_tour.arrived = false;
            return {};
        }
    }

    static Result Discard(const Core::Expected<bool, std::string>& done)
    {
        if (!done.HasValue())
            return Core::Unexpected(done.Error());
        return {};
    }

    const CameraTourContext& m_context;
    Kernel::CameraTour& m_tour;
};
} // namespace

} // namespace Client::Events::Crywolf

namespace Client::Effects
{
// 0x403ae7..0x403d02 and 0x4c98a0..0x4c9ac1: the width is drawn even when the pool is full.
Core::Expected<void, std::string> CreateArrivalSparks(Kernel::ActorState& actor, Kernel::WorldState& world,
                                                      Crt::CrtRandom& random)
{
    const auto joint = [&](std::int32_t type, glm::vec3& from, glm::vec3& to, std::int32_t subtype, float width)
    {
        return Joints::CreateFaunaJoint(
            world.DrawTail().joints,
            Kernel::JointRequest{type, from, to, actor.angles, subtype, nullptr, width, -1, 0, 0, -1}, random);
    };
    glm::vec3 corner = actor.position;
    corner.x = Math::F32(static_cast<double>(corner.x) + 20.0);
    corner.y = Math::F32(static_cast<double>(corner.y) + 20.0);
    constexpr std::array<int, 4> WidthBases{60, 50, 50, 60};
    for (const int base : WidthBases)
    {
        const float width = static_cast<float>(random.Next() % 10 + base);
        auto made = joint(0x615, corner, corner, 7, width);
        if (!made.HasValue())
            return Core::Unexpected(std::move(made).Error());
    }
    for (int index = 0; index < 3; ++index)
    {
        auto made =
            world.Particles().CreateChecked({0x5f6, actor.position, actor.angles, actor.light, 1, 5.0f}, 0.0f, random);
        if (!made.HasValue())
            return Core::Unexpected(std::string("0x403c37/0x4c99e0: no se pudo crear el polvo de llegada 0x5f6/1"));
    }
    glm::vec3 target = actor.position;
    target.z = Math::F32(static_cast<double>(target.z) + 120.0);
    for (int index = 0; index < 4; ++index)
    {
        auto made = joint(0x614, actor.position, target, 17, 10.0f);
        if (!made.HasValue())
            return Core::Unexpected(std::move(made).Error());
    }
    return {};
}
} // namespace Client::Effects

namespace Client::Events::Crywolf
{

bool CameraTourRunning(const Kernel::CameraTour& tour)
{
    return !tour.skipped && !tour.waiting && tour.stage == TourStage;
}

void ResetTheCameraTour(Kernel::CameraTour& tour)
{
    tour = Kernel::CameraTour{};
}

void RemoveTheCameraTourActors(Kernel::WorldState& world, const Kernel::CameraTour& tour)
{
    for (std::int32_t key = FirstTourActor; key < tour.nextActorKey; ++key)
        Actors::RemoveActor(world, key);
}

Core::Expected<void, std::string> StepTheCameraTour(const CameraTourContext& context)
{
    Kernel::CameraTour& tour = context.world.CameraTour();
    // Its cells and its characters are Crywolf's: elsewhere the order waits, and leaving in the middle ends the tour.
    const bool inCrywolf = context.world.CurrentMap() == Maps::CrywolfMap;
    if (!inCrywolf && CameraTourRunning(tour))
        tour.stage = UndoStage;
    // 0x4033f0.
    if (inCrywolf && tour.stage == TourStage && tour.waiting && TourTimerFires(tour, context.now, TourDelay))
        tour.waiting = false;
    if (tour.stage == UndoStage)
    {
        RemoveTheCameraTourActors(context.world, tour);
        ResetTheCameraTour(tour);
    }
    if (!CameraTourRunning(tour))
        return {};
    // 0x4035a3..0x4035da: the stage is 2 (0x4033d0 asks for it), so the branch of 5 (0x403660) and the other one
    // (0x403d60 and 0x403300) are not reached. First 0x403390.
    if (!context.releaseTheUi)
        return Core::Unexpected(std::string("0x4035d3: 0x403390 (0x5be150 y 0x657880(0x1b)) sin la UI del juego"));
    if (auto released = context.releaseTheUi(); !released.HasValue())
        return released;
    return TourScript(context, tour).Step();
}
} // namespace Client::Events::Crywolf
