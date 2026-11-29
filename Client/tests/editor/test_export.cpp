#include "Project/Export.h"

#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Checks/RunChecks.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Document/Document.h"
#include "Document/DocumentFile.h"
#include "Document/ObjectCommands.h"
#include "Document/SpawnCommands.h"
#include "Project/Project.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "editor/support/CopyOrigins.h"
#include "support/FileBytes.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace
{
using Client::Checks::Finding;
using Client::Checks::RunChecks;
using Client::Checks::Severity;
using Client::Document::Document;
using Client::Document::SetObject;
using Client::Document::SetSpawn;
using Client::Document::Side;
using Client::Project::Export;
using Client::Project::ExportedFile;
using Client::Project::Origins;
using Client::Project::Project;
using Client::Project::ProjectErrorKind;
using Client::Tests::CopyOrigins;
using Client::Tests::ReadFileBytes;
using Client::Tests::TemporaryFolder;
namespace Codes = Client::Checks::Codes;

std::set<std::string> FilesUnder(const std::filesystem::path& folder)
{
    std::set<std::string> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder))
    {
        if (entry.is_regular_file())
        {
            files.insert(entry.path().lexically_relative(folder).generic_string());
        }
    }
    return files;
}

std::set<std::string> NamesIn(const std::filesystem::path& folder)
{
    std::set<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(folder))
    {
        names.insert(entry.path().filename().generic_string());
    }
    return names;
}

void Append(const std::filesystem::path& file, const std::string& text)
{
    std::ofstream stream(file, std::ios::binary | std::ios::app);
    stream << text;
}

void MoveFirstObject(Document& document, std::uint8_t world)
{
    Client::Data::Terrain::TerrainObject object = document.State().worlds.at(world).objects->objects[0];
    object.position[0] += 100.0f;
    document.Execute(std::make_unique<SetObject>(world, 0, object));
}

void SetFirstSpawnType(Document& document, int type)
{
    Client::ServerData::MonsterSpawn spawn = document.State().spawns.Sections()[0].spawns[0];
    spawn.type = type;
    document.Execute(std::make_unique<SetSpawn>(0, 0, spawn));
}

void MoveFirstSpawn(Document& document)
{
    Client::ServerData::MonsterSpawn spawn = document.State().spawns.Sections()[0].spawns[0];
    spawn.x += 1;
    document.Execute(std::make_unique<SetSpawn>(0, 0, spawn));
}

class ExportTest : public ::testing::Test
{
protected:
    // A project whose save holds the edit.
    template <typename Edit> Project Saved(Edit edit)
    {
        Project project = Project::Create(folder, origins).Value();
        Document document = project.Load().Value();
        edit(document);
        EXPECT_TRUE(project.Save(document).HasValue());
        return project;
    }

    TemporaryFolder temporary{"export"};
    Origins origins = CopyOrigins(temporary.Path() / "originals");
    std::filesystem::path folder = temporary.Path() / "project";
    std::filesystem::path out = temporary.Path() / "out";
};

TEST_F(ExportTest, WritesTheChangedFilesUnderClientAndServer)
{
    const Project project = Saved(
        [](Document& document)
        {
            MoveFirstObject(document, 7);
            MoveFirstSpawn(document);
        });

    const auto exported = Export(project, out, false);

    ASSERT_TRUE(exported.HasValue());
    EXPECT_EQ(exported.Value().written, (std::vector<ExportedFile>{{Side::Client, "World7/EncTerrain7.obj"},
                                                                   {Side::Server, "MonsterSetBase.txt"}}));
    EXPECT_EQ(FilesUnder(out), (std::set<std::string>{"client/World7/EncTerrain7.obj", "muworld-export.json",
                                                      "server/MonsterSetBase.txt"}));
    EXPECT_EQ(ReadFileBytes(out / "client/World7/EncTerrain7.obj"),
              ReadFileBytes(folder / "client/World7/EncTerrain7.obj"));
    EXPECT_EQ(ReadFileBytes(out / "server/MonsterSetBase.txt"), ReadFileBytes(folder / "server/MonsterSetBase.txt"));
}

