#include "Session/GamePanelSet.h"

#include "CastleSiege/CastleReceiveContext.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Guild/GuildPanels.h"
#include "Items/InventoryMoves.h"
#include "Kernel/WorldEntryResources.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Models/Cloth.h"
#include "Npc/NpcWindows.h"
#include "Protocol/Outgoing.h"
#include "Session/ServerSession.h"
#include "Session/SessionContexts.h"
#include "Ui/PanelRegistry.h"

#include <initializer_list>
#include <utility>

namespace Client::Session
{
GamePanelWires WiresOf(Session::ServerSession& session)
{
    return GamePanelWires{.send = [&session](Protocol::Outgoing packet)
                          { static_cast<void>(session.WorldSender().Send(std::move(packet))); },
                          .sendNpcWindow = [&session](Protocol::Outgoing packet)
                          { return session.WorldSender().Send(std::move(packet)); }};
}

GamePanelSet::GamePanelSet(const Kernel::WorldEntryResources& resources, GamePanelWires wires)
    : m_world(resources.world),
      m_guild(resources.world, resources.world.States().guild, resources.world.States().castleSiege.data,
              resources.world.States().chat, wires.send),
      m_castle(resources.world,
               CastleSiege::CastleStates{.castle = resources.world.States().castleSiege,
                                         .chat = resources.world.States().chat},
               resources.cloth.random, wires.send, &AnswerThePanelDialog, resources.textMeasure, resources.texts,
               resources.screen),
      m_npc(resources.world,
            Npc::NpcWindowStates{.npc = resources.world.States().npcWindows,
                                 .items = resources.world.States().items,
                                 .chaosMix = resources.world.States().chaosMix,
                                 .taxes = resources.world.States().castleSiege.taxes},
            resources.cloth.random, Items::InventoryServicesOf(resources), std::move(wires.sendNpcWindow)),
      m_personalShops(resources.world, resources.cloth.random, wires.send),
      m_trade(resources.world, resources.cloth.random, wires.send),
      m_quests(resources.world, resources.world.States().quest, resources.world.States().tables, resources.cloth.random,
               resources.texts, wires.send),
      m_pets(resources.world.States().petWindow, wires.send),
      m_party(resources.world, wires.send, &resources.world.States().partyWindow),
      m_eventNpcs(resources.world.States().events, resources.world.GameUi().npcLayouts, wires.send),
      m_hud(resources.world, HudModuleStatesOf(resources.world), resources.cloth.random, resources.items,
            resources.itemSetTables)
{
    Ui::PanelTable& table = m_world.PanelTable();
    table.Register(Guild::GuildPanels::Ids, m_guild);
    table.Register(CastleSiege::CastlePanels::Ids, m_castle);
    table.Register(Npc::NpcPanels::Ids, m_npc);
    table.Register(PersonalShop::PersonalShopPanels::Ids, m_personalShops);
    table.Register(Social::TradePanels::Ids, m_trade);
    table.Register(Quests::QuestPanels::Ids, m_quests);
    table.Register(Pets::PetPanels::Ids, m_pets);
    table.Register(Party::PartyPanels::Ids, m_party);
    table.Register(Events::EventNpcPanels::Ids, m_eventNpcs);
    table.Register(Hud::HudPanels::Ids, m_hud);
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

GamePanelSet::~GamePanelSet()
{
    Ui::PanelTable& table = m_world.PanelTable();
    if (table.Dialog() == &m_guild)
        table.RegisterTheDialog(nullptr);
    for (const Ui::IPanel* panel :
         std::initializer_list<const Ui::IPanel*>{&m_guild, &m_castle, &m_npc, &m_personalShops, &m_trade, &m_quests,
                                                  &m_pets, &m_party, &m_eventNpcs, &m_hud})
        table.Unregister(*panel);
}
} // namespace Client::Session
