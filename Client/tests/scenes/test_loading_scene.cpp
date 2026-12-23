#include "Scenes/LoadingScene.h"

#include "Assets/GameModels.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Input/InputState.h"
#include "Render/QuadCorner.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"
#include "Tables/GameData.h"
#include "Scenes/IScene.h"
#include "Scenes/LoginScene.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/SceneContext.h"
#include "Kernel/SceneId.h"
#include "Scenes/SceneManager.h"
#include "Assets/TextureSets.h"
#include "support/FakeClock.h"
#include "support/FakeSceneFrameHooks.h"
#include "support/FakeTextureStore.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingSink.h"
#include "support/SceneDataFiles.h"
#include "support/ScenePrinters.h"
#include "support/TemporaryFolder.h"
#include "FrontEnd/LoginModels.h"
#include "support/FixedRandom.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Client::Scenes::LoadingScene: scene 1 (0x622e40, with its UI of 0x65eeb0 and its frames of 0x65f200), with a
// synthetic Data\ and the fake texture table.
namespace
{
using Client::Assets::LoadingTextureSet;
using Client::Assets::LoginTextureSet;
using Client::Assets::WindowTextureSet;
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::Core::PixelSize;
using Client::Input::InputState;
using Client::Kernel::SceneId;
using Client::Render::BlendMode;
using Client::Render::DesignScale;
using Client::Render::QuadCorner;
using Client::Render::QuadCorners;
using Client::Render::TextureSlot;
using Client::Render::UiImage;
using Client::Render::UiImageCorners;
using Client::Scenes::LoadingAdvances;
using Client::Scenes::LoadingScene;
using Client::Scenes::LoginScene;
using Client::Scenes::SceneContext;
using Client::Scenes::SceneManager;
using Client::Tests::FakeClock;
using Client::Tests::FakeSceneFrameHooks;
using Client::Tests::FakeTextureStore;
using Client::Tests::FixedSeed;
using Client::Tests::FrameEvent;
using Client::Tests::RecordingFrameTarget;
using Client::Tests::RecordingSink;
using Client::Tests::StoreCall;
using Client::Tests::TemporaryFolder;
using Client::Tests::WriteTextureSet;

struct Harness
{
    explicit Harness(PixelSize screen = {640, 480}) : log(sink, LogLevel::Debug), target(screen)
    {
        WriteTextureSet(folder.Path(), LoadingTextureSet);
    }

    std::vector<FrameEvent> Frame()
    {
        Client::Render::Frame::SceneCanvas& canvas = target.BeginFrame(std::chrono::milliseconds{40});
        scene.Render(canvas);
        target.Present();
        return target.frames.back().events;
    }

