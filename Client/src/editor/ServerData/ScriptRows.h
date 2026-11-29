#pragma once

#include "ServerData/ServerScript.h"

#include <cstddef>
#include <span>
#include <utility>
#include <vector>

// The rows of a GameServer text file on their lines, so a write keeps every byte it does not change (decision 4 of
// docs/superpowers/plans/2026-11-28-world-editor-stage-2.md).
namespace Client::ServerData
{
// Whether tokens [first, first + count) are on one line with no other token.
[[nodiscard]] bool IsAloneOnItsLine(std::span<const std::byte> file, std::span<const ScriptToken> tokens,
                                    std::size_t first, std::size_t count);

// Whether every token is a number.
[[nodiscard]] bool AreNumbers(std::span<const ScriptToken> tokens);

// The first byte of the line that holds `offset`.
[[nodiscard]] std::size_t LineStart(std::span<const std::byte> file, std::size_t offset);

// Just after the line ending of the line that holds `offset`, or the end of the file.
[[nodiscard]] std::size_t LineEnd(std::span<const std::byte> file, std::size_t offset);

// A row as ScriptRows keeps it: an erased row, given back to Restore.
struct ScriptRow
{
    std::vector<int> values;
    // Read from the file: its line and its number tokens. A new row has none.
    std::pair<std::size_t, std::size_t> line{};
    std::vector<ScriptToken> numbers;
};

class ScriptRows
{
public:
    explicit ScriptRows(std::span<const std::byte> file);

    // A group of rows (a section, or the whole file) whose first row, when it is new, goes at `anchor`.
    std::size_t AddGroup(std::size_t anchor);
    // A row read from the file: its number tokens, alone on their line.
    void AddFileRow(std::size_t group, std::span<const ScriptToken> numbers);

    [[nodiscard]] const std::vector<int>& Values(std::size_t group, std::size_t index) const;
    void SetValues(std::size_t group, std::size_t index, std::vector<int> values);
    void Insert(std::size_t group, std::size_t index, std::vector<int> values);
    ScriptRow Erase(std::size_t group, std::size_t index);
    // Puts an erased row back at `index`; a row read from the file gets its line back.
    void Restore(std::size_t group, std::size_t index, ScriptRow row);

    [[nodiscard]] std::vector<std::byte> Write() const;

private:
    struct Group
    {
        std::size_t anchor = 0;
        std::vector<ScriptRow> rows;
    };

    struct Edit;

    [[nodiscard]] std::vector<std::byte> NewLine(const Group& group, std::size_t index) const;

    std::vector<std::byte> m_file;
    std::vector<Group> m_groups;
    std::vector<std::pair<std::size_t, std::size_t>> m_erasedLines;
};
} // namespace Client::ServerData
