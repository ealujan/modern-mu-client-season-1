#include "Core/LetterBuffer.h"

#include <gtest/gtest.h>

namespace
{
using Client::Core::LetterBuffer;

TEST(LetterBufferTest, ATextOfEitherEncodingTakesAPlaceForEachLetter)
{
    LetterBuffer<8> bytes;
    LetterBuffer<8> utf8;
    bytes.Put(0, "\xf1\xf1\xf1\xf1");
    utf8.Put(0, "ññññ");

    EXPECT_EQ(bytes.TextFrom(0), "\xf1\xf1\xf1\xf1");
    EXPECT_EQ(bytes.TextFrom(3), "\xf1");
    EXPECT_EQ(utf8.TextFrom(0), "ññññ");
    EXPECT_EQ(utf8.TextFrom(3), "ñ");
    EXPECT_EQ(utf8.TextFrom(4), "");
}

// As the original's strcpy calls of two contiguous rows leave them (Q-C1366).
TEST(LetterBufferTest, ATextThatRunsPastItsPartGoesOnInTheNext)
{
    LetterBuffer<8> rows;
    rows.Put(0, "añadió");
    rows.Put(4, "no");

    EXPECT_EQ(rows.TextFrom(0), "añadno");
    EXPECT_EQ(rows.TextFrom(4), "no");
}

TEST(LetterBufferTest, AShorterTextEndsWithItsZeroAndLeavesWhatWasBehind)
{
    LetterBuffer<8> buffer;
    buffer.Put(0, "camión");
    buffer.Put(0, "ña");

    EXPECT_EQ(buffer.TextFrom(0), "ña");
    EXPECT_EQ(buffer.TextFrom(3), "ión");
    buffer.Clear();
    EXPECT_EQ(buffer.TextFrom(3), "");
    EXPECT_EQ(buffer, LetterBuffer<8>{});
}
} // namespace
