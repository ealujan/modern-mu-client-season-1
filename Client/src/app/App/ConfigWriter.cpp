#include "App/ConfigWriter.h"

#include "App/Config.h"
#include "Core/Ascii.h"
#include "Core/ErrorText.h"
#include "Core/Expected.h"
#include "Core/PathText.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::App
{
using Core::EqualsIgnoringAsciiCase;
using Core::Unexpected;

namespace
{
constexpr std::string_view Utf8Bom = "\xEF\xBB\xBF";
constexpr std::string_view LineFeed = "\n";
constexpr std::string_view CarriageReturnLineFeed = "\r\n";
#ifdef _WIN32
constexpr std::string_view NativeLineEnd = CarriageReturnLineFeed;
#else
constexpr std::string_view NativeLineEnd = LineFeed;
#endif

// One line without its end. `end` is empty only for the last line of a file that does not finish with a newline.
struct Line
{
    std::string text;
    std::string end;
};

bool IsBlank(char c)
{
    return c == ' ' || c == '\t';
}

// The same rules as Config.cpp: a `;` at the start or after a blank starts a comment, and the blanks around are cut.
std::string_view Trim(std::string_view text)
{
    while (!text.empty() && IsBlank(text.front()))
    {
        text.remove_prefix(1);
    }
    while (!text.empty() && IsBlank(text.back()))
    {
        text.remove_suffix(1);
    }
    return text;
}

std::string_view WithoutComment(std::string_view line)
{
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        if (line[i] == ';' && (i == 0 || IsBlank(line[i - 1])))
        {
            return line.substr(0, i);
        }
    }
    return line;
}

std::vector<Line> SplitLines(std::string_view text)
{
    std::vector<Line> lines;
    while (!text.empty())
    {
        const std::size_t newline = text.find('\n');
        if (newline == std::string_view::npos)
        {
            lines.push_back(Line{std::string(text), {}});
            break;
        }
        const bool crlf = newline > 0 && text[newline - 1] == '\r';
        const std::size_t length = crlf ? newline - 1 : newline;
        lines.push_back(
            Line{std::string(text.substr(0, length)), std::string(text.substr(length, newline + 1 - length))});
        text.remove_prefix(newline + 1);
    }
    return lines;
}

std::string_view LineEndOf(const std::vector<Line>& lines)
{
    const auto ended = std::ranges::find_if(lines, [](const Line& line) { return !line.end.empty(); });
    if (ended == lines.end())
    {
        return NativeLineEnd;
    }
    return ended->end == CarriageReturnLineFeed ? CarriageReturnLineFeed : LineFeed;
}

// The line as the reader sees it: the BOM of the first line is not part of it.
std::string_view Meaningful(const std::vector<Line>& lines, std::size_t index)
{
    std::string_view text = lines[index].text;
    if (index == 0 && text.starts_with(Utf8Bom))
    {
        text.remove_prefix(Utf8Bom.size());
    }
    return Trim(WithoutComment(text));
}

std::optional<std::string_view> SectionOf(std::string_view meaningful)
{
    if (!meaningful.starts_with('[') || !meaningful.ends_with(']'))
    {
        return std::nullopt;
    }
    return Trim(meaningful.substr(1, meaningful.size() - 2));
}

std::optional<std::string_view> KeyOf(std::string_view meaningful)
{
    const std::size_t equals = meaningful.find('=');
    if (equals == std::string_view::npos || meaningful.starts_with('['))
    {
        return std::nullopt;
    }
    return Trim(meaningful.substr(0, equals));
}

// Where a change lands in the lines.
struct Place
{
    std::optional<std::size_t> keyLine;    // The first line of the key in the section.
    std::optional<std::size_t> sectionEnd; // The line after the last content line of the last block of the section.
};

Place Locate(const std::vector<Line>& lines, const ConfigChange& change)
{
    Place place;
    bool inSection = false;
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        const std::string_view meaningful = Meaningful(lines, i);
        if (const auto section = SectionOf(meaningful))
        {
            // The reader allows a section twice: every block of that name is one section.
            inSection = EqualsIgnoringAsciiCase(*section, change.section);
            if (inSection)
            {
                place.sectionEnd = i + 1;
            }
            continue;
        }
        if (!inSection || meaningful.empty())
        {
            continue;
        }
        place.sectionEnd = i + 1;
        const auto key = KeyOf(meaningful);
        if (key && !place.keyLine && EqualsIgnoringAsciiCase(*key, change.key))
        {
            place.keyLine = i;
        }
    }
    return place;
}

// Replaces what is between the `=` and the comment, keeping the blanks that were around the value.
void ReplaceValue(Line& line, std::string_view value, bool hasBom)
{
    const std::size_t offset = hasBom ? Utf8Bom.size() : 0;
    const std::string_view text = std::string_view(line.text).substr(offset);
    const std::string_view code = WithoutComment(text);
    const std::size_t equals = code.find('=');
    std::size_t end = code.size();
    while (end > equals + 1 && IsBlank(code[end - 1]))
    {
        --end;
    }
    std::size_t start = equals + 1;
    while (start < end && IsBlank(code[start]))
    {
        ++start;
    }
    line.text.replace(offset + start, end - start, value);
}

