#include "ServerData/ServerScript.h"

#include "Data/DataError.h"

#include <gtest/gtest.h>

#include <climits>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using Client::Data::DataError;
using Client::ServerData::ScriptToken;
using Client::ServerData::ScriptTokenKind;
using Client::ServerData::TokenizeServerScript;

std::span<const std::byte> Bytes(std::string_view script)
{
    return std::as_bytes(std::span(script.data(), script.size()));
}

std::vector<int> Numbers(const std::vector<ScriptToken>& tokens)
{
    std::vector<int> numbers;
    for (const ScriptToken& token : tokens)
    {
        EXPECT_EQ(token.kind, ScriptTokenKind::Number) << token.offset;
        numbers.push_back(token.number);
    }
    return numbers;
}

std::vector<int> NumbersOf(std::string_view script)
{
    const auto tokens = TokenizeServerScript(Bytes(script));
    if (!tokens.HasValue())
    {
        ADD_FAILURE() << "refused: " << script;
        return {};
    }
    return Numbers(tokens.Value());
}

bool Refuses(std::string_view script)
{
    const auto tokens = TokenizeServerScript(Bytes(script));
    return !tokens.HasValue() && tokens.Error() == DataError::InvalidData;
}

TEST(ServerScriptTest, ReadsNumbersNamesAndSymbols)
{
    const auto tokens = TokenizeServerScript(Bytes(" 12 -1 end \"Bull Fighter\" #"));

    ASSERT_TRUE(tokens.HasValue());
    const std::vector<ScriptToken>& read = tokens.Value();
    ASSERT_EQ(read.size(), 5U);
    EXPECT_EQ(read[0].kind, ScriptTokenKind::Number);
    EXPECT_EQ(read[0].number, 12);
    EXPECT_EQ(read[0].offset, 1U);
    EXPECT_EQ(read[0].length, 2U);
    EXPECT_EQ(read[1].kind, ScriptTokenKind::Number);
    EXPECT_EQ(read[1].number, -1);
    EXPECT_EQ(read[2].kind, ScriptTokenKind::Name);
    EXPECT_EQ(read[2].text, "end");
    EXPECT_EQ(read[3].kind, ScriptTokenKind::Name);
    EXPECT_EQ(read[3].text, "Bull Fighter");
    EXPECT_EQ(read[3].offset, 11U);
    EXPECT_EQ(read[3].length, 14U);
    EXPECT_EQ(read[4].kind, ScriptTokenKind::Symbol);
    EXPECT_EQ(read[4].text, "#");
}

TEST(ServerScriptTest, SkipsComments)
{
    EXPECT_EQ(NumbersOf("1 //a 2\r\n3"), (std::vector<int>{1, 3}));
}

TEST(ServerScriptTest, TheByteAfterANumberIsLost)
{
    EXPECT_EQ(NumbersOf("1,2"), (std::vector<int>{1, 2}));
}

TEST(ServerScriptTest, ANumberIsTheIntegerOfItsPrefix)
{
    EXPECT_EQ(NumbersOf("1.9 -2.5 1-2 . -"), (std::vector<int>{1, -2, 1, 0, 0}));
}

TEST(ServerScriptTest, ANumberOutsideAnIntIsTheIntegerIndefinite)
{
    EXPECT_EQ(NumbersOf("3000000000 -3000000000"), (std::vector<int>{INT_MIN, INT_MIN}));
}

TEST(ServerScriptTest, ACommentCanEndTheFile)
{
    EXPECT_EQ(NumbersOf("1 //no newline"), (std::vector<int>{1}));
}

TEST(ServerScriptTest, RefusesWhatTheServerReadsElsewhere)
{
    EXPECT_TRUE(Refuses("1 \xFF"));
    EXPECT_TRUE(Refuses("1 //\xFF\n2"));
    EXPECT_TRUE(Refuses("\"a\xFF\""));
    EXPECT_TRUE(Refuses("1 \x80"));
    EXPECT_TRUE(Refuses("1\x80"));
    EXPECT_TRUE(Refuses("1 /2"));
    EXPECT_TRUE(Refuses("\"open"));
}

TEST(ServerScriptTest, RefusesAByteTheServerReadsAsAnError)
{
    EXPECT_TRUE(Refuses("1 @"));
    EXPECT_TRUE(Refuses("_a"));
    EXPECT_TRUE(Refuses(std::string_view("1 \0", 3)));
}

TEST(ServerScriptTest, RefusesTheEndOfATextFile)
{
    EXPECT_TRUE(Refuses("1 \x1A 2"));
}

TEST(ServerScriptTest, RefusesATokenLongerThanTheServersBuffer)
{
    EXPECT_TRUE(TokenizeServerScript(Bytes(std::string(99, 'a'))).HasValue());
    EXPECT_TRUE(Refuses(std::string(100, 'a')));
    EXPECT_TRUE(Refuses(std::string(100, '1')));
    EXPECT_TRUE(Refuses("\"" + std::string(100, 'a') + "\""));
}

TEST(ServerScriptTest, ReadsHighBytesInAComment)
{
    EXPECT_EQ(NumbersOf("1 //\x80\xE9\n2"), (std::vector<int>{1, 2}));
}

TEST(ServerScriptTest, ReadsHighBytesInAQuotedName)
{
    const auto tokens = TokenizeServerScript(Bytes("\"\xE9t\xE9\""));

    ASSERT_TRUE(tokens.HasValue());
    ASSERT_EQ(tokens.Value().size(), 1U);
    EXPECT_EQ(tokens.Value()[0].text, "\xE9t\xE9");
}
TEST(ServerScriptTest, RefusesANumberGluedToAComment)
{
    EXPECT_TRUE(Refuses(" 229 0 0 127 88 3//Marlon"));
}
} // namespace
