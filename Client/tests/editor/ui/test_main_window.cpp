#include "Ui/MainWindow.h"

#include "Checks/FindingCodes.h"
#include "Document/Document.h"
#include "Document/DocumentState.h"
#include "Document/SpawnCommands.h"
#include "Project/Project.h"
#include "Project/ProjectManifest.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Session/EditorSession.h"
#include "Session/Selection.h"
#include "Tools/Brush.h"
#include "Tools/Picking.h"
#include "Ui/Prompts.h"
#include "editor/support/CopyOrigins.h"
#include "editor/ui/support/FakePrompts.h"
#include "editor/ui/support/TestApplication.h"
#include "support/TemporaryFolder.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QObject>
#include <QString>
#include <QtTest/qtestkeyboard.h>
#include <QWidget>
#include <Qt>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <string>
#include <utility>

namespace
{
using Client::Project::Origins;
using Client::Project::Project;
using Client::ServerData::MonsterSpawn;
using Client::Tests::FakePrompts;
using Client::Ui::MainWindow;

class MainWindowTest : public ::testing::Test
{
protected:
    MainWindowTest()
    {
        Client::Tests::TestApplication();
        auto fake = std::make_unique<FakePrompts>();
        prompts = fake.get();
        window = std::make_unique<MainWindow>(std::move(fake));
    }

    bool OpenProject()
    {
        origins = Client::Tests::CopyOrigins(temporary.Path() / "originals");
        return Project::Create(folder, origins).HasValue() && window->OpenProject(folder);
    }

    bool EditFirstSpawn(bool invalid = false)
    {
        auto& session = *window->GetSession();
        MonsterSpawn spawn = session.State().spawns.Sections()[0].spawns[0];
        if (invalid)
        {
            spawn.type = 999;
        }
        else
        {
            ++spawn.x;
        }
        Client::Tools::ToolResult edit(std::make_unique<Client::Document::SetSpawn>(0, 0, spawn));
        return session.Apply(std::move(edit), {}).HasValue();
    }

    QAction* Action(const QString& name)
    {
        return window->findChild<QAction*>(name);
    }

    QDoubleSpinBox* ShowObjectXEditor()
    {
        window->GetSession()->Select({Client::Tools::PickedObject{0}});
        window->show();
        window->activateWindow();
        QApplication::processEvents();
        return window->findChild<QDoubleSpinBox*>(QStringLiteral("objectX"));
    }

