#include "Session/In/SessionHandlers.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Network/Packet.h"
#include "Network/ProtocolError.h"
#include "Protocol/Events/Events.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Movement/World.h"
#include "Protocol/Outgoing.h"
#include "Protocol/PersonalShop/PersonalShop.h"
#include "Protocol/Session/Keepalive.h"
#include "Protocol/Social/Trade.h"
#include "Events/Crywolf/In/CrywolfPackets.h"
#include "Events/In/EventPackets.h"
#include "Items/In/FloorItemPackets.h"
#include "Items/InventoryMoves.h"
#include "PersonalShop/PersonalShopLists.h"
#include "PersonalShop/In/ShopReplies.h"
#include "Social/SocialEvents.h"
#include "Social/In/SocialReplies.h"
#include "Kernel/IPacketSender.h"
#include "Session/Route.h"
#include "Session/ServerSession.h"
#include "Session/SessionContexts.h"
#include "Kernel/WorldEntryResources.h"
#include "Session/WorldTransitions.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Session::In
{
namespace
{
template <typename Release> struct ReleasedPart;
template <typename Part> struct ReleasedPart<void (*)(Part)>
{
    using Type = Part;
};

template <auto Release> void Released(Session::ServerSession& session)
{
    const Kernel::WorldEntryResources* const world = session.RoutedWorld();
    if (world == nullptr)
        return;
    Release(Detail::RoutedPart<typename ReleasedPart<decltype(Release)>::Type>::Of(*world, session));
    session.FinishRoutedReception({});
}
} // namespace

Core::Expected<void, std::string> ReceiveTeleport(const Protocol::Movement::Teleport& teleport,
                                                  Session::ServerSession& session,
                                                  const Kernel::WorldEntryResources& resources)
{
    SessionPublisher publisher(session);
    return Session::ApplyTeleport(teleport, session.PlayerIndex(), WithTheSession(resources, session), publisher);
}

Core::Expected<void, std::string> ReceiveRegen(const Protocol::Movement::Regen& regen, Session::ServerSession& session,
                                               const Kernel::WorldEntryResources& resources)
{
    return Session::ApplyRegen(regen, session.PlayerIndex(), WithTheSession(resources, session));
}

Core::Expected<void, std::string> ReceiveTradeRequest(const Protocol::Social::TradeRequest& request,
                                                      Session::ServerSession& session,
                                                      const Kernel::WorldEntryResources& resources)
{
    auto reply = Social::In::ApplyTradeRequest(request, resources);
    if (!reply.HasValue())
        return Core::Unexpected(std::move(reply).Error());
    if (std::optional<Protocol::Outgoing>& answer = reply.Value())
        static_cast<void>(session.WorldSender().Send(std::move(*answer)));
    return {};
}

namespace
{
template <auto Apply, typename Packet>
Core::Expected<void, std::string> ReceiveByEvent(const Packet& packet, Session::ServerSession& session,
                                                 const Kernel::WorldEntryResources& resources)
{
    auto applied = Apply(packet, EventContextOf(resources, session));
    if (!applied.HasValue())
        return Core::Unexpected(std::move(applied).Error());
    if (const std::optional<std::string>& discarded = applied.Value().discarded)
        resources.log.Warning("se descarta el resto del paquete de evento: {}", *discarded);
    return {};
}
} // namespace

Core::Expected<void, std::string> ReceiveEventPacket(const Protocol::Events::EventPacket& packet,
                                                     Session::ServerSession& session,
                                                     const Kernel::WorldEntryResources& resources)
{
    return ReceiveByEvent<&Events::In::ApplyEventPacket>(packet, session, resources);
}

Core::Expected<void, std::string> ReceiveCrywolfPacket(const Protocol::Events::CrywolfPacket& packet,
                                                       Session::ServerSession& session,
                                                       const Kernel::WorldEntryResources& resources)
{
    return ReceiveByEvent<&Events::Crywolf::In::ApplyCrywolfPacket>(packet, session, resources);
}

void PickUpWhenShort::Unreadable(Session::ServerSession& session, const Network::Packet& packet,
                                 Network::ProtocolError error, std::string_view what)
{
    if (error == Network::ProtocolError::TooShort)
    {
        if (const auto zen = Protocol::Items::ReadShortZenPickUp(packet); zen.HasValue())
        {
            session.Log().Debug("el 22 con el zen llegó corto: se aplica el zen, sin el sonido (07 Q-C1240)");
            Deliver<&Items::In::ApplyShortZenPickUp>(session, zen.Value());
            return;
        }
    }
    session.IgnoreUnreadable(what);
    if (error == Network::ProtocolError::TooShort)
        Released<&Items::In::ApplyShortPickUpResult>(session);
}

void DropWhenShort::Unreadable(Session::ServerSession& session, const Network::Packet& packet,
                               Network::ProtocolError error, std::string_view what)
{
    session.IgnoreUnreadable(what);
    if (error != Network::ProtocolError::TooShort)
        return;
    if (const auto unread = Protocol::Items::ReadShortDropResult(packet); unread.HasValue())
        Deliver<&Items::ApplyShortDropResult>(session, unread.Value());
}

void StatFruitWhenShort::Unreadable(Session::ServerSession& session, const Network::Packet& packet,
                                    Network::ProtocolError error, std::string_view what)
{
    if (error == Network::ProtocolError::TooShort)
    {
        if (const auto fruit = Protocol::Items::ReadShortStatFruit(packet); fruit.HasValue())
        {
            Deliver<&Items::In::ApplyStatFruit>(session, fruit.Value());
            return;
        }
    }
    session.IgnoreUnreadable(what);
    if (error == Network::ProtocolError::TooShort)
        Released<&Items::In::ApplyShortStatFruit>(session);
}

Core::Expected<void, std::string> ReceiveShopItemList(const Protocol::PersonalShop::ShopItemList& list,
                                                      Session::ServerSession& session,
                                                      const Kernel::WorldEntryResources& resources)
{
    return PersonalShop::In::ApplyShopItemList(list, WithTheSession(resources, session));
}
void AnswerThePing(const Protocol::Session::Ping& /*ping*/, const Kernel::IPacketSender& gameServer)
{
    static_cast<void>(gameServer.Send(Protocol::Session::WritePingReply()));
}
} // namespace Client::Session::In
