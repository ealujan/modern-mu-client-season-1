#include "support/ParityPictures.h"

#include "Core/Environment.h"
#include "Core/Expected.h"
#include "Core/PathText.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Diagnostics/Crc32.h"
#include "Platform/Sdl/SdlContext.h"
#include "Platform/Sdl/Window.h"
#include "Platform/VSyncMode.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gl/GlBackend.h"
#include "Render/Gl/GlConventions.h"
#include "Render/Gpu/GpuBackend.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/IRenderBackend.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FreeTypeRasterizer.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "support/GlTestContext.h"
#include "support/GpuTestContext.h"
#include "support/TinyTrueTypeFont.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <ios>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::size_t RgbBytes = 3;
constexpr int ChannelRange = 255;
// The frames' clock: any, as long as both get the same.
constexpr auto ParityFrameClock = std::chrono::milliseconds{40};

// PNG (ISO/IEC 15948): the signature, then chunks of a big-endian length, a type, the data and the CRC-32 of type and
// data. An 8-bit RGB picture, with the only compression, filter and interlace methods (0: no interlace), and no filter
// on any row.
constexpr std::array<std::uint8_t, 8> PngSignature{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
constexpr std::uint8_t PngBitDepth = 8;
constexpr std::uint8_t PngTrueColor = 2;
constexpr std::uint8_t PngMethod = 0;
constexpr std::uint8_t PngNoFilter = 0;
// The image data as zlib (RFC 1950) in deflate's stored blocks (RFC 1951), which need no compressor: deflate with a
// 32 KiB window, and the check bits that make the header a multiple of 31.
constexpr std::array<std::uint8_t, 2> ZlibHeader{0x78, 0x01};
constexpr std::size_t StoredBlockLimit = 0xffff;
constexpr std::uint8_t StoredBlock = 0;
constexpr std::uint8_t LastStoredBlock = 1;
// Adler-32 (RFC 1950): two sums modulo the largest prime below 2^16, the second in the high half.
constexpr std::uint32_t AdlerModulus = 65521;
constexpr unsigned AdlerHighShift = 16;
constexpr unsigned ByteBits = 8;
constexpr unsigned HighestByteShift = 24;
constexpr std::uint32_t ByteMask = 0xff;

// The difference of one byte of both pictures; a byte only one of them has differs by the whole range.
int ChannelDifference(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b, std::size_t byte)
{
    if (byte >= a.size() && byte >= b.size())
    {
        return 0;
    }
    if (byte >= a.size() || byte >= b.size())
    {
        return ChannelRange;
    }
    return std::abs(int{a[byte]} - int{b[byte]});
}

// Skips the calling test, or fails it with the reason when `required`.
void SkipOrFail(bool required, const char* variable, const std::string& reason)
{
    if (required)
    {
        FAIL() << variable << "=1 y no se pudo abrir un lado de la paridad: " << reason;
    }
    GTEST_SKIP() << "sin uno de los lados de la paridad (" << reason << "): test salteado; con " << variable
                 << "=1 falla";
}

// Experiment, not for main (2026-12-11): MU_PARITY_GPU_WINDOW=<width>x<height> opens the SDL GPU window at that size
// (the frame stays the test's size), to see whether the D3D12 errors at the monitor's size follow that window.
std::optional<Core::PixelSize> ExperimentGpuWindow()
{
    const std::optional<std::string> text = Core::ReadEnvironmentVariable("MU_PARITY_GPU_WINDOW");
    if (!text.has_value())
    {
        return std::nullopt;
    }
    Core::PixelSize size;
    char separator = 0;
    std::istringstream in(*text);
    if (!(in >> size.width >> separator >> size.height) || separator != 'x' || size.width <= 0 || size.height <= 0)
    {
        return std::nullopt;
    }
    return size;
}

// Experiment, not for main: MU_PARITY_GPU_VSYNC=1 presents the SDL GPU side with VSync instead of without it (no
// tearing).
bool ExperimentGpuVSync()
{
    return Core::ReadEnvironmentVariable("MU_PARITY_GPU_VSYNC") == std::optional<std::string>("1");
}

// Experiment, not for main: MU_PARITY_GPU_FIRST=1 opens the SDL GPU side before the OpenGL one.
bool ExperimentGpuFirst()
{
    return Core::ReadEnvironmentVariable("MU_PARITY_GPU_FIRST") == std::optional<std::string>("1");
}

bool IsGlRequiredHere()
{
    return IsGlRequired(Core::ReadEnvironmentVariable(RequireGlVariable));
}

bool IsGpuRequiredHere()
{
    return IsGpuRequired(Core::ReadEnvironmentVariable(RequireGpuVariable));
}

void AppendBigEndian(std::vector<std::uint8_t>& bytes, std::uint32_t value)
{
    for (unsigned shift = HighestByteShift;; shift -= ByteBits)
    {
        bytes.push_back(static_cast<std::uint8_t>((value >> shift) & ByteMask));
        if (shift == 0)
        {
            return;
        }
    }
}

void AppendLittleEndian(std::vector<std::uint8_t>& bytes, std::uint16_t value)
{
    bytes.push_back(static_cast<std::uint8_t>(value & ByteMask));
    bytes.push_back(static_cast<std::uint8_t>(value >> ByteBits));
}

std::uint32_t Adler32(std::span<const std::uint8_t> bytes)
{
    std::uint32_t low = 1;
    std::uint32_t high = 0;
    for (const std::uint8_t byte : bytes)
    {
        low = (low + byte) % AdlerModulus;
        high = (high + low) % AdlerModulus;
    }
    return (high << AdlerHighShift) | low;
}

std::vector<std::uint8_t> StoredZlib(std::span<const std::uint8_t> raw)
{
    std::vector<std::uint8_t> stream(ZlibHeader.begin(), ZlibHeader.end());
    std::size_t offset = 0;
    do
    {
        const std::size_t length = std::min(StoredBlockLimit, raw.size() - offset);
        stream.push_back(offset + length == raw.size() ? LastStoredBlock : StoredBlock);
        AppendLittleEndian(stream, static_cast<std::uint16_t>(length));
        AppendLittleEndian(stream, static_cast<std::uint16_t>(~length));
        const std::span<const std::uint8_t> block = raw.subspan(offset, length);
        stream.insert(stream.end(), block.begin(), block.end());
        offset += length;
    } while (offset < raw.size());
    AppendBigEndian(stream, Adler32(raw));
    return stream;
}

void AppendChunk(std::vector<std::uint8_t>& png, std::string_view type, std::span<const std::uint8_t> data)
{
    AppendBigEndian(png, static_cast<std::uint32_t>(data.size()));
    const std::size_t typeStart = png.size();
    png.insert(png.end(), type.begin(), type.end());
    png.insert(png.end(), data.begin(), data.end());
    Diagnostics::Crc32 crc;
    crc.Update(std::as_bytes(std::span<const std::uint8_t>(png).subspan(typeStart)));
    AppendBigEndian(png, crc.Value());
}

// The PNG of a whole picture as IScreenReader reads it: its rows come from the bottom one, a PNG's from the top.
std::vector<std::uint8_t> PngOf(std::span<const std::uint8_t> picture, Core::PixelSize size)
{
    const std::size_t rowBytes = static_cast<std::size_t>(size.width) * RgbBytes;
    std::vector<std::uint8_t> raw;
    for (int row = size.height - 1; row >= 0; --row)
    {
        raw.push_back(PngNoFilter);
        const std::span<const std::uint8_t> pixels =
            picture.subspan(static_cast<std::size_t>(row) * rowBytes, rowBytes);
        raw.insert(raw.end(), pixels.begin(), pixels.end());
    }
    std::vector<std::uint8_t> header;
    AppendBigEndian(header, static_cast<std::uint32_t>(size.width));
    AppendBigEndian(header, static_cast<std::uint32_t>(size.height));
    header.insert(header.end(), {PngBitDepth, PngTrueColor, PngMethod, PngMethod, PngMethod});
    std::vector<std::uint8_t> png(PngSignature.begin(), PngSignature.end());
    AppendChunk(png, "IHDR", header);
    AppendChunk(png, "IDAT", StoredZlib(raw));
    AppendChunk(png, "IEND", {});
    return png;
}

// A picture that could not be read whole has nothing to show: no file.
void WritePng(const std::filesystem::path& file, std::span<const std::uint8_t> picture, Core::PixelSize size)
{
    if (picture.size() != static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height) * RgbBytes)
    {
        return;
    }
    const std::vector<std::uint8_t> png = PngOf(picture, size);
    std::ofstream output(file, std::ios::binary);
    output.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    if (!output)
    {
        ADD_FAILURE() << "no se pudo escribir " << Core::PathText(file);
    }
}

