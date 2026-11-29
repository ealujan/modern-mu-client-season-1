#include "Cli/PatchApply.h"

#include "Cli/ErrorCode.h"
#include "Core/Expected.h"
#include "Document/Document.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "Document/GateCommands.h"
#include "Document/LoadDocument.h"
#include "ServerData/GateFile.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Tables/GateRecord.h"
#include "editor/support/SmallInstall.h"

#include <nlohmann/json_fwd.hpp>

#include <gtest/gtest.h>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using Client::Cli::ApplyPatch;
using Client::Cli::ErrorCode;
using Client::Cli::PatchChange;
using Client::Cli::PatchError;
using Client::Document::Document;
using Client::Document::DocumentFile;
using Client::Document::DocumentState;
using Client::Document::FileKind;
using Client::Document::GateOf;
using Client::Document::GateSides;
using Client::ServerData::MonsterSpawn;
using Client::ServerData::ServerGate;
using Client::Tables::GateRecord;
using Client::Tests::SmallInstall;
using nlohmann::json;

using Applied = Client::Core::Expected<std::vector<PatchChange>, PatchError>;

Applied Apply(Document& document, std::string_view patch)
{
    return ApplyPatch(document, json::parse(patch));
}

std::map<DocumentFile, std::vector<std::byte>> EveryFile(const DocumentState& state)
{
    std::map<DocumentFile, std::vector<std::byte>> files;
    for (const DocumentFile file : Client::Document::PresentFiles(state))
    {
        files[file] = Client::Document::WriteDocumentFile(state, file).Value();
    }
    return files;
}

std::string Text(const DocumentState& state, DocumentFile file)
{
    const std::vector<std::byte> bytes = Client::Document::WriteDocumentFile(state, file).Value();
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

bool Refused(const Applied& applied, ErrorCode code, std::string_view pointer)
{
    if (applied.HasValue())
    {
        ADD_FAILURE() << "applied";
        return false;
    }
    EXPECT_EQ(applied.Error().code, code) << applied.Error().message;
    EXPECT_EQ(applied.Error().pointer, pointer) << applied.Error().message;
    return applied.Error().code == code && applied.Error().pointer == pointer;
}

constexpr DocumentFile SpawnsFile{FileKind::Spawns, 0};

TEST(PatchApplyTest, ReplacesAnObjectsField)
{
    Document document(SmallInstall());

    const Applied applied = Apply(document, R"([{"op": "replace", "path": "/worlds/1/objects/1/type", "value": 7}])");

    ASSERT_TRUE(applied.HasValue()) << applied.Error().message;
    EXPECT_EQ(document.State().worlds.at(1).objects->objects[1].type, 7);
    ASSERT_EQ(applied.Value().size(), 1U);
    EXPECT_EQ(applied.Value()[0].op, "replace");
    EXPECT_EQ(applied.Value()[0].pointer, "/worlds/1/objects/1/type");
    EXPECT_EQ(applied.Value()[0].before, 5);
    EXPECT_EQ(applied.Value()[0].after, 7);
}

TEST(PatchApplyTest, AddsAnObjectAtTheEnd)
{
    Document document(SmallInstall());

    const Applied applied = Apply(document, R"([{"op": "add", "path": "/worlds/1/objects/-", "value":
        {"type": 9, "position": [1.5, 2.25, 3], "angle": [0, 0, 90], "scale": 1.5}}])");

    ASSERT_TRUE(applied.HasValue()) << applied.Error().message;
    const auto& objects = document.State().worlds.at(1).objects->objects;
    ASSERT_EQ(objects.size(), 3U);
    EXPECT_EQ(objects[2].type, 9);
    EXPECT_EQ(objects[2].position[1], 2.25F);
    EXPECT_EQ(objects[2].angle[2], 90.0F);
    ASSERT_EQ(applied.Value().size(), 1U);
    EXPECT_EQ(applied.Value()[0].pointer, "/worlds/1/objects/2");
    EXPECT_TRUE(applied.Value()[0].before.is_null());
    EXPECT_EQ(applied.Value()[0].after["type"], 9);
}

TEST(PatchApplyTest, RemovesAnObject)
{
    Document document(SmallInstall());

    const Applied applied = Apply(document, R"([{"op": "remove", "path": "/worlds/1/objects/0"}])");

    ASSERT_TRUE(applied.HasValue()) << applied.Error().message;
    const auto& objects = document.State().worlds.at(1).objects->objects;
    ASSERT_EQ(objects.size(), 1U);
    EXPECT_EQ(objects[0].type, 5);
    EXPECT_EQ(applied.Value()[0].before["type"], 3);
    EXPECT_TRUE(applied.Value()[0].after.is_null());
}

TEST(PatchApplyTest, MovesASpawn)
{
    Document document(SmallInstall());
    std::string expected = Text(document.State(), SpawnsFile);
    expected.replace(expected.find("120 120 2 //npc"), 3, "121");

    const Applied applied = Apply(document, R"([{"op": "replace", "path": "/spawns/0/spawns/0/x", "value": 121}])");

    ASSERT_TRUE(applied.HasValue()) << applied.Error().message;
    EXPECT_EQ(Text(document.State(), SpawnsFile), expected);
}

