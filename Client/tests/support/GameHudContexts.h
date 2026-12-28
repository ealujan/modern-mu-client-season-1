#pragma once

#include "Audio/SoundId.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ActorState.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Ui/GameHudContext.h"

#include <optional>

namespace Client::Tests
{
// A GameHudContext over the world's own record, its hero's cells, its HUD, Crywolf's sand and the states the tooltips
// read, as the game's draw builds it. Each test sets the rest.
inline Ui::GameHudContext HudContextOf(Kernel::WorldState& world, Crt::CrtRandom& random,
                                       std::optional<Audio::SoundId>& sound, Render::SpriteBatch& sprites,
                                       Render::Frame::ITextDrawer& text)
{
    Kernel::ActorState& hero = world.Hero();
    Session::RuntimeStates& runtime = world.States();
    return Ui::GameHudContext{.world = world,
                              .random = random,
                              .ownRecordDepth = world.OwnRecordDepth(),
                              .cellXDepth = hero.cellXAccesses,
                              .cellYDepth = hero.cellYAccesses,
                              .hud = world.Hud(),
                              .crywolfSandOverlay = world.Crywolf().sandOverlay,
                              .sound = sound,
                              .canvas = sprites.ActiveCanvas(),
                              .measure = text,
                              .tables = &runtime.tables,
                              .taxes = &runtime.castleSiege.taxes,
                              .itemsState = &runtime.items};
}
} // namespace Client::Tests
