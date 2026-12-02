#include "Session/Route.h"

#include "Protocol/Outgoing.h"
#include "Actors/ActionSend.h"
#include "Combat/ActorCombat.h"
#include "CastleSiege/CastleSiegeReceive.h"
#include "Chat/ChatReceive.h"
#include "Guild/GuildReceive.h"
#include "Movement/Out/MovementRequests.h"
#include "Social/SocialEvents.h"
#include "Session/ServerSession.h"
#include "Session/SessionContexts.h"
#include "Kernel/WorldEntryResources.h"

#include <cstdint>
#include <utility>

namespace Client::Session::Detail
{
Chat::ChatReceiveContext RoutedPart<const Chat::ChatReceiveContext&>::Of(const Kernel::WorldEntryResources& world,
                                                                         Session::ServerSession& session)
{
    return ChatContextOf(world, session);
}

Guild::GuildReceiveContext RoutedPart<const Guild::GuildReceiveContext&>::Of(const Kernel::WorldEntryResources& world,
                                                                             Session::ServerSession& session)
{
    return GuildContextOf(world, session);
}

CastleSiege::CastleReceiveContext
RoutedPart<const CastleSiege::CastleReceiveContext&>::Of(const Kernel::WorldEntryResources& world,
                                                         Session::ServerSession& session)
{
    return CastleContextOf(world, session);
}

Combat::ActorCombatContext RoutedPart<const Combat::ActorCombatContext&>::Of(const Kernel::WorldEntryResources& world,
                                                                             Session::ServerSession&)
{
    return Combat::CombatContextOf(world);
}

Actors::ActionSender RoutedPart<const Actors::ActionSender&>::Of(const Kernel::WorldEntryResources&,
                                                                 Session::ServerSession& session)
{
    return [&session](std::uint8_t direction, std::uint8_t action)
    { Movement::Out::SendAction(session.WorldSender(), direction, action); };
}

Social::GamePacketSender RoutedPart<const Social::GamePacketSender&>::Of(const Kernel::WorldEntryResources&,
                                                                         Session::ServerSession& session)
{
    return [&session](Protocol::Outgoing packet) { static_cast<void>(session.WorldSender().Send(std::move(packet))); };
}
} // namespace Client::Session::Detail
