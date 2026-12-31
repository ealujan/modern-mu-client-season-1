#include "Render/Gpu/GpuSceneEffects.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Platform/Sdl/SdlClock.h"
#include "Platform/VSyncMode.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuFrameTarget.h"
#include "Render/Gpu/GpuFsr.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Render/OriginalQuad.h"
#include "Render/Pass3D.h"
#include "Render/RenderScale.h"
#include "Render/SceneEffects.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/TextureSlot.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/GpuTestContext.h"
#include "support/RecordingSink.h"
#include "support/TestSquares.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Client::Render::Gpu
{
namespace
{
constexpr TextureSlot WhiteSlot{0x1};
constexpr int Side = 64;
constexpr int Middle = Side / 2;
constexpr std::size_t RgbBytes = 3;
constexpr auto FrameClock = std::chrono::milliseconds{40};
constexpr Color Red{.red = 1.0f, .green = 0.0f, .blue = 0.0f};
constexpr Color White{.red = 1.0f, .green = 1.0f, .blue = 1.0f};
constexpr Color Gray{.red = 0.4f, .green = 0.4f, .blue = 0.4f};
// The middle quarter of the original's space: rows and columns 16 to 47 of the test's.
constexpr ViewportRect MiddleRect{160, 120, 320, 240};
constexpr int BesideTheMiddle = 12;

using Pixel = std::array<std::uint8_t, RgbBytes>;

class GpuSceneEffectsTest : public Tests::GpuWindowTest
{
protected:
    void SetUp() override
    {
        GpuWindowTest::SetUp();
        if (IsSkipped() || HasFatalFailure())
            return;
        GpuDeviceOptions options;
        options.validation = true;
        options.vsync = Platform::VSyncMode::Off;
        m_device = OpenDevice(options);
        if (m_device == nullptr)
            return;
        auto table = GpuTextureTable::Create(*m_device);
        ASSERT_TRUE(table.HasValue()) << table.Error();
        m_textures = std::move(table).Value();
        const std::array loaded{
            Data::Textures::LoadedTexture{WhiteSlot.value,
                                          {},
                                          Data::Textures::Texture{.width = 1,
                                                                  .height = 1,
                                                                  .textureWidth = 1,
                                                                  .textureHeight = 1,
                                                                  .format = Data::Textures::PixelFormat::Rgba,
                                                                  .pixels = {255, 255, 255, 255}}}};
        ASSERT_TRUE(m_textures->Load(loaded).HasValue());
        auto target = GpuFrameTarget::Create(
            *m_device, *m_textures, Fonts(), [] { return Core::PixelSize{Side, Side}; }, m_clock, m_log,
            MaxRenderScalePercent, MinSharpnessPercent, &GpuFsr::Create);
        ASSERT_TRUE(target.HasValue()) << target.Error();
        m_target = std::move(target).Value();
    }

    void TearDown() override
    {
        EXPECT_EQ(std::ranges::find(m_sink.levels, Core::LogLevel::Error), m_sink.levels.end());
        m_target.reset();
        m_textures.reset();
        m_device.reset();
        GpuWindowTest::TearDown();
    }

    static Frame::RasterizerFactory Fonts()
    {
        return [](const ScreenLayout& layout) -> Core::Expected<std::unique_ptr<Text::IGlyphRasterizer>, std::string>
        {
            return std::unique_ptr<Text::IGlyphRasterizer>(
                std::make_unique<Tests::FakeGlyphRasterizer>(layout.Screen().width / 8, 8));
        };
    }

    [[nodiscard]] Frame::SceneCanvas& Begin(const SceneEffects& effects)
    {
        m_target->SetSceneEffects(effects);
        return m_target->BeginFrame(FrameClock);
    }

    static void Square(Frame::SceneCanvas& canvas, ModelBlend blend, Color color, ViewportRect rect = {0, 0, 640, 480})
    {
        canvas.models.Begin(Tests::TestPass({Side, Side}, rect));
        Tests::AddSquare(canvas.models, ModelDrawState{WhiteSlot, blend, true}, 10.0f, color);
        canvas.flushModels();
    }

    // A white floor across the view and, nearer, a small plate with `state`: its shadow falls to the left of the
    // middle.
    void FloorUnderAPlate(const ModelDrawState& state)
    {
        constexpr float FloorDepth = 1000.0f;
        constexpr float PlateDepth = 800.0f;
        constexpr float PlateReach = 100.0f;
        Camera3D camera;
        camera.fieldOfView = 90.0f;
        camera.nearPlane = 1.0f;
        camera.farPlane = 2.0f * FloorDepth;
        const auto corner = [](float x, float y)
        { return ModelVertex{{x * PlateReach, y * PlateReach, -PlateDepth}, {0.0f, 0.0f}, White}; };
        Frame::SceneCanvas& canvas = Begin({.shadows = true});
        canvas.models.Begin(MakePass3D({Side, Side}, {0, 0, 640, 480}, camera));
        Tests::AddSquare(canvas.models, ModelDrawState{WhiteSlot, ModelBlend::Opaque, true}, FloorDepth, White);
        canvas.models.SetState(state);
        canvas.models.Triangle({corner(-1, -1), corner(1, -1), corner(1, 1)});
        canvas.models.Triangle({corner(-1, -1), corner(1, 1), corner(-1, 1)});
        canvas.flushModels();
        canvas.endScene();
        End();
    }

    // The frame's end, read back with its rows from the bottom.
    void End()
    {
        m_target->Present();
        auto pixels = m_target->ReadBack({Side, Side});
        ASSERT_TRUE(pixels.HasValue()) << pixels.Error();
        m_pixels = std::move(pixels).Value();
    }

    [[nodiscard]] Pixel At(int x, int y) const
    {
        const auto first = (static_cast<std::size_t>(y) * Side + static_cast<std::size_t>(x)) * RgbBytes;
        return {m_pixels.at(first), m_pixels.at(first + 1), m_pixels.at(first + 2)};
    }

    std::unique_ptr<GpuDevice> m_device;
    std::unique_ptr<GpuTextureTable> m_textures;
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Platform::Sdl::SdlClock m_clock;
    std::unique_ptr<GpuFrameTarget> m_target;
    std::vector<std::uint8_t> m_pixels;
};

TEST_F(GpuSceneEffectsTest, AFlatSceneKeepsItsColor)
{
    constexpr std::array Alone{SceneEffects{.edges = true},   SceneEffects{.filtering = true},
                               SceneEffects{.shadows = true}, SceneEffects{.light = true},
                               SceneEffects{.contact = true}, SceneEffects{.softness = true}};
    for (std::size_t index = 0; index < Alone.size(); ++index)
    {
        Frame::SceneCanvas& canvas = Begin(Alone.at(index));
        Square(canvas, ModelBlend::Opaque, Red);
        canvas.endScene();
        End();
        EXPECT_EQ(At(Middle, Middle), (Pixel{255, 0, 0})) << index;
        EXPECT_EQ(At(2, Side - 3), (Pixel{255, 0, 0})) << index;
    }
}

TEST_F(GpuSceneEffectsTest, TurnedOffWhileRunningTheSceneIsPlainAgain)
{
    const auto besideAFlame = [this](const SceneEffects& effects)
    {
        Frame::SceneCanvas& canvas = Begin(effects);
        Square(canvas, ModelBlend::Additive, White, MiddleRect);
        canvas.endScene();
        End();
        return At(BesideTheMiddle, Middle)[0];
    };
    EXPECT_EQ(besideAFlame({}), 0);
    EXPECT_GT(besideAFlame({.glow = true}), 0);
    EXPECT_EQ(besideAFlame({}), 0);
    EXPECT_GT(besideAFlame({.glow = true}), 0);
}

TEST_F(GpuSceneEffectsTest, TheInterfaceIsLeftAsItIs)
{
    Frame::SceneCanvas& canvas = Begin(EverySceneEffect);
    Square(canvas, ModelBlend::Additive, White);
    canvas.endScene();
    canvas.sprites.SetColor({.red = 0.0f, .green = 1.0f, .blue = 0.0f});
    canvas.sprites.Quad(OriginalQuad{.slot = WhiteSlot, .x = 0, .y = 0, .width = Side, .height = Side});
    End();
    EXPECT_EQ(At(Middle, Middle), (Pixel{0, 255, 0}));
    EXPECT_EQ(At(1, 1), (Pixel{0, 255, 0}));
}

TEST_F(GpuSceneEffectsTest, OnlyWhatAddsLightGlows)
{
    Frame::SceneCanvas& flame = Begin({.glow = true});
    Square(flame, ModelBlend::Additive, White, MiddleRect);
    flame.endScene();
    End();
    EXPECT_GT(At(BesideTheMiddle, Middle)[0], 0);

    Frame::SceneCanvas& wall = Begin({.glow = true});
    Square(wall, ModelBlend::Opaque, White, MiddleRect);
    wall.endScene();
    End();
    EXPECT_EQ(At(BesideTheMiddle, Middle)[0], 0);
}

TEST_F(GpuSceneEffectsTest, ALampLightsWhatIsNearIt)
{
    Frame::SceneCanvas& canvas = Begin({.light = true});
    Square(canvas, ModelBlend::Opaque, Gray);
    canvas.lamps = {{.position = {0.0f, 0.0f, -9.0f}, .color = {0.5f, 0.0f, 0.0f}, .reach = 6.0f}};
    canvas.endScene();
    End();
    const Pixel near = At(Middle, Middle);
    const Pixel far = At(1, 1);
    EXPECT_GT(near[0], far[0]);
    EXPECT_EQ(near[1], far[1]);
}

TEST_F(GpuSceneEffectsTest, WhatIsMadeOnTheCpuThrowsAShadowUnlessItsStateSaysNot)
{
    FloorUnderAPlate({.texture = WhiteSlot});
    EXPECT_EQ(At(Middle + 8, Middle - 2), (Pixel{255, 255, 255}));
    EXPECT_LT(At(Middle - 7, Middle - 2)[0], 200);

    FloorUnderAPlate({.texture = WhiteSlot, .throwsShadow = false});
    EXPECT_EQ(At(Middle - 7, Middle - 2), (Pixel{255, 255, 255}));
}

TEST_F(GpuSceneEffectsTest, TheMoodGradesTheScene)
{
    Frame::SceneCanvas& canvas = Begin({.grading = true});
    Square(canvas, ModelBlend::Opaque, Red);
    canvas.mood = {.exposure = 1.0f, .darkTint = {1, 1, 1}, .saturation = 0.0f, .brightTint = {1, 1, 1}, .contrast = 0};
    canvas.endScene();
    End();
    const Pixel gray = At(Middle, Middle);
    EXPECT_NEAR(gray[0], gray[1], 1);
    EXPECT_NEAR(gray[1], gray[2], 1);
    EXPECT_GT(gray[0], 0);
}
} // namespace
} // namespace Client::Render::Gpu
