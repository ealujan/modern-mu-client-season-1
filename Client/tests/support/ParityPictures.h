#pragma once

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Core/StderrSink.h"
#include "Data/Textures/TextureSet.h"
#include "Platform/Sdl/SdlClock.h"
#include "Platform/Sdl/SdlContext.h"
#include "Platform/Sdl/Window.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gl/GlBackend.h"
#include "Render/Gpu/GpuBackend.h"
#include "Render/IRenderBackend.h"
#include "support/GpuTestContext.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <vector>

// OpenGL and SDL GPU side by side (ADR 0034): the same textures and the same frames drawn through both backends, and
// what each drew compared pixel by pixel. On CI, OpenGL is Mesa's llvmpipe and SDL GPU Mesa's lavapipe.
namespace Client::Tests
{
// How far apart two pictures are: how many pixels differ in some channel, and by how much the worst channel does.
struct PictureDifference
{
    std::size_t differingPixels = 0;
    int largestChannelDifference = 0;

    friend bool operator==(const PictureDifference&, const PictureDifference&) = default;
};

// For GoogleTest's messages.
void PrintTo(const PictureDifference& difference, std::ostream* out);

// Two pictures as IScreenReader gives them, three bytes a pixel. A pixel that only the longer one has differs by the
// whole channel range.
[[nodiscard]] PictureDifference ComparePictures(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b);

// Whether `difference` is no larger than `tolerance` in both fields: the pixels that differ and the worst channel.
[[nodiscard]] bool IsWithin(const PictureDifference& difference, const PictureDifference& tolerance);

// How far apart OpenGL and SDL GPU may draw: any number of pixels, each channel by at most one level. With OpenGL on
// Vulkan's conventions (Render/Gl/GlConventions.h), Mesa (llvmpipe's OpenGL against lavapipe's Vulkan) measures one
// cause, not in Render/Gpu: llvmpipe's GL fuses the interpolated fog distance into fogEnd - distance (0x416FFFFF
// against SDL GPU's 0x41700000), 99 px by 1 level in FogAndTextureAdd. A backend bug (blend, texture, viewport, depth)
// shows far above one level. ADR 0034 has the measurements.
inline constexpr PictureDifference ParityTolerance{.differingPixels = std::numeric_limits<std::size_t>::max(),
                                                   .largestChannelDifference = 1};

// The pixels of two pictures of `size` that differ by more than one level, and the largest group they form, counting
// as touching the eight pixels around each.
struct DifferenceGroups
{
    std::size_t pixels = 0;
    std::size_t largestGroup = 0;

    friend bool operator==(const DifferenceGroups&, const DifferenceGroups&) = default;
};

// For GoogleTest's messages.
void PrintTo(const DifferenceGroups& groups, std::ostream* out);

// Both pictures as ComparePictures takes them; pictures that are not both of `size` differ everywhere, as one group.
[[nodiscard]] DifferenceGroups GroupsAboveOneLevel(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b,
                                                   Core::PixelSize size);

// Where OpenGL is not Mesa, its shaders and SDL GPU's go through different compilers, and textures may sample a
// neighboring texel: past ParityTolerance only in groups of at most IsolatedGroupPixels, and at most one pixel in
// PixelsPerIsolatedPixel of the picture. Emanuel's RX 6800 (AMD's OpenGL against D3D12, 2026-12-11) measured groups of
// up to 4 pixels and at most one pixel in 1,000, inside textures; a missing or misplaced draw makes far larger groups.
inline constexpr std::size_t IsolatedGroupPixels = 8;
inline constexpr std::size_t PixelsPerIsolatedPixel = 400;

// Whether `groups`, of a picture of `size`, are within that tolerance.
[[nodiscard]] bool AreIsolated(const DifferenceGroups& groups, Core::PixelSize size);

// Where a difference leaves both pictures as PNG files, if set: a folder, made when missing.
inline constexpr const char* ParityOutputVariable = "MU_PARITY_OUTPUT";

// The frames' fonts: support/'s minimal TrueType font (TinyTrueTypeFont.h), written into `folder`, which must outlive
// the frames, since the fonts read their file until they close.
[[nodiscard]] Render::Frame::RasterizerFactory TinyFonts(const std::filesystem::path& folder);

// What each backend drew, as its IScreenReader read it: RGB rows from the bottom one.
struct ParityPictures
{
    std::vector<std::uint8_t> openGl;
    std::vector<std::uint8_t> sdlGpu;
};

// One SDL, a window with OpenGL and GlBackend, and a window without graphics with GpuBackend, both of one size, each
// with its frames open. SDL GPU's warnings and errors are kept from the constructor on (GpuMessages).
class ParityTargets
{
public:
    // Nothing opens yet: Open does.
    explicit ParityTargets(Core::PixelSize size);

