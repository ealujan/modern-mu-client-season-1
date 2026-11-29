#include "ServerData/ScriptRows.h"

#include "ServerData/ServerScript.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <charconv>
#include <cstddef>
#include <iterator>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace Client::ServerData
{
namespace
{
constexpr std::byte LineFeed{'\n'};
constexpr std::byte CarriageReturn{'\r'};
constexpr std::byte Space{' '};

bool HasLineFeed(std::span<const std::byte> file, std::size_t from, std::size_t to)
{
    const std::span<const std::byte> between = file.subspan(from, to - from);
    return std::ranges::find(between, LineFeed) != between.end();
}

void Append(std::vector<std::byte>& out, std::span<const std::byte> bytes)
{
    out.insert(out.end(), bytes.begin(), bytes.end());
}

std::size_t End(const ScriptToken& token)
{
    return token.offset + token.length;
}

// The file's first line ending, or CRLF when it has none: the GameServer's files are Windows files.
std::vector<std::byte> LineEnding(std::span<const std::byte> file)
{
    const auto feed = std::ranges::find(file, LineFeed);
    if (feed != file.end() && (feed == file.begin() || *std::prev(feed) != CarriageReturn))
    {
        return {LineFeed};
    }
    return {CarriageReturn, LineFeed};
}

void AppendNumber(std::vector<std::byte>& out, int value)
{
    std::array<char, 16> text{};
    const std::to_chars_result written = std::to_chars(text.data(), text.data() + text.size(), value);
    std::transform(text.data(), written.ptr, std::back_inserter(out), [](char c) { return static_cast<std::byte>(c); });
}
} // namespace

bool IsAloneOnItsLine(std::span<const std::byte> file, std::span<const ScriptToken> tokens, std::size_t first,
                      std::size_t count)
{
    assert(count > 0 && first + count <= tokens.size());
    const std::size_t last = first + count - 1;
    if (HasLineFeed(file, tokens[first].offset, End(tokens[last])))
    {
        return false;
    }
    if (first > 0 && !HasLineFeed(file, End(tokens[first - 1]), tokens[first].offset))
    {
        return false;
    }
    return last + 1 == tokens.size() || HasLineFeed(file, End(tokens[last]), tokens[last + 1].offset);
}

bool AreNumbers(std::span<const ScriptToken> tokens)
{
    return std::ranges::all_of(tokens, [](const ScriptToken& token) { return token.kind == ScriptTokenKind::Number; });
}

std::size_t LineStart(std::span<const std::byte> file, std::size_t offset)
{
    while (offset > 0 && file[offset - 1] != LineFeed)
    {
        --offset;
    }
    return offset;
}

std::size_t LineEnd(std::span<const std::byte> file, std::size_t offset)
{
    const std::span<const std::byte> rest = file.subspan(offset);
    const auto feed = std::ranges::find(rest, LineFeed);
    return feed == rest.end() ? file.size() : offset + static_cast<std::size_t>(feed - rest.begin()) + 1;
}

ScriptRows::ScriptRows(std::span<const std::byte> file) : m_file(file.begin(), file.end()) {}

std::size_t ScriptRows::AddGroup(std::size_t anchor)
{
    m_groups.push_back({anchor, {}});
    return m_groups.size() - 1;
}

void ScriptRows::AddFileRow(std::size_t group, std::span<const ScriptToken> numbers)
{
    assert(group < m_groups.size() && !numbers.empty());
    ScriptRow row;
    for (const ScriptToken& number : numbers)
    {
        row.values.push_back(number.number);
    }
    row.line = {LineStart(m_file, numbers.front().offset), LineEnd(m_file, End(numbers.back()))};
    row.numbers.assign(numbers.begin(), numbers.end());
    m_groups[group].rows.push_back(std::move(row));
}

const std::vector<int>& ScriptRows::Values(std::size_t group, std::size_t index) const
{
    assert(group < m_groups.size() && index < m_groups[group].rows.size());
    return m_groups[group].rows[index].values;
}

void ScriptRows::SetValues(std::size_t group, std::size_t index, std::vector<int> values)
{
    assert(group < m_groups.size() && index < m_groups[group].rows.size());
    ScriptRow& row = m_groups[group].rows[index];
    assert(row.numbers.empty() || values.size() == row.numbers.size());
    row.values = std::move(values);
}

void ScriptRows::Insert(std::size_t group, std::size_t index, std::vector<int> values)
{
    assert(group < m_groups.size() && index <= m_groups[group].rows.size());
    std::vector<ScriptRow>& rows = m_groups[group].rows;
    rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(index), ScriptRow{std::move(values), {}, {}});
}

