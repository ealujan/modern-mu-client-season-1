#include "Core/Environment.h"
#include "Core/PixelSize.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/HudNoticeScenes.h"
#include "support/ParityPictures.h"
#include "support/TemporaryFolder.h"

#include "Chat/BubblesView.h"
#include "Chat/ChatRuntime.h"
#include "PersonalShop/ShopSignsView.h"
#include "Kernel/WorldState.h"
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <ratio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What the HUD's 2D costs with the crowd of the heads' recording (chat Task 2): 40 players saying two-line messages in
// Lorencia, all in view, and 8 shop signs, 600 frames of the game's own 2D (Hud::DrawTheHud, with the bubbles and the
// signs measured and drawn by the backend's real text) at 1920 x 1080 on OpenGL and on SDL GPU (lavapipe on CI). The
// later tasks of the family compare the RmlUi version's frame time with these medians and 95th percentiles
// (data/heads/crowd-ported.txt). It measures only with MU_MEASURE_CROWD=1: a time is not a result a test run may fail
// on, and the file it writes is a recording like the others.
namespace Client::Tests
{
namespace
{
constexpr const char* MeasureVariable = "MU_MEASURE_CROWD";
constexpr int Frames = 600;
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

// `frames` frames of the crowd's HUD on one backend of `targets`: each is the frame target's own BeginFrame, the
// ported 2D into its sprite batch with its text, the end of the frame's 2D and the present, which is what the game's
// frame is without the world; the screen is not read back.
CrowdTimes MeasureOn(ParityTargets& targets, Backend backend, HudScene& crowd, bool moving, int frames)
{
    Render::Frame::IFrameTarget& target = backend == Backend::OpenGl ? targets.OpenGlFrame() : targets.SdlGpuFrame();
    std::vector<double> milliseconds;
    milliseconds.reserve(static_cast<std::size_t>(frames));
    for (int frame = 0; frame < frames; ++frame)
    {
        if (moving)
            StepTheCrowd(crowd, frame);
        const auto began = std::chrono::steady_clock::now();
        Render::Frame::SceneCanvas& canvas = target.BeginFrame(FrameClock);
        DrawTheCrowdInto(crowd, canvas.sprites, canvas.text);
        canvas.flushModels();
        canvas.flushSprites();
        target.Present();
        const auto ended = std::chrono::steady_clock::now();
        milliseconds.push_back(std::chrono::duration<double, std::milli>(ended - began).count());
    }
    return TimesOf(std::move(milliseconds));
}

// `frames` frames of CrowdScene(40, 8) at `size` on `backend`, on a window of its own. Without that backend (a test run
// without GL or lavapipe), the calling test is skipped and there are no times.
std::optional<CrowdTimes> MeasureTheCrowd(Backend backend, Core::PixelSize size, bool moving, int frames)
{
    auto loaded = Tables::LoadGameData(GoldenDir());
    EXPECT_TRUE(loaded.HasValue()) << (loaded.HasValue() ? "" : loaded.Error());
    if (!loaded.HasValue())
        return std::nullopt;
    const Tables::GameData data = std::move(loaded).Value();
    TemporaryFolder folder{"crowd-frame-time"};
    ParityTargets targets(size);
    targets.Open(TinyFonts(folder.Path()));
    if (testing::Test::IsSkipped() || testing::Test::HasFatalFailure())
        return std::nullopt;
    EXPECT_TRUE(targets.Load({}).HasValue());
    const std::unique_ptr<HudScene> crowd = CrowdScene(Talkers, Signs, data, size);
    const CrowdTimes times = MeasureOn(targets, backend, *crowd, moving, frames);
    targets.Close();
    return times;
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

TEST_F(CrowdFrameTimeTest, TheCrowdFramesCostWhatTheRecordingSays)
{
    const std::optional<std::string> asked = Core::ReadEnvironmentVariable(MeasureVariable);
    if (!asked.has_value() || *asked != "1")
        GTEST_SKIP() << "set " << MeasureVariable << "=1 to measure the crowd and write data/heads/crowd-ported.txt";
    std::vector<std::string> lines;
    for (const bool moving : {false, true})
    {
        for (const Backend backend : {Backend::OpenGl, Backend::SdlGpu})
        {
            const std::optional<CrowdTimes> times = MeasureTheCrowd(backend, FullHd, moving, Frames);
            if (!times)
                return;
            EXPECT_GT(times->medianMs, 0.0);
            lines.push_back(std::format("{}{} {}x{} frames={} talkers={} signs={} median_ms={:.3f} p95_ms={:.3f}",
                                        backend == Backend::OpenGl ? "opengl" : "sdl-gpu", moving ? "-moving" : "",
                                        FullHd.width, FullHd.height, Frames, Talkers, Signs, times->medianMs,
                                        times->p95Ms));
        }
    }
    const std::filesystem::path path = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / "crowd-ported.txt";
    WriteLines(
        path, lines,
        "chat Task 2: what 600 frames of the ported HUD's 2D cost with CrowdScene(40, 8) (40 players saying "
        "two-line messages,\n"
        "8 shop signs, all in view) at 1920 x 1080: the median and the 95th percentile of a frame in "
        "milliseconds, still and\n"
        "with every head moved in each frame (-moving), on this machine (OpenGL: Mesa llvmpipe, SDL GPU: lavapipe), "
        "measured with\n"
        "MU_MEASURE_CROWD=1. The family's later tasks compare the RmlUi frames with these on the same machine; a time "
        "from another\n"
        "machine is not comparable.");
}
} // namespace
} // namespace Client::Tests
