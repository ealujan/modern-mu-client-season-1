#include "Network/Xor32Packet.h"
#include "Protocol/Session/Login.h"

#include "Network/Delivery.h"
#include "Network/EncryptedPacket.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/ClientBuild.h"
#include "Protocol/Outgoing.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MuClientNetFixtures.h"
#include "support/NetworkPrinters.h"
#include "support/Packets.h"
#include "support/ProtocolPrinters.h"
#include "support/SameBytes.h"
#include "support/SimpleModulusKeys.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

// Client::Protocol::Session, the login: the F1 01 request against mu-client's fixtures, its reply and the F1 03
// warning. Only with mu-client's synthetic credentials.
namespace
{
using Client::Network::Delivery;
using Client::Network::EncryptPacket;
using Client::Network::Packet;
using Client::Network::PacketSerials;
using Client::Network::ProtocolError;
using Client::Network::Xor32Decode;
using Client::Protocol::Outgoing;
using Client::Protocol::Session::ClientBuild;
using Client::Protocol::Session::ClientSerial;
using Client::Protocol::Session::ClientVersion;
using Client::Protocol::Session::CredentialSize;
using Client::Protocol::Session::LoginAccepted;
using Client::Protocol::Session::LoginRequest;
using Client::Protocol::Session::PaddedText;
using Client::Protocol::Session::ReadLoginResult;
using Client::Protocol::Session::SerialSize;
using Client::Protocol::Session::VersionSize;
using Client::Protocol::Session::WriteClearWorldEntryReport;
using Client::Protocol::Session::WriteDecryptErrorReport;
using Client::Protocol::Session::WriteLoginRequest;
using Client::Tests::Bytes;
using Client::Tests::BytesOf;
using Client::Tests::ErrorOf;
using Client::Tests::FixtureTick;
using Client::Tests::IdentityPair;
using Client::Tests::KeyPair;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;

using ByteVector = std::vector<std::byte>;

// Where each login field goes (04, "F1 01"; PMSG_IDPASS in the server research).
constexpr std::size_t AccountOffset = 4;
constexpr std::size_t PasswordOffset = 14;
constexpr std::size_t TickOffset = 24;
constexpr std::size_t VersionOffset = 28;
constexpr std::size_t SerialOffset = 33;
constexpr std::size_t LoginSize = 49;

// FIX_LOGIN_PLAIN's and FIX_LOGIN_FULL_PLAIN's synthetic credentials.
constexpr LoginRequest ShortCredentials{"user0001", "pass0002", FixtureTick};
constexpr LoginRequest FullCredentials{"abcdefghij", "KLMNOPQRST", FixtureTick};

// A packet that must go out: if WriteLoginRequest refuses it, the test fails.
Outgoing Written(const LoginRequest& request)
{
    auto written = WriteLoginRequest(request);
    EXPECT_TRUE(written.HasValue());
    return std::move(written).Value();
}

// What reaches the wire with the identity key, serial 0 and padding 0.
ByteVector EncryptedWithIdentity(const Packet& packet)
{
    const KeyPair identity = IdentityPair();
    PacketSerials serials;
    const auto encrypted = EncryptPacket(packet, identity.encryption, serials);
    EXPECT_TRUE(encrypted.HasValue());
    if (!encrypted.HasValue())
    {
        return {};
    }
    const auto bytes = encrypted.Value().Bytes();
    return {bytes.begin(), bytes.end()};
}

// FIX_LOGIN_PLAIN and its C3: an 8-byte account and password, padded with two \0, which the XOR3 turns into AB FC (the
// field's bytes 8 and 9, 8 % 3 = 2 and 9 % 3 = 0).
TEST(LoginTest, WritesTheLoginOfMuClient)
{
    const Outgoing login = Written(ShortCredentials);

    EXPECT_EQ(login.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(login.packet.Bytes(), Client::Tests::LoginPlain()));
    EXPECT_TRUE(SameBytes(EncryptedWithIdentity(login.packet), Client::Tests::LoginC3Serial0()));
}

// FIX_LOGIN_FULL_PLAIN and its C3: exactly 10 bytes, without \0.
TEST(LoginTest, WritesALoginWithFullCredentials)
{
    const Outgoing login = Written(FullCredentials);

    EXPECT_EQ(login.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(login.packet.Bytes(), Client::Tests::LoginFullPlain()));
    EXPECT_TRUE(SameBytes(EncryptedWithIdentity(login.packet), Client::Tests::LoginFullC3Serial0()));
}

// Without the XOR32, each field in its place: the XOR3 restarts at the password, the tick is little-endian, and the
// version and serial are the build's.
TEST(LoginTest, PutsEachFieldAtItsOffset)
{
    const Packet plain = Xor32Decode(Written(FullCredentials).packet);
    const std::span<const std::byte> bytes = plain.Bytes();

    ASSERT_EQ(bytes.size(), LoginSize);
    EXPECT_TRUE(SameBytes(bytes.first(AccountOffset), Bytes({0xC1, 0x31, 0xF1, 0x01})));
    EXPECT_TRUE(SameBytes(bytes.subspan(AccountOffset, 3), Bytes({'a' ^ 0xFC, 'b' ^ 0xCF, 'c' ^ 0xAB})));
    EXPECT_TRUE(SameBytes(bytes.subspan(PasswordOffset, 3), Bytes({'K' ^ 0xFC, 'L' ^ 0xCF, 'M' ^ 0xAB})));
    EXPECT_TRUE(SameBytes(bytes.subspan(TickOffset, 4), Bytes({0x44, 0x33, 0x22, 0x11})));
    EXPECT_TRUE(SameBytes(bytes.subspan(VersionOffset, ClientVersion.size()), BytesOf(ClientVersion)));
    EXPECT_TRUE(SameBytes(bytes.subspan(SerialOffset), BytesOf(ClientSerial)));
}

// ADR 0039: another build's version and serial go out in place of the original's, the serial padded with \0.
TEST(LoginTest, CarriesTheBuildItIsGiven)
{
    LoginRequest request = ShortCredentials;
    request.build =
        ClientBuild{.version = PaddedText<VersionSize>("09908"), .serial = PaddedText<SerialSize>("SHORTSERIAL")};

    const Packet plain = Xor32Decode(Written(request).packet);
    const std::span<const std::byte> bytes = plain.Bytes();

    ASSERT_EQ(bytes.size(), LoginSize);
    EXPECT_TRUE(SameBytes(bytes.subspan(VersionOffset, VersionSize), BytesOf("09908")));
    EXPECT_TRUE(SameBytes(bytes.subspan(SerialOffset),
                          Bytes({'S', 'H', 'O', 'R', 'T', 'S', 'E', 'R', 'I', 'A', 'L', 0, 0, 0, 0, 0})));
}

// An account or password that does not fit its 10 bytes is FieldTooLong: it is not truncated.
TEST(LoginTest, ACredentialOfMoreThanTenBytesIsFieldTooLong)
{
    const std::string_view eleven = "abcdefghijk";
    ASSERT_EQ(eleven.size(), CredentialSize + 1);

    EXPECT_EQ(ErrorOf(WriteLoginRequest({eleven, "pass0002", FixtureTick})), ProtocolError::FieldTooLong);
    EXPECT_EQ(ErrorOf(WriteLoginRequest({"user0001", eleven, FixtureTick})), ProtocolError::FieldTooLong);
}

// An empty account leaves the XOR3 key's 10 bytes in the field, since the XOR covers the whole field, \0s included. The
// original never sends it: 0x641bf0 stops first if the account or the password is empty.
TEST(LoginTest, AnEmptyAccountLeavesTheXor3KeyInTheField)
{
    const Packet plain = Xor32Decode(Written({"", "pass0002", FixtureTick}).packet);

    EXPECT_TRUE(SameBytes(plain.Bytes().subspan(AccountOffset, CredentialSize),
                          Bytes({0xFC, 0xCF, 0xAB, 0xFC, 0xCF, 0xAB, 0xFC, 0xCF, 0xAB, 0xFC})));
}

// An empty password does the same in its field: the XOR3 restarts there. The original does not send it either.
TEST(LoginTest, AnEmptyPasswordLeavesTheXor3KeyInTheField)
{
    const Packet plain = Xor32Decode(Written({"user0001", "", FixtureTick}).packet);

    EXPECT_TRUE(SameBytes(plain.Bytes().subspan(PasswordOffset, CredentialSize),
                          Bytes({0xFC, 0xCF, 0xAB, 0xFC, 0xCF, 0xAB, 0xFC, 0xCF, 0xAB, 0xFC})));
}

// The reply: C1 05 F1 01 and the result; 1 is accepted. The others go as they are, not lumped into "not accepted":
// 0x4e2b10 has a branch for each of 0 to 5, and what to do with them is CL4's.
TEST(LoginTest, ReadsTheLoginResult)
{
    const auto accepted = ReadLoginResult(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x01, 0x01})));
    const auto other = ReadLoginResult(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x01, 0x00})));
    const auto three = ReadLoginResult(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x01, 0x03})));

    ASSERT_TRUE(accepted.HasValue());
    EXPECT_EQ(accepted.Value(), LoginAccepted);
    ASSERT_TRUE(other.HasValue());
    EXPECT_EQ(other.Value(), 0);
    ASSERT_TRUE(three.HasValue());
    EXPECT_EQ(three.Value(), 3);
}

