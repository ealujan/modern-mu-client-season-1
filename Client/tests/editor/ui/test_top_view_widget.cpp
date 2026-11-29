#include "Ui/TopViewWidget.h"

#include "Core/Expected.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Data/Terrain/TerrainObjectsFile.h"
#include "Document/Document.h"
#include "Document/DocumentState.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"
#include "Session/EditorSession.h"
#include "Session/ToolInput.h"
#include "Session/ToolSettings.h"
#include "Tools/PaintTiles.h"
#include "Tools/Sculpt.h"
#include "Ui/QtConversions.h"
#include "editor/support/CopyOrigins.h"
#include "editor/support/WrittenFiles.h"
#include "editor/ui/support/TestApplication.h"
#include "support/TemporaryFolder.h"

#include <QApplication>
#include <QByteArray>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QImage>
#include <QMimeData>
#include <QMouseEvent>
#include <QPoint>
#include <QPointF>
#include <QPixmap>
#include <QSignalSpy>
#include <QString>
#include <QtTest/qtestmouse.h>
#include <QVariant>
#include <QWheelEvent>
#include <QWindow>
#include <Qt>
#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>

#include <array>
#include <filesystem>
#include <fstream>
#include <memory>
#include <utility>

namespace
{
using Client::Session::EditorSession;
using Client::Session::ToolInput;
using Client::Session::ToolKind;
using Client::Ui::TopViewWidget;

class TopViewWidgetTest : public ::testing::Test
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
        m_widget = std::make_unique<TopViewWidget>(*m_session, *m_input);
        m_widget->resize(384, 256);
        m_widget->show();
        QApplication::processEvents();
    }

    void WheelAt(const QPoint pixel)
    {
        QWheelEvent wheel(QPointF(pixel), QPointF(m_widget->mapToGlobal(pixel)), QPoint(), QPoint(0, 120), Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(m_widget.get(), &wheel);
    }

    void HoverAt(const QPoint pixel)
    {
        QTest::mouseMove(m_widget->windowHandle(), pixel);
    }

    Client::Tests::TemporaryFolder m_folder{"top-view-widget"};
    std::unique_ptr<EditorSession> m_session;
    std::unique_ptr<ToolInput> m_input;
    std::unique_ptr<TopViewWidget> m_widget;
};

TEST_F(TopViewWidgetTest, ADragSculptsOneStroke)
{
    m_input->SetTool(ToolKind::Sculpt);
    auto settings = m_input->Settings();
    settings.sculpt = {Client::Tools::SculptMode::Set, 400.0f, 1.0f, 220};
    m_input->SetSettings(settings);
    const auto before = Client::Tests::WrittenFiles(m_session->State());

    QTest::mousePress(m_widget->windowHandle(), Qt::LeftButton, Qt::NoModifier, QPoint(104, 90));
    QTest::mouseMove(m_widget->windowHandle(), QPoint(114, 90));
    QTest::mouseMove(m_widget->windowHandle(), QPoint(124, 90));
    QTest::mouseRelease(m_widget->windowHandle(), Qt::LeftButton, Qt::NoModifier, QPoint(134, 90));

    EXPECT_EQ(m_session->GetDocument().History().size(), 1u);
    EXPECT_NE(Client::Tests::WrittenFiles(m_session->State()), before);
    ASSERT_TRUE(m_session->Undo());
    EXPECT_EQ(Client::Tests::WrittenFiles(m_session->State()), before);
}