ScriptRow ScriptRows::Erase(std::size_t group, std::size_t index)
{
    assert(group < m_groups.size() && index < m_groups[group].rows.size());
    std::vector<ScriptRow>& rows = m_groups[group].rows;
    ScriptRow erased = std::move(rows[index]);
    if (!erased.numbers.empty())
    {
        m_erasedLines.push_back(erased.line);
    }
    rows.erase(rows.begin() + static_cast<std::ptrdiff_t>(index));
    return erased;
}

void ScriptRows::Restore(std::size_t group, std::size_t index, ScriptRow row)
{
    assert(group < m_groups.size() && index <= m_groups[group].rows.size());
    if (!row.numbers.empty())
    {
        const auto erased = std::ranges::find(m_erasedLines, row.line);
        assert(erased != m_erasedLines.end());
        m_erasedLines.erase(erased);
    }
    std::vector<ScriptRow>& rows = m_groups[group].rows;
    rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(index), std::move(row));
}

struct ScriptRows::Edit
{
    std::size_t from = 0;
    std::size_t to = 0;
    std::vector<std::byte> bytes;
    // A new line: it starts a line of its own.
    bool line = false;
};

std::vector<std::byte> ScriptRows::NewLine(const Group& group, std::size_t index) const
{
    const std::vector<int>& values = group.rows[index].values;
    std::optional<std::size_t> model;
    for (std::size_t before = index; before-- > 0 && !model;)
    {
        if (!group.rows[before].numbers.empty())
        {
            model = before;
        }
    }
    for (std::size_t after = index + 1; after < group.rows.size() && !model; ++after)
    {
        if (!group.rows[after].numbers.empty())
        {
            model = after;
        }
    }
    std::vector<std::byte> line;
    const std::span<const std::byte> file(m_file);
    const bool laidOut = model && group.rows[*model].numbers.size() == values.size();
    for (std::size_t value = 0; value < values.size(); ++value)
    {
        if (laidOut)
        {
            const ScriptRow& like = group.rows[*model];
            const std::size_t from = value == 0 ? like.line.first : End(like.numbers[value - 1]);
            Append(line, file.subspan(from, like.numbers[value].offset - from));
        }
        else if (value > 0)
        {
            line.push_back(Space);
        }
        AppendNumber(line, values[value]);
    }
    Append(line, LineEnding(m_file));
    return line;
}

std::vector<std::byte> ScriptRows::Write() const
{
    std::vector<Edit> edits;
    for (const auto& [from, to] : m_erasedLines)
    {
        edits.push_back({from, to, {}, false});
    }
    for (const Group& group : m_groups)
    {
        std::size_t at = group.anchor;
        for (std::size_t index = 0; index < group.rows.size(); ++index)
        {
            const ScriptRow& row = group.rows[index];
            if (row.numbers.empty())
            {
                edits.push_back({at, at, NewLine(group, index), true});
                continue;
            }
            at = row.line.second;
            for (std::size_t value = 0; value < row.values.size(); ++value)
            {
                const ScriptToken& number = row.numbers[value];
                if (row.values[value] != number.number)
                {
                    Edit edit{number.offset, End(number), {}, false};
                    AppendNumber(edit.bytes, row.values[value]);
                    edits.push_back(std::move(edit));
                }
            }
        }
    }
    std::ranges::stable_sort(edits, {}, &Edit::from);

    const std::span<const std::byte> file(m_file);
    const std::vector<std::byte> ending = LineEnding(file);
    std::vector<std::byte> out;
    out.reserve(file.size());
    std::size_t copied = 0;
    for (const Edit& edit : edits)
    {
        if (edit.from > copied)
        {
            Append(out, file.subspan(copied, edit.from - copied));
        }
        if (edit.line && !out.empty() && out.back() != LineFeed)
        {
            Append(out, ending);
        }
        Append(out, edit.bytes);
        copied = std::max(copied, edit.to);
    }
    Append(out, file.subspan(copied));
    return out;
}
} // namespace Client::ServerData
