#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// A recorded script replayed with a document drawing what the text drawer drew: the document's texts are read back from
// their textures (support/DocumentBar.cpp, DecodedGuiTexts), so a line that crosses a texture's edge comes as a text
// for each piece, and a row of spaces wider than its box as what the box shows of it. In the trade's and the personal
// shops' lines the reader also leaves out their pulsing texts while they are faint, and in the trade's the empty name
// of a hero without one. In those lines, FaintTextMark among the played texts says that the reader met a faint one.
namespace Client::Tests
{
inline constexpr std::string_view FaintTextMark = "<faint>";
inline constexpr std::string_view TradesTitle = "Negociar|";
inline constexpr std::string_view ShopsTitle = "Loja pessoal|";

// `texts` (each with its "|" after it) with the mark, if they are the trade's or a shop's: no other line's texts are
// compared in pieces.
[[nodiscard]] inline std::string MarkedAsFaint(std::string texts)
{
    if (texts.find(TradesTitle) != std::string::npos || texts.find(ShopsTitle) != std::string::npos)
        texts.append(FaintTextMark).append("|");
    return texts;
}

// Whether `played` is `recorded` with only those differences. What is not a text must be equal, a text may be missing
// or more nowhere else, and no piece may be empty. The pulsing texts share their pulse: all of them are missing or
// none, and none without the mark.
[[nodiscard]] bool IsTheLineInPieces(std::string_view played, std::string_view recorded);

// `played` with each line that is the recorded one in pieces as `path` has it, to be compared with `path`. While it
// records, `played` as it came, without its marks.
[[nodiscard]] std::vector<std::string> JoinedAsRecorded(const std::filesystem::path& path,
                                                        std::vector<std::string> played);
} // namespace Client::Tests
