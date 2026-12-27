#pragma once

#include "support/GuiParity.h"
#include "support/RecordingFrameTarget.h"

#include <string>
#include <vector>

namespace Client::Tests
{
// A line for each quad or text of the batch after the frame's scene end whose texture is not the sands'. Empty is
// right: the interface drew only documents.
[[nodiscard]] std::vector<std::string> PortedDrawingAfterTheScene(const RecordedFrame& frame, const TextureNamer& name);
} // namespace Client::Tests
