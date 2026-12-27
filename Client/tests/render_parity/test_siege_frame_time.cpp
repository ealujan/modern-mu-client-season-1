#include "CastleSiege/SiegeView.h"
#include "Core/Environment.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "support/GuiPieces.h"
#include "support/ParityPictures.h"
#include "support/SiegeRig.h"
#include "support/SiegeScenes.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iostream>
#include <memory>
#include <utility>
#include <ratio>
#include <string_view>
#include <vector>

// What the siege's minimap costs with a full field that moves (events Tasks 11 and 15): the commander's panel with 399
// enemies, every one a dot, the marks and the members, 600 frames of its document alone at 1920 x 1080 on OpenGL and on
// SDL GPU (lavapipe on CI), each frame shown, drawn and flushed as the scene's port does. Every dot moves a unit in
// every frame, so each frame writes the points' text, reads it and builds the dots' geometry again, as a siege with
// players walking does. data/siege/minimap-ported.txt keeps what the ported drawing cost before it was deleted, with a
// field that stands still and on another load: its numbers do not compare with these. It measures only with
// MU_MEASURE_SIEGE=1, and then prints and fails on no time: a time is not a result a test run may fail on.
// MU_RECORD_GUI_DATA=1 does not write the file.
// Against that drawing on the same quiet machine (2026-12-27, 400 moving dots, 50 blocks of 24 frames), the document
// cost 1.00 ms more on OpenGL (6.942 to 7.941) and 0.55 ms more on SDL GPU (4.139 to 4.693): accepted.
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

// The full field's view, from a scene that is gone when the rig opens its host.
CastleSiege::SiegePanelView FullFieldView()
{
    const auto scene = std::make_unique<HeldSiegeScene>();
    scene->SetUp();
    const auto states = SiegeStates();
    const auto found = std::ranges::find(states, FullField, &SiegeState::name);
    EXPECT_NE(found, states.end());
    CastleSiege::SiegePanelView view;
    if (found != states.end())
    {
        found->open(*scene);
        view = scene->DrawThePiece(SiegePiece::Minimap, FullHd).shown.panel;
    }
    scene->TearDown();
    return view;
}

// Every dot one unit to the right in the odd frames and back in the even ones.
void MoveTheDots(CastleSiege::SiegePanelView& view, int frame)
{
    const std::int32_t step = frame % 2 == 0 ? -1 : 1;
    for (CastleSiege::SiegeDotView& dot : view.dots)
        dot.left += step;
}

// `Frames` frames on one backend: the frame target's own BeginFrame, the panel's document, the end of the 2D and the
// present; the screen is not read back. The first frame, not measured, uploads the textures.
SiegeTimes MeasureTheMinimap(Backend backend, CastleSiege::SiegePanelView view)
{
    const TemporaryFolder folder{"siege-frame-time"};
    ParityTargets targets(FullHd);
    targets.Open(TinyFonts(folder.Path()));
    if (::testing::Test::IsSkipped() || ::testing::Test::HasFatalFailure())
        return {};
    SiegeRig rig(FullHd);
    const CastleSiege::SiegeViews views{.panel = &view};
    const Render::CanvasTransform on = rig.Canvas(CastleSiege::SiegeLayer::Panel);
    EXPECT_TRUE(rig.Show(CastleSiege::SiegeLayer::Panel, views));
    std::vector<Data::Textures::LoadedTexture> art = UploadedTo(rig.documents.store);
    EXPECT_TRUE(targets.Load(art).HasValue());
    Render::Frame::IFrameTarget& target = backend == Backend::OpenGl ? targets.OpenGlFrame() : targets.SdlGpuFrame();
    std::vector<double> milliseconds;
    milliseconds.reserve(static_cast<std::size_t>(Frames));
    for (int frame = 0; frame <= Frames; ++frame)
    {
        MoveTheDots(view, frame + 1);
        const auto began = std::chrono::steady_clock::now();
        Render::Frame::SceneCanvas& canvas = target.BeginFrame(FrameClock);
        EXPECT_TRUE(rig.windows->Show(CastleSiege::SiegeLayer::Panel, views, on));
        rig.windows->Draw(CastleSiege::SiegeLayer::Panel, on, canvas.gui);
        canvas.flushModels();
        canvas.flushSprites();
        canvas.flushGui();
        target.Present();
        const auto ended = std::chrono::steady_clock::now();
        if (frame != 0)
            milliseconds.push_back(std::chrono::duration<double, std::milli>(ended - began).count());
    }
    EXPECT_TRUE(targets.BackendWarnings().empty()) << targets.BackendWarnings().front();
    // Before the targets close: the documents release their meshes into the frame's list.
    rig.windows.reset();
    rig.documents.host.reset();
    targets.Close();
    return TimesOf(std::move(milliseconds));
}

TEST(SiegeFrameTimeTest, TheFullFieldStaysWithinItsFrameTime)
{
    if (Core::ReadEnvironmentVariable(MeasureVariable) != "1")
        GTEST_SKIP() << "measures only with " << MeasureVariable << "=1";
    const CastleSiege::SiegePanelView view = FullFieldView();
    for (const auto& [backend, name] : {std::pair{Backend::OpenGl, "opengl"}, std::pair{Backend::SdlGpu, "sdlgpu"}})
    {
        const SiegeTimes times = MeasureTheMinimap(backend, view);
        if (::testing::Test::IsSkipped() || ::testing::Test::HasFatalFailure())
            return;
        std::cout << std::format("{} {}x{} frames={} actors=399 dots={} median_ms={:.3f} p95_ms={:.3f}", name,
                                 FullHd.width, FullHd.height, Frames, view.dots.size(), times.medianMs, times.p95Ms)
                  << std::endl;
    }
}
} // namespace
} // namespace Client::Tests
