#include "Quests/Out/QuestRequests.h"

#include "Kernel/IPacketSender.h"
#include "Protocol/Quests/Quest.h"

#include <cstdint>

namespace Client::Quests::Out
{
void RequestQuestList(const Kernel::IPacketSender& sender)
{
    static_cast<void>(sender.Send(Protocol::Quests::WriteQuestListRequest()));
}

void SendSetQuest(const Kernel::IPacketSender& sender, std::uint8_t quest, std::uint8_t state)
{
    static_cast<void>(sender.Send(Protocol::Quests::WriteSetQuest(quest, state)));
}
} // namespace Client::Quests::Out
