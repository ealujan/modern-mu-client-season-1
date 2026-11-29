#include "Document/GateCommands.h"

#include "Document/Command.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "ServerData/GateFile.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTable.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Client::Document
{
namespace
{
using ServerData::ServerGate;
using Tables::GateRecord;

std::optional<std::size_t> ServerIndexOf(const std::vector<ServerGate>& gates, int number)
{
    const auto gate = std::ranges::find(gates, number, &ServerGate::number);
    if (gate == gates.end())
    {
        return std::nullopt;
    }
    return static_cast<std::size_t>(gate - gates.begin());
}

// After the last gate with a lower number.
std::size_t InsertionIndex(const std::vector<ServerGate>& gates, int number)
{
    std::size_t index = 0;
    for (std::size_t at = 0; at < gates.size(); ++at)
    {
        if (gates[at].number < number)
        {
            index = at + 1;
        }
    }
    return index;
}

bool IsInTheTable(int number)
{
    return number >= 0 && static_cast<std::size_t>(number) < Tables::GateCount;
}
} // namespace

GateSides GateOf(const DocumentState& state, int number)
{
    GateSides sides;
    const std::vector<ServerGate>& gates = state.serverGates.Gates();
    if (const auto index = ServerIndexOf(gates, number))
    {
        sides.server = gates[*index];
    }
    if (IsInTheTable(number))
    {
        const GateRecord& record = state.clientGates.gates[static_cast<std::size_t>(number)];
        if (record != GateRecord{})
        {
            sides.client = record;
        }
    }
    return sides;
}

SetGate::SetGate(int number, GateSides after) : m_number(number), m_after(std::move(after))
{
    assert(IsInTheTable(m_number));
    assert(!m_after.server || m_after.server->number == m_number);
}

DocumentChange SetGate::Apply(DocumentState& state)
{
    const std::vector<ServerGate>& gates = state.serverGates.Gates();
    const std::optional<std::size_t> index = ServerIndexOf(gates, m_number);
    m_serverStep = ServerStep::None;
    if (index && m_after.server)
    {
        if (gates[*index] != *m_after.server)
        {
            m_serverStep = ServerStep::Set;
            m_serverIndex = *index;
            m_serverBefore = gates[*index];
            state.serverGates.SetGate(*index, *m_after.server);
        }
    }
    else if (m_after.server)
    {
        m_serverStep = ServerStep::Insert;
        m_serverIndex = InsertionIndex(gates, m_number);
        state.serverGates.InsertGate(m_serverIndex, *m_after.server);
    }
    else if (index)
    {
        m_serverStep = ServerStep::Erase;
        m_serverIndex = *index;
        m_erased = state.serverGates.EraseGate(*index);
    }

    GateRecord& record = state.clientGates.gates[static_cast<std::size_t>(m_number)];
    const GateRecord after = m_after.client.value_or(GateRecord{});
    m_clientBefore.reset();
    if (record != after)
    {
        m_clientBefore = record;
        record = after;
    }
    return Files();
}

DocumentChange SetGate::Revert(DocumentState& state)
{
    switch (m_serverStep)
    {
    case ServerStep::Set:
        assert(m_serverBefore.has_value());
        state.serverGates.SetGate(m_serverIndex, *m_serverBefore);
        break;
    case ServerStep::Insert:
        // A new row has no line to give back.
        static_cast<void>(state.serverGates.EraseGate(m_serverIndex));
        break;
    case ServerStep::Erase:
        assert(m_erased.has_value());
        state.serverGates.RestoreGate(m_serverIndex, std::move(*m_erased));
        m_erased.reset();
        break;
    case ServerStep::None:
        break;
    }
    if (m_clientBefore)
    {
        state.clientGates.gates[static_cast<std::size_t>(m_number)] = *m_clientBefore;
    }
    return Files();
}

std::string SetGate::Describe() const
{
    return "Change gate " + std::to_string(m_number);
}

DocumentChange SetGate::Files() const
{
    DocumentChange change;
    if (m_serverStep != ServerStep::None)
    {
        change.files.push_back({FileKind::ServerGates, 0});
    }
    if (m_clientBefore)
    {
        change.files.push_back({FileKind::ClientGates, 0});
    }
    return change;
}
} // namespace Client::Document
