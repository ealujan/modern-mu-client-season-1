#pragma once

#include "Crt/CrtRandom.h"
#include "Tables/ItemCode.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"
#include "Tables/ItemTable.h"
#include "Models/Skeleton.h"
#include "Kernel/ActorState.h"
#include "support/TableFiles.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <utility>
#include <vector>

// Helpers for the tests of 0x512a30 and 0x4f2250: a player, Player.bmd's actions, a synthetic Item.bmd and seeds of the
// CRT's rand() that give the path a test asks for.
namespace Client::Tests
{
// Player.bmd's actions that 0x4ea030 looks at: 205, as many as P-C14 a dumps. Without keys: these tests do not advance
// the animation.
inline constexpr std::size_t PlayerActionCount = 205;

inline Models::Skeleton PlayerActionsSkeleton()
{
    Models::Skeleton skeleton;
    skeleton.actions.resize(PlayerActionCount);
    return skeleton;
}

// A player with nothing in the hands, the wings or the pet, outside the safe zone.
inline Kernel::ActorState UnarmedPlayer(std::uint8_t characterClass = 0)
{
    Kernel::ActorState actor;
    actor.type = Tables::Word(Tables::PlayerSkeletonModel);
    actor.characterClass = characterClass;
    actor.hands[0].model = Kernel::NoItemModel;
    actor.hands[1].model = Kernel::NoItemModel;
    actor.wings.model = Kernel::NoItemModel;
    actor.pet.model = Kernel::NoItemModel;
    // 0x511290: without a guild (+0x1f2 at −1) and +0x376 at 0xffff (0x511d72), an untransformed player's.
    actor.word1f2 = Kernel::NoItemModel;
    actor.word376 = 0xffff;
    return actor;
}

// Item.bmd with byte +0x1e at 1 in the record of each model of `markedModels` (the type is the model minus 0x212) and
// everything else at 0.
inline Tables::ItemTable ItemsMarking(std::initializer_list<std::uint16_t> markedModels)
{
    constexpr std::size_t MarkOffset = 0x1e;
    std::vector<std::byte> plain(Tables::ItemTableSize);
    for (const std::uint16_t model : markedModels)
    {
        const auto type = static_cast<std::size_t>(model - Tables::FirstItemModel);
        plain[type * Tables::ItemRecordSize + MarkOffset] = std::byte{1};
    }
    const std::vector<std::byte> encrypted = EncryptRecords(std::move(plain), Tables::ItemRecordSize);
    return Tables::ItemTable(std::span<const std::byte>(encrypted));
}

// The first seed from 1 with which `wanted` gives true over a freshly seeded CrtRandom.
template <typename Predicate> std::uint32_t FirstSeedWhere(Predicate wanted)
{
    for (std::uint32_t seed = 1;; ++seed)
    {
        Crt::CrtRandom random(seed);
        if (wanted(random))
        {
            return seed;
        }
    }
}

// A CrtRandom seeded with `seed` after `draws` rand() calls.
inline Crt::CrtRandom AfterDraws(std::uint32_t seed, int draws)
{
    Crt::CrtRandom random(seed);
    for (int draw = 0; draw < draws; ++draw)
    {
        static_cast<void>(random.Next());
    }
    return random;
}
} // namespace Client::Tests
