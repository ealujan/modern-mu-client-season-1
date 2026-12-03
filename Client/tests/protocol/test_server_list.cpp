#include "Protocol/Session/ServerList.h"

#include "Network/Delivery.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/NetworkPrinters.h"
#include "support/Packets.h"
#include "support/ProtocolPrinters.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

// Client::Protocol::Session, the server list: asking for it (F4 02), reading it (F4 06), choosing one (F4 03) and
// reading where to connect, with the wire bytes of 04.
namespace
{
using Client::Network::Delivery;
using Client::Network::ProtocolError;
using Client::Protocol::Session::ReadServerAddress;
using Client::Protocol::Session::ReadServerList;
using Client::Protocol::Session::ServerEntry;
using Client::Protocol::Session::WriteCreditsNotice;
using Client::Protocol::Session::WriteServerListRequest;
using Client::Protocol::Session::WriteServerSelect;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;

using ByteVector = std::vector<std::byte>;

// What the list's header measures: C2, the size, F4, 06 and the count.
constexpr std::size_t ListHeaderSize = 7;

// An entry: the code, the load and a byte that is not read.
constexpr std::size_t EntrySize = 4;

// An F4 06 list with these entries and this count, which may not match the ones it carries. The fourth byte of each
// entry is 0xEE, to see that it is not read.
ByteVector ListOf(const std::vector<ServerEntry>& entries, std::uint16_t count)
{
    const std::size_t size = ListHeaderSize + EntrySize * entries.size();
    ByteVector bytes = Bytes({0xC2, static_cast<int>(size >> 8), static_cast<int>(size & 0xFF), 0xF4, 0x06,
                              static_cast<int>(count >> 8), static_cast<int>(count & 0xFF)});
    for (const ServerEntry& entry : entries)
    {
        const ByteVector more = Bytes({entry.code & 0xFF, entry.code >> 8, entry.load, 0xEE});
        bytes.insert(bytes.end(), more.begin(), more.end());
    }
    return bytes;
}

// The request of 04: C1 04 F4 02, in clear, as 0x4c6070 builds it without the send engine.
TEST(ServerListTest, RequestsTheListInClear)
{
    const auto request = WriteServerListRequest();

    EXPECT_TRUE(SameBytes(request.packet.Bytes(), Bytes({0xC1, 0x04, 0xF4, 0x02})));
    EXPECT_EQ(request.delivery, Delivery::Clear);
}

// The credits' one (0x641203 and 0x63f9a0): C1 04 F4 06, in clear, built by hand (without the send engine or rand()).
TEST(ServerListTest, TheCreditsSendF406InClear)
{
    const auto notice = WriteCreditsNotice();

    EXPECT_TRUE(SameBytes(notice.packet.Bytes(), Bytes({0xC1, 0x04, 0xF4, 0x06})));
    EXPECT_EQ(notice.delivery, Delivery::Clear);
}

// The list from the lab's wire, as FoxAnti leaves it: one server, code 400 and load 0.
TEST(ServerListTest, ReadsTheListOfTheWireAfterFoxAnti)
{
    const auto list =
        ReadServerList(PacketOf(Bytes({0xC2, 0x00, 0x0B, 0xF4, 0x06, 0x00, 0x01, 0x90, 0x01, 0x00, 0x00})));

    ASSERT_TRUE(list.HasValue());
    ASSERT_EQ(list.Value().size(), 1u);
    EXPECT_EQ(list.Value()[0].code, 400);
    EXPECT_EQ(list.Value()[0].load, 0);
}

// Each entry in its order, with the code in little endian: 0x01A4 arrives as A4 01.
TEST(ServerListTest, ReadsEveryEntryInOrder)
{
    const std::vector<ServerEntry> entries{{0x0190, 0}, {0x0191, 2}, {0x01A4, 100}};

    const auto list = ReadServerList(PacketOf(ListOf(entries, 3)));

    ASSERT_TRUE(list.HasValue());
    ASSERT_EQ(list.Value().size(), entries.size());
    for (std::size_t k = 0; k < entries.size(); ++k)
    {
        EXPECT_EQ(list.Value()[k].code, entries[k].code) << "entrada " << k;
        EXPECT_EQ(list.Value()[k].load, entries[k].load) << "entrada " << k;
    }
}

// The count is big endian, like the C2's size: 01 00 is 256 entries, not one.
TEST(ServerListTest, TheCountIsBigEndian)
{
    const std::vector<ServerEntry> entries(256, ServerEntry{400, 0});

    const auto list = ReadServerList(PacketOf(ListOf(entries, 256)));

    ASSERT_TRUE(list.HasValue());
    EXPECT_EQ(list.Value().size(), 256u);
}

// A count that does not fit in the packet is TooShort, also when the last entry lacks one byte. FoxAnti already rejects
// it in the F4 02 (Q-C09), but the list is read alone.
TEST(ServerListTest, ACountThatDoesNotFitIsTooShort)
{
    ByteVector oneShort = ListOf({{400, 0}}, 1);
    oneShort.pop_back();
    oneShort[2] = static_cast<std::byte>(oneShort.size());

    EXPECT_EQ(ErrorOf(ReadServerList(PacketOf(ListOf({{400, 0}}, 2)))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadServerList(PacketOf(oneShort))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadServerList(PacketOf(ListOf({}, 0xFFFF)))), ProtocolError::TooShort);
}

// Without servers the list is empty, and what is left after the last entry is not read.
TEST(ServerListTest, ReadsJustTheEntriesOfTheCount)
{
    const auto empty = ReadServerList(PacketOf(ListOf({}, 0)));
    const auto first = ReadServerList(PacketOf(ListOf({{400, 0}, {401, 1}}, 1)));

    ASSERT_TRUE(empty.HasValue());
    EXPECT_TRUE(empty.Value().empty());
    ASSERT_TRUE(first.HasValue());
    ASSERT_EQ(first.Value().size(), 1u);
    EXPECT_EQ(first.Value()[0].code, 400);
}

// Only the F4 06 that FoxAnti leaves is read: not the wire's F4 02, with the count in one byte; nor an F4 06 in a C1,
// which 0x4c1860 would read shifted by one byte.
TEST(ServerListTest, OnlyReadsTheC2F406)
{
    const ByteVector wire = Bytes({0xC2, 0x00, 0x0A, 0xF4, 0x02, 0x01, 0x00, 0x00, 0x00, 0xCC});
    const ByteVector inAC1 = Bytes({0xC1, 0x0A, 0xF4, 0x06, 0x00, 0x01, 0x90, 0x01, 0x00, 0x00});
    const ByteVector otherOpcode = Bytes({0xC2, 0x00, 0x0B, 0xF3, 0x06, 0x00, 0x01, 0x90, 0x01, 0x00, 0x00});

    EXPECT_EQ(ErrorOf(ReadServerList(PacketOf(wire))), ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(ReadServerList(PacketOf(inAC1))), ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(ReadServerList(PacketOf(otherOpcode))), ProtocolError::WrongPacket);
}

// Without the whole count, or without the subcode, it is TooShort.
TEST(ServerListTest, AListWithoutItsCountIsTooShort)
{
    EXPECT_EQ(ErrorOf(ReadServerList(PacketOf(Bytes({0xC2, 0x00, 0x06, 0xF4, 0x06, 0x00})))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadServerList(PacketOf(Bytes({0xC2, 0x00, 0x04, 0xF4})))), ProtocolError::TooShort);
}

// The choice of 04, before FoxAnti: main.exe sends the list's 400, in little endian and in clear; FoxAnti turns it into
// 00 00 on the wire.
TEST(ServerListTest, SelectsAServerInClear)
{
    const auto select = WriteServerSelect(400);
    const auto other = WriteServerSelect(0x1234);

    EXPECT_TRUE(SameBytes(select.packet.Bytes(), Bytes({0xC1, 0x06, 0xF4, 0x03, 0x90, 0x01})));
    EXPECT_EQ(select.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(other.packet.Bytes(), Bytes({0xC1, 0x06, 0xF4, 0x03, 0x34, 0x12})));
}

// The reply from the lab's wire: "172.16.198.1" with four \0, and port 5D DA, which in little endian is 55901.
TEST(ServerListTest, ReadsTheAddressOfTheWire)
{
    const auto address =
        ReadServerAddress(PacketOf(Bytes({0xC1, 0x16, 0xF4, 0x03, 0x31, 0x37, 0x32, 0x2E, 0x31, 0x36, 0x2E,
                                          0x31, 0x39, 0x38, 0x2E, 0x31, 0x00, 0x00, 0x00, 0x00, 0x5D, 0xDA})));

    ASSERT_TRUE(address.HasValue());
    EXPECT_EQ(address.Value().host, "172.16.198.1");
    EXPECT_EQ(address.Value().port, 55901);
}

// The host's first 15 bytes are read, up to the first \0: a 16-byte one without \0 stays at 15, because the original
// (0x4e3341) copies pkt[4..18] to a zeroed 16-byte buffer and does not read pkt[19]; it does not run on into the port
// (Q-C07). With a \0 in the middle, it goes up to there.
TEST(ServerListTest, TheHostIsItsFirst15BytesUpToTheFirstNul)
{
    const auto full =
        ReadServerAddress(PacketOf(Bytes({0xC1, 0x16, 0xF4, 0x03, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67,
                                          0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F, 0x70, 0x01, 0x00})));
    const auto cut =
        ReadServerAddress(PacketOf(Bytes({0xC1, 0x16, 0xF4, 0x03, 0x31, 0x30, 0x2E, 0x30, 0x2E, 0x30, 0x2E,
                                          0x31, 0x00, 0x7A, 0x7A, 0x7A, 0x7A, 0x7A, 0x7A, 0x7A, 0x01, 0x00})));

    ASSERT_TRUE(full.HasValue());
    EXPECT_EQ(full.Value().host, "abcdefghijklmno");
    EXPECT_EQ(full.Value().port, 1);
    ASSERT_TRUE(cut.HasValue());
    EXPECT_EQ(cut.Value().host, "10.0.0.1");
}

// Without the whole port it is TooShort; with an extra byte, it reads the same.
TEST(ServerListTest, AnAddressWithoutItsPortIsTooShort)
{
    ByteVector address = Bytes({0xC1, 0x16, 0xF4, 0x03, 0x31, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x5D, 0xDA});
    ByteVector longer = address;
    longer.push_back(std::byte{0x00});
    longer[1] = static_cast<std::byte>(longer.size());
    address.pop_back();
    address[1] = static_cast<std::byte>(address.size());

    EXPECT_EQ(ErrorOf(ReadServerAddress(PacketOf(address))), ProtocolError::TooShort);
    EXPECT_TRUE(ReadServerAddress(PacketOf(longer)).HasValue());
}

// A host cut before its 16 bytes is TooShort, even if two bytes that could be a port remain after it; without a host,
// too.
TEST(ServerListTest, AnAddressWithAShortHostIsTooShort)
{
    EXPECT_EQ(ErrorOf(ReadServerAddress(PacketOf(Bytes({0xC1, 0x08, 0xF4, 0x03, 0x31, 0x2E, 0x5D, 0xDA})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadServerAddress(PacketOf(Bytes({0xC1, 0x04, 0xF4, 0x03})))), ProtocolError::TooShort);
}

// The reply is a C1 F4 03: a C1 F4 02 or an F1 03 is not.
TEST(ServerListTest, AnotherPacketIsNotAnAddress)
{
    EXPECT_EQ(ErrorOf(ReadServerAddress(PacketOf(Bytes({0xC1, 0x04, 0xF4, 0x02})))), ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(ReadServerAddress(PacketOf(Bytes({0xC1, 0x06, 0xF1, 0x03, 0x06, 0x00})))),
              ProtocolError::WrongPacket);
}
} // namespace
