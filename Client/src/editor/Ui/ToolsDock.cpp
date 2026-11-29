#include "Ui/ToolsDock.h"

#include "Session/ToolInput.h"
#include "Session/ToolSettings.h"

#include <QDockWidget>
#include <QAction>
#include <QActionGroup>
#include <QKeySequence>
#include <QString>
#include <QtCore/qnamespace.h>
#include <QtCore/qtmetamacros.h>
#include <QToolBar>

#include <array>
#include <cstddef>

namespace Client::Ui
{
namespace
{
using Session::ToolKind;

struct ToolAction
{
    ToolKind tool;
    const char* name;
    const char* objectName;
    const char* key;
};

constexpr std::array Tools{
    ToolAction{ToolKind::Select, "Select", "toolSelect", "V"},
    ToolAction{ToolKind::Sculpt, "Sculpt", "toolSculpt", "H"},
    ToolAction{ToolKind::PaintTiles, "Paint tiles", "toolPaintTiles", "T"},
    ToolAction{ToolKind::PaintAttributes, "Paint attributes", "toolPaintAttributes", "A"},
    ToolAction{ToolKind::Objects, "Objects", "toolObjects", "O"},
    ToolAction{ToolKind::Spawns, "Spawns", "toolSpawns", "M"},
    ToolAction{ToolKind::Gates, "Gates", "toolGates", "G"},
};

} // namespace

ToolsDock::ToolsDock(Session::EditorSession&, Session::ToolInput& input, QWidget* parent)
    : QDockWidget(QStringLiteral("Tools"), parent), m_input(input)
{
    setObjectName(QStringLiteral("toolsDock"));
    auto* bar = new QToolBar(this);
    bar->setOrientation(Qt::Vertical);
    bar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    setWidget(bar);
    auto* group = new QActionGroup(this);
    group->setExclusive(true);
    for (std::size_t index = 0; index < Tools.size(); ++index)
    {
        const auto& tool = Tools[index];
        const auto name = QString::fromUtf8(tool.name);
        const auto key = QString::fromUtf8(tool.key);
        auto* action = bar->addAction(name);
        action->setObjectName(QString::fromUtf8(tool.objectName));
        action->setShortcut(QKeySequence(key));
        action->setToolTip(
            QStringLiteral("%1 (%2): %3").arg(name, key, QString::fromUtf8(Session::ToolHint(tool.tool))));
        action->setCheckable(true);
        group->addAction(action);
        m_tools[index] = action;
        connect(action, &QAction::triggered, this,
                [this, kind = tool.tool]
                {
                    m_input.SetTool(kind);
                    emit ToolChanged();
                });
    }
    Refresh();
}

void ToolsDock::Refresh()
{
    for (std::size_t index = 0; index < Tools.size(); ++index)
    {
        m_tools[index]->setChecked(Tools[index].tool == m_input.Tool());
    }
}
} // namespace Client::Ui
