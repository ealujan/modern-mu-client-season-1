#include "Kernel/DrawTailState.h"
#include "Scenes/GameDrawTail.h"
#include "Items/FloorItemDrawContext.h"
#include "Math/X87.h"

#include "Core/Expected.h"
#include "Maps/MapId.h"
#include "Render/Billboard.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Math/OriginalRotation.h"
#include "Render/TextureSlot.h"
#include "Items/GameFloorItemDrawing.h"
#include "Kernel/GameTailDrawingPrimitives.h"
#include "Weather/Leaves.h"
#include "Terrain/SphereFrustum.h"
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>

namespace Client::Scenes
{
namespace
{
using Kernel::TailDrawing::Blend;
using Kernel::TailDrawing::Quad;
using Math::F32;
bool AdditiveLeaves(Maps::MapId map)
{
    return map == Maps::DeviasMap || map == Maps::AtlansMap || map == Maps::IcarusMap || map == Maps::CastleSiegeMap ||
           map == Maps::LoginMap;
}
void LeafInWorld(Render::ModelBatch& batch, const Weather::Leaf& leaf, float a, float b)
{
    const auto turn = Math::OriginalAngleMatrix(leaf.angles);
    const std::array<glm::vec3, 4> local{{{-a, -a, -b}, {a, a, -b}, {a, a, b}, {-a, -a, b}}};
    const std::array<glm::vec2, 4> uv{{{0, 1}, {1, 1}, {1, 0}, {0, 0}}};
    std::array<Render::ModelVertex, 4> vertices{};
    for (std::size_t i = 0; i < vertices.size(); ++i)
        vertices[i] = {leaf.position + Math::OriginalVectorTransform(local[i], turn), uv[i], {1, 1, 1, 1}};
    Quad(batch, vertices);
}
} // namespace
Core::Expected<void, std::string> DrawFloorItems(std::span<Kernel::FloorItemState> items,
                                                 const Terrain::SphereFrustum& frustum)
{
    constexpr float Radius = 400;
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        auto& item = items[i];
        if (!item.alive)
            continue;
        item.seen = Terrain::SphereVisible(frustum, item.position, Radius);
        if (!item.seen)
            continue;
        return Core::Unexpected(
            std::format("0x608a53: el modelo y RenderItem del ítem del piso {} no están portados", i));
    }
    return {};
}

Core::Expected<void, std::string> DrawFloorItems(std::span<Kernel::FloorItemState> items,
                                                 const Items::FloorItemDrawContext& context)
{
    return Items::DrawFloorItemDrawing(items, context);
}

Core::Expected<void, std::string> DrawGameLeaves(Render::ModelBatch& batch, const Weather::Leaves& leaves,
                                                 Maps::MapId map, const Math::OriginalMatrix& view,
                                                 std::int32_t weatherState)
{
    Blend(batch, AdditiveLeaves(map) ? Render::ModelBlend::Additive : Render::ModelBlend::Alpha);
    for (const auto& leaf : leaves.All())
    {
        if (!leaf.alive)
            continue;
        auto state = batch.State();
        state.texture = Render::TextureSlot{static_cast<std::uint16_t>(leaf.type)};
        state.rawTextureName.reset();
        // 0x5306a0 calls 0x621400 without its own identity. In the first pass, map 2 keeps the active view and
        // transforms the already computed coordinates again; the second pass arrives under identity.
        state.space = Render::ModelCoordinateSpace::World;
        batch.ApplyOperation(state, Render::ModelStateOperation::Binding);
        if (map == Maps::DeviasMap)
        {
            const auto quad = Render::MakeBillboard(view, leaf.position, leaf.scale, leaf.scale, leaf.light, 0, {0, 0},
                                                    {1, 1}, static_cast<std::uint16_t>(leaf.type), 3);
            std::array<Render::ModelVertex, 4> vertices{};
            for (std::size_t i = 0; i < vertices.size(); ++i)
                vertices[i] = {quad.corners[i].position, quad.corners[i].uv, quad.color};
            Quad(batch, vertices);
        }
        else if (map >= Maps::FirstChaosCastleMap && map <= Maps::LastChaosCastleMap)
            LeafInWorld(batch, leaf, leaf.spin.x, leaf.spin.y);
        else if (leaf.type == 0x66)
        {
            if (map != Maps::CrywolfMap || weatherState == 1)
                LeafInWorld(batch, leaf, 1, 20);
        }
        else if (leaf.type == Weather::EmberTexture)
            LeafInWorld(batch, leaf, F32(static_cast<double>(leaf.scale) * 2),
                        F32(static_cast<double>(leaf.scale) * 4));
        else
            LeafInWorld(batch, leaf, 3, 3);
    }
    return {};
}
} // namespace Client::Scenes
