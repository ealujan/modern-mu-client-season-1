#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/DrawTailState.h"

#include <span>
#include <string>

namespace Client::Render
{
class ModelBatch;
}

namespace Client::Effects
{
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawRibbons(Render::ModelBatch& batch,
                                                                     std::span<const Kernel::RibbonState> ribbons);
} // namespace Client::Effects
