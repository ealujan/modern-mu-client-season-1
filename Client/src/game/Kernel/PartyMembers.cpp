#include "Kernel/PartyMembers.h"

#include "Kernel/ActorState.h"
#include "Kernel/PartySlot.h"
#include "Kernel/WorldRuntime.h"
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
// A name up to its first 0: ten bytes at +0x1d9 (with +0x1e3 at 0, set by the 0x12 and the F3 03; *inferred*) or the
// slot's eleven, with the 0 at +0xa.
std::string_view NameView(std::span<const std::byte> name)
{
    const auto end = std::ranges::find(name, std::byte{0});
    return {reinterpret_cast<const char*>(name.data()), static_cast<std::size_t>(end - name.begin())};
}
} // namespace

std::size_t PartyMemberCount(const WorldRuntime& runtime)
{
    return static_cast<std::size_t>(std::clamp<std::int32_t>(runtime.hud.partyCount, 0, PartySlots));
}

std::span<const PartySlot> PartyMembers(const WorldRuntime& runtime)
{
    return std::span<const PartySlot>(runtime.party.slots).first(PartyMemberCount(runtime));
}

bool IsInTheParty(std::span<const PartySlot> members, const ActorState& actor)
{
    const std::string_view name = NameView(actor.name);
    return std::ranges::any_of(members,
                               [name](const PartySlot& slot)
                               {
                                   const std::string_view member = NameView(slot.name);
                                   return name.empty() ? member.empty() : member.starts_with(name);
                               });
}

void MatchThePartyMembers(WorldState& world, std::size_t index)
{
    WorldRuntime& runtime = world.Runtime();
    const ActorState& actor = world.Actors()[index];
    const std::string_view name = NameView(actor.name);
    for (std::size_t at = 0; at < PartyMemberCount(runtime); ++at)
    {
        PartySlot& slot = runtime.party.slots[at];
        if (slot.actorIndex != PartyMemberNotSearched)
            continue;
        slot.actorFlags = 0;
        if (NameView(slot.name) != name)
            continue;
        slot.actorIndex = static_cast<std::int32_t>(index);
        slot.actorFlags = actor.flags78;
        return;
    }
}

void MarkTheMissingMembers(WorldState& world)
{
    WorldRuntime& runtime = world.Runtime();
    const std::string_view hero = NameView(world.Hero().name);
    for (std::size_t at = 0; at < PartyMemberCount(runtime); ++at)
    {
        PartySlot& slot = runtime.party.slots[at];
        if (slot.actorIndex >= 0)
            continue;
        slot.actorFlags = 0;
        slot.actorIndex = NameView(slot.name) != hero ? PartyMemberNotInView : PartyMemberIsTheHero;
    }
}
} // namespace Client::Kernel
