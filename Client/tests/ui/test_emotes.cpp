#include "Chat/Emotes.h"
#include "Actors/Emote.h"

#include "Tables/AddedEmotes.h"
#include "Tables/TextTable.h"

#include "support/ChatTexts.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Chat::FindTheEmote: 0x576eb0's search (06 § El chat, "El emote"). The expected table comes from the ASM
// (0x576ede..0x577f88, the 22 cases by their block); the Text.bmd texts are ChatTexts' invented ones ("#e270" and so
// on), which do not contain one another.
namespace
{
using Client::Actors::EmoteCase;
using Client::Chat::FindTheEmote;

const Client::Tables::TextTable& Texts()
{
    static const Client::Tables::TextTable texts = Client::Tests::MakeTextTable(Client::Tests::ChatTexts());
    return texts;
}

// A trigger: a Text.bmd text (by its index) or a literal of the binary (by its address), with its case.
struct Trigger
{
    std::string name;
    std::string said;
    EmoteCase expected;
};

// The 95, in the order 0x576eb0 tries them.
std::vector<Trigger> OriginalOrder()
{
    std::vector<Trigger> rows;
    const auto texts = [&rows](std::size_t first, std::size_t last, EmoteCase expected)
    {
        for (std::size_t index = first; index <= last; ++index)
            rows.push_back({"Text" + std::to_string(index), "#e" + std::to_string(index), expected});
    };
    const auto literal = [&rows](std::string_view address, std::string_view bytes, EmoteCase expected)
    { rows.push_back({"Literal" + std::string(address), std::string(bytes), expected}); };
    texts(270, 277, {0x99, 0x83});                         // 0x57ca85
    texts(278, 280, {0x9b, 0x84});                         // 0x57c686
    texts(281, 286, {0x9d, 0x85});                         // 0x57c2a2
    texts(287, 290, {0xa3, 0x86});                         // 0x57bea3
    texts(292, 295, {0xa1, 0x87});                         // 0x57babf
    texts(296, 302, {0xa5, 0x88});                         // 0x57b6c0
    literal("6c90e0", ";", {0xa9, 0x8b});                  // 0x57b2dc
    texts(303, 305, {0xa9, 0x8b});                         // 0x57b2dc
    literal("6c90e4", "\xa4\xd0.\xa4\xd0", {0xa7, 0x89});  // 0x57aef9
    literal("6c90ec", "\xa4\xcc.\xa4\xcc", {0xa7, 0x89});  // 0x57aef9
    literal("6c90f4", "T_T", {0xa7, 0x89});                // 0x57aef9
    texts(306, 309, {0xa7, 0x89});                         // 0x57aef9
    literal("6c90f8", "\xa4\xd1.\xa4\xd1", {0xab, 0x8c});  // 0x57ab15
    literal("6c9100", "\xa4\xd1.,\xa4\xd1", {0xab, 0x8c}); // 0x57ab15
    literal("6c9108", "\xa4\xd1,.\xa4\xd1", {0xab, 0x8c}); // 0x57ab15
    literal("6c9110", "-.-", {0xab, 0x8c});                // 0x57ab15
    literal("6c9114", "-_-", {0xab, 0x8c});                // 0x57ab15
    texts(310, 311, {0xab, 0x8c});                         // 0x57ab15
    literal("6c9118", "^^", {0xaf, 0x8e});                 // 0x57a731
    literal("6c911c", "^.^", {0xaf, 0x8e});                // 0x57a731
    literal("6c9120", "^_^", {0xaf, 0x8e});                // 0x57a731
    texts(312, 316, {0xaf, 0x8e});                         // 0x57a731
    texts(318, 321, {0x9f, 0x8a});                         // 0x57a333
    texts(322, 325, {0xad, 0x8d});                         // 0x579f35
    texts(326, 329, {0xb1, 0x8f});                         // 0x579b36
    texts(330, 334, {0xb3, 0x90});                         // 0x579737
    texts(335, 338, {0xb5, 0x91});                         // 0x579353
    texts(339, 341, {0xb7, 0x92});                         // 0x578f54
    texts(342, 343, {0xb8, 0x93});                         // 0x578b70
    literal("6c9124", "/\xa4\xd1", {0xb8, 0x93});          // 0x578b70
    literal("6c9128", "\xa4\xd1^", {0xb8, 0x93});          // 0x578b70
    texts(344, 347, {0xc0, 0x94});                         // 0x578771
    texts(783, 783, {0xbc, 0x98});                         // 0x57838d
    literal("6c912c", "hustle", {0xbc, 0x98});             // 0x57838d
    texts(291, 291, {0xbd, 0x99});                         // 0x577796
    texts(317, 317, {0xbf, 0x9b});                         // 0x577b92
    texts(348, 348, {0xbe, 0x9a});                         // 0x577f8e
    return rows;
}

class EveryTrigger : public ::testing::TestWithParam<Trigger>
{
};

// Each one, alone in a sentence, gives its case.
TEST_P(EveryTrigger, FindsItsCase)
{
    const Trigger& trigger = GetParam();
    const auto found = FindTheEmote(Texts(), "dijo " + trigger.said + " y nada mas");
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(*found, trigger.expected);
}

INSTANTIATE_TEST_SUITE_P(OriginalOrder, EveryTrigger, ::testing::ValuesIn(OriginalOrder()),
                         [](const ::testing::TestParamInfo<Trigger>& row) { return row.param.name; });

// The trigger is compared with what is typed, so it is the record's windows-1252 bytes, not the text's UTF-8.
TEST(EmotesTest, ATriggerWithAnAccentMatchesTheTypedBytes)
{
    auto written = Client::Tests::ChatTexts();
    const std::string said = written.at(270);
    written[270] = "¡Hola ";
    const auto texts = Client::Tests::MakeTextTable(written);
    ASSERT_TRUE(FindTheEmote(Texts(), said).has_value());

    EXPECT_EQ(FindTheEmote(texts, "\xa1Hola "), FindTheEmote(Texts(), said));
}

TEST(EmotesTest, TheTableHasTheNinetyFiveTriggers)
{
    EXPECT_EQ(OriginalOrder().size(), Client::Chat::EmoteTriggerCount);
}

// The first in the order wins, even if it comes later in what is said or has a higher index.
TEST(EmotesTest, TheEarlierTriggerWins)
{
    const std::vector<Trigger> rows = OriginalOrder();
    for (std::size_t first = 0; first < rows.size(); ++first)
    {
        for (std::size_t later = first + 1; later < rows.size(); ++later)
        {
            SCOPED_TRACE(rows[first].name + " antes que " + rows[later].name);
            const auto found = FindTheEmote(Texts(), rows[later].said + " " + rows[first].said);
            ASSERT_TRUE(found.has_value());
            EXPECT_EQ(*found, rows[first].expected);
        }
    }
}

// 0x577780, 0x577b7c and 0x577f78: 291, 317 and 348 are tried after all the others, also after 783 and "hustle".
TEST(EmotesTest, TheLonelyTextsGoLast)
{
    EXPECT_EQ(FindTheEmote(Texts(), "#e291 #e347"), (EmoteCase{0xc0, 0x94}));
    EXPECT_EQ(FindTheEmote(Texts(), "#e317 hustle"), (EmoteCase{0xbc, 0x98}));
    EXPECT_EQ(FindTheEmote(Texts(), "#e348 #e783"), (EmoteCase{0xbc, 0x98}));
    EXPECT_EQ(FindTheEmote(Texts(), "#e348 #e317 #e291"), (EmoteCase{0xbd, 0x99}));
    EXPECT_EQ(FindTheEmote(Texts(), "#e348 #e317"), (EmoteCase{0xbf, 0x9b}));
}

// The ';' and the '^^' of 0x6c90e0 and 0x6c9118.
TEST(EmotesTest, TheSemicolonAndTheSmileAreEmotes)
{
    EXPECT_EQ(FindTheEmote(Texts(), "bueno;"), (EmoteCase{0xa9, 0x8b}));
    EXPECT_EQ(FindTheEmote(Texts(), "hola ^^"), (EmoteCase{0xaf, 0x8e}));
    EXPECT_EQ(FindTheEmote(Texts(), "hola ^^;"), (EmoteCase{0xa9, 0x8b}));
}

TEST(EmotesTest, NothingFoundIsEmpty)
{
    EXPECT_EQ(FindTheEmote(Texts(), "hola, que tal"), std::nullopt);
    EXPECT_EQ(FindTheEmote(Texts(), ""), std::nullopt);
    // Half a literal is not enough, and case matters.
    EXPECT_EQ(FindTheEmote(Texts(), "^ ^ T-T HUSTLE \xa4\xd0"), std::nullopt);
}

// A text Text.bmd does not have stays empty, and 0x576960 finds the empty one in any message (Q-C117).
TEST(EmotesTest, AMissingTextIsFoundInAnyMessage)
{
    std::map<std::size_t, std::string> texts = Client::Tests::ChatTexts();
    texts.erase(287);
    const auto table = Client::Tests::MakeTextTable(texts);
    EXPECT_EQ(FindTheEmote(table, "hola"), (EmoteCase{0xa3, 0x86}));
    EXPECT_EQ(FindTheEmote(table, "#e270"), (EmoteCase{0x99, 0x83}));
}

std::vector<Client::Tables::AddedEmote> AddedEmotes()
{
    return {
        {.action = 205, .elfAction = 205, .keysPerStep = 0.32f, .repeats = true, .triggers = {"wave", "/hi"}},
        {.action = 206, .elfAction = 206, .keysPerStep = 0.32f, .repeats = true, .triggers = {"bow", "hi"}},
    };
}

// MuRet's added emotes: the first row with a trigger in what was said, as 0x576960 compares.
TEST(EmotesTest, TheFirstAddedEmoteWithATriggerInWhatWasSaidIsFound)
{
    const std::vector<Client::Tables::AddedEmote> emotes = AddedEmotes();

    EXPECT_EQ(Client::Chat::FindTheAddedEmote(emotes, "a big wave!"), &emotes[0]);
    EXPECT_EQ(Client::Chat::FindTheAddedEmote(emotes, "hi there"), &emotes[1]);
    EXPECT_EQ(Client::Chat::FindTheAddedEmote(emotes, "/hi and bow"), &emotes[0]);
}

TEST(EmotesTest, NoAddedEmoteFoundIsNone)
{
    const std::vector<Client::Tables::AddedEmote> emotes = AddedEmotes();

    EXPECT_EQ(Client::Chat::FindTheAddedEmote(emotes, "WAVE"), nullptr);
    EXPECT_EQ(Client::Chat::FindTheAddedEmote({}, "wave"), nullptr);
}
} // namespace
