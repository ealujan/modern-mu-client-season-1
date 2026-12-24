#include "Render/Skin/SkinnedDraws.h"

#include "Math/HalfLifeMath.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Render/Skin/SkinExpansion.h"
#include "Render/Skin/SkinnedCorners.h"

#include <span>

namespace Client::Render
{
namespace
{
// The command's corners, from the batch's vertices (a skinned command has none there).
std::span<const ModelVertex> CornersOf(const ModelBatch& source, const ModelDrawCommand& command)
{
    return source.Vertices().subspan(command.firstVertex, command.vertexCount);
}

void ExpandOne(const ModelBatch& source, const ModelDrawCommand& command, ModelBatch& target)
{
    const SkinnedDraw& draw = *command.skinned;
    const std::span<const Math::BoneTransform> bones = source.Palette(draw.palette);
    // The same test ExpandSkinned makes, taken first so nothing is added for a draw that fails.
    if (!BonesExist(*draw.mesh, bones.size()))
        return;
    const std::span<ModelVertex> room = target.AppendRange(command, command.vertexCount);
    // Cannot fail: the bones exist and `room` is three times the triangles.
    (void)ExpandSkinned(*draw.mesh, bones, draw.recipe, draw.look, room);
}
} // namespace

void ExpandSkinnedDraws(const ModelBatch& source, ModelBatch& target)
{
    target.Begin(source.Pass(), source.InitializesMaterial());
    for (const ModelDrawCommand& command : source.Commands())
    {
        if (command.skinned.has_value())
            ExpandOne(source, command, target);
        else
            target.AppendRange(command, CornersOf(source, command));
    }
}
} // namespace Client::Render
