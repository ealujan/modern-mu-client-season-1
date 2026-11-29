#include "Ui/HistoryDock.h"

#include "Document/Document.h"
#include "Session/EditorSession.h"
#include "Session/Subscription.h"

#include <QDockWidget>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPalette>
#include <QString>

#include <cstddef>

namespace Client::Ui
{
HistoryDock::HistoryDock(Session::EditorSession& session, Session::ToolInput&, QWidget* parent)
    : QDockWidget(QStringLiteral("History"), parent), m_session(session), m_list(new QListWidget(this))
{
    setObjectName(QStringLiteral("historyDock"));
    m_list->setObjectName(QStringLiteral("historyEntries"));
    setWidget(m_list);
    connect(m_list, &QListWidget::itemClicked, this,
            [this](QListWidgetItem* item) { m_session.GoTo(static_cast<std::size_t>(m_list->row(item)) + 1); });
    m_subscription = m_session.Subscribe(
        [this](const Session::Event& event)
        {
            if (event.kind == Session::EventKind::Document)
            {
                Refresh();
            }
        });
    Refresh();
}

void HistoryDock::Refresh()
{
    const auto& document = m_session.GetDocument();
    const auto history = document.History();
    const auto position = document.Position();
    m_list->clear();
    for (std::size_t index = 0; index < history.size(); ++index)
    {
        auto* row = new QListWidgetItem(QString::fromStdString(history[index]), m_list);
        if (index >= position)
        {
            row->setForeground(m_list->palette().color(QPalette::Disabled, QPalette::Text));
        }
    }
    if (position != 0)
    {
        m_list->setCurrentRow(static_cast<int>(position - 1));
    }
}
} // namespace Client::Ui