// The running test's name for a file: "FrameParityTest.Text", with a parameterized test's '/' as '_'.
std::string TestFileName()
{
    const ::testing::TestInfo* test = ::testing::UnitTest::GetInstance()->current_test_info();
    std::string name = test != nullptr ? std::format("{}.{}", test->test_suite_name(), test->name()) : "parity";
    std::ranges::replace(name, '/', '_');
    return name;
}
} // namespace

void PrintTo(const PictureDifference& difference, std::ostream* out)
{
    *out << difference.differingPixels << " píxeles distintos, hasta " << difference.largestChannelDifference
         << " en un canal";
}

PictureDifference ComparePictures(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b)
{
    const std::size_t pixels = (std::max(a.size(), b.size()) + RgbBytes - 1) / RgbBytes;
    PictureDifference difference;
    for (std::size_t pixel = 0; pixel < pixels; ++pixel)
    {
        int largest = 0;
        for (std::size_t byte = pixel * RgbBytes; byte < (pixel + 1) * RgbBytes; ++byte)
        {
            largest = std::max(largest, ChannelDifference(a, b, byte));
        }
        if (largest > 0)
        {
            ++difference.differingPixels;
            difference.largestChannelDifference = std::max(difference.largestChannelDifference, largest);
        }
    }
    return difference;
}

