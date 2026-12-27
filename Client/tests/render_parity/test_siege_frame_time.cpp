#include "Core/Environment.h"
#include "Audio/SoundId.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "support/ParityPictures.h"
#include "support/SiegeScenes.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iostream>
#include <optional>
#include <utility>
#include <ratio>
#include <string_view>
#include <vector>

// What the siege's minimap costs with a full field (events Task 11): the commander's panel with 399 enemies, every one
// a dot, the marks and the members, 600 frames of the ported draw alone at 1920 x 1080 on OpenGL and on SDL GPU
// (lavapipe on CI), with textures of one colour in the art's slots. data/siege/minimap-ported.txt keeps what it cost on
// the machine that recorded it. It measures only with MU_MEASURE_SIEGE=1, and then prints and fails on no time: a time
// is not a result a test run may fail on. MU_RECORD_GUI_DATA=1 does not write the file: its two lines are the test's
// output, copied by hand.
namespace Client::Tests
{
namespace
{
constexpr const char* MeasureVariable = "MU_MEASURE_SIEGE";
constexpr int Frames = 600;
constexpr Core::PixelSize FullHd{1920, 1080};
// The frames' clock, the 40 ms the other parity frames use.
constexpr auto FrameClock = std::chrono::milliseconds{40};
constexpr std::string_view FullField = "minimapa-2-zoom-2-campo-lleno";
// The map, the frame, the marks' and commands' art and the numbers' font.
constexpr std::uint16_t FirstPanelSlot = 0x69d;
constexpr std::uint16_t LastPanelSlot = 0x6a7;

enum class Backend
{
    OpenGl,
    SdlGpu,
};

// The milliseconds a frame took, middle and 95th percentile.
struct SiegeTimes
{
    double medianMs = 0.0;
    double p95Ms = 0.0;
};

SiegeTimes TimesOf(std::vector<double> frames)
{
    std::ranges::sort(frames);
    const auto at = [&frames](double share) {
        return frames[std::min(frames.size() - 1,
                               static_cast<std::size_t>(share * static_cast<double>(frames.size())))];
    };
    return SiegeTimes{.medianMs = at(0.5), .p95Ms = at(0.95)};
}

class SiegeFrameTimeTest : public SiegeScene
{
protected:
    void SetUp() override
    {
        if (Core::ReadEnvironmentVariable(MeasureVariable) != "1")
            GTEST_SKIP() << "measures only with " << MeasureVariable << "=1";
        SiegeScene::SetUp();
    }

    void TearDown() override
    {
        if (!IsSkipped())
            SiegeScene::TearDown();
    }

    // `frames` frames on one backend: the frame target's own BeginFrame, the minimap, the end of the 2D and the
    // present; the screen is not read back. The first frame, not measured, makes the letters' textures.
    [[nodiscard]] SiegeTimes MeasureTheMinimap(Backend backend, Core::PixelSize screen, int frames);
};

// One colour in a 256 x 256 texture at `slot`.
Data::Textures::LoadedTexture PlainTexture(std::uint16_t slot)
{
    constexpr int Side = 256;
    Data::Textures::LoadedTexture loaded;
    loaded.slot = slot;
    loaded.texture.width = loaded.texture.textureWidth = Side;
    loaded.texture.height = loaded.texture.textureHeight = Side;
    loaded.texture.format = Data::Textures::PixelFormat::Rgba;
    loaded.texture.pixels.assign(std::size_t{4} * Side * Side, 0x80);
    return loaded;
}

SiegeTimes SiegeFrameTimeTest::MeasureTheMinimap(Backend backend, Core::PixelSize screen, int frames)
{
    const TemporaryFolder folder{"siege-frame-time"};
    ParityTargets targets(screen);
    targets.Open(TinyFonts(folder.Path()));
    if (IsSkipped() || HasFatalFailure())
        return {};
    // FontTest's slot holds the digits.
    std::vector<Data::Textures::LoadedTexture> art{PlainTexture(0x01)};
    for (std::uint16_t slot = FirstPanelSlot; slot <= LastPanelSlot; ++slot)
        art.push_back(PlainTexture(slot));
    EXPECT_TRUE(targets.Load(art).HasValue());
    Render::Frame::IFrameTarget& target = backend == Backend::OpenGl ? targets.OpenGlFrame() : targets.SdlGpuFrame();
    std::vector<double> milliseconds;
    milliseconds.reserve(static_cast<std::size_t>(frames));
    Crt::CrtRandom random{1};
    std::optional<Audio::SoundId> sound;
    for (int frame = 0; frame <= frames; ++frame)
    {
        const auto began = std::chrono::steady_clock::now();
        Render::Frame::SceneCanvas& canvas = target.BeginFrame(FrameClock);
        DrawTheMinimapInto(canvas.sprites, canvas.text, random, sound);
        canvas.flushModels();
        canvas.flushSprites();
        target.Present();
        const auto ended = std::chrono::steady_clock::now();
        if (frame != 0)
            milliseconds.push_back(std::chrono::duration<double, std::milli>(ended - began).count());
    }
    EXPECT_TRUE(targets.BackendWarnings().empty()) << targets.BackendWarnings().front();
    targets.Close();
    return TimesOf(std::move(milliseconds));
}

TEST_F(SiegeFrameTimeTest, TheFullFieldsMinimapIsTimedOnBothBackends)
{
    const auto states = SiegeStates();
    const auto found = std::ranges::find(states, FullField, &SiegeState::name);
    ASSERT_NE(found, states.end());
    found->open(*this);
    const std::size_t quads = DrawThePiece(SiegePiece::Minimap, FullHd).vertices.size() / 6;
    for (const auto& [backend, name] : {std::pair{Backend::OpenGl, "opengl"}, std::pair{Backend::SdlGpu, "sdlgpu"}})
    {
        const SiegeTimes times = MeasureTheMinimap(backend, FullHd, Frames);
        if (IsSkipped() || HasFatalFailure())
            return;
        std::cout << std::format("{} {}x{} frames={} actors=399 quads={} median_ms={:.3f} p95_ms={:.3f}", name,
                                 FullHd.width, FullHd.height, Frames, quads, times.medianMs, times.p95Ms)
                  << std::endl;
    }
}
} // namespace
} // namespace Client::Tests
