#include "TopView/TileColors.h"

#include "Data/Textures/Texture.h"
#include "TopView/Image.h"

#include <gtest/gtest.h>

#include <array>
#include <optional>

namespace
{
using Client::Data::Textures::PixelFormat;
using Client::Data::Textures::Texture;
using Client::TopView::Rgb;
using Client::TopView::TileColors;

TEST(TileColorsTest, AveragesTheImageNotThePadding)
{
    const std::array<std::optional<Texture>, 1> textures{
        Texture{.width = 3,
                .height = 2,
                .textureWidth = 4,
                .textureHeight = 2,
                .format = PixelFormat::Rgb,
                .pixels = {10, 20, 30, 20, 30, 40, 30, 40, 50, 255, 255, 255,
                           40, 50, 60, 50, 60, 70, 60, 70, 80, 255, 255, 255}},
    };

    EXPECT_EQ(TileColors(textures)[0], (Rgb{35, 45, 55}));
}

TEST(TileColorsTest, AnRgbaTextureIgnoresAlpha)
{
    const std::array<std::optional<Texture>, 1> textures{
        Texture{.width = 2,
                .height = 1,
                .textureWidth = 2,
                .textureHeight = 1,
                .format = PixelFormat::Rgba,
                .pixels = {10, 30, 50, 0, 20, 40, 60, 255}},
    };

    EXPECT_EQ(TileColors(textures)[0], (Rgb{15, 35, 55}));
}

TEST(TileColorsTest, AValueWithoutTextureGetsItsFallback)
{
    const std::array<std::optional<Texture>, 3> textures{};

    EXPECT_EQ(TileColors(textures)[2], (Rgb{74, 182, 106}));
}
} // namespace
