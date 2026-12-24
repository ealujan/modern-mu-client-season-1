#pragma once

#include "Core/Expected.h"
#include "Render/Text/IGlyphRasterizer.h"

#include <functional>
#include <memory>
#include <string>

// The game's fonts ([Video] FontFile) with every font at `pixelsPerEm` pixels per em (FreeTypeRasterizer::OpenAtEm):
// the letters a skin asks for at a size of its own (Gui::MuText).
namespace Client::Render::Text
{
using SizedRasterizerFactory =
    std::function<Core::Expected<std::unique_ptr<IGlyphRasterizer>, std::string>(int pixelsPerEm)>;
} // namespace Client::Render::Text
