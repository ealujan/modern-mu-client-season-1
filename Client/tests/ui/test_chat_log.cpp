#include "Ui/ChatLog.h"
#include "Ui/MessageArea.h"
#include "Ui/MessageLog.h"

#include "Core/Letters.h"
#include "Core/PixelSize.h"
#include "Core/TextCodec.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "support/RecordedBytes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The chat log (0x576350c), the old area (0x77d9868) and its entry point 0x555190 (CL8 milestone 3; 06 § El chat).
// The texts are invented; the arithmetic is the ASM's: 0x45bb20, 0x459c70, 0x45bfe0, 0x47a050, 0x45d8c0, 0x45dc40,
// 0x45ddc0, 0x45de20 and 0x45db70.
namespace
{
using Client::Core::PixelSize;
using Client::Render::Text::FontKind;
using Client::Render::Text::ITextMeasure;
using Client::Render::Text::TextExtent;
using Client::Ui::ChatEntry;
using Client::Ui::ChatLogState;
using Client::Ui::ChatMeasure;
using Client::Ui::ChatModes;

// Like the fake rasterizer: 6 columns per letter and 13 rows.
class SettableLetterMeasure final : public ITextMeasure
{
public:
    explicit SettableLetterMeasure(int letter = 6) : m_letter(letter) {}

    [[nodiscard]] TextExtent Measure(FontKind /*font*/, std::string_view text) const override
    {
        return {static_cast<int>(Client::Core::LettersIn(text)) * m_letter, 13};
    }

private:
    int m_letter;
};

// Always measures the same, for 0x459d21's division by zero.
class FixedMeasure final : public ITextMeasure
{
public:
    [[nodiscard]] TextExtent Measure(FontKind /*font*/, std::string_view /*text*/) const override
    {
        return {200, 13};
    }
};

constexpr PixelSize Screen640{640, 480};
constexpr Client::Core::TextEncoding Latin = Client::Core::TextEncoding::Windows1252;

ChatEntry Entry(std::string name, std::string text, std::int32_t type, std::uint32_t age = 0)
{
    return ChatEntry{.name = std::move(name), .text = std::move(text), .type = type, .age = age};
}

class ChatLogTest : public ::testing::Test
{
protected:
    SettableLetterMeasure m_letters;
    ChatLogState m_log;
    ChatModes m_modes;

    [[nodiscard]] ChatMeasure Measure() const
    {
        return ChatMeasure{.measure = m_letters, .dcFont = FontKind::Normal, .screen = Screen640, .server = Latin};
    }

