#include "Render/Skin/PaletteRows.h"

#include "Math/HalfLifeMath.h"
#include "Render/ModelBatch.h"

#include <glm/ext/vector_float4.hpp>

#include <cstddef>
#include <span>
#include <vector>

namespace Client::Render
{
void AppendPaletteRows(std::vector<glm::vec4>& rows, std::span<const Math::BoneTransform> bones)
{
    rows.reserve(rows.size() + (bones.size() * PaletteRowsPerBone));
    for (const Math::BoneTransform& bone : bones)
    {
        for (int row = 0; row < static_cast<int>(PaletteRowsPerBone); ++row)
            rows.emplace_back(bone[0][row], bone[1][row], bone[2][row], bone[3][row]);
    }
}

std::size_t FirstPaletteRow(const ModelBatch& batch, std::span<const Math::BoneTransform> palette)
{
    // ModelBatch keeps its palettes one after another in PaletteBones.
    const auto firstBone = static_cast<std::size_t>(palette.data() - batch.PaletteBones().data());
    return firstBone * PaletteRowsPerBone;
}
} // namespace Client::Render
