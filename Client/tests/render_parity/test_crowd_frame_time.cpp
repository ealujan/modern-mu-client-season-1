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
CrowdTimes MeasureOn(ParityTargets& targets, Backend backend, HudScene& crowd, int frames)
{
    Render::Frame::IFrameTarget& target = backend == Backend::OpenGl ? targets.OpenGlFrame() : targets.SdlGpuFrame();
    std::vector<double> milliseconds;
    milliseconds.reserve(static_cast<std::size_t>(frames));
    for (int frame = 0; frame < frames; ++frame)
    {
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
std::optional<CrowdTimes> MeasureTheCrowd(Backend backend, Core::PixelSize size, int frames)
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
    const CrowdTimes times = MeasureOn(targets, backend, *crowd, frames);
    targets.Close();
    return times;
}

class CrowdFrameTimeTest : public testing::Test
{
};

TEST_F(CrowdFrameTimeTest, TheCrowdFramesCostWhatTheRecordingSays)
{
    const std::optional<std::string> asked = Core::ReadEnvironmentVariable(MeasureVariable);
    if (!asked.has_value() || *asked != "1")
        GTEST_SKIP() << "set " << MeasureVariable << "=1 to measure the crowd and write data/heads/crowd-ported.txt";
    const std::optional<CrowdTimes> openGlTimes = MeasureTheCrowd(Backend::OpenGl, FullHd, Frames);
    if (!openGlTimes)
        return;
    const std::optional<CrowdTimes> sdlGpuTimes = MeasureTheCrowd(Backend::SdlGpu, FullHd, Frames);
    if (!sdlGpuTimes)
        return;
    const CrowdTimes openGl = *openGlTimes;
    const CrowdTimes sdlGpu = *sdlGpuTimes;
    EXPECT_GT(openGl.medianMs, 0.0);
    EXPECT_GT(sdlGpu.medianMs, 0.0);
    const std::filesystem::path path = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / "crowd-ported.txt";
    const auto line = [](std::string_view backend, const CrowdTimes& times)
    {
        return std::format("{} {}x{} frames={} talkers={} signs={} median_ms={:.3f} p95_ms={:.3f}", backend,
                           FullHd.width, FullHd.height, Frames, Talkers, Signs, times.medianMs, times.p95Ms);
    };
    WriteLines(
        path, {line("opengl", openGl), line("sdl-gpu", sdlGpu)},
        "chat Task 2: what 600 frames of the ported HUD's 2D cost with CrowdScene(40, 8) (40 players saying "
        "two-line messages,\n"
        "8 shop signs, all in view) at 1920 x 1080: the median and the 95th percentile of a frame in "
        "milliseconds, on this\n"
        "machine (OpenGL: Mesa llvmpipe, SDL GPU: lavapipe), measured with MU_MEASURE_CROWD=1. The family's later "
        "tasks compare\n"
        "the RmlUi frames with these on the same machine; a time from another machine is not comparable.");
}
} // namespace
} // namespace Client::Tests
