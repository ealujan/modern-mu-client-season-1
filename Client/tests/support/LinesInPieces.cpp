#include "support/LinesInPieces.h"

#include "support/GuiParity.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::string_view TextsStart = " texts=";
constexpr std::string_view TextsEnd = " | sent ";

// A frame's line: what comes before its texts, the texts (each with its "|" after it) and what comes after.
struct SplitLine
{
    std::string_view before;
    std::string_view texts;
    std::string_view after;
};

std::optional<SplitLine> Split(std::string_view line)
{
    const std::size_t start = line.find(TextsStart);
    if (start == std::string_view::npos)
        return std::nullopt;
    const std::size_t first = start + TextsStart.size();
    const std::size_t end = line.find(TextsEnd, first);
    if (end == std::string_view::npos)
        return std::nullopt;
    return SplitLine{
        .before = line.substr(0, first), .texts = line.substr(first, end - first), .after = line.substr(end)};
}

// The first text of `texts`, which goes from them with its "|".
std::string_view TakeAText(std::string_view& texts)
{
    const std::size_t bar = texts.find('|');
    const std::string_view text = texts.substr(0, bar);
    texts.remove_prefix(bar == std::string_view::npos ? texts.size() : bar + 1);
    return text;
}

bool IsBlank(std::string_view text)
{
    return !text.empty() && text.find_first_not_of(' ') == std::string_view::npos;
}

// Takes from `played` the pieces that make `text`.
bool TakesThePiecesOf(std::string_view text, std::string_view& played)
{
    if (played.empty())
        return false;
    const std::string_view first = TakeAText(played);
    if (IsBlank(text))
        return IsBlank(first) && first.size() <= text.size();
    std::string joined(first);
    while (joined != text)
    {
        if (joined.empty() || !text.starts_with(joined) || played.empty())
            return false;
        const std::string_view piece = TakeAText(played);
        if (piece.empty())
            return false;
        joined += piece;
    }
    return true;
}
} // namespace

bool IsTheLineInPieces(std::string_view played, std::string_view recorded)
{
    const std::optional<SplitLine> from = Split(played);
    const std::optional<SplitLine> expected = Split(recorded);
    if (!from || !expected || from->before != expected->before || from->after != expected->after)
        return false;
    std::string_view pieces = from->texts;
    std::string_view texts = expected->texts;
    while (!texts.empty())
    {
        if (!TakesThePiecesOf(TakeAText(texts), pieces))
            return false;
    }
    return pieces.empty();
}

std::vector<std::string> JoinedAsRecorded(const std::filesystem::path& path, std::vector<std::string> played)
{
    if (RecordingGuiData() || !std::filesystem::exists(path))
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
