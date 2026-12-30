#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "GameApi.h"
#include "Kernel/IPacketSender.h"
#include "Kernel/PlayerKey.h"
#include "Models/Cloth.h"
#include "Network/Packet.h"
#include "Network/ProtocolError.h"
#include "Protocol/Outgoing.h"
#include "Tables/ItemTable.h"
#include "Actors/In/ActionReply.h"
#include "Actors/ActorActions.h"
#include "Actors/ActionSend.h"
#include "Actors/HelperHooks.h"
#include "Actors/In/MovementReplies.h"
#include "Actors/ViewportHooks.h"
#include "Combat/ActorCombat.h"
#include "Combat/BlastEffectCalls.h"
#include "Combat/DamageNumbers.h"
#include "CastleSiege/In/CastleSiegeReceive.h"
#include "Chat/In/ChatReceive.h"
#include "Guild/In/GuildReceive.h"
#include "Items/InventoryMoves.h"
#include "Items/ItemsState.h"
#include "FrontEnd/ISessionLink.h"
#include "Social/SocialEvents.h"
#include "Social/In/SocialReplies.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Session/ServerSession.h"
#include "Session/SessionPacketSender.h"
#include "Session/ViewportHooks.h"
#include "Kernel/WorldEntryResources.h"
#include "Quests/QuestState.h"
#include "Events/EventsState.h"
#include "Weather/LeafWeather.h"
#include "Weather/WeatherState.h"
#include "CastleSiege/CastleReceiveContext.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>

// A row's handler that reads its packet with `Read` and calls `Handle` with the value and the parts of the world its
// other parameters name, by type. `Handle` knows neither the session nor the packet, except the session's own handlers
// (Session/In/SessionHandlers.h).
namespace Client::Session
{
// The start of a warning ("se ignora el movimiento (D3)"), as a template argument.
template <std::size_t Size> struct Ignored
{
    // Implicit, so the row writes the literal.
    constexpr Ignored(const char (&text)[Size])
    {
        std::copy_n(text, Size, value.begin());
    }

    [[nodiscard]] constexpr std::string_view View() const
    {
        return {value.data(), Size - 1};
    }

    std::array<char, Size> value{};
};

// A case that does not look at the encryption flag.
struct AnyEncryption
{
    static bool Reported(Session::ServerSession&, const Network::Packet&)
    {
        return false;
    }
};

// A case that looks at the flag before reading (0x4c6e32, 0x4cf200, 0x4cfce0): in clear it logs `Warning` and sends
// Report()'s F1 03, and the packet is not read.
template <Ignored Warning, auto Report> struct InClear
{
    static bool Reported(Session::ServerSession& session, const Network::Packet& packet)
    {
        if (packet.WasDecrypted())
            return false;
        session.ReportInClear(Warning.View(), Report());
        return true;
    }
};

// A case that answers a packet in clear itself (0x4d4af0): it logs `Warning` and sends Answer()'s F1 03, which draws
// from the world's CRT, and the packet is not read. Without a world, nothing.
template <Ignored Warning, auto Answer> struct AnsweredInClear
{
    static bool Reported(Session::ServerSession& session, const Network::Packet& packet)
    {
        if (packet.WasDecrypted())
            return false;
        const Kernel::WorldEntryResources* const world = session.RoutedWorld();
        if (world == nullptr)
            return true;
        session.ReportInClear(Warning.View(), Answer(world->cloth.random));
        session.FinishRoutedReception({});
        return true;
    }
};

// The packet Write(Arguments...) builds, as InClear's Report.
template <auto Write, auto... Arguments> Protocol::Outgoing Written()
{
    return Write(Arguments...);
}

// A case whose packet, when it cannot be read, is only a warning.
struct Dropped
{
    template <typename Error>
    static void Unreadable(Session::ServerSession& session, const Network::Packet&, const Error&, std::string_view what)
    {
        session.IgnoreUnreadable(what);
    }
};

namespace Detail
{
template <typename Part> struct RoutedPart;

// The whole bag, until AR4 splits it into the modules' states.
template <> struct RoutedPart<const Kernel::WorldEntryResources&>
{
    static const Kernel::WorldEntryResources& Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return world;
    }
};

template <> struct RoutedPart<Kernel::WorldState&>
{
    static Kernel::WorldState& Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return world.world;
    }
};

