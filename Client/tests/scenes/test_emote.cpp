#include "Network/Xor32Packet.h"
#include "Models/IModelLibrary.h"
#include "Actors/Emote.h"

#include "Data/Models/Model.h"
#include "Tables/PlayerModels.h"
#include "Network/Delivery.h"
#include "Protocol/Movement/Movement.h"
#include "Protocol/Outgoing.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Render/TextureSlot.h"
#include "Kernel/ActorState.h"
#include "Tables/AddedEmotes.h"
#include "Tables/ModelSlot.h"

#include "support/Bytes.h"
#include "support/PlayerActors.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

// Actors::PlayTheEmote (0x576a60) and DoTheEmote (a case of 0x576eb0): the gate, the elf's +1 and the C1 05 18s. The
// values come from the ASM (0x576a84..0x576e97 and the cases), not from a run.
namespace
{
using Client::Actors::EmoteCase;
using Client::Actors::EmoteContext;
using Client::Kernel::ActorState;
using Client::Tests::Bytes;
using Client::Tests::SameBytes;

constexpr std::uint8_t ElfClass = 2;
// A type that is not a player, like a transformed one's (0x45), with its actions.
constexpr std::uint16_t TransformedModel = 0x30;

// Player.bmd with 205 actions and a transformed one's model, with as many as the test says; no other.
class EmoteModels final : public Client::Models::IModelLibrary
{
public:
    const Client::Data::Models::Model* Find(Client::Models::ModelId) const override
    {
        return nullptr;
    }
    const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId model) const override
    {
        if (model == Client::Tables::ModelIdOf(Client::Tables::PlayerSkeletonModel))
            return &player;
        return model.Value() == TransformedModel ? &transformed : nullptr;
    }
    std::span<const Client::Render::TextureSlot> MeshTextures(Client::Models::ModelId) const override
    {
        return {};
    }
    Client::Models::Skeleton player = Client::Tests::PlayerActionsSkeleton();
    Client::Models::Skeleton transformed;
};

class EmoteTest : public ::testing::Test
{
protected:
    EmoteContext Context()
    {
        return EmoteContext{
            .hero = *m_hero, .models = m_models, .send = [this](std::uint8_t direction, std::uint8_t action) {
                m_sent.push_back(Client::Protocol::Movement::WriteAction(direction, action));
            }};
    }

    // The C1 18s sent, all equal to C1 05 18 [direction] [action] in clear and with the XOR32.
    void ExpectSent(std::size_t count, std::uint8_t direction, std::uint8_t action)
    {
        ASSERT_EQ(m_sent.size(), count);
        for (const Client::Protocol::Outgoing& sent : m_sent)
        {
            EXPECT_EQ(sent.delivery, Client::Network::Delivery::Clear);
            EXPECT_TRUE(SameBytes(Client::Network::Xor32Decode(sent.packet).Bytes(),
                                  Bytes({0xc1, 5, 0x18, direction, action})));
        }
    }

    std::unique_ptr<ActorState> m_hero = std::make_unique<ActorState>(Client::Tests::UnarmedPlayer());
    EmoteModels m_models;
    std::vector<Client::Protocol::Outgoing> m_sent;
};

// 0x576a84..0x576a94 and a case: with the action from 1 to 12 or 0x8a, the animation and two equal C1 18s (Q-C776),
// both with the direction of the hero's angle.
TEST_F(EmoteTest, AStandingHeroAnimatesAndSendsTwoEqualActions)
{
    std::vector<std::uint8_t> standing;
    for (std::uint8_t action = 1; action <= 0xc; ++action)
        standing.push_back(action);
    standing.push_back(0x8a);
    for (const std::uint8_t action : standing)
    {
        SCOPED_TRACE(action);
        m_sent.clear();
        m_hero->animation.action = action;
        m_hero->angles.z = 100.0f;
        ASSERT_TRUE(Client::Actors::DoTheEmote(EmoteCase{0x99, 0x83}, Context()).HasValue());
        EXPECT_EQ(m_hero->animation.action, 0x99);
        ExpectSent(2, 3, 0x83);
    }
}

