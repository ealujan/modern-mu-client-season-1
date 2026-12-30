#include "Ui/MessageArea.h"

#include "Core/Letters.h"
#include "Core/TextCodec.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"

#include <cstddef>
#include <gtest/gtest.h>

#include <string>
#include <string_view>

// How the old area (0x555190) and the notices (0x554610) split a long text: from 256 pixels at 1,024's letters, and at
// a space, as MuMain's CutText. The texts are invented.
namespace
{
using Client::Render::Text::FontKind;
using Client::Render::Text::ITextMeasure;
using Client::Render::Text::TextExtent;
using Client::Ui::HalvedText;
using Client::Ui::MessageAreaState;
using Client::Ui::SplitInHalf;

// 31 letters: 0x5549a0 cuts it after "mensajer", from half minus 2 to half plus 2 without a space.
constexpr auto Latin = Client::Core::TextEncoding::Windows1252;
constexpr std::string_view Messenger = "Llego un mensajero con noticias";
// 9 pixels a letter: 279 for the text alone and 297 with the ": " of 0x555190, both past 256.
constexpr int WideLetter = 9;

// WideLetter pixels a letter, on a screen whose letters are `growth` times 1,024's.
class GrownLetterMeasure final : public ITextMeasure
{
public:
    explicit GrownLetterMeasure(float growth) : m_growth(growth) {}

    [[nodiscard]] TextExtent Measure(FontKind /*font*/, std::string_view text) const override
    {
        return {static_cast<int>(Client::Core::LettersIn(text)) * WideLetter, 13};
    }

