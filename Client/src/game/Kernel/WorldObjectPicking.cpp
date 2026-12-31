#include "Kernel/WorldObjectPicking.h"

#include "Kernel/WorldObject.h"
#include "Maps/MapId.h"
#include "Models/ObjectState.h"
#include "Models/RayPicking.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Client::Kernel
{
namespace
{
// 0x59eb9e and 0x59ec56: the dwords 0x3e4ccccd and 0x3fc00000.
constexpr float SeenLight = 0.2f;
constexpr float PickedLight = 1.5f;
constexpr std::int32_t NoObject = -1;

using InViewByEntry = std::array<WorldObject*, WorldObjectRegistrationCount>;

// The object of each active entry, or nullptr if it is not in view: the map's objects walked once for all the entries.
InViewByEntry RegisteredInView(std::span<WorldObject> objects, const WorldObjectRegistrations& registrations)
{
    InViewByEntry inView{};
    for (WorldObject& object : objects)
    {
        if (!object.seen)
            continue;
        for (std::size_t entry = 0; entry < inView.size(); ++entry)
        {
            const WorldObjectRegistration& registration = registrations.entries[entry];
            if (registration.active != 0 && registration.object == object.identity)
                inView[entry] = &object;
        }
    }
    return inView;
}
} // namespace

WorldObject* RegisteredObject(std::span<WorldObject> objects, const WorldObjectRegistrations& registrations,
                              std::int32_t entry)
{
    if (entry < 0 || static_cast<std::size_t>(entry) >= registrations.entries.size())
        return nullptr;
    const WorldObjectIdentity identity = registrations.entries[static_cast<std::size_t>(entry)].object;
    for (WorldObject& object : objects)
    {
        if (object.identity == identity)
            return &object;
    }
    return nullptr;
}

std::int32_t PickTheObject(std::span<WorldObject> objects, const WorldObjectRegistrations& registrations,
                           const glm::vec3& origin, const glm::vec3& end, bool siegeActive, Maps::MapId map)
{
    const InViewByEntry inView = RegisteredInView(objects, registrations);
    // 0x59eb99..0x59ebd7.
    for (WorldObject* object : inView)
    {
        if (object != nullptr && object->state.hiddenMesh == Models::NoHiddenMesh)
            object->light = glm::vec3(SeenLight);
    }
    // 0x59ebd9..0x59ebe9.
    if (siegeActive && map == Maps::CastleSiegeMap)
        return NoObject;
    // 0x59ebeb..0x59ec4a.
    for (std::size_t entry = 0; entry < inView.size(); ++entry)
    {
        WorldObject* object = inView[entry];
        if (object == nullptr || !Models::SegmentHitsBox(origin, end, object->pickBox))
            continue;
        object->light = glm::vec3(PickedLight);
        return static_cast<std::int32_t>(entry);
    }
    return NoObject;
}
} // namespace Client::Kernel
