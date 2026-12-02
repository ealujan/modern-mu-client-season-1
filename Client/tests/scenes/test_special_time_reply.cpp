#include "Player/In/SpecialTimeReply.h"

#include "Crt/CrtRandom.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Network/Delivery.h"
#include "Network/Xor32Packet.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Models/LogicalAccess.h"
#include "Player/ItemSetOptionList.h"
#include "Player/ItemSetState.h"
#include "Player/OwnStatHelpers.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Player/SpecialTime.h"
#include "Ui/GameUiState.h"
#include "support/Bytes.h"
#include "support/PlayerActors.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>

// Client::Player::In::ApplyItemSpecialTime: 0x4d4020, the encrypted 29. The time goes to the own record's timer, its
// bit of +0x3c turns on and the stats that bit changes are recomputed, each with the record open and closed. The values
// are made up.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::OwnCharacterRecord;
using Client::Kernel::WorldState;
using Client::Models::OwnRecordCloseRandoms;
using Client::Protocol::Player::ItemSpecialTime;
using Client::Tests::AfterDraws;

constexpr std::uint32_t Seed = 0x4d4020;
// What the use's request leaves in 0x5767954 (Items/InventoryMoves.h, 0x5767954 at 10).
constexpr std::int32_t UseWait = 10;

// The own record with its equipment empty, as the F3 03 leaves it (0x4c47c8): the stats it recomputes need no
// Item.bmd. On the heap: the WorldState does not fit in Windows' 1 MB stack beside the test's frames.
struct SpecialTime
{
    SpecialTime()
    {
        world->OwnCharacter().ClearEquipmentForEntry();
        Own().agility = 40;
        Own().strength = 30;
        Own().energy = 20;
        world->Runtime().ui.field5767954 = UseWait;
    }

    OwnCharacterRecord& Own()
    {
        return world->OwnCharacter();
    }

    void Apply(std::uint8_t timer, std::uint16_t time)
    {
        const auto applied =
            Client::Player::In::ApplyItemSpecialTime(ItemSpecialTime{timer, time}, *world, random, nullptr);
        ASSERT_TRUE(applied.HasValue()) << applied.Error();
    }

    std::unique_ptr<WorldState> world = std::make_unique<WorldState>();
    CrtRandom random{Seed};
};

// 0x4d47ea..0x4d47f5: the WORD of +0x3e + 2 × pkt[3] takes the time times 0x18, in 16 bits (IMUL AX, AX, 0x18).
TEST(SpecialTimeReplyTest, TheTimeTimes0x18GoesToItsTimer)
{
    struct Case
    {
        std::uint8_t timer;
        std::uint16_t OwnCharacterRecord::*word;
    };
    for (const Case tested : {Case{0, &OwnCharacterRecord::word3e}, Case{1, &OwnCharacterRecord::word40},
                              Case{2, &OwnCharacterRecord::word42}})
    {
        SpecialTime special;
        special.Apply(tested.timer, 80);
        EXPECT_EQ(special.Own().*tested.word, 80 * 0x18) << static_cast<int>(tested.timer);

        // 0x1001 × 0x18 = 0x18018: AX keeps 0x8018.
        SpecialTime wrapped;
        wrapped.Apply(tested.timer, 0x1001);
        EXPECT_EQ(wrapped.Own().*tested.word, 0x8018) << static_cast<int>(tested.timer);
    }
}

// 0x4d49d7 and 0x4d4877: timers 0 and 2 turn on bits 0x01 and 0x08, and 0x54fe10 adds their 20 to both speeds; the
// class's base is the agility over 20 and over 10.
TEST(SpecialTimeReplyTest, TimersZeroAndTwoAddTwentyToTheSpeeds)
{
    struct TimerBit
    {
        std::uint8_t timer = 0;
        std::uint8_t bit = 0;
    };
    for (const auto& [timer, bit] : {TimerBit{.timer = 0, .bit = 0x01}, TimerBit{.timer = 2, .bit = 0x08}})
    {
        SpecialTime special;
        special.Apply(timer, 1);

        EXPECT_EQ(special.Own().speedAdjustBits, bit) << static_cast<int>(timer);
        EXPECT_EQ(special.Own().attackSpeed, 40 / 20 + 20) << static_cast<int>(timer);
        EXPECT_EQ(special.Own().magicSpeed, 40 / 10 + 20) << static_cast<int>(timer);
    }
}

