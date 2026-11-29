#include "Document/LoadDocument.h"

#include "Data/DataError.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "editor/support/SmallInstall.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace
{
using Client::Data::DataError;
using Client::Document::DocumentFile;
using Client::Document::FileKind;
using Client::Document::InstallBytes;
using Client::Document::LoadDocumentState;
using Client::Document::WorldBytes;
using Client::Document::WriteDocumentFile;
using Client::Tests::SmallInstallBytes;

TEST(LoadDocumentTest, LoadsWhatItIsGiven)
{
    const auto loaded = LoadDocumentState(SmallInstallBytes());

    ASSERT_TRUE(loaded.HasValue());
    const auto& state = loaded.Value();
    ASSERT_EQ(state.worlds.size(), 1U);
    const auto& world = state.worlds.at(1);
    EXPECT_EQ(world.number, 1);
    EXPECT_NE(world.mapping, nullptr);
    EXPECT_NE(world.attributes, nullptr);
    EXPECT_NE(world.heights, nullptr);
    EXPECT_NE(world.serverAttributes, nullptr);
    ASSERT_TRUE(world.objects.has_value());
    EXPECT_EQ(world.objects->objects.size(), 2U);
    EXPECT_EQ(world.models.count(), 10U);
    EXPECT_EQ(state.spawns.Sections().size(), 4U);
    EXPECT_EQ(state.serverGates.Gates().size(), 2U);
    EXPECT_EQ(state.clientGates.gates[1].target, 2);
    EXPECT_EQ(state.monsterTypes.size(), 4U);
}

TEST(LoadDocumentTest, AnAbsentFileIsAnAbsentLayer)
{
    InstallBytes bytes = SmallInstallBytes();
    bytes.worlds[0].heights.reset();
    bytes.worlds[0].objects.reset();

    const auto loaded = LoadDocumentState(bytes);

    ASSERT_TRUE(loaded.HasValue());
    EXPECT_EQ(loaded.Value().worlds.at(1).heights, nullptr);
    EXPECT_FALSE(loaded.Value().worlds.at(1).objects.has_value());
}

TEST(LoadDocumentTest, ACorruptFileNamesItself)
{
    InstallBytes bytes = SmallInstallBytes();
    bytes.worlds[0].mapping = std::vector<std::byte>(10);

    const auto loaded = LoadDocumentState(bytes);

    ASSERT_FALSE(loaded.HasValue());
    EXPECT_EQ(loaded.Error().file, (DocumentFile{FileKind::Mapping, 1}));
    EXPECT_EQ(loaded.Error().error, DataError::FileTooShort);
}

TEST(LoadDocumentTest, WritesEveryFileBackTheSame)
{
    const InstallBytes bytes = SmallInstallBytes();
    const auto state = LoadDocumentState(bytes).Value();
    const WorldBytes& world = bytes.worlds[0];
    const std::vector<std::pair<DocumentFile, std::vector<std::byte>>> files{
        {{FileKind::Mapping, 1}, *world.mapping},
        {{FileKind::Attributes, 1}, *world.attributes},
        {{FileKind::Objects, 1}, *world.objects},
        {{FileKind::Heights, 1}, *world.heights},
        {{FileKind::ServerAttributes, 1}, *world.serverAttributes},
        {{FileKind::Spawns, 0}, bytes.spawns},
        {{FileKind::ServerGates, 0}, bytes.serverGates},
        {{FileKind::ClientGates, 0}, bytes.clientGates},
    };

    for (const auto& [file, expected] : files)
    {
        const auto written = WriteDocumentFile(state, file);
        ASSERT_TRUE(written.HasValue());
        EXPECT_EQ(written.Value(), expected) << static_cast<int>(file.kind);
    }
}
} // namespace
