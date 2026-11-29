#include "Session/ToolInput.h"

#include "Data/Terrain/TerrainAttributesFile.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeightsFile.h"
#include "Data/Terrain/TerrainMappingFile.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Data/Terrain/TerrainObjectsFile.h"
#include "Document/Command.h"
#include "Document/Document.h"
#include "Document/DocumentState.h"
#include "Document/GateCommands.h"
#include "Document/ObjectCommands.h"
#include "Project/ProjectManifest.h"
#include "ServerData/GateFile.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Session/EditorSession.h"
#include "Session/Selection.h"
#include "Session/ToolSettings.h"
#include "Tools/Brush.h"
#include "Tools/Picking.h"
#include "Tools/Sculpt.h"
#include "editor/support/CopyOrigins.h"
#include "support/GoldenDir.h"
#include "support/ServerDataDir.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <map>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace
{
using Client::Data::Terrain::CellIndex;
using Client::Data::Terrain::TerrainObject;
using Client::Data::Terrain::TerrainObjectsFile;
using Client::Data::Terrain::WriteTerrainObjectsFile;
using Client::Document::Command;
using Client::Document::GateOf;
using Client::Document::GateSides;
using Client::Document::InsertObject;
using Client::Document::World;
using Client::Project::Origins;
using Client::ServerData::MonsterSpawn;
using Client::ServerData::ServerGate;
using Client::Session::EditorSession;
using Client::Session::Modifiers;
using Client::Session::Preview;
using Client::Session::Selection;
using Client::Session::ToolInput;
using Client::Session::ToolKind;
using Client::Session::ToolSettings;
using Client::Tests::CopyOrigins;
using Client::Tests::RepoDataDir;
using Client::Tests::RepoServerDataDir;
using Client::Tests::TemporaryFolder;
using Client::Tools::PickedGate;
using Client::Tools::PickedObject;
using Client::Tools::PickedSpawn;
using Client::Tools::Sculpt;
using Client::Tools::SculptMode;
using Client::Tools::ToolError;

const glm::vec2 First{1050.0f, 1050.0f};
const glm::vec2 Second{1350.0f, 1450.0f};
const glm::vec2 Vertex{1000.0f, 1000.0f};

void CopyBloodCastle(const Origins& origins)
{
    const std::filesystem::path world = "world12";
    const std::filesystem::path source = RepoDataDir() / world;
    const std::filesystem::path target = origins.clientData / world;
    std::filesystem::create_directories(target);
    for (const std::string_view name : std::array<std::string_view, 4>{"EncTerrain12.map", "EncTerrain12.att",
                                                                       "EncTerrain12.obj", "TerrainHeight.OZB"})
    {
        std::filesystem::copy_file(source / name, target / name);
    }
    const std::filesystem::path serverFile = "Terrain12.att";
    std::filesystem::copy_file(RepoServerDataDir() / serverFile, origins.serverData / serverFile);
}

void ClearLorenciaPicks(const Origins& origins)
{
    const TerrainObjectsFile empty{.world = 1, .objects = {}, .tail = {}};
    auto objects = WriteTerrainObjectsFile(empty);
    ASSERT_TRUE(objects.HasValue());
    const std::vector<std::byte>& bytes = objects.Value();
    const auto size = static_cast<std::streamsize>(bytes.size());
    std::ofstream objectFile(origins.clientData / "world1/EncTerrain1.obj", std::ios::binary);
    ASSERT_TRUE(objectFile.write(reinterpret_cast<const char*>(bytes.data()), size));
    std::ofstream spawns(origins.serverData / "MonsterSetBase.txt", std::ios::binary);
    ASSERT_TRUE(spawns << "0\nend\n1\nend\n2\nend\n3\nend\n4\nend\n");
}

class ToolInputTest : public testing::Test
{
protected:
    void SetUp() override
    {
        const Origins origins = CopyOrigins(m_folder.Path());
        CopyBloodCastle(origins);
        ASSERT_NO_FATAL_FAILURE(ClearLorenciaPicks(origins));
        auto session = EditorSession::Create(m_folder.Path() / "project", origins);
        ASSERT_TRUE(session.HasValue());
        m_session.emplace(std::move(session).Value());
        m_input.emplace(*m_session);
    }

    [[nodiscard]] const World& Shown() const
    {
        return m_session->State().worlds.at(m_session->ShownWorld());
    }

    [[nodiscard]] const std::vector<TerrainObject>& Objects() const
    {
        return Shown().objects->objects;
    }

    [[nodiscard]] const std::vector<MonsterSpawn>& Spawns(std::size_t section) const
    {
        return m_session->State().spawns.Sections().at(section).spawns;
    }

    [[nodiscard]] std::size_t HistoryPosition() const
    {
        return m_session->GetDocument().Position();
    }

    std::size_t AddObject(glm::vec2 point)
    {
        const std::size_t index = Objects().size();
        const TerrainObject object{.type = 7, .position = {point.x, point.y, 200.0f}, .angle = {}, .scale = 1.0f};
        std::unique_ptr<Command> command = std::make_unique<InsertObject>(Shown().number, index, object);
        EXPECT_TRUE(m_session->Apply(std::move(command), {}).HasValue());
        return index;
    }

    void SetPeak(std::uint8_t height)
    {
        const std::array path{Vertex};
        ASSERT_TRUE(m_session->Apply(Sculpt(Shown(), {SculptMode::Set, 50.0f, 1.0f, height}, path), {}).HasValue());
    }

    void Click(glm::vec2 point, Modifiers modifiers = {})
    {
        ASSERT_TRUE(m_input->Press(point, modifiers).HasValue());
        ASSERT_TRUE(m_input->Release(point, modifiers).HasValue());
    }

    void Drag(glm::vec2 start, glm::vec2 end)
    {
        ASSERT_TRUE(m_input->Press(start, {}).HasValue());
        ASSERT_TRUE(m_input->Move(end, {}).HasValue());
        ASSERT_TRUE(m_input->Release(end, {}).HasValue());
    }

    TemporaryFolder m_folder{"tool-input"};
    std::optional<EditorSession> m_session;
    std::optional<ToolInput> m_input;
};

TEST_F(ToolInputTest, SculptDragIsOneStroke)
{
    SetPeak(100);
    const std::size_t before = HistoryPosition();
    m_input->SetTool(ToolKind::Sculpt);
    ToolSettings settings = m_input->Settings();
    settings.sculpt = {SculptMode::Raise, 50.0f, 10.0f, 0};
    m_input->SetSettings(settings);

    ASSERT_TRUE(m_input->Press(Vertex, {}).HasValue());
    EXPECT_EQ(Shown().heights->heights[CellIndex(10, 10)], 110);
    ASSERT_TRUE(m_input->Move({1200.0f, 1000.0f}, {}).HasValue());
    ASSERT_TRUE(m_input->Release({1400.0f, 1000.0f}, {}).HasValue());

    EXPECT_EQ(HistoryPosition(), before + 1);
    EXPECT_EQ(Shown().heights->heights[CellIndex(10, 10)], 110);
    ASSERT_TRUE(m_session->Undo());
    EXPECT_EQ(Shown().heights->heights[CellIndex(10, 10)], 100);
}

TEST_F(ToolInputTest, ShiftLowers)
{
    SetPeak(100);
    m_input->SetTool(ToolKind::Sculpt);
    ToolSettings settings = m_input->Settings();
    settings.sculpt.strength = 10.0f;
    m_input->SetSettings(settings);

    ASSERT_TRUE(m_input->Press(Vertex, {.shift = true}).HasValue());
    ASSERT_TRUE(m_input->Release({1300.0f, 1000.0f}, {}).HasValue());

    EXPECT_EQ(Shown().heights->heights[CellIndex(10, 10)], 90);
}

TEST_F(ToolInputTest, CtrlSmooths)
{
    SetPeak(255);
    m_input->SetTool(ToolKind::Sculpt);

    Click(Vertex, {.ctrl = true});

    EXPECT_LT(Shown().heights->heights[CellIndex(10, 10)], 255);
}

TEST_F(ToolInputTest, PaintTilesPaintsTheChosenTile)
{
    m_input->SetTool(ToolKind::PaintTiles);
    ToolSettings settings = m_input->Settings();
    settings.tiles.tile = 9;
    m_input->SetSettings(settings);

    Click(First);

    EXPECT_EQ(Shown().mapping->layer1[CellIndex(10, 10)], 9);
}

TEST_F(ToolInputTest, ShiftClearsTheAttributeBits)
{
    m_input->SetTool(ToolKind::PaintAttributes);
    Click(First);
    ASSERT_NE(Shown().attributes->cells[CellIndex(10, 10)] & 0x04, 0);

    Click(First, {.shift = true});

    EXPECT_EQ(Shown().attributes->cells[CellIndex(10, 10)] & 0x04, 0);
}

TEST_F(ToolInputTest, SelectPicksTheNearest)
{
    AddObject(First);
    const std::size_t nearer = AddObject({1080.0f, 1050.0f});

    ASSERT_TRUE(m_input->Press({1075.0f, 1050.0f}, {}).HasValue());

    EXPECT_EQ(m_session->GetSelection(), Selection{PickedObject{nearer}});
}

TEST_F(ToolInputTest, CtrlAddsToTheSelection)
{
    const std::size_t first = AddObject(First);
    const std::size_t second = AddObject(Second);

    Click(First);
    Click(Second, {.ctrl = true});
    Click(Second, {.ctrl = true});

    EXPECT_EQ(m_session->GetSelection(), (Selection{PickedObject{first}, PickedObject{second}}));
}

TEST_F(ToolInputTest, DragMovesTheSelectedObjects)
{
    const std::size_t first = AddObject(First);
    const std::size_t second = AddObject(Second);
    Click(First);
    Click(Second, {.ctrl = true});
    const std::size_t before = HistoryPosition();

    ASSERT_TRUE(m_input->Press(First, {}).HasValue());
    ASSERT_TRUE(m_input->Move({1175.0f, 1275.0f}, {}).HasValue());
    EXPECT_EQ(Objects()[first].position[0], 1050.0f);
    ASSERT_TRUE(m_input->Release({1175.0f, 1275.0f}, {}).HasValue());

    EXPECT_EQ(HistoryPosition(), before + 1);
    EXPECT_EQ(Objects()[first].position[0], 1175.0f);
    EXPECT_EQ(Objects()[second].position[1], 1675.0f);
    EXPECT_EQ(m_session->GetSelection(), (Selection{PickedObject{first}, PickedObject{second}}));
}

TEST_F(ToolInputTest, DragMovesASelectedSpawnByCells)
{
    m_input->SetTool(ToolKind::Spawns);
    ToolSettings settings = m_input->Settings();
    settings.spawn.section = 0;
    m_input->SetSettings(settings);
    Click(First);
    m_input->SetTool(ToolKind::Select);

    Drag(First, {1201.0f, 1301.0f});

    EXPECT_EQ(Spawns(0).back().x, 12);
    EXPECT_EQ(Spawns(0).back().y, 13);
}

TEST_F(ToolInputTest, ARectangleSelectsObjects)
{
    const std::size_t first = AddObject(First);
    const std::size_t second = AddObject(Second);

    Drag({750.0f, 750.0f}, {1450.0f, 1550.0f});

    EXPECT_EQ(m_session->GetSelection(), (Selection{PickedObject{first}, PickedObject{second}}));
}

TEST_F(ToolInputTest, ObjectsToolPlacesAndSelects)
{
    const std::size_t index = Objects().size();
    m_input->SetTool(ToolKind::Objects);
    ToolSettings settings = m_input->Settings();
    settings.objectType = 7;
    settings.snap.grid = 100.0f;
    m_input->SetSettings(settings);

    Click({1040.0f, 1160.0f});

    ASSERT_EQ(Objects().size(), index + 1);
    EXPECT_EQ(Objects().back().type, 7);
    EXPECT_EQ(Objects().back().position[0], 1000.0f);
    EXPECT_EQ(Objects().back().position[1], 1200.0f);
    EXPECT_EQ(m_session->GetSelection(), Selection{PickedObject{index}});
}

TEST_F(ToolInputTest, DropModelPlacesThatType)
{
    ASSERT_TRUE(m_input->DropModel(11, First).HasValue());

    EXPECT_EQ(Objects().back().type, 11);
    EXPECT_EQ(m_input->Tool(), ToolKind::Select);
}

TEST_F(ToolInputTest, AnAreaSpawnByDrag)
{
    m_input->SetTool(ToolKind::Spawns);
    ToolSettings settings = m_input->Settings();
    settings.spawn.count = 4;
    m_input->SetSettings(settings);
    const std::size_t index = Spawns(1).size();

    Drag(Second, First);

    ASSERT_EQ(Spawns(1).size(), index + 1);
    EXPECT_EQ(Spawns(1).back(), (MonsterSpawn{.map = 0, .x = 10, .y = 10, .x2 = 13, .y2 = 14, .count = 4}));
    EXPECT_EQ(m_session->GetSelection(), (Selection{PickedSpawn{1, index}}));
}

TEST_F(ToolInputTest, AFixedSpawnByClick)
{
    m_input->SetTool(ToolKind::Spawns);
    ToolSettings settings = m_input->Settings();
    settings.spawn = {.section = 0, .map = 0, .type = 229, .count = 4, .distance = 3, .direction = 2};
    m_input->SetSettings(settings);

    Click(First);

    EXPECT_EQ(Spawns(0).back(), (MonsterSpawn{.type = 229, .distance = 3, .x = 10, .y = 10, .direction = 2}));
}

TEST_F(ToolInputTest, SpawnsOnBloodCastleUseTheChosenMap)
{
    m_session->ShowWorld(12);
    ASSERT_EQ(m_session->ShownWorld(), 12);
    m_input->SetTool(ToolKind::Spawns);
    ToolSettings settings = m_input->Settings();
    settings.spawn.section = 0;
    m_input->SetSettings(settings);
    Click(First);
    ASSERT_EQ(Spawns(0).back().map, 11);

    settings.spawn.map = 13;
    m_input->SetSettings(settings);
    Click(Second);

    EXPECT_EQ(Spawns(0).back().map, 13);
}

TEST_F(ToolInputTest, DropMonsterUsesTheSpawnSettings)
{
    ToolSettings settings = m_input->Settings();
    settings.spawn.count = 5;
    settings.spawn.distance = 3;
    settings.spawn.direction = 2;
    m_input->SetSettings(settings);

    ASSERT_TRUE(m_input->DropMonster(229, First).HasValue());

    EXPECT_EQ(
        Spawns(1).back(),
        (MonsterSpawn{.type = 229, .distance = 3, .x = 10, .y = 10, .x2 = 10, .y2 = 10, .direction = 2, .count = 5}));
}

TEST_F(ToolInputTest, AGateByDragTakesTheFreeNumber)
{
    int expected = 1;
    for (; expected < 256; ++expected)
    {
        const GateSides sides = GateOf(m_session->State(), expected);
        if (!sides.client && !sides.server)
        {
            break;
        }
    }
    ASSERT_LT(expected, 256);
    m_input->SetTool(ToolKind::Gates);

    Drag(Second, First);

    const GateSides placed = GateOf(m_session->State(), expected);
    ASSERT_TRUE(placed.server);
    ASSERT_TRUE(placed.client);
    EXPECT_EQ(*placed.server, (ServerGate{.number = expected, .flag = 2, .x1 = 10, .y1 = 10, .x2 = 13, .y2 = 14}));
    EXPECT_EQ(m_session->GetSelection(), Selection{PickedGate{expected}});
}

TEST_F(ToolInputTest, AnEntranceGetsItsTarget)
{
    m_input->SetTool(ToolKind::Gates);
    ToolSettings settings = m_input->Settings();
    settings.gate = {.flag = 1, .target = 2, .direction = 3, .level = 20};
    m_input->SetSettings(settings);

    Drag(First, Second);

    ASSERT_EQ(m_session->GetSelection().size(), 1U);
    const auto* gate = std::get_if<PickedGate>(&m_session->GetSelection().front());
    ASSERT_NE(gate, nullptr);
    const GateSides placed = GateOf(m_session->State(), gate->number);
    ASSERT_TRUE(placed.server);
    EXPECT_EQ(placed.server->flag, 1);
    EXPECT_EQ(placed.server->target, 2);
    EXPECT_EQ(placed.server->direction, 3);
    EXPECT_EQ(placed.server->level, 20);
}

TEST_F(ToolInputTest, DeleteSelectionDeletesEachKind)
{
    const std::size_t object = AddObject(First);
    const std::size_t firstSpawn = Spawns(1).size();
    ASSERT_TRUE(m_input->DropMonster(10, First).HasValue());
    ASSERT_TRUE(m_input->DropMonster(11, Second).HasValue());
    m_input->SetTool(ToolKind::Gates);
    Drag(First, Second);
    ASSERT_EQ(m_session->GetSelection().size(), 1U);
    const auto* picked = std::get_if<PickedGate>(&m_session->GetSelection().front());
    ASSERT_NE(picked, nullptr);
    const PickedGate gate = *picked;
    m_session->Select({PickedObject{object}, PickedSpawn{1, firstSpawn}, PickedSpawn{1, firstSpawn + 1}, gate});
    const std::size_t before = HistoryPosition();

    ASSERT_TRUE(m_input->DeleteSelection().HasValue());

    EXPECT_EQ(Objects().size(), object);
    EXPECT_EQ(Spawns(1).size(), firstSpawn);
    EXPECT_EQ(GateOf(m_session->State(), gate.number), GateSides{});
    EXPECT_TRUE(m_session->GetSelection().empty());
    EXPECT_EQ(HistoryPosition(), before + 1);
    ASSERT_TRUE(m_session->Undo());
    EXPECT_EQ(Spawns(1)[firstSpawn].type, 10);
    EXPECT_EQ(Spawns(1)[firstSpawn + 1].type, 11);
}

TEST_F(ToolInputTest, DuplicateSelectsTheCopies)
{
    const std::size_t first = AddObject(First);
    const std::size_t second = AddObject(Second);
    m_session->Select({PickedObject{first}, PickedObject{second}});
    const std::size_t copies = Objects().size();
    const std::size_t before = HistoryPosition();

    ASSERT_TRUE(m_input->DuplicateSelection().HasValue());

    ASSERT_EQ(Objects().size(), copies + 2);
    EXPECT_EQ(Objects()[copies].position[0], 1150.0f);
    EXPECT_EQ(Objects()[copies].position[1], 1150.0f);
    EXPECT_EQ(Objects()[copies + 1].position[0], 1450.0f);
    EXPECT_EQ(Objects()[copies + 1].position[1], 1550.0f);
    EXPECT_EQ(m_session->GetSelection(), (Selection{PickedObject{copies}, PickedObject{copies + 1}}));
    EXPECT_EQ(HistoryPosition(), before + 1);
}

TEST_F(ToolInputTest, PreviewOfABrushIsItsCircle)
{
    m_input->SetTool(ToolKind::PaintTiles);
    ToolSettings settings = m_input->Settings();
    settings.tiles.radius = 125.0f;
    m_input->SetSettings(settings);

    const Preview preview = m_input->PreviewAt(First);

    EXPECT_EQ(preview.kind, Preview::Kind::Brush);
    EXPECT_EQ(preview.a, First);
    EXPECT_EQ(preview.radius, 125.0f);
}

TEST_F(ToolInputTest, PreviewOfADragIsItsRectangle)
{
    m_input->SetTool(ToolKind::Gates);
    ASSERT_TRUE(m_input->Press(First, {}).HasValue());

    const Preview preview = m_input->PreviewAt(Second);

    EXPECT_EQ(preview.kind, Preview::Kind::Rectangle);
    EXPECT_EQ(preview.a, First);
    EXPECT_EQ(preview.b, Second);
}

TEST_F(ToolInputTest, EachToolHasItsHint)
{
    constexpr std::array hints{
        std::pair{ToolKind::Select, std::string_view("Click to select; Ctrl adds; drag to move")},
        std::pair{ToolKind::Sculpt, std::string_view("Drag to raise; Shift lowers; Ctrl smooths")},
        std::pair{ToolKind::PaintTiles, std::string_view("Drag to paint the chosen tile")},
        std::pair{ToolKind::PaintAttributes, std::string_view("Drag to paint the bits; Shift clears them")},
        std::pair{ToolKind::Objects, std::string_view("Click to place the chosen model")},
        std::pair{ToolKind::Spawns, std::string_view("Click or drag to place the chosen monster")},
        std::pair{ToolKind::Gates, std::string_view("Drag to draw a gate")},
    };
    for (const auto& [tool, hint] : hints)
    {
        m_input->SetTool(tool);
        EXPECT_EQ(m_input->Hint(), hint);
        EXPECT_EQ(Client::Session::ToolHint(tool), hint);
    }
}

TEST_F(ToolInputTest, ReenteringTheGridKeepsOneStroke)
{
    m_input->SetTool(ToolKind::PaintTiles);
    ToolSettings settings = m_input->Settings();
    settings.tiles = {.tile = 9, .radius = 50.0f};
    m_input->SetSettings(settings);

    ASSERT_TRUE(m_input->Press(First, {}).HasValue());
    const auto outside = m_input->Move({-1.0f, 0.0f}, {});
    ASSERT_FALSE(outside.HasValue());
    EXPECT_EQ(outside.Error(), ToolError::OutsideTheGrid);
    ASSERT_TRUE(m_input->Move(Second, {}).HasValue());
    ASSERT_TRUE(m_input->Release(Second, {}).HasValue());

    EXPECT_EQ(HistoryPosition(), 1U);
    EXPECT_EQ(Shown().mapping->layer1[CellIndex(10, 10)], 9);
    EXPECT_EQ(Shown().mapping->layer1[CellIndex(13, 14)], 9);
}

TEST_F(ToolInputTest, ReleasingOutsideFinishesTheStroke)
{
    m_input->SetTool(ToolKind::PaintTiles);
    ToolSettings settings = m_input->Settings();
    settings.tiles.tile = 9;
    m_input->SetSettings(settings);

    ASSERT_TRUE(m_input->Press(First, {}).HasValue());
    const std::uint8_t untouched = Shown().mapping->layer1[CellIndex(13, 14)];
    const auto outside = m_input->Release({-1.0f, 0.0f}, {});
    ASSERT_FALSE(outside.HasValue());
    EXPECT_EQ(outside.Error(), ToolError::OutsideTheGrid);
    ASSERT_TRUE(m_input->Move(Second, {}).HasValue());

    EXPECT_EQ(HistoryPosition(), 1U);
    EXPECT_EQ(Shown().mapping->layer1[CellIndex(10, 10)], 9);
    EXPECT_EQ(Shown().mapping->layer1[CellIndex(13, 14)], untouched);
}

TEST_F(ToolInputTest, ANoOpStrokePreservesRedo)
{
    const std::uint8_t before = Shown().heights->heights[CellIndex(10, 10)];
    SetPeak(before == 100 ? 101 : 100);
    ASSERT_TRUE(m_session->Undo());
    m_input->SetTool(ToolKind::Sculpt);
    ToolSettings settings = m_input->Settings();
    settings.sculpt.strength = 0.0f;
    m_input->SetSettings(settings);

    Click(Vertex);

    EXPECT_EQ(HistoryPosition(), 0U);
    EXPECT_TRUE(m_session->Redo());
}

TEST_F(ToolInputTest, SwitchingToolsFinishesTheStroke)
{
    m_input->SetTool(ToolKind::PaintTiles);
    ToolSettings settings = m_input->Settings();
    settings.tiles.tile = 9;
    m_input->SetSettings(settings);
    ASSERT_TRUE(m_input->Press(First, {}).HasValue());

    m_input->SetTool(ToolKind::Gates);
    EXPECT_EQ(m_input->PreviewAt(Second).kind, Preview::Kind::None);
    ASSERT_TRUE(m_input->Release(Second, {}).HasValue());

    EXPECT_EQ(HistoryPosition(), 1U);
    EXPECT_EQ(Shown().mapping->layer1[CellIndex(10, 10)], 9);
}

TEST_F(ToolInputTest, SwitchingWorldsCancelsTheGateDrag)
{
    m_input->SetTool(ToolKind::Gates);
    ASSERT_TRUE(m_input->Press(First, {}).HasValue());

    m_session->ShowWorld(12);
    ASSERT_TRUE(m_input->Release(Second, {}).HasValue());

    EXPECT_EQ(HistoryPosition(), 0U);
    EXPECT_TRUE(m_session->GetSelection().empty());
}

TEST_F(ToolInputTest, ChangingSpawnSectionsEndsTheAreaDrag)
{
    m_input->SetTool(ToolKind::Spawns);
    const std::size_t fixed = Spawns(0).size();
    const std::size_t area = Spawns(1).size();
    ASSERT_TRUE(m_input->Press(First, {}).HasValue());
    EXPECT_EQ(m_input->PreviewAt(Second).kind, Preview::Kind::Rectangle);

    ToolSettings settings = m_input->Settings();
    settings.spawn.section = 0;
    m_input->SetSettings(settings);
    ASSERT_TRUE(m_input->Release(Second, {}).HasValue());

    EXPECT_EQ(Spawns(0).size(), fixed);
    EXPECT_EQ(Spawns(1).size(), area);
    ASSERT_TRUE(m_input->Press(Second, {}).HasValue());
    EXPECT_EQ(m_input->PreviewAt(Second).kind, Preview::Kind::None);
    ASSERT_TRUE(m_input->Release(Second, {}).HasValue());
    EXPECT_EQ(Spawns(0).size(), fixed + 1);
}

TEST_F(ToolInputTest, AFailedMixedDragMovesNothing)
{
    const std::size_t object = AddObject(First);
    m_input->SetTool(ToolKind::Spawns);
    const glm::vec2 firstCorner{25050.0f, 25050.0f};
    Drag(firstCorner, {25550.0f, 25550.0f});
    ASSERT_EQ(m_session->GetSelection().size(), 1U);
    const auto* picked = std::get_if<PickedSpawn>(&m_session->GetSelection().front());
    ASSERT_NE(picked, nullptr);
    const PickedSpawn spawn = *picked;
    m_session->Select({PickedObject{object}, spawn});
    m_input->SetTool(ToolKind::Select);
    const std::size_t before = HistoryPosition();

    ASSERT_TRUE(m_input->Press(firstCorner, {}).HasValue());
    const auto result = m_input->Release({25250.0f, 25050.0f}, {});

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::OutsideTheGrid);
    EXPECT_EQ(HistoryPosition(), before);
    EXPECT_EQ(Objects()[object].position[0], First.x);
    EXPECT_EQ(Spawns(spawn.section)[spawn.index].x, 250);
}

