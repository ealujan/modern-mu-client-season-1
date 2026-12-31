#pragma once

// What the scene may have over the plain picture, each by itself. Only a backend that says so draws them
// (IRenderBackend::DrawsSceneEffects).
namespace Client::Render
{
struct SceneEffects
{
    // Four samples a pixel.
    bool edges = false;
    // The textures' smaller levels, and anisotropy.
    bool filtering = false;
    bool glow = false;
    bool shadows = false;
    // The light of each pixel's normal, and the lamps and spells on what is near them.
    bool light = false;
    bool contact = false;
    // Smoke and sparks that fade where they meet a surface.
    bool softness = false;
    bool grading = false;

    [[nodiscard]] constexpr bool Any() const
    {
        return edges || filtering || glow || shadows || light || contact || softness || grading;
    }
    friend constexpr bool operator==(const SceneEffects&, const SceneEffects&) = default;
};

inline constexpr SceneEffects EverySceneEffect{.edges = true,
                                               .filtering = true,
                                               .glow = true,
                                               .shadows = true,
                                               .light = true,
                                               .contact = true,
                                               .softness = true,
                                               .grading = true};
} // namespace Client::Render