    ParityTargets(const ParityTargets&) = delete;
    ParityTargets& operator=(const ParityTargets&) = delete;
    ParityTargets(ParityTargets&&) = delete;
    ParityTargets& operator=(ParityTargets&&) = delete;
    ~ParityTargets();

    // Opens SDL, both windows, both backends and their frames with `fonts`. A side that cannot open skips the calling
    // test, or fails it when its variable asks for it (MU_CLIENT_REQUIRE_GL or MU_CLIENT_REQUIRE_GPU at 1), as GlTest
    // and GpuWindowTest do; frames that do not open fail it. Call it from a void function, which returns when the test
    // IsSkipped or HasFatalFailure.
    void Open(Render::Frame::RasterizerFactory fonts);

    // Skips the calling test, or fails it under MU_CLIENT_REQUIRE_GL=1, where the OpenGL side keeps GL's own
    // conventions because its context lacks glClipControl (Render/Gl/GlConventions.h): there OpenGL covers some edge
    // pixels and rounds some depths otherwise than SDL GPU. Call it after Open, from a void function, which returns
    // when the test IsSkipped or HasFatalFailure.
    void RequireVulkanConventions();

    // The same textures in both stores; the error names the side that refused them.
    [[nodiscard]] Core::Expected<void, std::string> Load(std::span<const Data::Textures::LoadedTexture> textures);

    // `frame` drawn in a frame of each backend, then the end of its 3D pass and of its 2D, as Present does them, the
    // screen read (IScreenReader) and the frame presented. When the pictures differ and MU_PARITY_OUTPUT names a
    // folder, both go there as PNG files named after the test.
    [[nodiscard]] ParityPictures Draw(const std::function<void(Render::Frame::SceneCanvas&)>& frame);

    // Whether OpenGL's driver is Mesa (its GL_VERSION names it), as SDL GPU's then is on the same machine: both sides'
    // shaders go through Mesa's compiler, and the pictures are within ParityTolerance. Open after Open.
    [[nodiscard]] bool OpenGlIsMesa() const;

    // Each side and its frame target, open after Open, for what draws more than one frame.
    [[nodiscard]] Render::IRenderBackend& OpenGl();
    [[nodiscard]] Render::IRenderBackend& SdlGpu();
    [[nodiscard]] Render::Frame::IFrameTarget& OpenGlFrame();
    [[nodiscard]] Render::Frame::IFrameTarget& SdlGpuFrame();

    // When the pictures differ and MU_PARITY_OUTPUT names a folder, both go there as PNG files named after the test and
    // `number`: Draw's count of frames, or the frame of a recorded run.
    void WriteWhenTheyDiffer(const ParityPictures& pictures, int number);

    // Closes both sides and SDL, so that their messages count too, and fails the test when SDL logged a GPU warning or
    // error since the constructor (GpuWindowTest::TearDown's check). A skipped test keeps its skip.
    void Close();

private:
    // One side's frame: drawn, ended, read and presented.
    [[nodiscard]] std::vector<std::uint8_t> DrawOn(Render::IRenderBackend& backend, Render::Frame::IFrameTarget& target,
                                                   const std::function<void(Render::Frame::SceneCanvas&)>& frame);
    void OpenGlSide();
    void OpenGpuSide();
    void OpenFrames(Render::Frame::RasterizerFactory fonts);

    // Declared first, so it is destroyed last and sees the messages of everything below.
    GpuMessages m_messages;
    Core::PixelSize m_size;
    Core::StderrSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Warning};
    Platform::Sdl::SdlClock m_clock;
    std::unique_ptr<Platform::Sdl::SdlContext> m_sdl;
    // Each backend goes before its window, and both windows before SDL.
    std::optional<Platform::Sdl::Window> m_glWindow;
    std::optional<Platform::Sdl::Window> m_gpuWindow;
    std::unique_ptr<Render::Gl::GlBackend> m_gl;
    std::unique_ptr<Render::Gpu::GpuBackend> m_gpu;
    Render::Frame::IFrameTarget* m_glFrame = nullptr;
    Render::Frame::IFrameTarget* m_gpuFrame = nullptr;
    // The frames drawn so far, which names the PNG files.
    int m_draws = 0;
};
} // namespace Client::Tests
