#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// RCSS's transform in the plane: what an element draws, moved, turned and scaled about its origin.
namespace Client::Gui
{
namespace
{
constexpr std::string_view Path = "skins/propia/movida.rml";

// The test skin propia with one document more, `text`.
class WithTheMoved final : public ISkinFiles
{
public:
    std::string text;

    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        return path == Path ? std::optional(text) : m_files.Read(path);
    }

    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override
    {
        return path == Path ? std::optional<std::int64_t>(0) : m_files.Stamp(path);
    }

    [[nodiscard]] bool HasFolder(std::string_view path) const override
    {
        return m_files.HasFolder(path);
    }

private:
    FolderSkinFiles m_files{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
};

struct Bounds
{
    glm::vec2 min{std::numeric_limits<float>::max()};
    glm::vec2 max{std::numeric_limits<float>::lowest()};
};

// A box of 40 x 10 at 100, 50 with `style`, on the reference screen.
class GuiTransformTest : public testing::Test
{
protected:
    void Show(std::string_view style, std::string_view attribute = "", std::string_view after = "")
    {
        m_host.reset();
        m_skins.text = std::format("<rml><head><style>"
                                   "@keyframes corre {{ 0% {{ transform: translateX(0dp); }} "
                                   "100% {{ transform: translateX(40dp); }} }} "
                                   "@keyframes gira {{ 0% {{ transform: rotate(0deg); }} "
                                   "100% {{ transform: rotate(360deg); }} }} "
                                   "body {{ width: 640dp; height: 480dp; }} "
                                   "div {{ position: absolute; display: block; }} "
                                   "#caja {{ left: 100dp; top: 50dp; width: 40dp; height: 10dp; "
                                   "background-color: #ff0000; {} }} "
                                   "</style></head><body {}><div id=\"caja\"/>{}</body></rml>",
                                   style, attribute, after);
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = m_skins},
                                    Render::ReferenceScreen);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
        auto window = m_host->OpenDocument(Path);
        ASSERT_TRUE(window.HasValue()) << window.Error();
        m_window = window.Value();
        Draw();
    }

    void Draw()
    {
        const auto canvas = Render::ScreenLayout::For(Render::ReferenceScreen).Transform(Render::Canvas::Hud);
        m_host->Update();
        m_list.ClearCommands();
        m_host->Render(m_window, canvas, m_list);
    }

    [[nodiscard]] Bounds BoundsOf(std::size_t command) const
    {
        const Render::GuiDrawCommand& drawn = m_list.Commands()[command];
        Bounds bounds;
        for (const Render::GuiVertex& vertex : m_list.Vertices(drawn.mesh))
        {
            bounds.min = glm::min(bounds.min, vertex.position + drawn.translation);
            bounds.max = glm::max(bounds.max, vertex.position + drawn.translation);
        }
        return bounds;
    }

    void ExpectTheBoxAt(glm::vec2 min, glm::vec2 max) const
    {
        constexpr float Near = 0.001f;
        ASSERT_EQ(m_list.Commands().size(), 1u);
        const Bounds bounds = BoundsOf(0);
        EXPECT_NEAR(bounds.min.x, min.x, Near);
        EXPECT_NEAR(bounds.min.y, min.y, Near);
        EXPECT_NEAR(bounds.max.x, max.x, Near);
        EXPECT_NEAR(bounds.max.y, max.y, Near);
    }

    WithTheMoved m_skins;
    Tests::FakeTextureStore m_store;
    Tests::FakeClock m_clock;
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    // Outlives the host, which releases its meshes.
    Render::GuiDrawList m_list;
    std::unique_ptr<GuiHost> m_host;
    WindowId m_window{};
};

TEST_F(GuiTransformTest, AMoveIsInUnitsOrInPartsOfTheElement)
{
    Show("transform: translate(5dp, -7dp);");
    ExpectTheBoxAt({105.0f, 43.0f}, {145.0f, 53.0f});
    Show("transform: translateX(50%);");
    ExpectTheBoxAt({120.0f, 50.0f}, {160.0f, 60.0f});
}

