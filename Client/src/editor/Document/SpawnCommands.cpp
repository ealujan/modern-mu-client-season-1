#include "Document/SpawnCommands.h"

#include "Document/Command.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "ServerData/MonsterSetBaseFile.h"

#include <cassert>
#include <cstddef>
#include <string>
#include <utility>

namespace Client::Document
{
namespace
{
DocumentChange SpawnsChanged()
{
    return {{{FileKind::Spawns, 0}}};
}

std::string OfTheSection(std::size_t index, std::size_t section)
{
    return std::to_string(index) + " of section " + std::to_string(section);
}
} // namespace

InsertSpawn::InsertSpawn(std::size_t section, std::size_t index, ServerData::MonsterSpawn spawn)
    : m_section(section), m_index(index), m_spawn(spawn)
{
}

DocumentChange InsertSpawn::Apply(DocumentState& state)
{
    state.spawns.InsertSpawn(m_section, m_index, m_spawn);
    return SpawnsChanged();
}

DocumentChange InsertSpawn::Revert(DocumentState& state)
{
    // A new row has no line to give back.
    static_cast<void>(state.spawns.EraseSpawn(m_section, m_index));
    return SpawnsChanged();
}

std::string InsertSpawn::Describe() const
{
    return "Add spawn " + OfTheSection(m_index, m_section);
}

EraseSpawn::EraseSpawn(std::size_t section, std::size_t index) : m_section(section), m_index(index) {}

DocumentChange EraseSpawn::Apply(DocumentState& state)
{
    m_erased = state.spawns.EraseSpawn(m_section, m_index);
    return SpawnsChanged();
}

DocumentChange EraseSpawn::Revert(DocumentState& state)
{
    assert(m_erased.has_value());
    state.spawns.RestoreSpawn(m_section, m_index, std::move(*m_erased));
    m_erased.reset();
    return SpawnsChanged();
}

std::string EraseSpawn::Describe() const
{
    return "Delete spawn " + OfTheSection(m_index, m_section);
}

SetSpawn::SetSpawn(std::size_t section, std::size_t index, ServerData::MonsterSpawn spawn)
    : m_section(section), m_index(index), m_spawn(spawn)
{
}

DocumentChange SetSpawn::Apply(DocumentState& state)
{
    const auto& sections = state.spawns.Sections();
    assert(m_section < sections.size() && m_index < sections[m_section].spawns.size());
    m_before = sections[m_section].spawns[m_index];
    state.spawns.SetSpawn(m_section, m_index, m_spawn);
    return SpawnsChanged();
}

DocumentChange SetSpawn::Revert(DocumentState& state)
{
    assert(m_before.has_value());
    state.spawns.SetSpawn(m_section, m_index, *m_before);
    return SpawnsChanged();
}

std::string SetSpawn::Describe() const
{
    return "Change spawn " + OfTheSection(m_index, m_section);
}
} // namespace Client::Document
