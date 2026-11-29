#include "Ui/MainWindow.h"

#include "Checks/Finding.h"
#include "Core/PathText.h"
#include "Document/Document.h"
#include "Project/Export.h"
#include "Project/Project.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"
#include "Session/EditorSession.h"
#include "Session/Subscription.h"
#include "Session/ToolInput.h"
#include "TopView/Image.h"
#include "Ui/BrowserDock.h"
#include "Ui/HistoryDock.h"
#include "Ui/InspectorDock.h"
#include "Ui/ProblemsDock.h"
#include "Ui/Prompts.h"
#include "Ui/QtConversions.h"
#include "Ui/ToolsDock.h"
#include "Ui/TopViewWidget.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDockWidget>
#include <QKeySequence>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QObject>
#include <QPointF>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QString>
#include <QToolBar>
#include <QVariant>
#include <QWidget>
#include <Qt>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Client::Ui
{
namespace
{
QAction* AddAction(QMenu& menu, const QString& text, const QString& objectName, const QString& shortcut)
{
    QAction* action = menu.addAction(text);
    action->setObjectName(objectName);
    action->setShortcut(QKeySequence(shortcut));
    return action;
}

void AddViewMode(QMenu& menu, QActionGroup& group, const QString& text, const QString& shortcut, TopView::ViewMode mode)
{
    QAction* action = menu.addAction(text);
    group.addAction(action);
    action->setCheckable(true);
    action->setChecked(mode == TopView::ViewMode::Heights);
    action->setShortcut(QKeySequence(shortcut));
    action->setData(static_cast<int>(mode));
}

template <typename Dock>
Dock* AddDock(QMainWindow& window, QMenu& menu, Qt::DockWidgetArea area, Session::EditorSession& session,
              Session::ToolInput& input)
{
    auto dock = std::make_unique<Dock>(session, input, &window);
    window.addDockWidget(area, dock.get());
    menu.addAction(dock->toggleViewAction());
    return dock.release();
}

std::string DescribeFindings(const std::vector<Checks::Finding>& findings)
{
    std::string text;
    for (const Checks::Finding& finding : findings)
    {
        text += '\n';
        text += finding.code;
        text += ": ";
        text += finding.message;
    }
    return text;
}
} // namespace

MainWindow::MainWindow(QWidget* parent) : MainWindow(nullptr, parent) {}

MainWindow::MainWindow(std::unique_ptr<Prompts> prompts, QWidget* parent)
    : QMainWindow(parent), m_prompts(prompts ? std::move(prompts) : std::make_unique<QtPrompts>(this))
{
    setWindowTitle(QStringLiteral("MuRet World Editor"));
    CreateFileMenu();
    CreateEditMenu();
    CreateViewMenu();
    CreateWorldToolbar();
    CreateStatusBar();
    RefreshActions();
}

MainWindow::~MainWindow()
{
    ClearProjectView();
}

void MainWindow::CreateFileMenu()
{
    QMenu& menu = *menuBar()->addMenu(QStringLiteral("&File"));
    QAction* create =
        AddAction(menu, QStringLiteral("&New Project…"), QStringLiteral("newProjectAction"), QStringLiteral("Ctrl+N"));
    QAction* open = AddAction(menu, QStringLiteral("&Open Project…"), QStringLiteral("openProjectAction"),
                              QStringLiteral("Ctrl+O"));
    m_save = AddAction(menu, QStringLiteral("&Save"), QStringLiteral("saveAction"), QStringLiteral("Ctrl+S"));
    m_export = AddAction(menu, QStringLiteral("&Export…"), QStringLiteral("exportAction"), QStringLiteral("Ctrl+E"));
    menu.addSeparator();
    QAction* quit = AddAction(menu, QStringLiteral("&Quit"), QStringLiteral("quitAction"), QStringLiteral("Ctrl+Q"));
    connect(create, &QAction::triggered, this, &MainWindow::CreateProject);
    connect(open, &QAction::triggered, this, &MainWindow::ChooseProject);
    connect(m_save, &QAction::triggered, this, &MainWindow::SaveProject);
    connect(m_export, &QAction::triggered, this, &MainWindow::ExportProject);
    connect(quit, &QAction::triggered, this, &QWidget::close);
}

void MainWindow::CreateEditMenu()
{
    QMenu& menu = *menuBar()->addMenu(QStringLiteral("&Edit"));
    m_undo = AddAction(menu, QStringLiteral("&Undo"), QStringLiteral("undoAction"), QStringLiteral("Ctrl+Z"));
    m_redo = AddAction(menu, QStringLiteral("&Redo"), QStringLiteral("redoAction"), QStringLiteral("Ctrl+Y"));
    m_redo->setShortcuts({QKeySequence(QStringLiteral("Ctrl+Y")), QKeySequence(QStringLiteral("Ctrl+Shift+Z"))});
    menu.addSeparator();
    m_delete = AddAction(menu, QStringLiteral("&Delete"), QStringLiteral("deleteAction"), QStringLiteral("Delete"));
    m_duplicate =
        AddAction(menu, QStringLiteral("D&uplicate"), QStringLiteral("duplicateAction"), QStringLiteral("Ctrl+D"));

    connect(m_undo, &QAction::triggered, this, [this] { m_session->Undo(); });
    connect(m_redo, &QAction::triggered, this, [this] { m_session->Redo(); });
    connect(m_delete, &QAction::triggered, this,
            [this]
            {
                const auto result = m_input->DeleteSelection();
                if (!result.HasValue())
                {
                    m_prompts->ShowError("Delete Selection", ToolErrorText(result.Error()).toStdString());
                }
            });
    connect(m_duplicate, &QAction::triggered, this,
            [this]
            {
                const auto result = m_input->DuplicateSelection();
                if (!result.HasValue())
                {
                    m_prompts->ShowError("Duplicate Selection", ToolErrorText(result.Error()).toStdString());
                }
            });
}

void MainWindow::CreateViewMenu()
{
    m_viewMenu = menuBar()->addMenu(QStringLiteral("&View"));
    QMenu& menu = *m_viewMenu;
    m_viewModes = std::make_unique<QActionGroup>(&menu).release();
    AddViewMode(menu, *m_viewModes, QStringLiteral("&Heights"), QStringLiteral("F1"), TopView::ViewMode::Heights);
    AddViewMode(menu, *m_viewModes, QStringLiteral("&Tiles"), QStringLiteral("F2"), TopView::ViewMode::Tiles);
    AddViewMode(menu, *m_viewModes, QStringLiteral("&Attributes"), QStringLiteral("F3"), TopView::ViewMode::Attributes);
    AddViewMode(menu, *m_viewModes, QStringLiteral("&Server Attributes"), QStringLiteral("F4"),
                TopView::ViewMode::ServerAttributes);
    menu.addSeparator();
    connect(m_viewModes, &QActionGroup::triggered, this,
            [this](QAction* action) { m_topView->SetMode(static_cast<TopView::ViewMode>(action->data().toInt())); });
}

void MainWindow::CreateWorldToolbar()
{
    QToolBar* toolbar = addToolBar(QStringLiteral("Worlds"));
    auto worlds = std::make_unique<QComboBox>();
    m_worlds = worlds.get();
    m_worlds->setObjectName(QStringLiteral("worldsCombo"));
    m_worlds->setAccessibleName(QStringLiteral("World"));
    toolbar->addWidget(worlds.release());
    connect(m_worlds, &QComboBox::currentIndexChanged, this,
            [this](int index)
            {
                if (m_session && index >= 0)
                {
                    m_session->ShowWorld(static_cast<std::uint8_t>(m_worlds->itemData(index).toInt()));
                }
            });
}

void MainWindow::CreateStatusBar()
{
    auto coordinates = std::make_unique<QLabel>();
    m_coordinates = coordinates.get();
    statusBar()->addPermanentWidget(coordinates.release());
}

bool MainWindow::OpenProject(const std::filesystem::path& folder)
{
    if (!ConfirmCloseProject())
    {
        return false;
    }
    auto result = Session::EditorSession::Open(folder);
    if (!result.HasValue())
    {
        ShowProjectError("Open Project", result.Error());
        return false;
    }
    SetProject(std::move(result.Value()));
    return true;
}

Session::EditorSession* MainWindow::GetSession()
{
    return m_session.get();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!ConfirmCloseProject())
    {
        event->ignore();
        return;
    }
    QMainWindow::closeEvent(event);
}

