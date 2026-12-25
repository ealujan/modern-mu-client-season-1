#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

// The event maps of a test scene and the server's packets that open their windows and HUD pieces (interface step 6,
// family 8), as plain bytes for T16::SceneTest::Receive.
namespace Client::Tests
{
// Where a scene enters a map: the server's 1C (GuiScene::StartsIn).
struct EntryMap
{
    std::uint8_t map = 0;
    std::uint8_t x = 125;
    std::uint8_t y = 135;
    std::uint8_t gate = 1;
};

namespace Packets
{
// 30: the NPC's reply; `rates` follow the kind (the chaos box's, or the Senior's byte).
[[nodiscard]] std::vector<std::byte> NpcTalk(std::uint8_t kind, std::span<const std::uint8_t> rates = {});
// 92.
[[nodiscard]] std::vector<std::byte> EventCountdown(std::uint8_t type);
// 9B, without a weapon owner.
[[nodiscard]] std::vector<std::byte> EventPlayState(std::uint8_t state, std::uint16_t remaining, std::uint16_t maxKill,
                                                    std::uint16_t currentKill);
// 94: the count's low word (the client reads no more) and the three Muto numbers, which only type 0 reads.
[[nodiscard]] std::vector<std::byte> ChipWindow(std::uint8_t type, std::uint32_t count,
                                                std::array<std::uint16_t, 3> muto);
// 95: the client reads the count's low word.
[[nodiscard]] std::vector<std::byte> ChipCount(std::uint32_t count);
// 96.
[[nodiscard]] std::vector<std::byte> MutoNumbers(std::array<std::uint16_t, 3> numbers);
// 9D with result 0; `text` fills the first of its 0x40 bytes.
[[nodiscard]] std::vector<std::byte> SerialResult(std::string_view text);
// F3 22.
[[nodiscard]] std::vector<std::byte> EventTime(std::uint8_t kind, std::uint16_t seconds);
// F3 24, with names of up to 10 bytes.
[[nodiscard]] std::vector<std::byte> GuildWarOutcome(std::uint8_t present, std::string_view first,
                                                     std::uint16_t firstScore, std::string_view second,
                                                     std::uint16_t secondScore);
// B2: `body` is what follows the subcode.
[[nodiscard]] std::vector<std::byte> Castle(std::uint8_t subcode, std::span<const std::uint8_t> body);
// B7 00 with result 1.
[[nodiscard]] std::vector<std::byte> SiegeWeaponOpen(std::uint16_t key, std::uint8_t mode);
// B9 03.
[[nodiscard]] std::vector<std::byte> HuntZone(std::uint8_t mode, bool allowed, std::uint32_t fee, std::uint32_t max,
                                              std::uint32_t step);
// BD: `body` is what follows the subcode.
[[nodiscard]] std::vector<std::byte> Crywolf(std::uint8_t subcode, std::span<const std::uint8_t> body);
} // namespace Packets
} // namespace Client::Tests
