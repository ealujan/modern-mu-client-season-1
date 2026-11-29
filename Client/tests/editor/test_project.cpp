#include "Project/Project.h"

#include "Data/Terrain/TerrainObjects.h"
#include "Document/Document.h"
#include "Document/DocumentFile.h"
#include "Document/ObjectCommands.h"
#include "Document/SpawnCommands.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"
#include "Project/Sha256.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "editor/support/CopyOrigins.h"
#include "support/FileBytes.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace
{
using Client::Document::Document;
using Client::Document::FileKind;
using Client::Document::SetObject;
using Client::Document::SetSpawn;
using Client::Project::Origins;
using Client::Project::Project;
using Client::Project::ProjectErrorKind;
using Client::Project::ProjectFile;
using Client::Project::Sha256Hex;
using Client::Tests::CopyOrigins;
using Client::Tests::ReadFileBytes;
using Client::Tests::TemporaryFolder;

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

std::string HashOf(const std::filesystem::path& file)
{
    const std::optional<std::vector<char>> bytes = ReadFileBytes(file);
    EXPECT_TRUE(bytes.has_value()) << file;
    return bytes ? Sha256Hex(std::as_bytes(std::span(*bytes))) : std::string();
}

std::map<std::string, std::string> HashesUnder(const std::filesystem::path& folder)
{
    std::map<std::string, std::string> hashes;
    for (const std::string& file : FilesUnder(folder))
    {
        hashes.emplace(file, HashOf(folder / file));
    }
    return hashes;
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

void MoveFirstSpawn(Document& document)
{
    Client::ServerData::MonsterSpawn spawn = document.State().spawns.Sections()[0].spawns[0];
    spawn.x += 1;
    document.Execute(std::make_unique<SetSpawn>(0, 0, spawn));
}

class ProjectTest : public ::testing::Test
{
protected:
    Project Created()
    {
        return Project::Create(folder, origins).Value();
    }

    TemporaryFolder temporary{"project"};
    Origins origins = CopyOrigins(temporary.Path() / "originals");
    std::filesystem::path folder = temporary.Path() / "project";
};

TEST_F(ProjectTest, CreateWritesOnlyTheManifest)
{
    const auto project = Project::Create(folder, origins);

    ASSERT_TRUE(project.HasValue());
    EXPECT_EQ(FilesUnder(folder), std::set<std::string>{"project.json"});
}

TEST_F(ProjectTest, CreateRefusesAFolderThatIsNotEmpty)
{
    std::filesystem::create_directories(folder);
    Append(folder / "notes.txt", "mine");

    const auto project = Project::Create(folder, origins);

    ASSERT_FALSE(project.HasValue());
    EXPECT_EQ(project.Error().kind, ProjectErrorKind::NotEmpty);
    EXPECT_EQ(FilesUnder(folder), std::set<std::string>{"notes.txt"});
}

TEST_F(ProjectTest, CreateNamesAMissingRequiredFile)
{
    std::filesystem::remove(origins.serverData / "gate.txt");

    const auto project = Project::Create(folder, origins);

    ASSERT_FALSE(project.HasValue());
    EXPECT_EQ(project.Error().kind, ProjectErrorKind::NotFound);
    EXPECT_EQ(project.Error().path.filename(), "gate.txt");
    EXPECT_FALSE(std::filesystem::exists(folder));
}

TEST_F(ProjectTest, CreateNamesAMissingDataFolder)
{
    origins.clientData = temporary.Path() / "no-such-Data";

    const auto project = Project::Create(folder, origins);

    ASSERT_FALSE(project.HasValue());
    EXPECT_EQ(project.Error().kind, ProjectErrorKind::NotFound);
    EXPECT_EQ(project.Error().path.filename(), "no-such-Data");
}

TEST_F(ProjectTest, CreateRefusesAFolderInsideTheOriginals)
{
    const std::filesystem::path inside = origins.clientData / "world1" / "edit";
    const auto before = HashesUnder(origins.clientData);

    const auto project = Project::Create(inside, origins);

    ASSERT_FALSE(project.HasValue());
    EXPECT_EQ(project.Error().kind, ProjectErrorKind::InsideTheOriginals);
    EXPECT_EQ(HashesUnder(origins.clientData), before);
    EXPECT_FALSE(std::filesystem::exists(inside));
}

TEST_F(ProjectTest, OpenRefusesAProjectInsideTheOriginals)
{
    Created();
    const std::filesystem::path inside = origins.serverData / "edit";
    std::filesystem::create_directories(inside);
    std::filesystem::copy_file(folder / "project.json", inside / "project.json");

    const auto project = Project::Open(inside);

    ASSERT_FALSE(project.HasValue());
    EXPECT_EQ(project.Error().kind, ProjectErrorKind::InsideTheOriginals);
}

TEST_F(ProjectTest, LoadReadsTheOriginalsUntilAnEdit)
{
    Project project = Created();
    Document document = project.Load().Value();
    const float before = document.State().worlds.at(7).objects->objects[0].position[0];
    MoveFirstObject(document, 7);

    EXPECT_EQ(project.Load().Value().State().worlds.at(7).objects->objects[0].position[0], before);
    ASSERT_TRUE(project.Save(document).HasValue());

    EXPECT_EQ(project.Load().Value().State().worlds.at(7).objects->objects[0].position[0], before + 100.0f);
    EXPECT_EQ(project.LoadOriginals().Value().State().worlds.at(7).objects->objects[0].position[0], before);
}

TEST_F(ProjectTest, SaveCopiesOnlyTheChangedFiles)
{
    Project project = Created();
    Document document = project.Load().Value();
    MoveFirstObject(document, 7);

    ASSERT_TRUE(project.Save(document).HasValue());

    EXPECT_EQ(FilesUnder(folder), (std::set<std::string>{"client/World7/EncTerrain7.obj", "project.json"}));
    EXPECT_TRUE(document.Changed().empty());
}

TEST_F(ProjectTest, SaveRecordsTheOriginalsHash)
{
    Project project = Created();
    Document document = project.Load().Value();
    MoveFirstObject(document, 7);
    ASSERT_TRUE(project.Save(document).HasValue());

    const std::vector<ProjectFile> expected{
        {{FileKind::Objects, 7}, "World7/EncTerrain7.obj", HashOf(origins.clientData / "World7/EncTerrain7.obj")}};
    EXPECT_EQ(project.Files(), expected);
    EXPECT_EQ(Project::Open(folder).Value().Files(), expected);
}

TEST_F(ProjectTest, TheOriginalsNeverChange)
{
    const auto before = HashesUnder(temporary.Path() / "originals");
    Project project = Created();
    Document document = project.Load().Value();
    MoveFirstObject(document, 7);
    MoveFirstSpawn(document);

    ASSERT_TRUE(project.Save(document).HasValue());
    ASSERT_TRUE(project.Load().HasValue());

    EXPECT_EQ(HashesUnder(temporary.Path() / "originals"), before);
}

TEST_F(ProjectTest, ASecondSaveWritesOnlyWhatChangedSince)
{
    Project project = Created();
    Document document = project.Load().Value();
    MoveFirstObject(document, 7);
    ASSERT_TRUE(project.Save(document).HasValue());
    std::filesystem::remove(folder / "client/World7/EncTerrain7.obj");

    MoveFirstSpawn(document);
    ASSERT_TRUE(project.Save(document).HasValue());

    EXPECT_EQ(FilesUnder(folder), (std::set<std::string>{"project.json", "server/MonsterSetBase.txt"}));
}

TEST_F(ProjectTest, StaleOriginalsNamesAChangedOriginal)
{
    Project project = Created();
    Document document = project.Load().Value();
    MoveFirstSpawn(document);
    ASSERT_TRUE(project.Save(document).HasValue());
    ASSERT_TRUE(project.StaleOriginals().Value().empty());

    Append(origins.serverData / "MonsterSetBase.txt", "\r\n");

    const auto stale = project.StaleOriginals();
    ASSERT_TRUE(stale.HasValue());
    ASSERT_EQ(stale.Value().size(), 1U);
    EXPECT_EQ(stale.Value()[0].relative, "MonsterSetBase.txt");
}

TEST_F(ProjectTest, OpenRefusesAFolderWithoutAManifest)
{
    std::filesystem::create_directories(folder);

    const auto project = Project::Open(folder);

    ASSERT_FALSE(project.HasValue());
    EXPECT_EQ(project.Error().kind, ProjectErrorKind::NotAProject);
}

TEST_F(ProjectTest, OpenKeepsTheOrigins)
{
    const Project project = Created();

    const auto opened = Project::Open(folder);

    ASSERT_TRUE(opened.HasValue());
    EXPECT_EQ(opened.Value().GetOrigins(), project.GetOrigins());
}
} // namespace
