#pragma once

#include "Core/Ascii.h"

#include <algorithm>
#include <array>
#include <span>
#include <string>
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

// The first is the one the client starts in when neither [Interface] Language nor the system names one of them.
inline constexpr std::array Languages{Language{.code = "en", .name = "English"},
                                      Language{.code = "es", .name = "Español"}};

// The place of `code` among them, or the first's when it is none of them.
[[nodiscard]] constexpr int LanguageIndex(std::string_view code)
{
    const auto found = std::ranges::find(Languages, code, &Language::code);
    return found == Languages.end() ? 0 : static_cast<int>(found - Languages.begin());
}

// The first of the system's languages that is one of them, whatever its case and with or without a country ("es_AR",
// "es-419"); the first of Languages when none is.
[[nodiscard]] inline std::string_view LanguageOfTheSystem(std::span<const std::string> preferred)
{
    for (const std::string_view language : preferred)
    {
        const std::string_view code = language.substr(0, language.find_first_of("_-"));
        const auto found = std::ranges::find_if(Languages, [code](const Language& offered)
                                                { return Core::EqualsIgnoringAsciiCase(offered.code, code); });
        if (found != Languages.end())
            return found->code;
    }
    return Languages.front().code;
}
} // namespace Client::GameGui
