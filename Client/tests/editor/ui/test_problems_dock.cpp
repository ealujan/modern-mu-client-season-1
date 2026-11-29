#include "Ui/ProblemsDock.h"

#include "Document/DocumentState.h"
#include "Document/SpawnCommands.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Session/EditorSession.h"
#include "Session/Selection.h"
#include "Tools/Brush.h"
#include "Tools/Picking.h"
#include "editor/ui/support/DockTestProject.h"

#include <QCheckBox>
#include <QSignalSpy>
#include <QString>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QtCore/qtestsupport_core.h>
#include <gtest/gtest.h>

#include <memory>
#include <utility>
#include <variant>

namespace
{
class ProblemsDockTest : public Client::Tests::DockTestProject
{
protected:
    bool CreateProblem()
    {
        auto spawn = session->State().spawns.Sections()[0].spawns[0];
        spawn.map = 0;
        spawn.type = 999;
        Client::Tools::ToolResult edit(std::make_unique<Client::Document::SetSpawn>(0, 0, spawn));
        return session->Apply(std::move(edit), {}).HasValue();
    }
};

TEST_F(ProblemsDockTest, ListsTheNewProblemsOnly)
{
    Client::Ui::ProblemsDock dock(*session, *input);
    auto* table = dock.findChild<QTableWidget*>(QStringLiteral("problemEntries"));
    ASSERT_NE(table, nullptr);
    EXPECT_EQ(table->rowCount(), 0);
}

TEST_F(ProblemsDockTest, TheCheckboxShowsTheOriginals)
{
    Client::Ui::ProblemsDock dock(*session, *input);
    auto* table = dock.findChild<QTableWidget*>(QStringLiteral("problemEntries"));
    auto* check = dock.findChild<QCheckBox*>(QStringLiteral("showOriginalProblems"));
    ASSERT_NE(table, nullptr);
    ASSERT_NE(check, nullptr);
    check->setChecked(true);
    EXPECT_GT(table->rowCount(), 0);
}

TEST_F(ProblemsDockTest, RefreshesAfterAnEdit)
{
    Client::Ui::ProblemsDock dock(*session, *input);
    auto* table = dock.findChild<QTableWidget*>(QStringLiteral("problemEntries"));
    ASSERT_NE(table, nullptr);
    ASSERT_TRUE(CreateProblem());
    EXPECT_EQ(table->rowCount(), 0);
    EXPECT_TRUE(QTest::qWaitFor([table] { return table->rowCount() > 0; }, 2500));
}

TEST_F(ProblemsDockTest, DoubleClickGoesToThePlace)
{
    Client::Ui::ProblemsDock dock(*session, *input);
    auto* table = dock.findChild<QTableWidget*>(QStringLiteral("problemEntries"));
    ASSERT_NE(table, nullptr);
    ASSERT_TRUE(CreateProblem());
    session->ShowWorld(7);
    ASSERT_TRUE(QTest::qWaitFor([table] { return table->rowCount() > 0; }, 2500));
    QSignalSpy centered(&dock, &Client::Ui::ProblemsDock::FocusRequested);
    table->cellDoubleClicked(0, 0);
    EXPECT_EQ(session->ShownWorld(), 1);
    ASSERT_EQ(session->GetSelection().size(), 1U);
    EXPECT_TRUE(std::holds_alternative<Client::Tools::PickedSpawn>(session->GetSelection().front()));
    EXPECT_EQ(centered.count(), 1);
}
} // namespace
