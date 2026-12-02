#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Protocol/Messenger/Friends.h"

#include <string>

namespace Client::Chat
{
struct ChatReceiveContext;
} // namespace Client::Chat

namespace Client::Messenger::In
{
// 0x4dc010: the whole list (emptied and filled, by name and by state), the tab, 0x4918d0(1), the letter limit
// (0x5767970) and, with letters, text 1072 with how many and the limit.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyFriendList(const Protocol::Messenger::FriendList& list,
                                                                         const Chat::ChatReceiveContext& context);

// 0x4dc3d0: 1, text 1075 and the friend to the list; 0, 3, 4, 5 and 6, a box (0x48ee60(10)) with text 1047 (with the
// name), 1048, 1049 (with the name), 1050 or 1068.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyFriendAddResult(const Protocol::Messenger::FriendAddResult& result, const Chat::ChatReceiveContext& context);

// 0x4dc5b0: "<name><1051>" in a two-button box (0x48ee60(9), owner −1) that stores the name (0x4a4440), and sound
// 0x2a.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyFriendRequest(const Protocol::Messenger::FriendRequest& request, const Chat::ChatReceiveContext& context);

// 0x4dc690: 0, the box with text 1052; 1, the friend out of the list.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyFriendDeleteResult(const Protocol::Messenger::FriendDeleteResult& result, const Chat::ChatReceiveContext& context);

// 0x4dc720: with 0xfc, all offline and 0x4918d0(0); otherwise, the friend's state.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyFriendState(const Protocol::Messenger::FriendState& state,
                                                                          const Chat::ChatReceiveContext& context);
} // namespace Client::Messenger::In
