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

inline std::filesystem::path ExampleRoot()
{
    return InterfaceRoot() / "skins" / Example;
}

// One of the example's PNGs.
inline std::optional<Data::Textures::Texture> ExampleArtOf(const std::filesystem::path& file)
{
    const std::optional<std::vector<char>> bytes = Tests::ReadFileBytes(file);
    EXPECT_TRUE(bytes.has_value()) << file;
    if (!bytes.has_value())
        return std::nullopt;
    auto decoded = Data::Textures::DecodePng(std::as_bytes(std::span(*bytes)));
    EXPECT_TRUE(decoded.HasValue()) << file;
    if (!decoded.HasValue())
        return std::nullopt;
    return std::move(decoded).Value();
}

// All the example's PNGs.
inline std::vector<Data::Textures::Texture> ExampleArt()
{
    std::vector<Data::Textures::Texture> art;
    for (const std::filesystem::directory_entry& file : std::filesystem::directory_iterator(ExampleRoot()))
    {
        if (file.path().extension() != ".png")
            continue;
        if (auto png = ExampleArtOf(file.path()))
            art.push_back(*std::move(png));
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
