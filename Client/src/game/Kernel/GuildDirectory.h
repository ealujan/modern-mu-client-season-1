#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

// The guilds the client knows (CL9 milestone 8; 06 § El gremio): the guild table ([0x723c58], entries at 0x787aa48),
// the members of the hero's guild just before it (0x787a5e8), the war's globals and the hero's guild. The guild
// packets write them (Guild/In/GuildReceive); the characters' drawing, the chat bubbles and the siege read them.
namespace Client::Kernel
{
// 0x447b50: the guild table ([0x723c58], entries at 0x787aa48) has room for 2000.
inline constexpr std::size_t GuildTableSize = 2000;
// 0x447b90: the 32-byte mark, unpacked into 64 nibbles (+0x16..+0x55).
inline constexpr std::size_t GuildMarkNibbles = 64;
// 0x787a5e8..0x787aa47: 80 slots of 0xe bytes, the members of the hero's guild (0x4d7b60).
inline constexpr std::size_t GuildMemberSlots = 80;
// 0x4d9940 and 0x6570b0: the +0x1f2 index without a guild (−1) and the one 0x6570b0 puts back to −1 (*inferred*: the
// guild being created).
inline constexpr std::int16_t NoGuildIndex = -1;
inline constexpr std::int16_t CreatingGuildIndex = 1999;

// A 0x58-byte entry of 0x787aa48.
struct GuildTableEntry
{
    // +0: the guild's key (0x447b00 looks it up, 0x447b50 sets it). 0x447ae0 leaves them at −1: the GS sends key 0 for
    // "no guild", and with 0 the search would find entry 0.
    std::int32_t key = -1;
    // +4..+0xc: the union name (8 bytes and its zero, 0x447b90 from the 66's pkt[9]). The bubble draws it as "<%s>"
    // (0x556dd0) and the E6 that breaks the union erases it (0x4d9b2b).
    std::array<char, 9> unionName{};
    // +0xd..+0x15: the guild name (0x447b90 from the 66's pkt[0x11]). The bubble draws it as "[%s]" and the 62 looks
    // for the rival in it (0x4d832c).
    std::array<char, 9> guildName{};
    // +0x16..+0x55: the mark in nibbles.
    std::array<std::uint8_t, GuildMarkNibbles> mark{};
};

// A 0xe-byte slot of 0x787a5e8 (0x4d7b60).
struct GuildMemberSlot
{
    // +0..+9 from the 52's entry, +0xa at 0.
    std::array<char, 11> name{};
    std::uint8_t number = 0; // +0xb
    // +0xc: with bit 7 of the 52, its low 7; without it, 0xff.
    std::uint8_t server = 0;
    std::uint8_t status = 0; // +0xd
};

struct GuildDirectory
{
    // 0x787a5e8 and 0x787aa48: the two arrays are contiguous, and the original writes to one from the other (Q-C1281).
    std::array<GuildMemberSlot, GuildMemberSlots> members{};
    std::array<GuildTableEntry, GuildTableSize> table{};
    // [0x723c58] + 4 (0x723c5c): how many entries the table has.
    std::uint32_t tableCount = 0;

