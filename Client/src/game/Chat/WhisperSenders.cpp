#include "Chat/WhisperSenders.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Client::Chat
{
std::string_view WhisperSenderAt(const WhisperSenders& senders, std::size_t slot)
{
    const std::string_view all(senders.bytes.data(), senders.bytes.size());
    const std::string_view name = all.substr(slot * WhisperSenderSlotBytes, WhisperSenderSlotBytes);
    return name.substr(0, name.find('\0'));
}

void RememberTheWhisperSender(WhisperSenders& senders, std::uint16_t level, std::string_view name)
{
    // 0x554f89: the level's WORD, unsigned, against the argument's 10.
    if (level >= WhisperSenderLevel)
        return;
    name = name.substr(0, std::min(name.find('\0'), WhisperSenderSlotBytes));
    for (std::size_t slot = 0; slot < WhisperSenderSlots; ++slot)
    {
        if (WhisperSenderAt(senders, slot) == name)
            return;
    }
    const auto at = static_cast<std::ptrdiff_t>(senders.next) * static_cast<std::ptrdiff_t>(WhisperSenderSlotBytes);
    const auto rest = std::ranges::copy(name, senders.bytes.begin() + at).out;
    std::fill(rest, senders.bytes.begin() + at + static_cast<std::ptrdiff_t>(WhisperSenderSlotBytes), '\0');
    ++senders.next;
    if (senders.next > static_cast<std::int32_t>(WhisperSenderSlots) - 1)
        senders.next = 0;
}

void ClearTheWhisperSenders(WhisperSenders& senders)
{
    senders.bytes.fill('\0');
}
} // namespace Client::Chat
