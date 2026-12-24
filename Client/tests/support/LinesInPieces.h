#pragma once

#include "support/GuiParity.h"

#include <cstddef>
#include <filesystem>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

// A recorded script replayed with a document drawing what the text drawer drew: the document's texts are read back from
// their textures (support/DocumentBar.cpp, DecodedGuiTexts), so a line that crosses a texture's edge comes as a text
// for each piece, and one wider than its box as what the box shows of it.
namespace Client::Tests
{
// A frame's line without its texts of spaces only: the item help's row of spaces is wider than its box.
inline std::string WithoutBlankTexts(std::string_view line)
{
    std::string kept;
    for (const auto part : std::views::split(line, '|'))
    {
        const std::string_view text(part.begin(), part.end());
        if (!text.empty() && text.find_first_not_of(' ') == std::string_view::npos)
            continue;
        kept += text;
        kept += '|';
    }
    return kept;
}

// Whether `played` is `recorded` with only some of its texts cut in two. A separator of the recording may not be
// missing.
inline bool IsTheLineInPieces(std::string_view played, std::string_view recorded)
{
    const std::string from = WithoutBlankTexts(played);
    const std::string expected = WithoutBlankTexts(recorded);
    std::size_t at = 0;
    for (const char letter : from)
    {
        if (at < expected.size() && letter == expected[at])
            ++at;
        else if (letter != '|')
            return false;
    }
    return at == expected.size();
}

// `played` with each line that is the recorded one in pieces as `path` has it, to be compared with `path`.
inline std::vector<std::string> JoinedAsRecorded(const std::filesystem::path& path, std::vector<std::string> played)
{
    if (!std::filesystem::exists(path))
        return played;
    const std::vector<std::string> recorded = ReadLines(path);
    for (std::size_t line = 0; line < played.size() && line < recorded.size(); ++line)
    {
        if (IsTheLineInPieces(played[line], recorded[line]))
            played[line] = recorded[line];
    }
    return played;
}
} // namespace Client::Tests
