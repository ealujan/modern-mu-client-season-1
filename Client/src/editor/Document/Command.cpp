#include "Document/Command.h"

#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"

#include <algorithm>
#include <memory>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace Client::Document
{
DocumentChange Merged(DocumentChange first, const DocumentChange& second)
{
    for (const DocumentFile& file : second.files)
    {
        if (std::ranges::find(first.files, file) == first.files.end())
        {
            first.files.push_back(file);
        }
    }
    return first;
}

CommandList::CommandList(std::vector<std::unique_ptr<Command>> commands, std::string description)
    : m_commands(std::move(commands)), m_description(std::move(description))
{
}

DocumentChange CommandList::Apply(DocumentState& state)
{
    DocumentChange change;
    for (const std::unique_ptr<Command>& command : m_commands)
    {
        change = Merged(std::move(change), command->Apply(state));
    }
    return change;
}

DocumentChange CommandList::Revert(DocumentState& state)
{
    DocumentChange change;
    for (const std::unique_ptr<Command>& command : std::views::reverse(m_commands))
    {
        change = Merged(std::move(change), command->Revert(state));
    }
    return change;
}

std::string CommandList::Describe() const
{
    return m_description;
}
} // namespace Client::Document
