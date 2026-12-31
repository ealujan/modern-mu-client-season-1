#include "Chat/WhisperSenders.h"
#include "Core/CStrings.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Client::Chat
{
std::string_view WhisperSenderAt(const WhisperSenders& senders, std::size_t slot)
{
    const std::string_view all(senders.bytes.data(), senders.bytes.size());
    return Core::UpToNul(all.substr(slot * WhisperSenderSlotBytes));
}

void RememberTheWhisperSender(WhisperSenders& senders, std::uint16_t level, std::string_view name)
{
    // 0x554f89: the level's WORD, unsigned, against the argument's 10.
    if (level >= WhisperSenderLevel)
        return;
    const std::size_t end = name.find('\0');
    if (end != std::string_view::npos)
        name = name.substr(0, end);
    for (std::size_t slot = 0; slot < WhisperSenderSlots; ++slot)
    {
        if (WhisperSenderAt(senders, slot) == name)
            return;
    }
    const auto at = static_cast<std::size_t>(senders.next) * WhisperSenderSlotBytes;
    const std::size_t room = senders.bytes.size() - at - 1;
    const std::string_view copied = name.substr(0, std::min(name.size(), room));
    std::copy(copied.begin(), copied.end(), senders.bytes.begin() + static_cast<std::ptrdiff_t>(at));
    senders.bytes[at + copied.size()] = '\0';
    ++senders.next;
    if (senders.next > static_cast<std::int32_t>(WhisperSenderSlots) - 1)
        senders.next = 0;
}

void ClearTheWhisperSenders(WhisperSenders& senders)
{
    senders.bytes.fill('\0');
}
} // namespace Client::Chat
