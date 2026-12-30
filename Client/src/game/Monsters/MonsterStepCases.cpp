#include "Ui/GameText.h"
#include "Monsters/MonsterStepCases.h"

#include "Core/Expected.h"
#include "Core/Letters.h"
#include "Core/TextCodec.h"
#include "Tables/PlayerModels.h"
#include "Tables/TextTable.h"
#include "Maps/MapId.h"
#include "Math/X87.h"
#include "Models/Animation.h"
#include "Kernel/ActorState.h"
#include "Monsters/MonsterCreation.h"
#include "Kernel/CastleSiegeFlags.h"
#include "Kernel/ShownName.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldTextQueue.h"
#include "Crt/SprintfFormat.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Client::Monsters
{
namespace
{
constexpr Maps::MapId CastleMap = Maps::CastleSiegeMap;

using Math::D;
using Math::F32;

// The 32-bit dec, which wraps at the minimum.
std::int32_t Decremented(std::int32_t value)
{
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(value) - 1u);
}

// 0x42db4b..0x42dc28: gates 286 and 287.
Core::Expected<void, std::string> StepTheGate(Kernel::ActorState& actor, const CastleObjectStep& step)
{
    Kernel::CastleSiegeFlags& flags = step.castleFlags;
    constexpr float Reach = 500.0f; // 0x43fa0000
    constexpr std::uint8_t Front = 1;
    constexpr std::int32_t OpenTime = 300; // 0x12c
    constexpr std::uint8_t Opened = 2;
    const auto setAction = [&actor, &step](std::uint8_t action,
                                           std::string_view address) -> Core::Expected<void, std::string>
    {
        if (step.skeleton == nullptr)
            return Core::Unexpected(std::format("{}: falta el modelo {:#x} para 0x4ea030", address, actor.type));
        Models::SetAction(actor.animation, *step.skeleton, action);
        return {};
    };
    if (actor.byte110 == 0)
    {
        actor.dword100 = 0;
        if (PlayerNear(actor, step.pool, Front, Reach) || flags.castleByte7239d8 == Opened)
        {
            constexpr std::uint8_t OpenedAction = 4;
            if (auto set = setAction(OpenedAction, "0x42db87"); !set.HasValue())
                return set;
            flags.castleByte7239d8 = Opened;
            actor.byte110 = 1;
            actor.dword100 = OpenTime;
        }
    }
    constexpr std::uint8_t OpeningAction = 5;
    if (actor.animation.action != OpeningAction && actor.byte110 != 0 &&
        (actor.dword100 < 0 || flags.castleByte7239d8 == 0))
    {
        if (PlayerNear(actor, step.pool, Front, Reach))
        {
            actor.dword100 = OpenTime;
            flags.castleByte7239d8 = Opened;
        }
        else
        {
            if (auto set = setAction(0, "0x42dc00"); !set.HasValue())
                return set;
            actor.byte110 = 0;
            flags.castleByte7239d8 = 0;
        }
    }
    actor.dword100 = Decremented(actor.dword100);
    return {};
}
} // namespace

Core::Expected<void, std::string> QueueTheGateName(const Kernel::ActorState& actor, const Tables::TextTable* texts,
                                                   Core::TextEncoding server, Kernel::WorldTextQueue& queue)
{
    constexpr std::size_t LevelText = 1176; // 0x77133fc
    if (texts == nullptr)
        return Core::Unexpected<std::string>("0x4fd63b: falta Text.bmd para el nombre del 0xc5 (Text[1176])");
    const std::optional<std::string_view> format = texts->Text(LevelText);
    if (!format)
        return Core::Unexpected<std::string>("0x4fd63b: Text.bmd no tiene el texto 1176");
    // 0x4fd625: the wsprintfA of the +0x1d9 name, which without a 0 would go on into +0x1f6 (Q-C847).
    const auto name = ActorCString(actor, 0x4fd625);
    if (!name.HasValue())
        return Core::Unexpected(name.Error());
    std::string text = Crt::Sprintf("%s .", Kernel::ShownName(name.Value(), server));
    text += Crt::Sprintf(*format, static_cast<std::uint32_t>(actor.level));
    // 0x4fd5f3: the two stack buffers are 100 bytes (0xf8 − 0x94).
    constexpr std::size_t Buffer = 100;
    if (Ui::PassesTheBuffer(texts, Core::LettersIn(text), Buffer))
        return Core::Unexpected(std::format("0x4fd67c: el nombre del 0xc5 con su nivel ocupa {} bytes y se pasa del "
                                            "buffer de 100",
                                            Core::LettersIn(text) + 1));
    Kernel::QueueWorldText(queue, text, actor.position);
    return {};
}

