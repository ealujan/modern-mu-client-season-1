#include "Gui/ExactColors.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Render/SpriteVertex.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <vector>

namespace Client::Gui
{
namespace
{
class ExactColorsTest : public ::testing::Test
{
protected:
    [[nodiscard]] std::size_t Warnings() const
    {
        return static_cast<std::size_t>(std::ranges::count(m_sink.levels, Core::LogLevel::Warning));
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    ExactColors m_exact{m_log};
};

TEST_F(ExactColorsTest, ColorsOfTheVertexCountAreUsedAndSilent)
{
    const std::vector<Render::Color> given(3);

    EXPECT_EQ(m_exact.For(given, 3).size(), 3u);
    EXPECT_EQ(Warnings(), 0u);
}

// The colors of a geometry whose vertex count is not theirs would be dropped for the bytes, the error the exact colors
// were made to avoid, so it is said once.
TEST_F(ExactColorsTest, ColorsOfAnotherCountAreDroppedAndWarnOnce)
{
    const std::vector<Render::Color> two(2);
    const std::vector<Render::Color> five(5);

    EXPECT_TRUE(m_exact.For(two, 3).empty());
    EXPECT_TRUE(m_exact.For(five, 3).empty());
    EXPECT_EQ(Warnings(), 1u);
}

TEST_F(ExactColorsTest, NoColorsAreSilent)
{
    EXPECT_TRUE(m_exact.For({}, 3).empty());
    EXPECT_EQ(Warnings(), 0u);
}
} // namespace
} // namespace Client::Gui
