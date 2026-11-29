#pragma once

#include "Session/EditorSession.h"
#include "Session/Subscription.h"

#include <QDockWidget>
#include <QPointF>
#include <QtCore/qtmetamacros.h>

#include <vector>

class QCheckBox;
class QTableWidget;
class QTimer;
class QWidget;

namespace Client::Session
{
class ToolInput;
} // namespace Client::Session

namespace Client::Ui
{
class ProblemsDock final : public QDockWidget
{
    Q_OBJECT

public:
    ProblemsDock(Session::EditorSession& session, Session::ToolInput& input, QWidget* parent = nullptr);

signals:
    void FocusRequested(const QPointF& point);

private:
    void Refresh();
    void GoToProblem(int row);

    Session::EditorSession& m_session;
    QCheckBox* m_showOriginals;
    QTableWidget* m_table;
    QTimer* m_timer;
    std::vector<Session::Problem> m_rows;
    Session::Subscription m_subscription;
};
} // namespace Client::Ui