// 0x4d4900..0x4d4917: timer 1 turns on bit 0x02 and runs 0x54efe0 and 0x54f9b0, without clearing the set options'
// marks first (0x4fc450 clears them, 0x4d4020 does not), and does not touch the speeds.
TEST(SpecialTimeReplyTest, TimerOneRecomputesWords50To5cWithTheMarksItFinds)
{
    SpecialTime special;
    special.world->ItemSets().list.used.fill(1);
    OwnCharacterRecord expected = special.Own();
    Client::Player::ItemSetOptionList expectedOptions = special.world->ItemSets().list;
    const Client::Player::OwnEquipmentOverride held{};
    ASSERT_TRUE(Client::Player::UpdateOwnWords50To56(expected, held, nullptr, &expectedOptions).HasValue());
    ASSERT_TRUE(Client::Player::UpdateOwnWords5aAnd5c(expected, held, nullptr, &expectedOptions).HasValue());

    special.Apply(1, 1);

    EXPECT_EQ(special.Own().speedAdjustBits, 0x02);
    EXPECT_EQ(special.Own().word50, expected.word50);
    EXPECT_EQ(special.Own().word52, expected.word52);
    EXPECT_EQ(special.Own().word54, expected.word54);
    EXPECT_EQ(special.Own().word56, expected.word56);
    EXPECT_EQ(special.Own().word5a, expected.word5a);
    EXPECT_EQ(special.Own().word5c, expected.word5c);
    EXPECT_EQ(special.world->ItemSets().list.used, expectedOptions.used);
    EXPECT_EQ(special.Own().attackSpeed, 0);
}

// 0x4d47fa..0x4d483e and 0x4d4a18: the record closes twice, each time with the 3,848 rand() of 0x40b4d0; then the
// use's wait goes to 0 (0x4d4a2b).
TEST(SpecialTimeReplyTest, TheRecordClosesTwiceAndTheUseWaitEnds)
{
    SpecialTime special;

    special.Apply(0, 1);

    EXPECT_EQ(special.world->Runtime().ownRecordDepth, 0);
    EXPECT_EQ(special.random.State(), AfterDraws(Seed, 2 * OwnRecordCloseRandoms).State());
    EXPECT_EQ(special.world->Runtime().ui.field5767954, 0);
}

// With the record already open, neither close leaves it without accesses: no rand().
TEST(SpecialTimeReplyTest, AnOpenRecordSpendsNoRandoms)
{
    SpecialTime special;
    special.world->Runtime().ownRecordDepth = 1;

    special.Apply(2, 1);

    EXPECT_EQ(special.world->Runtime().ownRecordDepth, 1);
    EXPECT_EQ(special.random.State(), CrtRandom(Seed).State());
}

// 0x4d47f5: a timer past 2 writes a WORD of the record past +0x42, which MuRet's record does not have.
TEST(SpecialTimeReplyTest, ATimerPastTwoStopsAtItsWrite)
{
    SpecialTime special;

    const auto applied =
        Client::Player::In::ApplyItemSpecialTime(ItemSpecialTime{3, 1}, *special.world, special.random, nullptr);

    ASSERT_FALSE(applied.HasValue());
    EXPECT_NE(applied.Error().find("0x4d47f5"), std::string::npos) << applied.Error();
    EXPECT_NE(applied.Error().find("+0x44"), std::string::npos) << applied.Error();
    EXPECT_EQ(special.Own().addedPoints, 0);
    EXPECT_EQ(special.world->Runtime().ui.field5767954, UseWait);
}

// 0x4d404a..0x4d4706: in clear, the report draws the padding's and the serial's rand() from the world's CRT.
TEST(SpecialTimeReplyTest, TheClearAnswerDrawsTwoRandoms)
{
    CrtRandom random(Seed);

    const Client::Protocol::Outgoing answer = Client::Player::In::AnswerTheClearItemSpecialTime(random);

    EXPECT_EQ(random.State(), AfterDraws(Seed, 2).State());
    EXPECT_EQ(answer.delivery, Client::Network::Delivery::Encrypted);
    EXPECT_TRUE(Client::Tests::SameBytes(Client::Network::Xor32Decode(answer.packet).Bytes(),
                                         Client::Tests::Bytes({0xc1, 0x06, 0xf1, 0x03, 0x00, 0x29})));
}
} // namespace
