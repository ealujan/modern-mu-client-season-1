#include "Core/Environment.h"
#include "Core/PixelSize.h"
#include "Gui/BubbleWindows.h"
#include "Chat/BubblesView.h"
#include "Chat/ChatRuntime.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/SkinDocuments.h"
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
// signs drawn by season1's documents as the game scene draws them, with the backend's letters) at 1920 x 1080 on
// OpenGL and on SDL GPU (lavapipe on CI). The medians stay within 1.0 ms of the ported drawing's, recorded on the same
// machine in data/heads/crowd-ported.txt (ruling of chat Task 11); crowd-documents.txt keeps what they cost. It measures
// only with MU_MEASURE_CROWD=1: a time is not a result a test run may fail on.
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
                                    const Render::Frame::RasterizerFactory& letters, int frames)
{
    Render::Frame::IFrameTarget& target = backend == Backend::OpenGl ? targets.OpenGlFrame() : targets.SdlGpuFrame();
    SkinDocuments documents(crowd.screen, letters);
    const std::unique_ptr<GameGui::BubbleWindows> windows = documents.OpenWindows<GameGui::BubbleWindows>();
    if (windows == nullptr)
        return std::nullopt;
    std::vector<double> milliseconds;
    milliseconds.reserve(static_cast<std::size_t>(frames));
    std::size_t uploaded = 0;
    std::size_t drawn = 0;
    for (int frame = 0; frame <= frames; ++frame)
    {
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
    const Render::Frame::RasterizerFactory letters = TinyFonts(folder.Path());
    ParityTargets targets(size);
    targets.Open(letters);
    if (testing::Test::IsSkipped() || testing::Test::HasFatalFailure())
        return std::nullopt;
    EXPECT_TRUE(targets.Load({}).HasValue());
    const std::unique_ptr<HudScene> crowd = CrowdScene(Talkers, Signs, data, size);
    const std::optional<CrowdTimes> times = MeasureOn(targets, backend, *crowd, letters, frames);
    targets.Close();
    return times;
}

// The median of `backend`'s line in data/heads/crowd-ported.txt, or none when it has no such line.
std::optional<double> PortedMedianOf(std::string_view backend)
{
    constexpr std::string_view Field = "median_ms=";
    for (const std::string& line : ReadLines(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" /
                                             "crowd-ported.txt"))
    {
        const std::size_t at = line.find(Field);
        if (line.starts_with(backend) && at != std::string::npos)
            return std::stod(line.substr(at + Field.size()));
    }
    return std::nullopt;
}

class CrowdFrameTimeTest : public testing::Test
{
};

TEST_F(CrowdFrameTimeTest, TheCrowdStaysWithinItsFrameTime)
{
    const std::optional<std::string> asked = Core::ReadEnvironmentVariable(MeasureVariable);
    if (!asked.has_value() || *asked != "1")
        GTEST_SKIP() << "set " << MeasureVariable << "=1 to measure the crowd and write data/heads/crowd-documents.txt";
    const std::optional<CrowdTimes> openGlTimes = MeasureTheCrowd(Backend::OpenGl, FullHd, Frames);
    if (!openGlTimes)
        return;
    const std::optional<CrowdTimes> sdlGpuTimes = MeasureTheCrowd(Backend::SdlGpu, FullHd, Frames);
    if (!sdlGpuTimes)
        return;
    const CrowdTimes openGl = *openGlTimes;
    const CrowdTimes sdlGpu = *sdlGpuTimes;
    const std::filesystem::path path = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / "crowd-documents.txt";
    const auto line = [](std::string_view backend, const CrowdTimes& times)
    {
        return std::format("{} {}x{} frames={} talkers={} signs={} median_ms={:.3f} p95_ms={:.3f}", backend,
                           FullHd.width, FullHd.height, Frames, Talkers, Signs, times.medianMs, times.p95Ms);
    };
    WriteLines(path, {line("opengl", openGl), line("sdl-gpu", sdlGpu)},
               "chat Task 11: what the frames of crowd-ported.txt cost with season1's documents drawing the bubbles and "
               "the signs,\non the same machine, measured with MU_MEASURE_CROWD=1.");

    constexpr double GateMs = 1.0;
    const std::optional<double> openGlPorted = PortedMedianOf("opengl");
    const std::optional<double> sdlGpuPorted = PortedMedianOf("sdl-gpu");
    ASSERT_TRUE(openGlPorted.has_value() && sdlGpuPorted.has_value());
    EXPECT_LE(openGl.medianMs, *openGlPorted + GateMs);
    EXPECT_LE(sdlGpu.medianMs, *sdlGpuPorted + GateMs);
}
} // namespace
} // namespace Client::Tests
