#include "Gui/GuiTextures.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Render/Text/TextBox.h"
#include "Render/TextureSlot.h"
#include "support/FakeTextureStore.h"
#include "support/GameSlotImage.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"
#include "support/TextureFiles.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr std::uint8_t White = 0xff;
const std::vector<std::uint8_t> OnePixel{White, White, White, White};

void WriteFile(const std::filesystem::path& path, std::span<const std::byte> bytes)
{
    std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

class GuiTexturesTest : public ::testing::Test
{
protected:
    [[nodiscard]] std::optional<GuiTexture> GenerateOne()
    {
        return m_textures.Generate(OnePixel, {1, 1});
    }

    Tests::TemporaryFolder m_data{"gui-textures"};
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeTextureStore m_store;
    GuiTextures m_textures{m_store, m_data.Path(), m_log};
};

TEST_F(GuiTexturesTest, ArtReportsItsPowerOf2Buffer)
{
    WriteFile(m_data.Path() / "Interface" / "mark.OZT", Tests::PlainOzt(3, 2));

    const std::optional<GuiTexture> texture = m_textures.Load("Data/Interface/mark.tga");

    ASSERT_TRUE(texture.has_value());
    EXPECT_EQ(texture->size, (Core::PixelSize{4, 2}));
    EXPECT_EQ(texture->slot, Render::FirstGuiImageTextureSlot);
}

TEST_F(GuiTexturesTest, AnOztsColorsAreMultipliedByItsAlpha)
{
    WriteFile(m_data.Path() / "Interface" / "mark.OZT", Tests::PlainOzt(1, 1));

    ASSERT_TRUE(m_textures.Load("Data/Interface/mark.tga").has_value());

    const auto uploaded = m_store.Find(Render::FirstGuiImageTextureSlot);
    ASSERT_TRUE(uploaded.has_value());
    const std::array<std::uint8_t, 4> file = Tests::FilePixel(0, 0);
    // The file's BGRA red, rounded as 0xff × 0xff is 0xff.
    const auto red = static_cast<std::uint8_t>((file[2] * Tests::FileAlpha + White / 2) / White);
    EXPECT_EQ(uploaded->texture.pixels[0], red);
    EXPECT_EQ(uploaded->texture.pixels[3], Tests::FileAlpha);
}

// "straight:" asks for the art as its file has it, sampled as the game's Interface table samples it (Nearest and
// Clamp): a texel of the bar's dragons whose alpha is below 255 keeps its colors.
TEST_F(GuiTexturesTest, StraightArtKeepsItsColors)
{
    GuiTextures textures{m_store, Tests::RepoDataDir(), m_log};
    const Data::Textures::TextureSetEntry entry{.path = "Interface/Menu04.tga"};
    auto file = Data::Textures::LoadTextureSet(Tests::RepoDataDir(), std::span(&entry, 1));
    ASSERT_TRUE(file.HasValue()) << Data::Textures::Describe(file.Error());
    const std::vector<std::uint8_t>& filePixels = file.Value().front().texture.pixels;
    std::optional<std::size_t> translucent;
    for (std::size_t at = 0; at + 3 < filePixels.size() && !translucent.has_value(); at += 4)
    {
        // Below 255 and with a color its alpha would change.
        if (filePixels[at + 3] > 0 && filePixels[at + 3] < White && filePixels[at] > 1)
        {
            translucent = at;
        }
    }
    ASSERT_TRUE(translucent.has_value());

    const std::optional<GuiTexture> texture = textures.Load("straight:Data/Interface/Menu04.tga");

    ASSERT_TRUE(texture.has_value());
    const auto uploaded = m_store.Find(texture->slot);
    ASSERT_TRUE(uploaded.has_value());
    const std::size_t at = *translucent;
    const std::vector<std::uint8_t>& pixels = uploaded->texture.pixels;
    EXPECT_EQ((std::array{pixels[at], pixels[at + 1], pixels[at + 2], pixels[at + 3]}),
              (std::array{filePixels[at], filePixels[at + 1], filePixels[at + 2], filePixels[at + 3]}));
    EXPECT_EQ(uploaded->sampling.filter, Data::Textures::Filter::Nearest);
    EXPECT_EQ(uploaded->sampling.wrap, Data::Textures::Wrap::Clamp);
}

// "straight:" art takes the sampling the game gives for its file (the credits' illustrations are LinearClamp, the Esc
// window's stone NearestRepeat); art the game does not know stays Nearest and clamped.
TEST_F(GuiTexturesTest, StraightArtTakesTheSamplingTheGameGivesForItsFile)
{
    WriteFile(m_data.Path() / "Interface" / "mark.OZT", Tests::PlainOzt(1, 1));
    WriteFile(m_data.Path() / "Interface" / "other.OZT", Tests::PlainOzt(1, 1));
    std::vector<std::string> asked;
    GuiTextures textures{
        m_store, m_data.Path(), m_log, [&asked](std::string_view path) -> std::optional<Data::Textures::Sampling>
        {
            asked.emplace_back(path);
            if (path == "Interface/mark.tga")
                return Data::Textures::Sampling{Data::Textures::Filter::Linear, Data::Textures::Wrap::Repeat};
            return std::nullopt;
        }};

    const std::optional<GuiTexture> known = textures.Load("straight:Data/Interface/mark.tga");
    const std::optional<GuiTexture> unknown = textures.Load("straight:Data/Interface/other.tga");
    const std::optional<GuiTexture> premultiplied = textures.Load("Data/Interface/mark.tga");

    ASSERT_TRUE(known.has_value());
    ASSERT_TRUE(unknown.has_value());
    ASSERT_TRUE(premultiplied.has_value());
    EXPECT_EQ(m_store.Find(known->slot)->sampling.filter, Data::Textures::Filter::Linear);
    EXPECT_EQ(m_store.Find(known->slot)->sampling.wrap, Data::Textures::Wrap::Repeat);
    EXPECT_EQ(m_store.Find(unknown->slot)->sampling.filter, Data::Textures::Filter::Nearest);
    EXPECT_EQ(m_store.Find(unknown->slot)->sampling.wrap, Data::Textures::Wrap::Clamp);
    // Only the straight art asks the game; the premultiplied one is the skins' own (Nearest, repeated).
    EXPECT_EQ(asked, (std::vector<std::string>{"Interface/mark.tga", "Interface/other.tga"}));
    EXPECT_EQ(m_store.Find(premultiplied->slot)->sampling.wrap, Data::Textures::Wrap::Repeat);
}

TEST_F(GuiTexturesTest, ArtOutsideTheDataFolderIsRefusedInTheLog)
{
    EXPECT_FALSE(m_textures.Load("skins/season1/mark.png").has_value());

    EXPECT_EQ(m_store.loadCalls, 0);
    ASSERT_EQ(m_sink.lines.size(), 1u);
    EXPECT_NE(m_sink.lines[0].find("skins/season1/mark.png"), std::string_view::npos);
}

TEST_F(GuiTexturesTest, ASlotSourceIsTheTextSlotAsMuTextsCacheFilledIt)
{
    const Render::TextureSlot slot{static_cast<std::uint16_t>(Render::FirstGuiTextTextureSlot.value + 3)};

    const std::optional<GuiTexture> texture = m_textures.Load(std::format("slot:{}", slot.value));

    ASSERT_TRUE(texture.has_value());
    EXPECT_EQ(texture->slot, slot);
    EXPECT_EQ(texture->size, (Core::PixelSize{Render::Text::TextBoxWidth, Render::Text::TextBoxHeight}));
    EXPECT_EQ(m_store.loadCalls, 0);
    m_textures.Release(slot);
    EXPECT_TRUE(m_store.released.empty());
}

TEST_F(GuiTexturesTest, ASlotOutsideTheTextSlotsIsRefusedInTheLog)
{
    EXPECT_FALSE(m_textures.Load("slot:21").has_value());

    ASSERT_EQ(m_sink.lines.size(), 1u);
    EXPECT_NE(m_sink.lines[0].find("slot:21"), std::string_view::npos);
}

TEST_F(GuiTexturesTest, AGameSlotIsTheGamesTexture)
{
    ASSERT_TRUE(Tests::PaintTheGameSlot(m_store, Render::FirstGuildMarkTextureSlot));
    const int uploads = m_store.loadCalls;

    const std::optional<GuiTexture> texture = m_textures.Load(GameSource(Render::FirstGuildMarkTextureSlot));

    ASSERT_TRUE(texture.has_value());
    EXPECT_EQ(texture->slot, Render::FirstGuildMarkTextureSlot);
    EXPECT_EQ(texture->size, (Core::PixelSize{8, 8}));
    EXPECT_EQ(m_store.loadCalls, uploads);
    // A mode asks for it straight, which it already is.
    const std::optional<GuiTexture> straight = m_textures.Load("straight:" + GameSource(texture->slot));
    ASSERT_TRUE(straight.has_value());
    EXPECT_EQ(straight->slot, texture->slot);
    EXPECT_TRUE(m_sink.lines.empty());
}

// The marks, the mark editor's colors and the alliance rows' marks, to the last one.
TEST_F(GuiTexturesTest, TheGamesRangeRunsFromTheFirstMarkToTheLastAllianceMark)
{
    const std::uint16_t lastMark = Render::FirstGuildMarkTextureSlot.value + Render::GuildMarkTextureSlotCount - 1;
    const std::uint16_t lastAlliance =
        Render::FirstGuildUnionMarkTextureSlot.value + Render::GuildUnionMarkTextureSlotCount - 1;
    for (const std::uint16_t value :
         {Render::FirstGuildMarkTextureSlot.value, lastMark, Render::FirstGuildSwatchTextureSlot.value,
          static_cast<std::uint16_t>(Render::FirstGuildSwatchTextureSlot.value + Render::GuildSwatchTextureSlotCount -
                                     1),
          Render::FirstGuildUnionMarkTextureSlot.value, lastAlliance})
    {
        const std::optional<GuiTexture> texture = m_textures.Load(GameSource(Render::TextureSlot{value}));
        ASSERT_TRUE(texture.has_value()) << value;
        EXPECT_EQ(texture->slot.value, value);
    }
    EXPECT_TRUE(m_sink.lines.empty());
}

TEST_F(GuiTexturesTest, AGameSlotOutsideTheRangeIsNone)
{
    const std::uint16_t pastTheRange =
        Render::FirstGuildUnionMarkTextureSlot.value + Render::GuildUnionMarkTextureSlotCount;
    const std::uint16_t beforeTheRange = Render::FirstGuildMarkTextureSlot.value - 1;
    for (const std::string& source :
         std::vector<std::string>{GameSource(Render::TextureSlot{pastTheRange}),
                                  GameSource(Render::TextureSlot{beforeTheRange}), GameSource(Render::TextureSlot{0}),
                                  std::string("game:"), std::string("game:12x"), std::string("game:99999999")})
    {
        m_sink.lines.clear();
        EXPECT_FALSE(m_textures.Load(source).has_value()) << source;
        ASSERT_EQ(m_sink.lines.size(), 1u) << source;
        EXPECT_NE(m_sink.lines[0].find(source), std::string_view::npos);
    }
}

TEST_F(GuiTexturesTest, TheGuiDoesNotReleaseAGameSlot)
{
    ASSERT_TRUE(Tests::PaintTheGameSlot(m_store, Render::FirstGuildSwatchTextureSlot));
    const std::optional<GuiTexture> texture = m_textures.Load(GameSource(Render::FirstGuildSwatchTextureSlot));
    ASSERT_TRUE(texture.has_value());

    m_textures.Release(texture->slot);

    EXPECT_TRUE(m_store.released.empty());
    EXPECT_TRUE(m_store.Find(Render::FirstGuildSwatchTextureSlot).has_value());
}

TEST_F(GuiTexturesTest, AGeneratedTextureSamplesLinearUnlessAskedOtherwise)
{
    const std::optional<GuiTexture> page = m_textures.Generate(OnePixel, {1, 1});
    const std::optional<GuiTexture> letters = m_textures.Generate(OnePixel, {1, 1}, Data::Textures::Filter::Nearest);

    ASSERT_TRUE(page.has_value() && letters.has_value());
    EXPECT_EQ(m_store.Find(page->slot)->sampling.filter, Data::Textures::Filter::Linear);
    EXPECT_EQ(m_store.Find(letters->slot)->sampling.filter, Data::Textures::Filter::Nearest);
}

TEST_F(GuiTexturesTest, EachTextureTakesTheFirstFreeSlot)
{
    const std::optional<GuiTexture> first = GenerateOne();
    const std::optional<GuiTexture> second = GenerateOne();
    ASSERT_TRUE(first.has_value() && second.has_value());
    EXPECT_EQ(second->slot.value, first->slot.value + 1);

    m_textures.Release(first->slot);

    const std::optional<GuiTexture> third = GenerateOne();
    ASSERT_TRUE(third.has_value());
    EXPECT_EQ(third->slot, first->slot);
    EXPECT_EQ(m_store.released, (std::vector<std::uint16_t>{first->slot.value}));
}

TEST_F(GuiTexturesTest, AFullRangeLogsAnErrorAndLoadsNothing)
{
    for (std::size_t slot = 0; slot < Render::GuiImageTextureSlotCount; ++slot)
    {
        ASSERT_TRUE(GenerateOne().has_value());
    }
    m_sink.lines.clear();

    EXPECT_FALSE(GenerateOne().has_value());

    EXPECT_EQ(m_store.loaded.size(), Render::GuiImageTextureSlotCount);
    ASSERT_EQ(m_sink.lines.size(), 1u);
    EXPECT_NE(m_sink.lines[0].find("slots"), std::string_view::npos);
}
} // namespace
} // namespace Client::Gui
