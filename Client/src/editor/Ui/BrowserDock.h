#pragma once

#include "Session/Subscription.h"

#include <QDockWidget>
#include <QtCore/qtmetamacros.h>

#include <cstdint>

class QModelIndex;
class QString;
class QTabWidget;
class QWidget;

namespace Client::Session
{
class EditorSession;
class ToolInput;
} // namespace Client::Session

namespace Client::Ui
{
class BrowserModels;
enum class BrowserKind : std::uint8_t;

class BrowserDock final : public QDockWidget
{
    Q_OBJECT

public:
    BrowserDock(Session::EditorSession& session, Session::ToolInput& input, QWidget* parent = nullptr);

Q_SIGNALS:
    void ToolChosen();

private:
    void AddTab(QTabWidget& tabs, BrowserModels& model, BrowserKind kind, const QString& title);
    void Choose(BrowserKind kind, const QModelIndex& index);

    Session::ToolInput& m_input;
    BrowserModels* m_models;
    BrowserModels* m_tiles;
    Session::Subscription m_subscription;
};
} // namespace Client::Ui
