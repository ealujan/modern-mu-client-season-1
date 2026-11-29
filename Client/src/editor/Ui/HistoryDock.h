#pragma once

#include "Session/Subscription.h"

#include <QDockWidget>

class QListWidget;
class QWidget;

namespace Client::Session
{
class EditorSession;
class ToolInput;
} // namespace Client::Session

namespace Client::Ui
{
class HistoryDock final : public QDockWidget
{
public:
    HistoryDock(Session::EditorSession& session, Session::ToolInput& input, QWidget* parent = nullptr);

private:
    void Refresh();

    Session::EditorSession& m_session;
    QListWidget* m_list;
    Session::Subscription m_subscription;
};
} // namespace Client::Ui