TEST_F(GuiTransformTest, ATurnAndAScaleAreAboutTheMiddle)
{
    Show("transform: rotate(90deg);");
    ExpectTheBoxAt({115.0f, 35.0f}, {125.0f, 75.0f});
    Show("transform: scale(1.5);");
    ExpectTheBoxAt({90.0f, 47.5f}, {150.0f, 62.5f});
}

TEST_F(GuiTransformTest, WhatComesAfterIsNotMoved)
{
    Show("transform: translateX(50%);", "",
         "<div style=\"left: 10dp; top: 20dp; width: 5dp; height: 5dp; background-color: #00ff00;\"/>");
    ASSERT_EQ(m_list.Commands().size(), 2u);
    EXPECT_EQ(BoundsOf(1).min, glm::vec2(10.0f, 20.0f));
}

// In a document that joins its draws a moved one is joined where it goes, and a turned one is drawn by itself, in its
// place in the order.
TEST_F(GuiTransformTest, AJoinedDocumentMovesItToo)
{
    constexpr std::string_view Joined = "mu-merge=\"true\"";
    constexpr std::string_view Other =
        "<div style=\"left: 10dp; top: 20dp; width: 5dp; height: 5dp; background-color: #00ff00;\"/>";
    Show("transform: translateX(50%);", Joined, Other);
    ASSERT_EQ(m_list.Commands().size(), 1u);
    EXPECT_EQ(BoundsOf(0).min, glm::vec2(10.0f, 20.0f));
    EXPECT_EQ(BoundsOf(0).max, glm::vec2(160.0f, 60.0f));

    Show("transform: scale(0.5);", Joined, Other);
    ASSERT_EQ(m_list.Commands().size(), 2u);
    EXPECT_EQ(BoundsOf(0).min, glm::vec2(110.0f, 52.5f));
    EXPECT_EQ(BoundsOf(1).min, glm::vec2(10.0f, 20.0f));
}

TEST_F(GuiTransformTest, AnAnimationMovesItEveryFrame)
{
    using namespace std::chrono_literals;
    Show("animation: 1s linear corre;");
    float last = BoundsOf(0).min.x;
    for (int frame = 0; frame < 5; ++frame)
    {
        m_clock.Advance(50ms);
        Draw();
        ASSERT_EQ(m_list.Commands().size(), 1u);
        EXPECT_NEAR(BoundsOf(0).min.x - last, 2.0f, 0.01f);
        last = BoundsOf(0).min.x;
    }
}

// A move draws the same mesh elsewhere. A turn has one of its own, kept while it stays and released with the next or
// with its window.
TEST_F(GuiTransformTest, OnlyAnotherTurnMakesAnotherMesh)
{
    using namespace std::chrono_literals;
    Show("animation: 1s linear corre;");
    const Render::GuiMeshId moved = m_list.Commands()[0].mesh;
    m_clock.Advance(50ms);
    Draw();
    EXPECT_EQ(m_list.Commands()[0].mesh, moved);

    Show("animation: 1s linear gira;");
    m_clock.Advance(50ms);
    Draw();
    const Render::GuiMeshId turned = m_list.Commands()[0].mesh;
    Draw();
    EXPECT_EQ(m_list.Commands()[0].mesh, turned);
    m_clock.Advance(50ms);
    Draw();
    const Render::GuiMeshId next = m_list.Commands()[0].mesh;
    EXPECT_NE(next, turned);
    EXPECT_TRUE(m_list.Vertices(turned).empty());
    EXPECT_FALSE(m_list.Vertices(next).empty());

    m_host->Close(m_window);
    EXPECT_TRUE(m_list.Vertices(next).empty());
}

TEST_F(GuiTransformTest, ATransformWarnsOfNothing)
{
    Show("transform: scale(-1, 1);");
    ExpectTheBoxAt({100.0f, 50.0f}, {140.0f, 60.0f});
    EXPECT_TRUE(m_sink.lines.empty()) << m_sink.lines.front();
}
} // namespace
} // namespace Client::Gui
