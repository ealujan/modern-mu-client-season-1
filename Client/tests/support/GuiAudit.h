#pragma once

#include "support/GuiParity.h"
#include "support/RecordingFrameTarget.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace Client::Tests
{
// A line for each quad or text of the batch after the frame's scene end whose texture is neither the sands' nor one of
// `ofTheScript`, the slots that a script names because its piece is not in a document yet. Empty is right: the
// interface drew only documents.
[[nodiscard]] std::vector<std::string> PortedDrawingAfterTheScene(const RecordedFrame& frame, const TextureNamer& name,
                                                                  std::span<const std::uint16_t> ofTheScript = {});
} // namespace Client::Tests
