#include "Skills/AttackSkillReads.h"

#include "Models/LogicalAccess.h"
#include "Actors/CharacterStep.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"

#include <cstddef>
#include <cstdint>

namespace Client::Skills
{
std::int32_t OwnSkillIndex(const Actors::CharacterStepContext& context, std::uint8_t skill)
{
    constexpr std::size_t OwnSkills = 64;
    const Models::LogicalAccess own(context.world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
    for (std::size_t index = 0; index < OwnSkills; ++index)
    {
        if (context.world.OwnCharacter().SkillAt(index) == skill)
            return static_cast<std::int32_t>(index);
    }
    return 0;
}
} // namespace Client::Skills