// With one byte more after the result it reads all the same: the extra is not looked at (Q-C42).
TEST(LoginTest, ALoginResultWithTrailingBytesIsReadTheSame)
{
    const auto result = ReadLoginResult(PacketOf(Bytes({0xC1, 0x06, 0xF1, 0x01, 0x01, 0x00})));

    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value(), LoginAccepted);
}

// Without the result it is TooShort, and another F1 or another opcode, WrongPacket.
TEST(LoginTest, OnlyAWholeF101IsALoginResult)
{
    EXPECT_EQ(ErrorOf(ReadLoginResult(PacketOf(Bytes({0xC1, 0x04, 0xF1, 0x01})))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadLoginResult(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x02, 0x01})))), ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(ReadLoginResult(PacketOf(Bytes({0xC1, 0x05, 0xF3, 0x01, 0x01})))), ProtocolError::WrongPacket);
}

// El aviso: FIX_F1_PLAIN, y cifrado, FIX_C3_SERIAL0.
TEST(LoginTest, WritesTheDecryptErrorReport)
{
    const Outgoing report = WriteDecryptErrorReport();

    EXPECT_EQ(report.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(report.packet.Bytes(), Client::Tests::NoticeBytes()));
    EXPECT_TRUE(SameBytes(EncryptedWithIdentity(report.packet), Client::Tests::NoticeSerial0()));
}

// 0x4c396a: the F3 03 reply that arrives in clear is answered with F1 03 00 F3, to encrypt.
TEST(LoginTest, WritesTheClearWorldEntryReport)
{
    const Outgoing report = WriteClearWorldEntryReport();

    EXPECT_EQ(report.delivery, Delivery::Encrypted);
    const Client::Network::Packet clear = Client::Network::Xor32Decode(report.packet);
    EXPECT_TRUE(SameBytes(clear.Bytes(), Bytes({0xC1, 0x06, 0xF1, 0x03, 0x00, 0xF3})));
}
} // namespace
