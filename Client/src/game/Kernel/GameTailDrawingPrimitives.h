#pragma once

#include "Render/ModelBatch.h"
#include <array>

// Primitives shared by the families of the tail 0x6374fe..0x637572.
namespace Client::Kernel::TailDrawing
{
inline void Blend(Render::ModelBatch& batch, Render::ModelBlend blend)
{
    auto state = batch.State();
    state.blend = blend;
    state.cullEnabled = false;
    state.depthWrite = blend == Render::ModelBlend::Alpha;
    state.alphaTest = blend == Render::ModelBlend::Alpha;
    state.texture2d = true;
    constexpr std::array operations{Render::ModelStateOperation::Blend, Render::ModelStateOperation::Cull,
                                    Render::ModelStateOperation::DepthWrite, Render::ModelStateOperation::AlphaTest,
                                    Render::ModelStateOperation::Texture2d};
    for (const auto operation : operations)
        batch.ApplyOperation(state, operation);
}
} // namespace Client::Kernel::TailDrawing
