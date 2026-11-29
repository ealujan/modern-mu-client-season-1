#pragma once

#include "Document/Command.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

// The install being edited and its undo stack.
namespace Client::Document
{
class Document
{
public:
    explicit Document(DocumentState state);

    [[nodiscard]] const DocumentState& State() const;

    // Applies `command` and drops the commands an undo left to redo.
    DocumentChange Execute(std::unique_ptr<Command> command);
    // std::nullopt when there is nothing to undo or redo.
    std::optional<DocumentChange> Undo();
    std::optional<DocumentChange> Redo();
    void DropRedo();

    // Every command's description, oldest first, the undone ones too; Position counts the applied ones.
    [[nodiscard]] std::vector<std::string> History() const;
    [[nodiscard]] std::size_t Position() const;

    // Every file a change named since construction or the last MarkSaved, undo and redo included.
    [[nodiscard]] const std::set<DocumentFile>& Changed() const;
    void MarkSaved();

private:
    DocumentChange Record(DocumentChange change);

    DocumentState m_state;
    std::vector<std::unique_ptr<Command>> m_commands;
    std::size_t m_position = 0;
    std::set<DocumentFile> m_changed;
};
} // namespace Client::Document
