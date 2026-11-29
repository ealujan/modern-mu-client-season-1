#pragma once

#include "Checks/Finding.h"
#include "Core/Expected.h"
#include "Document/Document.h"
#include "Document/DocumentState.h"
#include "Project/Export.h"
#include "Project/Project.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"
#include "Project/WorldTiles.h"
#include "Session/Location.h"
#include "Session/Selection.h"
#include "Session/Subscription.h"
#include "Tools/Brush.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace Client::Session
{
struct Problem
{
    Checks::Finding finding;
    bool original = false;
    std::optional<Location> where;
};

class EditorSession
{
public:
    EditorSession(EditorSession&&) noexcept = default;
    EditorSession& operator=(EditorSession&&) noexcept = default;
    EditorSession(const EditorSession&) = delete;
    EditorSession& operator=(const EditorSession&) = delete;

    static Core::Expected<EditorSession, Project::ProjectError> Open(const std::filesystem::path& folder);
    static Core::Expected<EditorSession, Project::ProjectError> Create(const std::filesystem::path& folder,
                                                                       const Project::Origins& origins);

    [[nodiscard]] const Project::Project& GetProject() const;
    [[nodiscard]] const Document::Document& GetDocument() const;
    [[nodiscard]] const Document::DocumentState& State() const;
    [[nodiscard]] std::vector<std::uint8_t> Worlds() const;
    [[nodiscard]] std::uint8_t ShownWorld() const;
    void ShowWorld(std::uint8_t world);
    [[nodiscard]] const Selection& GetSelection() const;
    void Select(Selection selection);

    Core::Expected<void, Tools::ToolError> Apply(Tools::ToolResult result, Selection after);
    void BeginStroke();
    [[nodiscard]] bool IsStroking() const;
    Core::Expected<void, Tools::ToolError>
    Stroke(const std::function<Tools::ToolResult(const Document::DocumentState&)>& tool);
    void EndStroke();
    bool Undo();
    bool Redo();
    void GoTo(std::size_t position);

    [[nodiscard]] bool HasUnsavedChanges() const;
    Core::Expected<void, Project::ProjectError> Save();
    Core::Expected<Project::ExportResult, Project::ProjectError> Export(const std::filesystem::path& out);
    [[nodiscard]] const std::vector<Project::ProjectFile>& StaleOriginals() const;
    [[nodiscard]] std::vector<Problem> Problems() const;
    [[nodiscard]] const Project::WorldTiles& Tiles(std::uint8_t world) const;
    [[nodiscard]] Subscription Subscribe(std::function<void(const Event&)> listener);

private:
    enum class StrokeState : std::uint8_t
    {
        Inactive,
        Empty,
        Applied,
        Undone,
    };

    EditorSession(Project::Project project, Document::Document document, std::vector<Checks::Finding> originalFindings,
                  std::vector<Project::ProjectFile> staleOriginals);
    static Core::Expected<EditorSession, Project::ProjectError> Load(Project::Project project);

    void UpdateSelection(Selection selection, std::vector<Event>& events);
    void FinishStroke(std::vector<Event>& events);
    bool WalkHistory(std::size_t position);
    void Publish(std::vector<Event> events);

    Project::Project m_project;
    Document::Document m_document;
    std::vector<Checks::Finding> m_originalFindings;
    std::vector<Project::ProjectFile> m_staleOriginals;
    std::uint8_t m_shownWorld = 0;
    Selection m_selection;
    StrokeState m_stroke = StrokeState::Inactive;
    mutable std::map<std::uint8_t, Project::WorldTiles> m_tiles;
    std::shared_ptr<Subscription::Listeners> m_listeners;
};
} // namespace Client::Session