void StepTheFallingBall(Kernel::ActorState& actor, const std::function<double(float, float)>& height)
{
    StepTheFallingBall(actor, height, Kernel::OriginalStepTime());
}

void StepTheFallingBall(Kernel::ActorState& actor, const std::function<double(float, float)>& height,
                        const Kernel::StepTime& time)
{
    actor.position.z = F32(D(actor.position.z) + D(time.Rate(actor.floatE4))); // 0x4fb91f
    constexpr float Gravity = 6.0f;                                            // 0x6b87f4
    constexpr double Lift = 30.0;                                              // 0x6b8858
    constexpr float Bounce = -0.4f;                                            // 0x6ba18c
    constexpr float Damping = 0.8f;                                            // 0x6b8a38
    actor.floatE4 = F32(D(actor.floatE4) - D(time.Rate(Gravity)));             // 0x4fb936
    const double ground = height(actor.position.x, actor.position.y) + Lift;
    // 0x4fb950: fcom with the stored z; with the height above (ordered), z takes it.
    if (ground > D(actor.position.z))
    {
        actor.position.z = F32(ground);
        actor.floatE4 = F32(D(actor.floatE4) * D(Bounce));
    }
    actor.angles.x = F32(D(actor.angles.x) + D(time.Rate(actor.floatCC))); // 0x4fb976
    actor.angles.y = F32(D(actor.angles.y) + D(time.Rate(actor.floatD0))); // 0x4fb982
    actor.angles.z = F32(D(time.Rate(actor.floatD4)) + D(actor.angles.z)); // 0x4fb991
    const float damping = time.Decay(Damping);                             // 0x4fb99d
    actor.floatCC = F32(D(actor.floatCC) * D(damping));
    actor.floatD0 = F32(D(actor.floatD0) * D(damping));
    actor.floatD4 = F32(D(actor.floatD4) * D(damping));
}

bool PlayerNear(const Kernel::ActorState& object, std::span<const Kernel::ActorState> pool, std::uint8_t mode,
                float range)
{
    using Kernel::PlayerKind;
    constexpr std::size_t Pool = 400; // 0x190
    for (std::size_t slot = 0; slot < std::min(pool.size(), Pool); ++slot)
    {
        const Kernel::ActorState& player = pool[slot];
        if (player.kind != PlayerKind || !Tables::IsPlayerType(player.type) || !player.seen)
            continue;
        const double dx = D(object.position.x) - D(player.position.x);
        const double dy = D(object.position.y) - D(player.position.y);
        switch (mode)
        {
        case 0:
            // 0x42a05c..0x42a07c: C0 with NaN too.
            if (!(dx >= D(range)) && !(dy >= 100.0))
                return true;
            break;
        case 1:
            // 0x42a085..0x42a0b2: |dx| below 1 or NaN.
            if (!(std::abs(dx) >= 1.0) && dy > 0.0 && !(dy >= D(range)))
                return true;
            break;
        case 2:
            if (!(std::sqrt(dy * dy + dx * dx) >= D(range)))
                return true;
            break;
        default:
            break;
        }
    }
    return false;
}

Core::Expected<void, std::string> StepTheCastleObject(Kernel::ActorState& actor, const CastleObjectStep& step)
{
    Kernel::CastleSiegeFlags& flags = step.castleFlags;
    if (step.map != CastleMap)
        return {};
    switch (actor.word376)
    {
    case 216: // 0x42dacb
    {
        if (!step.height)
            return Core::Unexpected<std::string>("0x42dad6: falta la altura del terreno (0x5f93c0) para el 216");
        constexpr double Raise = 200.0; // 0x6b8928
        actor.position.z = F32(step.height(actor.position.x, actor.position.y) + Raise);
        flags.castleFlags7239e4 = actor.flags78;
        actor.byte42c = actor.flags78 != 0 ? 1 : 0;
        return {};
    }
    case 277: // 0x42db0f
        flags.castleGatesClosed = 1;
        return {};
    case 278: // 0x42dc29
    {
        constexpr std::uint8_t Marked = 0x80;
        if (actor.byte42d == Marked)
        {
            flags.castleMarkX = actor.position.x;
            flags.castleMarkY = actor.position.y;
        }
        return {};
    }
    case 283: // 0x42db1c: 0x4294b0.
        actor.dword58 = flags.siegeActive ? -1 : -2;
        actor.byte42c = flags.siegeActive ? 1 : 0;
        return {};
    case 286:
    case 287:
        return StepTheGate(actor, step);
    default:
        return {};
    }
}
} // namespace Client::Monsters
