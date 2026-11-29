#include "Ui/BrowserDock.h"

#include "Core/Expected.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"
#include "Session/EditorSession.h"
#include "Session/ToolInput.h"
#include "Session/ToolSettings.h"
#include "Tools/PaintTiles.h"
#include "Ui/QtConversions.h"
#include "editor/support/CopyOrigins.h"
#include "editor/ui/support/TestApplication.h"
#include "support/TemporaryFolder.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QByteArray>
#include <QLineEdit>
#include <QMimeData>
#include <QModelIndex>
#include <QSignalSpy>
#include <QString>
#include <QTabWidget>
#include <QTableView>
#include <QtTest/qtestmouse.h>
#include <QVariant>
#include <Qt>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <utility>

namespace
{
using Client::Session::EditorSession;
using Client::Session::ToolInput;
using Client::Ui::BrowserDock;

constexpr int ModelsTab = 0;
constexpr int TilesTab = 1;
constexpr int MonstersTab = 2;

class BrowserDockTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        Client::Tests::TestApplication();
        const auto origins = Client::Tests::CopyOrigins(m_folder.Path() / "originals");
        const auto model = origins.clientData / "Object1" / "Tree01.bmd";
        std::filesystem::create_directories(model.parent_path());
        std::ofstream(model).put('\0');

        auto session = EditorSession::Create(m_folder.Path() / "project", origins);
        ASSERT_TRUE(session.HasValue()) << session.Error().message;
        m_session = std::make_unique<EditorSession>(std::move(session).Value());
        m_input = std::make_unique<ToolInput>(*m_session);
        m_browser = std::make_unique<BrowserDock>(*m_session, *m_input);
        m_browser->resize(480, 400);
        m_browser->show();
        QApplication::processEvents();
    }

    QTabWidget& Tabs()
    {
        return *m_browser->findChild<QTabWidget*>();
    }

    QTableView& Table(int tab)
    {
        return *Tabs().widget(tab)->findChild<QTableView*>();
    }

    Client::Tests::TemporaryFolder m_folder{"browser-dock"};
    std::unique_ptr<EditorSession> m_session;
    std::unique_ptr<ToolInput> m_input;
    std::unique_ptr<BrowserDock> m_browser;
};

QModelIndex FindType(const QAbstractItemModel& model, int type)
{
    for (int row = 0; row < model.rowCount(); ++row)
    {
        const QModelIndex index = model.index(row, 0);
        if (index.data().toInt() == type)
        {
            return index;
        }
    }
    return {};
}

TEST_F(BrowserDockTest, FiltersTheMonstersByName)
{
    constexpr auto FirstMonster = 0;
    constexpr auto NameColumn = 1;
    Tabs().setCurrentIndex(MonstersTab);
    auto* const filter = Tabs().currentWidget()->findChild<QLineEdit*>();
    const auto& model = *Table(MonstersTab).model();
    const auto originalRows = model.rowCount();

    filter->setText(QString::fromLatin1("sPiDeR"));

    ASSERT_EQ(model.rowCount(), 2);
    EXPECT_GT(originalRows, model.rowCount());
    EXPECT_EQ(model.index(FirstMonster, NameColumn).data().toString(), QString::fromLatin1("Spider"));
    EXPECT_EQ(model.index(1, NameColumn).data().toString(), QString::fromLatin1("Hell Spider"));
}

TEST_F(BrowserDockTest, ModelsShowWhichArePresent)
{
    constexpr auto NameColumn = 1;
    constexpr auto PresentColumn = 2;
    const auto& model = *Table(ModelsTab).model();
    const QModelIndex existing = FindType(model, 0);
    const QModelIndex missing = FindType(model, 1);

    ASSERT_TRUE(existing.isValid());
    ASSERT_TRUE(missing.isValid());
    EXPECT_EQ(existing.siblingAtColumn(NameColumn).data().toString(), QString::fromLatin1("Tree01.bmd"));
    EXPECT_EQ(existing.siblingAtColumn(PresentColumn).data().toString(), QString::fromLatin1("Yes"));
    EXPECT_EQ(missing.siblingAtColumn(PresentColumn).data().toString(), QString::fromLatin1("No"));
    EXPECT_FALSE(missing.flags().testFlag(Qt::ItemIsDragEnabled));
}

TEST_F(BrowserDockTest, DoubleClickOnATileChoosesIt)
{
    constexpr int Tile = 1;
    Tabs().setCurrentIndex(TilesTab);
    QApplication::processEvents();
    auto& table = Table(TilesTab);
    const QModelIndex index = FindType(*table.model(), Tile);
    ASSERT_TRUE(index.isValid());
    const auto point = table.visualRect(index).center();
    QSignalSpy chosen(m_browser.get(), &BrowserDock::ToolChosen);

    QTest::mouseClick(table.viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QTest::mouseDClick(table.viewport(), Qt::LeftButton, Qt::NoModifier, point);

    EXPECT_EQ(m_input->Tool(), Client::Session::ToolKind::PaintTiles);
    EXPECT_EQ(m_input->Settings().tiles.tile, Tile);
    EXPECT_EQ(chosen.count(), 1);
}

TEST_F(BrowserDockTest, ADraggedModelCarriesItsType)
{
    const auto& model = *Table(ModelsTab).model();
    const QModelIndex index = FindType(model, 0);
    ASSERT_TRUE(index.flags().testFlag(Qt::ItemIsDragEnabled));
    const auto mime = std::unique_ptr<QMimeData>(model.mimeData({index}));
    ASSERT_NE(mime, nullptr);

    const auto format = QString::fromLatin1(Client::Ui::ModelMimeType);
    EXPECT_TRUE(mime->hasFormat(format));
    EXPECT_EQ(mime->data(format), QByteArray("0"));
}
} // namespace
