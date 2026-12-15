#pragma once

#include "Core/Log.h"
#include "EngineApi.h"
#include "Render/SpriteVertex.h"

#include <cstddef>
#include <span>
#include <vector>

// The exact colors of a geometry's vertices (GuiRenderInterface::ColorsOfNextGeometry): the batch's floats are used
// when there is one per vertex. Colors of another count would be dropped for the vertices' bytes, the error the exact
// colors were made to avoid, so that is logged as a warning, once.
namespace Client::Gui
{
class ENGINE_API ExactColors
{
public:
    explicit ExactColors(Core::Log& log);

    // `given` as the geometry's own colors if there are `vertexCount` of them; empty (the bytes are used) if none were
    // given or their count is another.
    [[nodiscard]] std::vector<Render::Color> For(std::span<const Render::Color> given, std::size_t vertexCount);

private:
    Core::Log& m_log;
    bool m_warned = false;
};
} // namespace Client::Gui
