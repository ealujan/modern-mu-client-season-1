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
    // Not 0: a 1C with gate 0 moves the hero without changing the map.
    std::uint8_t gate = 1;
};

namespace Packets
{
// A record of B3; the three bytes the client keeps without reading stay at 0.
struct NpcRecordFields
{
    std::uint32_t type = 0;
    std::uint32_t index = 0;
    std::uint32_t defense = 0;
    std::uint32_t recovery = 0;
    std::uint32_t maxLife = 0;
    std::uint32_t life = 0;
    std::uint8_t alive = 0;
};

// A guild of B4, with a name of up to 8 bytes.
struct SiegeGuildFields
{
    std::string_view name;
    std::uint32_t marks = 0;
    std::uint8_t first = 0;
    std::uint8_t second = 0;
};

// A guild of B5, with a name of up to 8 bytes.
struct RegisteredGuildFields
{
    std::uint8_t first = 0;
    std::uint8_t second = 0;
    std::string_view name;
};

// A point of B6.
struct MinimapPointFields
{
    std::uint8_t x = 0;
    std::uint8_t y = 0;
};

// A member of BB.
struct MinimapMemberFields
{
    std::uint8_t index = 0;
    std::uint8_t x = 0;
    std::uint8_t y = 0;
};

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
// B3, B4, B5 and B6 are lists behind a C2 header, with their count in a little-endian dword.
[[nodiscard]] std::vector<std::byte> NpcList(std::uint8_t result, std::span<const NpcRecordFields> records);
[[nodiscard]] std::vector<std::byte> SiegeGuildList(std::uint8_t result, std::span<const SiegeGuildFields> guilds);
[[nodiscard]] std::vector<std::byte> RegisteredGuildList(std::uint8_t result,
                                                         std::span<const RegisteredGuildFields> guilds);
[[nodiscard]] std::vector<std::byte> MinimapPoints(std::span<const MinimapPointFields> points);
// BB: up to 255 members.
[[nodiscard]] std::vector<std::byte> MinimapMembers(std::span<const MinimapMemberFields> members);
// B8 01.
[[nodiscard]] std::vector<std::byte> KillCount(std::uint8_t value);
} // namespace Packets
} // namespace Client::Tests
