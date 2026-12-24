#pragma once

#include "EngineApi.h"

#include <cstdint>

// The serials the model libraries stamp on each model they load (IModelLibrary::SerialOf): what a GPU backend keys the
// meshes it keeps by, so a model loaded again is never taken for the one it replaced.
namespace Client::Models
{
// A serial no earlier call returned, from 1 up. 0 is never one: it stands for a model without a serial. The libraries
// load on the main thread, so the count is not guarded.
[[nodiscard]] ENGINE_API std::uint64_t NextModelSerial();
} // namespace Client::Models
