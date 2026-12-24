#include "support/SlotNamedText.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Data/Textures/Texture.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/PackedColor.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "support/CodedLetters.h"
#include "support/FakeTextureStore.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Client::Tests
{
namespace
{
// The drawers the front end's recordings use: the cache over CodedLetters, and the naming drawer over it.
class SlotNamedTextTest : public ::testing::Test
{
protected:
    SlotNamedTextTest()
    {
        m_sprites.Begin({640, 480});
    }

    // The slot of the last quad the batch holds.
    [[nodiscard]] Render::TextureSlot LastSlot() const
    {
        return *m_sprites.Commands().back().texture;
    }

    CodedLetters m_letters;
    FakeTextureStore m_store;
    Render::Text::TextCache m_cache{m_letters, m_store};
    Render::SpriteBatch m_sprites;
    RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer m_cacheDrawer{m_cache, m_sprites, m_log};
    SlotNamedText m_text{m_cacheDrawer, m_sprites};
    Render::Text::TextStyle m_style{};
};

TEST_F(SlotNamedTextTest, ATextDrawnFromColumnZeroIsNamedByItsString)
{
    m_text.Draw(10, 20, "Version 0.0.0", m_style);

    EXPECT_EQ(m_text.TextOf(LastSlot()), "Version 0.0.0");
}

TEST_F(SlotNamedTextTest, ATextDrawnFromAnOffsetColumnIsStillNamedByItsString)
{
    // The box starts at the text's column 15: what the pixels decode to is only what is left of the string.
    m_text.DrawColumns(10, 20, "scrolled account", m_style, 15, 60);

    EXPECT_EQ(m_text.TextOf(LastSlot()), "scrolled account");
    EXPECT_NE(DecodedText(m_store.Find(LastSlot())->texture), "scrolled account");
}

TEST_F(SlotNamedTextTest, ATextOverABackgroundIsNamedByItsString)
{
    Render::Text::TextStyle onBackground = m_style;
    onBackground.colors.background = Render::PackedColor{0xff969696u};

    m_text.DrawColumnsAtPixels(10, 20, "selected", onBackground, 0, 48);

    EXPECT_EQ(m_text.TextOf(LastSlot()), "selected");
}

// A chat name's blink writes its letters transparent on an opaque background: a hole there is ink.
TEST_F(SlotNamedTextTest, ATransparentTextOnABackgroundDecodesToItsLetters)
{
    Render::Text::TextStyle blinking = m_style;
    blinking.colors = {.text = Render::PackedColor{}, .background = Render::PackedColor{0xff969696u}};

    m_text.Draw(10, 20, "blink", blinking);

    EXPECT_EQ(DecodedText(m_store.Find(LastSlot())->texture), "blink");
}

// Each column has its own floor: a second background under part of a text is not ink.
TEST_F(SlotNamedTextTest, ATextOverTwoBackgroundsDecodesToItsLetters)
{
    Render::Text::TextStyle onBackground = m_style;
    onBackground.colors.background = Render::PackedColor{0xff969696u};
    m_text.Draw(10, 20, "two floors", onBackground);
    Data::Textures::Texture texture = m_store.Find(LastSlot())->texture;
    ASSERT_EQ(DecodedText(texture), "two floors");
    constexpr std::size_t RgbaBytes = 4;
    const std::vector<std::uint8_t> floor{0x96, 0x96, 0x96, 0xff};
    for (std::size_t pixel = 0; pixel + RgbaBytes <= texture.pixels.size(); pixel += RgbaBytes)
    {
        const std::size_t column = pixel / RgbaBytes % static_cast<std::size_t>(texture.textureWidth);
        const auto at = texture.pixels.begin() + static_cast<std::ptrdiff_t>(pixel);
        if (column >= 5 * static_cast<std::size_t>(CodedLetters::LetterWidth) &&
            std::equal(floor.begin(), floor.end(), at))
            *at = 0x20;
    }

    EXPECT_EQ(DecodedText(texture), "two floors");
}

TEST_F(SlotNamedTextTest, ABoxedTextIsNamedByItsString)
{
    m_text.DrawBoxed(10, 20, "(Guild Master ofLorencia 207", m_style, Render::Text::BoxShape{.width = 200, .rows = 13},
                     false);

    EXPECT_EQ(m_text.TextOf(LastSlot()), "(Guild Master ofLorencia 207");
}

TEST_F(SlotNamedTextTest, TwoStringsOfTheSameLengthAreNamedApart)
{
    m_text.Draw(10, 20, "Servidor 1", m_style);
    const Render::TextureSlot first = LastSlot();
    m_text.Draw(10, 40, "Servidor 2", m_style);
    const Render::TextureSlot second = LastSlot();

    EXPECT_NE(first.value, second.value);
    EXPECT_EQ(m_text.TextOf(first), "Servidor 1");
    EXPECT_EQ(m_text.TextOf(second), "Servidor 2");
}

TEST_F(SlotNamedTextTest, ASlotThatNoTextWasDrawnInHasNoName)
{
    EXPECT_FALSE(m_text.TextOf(Render::TextureSlot{0x700}).has_value());
}
} // namespace
} // namespace Client::Tests
