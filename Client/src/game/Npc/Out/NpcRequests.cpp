#include "Npc/Out/NpcRequests.h"

#include "Kernel/IPacketSender.h"
#include "Protocol/Quests/Quest.h"
#include "Protocol/Session/Logout.h"

#include <cstdint>

namespace Client::Npc::Out
{
void SendTalk(const Kernel::IPacketSender& sender, std::int16_t key)
{
    static_cast<void>(sender.Send(Protocol::Quests::WriteTalk(key)));
}

void SendWindowClose(const Kernel::IPacketSender& sender)
{
    static_cast<void>(sender.Send(Protocol::Session::WriteWindowClose()));
}
} // namespace Client::Npc::Out
