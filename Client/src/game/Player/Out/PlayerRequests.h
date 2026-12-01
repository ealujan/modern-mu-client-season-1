#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/IPacketSender.h"
#include "Protocol/Player/OptionData.h"

#include <string>

// The player's options: without a GameServer open, a warning and nothing.
namespace Client::Player::Out
{
// 0x61c210: the C1 1C F3 30 with the options, in clear. The Esc menu asks for it (0x624036, 0x6247ee and 0x624eec),
// and so does the entry to maps 30 and 31.
[[nodiscard]] GAME_API Core::Expected<void, std::string> SendOptionData(const Kernel::IPacketSender& sender,
                                                                        const Protocol::Player::OptionBody& body);
} // namespace Client::Player::Out
