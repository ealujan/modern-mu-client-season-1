#include "Gui/SkinFiles.h"

#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Gui
{
namespace
{
class FolderSkinFilesTest : public ::testing::Test
{
protected:
    void Write(std::string_view relative, std::string_view text)
    {
        const std::filesystem::path path = m_root.Path() / relative;
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << text;
    }

    Tests::TemporaryFolder m_root{"skin-files"};
    FolderSkinFiles m_files{m_root.Path()};
};

TEST_F(FolderSkinFilesTest, ReadsAFileByItsPathInTheFolder)
{
    Write("skins/season1/plain.rml", "<rml/>");

    EXPECT_EQ(m_files.Read("skins/season1/plain.rml"), std::optional<std::string>("<rml/>"));
}

TEST_F(FolderSkinFilesTest, AMissingFileReadsNothing)
{
    EXPECT_FALSE(m_files.Read("skins/season1/missing.rml").has_value());
    EXPECT_FALSE(m_files.Stamp("skins/season1/missing.rml").has_value());
}

TEST_F(FolderSkinFilesTest, APathOutsideTheFolderReadsNothing)
{
    Write("inside.rml", "<rml/>");
    const std::filesystem::path absolute = m_root.Path() / "inside.rml";

    EXPECT_FALSE(m_files.Read("../inside.rml").has_value());
    EXPECT_FALSE(m_files.Read("skins/../../inside.rml").has_value());
    EXPECT_FALSE(m_files.Read(absolute.string()).has_value());
}

TEST_F(FolderSkinFilesTest, TheStampChangesWithTheFile)
{
    Write("plain.rml", "<rml/>");
    const std::filesystem::path path = m_root.Path() / "plain.rml";
    const std::filesystem::file_time_type written = std::filesystem::last_write_time(path);
    const std::optional<std::int64_t> before = m_files.Stamp("plain.rml");

    std::filesystem::last_write_time(path, written + std::chrono::seconds(1));

    ASSERT_TRUE(before.has_value());
    EXPECT_NE(m_files.Stamp("plain.rml"), before);
}
} // namespace
} // namespace Client::Gui