TEST_F(ToolInputTest, APlainClickKeepsOnlyTheClickedObject)
{
    const std::size_t first = AddObject(First);
    const std::size_t second = AddObject(Second);
    m_session->Select({PickedObject{first}, PickedObject{second}});

    ASSERT_TRUE(m_input->Press(First, {}).HasValue());
    EXPECT_EQ(m_session->GetSelection().size(), 2U);
    ASSERT_TRUE(m_input->Release(First, {}).HasValue());

    EXPECT_EQ(m_session->GetSelection(), Selection{PickedObject{first}});
}

TEST_F(ToolInputTest, ADragThatWouldMoveAnObjectOffGridMovesNone)
{
    const std::size_t first = AddObject(First);
    const std::size_t edge = AddObject({25550.0f, 1050.0f});
    m_session->Select({PickedObject{first}, PickedObject{edge}});
    const std::size_t before = HistoryPosition();

    ASSERT_TRUE(m_input->Press(First, {}).HasValue());
    const auto result = m_input->Release({1150.0f, 1050.0f}, {});

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::OutsideTheGrid);
    EXPECT_EQ(HistoryPosition(), before);
    EXPECT_EQ(Objects()[first].position[0], 1050.0f);
    EXPECT_EQ(Objects()[edge].position[0], 25550.0f);
}