    Client::Tests::TemporaryFolder temporary{"main-window"};
    std::filesystem::path folder = temporary.Path() / "my-world";
    Origins origins;
    FakePrompts* prompts = nullptr;
    std::unique_ptr<MainWindow> window;
};

TEST_F(MainWindowTest, ShowsItsTitle)
{
    EXPECT_EQ(window->windowTitle(), QStringLiteral("MuRet World Editor"));
}

TEST_F(MainWindowTest, OpenShowsTheProjectInTheTitle)
{
    ASSERT_TRUE(OpenProject());

    EXPECT_EQ(window->windowTitle(), QStringLiteral("MuRet World Editor - my-world[*]"));
    EXPECT_FALSE(window->isWindowModified());
}

TEST_F(MainWindowTest, AnEditMarksTheTitle)
{
    ASSERT_TRUE(OpenProject());

    ASSERT_TRUE(EditFirstSpawn());

    EXPECT_TRUE(window->isWindowModified());
}

TEST_F(MainWindowTest, CloseAsksToSaveUnsavedChanges)
{
    ASSERT_TRUE(OpenProject());
    ASSERT_TRUE(EditFirstSpawn());
    window->show();

    EXPECT_FALSE(window->close());
    EXPECT_TRUE(window->isVisible());
    EXPECT_EQ(prompts->saveQuestions, 1U);

    prompts->saveChoice = Client::Ui::SaveChoice::Discard;
    EXPECT_TRUE(window->close());
    EXPECT_FALSE(window->isVisible());
    EXPECT_EQ(prompts->saveQuestions, 2U);
    EXPECT_FALSE(std::filesystem::exists(folder / "server/MonsterSetBase.txt"));
}

TEST_F(MainWindowTest, CloseCanSaveUnsavedChanges)
{
    ASSERT_TRUE(OpenProject());
    ASSERT_TRUE(EditFirstSpawn());
    window->show();

    prompts->saveChoice = Client::Ui::SaveChoice::Save;
    EXPECT_TRUE(window->close());
    EXPECT_EQ(prompts->saveQuestions, 1U);
    EXPECT_TRUE(std::filesystem::exists(folder / "server/MonsterSetBase.txt"));
}

TEST_F(MainWindowTest, OpeningAnotherProjectAsksToSaveFirst)
{
    ASSERT_TRUE(OpenProject());
    ASSERT_TRUE(EditFirstSpawn());
    const std::filesystem::path next = temporary.Path() / "another-world";
    ASSERT_TRUE(Project::Create(next, origins).HasValue());

    EXPECT_FALSE(window->OpenProject(next));
    EXPECT_EQ(prompts->saveQuestions, 1U);
    EXPECT_TRUE(window->isWindowModified());
    EXPECT_EQ(window->windowTitle(), QStringLiteral("MuRet World Editor - my-world[*]"));

    prompts->saveChoice = Client::Ui::SaveChoice::Save;
    EXPECT_TRUE(window->OpenProject(next));
    EXPECT_EQ(prompts->saveQuestions, 2U);
    EXPECT_EQ(window->windowTitle(), QStringLiteral("MuRet World Editor - another-world[*]"));
    EXPECT_TRUE(std::filesystem::exists(folder / "server/MonsterSetBase.txt"));
}

TEST_F(MainWindowTest, UndoIsDisabledWithNothingToUndo)
{
    ASSERT_TRUE(OpenProject());
    QAction* undo = Action(QStringLiteral("undoAction"));
    ASSERT_NE(undo, nullptr);
    EXPECT_FALSE(undo->isEnabled());

    ASSERT_TRUE(EditFirstSpawn());
    EXPECT_TRUE(undo->isEnabled());
    undo->trigger();
    EXPECT_FALSE(undo->isEnabled());
}

TEST_F(MainWindowTest, SaveSavesAndClearsTheMark)
{
    ASSERT_TRUE(OpenProject());
    ASSERT_TRUE(EditFirstSpawn());
    QAction* save = Action(QStringLiteral("saveAction"));
    ASSERT_NE(save, nullptr);

    save->trigger();

    EXPECT_FALSE(window->isWindowModified());
    EXPECT_TRUE(std::filesystem::exists(folder / "server/MonsterSetBase.txt"));
}

TEST_F(MainWindowTest, SaveShortcutCommitsTheFocusedInspectorEdit)
{
    ASSERT_TRUE(OpenProject());
    QDoubleSpinBox* x = ShowObjectXEditor();
    ASSERT_NE(x, nullptr);
    x->setFocus();
    ASSERT_TRUE(x->hasFocus());
    x->selectAll();
    QTest::keyClicks(x, QStringLiteral("3123"));
    EXPECT_FALSE(window->GetSession()->HasUnsavedChanges());

    QTest::keyClick(x, Qt::Key_S, Qt::ControlModifier);

    const auto project = Project::Open(folder);
    ASSERT_TRUE(project.HasValue());
    const auto saved = project.Value().Load();
    ASSERT_TRUE(saved.HasValue());
    EXPECT_EQ(saved.Value().State().worlds.at(1).objects->objects[0].position[0], 3123.0f);
    EXPECT_FALSE(window->isWindowModified());
}

TEST_F(MainWindowTest, QuitShortcutAsksAboutTheFocusedInspectorEdit)
{
    ASSERT_TRUE(OpenProject());
    QDoubleSpinBox* x = ShowObjectXEditor();
    ASSERT_NE(x, nullptr);
    x->setFocus();
    ASSERT_TRUE(x->hasFocus());
    x->selectAll();
    QTest::keyClicks(x, QStringLiteral("3123"));
    EXPECT_FALSE(window->GetSession()->HasUnsavedChanges());

    QTest::keyClick(x, Qt::Key_Q, Qt::ControlModifier);

    EXPECT_EQ(prompts->saveQuestions, 1U);
    EXPECT_TRUE(window->isVisible());
    EXPECT_TRUE(window->isWindowModified());
}

TEST_F(MainWindowTest, AStaleOriginalIsWarnedAtOpen)
{
    ASSERT_TRUE(OpenProject());
    ASSERT_TRUE(EditFirstSpawn());
    ASSERT_TRUE(window->GetSession()->Save().HasValue());
    std::ofstream(origins.serverData / "MonsterSetBase.txt", std::ios::binary | std::ios::app) << "\r\n";

    ASSERT_TRUE(window->OpenProject(folder));

    ASSERT_EQ(prompts->warnings.size(), 1U);
    EXPECT_TRUE(prompts->warnings.front().message.find("MonsterSetBase.txt") != std::string::npos);
}

TEST_F(MainWindowTest, ExportShowsTheNewErrorsInsteadOfWriting)
{
    ASSERT_TRUE(OpenProject());
    ASSERT_TRUE(EditFirstSpawn(true));
    const std::filesystem::path out = temporary.Path() / "out";
    prompts->exportFolder = out;
    QAction* exportAction = Action(QStringLiteral("exportAction"));
    ASSERT_NE(exportAction, nullptr);

    exportAction->trigger();

    ASSERT_EQ(prompts->errors.size(), 1U);
    EXPECT_TRUE(prompts->errors.front().message.find(Client::Checks::Codes::SpawnTypeUnknown) != std::string::npos);
    EXPECT_FALSE(std::filesystem::exists(out));
}

TEST_F(MainWindowTest, OnlyNewOpenAndQuitWithoutAProject)
{
    EXPECT_TRUE(Action(QStringLiteral("newProjectAction"))->isEnabled());
    EXPECT_TRUE(Action(QStringLiteral("openProjectAction"))->isEnabled());
    EXPECT_TRUE(Action(QStringLiteral("quitAction"))->isEnabled());

    EXPECT_FALSE(Action(QStringLiteral("saveAction"))->isEnabled());
    EXPECT_FALSE(Action(QStringLiteral("exportAction"))->isEnabled());
    EXPECT_FALSE(Action(QStringLiteral("undoAction"))->isEnabled());
    EXPECT_FALSE(Action(QStringLiteral("redoAction"))->isEnabled());
    EXPECT_FALSE(Action(QStringLiteral("deleteAction"))->isEnabled());
    EXPECT_FALSE(Action(QStringLiteral("duplicateAction"))->isEnabled());
}

TEST_F(MainWindowTest, TheWorldsComboShowsAnotherWorld)
{
    ASSERT_TRUE(OpenProject());
    auto* worlds = window->findChild<QComboBox*>(QStringLiteral("worldsCombo"));
    ASSERT_NE(worlds, nullptr);
    EXPECT_EQ(worlds->currentText(), QStringLiteral("World 1"));
    const int worldSeven = worlds->findText(QStringLiteral("World 7"));
    ASSERT_GE(worldSeven, 0);

    worlds->setCurrentIndex(worldSeven);

    EXPECT_EQ(window->GetSession()->ShownWorld(), 7);
}
} // namespace
