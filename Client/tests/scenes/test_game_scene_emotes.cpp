#include "Network/Xor32Packet.h"
#include "Scenes/GameScene.h"

#include "Session/ServerSession.h"
#include "FrontEnd/SessionState.h"
#include "Core/Expected.h"
#include "Tables/PlayerModels.h"
#include "Tables/TextTable.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"
#include "Models/Cloth.h"
#include "Models/ModelTextureSlots.h"
#include "Models/Skeleton.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/TextureSlot.h"
#include "Kernel/ActorState.h"
#include "Assets/FaunaModels.h"
#include "FrontEnd/LoginModels.h"
#include "Scenes/SceneContext.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Session/ModuleStates.h"

#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/ChatTexts.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/PlayerActors.h"
#include "support/SameBytes.h"
#include "support/SceneDataFiles.h"
#include "support/SessionHarness.h"
#include "support/TestGameServer.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string_view>

// The chat goes through GameScene before the first draw: the transformed one's model lives in fauna and Player in
// the base library. Querying only the base would stop at 0x576abf before the two C1 18 and the chat (06 § El emote).
namespace
{
constexpr std::uint16_t TransformedModel = 0x171;
constexpr std::int32_t Monster32Resource = 0x1f;
constexpr std::int32_t LorenciaMap = 0;
constexpr Client::Render::TextureSlot FaunaFirstTexture{0x500};

class LetterMeasure final : public Client::Render::Text::ITextMeasure
{
public:
    [[nodiscard]] Client::Render::Text::TextExtent Measure(Client::Render::Text::FontKind /*font*/,
                                                           std::string_view text) const override
    {
        return {static_cast<int>(text.size()) * 6, 13};
    }
};

TEST(GameSceneEmoteTest, ATransformedHeroSendsBothActionsAndTheChatBeforeTheFirstDraw)
{
    Client::Tests::LoggedInSession online;
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    online.session.RequestCharacterList();
    online.ReceiveTheList({{0, "Heroe"}});
    online.session.ChooseCharacter(std::uint8_t{0});
    ASSERT_NE(online.session.ChosenCharacter(), nullptr);

    // The fauna models keep the backend: store outlives states, also if an ASSERT ends the test early.
    Client::Tests::FakeTextureStore store;
    auto world = std::make_unique<Client::Kernel::WorldState>();
    Client::Session::ModuleStates states;
    Client::Models::ClothWorld cloth;
    Client::FrontEnd::SingleModelLibrary models;
    models.Set(Client::Tables::PlayerSkeletonModel, {}, Client::Tests::PlayerActionsSkeleton(), {});
    const std::filesystem::path dataRoot = Client::Tests::RepoDataDir();
    const Client::Tables::TextTable texts = Client::Tests::MakeTextTable(Client::Tests::ChatTexts());
    LetterMeasure letters;
    Client::Scenes::GameScene scene(Client::Scenes::SceneContext{.dataRoot = dataRoot,
                                                                 .textures = store,
                                                                 .log = online.log,
                                                                 .cloth = &cloth,
                                                                 .world = world.get(),
                                                                 .textMeasure = &letters,
                                                                 .states = &states},
                                    &online.session, &models, nullptr, nullptr, nullptr, nullptr, &texts);
    const auto entered = scene.Enter();
    ASSERT_TRUE(entered.HasValue()) << entered.Error();
    scene.Step(Client::Input::InputState{});
    ASSERT_FALSE(scene.Failure().has_value()) << *scene.Failure();
    ASSERT_EQ(online.session.State(), Client::FrontEnd::SessionState::EnteringWorld);
    ASSERT_FALSE(world->Runtime().drawingEnabled);

    Client::Models::ModelTextureSlots slots{FaunaFirstTexture};
    Client::Assets::FaunaModelLoadContext load{dataRoot, store, online.log, slots};
    const auto loaded = states.assets.fauna.LoadMonster(Monster32Resource, LorenciaMap, load);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    ASSERT_EQ(models.SkeletonOf(Client::Models::ModelId{TransformedModel}), nullptr);
    const auto* skeleton = states.assets.fauna.SkeletonOf(Client::Models::ModelId{TransformedModel});
    ASSERT_NE(skeleton, nullptr);
    ASSERT_EQ(skeleton->actions.size(), 8u);
    auto& hero = world->Hero();
    hero = Client::Tests::UnarmedPlayer();
    hero.alive = true;
    hero.type = TransformedModel;
    hero.name = Client::Tests::NameBytes("Heroe");
    hero.animation.action = 1;
    hero.angles.z = 100.0f;
    const std::size_t sentBefore = online.socket.sent.size();
    Client::Input::InputState input;
    input.Apply(Client::Input::InputEvent{.kind = Client::Input::InputEvent::Kind::Text, .text = "\rhola ^^\r"});

    scene.Step(input);

    ASSERT_FALSE(scene.Failure().has_value()) << *scene.Failure();
    EXPECT_FALSE(world->Runtime().drawingEnabled);
    EXPECT_EQ(hero.animation.action, 1); // 0x4ea030 does not change to 0xaf: Monster32 has only eight actions.
    Client::Network::PacketSerials serials;
    const auto received =
        Client::Tests::AsTheGameServerReceives(std::span(online.socket.sent).subspan(sentBefore), serials);
    ASSERT_EQ(received.packets.size(), 3u);
    EXPECT_TRUE(Client::Tests::SameBytes(Client::Network::Xor32Decode(received.packets[0]).Bytes(),
                                         Client::Tests::Bytes({0xc1, 5, 0x18, 3, 0x8e})));
    EXPECT_TRUE(Client::Tests::SameBytes(Client::Network::Xor32Decode(received.packets[1]).Bytes(),
                                         Client::Tests::Bytes({0xc1, 5, 0x18, 3, 0x8e})));
    EXPECT_TRUE(Client::Tests::SameBytes(Client::Network::Xor32Decode(received.packets[2]).Bytes(),
                                         Client::Tests::Bytes({0xc1, 0x15, 0x00, 'H', 'e', 'r', 'o', 'e', 0,   0, 0,
                                                               0,    0,    'h',  'o', 'l', 'a', ' ', '^', '^', 0})));
}
} // namespace
