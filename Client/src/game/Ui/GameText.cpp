#include "Ui/GameText.h"

#include "Core/Expected.h"
#include "Core/Windows1252BestFit.h"
#include "Tables/TextTable.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Ui
{
namespace
{
constexpr char Mark = '%';
// 0x632c90 goes back to a space only if it is closer than the smaller of half the row and this.
constexpr std::size_t MaxBackToSpace = 10;

bool IsArgumentMark(char kind)
{
    return kind == 's' || kind == 'd' || kind == 'u';
}
} // namespace

std::string PlaceArguments(std::string_view format, std::span<const std::string_view> arguments)
{
    std::string placed;
    placed.reserve(format.size());
    std::size_t next = 0;
    for (std::size_t i = 0; i < format.size(); ++i)
    {
        // "% d": the space, if the number has no sign.
        const bool spaced = format[i] == Mark && i + 2 < format.size() && format[i + 1] == ' ' && format[i + 2] == 'd';
        if (spaced && next < arguments.size())
        {
            if (!arguments[next].starts_with('-'))
            {
                placed.push_back(' ');
            }
            placed.append(arguments[next]);
            ++next;
            i += 2;
            continue;
        }
        const bool mark = format[i] == Mark && i + 1 < format.size() && IsArgumentMark(format[i + 1]);
        if (mark && next < arguments.size())
        {
            placed.append(arguments[next]);
            ++next;
            ++i;
            continue;
        }
        placed.push_back(format[i]);
    }
    return placed;
}

std::optional<std::string_view> TextAt(const Tables::TextTable* texts, std::size_t index)
{
    if (texts == nullptr)
    {
        return std::nullopt;
    }
    return texts->Text(index);
}

Core::Expected<std::string_view, std::string> TextOrError(const Tables::TextTable* texts, std::size_t index,
                                                          std::string_view where)
{
    const std::optional<std::string_view> text = TextAt(texts, index);
    if (!text)
        return Core::Unexpected(std::format("{}: sin el texto {} de Text.bmd", where, index));
    return *text;
}

std::string GameBytesOf(std::string_view utf8)
{
    return Core::EncodeWindows1252Xp(utf8).value_or(std::string{});
}

std::vector<std::string> SplitIntoLines(std::string_view text, std::size_t maxLines, std::size_t lineBytes)
{
    std::vector<std::string> lines(1);
    const std::size_t backLimit = std::min(lineBytes / 2, MaxBackToSpace);
    std::size_t lineStart = 0;
    std::optional<std::size_t> lastSpace;
    std::size_t next = 0;
    while (next < text.size() && text[next] != '\0')
    {
        // 0x632cd0..0x632cd7: what was copied of the row plus this character reaches lineBytes.
        if (next - lineStart + 1 >= lineBytes)
        {
            if (lastSpace && next - *lastSpace < backLimit)
            {
                lines.back().resize(*lastSpace + 1 - lineStart);
                next = *lastSpace + 1;
            }
            lineStart = next;
            if (lines.size() >= maxLines)
            {
                return lines;
            }
            lines.emplace_back();
            lastSpace.reset();
        }
        lines.back().push_back(text[next]);
        if (text[next] == ' ')
        {
            lastSpace = next;
        }
        ++next;
    }
    return lines;
}
} // namespace Client::Ui
