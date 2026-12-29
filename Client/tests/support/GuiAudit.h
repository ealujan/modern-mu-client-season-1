#pragma once

#include "support/GuiParity.h"
#include "support/RecordingFrameTarget.h"

#include <span>
#include <string>
#include <vector>

namespace Client::Tests
{
// A line for each quad or text of the batch after the frame's scene end whose texture is not the sands'. Empty is
// right: the interface drew only documents.
[[nodiscard]] std::vector<std::string> PortedDrawingAfterTheScene(const RecordedFrame& frame, const TextureNamer& name);

// The same for the front end (the login, the selection and both loading screens), whose target keeps what it drew
// after the scene's end as vertices, their art named "slot <n>": a line for each quad whose art is not a sand (the
// backgrounds are drawn before the scene's end).
[[nodiscard]] std::vector<std::string> PortedDrawingOfTheFrontEnd(std::span<const DrawnVertex> afterTheScene);
} // namespace Client::Tests