bool IsWithin(const PictureDifference& difference, const PictureDifference& tolerance)
{
    return difference.differingPixels <= tolerance.differingPixels &&
           difference.largestChannelDifference <= tolerance.largestChannelDifference;
}

Render::Frame::RasterizerFactory TinyFonts(const std::filesystem::path& folder)
{
    std::filesystem::path font = folder / "minima.ttf";
    {
        const std::vector<std::uint8_t> bytes = TinyTrueTypeFont();
        std::ofstream file(font, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    return [font = std::move(font)](const Render::ScreenLayout& layout)
               -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    {
        auto opened = Render::Text::FreeTypeRasterizer::Open(font, std::nullopt, layout);
        if (!opened.HasValue())
        {
            return Core::Unexpected(opened.Error());
        }
        return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::move(opened).Value());
    };
}

ParityTargets::ParityTargets(Core::PixelSize size) : m_size(size) {}

// The members go in reverse: each backend before its window, the windows before SDL, and the messages last.
ParityTargets::~ParityTargets() = default;

void ParityTargets::Open(Render::Frame::RasterizerFactory fonts)
{
    Core::Expected<std::unique_ptr<Platform::Sdl::SdlContext>, std::string> sdl = Platform::Sdl::SdlContext::Create();
    if (!sdl.HasValue())
    {
        // Both sides need it: either variable makes it a failure.
        SkipOrFail(IsGlRequiredHere() || IsGpuRequiredHere(),
                   IsGlRequiredHere() ? RequireGlVariable : RequireGpuVariable, sdl.Error());
        return;
    }
    m_sdl = std::move(sdl).Value();
    if (ExperimentGpuFirst())
    {
        std::printf("experimento: SDL GPU se abre antes que OpenGL\n");
        OpenGpuSide();
        if (m_gpu == nullptr)
        {
            return;
        }
        OpenGlSide();
        if (m_gl == nullptr)
        {
            return;
        }
        OpenFrames(std::move(fonts));
        return;
    }
    OpenGlSide();
    if (m_gl == nullptr)
    {
        return;
    }
    OpenGpuSide();
    if (m_gpu == nullptr)
    {
        return;
    }
    OpenFrames(std::move(fonts));
}

// Hidden, and without VSync so that a frame does not wait for the display. Shown at the size of the monitor, AMD's
// OpenGL took it for fullscreen and switched the display, and D3D12 lost its device or presented in the wrong state
// (an RX 6800 at 1920 x 1080, 2026-12-11).
void ParityTargets::OpenGlSide()
{
    Platform::Sdl::WindowOptions options;
    options.width = m_size.width;
    options.height = m_size.height;
    options.title = "MuRet: paridad, OpenGL";
    options.vsync = Platform::VSyncMode::Off;
    options.hidden = true;
    Core::Expected<Platform::Sdl::Window, std::string> window = Platform::Sdl::Window::Create(*m_sdl, options);
    if (!window.HasValue())
    {
        SkipOrFail(IsGlRequiredHere(), RequireGlVariable, window.Error());
        return;
    }
    m_glWindow.emplace(std::move(window).Value());
    ASSERT_EQ(m_glWindow->PixelSize(), m_size) << "la ventana de OpenGL no quedó del tamaño pedido";
    auto backend = Render::Gl::GlBackend::Create(*m_glWindow, m_clock, m_log);
    if (!backend.HasValue())
    {
        SkipOrFail(IsGlRequiredHere(), RequireGlVariable, backend.Error());
        return;
    }
    m_gl = std::move(backend).Value();
}

// Hidden as OpenGL's, with SDL's validation, as the render_gpu/ tests, and without VSync. The frame is `m_size`
// whatever the window got.
void ParityTargets::OpenGpuSide()
{
    const Core::PixelSize windowSize = ExperimentGpuWindow().value_or(m_size);
    Platform::Sdl::WindowOptions options;
    options.width = windowSize.width;
    options.height = windowSize.height;
    options.title = "MuRet: paridad, SDL GPU";
    options.graphics = Platform::Sdl::WindowGraphics::None;
    options.hidden = true;
    Core::Expected<Platform::Sdl::Window, std::string> window = Platform::Sdl::Window::Create(*m_sdl, options);
    if (!window.HasValue())
    {
        SkipOrFail(IsGpuRequiredHere(), RequireGpuVariable, window.Error());
        return;
    }
    m_gpuWindow.emplace(std::move(window).Value());
    Render::Gpu::GpuDeviceOptions device;
    device.validation = true;
    device.vsync = ExperimentGpuVSync() ? Platform::VSyncMode::On : Platform::VSyncMode::Off;
    std::printf("experimento: ventana de SDL GPU de %dx%d para un frame de %dx%d, VSync %s\n", windowSize.width,
                windowSize.height, m_size.width, m_size.height, ExperimentGpuVSync() ? "si" : "no");
    auto backend = Render::Gpu::GpuBackend::Create(
        m_gpuWindow->Handle(), device, [size = m_size] { return size; }, m_clock, m_log);
    if (!backend.HasValue())
    {
        SkipOrFail(IsGpuRequiredHere(), RequireGpuVariable, backend.Error());
        return;
    }
    m_gpu = std::move(backend).Value();
}

void ParityTargets::OpenFrames(Render::Frame::RasterizerFactory fonts)
{
    Core::Expected<Render::FrameDevices, std::string> gl = m_gl->OpenFrames(fonts);
    ASSERT_TRUE(gl.HasValue()) << "OpenGL: " << gl.Error();
    Core::Expected<Render::FrameDevices, std::string> gpu = m_gpu->OpenFrames(std::move(fonts));
    ASSERT_TRUE(gpu.HasValue()) << "SDL GPU: " << gpu.Error();
    m_glFrame = &gl.Value().frame;
    m_gpuFrame = &gpu.Value().frame;
}

void ParityTargets::RequireVulkanConventions()
{
    if (Render::Gl::UsesVulkanConventions(*m_glWindow->Gl()))
    {
        return;
    }
    constexpr const char* Reason = "el OpenGL no tiene glClipControl (GL 4.5 o GL_ARB_clip_control) y dibuja con las "
                                   "convenciones de GL, no con las de Vulkan (ADR 0034)";
    if (IsGlRequiredHere())
    {
        FAIL() << RequireGlVariable << "=1 y " << Reason;
    }
    GTEST_SKIP() << Reason << ": test salteado; con " << RequireGlVariable << "=1 falla";
}

Core::Expected<void, std::string> ParityTargets::Load(std::span<const Data::Textures::LoadedTexture> textures)
{
    if (Core::Expected<void, std::string> gl = m_gl->Textures().Load(textures); !gl.HasValue())
    {
        return Core::Unexpected("OpenGL: " + gl.Error());
    }
    if (Core::Expected<void, std::string> gpu = m_gpu->Textures().Load(textures); !gpu.HasValue())
    {
        return Core::Unexpected("SDL GPU: " + gpu.Error());
    }
    return {};
}

ParityPictures ParityTargets::Draw(const std::function<void(Render::Frame::SceneCanvas&)>& frame)
{
    ++m_draws;
    ParityPictures pictures{.openGl = DrawOn(*m_gl, *m_glFrame, frame), .sdlGpu = DrawOn(*m_gpu, *m_gpuFrame, frame)};
    WriteWhenTheyDiffer(pictures, m_draws);
    return pictures;
}

// The screenshot's order (Screenshots::AfterTheDraw): the frame ends its 3D and its 2D, is read, and is presented.
std::vector<std::uint8_t> ParityTargets::DrawOn(Render::IRenderBackend& backend, Render::Frame::IFrameTarget& target,
                                                const std::function<void(Render::Frame::SceneCanvas&)>& frame)
{
    Render::Frame::SceneCanvas& canvas = target.BeginFrame(ParityFrameClock);
    frame(canvas);
    canvas.flushModels();
    canvas.flushSprites();
    std::vector<std::uint8_t> picture = backend.ScreenReader().ReadTheScreen(m_size);
    target.Present();
    return picture;
}

Render::IRenderBackend& ParityTargets::OpenGl()
{
    return *m_gl;
}

Render::IRenderBackend& ParityTargets::SdlGpu()
{
    return *m_gpu;
}

Render::Frame::IFrameTarget& ParityTargets::OpenGlFrame()
{
    return *m_glFrame;
}

Render::Frame::IFrameTarget& ParityTargets::SdlGpuFrame()
{
    return *m_gpuFrame;
}

void ParityTargets::WriteWhenTheyDiffer(const ParityPictures& pictures, int number)
{
    const std::optional<std::string> folder = Core::ReadEnvironmentVariable(ParityOutputVariable);
    if (ComparePictures(pictures.openGl, pictures.sdlGpu).differingPixels == 0 || !folder.has_value() ||
        folder->empty())
    {
        return;
    }
    const std::optional<std::filesystem::path> output = Core::PathFromUtf8(*folder);
    if (!output.has_value())
    {
        ADD_FAILURE() << ParityOutputVariable << " no es UTF-8: " << *folder;
        return;
    }
    std::error_code error;
    std::filesystem::create_directories(*output, error);
    const std::string name = std::format("{}-{}", TestFileName(), number);
    WritePng(*output / (name + "-opengl.png"), pictures.openGl, m_size);
    WritePng(*output / (name + "-sdlgpu.png"), pictures.sdlGpu, m_size);
}

void ParityTargets::Close()
{
    m_glFrame = nullptr;
    m_gpuFrame = nullptr;
    m_gpu.reset();
    m_gl.reset();
    m_gpuWindow.reset();
    m_glWindow.reset();
    m_sdl.reset();
    if (!::testing::Test::IsSkipped() && !m_messages.Messages().empty())
    {
        std::string joined;
        for (const std::string& message : m_messages.Messages())
        {
            joined += "\n  " + message;
        }
        ADD_FAILURE() << "SDL registró mensajes de GPU (advertencias o errores):" << joined;
    }
}
} // namespace Client::Tests
