#pragma once

#include "GameApi.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

// Those who whispered while the own level was below 10 (CL8 milestone 3; 06 § El chat, Q-C453): the .bss list at
// 0x77997f8, which 0x554d20 fills on receiving a 02 and 0x554a40 reads on sending one. They are ten consecutive slots
// of 10 bytes, each with its name up to its '\0' or to its end. The original read and wrote them with strcmp and
// strcpy, and a 10-byte name ran into the next slot (Q-C512, fixed).
namespace Client::Chat
{
inline constexpr std::size_t WhisperSenderSlots = 10;
inline constexpr std::size_t WhisperSenderSlotBytes = 10;
// 0x555030 empties 110 bytes (0x1b DWORDs and a WORD): the ten slots and the next 10.
inline constexpr std::size_t WhisperSendersBytes = 110;
// 0x554d20(10, name): the level at which it stops noting.
inline constexpr std::uint16_t WhisperSenderLevel = 10;

struct WhisperSenders
{
    std::array<char, WhisperSendersBytes> bytes{};
    // 0x77f3b9c: the slot written next, from 0 to 9.
    std::int32_t next = 0;
};

// The name in the slot `slot`.
[[nodiscard]] GAME_API std::string_view WhisperSenderAt(const WhisperSenders& senders, std::size_t slot);

// 0x554f89..0x55501f, with the level already read: below 10, if no slot has the name, it copies it into the
// next one and advances it from 0 to 9. `name` goes up to its '\0' or to the slot's 10 bytes.
GAME_API void RememberTheWhisperSender(WhisperSenders& senders, std::uint16_t level, std::string_view name);

// 0x555030: the 110 bytes at 0; the next slot stays.
GAME_API void ClearTheWhisperSenders(WhisperSenders& senders);
} // namespace Client::Chat