TEST_F(ToolInputTest, SnappingCannotMoveAnObjectOffGrid)
{
    const glm::vec2 at{25455.0f, 1000.0f};
    const std::size_t edge = AddObject(at);
    ToolSettings settings = m_input->Settings();
    settings.snap = {.ground = false, .grid = 100.0f};
    m_input->SetSettings(settings);

    ASSERT_TRUE(m_input->Press(at, {}).HasValue());
    const auto result = m_input->Release({25555.0f, 1000.0f}, {});

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::OutsideTheGrid);
    EXPECT_EQ(Objects()[edge].position[0], at.x);
}

TEST_F(ToolInputTest, ADragThatSnapsBackToTheOriginPreservesRedo)
{
    const std::size_t object = AddObject(Vertex);
    AddObject(Second);
    ASSERT_TRUE(m_session->Undo());
    ToolSettings settings = m_input->Settings();
    settings.snap = {.ground = false, .grid = 100.0f};
    m_input->SetSettings(settings);

    Drag(Vertex, {1010.0f, 1000.0f});

    EXPECT_EQ(Objects()[object].position[0], 1000.0f);
    EXPECT_EQ(HistoryPosition(), 1U);
    EXPECT_TRUE(m_session->Redo());
}

TEST_F(ToolInputTest, DuplicatingOffGridMakesNoCopies)
{
    const std::size_t first = AddObject(First);
    const std::size_t edge = AddObject({25550.0f, 1050.0f});
    m_session->Select({PickedObject{first}, PickedObject{edge}});
    const std::size_t before = HistoryPosition();

    const auto result = m_input->DuplicateSelection();

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::OutsideTheGrid);
    EXPECT_EQ(Objects().size(), 2U);
    EXPECT_EQ(HistoryPosition(), before);
    EXPECT_EQ(m_session->GetSelection(), (Selection{PickedObject{first}, PickedObject{edge}}));
}

TEST_F(ToolInputTest, SwitchingWorldsRestoresTheDefaultSpawnMap)
{
    m_session->ShowWorld(12);
    m_input->SetTool(ToolKind::Spawns);
    ToolSettings settings = m_input->Settings();
    settings.spawn.map = 13;
    m_input->SetSettings(settings);
    Click(First);
    ASSERT_EQ(Spawns(1).back().map, 13);

    m_session->ShowWorld(1);
    Click(Second);

    EXPECT_EQ(Spawns(1).back().map, 0);
}
} // namespace
