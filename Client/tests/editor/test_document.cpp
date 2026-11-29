#include "Document/Document.h"

#include "Data/Terrain/TerrainObjects.h"
#include "Document/Command.h"
#include "Document/DocumentFile.h"
#include "Document/ObjectCommands.h"
#include "editor/support/SmallInstall.h"
#include "editor/support/WrittenFiles.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Client::Data::Terrain::TerrainObject;
using Client::Document::Command;
using Client::Document::CommandList;
using Client::Document::Document;
using Client::Document::DocumentFile;
using Client::Document::FileKind;
using Client::Document::InsertObject;
using Client::Document::SetObject;
using Client::Tests::SmallInstall;
using Client::Tests::WrittenFiles;

constexpr DocumentFile Objects{FileKind::Objects, 1};

TerrainObject Moved(const Document& document, float x)
{
    TerrainObject object = document.State().worlds.at(1).objects->objects[0];
    object.position[0] = x;
    return object;
}

float FirstX(const Document& document)
{
    return document.State().worlds.at(1).objects->objects[0].position[0];
}

TEST(DocumentTest, ExecuteAppliesAndUndoReverts)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    const auto change = document.Execute(std::make_unique<SetObject>(std::uint8_t{1}, 0, Moved(document, 1234.0f)));

    EXPECT_EQ(change.files, std::vector<DocumentFile>{Objects});
    EXPECT_EQ(FirstX(document), 1234.0f);
    ASSERT_TRUE(document.Undo().has_value());
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(DocumentTest, RedoAppliesAgain)
{
    Document document(SmallInstall());
    document.Execute(std::make_unique<SetObject>(std::uint8_t{1}, 0, Moved(document, 1234.0f)));
    document.Undo();

    const auto redone = document.Redo();

    ASSERT_TRUE(redone.has_value());
    EXPECT_EQ(redone->files, std::vector<DocumentFile>{Objects});
    EXPECT_EQ(FirstX(document), 1234.0f);
    EXPECT_EQ(document.Position(), 1U);
}

TEST(DocumentTest, ExecuteDropsTheRedoTail)
{
    Document document(SmallInstall());
    document.Execute(std::make_unique<SetObject>(std::uint8_t{1}, 0, Moved(document, 1234.0f)));
    document.Undo();

    document.Execute(std::make_unique<SetObject>(std::uint8_t{1}, 0, Moved(document, 99.0f)));

    EXPECT_FALSE(document.Redo().has_value());
    EXPECT_EQ(document.History().size(), 1U);
    EXPECT_EQ(FirstX(document), 99.0f);
}

TEST(DocumentTest, DropRedoForgetsWhatAnUndoLeft)
{
    Document document(SmallInstall());
    document.Execute(std::make_unique<SetObject>(std::uint8_t{1}, 0, Moved(document, 1234.0f)));
    ASSERT_TRUE(document.Undo().has_value());

    document.DropRedo();

    EXPECT_FALSE(document.Redo().has_value());
    EXPECT_TRUE(document.History().empty());
}

TEST(DocumentTest, UndoWithNothingToUndoIsEmpty)
{
    Document document(SmallInstall());

    EXPECT_FALSE(document.Undo().has_value());
    EXPECT_FALSE(document.Redo().has_value());
}

TEST(DocumentTest, ChangedNamesTheFilesUntilMarkSaved)
{
    Document document(SmallInstall());
    document.Execute(std::make_unique<SetObject>(std::uint8_t{1}, 0, Moved(document, 1234.0f)));

    EXPECT_EQ(document.Changed(), std::set<DocumentFile>{Objects});
    document.MarkSaved();
    EXPECT_TRUE(document.Changed().empty());
    document.Undo();
    EXPECT_EQ(document.Changed(), std::set<DocumentFile>{Objects});
}

TEST(DocumentTest, HistoryDescribesEachCommand)
{
    Document document(SmallInstall());
    document.Execute(std::make_unique<SetObject>(std::uint8_t{1}, 0, Moved(document, 1234.0f)));
    document.Execute(std::make_unique<InsertObject>(std::uint8_t{1}, 2, Moved(document, 5.0f)));
    document.Undo();

    EXPECT_EQ(document.History(), (std::vector<std::string>{"Change object 0 of World1", "Add object 2 to World1"}));
    EXPECT_EQ(document.Position(), 1U);
}

TEST(CommandListTest, RevertsInReverse)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());
    std::vector<std::unique_ptr<Command>> commands;
    commands.push_back(std::make_unique<InsertObject>(std::uint8_t{1}, 0, Moved(document, 5.0f)));
    commands.push_back(std::make_unique<SetObject>(std::uint8_t{1}, 0, Moved(document, 6.0f)));

    const auto change = document.Execute(std::make_unique<CommandList>(std::move(commands), "Two edits"));
    document.Undo();

    EXPECT_EQ(change.files, std::vector<DocumentFile>{Objects});
    EXPECT_EQ(WrittenFiles(document.State()), before);
    EXPECT_EQ(document.History(), std::vector<std::string>{"Two edits"});
}
} // namespace
