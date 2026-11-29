#include "Document/SpawnCommands.h"

#include "Document/Document.h"
#include "Document/DocumentFile.h"
#include "Document/LoadDocument.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "editor/support/SmallInstall.h"
#include "editor/support/WrittenFiles.h"

#include <gtest/gtest.h>

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using Client::Document::Document;
using Client::Document::DocumentFile;
using Client::Document::EraseSpawn;
using Client::Document::FileKind;
using Client::Document::InsertSpawn;
using Client::Document::LoadDocumentState;
using Client::Document::SetSpawn;
using Client::Document::WriteDocumentFile;
using Client::ServerData::MonsterSpawn;
using Client::Tests::SmallInstall;
using Client::Tests::SmallInstallBytes;
using Client::Tests::WrittenFiles;

constexpr MonsterSpawn Guard{.type = 4, .map = 0, .distance = 0, .x = 150, .y = 151, .direction = 3};

std::string SpawnsText(const Document& document)
{
    const auto written = WriteDocumentFile(document.State(), {FileKind::Spawns, 0}).Value();
    return {reinterpret_cast<const char*>(written.data()), written.size()};
}

TEST(SpawnCommandsTest, InsertSpawnRevertsToTheSameBytes)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    const auto change = document.Execute(std::make_unique<InsertSpawn>(0, 1, Guard));

    EXPECT_EQ(change.files, (std::vector<DocumentFile>{{FileKind::Spawns, 0}}));
    EXPECT_EQ(document.State().spawns.Sections()[0].spawns.size(), 2U);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(SpawnCommandsTest, EraseSpawnRevertsToTheSameBytes)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    document.Execute(std::make_unique<EraseSpawn>(0, 0));

    EXPECT_EQ(SpawnsText(document).find("//npc"), std::string::npos);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
    EXPECT_NE(SpawnsText(document).find("//npc"), std::string::npos);
}

TEST(SpawnCommandsTest, SetSpawnRevertsToTheSameBytes)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    document.Execute(std::make_unique<SetSpawn>(0, 0, Guard));

    EXPECT_EQ(document.State().spawns.Sections()[0].spawns[0], Guard);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(SpawnCommandsTest, UndoingTwoErasesInASectionRestoresBoth)
{
    auto bytes = SmallInstallBytes();
    constexpr std::string_view Spawns = "0\r\n1 0 0 120 120 2 //npc\r\n3 0 0 121 121 2 //two\r\nend\r\n";
    const auto text = std::as_bytes(std::span(Spawns.data(), Spawns.size()));
    bytes.spawns.assign(text.begin(), text.end());
    Document document(LoadDocumentState(bytes).Value());
    const auto before = WrittenFiles(document.State());

    document.Execute(std::make_unique<EraseSpawn>(0, 0));
    document.Execute(std::make_unique<EraseSpawn>(0, 0));
    document.Undo();
    document.Undo();

    EXPECT_EQ(WrittenFiles(document.State()), before);
}
} // namespace