    [[nodiscard]] float LetterGrowth(FontKind /*font*/) const override
    {
        return m_growth;
    }

private:
    float m_growth;
};

// 1920 × 1080's letters are about 1.46 times 1,024's: 9 pixels there are about 6 at 1,024.
constexpr float GrownLetters = 1.5f;
// The name of the second row of a split message: 10 spaces.
const std::string ContinuedName(10, ' ');

TEST(SplitInHalfTest, AWordAtTheHalfIsNotCut)
{
    const HalvedText halves = SplitInHalf(Messenger);

    EXPECT_EQ(halves.head, "Llego un");
    EXPECT_EQ(halves.tail, "mensajero con noticias");
}

TEST(SplitInHalfTest, WithoutASpaceUpToTheHalfItCutsAtTheFirstOneAfter)
{
    const HalvedText halves = SplitInHalf("Bienvenidisimos todos");

    EXPECT_EQ(halves.head, "Bienvenidisimos");
    EXPECT_EQ(halves.tail, "todos");
}

// No space to cut at: 0x5549a0's cut at half plus 2.
TEST(SplitInHalfTest, ATextWithoutSpacesKeepsTheOriginalsCut)
{
    const HalvedText halves = SplitInHalf("abcdefghij");

    EXPECT_EQ(halves.head, "abcdefg");
    EXPECT_EQ(halves.tail, "hij");
}

// A cut at the first byte would leave the head empty.
TEST(SplitInHalfTest, ASpaceOnlyAtTheStartIsNoPlaceToCut)
{
    const HalvedText halves = SplitInHalf(" abcdefghij");

    EXPECT_EQ(halves.head, " abcdef");
    EXPECT_EQ(halves.tail, "ghij");
}

// 297 pixels with letters 1.5 times 1,024's are 198 at 1,024: one row, as at 1024 × 768.
TEST(MessageAreaSplitTest, AMessageUnder256At1024sLettersStaysOnOneRow)
{
    const GrownLetterMeasure measure(GrownLetters);
    MessageAreaState area;

    Client::Ui::AddToTheMessageArea(area, measure, FontKind::Normal, "", Messenger, Client::Ui::SystemMessage, Latin);

    EXPECT_EQ(area.count, 1);
    EXPECT_EQ(area.rows[0].text, Messenger);
}

TEST(MessageAreaSplitTest, AMessageFrom256At1024sLettersSplitsAtASpace)
{
    const GrownLetterMeasure measure(1.0f);
    MessageAreaState area;

    Client::Ui::AddToTheMessageArea(area, measure, FontKind::Normal, "", Messenger, Client::Ui::SystemMessage, Latin);

    ASSERT_EQ(area.count, 2);
    EXPECT_EQ(area.rows[0].name, "");
    EXPECT_EQ(area.rows[0].text, "Llego un");
    EXPECT_EQ(area.rows[1].name, ContinuedName);
    EXPECT_EQ(area.rows[1].text, "mensajero con noticias");
}

// The row is measured with the name as it is shown: "Ã©Ã©Ã©Ã©Ã©" is ten letters, not the five "é" that its bytes spell
// in UTF-8. With them the line is 261 pixels wide.
TEST(MessageAreaSplitTest, TheNameIsMeasuredAsItIsShown)
{
    const GrownLetterMeasure measure(1.0f);
    MessageAreaState area;
    constexpr std::string_view Name = "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9";

    Client::Ui::AddToTheMessageArea(area, measure, FontKind::Normal, Name, "Llego un mensaje!",
                                    Client::Ui::SystemMessage, Latin);

    ASSERT_EQ(area.count, 2);
    EXPECT_EQ(area.rows[0].name, Name);
    EXPECT_EQ(area.rows[0].text, "Llego un");
}

TEST(NoticeSplitTest, ANoticeUnder256At1024sLettersStaysOne)
{
    const GrownLetterMeasure measure(GrownLetters);
    MessageAreaState area;
    FontKind dcFont = FontKind::Normal;

    Client::Ui::AddNotice(area, measure, dcFont, Messenger, 0);

    EXPECT_EQ(area.noticeCount, 1);
    EXPECT_EQ(area.notices[0].text, Messenger);
}

TEST(NoticeSplitTest, ANoticeFrom256At1024sLettersSplitsAtASpace)
{
    const GrownLetterMeasure measure(1.0f);
    MessageAreaState area;
    FontKind dcFont = FontKind::Normal;

    Client::Ui::AddNotice(area, measure, dcFont, Messenger, 0);

    ASSERT_EQ(area.noticeCount, 2);
    EXPECT_EQ(area.notices[0].text, "Llego un");
    EXPECT_EQ(area.notices[1].text, "mensajero con noticias");
}

// The half is the letters' in either encoding: the same words on each side, though UTF-8 has more bytes before it.
TEST(SplitInHalfTest, BothEncodingsAreCutAtTheSameLetter)
{
    const HalvedText bytes = SplitInHalf("\xf1\xf1\xf1\xf1 \xf1\xf1 abcdefg");
    const HalvedText utf8 = SplitInHalf("ññññ ññ abcdefg");
    EXPECT_EQ(bytes.head, "\xf1\xf1\xf1\xf1 \xf1\xf1");
    EXPECT_EQ(utf8.head, "ññññ ññ");
    EXPECT_EQ(utf8.tail, "abcdefg");

    EXPECT_EQ(SplitInHalf("\xf1\xf1\xf1\xf1\xf1\xf1\xf1\xf1").head, "\xf1\xf1\xf1\xf1\xf1\xf1");
    EXPECT_EQ(SplitInHalf("ññññññññ").head, "ññññññ");
}

TEST(MessageAreaSplitTest, ARowHoldsItsLettersInEitherEncoding)
{
    const GrownLetterMeasure measure(100.0f);
    MessageAreaState area;
    FontKind dcFont = FontKind::Normal;
    std::string accents;
    for (std::size_t letter = 0; letter < Client::Ui::NoticeTextLetters; ++letter)
        accents += "é";

    Client::Ui::AddToTheMessageArea(area, measure, FontKind::Normal, "", accents, Client::Ui::SystemMessage, Latin);
    Client::Ui::AddNotice(area, measure, dcFont, accents, 0);

    EXPECT_EQ(area.rows[0].text.size(), 2 * Client::Ui::MessageAreaTextLetters);
    EXPECT_EQ(area.notices[0].text, accents);
}
} // namespace
