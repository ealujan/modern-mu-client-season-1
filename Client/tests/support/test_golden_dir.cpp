#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <string>
#include <system_error>

namespace
{
namespace fs = std::filesystem;
using Client::Tests::CheckDump;
using Client::Tests::CheckGoldenDir;
using Client::Tests::DumpState;
using Client::Tests::GoldenDirFromValue;
using Client::Tests::GoldenDirOrRepoData;
using Client::Tests::GoldenDirState;
using Client::Tests::HasExtension;
using Client::Tests::RepoDataDir;
using Client::Tests::RepoDirOrCheckout;

TEST(GoldenDirTest, UnsetOrEmptyVariableMeansNoGoldenDir)
{
    EXPECT_FALSE(GoldenDirFromValue(std::nullopt).has_value());
    EXPECT_FALSE(GoldenDirFromValue(std::string()).has_value());
    EXPECT_EQ(GoldenDirFromValue(std::string("/datos/Data")), fs::path("/datos/Data"));
}

TEST(GoldenDirTest, WithoutAFolderTheTestIsSkipped)
{
    EXPECT_EQ(CheckGoldenDir(std::nullopt), GoldenDirState::NotSet);
}

// Not skipped: the repo's Data is in the checkout.
TEST(GoldenDirTest, WithoutTheVariableTheDataIsTheOneOfTheRepo)
{
    EXPECT_EQ(GoldenDirOrRepoData(std::nullopt), RepoDataDir());
    EXPECT_EQ(GoldenDirOrRepoData(std::string()), RepoDataDir());
    EXPECT_EQ(GoldenDirOrRepoData(std::string("/datos/Data")), fs::path("/datos/Data"));
    EXPECT_EQ(RepoDataDir().filename(), fs::path("Data"));
    EXPECT_EQ(CheckGoldenDir(RepoDataDir()), GoldenDirState::Ready);
}

TEST(GoldenDirTest, WithoutTheVariableTheRepoIsTheCheckout)
{
    EXPECT_TRUE(fs::exists(RepoDirOrCheckout(std::nullopt) / "CMakePresets.json"));
    EXPECT_EQ(RepoDirOrCheckout(std::string()), RepoDirOrCheckout(std::nullopt));
    EXPECT_EQ(RepoDirOrCheckout(std::string("/package/repo")), fs::path("/package/repo"));
}

TEST(GoldenDirTest, AFolderThatIsNotThereFailsTheTest)
{
    const fs::path temp = fs::temp_directory_path();
    // With a random suffix, so that two runs at once do not share the file.
    const fs::path file = temp / ("muret-golden-no-es-carpeta-" + std::to_string(std::random_device{}()) + ".txt");
    std::ofstream(file) << "x";

    EXPECT_EQ(CheckGoldenDir(temp / "muret-golden-no-existe"), GoldenDirState::Missing);
    EXPECT_EQ(CheckGoldenDir(file), GoldenDirState::Missing);
    EXPECT_EQ(CheckGoldenDir(temp), GoldenDirState::Ready);

    std::error_code error;
    fs::remove(file, error);
}

// If the dump is in the dump folder itself, the variable points to a capture and the test says so.
TEST(GoldenDirTest, ADumpIsInTheFolderOfItsCapture)
{
    const fs::path root = fs::temp_directory_path() / ("muret-volcados-" + std::to_string(std::random_device{}()));
    fs::create_directories(root / "captura");
    std::ofstream(root / "captura" / "a.bin") << "x";
    std::ofstream(root / "b.bin") << "x";

    EXPECT_EQ(CheckDump(root, "captura", "a.bin"), DumpState::Found);
    EXPECT_EQ(CheckDump(root, "captura", "b.bin"), DumpState::RootIsACapture);
    EXPECT_EQ(CheckDump(root, "captura", "c.bin"), DumpState::Missing);
    EXPECT_EQ(CheckDump(root, "otra", "a.bin"), DumpState::Missing);

    std::error_code error;
    fs::remove_all(root, error);
}

// Case-insensitive, whole and with its dot.
TEST(GoldenDirTest, TheExtensionIgnoresTheCase)
{
    EXPECT_TRUE(HasExtension("Skill/null.OZJ", ".ozj"));
    EXPECT_TRUE(HasExtension("world1/TileGrass01.Ozj", ".ozj"));
    EXPECT_FALSE(HasExtension("Interface/Cursor.OZT", ".ozj"));
    EXPECT_FALSE(HasExtension("Data/ozj", ".ozj"));
    EXPECT_FALSE(HasExtension("a.ozjx", ".ozj"));
}
} // namespace
