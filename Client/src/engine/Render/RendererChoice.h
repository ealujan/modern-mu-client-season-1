#pragma once

#include "EngineApi.h"

#include <cstdint>
#include <optional>
#include <string_view>

// What the player asks for: the renderer ([Video] Renderer, --renderer) and the SDL GPU driver ([Video] GpuDriver).
namespace Client::Render
{
enum class RendererKind : std::uint8_t
{
    OpenGl,
    // SDL's GPU API.
    Gpu,
    // The best the machine has.
    Auto,
};

enum class GpuDriver : std::uint8_t
{
    // SDL picks.
    Auto,
    Vulkan,
    Direct3D12,
    Metal,
};

// opengl, gpu or auto, in any case.
[[nodiscard]] ENGINE_API std::optional<RendererKind> ParseRendererKind(std::string_view text);
// auto, vulkan, direct3d12 or metal, in any case.
[[nodiscard]] ENGINE_API std::optional<GpuDriver> ParseGpuDriver(std::string_view text);
[[nodiscard]] ENGINE_API std::string_view RendererKindName(RendererKind kind);
// The name SDL_CreateGPUDevice takes; empty for Auto.
[[nodiscard]] ENGINE_API std::string_view GpuDriverName(GpuDriver driver);
} // namespace Client::Render
