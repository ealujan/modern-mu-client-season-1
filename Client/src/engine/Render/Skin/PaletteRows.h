#pragma once

#include "EngineApi.h"
#include "Math/HalfLifeMath.h"
#include "Render/ModelBatch.h"

#include <glm/ext/vector_float4.hpp>

#include <cstddef>
#include <span>
#include <vector>

// A batch's bone palettes as the GPU backends' skinned vertex shaders read them: SDL GPU's SkinnedModel.vert.hlsl from
// a storage buffer and OpenGL's SkinnedModelVertexShader (Render/Gl/Shaders.h) from a texture buffer.
namespace Client::Render
{
// The rows a bone takes: row r is (m[0][r], m[1][r], m[2][r], m[3][r]) of its Math::BoneTransform, a row of the
// rotation and then the translation's r. As many bytes as the bone.
inline constexpr std::size_t PaletteRowsPerBone = 3;
static_assert(sizeof(Math::BoneTransform) == PaletteRowsPerBone * sizeof(glm::vec4));

// Appends the rows of `bones`, one bone after another.
ENGINE_API void AppendPaletteRows(std::vector<glm::vec4>& rows, std::span<const Math::BoneTransform> bones);

// The row where `palette`, one of the batch's (ModelBatch::Palette), starts among the rows of the batch's
// PaletteBones.
[[nodiscard]] ENGINE_API std::size_t FirstPaletteRow(const ModelBatch& batch,
                                                     std::span<const Math::BoneTransform> palette);
} // namespace Client::Render
