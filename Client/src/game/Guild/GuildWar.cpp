#include "Guild/GuildWar.h"

#include "Actors/ActorName.h"
#include "Kernel/ActorSearch.h"

#include "Kernel/ActorState.h"
#include "Actors/Emote.h"
#include "Chat/In/ChatReceive.h"
#include "Chat/GameMessages.h"
#include "Guild/GuildPanels.h"
#include "Guild/GuildState.h"
#include "Guild/GuildWindow.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/GuildDirectory.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace Client::Guild
{
namespace
{
// 0x5110d0: the 400 it walks; with 400 it found nobody.
constexpr std::size_t ActorCount = 400;

// +0x1f2 as MOVSX reads it.
std::int16_t GuildIndexOf(const Kernel::ActorState& actor)
{
    return static_cast<std::int16_t>(actor.word1f2);
}
} // namespace

void MarkTheGuilds(Kernel::WorldState& world, std::optional<std::int32_t> rival)
{
    const Kernel::ActorState& hero = world.Hero();
    for (std::size_t index = 0; index < ActorCount; ++index)
    {
        Kernel::ActorState& actor = world.Actors()[index];
        if (!actor.alive)
            continue;
        // The hero is one of the 400: its guild is read again on every pass.
        const std::int16_t heroGuild = GuildIndexOf(hero);
        actor.byte374 = OtherGuild;
        if (heroGuild != Kernel::NoGuildIndex && GuildIndexOf(actor) == heroGuild)
            actor.byte374 = HeroGuild;
        if (rival && static_cast<std::int32_t>(GuildIndexOf(actor)) == *rival)
            actor.byte374 = RivalGuild;
    }
}

void ClearTheWar(Kernel::WorldState& world)
{
    GuildState& guild = world.Runtime().guild;
    guild.warOn = 0;
    guild.rivalIndex = -1;
    guild.rival[0] = '\0';
    MarkTheGuilds(world, std::nullopt);
}
} // namespace Client::Guild