// Walking (0x0d..0x21), attacking or in any other action, only the case's C1 18, and the hero is not animated.
TEST_F(EmoteTest, AHeroThatIsNotStandingSendsOnlyTheCase)
{
    std::vector<std::uint8_t> moving{0, 0x89, 0x8b, 0x99, 0xca};
    for (std::uint8_t action = 0xd; action <= 0x21; ++action)
        moving.push_back(action);
    for (const std::uint8_t action : moving)
    {
        SCOPED_TRACE(action);
        m_sent.clear();
        m_hero->animation.action = action;
        m_hero->angles.z = -30.0f;
        ASSERT_TRUE(Client::Actors::DoTheEmote(EmoteCase{0xa9, 0x8b}, Context()).HasValue());
        EXPECT_EQ(m_hero->animation.action, action);
        ExpectSent(1, 0, 0x8b);
    }
}

// 0x576a9d..0x576abc: with the elf (+0x1d4 & 7 == 2, also with the upper bits) the next animation, except from 0xb7 to
// 0xc0; the other classes, the same one.
TEST_F(EmoteTest, TheElfTakesTheNextAnimationOutsideTheSharedOnes)
{
    struct Case
    {
        std::uint8_t characterClass;
        std::uint8_t animation;
        std::uint8_t played;
    };
    const std::vector<Case> cases = {
        {ElfClass, 0x99, 0x9a}, {ElfClass, 0xb5, 0xb6}, {ElfClass, 0xb6, 0xb7}, {ElfClass, 0xb7, 0xb7},
        {ElfClass, 0xbc, 0xbc}, {ElfClass, 0xc0, 0xc0}, {ElfClass, 0xc1, 0xc2}, {0x12, 0x9f, 0xa0},
        {0x0a, 0xad, 0xae},     {0x1a, 0xbe, 0xbe},     {0, 0x99, 0x99},        {1, 0xb5, 0xb5},
        {3, 0xa7, 0xa7},        {0x10, 0xb1, 0xb1},     {0x11, 0xaf, 0xaf},     {7, 0xa1, 0xa1},
    };
    for (const Case& tested : cases)
    {
        SCOPED_TRACE(testing::Message() << "clase " << int{tested.characterClass} << ", animación "
                                        << int{tested.animation});
        m_sent.clear();
        m_hero->characterClass = tested.characterClass;
        m_hero->animation.action = 1;
        const auto played = Client::Actors::PlayTheEmote(*m_hero, EmoteCase{tested.animation, 0x8d}, Context());
        ASSERT_TRUE(played.HasValue());
        EXPECT_TRUE(played.Value());
        EXPECT_EQ(m_hero->animation.action, tested.played);
        ExpectSent(1, 1, 0x8d);
    }
}

// 0x4ea030 does not set an animation the model lacks, but 0x576a60 sends its C1 18 anyway.
TEST_F(EmoteTest, AnAnimationTheModelDoesNotHaveStillSends)
{
    m_models.player.actions.resize(0x99);
    m_hero->animation.action = 2;
    ASSERT_TRUE(Client::Actors::DoTheEmote(EmoteCase{0x99, 0x83}, Context()).HasValue());
    EXPECT_EQ(m_hero->animation.action, 2);
    ExpectSent(2, 1, 0x83);
}

// The guild war (0x4d8473, milestone 8) calls 0x576a60 with another character: the gate, the class and the animation
// are its own, but the C1 18's direction always comes from the hero's angle ([0x743a170] + 0x24).
TEST_F(EmoteTest, AnotherActorTakesTheDirectionFromTheHero)
{
    auto other = std::make_unique<ActorState>(Client::Tests::UnarmedPlayer(ElfClass));
    other->animation.action = 0x8a;
    other->angles.z = 200.0f;
    m_hero->angles.z = 0.0f;
    m_hero->animation.action = 0x20;
    const auto played = Client::Actors::PlayTheEmote(*other, EmoteCase{0xc0, 0x94}, Context());
    ASSERT_TRUE(played.HasValue());
    EXPECT_TRUE(played.Value());
    EXPECT_EQ(other->animation.action, 0xc0);
    EXPECT_EQ(m_hero->animation.action, 0x20);
    ExpectSent(1, 1, 0x94);

    m_sent.clear();
    other->animation.action = 0x0d;
    const auto walking = Client::Actors::PlayTheEmote(*other, EmoteCase{0xad, 0x8d}, Context());
    ASSERT_TRUE(walking.HasValue());
    EXPECT_FALSE(walking.Value());
    EXPECT_EQ(other->animation.action, 0x0d);
    EXPECT_TRUE(m_sent.empty());
}