void MainWindow::CreateProject()
{
    const auto request = m_prompts->ProjectToCreate();
    if (!request || !ConfirmCloseProject())
    {
        return;
    }
    auto result = Session::EditorSession::Create(request->folder, request->origins);
    if (!result.HasValue())
    {
        ShowProjectError("New Project", result.Error());
        return;
    }
    SetProject(std::move(result.Value()));
}

void MainWindow::ChooseProject()
{
    if (const auto folder = m_prompts->ProjectToOpen())
    {
        OpenProject(*folder);
    }
}

bool MainWindow::SaveProject()
{
    CommitInspectorEdit();
    const auto result = m_session->Save();
    if (!result.HasValue())
    {
        ShowProjectError("Save Project", result.Error());
        return false;
    }
    return true;
}

void MainWindow::ExportProject()
{
    CommitInspectorEdit();
    const auto folder = m_prompts->ExportFolder();
    if (!folder)
    {
        return;
    }
    const auto result = m_session->Export(*folder);
    if (!result.HasValue())
    {
        ShowProjectError("Export Project", result.Error());
        return;
    }
    if (!result.Value().warnings.empty())
    {
        m_prompts->ShowWarning("Export Warnings", DescribeFindings(result.Value().warnings));
    }
}

void MainWindow::CommitInspectorEdit()
{
    QWidget* focused = QApplication::focusWidget();
    if (m_inspector != nullptr && focused != nullptr && m_inspector->isAncestorOf(focused))
    {
        focused->clearFocus();
    }
}

