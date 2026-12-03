#include "Network/Packet.h"
#include "Network/Xor32Packet.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/FrontEnd/CharacterName.h"
#include "Protocol/FrontEnd/CharacterSelect.h"

#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/SameBytes.h"
#include "support/WireCapture.h"
#include "support/WirePackets.h"
#include "Protocol/Opcodes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

// The character selection's packets against the lab's wire (support/WireCapture.h, MU_CLIENT_WIRE_DIR; CL6.3, step 2):
// the original client's F3 00 and F3 03, in clear with their XOR32, against MuRet's; and the GameServer's lists,
// without FoxAnti's 0xAA, read with ReadCharacterList. The wire carries the player's character names: the tests count,
// check lengths and slots, and compare with SameBytesWithoutValues. Each F3 03's name comes from the wire in the test,
// and is neither written nor printed.
namespace
{
using Client::Network::Packet;
using Client::Network::PacketType;
using Client::Network::Xor32Decode;
using Client::Protocol::CharacterOpcode;
using Client::Protocol::Character::ListSubcode;
using Client::Protocol::Character::SelectSubcode;
using Client::Protocol::FrontEnd::CharacterList;
using Client::Protocol::FrontEnd::EntrySize;
using Client::Protocol::FrontEnd::MaxCharacterSlot;
using Client::Protocol::FrontEnd::NameSize;
using Client::Protocol::FrontEnd::ReadCharacterList;
using Client::Protocol::FrontEnd::WriteCharacterListRequest;
using Client::Protocol::FrontEnd::WriteCharacterSelect;
using Client::Tests::CutPackets;
using Client::Tests::ParseWireCapture;
using Client::Tests::ReadFileBytes;
using Client::Tests::SameBytesWithoutValues;
using Client::Tests::Unmasked;
using Client::Tests::WireConnection;
using Client::Tests::WireDirection;

using ByteVector = std::vector<std::byte>;

constexpr std::string_view CaptureFile = "muproxy.log";

// The proxy's port in front of the lab's GameServer.
constexpr std::uint16_t GameServerPort = 55901;

// FoxAnti's mask on everything the lab's GameServer sends, and the client's, unmasked.
constexpr std::byte FoxAntiMask{0xAA};
constexpr std::byte NoMask{0x00};

// Where a C1's subcode is, and where the F3 03's name starts.
constexpr std::size_t SubcodeOffset = 3;
constexpr std::size_t SelectNameOffset = 4;

// The list header's size: C1, the size, F3, 00, pkt[4], pkt[5] and the count.
constexpr std::size_t ListHeaderSize = 7;
constexpr std::size_t ListCountOffset = 6;

// Whether `packet` is a C1 F3 with subcode `subcode`.
bool IsCharacterPacket(const Packet& packet, Client::Network::Subcode subcode)
{
    const std::span<const std::byte> bytes = packet.Bytes();
    return packet.Type() == PacketType::C1 && packet.Opcode() == CharacterOpcode && bytes.size() > SubcodeOffset &&
           Client::Network::Subcode{std::to_integer<std::uint8_t>(bytes[SubcodeOffset])} == subcode;
}

class GoldenCharacterPackets : public Client::Tests::WireDataTest
{
protected:
    void SetUp() override
    {
        WireDataTest::SetUp();
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        const auto path = WireFile(CaptureFile);
        ASSERT_TRUE(path.has_value());
        const auto file = ReadFileBytes(*path);
        ASSERT_TRUE(file.has_value()) << "no se pudo leer " << CaptureFile;
        auto parsed = ParseWireCapture(std::string_view(file->data(), file->size()));
        ASSERT_TRUE(parsed.HasValue()) << CaptureFile << ": la línea " << parsed.Error().line << " no se entiende";
        m_connections = std::move(parsed).Value();
    }

    // The packets of one direction of each GameServer connection, unmasked, in order.
    std::vector<Packet> GameServerPackets(WireDirection direction, std::byte mask) const
    {
        std::vector<Packet> packets;
        for (std::size_t index = 0; index < m_connections.size(); ++index)
        {
            if (m_connections[index].port != GameServerPort)
            {
                continue;
            }
            const std::vector<ByteVector> unmasked = Unmasked(m_connections[index].Reads(direction), mask);
            const std::vector<std::span<const std::byte>> reads(unmasked.begin(), unmasked.end());
            std::vector<Packet> cut = CutPackets(reads, index);
            packets.insert(packets.end(), std::make_move_iterator(cut.begin()), std::make_move_iterator(cut.end()));
        }
        return packets;
    }

    std::vector<WireConnection> m_connections;
};

// Each wire F3 00 is WriteCharacterListRequest's byte by byte, and each F3 03, WriteCharacterSelect's with its name:
// the XOR32 and the length are the original's.
TEST_F(GoldenCharacterPackets, TheRequestsHaveTheShapeOfTheCable)
{
    std::size_t requests = 0;
    std::size_t selects = 0;
    for (const Packet& wire : GameServerPackets(WireDirection::ClientToServer, NoMask))
    {
        const Packet clear = Xor32Decode(wire);
        if (IsCharacterPacket(clear, ListSubcode))
        {
            ++requests;
            EXPECT_TRUE(SameBytesWithoutValues(wire.Bytes(), WriteCharacterListRequest().packet.Bytes()))
                << "el F3 00 número " << requests;
        }
        else if (IsCharacterPacket(clear, SelectSubcode) && clear.Bytes().size() == SelectNameOffset + NameSize)
        {
            ++selects;
            const auto name = clear.Bytes().subspan(SelectNameOffset).first<NameSize>();
            EXPECT_TRUE(SameBytesWithoutValues(wire.Bytes(), WriteCharacterSelect(name).packet.Bytes()))
                << "el F3 03 número " << selects;
        }
    }

    EXPECT_GE(requests, 1u);
    EXPECT_EQ(selects, requests) << "un F3 03 por cada F3 00";
}

// Each list the GameServer sent reads, with one entry per 0x22 bytes, all in a slot from 0 to 4: the same length the
// original checks.
TEST_F(GoldenCharacterPackets, TheListsOfTheCableRead)
{
    std::size_t lists = 0;
    for (const Packet& packet : GameServerPackets(WireDirection::ServerToClient, FoxAntiMask))
    {
        if (!IsCharacterPacket(packet, ListSubcode))
        {
            continue;
        }
        ++lists;
        const auto list = ReadCharacterList(packet);
        ASSERT_TRUE(list.HasValue()) << "la lista número " << lists << " no se lee";
        const std::size_t count = std::to_integer<std::uint8_t>(packet.Bytes()[ListCountOffset]);
        EXPECT_EQ(packet.Bytes().size(), ListHeaderSize + EntrySize * count) << "la lista número " << lists;
        const CharacterList& read = list.Value();
        EXPECT_EQ(read.characters.size(), count) << "la lista número " << lists << " descartó una entrada";
        for (const auto& entry : read.characters)
        {
            EXPECT_LE(entry.slot, MaxCharacterSlot) << "la lista número " << lists;
        }
    }

    EXPECT_GE(lists, 1u);
}
} // namespace
