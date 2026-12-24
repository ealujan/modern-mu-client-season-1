#pragma once

#include "Core/PixelSize.h"
#include "GpuApi.h"
#include "Render/Gpu/GpuFrameQueue.h"
#include "Render/GuiDrawList.h"

#include <vector>

namespace Client::Render::Gpu
{
// GlGuiRenderer on SDL GPU. The GUI's commands are queued as draws, in order, where the frame's flushGui is called, and
// replayed with the rest of the frame (GpuPassRecorder), over everything queued before them: pixel positions from the
// top left plus the command's translation, vertex color times its texture (or times white), with the pipeline of the
// command's blend (GpuPipelines::Gui) and its alpha reference, without depth, cut by the command's scissor
// (Gui.vert.hlsl, Gui.frag.hlsl).
class GPU_API GpuGuiRenderer
{
public:
    // Queues each command of `list` as a draw of `screen`'s size, the window's: the interface is not drawn at the
    // render scale. A command whose mesh is gone, or whose slot `lookup` finds no texture for, is left out, as GL
    // leaves it.
    void Queue(GpuFrameQueue& queue, const GuiDrawList& list, const GpuTextureLookup& lookup, Core::PixelSize screen);

private:
    // The triangles of the command being queued, kept between commands.
    std::vector<GuiVertex> m_triangles;
};
} // namespace Client::Render::Gpu
