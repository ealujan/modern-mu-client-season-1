// The audit of step 6: over the scene only the documents draw (tests/support/GuiAudit.h) and --audit-gui's frame
// target, which takes out the rest (App/AuditFrameTarget.h).
#include "App/AuditFrameTarget.h"
#include "App/CommandLine.h"
#include "App/SkinBuild.h"
#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "support/CommandLineTesting.h"
#include "support/GuiAudit.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace
{
using namespace Client;
using namespace Client::Tests;

constexpr Render::TextureSlot Window{0x104};
constexpr Render::TextureSlot Sand{0x5c2};

FrameEvent Quad(std::optional<Render::TextureSlot> texture)
{
    FrameEvent event;
    event.texture = texture;
    return event;
}

std::vector<std::string> Found(const std::vector<FrameEvent>& events, std::size_t sceneEnd)
{
    RecordedFrame frame;
    frame.events = events;
    frame.sceneEnd = sceneEnd;
    return PortedDrawingAfterTheScene(frame,
                                      [](std::optional<Render::TextureSlot>) { return std::string("window art"); });
}

void DrawQuad(Render::SpriteBatch& sprites, Render::TextureSlot slot)
{
    sprites.Quad(Render::ScaledQuad(slot, 1.0f, 2.0f, 3.0f, 4.0f));
}

// The textures of the frame's quads, in order.
std::vector<std::optional<Render::TextureSlot>> TexturesOf(const RecordedFrame& frame)
{
    std::vector<std::optional<Render::TextureSlot>> textures;
    for (const FrameEvent& event : frame.events)
    {
        if (event.kind == FrameEvent::Kind::Quad)
            textures.push_back(event.texture);
    }
    return textures;
}

TEST(GuiAuditTest, APortedQuadAfterTheSceneIsFound)
{
    EXPECT_EQ(Found({Quad(Window)}, 0).size(), 1u);
    EXPECT_EQ(Found({Quad(std::nullopt)}, 0).size(), 1u);
}

TEST(GuiAuditTest, APortedTextAfterTheSceneIsFound)
{
    FrameEvent text;
    text.kind = FrameEvent::Kind::Text;
    text.text.text = "hola";

    const std::vector<std::string> found = Found({text}, 0);

    ASSERT_EQ(found.size(), 1u);
    EXPECT_NE(found.front().find("hola"), std::string::npos) << found.front();
}

// The digits' and the common dialogs' art, which the ported pieces shared with the old drawers.
TEST(GuiAuditTest, ArtThatThePortedPiecesSharedIsFound)
{
    EXPECT_EQ(
        Found({Quad(Render::TextureSlot{1}), Quad(Render::TextureSlot{0xfb}), Quad(Render::TextureSlot{0x651})}, 0)
            .size(),
        3u);
}

TEST(GuiAuditTest, TheSandsAreNotFound)
{
    EXPECT_TRUE(Found({Quad(Sand), Quad(Render::TextureSlot{0x5c3})}, 0).empty());
}

TEST(GuiAuditTest, WhatIsBeforeTheSceneEndIsNotFound)
{
    EXPECT_TRUE(Found({Quad(Window), Quad(std::nullopt)}, 2).empty());
}

TEST(GuiAuditTest, TheUiItemsAreNotFound)
{
    FrameEvent models;
    models.kind = FrameEvent::Kind::Models;
    FrameEvent documents;
    documents.kind = FrameEvent::Kind::GuiFlush;

    EXPECT_TRUE(Found({models, documents}, 0).empty());
}

TEST(GuiAuditTest, TheAuditTargetDropsThemAndLogsOnce)
{
    RecordingFrameTarget inner;
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    App::AuditFrameTarget audit(inner, log);

    for (int frame = 0; frame < 2; ++frame)
    {
        Render::Frame::SceneCanvas& canvas = audit.BeginFrame({});
        DrawQuad(canvas.sprites, Window);
        canvas.endScene();
        DrawQuad(canvas.sprites, Window);
        DrawQuad(canvas.sprites, Sand);
        canvas.flushSprites();
        DrawQuad(canvas.sprites, Window);
        DrawQuad(canvas.sprites, Sand);
        audit.Present();
    }

    const std::vector<std::optional<Render::TextureSlot>> left{Window, Sand, Sand};
    EXPECT_EQ(TexturesOf(inner.frames.front()), left);
    EXPECT_EQ(TexturesOf(inner.frames.back()), left);
    EXPECT_EQ(sink.lines.size(), 1u);
}

TEST(GuiAuditTest, AFrameWithoutASceneEndIsSaidOnce)
{
    RecordingFrameTarget inner;
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    App::AuditFrameTarget audit(inner, log);

    for (int frame = 0; frame < 2; ++frame)
    {
        DrawQuad(audit.BeginFrame({}).sprites, Window);
        audit.Present();
    }

    EXPECT_EQ(TexturesOf(inner.frames.back()).size(), 1u);
    EXPECT_EQ(sink.lines.size(), 1u);
}

TEST(GuiAuditTest, AReleaseBuildHasNoAuditOption)
{
    if constexpr (App::SkinFolderBuild)
        EXPECT_TRUE(Parsed({"--audit-gui"}).auditGui);
    else
        EXPECT_EQ(ExitOf({"--audit-gui"}).exitCode, App::UsageErrorExitCode);
    EXPECT_FALSE(Parsed({}).auditGui);
}
} // namespace
