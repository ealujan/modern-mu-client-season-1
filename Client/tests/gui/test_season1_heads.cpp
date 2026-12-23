#include "Chat/BubblesView.h"
#include "Core/PixelSize.h"
#include "Gui/BubbleWindows.h"
#include "support/PortedBar.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/HeadDocuments.h"
#include "support/HudNoticeScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <cstddef>
#include <vector>

// season1's globos.rml and carteles.rml draw what the ported drawing of the heads drew (chat Task 11): each recorded
// state's quads (data/heads/quads.txt), with their colours and blends.
namespace Client::GameGui
{
namespace
{
std::filesystem::path DataOf(const char* name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / name;
}

class Season1HeadsTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::HeadArtSlots);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
};

TEST_F(Season1HeadsTest, EachLayerDrawsAsThePortedHeads)
{
    const std::vector<Tests::RecordedCase> quads = Tests::ReadRecordedCases(DataOf("quads.txt"));
    ASSERT_FALSE(quads.empty());
    std::size_t compared = 0;
    for (const Core::PixelSize screen : Tests::HudScreens)
    {
        Tests::HeadDocuments heads(screen);
        ASSERT_TRUE(heads.Opened());
        for (const Tests::HudState& state : Tests::HeadStates())
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            heads.Forget();
            static_cast<void>(Tests::DrawnHudState(state, screen, m_data, [this, &heads](Tests::HudScene& scene)
                                                   { heads.Install(scene, *m_art); }));
            const auto recorded = std::ranges::find_if(quads, [&](const Tests::RecordedCase& one)
                                                       { return one.name == state.name && one.screen == screen; });
            ASSERT_NE(recorded, quads.end());
            Tests::ExpectTheSameVertices(heads.drawn, recorded->vertices);
            compared += recorded->vertices.size();
        }
    }
    EXPECT_GT(compared, 0u);
}

// Two characters without a guild take the ally's colours (the original's same guild), under the mouse too.
TEST_F(Season1HeadsTest, BothWithoutAGuildArePaintedAsAllies)
{
    constexpr Core::PixelSize Screen{1024, 768};
    Tests::HeadDocuments heads(Screen);
    ASSERT_TRUE(heads.Opened());
    const Render::CanvasTransform on = Render::ScreenLayout::For(Screen).Transform(Render::Canvas::Projected);
    const auto drawnWith = [&](const char* kind, bool swapped)
    {
        Chat::BubblesView view;
        view.bubbles.push_back({.left = 10,
                                .top = 20,
                                .width = 60,
                                .shop = {},
                                .lines = {{.top = 20,
                                           .text = "Zorzal",
                                           .rows = 14,
                                           .textKind = "comun",
                                           .backgroundKind = kind,
                                           .prefixColumns = 30,
                                           .prefixKind = kind,
                                           .clampY = false,
                                           .swapped = swapped}},
                                .hovered = swapped});
        heads.windows->ShowTheBubbles(view, on);
        heads.documents.list.ClearCommands();
        heads.windows->DrawTheBubbles(on, heads.documents.list);
        return Tests::GuiVertices(heads.documents.list, heads.documents.store, *m_art);
    };
    for (const bool swapped : {false, true})
    {
        SCOPED_TRACE(swapped ? "swapped" : "plain");
        const auto ally = drawnWith("aliado", swapped);
        ASSERT_FALSE(ally.empty());
        EXPECT_NE(drawnWith("otro-gremio", swapped), ally) << "the colours do not show";
        Tests::ExpectTheSameVertices(drawnWith("sin-gremio-ambos", swapped), ally);
    }
}

// The heads move in every frame the camera or their owner does, and a change of the list the boxes are made from runs
// every one of their documents' expressions again: the places are a list of their own, which moving alone marks.
TEST_F(Season1HeadsTest, MovingTheHeadsMarksOnlyTheirPlaces)
{
    Chat::BubblesView bubbles;
    bubbles.bubbles.push_back({.left = 10, .top = 20, .width = 60, .shop = {}, .lines = {}, .hovered = false});
    bubbles.bubbles.back().lines.push_back({.top = 20,
                                            .text = "Zorzal",
                                            .rows = 14,
                                            .textKind = "comun",
                                            .backgroundKind = "otro",
                                            .prefixColumns = 0,
                                            .prefixKind = "otro",
                                            .clampY = false,
                                            .swapped = false});
    BubblesModel model;
    model.Fill(bubbles);
    static_cast<void>(model.Model().TakeChanged());
    bubbles.bubbles.back().left += 3;
    bubbles.bubbles.back().lines.back().top += 2;
    model.Fill(bubbles);
    EXPECT_EQ(model.Model().TakeChanged(), std::vector<std::string>{"places"});
    bubbles.bubbles.back().lines.back().text = "Hornero";
    model.Fill(bubbles);
    EXPECT_EQ(model.Model().TakeChanged(), std::vector<std::string>{"boxes"});

    PersonalShop::ShopSignsView signs;
    signs.signs.push_back(
        {.rows = {{.left = 10, .top = 20, .width = 60, .rows = 14, .text = "Arcos", .bold = false, .kind = "linea"}},
         .chosen = false});
    ShopSignsModel signModel;
    const Render::Color ink{};
    signModel.Fill(signs, ink, Render::BlendMode::Alpha);
    static_cast<void>(signModel.Model().TakeChanged());
    signs.signs.back().rows.back().left += 3;
    signModel.Fill(signs, ink, Render::BlendMode::Alpha);
    EXPECT_EQ(signModel.Model().TakeChanged(), std::vector<std::string>{"places"});
}

