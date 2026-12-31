#include "Kernel/PartyMembers.h"

#include "Core/CStrings.h"
#include "Kernel/ActorState.h"
#include "Kernel/PartySlot.h"
#include "Kernel/WorldState.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace Client::Kernel
{
namespace
{
} // namespace

std::size_t PartyMemberCount(const WorldState& world)
{
    return static_cast<std::size_t>(std::clamp<std::int32_t>(world.Hud().partyCount, 0, PartySlots));
}

std::span<const PartySlot> PartyMembers(const WorldState& world)
{
    return std::span<const PartySlot>(world.Party().slots).first(PartyMemberCount(world));
}

bool IsInTheParty(std::span<const PartySlot> members, const ActorState& actor)
{
    // A name of ten letters ends at +0x1e3 and at the slot's +0xa, both 0 (*inferred*).
    const std::string_view name = Core::UpToNul(actor.name);
    return std::ranges::any_of(members,
                               [name](const PartySlot& slot)
                               {
                                   const std::string_view member = Core::UpToNul(slot.name);
                                   return name.empty() ? member.empty() : member.starts_with(name);
                               });
}

void MatchThePartyMembers(WorldState& world, std::size_t index)
{
    const ActorState& actor = world.Actors()[index];
    const std::string_view name = Core::UpToNul(actor.name);
    for (std::size_t at = 0; at < PartyMemberCount(world); ++at)
    {
        PartySlot& slot = world.Party().slots[at];
        if (slot.actorIndex != PartyMemberNotSearched)
            continue;
        slot.actorFlags = 0;
        if (Core::UpToNul(slot.name) != name)
            continue;
        slot.actorIndex = static_cast<std::int32_t>(index);
        slot.actorFlags = actor.flags78;
        return;
    }
}

void MarkTheMissingMembers(WorldState& world)
{
    const std::string_view hero = Core::UpToNul(world.Hero().name);
    for (std::size_t at = 0; at < PartyMemberCount(world); ++at)
    {
        PartySlot& slot = world.Party().slots[at];
        if (slot.actorIndex >= 0)
            continue;
        slot.actorFlags = 0;
        slot.actorIndex = Core::UpToNul(slot.name) != hero ? PartyMemberNotInView : PartyMemberIsTheHero;
    }
}
} // namespace Client::Kernel
