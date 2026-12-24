#include "Render/Gpu/GpuGuiRenderer.h"

#include "Core/PixelSize.h"
#include "Render/Gpu/GpuFrameQueue.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/Gpu/GpuViewport.h"
#include "Render/GuiDrawList.h"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace Client::Render::Gpu
{
namespace
{
// The vertices of the command's triangles, in index order; an index past the mesh drops its triangle.
void ExpandTriangles(const GuiDrawList& list, GuiMeshId mesh, std::vector<GuiVertex>& out)
{
    const auto vertices = list.Vertices(mesh);
    const auto indices = list.Indices(mesh);
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3)
    {
        if (indices[i] >= vertices.size() || indices[i + 1] >= vertices.size() || indices[i + 2] >= vertices.size())
        {
            continue;
        }
        out.push_back(vertices[indices[i]]);
        out.push_back(vertices[indices[i + 1]]);
        out.push_back(vertices[indices[i + 2]]);
    }
}
} // namespace

void GpuGuiRenderer::Queue(GpuFrameQueue& queue, const GuiDrawList& list, const GpuTextureLookup& lookup,
                           Core::PixelSize screen)
{
    const GpuViewport viewport{.x = 0, .y = 0, .width = screen.width, .height = screen.height};
    const glm::vec2 size{static_cast<float>(screen.width), static_cast<float>(screen.height)};
    // GlRenderer::Upload's, as the sprites' (GpuFrameQueue::AddSprites): gluOrtho2D(0, W, 0, H).
    const glm::mat4 projection = glm::ortho(0.0f, size.x, 0.0f, size.y);
    for (const GuiDrawCommand& command : list.Commands())
    {
        std::shared_ptr<const GpuTexture> texture;
        if (command.texture.has_value())
        {
            texture = lookup(*command.texture);
            if (texture == nullptr)
            {
                continue;
            }
        }
        m_triangles.clear();
        ExpandTriangles(list, command.mesh, m_triangles);
        if (m_triangles.empty())
        {
            continue;
        }
        GpuQueuedDraw draw;
        draw.guiBlend = command.blend;
        draw.gui = GpuGuiUniforms{.screen = size,
                                  .translation = command.translation,
                                  .projection = projection,
                                  .spriteSpace = UsesSpriteSpace(command.blend),
                                  .textured = texture != nullptr,
                                  .alphaReference = AlphaReferenceOf(command.blend)};
        draw.texture = std::move(texture);
        draw.scissor = command.scissor;
        draw.viewport = viewport;
        queue.AddGuiDraw(std::move(draw), m_triangles);
    }
}
} // namespace Client::Render::Gpu