TEST(PatchApplyTest, AddsASpawnWithTheFieldsOfItsSection)
{
    Document document(SmallInstall());

    const Applied applied = Apply(document, R"([{"op": "add", "path": "/spawns/1/spawns/1", "value":
        {"type": 3, "map": 0, "distance": 30, "x": 101, "y": 102, "x2": 111, "y2": 112, "direction": 1, "count": 2}}])");

    ASSERT_TRUE(applied.HasValue()) << applied.Error().message;
    const std::vector<MonsterSpawn>& spawns = document.State().spawns.Sections()[1].spawns;
    ASSERT_EQ(spawns.size(), 2U);
    EXPECT_EQ(spawns[1], (MonsterSpawn{.type = 3,
                                       .map = 0,
                                       .distance = 30,
                                       .x = 101,
                                       .y = 102,
                                       .x2 = 111,
                                       .y2 = 112,
                                       .direction = 1,
                                       .count = 2}));
}

TEST(PatchApplyTest, RefusesASpawnWithAMissingField)
{
    Document document(SmallInstall());

    const Applied applied = Apply(document, R"([{"op": "add", "path": "/spawns/1/spawns/-", "value":
        {"type": 3, "map": 0, "distance": 30, "x": 101, "y": 102, "x2": 111, "y2": 112, "direction": 1}}])");

    EXPECT_TRUE(Refused(applied, ErrorCode::InvalidValue, "/0"));
    EXPECT_EQ(document.State().spawns.Sections()[1].spawns.size(), 1U);
    EXPECT_TRUE(document.History().empty());
}

TEST(PatchApplyTest, AddsAGateToBothSides)
{
    Document document(SmallInstall());

    const Applied applied = Apply(document, R"([{"op": "add", "path": "/gates/3", "value": {
        "server": {"flag": 1, "map": 0, "x1": 10, "y1": 11, "x2": 12, "y2": 13, "target": 2, "direction": 1, "level": 0},
        "client": {"flag": 1, "map": 0, "x1": 10, "y1": 11, "x2": 12, "y2": 13, "target": 2, "direction": 1, "level": 0}
    }}])");

    ASSERT_TRUE(applied.HasValue()) << applied.Error().message;
    EXPECT_EQ(GateOf(document.State(), 3),
              (GateSides{ServerGate{3, 1, 0, 10, 11, 12, 13, 2, 1, 0}, GateRecord{1, 0, 10, 11, 12, 13, 2, 1, 0}}));
}

TEST(PatchApplyTest, RemovesOneSideOfAGate)
{
    Document document(SmallInstall());
    const GateSides before = GateOf(document.State(), 2);

    const Applied applied = Apply(document, R"([{"op": "replace", "path": "/gates/2/client", "value": null}])");

    ASSERT_TRUE(applied.HasValue()) << applied.Error().message;
    EXPECT_EQ(GateOf(document.State(), 2), (GateSides{before.server, std::nullopt}));
}

TEST(PatchApplyTest, ATestThatFailsIsTestFailed)
{
    Document document(SmallInstall());

    EXPECT_TRUE(Refused(Apply(document, R"([{"op": "test", "path": "/worlds/1/objects/0/type", "value": 4}])"),
                        ErrorCode::TestFailed, "/0"));
}

TEST(PatchApplyTest, AFailingOperationUndoesTheOnesBefore)
{
    Document document(SmallInstall());
    const auto before = EveryFile(document.State());

    const Applied applied = Apply(document, R"([
        {"op": "replace", "path": "/worlds/1/objects/0/position/0", "value": 1100},
        {"op": "test", "path": "/worlds/1/objects/1/type", "value": 4}])");

    EXPECT_TRUE(Refused(applied, ErrorCode::TestFailed, "/1"));
    EXPECT_EQ(EveryFile(document.State()), before);
}

TEST(PatchApplyTest, CellsAreNotEditable)
{
    Document document(SmallInstall());

    EXPECT_TRUE(Refused(Apply(document, R"([{"op": "replace", "path": "/worlds/1/cells/10/10/client", "value": 1}])"),
                        ErrorCode::NotEditable, "/0"));
}

TEST(PatchApplyTest, MoveAndCopyAreRefused)
{
    Document document(SmallInstall());

    EXPECT_TRUE(
        Refused(Apply(document, R"([{"op": "move", "from": "/worlds/1/objects/0", "path": "/worlds/1/objects/1"}])"),
                ErrorCode::InvalidValue, "/0/op"));
    EXPECT_TRUE(
        Refused(Apply(document, R"([{"op": "copy", "from": "/worlds/1/objects/0", "path": "/worlds/1/objects/1"}])"),
                ErrorCode::InvalidValue, "/0/op"));
}

TEST(PatchApplyTest, ReplacingAValueWithItselfChangesNothing)
{
    Document document(SmallInstall());

    const Applied applied = Apply(document, R"([{"op": "replace", "path": "/worlds/1/objects/0/type", "value": 3}])");

    ASSERT_TRUE(applied.HasValue()) << applied.Error().message;
    EXPECT_TRUE(applied.Value().empty());
    EXPECT_TRUE(document.History().empty());
    EXPECT_TRUE(document.Changed().empty());
}

TEST(PatchApplyTest, ANanPositionComesBackWithItsBits)
{
    Document document(SmallInstall());

    const Applied applied =
        Apply(document, R"([{"op": "replace", "path": "/worlds/1/objects/0/position/2", "value": "0x7FC00001"}])");

    ASSERT_TRUE(applied.HasValue()) << applied.Error().message;
    EXPECT_EQ(std::bit_cast<std::uint32_t>(document.State().worlds.at(1).objects->objects[0].position[2]), 0x7FC00001U);
    EXPECT_EQ(applied.Value()[0].after, "0x7FC00001");
}
} // namespace
