#include "support/NpcWindowDocuments.h"
#include "support/WindowPixels.h"

#include <gtest/gtest.h>

#include <cstddef>

// The trade and the personal shops drawn by season1's documents are the ported windows (support/WindowPixels.h), at
// every screen they were recorded at.
namespace Client::Tests
{
namespace
{
class TradePixelsTest : public WindowPixelsTest
{
};

class PersonalShopPixelsTest : public WindowPixelsTest
{
};

TEST_F(TradePixelsTest, TheTradeDocumentDrawsThePortedTradeAt1024x768)
{
    const std::size_t drawn = ExpectTheSamePixelsOn<TradeDocument>({1024, 768});
    if (!IsSkipped())
    {
        EXPECT_GT(drawn, 30U);
    }
}

TEST_F(TradePixelsTest, TheTradeDocumentDrawsThePortedTradeAt1920x1080)
{
    const std::size_t drawn = ExpectTheSamePixelsOn<TradeDocument>({1920, 1080});
    if (!IsSkipped())
    {
        EXPECT_GT(drawn, 30U);
    }
}

TEST_F(TradePixelsTest, TheOthersMarkIsTheGamesTexture)
{
    const std::size_t drawn = ExpectTheSamePixelsOn<TradeDocument>({1024, 768}, "comercio-gremio");
    if (IsSkipped())
        return;
    EXPECT_GT(drawn, 0U);
    // The ported window drew the mark from the game's own texture, and so does the document (the pixels above).
    EXPECT_GT(m_marked, 0U);
}

TEST_F(PersonalShopPixelsTest, ThePersonalShopDocumentDrawsThePortedWindowAt1024x768)
{
    const std::size_t drawn = ExpectTheSamePixelsOn<PersonalShopDocument>({1024, 768});
    if (!IsSkipped())
    {
        EXPECT_GT(drawn, 15U);
    }
}

TEST_F(PersonalShopPixelsTest, ThePersonalShopDocumentDrawsThePortedWindowAt1920x1080)
{
    const std::size_t drawn = ExpectTheSamePixelsOn<PersonalShopDocument>({1920, 1080});
    if (!IsSkipped())
    {
        EXPECT_GT(drawn, 15U);
    }
}

TEST_F(PersonalShopPixelsTest, TheStatesOfTheirOwnScreenDrawTheSamePixels)
{
    const std::size_t small = ExpectTheSamePixelsOn<PersonalShopDocument>({800, 600});
    if (IsSkipped())
        return;
    EXPECT_EQ(small, 2U);
    EXPECT_EQ(ExpectTheSamePixelsOn<PersonalShopDocument>({2560, 1440}), 4U);
}
} // namespace
} // namespace Client::Tests
