#pragma once

#include "Core/Expected.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Player/OptionData.h"
#include "Ui/GameUiContext.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace Client::Core
{
class Log;
} // namespace Client::Core

namespace Client::Session
{
class ServerSession;
} // namespace Client::Session

namespace Client::Scenes
{
// What the game dialogs ask for: the F3 30 and the F1 02 through the session (without a server, a warning to the
// log), Data\Macro.txt and the log. The game's UI step and its draw's old windows share it.
class SceneUiRequests final : public Ui::IGameUiRequests
{
public:
    SceneUiRequests(Session::ServerSession* session, Core::Log& log, const std::filesystem::path& dataRoot);

    void SendOptionData(const Protocol::Player::OptionBody& body) override;
    void RequestLogout(std::uint8_t kind) override;
    void SendGuildPacket(Protocol::Outgoing packet) override;
    void SendGamePacket(Protocol::Outgoing outgoing) override;
    void SendWindowClose() override;
    void SendSetQuest(std::uint8_t quest, std::uint8_t state) override;
    void SendFriendPacket(Protocol::Outgoing packet) override;
    // 0x61c170: fopen("wt") creates the file or empties it. What the macros save does not go to the log.
    [[nodiscard]] Core::Expected<void, std::string> SaveMacros(std::string_view content) override;
    void Log(std::string_view line) override;

private:
    Session::ServerSession* m_session;
    Core::Log& m_log;
    const std::filesystem::path& m_dataRoot;
};
} // namespace Client::Scenes
