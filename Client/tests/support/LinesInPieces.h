#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// A recorded script replayed with a document drawing what the text drawer drew: the document's texts are read back from
// their textures (support/DocumentBar.cpp, DecodedGuiTexts), so a line that crosses a texture's edge comes as a text
// for each piece, and a row of spaces wider than its box as what the box shows of it. In the trade's and the personal
// shops' lines the reader also leaves out their pulsing texts while they are faint, and in the trade's the empty name
// of a hero without one.
namespace Client::Tests
{
// Whether `played` is `recorded` with only those differences. What is not a text must be equal, a text may be missing
// or more nowhere else, and no piece may be empty.
[[nodiscard]] bool IsTheLineInPieces(std::string_view played, std::string_view recorded);

// `played` with each line that is the recorded one in pieces as `path` has it, to be compared with `path`. While it
// records, `played` as it came.
[[nodiscard]] std::vector<std::string> JoinedAsRecorded(const std::filesystem::path& path,
                                                        std::vector<std::string> played);
} // namespace Client::Tests