// Without a sender, the error with the send's address; the animation is already set, as in the original.
TEST_F(EmoteTest, WithoutASenderTheEmoteIsAnError)
{
    m_hero->animation.action = 1;
    const auto done = Client::Actors::DoTheEmote(EmoteCase{0x99, 0x83},
                                                 EmoteContext{.hero = *m_hero, .models = m_models, .send = {}});
    ASSERT_FALSE(done.HasValue());
    EXPECT_NE(done.Error().find("0x576b3e"), std::string::npos);
    EXPECT_EQ(m_hero->animation.action, 0x99);
}

// 0x4ea036..0x4ea054: 0x4ea030 looks at the actions of the model of the character's type (+2). A transformed hero
// animates with its model's, not with Player.bmd's; without the model, the error. The C1 18s go out the same.
TEST_F(EmoteTest, TheAnimationUsesTheModelOfTheActorType)
{
    m_hero->type = TransformedModel;
    m_hero->animation.action = 1;
    m_models.transformed.actions.resize(0x99);
    ASSERT_TRUE(Client::Actors::DoTheEmote(EmoteCase{0x99, 0x83}, Context()).HasValue());
    EXPECT_EQ(m_hero->animation.action, 1);
    ExpectSent(2, 1, 0x83);

    m_sent.clear();
    m_models.transformed.actions.resize(0x9a);
    ASSERT_TRUE(Client::Actors::DoTheEmote(EmoteCase{0x99, 0x83}, Context()).HasValue());
    EXPECT_EQ(m_hero->animation.action, 0x99);
    ExpectSent(2, 1, 0x83);

    m_sent.clear();
    m_hero->type = 0x31;
    m_hero->animation.action = 1;
    const auto missing = Client::Actors::DoTheEmote(EmoteCase{0x99, 0x83}, Context());
    ASSERT_FALSE(missing.HasValue());
    EXPECT_NE(missing.Error().find("0x4ea030"), std::string::npos);
    EXPECT_TRUE(m_sent.empty());
}
// MuRet's added emote goes the way of a case: with the hero standing, its action and two equal C1 18.
TEST_F(EmoteTest, AnAddedEmoteAnimatesAndSendsItsActionTwice)
{
    m_models.player.actions.resize(210);
    m_hero->animation.action = 1;
    m_hero->angles.z = 100.0f;
    const Client::Tables::AddedEmote wave{
        .action = 205, .elfAction = 207, .keysPerStep = 0.32f, .repeats = true, .triggers = {"wave"}};

    ASSERT_TRUE(Client::Actors::DoTheAddedEmote(wave, Context()).HasValue());

    EXPECT_EQ(m_hero->animation.action, 205);
    ExpectSent(2, 3, 205);
}

// An elf takes the row's elfAction, and the C1 18 still carries the action.
TEST_F(EmoteTest, AnElfTakesTheAddedEmotesElfAction)
{
    m_models.player.actions.resize(210);
    m_hero->characterClass = ElfClass;
    m_hero->animation.action = 1;
    const Client::Tables::AddedEmote wave{
        .action = 205, .elfAction = 207, .keysPerStep = 0.32f, .repeats = true, .triggers = {"wave"}};

    ASSERT_TRUE(Client::Actors::DoTheAddedEmote(wave, Context()).HasValue());

    EXPECT_EQ(m_hero->animation.action, 207);
    ExpectSent(2, 1, 205);
}
} // namespace
