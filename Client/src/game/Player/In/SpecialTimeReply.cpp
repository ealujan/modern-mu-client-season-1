#include "Player/In/SpecialTimeReply.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Models/LogicalAccess.h"
#include "Player/ItemSetOptionList.h"
#include "Player/ItemSetState.h"
#include "Player/OwnStatHelpers.h"
#include "Player/OwnTimers.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Player/SpecialTime.h"
#include "Tables/ItemTable.h"
#include "Ui/GameUiState.h"

#include <array>
#include <cstdint>
#include <format>
#include <string>

namespace Client::Player::In
{
namespace
{
using Kernel::OwnCharacterRecord;

// 0x4d47f1: IMUL AX, AX, 0x18, in 16 bits.
constexpr int TimeScale = 0x18;
// 0x4d47f5: +0x3e + 2 × pkt[3].
constexpr int FirstTimerOffset = 0x3e;
// The padding's rand() (0x4d43f1) and the serial's close (0x40b3f0).
constexpr std::uint32_t C3Randoms = 2;

struct Timer
{
    std::uint16_t OwnCharacterRecord::*word = nullptr;
    std::uint8_t bit = 0;
};

constexpr std::array Timers{Timer{&OwnCharacterRecord::word3e, Word3eBit},
                            Timer{&OwnCharacterRecord::word40, Word40Bit},
                            Timer{&OwnCharacterRecord::word42, Word42Bit}};
// 0x4d4851: pkt[3] at 1 goes to 0x4d4895.
constexpr std::uint8_t SetOptionsTimer = 1;

// 0x4d4848's three cases: the record open (0x4d495a, 0x4d4895 and 0x4e79a0 at 0x4d4867), the timer's bit, its
// helpers and the close (0x4d4a18, or 0x40f370 at 0x4d488b).
Core::Expected<void, std::string> TurnOnTheTimer(Kernel::WorldState& world, std::uint8_t timer,
                                                 const Tables::ItemTable* items, Crt::CrtRandom& random)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    OwnCharacterRecord& own = world.OwnCharacter();
    const OwnEquipmentOverride held = HeldItemOf(runtime);
    const Models::LogicalAccess access(runtime.ownRecordDepth, random, Models::OwnRecordCloseRandoms);
    own.speedAdjustBits = static_cast<std::uint8_t>(own.speedAdjustBits | Timers.at(timer).bit);
    if (timer != SetOptionsTimer)
    {
        return UpdateOwnAttackAndMagicSpeeds(own, held, runtime.ownRecordDepth, random);
    }
    ItemSetOptionList& setOptions = world.ItemSets().list;
    if (auto updated = UpdateOwnWords50To56(own, held, items, &setOptions); !updated.HasValue())
    {
        return updated;
    }
    return UpdateOwnWords5aAnd5c(own, held, items, &setOptions);
}
} // namespace

Core::Expected<void, std::string> ApplyItemSpecialTime(const Protocol::Player::ItemSpecialTime& time,
                                                       Kernel::WorldState& world, Crt::CrtRandom& random,
                                                       const Tables::ItemTable* items)
{
    if (time.timer >= Timers.size())
    {
        return Core::Unexpected(std::format("0x4d47f5: timer {} of the 29 writes +0x{:x} of the own record", time.timer,
                                            FirstTimerOffset + 2 * time.timer));
    }
    Kernel::WorldRuntime& runtime = world.Runtime();
    {
        // 0x4d475f..0x4d47d4 opens the record and 0x4d47fa..0x4d483e closes it.
        const Models::LogicalAccess access(runtime.ownRecordDepth, random, Models::OwnRecordCloseRandoms);
        world.OwnCharacter().*Timers.at(time.timer).word = static_cast<std::uint16_t>(time.time * TimeScale);
    }
    if (auto turnedOn = TurnOnTheTimer(world, time.timer, items, random); !turnedOn.HasValue())
    {
        return turnedOn;
    }
    // 0x4d4a2b
    runtime.ui.field5767954 = 0;
    return {};
}

Protocol::Outgoing AnswerTheClearItemSpecialTime(Crt::CrtRandom& random)
{
    random.Discard(C3Randoms);
    return Protocol::Player::WriteClearItemSpecialTimeReport();
}
} // namespace Client::Player::In
