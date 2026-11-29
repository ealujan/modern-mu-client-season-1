#include "Document/Document.h"

#include "Document/Command.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace Client::Document
{
Document::Document(DocumentState state) : m_state(std::move(state)) {}

const DocumentState& Document::State() const
{
    return m_state;
}

DocumentChange Document::Record(DocumentChange change)
{
    m_changed.insert(change.files.begin(), change.files.end());
    return change;
}

DocumentChange Document::Execute(std::unique_ptr<Command> command)
{
    DropRedo();
    DocumentChange change = command->Apply(m_state);
    m_commands.push_back(std::move(command));
    ++m_position;
    return Record(std::move(change));
}

std::optional<DocumentChange> Document::Undo()
{
    if (m_position == 0)
    {
        return std::nullopt;
    }
    --m_position;
    return Record(m_commands[m_position]->Revert(m_state));
}

std::optional<DocumentChange> Document::Redo()
{
    if (m_position == m_commands.size())
    {
        return std::nullopt;
    }
    DocumentChange change = m_commands[m_position]->Apply(m_state);
    ++m_position;
    return Record(std::move(change));
}

void Document::DropRedo()
{
    m_commands.resize(m_position);
}

std::vector<std::string> Document::History() const
{
    std::vector<std::string> history;
    history.reserve(m_commands.size());
    for (const std::unique_ptr<Command>& command : m_commands)
    {
        history.push_back(command->Describe());
    }
    return history;
}

std::size_t Document::Position() const
{
    return m_position;
}

const std::set<DocumentFile>& Document::Changed() const
{
    return m_changed;
}

void Document::MarkSaved()
{
    m_changed.clear();
}
} // namespace Client::Document