bool MainWindow::ConfirmCloseProject()
{
    CommitInspectorEdit();
    if (!m_session || !m_session->HasUnsavedChanges())
    {
        return true;
    }
    const SaveChoice choice = m_prompts->AskToSave();
    return choice == SaveChoice::Discard || (choice == SaveChoice::Save && SaveProject());
}

void MainWindow::SetProject(Session::EditorSession session)
{
    ClearProjectView();
    m_input.reset();
    m_session = std::make_unique<Session::EditorSession>(std::move(session));
    m_input = std::make_unique<Session::ToolInput>(*m_session);
    auto topView = std::make_unique<TopViewWidget>(*m_session, *m_input);
    m_topView = topView.get();
    setCentralWidget(topView.release());
    connect(m_topView, &TopViewWidget::HoveredCell, this, [this](int x, int y)
            { m_coordinates->setText(x < 0 || y < 0 ? QString{} : QStringLiteral("x %1 y %2").arg(x).arg(y)); });
    connect(m_topView, &TopViewWidget::ToolFailed, this,
            [this](const QString& message) { m_prompts->ShowError("Tool Error", message.toStdString()); });
    m_topView->SetMode(static_cast<TopView::ViewMode>(m_viewModes->checkedAction()->data().toInt()));
    CreateProjectDocks();

    const QSignalBlocker blocker(m_worlds);
    m_worlds->clear();
    for (const std::uint8_t world : m_session->Worlds())
    {
        m_worlds->addItem(QStringLiteral("World %1").arg(static_cast<int>(world)), static_cast<int>(world));
    }
    setWindowTitle(
        QStringLiteral("MuRet World Editor - %1[*]").arg(ToQString(m_session->GetProject().Folder().filename())));
    m_subscription = m_session->Subscribe(
        [this](const Session::Event& event)
        {
            RefreshActions();
            RefreshStatus();
            if (event.kind == Session::EventKind::World)
            {
                RefreshWorld();
            }
        });
    RefreshWorld();
    RefreshActions();
    RefreshStatus();
    WarnAboutStaleOriginals();
}

