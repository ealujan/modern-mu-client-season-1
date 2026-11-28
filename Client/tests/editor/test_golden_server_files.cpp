#include "ServerData/GateFile.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "ServerData/MonsterTypes.h"
#include "ServerData/ServerAttributesFile.h"

#include "Core/Ascii.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/SameBytes.h"
#include "support/ServerDataDir.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <numeric>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>
#include <vector>

namespace
{
using Client::Core::EqualsIgnoringAsciiCase;
using Client::ServerData::GateFile;
using Client::ServerData::MonsterSetBaseFile;
using Client::ServerData::MonsterSetBaseSection;
using Client::ServerData::MonsterSpawn;
using Client::ServerData::MonsterType;
using Client::ServerData::ReadMonsterTypes;
using Client::ServerData::ReadServerAttributesFile;
using Client::ServerData::WriteServerAttributesFile;
using Client::Tests::CheckGoldenDir;
using Client::Tests::GoldenDirState;
using Client::Tests::ReadFileBytes;
using Client::Tests::RepoServerDataDir;
using Client::Tests::SameBytes;
using Client::Tests::ServerSampleDir;

// The ones MyDll's hook loads (decision 2 of the stage 2 plan).
constexpr std::array<std::string_view, 18> AttributesFiles{
    "Terrain1.att",  "Terrain2.att",  "Terrain3.att",  "Terrain4.att",  "Terrain5.att",  "Terrain6.att",
    "Terrain7.att",  "Terrain8.att",  "Terrain9.att",  "Terrain10.att", "Terrain11.att", "Terrain12.att",
    "Terrain19.att", "Terrain25.att", "Terrain31.att", "Terrain32.att", "Terrain34.att", "Terrain35.att",
};

std::vector<std::size_t> SpawnCounts(const MonsterSetBaseFile& file)
{
    std::vector<std::size_t> counts;
    for (const MonsterSetBaseSection& section : file.Sections())
    {
        counts.push_back(section.spawns.size());
    }
    return counts;
}

class GoldenServerFiles : public ::testing::Test
{
protected:
    // `name` in the repo's clean copy, ignoring ASCII case. If it is missing, fails the test and returns no bytes.
    static std::vector<std::byte> ServerFile(std::string_view name)
    {
        return FileIn(RepoServerDataDir(), name);
    }

    // Skips the test without MU_CLIENT_SERVER_SAMPLE_DIR and fails it if it is not a folder. GTEST_SKIP() and FAIL()
    // return from here: the test checks IsSkipped() and HasFatalFailure() after it.
    void RequireSample()
    {
        const std::optional<std::filesystem::path> sample = ServerSampleDir();
        const GoldenDirState state = CheckGoldenDir(sample);
        if (state == GoldenDirState::NotSet)
        {
            GTEST_SKIP() << "MU_CLIENT_SERVER_SAMPLE_DIR is unset or empty: test skipped";
        }
        if (state == GoldenDirState::Missing)
        {
            FAIL() << "MU_CLIENT_SERVER_SAMPLE_DIR points to " << *sample << ", which is not a folder";
        }
        m_sampleRoot = *sample;
    }

    // `name` in the research sample, like ServerFile.
    [[nodiscard]] std::vector<std::byte> SampleFile(std::string_view name) const
    {
        return FileIn(m_sampleRoot, name);
    }

private:
    static std::vector<std::byte> FileIn(const std::filesystem::path& root, std::string_view name)
    {
        std::error_code error;
        for (const auto& entry : std::filesystem::directory_iterator(root, error))
        {
            if (entry.is_regular_file(error) && EqualsIgnoringAsciiCase(entry.path().filename().string(), name))
            {
                const std::optional<std::vector<char>> read = ReadFileBytes(entry.path());
                if (!read.has_value())
                {
                    ADD_FAILURE() << "could not read " << entry.path();
                    return {};
                }
                const std::span<const std::byte> bytes = std::as_bytes(std::span(*read));
                return {bytes.begin(), bytes.end()};
            }
        }
        ADD_FAILURE() << name << " is missing from " << root;
        return {};
    }

    std::filesystem::path m_sampleRoot;
};

TEST_F(GoldenServerFiles, EveryAttributesFileIsWrittenBackTheSame)
{
    for (const std::string_view name : AttributesFiles)
    {
        const std::vector<std::byte> bytes = ServerFile(name);
        const auto read = ReadServerAttributesFile(bytes);
        ASSERT_TRUE(read.HasValue()) << name;
        EXPECT_TRUE(SameBytes(WriteServerAttributesFile(*read.Value()), bytes)) << name;
    }
}

TEST_F(GoldenServerFiles, TheSampleAttributesAreWrittenBackTheSame)
{
    RequireSample();
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    const std::vector<std::byte> bytes = SampleFile("Terrain1.att");

    const auto read = ReadServerAttributesFile(bytes);

    ASSERT_TRUE(read.HasValue());
    EXPECT_TRUE(SameBytes(WriteServerAttributesFile(*read.Value()), bytes));
}
TEST_F(GoldenServerFiles, TheSpawnsAreWrittenBackTheSame)
{
    const std::vector<std::byte> bytes = ServerFile("MonsterSetBase.txt");

    const auto read = MonsterSetBaseFile::Read(bytes);

    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(SpawnCounts(read.Value()), (std::vector<std::size_t>{277, 85, 2'311, 31, 686}));
    EXPECT_TRUE(SameBytes(read.Value().Write(), bytes));
}

TEST_F(GoldenServerFiles, TheSampleSpawnsAreWrittenBackTheSame)
{
    RequireSample();
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    const std::vector<std::byte> bytes = SampleFile("MonsterSetBase.txt");

    const auto read = MonsterSetBaseFile::Read(bytes);

    ASSERT_TRUE(read.HasValue());
    const std::vector<std::size_t> counts = SpawnCounts(read.Value());
    EXPECT_EQ(counts.size(), 35U);
    EXPECT_EQ(std::accumulate(counts.begin(), counts.end(), std::size_t{0}), 2'594U);
    EXPECT_TRUE(SameBytes(read.Value().Write(), bytes));
}
TEST_F(GoldenServerFiles, TheGatesAreWrittenBackTheSame)
{
    const std::vector<std::byte> bytes = ServerFile("gate.txt");

    const auto read = GateFile::Read(bytes);

    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value().Gates().size(), 122U);
    EXPECT_TRUE(SameBytes(read.Value().Write(), bytes));
}
TEST_F(GoldenServerFiles, EverySpawnTypeIsAMonsterType)
{
    const auto types = ReadMonsterTypes(ServerFile("Monster.txt"));
    const auto spawns = MonsterSetBaseFile::Read(ServerFile("MonsterSetBase.txt"));
    ASSERT_TRUE(types.HasValue());
    ASSERT_TRUE(spawns.HasValue());
    EXPECT_EQ(types.Value().size(), 258U);

    for (const MonsterSetBaseSection& section : spawns.Value().Sections())
    {
        for (const MonsterSpawn& spawn : section.spawns)
        {
            EXPECT_TRUE(std::ranges::any_of(types.Value(),
                                            [&spawn](const MonsterType& type) { return type.index == spawn.type; }))
                << spawn.type;
        }
    }
}
} // namespace
