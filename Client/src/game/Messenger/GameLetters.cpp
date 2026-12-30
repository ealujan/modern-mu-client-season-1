#include "Messenger/GameLetters.h"

#include "Chat/IChatRoomLinks.h"
#include "Network/WireText.h"
#include "Protocol/Messenger/FriendChat.h"
#include "Ui/LetterModel.h"

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <utility>

namespace Client::Messenger
{
namespace
{
// 0x6c8610.
constexpr std::string_view WebzenName = "webzen";
// The ones _strnicmp compares (0x4dccbd).
constexpr std::size_t WebzenCompared = 10;
} // namespace

void FlushTheChatRoomOrders(Ui::ChatRooms& rooms, Chat::IChatRoomLinks* links)
{
    while (!rooms.orders.empty())
    {
        const Ui::ChatRoomOrder order = std::move(rooms.orders.front());
        rooms.orders.pop_front();
        if (links == nullptr)
            continue;
        switch (order.kind)
        {
        case Ui::ChatRoomOrder::Kind::Message:
            links->SendToChatRoom(order.room, Protocol::Messenger::WriteMessage(Network::WireText(order.text)));
            break;
        case Ui::ChatRoomOrder::Kind::Leave:
            links->SendToChatRoom(order.room, Protocol::Messenger::WriteLeave());
            links->CloseChatRoom(order.room);
            break;
        case Ui::ChatRoomOrder::Kind::Ping:
            links->SendToChatRoom(order.room, Protocol::Messenger::WritePing());
            break;
        }
    }
}

bool LetterFromWebzen(std::string_view name)
{
    const std::string_view head = name.substr(0, std::min(name.find('\0'), WebzenCompared));
    const auto lower = [](char letter)
    { return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter; };
    return head.size() == WebzenName.size() &&
           std::ranges::equal(head, WebzenName, [&lower](char a, char b) { return lower(a) == b; });
}
} // namespace Client::Messenger
