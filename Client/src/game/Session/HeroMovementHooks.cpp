#include "Session/HeroMovementHooks.h"

#include "Render/ReferenceScreen.h"
#include "Core/Expected.h"
#include "Events/Crywolf/CameraTour.h"
#include "Events/EventChipWindow.h"
#include "Combat/Attackable.h"
#include "Hero/HeroAttack.h"
#include "Session/RuntimeStates.h"
#include "Tables/TablesState.h"
#include "Ui/OldWindowRuntime.h"
#include "Items/InventoryMoves.h"
#include "Kernel/ActorState.h"
#include "Kernel/WorldState.h"
#include "Render/ScreenLayout.h"
#include "Movement/GameMovement.h"
#include "Npc/NpcTalk.h"
#include "Skills/HeroSkills.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"

#include <cstdint>
#include <string>
#include <utility>

namespace Client::Session
{
namespace
{
// What 0x5650c0 needs from MoveHero (0x59b2d2 and 0x59d670): the player's skeleton goes apart, and the base models stay
// for the actions of transformed heroes.
Hero::HeroArrivalContext ArrivalContextOf(const Movement::HeroMovementContext& context)
{
    return Hero::HeroArrivalContext{.combat = {.world = context.world,
                                               .monsterSkills = context.world.States().tables.monsterSkills,
                                               .random = context.random,
                                               .playerSkeleton = context.playerSkeleton,
                                               .models = context.models,
                                               .items = context.items,
                                               .terrain = context.terrain,
                                               .dynamicLighting = context.dynamicLighting,
                                               .faunaModels = context.faunaModels},
                                    .movement = context.movement,
                                    .itemsState = context.world.States().items,
                                    .guild = context.world.States().guild,
                                    .sendWalk = context.sendWalk,
                                    .sendAttack = context.sendAttack,
                                    .sendAction = context.sendAction,
                                    .skills = context.skills,
                                    .tickCount = [ticks = context.input.ticksMs] { return ticks; },
                                    .inventory = context.inventory,
                                    .worldTime = context.input.worldTime,
                                    .controlDown = context.input.controlDown,
                                    .sendSkill = context.sendSkill};
}
} // namespace

bool HeroMovementHooks::CameraTourRunning(const Kernel::WorldState& world) const
{
    return Events::Crywolf::CameraTourRunning(world.CameraTour());
}

Ui::OldWindowGlobals HeroMovementHooks::OldWindowGlobalsOf(Kernel::WorldState& world) const
{
    return Ui::OldWindowGlobalsOf(world);
}

std::int32_t HeroMovementHooks::WorldWidth(const Movement::HeroMovementContext& context) const
{
    Ui::PanelRegistry panels(context.world, context.random);
    const std::int32_t width = panels.WorldWidth();
    // ADR 0031: an anchored world keeps the whole width under the windows, so the hero stays at its middle.
    if (Render::ScreenLayout::For(context.screen).Kind() == Render::LayoutKind::Anchored)
        return Render::ReferenceWidth;
    return width;
}

bool HeroMovementHooks::IsPanelOpen(const Movement::HeroMovementContext& context, Ui::PanelId panel) const
{
    Ui::PanelRegistry panels(context.world, context.random);
    return panels.IsOpen(panel);
}

Core::Expected<void, std::string> HeroMovementHooks::ClosePanel(const Movement::HeroMovementContext& context,
                                                                Ui::PanelId panel) const
{
    // 0x56b3d2, 0x56b41e and 0x56b48a: the warehouse, the chaos box and the NPC shop close through 0x657ab0, which
    // empties their grids and sends their packet.
    Ui::PanelRegistry panels(context.world, context.random);
    if (auto closed = panels.Close(panel); !closed.HasValue())
        return Core::Unexpected(std::move(closed).Error());
    return {};
}

void HeroMovementHooks::CloseTheSerialEntry(Kernel::WorldState& world) const
{
    if (world.Panels().field78abb00 == Events::SerialNumberWindow)
        Events::CloseTheSerialEntry(world);
}

Core::Expected<bool, std::string> HeroMovementHooks::IsAttackable(const Kernel::WorldState& world,
                                                                  bool controlDown) const
{
    return Combat::IsAttackable(world, world.States().guild, controlDown);
}

Core::Expected<void, std::string> HeroMovementHooks::TalkToTheNpc(Kernel::ActorState& hero,
                                                                  const Movement::HeroMovementContext& context) const
{
    return Npc::TalkToTheNpc(hero, context, context.world.States().chat, context.world.States().quest);
}

Core::Expected<void, std::string>
HeroMovementHooks::InteractOnArrival(Kernel::ActorState& hero, const Movement::HeroMovementContext& context) const
{
    return Hero::InteractOnArrival(hero, ArrivalContextOf(context));
}

Core::Expected<void, std::string> HeroMovementHooks::UseTheHeroSkill(Kernel::ActorState& hero,
                                                                     const Movement::HeroMovementContext& context) const
{
    return Skills::UseTheHeroSkill(
        hero, Skills::HeroSkillContext{.world = context.world,
                                       .movement = context.movement,
                                       .itemsState = context.world.States().items,
                                       .guild = context.world.States().guild,
                                       .monsterSkills = context.world.States().tables.monsterSkills,
                                       .random = context.random,
                                       .skills = context.skills,
                                       .playerSkeleton = context.playerSkeleton,
                                       .items = context.items,
                                       .models = context.models,
                                       .tickCount = [ticks = context.input.ticksMs] { return ticks; },
                                       .inventory = context.inventory,
                                       .worldTime = context.input.worldTime,
                                       .controlDown = context.input.controlDown,
                                       .pickTerrainPoint = context.pickTerrainPoint,
                                       .send = context.sendSkill,
                                       .playerKey = context.playerKey,
                                       .terrain = context.terrain,
                                       .dynamicLighting = context.dynamicLighting,
                                       .faunaModels = context.faunaModels});
}
} // namespace Client::Session
