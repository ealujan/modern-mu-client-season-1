#include "Session/EditorSession.h"

#include "Checks/Finding.h"
#include "Checks/RunChecks.h"
#include "Core/Expected.h"
#include "Document/Document.h"
#include "Document/DocumentFile.h"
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
#include "Tools/Picking.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <utility>
#include <variant>
#include <vector>

namespace Client::Session
{
namespace
{
bool IsInWorld(const Document::DocumentState& state, std::uint8_t world, const Tools::Pick& pick)
{
    if (const auto* object = std::get_if<Tools::PickedObject>(&pick))
    {
        return Locate(state, Checks::ObjectPlace{world, object->index}).has_value();
    }

    const auto here = [world](const std::optional<Location>& location) { return location && location->world == world; };
    if (const auto* spawn = std::get_if<Tools::PickedSpawn>(&pick))
    {
        return here(Locate(state, Checks::SpawnPlace{spawn->section, spawn->index}));
    }
    if (const auto* gate = std::get_if<Tools::PickedGate>(&pick))
    {
        return here(Locate(state, Checks::GatePlace{gate->number, Document::Side::Server})) ||
               here(Locate(state, Checks::GatePlace{gate->number, Document::Side::Client}));
    }
    return false;
}
} // namespace

EditorSession::EditorSession(Project::Project project, Document::Document document,
                             std::vector<Checks::Finding> originalFindings,
                             std::vector<Project::ProjectFile> staleOriginals)
    : m_project(std::move(project)), m_document(std::move(document)), m_originalFindings(std::move(originalFindings)),
      m_staleOriginals(std::move(staleOriginals)), m_listeners(Subscription::MakeListeners())
{
    if (!State().worlds.empty())
    {
        m_shownWorld = State().worlds.begin()->first;
    }
}

Core::Expected<EditorSession, Project::ProjectError> EditorSession::Open(const std::filesystem::path& folder)
{
    return Project::Project::Open(folder).AndThen(Load);
}

Core::Expected<EditorSession, Project::ProjectError> EditorSession::Create(const std::filesystem::path& folder,
                                                                           const Project::Origins& origins)
{
    return Project::Project::Create(folder, origins).AndThen(Load);
}

Core::Expected<EditorSession, Project::ProjectError> EditorSession::Load(Project::Project project)
{
    auto document = project.Load();
    if (!document.HasValue())
    {
        return Core::Unexpected(document.Error());
    }
    const auto originals = project.LoadOriginals();
    if (!originals.HasValue())
    {
        return Core::Unexpected(originals.Error());
    }
    auto stale = project.StaleOriginals();
    if (!stale.HasValue())
    {
        return Core::Unexpected(stale.Error());
    }
    return EditorSession(std::move(project), std::move(document).Value(), Checks::RunChecks(originals.Value().State()),
                         std::move(stale).Value());
}

const Project::Project& EditorSession::GetProject() const
{
    return m_project;
}

const Document::Document& EditorSession::GetDocument() const
{
    return m_document;
}

const Document::DocumentState& EditorSession::State() const
{
    return m_document.State();
}

std::vector<std::uint8_t> EditorSession::Worlds() const
{
    std::vector<std::uint8_t> worlds;
    worlds.reserve(State().worlds.size());
    for (const auto& entry : State().worlds)
    {
        worlds.push_back(entry.first);
    }
    return worlds;
}

std::uint8_t EditorSession::ShownWorld() const
{
    return m_shownWorld;
}

void EditorSession::ShowWorld(std::uint8_t world)
{
    if (m_shownWorld == world || !State().worlds.contains(world))
    {
        return;
    }
    std::vector<Event> events;
    FinishStroke(events);
    m_shownWorld = world;
    events.push_back({EventKind::World});
    UpdateSelection({}, events);
    Publish(std::move(events));
}

const Selection& EditorSession::GetSelection() const
{
    return m_selection;
}

void EditorSession::Select(Selection selection)
{
    std::vector<Event> events;
    UpdateSelection(std::move(selection), events);
    Publish(std::move(events));
}

void EditorSession::UpdateSelection(Selection selection, std::vector<Event>& events)
{
    std::set<Tools::Pick> seen;
    std::erase_if(selection, [this, &seen](const Tools::Pick& pick)
                  { return !IsInWorld(State(), m_shownWorld, pick) || !seen.insert(pick).second; });
    if (m_selection != selection)
    {
        m_selection = std::move(selection);
        events.push_back({EventKind::Selection});
    }
}

Core::Expected<void, Tools::ToolError> EditorSession::Apply(Tools::ToolResult result, Selection after)
{
    if (!result.HasValue())
    {
        return Core::Unexpected(result.Error());
    }
    if (!result.Value())
    {
        return {};
    }

    std::vector<Event> events;
    FinishStroke(events);
    events.push_back({EventKind::Document, m_document.Execute(std::move(result).Value())});
    UpdateSelection(std::move(after), events);
    Publish(std::move(events));
    return {};
}

void EditorSession::BeginStroke()
{
    if (!IsStroking())
    {
        m_stroke = StrokeState::Empty;
    }
}

bool EditorSession::IsStroking() const
{
    return m_stroke != StrokeState::Inactive;
}

Core::Expected<void, Tools::ToolError>
EditorSession::Stroke(const std::function<Tools::ToolResult(const Document::DocumentState&)>& tool)
{
    if (!IsStroking())
    {
        return Core::Unexpected(Tools::ToolError::InvalidValue);
    }

    std::vector<Event> events;
    if (m_stroke == StrokeState::Applied)
    {
        auto change = m_document.Undo();
        events.push_back({EventKind::Document, std::move(*change)});
        m_stroke = StrokeState::Undone;
    }
    auto result = tool(State());
    if (result.HasValue() && result.Value())
    {
        events.push_back({EventKind::Document, m_document.Execute(std::move(result).Value())});
        m_stroke = StrokeState::Applied;
    }
    UpdateSelection(m_selection, events);
    Publish(std::move(events));
    if (!result.HasValue())
    {
        return Core::Unexpected(result.Error());
    }
    return {};
}

void EditorSession::FinishStroke(std::vector<Event>& events)
{
    if (m_stroke == StrokeState::Undone)
    {
        m_document.DropRedo();
        events.push_back({EventKind::Document});
    }
    m_stroke = StrokeState::Inactive;
}

void EditorSession::EndStroke()
{
    std::vector<Event> events;
    FinishStroke(events);
    Publish(std::move(events));
}

bool EditorSession::Undo()
{
    const std::size_t position = m_document.Position();
    return WalkHistory(position > 0 ? position - 1 : 0);
}

bool EditorSession::Redo()
{
    return WalkHistory(m_document.Position() + 1);
}

void EditorSession::GoTo(std::size_t position)
{
    WalkHistory(position);
}

bool EditorSession::WalkHistory(std::size_t target)
{
    std::vector<Event> events;
    FinishStroke(events);
    const std::size_t start = m_document.Position();
    while (m_document.Position() != target)
    {
        auto change = m_document.Position() > target ? m_document.Undo() : m_document.Redo();
        if (!change)
        {
            break;
        }
        events.push_back({EventKind::Document, std::move(*change)});
    }

    const bool moved = m_document.Position() != start;
    if (moved)
    {
        UpdateSelection({}, events);
    }
    Publish(std::move(events));
    return moved;
}

bool EditorSession::HasUnsavedChanges() const
{
    return !m_document.Changed().empty();
}

Core::Expected<void, Project::ProjectError> EditorSession::Save()
{
    std::vector<Event> events;
    FinishStroke(events);
    auto saved = m_project.Save(m_document);
    if (saved.HasValue())
    {
        events.push_back({EventKind::Saved});
    }
    Publish(std::move(events));
    return saved;
}

Core::Expected<Project::ExportResult, Project::ProjectError> EditorSession::Export(const std::filesystem::path& out)
{
    std::vector<Event> events;
    FinishStroke(events);
    const auto saved = m_project.Save(m_document);
    if (!saved.HasValue())
    {
        Publish(std::move(events));
        return Core::Unexpected(saved.Error());
    }
    auto exported = Project::Export(m_project, out, false);
    events.push_back({EventKind::Saved});
    Publish(std::move(events));
    return exported;
}

const std::vector<Project::ProjectFile>& EditorSession::StaleOriginals() const
{
    return m_staleOriginals;
}

std::vector<Problem> EditorSession::Problems() const
{
    std::vector<Checks::Finding> current = Checks::RunChecks(State());
    const std::vector<bool> isNew = Checks::NewMarks(current, m_originalFindings);
    std::vector<Problem> problems;
    problems.reserve(current.size());
    for (std::size_t index = 0; index < current.size(); ++index)
    {
        auto where = Locate(State(), current[index].place);
        problems.push_back({std::move(current[index]), !isNew[index], std::move(where)});
    }
    return problems;
}

const Project::WorldTiles& EditorSession::Tiles(std::uint8_t world) const
{
    const auto [entry, inserted] = m_tiles.try_emplace(world);
    if (inserted)
    {
        auto tiles = Project::ReadWorldTiles(m_project.GetOrigins(), world);
        if (tiles.HasValue())
        {
            entry->second = std::move(tiles).Value();
        }
    }
    return entry->second;
}

Subscription EditorSession::Subscribe(std::function<void(const Event&)> listener)
{
    return Subscription::Connect(m_listeners, std::move(listener));
}

void EditorSession::Publish(std::vector<Event> events)
{
    if (!events.empty())
    {
        Subscription::Notify(m_listeners, std::move(events));
    }
}
} // namespace Client::Session
