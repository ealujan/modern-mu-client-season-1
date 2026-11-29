#pragma once

#include "Document/Command.h"
#include "Document/DocumentState.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "ServerData/ScriptRows.h"

#include <cstddef>
#include <optional>
#include <string>

// MonsterSetBase.txt's rows added, removed and changed one at a time; an erased row comes back on its line.
namespace Client::Document
{
class InsertSpawn final : public Command
{
public:
    InsertSpawn(std::size_t section, std::size_t index, ServerData::MonsterSpawn spawn);

    DocumentChange Apply(DocumentState& state) override;
    DocumentChange Revert(DocumentState& state) override;
    [[nodiscard]] std::string Describe() const override;

private:
    std::size_t m_section;
    std::size_t m_index;
    ServerData::MonsterSpawn m_spawn;
};

class EraseSpawn final : public Command
{
public:
    EraseSpawn(std::size_t section, std::size_t index);

    DocumentChange Apply(DocumentState& state) override;
    DocumentChange Revert(DocumentState& state) override;
    [[nodiscard]] std::string Describe() const override;

private:
    std::size_t m_section;
    std::size_t m_index;
    // Kept when applied.
    std::optional<ServerData::ScriptRow> m_erased;
};

class SetSpawn final : public Command
{
public:
    SetSpawn(std::size_t section, std::size_t index, ServerData::MonsterSpawn spawn);

    DocumentChange Apply(DocumentState& state) override;
    DocumentChange Revert(DocumentState& state) override;
    [[nodiscard]] std::string Describe() const override;

private:
    std::size_t m_section;
    std::size_t m_index;
    ServerData::MonsterSpawn m_spawn;
    // Kept when applied.
    std::optional<ServerData::MonsterSpawn> m_before;
};
} // namespace Client::Document
