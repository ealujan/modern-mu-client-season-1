#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "FrontEnd/ISessionLink.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/FrontEnd/CharacterSelectResult.h"
#include "Protocol/Items/InventoryList.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Session/ClientBuild.h"
#include "FrontEnd/ServerAddress.h"
#include "FrontEnd/SessionState.h"

#include "support/RecordingSink.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// FrontEnd's port to the session (FrontEnd/ISessionLink.h) for the tests of its handlers and requests: what a handler
// does with the session and applies to the world, in order, each application with the state it saw.
namespace Client::Tests
{
class RecordingSessionLink final : public FrontEnd::ISessionLink
{
public:
    [[nodiscard]] FrontEnd::SessionState State() const override
    {
        return state;
    }
    void SetState(FrontEnd::SessionState next) override
    {
        state = next;
        trace.emplace_back("state");
    }
    void Fail(FrontEnd::SessionFailure next) override
    {
        failure = next;
        state = FrontEnd::SessionState::Failed;
        open = false;
        trace.emplace_back("fail");
    }

    [[nodiscard]] bool IsOpen() const override
    {
        return open;
    }
    void Send(Protocol::Outgoing outgoing) override
    {
        sent.push_back(std::move(outgoing));
        trace.emplace_back("send");
    }
    void SendKeepalive() override
    {
        ++keepalives;
        trace.emplace_back("keepalive");
    }
    void ConnectToTheGameServer(const FrontEnd::ServerAddress& address) override
    {
        connections.push_back(address);
        open = false;
        trace.emplace_back("connect");
    }
    void Close() override
    {
        open = false;
        trace.emplace_back("close");
    }

    [[nodiscard]] Core::Duration Now() const override
    {
        return now;
    }
    void SleepFor(Core::Duration duration) override
    {
        now += duration;
        trace.emplace_back("sleep");
    }
    [[nodiscard]] Core::Log& Log() const override
    {
        return log;
    }
    [[nodiscard]] const std::filesystem::path& MainCheckFile() const override
    {
        return mainCheckFile;
    }
    [[nodiscard]] const Protocol::Session::ClientBuild& Build() const override
    {
        return build;
    }

    [[nodiscard]] bool Check(Core::Expected<void, std::string> applied) override
    {
        if (applied.HasValue())
            return true;
        return Failed(applied.Error());
    }
    [[nodiscard]] bool Apply(FrontEnd::WorldStep step) override
    {
        steps.push_back(step);
        return Applied("step");
    }
    [[nodiscard]] bool ApplyCharacterList(Protocol::FrontEnd::CharacterList list) override
    {
        characterLists.push_back(std::move(list));
        return Applied("list");
    }
    [[nodiscard]] bool ApplyCreatedCharacter(Protocol::FrontEnd::CharacterEntry entry) override
    {
        createdCharacters.push_back(std::move(entry));
        return Applied("create");
    }
    [[nodiscard]] bool ApplyDeletedCharacter(std::uint8_t slot) override
    {
        deletedCharacters.push_back(slot);
        return Applied("delete");
    }
    [[nodiscard]] bool ApplyWorldEntry(Protocol::FrontEnd::CharacterSelectResult reply) override
    {
        worldEntries.push_back(std::move(reply));
        return Applied("entry");
    }
    [[nodiscard]] bool ApplyInventory(Protocol::Items::InventoryList list) override
    {
        inventories.push_back(std::move(list));
        return Applied("inventory");
    }
    void ClearTheLogoutRequest() override
    {
        ++logoutRequestsCleared;
        trace.emplace_back("logout");
    }

    FrontEnd::SessionState state = FrontEnd::SessionState::Idle;
    std::optional<FrontEnd::SessionFailure> failure;
    bool open = true;
    Core::Duration now{};
    std::filesystem::path mainCheckFile;
    Protocol::Session::ClientBuild build;
    // How long each application takes on the clock.
    Core::Duration applicationTime{};
    // The error the next application returns: the session then fails with ApplicationFailed.
    std::optional<std::string> nextFailure;
    std::optional<std::string> applicationFailure;

    std::vector<std::string> trace;
    std::vector<FrontEnd::SessionState> appliedStates; // the state at each application, in order
    std::vector<Protocol::Outgoing> sent;
    std::size_t keepalives = 0;
    std::vector<FrontEnd::ServerAddress> connections;
    std::vector<FrontEnd::WorldStep> steps;
    std::vector<Protocol::FrontEnd::CharacterList> characterLists;
    std::vector<Protocol::FrontEnd::CharacterEntry> createdCharacters;
    std::vector<std::uint8_t> deletedCharacters;
    std::vector<Protocol::FrontEnd::CharacterSelectResult> worldEntries;
    std::vector<Protocol::Items::InventoryList> inventories;
    std::size_t logoutRequestsCleared = 0;

    RecordingSink sink;
    mutable Core::Log log{sink, Core::LogLevel::Debug};

private:
    bool Applied(const char* what)
    {
        trace.emplace_back(what);
        appliedStates.push_back(state);
        now += applicationTime;
        if (!nextFailure)
            return true;
        return Failed(*std::exchange(nextFailure, std::nullopt));
    }

    bool Failed(std::string error)
    {
        if (!applicationFailure)
        {
            applicationFailure = std::move(error);
            Fail(FrontEnd::SessionFailure::ApplicationFailed);
        }
        return false;
    }
};
} // namespace Client::Tests
