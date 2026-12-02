#pragma once

#include "CastleSiege/CastleWindows.h"
#include "Events/EventNpcWindows.h"
#include "GameApi.h"
#include "Guild/GuildPanels.h"
#include "Hud/GameUi.h"
#include "Npc/NpcWindows.h"
#include "Party/GamePartyWindow.h"
#include "PersonalShop/PersonalShopLists.h"
#include "Pets/GamePetWindow.h"
#include "Protocol/Outgoing.h"
#include "Quests/Quests.h"
#include "Social/SocialEvents.h"

#include <functional>

namespace Client::Session
{
class ServerSession;
} // namespace Client::Session

namespace Client::Kernel
{
class WorldState;
struct WorldEntryResources;
} // namespace Client::Kernel

// [0x576352c]'s owners in one session: each module's panel, registered once in the world's table
// (Kernel::RuntimeModules::panelTable), so that every Ui::PanelRegistry over that world reaches them.
namespace Client::Session
{
// What the panels send: the world packets in the clear or in C3, as each writer leaves them, and the same with the
// result the NPC windows return (Session::ServerSession::WorldSender).
struct GamePanelWires
{
    std::function<void(Protocol::Outgoing)> send{};
    Npc::NpcWindowSender sendNpcWindow{};
};

// The session's GameServer.
[[nodiscard]] GAME_API GamePanelWires WiresOf(Session::ServerSession& session);

// The panels over `resources`' world, its rand(), its tables and its notices, with `wires`. They stay registered while
// the set lives.
class GAME_API GamePanelSet
{
public:
    GamePanelSet(const Kernel::WorldEntryResources& resources, GamePanelWires wires);
    GamePanelSet(const GamePanelSet&) = delete;
    GamePanelSet& operator=(const GamePanelSet&) = delete;
    GamePanelSet(GamePanelSet&&) = delete;
    GamePanelSet& operator=(GamePanelSet&&) = delete;
    ~GamePanelSet();

private:
    Kernel::WorldState& m_world;
    Guild::GuildPanels m_guild;
    CastleSiege::CastlePanels m_castle;
    Npc::NpcPanels m_npc;
    PersonalShop::PersonalShopPanels m_personalShops;
    Social::TradePanels m_trade;
    Quests::QuestPanels m_quests;
    Pets::PetPanels m_pets;
    Party::PartyPanels m_party;
    Events::EventNpcPanels m_eventNpcs;
    Hud::HudPanels m_hud;
};
} // namespace Client::Session
