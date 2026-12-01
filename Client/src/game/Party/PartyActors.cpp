#include "Party/PartyActors.h"

#include "Kernel/CharacterClass.h"
#include "Math/X87.h"
#include "Models/LogicalAccess.h"
#include "Kernel/ActorState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Tables/PlayerModels.h"
#include "Kernel/PartySlot.h"
#include "Kernel/PartyMembers.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Client::Party
{
namespace
{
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
} // namespace

bool IsInTheParty(const Kernel::WorldState& world, const Kernel::ActorState& actor)
{
    return Kernel::IsInTheParty(Kernel::PartyMembers(world.Runtime()), actor);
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
        Kernel::MatchThePartyMembers(world, index);
    }
    Kernel::MarkTheMissingMembers(world);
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
    for (std::size_t at = 0; at < Kernel::PartyMemberCount(runtime); ++at)
    {
        Kernel::PartySlot& slot = runtime.party.slots[at];
        if (slot.actorIndex < 0)
        {
            if (slot.actorIndex == Kernel::PartyMemberNotInView)
                top = F32(static_cast<double>(top) + RowHeight);
            slot.actorIndex = Kernel::PartyMemberNotSearched;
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
        slot.actorIndex = Kernel::PartyMemberNotSearched;
    }
    return picked;
}
} // namespace Client::Party
