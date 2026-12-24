#pragma once

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Core/StderrSink.h"
#include "Core/TeeSink.h"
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
#include "support/RecordingSink.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

// OpenGL and SDL GPU side by side (ADR 0034): the same textures and the same frames drawn through both backends, and
// what each drew compared pixel by pixel. On CI, OpenGL is Mesa's llvmpipe and SDL GPU Mesa's lavapipe.
namespace Client::Tests
{
// Where a difference leaves both pictures as PNG files, if set: a folder, made when missing.
inline constexpr const char* ParityOutputVariable = "MU_PARITY_OUTPUT";

// The frames' fonts: support/'s minimal TrueType font (TinyTrueTypeFont.h), written into `folder`, which must outlive
// the frames, since the fonts read their file until they close.
[[nodiscard]] Render::Frame::RasterizerFactory TinyFonts(const std::filesystem::path& folder);

// The frames' fonts from a real TrueType file (a picture a person reads needs real letters, not TinyFonts' squares).
[[nodiscard]] Render::Frame::RasterizerFactory FontsFromFile(const std::filesystem::path& font);

// A picture as a PNG file: `picture` is RGB rows from the bottom one, as ParityPictures holds them. A picture whose
// size is not `size` writes nothing.
void WritePicturePng(const std::filesystem::path& file, std::span<const std::uint8_t> picture, Core::PixelSize size);

// What each backend drew, as its IScreenReader read it: RGB rows from the bottom one.
struct ParityPictures
{
    std::vector<std::uint8_t> openGl;
    std::vector<std::uint8_t> sdlGpu;
};

// One SDL, a window with OpenGL and GlBackend, and a window without graphics with GpuBackend, both of one size, each
// with its frames open. SDL GPU's warnings and errors are kept from the constructor on (GpuMessages), and so are the
// backends' own (BackendWarnings).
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

    // The warnings and errors both backends logged since the constructor, through the log they share (stderr too).
    [[nodiscard]] std::span<const std::string> BackendWarnings() const;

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
    Core::StderrSink m_stderr;
    RecordingSink m_warnings;
    Core::TeeSink m_sink{m_stderr, m_warnings};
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