void InsertLine(std::vector<Line>& lines, std::size_t at, std::string text, std::string_view lineEnd)
{
    std::string end(lineEnd);
    if (at == lines.size() && at > 0 && lines[at - 1].end.empty())
    {
        lines[at - 1].end = lineEnd;
        end.clear();
    }
    lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(at), Line{std::move(text), std::move(end)});
}

void AppendSection(std::vector<Line>& lines, const ConfigChange& change, std::string_view lineEnd)
{
    if (!lines.empty() && !Trim(lines.back().text).empty())
    {
        InsertLine(lines, lines.size(), {}, lineEnd);
    }
    InsertLine(lines, lines.size(), std::format("[{}]", change.section), lineEnd);
    InsertLine(lines, lines.size(), std::format("{}={}", change.key, change.value), lineEnd);
}

void Apply(std::vector<Line>& lines, const ConfigChange& change, std::string_view lineEnd)
{
    const Place place = Locate(lines, change);
    if (place.keyLine)
    {
        ReplaceValue(lines[*place.keyLine], change.value, *place.keyLine == 0 && lines[0].text.starts_with(Utf8Bom));
    }
    else if (place.sectionEnd)
    {
        InsertLine(lines, *place.sectionEnd, std::format("{}={}", change.key, change.value), lineEnd);
    }
    else
    {
        AppendSection(lines, change, lineEnd);
    }
}

bool HasLineBreak(std::string_view text)
{
    return text.find_first_of("\r\n") != std::string_view::npos;
}

// Text the reader would read as something else: cut at a comment or trimmed at the ends.
bool ReadsDifferently(std::string_view text)
{
    return WithoutComment(text).size() != text.size() || Trim(text).size() != text.size();
}

std::optional<std::string> Invalid(const ConfigChange& change)
{
    if (change.section.empty() || change.key.empty() || change.value.empty())
    {
        return std::format("[{}] {}: the section, the key and the value cannot be empty", change.section, change.key);
    }
    if (HasLineBreak(change.section) || HasLineBreak(change.key) || HasLineBreak(change.value) ||
        change.section.find(']') != std::string::npos || change.key.find_first_of("=;") != std::string::npos ||
        change.section.find('[') != std::string::npos || change.key.starts_with('['))
    {
        return std::format("[{}] {}: not a name or value that fits in one line", change.section, change.key);
    }
    if (ReadsDifferently(change.section) || ReadsDifferently(change.key) || ReadsDifferently(change.value))
    {
        return std::format("[{}] {}: the reader would cut or trim it (comment or blanks at the ends)", change.section,
                           change.key);
    }
    return std::nullopt;
}

Core::Expected<std::string, std::string> ReadWhole(const std::filesystem::path& file)
{
    std::error_code error;
    if (!std::filesystem::exists(file, error))
    {
        return std::string();
    }
    // A folder opens as a stream on some systems, and reading it throws.
    std::ifstream in;
    if (std::filesystem::is_regular_file(file, error))
    {
        in.open(file, std::ios::binary);
    }
    if (!in.is_open())
    {
        return Unexpected(std::format("cannot read {}", Core::PathText(file)));
    }
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad())
    {
        return Unexpected(std::format("cannot read {}", Core::PathText(file)));
    }
    return text;
}

Core::Expected<void, std::string> ReplaceFile(const std::filesystem::path& file, std::string_view text)
{
    std::filesystem::path temporary = file;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out.is_open() || out.fail())
        {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            return Unexpected(std::format("cannot write {}", Core::PathText(temporary)));
        }
    }
    std::error_code error;
    std::filesystem::rename(temporary, file, error);
    if (error)
    {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        return Unexpected(std::format("cannot replace {}: {}", Core::PathText(file), Core::ErrorText(error)));
    }
    return {};
}
} // namespace

Core::Expected<void, std::string> WriteConfigChanges(const std::filesystem::path& file,
                                                     std::span<const ConfigChange> changes)
{
    for (const ConfigChange& change : changes)
    {
        if (const auto problem = Invalid(change))
        {
            return Unexpected(*problem);
        }
    }
    const auto original = ReadWhole(file);
    if (!original.HasValue())
    {
        return Unexpected(original.Error());
    }
    if (StartsWithUtf16Bom(original.Value()))
    {
        return Unexpected(std::string(Utf16ConfigError));
    }
    std::vector<Line> lines = SplitLines(original.Value());
    const std::string lineEnd(LineEndOf(lines));
    for (const ConfigChange& change : changes)
    {
        Apply(lines, change, lineEnd);
    }
    std::string text;
    for (const Line& line : lines)
    {
        text += line.text;
        text += line.end;
    }
    return ReplaceFile(file, text);
}
} // namespace Client::App
