#include "Player/In/PoisonDamageReply.h"

#include "Crt/CrtRandom.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Models/LogicalAccess.h"
#include "Protocol/Player/PoisonDamage.h"
#include "support/PlayerActors.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>

// Client::Player::In::ApplyPoisonDamage: 0x4e30e2, the F3 07. With the own record open (0x4e79a0 and 0x40f370), the
// life (+0x22) drops by the damage, or goes to 0 when the damage is larger. The values are made up.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Models::OwnRecordCloseRandoms;
using Client::Protocol::Player::PoisonDamage;
using Client::Tests::AfterDraws;

constexpr std::uint32_t Seed = 0x4e30e2;

// On the heap: the WorldState does not fit in Windows' 1 MB stack beside the test's frames.
struct Poisoned
{
    explicit Poisoned(std::uint16_t life)
    {
        world->OwnCharacter().life = life;
    }

    void Apply(std::uint16_t damage)
    {
        Client::Player::In::ApplyPoisonDamage(PoisonDamage{.damage = damage}, *world, random);
    }

    std::unique_ptr<WorldState> world = std::make_unique<WorldState>();
    CrtRandom random{Seed};
};

// 0x4e3116..0x4e311c: the life is at least the damage, so SUB.
TEST(PoisonDamageReplyTest, TheLifeDropsByTheDamage)
{
    Poisoned poisoned(300);
    poisoned.Apply(9);
    EXPECT_EQ(poisoned.world->OwnCharacter().life, 291);

    Poisoned exact(9);
    exact.Apply(9);
    EXPECT_EQ(exact.world->OwnCharacter().life, 0);
}

// 0x4e3118 and 0x4e3122: a damage larger than the life leaves it at 0, not wrapped around.
TEST(PoisonDamageReplyTest, ADamageLargerThanTheLifeLeavesItAtZero)
{
    Poisoned poisoned(8);
    poisoned.Apply(9);
    EXPECT_EQ(poisoned.world->OwnCharacter().life, 0);

    Poisoned full(0x7fff);
    full.Apply(0xffff);
    EXPECT_EQ(full.world->OwnCharacter().life, 0);
}

// 0x4e3133: 0x40f370 closes the record, with its 3,848 rand() when no access is left; with one still open, none.
TEST(PoisonDamageReplyTest, ClosingTheRecordDrawsItsRandomsOnlyWhenNoAccessIsLeft)
{
    Poisoned closed(100);
    closed.Apply(1);
    EXPECT_EQ(closed.random.State(), AfterDraws(Seed, OwnRecordCloseRandoms).State());
    EXPECT_EQ(closed.world->OwnRecordDepth(), 0);

    Poisoned open(100);
    open.world->OwnRecordDepth() = 1;
    open.Apply(1);
    EXPECT_EQ(open.random.State(), CrtRandom(Seed).State());
    EXPECT_EQ(open.world->OwnRecordDepth(), 1);
}
} // namespace
