#pragma once

#include "Data/Textures/PngImage.h"
#include "Data/Textures/Texture.h"
#include "gui/support/SkinWindows.h"
#include "support/FileBytes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's own art, which its tests tell apart from its letters' pages and from the game's art.
namespace Client::GameGui
{
inline constexpr std::string_view Example = "ejemplo";

// The example's PNGs.
inline std::vector<Data::Textures::Texture> ExampleArt()
{
    std::vector<Data::Textures::Texture> art;
    for (const std::filesystem::directory_entry& file :
         std::filesystem::directory_iterator(InterfaceRoot() / "skins" / Example))
    {
        if (file.path().extension() != ".png")
            continue;
        const std::optional<std::vector<char>> bytes = Tests::ReadFileBytes(file.path());
        EXPECT_TRUE(bytes.has_value()) << file.path();
        if (!bytes.has_value())
            continue;
        auto decoded = Data::Textures::DecodePng(std::as_bytes(std::span(*bytes)));
        EXPECT_TRUE(decoded.HasValue()) << file.path();
        if (decoded.HasValue())
            art.push_back(std::move(decoded).Value());
    }
    return art;
}

// Whether `texture` is one of `art`: the GUI multiplies the colors by their alpha, so by its size and its alphas.
inline bool IsOneOf(std::span<const Data::Textures::Texture> art, const Data::Textures::Texture& texture)
{
    constexpr std::size_t Channels = 4;
    const auto isTheSame = [&texture](const Data::Textures::Texture& png)
    {
        if (png.width != texture.width || png.height != texture.height || png.pixels.size() != texture.pixels.size())
            return false;
        for (std::size_t alpha = Channels - 1; alpha < png.pixels.size(); alpha += Channels)
        {
            if (png.pixels[alpha] != texture.pixels[alpha])
                return false;
        }
        return true;
    };
    return std::ranges::any_of(art, isTheSame);
}
} // namespace Client::GameGui
