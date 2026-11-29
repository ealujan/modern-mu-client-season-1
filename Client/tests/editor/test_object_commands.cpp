#include "Document/ObjectCommands.h"

#include "Data/Terrain/TerrainObjects.h"
#include "Document/Document.h"
#include "editor/support/SmallInstall.h"
#include "editor/support/WrittenFiles.h"

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace
{
using Client::Data::Terrain::TerrainObject;
using Client::Document::Document;
using Client::Document::EraseObject;
using Client::Document::InsertObject;
using Client::Document::SetObject;
using Client::Tests::SmallInstall;
using Client::Tests::WrittenFiles;

constexpr std::uint32_t NanBits = 0x7FC00001;

TerrainObject Rock()
{
    return {.type = 7, .position = {300.0f, 400.0f, 150.0f}, .angle = {0.0f, 0.0f, 90.0f}, .scale = 2.0f};
}

const std::vector<TerrainObject>& Objects(const Document& document)
{
    return document.State().worlds.at(1).objects->objects;
}

TEST(ObjectCommandsTest, InsertRevertsToTheSameBytes)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    document.Execute(std::make_unique<InsertObject>(std::uint8_t{1}, 1, Rock()));

    ASSERT_EQ(Objects(document).size(), 3U);
    EXPECT_EQ(Objects(document)[1].type, 7);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(ObjectCommandsTest, EraseRevertsToTheSameBytes)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    document.Execute(std::make_unique<EraseObject>(std::uint8_t{1}, 0));

    ASSERT_EQ(Objects(document).size(), 1U);
    EXPECT_EQ(Objects(document)[0].type, 5);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(ObjectCommandsTest, SetRevertsToTheSameBytes)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    document.Execute(std::make_unique<SetObject>(std::uint8_t{1}, 1, Rock()));

    EXPECT_EQ(Objects(document)[1].scale, 2.0f);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(ObjectCommandsTest, SetKeepsTheBitsOfANan)
{
    auto state = SmallInstall();
    state.worlds.at(1).objects->objects[0].position[1] = std::bit_cast<float>(NanBits);
    Document document(std::move(state));

    document.Execute(std::make_unique<SetObject>(std::uint8_t{1}, 0, Rock()));
    document.Undo();

    EXPECT_EQ(std::bit_cast<std::uint32_t>(Objects(document)[0].position[1]), NanBits);
}
} // namespace
