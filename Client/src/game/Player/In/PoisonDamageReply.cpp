#include "Player/In/PoisonDamageReply.h"

#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Models/LogicalAccess.h"
#include "Protocol/Player/PoisonDamage.h"

#include <cstdint>

namespace Client::Player::In
{
void ApplyPoisonDamage(const Protocol::Player::PoisonDamage& poison, Kernel::WorldState& world, Crt::CrtRandom& random)
{
    const Models::LogicalAccess access(world.OwnRecordDepth(), random, Models::OwnRecordCloseRandoms);
    std::uint16_t& life = world.OwnCharacter().life;
    life = life >= poison.damage ? static_cast<std::uint16_t>(life - poison.damage) : std::uint16_t{0};
}
} // namespace Client::Player::In
