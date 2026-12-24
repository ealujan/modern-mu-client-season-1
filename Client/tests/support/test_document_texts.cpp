#include "support/DocumentBar.h"

#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextBox.h"
#include "Render/TextureSlot.h"
#include "support/CodedLetters.h"
#include "support/FakeTextureStore.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// DecodedGuiTexts over GUI draw lists made by hand: each quad a text box painted with CodedLetters.
namespace Client::Tests
{
namespace
{
constexpr Render::PackedColor Ink{0xffffffffU};
constexpr Render::PackedColor Background{0xff141414U};
// An ink under the decoder's alpha threshold.
constexpr Render::PackedColor FaintInk{0x40ffffffU};
// The ink of a chat name's blink: its letters are holes in the background.
constexpr Render::PackedColor HoleInk{0x00000000U};

class DocumentTextsTest : public ::testing::Test
{
protected:
    // A quad at `left` that shows `columns` columns of a box painted with `text` from `firstColumn`.
    void Add(float left, std::string_view text, int columns, int firstColumn = 0, Render::PackedColor ink = Ink)
    {
        const CodedLetters letters;
        Data::Textures::Texture texture{.width = Render::Text::TextBoxWidth,
                                        .height = Render::Text::TextBoxHeight,
                                        .textureWidth = Render::Text::TextBoxWidth,
                                        .textureHeight = Render::Text::TextBoxHeight,
                                        .format = Data::Textures::PixelFormat::Rgba,
                                        .pixels = std::vector<std::uint8_t>(Render::Text::TextBoxBytes)};
        Render::Text::PaintTextBox(letters, {Render::Text::FontKind::Normal, {ink, Background}}, text, firstColumn,
                                   columns, CodedLetters::Height,
                                   Render::Text::TextBoxPixels(texture.pixels.data(), Render::Text::TextBoxBytes));
        const Render::TextureSlot slot{static_cast<std::uint16_t>(Render::FirstGuiTextTextureSlot.value + m_slots++)};
        const std::array<Data::Textures::LoadedTexture, 1> loaded{{{slot.value, {}, std::move(texture)}}};
        ASSERT_TRUE(m_store.Load(loaded).HasValue());
        const float right = left + static_cast<float>(columns);
        const float u = static_cast<float>(columns) / static_cast<float>(Render::Text::TextBoxWidth);
        const float v = static_cast<float>(CodedLetters::Height) / static_cast<float>(Render::Text::TextBoxHeight);
        const Render::GuiMeshId mesh = m_list.AddMesh({{.position = {left, 0.0f}, .uv = {0.0f, 0.0f}},
                                                       {.position = {right, 0.0f}, .uv = {u, 0.0f}},
                                                       {.position = {right, 13.0f}, .uv = {u, v}},
                                                       {.position = {left, 13.0f}, .uv = {0.0f, v}}},
                                                      {0, 1, 2, 0, 2, 3});
        m_list.Draw({.mesh = mesh, .translation = {}, .texture = slot, .scissor = {}});
    }

    [[nodiscard]] std::vector<std::string> Texts() const
    {
        return DecodedGuiTexts(m_list, m_store);
    }

private:
    FakeTextureStore m_store;
    Render::GuiDrawList m_list;
    std::uint16_t m_slots = 0;
};

TEST_F(DocumentTextsTest, AnEmptyTextInABoxIsAText)
{
    Add(0.0f, "ab", 120);
    Add(200.0f, "", 120);
    Add(400.0f, "c", 30);

    EXPECT_EQ(Texts(), (std::vector<std::string>{"ab", "", "c"}));
}

TEST_F(DocumentTextsTest, AnEmptyTextFirstInTheListIsAText)
{
    Add(0.0f, "", 120);
    Add(400.0f, "c", 30);

    EXPECT_EQ(Texts(), (std::vector<std::string>{"", "c"}));
}

TEST_F(DocumentTextsTest, AnEmptyTextThatTouchesANarrowerOneIsATextOfItsOwn)
{
    Add(0.0f, "ab", 120);
    Add(120.0f, "", 120);

    EXPECT_EQ(Texts(), (std::vector<std::string>{"ab", ""}));
}

TEST_F(DocumentTextsTest, ATextThatTouchesANarrowerEmptyOneIsATextOfItsOwn)
{
    Add(0.0f, "", 120);
    Add(120.0f, "ab", 120);

    EXPECT_EQ(Texts(), (std::vector<std::string>{"", "ab"}));
}

TEST_F(DocumentTextsTest, TheSecondTileOfAWideBoxGoesOnItsText)
{
    Add(0.0f, "ab", Render::Text::TextBoxWidth);
    Add(256.0f, "ab", 100, Render::Text::TextBoxWidth);

    EXPECT_EQ(Texts(), (std::vector<std::string>{"ab"}));
}

TEST_F(DocumentTextsTest, ALineCenteredPastTheFirstTileIsOneText)
{
    // 300 columns of background before the letters: the first tile has none.
    Add(0.0f, "ab", Render::Text::TextBoxWidth, -300);
    Add(256.0f, "ab", 100, Render::Text::TextBoxWidth - 300);

    EXPECT_EQ(Texts(), (std::vector<std::string>{"ab"}));
}

TEST_F(DocumentTextsTest, AFullTileGoesOnWithTheNext)
{
    const std::string line(50, 'x');
    Add(0.0f, line, Render::Text::TextBoxWidth);
    Add(256.0f, line, 44, Render::Text::TextBoxWidth);

    EXPECT_EQ(Texts(), (std::vector<std::string>{line}));
}

TEST_F(DocumentTextsTest, LettersCutOutOfTheirBackgroundAreAText)
{
    Add(0.0f, "Ana", 60, 0, HoleInk);

    EXPECT_EQ(Texts(), (std::vector<std::string>{"Ana"}));
}

TEST_F(DocumentTextsTest, AFaintTextIsLeftOut)
{
    Add(0.0f, "Offline", 120, 0, FaintInk);
    Add(400.0f, "c", 30);

    EXPECT_EQ(Texts(), (std::vector<std::string>{"c"}));
}

TEST_F(DocumentTextsTest, AFaintTextInAWideBoxIsLeftOutWithItsBlankTiles)
{
    Add(0.0f, "c", Render::Text::TextBoxWidth, 0, FaintInk);
    Add(256.0f, "c", Render::Text::TextBoxWidth, Render::Text::TextBoxWidth, FaintInk);
    Add(512.0f, "c", 100, 2 * Render::Text::TextBoxWidth, FaintInk);
    Add(800.0f, "d", 30);

    EXPECT_EQ(Texts(), (std::vector<std::string>{"d"}));
}
} // namespace
} // namespace Client::Tests
