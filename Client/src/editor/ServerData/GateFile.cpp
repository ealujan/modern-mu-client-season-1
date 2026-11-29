#include "ServerData/GateFile.h"

#include "Core/Expected.h"
#include "Data/DataError.h"
#include "ServerData/ScriptRows.h"
#include "ServerData/ServerScript.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace Client::ServerData
{
namespace
{
constexpr std::size_t GateNumbers = 10;
// gate.cpp's MAX_GATES.
constexpr int GateTableSize = 256;
constexpr std::size_t Rows = 0;

std::vector<int> Values(const ServerGate& gate)
{
    return {gate.number, gate.flag, gate.map,    gate.x1,        gate.y1,
            gate.x2,     gate.y2,   gate.target, gate.direction, gate.level};
}

ServerGate Gate(std::span<const int> values)
{
    return {values[0], values[1], values[2], values[3], values[4],
            values[5], values[6], values[7], values[8], values[9]};
}

bool IsATableIndex(int number)
{
    return number >= 0 && number < GateTableSize;
}

// Before the first gate's line, or at the end of a file with none.
std::size_t FirstGateAnchor(std::span<const std::byte> file, std::span<const ScriptToken> tokens)
{
    const auto first =
        std::ranges::find_if(tokens, [](const ScriptToken& token) { return token.kind == ScriptTokenKind::Number; });
    return first == tokens.end() ? file.size() : LineStart(file, first->offset);
}
} // namespace

GateFile::GateFile(std::span<const std::byte> file) : m_rows(file) {}

Core::Expected<GateFile, Data::DataError> GateFile::Read(std::span<const std::byte> file)
{
    const auto tokenized = TokenizeServerScript(file);
    if (!tokenized.HasValue())
    {
        return Core::Unexpected(tokenized.Error());
    }
    const std::span<const ScriptToken> tokens(tokenized.Value());
    GateFile read(file);
    read.m_rows.AddGroup(FirstGateAnchor(file, tokens));
    std::size_t at = 0;
    while (at < tokens.size())
    {
        if (tokens[at].kind != ScriptTokenKind::Number)
        {
            ++at;
            continue;
        }
        if (at + GateNumbers > tokens.size() || !AreNumbers(tokens.subspan(at, GateNumbers)) ||
            !IsAloneOnItsLine(file, tokens, at, GateNumbers) || !IsATableIndex(tokens[at].number))
        {
            return Core::Unexpected(Data::DataError::InvalidData);
        }
        read.m_rows.AddFileRow(Rows, tokens.subspan(at, GateNumbers));
        read.m_gates.push_back(Gate(read.m_rows.Values(Rows, read.m_gates.size())));
        at += GateNumbers;
    }
    return read;
}

const std::vector<ServerGate>& GateFile::Gates() const
{
    return m_gates;
}

void GateFile::SetGate(std::size_t index, const ServerGate& gate)
{
    assert(index < m_gates.size());
    m_gates[index] = gate;
    m_rows.SetValues(Rows, index, Values(gate));
}

void GateFile::InsertGate(std::size_t index, const ServerGate& gate)
{
    assert(index <= m_gates.size());
    m_gates.insert(m_gates.begin() + static_cast<std::ptrdiff_t>(index), gate);
    m_rows.Insert(Rows, index, Values(gate));
}

ScriptRow GateFile::EraseGate(std::size_t index)
{
    assert(index < m_gates.size());
    m_gates.erase(m_gates.begin() + static_cast<std::ptrdiff_t>(index));
    return m_rows.Erase(Rows, index);
}

void GateFile::RestoreGate(std::size_t index, ScriptRow row)
{
    assert(index <= m_gates.size());
    m_gates.insert(m_gates.begin() + static_cast<std::ptrdiff_t>(index), Gate(row.values));
    m_rows.Restore(Rows, index, std::move(row));
}

std::vector<std::byte> GateFile::Write() const
{
    return m_rows.Write();
}
} // namespace Client::ServerData
