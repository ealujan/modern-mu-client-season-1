#include "Terrain/TerrainCulling.h"

#include "Camera/GameCamera.h"
#include "Core/PixelSize.h"
#include "Math/X87.h"
#include "Render/Pass3D.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Terrain/TerrainCells.h"

#include <gtest/gtest.h>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_int4.hpp>
#include <glm/matrix.hpp>

#include <cmath>
#include <cstdint>
#include <optional>

// The spec's measurement (2026-12-04-wide-screens-design.md, fact 4) as a test: Lorencia's camera of the terrain trace,
// flat ground at the hero's height, and for every 8th pixel of the world viewport the ground it shows. The game draws
// that ground if its block is in the range of 0x5fbb00 and passes the trapezoid of 0x5fb570 with the block's margin,
// and its cell passes with the cell's (0x5fc190, 0x5fc0e0). A pixel whose ground is not drawn is a black square.
namespace
{
using Client::Core::PixelSize;
using Client::Render::LayoutKind;
using Client::Terrain::CullingScene;

constexpr int PixelStep = 8;
constexpr float CellSize = 100.0f;
constexpr int Block = 4;
constexpr double BlockCenter = 2.0;
constexpr double CellCenter = 0.5;

struct SceneView
{
    CullingScene scene;
    std::uint8_t map;
    glm::vec3 hero;
    Client::Render::Camera3D camera;
    Client::Render::ViewportRect pass;
};

struct Coverage
{
    int ground = 0;
    int undrawn = 0;
    // In the rows an anchored pass adds under the picture.
    int groundBelow = 0;
    int undrawnBelow = 0;
};

// Lorencia's camera of the terrain trace, and the game's world pass without windows.
SceneView Lorencia()
{
    constexpr glm::vec3 Hero{14350.0f, 12050.0f, 165.0f};
    Client::Camera::GameCamera state;
    const auto camera =
        Client::Camera::StepGameCamera(state, Client::Camera::GameCameraInput{.hero = Hero, .cellAttribute = 0x01});
    return {CullingScene::Game, 0, Hero, camera, {0, 0, Client::Render::ReferenceWidth, 432}};
}

// The ground point pixel (x, y), y from the top, shows: std::nullopt for the sky and past the far plane.
std::optional<glm::vec2> GroundAt(const Client::Render::Pass3D& pass, const glm::mat4& toWorld, float groundZ, float x,
                                  float y)
{
    const glm::vec4 viewport(pass.viewport);
    const float ndcX = (2.0f * (x - viewport.x) / viewport.z) - 1.0f;
    const float ndcY = (2.0f * ((static_cast<float>(pass.screen.height) - y) - viewport.y) / viewport.w) - 1.0f;
    const glm::vec4 nearPoint = toWorld * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
    const glm::vec4 farPoint = toWorld * glm::vec4(ndcX, ndcY, 1.0f, 1.0f);
    const glm::vec3 from = glm::vec3(nearPoint) / nearPoint.w;
    const glm::vec3 to = glm::vec3(farPoint) / farPoint.w;
    if ((from.z - groundZ) * (to.z - groundZ) > 0.0f)
        return std::nullopt;
    const float along = (groundZ - from.z) / (to.z - from.z);
    return glm::vec2(from + (along * (to - from)));
}

bool IsDrawn(const Client::Terrain::TerrainRange& range, const Client::Terrain::TerrainPolygon& polygon,
             glm::vec2 ground)
{
    const int cellX = static_cast<int>(std::floor(ground.x / CellSize));
    const int cellY = static_cast<int>(std::floor(ground.y / CellSize));
    const int blockX = range.firstX + (((cellX - range.firstX) / Block) * Block);
    const int blockY = range.firstY + (((cellY - range.firstY) / Block) * Block);
    if (cellX < range.firstX || cellY < range.firstY || blockX > range.lastX || blockY > range.lastY)
        return false;
    return Client::Terrain::PolygonContains(polygon, blockX + BlockCenter, blockY + BlockCenter,
                                            Client::Terrain::BlockMargin) &&
           Client::Terrain::PolygonContains(polygon, cellX + CellCenter, cellY + CellCenter,
                                            Client::Terrain::CellMargin);
}

// GameDrawStages' world pass without windows: 0x620db0's in Original, and in Anchored the whole width down to the
// screen's bottom (ADR 0031).
Client::Render::Pass3D WorldPassAt(const SceneView& view, PixelSize screen, LayoutKind kind)
{
    if (kind == LayoutKind::Original)
        return Client::Render::MakePass3D(screen, view.pass, view.camera);
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(screen);
    return Client::Render::MakePass3D(screen, layout.WorldViewport(view.pass), layout.WorldExtensionBelow(view.pass),
                                      view.camera);
}

// The world pass and the culling of GameDrawStages' CutTheTrapezoid, without windows, with the layout `kind`. The
// culling width comes from the picture's rows; every row of the pass is counted, the extension's apart.
Coverage CoverageAt(const SceneView& view, PixelSize screen, LayoutKind kind)
{
    const Client::Render::Pass3D pass = WorldPassAt(view, screen, kind);
    const glm::ivec4 picture{pass.viewport.x, pass.viewport.y + pass.extendedBelow, pass.viewport.z,
                             pass.viewport.w - pass.extendedBelow};
    const std::int32_t width =
        Client::Terrain::CullingWidthOf(kind, Client::Render::ReferenceWidth, picture, view.pass.height);
    const float widthFactor =
        Client::Math::F32(static_cast<double>(width) * static_cast<double>(Client::Render::InverseOfReferenceWidth));
    const Client::Terrain::TerrainRange range = Client::Terrain::TerrainRangeOf(pass.view, view.camera, widthFactor);
    const Client::Terrain::TerrainPolygon polygon =
        Client::Terrain::TerrainPolygonOf(view.scene, view.map, view.hero, view.camera.angles.z, width);
    const glm::mat4 toWorld = glm::inverse(pass.projection * pass.view);
    const int top = screen.height - pass.viewport.y - pass.viewport.w;
    const int pictureBottom = top + picture.w;
    Coverage coverage;
    for (int y = top; y < top + pass.viewport.w; y += PixelStep)
    {
        for (int x = pass.viewport.x; x < pass.viewport.x + pass.viewport.z; x += PixelStep)
        {
            const auto ground =
                GroundAt(pass, toWorld, view.hero.z, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
            if (!ground)
                continue;
            const bool below = y >= pictureBottom;
            ++(below ? coverage.groundBelow : coverage.ground);
            if (!IsDrawn(range, polygon, *ground))
                ++(below ? coverage.undrawnBelow : coverage.undrawn);
        }
    }
    return coverage;
}

TEST(WideScreenCoverage, TheOriginalSizesHaveNoBlackSquares)
{
    for (const PixelSize screen : {PixelSize{640, 480}, PixelSize{1024, 768}, PixelSize{1280, 1024}})
    {
        const Coverage coverage = CoverageAt(Lorencia(), screen, LayoutKind::Original);
        EXPECT_GT(coverage.ground, 0);
        EXPECT_EQ(coverage.undrawn, 0) << screen.width << " x " << screen.height;
    }
}

// Without the widening, 16:9 shows the black squares at its top corners: the test reaches them.
TEST(WideScreenCoverage, SixteenNineWithTheWorldWidthHasBlackSquares)
{
    const Coverage coverage = CoverageAt(Lorencia(), {1920, 1080}, LayoutKind::Original);
    EXPECT_GT(coverage.undrawn, 0);
}

TEST(WideScreenCoverage, EveryGroundHitIsInsideAt16x10And16x9And21x9)
{
    for (const PixelSize screen : {PixelSize{1920, 1200}, PixelSize{1920, 1080}, PixelSize{2560, 1080}})
    {
        ASSERT_EQ(Client::Render::ScreenLayout::For(screen).Kind(), LayoutKind::Anchored);
        const Coverage coverage = CoverageAt(Lorencia(), screen, LayoutKind::Anchored);
        EXPECT_GT(coverage.ground, 0);
        EXPECT_EQ(coverage.undrawn, 0) << screen.width << " x " << screen.height << ": " << coverage.undrawn << " of "
                                       << coverage.ground;
    }
}

TEST(WideScreenCoverage, TheExtensionRowsAreInsideAt16x9And21x9)
{
    for (const PixelSize screen : {PixelSize{1920, 1080}, PixelSize{2560, 1080}})
    {
        const Coverage coverage = CoverageAt(Lorencia(), screen, LayoutKind::Anchored);
        EXPECT_GT(coverage.groundBelow, 0);
        EXPECT_EQ(coverage.undrawnBelow, 0) << screen.width << " x " << screen.height << ": " << coverage.undrawnBelow
                                            << " of " << coverage.groundBelow;
    }
}
} // namespace
