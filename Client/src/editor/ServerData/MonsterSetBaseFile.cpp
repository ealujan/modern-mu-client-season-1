#include "ServerData/MonsterSetBaseFile.h"

#include "Core/Expected.h"
#include "Data/DataError.h"
#include "ServerData/ScriptRows.h"
#include "ServerData/ServerScript.h"

#include <cassert>
#include <cstddef>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::ServerData
{
namespace
{
constexpr std::size_t RowNumbers = 6;
constexpr std::size_t AreaRowNumbers = 9;
constexpr std::string_view SectionEnd = "end";

std::size_t NumbersOfARow(int arrangement)
{
    return HasArea(arrangement) ? AreaRowNumbers : RowNumbers;
}

std::vector<int> Values(const MonsterSpawn& spawn, int arrangement)
{
    if (HasArea(arrangement))
    {
        return {spawn.type, spawn.map, spawn.distance,  spawn.x,    spawn.y,
                spawn.x2,   spawn.y2,  spawn.direction, spawn.count};
    }
    return {spawn.type, spawn.map, spawn.distance, spawn.x, spawn.y, spawn.direction};
}

MonsterSpawn Spawn(std::span<const int> values, int arrangement)
{
    if (HasArea(arrangement))
    {
        return {values[0], values[1], values[2], values[3], values[4], values[5], values[6], values[7], values[8]};
    }
    return {.type = values[0],
            .map = values[1],
            .distance = values[2],
            .x = values[3],
            .y = values[4],
            .direction = values[5]};
}

bool IsSectionEnd(const ScriptToken& token)
{
    return token.kind == ScriptTokenKind::Name && token.text == SectionEnd;
}
} // namespace

MonsterSetBaseFile::MonsterSetBaseFile(std::span<const std::byte> file) : m_rows(file) {}

Core::Expected<MonsterSetBaseFile, Data::DataError> MonsterSetBaseFile::Read(std::span<const std::byte> file)
{
    const auto tokenized = TokenizeServerScript(file);
    if (!tokenized.HasValue())
    {
        return Core::Unexpected(tokenized.Error());
    }
    const std::span<const ScriptToken> tokens(tokenized.Value());
    MonsterSetBaseFile read(file);
    std::size_t at = 0;
    while (at < tokens.size())
    {
        if (tokens[at].kind != ScriptTokenKind::Number)
        {
            ++at;
            continue;
        }
        if (!IsAloneOnItsLine(file, tokens, at, 1))
        {
            return Core::Unexpected(Data::DataError::InvalidData);
        }
        MonsterSetBaseSection& section = read.m_sections.emplace_back();
        section.arrangement = tokens[at].number;
        const std::size_t group = read.m_rows.AddGroup(LineEnd(file, tokens[at].offset));
        const std::size_t numbers = NumbersOfARow(section.arrangement);
        ++at;
        while (at < tokens.size() && !IsSectionEnd(tokens[at]))
        {
            if (at + numbers > tokens.size() || !AreNumbers(tokens.subspan(at, numbers)) ||
                !IsAloneOnItsLine(file, tokens, at, numbers))
            {
                return Core::Unexpected(Data::DataError::InvalidData);
            }
            const std::span<const ScriptToken> row = tokens.subspan(at, numbers);
            read.m_rows.AddFileRow(group, row);
            section.spawns.push_back(Spawn(read.m_rows.Values(group, section.spawns.size()), section.arrangement));
            at += numbers;
        }
        if (at == tokens.size())
        {
            return Core::Unexpected(Data::DataError::InvalidData);
        }
        ++at;
    }
    return read;
}

const std::vector<MonsterSetBaseSection>& MonsterSetBaseFile::Sections() const
{
    return m_sections;
}

void MonsterSetBaseFile::SetSpawn(std::size_t section, std::size_t index, const MonsterSpawn& spawn)
{
    assert(section < m_sections.size() && index < m_sections[section].spawns.size());
    const int arrangement = m_sections[section].arrangement;
    const std::vector<int> values = Values(spawn, arrangement);
    m_sections[section].spawns[index] = Spawn(values, arrangement);
    m_rows.SetValues(section, index, values);
}

void MonsterSetBaseFile::InsertSpawn(std::size_t section, std::size_t index, const MonsterSpawn& spawn)
{
    assert(section < m_sections.size() && index <= m_sections[section].spawns.size());
    const int arrangement = m_sections[section].arrangement;
    const std::vector<int> values = Values(spawn, arrangement);
    std::vector<MonsterSpawn>& spawns = m_sections[section].spawns;
    spawns.insert(spawns.begin() + static_cast<std::ptrdiff_t>(index), Spawn(values, arrangement));
    m_rows.Insert(section, index, values);
}

ScriptRow MonsterSetBaseFile::EraseSpawn(std::size_t section, std::size_t index)
{
    assert(section < m_sections.size() && index < m_sections[section].spawns.size());
    std::vector<MonsterSpawn>& spawns = m_sections[section].spawns;
    spawns.erase(spawns.begin() + static_cast<std::ptrdiff_t>(index));
    return m_rows.Erase(section, index);
}

void MonsterSetBaseFile::RestoreSpawn(std::size_t section, std::size_t index, ScriptRow row)
{
    assert(section < m_sections.size() && index <= m_sections[section].spawns.size());
    std::vector<MonsterSpawn>& spawns = m_sections[section].spawns;
    spawns.insert(spawns.begin() + static_cast<std::ptrdiff_t>(index),
                  Spawn(row.values, m_sections[section].arrangement));
    m_rows.Restore(section, index, std::move(row));
}

std::vector<std::byte> MonsterSetBaseFile::Write() const
{
    return m_rows.Write();
}
} // namespace Client::ServerData
