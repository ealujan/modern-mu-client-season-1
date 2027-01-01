#pragma once

#include "Data/Models/Model.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Math/HalfLifeMath.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/Skin/SkinExpansion.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "support/TestSquares.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

// The skinned draws the GPU skinning tests record, the same for the OpenGL backend's tests, the SDL GPU one's and the
// parity between them: a mesh of two bones about ten units in front of TestPass's camera, its bones, the textures and
// one case per formula, light, UV shift, culling, fog and blend.
namespace Client::Tests
{
inline constexpr Render::TextureSlot SkinnedWhiteSlot{0x1};
inline constexpr Render::TextureSlot SkinnedSmoothSlot{0x3};
inline constexpr Render::MeshKey SomeKey{.serial = 7, .mesh = 2};
inline constexpr Render::MeshKey OtherKey{.serial = 9, .mesh = 0};

inline constexpr int SkinnedTexelSide = 4;
inline constexpr std::array<std::uint8_t, SkinnedTexelSide * SkinnedTexelSide * 4> SkinnedTexels{
    255, 40,  40,  255, 40,  255, 40,  255, 40,  40,  255, 255, 255, 255, 40,  255, //
    40,  255, 255, 255, 255, 40,  255, 255, 128, 128, 128, 255, 30,  60,  90,  255, //
    250, 200, 150, 255, 10,  20,  30,  255, 90,  180, 45,  255, 200, 100, 50,  255, //
    64,  128, 192, 255, 192, 128, 64,  255, 15,  240, 120, 255, 255, 255, 255, 255,
};

inline Data::Textures::LoadedTexture SkinnedSolidWhite()
{
    return Data::Textures::LoadedTexture{SkinnedWhiteSlot.value,
                                         {},
                                         Data::Textures::Texture{.width = 1,
                                                                 .height = 1,
                                                                 .textureWidth = 1,
                                                                 .textureHeight = 1,
                                                                 .format = Data::Textures::PixelFormat::Rgba,
                                                                 .pixels = {255, 255, 255, 255}}};
}

// Sampled linearly, so that a UV a rounding away gives a color a rounding away.
inline Data::Textures::LoadedTexture SkinnedSmoothTexels()
{
    return Data::Textures::LoadedTexture{
        SkinnedSmoothSlot.value,
        Data::Textures::Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat},
        Data::Textures::Texture{.width = SkinnedTexelSide,
                                .height = SkinnedTexelSide,
                                .textureWidth = SkinnedTexelSide,
                                .textureHeight = SkinnedTexelSide,
                                .format = Data::Textures::PixelFormat::Rgba,
                                .pixels = std::vector<std::uint8_t>(SkinnedTexels.begin(), SkinnedTexels.end())}};
}

// Two bones turned a little, about ten units in front of TestPass's camera.
inline std::vector<Math::BoneTransform> SomeBones()
{
    std::vector<Math::BoneTransform> bones{Math::AngleMatrix({7.0f, -9.0f, 11.0f}),
                                           Math::AngleMatrix({-6.0f, 8.0f, -10.0f})};
    bones[0][3] = {0.35f, -0.45f, -10.2f};
    bones[1][3] = {-0.55f, 0.25f, -9.6f};
    return bones;
}

// Two bones turned otherwise, so that a draw that read SomeBones' rows instead would land elsewhere.
inline std::vector<Math::BoneTransform> OtherBones()
{
    std::vector<Math::BoneTransform> bones{Math::AngleMatrix({-12.0f, 5.0f, 8.0f}),
                                           Math::AngleMatrix({9.0f, -7.0f, 4.0f})};
    bones[0][3] = {-0.25f, 0.4f, -10.6f};
    bones[1][3] = {0.45f, -0.3f, -9.9f};
    return bones;
}

// Three triangles facing the camera around a middle vertex, and a fourth on the left turned away from it, which only
// a draw without culling shows. The coordinates are uneven, so that no edge lands on a pixel's centre.
inline Data::Models::Mesh SomeMesh()
{
    Data::Models::Mesh mesh;
    mesh.vertices = {{0, {-5.31f, -4.13f, 0.21f}}, {0, {4.73f, -3.62f, -0.33f}}, {1, {4.21f, 4.43f, 0.47f}},
                     {1, {-4.62f, 3.91f, -0.19f}}, {0, {0.33f, -0.21f, 1.13f}},  {1, {-3.17f, 0.37f, 0.61f}}};
    mesh.normals = {{0, {0.12f, 0.31f, 0.22f}, 0}, {0, {-0.21f, 0.05f, 0.37f}, 1},  {1, {0.33f, -0.18f, 0.15f}, 2},
                    {1, {0.02f, 0.27f, 0.41f}, 3}, {0, {-0.15f, -0.22f, 0.29f}, 4}, {1, {0.25f, 0.1f, -0.1f}, 5}};
    mesh.texCoords = {{0.05f, 0.91f}, {0.94f, 0.86f}, {0.89f, 0.11f}, {0.12f, 0.16f}, {0.51f, 0.47f}, {0.31f, 0.36f}};
    const std::array<std::array<std::int16_t, 3>, 4> corners{{{0, 1, 4}, {1, 2, 4}, {2, 3, 4}, {3, 5, 0}}};
    for (const std::array<std::int16_t, 3>& triangle : corners)
    {
        const std::array<std::int16_t, 4> indices{triangle[0], triangle[1], triangle[2], 0};
        mesh.triangles.push_back(
            Data::Models::Triangle{.polygon = 3, .vertices = indices, .normals = indices, .texCoords = indices});
    }
    return mesh;
}

