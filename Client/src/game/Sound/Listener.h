#pragma once

#include "GameApi.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>

// Where the player hears from (ADR 0037): MuRet's, since the original's 3D sound was off (0x7238f7).
namespace Client::Sound
{
// The facing on the ground of a camera's view: its right turned a quarter left around MU's z. The right of a camera
// without roll stays on the ground however far it looks down; a view with no right on the ground faces +y.
[[nodiscard]] GAME_API glm::vec3 ListenerForward(const glm::mat4& view);
} // namespace Client::Sound