template <> struct RoutedPart<Core::Log&>
{
    static Core::Log& Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return world.log;
    }
};

template <> struct RoutedPart<Crt::CrtRandom&>
{
    static Crt::CrtRandom& Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return world.cloth.random;
    }
};

template <> struct RoutedPart<const Tables::TextTable*>
{
    static const Tables::TextTable* Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return world.texts;
    }
};

template <> struct RoutedPart<const Tables::ItemTable*>
{
    static const Tables::ItemTable* Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return world.items;
    }
};

template <> struct RoutedPart<Weather::LeafWeather&>
{
    static Weather::LeafWeather& Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return world.world.States().weather.leaves;
    }
};

template <> struct RoutedPart<Items::ItemsState&>
{
    static Items::ItemsState& Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return world.world.States().items;
    }
};

template <> struct RoutedPart<Quests::QuestState&>
{
    static Quests::QuestState& Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return world.world.States().quest;
    }
};

template <> struct RoutedPart<Events::EventsState&>
{
    static Events::EventsState& Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return world.world.States().events;
    }
};

template <> struct RoutedPart<Kernel::PlayerKey>
{
    static Kernel::PlayerKey Of(const Kernel::WorldEntryResources&, const Session::ServerSession& session)
    {
        return Kernel::PlayerKey{session.PlayerIndex()};
    }
};

// The trade's 3D, which the 24 replays when the lock kept it.
template <> struct RoutedPart<Items::TradeResultApplier>
{
    static Items::TradeResultApplier Of(const Kernel::WorldEntryResources&, Session::ServerSession&)
    {
        return &Social::In::ApplyTradeResult;
    }
};

// The strike of the 18's actions 0x78 and 0x79.
template <> struct RoutedPart<Actors::AttackStarter>
{
    static Actors::AttackStarter Of(const Kernel::WorldEntryResources&, Session::ServerSession&)
    {
        return &Combat::StartTheAttack;
    }
};

// The D7's numbers and shield.
template <> struct RoutedPart<const Actors::In::DamageReplyCreators&>
{
    static Actors::In::DamageReplyCreators Of(const Kernel::WorldEntryResources&, Session::ServerSession&)
    {
        return {.number = &Combat::CreateDamageNumber, .shield = &Combat::CreateBlastEffectOutsideTheStep};
    }
};

// The chat's context, with the session's chosen character, chat rooms and GameServer for the guild's window.
template <> struct GAME_API RoutedPart<const Chat::ChatReceiveContext&>
{
    static Chat::ChatReceiveContext Of(const Kernel::WorldEntryResources& world, Session::ServerSession& session);
};

// The guild's context, with the session's player and GameServer.
template <> struct RoutedPart<const Guild::In::GuildReceiveContext&>
{
    static Guild::In::GuildReceiveContext Of(const Kernel::WorldEntryResources& world, Session::ServerSession& session);
};

// The castle's context, with the session's GameServer.
template <> struct RoutedPart<const CastleSiege::CastleReceiveContext&>
{
    static CastleSiege::CastleReceiveContext Of(const Kernel::WorldEntryResources& world,
                                                Session::ServerSession& session);
};

template <> struct GAME_API RoutedPart<const Combat::ActorCombatContext&>
{
    static Combat::ActorCombatContext Of(const Kernel::WorldEntryResources& world, Session::ServerSession&);
};

// The C1 18 through the session's GameServer (Movement::Out::SendAction).
template <> struct GAME_API RoutedPart<const Actors::ActionSender&>
{
    static Actors::ActionSender Of(const Kernel::WorldEntryResources&, Session::ServerSession& session);
};

// A world packet through the session's GameServer (Session::ServerSession::WorldSender).
template <> struct GAME_API RoutedPart<const Social::GamePacketSender&>
{
    static Social::GamePacketSender Of(const Kernel::WorldEntryResources&, Session::ServerSession& session);
};

