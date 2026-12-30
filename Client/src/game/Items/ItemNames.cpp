#include "Core/TextCodec.h"
#include "Items/ItemNames.h"

#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Tables/ItemCode.h"
#include "Tables/ItemRecord.h"
#include "Tables/ItemTable.h"
#include "Items/HudItems.h"
#include "Monsters/NpcNames.h"
#include "Ui/GameText.h"
#include "Crt/SprintfFormat.h"
#include "Tables/TextIndex.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <span>

namespace Client::Items
{
namespace
{
namespace Codes = Tables::ItemCodes;
using Tables::ItemCodeOf;
using Tables::ItemGroup;

// How a case of 0x5b1c70 writes: the record's name ("%s"), a Text.bmd text as "%s", a text with the name after it
// ("%s %s"), a text as the format with no arguments (sprintf(buffer, text)) or nothing.
enum class NameKind : std::uint8_t
{
    None,
    Record,
    Text,
    TextAndRecord,
    TextAsFormat,
};

struct NameCase
{
    NameKind kind = NameKind::None;
    std::size_t text = 0;
};

constexpr NameCase Nothing{};
constexpr NameCase Record{.kind = NameKind::Record};
constexpr NameCase Text(std::size_t text)
{
    return NameCase{.kind = NameKind::Text, .text = text};
}
constexpr NameCase TextAndRecord(std::size_t text)
{
    return NameCase{.kind = NameKind::TextAndRecord, .text = text};
}
constexpr NameCase TextAsFormat(std::size_t text)
{
    return NameCase{.kind = NameKind::TextAsFormat, .text = text};
}

// The types with one name per level, from level 0 on; past the end, nothing.
struct LeveledName
{
    Tables::ItemCode type{};
    std::array<NameCase, 5> levels{};
};

constexpr std::array<LeveledName, 9> LeveledNames{{
    // 0x5b1ca1..0x5b1d24.
    {.type = Codes::ScrollOfTheEmperor, .levels = {Record, Text(906), Nothing, Nothing, Nothing}},
    {.type = Codes::BrokenSword, .levels = {Record, Text(907), Nothing, Nothing, Nothing}},
    // 0x5b1ebf.. (0x5b22e8): the stat fruit boxes.
    {.type = Codes::Fruit,
     .levels = {TextAndRecord(168), TextAndRecord(169), TextAndRecord(167), TextAndRecord(166), TextAndRecord(1900)}},
    // 0x5b1f5a.
    {.type = Codes::BlueFeather, .levels = {Record, Text(1235), Nothing, Nothing, Nothing}},
    // 0x5b1f9c.
    {.type = Codes::Spirit, .levels = {TextAndRecord(1187), TextAndRecord(1214), Nothing, Nothing, Nothing}},
    // 0x5b1fe4.. (0x5b22fc).
    {.type = Codes::Rena, .levels = {Record, Text(810), Text(1098), Text(1290), Nothing}},
    // 0x5b2079.. (0x5b230c).
    {.type = Codes::WizardsRing, .levels = {Record, Text(922), Text(928), Text(929), Nothing}},
    // 0x5b20ef.
    {.type = Codes::Ale, .levels = {Record, Text(108), Nothing, Nothing, Nothing}},
    // 0x5b1d39..0x5b1da7: level 2 stops (below).
    {.type = Codes::Heart, .levels = {Text(100), Text(101), Nothing, Nothing, Nothing}},
}};

// 0x1c0b, the box of luck, from level 0 to 15 (0x5b1da8.., the table 0x5b22a8): from 8 to 12, the 115 with level − 7.
constexpr Tables::ItemCode BoxOfLuck = Codes::BoxOfLuck;
constexpr std::array<NameCase, 16> BoxOfLuckNames{
    Record,  Text(105), Text(106), Text(107), Nothing, Text(109),         Text(110),          Text(111),
    Nothing, Nothing,   Nothing,   Nothing,   Nothing, TextAsFormat(117), TextAsFormat(1650), TextAsFormat(1651)};
constexpr std::int32_t FirstPlusBox = 8;
constexpr std::int32_t LastPlusBox = 12;
constexpr std::int32_t PlusBoxBase = 7;
constexpr std::size_t PlusBoxText = Tables::Texts::BoxOfKundunText;

// 0x5b2131: "%s %s" with texts 738 and 102.
constexpr Tables::ItemCode Type180b = Codes::OrbOfSummoning;
constexpr std::size_t Type180bFirst = 738;
constexpr std::size_t Type180bSecond = 102;

std::optional<NameCase> FixedCase(Tables::ItemCode type, std::int32_t level)
{
    for (const LeveledName& named : LeveledNames)
    {
        if (named.type != type)
            continue;
        if (level < 0 || static_cast<std::size_t>(level) >= named.levels.size())
            return Nothing;
        return named.levels[static_cast<std::size_t>(level)];
    }
    // 0x5b1c96..0x5b1d38 and 0x5b205a, 0x5b2155..0x5b21a5: only the name, with any level.
    if (type == Codes::TearOfElf || type == Codes::SoulShardOfWizard || type == ItemCodeOf(ItemGroup::Potions, 32) ||
        type == ItemCodeOf(ItemGroup::Potions, 33) || type == ItemCodeOf(ItemGroup::Potions, 34))
        return Record;
    if (type == Codes::AbsoluteWeaponOfArchangel)
        return Text(809);
    if (type == BoxOfLuck)
    {
        if (level < 0 || level > 15)
            return Nothing;
        return BoxOfLuckNames[static_cast<std::size_t>(level)];
    }
    return std::nullopt;
}

Core::Expected<std::string_view, std::string> TextOf(const Tables::TextTable* texts, std::size_t index)
{
    const std::optional<std::string_view> text = Ui::TextAt(texts, index);
    if (!text)
        return Core::Unexpected(std::format("0x5b1c70: falta el texto {} de Text.bmd", index));
    return *text;
}
// 0x6c9338..0x6c934f of the c32bbd5f: the six rings' monsters.
constexpr std::array<std::uint32_t, 6> TransformationMonsters{0x2, 0x7, 0xe, 0x8, 0x9, 0x29};
constexpr Tables::ItemCode TransformationRing = Codes::TransformationRing;
constexpr std::size_t TransformationRingText = Tables::Texts::TransformationRingText;

// 0x6c9350..0x6c9737 of the c32bbd5f: the ticket's ten prizes, 100 bytes each, each up to its '\0' (EUC-KR). From 0
// to 9: 히딩크 고향 여행권, 펜티엄4 컴퓨터, 디지탈카메라, 로지텍 무선 마우스+키보드 세트, 256M 램, 6개월 잡지 구독권,
// 문화상품권(만원), 뮤 머그컵, 뮤 T셔츠 and 뮤 10시간 무료이용권. No code writes them: only 0x5b1d60 and 0x5b3835 read
// them.
constexpr std::array<std::string_view, 10> EventTicketPrizes{
    "\xc8\xf7\xb5\xf9\xc5\xa9 \xb0\xed\xc7\xe2 \xbf\xa9\xc7\xe0\xb1\xc7",
    "\xc6\xe6\xc6\xbc\xbe\xf6"
    "4 \xc4\xc4\xc7\xbb\xc5\xcd",
    "\xb5\xf0\xc1\xf6\xc5\xbb\xc4\xab\xb8\xde\xb6\xf3",
    "\xb7\xce\xc1\xf6\xc5\xd8 \xb9\xab\xbc\xb1 \xb8\xb6\xbf\xec\xbd\xba+\xc5\xb0\xba\xb8\xb5\xe5 \xbc\xbc\xc6\xae",
    "256M \xb7\xa5",
    "6\xb0\xb3\xbf\xf9 \xc0\xe2\xc1\xf6 \xb1\xb8\xb5\xb6\xb1\xc7",
    "\xb9\xae\xc8\xad\xbb\xf3\xc7\xb0\xb1\xc7(\xb8\xb8\xbf\xf8)",
    "\xb9\xc2 \xb8\xd3\xb1\xd7\xc4\xc5",
    "\xb9\xc2 T\xbc\xc5\xc3\xf7",
    "\xb9\xc2 10\xbd\xc3\xb0\xa3 \xb9\xab\xb7\xe1\xc0\xcc\xbf\xeb\xb1\xc7",
};
constexpr Tables::ItemCode EventTicket = Codes::Heart;
constexpr std::int32_t EventTicketTableLevel = 2;

// 0x5b21b6..0x5b21e9: the records of 0x7681eb8 with the monster's type, without stopping at the first.
bool HasTheMonster(const Monsters::NpcNameTable& table, std::uint32_t monster)
{
    return std::ranges::any_of(table, [monster](const Monsters::NpcName& entry)
                               { return std::uint32_t{entry.type} == monster; });
}

Core::Expected<std::string, std::string> TransformationRingName(const Tables::TextTable* texts,
                                                                const Monsters::NpcNameTable* npcNames,
                                                                std::int32_t level, Core::TextEncoding data)
{
    if (npcNames == nullptr)
        return Core::Unexpected(std::string("0x5b21a6: el nombre del anillo de transformación lee los monstruos de "
                                            "0x7681eb8 y no están"));
    // With none, the buffer stays unwritten.
    std::string name;
    const std::optional<std::uint32_t> monster = TransformationMonsterOf(level);
    if (!monster)
        return name;
    for (std::size_t index = 0; index < npcNames->size(); ++index)
    {
        // 0x5b21c2..0x5b21ca: the type's word, unsigned, against the level's dword, which is read again.
        if (std::uint32_t{(*npcNames)[index].type} != *monster)
            continue;
        // 0x5b21cc..0x5b21d8: sprintf(buffer, "%s %s" (0x6c9998), the record's +2, the 103 (0x76c4a90)).
        const auto text = TextOf(texts, TransformationRingText);
        if (!text.HasValue())
            return Core::Unexpected(text.Error());
        const std::string record = Monsters::NpcNameAt(*npcNames, index);
        const std::string shown = Core::Decode(data, std::as_bytes(std::span(record)));
        name = Crt::Sprintf("%s %s", std::string_view(shown), text.Value());
    }
    return name;
}
} // namespace

std::string_view EventTicketPrizeOf(std::uint32_t index)
{
    if (index >= EventTicketPrizes.size())
        return {};
    return EventTicketPrizes[index];
}

std::optional<std::uint32_t> TransformationMonsterOf(std::int32_t level)
{
    if (level < 0 || static_cast<std::size_t>(level) >= TransformationMonsters.size())
        return std::nullopt;
    return TransformationMonsters[static_cast<std::size_t>(level)];
}

namespace
{
// 0x5b1c76..0x5b1c8d: the Item.bmd record (ECX), which the cases with the name and the ticket read.
Core::Expected<Tables::ItemRecord, std::string> RecordOf(const Tables::ItemTable* items, Tables::ItemCode type)
{
    if (items == nullptr)
        return Core::Unexpected(std::string("0x5b1c76: lee *[0x7758550] (Item.bmd) y no está cargado"));
    const auto record = Tables::ItemRecordAt(*items, Tables::Word(type));
    if (!record)
        return Core::Unexpected(std::format("0x5b1c76: el tipo {:#x} lee fuera de Item.bmd", Number(type)));
    return *record;
}

Core::Expected<std::string, std::string> RecordName(const Tables::ItemTable* items, Tables::ItemCode type)
{
    const auto record = RecordOf(items, type);
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    return ItemRecordName(record.Value());
}

// 0x5b1d52..0x5b1d6e: the level 2 ticket, sprintf(buffer, "%s" (0x6c98f0), 0x6c9350 + byte [ECX + 0x2d] · 100).
Core::Expected<std::string, std::string> EventTicketName(const Tables::ItemTable* items, Tables::ItemCode type)
{
    const auto record = RecordOf(items, type);
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    // 0x5b1d54: the ticket keeps its prize where the other items keep their durability.
    return Core::DecodeWindows1252(EventTicketPrizeOf(record.Value().Durability()));
}

Core::Expected<std::string, std::string> Type180bName(const Tables::TextTable* texts)
{
    const auto first = TextOf(texts, Type180bFirst);
    const auto second = TextOf(texts, Type180bSecond);
    if (!first.HasValue())
        return Core::Unexpected(first.Error());
    if (!second.HasValue())
        return Core::Unexpected(second.Error());
    return Crt::Sprintf("%s %s", first.Value(), second.Value());
}

Core::Expected<std::string, std::string> FixedName(const Tables::ItemTable* items, const Tables::TextTable* texts,
                                                   Tables::ItemCode type, const NameCase& fixed)
{
    switch (fixed.kind)
    {
    case NameKind::None:
        return std::string{};
    case NameKind::Record:
        return RecordName(items, type);
    case NameKind::Text:
    case NameKind::TextAsFormat:
    {
        const auto text = TextOf(texts, fixed.text);
        if (!text.HasValue())
            return Core::Unexpected(text.Error());
        return fixed.kind == NameKind::Text ? std::string(text.Value()) : Crt::Sprintf(text.Value());
    }
    case NameKind::TextAndRecord:
    {
        const auto text = TextOf(texts, fixed.text);
        if (!text.HasValue())
            return Core::Unexpected(text.Error());
        const auto name = RecordName(items, type);
        if (!name.HasValue())
            return name;
        return Crt::Sprintf("%s %s", text.Value(), std::string_view(name.Value()));
    }
    }
    return std::string{};
}
} // namespace

Core::Expected<std::string, std::string> ItemNameOf(const Tables::ItemTable* items, const Tables::TextTable* texts,
                                                    const Monsters::NpcNameTable* npcNames, Tables::ItemCode type,
                                                    std::int32_t level, Core::TextEncoding data)
{
    if (type == TransformationRing)
        return TransformationRingName(texts, npcNames, level, data);
    if (type == EventTicket && level == EventTicketTableLevel)
        return EventTicketName(items, type);
    if (type == Type180b)
        return Type180bName(texts);
    if (type == BoxOfLuck && level >= FirstPlusBox && level <= LastPlusBox)
    {
        const auto text = TextOf(texts, PlusBoxText);
        if (!text.HasValue())
            return Core::Unexpected(text.Error());
        return Crt::Sprintf("%s +%d", text.Value(), level - PlusBoxBase);
    }
    if (const std::optional<NameCase> fixed = FixedCase(type, level))
        return FixedName(items, texts, type, *fixed);
    // 0x5b21f0..0x5b22a3: the others (also 0x1803..0x1806 and 0x13, 0x812, 0xa0a and 0x40d, which do the same): the
    // name and, with a level, " +level".
    auto name = RecordName(items, type);
    if (!name.HasValue() || level == 0)
        return name;
    return Crt::Sprintf("%s +%d", std::string_view(name.Value()), level);
}

bool ItemNameIsWritten(Tables::ItemCode type, std::int32_t level, const Monsters::NpcNameTable* npcNames)
{
    if (type == TransformationRing && npcNames != nullptr)
    {
        const std::optional<std::uint32_t> monster = TransformationMonsterOf(level);
        return monster && HasTheMonster(*npcNames, *monster);
    }
    // The 0x180b, the 0x1c0b boxes from 8 to 12 and the 0x1c0c of level 2 (0x5b1d52) write before the table.
    if (type == Type180b || (type == BoxOfLuck && level >= FirstPlusBox && level <= LastPlusBox) ||
        (type == EventTicket && level == EventTicketTableLevel))
        return true;
    const std::optional<NameCase> fixed = FixedCase(type, level);
    return !fixed || fixed->kind != NameKind::None;
}
} // namespace Client::Items
