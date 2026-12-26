#include "support/LinesInPieces.h"

#include "support/GuiParity.h"

#include <algorithm>
#include <array>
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

// What the reader of the documents' texts may leave out of a recorded line: the pulsing texts of the trade and of the
// personal shops while the pulse is faint, and, in the trade, the empty name of a hero without one, which comes just
// before the warning and draws nothing. Their quads are held by test_season1_trade and test_season1_personal_shop,
// their values by the views' tests.
constexpr std::string_view Warning = "Cuidado!";
constexpr std::array<std::string_view, 2> ShopsPulsing{"Todos os itens foram vendidos", "so pode comprar usando zen"};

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

// Which of the two windows a line's texts are of.
struct Windows
{
    bool trade = false;
    bool shop = false;
};

// Whether `text` is one of these windows' pulsing texts.
bool Pulses(Windows windows, std::string_view text)
{
    if (text == Warning)
        return windows.trade || windows.shop;
    return windows.shop && std::ranges::find(ShopsPulsing, text) != ShopsPulsing.end();
}

// Takes the reader's marks out of `texts`: whether there was one.
bool TakeTheMarks(std::string& texts)
{
    const std::string mark = std::string(FaintTextMark) + "|";
    bool marked = false;
    for (std::size_t at = texts.find(mark); at != std::string::npos; at = texts.find(mark, at))
    {
        texts.erase(at, mark.size());
        marked = true;
    }
    return marked;
}

// Whether `played` makes `texts`, each text in its pieces and no piece over. The trade's empty name may be missing,
// and the pulsing texts while the reader met a faint one: all of them or none. Never more.
bool MakesTheTexts(std::string_view played, std::string_view texts)
{
    std::string unmarked(played);
    const bool faint = TakeTheMarks(unmarked);
    std::string_view pieces = unmarked;
    const Windows windows{.trade = texts.find(TradesTitle) != std::string_view::npos,
                          .shop = texts.find(ShopsTitle) != std::string_view::npos};
    int pulsing = 0;
    int unread = 0;
    while (!texts.empty())
    {
        const std::string_view text = TakeAText(texts);
        const bool pulses = Pulses(windows, text);
        pulsing += pulses ? 1 : 0;
        std::string_view after = pieces;
        std::string_view rest = texts;
        if (TakesThePiecesOf(text, after))
            pieces = after;
        else if (pulses)
            ++unread;
        else if (!windows.trade || !text.empty() || TakeAText(rest) != Warning)
            return false;
    }
    return pieces.empty() && (unread == 0 || (faint && unread == pulsing));
}
} // namespace

bool IsTheLineInPieces(std::string_view played, std::string_view recorded)
{
    const std::optional<SplitLine> from = Split(played);
    const std::optional<SplitLine> expected = Split(recorded);
    if (!from || !expected || from->before != expected->before || from->after != expected->after)
        return false;
    return MakesTheTexts(from->texts, expected->texts);
}

std::vector<std::string> JoinedAsRecorded(const std::filesystem::path& path, std::vector<std::string> played)
{
    if (RecordingGuiData())
        std::ranges::for_each(played, TakeTheMarks);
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
