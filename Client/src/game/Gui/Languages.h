#pragma once

#include <algorithm>
#include <array>
#include <string_view>

// The languages the player may choose: the ones with a catalog of the game's texts (lang/<code>.po beside the skins).
namespace Client::GameGui
{
struct Language
{
    // As [Interface] Language and the catalogs' files name it.
    std::string_view code;
    // Written in the language itself, and never translated.
    std::string_view name;
};

// The first is the one the client starts in without [Interface] Language.
inline constexpr std::array Languages{Language{.code = "en", .name = "English"},
                                      Language{.code = "es", .name = "Español"}};

// The place of `code` among them, or the first's when it is none of them.
[[nodiscard]] constexpr int LanguageIndex(std::string_view code)
{
    const auto found = std::ranges::find(Languages, code, &Language::code);
    return found == Languages.end() ? 0 : static_cast<int>(found - Languages.begin());
}
} // namespace Client::GameGui