    void Add(std::string_view name, std::string_view text, std::int32_t type, bool noticeSound = false)
    {
        const auto added = Client::Ui::AddToTheLog(m_log, m_modes, Measure(), name, text, type, 0, noticeSound);
        ASSERT_TRUE(added.HasValue()) << added.Error();
    }
};

TEST_F(ChatLogTest, AShortMessageGoesInFrontWithItsTypeAndNoAge)
{
    Add("Ana", "hola", 0);
    Add("Beto", "chau", 1);

    ASSERT_EQ(m_log.entries.size(), 2u);
    EXPECT_EQ(m_log.entries[0], Entry("Beto", "chau", 1));
    EXPECT_EQ(m_log.entries[1], Entry("Ana", "hola", 0));
    EXPECT_EQ(m_log.selection, 0);
    EXPECT_EQ(m_log.scroll, 0);
}

// The log cuts a long message at the last space that fits (chat Task 12, Ui::WrapAtWords) and keeps all of it: spaces
// at 4, 9, 14, 19, 24, 29 and 34, and a line of 180 (30 letters of 6) ends before the one at 29.
TEST_F(ChatLogTest, ALongMessageIsCutAtTheLastSpaceThatFits)
{
    Add("Ana", "aaaa bbbb cccc dddd eeee ffff gggg hhhh", 0);

    ASSERT_EQ(m_log.entries.size(), 2u);
    EXPECT_EQ(m_log.entries[1], Entry("Ana", "aaaa bbbb cccc dddd eeee ffff", 0));
    EXPECT_EQ(m_log.entries[0], Entry("", "gggg hhhh", 0));
}

// 0x459c70: a word wider than a line is cut where it stops fitting, as before; the third line is no longer lost.
TEST_F(ChatLogTest, ALongWordIsCutAsBefore)
{
    Add("Ana", std::string(40, 'a'), 0);
    Add("Beto", std::string(70, 'w'), 0);

    ASSERT_EQ(m_log.entries.size(), 5u);
    EXPECT_EQ(m_log.entries[4], Entry("Ana", std::string(30, 'a'), 0));
    EXPECT_EQ(m_log.entries[3], Entry("", std::string(10, 'a'), 0));
    EXPECT_EQ(m_log.entries[2], Entry("Beto", std::string(30, 'w'), 0));
    EXPECT_EQ(m_log.entries[1], Entry("", std::string(30, 'w'), 0));
    EXPECT_EQ(m_log.entries[0], Entry("", std::string(10, 'w'), 0));
}

// 256 bytes of words of 1 to 9 letters: every cut falls on a space, and only those spaces go.
std::string LongText()
{
    std::string text;
    for (std::size_t word = 0; text.size() < 256; ++word)
        text += std::string(word % 9 + 1, static_cast<char>('a' + word % 26)) + ' ';
    text.resize(255);
    text += 'z';
    return text;
}

TEST_F(ChatLogTest, NothingOfAMessageIsLost)
{
    const std::string text = LongText();
    Add("Ana", text, 0);

    ASSERT_GT(m_log.entries.size(), 2u);
    std::string joined;
    for (auto entry = m_log.entries.rbegin(); entry != m_log.entries.rend(); ++entry)
        joined += (joined.empty() ? "" : " ") + entry->text;
    EXPECT_EQ(joined, text);
}

TEST_F(ChatLogTest, TheNameGoesOnTheFirstLineOnly)
{
    Add("Ana", LongText(), 3);

    ASSERT_GT(m_log.entries.size(), 2u);
    EXPECT_EQ(m_log.entries.back().name, "Ana");
    for (std::size_t at = 0; at + 1 < m_log.entries.size(); ++at)
    {
        EXPECT_EQ(m_log.entries[at].name, "") << at;
        EXPECT_EQ(m_log.entries[at].type, 3) << at;
    }
}

// The entries are newest first, and the newest is drawn at the bottom: the message reads downwards.
TEST_F(ChatLogTest, TheLastLineIsTheNewestRow)
{
    Add("Ana", "primera", 0);
    Add("Beto", std::string(30, 'a') + " " + std::string(30, 'b') + " fin", 0);

    ASSERT_EQ(m_log.entries.size(), 4u);
    EXPECT_EQ(m_log.entries[0].text, "fin");
    EXPECT_EQ(m_log.entries[1].text, std::string(30, 'b'));
    EXPECT_EQ(m_log.entries[2].text, std::string(30, 'a'));
    EXPECT_EQ(m_log.entries[3].text, "primera");
}

// Ruling R4: a scrolled log moves one step for each message, not for each of its lines.
TEST_F(ChatLogTest, TheScrollMovesOnceAMessage)
{
    for (int at = 0; at < 20; ++at)
        Add("Ana", "hola", 0);
    m_log.scroll = 3;

    Add("Ana", LongText(), 0);

    ASSERT_GT(m_log.entries.size(), 22u);
    EXPECT_EQ(m_log.scroll, 4);
}

// Ruling R4: the lines after the first do not take the name's room: they are 180 wide, as the second one was.
TEST_F(ChatLogTest, TheLinesAfterTheFirstStay180Wide)
{
    Add("Abcdefghij", LongText(), 0);

    ASSERT_GT(m_log.entries.size(), 2u);
    for (std::size_t at = 0; at + 1 < m_log.entries.size(); ++at)
    {
        const std::string& line = m_log.entries[at].text;
        EXPECT_LE(m_letters.Measure(FontKind::Normal, line).width, Client::Ui::ChatWrapWidth) << line;
    }
}

// 0x45db70 compares with the newest entries: a long message's last line.
TEST_F(ChatLogTest, SaidRecentlyStillLooksAtTheNewestLine)
{
    Add("Ana", std::string(30, 'a') + " " + std::string(20, 'b'), 0);

    EXPECT_TRUE(Client::Ui::SaidRecently(m_log, std::string(16, 'b'), 1));
    EXPECT_FALSE(Client::Ui::SaidRecently(m_log, std::string(16, 'a'), 1));
}

// ~len(name) + ~len(text) − 2 < 0x14: 19 bytes go in whole even if they measure more than 180.
TEST_F(ChatLogTest, NineteenBytesBetweenNameAndTextAreNeverCut)
{
    const SettableLetterMeasure wide(20);
    const ChatMeasure measure{.measure = wide, .dcFont = FontKind::Normal, .screen = Screen640};
    const auto added = Client::Ui::AddToTheLog(m_log, m_modes, measure, "Ana", std::string(16, 'b'), 0, 0, false);

    ASSERT_TRUE(added.HasValue()) << added.Error();
    ASSERT_EQ(m_log.entries.size(), 1u);
    EXPECT_EQ(m_log.entries[0].text, std::string(16, 'b'));
}

// "Ã©Ã©Ã©Ã©Ã©" is ten letters, not the five "é" that its bytes spell in UTF-8: with the text's twelve the message goes
// in lines (6 letters of 30 fill 180).
TEST_F(ChatLogTest, TheNamesLettersAreTheOnesItIsShownWith)
{
    m_letters = SettableLetterMeasure(30);
    const std::string name = "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9";

    Add(name, "aaaa bbbb cc", 0);

    ASSERT_EQ(m_log.entries.size(), 3u);
    EXPECT_EQ(m_log.entries[2], Entry(name, "aaaa", 0));
}

// 0x459d21: a long text that measures less than a point per letter divides by zero in the original.
TEST_F(ChatLogTest, ATextOfLettersNarrowerThanAPointIsTheOriginalsDivisionByZero)
{
    const FixedMeasure fixed;
    const ChatMeasure measure{.measure = fixed, .dcFont = FontKind::Normal, .screen = Screen640};
    const auto added = Client::Ui::AddToTheLog(m_log, m_modes, measure, "Ana", std::string(300, 'c'), 0, 0, false);

    EXPECT_FALSE(added.HasValue());
}

TEST_F(ChatLogTest, NormalChatIsDroppedWithoutF2)
{
    m_modes.showChat = false;
    Add("Ana", "hola", 3);
    Add("Ana", "aviso", 1);

    ASSERT_EQ(m_log.entries.size(), 1u);
    EXPECT_EQ(m_log.entries[0].type, 1);
}

// 0x45dc40, 0x45ddc0 and 0x45bb20's 0x26 with the filter set and 0x77f3b78.
TEST_F(ChatLogTest, TheFilterLetsInOnlyNormalChatWithOneOfItsWordsAndRings)
{
    EXPECT_EQ(Client::Ui::SetTheChatFilter(m_log, "/filter dragon alas", Latin), Client::Ui::FilterOnText);
    EXPECT_EQ(Client::Ui::JoinedChatFilter(m_log), "dragon, alas");

    Add("Ana", "vendo escudo", 3);
    EXPECT_TRUE(m_log.entries.empty());

    const auto rung = Client::Ui::AddToTheLog(m_log, m_modes, Measure(), "Ana", "compro alas", 3, 0, true);
    ASSERT_TRUE(rung.HasValue()) << rung.Error();
    EXPECT_EQ(rung.Value(), std::optional{Client::Ui::ChatFilterSound});
    // The other types do not go through the filter.
    Add("Ana", "vendo escudo", 0);
    EXPECT_EQ(m_log.entries.size(), 2u);

    EXPECT_EQ(Client::Ui::SetTheChatFilter(m_log, "/filter", Latin), Client::Ui::FilterOffText);
    EXPECT_EQ(Client::Ui::SetTheChatFilter(m_log, "/filter", Latin), std::nullopt);
}

// The lengths of all the words must add up to less than 31; the first one that does not fit cuts them all.
TEST_F(ChatLogTest, TheFilterWordsMustAddUpToLessThan31Bytes)
{
    EXPECT_EQ(Client::Ui::SetTheChatFilter(m_log, "/filter " + std::string(31, 'x'), Latin), std::nullopt);
    EXPECT_TRUE(m_log.filter[0].empty());

    EXPECT_EQ(
        Client::Ui::SetTheChatFilter(m_log, "/filter " + std::string(20, 'x') + " " + std::string(11, 'y'), Latin),
        Client::Ui::FilterOnText);
    EXPECT_EQ(m_log.filter[0], std::string(20, 'x'));
    EXPECT_TRUE(m_log.filter[1].empty());
}

// Both empty, with the log outside its window and not scrolled: every entry ages.
TEST_F(ChatLogTest, AnEmptyMessageAgesTheLogOnlyOutsideItsWindowAndUnscrolled)
{
    Add("Ana", "hola", 0);
    Add("", "", 0);
    EXPECT_EQ(m_log.entries[0].age, 1u);

    m_modes.placement = 1;
    Add("", "", 0);
    EXPECT_EQ(m_log.entries[0].age, 1u);
    EXPECT_EQ(m_log.entries.size(), 1u);
}

// 0x47a050: from 150 on it drops the oldest.
TEST_F(ChatLogTest, TheLogKeeps150)
{
    for (int i = 0; i < 151; ++i)
        Add("Ana", "uno", 0);
    EXPECT_EQ(m_log.entries.size(), 150u);
}

// 0x45bfe0 with −6, not scrolled and outside its window: counts rows with their ages up to 6.
TEST_F(ChatLogTest, TheAgedScrollCountsRowsWithTheirAges)
{
    for (int i = 0; i < 20; ++i)
        m_log.entries.push_back(Entry("Ana", "uno", 0));
    m_log.entries[2].age = 3;

    Client::Ui::ScrollTheLog(m_log, m_modes, -6);

    // 1, 2, 2 + 1 + 3 = 6: the third.
    EXPECT_EQ(m_log.scroll, 3);
}

TEST_F(ChatLogTest, ScrollingStopsAtTheOldestRows)
{
    for (int i = 0; i < 10; ++i)
        m_log.entries.push_back(Entry("Ana", "uno", 0));
    m_modes.placement = 1;

    Client::Ui::ScrollTheLog(m_log, m_modes, -100);
    EXPECT_EQ(m_log.scroll, 4);
    Client::Ui::ScrollTheLog(m_log, m_modes, 100);
    EXPECT_EQ(m_log.scroll, 0);
}

// 0x45d8c0, F4 and the second button: (0, 6) → (1, 3) → (1, 6) → (1, 30) → (0, 6).
TEST_F(ChatLogTest, F4CyclesTheSizes)
{
    Client::Ui::CycleTheLogSize(m_log, m_modes);
    EXPECT_EQ(m_modes.placement, 1);
    EXPECT_EQ(m_log.rows, 3);
    Client::Ui::CycleTheLogSize(m_log, m_modes);
    EXPECT_EQ(m_log.rows, 6);
    Client::Ui::CycleTheLogSize(m_log, m_modes);
    EXPECT_EQ(m_log.rows, 30);
    Client::Ui::CycleTheLogSize(m_log, m_modes);
    EXPECT_EQ(m_modes.placement, 0);
    EXPECT_EQ(m_log.rows, 6);
}

// 0x45db70: among the first n, one with the same first 16 bytes or with an age.
TEST_F(ChatLogTest, SaidRecentlyLooksAtTheFirst16BytesOrAnAge)
{
    Add("Ana", "abcdefghijklmnopXYZ", 0);
    EXPECT_TRUE(Client::Ui::SaidRecently(m_log, "abcdefghijklmnop", 1));
    EXPECT_FALSE(Client::Ui::SaidRecently(m_log, "otra cosa", 1));
    m_log.entries[0].age = 1;
    EXPECT_TRUE(Client::Ui::SaidRecently(m_log, "otra cosa", 1));
}

// An 11-byte name has no '\0' and reads on into the text.
TEST_F(ChatLogTest, AnElevenByteNameRunsIntoTheText)
{
    Add("Abcdefghijkl", "hola", 0);
    EXPECT_EQ(m_log.entries[0].name, "Abcdefghijk");
    EXPECT_EQ(Client::Ui::NameOf(m_log.entries[0]), "Abcdefghijkhola");
}

// 0x555190: with an empty name or a system type, also to the old area; other people's chat, not.
TEST(MessageLogTest, TheOldAreaTakesOnlyNamelessOrSystemMessages)
{
    const SettableLetterMeasure letters;
    ChatLogState log;
    Client::Ui::MessageAreaState area;
    const Client::Ui::MessageSink sink{
        .log = log,
        .area = area,
        .modes = ChatModes{},
        .measure = ChatMeasure{.measure = letters, .dcFont = FontKind::Normal, .screen = Screen640, .server = Latin}};

    ASSERT_TRUE(Client::Ui::AddMessage(sink, "Ana", "hola", 0).HasValue());
    EXPECT_EQ(area.count, 0);
    ASSERT_TRUE(Client::Ui::AddMessage(sink, "Ana", "aviso", 1).HasValue());
    ASSERT_TRUE(Client::Ui::AddMessage(sink, "", "suelto", 0).HasValue());
    EXPECT_EQ(area.count, 2);
    EXPECT_EQ(area.rows[0].text, "aviso");
    EXPECT_EQ(area.rows[1].text, "suelto");
    EXPECT_EQ(log.entries.size(), 3u);
    EXPECT_EQ(area.clock, Client::Ui::MessageClockSteps);
}

// 0x5554b0: 151 steps from 150 to the empty message.
TEST(MessageLogTest, TheClockAddsAnEmptyMessageEvery151Steps)
{
    const SettableLetterMeasure letters;
    ChatLogState log;
    log.entries.push_back(Entry("Ana", "hola", 0));
    Client::Ui::MessageAreaState area;
    area.clock = Client::Ui::MessageClockSteps;
    const Client::Ui::MessageSink sink{
        .log = log,
        .area = area,
        .modes = ChatModes{},
        .measure = ChatMeasure{.measure = letters, .dcFont = FontKind::Normal, .screen = Screen640, .server = Latin}};

    for (int step = 0; step < 150; ++step)
        ASSERT_TRUE(Client::Ui::StepTheMessageClock(sink).HasValue());
    EXPECT_EQ(log.entries[0].age, 0u);
    EXPECT_EQ(area.count, 0);
    ASSERT_TRUE(Client::Ui::StepTheMessageClock(sink).HasValue());
    EXPECT_EQ(log.entries[0].age, 1u);
    EXPECT_EQ(area.count, 1);
    EXPECT_EQ(area.clock, Client::Ui::MessageClockSteps);
}

// The word wrap (chat Task 4), which the log cuts with (chat Task 12): letters of 6 columns on a 640 screen make a
// 180-column line 30 bytes, so the first byte that does not fit is the one at index 30.
std::vector<std::string> WordLinesWith(const ITextMeasure& letters, std::string_view text)
{
    auto wrapped = Client::Ui::WrapAtWords(text, letters, FontKind::Normal, Screen640, Client::Ui::ChatWrapWidth);
    EXPECT_TRUE(wrapped.HasValue()) << (wrapped.HasValue() ? "" : wrapped.Error());
    return wrapped.HasValue() ? wrapped.Value() : std::vector<std::string>{};
}

std::vector<std::string> WordLines(std::string_view text)
{
    const SettableLetterMeasure letters;
    return WordLinesWith(letters, text);
}

TEST(WrapAtWordsTest, WrapAtWordsCutsAtTheLastSpaceThatFits)
{
    // Spaces at 4, 9, 14, 19, 24, 29 and 34; the line of 30 bytes ends before the one at 29.
    const std::vector<std::string> lines = WordLines("aaaa bbbb cccc dddd eeee ffff gggg hhhh");

    EXPECT_EQ(lines, (std::vector<std::string>{"aaaa bbbb cccc dddd eeee ffff", "gggg hhhh"}));
}

TEST(WrapAtWordsTest, TheSpaceAtTheCutGoesInNeitherLine)
{
    const std::vector<std::string> lines = WordLines("aaaa bbbb cccc dddd eeee ffff gggg hhhh");

    ASSERT_EQ(lines.size(), 2u);
    EXPECT_NE(lines[0].back(), ' ');
    EXPECT_NE(lines[1].front(), ' ');
    EXPECT_EQ(lines[0].size() + 1 + lines[1].size(),
              std::string_view("aaaa bbbb cccc dddd eeee ffff gggg hhhh").size());
}

// The first byte that did not fit (index 30) is a space: the line keeps all 30 bytes and the next starts after it.
TEST(WrapAtWordsTest, ASpaceRightAfterTheLineKeepsAllItsBytes)
{
    const std::vector<std::string> lines = WordLines(std::string(30, 'a') + " bbb");

    EXPECT_EQ(lines, (std::vector<std::string>{std::string(30, 'a'), "bbb"}));
}

TEST(WrapAtWordsTest, AWordWiderThanALineIsCutWhereWrapByWidthCutsIt)
{
    const SettableLetterMeasure letters;
    const std::string text(70, 'w');
    const auto today =
        Client::Ui::WrapByWidth(text, letters, FontKind::Normal, Screen640, Client::Ui::ChatWrapWidth, 3, 0);
    ASSERT_TRUE(today.HasValue());

    EXPECT_EQ(WordLines(text), today.Value().lines);
    EXPECT_EQ(WordLines(text),
              (std::vector<std::string>{std::string(30, 'w'), std::string(30, 'w'), std::string(10, 'w')}));
}

// A space at index 0 is not in [1, count]: it is not a cut.
TEST(WrapAtWordsTest, ALeadingSpaceIsNotACut)
{
    const std::vector<std::string> lines = WordLines(" " + std::string(45, 'w'));

    EXPECT_EQ(lines, (std::vector<std::string>{" " + std::string(29, 'w'), std::string(16, 'w')}));
}

// A space with only spaces before it in its line is not a cut either: it would leave a row with no letters.
TEST(WrapAtWordsTest, TwoSpacesAtTheStartAreNotACut)
{
    const std::vector<std::string> lines = WordLines("  " + std::string(60, 'w'));

    EXPECT_EQ(lines, (std::vector<std::string>{"  " + std::string(28, 'w'), std::string(30, 'w'), "ww"}));
}

// Five spaces across the cut: the three that start the next line stay with the long word after them.
TEST(WrapAtWordsTest, SeveralSpacesAtACutLeaveNoRowWithoutLetters)
{
    const std::vector<std::string> lines = WordLines(std::string(29, 'a') + "     " + std::string(40, 'w'));

    // The first line keeps one space, the one at the cut goes and three start the second.
    EXPECT_EQ(lines, (std::vector<std::string>{std::string(29, 'a') + " ", "   " + std::string(27, 'w'),
                                               std::string(13, 'w')}));
}

TEST(WrapAtWordsTest, ATextThatFitsIsOneLine)
{
    EXPECT_EQ(WordLines("hola mundo"), (std::vector<std::string>{"hola mundo"}));
    EXPECT_EQ(WordLines(std::string(30, 'a')), (std::vector<std::string>{std::string(30, 'a')}));
}

// Letters of two widths (spaces and 'i' narrow, the rest wide), so the first guess of the halving is wrong and its
// ±4 slack and the move back to a space both matter.
class TwoWidthMeasure final : public ITextMeasure
{
public:
    [[nodiscard]] TextExtent Measure(FontKind /*font*/, std::string_view text) const override
    {
        int width = 0;
        for (const char letter : text)
            width += letter == ' ' || letter == 'i' ? 3 : 8;
        return {width, 13};
    }
};

// Every line is at most what WrapByWidth cuts from the same rest, and measures at most 180 + 4.
TEST(WrapAtWordsTest, NoLineMeasuresMoreThanWrapByWidthsCut)
{
    const TwoWidthMeasure letters;
    const std::string text = "iiii palabras wwww de la linea iiiiiiii larga con espacios y mas palabras de otra "
                             "manera iiii hasta pasar de tres lineas, quedando bien lejos del final de la linea";
    const auto wrapped = Client::Ui::WrapAtWords(text, letters, FontKind::Normal, Screen640, Client::Ui::ChatWrapWidth);
    ASSERT_TRUE(wrapped.HasValue()) << wrapped.Error();
    const std::vector<std::string>& lines = wrapped.Value();

    ASSERT_GT(lines.size(), 3u);
    std::size_t start = 0;
    for (const std::string& line : lines)
    {
        const std::string_view rest = std::string_view(text).substr(start);
        const auto today =
            Client::Ui::WrapByWidth(rest, letters, FontKind::Normal, Screen640, Client::Ui::ChatWrapWidth, 1, 0);
        ASSERT_TRUE(today.HasValue());
        EXPECT_LE(line.size(), today.Value().lines[0].size()) << line;
        EXPECT_LE(letters.Measure(FontKind::Normal, line).width, Client::Ui::ChatWrapWidth + 4) << line;
        start += line.size() + 1;
    }
}

// A letter wider than the line leaves a count of 0: the cut takes one byte, so the text ends instead of looping.
TEST(WrapAtWordsTest, ALetterWiderThanTheLineTakesOneByteEach)
{
    const SettableLetterMeasure wide(200);

    EXPECT_EQ(WordLinesWith(wide, "ab"), (std::vector<std::string>{"a", "b"}));
}

// "mañana" is six letters and seven bytes: with the 30 letters up to its end the line keeps it, and a count of bytes
// would have pushed it to the next line.
TEST(WrapAtWordsTest, AnAccentedLetterIsOneLetterOfTheCut)
{
    const std::vector<std::string> lines = WordLines(std::string(23, 'a') + " mañana x");

    EXPECT_EQ(lines, (std::vector<std::string>{std::string(23, 'a') + " mañana", "x"}));
}

TEST(WrapAtWordsTest, TheErrorIsWrapByWidths)
{
    const FixedMeasure narrow;
    const std::string text(300, 'a');
    const auto today =
        Client::Ui::WrapByWidth(text, narrow, FontKind::Normal, Screen640, Client::Ui::ChatWrapWidth, 2, 0);
    ASSERT_FALSE(today.HasValue());

    const auto wrapped = Client::Ui::WrapAtWords(text, narrow, FontKind::Normal, Screen640, Client::Ui::ChatWrapWidth);

    ASSERT_FALSE(wrapped.HasValue());
    EXPECT_EQ(wrapped.Error(), today.Error());
}

// The lines are cut where the original's were, a byte a letter: SettableLetterMeasure counts both the same.
TEST(WrapAtWordsTest, BothEncodingsOfATextHaveTheSameLines)
{
    const SettableLetterMeasure letters;
    const std::string utf8 = "¿Qué señal tenés mañana? Después de la canción, camión y avión se van también";

    const std::vector<std::string> lines = WordLinesWith(letters, utf8);
    std::vector<std::string> decoded = WordLinesWith(letters, Client::Tests::RecordedBytes(utf8));
    for (std::string& line : decoded)
        line = Client::Tests::OfRecordedBytes(line);

    EXPECT_EQ(lines.size(), 3u);
    EXPECT_EQ(lines, decoded);
}

TEST(WrapByWidthTest, BothEncodingsOfATextHaveTheSameLines)
{
    const SettableLetterMeasure letters;
    std::string utf8;
    for (int letter = 0; letter < 70; ++letter)
        utf8 += letter % 3 == 0 ? "ñ" : "a";

    const auto lines =
        Client::Ui::WrapByWidth(utf8, letters, FontKind::Normal, Screen640, Client::Ui::ChatWrapWidth, 4, 0);
    const auto ofTheBytes = Client::Ui::WrapByWidth(Client::Tests::RecordedBytes(utf8), letters, FontKind::Normal,
                                                    Screen640, Client::Ui::ChatWrapWidth, 4, 0);

    ASSERT_TRUE(lines.HasValue());
    ASSERT_TRUE(ofTheBytes.HasValue());
    EXPECT_EQ(lines.Value().result, ofTheBytes.Value().result);
    for (std::size_t line = 0; line < 4; ++line)
        EXPECT_EQ(lines.Value().lines[line], Client::Tests::OfRecordedBytes(ofTheBytes.Value().lines[line])) << line;
}

// 0x45bb20: with under 20 letters between the name and the text, the message goes whole with no cut.
TEST(ChatLogLettersTest, AMessageIsShortByItsLetters)
{
    ChatLogState log;
    // Eighteen of these letters are wider than a line, and a short message goes in one all the same.
    const SettableLetterMeasure letters(12);
    std::string message;
    for (int letter = 0; letter < 16; ++letter)
        message += "é";
    message += " é";

    ASSERT_TRUE(Client::Ui::AddToTheLog(log, {}, ChatMeasure{.measure = letters, .screen = Screen640}, "", message,
                                        Client::Ui::SystemMessage, 0, false)
                    .HasValue());

    ASSERT_EQ(log.entries.size(), 1u);
    EXPECT_EQ(log.entries[0].text, message);
}

// The log's texts are UTF-8: the first sixteen letters of both, whatever their bytes.
TEST_F(ChatLogTest, TheRecentTextsAreComparedByTheirLetters)
{
    m_log.entries.push_front(
        Client::Ui::ChatEntry{.blink = 0, .name = "Tero", .text = "ñandu corre poco", .type = 3, .param = 0, .age = 0});
    EXPECT_TRUE(Client::Ui::SaidRecently(m_log, "ñandu corre poco por el monte", 1));
    EXPECT_FALSE(Client::Ui::SaidRecently(m_log, "ñandu corre poca", 1));
    EXPECT_FALSE(Client::Ui::SaidRecently(m_log, "nandu corre poco", 1));
}

// The words are typed in the server's bytes and kept as letters: they find the letters of the log's texts, which are
// UTF-8. The two bytes of "Í¡" in windows-1252 are also one letter in UTF-8.
TEST_F(ChatLogTest, TheFilterReadsItsWordsInTheServersEncoding)
{
    ASSERT_EQ(Client::Ui::SetTheChatFilter(m_log,
                                           "/filter \xf1"
                                           "andu \xcd\xa1",
                                           Latin),
              Client::Ui::FilterOnText);
    EXPECT_EQ(Client::Ui::JoinedChatFilter(m_log), "ñandu, Í¡");
    EXPECT_TRUE(Client::Ui::PassesTheChatFilter(m_log, "un ñandu"));
    EXPECT_TRUE(Client::Ui::PassesTheChatFilter(m_log, "Í¡"));
    EXPECT_FALSE(Client::Ui::PassesTheChatFilter(m_log, "nandu"));

    ASSERT_EQ(Client::Ui::SetTheChatFilter(m_log, "/filter \xc8\xe2\xe0\xed", Client::Core::TextEncoding::Windows1251),
              Client::Ui::FilterOnText);
    EXPECT_EQ(Client::Ui::JoinedChatFilter(m_log), "Иван");
    EXPECT_TRUE(Client::Ui::PassesTheChatFilter(m_log, "привет Иван"));
    // The name of who speaks is in the server's bytes.
    Add("\xc8\xe2\xe0\xed", "hola", 3);
    ASSERT_EQ(m_log.entries.size(), 1u);
    Add("\xcf\xe5\xf2\xf0", "hola", 3);
    EXPECT_EQ(m_log.entries.size(), 1u);
}
} // namespace
