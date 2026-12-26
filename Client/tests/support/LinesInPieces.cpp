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

// The trade's lines: the reader of the document's texts leaves out its warning while the pulse is faint, and the empty
// name of a hero without one draws nothing. Their quads are held by test_season1_trade, their values by
// test_trade_view.
constexpr std::string_view TradesText = "Negociar|";
constexpr std::string_view TradesWarning = "Cuidado!";

std::string WithoutTheUnreadTexts(std::string_view texts)
{
    std::string read;
    while (!texts.empty())
    {
        const std::string_view text = TakeAText(texts);
        if (!text.empty() && text != TradesWarning)
            read += std::string(text) + "|";
    }
    return read;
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

// Whether `pieces` makes `texts`, each text in its pieces and no piece over.
bool MakesTheTexts(std::string_view pieces, std::string_view texts)
{
    while (!texts.empty())
    {
        if (!TakesThePiecesOf(TakeAText(texts), pieces))
            return false;
    }
    return pieces.empty();
}
} // namespace

bool IsTheLineInPieces(std::string_view played, std::string_view recorded)
{
    const std::optional<SplitLine> from = Split(played);
    const std::optional<SplitLine> expected = Split(recorded);
    if (!from || !expected || from->before != expected->before || from->after != expected->after)
        return false;
    if (MakesTheTexts(from->texts, expected->texts))
        return true;
    return expected->texts.find(TradesText) != std::string_view::npos &&
           MakesTheTexts(WithoutTheUnreadTexts(from->texts), WithoutTheUnreadTexts(expected->texts));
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
