#pragma once

#include "Core/PixelSize.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/SpriteVertex.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <utility>

// The 3D draw tests' camera and squares, the same for the OpenGL backend's tests and the SDL GPU one's.
namespace Client::Tests
{
// The 3D tests' camera, in the 640 × 480 rectangle `rect` of a `screen`-pixel screen: at the origin, unrotated (it
// looks toward −z with y up), 90° fov, near 1 and far 100 (71.4 · 1.4). At depth −d, the square from −d to d fills
// the viewport.
inline Render::Pass3D TestPass(Core::PixelSize screen, Render::ViewportRect rect = {0, 0, 640, 480})
{
    Render::Camera3D camera;
    camera.fieldOfView = 90.0f;
    camera.nearPlane = 1.0f;
    camera.farPlane = 100.0f / 1.4f;
    return Render::MakePass3D(screen, rect, camera);
}

// That square at depth −depth, with `color` on each vertex, in two triangles with `state`: counterclockwise seen from
// the camera (the front face), or clockwise if `backFacing`.
inline void AddSquare(Render::ModelBatch& batch, const Render::ModelDrawState& state, float depth, Render::Color color,
                      bool backFacing = false)
{
    std::array<glm::vec3, 4> corners{glm::vec3{-depth, -depth, -depth}, glm::vec3{depth, -depth, -depth},
                                     glm::vec3{depth, depth, -depth}, glm::vec3{-depth, depth, -depth}};
    if (backFacing)
    {
        std::swap(corners[1], corners[3]);
    }
    const auto vertex = [&](std::size_t k) { return Render::ModelVertex{corners[k], {0.0f, 0.0f}, color}; };
    batch.SetState(state);
    batch.Triangle({vertex(0), vertex(1), vertex(2)});
    batch.Triangle({vertex(0), vertex(2), vertex(3)});
}
} // namespace Client::Tests
