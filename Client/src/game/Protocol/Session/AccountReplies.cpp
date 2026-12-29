#include "Protocol/Session/AccountReplies.h"

#include "Core/Expected.h"
#include "Crypto/Xor3.h"
#include "Network/WireText.h"
#include "Network/Field.h"
#include "Network/LayoutReader.h"
#include "Network/Packet.h"
#include "Network/PacketLayout.h"
#include "Network/ProtocolError.h"
#include "Protocol/Opcodes.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::Protocol::Session
{
namespace
{
using Result = Network::Field<std::uint8_t, 4>;
constexpr std::size_t TextOffset = 5;
// 0x4e2e23 and 0x4e2ea7: the bytes the XOR walks.
constexpr std::size_t QuestionSize = 0x1e;
constexpr std::size_t AnswerSize = 0xa;
constexpr std::uint8_t CarriesTheText = 1;

constexpr Network::PacketLayout CreationLayout{
    {Network::PacketType::C1, JoinOpcode, Join::AccountCreationSubcode}, Result::End, 0x4e2d9c};
constexpr Network::PacketLayout QuestionLayout{
    {Network::PacketType::C1, JoinOpcode, Join::DecryptErrorSubcode}, Result::End, 0x4e2df4};
constexpr Network::PacketLayout AnswerLayout{
    {Network::PacketType::C1, JoinOpcode, Join::PasswordAnswerSubcode}, Result::End, 0x4e2e74};
constexpr Network::PacketLayout ChangeLayout{
    {Network::PacketType::C1, JoinOpcode, Join::PasswordChangeSubcode}, Result::End, 0x4e2f24};

std::optional<std::uint8_t> CreationState(std::uint8_t result)
{
    switch (result)
    {
    case 0:
        return std::uint8_t{0x0c};
    case 1:
        return std::uint8_t{0x0b};
    case 2:
        return std::uint8_t{0x0d};
    default:
        return std::nullopt;
    }
}

std::optional<std::uint8_t> QuestionState(std::uint8_t result)
{
    switch (result)
    {
    case 0:
        return std::uint8_t{0x3f};
    case CarriesTheText:
        return std::uint8_t{0x3e};
    default:
        return std::nullopt;
    }
}

// 0x4e5fd8 and 0x4e5fe8: the four cases in a row from `first`, the 1 before the 0.
std::optional<std::uint8_t> StateFromTheTable(std::uint8_t result, std::uint8_t first)
{
    switch (result)
    {
    case 1:
        return first;
    case 0:
        return static_cast<std::uint8_t>(first + 1);
    case 2:
        return static_cast<std::uint8_t>(first + 2);
    case 3:
        return static_cast<std::uint8_t>(first + 3);
    default:
        return std::nullopt;
    }
}

Network::WireText DecodedText(Network::LayoutReader& reader, std::size_t encoded)
{
    const std::span<const std::byte> coded = reader.Bytes(TextOffset, encoded);
    std::vector<std::byte> bytes(coded.begin(), coded.end());
    Crypto::Xor3(bytes);
    const std::size_t after = TextOffset + encoded;
    if (reader.Size() > after)
    {
        const std::span<const std::byte> rest = reader.Bytes(after, reader.Size() - after);
        bytes.insert(bytes.end(), rest.begin(), rest.end());
    }
    std::string text;
    for (const std::byte byte : std::span(bytes.begin(), std::ranges::find(bytes, std::byte{0})))
    {
        text.push_back(static_cast<char>(byte));
    }
    return Network::WireText(std::move(text));
}

AccountReply WithItsText(Network::LayoutReader& reader, std::optional<std::uint8_t> state, std::size_t encoded)
{
    AccountReply reply{.state = state, .text = std::nullopt};
    if (reader.Read<Result>() == CarriesTheText)
    {
        reply.text = DecodedText(reader, encoded);
    }
    return reply;
}
} // namespace

Core::Expected<AccountReply, Network::ProtocolError> ReadAccountCreationResult(const Network::Packet& packet)
{
    return Network::ReadPacket(
        packet, CreationLayout, [](Network::LayoutReader& reader)
        { return AccountReply{.state = CreationState(reader.Read<Result>()), .text = std::nullopt}; });
}

Core::Expected<AccountReply, Network::ProtocolError> ReadPasswordQuestion(const Network::Packet& packet)
{
    return Network::ReadPacket(packet, QuestionLayout, [](Network::LayoutReader& reader)
                               { return WithItsText(reader, QuestionState(reader.Read<Result>()), QuestionSize); });
}

Core::Expected<AccountReply, Network::ProtocolError> ReadPasswordAnswer(const Network::Packet& packet)
{
    return Network::ReadPacket(
        packet, AnswerLayout, [](Network::LayoutReader& reader)
        { return WithItsText(reader, StateFromTheTable(reader.Read<Result>(), 0x40), AnswerSize); });
}

Core::Expected<AccountReply, Network::ProtocolError> ReadPasswordChangeResult(const Network::Packet& packet)
{
    return Network::ReadPacket(
        packet, ChangeLayout, [](Network::LayoutReader& reader)
        { return AccountReply{.state = StateFromTheTable(reader.Read<Result>(), 0x44), .text = std::nullopt}; });
}
} // namespace Client::Protocol::Session
