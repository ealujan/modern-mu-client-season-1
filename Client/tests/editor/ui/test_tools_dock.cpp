#include "Ui/ToolsDock.h"

#include "Session/ToolInput.h"
#include "Session/ToolSettings.h"
#include "editor/ui/support/DockTestProject.h"

#include <QAction>
#include <QKeySequence>
#include <QString>
#include <gtest/gtest.h>

namespace
{
using ToolsDockTest = Client::Tests::DockTestProject;

TEST_F(ToolsDockTest, ChoosingAToolTellsTheInput)
{
    Client::Ui::ToolsDock dock(*session, *input);
    auto* sculpt = dock.findChild<QAction*>(QStringLiteral("toolSculpt"));
    ASSERT_NE(sculpt, nullptr);
    sculpt->trigger();
    EXPECT_EQ(input->Tool(), Client::Session::ToolKind::Sculpt);
    EXPECT_TRUE(sculpt->isChecked());
}

TEST_F(ToolsDockTest, EachToolHasATooltipWithItsShortcut)
{
    Client::Ui::ToolsDock dock(*session, *input);
    const auto actions = dock.findChildren<QAction*>();
    int tools = 0;
    for (const auto* action : actions)
    {
        if (!action->objectName().startsWith(QStringLiteral("tool")))
        {
            continue;
        }
        ++tools;
        EXPECT_FALSE(action->shortcut().isEmpty());
        EXPECT_TRUE(action->toolTip().contains(action->shortcut().toString()));
    }
    EXPECT_EQ(tools, 7);
}
} // namespace
