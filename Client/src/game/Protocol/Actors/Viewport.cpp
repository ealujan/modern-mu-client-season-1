#include "Protocol/Actors/Viewport.h"

#include "Core/ByteReader.h"
#include "Core/Expected.h"
#include "Network/Field.h"
#include "Network/LayoutReader.h"
#include "Network/Packet.h"
#include "Network/PacketLayout.h"
#include "Network/ProtocolError.h"
#include "Network/ReadList.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/Opcodes.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace Client::Protocol::Actors
{
namespace
{
// 0x4c886b and 0x4c92be: the C2 lists have their count at pkt[4] and their records from pkt[5].
using RecordCount = Network::Field<std::uint8_t, 4>;
// Up to the last byte each reader reads of a record: +0x28 in the 12, +0x18 in the 45, +0xc in the 13 (0x4c9d3c),
// +0x16 in the 1F (the owner) and +0x1b in the 68 (the effects).
constexpr std::size_t PlayerRecordRead = 0x29;
constexpr std::size_t TransformedRecordRead = 0x19;
constexpr std::size_t MonsterRecordRead = 0xd;
constexpr std::size_t SummonRecordRead = 0x17;
constexpr std::size_t KeySize = 2;

constexpr Network::PacketLayout PlayersLayout{
    {Network::PacketType::C2, ViewportPlayersOpcode, std::nullopt}, RecordCount::End, 0x4c8860};
constexpr Network::PacketLayout TransformedLayout{
    {Network::PacketType::C2, TransformedOpcode, std::nullopt}, RecordCount::End, 0x4c92a0};
constexpr Network::PacketLayout MonstersLayout{
    {Network::PacketType::C2, ViewportMonstersOpcode, std::nullopt}, RecordCount::End, 0x4c9c60};
constexpr Network::PacketLayout SummonsLayout{
    {Network::PacketType::C2, ViewportSummonsOpcode, std::nullopt}, RecordCount::End, 0x4ca0b0};
constexpr Network::PacketLayout ObjectsLayout{
    {Network::PacketType::C2, ViewportObjectsOpcode, std::nullopt}, RecordCount::End, 0x4e0980};

using LeaveCount = Network::Field<std::uint8_t, 3>;
constexpr Network::PacketLayout LeaveLayout{
    {Network::PacketType::C1, ViewportLeaveOpcode, std::nullopt}, LeaveCount::End, 0x4ca780};

using ShownKey = Network::Field<std::uint16_t, 3, std::endian::big>;
// pkt[5..10]: the item up to its byte 5, the last one 0x54b3a0 reads.
constexpr std::size_t ShownItemAt = 5;
constexpr std::size_t ShownItemRead = 6;
constexpr Network::PacketLayout EquipmentShownLayout{
    {Network::PacketType::C1, EquipmentShownOpcode, std::nullopt}, ShownItemAt + ShownItemRead, 0x4c8380};

using PositionKey = Network::Field<std::uint16_t, 3, std::endian::big>;
using PositionX = Network::Field<std::uint8_t, 5>;
using PositionY = Network::Field<std::uint8_t, 6>;
constexpr Network::PacketLayout PositionLayout{
    {Network::PacketType::C1, PositionOpcode, std::nullopt}, PositionY::End, 0x4c6b40};

// Nobody reads the cell at pkt[6] and pkt[7].
using CasterKey = Network::Field<std::uint16_t, 3, std::endian::big>;
using CasterMagic = Network::Field<std::uint8_t, 5>;
using TargetCount = Network::Field<std::uint8_t, 8>;
constexpr Network::PacketLayout MagicAttackCountLayout{
    {Network::PacketType::C1, MagicAttackCountOpcode, std::nullopt}, TargetCount::End, 0x4cedd0};

struct Key
{
    std::uint16_t key;
    bool isNew;
};

Key SplitKey(std::uint16_t word)
{
    return {static_cast<std::uint16_t>(word & KeyMask), (word & NewBit) != 0};
}

std::uint16_t WholeKey(std::span<const std::byte, KeySize> bytes)
{
    return Core::ByteReader(bytes).ReadU16Be().value_or(0);
}

template <std::size_t Size> void CopyInto(std::array<std::byte, Size>& out, std::span<const std::byte> bytes)
{
    std::ranges::copy(bytes.first(Size), out.begin());
}

PlayerRecord ReadPlayerRecord(std::span<const std::byte, PlayerRecordRead> record)
{
    constexpr std::size_t EquipmentOffset = 5;
    constexpr std::size_t EffectsOffset = 0x18;
    constexpr std::size_t NameOffset = 0x1c;
    constexpr std::size_t TargetOffset = 0x26;
    constexpr std::size_t DirectionOffset = 0x28;
    Core::ByteReader reader(record);
    PlayerRecord read;
    const auto [key, isNew] = SplitKey(reader.ReadU16Be().value_or(0));
    read.key = key;
    read.isNew = isNew;
    read.x = std::to_integer<std::uint8_t>(record[2]);
    read.y = std::to_integer<std::uint8_t>(record[3]);
    read.classAndState = std::to_integer<std::uint8_t>(record[4]);
    CopyInto(read.equipment, record.subspan(EquipmentOffset));
    Core::ByteReader effects(record.subspan(EffectsOffset));
    read.effects = effects.ReadU32Le().value_or(0);
    CopyInto(read.name, record.subspan(NameOffset));
    read.targetX = std::to_integer<std::uint8_t>(record[TargetOffset]);
    read.targetY = std::to_integer<std::uint8_t>(record[TargetOffset + 1]);
    read.directionAndPk = std::to_integer<std::uint8_t>(record[DirectionOffset]);
    return read;
}

TransformedRecord ReadTransformedRecord(std::span<const std::byte, TransformedRecordRead> record)
{
    constexpr std::size_t TypeOffset = 4;
    constexpr std::size_t EffectsOffset = 8;
    constexpr std::size_t NameOffset = 0xc;
    constexpr std::size_t TargetOffset = 0x16;
    constexpr std::size_t DirectionOffset = 0x18;
    Core::ByteReader reader(record);
    TransformedRecord read;
    const auto [key, isNew] = SplitKey(reader.ReadU16Be().value_or(0));
    read.key = key;
    read.isNew = isNew;
    read.x = std::to_integer<std::uint8_t>(record[2]);
    read.y = std::to_integer<std::uint8_t>(record[3]);
    Core::ByteReader type(record.subspan(TypeOffset));
    read.type = type.ReadU16Be().value_or(0);
    Core::ByteReader effects(record.subspan(EffectsOffset));
    read.effects = effects.ReadU32Le().value_or(0);
    CopyInto(read.name, record.subspan(NameOffset));
    read.targetX = std::to_integer<std::uint8_t>(record[TargetOffset]);
    read.targetY = std::to_integer<std::uint8_t>(record[TargetOffset + 1]);
    read.directionAndPk = std::to_integer<std::uint8_t>(record[DirectionOffset]);
    return read;
}

// 0x4c9c81..0x4c9cdb, then the effects (0x4c9cee), the cell, the target and the direction.
MonsterRecord ReadMonsterRecord(std::span<const std::byte, MonsterRecordRead> record)
{
    constexpr std::size_t EffectsOffset = 4;
    constexpr std::size_t CellOffset = 8;
    constexpr std::size_t TargetOffset = 0xa;
    constexpr std::size_t DirectionOffset = 0xc;
    constexpr std::uint8_t TypeHighMask = 3;
    Core::ByteReader reader(record);
    MonsterRecord read;
    const auto [key, isNew] = SplitKey(reader.ReadU16Be().value_or(0));
    read.key = key;
    read.isNew = isNew;
    read.typeHigh = std::to_integer<std::uint8_t>(record[2]);
    read.type =
        static_cast<std::uint16_t>((read.typeHigh & TypeHighMask) << 8 | std::to_integer<std::uint8_t>(record[3]));
    Core::ByteReader effects(record.subspan(EffectsOffset));
    read.effects = effects.ReadU32Le().value_or(0);
    read.x = std::to_integer<std::uint8_t>(record[CellOffset]);
    read.y = std::to_integer<std::uint8_t>(record[CellOffset + 1]);
    read.targetX = std::to_integer<std::uint8_t>(record[TargetOffset]);
    read.targetY = std::to_integer<std::uint8_t>(record[TargetOffset + 1]);
    read.direction = std::to_integer<std::uint8_t>(record[DirectionOffset]);
    return read;
}

// 0x4ca0d7..0x4ca10c, the type (0x4ca547) and the owner (0x4ca132).
SummonRecord ReadSummonRecord(std::span<const std::byte, SummonRecordRead> record)
{
    constexpr std::size_t TypeOffset = 2;
    constexpr std::size_t EffectsOffset = 4;
    constexpr std::size_t CellOffset = 8;
    constexpr std::size_t TargetOffset = 0xa;
    constexpr std::size_t DirectionOffset = 0xc;
    constexpr std::size_t OwnerOffset = 0xd;
    Core::ByteReader reader(record);
    SummonRecord read;
    const auto [key, isNew] = SplitKey(reader.ReadU16Be().value_or(0));
    read.key = key;
    read.isNew = isNew;
    Core::ByteReader type(record.subspan(TypeOffset));
    read.type = type.ReadU16Be().value_or(0);
    Core::ByteReader effects(record.subspan(EffectsOffset));
    read.effects = effects.ReadU32Le().value_or(0);
    read.x = std::to_integer<std::uint8_t>(record[CellOffset]);
    read.y = std::to_integer<std::uint8_t>(record[CellOffset + 1]);
    read.targetX = std::to_integer<std::uint8_t>(record[TargetOffset]);
    read.targetY = std::to_integer<std::uint8_t>(record[TargetOffset + 1]);
    read.directionAndPk = std::to_integer<std::uint8_t>(record[DirectionOffset]);
    CopyInto(read.owner, record.subspan(OwnerOffset));
    return read;
}

// 0x4e09a4..0x4e09b9.
ObjectRecord ReadObjectRecord(std::span<const std::byte, ObjectRecordSize> record)
{
    constexpr std::size_t KeyOffset = 3;
    constexpr std::size_t CellOffset = 5;
    constexpr std::size_t EquipmentOffset = 7;
    constexpr std::size_t EffectsOffset = 0x18;
    ObjectRecord read;
    read.kind = std::to_integer<std::uint8_t>(record[0]);
    read.classOrTypeHigh = std::to_integer<std::uint8_t>(record[1]);
    read.typeLow = std::to_integer<std::uint8_t>(record[2]);
    Core::ByteReader key(record.subspan(KeyOffset));
    read.key = static_cast<std::uint16_t>(key.ReadU16Be().value_or(0) & KeyMask);
    read.x = std::to_integer<std::uint8_t>(record[CellOffset]);
    read.y = std::to_integer<std::uint8_t>(record[CellOffset + 1]);
    CopyInto(read.equipment, record.subspan(EquipmentOffset));
    Core::ByteReader effects(record.subspan(EffectsOffset));
    read.effects = effects.ReadU32Le().value_or(0);
    return read;
}

template <std::size_t Size, std::size_t Read, typename ReadOne>
auto ReadRecords(Network::LayoutReader& reader, ReadOne readOne)
{
    return Network::ReadList<Size, Read>(reader, RecordCount::End, reader.Read<RecordCount>(), readOne);
}

// The GameServer 0.97's records of the 12 and the 45 (PMSG_VIEWPORTCREATE and PMSG_VIEWPORTCREATE_CHANGE).
constexpr std::size_t ShortPlayerSize = 32;
constexpr std::size_t ShortTransformedSize = 22;
constexpr std::size_t ShortEquipmentSize = 10;

// The 0.97's hand is one byte, the group in its three high bits, and 0xff is empty. The client's is twelve bits: the
// low byte apart and, in the high nibble of another, twice the group.
struct WideHand
{
    std::byte low{0xff};
    std::byte high{0xf0};
};

WideHand WidenTheHand(std::byte hand)
{
    constexpr std::byte Empty{0xff};
    constexpr std::byte IndexMask{0x1f};
    constexpr std::byte GroupMask{0xe0};
    return hand == Empty ? WideHand{} : WideHand{.low = hand & IndexMask, .high = hand & GroupMask};
}

// The nibble that makes a body part's index in the client nine bits: the 0.97 only has five, and 0x1f, its empty one,
// has to come out as the client's 0x1ff.
std::byte ExtendThePart(std::byte lowNibble, bool highBit)
{
    constexpr std::byte Full{0x0f};
    return highBit && lowNibble == Full ? Full : std::byte{0};
}

// The ten bytes of the 0.97 (the hands, the parts' low nibbles with the wings and the pet, the levels, the parts' high
// bits and the excellent ones) in the places 0x5139f0 reads. The set's bits and the later pets do not exist there.
std::array<std::byte, FrontEnd::EquipmentSize> WidenTheEquipment(std::span<const std::byte, ShortEquipmentSize> worn)
{
    constexpr std::size_t FirstPartByte = 2;
    constexpr std::size_t HighBitsByte = 8;
    constexpr std::size_t RightHighByte = 11;
    constexpr std::size_t LeftHighByte = 12;
    std::array<std::byte, FrontEnd::EquipmentSize> wide{};
    std::ranges::copy(worn, wide.begin());
    const WideHand right = WidenTheHand(worn[0]);
    const WideHand left = WidenTheHand(worn[1]);
    wide[0] = right.low;
    wide[1] = left.low;
    const auto part = [worn](std::size_t index)
    {
        const std::byte both = worn[FirstPartByte + index / 2];
        const std::byte nibble = index % 2 == 0 ? both >> 4 : both & std::byte{0x0f};
        return ExtendThePart(nibble, (worn[HighBitsByte] & (std::byte{0x80} >> index)) != std::byte{0});
    };
    wide[RightHighByte] = right.high;
    wide[LeftHighByte] = left.high | part(0);
    wide[LeftHighByte + 1] = part(1) << 4 | part(2);
    wide[LeftHighByte + 2] = part(3) << 4 | part(4);
    return wide;
}

PlayerRecord ReadShortPlayerRecord(std::span<const std::byte, ShortPlayerSize> record)
{
    constexpr std::size_t EquipmentOffset = 5;
    constexpr std::size_t EffectsOffset = 0x10;
    constexpr std::size_t NameOffset = 0x12;
    constexpr std::size_t TargetOffset = 0x1c;
    constexpr std::size_t DirectionOffset = 0x1e;
    const auto [key, isNew] = SplitKey(WholeKey(record.first<KeySize>()));
    PlayerRecord read{.key = key,
                      .isNew = isNew,
                      .x = std::to_integer<std::uint8_t>(record[2]),
                      .y = std::to_integer<std::uint8_t>(record[3]),
                      .classAndState = std::to_integer<std::uint8_t>(record[4]),
                      .equipment = WidenTheEquipment(record.subspan<EquipmentOffset, ShortEquipmentSize>()),
                      .effects = Core::ByteReader(record.subspan(EffectsOffset)).ReadU16Le().value_or(0),
                      .targetX = std::to_integer<std::uint8_t>(record[TargetOffset]),
                      .targetY = std::to_integer<std::uint8_t>(record[TargetOffset + 1]),
                      .directionAndPk = std::to_integer<std::uint8_t>(record[DirectionOffset])};
    CopyInto(read.name, record.subspan(NameOffset));
    return read;
}

TransformedRecord ReadShortTransformedRecord(std::span<const std::byte, ShortTransformedSize> record)
{
    constexpr std::size_t TypeOffset = 4;
    constexpr std::size_t EffectsOffset = 6;
    constexpr std::size_t NameOffset = 8;
    constexpr std::size_t TargetOffset = 0x12;
    constexpr std::size_t DirectionOffset = 0x14;
    constexpr std::size_t CutEffectsOffset = 8;
    constexpr std::size_t CutNameOffset = 0xc;
    // The shortest name a character can have. As the client's effects, its four bytes would have bits nobody uses.
    constexpr std::size_t ShortestName = 4;
    constexpr std::byte FirstLetter{0x21};
    const auto [key, isNew] = SplitKey(WholeKey(record.first<KeySize>()));
    TransformedRecord read{.key = key,
                           .isNew = isNew,
                           .x = std::to_integer<std::uint8_t>(record[2]),
                           .y = std::to_integer<std::uint8_t>(record[3])};
    // The server writes the type in one byte, the client's high one: its DLL moves the first record's to the low one.
    const auto typeHigh = std::to_integer<std::uint8_t>(record[TypeOffset]);
    const auto typeLow = std::to_integer<std::uint8_t>(record[TypeOffset + 1]);
    read.type = typeLow == 0 ? typeHigh : static_cast<std::uint16_t>(typeHigh << 8 | typeLow);
    if (std::ranges::all_of(record.subspan<NameOffset, ShortestName>(),
                            [](std::byte letter) { return letter >= FirstLetter; }))
    {
        read.effects = Core::ByteReader(record.subspan(EffectsOffset)).ReadU16Le().value_or(0);
        CopyInto(read.name, record.subspan(NameOffset));
        read.targetX = std::to_integer<std::uint8_t>(record[TargetOffset]);
        read.targetY = std::to_integer<std::uint8_t>(record[TargetOffset + 1]);
        read.directionAndPk = std::to_integer<std::uint8_t>(record[DirectionOffset]);
        return read;
    }
    read.effects = Core::ByteReader(record.subspan(CutEffectsOffset)).ReadU32Le().value_or(0);
    CopyInto(read.name, record.subspan(CutNameOffset));
    read.targetX = read.x;
    read.targetY = read.y;
    return read;
}

// A C2 that is exactly its count of records of `Size` bytes, and at least one; if not, WrongPacket.
template <std::size_t Size, typename ReadOne>
auto ReadExactRecords(const Network::Packet& packet, const Network::PacketLayout& layout, ReadOne readOne)
    -> Network::ProtocolResult<decltype(ReadRecords<Size, Size>(std::declval<Network::LayoutReader&>(), readOne))>
{
    auto opened = Network::LayoutReader::Open(packet, layout);
    if (!opened.HasValue())
        return Core::Unexpected(opened.Error());
    Network::LayoutReader& reader = opened.Value();
    const std::size_t count = reader.Read<RecordCount>();
    if (count == 0 || reader.Size() != RecordCount::End + count * Size)
        return Core::Unexpected(Network::ProtocolError::WrongPacket);
    return reader.Finish(ReadRecords<Size, Size>(reader, readOne));
}
} // namespace

Core::Expected<Players, Network::ProtocolError> ReadPlayers(const Network::Packet& packet)
{
    return Network::ReadPacket(packet, PlayersLayout,
                               [&packet](Network::LayoutReader& reader)
                               {
                                   const std::span<const std::byte> bytes = packet.Bytes();
                                   return Players{
                                       ReadRecords<PlayerRecordSize, PlayerRecordRead>(reader, ReadPlayerRecord),
                                       std::vector<std::byte>(bytes.begin(), bytes.end())};
                               });
}

Core::Expected<Players, Network::ProtocolError> ReadShortPlayers(const Network::Packet& packet)
{
    auto records = ReadExactRecords<ShortPlayerSize>(packet, PlayersLayout, ReadShortPlayerRecord);
    if (!records.HasValue())
        return Core::Unexpected(records.Error());
    const std::span<const std::byte> bytes = packet.Bytes();
    return Players{std::move(records).Value(), std::vector<std::byte>(bytes.begin(), bytes.end())};
}

Core::Expected<Transformed, Network::ProtocolError> ReadShortTransformed(const Network::Packet& packet)
{
    auto records = ReadExactRecords<ShortTransformedSize>(packet, TransformedLayout, ReadShortTransformedRecord);
    if (!records.HasValue())
        return Core::Unexpected(records.Error());
    return Transformed{std::move(records).Value()};
}

Core::Expected<Leave, Network::ProtocolError> ReadLeave(const Network::Packet& packet)
{
    return Network::ReadPacket(
        packet, LeaveLayout, [](Network::LayoutReader& reader)
        { return Leave{Network::ReadList<KeySize>(reader, LeaveCount::End, reader.Read<LeaveCount>(), WholeKey)}; });
}

Core::Expected<Transformed, Network::ProtocolError> ReadTransformed(const Network::Packet& packet)
{
    return Network::ReadPacket(packet, TransformedLayout,
                               [](Network::LayoutReader& reader) {
                                   return Transformed{ReadRecords<TransformedRecordSize, TransformedRecordRead>(
                                       reader, ReadTransformedRecord)};
                               });
}

Core::Expected<EquipmentShown, Network::ProtocolError> ReadEquipmentShown(const Network::Packet& packet)
{
    return Network::ReadPacket(packet, EquipmentShownLayout,
                               [](Network::LayoutReader& reader)
                               {
                                   EquipmentShown shown{.key = reader.Read<ShownKey>()};
                                   std::ranges::copy(reader.Bytes(ShownItemAt, ShownItemRead), shown.item.begin());
                                   return shown;
                               });
}

Core::Expected<Position, Network::ProtocolError> ReadPosition(const Network::Packet& packet)
{
    return Network::ReadPacket(
        packet, PositionLayout, [](Network::LayoutReader& reader)
        { return Position{reader.Read<PositionKey>(), reader.Read<PositionX>(), reader.Read<PositionY>()}; });
}

Core::Expected<Monsters, Network::ProtocolError> ReadMonsters(const Network::Packet& packet)
{
    return Network::ReadPacket(
        packet, MonstersLayout, [](Network::LayoutReader& reader)
        { return Monsters{ReadRecords<MonsterRecordSize, MonsterRecordRead>(reader, ReadMonsterRecord)}; });
}

Core::Expected<Summons, Network::ProtocolError> ReadSummons(const Network::Packet& packet)
{
    return Network::ReadPacket(
        packet, SummonsLayout, [](Network::LayoutReader& reader)
        { return Summons{ReadRecords<SummonRecordSize, SummonRecordRead>(reader, ReadSummonRecord)}; });
}

Core::Expected<Objects, Network::ProtocolError> ReadObjects(const Network::Packet& packet)
{
    return Network::ReadPacket(
        packet, ObjectsLayout, [](Network::LayoutReader& reader)
        { return Objects{ReadRecords<ObjectRecordSize, ObjectRecordSize>(reader, ReadObjectRecord)}; });
}

Core::Expected<MagicAttackCount, Network::ProtocolError> ReadMagicAttackCount(const Network::Packet& packet)
{
    return Network::ReadPacket(
        packet, MagicAttackCountLayout,
        [](Network::LayoutReader& reader)
        {
            return MagicAttackCount{
                .key = reader.Read<CasterKey>(),
                .magic = reader.Read<CasterMagic>(),
                .targets = Network::ReadList<KeySize>(reader, TargetCount::End, reader.Read<TargetCount>(), WholeKey)};
        });
}
} // namespace Client::Protocol::Actors
