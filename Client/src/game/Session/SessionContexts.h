#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Guild/GuildPanels.h"
#include "Hud/ModuleStates.h"
#include "Session/IWorldEntryPublisher.h"
#include "Session/IWorldTransitionPublisher.h"
#include "Ui/PanelDialog.h"

#include <cstdint>
#include <string>

namespace Client::Session
{
class ServerSession;
}

namespace Client::CastleSiege
{
struct CastleReceiveContext;
} // namespace Client::CastleSiege

namespace Client::Chat
{
struct ChatReceiveContext;
} // namespace Client::Chat

namespace Client::Events::In
{
struct EventPacketContext;
} // namespace Client::Events::In

namespace Client::Guild::In
{
struct GuildReceiveContext;
} // namespace Client::Guild::In

namespace Client::Kernel
{
class WorldState;
struct WorldEntryResources;
} // namespace Client::Kernel

// What today's appliers take from the bag and from the session that applies the packet. The session and the routed
// rows share them until AR4 gives each module its own ports.
namespace Client::Session
{
// The bag with the session's GameServer: 0x42a760's B9 02 on loading map 30; the C1 03 31 of 0x419900 (closing the
// quests) and of 0x657a90 (closing an event NPC), with the 3D of the trade (0x657fe1) and the 3F 07 of another's shop
// (0x5eb17f) that those closings send; and the NPC windows' packets.
[[nodiscard]] Kernel::WorldEntryResources WithTheSession(const Kernel::WorldEntryResources& resources,
                                                         Session::ServerSession& session);

// 0x6d5edc is the slot chosen from the list. The guild's window that the 01 of the Guild Master opens (0x4e345c) sends
// through the session's GameServer.
[[nodiscard]] Chat::ChatReceiveContext ChatContextOf(const Kernel::WorldEntryResources& resources,
                                                     Session::ServerSession& session);

// What the guild's packets send goes through the session's GameServer, also the C1 18 of the war's gesture (0x576a60).
[[nodiscard]] Guild::In::GuildReceiveContext GuildContextOf(const Kernel::WorldEntryResources& resources,
                                                            Session::ServerSession& session);

// The panels' dialog answered by Guild::AnswerThePanelDialog on the world's guild: the castle's hooks take it.
[[nodiscard]] GAME_API Core::Expected<bool, std::string> AnswerThePanelDialog(Kernel::WorldState& world,
                                                                              const Guild::GuildSender& send,
                                                                              Ui::PanelDialogOwner owner,
                                                                              std::uint32_t reason);

// The modules' states that the HUD steps and draws, from the world's.
[[nodiscard]] GAME_API Hud::ModuleStates HudModuleStatesOf(Kernel::WorldState& world);

// What the castle's packets send goes through the session's GameServer.
[[nodiscard]] CastleSiege::CastleReceiveContext CastleContextOf(const Kernel::WorldEntryResources& resources,
                                                                Session::ServerSession& session);

// GetTickCount is the session's clock in ms (Kernel::TickCountMs), 0 without a clock. What the events send goes through
// the session's GameServer.
[[nodiscard]] Events::In::EventPacketContext EventContextOf(const Kernel::WorldEntryResources& resources,
                                                            Session::ServerSession& session);

// The 0x3d of a reply, and what a map change asks for, go to the session that applies it.
class SessionPublisher final : public Session::IWorldEntryPublisher, public Session::IWorldTransitionPublisher
{
public:
    explicit SessionPublisher(Session::ServerSession& session);

    void PublishWorldEntry() override;
    void ConfirmTeleport() override;
    void RequestCrywolfState() override;

private:
    Session::ServerSession& m_session;
};
} // namespace Client::Session
