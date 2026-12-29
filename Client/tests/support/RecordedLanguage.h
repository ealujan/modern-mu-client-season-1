#pragma once

#include <string_view>

namespace Client::Tests
{
// The recordings under tests/data have the skins' words in Spanish, as the documents had them when they were made: the
// scenes that are compared with them play in that language.
inline constexpr std::string_view RecordedLanguage = "es";
} // namespace Client::Tests
