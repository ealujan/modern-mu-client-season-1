#include "Kernel/BonePoints.h"

#include "Math/OriginalRotation.h"
#include "Kernel/ActorState.h"
#include "Kernel/WorldState.h"
#include "Tables/ModelSlot.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>

namespace Client::Kernel
{
glm::vec3 OwnBonePoint(const ActorState& actor, std::size_t bone, const glm::vec3& offset)
{
    return Math::OriginalBonePoint(actor.bodyPose, bone, offset, actor.scale, actor.position);
}

glm::vec3 PublishedBonePoint(const ActorState& actor, std::size_t bone, const glm::vec3& offset,
                             const WorldState& world)
{
    const auto placement = world.ModelPlacement(Tables::ModelSlot{actor.type});
    return Math::OriginalBonePoint(actor.bodyPose, bone, offset, placement.scale, placement.origin);
}
} // namespace Client::Kernel
