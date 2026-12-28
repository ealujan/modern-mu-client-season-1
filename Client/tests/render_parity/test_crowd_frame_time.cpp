#include "Core/Environment.h"
#include "Core/PixelSize.h"
#include "Gui/BubbleWindows.h"
#include "Gui/SkinFiles.h"
#include "Chat/BubblesView.h"
#include "Chat/ChatRuntime.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/SkinDocuments.h"
#include "support/HudNoticeScenes.h"
#include "support/ParityPictures.h"
#include "support/TemporaryFolder.h"

#include "Kernel/WorldState.h"
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iostream>
#include <memory>
#include <optional>
#include <ratio>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// What the HUD's 2D costs with the crowd of the heads' recording (chat Task 2): 40 players saying two-line messages in
// Lorencia, all in view, and 8 shop signs, 600 frames of the game's own 2D (Hud::DrawTheHud, with the bubbles and the
// signs drawn by season1's documents as the game scene draws them, with the backend's letters) at 1920 x 1080 on
// OpenGL and on SDL GPU (lavapipe on CI). The medians stay within 1.0 ms of the ported drawing's, recorded on the same
// machine in data/heads/crowd-ported.txt (ruling of chat Task 11); crowd-documents.txt keeps what they cost. The
// example skin's documents, another drawing of the same heads, are measured against season1's by blocks of frames that
// take turns, so that the machine's load falls on both. It measures only with MU_MEASURE_CROWD=1: a time is not a
// result a test run may fail on.
namespace Client::Tests
{
namespace
{
constexpr const char* MeasureVariable = "MU_MEASURE_CROWD";
constexpr int Frames = 600;
constexpr int Blocks = 25;
constexpr int BlockFrames = 24;
constexpr double GateMs = 1.0;
constexpr const char* ExampleSkinName = "ejemplo";
constexpr int Talkers = 40;
constexpr int Signs = 8;
constexpr Core::PixelSize FullHd{1920, 1080};
// The frames' clock, the 40 ms the other parity frames use.
constexpr auto FrameClock = std::chrono::milliseconds{40};

enum class Backend
{
    OpenGl,
    SdlGpu,
};

// The milliseconds a frame took, middle and 95th percentile.
struct CrowdTimes
{
    double medianMs = 0.0;
    double p95Ms = 0.0;
};

CrowdTimes TimesOf(std::vector<double> frames)
{
    std::ranges::sort(frames);
    const auto at = [&frames](double share) {
        return frames[std::min(frames.size() - 1,
                               static_cast<std::size_t>(share * static_cast<double>(frames.size())))];
    };
    return CrowdTimes{.medianMs = at(0.5), .p95Ms = at(0.95)};
}

// The ports the game scene sets for the heads (Scenes::ScopedHeadPorts, which the game library does not export): each
// view shown, drawn on the batch's canvas and flushed at its point, after the 2D before it.
PersonalShop::ShopSignsPorts SetHeadPorts(HudScene& crowd, GameGui::BubbleWindows& windows,
                                          Render::Frame::SceneCanvas& canvas)
{
    const auto flush = [&canvas]
    {
        if (canvas.gui.Commands().empty())
            return;
        canvas.flushSprites();
        canvas.flushGui();
    };
    crowd.world.States().chat.bubblePorts.show = [&windows, &canvas, flush](const Chat::BubblesView& view)
    {
        const Render::CanvasTransform on = canvas.sprites.ActiveCanvas();
        windows.ShowTheBubbles(view, on);
        windows.DrawTheBubbles(on, canvas.gui);
        flush();
    };
    PersonalShop::ShopSignsPorts signs;
    signs.show = [&windows, &canvas, flush](const PersonalShop::ShopSignsView& view)
    {
        const Render::CanvasTransform on = canvas.sprites.ActiveCanvas();
        windows.ShowTheSigns(view, canvas.sprites.CurrentColor(), canvas.sprites.Blend(), on);
        windows.DrawTheSigns(on, canvas.gui);
        flush();
    };
    return signs;
}

// `frames` frames of the crowd's HUD on one backend of `targets`: each is the frame target's own BeginFrame, the
// game's 2D with the documents at the heads' ports, the end of the frame's 2D and the present, which is what the game's
// frame is without the world; the screen is not read back. The first frame, not measured, makes the letters' textures,
// which then go to the backend's store.
std::optional<CrowdTimes> MeasureOn(ParityTargets& targets, Backend backend, HudScene& crowd,
                                    const Render::Frame::RasterizerFactory& letters, bool moving, int frames,
                                    const std::string& skin = std::string(Gui::Season1Skin))
{
    Render::Frame::IFrameTarget& target = backend == Backend::OpenGl ? targets.OpenGlFrame() : targets.SdlGpuFrame();
    SkinDocuments documents(crowd.screen, letters, nullptr, skin);
    const std::unique_ptr<GameGui::BubbleWindows> windows = documents.OpenWindows<GameGui::BubbleWindows>();
    if (windows == nullptr)
        return std::nullopt;
    std::vector<double> milliseconds;
    milliseconds.reserve(static_cast<std::size_t>(frames));
    std::size_t uploaded = 0;
    std::size_t drawn = 0;
    for (int frame = 0; frame <= frames; ++frame)
    {
        if (moving)
            StepTheCrowd(crowd, frame);
        const auto began = std::chrono::steady_clock::now();
        Render::Frame::SceneCanvas& canvas = target.BeginFrame(FrameClock);
        crowd.shopSigns = SetHeadPorts(crowd, *windows, canvas);
        DrawTheCrowdInto(crowd, canvas.sprites, canvas.text);
        canvas.flushModels();
        canvas.flushSprites();
        target.Present();
        const auto ended = std::chrono::steady_clock::now();
        if (frame == 0)
        {
            uploaded = documents.store.loaded.size();
            drawn = uploaded;
            EXPECT_TRUE(targets.Load(UploadedTo(documents.store)).HasValue());
            continue;
        }
        milliseconds.push_back(std::chrono::duration<double, std::milli>(ended - began).count());
    }
    crowd.world.States().chat.bubblePorts = {};
    crowd.shopSigns = {};
    EXPECT_GT(drawn, 0u) << "the documents drew letters";
    EXPECT_EQ(documents.store.loaded.size(), uploaded) << "the crowd's letters are made in the first frame";
    return TimesOf(std::move(milliseconds));
}

// What `measure` returns with CrowdScene(40, 8) at `size` and the targets of a window of its own. Without a backend (a
// test run without GL or lavapipe) the calling test is skipped and nothing is measured.
template <typename Measure> auto WithTheCrowd(Core::PixelSize size, const Measure& measure)
{
    using Measured = std::invoke_result_t<Measure, ParityTargets&, HudScene&, const Render::Frame::RasterizerFactory&>;
    auto loaded = Tables::LoadGameData(GoldenDir());
    EXPECT_TRUE(loaded.HasValue()) << (loaded.HasValue() ? "" : loaded.Error());
    if (!loaded.HasValue())
        return Measured{};
    const Tables::GameData data = std::move(loaded).Value();
    TemporaryFolder folder{"crowd-frame-time"};
    const Render::Frame::RasterizerFactory letters = TinyFonts(folder.Path());
    ParityTargets targets(size);
    targets.Open(letters);
    if (testing::Test::IsSkipped() || testing::Test::HasFatalFailure())
        return Measured{};
    EXPECT_TRUE(targets.Load({}).HasValue());
    const std::unique_ptr<HudScene> crowd = CrowdScene(Talkers, Signs, data, size);
    Measured measured = measure(targets, *crowd, letters);
    targets.Close();
    return measured;
}

// The name of a line of times: the backend and whether the crowd walks.
std::string NameOf(Backend backend, bool moving)
{
    return std::string(backend == Backend::OpenGl ? "opengl" : "sdl-gpu") + (moving ? "-moving" : "");
}

// The middle of the blocks' medians with each skin's documents.
struct SkinTimes
{
    double season1Ms = 0.0;
    double exampleMs = 0.0;
};

// Season1's documents and the example's take turns, a block each. A block opens its documents, for only one GUI lives
// in a process, and its first frame, which opens and uploads, is not counted.
std::optional<SkinTimes> MeasureBothSkins(ParityTargets& targets, Backend backend, HudScene& crowd,
                                          const Render::Frame::RasterizerFactory& letters, bool moving)
{
    std::vector<double> season1;
    std::vector<double> example;
    for (int block = 0; block < Blocks; ++block)
    {
        const auto before = MeasureOn(targets, backend, crowd, letters, moving, BlockFrames);
        const auto after = MeasureOn(targets, backend, crowd, letters, moving, BlockFrames, ExampleSkinName);
        if (!before || !after)
            return std::nullopt;
        season1.push_back(before->medianMs);
        example.push_back(after->medianMs);
    }
    return SkinTimes{.season1Ms = TimesOf(std::move(season1)).medianMs,
                     .exampleMs = TimesOf(std::move(example)).medianMs};
}

// The median of `backend`'s line in data/heads/crowd-ported.txt, or none when it has no such line.
std::optional<double> PortedMedianOf(std::string_view backend)
{
    constexpr std::string_view Field = "median_ms=";
    for (const std::string& line : ReadLines(RecordedDataDir() / "heads" / "crowd-ported.txt"))
    {
        const std::size_t at = line.find(Field);
        if (line.starts_with(std::string(backend) + " ") && at != std::string::npos)
            return std::stod(line.substr(at + Field.size()));
    }
    return std::nullopt;
}

class CrowdFrameTimeTest : public testing::Test
{
};

// Where each bubble and each sign's first row is in a frame of the crowd.
std::vector<int> HeadLeftsOf(HudScene& crowd)
{
    std::vector<int> lefts;
    crowd.world.States().chat.bubblePorts.show = [&lefts](const Chat::BubblesView& view)
    {
        for (const Chat::BubbleView& bubble : view.bubbles)
            lefts.push_back(bubble.left);
    };
    PersonalShop::ShopSignsPorts signs;
    signs.show = [&lefts](const PersonalShop::ShopSignsView& view)
    {
        for (const PersonalShop::ShopSignView& sign : view.signs)
            lefts.push_back(sign.rows.front().left);
    };
    crowd.shopSigns = signs;
    DrawTheCrowd(crowd);
    return lefts;
}

// The moving crowd is one: from a frame to the next every bubble and every sign is at another pixel.
TEST_F(CrowdFrameTimeTest, TheMovingCrowdMovesEveryHead)
{
    auto loaded = Tables::LoadGameData(GoldenDir());
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const Tables::GameData data = std::move(loaded).Value();
    const std::unique_ptr<HudScene> crowd = CrowdScene(Talkers, Signs, data, FullHd);
    StepTheCrowd(*crowd, 0);
    const std::vector<int> before = HeadLeftsOf(*crowd);
    StepTheCrowd(*crowd, 1);
    const std::vector<int> after = HeadLeftsOf(*crowd);

    ASSERT_EQ(before.size(), static_cast<std::size_t>(Talkers) + static_cast<std::size_t>(Signs));
    ASSERT_EQ(after.size(), before.size());
    for (std::size_t at = 0; at < before.size(); ++at)
        EXPECT_NE(after[at], before[at]) << at;
}

TEST_F(CrowdFrameTimeTest, TheCrowdStaysWithinItsFrameTime)
{
    const std::optional<std::string> asked = Core::ReadEnvironmentVariable(MeasureVariable);
    if (!asked.has_value() || *asked != "1")
        GTEST_SKIP() << "set " << MeasureVariable << "=1 to measure the crowd and write data/heads/crowd-documents.txt";
    std::vector<std::string> lines;
    for (const bool moving : {false, true})
    {
        for (const Backend backend : {Backend::OpenGl, Backend::SdlGpu})
        {
            const auto times = WithTheCrowd(FullHd, [&](ParityTargets& targets, HudScene& crowd, const auto& letters)
                                            { return MeasureOn(targets, backend, crowd, letters, moving, Frames); });
            if (!times)
                return;
            const std::string name = NameOf(backend, moving);
            lines.push_back(std::format("{} {}x{} frames={} talkers={} signs={} median_ms={:.3f} p95_ms={:.3f}", name,
                                        FullHd.width, FullHd.height, Frames, Talkers, Signs, times->medianMs,
                                        times->p95Ms));
            const std::optional<double> ported = PortedMedianOf(name);
            ASSERT_TRUE(ported.has_value()) << name;
            EXPECT_LE(times->medianMs, *ported + GateMs) << name;
        }
    }
    const std::filesystem::path path = RecordedDataDir() / "heads" / "crowd-documents.txt";
    WriteLines(
        path, lines,
        "chat Task 11: what the frames of crowd-ported.txt cost with season1's documents drawing the bubbles and "
        "the signs,\non the same machine, measured with MU_MEASURE_CROWD=1.");
}

// The example skin's names, balloons and signs, in letters of its own over plates, cost at most 1.0 ms a frame more
// than season1's with the same crowd, standing and walking (the owner's order of 28/12).
TEST_F(CrowdFrameTimeTest, TheExampleSkinsCrowdCostsLittleMoreThanSeason1s)
{
    const std::optional<std::string> asked = Core::ReadEnvironmentVariable(MeasureVariable);
    if (!asked.has_value() || *asked != "1")
        GTEST_SKIP() << "set " << MeasureVariable << "=1 to measure the example skin's crowd against season1's";
    for (const bool moving : {false, true})
    {
        for (const Backend backend : {Backend::OpenGl, Backend::SdlGpu})
        {
            const auto times = WithTheCrowd(FullHd, [&](ParityTargets& targets, HudScene& crowd, const auto& letters)
                                            { return MeasureBothSkins(targets, backend, crowd, letters, moving); });
            if (!times)
                return;
            std::cout << std::format("{} blocks={}x{} season1_ms={:.3f} example_ms={:.3f} more_ms={:+.3f}\n",
                                     NameOf(backend, moving), Blocks, BlockFrames, times->season1Ms, times->exampleMs,
                                     times->exampleMs - times->season1Ms)
                      << std::flush;
            EXPECT_LE(times->exampleMs, times->season1Ms + GateMs) << NameOf(backend, moving);
        }
    }
}
} // namespace
} // namespace Client::Tests
