#include "Party/PartyActors.h"

#include "Kernel/CharacterClass.h"
#include "Math/X87.h"
#include "Models/LogicalAccess.h"
#include "Kernel/ActorState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Social/SocialState.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Tables/PlayerModels.h"
#include "Kernel/PartySlot.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace Client::Party
{
namespace
{
// A slot's +0x1c: −1 not in the viewport, −2 not searched and −3 the published hero.
constexpr std::int32_t NotInView = -1;
constexpr std::int32_t NotSearched = -2;
constexpr std::int32_t TheHero = -3;
// 0x59e3cb: the players' type; 0x59e3d7: +0x88 at 1.
constexpr std::uint16_t PlayerType = Tables::PlayerSkeletonModel;
constexpr std::uint8_t PlayerKind = 1;
// 0x59e4fa..0x59e500: 400 registros de 0x438.
constexpr std::size_t SearchedActors = 400;

// 0x5e417f..0x5e4197: the list's x (the width minus 50, 0x6b86b0) and its first row (5); 0x6b8870, the row.
constexpr double ListFromTheRight = 50.0;
constexpr float ListTop = 5.0f;
constexpr double RowHeight = 19.0;
// 0x5e446d (0x6b86b8) and 0x5e4481 (0x6b86b0): the mouse from x − 3 to x + 50.
constexpr double HoverLeft = 3.0;
constexpr double HoverRight = 50.0;
// 0x5e444b..0x5e4462: the skills that choose from the list.
constexpr std::array<std::uint8_t, 5> ListSkills{0x1a, 0x1b, 0x1c, 0x0f, 0x10};
// 0x6c8e30.
constexpr std::size_t ChosenTarget = 2;

using Math::F32;

// A name up to its first 0: ten bytes at +0x1d9 (with +0x1e3 at 0, set by the 0x12 and the F3 03; *inferred*) or the
// slot's eleven, with the 0 at +0xa.
std::string_view NameView(std::span<const std::byte> name)
{
    const auto end = std::ranges::find(name, std::byte{0});
    return {reinterpret_cast<const char*>(name.data()), static_cast<std::size_t>(end - name.begin())};
}

// 0x78aba48. More than five never arrives: the 42 that brings them is discarded (0x4d67e0, Q-C960); negative, the
// loops do not run.
std::size_t Members(const Kernel::WorldRuntime& runtime)
{
    return static_cast<std::size_t>(std::clamp<std::int32_t>(runtime.hud.partyCount, 0, Kernel::PartySlots));
}
} // namespace

std::span<const Kernel::PartySlot> PartyMembers(const Kernel::WorldRuntime& runtime)
{
    return std::span<const Kernel::PartySlot>(runtime.social.party.slots).first(Members(runtime));
}

bool IsInTheParty(const Kernel::WorldState& world, const Kernel::ActorState& actor)
{
    return IsInTheParty(PartyMembers(world.Runtime()), actor);
}

bool IsInTheParty(std::span<const Kernel::PartySlot> members, const Kernel::ActorState& actor)
{
    const std::string_view name = NameView(actor.name);
    return std::ranges::any_of(members,
                               [name](const Kernel::PartySlot& slot)
                               {
                                   const std::string_view member = NameView(slot.name);
                                   return name.empty() ? member.empty() : member.starts_with(name);
                               });
}

void MatchThePartyMembers(Kernel::WorldState& world, std::size_t index)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    const Kernel::ActorState& actor = world.Actors()[index];
    const std::string_view name = NameView(actor.name);
    for (std::size_t at = 0; at < Members(runtime); ++at)
    {
        Kernel::PartySlot& slot = runtime.social.party.slots[at];
        if (slot.actorIndex != NotSearched)
            continue;
        slot.actorFlags = 0;
        if (NameView(slot.name) != name)
            continue;
        slot.actorIndex = static_cast<std::int32_t>(index);
        slot.actorFlags = actor.flags78;
        return;
    }
}

void MarkTheMissingMembers(Kernel::WorldState& world)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    const std::string_view hero = NameView(world.Hero().name);
    for (std::size_t at = 0; at < Members(runtime); ++at)
    {
        Kernel::PartySlot& slot = runtime.social.party.slots[at];
        if (slot.actorIndex >= 0)
            continue;
        slot.actorFlags = 0;
        slot.actorIndex = NameView(slot.name) != hero ? NotInView : TheHero;
    }
}

void FindThePartyInTheViewport(Kernel::WorldState& world)
{
    const auto actors = world.Actors();
    for (std::size_t index = 0; index < SearchedActors; ++index)
    {
        const Kernel::ActorState& actor = actors[index];
        if (actor.type != PlayerType || actor.byte88 != PlayerKind || !actor.alive || !actor.seen ||
            !(actor.alpha > 0.0f) || actor.dying != 0)
            continue;
        // 0x59e420: with the party empty, the slots' loop does not run.
        MatchThePartyMembers(world, index);
    }
    MarkTheMissingMembers(world);
}

bool PickFromThePartyList(const PartyListPick& context, Ui::PanelRegistry& panels)
{
    if (panels.IsOpen(Ui::PartyPanel))
        return false;
    Kernel::WorldState& world = context.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    const std::int32_t width = panels.WorldWidth();
    const Kernel::ActorState& hero = world.Hero();
    const Kernel::CharacterClass heroClass = Kernel::BaseClassOf(hero.characterClass);
    const float left = F32(static_cast<double>(width) - ListFromTheRight);
    const auto mouseX = static_cast<double>(context.mouse.x);
    const auto mouseY = static_cast<double>(context.mouse.y);
    float top = ListTop;
    bool picked = false;
    for (std::size_t at = 0; at < Members(runtime); ++at)
    {
        Kernel::PartySlot& slot = runtime.social.party.slots[at];
        if (slot.actorIndex < 0)
        {
            if (slot.actorIndex == NotInView)
                top = F32(static_cast<double>(top) + RowHeight);
            slot.actorIndex = NotSearched;
            continue;
        }
        // 0x5e417f: the Dark Wizard and the Elf.
        if (heroClass == Kernel::CharacterClass::Elf || heroClass == Kernel::CharacterClass::DarkWizard)
        {
            std::uint8_t skill = 0;
            {
                // 0x5e41d7..0x5e4448: the own record opened to read the skill byte of +0x425's slot.
                const Models::LogicalAccess own(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
                skill = Kernel::OwnSkillByte(world.OwnCharacter(), hero.skillIndex);
            }
            const auto x = static_cast<double>(left);
            const auto y = static_cast<double>(top);
            if (std::ranges::find(ListSkills, skill) != ListSkills.end() && x - HoverLeft <= mouseX &&
                mouseX <= x + HoverRight && y <= mouseY && mouseY <= y + RowHeight)
            {
                picked = true;
                context.targets[ChosenTarget] = slot.actorIndex;
            }
        }
        top = F32(static_cast<double>(top) + RowHeight);
        slot.actorIndex = NotSearched;
    }
    return picked;
}
} // namespace Client::Party