inline Render::ModelDrawState SkinnedStateOf(Render::ModelBlend blend)
{
    const bool shadow = blend == Render::ModelBlend::Shadow || blend == Render::ModelBlend::BlendedShadow;
    return Render::ModelDrawState{.texture = shadow ? std::nullopt : std::optional(SkinnedSmoothSlot), .blend = blend};
}

// One skinned draw and what goes around it.
struct SkinnedCase
{
    std::string name;
    Render::SkinRecipe recipe;
    Render::SkinnedLook look;
    Render::ModelBlend blend = Render::ModelBlend::Opaque;
    std::optional<Render::ModelFog> fog = std::nullopt;
};

// For GoogleTest's messages.
inline void PrintTo(const SkinnedCase& skinned, std::ostream* out)
{
    *out << skinned.name;
}

inline constexpr glm::vec3 SomePosition{0.4f, -0.3f, -1.5f};
inline constexpr float SomeScale = 1.1f;
inline constexpr Render::Color Warm{.red = 0.9f, .green = 0.8f, .blue = 0.7f, .alpha = 1.0f};
// Bright enough that the light takes some corners above 1, which the shader clamps.
inline constexpr Render::Color Bright{.red = 0.95f, .green = 0.6f, .blue = 0.45f, .alpha = 1.0f};
inline constexpr Render::Color SeeThrough{.red = 0.95f, .green = 0.6f, .blue = 0.45f, .alpha = 0.6f};
inline constexpr glm::vec2 SomeShift{0.13f, -0.27f};
inline constexpr float SomeBoneScale = 0.8f;

inline Render::SkinRecipe ObjectRecipe()
{
    return Render::SkinRecipe{.formula = Render::SkinFormula::Object, .position = SomePosition, .scale = SomeScale};
}

inline Render::SkinRecipe AroundBonesRecipe(float boneScale)
{
    return Render::SkinRecipe{.formula = Render::SkinFormula::AroundBones,
                              .position = SomePosition,
                              .scale = SomeScale,
                              .boneScale = boneScale};
}

// The mesh on a wall behind it, which the camera faces: 0x4eff40's floor is one across its z.
inline Render::SkinRecipe FlattenedRecipe(Render::SkinRecipe recipe)
{
    recipe.ground = Render::GroundProjection{.origin = {0.4f, -0.3f, -16.0f}, .spread = 1000.0f};
    return recipe;
}

// Each formula lit and unlit, the bone scale at 1 and not, with and without a UV shift, then the blends and fog, and
// the shadows.
inline std::vector<SkinnedCase> SkinnedCases()
{
    using Render::ModelBlend;
    const Render::SkinRecipe world{.formula = Render::SkinFormula::World};
    const Render::ModelFog fog{.color = {0.5f, 0.6f, 0.7f}, .start = 8.0f, .end = 14.0f};
    return {
        {.name = "ObjectUnlit", .recipe = ObjectRecipe(), .look = {.color = Warm}},
        {.name = "ObjectLitAndShifted",
         .recipe = ObjectRecipe(),
         .look = {.color = Bright, .lit = true, .uvShift = SomeShift}},
        {.name = "WorldUnlit", .recipe = world, .look = {.color = Warm, .uvShift = SomeShift}},
        {.name = "WorldLit", .recipe = world, .look = {.color = Bright, .lit = true}},
        {.name = "AroundBonesUnlit",
         .recipe = AroundBonesRecipe(SomeBoneScale),
         .look = {.color = Warm, .uvShift = SomeShift}},
        {.name = "AroundBonesLit",
         .recipe = AroundBonesRecipe(SomeBoneScale),
         .look = {.color = Bright, .lit = true, .uvShift = SomeShift}},
        {.name = "AroundBonesAtOne", .recipe = AroundBonesRecipe(1.0f), .look = {.color = Bright, .lit = true}},
        {.name = "AlphaWithoutCulling",
         .recipe = ObjectRecipe(),
         .look = {.color = SeeThrough, .lit = true},
         .blend = ModelBlend::Alpha},
        {.name = "Additive",
         .recipe = ObjectRecipe(),
         .look = {.color = Bright, .lit = true, .uvShift = SomeShift},
         .blend = ModelBlend::Additive},
        {.name = "Fog", .recipe = ObjectRecipe(), .look = {.color = Bright, .lit = true}, .fog = fog},
        {.name = "Shadow",
         .recipe = FlattenedRecipe(ObjectRecipe()),
         .look = {.color = Warm},
         .blend = ModelBlend::Shadow},
        {.name = "BlendedShadowAroundBones",
         .recipe = FlattenedRecipe(AroundBonesRecipe(SomeBoneScale)),
         .look = {.color = SeeThrough},
         .blend = ModelBlend::BlendedShadow},
    };
}

