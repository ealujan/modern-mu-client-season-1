#include "Render/Text/Windows1252Measure.h"

#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace
{
using Client::Render::Text::FontKind;
using Client::Render::Text::ITextMeasure;
using Client::Render::Text::TextExtent;
using Client::Render::Text::Windows1252Measure;

constexpr TextExtent AnyExtent{.width = 21, .height = 13};
constexpr float AnyGrowth = 1.5f;

class NotingMeasure final : public ITextMeasure
{
public:
    [[nodiscard]] TextExtent Measure(FontKind font, std::string_view text) const override
    {
        lastFont = font;
        lastText = text;
        return AnyExtent;
    }

    [[nodiscard]] float LetterGrowth(FontKind font) const override
    {
        lastFont = font;
        return AnyGrowth;
    }

    mutable FontKind lastFont = FontKind::Normal;
    mutable std::string lastText;
};

TEST(Windows1252MeasureTest, MeasuresTheGamesBytesAsUtf8)
{
    const NotingMeasure fonts;
    const Windows1252Measure game(fonts);

    EXPECT_EQ(game.Measure(FontKind::Bold, "Ma\xf1"
                                           "ana \x80"),
              AnyExtent);
    EXPECT_EQ(fonts.lastText, "Mañana €");
    EXPECT_EQ(fonts.lastFont, FontKind::Bold);

    EXPECT_EQ(game.Measure(FontKind::Normal, "Lorencia"), AnyExtent);
    EXPECT_EQ(fonts.lastText, "Lorencia");
}

TEST(Windows1252MeasureTest, MeasuresAUtf8TextAsItIs)
{
    const NotingMeasure fonts;
    const Windows1252Measure game(fonts);

    EXPECT_EQ(game.Measure(FontKind::Normal, "Mañana €"), AnyExtent);

    EXPECT_EQ(fonts.lastText, "Mañana €");
}

// The windows divide their measures by it (IGlyphRasterizer.h).
TEST(Windows1252MeasureTest, TheLettersGrowAsTheFontsDo)
{
    const NotingMeasure fonts;

    EXPECT_FLOAT_EQ(Windows1252Measure(fonts).LetterGrowth(FontKind::Credits), AnyGrowth);
    EXPECT_EQ(fonts.lastFont, FontKind::Credits);
}
} // namespace