    // The war. 0x576796c: at war (the 62 and the 64 turn it on, the 63 and the 53 turn it off).
    std::uint8_t warOn = 0;
    // 0x576796d: the 61 and the 62 with type 1 turn it on; the 63 turns it off.
    std::uint8_t warType = 0;
    // 0x576796e: the 62's team (pkt[0xc]).
    std::uint8_t warTeam = 0;
    // 0x5767804..0x576780c: the rival's name (8 bytes and its zero).
    std::array<char, 9> rival{};
    // 0x5767816 (the WORD the 63 sets to 0, 0x4d8958) is EventGlobals::timeValue, the F3 22's time (08 P-C201).
    // 0x57678b4 and 0x57678b8, the 64's scores, are Kernel::BattleScores (Events::EventsState::battleScores).
    // 0x6c82f0 (.data −1): the rival's index in the table.
    std::int32_t rivalIndex = -1;
    // 0x6c6498 (WORD, .data −1) and 0x6c649a (.data 0xff): the hero's guild index and rank, which the 65 copies from
    // +0x1f2 and +0x368 when the entry is the hero's (0x412120). *Static*: only 0x412140 reads them, map 30's panel
    // (the siege, CL9.5).
    std::int16_t heroGuildIndex = -1;
    std::uint8_t heroGuildStatus = 0xff;
};

// 0x447b00(key): the first entry with the key, looking from 0 up to the count inclusive (one more: with the count at
// 0, entry 0, with the key at −1 from 0x447ae0). −1 if none. Past the 2000 it stops: the original would read outside
// the table.
[[nodiscard]] inline std::optional<std::int32_t> FindGuild(const GuildDirectory& guild, std::int32_t key)
{
    for (std::size_t index = 0; index <= guild.tableCount; ++index)
    {
        if (index >= GuildTableSize)
            return std::nullopt;
        if (guild.table[index].key == key)
            return static_cast<std::int32_t>(index);
    }
    return -1;
}

// 0x447b50(key): with the count at 2000 or more, −1; otherwise, the key in the entry at the count, which goes up. The
// entry is not cleared: the names and the mark are whatever was there (zeros, in the .bss, or those from before
// 0x447ae0) until its 66 arrives. Only 0x447ae0 lowers the count.
[[nodiscard]] inline std::int32_t AddGuild(GuildDirectory& guild, std::int32_t key)
{
    if (guild.tableCount >= GuildTableSize)
        return -1;
    const std::uint32_t index = guild.tableCount;
    guild.table[index].key = key;
    ++guild.tableCount;
    return static_cast<std::int32_t>(index);
}

// 0x447ae0 (on 0x723c58): the count at 0 and the 2000 keys at −1, without touching the names or the marks. Called by
// 0x723c58's constructor (0x447a80), the accepted F1 00 (0x4c1e54), the character list (0x4c1f14) and the game entry
// (0x636935).
inline void ResetTheGuildTable(GuildDirectory& guild)
{
    guild.tableCount = 0;
    for (GuildTableEntry& entry : guild.table)
        entry.key = -1;
}

// 0x787a5e8 (the members, of 0xe) and 0x787aa48 (the table, of 0x58) are contiguous (Q-C1281): entry −1 starts at
// byte 10 of member 73's name, its +4 is byte 0 of member 74's name and its +0xd, byte 9.
inline constexpr std::size_t MemberBeforeTheTable = 74;

// A table name up to the first 0, as strcmp and sprintf read it.
template <std::size_t Size> [[nodiscard]] std::string_view GuildTextOf(const std::array<char, Size>& text)
{
    return {text.data(), static_cast<std::size_t>(std::ranges::find(text, '\0') - text.begin())};
}

// The guild (+0xd) of entry `index` as strcmp and sprintf read it: −1 gives byte 9 of member 74's name and the 0 of
// its byte 10 (+0xa, always 0). Outside the table, nullopt (the original would read other memory).
[[nodiscard]] inline std::optional<std::string_view> GuildNameAt(const GuildDirectory& guild, std::int16_t index)
{
    constexpr std::size_t NameByteBeforeTheTable = 9;
    if (index == NoGuildIndex)
    {
        const auto& name = guild.members[MemberBeforeTheTable].name;
        return std::string_view(name.data() + NameByteBeforeTheTable, name[NameByteBeforeTheTable] == '\0' ? 0 : 1);
    }
    if (index < 0 || static_cast<std::size_t>(index) >= GuildTableSize)
        return std::nullopt;
    return GuildTextOf(guild.table[static_cast<std::size_t>(index)].guildName);
}

// The union (+4) of entry `index` as strcmp reads it: −1 gives member 74's name (its bytes 0 to 9 and the 0 of +0xa).
// Outside the table, nullopt.
[[nodiscard]] inline std::optional<std::string_view> UnionNameAt(const GuildDirectory& guild, std::int16_t index)
{
    if (index == NoGuildIndex)
        return GuildTextOf(guild.members[MemberBeforeTheTable].name);
    if (index < 0 || static_cast<std::size_t>(index) >= GuildTableSize)
        return std::nullopt;
    return GuildTextOf(guild.table[static_cast<std::size_t>(index)].unionName);
}

// The character's +0x368 as its guild's master.
inline constexpr std::uint8_t GuildMasterStatus = 0x80;

// 0x42ac50(character), by its entry `index` (+0x1f2, MOVSX) and its `status` (+0x368): with the guild (+0xd) empty,
// false; not the master and with the union (+4) empty or the guild's own name, false; otherwise true. Outside the
// table, nullopt.
[[nodiscard]] inline std::optional<bool> IsMasterOrAllied(const GuildDirectory& guild, std::int16_t index,
                                                          std::uint8_t status)
{
    const auto name = GuildNameAt(guild, index);
    const auto alliance = UnionNameAt(guild, index);
    if (!name || !alliance)
        return std::nullopt;
    if (name->empty())
        return false;
    if (status == GuildMasterStatus)
        return true;
    return !alliance->empty() && *alliance != *name;
}

// The first byte of the union (+4) of entry `index`: −1 gives byte 0 of member 74's name. Outside the table, nullopt.
[[nodiscard]] inline std::optional<char> UnionByteAt(const GuildDirectory& guild, std::int16_t index)
{
    if (index == NoGuildIndex)
        return guild.members[MemberBeforeTheTable].name[0];
    if (index < 0 || static_cast<std::size_t>(index) >= GuildTableSize)
        return std::nullopt;
    return guild.table[static_cast<std::size_t>(index)].unionName[0];
}
} // namespace Client::Kernel
