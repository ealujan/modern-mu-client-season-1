#include "Session/EditorSession.h"

#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Core/Expected.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Document/Command.h"
#include "Document/Document.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "Document/ObjectCommands.h"
#include "Document/SpawnCommands.h"
#include "Project/Project.h"
#include "Project/ProjectManifest.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Session/Selection.h"
#include "Session/Subscription.h"
#include "Tools/Brush.h"
#include "Tools/Picking.h"
#include "Tools/Sculpt.h"
#include "editor/support/CopyOrigins.h"
#include "editor/support/WrittenFiles.h"
#include "support/FileBytes.h"
#include "support/TemporaryFolder.h"

#include <glm/ext/vector_float2.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace
{
using Client::Data::Terrain::TerrainObject;
using Client::Document::Command;
using Client::Document::Document;
using Client::Document::DocumentFile;
using Client::Document::DocumentState;
using Client::Document::FileKind;
using Client::Document::SetObject;
using Client::Document::SetSpawn;
using Client::Project::Origins;
using Client::Project::Project;
using Client::ServerData::MonsterSpawn;
using Client::Session::EditorSession;
using Client::Session::Event;
using Client::Session::EventKind;
using Client::Session::Problem;
using Client::Session::Selection;
using Client::Tests::CopyOrigins;
using Client::Tests::ReadFileBytes;
using Client::Tests::TemporaryFolder;
using Client::Tests::WrittenFiles;
using Client::Tools::PickedObject;
using Client::Tools::Sculpt;
using Client::Tools::SculptBrush;
using Client::Tools::SculptMode;
using Client::Tools::ToolError;
using Client::Tools::ToolResult;

constexpr std::uint8_t Lorencia = 1;
constexpr std::uint8_t Stadium = 7;
constexpr DocumentFile Objects{FileKind::Objects, Lorencia};
constexpr std::size_t First = 0;

ToolResult ChangeFirstObject(const DocumentState& state, float x)
{
    TerrainObject object = state.worlds.at(Lorencia).objects->objects[First];
    object.position[0] = x;
    return std::unique_ptr<Command>{std::make_unique<SetObject>(Lorencia, First, object)};
}

float FirstX(const EditorSession& session)
{
    return session.State().worlds.at(Lorencia).objects->objects[First].position[0];
}

ToolResult NoChange(const DocumentState&)
{
    return std::unique_ptr<Command>{};
}

class EditorSessionTest : public ::testing::Test
{
protected:
    EditorSession Created()
    {
        return EditorSession::Create(m_folder, m_origins).Value();
    }

    TemporaryFolder m_temporary{"editor-session"};
    Origins m_origins = CopyOrigins(m_temporary.Path() / "originals");
    std::filesystem::path m_folder = m_temporary.Path() / "project";
};

TEST_F(EditorSessionTest, OpenShowsTheLowestWorld)
{
    ASSERT_TRUE(Project::Create(m_folder, m_origins).HasValue());

    const auto session = EditorSession::Open(m_folder);

    ASSERT_TRUE(session.HasValue());
    const std::vector<std::uint8_t> worlds = session.Value().Worlds();
    ASSERT_FALSE(worlds.empty());
    EXPECT_TRUE(std::ranges::is_sorted(worlds));
    EXPECT_EQ(worlds.front(), Lorencia);
    EXPECT_EQ(session.Value().ShownWorld(), Lorencia);
}

TEST_F(EditorSessionTest, ShowWorldClearsTheSelectionAndTellsTheListeners)
{
    EditorSession session = Created();
    session.Select({PickedObject{First}});
    std::vector<EventKind> heard;
    const auto listener = session.Subscribe([&](const Event& event) { heard.push_back(event.kind); });

    session.ShowWorld(Stadium);

    EXPECT_EQ(session.ShownWorld(), Stadium);
    EXPECT_TRUE(session.GetSelection().empty());
    EXPECT_EQ(heard, (std::vector{EventKind::World, EventKind::Selection}));
}

TEST_F(EditorSessionTest, SelectionKeepsOnlyDistinctVisiblePicks)
{
    EditorSession session = Created();

    session.Select({PickedObject{1}, std::monostate{}, PickedObject{1}, PickedObject{0}, PickedObject{100'000}});

    EXPECT_EQ(session.GetSelection(), (Selection{PickedObject{1}, PickedObject{0}}));
}

TEST_F(EditorSessionTest, ApplyIsOneHistoryEntryAndSelectsWhatItSays)
{
    EditorSession session = Created();

    ASSERT_TRUE(session.Apply(ChangeFirstObject(session.State(), 3200.0f), {PickedObject{First}}).HasValue());

    EXPECT_EQ(session.GetDocument().History().size(), 1U);
    EXPECT_EQ(FirstX(session), 3200.0f);
    EXPECT_EQ(session.GetSelection(), Selection{PickedObject{First}});
}

TEST_F(EditorSessionTest, ANullCommandAddsNoEntry)
{
    EditorSession session = Created();
    session.Select({PickedObject{First}});

    ASSERT_TRUE(session.Apply(NoChange(session.State()), {}).HasValue());

    EXPECT_TRUE(session.GetDocument().History().empty());
    EXPECT_EQ(session.GetSelection(), Selection{PickedObject{First}});
}

TEST_F(EditorSessionTest, AStrokeIsOneHistoryEntry)
{
    EditorSession session = Created();

    session.BeginStroke();
    for (const float x : {1500.0f, 2000.0f, 2200.0f})
    {
        ASSERT_TRUE(session.Stroke([x](const DocumentState& state) { return ChangeFirstObject(state, x); }).HasValue());
    }
    session.EndStroke();

    EXPECT_EQ(session.GetDocument().History().size(), 1U);
    EXPECT_EQ(session.GetDocument().Position(), 1U);
    EXPECT_EQ(FirstX(session), 2200.0f);
}

TEST_F(EditorSessionTest, UndoOfAStrokeRestoresTheBytesBeforeIt)
{
    EditorSession session = Created();
    const auto before = WrittenFiles(session.State());
    session.BeginStroke();
    for (const float x : {1500.0f, 2000.0f, 2200.0f})
    {
        ASSERT_TRUE(session.Stroke([x](const DocumentState& state) { return ChangeFirstObject(state, x); }).HasValue());
    }
    session.EndStroke();

    ASSERT_TRUE(session.Undo());

    EXPECT_EQ(WrittenFiles(session.State()), before);
}

TEST_F(EditorSessionTest, EachStrokeRunsOnTheStateBeforeThePress)
{
    EditorSession session = Created();
    Document single = session.GetProject().Load().Value();
    constexpr SculptBrush Brush{SculptMode::Raise, 120.0f, 24.0f, 0};
    const std::array path{glm::vec2{10'000.0f, 10'000.0f}, glm::vec2{10'100.0f, 10'000.0f},
                          glm::vec2{10'200.0f, 10'000.0f}};
    auto expected = Sculpt(single.State().worlds.at(Lorencia), Brush, path);
    ASSERT_TRUE(expected.HasValue());
    ASSERT_TRUE(expected.Value());
    single.Execute(std::move(expected).Value());

    session.BeginStroke();
    for (std::size_t points = 1; points <= path.size(); ++points)
    {
        ASSERT_TRUE(session
                        .Stroke([&](const DocumentState& state)
                                { return Sculpt(state.worlds.at(Lorencia), Brush, std::span(path).first(points)); })
                        .HasValue());
    }
    session.EndStroke();

    EXPECT_EQ(WrittenFiles(session.State()), WrittenFiles(single.State()));
}

TEST_F(EditorSessionTest, AStrokeThatEndsAsANullCommandLeavesNothing)
{
    EditorSession session = Created();
    const auto before = WrittenFiles(session.State());
    session.BeginStroke();
    ASSERT_TRUE(
        session.Stroke([](const DocumentState& state) { return ChangeFirstObject(state, 2200.0f); }).HasValue());
    ASSERT_TRUE(session.Stroke(NoChange).HasValue());

    session.EndStroke();

    EXPECT_TRUE(session.GetDocument().History().empty());
    EXPECT_FALSE(session.Redo());
    EXPECT_EQ(WrittenFiles(session.State()), before);
}

TEST_F(EditorSessionTest, AnEmptyStrokeKeepsTheExistingRedo)
{
    EditorSession session = Created();
    ASSERT_TRUE(session.Apply(ChangeFirstObject(session.State(), 2200.0f), {}).HasValue());
    ASSERT_TRUE(session.Undo());

    session.BeginStroke();
    ASSERT_TRUE(session.Stroke(NoChange).HasValue());
    session.EndStroke();

    ASSERT_TRUE(session.Redo());
    EXPECT_EQ(FirstX(session), 2200.0f);
}

TEST_F(EditorSessionTest, AStrokeErrorLeavesThePreviousCommandUndone)
{
    EditorSession session = Created();
    const auto before = WrittenFiles(session.State());
    session.BeginStroke();
    ASSERT_TRUE(
        session.Stroke([](const DocumentState& state) { return ChangeFirstObject(state, 2200.0f); }).HasValue());

    const auto error = session.Stroke([](const DocumentState&) -> ToolResult
                                      { return Client::Core::Unexpected(ToolError::InvalidBrush); });
    session.EndStroke();

    ASSERT_FALSE(error.HasValue());
    EXPECT_EQ(error.Error(), ToolError::InvalidBrush);
    EXPECT_FALSE(session.Redo());
    EXPECT_EQ(WrittenFiles(session.State()), before);
}

TEST_F(EditorSessionTest, UndoClearsTheSelection)
{
    EditorSession session = Created();
    ASSERT_TRUE(session.Apply(ChangeFirstObject(session.State(), 2200.0f), {PickedObject{First}}).HasValue());

    ASSERT_TRUE(session.Undo());

    EXPECT_TRUE(session.GetSelection().empty());
}

TEST_F(EditorSessionTest, RedoClearsTheSelection)
{
    EditorSession session = Created();
    ASSERT_TRUE(session.Apply(ChangeFirstObject(session.State(), 2200.0f), {}).HasValue());
    ASSERT_TRUE(session.Undo());
    session.Select({PickedObject{First}});

    ASSERT_TRUE(session.Redo());

    EXPECT_TRUE(session.GetSelection().empty());
}

TEST_F(EditorSessionTest, GoToWalksTheHistory)
{
    EditorSession session = Created();
    const float firstX = FirstX(session);
    ASSERT_TRUE(session.Apply(ChangeFirstObject(session.State(), 2200.0f), {}).HasValue());
    ASSERT_TRUE(session.Apply(ChangeFirstObject(session.State(), 3100.0f), {PickedObject{First}}).HasValue());

    session.GoTo(0);
    EXPECT_EQ(FirstX(session), firstX);
    EXPECT_TRUE(session.GetSelection().empty());

    session.GoTo(1);
    EXPECT_EQ(FirstX(session), 2200.0f);

    session.GoTo(20);
    EXPECT_EQ(FirstX(session), 3100.0f);
    EXPECT_EQ(session.GetDocument().Position(), 2U);
}

TEST_F(EditorSessionTest, ListenersHearEveryDocumentChange)
{
    EditorSession session = Created();
    std::vector<std::vector<DocumentFile>> heard;
    const auto listener = session.Subscribe(
        [&](const Event& event)
        {
            if (event.kind == EventKind::Document)
            {
                heard.push_back(event.change.files);
            }
        });

    ASSERT_TRUE(session.Apply(ChangeFirstObject(session.State(), 2200.0f), {}).HasValue());
    ASSERT_TRUE(session.Undo());
    ASSERT_TRUE(session.Redo());

    EXPECT_EQ(heard, (std::vector<std::vector<DocumentFile>>{{Objects}, {Objects}, {Objects}}));
}

TEST_F(EditorSessionTest, SaveClearsUnsavedChanges)
{
    EditorSession session = Created();
    ASSERT_TRUE(session.Apply(ChangeFirstObject(session.State(), 2200.0f), {}).HasValue());
    ASSERT_TRUE(session.HasUnsavedChanges());

    ASSERT_TRUE(session.Save().HasValue());

    EXPECT_FALSE(session.HasUnsavedChanges());
    const EditorSession opened = EditorSession::Open(m_folder).Value();
    EXPECT_EQ(FirstX(opened), 2200.0f);
}

TEST_F(EditorSessionTest, ExportSavesFirst)
{
    EditorSession session = Created();
    ASSERT_TRUE(session.Apply(ChangeFirstObject(session.State(), 2200.0f), {}).HasValue());
    const auto out = m_temporary.Path() / "out";

    ASSERT_TRUE(session.Export(out).HasValue());

    const auto exported = ReadFileBytes(out / "client/world1/EncTerrain1.obj");
    ASSERT_TRUE(exported.has_value());
    EXPECT_EQ(exported, ReadFileBytes(m_folder / "client/world1/EncTerrain1.obj"));
    EXPECT_FALSE(session.HasUnsavedChanges());
}

TEST_F(EditorSessionTest, ProblemsMarkTheOriginals)
{
    const EditorSession session = Created();

    const auto problems = session.Problems();

    ASSERT_FALSE(problems.empty());
    EXPECT_TRUE(std::ranges::all_of(problems, &Problem::original));
}

TEST_F(EditorSessionTest, ANewProblemIsNotOriginal)
{
    EditorSession session = Created();
    MonsterSpawn spawn = session.State().spawns.Sections()[First].spawns[First];
    spawn.type = 999;
    ASSERT_TRUE(
        session.Apply(std::unique_ptr<Command>{std::make_unique<SetSpawn>(First, First, spawn)}, {}).HasValue());

    const auto problems = session.Problems();

    EXPECT_TRUE(std::ranges::any_of(
        problems, [](const Problem& problem)
        { return !problem.original && problem.finding.code == Client::Checks::Codes::SpawnTypeUnknown; }));
}

TEST_F(EditorSessionTest, StaleOriginalsAreFoundAtOpen)
{
    EditorSession session = Created();
    MonsterSpawn spawn = session.State().spawns.Sections()[First].spawns[First];
    ++spawn.x;
    ASSERT_TRUE(
        session.Apply(std::unique_ptr<Command>{std::make_unique<SetSpawn>(First, First, spawn)}, {}).HasValue());
    ASSERT_TRUE(session.Save().HasValue());
    {
        std::ofstream(m_origins.serverData / "MonsterSetBase.txt", std::ios::binary | std::ios::app) << "\r\n";
    }

    const EditorSession opened = EditorSession::Open(m_folder).Value();

    EXPECT_TRUE(session.StaleOriginals().empty());
    ASSERT_EQ(opened.StaleOriginals().size(), 1U);
    EXPECT_EQ(opened.StaleOriginals()[First].relative, "MonsterSetBase.txt");
}
} // namespace
