#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Render/RendererChoice.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// Which backends to try, in order, given what the player asked for, and the run of those tries.
namespace Client::App
{
// Where the client runs, for the GPU driver's order: on Windows SDL's own pick is Direct3D 12, so the automatic driver
// asks for Vulkan first (Open decision 5, as MuMain).
enum class GpuHost : std::uint8_t
{
    Windows,
    Other,
};

// One backend to open: SDL GPU with a driver (Auto lets SDL pick), or OpenGL, which has no driver.
struct RendererTry
{
    Render::RendererKind kind = Render::RendererKind::OpenGl;
    Render::GpuDriver driver = Render::GpuDriver::Auto;

    bool operator==(const RendererTry&) const = default;
};

struct RendererPlan
{
    // Never empty and never Auto: the first that opens runs.
    std::vector<RendererTry> tries;
};

// The tries for the renderer and the GPU driver the player asked for. A named driver is the only one asked.
[[nodiscard]] RendererPlan PlanTheRenderer(Render::RendererKind asked, Render::GpuDriver driver, GpuHost host);

// Opens one backend: nothing when it opened, or why it did not.
using RendererOpener = std::function<Core::Expected<void, std::string>(const RendererTry&)>;

// Runs the plan's tries in order and stops at the first that opens. A failure with a try left is a warning that names
// the next one, the last failure an error. The try that opened, or nullopt.
[[nodiscard]] std::optional<RendererTry> OpenTheFirst(const RendererPlan& plan, const RendererOpener& open,
                                                      Core::Log& log);
} // namespace Client::App
