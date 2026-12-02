#include "Items/FloorItemActions.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Items/ItemsState.h"
#include "Tables/ItemTable.h"
#include "Models/RayPicking.h"
#include "Items/In/FloorItemPackets.h"
#include "Kernel/DrawTailState.h"
#include "Items/InventoryMoves.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/MessageArea.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/ItemState.h"
#include "Terrain/TerrainHeight.h"
#include "Terrain/TerrainPickingSegment.h"
#include "Terrain/WorldTerrain.h"
#include "Terrain/TerrainDefines.h"

#include <glm/ext/vector_float3.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Client::Items
{
namespace
{
// 0x59e30e (0x3e4ccccd) and 0x59e37f (0x3fc00000).
constexpr float SeenLight = 0.2f;
constexpr float PickedLight = 1.5f;
// 0x566767..0x56679b: the cell center (· 100 + 50, 0x6b86b4 and 0x6b86b0) and the 150 at 0x6b87ac.
using Terrain::CellSize;
constexpr float CellHalf = 50.0f;
constexpr double ArrivalDistance = 150.0;
// 0x5667ac.
constexpr std::int32_t PickUpMouseUpdateTimeMax = 6;
// 0x566e29: the "no room" text (0x76d8950); 0x566e69 and 0x566e76: 3 (0x6b86b8) above the terrain and the drop at 50.
constexpr std::size_t NoRoomText = 375;
constexpr double NoRoomHeight = 3.0;
constexpr float NoRoomDropSpeed = 50.0f;
// 0x5ac970: the 300 at 0x6b8900.
constexpr double SpaceDistance = 300.0;
// 0x5650ef: case 1 of 0x56ab20's table.
constexpr std::uint8_t PickUpMovement = 1;

// 0x5667d7..0x566b40 and 0x566e90..: the request and the C1 05 22, if there is no other one.
Core::Expected<void, std::string> RequestThePickUp(const InventoryMoveContext& context)
{
    FloorItemGlobals& floor = context.world.Runtime().items.floor;
    if (floor.pendingPickUp != -1)
        return {};
    floor.pendingPickUp = floor.chosen;
    context.random.Discard(2);
    if (!context.services.sendPickUp)
        return Core::Unexpected(std::string("0x566bd2: el C1 05 22 sin la sesión"));
    return context.services.sendPickUp(static_cast<std::uint16_t>(floor.chosen & 0xffff));
}
} // namespace

std::int32_t PickTheFloorItem(std::span<Kernel::FloorItemState> items, const Terrain::TerrainPickingSegment& ray)
{
    // 0x59e2f0..0x59e31f.
    for (Kernel::FloorItemState& item : items)
    {
        if (!item.alive || !item.seen)
            continue;
        item.vertexLight = true;
        item.light = glm::vec3(SeenLight);
    }
    // 0x59e321..0x59e3a6.
    for (std::size_t index = 0; index < items.size(); ++index)
    {
        Kernel::FloorItemState& item = items[index];
        if (!item.alive || !item.seen || !Models::SegmentHitsBox(ray.origin, ray.end, item.pickBox))
            continue;
        item.vertexLight = false;
        item.light = glm::vec3(PickedLight);
        return static_cast<std::int32_t>(index);
    }
    return -1;
}

Core::Expected<bool, std::string> HasRoomFor(const Tables::ItemTable* items, std::span<const Kernel::ItemState> cells,
                                             std::int16_t type)
{
    const auto footprint = ItemFootprintOf(items, static_cast<std::uint16_t>(type), "0x5c9d20");
    if (!footprint.HasValue())
        return Core::Unexpected(footprint.Error());
    constexpr auto Columns = static_cast<std::int32_t>(Kernel::InventoryColumns);
    const auto rows = static_cast<std::int32_t>(cells.size()) / Columns;
    const std::int32_t width = footprint.Value().width;
    const std::int32_t height = footprint.Value().height;
    for (std::int32_t row = rows - height; row >= 0; --row)
    {
        for (std::int32_t column = Columns - width; column >= 0; --column)
        {
            bool empty = true;
            for (std::int32_t y = row; y < row + height && empty; ++y)
            {
                for (std::int32_t x = column; x < column + width && empty; ++x)
                    empty = cells[static_cast<std::size_t>(y * Columns + x)].id == Kernel::EmptyOwnItemId;
            }
            if (empty)
                return true;
        }
    }
    return false;
}

Core::Expected<void, std::string> PickUpTheFloorItem(const InventoryMoveContext& context, const glm::vec3& actor,
                                                     WalkTarget target, const Terrain::WorldTerrain& terrain,
                                                     float fixedHeight)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    FloorItemGlobals& floor = runtime.items.floor;
    if (floor.fromSpace == 0)
    {
        // 0x56675e..0x5667ac: on the x87, with the target as a signed integer (FILD); with NaN it goes on.
        const auto center = [](std::uint32_t cell)
        { return static_cast<double>(static_cast<std::int32_t>(cell)) * CellSize + static_cast<double>(CellHalf); };
        const double dx = static_cast<double>(actor.x) - center(target.x);
        const double dy = static_cast<double>(actor.y) - center(target.y);
        if (std::sqrt(dx * dx + dy * dy) > ArrivalDistance)
            return {};
        runtime.mouse.updateTimeMax = PickUpMouseUpdateTimeMax;
    }
    if (floor.chosen < 0 || floor.chosen >= FloorItemCount)
        return Core::Unexpected(
            std::format("0x5667c6: el ítem elegido {} está fuera de la tabla 0x77f46c8", floor.chosen));
    Kernel::FloorItemState& item = world.DrawTail().floorItems[static_cast<std::size_t>(floor.chosen)];
    if (item.itemType == ZenItem)
        return RequestThePickUp(context);
    // 0x566e0a..0x566e1f.
    const auto room = HasRoomFor(context.services.items, world.Inventory().cells, item.itemType);
    if (!room.HasValue())
        return Core::Unexpected(room.Error());
    if (room.Value())
        return RequestThePickUp(context);
    // 0x566e23..0x566e42: sprintf(buffer, 375) and 0x555190 with the empty name at 0x77f3bec.
    const std::optional<std::string_view> format = Ui::TextAt(context.services.texts, NoRoomText);
    if (!format)
        return Core::Unexpected(std::format("0x566e2f: falta el texto {} de Text.bmd", NoRoomText));
    if (!context.services.chatLine)
        return Core::Unexpected(std::string("0x566e42: 0x555190 con el aviso 375 sin el chat"));
    if (auto said = context.services.chatLine(Crt::Sprintf(*format), Ui::SystemMessage); !said.HasValue())
        return Core::Unexpected(std::format("0x566e42, 0x555190: {}", said.Error()));
    // 0x566e47..0x566e76.
    if (!terrain.heights || !terrain.attributes)
        return Core::Unexpected(std::string("0x566e64: 0x5f93c0 sin el terreno del mapa"));
    const double ground =
        Terrain::TerrainHeightAt(*terrain.heights, *terrain.attributes, item.position.x, item.position.y, fixedHeight);
    item.position.z = static_cast<float>(ground + NoRoomHeight);
    item.dropSpeed = NoRoomDropSpeed;
    return {};
}

