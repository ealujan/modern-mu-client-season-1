#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "FrontEnd/LoadingViews.h"
#include "Input/InputState.h"
#include "Render/UiImage.h"
#include "Scenes/LoadingScene.h"
#include "Scenes/SceneContext.h"
#include "Scenes/WorldLoadingScene.h"
#include "support/FakeTextureStore.h"
#include "support/FrontEndScenes.h"
#include "support/GuiParity.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// The loading screens fill views (front end Task 7): what each view holds, and that the scenes draw from them what the
// ported drawing drew, against Task 2's recording.
namespace
{
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::Core::PixelSize;
using Client::Render::DesignScale;
using Client::Scenes::LoadingAdvances;
using Client::Scenes::LoadingScene;
using Client::Scenes::SceneContext;
using Client::Scenes::WorldLoadingScene;
using Client::Tests::FakeTextureStore;
using Client::Tests::RecordingSink;
using Client::Tests::TemporaryFolder;

std::filesystem::path RecordedFile(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "front-end" / name;
}

// Task 2's rand.txt: the cloth's rand() the last frame of each layer took in its draw, by "<layer> <w>x<h>".
std::map<std::string, int> RecordedDrawRands()
{
    std::map<std::string, int> drawn;
    for (const std::string& line : Client::Tests::ReadLines(RecordedFile("rand.txt")))
    {
        const std::size_t draw = line.rfind(" draw +");
        EXPECT_NE(draw, std::string::npos) << line;
        if (draw == std::string::npos)
            continue;
        drawn[line.substr(0, line.find(" step +"))] = std::stoi(line.substr(draw + 7));
    }
    return drawn;
}

bool IsALoadingLayer(std::string_view name)
{
    return name.starts_with("loading-") || name == "world-loading";
}

// The loading scene with no models, as its own tests make it; the view reads no context.
struct LoadingHarness
{
    LoadingHarness() : log(sink, LogLevel::Debug) {}
    TemporaryFolder folder{"loading-views"};
    FakeTextureStore store;
    RecordingSink sink;
    Log log;
    LoadingScene scene{SceneContext{folder.Path(), store, log}};
};

TEST(LoadingViewsTest, TheSplitDrawsTheSameLoading)
{
    const std::vector<Client::Tests::RecordedCase> quads = Client::Tests::ReadRecordedCases(RecordedFile("quads.txt"));
    const std::vector<Client::Tests::RecordedCase> handOffs =
        Client::Tests::ReadRecordedCases(RecordedFile("handoff.txt"));
    const std::map<std::string, int> rands = RecordedDrawRands();
    std::size_t compared = 0;
    for (const PixelSize screen : Client::Tests::FrontEndScreens)
    {
        const Client::Tests::SceneLayers drawn = Client::Tests::DrawnSceneLayers(screen);
        for (const Client::Tests::RecordedCase& layer : drawn.cases)
        {
            if (!IsALoadingLayer(layer.name))
                continue;
            SCOPED_TRACE(std::format("{} on {} x {}", layer.name, screen.width, screen.height));
            const auto same = [&](const Client::Tests::RecordedCase& one)
            { return one.name == layer.name && one.screen == screen; };
            const auto quad = std::ranges::find_if(quads, same);
            const auto leaves = std::ranges::find_if(handOffs, same);
            ASSERT_NE(quad, quads.end());
            ASSERT_NE(leaves, handOffs.end());
            EXPECT_FALSE(layer.vertices.empty());
            Client::Tests::ExpectTheSameVertices(layer.vertices, quad->vertices);
            EXPECT_EQ(layer.handOff, quad->handOff);
            EXPECT_EQ(layer.handOff, leaves->handOff);
            ++compared;
        }
        std::size_t counted = 0;
        for (const std::string& line : drawn.rands)
        {
            if (!IsALoadingLayer(line.substr(0, line.find(' '))))
                continue;
            const std::size_t draw = line.rfind(" draw +");
            ASSERT_NE(draw, std::string::npos) << line;
            const auto recordedRand = rands.find(line.substr(0, line.find(" step +")));
            ASSERT_NE(recordedRand, rands.end()) << line;
            EXPECT_EQ(std::stoi(line.substr(draw + 7)), recordedRand->second) << line;
            ++counted;
        }
        EXPECT_EQ(counted, 4U);
    }
    EXPECT_EQ(compared, 8U);
}

TEST(LoadingViewsTest, TheBarWidthFollowsTheAdvance)
{
    LoadingHarness tested;
    const PixelSize screen{1024, 768};
    EXPECT_EQ(tested.scene.View(screen).barWidth, 0);
    const Client::Input::InputState input;
    tested.scene.Step(input);
    EXPECT_EQ(tested.scene.View(screen).barWidth, 65);
    for (int advance = 1; advance < 5; ++advance)
        tested.scene.Step(input);
    EXPECT_EQ(tested.scene.View(screen).barWidth, 328);
    for (int advance = 5; advance < LoadingAdvances; ++advance)
        tested.scene.Step(input);
    EXPECT_EQ(tested.scene.View(screen).barWidth, 656);
}

TEST(LoadingViewsTest, TheScalesAreTheDesignsOnTheScreen)
{
    LoadingHarness tested;
    for (const PixelSize screen : Client::Tests::FrontEndScreens)
    {
        const Client::FrontEnd::LoadingView loading = tested.scene.View(screen);
        EXPECT_EQ(loading.scaleX, DesignScale(screen.width, 800));
        EXPECT_EQ(loading.scaleY, DesignScale(screen.height, 600));
        const WorldLoadingScene world{SceneContext{tested.folder.Path(), tested.store, tested.log}};
        const Client::FrontEnd::WorldLoadingView mosaic = world.View(screen);
        EXPECT_EQ(mosaic.scaleX, DesignScale(screen.width, 800));
        EXPECT_EQ(mosaic.scaleY, DesignScale(screen.height, 600));
    }
}
} // namespace
