#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "FrontEnd/LoginFlow.h"
#include "Network/Packet.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/FrontEnd/CharacterSelectResult.h"
#include "Protocol/Items/InventoryList.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Session/ClientBuild.h"
#include "FrontEnd/ServerAddress.h"
#include "FrontEnd/SessionState.h"

#include <cstdint>
#include <filesystem>
#include <string>

namespace Client::FrontEnd
{
// What the login and the selection hand to whoever applies the world, in the order the original does it.
enum class WorldStep
{
    ClearInventory,           // 0x4c55a0, before it looks at the encryption
    ReturnToSelection,        // the F1 02 with 1, encrypted
    ResetSelectionWorld,      // 0x4c2480, after the F3 00 of the return to the selection
    CleanUpForTheServerList,  // the F1 02 with 2, before it looks at the encryption (0x4c275c)
    ReturnToServerList,       // the F1 02 with 2, encrypted
    LeaveTheMapServer,        // 0x412b30
    JoinTheMapServer,         // 0x412bb0
    PrepareTheMapServerLogin, // after the B1 01 read its clock, before it leaves
    ResetGuildTable,          // 0x447ae0
};

// What FrontEnd's handlers (In/) and requests (Out/) need of the session: its state, the server it talks to and the
// world's application. An application that fails ends the session in ApplicationFailed: Check and each Apply then
// return false, and the handler stops there.
class ISessionLink
{
public:
    virtual ~ISessionLink() = default;

    [[nodiscard]] virtual FrontEnd::SessionState State() const = 0;
    virtual void SetState(FrontEnd::SessionState state) = 0;
    virtual void Fail(FrontEnd::SessionFailure failure) = 0;

    [[nodiscard]] virtual bool IsOpen() const = 0;
    virtual void Send(Protocol::Outgoing outgoing) = 0;
    virtual void SendKeepalive() = 0;
    virtual void ConnectToTheGameServer(const FrontEnd::ServerAddress& address) = 0;
    // Closes without its Closed: what is left of the batch is not handled.
    virtual void Close() = 0;

    [[nodiscard]] virtual Core::Duration Now() const = 0;
    virtual void SleepFor(Core::Duration duration) = 0;
    [[nodiscard]] virtual Core::Log& Log() const = 0;
    [[nodiscard]] virtual const std::filesystem::path& MainCheckFile() const = 0;
    [[nodiscard]] virtual const Protocol::Session::ClientBuild& Build() const = 0;

    [[nodiscard]] virtual bool Check(Core::Expected<void, std::string> applied) = 0;
    [[nodiscard]] virtual bool Apply(WorldStep step) = 0;
    [[nodiscard]] virtual bool ApplyCharacterList(Protocol::FrontEnd::CharacterList list) = 0;
    [[nodiscard]] virtual bool ApplyCreatedCharacter(Protocol::FrontEnd::CharacterEntry entry) = 0;
    [[nodiscard]] virtual bool ApplyDeletedCharacter(std::uint8_t slot) = 0;
    // The F3 03's application, the only one that may publish the world entry.
    [[nodiscard]] virtual bool ApplyWorldEntry(Protocol::FrontEnd::CharacterSelectResult reply) = 0;
    [[nodiscard]] virtual bool ApplyInventory(Protocol::Items::InventoryList list) = 0;
    virtual void ClearTheLogoutRequest() = 0;
};

// The shape of FrontEnd's handlers (In/), which the session's rows route.
using SessionHandler = void (*)(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
} // namespace Client::FrontEnd