void MainWindow::CreateProjectDocks()
{
    auto* tools = AddDock<ToolsDock>(*this, *m_viewMenu, Qt::LeftDockWidgetArea, *m_session, *m_input);
    auto* inspector = AddDock<InspectorDock>(*this, *m_viewMenu, Qt::RightDockWidgetArea, *m_session, *m_input);
    auto* browser = AddDock<BrowserDock>(*this, *m_viewMenu, Qt::BottomDockWidgetArea, *m_session, *m_input);
    auto* problems = AddDock<ProblemsDock>(*this, *m_viewMenu, Qt::BottomDockWidgetArea, *m_session, *m_input);
    auto* history = AddDock<HistoryDock>(*this, *m_viewMenu, Qt::BottomDockWidgetArea, *m_session, *m_input);
    m_inspector = inspector;
    m_docks = {tools, inspector, browser, problems, history};
    tabifyDockWidget(browser, problems);
    tabifyDockWidget(problems, history);
    browser->raise();

    const auto refreshTool = [this, tools, inspector]
    {
        tools->Refresh();
        inspector->RefreshTool();
        RefreshStatus();
        m_topView->update();
    };
    connect(tools, &ToolsDock::ToolChanged, this, refreshTool);
    connect(browser, &BrowserDock::ToolChosen, this, refreshTool);
    connect(problems, &ProblemsDock::FocusRequested, this,
            [this](const QPointF& position) { m_topView->CenterOn(ToGlm(position)); });
}

void MainWindow::ClearProjectView()
{
    m_subscription.Reset();
    m_inspector = nullptr;
    for (QDockWidget* dock : m_docks)
    {
        if (dock != nullptr)
        {
            m_viewMenu->removeAction(dock->toggleViewAction());
            removeDockWidget(dock);
            const std::unique_ptr<QDockWidget> previousDock(dock);
        }
    }
    m_docks = {};
    m_topView = nullptr;
    const std::unique_ptr<QWidget> previousView(takeCentralWidget());
}

void MainWindow::RefreshActions()
{
    const bool hasProject = m_session != nullptr;
    const std::size_t position = hasProject ? m_session->GetDocument().Position() : 0;
    m_save->setEnabled(hasProject);
    m_export->setEnabled(hasProject);
    m_undo->setEnabled(position > 0);
    m_redo->setEnabled(hasProject && position < m_session->GetDocument().History().size());
    m_delete->setEnabled(hasProject);
    m_duplicate->setEnabled(hasProject);
    m_viewModes->setEnabled(hasProject);
    m_worlds->setEnabled(hasProject);
    setWindowModified(hasProject && m_session->HasUnsavedChanges());
}

void MainWindow::RefreshWorld()
{
    const QSignalBlocker blocker(m_worlds);
    m_worlds->setCurrentIndex(m_worlds->findData(static_cast<int>(m_session->ShownWorld())));
    m_coordinates->clear();
}

void MainWindow::RefreshStatus()
{
    statusBar()->showMessage(QString::fromStdString(std::string(m_input->Hint())));
}

void MainWindow::ShowProjectError(const char* title, const Project::ProjectError& error)
{
    std::string message = error.message;
    if (!error.path.empty())
    {
        message += '\n';
        message += Core::PathText(error.path);
    }
    message += DescribeFindings(error.findings);
    m_prompts->ShowError(title, message);
}

void MainWindow::WarnAboutStaleOriginals()
{
    const auto& stale = m_session->StaleOriginals();
    if (stale.empty())
    {
        return;
    }
    std::string message = "The originals of these files have changed since the project saved its copies.";
    for (const Project::ProjectFile& file : stale)
    {
        message += '\n';
        message += file.relative;
    }
    m_prompts->ShowWarning("Stale Originals", message);
}
} // namespace Client::Ui
