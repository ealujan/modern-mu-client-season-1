#include "Items/GameFloorItemDrawing.h"

#include "Core/Expected.h"
#include "Maps/MapId.h"
#include "Math/X87.h"
#include "Math/OriginalRotation.h"
#include "Math/HalfLifeMath.h"
#include "Math/OriginalRetainedMath.h"
#include "Models/Skinning.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/ItemDrawing.h"
#include "Actors/Drawing/PosePublishing.h"
#include "Kernel/PoseBuffer.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/ItemState.h"
#include "Items/FloorItemDrawContext.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Tables/ModelSlot.h"
#include "Terrain/SphereFrustum.h"
#include "Terrain/TerrainLighting.h"
#include "Tables/PlayerModels.h"
#include "Tables/ItemCode.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>

namespace Client::Items
{
namespace
{
namespace ItemModels = Tables::ItemModels;
using Tables::FirstModelOf;
using Tables::ItemGroup;

constexpr Tables::ModelSlot FirstArmor = FirstModelOf(ItemGroup::Helms);
constexpr Tables::ModelSlot EndArmor = FirstModelOf(ItemGroup::Wings);
constexpr Tables::ModelSlot Money = Tables::ItemModels::Zen;
constexpr Tables::ModelSlot Player = Tables::PlayerSkeletonModel;
constexpr float VisibleAlpha = 0.01f;
using Math::F32;
std::uint8_t Level(const Kernel::FloorItemState& item)
{
    return Kernel::LevelOf(item.value);
}
std::uint16_t Model(const Kernel::FloorItemState& item)
{
    const bool heart = Tables::ModelSlot{item.type} == ItemModels::Heart;
    if (heart && Level(item) == 0)
        return Tables::Word(ItemModels::Event02);
    if (heart && Level(item) == 2)
        return Tables::Word(ItemModels::Event03);
    return static_cast<std::uint16_t>(item.type);
}
Actors::Drawing::DrawnObject Object(const Kernel::FloorItemState& item, const FloorItemDrawContext& context)
{
    Actors::Drawing::DrawnObject object;
    object.model = Model(item);
    object.animation = item.animation;
    object.transform = {.position = item.position, .angles = item.angles, .scale = item.scale};
    object.state = item.objectState;
    object.alpha = item.alpha;
    object.vertexLight = item.vertexLight;
    // 0x608cad and 0x608d70: 0x60cf70 with +0x99 at 1, without the skin and hair meshes.
    object.hidesSkin = true;
    const auto terrain =
        context.lighting ? Terrain::LightAt(*context.lighting, item.position.x, item.position.y) : glm::vec3{};
    for (int component = 0; component < 3; ++component)
        object.color[component] = F32(static_cast<double>(terrain[component]) + item.light[component]);
    return object;
}
Core::Expected<void, std::string> Pose(Kernel::PoseBuffer& local, const Kernel::FloorItemState& item,
                                       const FloorItemDrawContext& context, Actors::Drawing::DrawnObject object)
{
    if (Tables::ModelSlot{item.type} >= FirstArmor && Tables::ModelSlot{item.type} < EndArmor)
        object.model = Tables::Word(Player);
    object.transform.lockedRootHeight = BodyPartRootHeight(Tables::ModelSlot{item.type});
    if (context.onSkin || !context.onPose)
        object.alpha = 0;
    // 0x4eb874: the record of a model nobody loads has no bones, and 0x4eb860 leaves without posing.
    if (!context.models.Find(Models::ModelId{object.model}))
        return {};
    if (!context.models.SkeletonOf(Models::ModelId{object.model}))
        return Core::Unexpected(std::format("0x608a98: faltan modelo o pose del ítem {:#x}", object.model));
    if (context.onPose)
        return context.onPose(object);
    return Actors::Drawing::PublishFloorPose(local, context.models, object);
}
Core::Expected<void, std::string> RenderItem(Kernel::PoseBuffer& local, Kernel::FloorItemState& item,
                                             const FloorItemDrawContext& context, Actors::Drawing::DrawnObject object,
                                             std::span<const Models::SkinnedMesh> meshes)
{
    auto resources = context.itemContext ? *context.itemContext : Actors::Drawing::ItemDrawContext{};
    auto special = resources.special ? *resources.special : Actors::Drawing::ItemSpecialDrawContext{};
    special.worldClock = context.worldClock;
    special.objectFlags = std::bit_cast<std::uint32_t>(item.effectCounter);
    special.objectLight = &item.light;
    special.publishedObject = &object;
    resources.special = &special;
    resources.map = context.map;
    resources.ownerContext = &item;
    if (!context.onPose)
        resources.poseBones = [&local]() -> std::span<const Math::BoneTransform> { return local.bones; };
    const auto result = Actors::Drawing::DrawItemFromMeshes(
        context.batch, context.models, object, context.frameClock, meshes,
        Tables::ModelSlot{item.type} == Money ? 0 : Level(item), item.excellent, item.ancient, resources);
    item.objectState = object.state;
    item.alpha = object.alpha;
    return result;
}
Core::Expected<void, std::string> Body(Kernel::PoseBuffer& local, Kernel::FloorItemState& item,
                                       const FloorItemDrawContext& context, Actors::Drawing::DrawnObject object)
{
    if (!(item.alpha > VisibleAlpha))
        return {};
    // 0x60cf70 → 0x4ebc80: the picking box (+0x13c) from this body's position, which in the last one (the item's, after
    // the water) is the one 0x59e2e0 reads.
    item.pickBox = {item.position + item.boundingMin, item.position + item.boundingMax};
    // 0x60cfc8: the record of a model nobody loads is empty, and 0x60cf70 draws nothing with it.
    if (!context.models.Find(Models::ModelId{object.model}))
        return {};
    const bool separateSkin = (Tables::ModelSlot{item.type} >= FirstArmor && Tables::ModelSlot{item.type} < EndArmor) ||
                              Tables::ModelSlot{item.type} == Money || context.map == Maps::IcarusMap ||
                              (context.map >= Maps::FirstKalimaMap && context.map <= Maps::LastKalimaMap) ||
                              context.map == Maps::SeventhKalimaMap;
    if (separateSkin && context.onPose && !context.onSkin)
        return Core::Unexpected(std::string("0x60d186: falta el skin separado de la pose del piso"));
    if (context.onSkin)
    {
        if (auto result = context.onSkin(object); !result.HasValue())
            return result;
    }
    else if (!context.onPose)
    {
        if (auto result = Actors::Drawing::TransformPose(local, context.models, object); !result.HasValue())
            return result;
    }
    if (context.onPose && !context.posedMeshes)
        return Core::Unexpected(std::string("0x4ebc80: falta el scratch retenido del piso"));
    const auto meshes = context.onPose ? context.posedMeshes() : std::span<const Models::SkinnedMesh>(local.meshes);
    return RenderItem(local, item, context, object, meshes);
}

Core::Expected<void, std::string> Project(Kernel::FloorItemState& item, const FloorItemDrawContext& context)
{
    if (!context.project)
        return Core::Unexpected(std::string("0x608da5: falta la proyección del ítem del piso"));
    auto point = item.position;
    constexpr float NameHeight = 30;
    point.z = F32(static_cast<double>(point.z) + NameHeight);
    const auto projected = context.project(point);
    if (!projected.HasValue())
        return Core::Unexpected(projected.Error());
    item.screenX = std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(projected.Value().x));
    item.screenY = std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(projected.Value().y));
    return {};
}
Core::Expected<void, std::string> Coins(Kernel::PoseBuffer& local, Kernel::FloorItemState& item,
                                        const FloorItemDrawContext& context, const Actors::Drawing::DrawnObject& object,
                                        std::size_t slot)
{
    if (Tables::ModelSlot{item.type} != Money)
        return {};
    constexpr std::size_t TableSize = 100;
    if (context.randomTable.size() < TableSize)
        return Core::Unexpected(std::string("0x608bf5: falta la tabla global de cien valores de monedas"));
    const auto position = item.position;
    const auto count =
        std::clamp(item.value >= 0 ? static_cast<int>(std::sqrt(static_cast<double>(item.value))) / 2 : 0, 3, 80);
    for (int coin = 1; coin < count; ++coin)
    {
        constexpr std::size_t Start = 1;
        constexpr std::size_t Stride = 20;
        const auto rotationIndex = (Start + Stride * slot + static_cast<std::size_t>(coin - 1)) % TableSize;
        const auto radiusIndex = (slot + static_cast<std::size_t>(coin)) % TableSize;
        const glm::vec3 angles{0, 0, static_cast<float>(context.randomTable[rotationIndex] % 360)};
        const glm::vec3 offset{static_cast<float>(context.randomTable[radiusIndex] % (count + 20)), 0, 0};
        const auto rotated = Math::OriginalVectorRotate(offset, Math::OriginalAngleMatrix(angles));
        auto coinObject = object;
        for (int component = 0; component < 3; ++component)
            coinObject.transform.position[component] =
                F32(static_cast<double>(rotated[component]) + position[component]);
        item.position = coinObject.transform.position;
        if (auto result = Body(local, item, context, coinObject); !result.HasValue())
            return result;
    }
    item.position = position;
    return {};
}
Core::Expected<void, std::string> Water(Actors::Drawing::DrawnObject& object, const FloorItemDrawContext& context,
                                        std::size_t slot)
{
    if (context.map == Maps::IcarusMap)
    {
        constexpr float Frequency = 0.002f;
        constexpr float Amplitude = 10;
        constexpr std::size_t SlotPhase = 0x4d5;
        const auto wave = Math::Detail::SineProductPC53(
            (static_cast<double>(slot * SlotPhase) + context.worldClock) * Frequency, Amplitude);
        if (!wave)
            return Core::Unexpected(std::string("0x608d05: fase acuática fuera del perfil portable"));
        object.transform.position.z = F32(*wave + object.transform.position.z);
        return {};
    }
    if ((context.map < Maps::FirstKalimaMap || context.map > Maps::LastKalimaMap) &&
        context.map != Maps::SeventhKalimaMap)
        return {};
    if (!context.waterHeight)
        return Core::Unexpected(std::string("0x608d29: falta la altura de agua Kalima"));
    const auto height = context.waterHeight(object.transform.position.x, object.transform.position.y);
    if (!height.HasValue())
        return Core::Unexpected(height.Error());
    constexpr float FloatingHeight = 180;
    object.transform.position.z = F32(static_cast<double>(height.Value()) + FloatingHeight);
    return {};
}
} // namespace

