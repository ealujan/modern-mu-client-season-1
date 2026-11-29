#pragma once

#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"

#include <memory>
#include <string>
#include <vector>

// The only way to change a DocumentState: a command applies and reverts exactly, so every file's bytes come back
// (decision 3 of docs/superpowers/plans/2026-11-28-world-editor-stage-3.md). An index or a layer a command does not
// find is a programming error: callers validate.
namespace Client::Document
{
// The files a change touched, each once.
struct DocumentChange
{
    std::vector<DocumentFile> files;
};

class Command
{
public:
    virtual ~Command() = default;
    Command(const Command&) = delete;
    Command& operator=(const Command&) = delete;
    Command(Command&&) = delete;
    Command& operator=(Command&&) = delete;

    virtual DocumentChange Apply(DocumentState& state) = 0;
    virtual DocumentChange Revert(DocumentState& state) = 0;
    [[nodiscard]] virtual std::string Describe() const = 0;

protected:
    Command() = default;
};

// Several commands as one: applied in order, reverted in reverse.
class CommandList final : public Command
{
public:
    CommandList(std::vector<std::unique_ptr<Command>> commands, std::string description);

    DocumentChange Apply(DocumentState& state) override;
    DocumentChange Revert(DocumentState& state) override;
    [[nodiscard]] std::string Describe() const override;

private:
    std::vector<std::unique_ptr<Command>> m_commands;
    std::string m_description;
};

// The files of both changes, each once, in order.
[[nodiscard]] DocumentChange Merged(DocumentChange first, const DocumentChange& second);
} // namespace Client::Document
