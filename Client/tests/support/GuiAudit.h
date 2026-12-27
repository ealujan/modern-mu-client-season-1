#pragma once

#include "support/GuiParity.h"
#include "support/RecordingFrameTarget.h"

#include <string>
#include <vector>

namespace Client::Tests
{
// Whether the texts that a scene's fixture draws over the scene may still come from the text drawer: only for the
// scripts of a piece that is not a document yet.
enum class PortedTexts : bool
{
    None,
    Accepted
};

// A line for each quad or text of the batch after the frame's scene end whose texture is not the sands', nor one of a
// piece that is not a document yet. Empty is right: the interface drew only documents.
[[nodiscard]] std::vector<std::string> PortedDrawingAfterTheScene(const RecordedFrame& frame, const TextureNamer& name,
                                                                  PortedTexts texts = PortedTexts::None);
} // namespace Client::Tests
