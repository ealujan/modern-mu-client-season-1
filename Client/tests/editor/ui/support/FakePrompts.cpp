#include "editor/ui/support/FakePrompts.h"

#include "Ui/Prompts.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Tests
{
std::optional<std::filesystem::path> FakePrompts::ProjectToOpen()
{
    return projectToOpen;
}

std::optional<Ui::NewProject> FakePrompts::ProjectToCreate()
{
    return projectToCreate;
}

std::optional<std::filesystem::path> FakePrompts::ExportFolder()
{
    return exportFolder;
}

Ui::SaveChoice FakePrompts::AskToSave()
{
    ++saveQuestions;
    return saveChoice;
}

void FakePrompts::ShowError(std::string_view title, std::string_view message)
{
    errors.push_back({std::string(title), std::string(message)});
}

void FakePrompts::ShowWarning(std::string_view title, std::string_view message)
{
    warnings.push_back({std::string(title), std::string(message)});
}
} // namespace Client::Tests
