#pragma once

#include "Ui/Prompts.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Tests
{
struct PromptMessage
{
    std::string title;
    std::string message;
};

class FakePrompts final : public Ui::Prompts
{
public:
    std::optional<std::filesystem::path> ProjectToOpen() override;
    std::optional<Ui::NewProject> ProjectToCreate() override;
    std::optional<std::filesystem::path> ExportFolder() override;
    Ui::SaveChoice AskToSave() override;
    void ShowError(std::string_view title, std::string_view message) override;
    void ShowWarning(std::string_view title, std::string_view message) override;

    std::optional<std::filesystem::path> projectToOpen;
    std::optional<Ui::NewProject> projectToCreate;
    std::optional<std::filesystem::path> exportFolder;
    Ui::SaveChoice saveChoice = Ui::SaveChoice::Cancel;
    std::size_t saveQuestions = 0;
    std::vector<PromptMessage> errors;
    std::vector<PromptMessage> warnings;
};
} // namespace Client::Tests
