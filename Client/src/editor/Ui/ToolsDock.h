#pragma once

#include <QDockWidget>
#include <QtCore/qtmetamacros.h>

#include <array>

class QAction;
class QWidget;

namespace Client::Session
{
class EditorSession;
class ToolInput;
} // namespace Client::Session

namespace Client::Ui
{
class ToolsDock final : public QDockWidget
{
    Q_OBJECT

public:
    ToolsDock(Session::EditorSession& session, Session::ToolInput& input, QWidget* parent = nullptr);
    void Refresh();

signals:
    void ToolChanged();

private:
    Session::ToolInput& m_input;
    std::array<QAction*, 7> m_tools{};
};
} // namespace Client::Ui
