#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Protocol/Outgoing.h"

#include <functional>
#include <string>
#include <string_view>

// What the windows send through the senders the session fills.
namespace Client::Ui
{
struct GameUiContext;

using PacketSender = std::function<Core::Expected<void, std::string>(Protocol::Outgoing)>;

// Without a sender, the error "<what> sin la sesión".
[[nodiscard]] GAME_API Core::Expected<void, std::string> SendThrough(const PacketSender& send,
                                                                     Protocol::Outgoing packet, std::string_view what);

// SendThrough with the NPC windows' sender.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
SendToTheNpcWindow(const GameUiContext& context, Protocol::Outgoing packet, std::string_view what);

// A C1 with the XOR32 in C3: the padding's rand() (0x69fd70) and the serial's (0x40b0a0, or inline 0x40b3f0), before
// SendToTheNpcWindow.
[[nodiscard]] GAME_API Core::Expected<void, std::string> SendInC3(const GameUiContext& context,
                                                                  Protocol::Outgoing packet, std::string_view what);
} // namespace Client::Ui
