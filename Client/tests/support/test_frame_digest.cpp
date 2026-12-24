#include "support/FrameDigest.h"

#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/GuiDrawList.h"
#include "Session/RuntimeStates.h"
#include "Ui/ChatLog.h"
#include "support/Fnv1a.h"
#include "support/RecordingFrameTarget.h"
#include "Chat/ChatRuntime.h"
#include "Ui/PanelRegistry.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace
{
using Client::Tests::DigestOf;
using Client::Tests::FrameDigest;
using Client::Tests::FrameEvent;
using Client::Tests::RecordedFrame;
using Client::Tests::RecordedGuiFlush;

RecordedFrame OneQuadAt(float x)
{
    RecordedFrame frame;
    FrameEvent quad;
    quad.vertices[0].x = x;
    frame.events.push_back(quad);
    return frame;
}

class FrameDigestTest : public ::testing::Test
{
protected:
    [[nodiscard]] FrameDigest Digest() const
    {
        return DigestOf(RecordedFrame{}, {}, 0, *m_world);
    }

    std::unique_ptr<Client::Kernel::WorldState> m_world = std::make_unique<Client::Kernel::WorldState>();
};

TEST_F(FrameDigestTest, DrawFollowsTheRecordedVertices)
{
    EXPECT_EQ(DigestOf(OneQuadAt(1.0f), {}, 0, *m_world).draw, DigestOf(OneQuadAt(1.0f), {}, 0, *m_world).draw);
    EXPECT_NE(DigestOf(OneQuadAt(1.0f), {}, 0, *m_world).draw, DigestOf(OneQuadAt(2.0f), {}, 0, *m_world).draw);
}

// The render scale's mark is not drawn: a frame digests the same with or without it.
TEST_F(FrameDigestTest, TheMarkLeavesTheDigestAlone)
{
    RecordedFrame marked = OneQuadAt(1.0f);
    marked.sceneEnd = 1;

    EXPECT_EQ(DigestOf(marked, {}, 0, *m_world), DigestOf(OneQuadAt(1.0f), {}, 0, *m_world));
}

// A frame whose GUI flush drew one mesh of two vertices, the first at x.
RecordedFrame OneGuiFlushAt(float x)
{
    Client::Render::GuiDrawList list;
    const Client::Render::GuiMeshId mesh =
        list.AddMesh({{.position = {x, 0.0f}, .color = {1.0f, 1.0f, 1.0f, 1.0f}, .uv = {0.0f, 0.0f}},
                      {.position = {1.0f, 1.0f}, .color = {1.0f, 1.0f, 1.0f, 1.0f}, .uv = {1.0f, 1.0f}}},
                     {0, 1, 0});
    list.Draw({.mesh = mesh,
               .translation = {2.0f, 3.0f},
               .texture = std::nullopt,
               .scissor = std::nullopt,
               .blend = Client::Render::GuiBlend::Alpha});
    RecordedFrame frame;
    frame.events.push_back(RecordedGuiFlush(list));
    return frame;
}

// The GUI's draw list is drawn: a bar quad that moves by one bit moves the digest.
TEST_F(FrameDigestTest, DrawFollowsTheGuiFlush)
{
    EXPECT_EQ(DigestOf(OneGuiFlushAt(1.0f), {}, 0, *m_world).draw, DigestOf(OneGuiFlushAt(1.0f), {}, 0, *m_world).draw);
    EXPECT_NE(DigestOf(OneGuiFlushAt(1.0f), {}, 0, *m_world).draw,
              DigestOf(OneGuiFlushAt(std::nextafter(1.0f, 2.0f)), {}, 0, *m_world).draw);
    EXPECT_NE(DigestOf(OneGuiFlushAt(1.0f), {}, 0, *m_world).draw, DigestOf(RecordedFrame{}, {}, 0, *m_world).draw);
}

// The canvas's flushGui records the commands it is about to clear; a flush with none records nothing.
TEST(RecordingFrameTargetGuiTest, FlushGuiRecordsTheCommandsAndTheirMeshes)
{
    Client::Tests::RecordingFrameTarget target;
    Client::Render::Frame::SceneCanvas& canvas = target.BeginFrame({});
    canvas.flushGui();
    const Client::Render::GuiMeshId mesh =
        canvas.gui.AddMesh({{.position = {5.0f, 6.0f}, .color = {0.5f, 0.25f, 1.0f, 1.0f}, .uv = {0.0f, 1.0f}}}, {0});
    canvas.gui.Draw({.mesh = mesh,
                     .translation = {1.0f, 2.0f},
                     .texture = std::nullopt,
                     .scissor = std::nullopt,
                     .blend = Client::Render::GuiBlend::Additive});
    canvas.flushGui();
    target.Present();

    ASSERT_EQ(target.frames.size(), 1u);
    ASSERT_EQ(target.frames[0].events.size(), 1u);
    const FrameEvent& event = target.frames[0].events[0];
    EXPECT_EQ(event.kind, FrameEvent::Kind::GuiFlush);
    ASSERT_EQ(event.guiCommands.size(), 1u);
    EXPECT_EQ(event.guiCommands[0].command.blend, Client::Render::GuiBlend::Additive);
    ASSERT_EQ(event.guiCommands[0].vertices.size(), 1u);
    EXPECT_EQ(event.guiCommands[0].vertices[0].position.x, 5.0f);
    EXPECT_EQ(event.guiCommands[0].indices, std::vector<std::uint32_t>{0});
}

TEST_F(FrameDigestTest, SentIsTheFnv1aOfTheBytes)
{
    const std::vector<std::byte> sent{std::byte{0xc1}, std::byte{0x04}, std::byte{0xf4}, std::byte{0x02}};

    EXPECT_EQ(DigestOf(RecordedFrame{}, sent, 0, *m_world).sent, Client::Tests::Fnv1a64(sent));
}

TEST_F(FrameDigestTest, KeepsTheRandomState)
{
    EXPECT_EQ(DigestOf(RecordedFrame{}, {}, 0x1234abcd, *m_world).randState, 0x1234abcdU);
}

TEST_F(FrameDigestTest, StateSkipsDeadActors)
{
    const FrameDigest before = Digest();
    m_world->Actors()[7].position.x = 500.0f;
    EXPECT_EQ(Digest().state, before.state);

    m_world->Actors()[7].alive = true;
    EXPECT_NE(Digest().state, before.state);
}

TEST_F(FrameDigestTest, StateFollowsTheOwnCharacterTheMapThePanelsAndTheChat)
{
    const auto changes = [this](auto change)
    {
        const FrameDigest before = Digest();
        change();
        return Digest().state != before.state;
    };

    EXPECT_TRUE(changes([this] { m_world->OwnCharacter().life = 70; }));
    EXPECT_TRUE(changes([this] { m_world->OwnCharacter().zen = 2000; }));
    EXPECT_TRUE(changes([this] { m_world->CurrentMap() = Client::Maps::MapId{0}; }));
    EXPECT_TRUE(changes([this] { m_world->Panels().inventory = 1; }));
    EXPECT_TRUE(changes(
        [this]
        {
            Client::Ui::ChatEntry entry;
            entry.text = "hello";
            m_world->States().chat.log.entries.push_front(entry);
        }));
}
} // namespace
