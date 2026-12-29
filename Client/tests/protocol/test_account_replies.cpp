#include "Protocol/Session/AccountReplies.h"

#include "Network/WireText.h"
#include "Network/Packet.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/NetworkPrinters.h"
#include "support/Packets.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Client::Protocol::Session, the F1 03, 04, 05 and 12 the dispatcher still reads (04, "Las respuestas de la cuenta").
namespace
{
using Client::Network::ProtocolError;
using Client::Protocol::Session::AccountReply;
using Client::Protocol::Session::ReadAccountCreationResult;
using Client::Protocol::Session::ReadPasswordAnswer;
using Client::Protocol::Session::ReadPasswordChangeResult;
using Client::Protocol::Session::ReadPasswordQuestion;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::ExpectMinimumSize;
using Client::Tests::PacketOf;

// `text` and zeros up to `size` bytes, with the XOR of FC CF AB by its place % 3 (0x6c82e4), after `head`.
std::vector<std::byte> WithTheText(std::vector<std::byte> head, std::string_view text, std::size_t size)
{
    constexpr std::array<std::uint8_t, 3> key{0xfc, 0xcf, 0xab};
    for (std::size_t place = 0; place < size; ++place)
    {
        const auto clear = place < text.size() ? static_cast<std::uint8_t>(text[place]) : std::uint8_t{0};
        head.push_back(static_cast<std::byte>(clear ^ key[place % 3]));
    }
    head[1] = static_cast<std::byte>(head.size());
    return head;
}

// A struct and not a std::pair, which MSVC warns about (C4242) when built from int literals.
struct StateCase
{
    std::uint8_t result;
    std::optional<std::uint8_t> state;
};

// The byte as the case's state: built from an int literal, std::optional warns too.
constexpr std::optional<std::uint8_t> State(std::uint8_t value)
{
    return value;
}

template <typename Read> void ExpectTheStates(Read read, std::uint8_t subcode, std::initializer_list<StateCase> cases)
{
    for (const auto& [result, state] : cases)
    {
        const auto reply = read(PacketOf(Bytes({0xc1, 0x05, 0xf1, subcode, result})));
        ASSERT_TRUE(reply.HasValue()) << static_cast<int>(result);
        EXPECT_EQ(reply.Value().state, state) << static_cast<int>(result);
        EXPECT_EQ(reply.Value().text, std::nullopt) << static_cast<int>(result);
    }
}

// 0x4e2d9c: 0 gives 0x0c, 1 gives 0x0b and 2 gives 0x0d; another result writes nothing (0x4e2dac).
TEST(AccountRepliesTest, TheCreationResultGivesItsState)
{
    ExpectTheStates(&ReadAccountCreationResult, 0x12,
                    {{0, State(0x0c)}, {1, State(0x0b)}, {2, State(0x0d)}, {3, std::nullopt}});
}

// 0x4e2f24, by the table of 0x4e5fe8: 1 gives 0x44, 0 gives 0x45, 2 gives 0x46 and 3 gives 0x47; above 3, nothing.
TEST(AccountRepliesTest, ThePasswordChangeResultGivesItsState)
{
    ExpectTheStates(&ReadPasswordChangeResult, 0x05,
                    {{1, State(0x44)}, {0, State(0x45)}, {2, State(0x46)}, {3, State(0x47)}, {4, std::nullopt}});
}

// 0x4e2df4: 0 gives 0x3f without a text; another result but 1 writes nothing (0x4e2dff).
TEST(AccountRepliesTest, ThePasswordQuestionWithoutItsTextGivesItsState)
{
    ExpectTheStates(&ReadPasswordQuestion, 0x03, {{0, State(0x3f)}, {2, std::nullopt}});
}

// 0x4e2e05..0x4e2e55: with 1, the 30 bytes at pkt[5] with the XOR of 0x6c82e4 and the text up to its first 0, and the
// state 0x3e.
TEST(AccountRepliesTest, ThePasswordQuestionDecodesItsThirtyBytes)
{
    const auto reply = ReadPasswordQuestion(PacketOf(WithTheText(Bytes({0xc1, 0, 0xf1, 0x03, 1}), "Mascota?", 30)));

    ASSERT_TRUE(reply.HasValue());
    EXPECT_EQ(reply.Value().state, std::optional<std::uint8_t>{std::uint8_t{0x3e}});
    EXPECT_EQ(reply.Value().text, std::optional<Client::Network::WireText>{Client::Network::WireText("Mascota?")});
}

// 0x4e2e28..0x4e2e2f: the copy is a strlen from pkt[5], which does not stop at the 30 decoded bytes: without a 0 among
// them the text goes on with the bytes that follow, as they came, up to their first 0.
TEST(AccountRepliesTest, AQuestionWithoutItsZeroGoesOnWithWhatFollows)
{
    std::vector<std::byte> bytes = WithTheText(Bytes({0xc1, 0, 0xf1, 0x03, 1}), std::string(30, 'a'), 30);
    for (const std::uint8_t tail : {std::uint8_t{'b'}, std::uint8_t{'c'}, std::uint8_t{0}, std::uint8_t{'d'}})
    {
        bytes.push_back(static_cast<std::byte>(tail));
    }
    bytes[1] = static_cast<std::byte>(bytes.size());

    const auto reply = ReadPasswordQuestion(PacketOf(std::move(bytes)));

    ASSERT_TRUE(reply.HasValue());
    EXPECT_EQ(reply.Value().text,
              std::optional<Client::Network::WireText>{Client::Network::WireText(std::string(30, 'a') + "bc")});
}

// 0x4e2e74, by the table of 0x4e5fd8: 0 gives 0x41, 2 gives 0x42 and 3 gives 0x43; above 3, nothing.
TEST(AccountRepliesTest, ThePasswordAnswerWithoutItsTextGivesItsState)
{
    ExpectTheStates(&ReadPasswordAnswer, 0x04,
                    {{0, State(0x41)}, {2, State(0x42)}, {3, State(0x43)}, {4, std::nullopt}});
}

// 0x4e2e89..0x4e2ed9: with 1, the 10 bytes at pkt[5] with the same XOR and the text, and the state 0x40.
TEST(AccountRepliesTest, ThePasswordAnswerDecodesItsTenBytes)
{
    const auto reply = ReadPasswordAnswer(PacketOf(WithTheText(Bytes({0xc1, 0, 0xf1, 0x04, 1}), "clave", 10)));

    ASSERT_TRUE(reply.HasValue());
    EXPECT_EQ(reply.Value().state, std::optional<std::uint8_t>{std::uint8_t{0x40}});
    EXPECT_EQ(reply.Value().text, std::optional<Client::Network::WireText>{Client::Network::WireText("clave")});
}

// The result alone is the minimum; with 1, the 30 or the 10 bytes the XOR walks.
TEST(AccountRepliesTest, ReadsEachMinimumSizeAndNotOneByteLess)
{
    ExpectMinimumSize(&ReadAccountCreationResult, Bytes({0xc1, 0x05, 0xf1, 0x12, 1}));
    ExpectMinimumSize(&ReadPasswordChangeResult, Bytes({0xc1, 0x05, 0xf1, 0x05, 1}));
    ExpectMinimumSize(&ReadPasswordQuestion, Bytes({0xc1, 0x05, 0xf1, 0x03, 0}));
    ExpectMinimumSize(&ReadPasswordAnswer, Bytes({0xc1, 0x05, 0xf1, 0x04, 0}));
    ExpectMinimumSize(&ReadPasswordQuestion, WithTheText(Bytes({0xc1, 0, 0xf1, 0x03, 1}), "a", 30));
    ExpectMinimumSize(&ReadPasswordAnswer, WithTheText(Bytes({0xc1, 0, 0xf1, 0x04, 1}), "a", 10));
}

TEST(AccountRepliesTest, AnotherSubcodeIsAnotherPacket)
{
    const Client::Network::Packet login = PacketOf(Bytes({0xc1, 0x05, 0xf1, 0x01, 1}));

    EXPECT_EQ(ErrorOf(ReadAccountCreationResult(login)), ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(ReadPasswordQuestion(login)), ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(ReadPasswordAnswer(login)), ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(ReadPasswordChangeResult(login)), ProtocolError::WrongPacket);
}
} // namespace