Core::Expected<void, std::string> PickUpTheNearestFloorItem(const InventoryMoveContext& context,
                                                            const Terrain::WorldTerrain& terrain, float fixedHeight)
{
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    auto& items = world.DrawTail().floorItems;
    for (std::size_t index = 0; index < items.size(); ++index)
    {
        const Kernel::FloorItemState& item = items[index];
        if (!item.alive || !item.seen)
            continue;
        // 0x5ac947..0x5ac97b: the 3D distance to the hero's position (+0x10), on the x87.
        const glm::vec3& hero = world.Hero().position;
        const double dx = static_cast<double>(item.position.x) - static_cast<double>(hero.x);
        const double dy = static_cast<double>(item.position.y) - static_cast<double>(hero.y);
        const double dz = static_cast<double>(item.position.z) - static_cast<double>(hero.z);
        // TEST AH, 1: under 300 or NaN.
        if (std::sqrt(dx * dx + dy * dy + dz * dz) >= SpaceDistance)
            continue;
        // 0x5ac996..0x5ac9c2.
        world.Hero().movementType = PickUpMovement;
        runtime.items.floor.chosen = static_cast<std::int32_t>(index);
        runtime.items.floor.fromSpace = 1;
        // With the space bar 0x5650c0 does not read the walk target.
        auto picked = PickUpTheFloorItem(context, item.position, WalkTarget{}, terrain, fixedHeight);
        runtime.items.floor.fromSpace = 0;
        world.Hero().movementType = 0;
        return picked;
    }
    return {};
}
} // namespace Client::Items
