#include "Player/Out/PlayerRequests.h"

#include "Core/Expected.h"
#include "Kernel/IPacketSender.h"
#include "Protocol/Player/OptionData.h"

#include <string>

namespace Client::Player::Out
{
Core::Expected<void, std::string> SendOptionData(const Kernel::IPacketSender& sender,
                                                 const Protocol::Player::OptionBody& body)
{
    return sender.Send(Protocol::Player::WriteOptionData(body));
}
} // namespace Client::Player::Out
