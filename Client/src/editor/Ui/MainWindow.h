#pragma once

#include "Session/Subscription.h"

#include <QMainWindow>

#include <array>
#include <filesystem>
#include <memory>

class QAction;
class QActionGroup;
class QCloseEvent;
class QComboBox;
class QDockWidget;
class QLabel;
class QMenu;
class QWidget;

namespace Client::Project
{
struct ProjectError;
}

namespace Client::Session
{
class EditorSession;
class ToolInput;
} // namespace Client::Session

namespace Client::Ui
{
class InspectorDock;
class Prompts;
class TopViewWidget;

class MainWindow final : public QMainWindow
{
public:
    explicit MainWindow(QWidget* parent = nullptr);
    explicit MainWindow(std::unique_ptr<Prompts> prompts, QWidget* parent = nullptr);
    ~MainWindow() override;

    bool OpenProject(const std::filesystem::path& folder);
    [[nodiscard]] Session::EditorSession* GetSession();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void CreateFileMenu();
    void CreateEditMenu();
    void CreateViewMenu();
    void CreateWorldToolbar();
    void CreateStatusBar();
    void CreateProject();
    void ChooseProject();
    bool SaveProject();
    void ExportProject();
    void CommitInspectorEdit();
    bool ConfirmCloseProject();
    void SetProject(Session::EditorSession session);
    void CreateProjectDocks();
    void ClearProjectView();
    void RefreshActions();
    void RefreshWorld();
    void RefreshStatus();
    void ShowProjectError(const char* title, const Project::ProjectError& error);
    void WarnAboutStaleOriginals();

    std::unique_ptr<Prompts> m_prompts;
    std::unique_ptr<Session::EditorSession> m_session;
    std::unique_ptr<Session::ToolInput> m_input;
    Session::Subscription m_subscription;
    TopViewWidget* m_topView = nullptr;
    InspectorDock* m_inspector = nullptr;
    QAction* m_save = nullptr;
    QAction* m_export = nullptr;
    QAction* m_undo = nullptr;
    QAction* m_redo = nullptr;
    QAction* m_delete = nullptr;
    QAction* m_duplicate = nullptr;
    QMenu* m_viewMenu = nullptr;
    QActionGroup* m_viewModes = nullptr;
    QComboBox* m_worlds = nullptr;
    QLabel* m_coordinates = nullptr;
    std::array<QDockWidget*, 5> m_docks{};
};
} // namespace Client::Ui
