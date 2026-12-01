#include "Party/Out/PartyRequests.h"

#include "Kernel/IPacketSender.h"
#include "Protocol/Party/Party.h"

namespace Client::Party::Out
{
void RequestPartyList(const Kernel::IPacketSender& sender)
{
    static_cast<void>(sender.Send(Protocol::Party::WritePartyListRequest()));
}
} // namespace Client::Party::Out
