#include "Project/ProjectManifest.h"

#include "Document/DocumentFile.h"
#include "Project/ProjectError.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace
{
using Client::Document::FileKind;
using Client::Project::ProjectErrorKind;
using Client::Project::ProjectManifest;
using Client::Project::ReadManifest;
using Client::Project::WriteManifest;

ProjectManifest Sample()
{
    ProjectManifest manifest;
    manifest.origins = {std::filesystem::path("/originals/Data"), std::filesystem::path("/originals/Server Data")};
    manifest.files = {
        {{FileKind::Attributes, 1}, "world1/EncTerrain1.att", std::string(64, 'a')},
        {{FileKind::ServerGates, 0}, "gate.txt", std::string(64, 'b')},
    };
    return manifest;
}

std::string Replaced(std::string text, std::string_view from, std::string_view to)
{
    const std::size_t at = text.find(from);
    EXPECT_NE(at, std::string::npos) << from;
    return at == std::string::npos ? text : text.replace(at, from.size(), to);
}

TEST(ProjectManifestTest, WritesAndReadsBack)
{
    const auto read = ReadManifest(WriteManifest(Sample()));

    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value(), Sample());
}

TEST(ProjectManifestTest, RefusesAnotherSchema)
{
    const auto read = ReadManifest(Replaced(WriteManifest(Sample()), "\"schema\": 1", "\"schema\": 2"));

    ASSERT_FALSE(read.HasValue());
    EXPECT_EQ(read.Error().kind, ProjectErrorKind::Corrupt);
}

TEST(ProjectManifestTest, RefusesAMissingMember)
{
    const auto read = ReadManifest(R"({"schema": 1, "client": {"data": "/originals/Data", "files": {}}})");

    ASSERT_FALSE(read.HasValue());
    EXPECT_EQ(read.Error().kind, ProjectErrorKind::Corrupt);
}

TEST(ProjectManifestTest, RefusesTextThatIsNotJson)
{
    const auto read = ReadManifest("{\"schema\": 1,");

    ASSERT_FALSE(read.HasValue());
    EXPECT_EQ(read.Error().kind, ProjectErrorKind::Corrupt);
}

TEST(ProjectManifestTest, RefusesAFileItDoesNotKnow)
{
    const auto read = ReadManifest(Replaced(WriteManifest(Sample()), "gate.txt", "notes.txt"));

    ASSERT_FALSE(read.HasValue());
    EXPECT_EQ(read.Error().kind, ProjectErrorKind::Corrupt);
}
} // namespace
