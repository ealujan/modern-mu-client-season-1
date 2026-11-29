#include "Ui/HistoryDock.h"

#include "Data/Terrain/TerrainObjects.h"
#include "Document/Document.h"
#include "Document/DocumentState.h"
#include "Document/ObjectCommands.h"
#include "Session/EditorSession.h"
#include "Tools/Brush.h"
#include "editor/ui/support/DockTestProject.h"

#include <QListWidget>
#include <QListWidgetItem>
#include <QPalette>
#include <QString>
#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <utility>

namespace
{
class HistoryDockTest : public Client::Tests::DockTestProject
{
protected:
    bool MoveFirst(float x)
    {
        constexpr std::uint8_t world = 1;
        auto object = session->State().worlds.at(world).objects->objects[0];
        object.position[0] = x;
        Client::Tools::ToolResult result(std::make_unique<Client::Document::SetObject>(world, 0, object));
        return session->Apply(std::move(result), {}).HasValue();
    }
};

TEST_F(HistoryDockTest, ListsUndoneEntriesToo)
{
    Client::Ui::HistoryDock dock(*session, *input);
    ASSERT_TRUE(MoveFirst(120.0f));
    ASSERT_TRUE(session->Undo());

    auto* list = dock.findChild<QListWidget*>(QStringLiteral("historyEntries"));
    ASSERT_NE(list, nullptr);
    ASSERT_EQ(list->count(), 1);
    EXPECT_EQ(list->item(0)->foreground().color(), list->palette().color(QPalette::Disabled, QPalette::Text));
}

TEST_F(HistoryDockTest, ClickingAnEntryGoesThere)
{
    Client::Ui::HistoryDock dock(*session, *input);
    ASSERT_TRUE(MoveFirst(120.0f));
    ASSERT_TRUE(MoveFirst(230.0f));
    ASSERT_TRUE(session->Undo());
    ASSERT_TRUE(session->Undo());
    auto* list = dock.findChild<QListWidget*>(QStringLiteral("historyEntries"));
    ASSERT_NE(list, nullptr);
    ASSERT_EQ(list->count(), 2);
    list->itemClicked(list->item(0));
    EXPECT_EQ(session->GetDocument().Position(), 1U);
    EXPECT_FLOAT_EQ(session->State().worlds.at(1).objects->objects[0].position[0], 120.0f);
}
} // namespace
