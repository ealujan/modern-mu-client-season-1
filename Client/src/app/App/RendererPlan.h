#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Render/RendererChoice.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

// Which backends to try, in order, given what the player asked for, and the run of those tries.
namespace Client::App
{
struct RendererPlan
{
    // Never empty and never Auto: the first that opens runs.
    std::vector<Render::RendererKind> tries;
};

[[nodiscard]] RendererPlan PlanTheRenderer(Render::RendererKind asked);

// Opens one kind of backend: nothing when it opened, or why it did not.
using RendererOpener = std::function<Core::Expected<void, std::string>(Render::RendererKind)>;

// Runs the plan's tries in order and stops at the first that opens. A failure with a try left is a warning that names
// the next one, the last failure an error (with the GPU driver asked for, `driver`). The kind that opened, or nullopt.
[[nodiscard]] std::optional<Render::RendererKind> OpenTheFirst(const RendererPlan& plan, const RendererOpener& open,
                                                               Render::GpuDriver driver, Core::Log& log);
} // namespace Client::App
