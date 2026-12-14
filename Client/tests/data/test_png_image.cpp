#include "Data/Textures/PngImage.h"

#include "Core/Expected.h"
#include "Data/Textures/Texture.h"
#include "support/FileBytes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

// The PNG files of tests/data/png: a 4 x 1 picture (opaque red, green at alpha 128, transparent, opaque white) in the
// kinds of PNG a skin's artist may save, and three files that must not load.
namespace
{
using Client::Data::Textures::DecodePng;
using Client::Data::Textures::PixelFormat;
using Client::Tests::ReadFileBytes;

const std::vector<std::uint8_t> TheFourTexels{255, 0, 0, 255, 0, 255, 0, 128, 0, 0, 0, 0, 255, 255, 255, 255};

std::vector<std::byte> Png(const char* name)
{
    const std::optional<std::vector<char>> file = ReadFileBytes(std::filesystem::path(MU_CLIENT_PNG_DIR) / name);
    if (!file.has_value())
    {
        ADD_FAILURE() << name << " is not there";
        return {};
    }
    const std::span<const std::byte> bytes = std::as_bytes(std::span(*file));
    return {bytes.begin(), bytes.end()};
}

TEST(PngImage, DecodesAPngAsRgbaFromTheTop)
{
    const std::vector<std::byte> bytes = Png("cuatro.png");
    const auto decoded = DecodePng(bytes);
    ASSERT_TRUE(decoded.HasValue()) << decoded.Error();
    EXPECT_EQ(decoded.Value().width, 4);
    EXPECT_EQ(decoded.Value().height, 1);
    EXPECT_EQ(decoded.Value().textureWidth, 4);
    EXPECT_EQ(decoded.Value().textureHeight, 1);
    EXPECT_EQ(decoded.Value().format, PixelFormat::Rgba);
    EXPECT_EQ(decoded.Value().pixels, TheFourTexels);
}

// 3 is not a power of 2: the image keeps its own size, with no buffer around it.
TEST(PngImage, ASideThatIsNotAPowerOfTwoKeepsItsSize)
{
    const std::vector<std::byte> bytes = Png("tres.png");
    const auto decoded = DecodePng(bytes);
    ASSERT_TRUE(decoded.HasValue()) << decoded.Error();
    EXPECT_EQ(decoded.Value().width, 3);
    EXPECT_EQ(decoded.Value().height, 1);
    EXPECT_EQ(decoded.Value().textureWidth, 3);
    EXPECT_EQ(decoded.Value().textureHeight, 1);
    EXPECT_EQ(decoded.Value().pixels.size(), 12u);
}

TEST(PngImage, ARowsOrderIsFromTheTop)
{
    const std::vector<std::byte> bytes = Png("dos-filas.png");
    const auto decoded = DecodePng(bytes);
    ASSERT_TRUE(decoded.HasValue()) << decoded.Error();
    EXPECT_EQ(decoded.Value().height, 2);
    EXPECT_EQ(decoded.Value().pixels[0], 255);
    EXPECT_EQ(decoded.Value().pixels[4], 0);
}

TEST(PngImage, APngOfAnyKindLoadsAsRgba)
{
    for (const char* name : {"paleta.png", "rgba16.png", "entrelazado.png"})
    {
        const std::vector<std::byte> bytes = Png(name);
        const auto decoded = DecodePng(bytes);
        ASSERT_TRUE(decoded.HasValue()) << name << ": " << decoded.Error();
        ASSERT_EQ(decoded.Value().pixels.size(), TheFourTexels.size()) << name;
        for (std::size_t byte = 0; byte < TheFourTexels.size(); ++byte)
        {
            const int difference = decoded.Value().pixels[byte] - TheFourTexels[byte];
            EXPECT_LE(difference < 0 ? -difference : difference, 1) << name << " byte " << byte;
        }
    }
}

TEST(PngImage, AGrayPngGivesItsGrayInEveryColorChannel)
{
    const std::vector<std::byte> gray = Png("gris.png");
    const auto opaque = DecodePng(gray);
    ASSERT_TRUE(opaque.HasValue()) << opaque.Error();
    EXPECT_EQ(opaque.Value().pixels,
              (std::vector<std::uint8_t>{10, 10, 10, 255, 20, 20, 20, 255, 30, 30, 30, 255, 40, 40, 40, 255}));
    const std::vector<std::byte> withAlpha = Png("gris-alfa.png");
    const auto translucent = DecodePng(withAlpha);
    ASSERT_TRUE(translucent.HasValue()) << translucent.Error();
    EXPECT_EQ(translucent.Value().pixels,
              (std::vector<std::uint8_t>{10, 10, 10, 255, 20, 20, 20, 128, 30, 30, 30, 0, 40, 40, 40, 255}));
}

TEST(PngImage, ABrokenPngIsAnError)
{
    const std::vector<std::byte> truncated = Png("cortado.png");
    const auto cut = DecodePng(truncated);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_FALSE(cut.Error().empty());

    const std::array<std::byte, 4> jpeg{std::byte{0xFF}, std::byte{0xD8}, std::byte{0xFF}, std::byte{0xE0}};
    const auto notPng = DecodePng(jpeg);
    ASSERT_FALSE(notPng.HasValue());
    EXPECT_FALSE(notPng.Error().empty());

    const auto none = DecodePng(std::span<const std::byte>());
    ASSERT_FALSE(none.HasValue());
    EXPECT_FALSE(none.Error().empty());
}

TEST(PngImage, ATooLargePngIsAnError)
{
    const std::vector<std::byte> wide = Png("ancho.png");
    const auto decoded = DecodePng(wide);
    ASSERT_FALSE(decoded.HasValue());
    EXPECT_NE(decoded.Error().find("4096"), std::string::npos) << decoded.Error();
}
} // namespace