// A box moves, and one bubble goes and comes back: the document draws what a new one draws.
TEST_F(Season1HeadsTest, AMovedHeadIsDrawnAtItsNewPlace)
{
    constexpr Core::PixelSize Screen{1024, 768};
    const Render::CanvasTransform on = Render::ScreenLayout::For(Screen).Transform(Render::Canvas::Projected);
    const auto viewOf = [](int count, int left)
    {
        Chat::BubblesView view;
        for (int at = 0; at < count; ++at)
        {
            Chat::BubbleView bubble{
                .left = left, .top = 20 + 40 * at, .width = 60, .shop = {}, .lines = {}, .hovered = false};
            bubble.lines.push_back({.top = bubble.top,
                                    .text = at == 0 ? "Zorzal" : "Hornero",
                                    .rows = 14,
                                    .textKind = "comun",
                                    .backgroundKind = "otro",
                                    .prefixColumns = 0,
                                    .prefixKind = "otro",
                                    .clampY = false,
                                    .swapped = false});
            view.bubbles.push_back(std::move(bubble));
        }
        return view;
    };
    const auto drawnBy = [&](Tests::HeadDocuments& heads, const Chat::BubblesView& view)
    {
        heads.windows->ShowTheBubbles(view, on);
        heads.documents.list.ClearCommands();
        heads.windows->DrawTheBubbles(on, heads.documents.list);
        return Tests::GuiVertices(heads.documents.list, heads.documents.store, *m_art);
    };
    const std::array<std::pair<int, int>, 4> played{{{2, 10}, {2, 200}, {1, 90}, {2, 90}}};
    // What a new document draws of each, one host at a time (RmlUi has one state per process).
    std::vector<std::vector<Tests::DrawnVertex>> expected;
    for (const auto& [count, left] : played)
    {
        Tests::HeadDocuments fresh(Screen);
        ASSERT_TRUE(fresh.Opened());
        expected.push_back(drawnBy(fresh, viewOf(count, left)));
        ASSERT_FALSE(expected.back().empty());
    }
    Tests::HeadDocuments kept(Screen);
    ASSERT_TRUE(kept.Opened());
    for (std::size_t at = 0; at < played.size(); ++at)
    {
        SCOPED_TRACE(std::format("{} at {}", played[at].first, played[at].second));
        Tests::ExpectTheSameVertices(drawnBy(kept, viewOf(played[at].first, played[at].second)), expected[at]);
    }
}

// The signs draw in the colour and the blend the frame reaches them with: after the macro's gauge, with no bubble, the
// blend is off. No recorded state reaches them so.
TEST_F(Season1HeadsTest, TheSignsTakeTheBatchsBlendAndColour)
{
    constexpr Core::PixelSize Screen{1024, 768};
    Tests::HeadDocuments heads(Screen);
    ASSERT_TRUE(heads.Opened());
    PersonalShop::ShopSignsView view;
    view.signs.push_back(
        {.rows = {{.left = 10, .top = 20, .width = 60, .rows = 14, .text = "Arcos", .bold = false, .kind = "linea"}},
         .chosen = false});
    const Render::Color ink{.red = 0.0f, .green = 0.5f, .blue = 0.25f, .alpha = 1.0f};
    const Render::CanvasTransform on = Render::ScreenLayout::For(Screen).Transform(Render::Canvas::Projected);
    const std::vector<std::pair<Render::BlendMode, Render::GuiBlend>> blends{
        {Render::BlendMode::Opaque, Render::GuiBlend::Opaque}, {Render::BlendMode::Alpha, Render::GuiBlend::Alpha}};
    for (const auto& [blend, drawnAs] : blends)
    {
        heads.windows->ShowTheSigns(view, ink, blend, on);
        heads.documents.list.ClearCommands();
        heads.windows->DrawTheSigns(on, heads.documents.list);
        const auto drawn = Tests::GuiVertices(heads.documents.list, heads.documents.store, *m_art);
        ASSERT_FALSE(drawn.empty());
        for (const Tests::DrawnVertex& vertex : drawn)
        {
            EXPECT_EQ(vertex.blend, drawnAs);
            EXPECT_EQ(vertex.color, (std::array<std::uint32_t, 4>{std::bit_cast<std::uint32_t>(ink.red),
                                                                  std::bit_cast<std::uint32_t>(ink.green),
                                                                  std::bit_cast<std::uint32_t>(ink.blue),
                                                                  std::bit_cast<std::uint32_t>(ink.alpha)}));
        }
    }
}
} // namespace
} // namespace Client::GameGui