float BodyPartRootHeight(Tables::ModelSlot model)
{
    if (model < FirstArmor || model >= EndArmor)
        return 0;
    if (model < FirstModelOf(ItemGroup::Armors))
        return -160;
    if (model < FirstModelOf(ItemGroup::Pants))
        return -100;
    if (model < FirstModelOf(ItemGroup::Gloves))
        return -50;
    if (model < FirstModelOf(ItemGroup::Boots))
        return -70;
    return 0;
}

Core::Expected<void, std::string> DrawFloorItemDrawing(std::span<Kernel::FloorItemState> items,
                                                       const FloorItemDrawContext& context)
{
    Kernel::PoseBuffer local;
    constexpr float Radius = 400;
    for (std::size_t slot = 0; slot < items.size(); ++slot)
    {
        auto& item = items[slot];
        if (!item.alive)
            continue;
        item.seen = Terrain::SphereVisible(context.frustum, item.position, Radius);
        if (!item.seen)
            continue;
        auto object = Object(item, context);
        if (auto result = Pose(local, item, context, object); !result.HasValue())
            return result;
        if (auto result = Coins(local, item, context, object, slot); !result.HasValue())
            return result;
        const auto position = item.position;
        if (auto result = Water(object, context, slot); !result.HasValue())
            return result;
        item.position = object.transform.position;
        if (auto result = Body(local, item, context, object); !result.HasValue())
            return result;
        item.position = position;
        if (auto result = Project(item, context); !result.HasValue())
            return result;
    }
    return {};
}
} // namespace Client::Items
