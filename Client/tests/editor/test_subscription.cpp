#include "Session/Subscription.h"

#include "Project/ProjectManifest.h"
#include "Session/EditorSession.h"
#include "Session/Selection.h"
#include "Tools/Picking.h"
#include "editor/support/CopyOrigins.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <utility>
#include <vector>

namespace
{
using Client::Project::Origins;
using Client::Session::EditorSession;
using Client::Session::Event;
using Client::Session::EventKind;
using Client::Session::Selection;
using Client::Session::Subscription;
using Client::Tests::CopyOrigins;
using Client::Tests::TemporaryFolder;
using Client::Tools::PickedObject;

class SubscriptionTest : public ::testing::Test
{
protected:
    EditorSession Created()
    {
        return EditorSession::Create(m_temporary.Path() / "project", m_origins).Value();
    }

    TemporaryFolder m_temporary{"subscription"};
    Origins m_origins = CopyOrigins(m_temporary.Path() / "originals");
};

TEST_F(SubscriptionTest, AListenerHearsEachEvent)
{
    EditorSession session = Created();
    std::vector<EventKind> heard;
    const Subscription subscription = session.Subscribe([&](const Event& event) { heard.push_back(event.kind); });

    session.Select({PickedObject{0}});
    session.ShowWorld(7);
    ASSERT_TRUE(session.Save().HasValue());

    EXPECT_EQ(heard, (std::vector{EventKind::Selection, EventKind::World, EventKind::Selection, EventKind::Saved}));
}

TEST_F(SubscriptionTest, ADestroyedSubscriptionHearsNothing)
{
    EditorSession session = Created();
    int heard = 0;
    {
        const Subscription subscription = session.Subscribe([&](const Event&) { ++heard; });
        session.ShowWorld(7);
    }
    session.ShowWorld(1);

    EXPECT_EQ(heard, 1);
}

TEST_F(SubscriptionTest, ASubscriptionOutlivesItsSession)
{
    Subscription subscription;
    {
        EditorSession session = Created();
        subscription = session.Subscribe([](const Event&) {});
    }
    subscription.Reset();
}

TEST_F(SubscriptionTest, MoveAssignmentUnsubscribesTheOldListener)
{
    EditorSession session = Created();
    int first = 0;
    int second = 0;
    Subscription firstSubscription = session.Subscribe([&](const Event&) { ++first; });
    Subscription secondSubscription = session.Subscribe([&](const Event&) { ++second; });

    firstSubscription = std::move(secondSubscription);
    secondSubscription.Reset();
    session.ShowWorld(7);

    EXPECT_EQ(first, 0);
    EXPECT_EQ(second, 1);
}

TEST_F(SubscriptionTest, AListenerMayUnsubscribeItselfAndAnotherListener)
{
    EditorSession session = Created();
    Subscription first;
    Subscription second;
    int calls = 0;
    first = session.Subscribe(
        [&calls, &first, &second](const Event&)
        {
            first.Reset();
            second.Reset();
            ++calls;
        });
    second = session.Subscribe([&calls](const Event&) { calls += 100; });

    session.ShowWorld(7);
    session.ShowWorld(1);

    EXPECT_EQ(calls, 1);
}

TEST_F(SubscriptionTest, AListenerMayChangeSelectionDuringAnEvent)
{
    EditorSession session = Created();
    const Subscription first = session.Subscribe(
        [&](const Event& event)
        {
            if (event.kind == EventKind::World)
            {
                session.Select({PickedObject{0}});
            }
        });
    std::vector<EventKind> heard;
    const Subscription second = session.Subscribe([&](const Event& event) { heard.push_back(event.kind); });

    session.ShowWorld(7);

    EXPECT_EQ(heard, (std::vector{EventKind::World, EventKind::Selection}));
    EXPECT_EQ(session.GetSelection(), Selection{PickedObject{0}});
}
} // namespace
