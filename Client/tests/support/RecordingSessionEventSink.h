#pragma once

#include "FrontEnd/CharacterEvent.h"
#include "Session/ISessionEventSink.h"
#include "Session/ServerSession.h"
#include "Session/SessionState.h"
#include "Session/WorldEvent.h"
#include "Core/Expected.h"
#include "Protocol/FrontEnd/CharacterSelectResult.h"

#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

// Explicit copy of the borrowed arguments; the collector, not the session, keeps the receives.
namespace Client::Tests
{
class RecordingSessionEventSink final : public App::ISessionEventSink
{
public:
    Core::Expected<void, std::string> ApplyCharacter(const FrontEnd::CharacterEvent& event,
                                                     const App::ServerSession& session) override
    {
        characters.push_back(event);
        characterStates.push_back(session.State());
        trace.push_back(std::holds_alternative<FrontEnd::CharacterListReceived>(event) ? "list"
                        : std::holds_alternative<FrontEnd::CharacterCreated>(event)    ? "create"
                                                                                       : "delete");
        return onCharacter ? onCharacter(event, session) : Core::Expected<void, std::string>{};
    }

    Core::Expected<void, std::string> ApplyWorld(const App::WorldEvent& event, App::ServerSession& session) override
    {
        world.push_back(event);
        worldStates.push_back(session.State());
        trace.push_back(std::holds_alternative<Protocol::FrontEnd::CharacterSelectResult>(event) ? "entry"
                        : std::holds_alternative<App::ReturnToSelectionReceived>(event)          ? "selection"
                                                                                                 : "inventory");
        return onWorld ? onWorld(event, session) : Core::Expected<void, std::string>{};
    }

    // The dispatcher's copy to the queue at 0x77f27b4: kept apart, without going into `world` or `trace`.
    Core::Expected<void, std::string> CopyToPacketRing(std::span<const std::byte> packet) override
    {
        packetCopies.emplace_back(packet.begin(), packet.end());
        return {};
    }

    void ClearLogoutRequest() override
    {
        if (onLogoutResponse)
            onLogoutResponse();
    }

    const Kernel::WorldEntryResources* RoutedWorld() const override
    {
        return routedWorld;
    }

    // Each routed reception, as the number of world events before it.
    void AfterWorldReception(App::ServerSession& session) override
    {
        routedAfter.push_back(world.size());
        if (onRoutedReception)
            onRoutedReception(session);
    }

    std::vector<FrontEnd::CharacterEvent> TakeCharacterEvents()
    {
        return std::exchange(characters, {});
    }
    std::vector<App::WorldEvent> TakeWorldEvents()
    {
        return std::exchange(world, {});
    }

    std::vector<FrontEnd::CharacterEvent> characters;
    std::vector<App::WorldEvent> world;
    std::vector<std::vector<std::byte>> packetCopies;
    std::vector<Session::SessionState> characterStates;
    std::vector<Session::SessionState> worldStates;
    std::vector<std::string> trace;
    std::function<Core::Expected<void, std::string>(const FrontEnd::CharacterEvent&, const App::ServerSession&)>
        onCharacter;
    std::function<Core::Expected<void, std::string>(const App::WorldEvent&, App::ServerSession&)> onWorld;
    std::function<void()> onLogoutResponse;
    // Without it, the routed rows' packets are read and dropped (Session/Route.h).
    const Kernel::WorldEntryResources* routedWorld = nullptr;
    std::vector<std::size_t> routedAfter;
    std::function<void(App::ServerSession&)> onRoutedReception;
};
} // namespace Client::Tests
