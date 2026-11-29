#include "Project/Project.h"

#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "Document/LoadDocument.h"
#include "Project/InstallReader.h"
#include "Project/ProjectManifest.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/SameBytes.h"
#include "support/ServerDataDir.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace
{
using Client::Document::DocumentFile;
using Client::Document::DocumentState;
using Client::Document::OriginalName;
using Client::Document::PresentFiles;
using Client::Document::SideOf;
using Client::Document::WriteDocumentFile;
using Client::Project::FindOriginal;
using Client::Project::Origins;
using Client::Project::Project;
using Client::Project::SideFolder;
using Client::Tests::ReadFileBytes;
using Client::Tests::RepoDataDir;
using Client::Tests::RepoServerDataDir;
using Client::Tests::SameBytes;
using Client::Tests::TemporaryFolder;

TEST(GoldenInstall, EveryFileOfTheRepoComesBackTheSame)
{
    const TemporaryFolder temporary("golden-install");
    const Origins origins{RepoDataDir(), RepoServerDataDir()};
    const auto project = Project::Create(temporary.Path() / "project", origins);
    ASSERT_TRUE(project.HasValue()) << project.Error().message;
    const auto document = project.Value().Load();
    ASSERT_TRUE(document.HasValue()) << document.Error().message;
    const DocumentState& state = document.Value().State();

    const std::vector<DocumentFile> files = PresentFiles(state);
    EXPECT_GT(files.size(), 50U);
    for (const DocumentFile& file : files)
    {
        const auto relative = FindOriginal(origins, file);
        ASSERT_TRUE(relative.HasValue() && relative.Value().has_value()) << OriginalName(file);
        const std::optional<std::vector<char>> original =
            ReadFileBytes(SideFolder(origins, SideOf(file.kind)) / *relative.Value());
        ASSERT_TRUE(original.has_value()) << *relative.Value();
        const auto written = WriteDocumentFile(state, file);
        ASSERT_TRUE(written.HasValue()) << *relative.Value();
        EXPECT_TRUE(SameBytes(written.Value(), std::as_bytes(std::span(*original)))) << *relative.Value();
    }
}
} // namespace
