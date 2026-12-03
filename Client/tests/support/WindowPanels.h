#pragma once

#include "CastleSiege/In/CastleSiegeReceive.h"
#include "CastleSiege/CastleReceiveContext.h"
#include "CastleSiege/CastleWindows.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Events/EventNpcWindows.h"
#include "Guild/GuildPanels.h"
#include "Hud/GameUi.h"
#include "Items/InventoryMoves.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindows.h"
#include "Party/GamePartyWindow.h"
#include "Pets/GamePetWindow.h"
#include "Protocol/Outgoing.h"
#include "Quests/Quests.h"
#include "Session/SessionContexts.h"
#include "Ui/PanelRegistry.h"
#include "support/NpcStates.h"

#include <functional>
#include <initializer_list>

namespace Client::Tests
{
// What draws the HUD's windows (0x5f7440 and 0x6579e0) over `world` while it lives: each module's panel, registered
// for the windows it draws and the guild's as the panels' dialog, as Session::GamePanelSet registers them, but not as
// the owners of their ids, and without the session's wires or tables.
class WindowPanels
{
public:
    WindowPanels(Kernel::WorldState& world, Crt::CrtRandom& random)
        : m_world(world), m_party(world, std::function<void(Protocol::Outgoing)>{}),
          m_hud(world, Session::HudModuleStatesOf(world), random, nullptr, nullptr),
          m_npc(world, NpcStatesOf(world), random, Items::InventoryServices{}, Npc::NpcWindowSender{}),
          m_castle(world,
                   CastleSiege::CastleStates{.castle = world.Runtime().castleSiege, .chat = world.Runtime().chat},
                   random, CastleSiege::CastleSender{}, nullptr, nullptr, nullptr, std::function<Core::PixelSize()>{}),
          m_eventNpcs(world.Runtime().events, world.Runtime().tables, std::function<void(Protocol::Outgoing)>{}),
          m_quests(world, world.Runtime().quest, world.Runtime().tables, random, nullptr,
                   std::function<void(Protocol::Outgoing)>{}),
          m_pets(world.Runtime().petWindow, std::function<void(Protocol::Outgoing)>{}),
          m_guild(world, world.Runtime().guild, world.Runtime().castleSiege.data, world.Runtime().chat,
                  Guild::GuildSender{})
    {
        Ui::PanelTable& table = m_world.PanelTable();
        table.RegisterTheWindows(Party::PartyPanels::Windows, m_party);
        table.RegisterTheWindows(Hud::HudPanels::Windows, m_hud);
        table.RegisterTheWindows(Npc::NpcPanels::Windows, m_npc);
        table.RegisterTheWindows(CastleSiege::CastlePanels::Windows, m_castle);
        table.RegisterTheWindows(Events::EventNpcPanels::Windows, m_eventNpcs);
        table.RegisterTheWindows(Quests::QuestPanels::Windows, m_quests);
        table.RegisterTheWindows(Pets::PetPanels::Windows, m_pets);
        table.RegisterTheWindows(Guild::GuildPanels::Windows, m_guild);
        table.RegisterTheDialog(&m_guild);
    }
    WindowPanels(const WindowPanels&) = delete;
    WindowPanels& operator=(const WindowPanels&) = delete;
    WindowPanels(WindowPanels&&) = delete;
    WindowPanels& operator=(WindowPanels&&) = delete;
    ~WindowPanels()
    {
        Ui::PanelTable& table = m_world.PanelTable();
        if (table.Dialog() == &m_guild)
            table.RegisterTheDialog(nullptr);
        for (const Ui::IPanel* panel : std::initializer_list<const Ui::IPanel*>{
                 &m_party, &m_hud, &m_npc, &m_castle, &m_eventNpcs, &m_quests, &m_pets, &m_guild})
            table.Unregister(*panel);
    }

private:
    Kernel::WorldState& m_world;
    Party::PartyPanels m_party;
    Hud::HudPanels m_hud;
    Npc::NpcPanels m_npc;
    CastleSiege::CastlePanels m_castle;
    Events::EventNpcPanels m_eventNpcs;
    Quests::QuestPanels m_quests;
    Pets::PetPanels m_pets;
    Guild::GuildPanels m_guild;
};
} // namespace Client::Tests