TEST_F(TopViewWidgetTest, AnInterruptedGrabEndsTheStrokeAndIgnoresHover)
{
    m_input->SetTool(ToolKind::Sculpt);
    auto settings = m_input->Settings();
    settings.sculpt = {Client::Tools::SculptMode::Set, 400.0f, 1.0f, 220};
    m_input->SetSettings(settings);
    const QPoint start(104, 90);
    const QPoint next(140, 90);
    const auto before = Client::Tests::WrittenFiles(m_session->State());
    QTest::mousePress(m_widget->windowHandle(), Qt::LeftButton, Qt::NoModifier, start);
    const auto afterPress = Client::Tests::WrittenFiles(m_session->State());
    EXPECT_NE(afterPress, before);

    QEvent ungrab(QEvent::UngrabMouse);
    QApplication::sendEvent(m_widget.get(), &ungrab);
    QMouseEvent hover(QEvent::MouseMove, QPointF(next), QPointF(m_widget->mapToGlobal(next)), Qt::NoButton,
                      Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(m_widget.get(), &hover);
    EXPECT_EQ(Client::Tests::WrittenFiles(m_session->State()), afterPress);
    EXPECT_FALSE(m_session->IsStroking());
    QTest::mouseRelease(m_widget->windowHandle(), Qt::LeftButton, Qt::NoModifier, next);

    QTest::mouseClick(m_widget->windowHandle(), Qt::LeftButton, Qt::NoModifier, next);
    EXPECT_EQ(m_session->GetDocument().Position(), 2u);
    ASSERT_TRUE(m_session->Undo());
    EXPECT_EQ(Client::Tests::WrittenFiles(m_session->State()), afterPress);
}

TEST_F(TopViewWidgetTest, WheelZoomsAtTheCursor)
{
    QSignalSpy hover(m_widget.get(), &TopViewWidget::HoveredCell);
    const QPoint cursor(104, 80);
    HoverAt(cursor);
    ASSERT_FALSE(hover.isEmpty());
    const auto cell = hover.takeLast();

    WheelAt(cursor);
    HoverAt(cursor);
    ASSERT_FALSE(hover.isEmpty());
    EXPECT_EQ(hover.takeLast(), cell);

    HoverAt(cursor + QPoint(60, 0));
    ASSERT_FALSE(hover.isEmpty());
    const int delta = hover.takeLast().at(0).toInt() - cell.at(0).toInt();
    EXPECT_GT(delta, 0);
    EXPECT_LT(delta, 60);
}

TEST_F(TopViewWidgetTest, HoverReportsTheCell)
{
    QSignalSpy hover(m_widget.get(), &TopViewWidget::HoveredCell);

    HoverAt(QPoint(81, 34));
    ASSERT_FALSE(hover.isEmpty());
    const auto inside = hover.takeLast();
    EXPECT_EQ(inside.at(0).toInt(), 17);
    EXPECT_EQ(inside.at(1).toInt(), 34);

    HoverAt(QPoint(40, 34));
    ASSERT_FALSE(hover.isEmpty());
    const auto outside = hover.takeLast();
    EXPECT_EQ(outside.at(0).toInt(), -1);
    EXPECT_EQ(outside.at(1).toInt(), -1);
}

TEST_F(TopViewWidgetTest, ADropOfAModelPlacesIt)
{
    const QPoint pixel(192, 128);
    const auto& world = m_session->State().worlds.at(m_session->ShownWorld());
    const auto count = world.objects->objects.size();
    QMimeData mime;
    mime.setData(QString::fromLatin1(Client::Ui::ModelMimeType), QByteArray("0"));
    QDragEnterEvent enter(pixel, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(m_widget.get(), &enter);
    ASSERT_TRUE(enter.isAccepted());

    QDropEvent drop(QPointF(pixel), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(m_widget.get(), &drop);

    ASSERT_TRUE(drop.isAccepted());
    ASSERT_EQ(world.objects->objects.size(), count + 1);
    const auto& placed = world.objects->objects.back();
    EXPECT_EQ(placed.type, 0);
    EXPECT_FLOAT_EQ(placed.position[0], 12800.0f);
    EXPECT_FLOAT_EQ(placed.position[1], 12800.0f);
}

TEST_F(TopViewWidgetTest, TheImageFollowsAnUndo)
{
    const QImage before = m_widget->grab().toImage();
    const auto& world = m_session->State().worlds.at(m_session->ShownWorld());
    const std::array path{glm::vec2(5500.0f, 5000.0f)};
    const Client::Tools::SculptBrush brush{Client::Tools::SculptMode::Set, 1100.0f, 1.0f, 200};
    ASSERT_TRUE(m_session->Apply(Client::Tools::Sculpt(world, brush, path), {}).HasValue());

    EXPECT_NE(m_widget->grab().toImage(), before);
    ASSERT_TRUE(m_session->Undo());
    EXPECT_EQ(m_widget->grab().toImage(), before);
}

TEST_F(TopViewWidgetTest, AnOverlayPreviewHighlightsAlphaVertices)
{
    HoverAt(QPoint(110, 60));
    const QImage before = m_widget->grab().toImage();

    auto settings = m_input->Settings();
    settings.tiles.layer = Client::Tools::TileLayer::Overlay;
    settings.tiles.radius = 20.0f;
    m_input->SetSettings(settings);
    m_input->SetTool(ToolKind::PaintTiles);

    EXPECT_NE(m_widget->grab().toImage(), before);
}

TEST_F(TopViewWidgetTest, MiddleDragPans)
{
    QSignalSpy hover(m_widget.get(), &TopViewWidget::HoveredCell);
    const QPoint cursor(114, 60);
    HoverAt(cursor);
    ASSERT_FALSE(hover.isEmpty());
    const auto before = hover.takeLast();

    QTest::mousePress(m_widget->windowHandle(), Qt::MiddleButton, Qt::NoModifier, cursor);
    QTest::mouseMove(m_widget->windowHandle(), cursor + QPoint(24, 9));
    QTest::mouseRelease(m_widget->windowHandle(), Qt::MiddleButton, Qt::NoModifier, cursor + QPoint(24, 9));
    HoverAt(cursor);

    ASSERT_FALSE(hover.isEmpty());
    const auto after = hover.takeLast();
    EXPECT_EQ(after.at(0).toInt(), before.at(0).toInt() - 24);
    EXPECT_EQ(after.at(1).toInt(), before.at(1).toInt() - 9);
    EXPECT_TRUE(m_session->GetDocument().History().empty());
}
} // namespace
