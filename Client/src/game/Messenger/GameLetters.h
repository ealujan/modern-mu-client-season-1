#pragma once

#include "Chat/IChatRoomLinks.h"
#include "GameApi.h"

#include <cstdint>
#include <string_view>

// What the game's letters and chat with a friend keep outside their packets (CL9 milestone 10): a room connection's
// close, the "webzen" letter and the rooms' orders. The packets are in Messenger/In/LetterReplies.
namespace Client::Ui
{
struct ChatRooms;
}

namespace Client::Chat
{
struct ChatReceiveContext;
} // namespace Client::Chat

namespace Client::Messenger
{
// The close of a room's connection. Opened, 0x49e480's FD_CLOSE (the 402 to the chat and 0x4e8380), and the room stays
// noted; not opened, 0x4e8570's connect that fails, and 0x49de50 does not note it.
struct ChatRoomClosed
{
    std::uint32_t room = 0;
    std::int32_t window = 0;
    bool opened = false;
};

// 0x4dccbd..0x4dccd2: _strnicmp(name, "webzen", 10) == 0. 0x6a3450 lowercases 'A'..'Z' and stops at the first 0 of
// either: the name has to be "webzen", in capitals or not.
[[nodiscard]] GAME_API bool LetterFromWebzen(std::string_view name);

// What the windows left for the rooms (Ui::ChatRooms::orders), in order: the C1 04, the C1 03 01 and the close,
// or the C1 03 05. Without the connections, it is discarded.
GAME_API void FlushTheChatRoomOrders(Ui::ChatRooms& rooms, Chat::IChatRoomLinks* links);
} // namespace Client::Messenger