// The kernel's port over the session's GameServer.
template <> struct RoutedPart<const Kernel::IPacketSender&>
{
    static SessionPacketSender Of(const Kernel::WorldEntryResources&, Session::ServerSession& session)
    {
        return SessionPacketSender(session);
    }
};

// The viewport's slots over the world (Session/ViewportHooks.h).
template <> struct RoutedPart<const Actors::IViewportHooks&>
{
    static ViewportHooks Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return ViewportHooks(world);
    }
};

// The helpers' table (0x7d335d0) behind the viewport's slots.
template <> struct RoutedPart<const Actors::IHelperHooks&>
{
    static ViewportHooks Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return ViewportHooks(world);
    }
};

template <> struct RoutedPart<const Actors::IViewportLeaveHooks&>
{
    static ViewportLeaveHooks Of(const Kernel::WorldEntryResources& world, Session::ServerSession&)
    {
        return ViewportLeaveHooks(world.world);
    }
};

// Only the session's own handlers name it.
template <> struct RoutedPart<Session::ServerSession&>
{
    static Session::ServerSession& Of(const Kernel::WorldEntryResources&, Session::ServerSession& session)
    {
        return session;
    }
};

template <typename Handle> struct RoutedHandler;

template <typename Result, typename Received, typename... Parts>
struct RoutedHandler<Result (*)(const Received&, Parts...)>
{
    static_assert(std::is_void_v<Result> || std::is_same_v<Result, Core::Expected<void, std::string>>,
                  "a routed handler returns nothing or Core::Expected<void, std::string>");

    template <auto Handle>
    static Core::Expected<void, std::string> Call(const Received& received, const Kernel::WorldEntryResources& world,
                                                  Session::ServerSession& session)
    {
        if constexpr (std::is_void_v<Result>)
        {
            Handle(received, RoutedPart<Parts>::Of(world, session)...);
            return {};
        }
        else
        {
            return Handle(received, RoutedPart<Parts>::Of(world, session)...);
        }
    }
};
} // namespace Detail

// `Handle` with `received` and the parts of the world it names, and then the end of the reception. Without a world (a
// session that applies nothing), nothing.
template <auto Handle, typename Received> void Deliver(Session::ServerSession& session, const Received& received)
{
    const Kernel::WorldEntryResources* const world = session.RoutedWorld();
    if (world == nullptr)
        return;
    session.FinishRoutedReception(
        Detail::RoutedHandler<decltype(Handle)>::template Call<Handle>(received, *world, session));
}

// A case whose packet may also come in an older server's shorter form, which `Read` reads and `Handle` applies like the
// client's own. If it is not that one either, the usual warning.
template <auto Read, auto Handle> struct OrItsShortForm
{
    static void Unreadable(Session::ServerSession& session, const Network::Packet& packet, Network::ProtocolError error,
                           std::string_view what)
    {
        if (error == Network::ProtocolError::TooShort)
        {
            if (const auto received = Read(packet); received.HasValue())
            {
                Deliver<Handle>(session, received.Value());
                return;
            }
        }
        session.IgnoreUnreadable(what);
    }
};

template <Ignored What, auto Read, auto Handle, typename Encryption = AnyEncryption, typename Unread = Dropped>
void Route(Session::ServerSession& session, const Network::Packet& packet)
{
    if (Encryption::Reported(session, packet))
        return;
    const auto received = Read(packet);
    if (!received.HasValue())
    {
        Unread::Unreadable(session, packet, received.Error(), What.View());
        return;
    }
    Deliver<Handle>(session, received.Value());
}

// A case that reads nothing: only its encryption's policy.
template <typename Encryption> void OnlyTheEncryption(Session::ServerSession& session, const Network::Packet& packet)
{
    static_cast<void>(Encryption::Reported(session, packet));
}

// A row of the login or the selection: FrontEnd's handler reads the packet itself, with or without a world.
template <FrontEnd::SessionHandler Handle> void Flow(Session::ServerSession& session, const Network::Packet& packet)
{
    session.HandleFlow(Handle, packet);
}
} // namespace Client::Session