// One triangle at depth 5 over the lower right corner of the view.
inline void AddCornerTriangle(Render::ModelBatch& batch)
{
    constexpr float Depth = 5.0f;
    constexpr Render::Color Teal{.red = 0.1f, .green = 0.6f, .blue = 0.5f};
    const Render::ModelVertex a{{1.7f, -4.6f, -Depth}, {}, Teal};
    const Render::ModelVertex b{{4.9f, -4.8f, -Depth}, {}, Teal};
    const Render::ModelVertex c{{4.7f, -1.3f, -Depth}, {}, Teal};
    batch.SetState(Render::ModelDrawState{.texture = SkinnedWhiteSlot});
    batch.Triangle({a, b, c});
}

// `pass`, with a gray square far behind everything.
inline void BeginWithBackdrop(Render::ModelBatch& batch, const Render::Pass3D& pass)
{
    constexpr float BackdropDepth = 40.0f;
    constexpr Render::Color Gray{.red = 0.35f, .green = 0.35f, .blue = 0.3f};
    batch.Begin(pass);
    AddSquare(batch, Render::ModelDrawState{.texture = SkinnedWhiteSlot}, BackdropDepth, Gray);
}

// The case's skinned draw between a backdrop and a triangle over it, so that the draw goes from the vertices of the
// batch to the mesh's corners and back.
inline void RecordCase(Render::ModelBatch& batch, const Render::Pass3D& pass, const Data::Models::Mesh& mesh,
                       const SkinnedCase& skinned)
{
    BeginWithBackdrop(batch, pass);
    batch.SetFog(skinned.fog);
    batch.SetState(SkinnedStateOf(skinned.blend));
    const Render::PaletteId palette = batch.AddPalette(SomeBones());
    batch.SkinnedTriangles(SomeKey, mesh, palette, skinned.recipe, skinned.look);
    batch.SetFog(std::nullopt);
    AddCornerTriangle(batch);
}

// The case's frame without its skinned draw.
inline void RecordWithoutTheMesh(Render::ModelBatch& batch, const Render::Pass3D& pass)
{
    BeginWithBackdrop(batch, pass);
    AddCornerTriangle(batch);
}

// A flush with three skinned draws: two meshes up left and up right, each with its own palette, around a plain
// triangle. The second palette's rows follow the first's.
inline void RecordTwoMeshes(Render::ModelBatch& batch, const Render::Pass3D& pass, const Data::Models::Mesh& mesh)
{
    constexpr glm::vec3 UpLeft{-6.5f, 5.0f, -1.5f};
    constexpr glm::vec3 UpRight{6.5f, 5.0f, -2.5f};
    Render::SkinRecipe left = ObjectRecipe();
    left.position = UpLeft;
    Render::SkinRecipe right = AroundBonesRecipe(SomeBoneScale);
    right.position = UpRight;
    BeginWithBackdrop(batch, pass);
    batch.SetState(SkinnedStateOf(Render::ModelBlend::Opaque));
    const Render::PaletteId first = batch.AddPalette(SomeBones());
    batch.SkinnedTriangles(SomeKey, mesh, first, left, Render::SkinnedLook{.color = Warm});
    AddCornerTriangle(batch);
    batch.SetState(SkinnedStateOf(Render::ModelBlend::Opaque));
    const Render::PaletteId second = batch.AddPalette(OtherBones());
    batch.SkinnedTriangles(OtherKey, mesh, second, right,
                           Render::SkinnedLook{.color = Bright, .lit = true, .uvShift = SomeShift});
}

// A flush that continues the pass: the first mesh again, down the middle, with a palette of its own.
inline void RecordAgainBelow(Render::ModelBatch& batch, const Data::Models::Mesh& mesh)
{
    constexpr glm::vec3 Below{0.0f, -6.5f, -0.5f};
    Render::SkinRecipe below = ObjectRecipe();
    below.position = Below;
    batch.SetState(SkinnedStateOf(Render::ModelBlend::Opaque));
    const Render::PaletteId palette = batch.AddPalette(OtherBones());
    batch.SkinnedTriangles(SomeKey, mesh, palette, below, Render::SkinnedLook{.color = Bright, .lit = true});
}
} // namespace Client::Tests
