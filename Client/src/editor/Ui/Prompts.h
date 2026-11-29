#pragma once

#include "Project/ProjectManifest.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>

class QWidget;

namespace Client::Ui
{
struct NewProject
{
    std::filesystem::path folder;
    Project::Origins origins;
};

enum class SaveChoice : std::uint8_t
{
    Save,
    Discard,
    Cancel,
};

class Prompts
{
public:
    virtual ~Prompts() = default;

    virtual std::optional<std::filesystem::path> ProjectToOpen() = 0;
    virtual std::optional<NewProject> ProjectToCreate() = 0;
    virtual std::optional<std::filesystem::path> ExportFolder() = 0;
    virtual SaveChoice AskToSave() = 0;
    virtual void ShowError(std::string_view title, std::string_view message) = 0;
    virtual void ShowWarning(std::string_view title, std::string_view message) = 0;
};

class QtPrompts final : public Prompts
{
public:
    explicit QtPrompts(QWidget* parent);

    std::optional<std::filesystem::path> ProjectToOpen() override;
    std::optional<NewProject> ProjectToCreate() override;
    std::optional<std::filesystem::path> ExportFolder() override;
    SaveChoice AskToSave() override;
    void ShowError(std::string_view title, std::string_view message) override;
    void ShowWarning(std::string_view title, std::string_view message) override;

private:
    QWidget* m_parent;
};
} // namespace Client::Ui
