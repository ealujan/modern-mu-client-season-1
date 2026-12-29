#include "Kernel/GameContext.h"

#include "Core/TextCodec.h"
#include "Kernel/CursorItem.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <utility>

namespace
{
using Client::Kernel::GameContext;

TEST(GameContextTest, TheHeroIsTheFirstActorUntilOneIsNamed)
{
    GameContext context;
    EXPECT_EQ(context.HeroIndex(), std::size_t{0});
    EXPECT_EQ(&context.Hero(), &context.Actors()[0]);
}

TEST(GameContextTest, SetHeroMakesThatActorTheHero)
{
    GameContext context;
    context.SetHero(5);
    EXPECT_EQ(&context.Hero(), &context.Actors()[5]);
    EXPECT_EQ(context.HeroIndex(), std::size_t{5});
}

TEST(GameContextTest, ThePoolHoldsTheOriginalsFourHundredAndOneActors)
{
    const GameContext context;
    EXPECT_EQ(context.Actors().size(), std::size_t{401});
}

TEST(GameContextTest, TheWorldStateForwardsTheSharedCoreToItsContext)
{
    Client::Kernel::WorldState world;
    GameContext& context = world.Context();
    EXPECT_EQ(world.Actors().data(), context.Actors().data());
    EXPECT_EQ(&world.OwnCharacter(), &context.OwnCharacter());
    EXPECT_EQ(&world.Inventory(), &context.Inventory());
    EXPECT_EQ(&world.Map(), &context.Map());
    EXPECT_EQ(&world.States(), &context.States());
    EXPECT_EQ(&world.CurrentMap(), &context.CurrentMap());
    EXPECT_EQ(&world.Cursor(), &context.Cursor());
    EXPECT_EQ(&world.Encodings(), &context.Encodings());
}

TEST(GameContextTest, TheTextsAreWindows1252UntilTheClientSaysOtherwise)
{
    const GameContext context;
    EXPECT_EQ(context.Encodings().server, Client::Core::TextEncoding::Windows1252);
    EXPECT_EQ(context.Encodings().data, Client::Core::TextEncoding::Windows1252);
}

TEST(GameContextTest, TheMapAndTheCursorStartAsTheOriginalLeavesThem)
{
    const GameContext context;
    EXPECT_EQ(Client::Maps::Number(context.CurrentMap()), -1);
    EXPECT_EQ(context.Cursor().grid, Client::Kernel::CursorGrid::None);
    EXPECT_EQ(context.Cursor().count, 0);
}

TEST(GameContextTest, TheWorldStatesHeroIsItsContextsHero)
{
    Client::Kernel::WorldState world;
    world.Context().SetHero(3);
    EXPECT_EQ(&world.Hero(), &world.Context().Hero());
    EXPECT_EQ(&std::as_const(world).Hero(), &world.Actors()[3]);
}
} // namespace
