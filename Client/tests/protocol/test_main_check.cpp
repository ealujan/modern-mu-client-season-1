#include "Network/Xor32Packet.h"
#include "Protocol/Session/MainCheck.h"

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
#include <string>
#include <vector>

// Client::Protocol::Session, the executable's checksum: the GameServer's 03 and its reply (04, "La suma del ejecutable
// (03)"; Q-C319). The expected values come from a register-by-register transliteration of 0x4ad400 and 0x4ad3d0 (ASM
// c32bbd5f), apart from MuRet's code.
namespace
{
using Client::Network::Delivery;
using Client::Network::ProtocolError;
using Client::Protocol::Outgoing;
using Client::Protocol::Session::MainCheckFileName;
using Client::Protocol::Session::MainCheckSum;
using Client::Protocol::Session::MainCheckTable;
using Client::Protocol::Session::ReadMainCheckKey;
using Client::Protocol::Session::WriteMainCheckReply;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;

// 0x4e1846: the key is the u16 at pkt[4..5]; pkt[3] is the padding of the GS's struct and is not looked at.
TEST(MainCheckTest, ReadsTheKeyAfterThePadding)
{
    const auto key = ReadMainCheckKey(PacketOf(Bytes({0xC1, 0x06, 0x03, 0x5A, 0x79, 0xB4})));

    ASSERT_TRUE(key.HasValue());
    EXPECT_EQ(key.Value(), 0xB479);
}

// Without the key it is TooShort (the original reads it anyway, from its buffer), and another opcode, WrongPacket.
TEST(MainCheckTest, OnlyAC103WithItsKeyIsAKey)
{
    EXPECT_EQ(ErrorOf(ReadMainCheckKey(PacketOf(Bytes({0xC1, 0x05, 0x03, 0x00, 0x79})))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadMainCheckKey(PacketOf(Bytes({0xC1, 0x06, 0x0E, 0x00, 0x79, 0xB4})))),
              ProtocolError::WrongPacket);
}

// The key the GS builds (EncryptCheckSumKey: the table in bits 0..3 and 6..15, six bits of rand() in 4..9 and the XOR
// with 0xB479) always goes back to its table, with any of the 64 rand() values.
TEST(MainCheckTest, TheTableComesBackFromEveryKeyOfTheGameServer)
{
    for (std::uint32_t table = 0; table < 1024; ++table)
    {
        for (std::uint32_t random = 0; random < 64; ++random)
        {
            const auto key = static_cast<std::uint16_t>(
                ((((table & 0x3F0U) << 6U) | (random << 4U) | (table & 0xFU)) ^ 0xB479U) & 0xFFFFU);
            ASSERT_EQ(MainCheckTable(key), table) << "tabla " << table << ", rand " << random;
        }
    }
}

// 0x4ad400 with 23 bytes from 0x10 up: five u32 values, and the three leftover bytes do not count.
TEST(MainCheckTest, SumsTheImageByWordsWithItsTable)
{
    std::vector<std::byte> image;
    for (int value = 0x10; value < 0x10 + 23; ++value)
        image.push_back(static_cast<std::byte>(value));

    struct Case
    {
        std::uint16_t table;
        std::uint32_t sum;
    };
    for (const Case& probe : {Case{0x000, 0xA5387465U}, Case{0x001, 0xD0202DF7U}, Case{0x002, 0x7D9E1800U},
                              Case{0x155, 0x7D471C9AU}, Case{0x3FF, 0xA792CCF5U}})
    {
        SCOPED_TRACE(probe.table);
        const auto sum = MainCheckSum(image, probe.table);
        ASSERT_TRUE(sum.HasValue()) << sum.Error();
        EXPECT_EQ(sum.Value(), probe.sum);
    }

    // Extra bytes, after the last whole u32, do not change the checksum.
    std::vector<std::byte> words(image.begin(), image.begin() + 20);
    EXPECT_EQ(MainCheckSum(words, 0x155).Value(), 0x7D471C9AU);
}

// The three cases of the % 3, with u32 values that carry the high bit: the shl by u32 % 11 loses what goes out.
TEST(MainCheckTest, TheThreeStepsWrapIn32Bits)
{
    const std::vector<std::byte> image =
        Bytes({0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x80, 0x00, 0x00, 0x80});

    EXPECT_EQ(MainCheckSum(image, 0).Value(), 0x84000084U);
    EXPECT_EQ(MainCheckSum(image, 1).Value(), 0x73800DCAU);
    EXPECT_EQ(MainCheckSum(image, 2).Value(), 0x9AF02352U);
}

// With fewer than four bytes, size - 4 wraps around and the original reads past the buffer: MuRet stops, naming the
// address (Q-C319).
TEST(MainCheckTest, AnImageShorterThanAWordIsAnError)
{
    const auto sum = MainCheckSum(Bytes({0x01, 0x02, 0x03}), 0);

    ASSERT_FALSE(sum.HasValue());
    EXPECT_NE(sum.Error().find("0x4ad418"), std::string::npos) << sum.Error();
}

// 0x4ad270: what follows the last backslash of the whole line, cut at the first space, quote, slash or backslash.
TEST(MainCheckTest, TakesTheFileNameFromTheCommandLine)
{
    // No raw literals: MSVC's preprocessor misreads them inside EXPECT_EQ's arguments (C4129).
    EXPECT_EQ(MainCheckFileName("\"C:\\Juegos\\MU\\main.exe\" connect /u127.0.0.1 /p55901"), "main.exe");
    EXPECT_EQ(MainCheckFileName("C:\\Program Files\\MU\\Main.exe connect"), "Main.exe");
    EXPECT_EQ(MainCheckFileName("main.exe connect /u127.0.0.1 /p55901"), "main.exe");
    EXPECT_EQ(MainCheckFileName("\\main.exe"), "main.exe");
    // A backslash in an argument wins: the name comes from there.
    EXPECT_EQ(MainCheckFileName("C:\\MU\\Main.exe --data D:\\MU\\Data"), "Data");
    // Without backslashes, the whole line up to the first slash.
    EXPECT_EQ(MainCheckFileName("./Main --frames 1"), ".");
    EXPECT_EQ(MainCheckFileName("/opt/mu/Main"), "");
    EXPECT_EQ(MainCheckFileName(""), "");
}

// 0x4e16c0: C1 08 03, the padding 0 and the checksum, with the XOR32 from pkt[3] (the padding goes out as 0x03 ^ 0x89)
// and to encrypt.
TEST(MainCheckTest, WritesTheReply)
{
    const Outgoing reply = WriteMainCheckReply(0x9B613B0EU);

    EXPECT_EQ(reply.delivery, Delivery::Encrypted);
    ASSERT_EQ(reply.packet.Bytes().size(), 8U);
    EXPECT_EQ(reply.packet.Bytes()[3], std::byte{0x8A});
    const Client::Network::Packet clear = Client::Network::Xor32Decode(reply.packet);
    EXPECT_TRUE(SameBytes(clear.Bytes(), Bytes({0xC1, 0x08, 0x03, 0x00, 0x0E, 0x3B, 0x61, 0x9B})));
}
} // namespace