    TemporaryFolder folder{"loading-scene"};
    FakeTextureStore store;
    RecordingSink sink;
    Log log;
    RecordingFrameTarget target;
    LoadingScene scene{SceneContext{folder.Path(), store, log}};
    InputState input;
};

// 0x622e40 uploads its six with their sampling, in the table's order.
TEST(LoadingSceneTest, EnterLoadsItsSixTextures)
{
    Harness tested;

    const auto entered = tested.scene.Enter();

    ASSERT_TRUE(entered.HasValue()) << entered.Error();
    EXPECT_EQ(tested.store.loaded, (std::vector<std::uint16_t>{0x71e, 0x71f, 0x720, 0x721, 0x722, 0x723}));
    for (const auto& entry : LoadingTextureSet)
    {
        const auto loaded = tested.store.Find(TextureSlot{entry.slot});
        ASSERT_TRUE(loaded.has_value()) << entry.slot;
        EXPECT_EQ(loaded->sampling.filter, entry.sampling.filter) << entry.slot;
        EXPECT_EQ(loaded->sampling.wrap, entry.sampling.wrap) << entry.slot;
    }
}

TEST(LoadingSceneTest, AMissingTextureFailsWithItsName)
{
    Harness tested;
    std::filesystem::remove(tested.folder.Path() / "Interface/lo_mu_logo.OZT");

    const auto entered = tested.scene.Enter();

    ASSERT_FALSE(entered.HasValue());
    EXPECT_NE(entered.Error().find("Interface\\lo_mu_logo.tga"), std::string::npos) << entered.Error();
    EXPECT_EQ(tested.store.Size(), 0u);
}

// Eleven frames, 0 to 10, and on the next step it asks for the login (0x622f93).
TEST(LoadingSceneTest, GoesToTheLoginAfterTheLastAdvance)
{
    Harness tested;
    ASSERT_TRUE(tested.scene.Enter().HasValue());

    for (int step = 0; step < LoadingAdvances; ++step)
    {
        EXPECT_EQ(tested.scene.Next(), std::nullopt) << step;
        tested.scene.Step(tested.input);
    }
    EXPECT_EQ(tested.scene.Progress(), LoadingAdvances);
    EXPECT_EQ(tested.scene.Next(), std::nullopt);

    tested.scene.Step(tested.input);

    EXPECT_EQ(tested.scene.Next(), SceneId::Login);
    EXPECT_FALSE(tested.scene.WantsToQuit());
    EXPECT_FALSE(tested.scene.WantsTextInput());
}

// Like 0x63c150 with the six slots, at the end of 0x622e40.
TEST(LoadingSceneTest, LeaveReleasesItsSixSlots)
{
    Harness tested;
    ASSERT_TRUE(tested.scene.Enter().HasValue());

    tested.scene.Leave();

    EXPECT_EQ(tested.store.released, (std::vector<std::uint16_t>{0x71e, 0x71f, 0x720, 0x721, 0x722, 0x723}));
    EXPECT_EQ(tested.store.Size(), 0u);
}
// With the real SceneManager and login: the loading releases its six before the login uploads its 18 and the
// windows' 3, like 0x63c150 at the end of 0x622e40, before 0x634c60 calls 0x6349a0.
TEST(LoadingSceneTest, ReleasesItsSlotsBeforeTheLoginLoadsItsOwn)
{
    TemporaryFolder folder{"loading-to-login"};
    WriteTextureSet(folder.Path(), LoadingTextureSet);
    WriteTextureSet(folder.Path(), LoginTextureSet);
    WriteTextureSet(folder.Path(), WindowTextureSet);
    FakeTextureStore store;
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    RecordingFrameTarget target;
    FakeClock clock;
    const Client::Tables::GameData data;
    const Client::FrontEnd::SingleModelLibrary models;
    const SceneContext context{folder.Path(), store, log};
    FakeSceneFrameHooks hooks;
    SceneManager manager(
        [&](SceneId id) -> std::unique_ptr<Client::Scenes::IScene>
        {
            if (id == SceneId::Loading)
            {
                return std::make_unique<LoadingScene>(context);
            }
            if (id == SceneId::Login)
            {
                return std::make_unique<LoginScene>(context, data, models, nullptr, "0.0.0", FixedSeed);
            }
            return nullptr;
        },
        target, clock, hooks, log);
    ASSERT_TRUE(manager.Start(SceneId::Loading).HasValue());
    const InputState input;

    for (int step = 0; step < LoadingAdvances; ++step)
    {
        manager.Step(input);
        ASSERT_EQ(manager.Current(), SceneId::Loading) << step;
    }
    manager.Step(input);

    ASSERT_EQ(manager.Current(), SceneId::Login);
    const std::size_t loginSlots = LoginTextureSet.size() + WindowTextureSet.size();
    ASSERT_EQ(store.calls.size(), LoadingTextureSet.size() * 2 + loginSlots);
    for (std::size_t i = 0; i < store.calls.size(); ++i)
    {
        SCOPED_TRACE(i);
        const bool loading = i < LoadingTextureSet.size();
        const bool releasing = !loading && i < LoadingTextureSet.size() * 2;
        const StoreCall::Kind expected = releasing ? StoreCall::Kind::Release : StoreCall::Kind::Load;
        EXPECT_EQ(store.calls[i].kind, expected);
    }
    EXPECT_EQ(store.Size(), loginSlots);
}
// The loading reads the models in its advance 1 (0x61ccb0). Without Player.bmd, which the original requires (Q-C23),
// it does not go on: the scene asks to close and the error names the file (CL6.3).
TEST(LoadingSceneTest, AMissingPlayerFailsTheLoad)
{
    TemporaryFolder folder{"loading-scene-models"};
    WriteTextureSet(folder.Path(), LoadingTextureSet);
    FakeTextureStore store;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
    Client::Assets::GameModels models;
    LoadingScene scene{SceneContext{folder.Path(), store, log}, &models};
    ASSERT_TRUE(scene.Enter().HasValue());
    const Client::Input::InputState input;

    scene.Step(input);

    EXPECT_TRUE(scene.WantsToQuit());
    EXPECT_TRUE(std::ranges::any_of(sink.lines, [](const std::string& line)
                                    { return line.find("Player.bmd") != std::string::npos; }));
    for (int step = 0; step < 20; ++step)
    {
        scene.Step(input);
    }
    EXPECT_EQ(scene.Next(), std::nullopt);
}

} // namespace
