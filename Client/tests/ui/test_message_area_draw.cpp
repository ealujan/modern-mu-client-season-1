#include "Ui/MessageArea.h"

#include "Core/PixelSize.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "support/RecordingTextDrawer.h"
#include "Ui/MessageViews.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

// Client::Ui::FillTheMessageArea (0x5554e0). The text is invented.
namespace
{
using Client::Core::PixelSize;
using Client::Render::SpriteBatch;
using Client::Render::Text::FontKind;
using Client::Render::Text::TextColors;
using Client::Tests::RecordingTextDrawer;
using Client::Ui::MessageAreaState;
using Client::Ui::MessageAreaView;
using Client::Ui::MessageFillContext;
using Client::Ui::MessageFrameState;

constexpr PixelSize Screen640{640, 480};
constexpr int RowHeight = 13;
constexpr int CrywolfOffset = 0x89;

class MessageAreaDrawTest : public ::testing::Test
{
protected:
    MessageAreaDrawTest() : m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
    }

    void PutRow(std::size_t shown)
    {
        m_area.rows[static_cast<std::size_t>(Client::Ui::FirstShownRow) + shown].text = "invented";
    }

    void DrawAt(std::uint8_t crywolfStage)
    {
        m_lines.clear();
        m_view.crywolfStage = crywolfStage;
        const MessageFillContext context{.screen = m_sprites.Screen(),
                                         .measure = m_text,
                                         .dcFont = m_dcFont,
                                         .textColors = m_colors,
                                         .textWidth = m_textWidth,
                                         .textHeight = m_textHeight};
        Client::Ui::FillTheMessageArea(m_area, m_frame, context, m_view, m_lines);
    }

    SpriteBatch m_sprites;
    RecordingTextDrawer m_text;
    FontKind m_dcFont = FontKind::Bold;
    TextColors m_colors{};
    std::int32_t m_textWidth = 0;
    std::int32_t m_textHeight = 0;
    MessageAreaState m_area;
    MessageFrameState m_frame;
    MessageAreaView m_view;
    std::vector<Client::Ui::MessageLine> m_lines;
};

// 0x5554e0 reads 0x723c05: only with 3 or 4 the rows go 0x89 lower.
TEST_F(MessageAreaDrawTest, OnlyTheCrywolfStagesThreeAndFourLowerTheRows)
{
    PutRow(0);
    PutRow(2);

    for (const std::uint8_t stage : std::initializer_list<std::uint8_t>{3, 4})
    {
        DrawAt(stage);

        ASSERT_EQ(m_lines.size(), 2u) << "stage " << int{stage};
        EXPECT_EQ(m_lines[0].top, CrywolfOffset) << "stage " << int{stage};
        EXPECT_EQ(m_lines[1].top, 2 * RowHeight + CrywolfOffset) << "stage " << int{stage};
    }
    for (const std::uint8_t stage : std::initializer_list<std::uint8_t>{0, 1, 2, 5, 6, 0xff})
    {
        DrawAt(stage);

        ASSERT_EQ(m_lines.size(), 2u) << "stage " << int{stage};
        EXPECT_EQ(m_lines[0].top, 0) << "stage " << int{stage};
        EXPECT_EQ(m_lines[1].top, 2 * RowHeight) << "stage " << int{stage};
    }
}
} // namespace