TEST_F(ExportTest, ExportUsesTheOriginalsPaths)
{
    const Project project = Saved([](Document& document) { MoveFirstObject(document, 1); });

    ASSERT_TRUE(Export(project, out, false).HasValue());

    EXPECT_EQ(NamesIn(out / "client"), std::set<std::string>{"world1"});
    EXPECT_EQ(NamesIn(out / "client/world1"), std::set<std::string>{"EncTerrain1.obj"});
}

TEST_F(ExportTest, RefusesANewError)
{
    const Project project = Saved([](Document& document) { SetFirstSpawnType(document, 999); });

    const auto exported = Export(project, out, false);

    ASSERT_FALSE(exported.HasValue());
    EXPECT_EQ(exported.Error().kind, ProjectErrorKind::ChecksFailed);
    ASSERT_EQ(exported.Error().findings.size(), 1U);
    EXPECT_EQ(exported.Error().findings[0].code, Codes::SpawnTypeUnknown);
    EXPECT_FALSE(std::filesystem::exists(out));
}

TEST_F(ExportTest, AnOldErrorDoesNotStopIt)
{
    const Project project = Saved([](Document& document) { MoveFirstObject(document, 7); });
    const std::vector<Finding> originals = RunChecks(project.LoadOriginals().Value().State());
    ASSERT_TRUE(
        std::ranges::any_of(originals, [](const Finding& finding) { return finding.severity == Severity::Error; }));

    EXPECT_TRUE(Export(project, out, false).HasValue());
}

TEST_F(ExportTest, StopsOnAStaleOriginal)
{
    const Project project = Saved(MoveFirstSpawn);
    Append(origins.serverData / "MonsterSetBase.txt", "\r\n");

    const auto exported = Export(project, out, false);

    ASSERT_FALSE(exported.HasValue());
    EXPECT_EQ(exported.Error().kind, ProjectErrorKind::StaleOriginal);
    EXPECT_EQ(exported.Error().path.filename(), "MonsterSetBase.txt");
    EXPECT_FALSE(std::filesystem::exists(out));
}

TEST_F(ExportTest, RefusesAFolderItDidNotCreate)
{
    const Project project = Saved(MoveFirstSpawn);
    std::filesystem::create_directories(out);
    Append(out / "notes.txt", "mine");

    const auto exported = Export(project, out, false);

    ASSERT_FALSE(exported.HasValue());
    EXPECT_EQ(exported.Error().kind, ProjectErrorKind::NotEmpty);
    EXPECT_EQ(FilesUnder(out), std::set<std::string>{"notes.txt"});
}

TEST_F(ExportTest, RefusesAFolderInsideTheOriginals)
{
    const Project project = Saved(MoveFirstSpawn);

    const auto exported = Export(project, origins.serverData / "out", false);

    ASSERT_FALSE(exported.HasValue());
    EXPECT_EQ(exported.Error().kind, ProjectErrorKind::InsideTheOriginals);
    EXPECT_FALSE(std::filesystem::exists(origins.serverData / "out"));
}

TEST_F(ExportTest, ReplacesItsOwnPreviousExport)
{
    const Project project = Saved(MoveFirstSpawn);
    ASSERT_TRUE(Export(project, out, false).HasValue());
    Append(out / "server/MonsterSetBase.txt", "changed");

    const auto exported = Export(project, out, false);

    ASSERT_TRUE(exported.HasValue());
    EXPECT_EQ(ReadFileBytes(out / "server/MonsterSetBase.txt"), ReadFileBytes(folder / "server/MonsterSetBase.txt"));
}

TEST_F(ExportTest, AnotherProjectsExportIsNotReplaced)
{
    const Project project = Saved(MoveFirstSpawn);
    ASSERT_TRUE(Export(project, out, false).HasValue());
    const Project other = Project::Create(temporary.Path() / "other", origins).Value();

    const auto exported = Export(other, out, false);

    ASSERT_FALSE(exported.HasValue());
    EXPECT_EQ(exported.Error().kind, ProjectErrorKind::NotEmpty);
}

TEST_F(ExportTest, DryRunWritesNothing)
{
    const Project project = Saved(MoveFirstSpawn);

    const auto exported = Export(project, out, true);

    ASSERT_TRUE(exported.HasValue());
    EXPECT_EQ(exported.Value().written, (std::vector<ExportedFile>{{Side::Server, "MonsterSetBase.txt"}}));
    EXPECT_FALSE(std::filesystem::exists(out));
}
} // namespace
