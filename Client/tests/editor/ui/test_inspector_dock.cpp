#include "Ui/InspectorDock.h"

#include "Document/Document.h"
#include "Document/DocumentState.h"
#include "Project/ProjectManifest.h"
#include "Session/EditorSession.h"
#include "Session/ToolInput.h"
#include "Session/ToolSettings.h"
#include "Tools/Picking.h"
#include "editor/support/CopyOrigins.h"
#include "editor/ui/support/TestApplication.h"
#include "support/TemporaryFolder.h"

#include <QDoubleSpinBox>
#include <QMetaObject>
#include <QSpinBox>
#include <QString>
#include <gtest/gtest.h>

namespace
{
using Client::Project::Origins;
using Client::Session::EditorSession;
using Client::Session::ToolInput;
using Client::Session::ToolKind;
using Client::Tests::CopyOrigins;
using Client::Tests::TemporaryFolder;
using Client::Tools::PickedGate;
using Client::Tools::PickedObject;
using Client::Ui::InspectorDock;

class InspectorDockTest : public ::testing::Test
{
protected:
    InspectorDockTest()
    {
        Client::Tests::TestApplication();
    }

    TemporaryFolder m_temporary{"inspector"};
    Origins m_origins = CopyOrigins(m_temporary.Path() / "originals");
    EditorSession m_session = EditorSession::Create(m_temporary.Path() / "project", m_origins).Value();
    ToolInput m_input{m_session};
};

TEST_F(InspectorDockTest, BrushRadiusReachesTheToolInput)
{
    m_input.SetTool(ToolKind::Sculpt);
    InspectorDock inspector(m_session, m_input);
    auto* radius = inspector.findChild<QDoubleSpinBox*>(QStringLiteral("brushRadius"));
    ASSERT_NE(radius, nullptr);

    radius->setValue(456.0);

    EXPECT_EQ(m_input.Settings().sculpt.radius, 456.0f);
}

TEST_F(InspectorDockTest, EditingAnObjectsXIsOneCommand)
{
    m_session.Select({PickedObject{0}});
    InspectorDock inspector(m_session, m_input);
    auto* x = inspector.findChild<QDoubleSpinBox*>(QStringLiteral("objectX"));
    ASSERT_NE(x, nullptr);

    x->setValue(3123.0);
    EXPECT_TRUE(m_session.GetDocument().History().empty());
    ASSERT_TRUE(QMetaObject::invokeMethod(x, "editingFinished"));
    ASSERT_TRUE(QMetaObject::invokeMethod(x, "editingFinished"));

    EXPECT_EQ(m_session.State().worlds.at(m_session.ShownWorld()).objects->objects[0].position[0], 3123.0f);
    EXPECT_EQ(m_session.GetDocument().History().size(), 1U);
}

TEST_F(InspectorDockTest, ShowsNothingAfterTheSelectionGoes)
{
    ASSERT_TRUE(m_input.DropModel(0, {3100.0f, 3200.0f}).HasValue());
    InspectorDock inspector(m_session, m_input);
    ASSERT_NE(inspector.findChild<QDoubleSpinBox*>(QStringLiteral("objectX")), nullptr);

    ASSERT_TRUE(m_session.Undo());

    EXPECT_EQ(inspector.findChild<QDoubleSpinBox*>(QStringLiteral("objectX")), nullptr);
}

TEST_F(InspectorDockTest, AGatesFieldsAreBytes)
{
    m_session.Select({PickedGate{1}});
    ASSERT_EQ(m_session.GetSelection().size(), 1U);
    InspectorDock inspector(m_session, m_input);
    const auto* x = inspector.findChild<QSpinBox*>(QStringLiteral("serverGateX1"));
    ASSERT_NE(x, nullptr);

    EXPECT_EQ(x->minimum(), 0);
    EXPECT_EQ(x->maximum(), 255);
}
} // namespace
