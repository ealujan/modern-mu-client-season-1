#include "Protocol/Session/Login.h"

#include "Core/Expected.h"
#include "Crypto/Xor3.h"
#include "Network/Field.h"
#include "Network/LayoutReader.h"
#include "Network/Packet.h"
#include "Network/PacketLayout.h"
#include "Network/PacketWriter.h"
#include "Network/ProtocolError.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Opcodes.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace Client::Protocol::Session
{
namespace
{
using LoginResult = Network::Field<std::uint8_t, 4>;
// 0x4e2b6e: the dispatcher reads the result itself.
constexpr Network::PacketLayout LoginResultLayout{
    {Network::PacketType::C1, JoinOpcode, Join::LoginSubcode}, LoginResult::End, 0x4e2b6e};

// What the warning carries after the subcode, 06 00 (03 § C3/C4). The GameServer reads them as two loose bytes
// (CGClientHackLogRecv, 0x4172e0, in the server research); what they mean to it is unread.
constexpr std::uint8_t DecryptErrorFirst = 0x06;
constexpr std::uint8_t DecryptErrorSecond = 0x00;
// 0x4c396a..0x4c3d14: what the F3 03 reply that arrives in clear sends.
constexpr std::uint8_t ClearReplyFirst = 0x00;
constexpr std::uint8_t ClearWorldEntryHead = Network::ByteOf(CharacterOpcode);

using CredentialField = std::array<std::byte, CredentialSize>;

// An account or password field: the text, \0 up to 10 bytes and the XOR3 over the whole field, as 0x641bf0 does with
// 0x4c1690. The caller already checked the text fits.
CredentialField Credential(std::string_view text)
{
    CredentialField field{};
    std::ranges::copy(std::as_bytes(std::span(text)), field.begin());
    Crypto::Xor3(field);
    return field;
}

// The bytes of a build constant.
std::span<const std::byte> BytesOf(std::string_view text)
{
    return std::as_bytes(std::span(text));
}
} // namespace

Core::Expected<Outgoing, Network::ProtocolError> WriteLoginRequest(const LoginRequest& request)
{
    if (request.account.size() > CredentialSize || request.password.size() > CredentialSize)
    {
        return Core::Unexpected(Network::ProtocolError::FieldTooLong);
    }
    const CredentialField account = Credential(request.account);
    const CredentialField password = Credential(request.password);
    Network::PacketWriter writer = Network::PacketWriter::C1(JoinOpcode, Join::LoginSubcode);
    writer.PutBytes(account)
        .PutBytes(password)
        .PutU32Le(request.tick)
        .PutBytes(BytesOf(ClientVersion))
        .PutBytes(BytesOf(ClientSerial));
    return EncryptedC1(writer);
}

Core::Expected<std::uint8_t, Network::ProtocolError> ReadLoginResult(const Network::Packet& packet)
{
    return Network::ReadPacket(packet, LoginResultLayout,
                               [](Network::LayoutReader& reader) { return reader.Read<LoginResult>(); });
}

Outgoing WriteDecryptErrorReport()
{
    return EncryptedC1(Network::PacketWriter::C1(JoinOpcode, Join::DecryptErrorSubcode)
                           .PutU8(DecryptErrorFirst)
                           .PutU8(DecryptErrorSecond));
}

Outgoing WriteClearWorldEntryReport()
{
    return EncryptedC1(Network::PacketWriter::C1(JoinOpcode, Join::DecryptErrorSubcode)
                           .PutU8(ClearReplyFirst)
                           .PutU8(ClearWorldEntryHead));
}
} // namespace Client::Protocol::Session
