
#include "Core/PixelSize.h"
#include "Guild/GuildState.h"
#include "Guild/GuildView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/GuildDocuments.h"
#include "support/GuildScenes.h"
#include "support/ScopedInterfaceScale.h"
#include "support/PartyDocuments.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <algorithm>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <cstdint>

// season1's guild documents against the ported drawing (social Task 6): each piece, drawn by the HUD's function with
// the documents' ports, gives the quads the ported drawing gave, with the colors, the art and the blends, and leaves
// the batch as it did, as recorded before the drawing was deleted (data/guild/quads.txt and handoff.txt); the windows
// lie where the game stood them with the layouts the steps had.
namespace Client::GameGui
{
namespace
{
using Tests::GuildCase;
using Tests::GuildPiece;
using Tests::GuildScene;
using Tests::RecordedCase;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr Core::PixelSize Hd900{1600, 900};

std::filesystem::path GuildData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "guild" / name;
}

class Season1GuildTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::GuildArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(GuildData("quads.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_quads.emplace(std::move(key), std::move(recorded));
        }
        for (RecordedCase& recorded : Tests::ReadRecordedCases(GuildData("handoff.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_handOffs.emplace(std::move(key), recorded.handOff);
        }
        ASSERT_FALSE(m_quads.empty());
    }

    static std::string Key(Core::PixelSize screen, std::string_view name)
    {
        return std::format("{}x{} {}", screen.width, screen.height, name);
    }

    // Each state whose piece `drawn` says a document draws, on `screen`, against the recorded ported drawing.
    void ExpectThePiecesOn(Core::PixelSize screen, const std::function<bool(GuildPiece)>& drawn)
    {
        Tests::GuildDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        std::size_t compared = 0;
        for (const GuildCase& state : Tests::GuildStates)
        {
            if (!drawn(state.piece))
                continue;
            const std::string key = Key(screen, std::format("{} {}", state.name, Tests::PieceName(state.piece)));
            SCOPED_TRACE(key);
            GuildScene scene(m_data);
            scene.sprites.Begin(screen);
            state.setUp(scene);
            const Guild::GuildPorts ports = windows.Ports(scene);
            scene.Guild().ports = &ports;
            windows.documents.list.ClearCommands();
            Tests::DrawTheGuildPiece(scene, state);
            scene.Guild().ports = nullptr;
            const auto quads = m_quads.find(key);
            const auto handOff = m_handOffs.find(key);
            ASSERT_NE(quads, m_quads.end());
            ASSERT_NE(handOff, m_handOffs.end());
            Tests::ExpectTheSameVertices(windows.Vertices(*m_art), quads->second.vertices);
            EXPECT_EQ(Tests::HandOffOf(scene.sprites), handOff->second);
            EXPECT_TRUE(scene.sprites.Vertices().empty());
            ++compared;
        }
        Tests::ExpectNoWarning(windows.documents.sink);
        EXPECT_GT(compared, 0U);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_quads;
    std::map<std::string, Tests::BatchHandOff, std::less<>> m_handOffs;
};

// Every state at both sizes: the same vertices, colors, art and blends as the ported drawing, and the batch left as it
// left it for the next piece.
TEST_F(Season1GuildTest, EachLayerDrawsAsThePortedGuild)
{
    const auto drawn = [](GuildPiece) { return true; };
    ExpectThePiecesOn(Xga, drawn);
    ExpectThePiecesOn(FullHd, drawn);
}

// The views a state's HUD function showed, kept.
struct Kept
{
    std::optional<Guild::GuildWindowView> window;
    std::optional<Guild::SecondGuildView> create;
    std::optional<Guild::GuildPositionsView> positions;
};

class Season1GuildPlaceTest : public Season1GuildTest
{
protected:
    // What the HUD showed for the states `names`, on `screen`.
    Kept ViewsOf(Core::PixelSize screen, const std::vector<std::string_view>& names)
    {
        Kept kept;
        for (const std::string_view name : names)
        {
            const auto state = std::ranges::find(Tests::GuildStates, name, &GuildCase::name);
            if (state == Tests::GuildStates.end())
            {
                ADD_FAILURE() << name;
                continue;
            }
            GuildScene scene(m_data);
            scene.sprites.Begin(screen);
            state->setUp(scene);
            Guild::GuildPorts ports;
            ports.show = [&kept](Guild::GuildLayer, const Guild::GuildViews& views)
            {
                if (views.window != nullptr)
                    kept.window = *views.window;
                if (views.create != nullptr)
                    kept.create = *views.create;
                if (views.positions != nullptr)
                    kept.positions = *views.positions;
            };
            scene.Guild().ports = &ports;
            Tests::DrawTheGuildPiece(scene, *state);
            scene.Guild().ports = nullptr;
        }
        return kept;
    }

    // Each of the three windows shown with `shown`, then asked its place with only its corner, tab and page, as `asked`
    // has them: the documents draw the same.
    void ExpectAskingToKeepTheDrawing(Tests::GuildDocuments& windows, const Kept& shown, const Kept& asked)
    {
        ASSERT_TRUE(shown.window.has_value() && asked.window.has_value());
        ASSERT_TRUE(shown.create.has_value() && asked.create.has_value());
        ASSERT_TRUE(shown.positions.has_value() && asked.positions.has_value());
        Guild::GuildWindowView window;
        window.x = asked.window->x;
        window.y = asked.window->y;
        window.tab = asked.window->tab;
        window.inGuild = asked.window->inGuild;
        Guild::SecondGuildView create;
        create.x = asked.create->x;
        create.y = asked.create->y;
        create.page = asked.create->page;
        Guild::GuildPositionsView positions;
        positions.x = asked.positions->x;
        positions.y = asked.positions->y;
        ExpectTheSameDrawing(windows, Guild::GuildLayer::Window, {.window = &*shown.window}, {.window = &window});
        ExpectTheSameDrawing(windows, Guild::GuildLayer::Create, {.create = &*shown.create}, {.create = &create});
        ExpectTheSameDrawing(windows, Guild::GuildLayer::Positions, {.positions = &*shown.positions},
                             {.positions = &positions});
    }

    void ExpectAskingToKeepTheDrawing(Tests::GuildDocuments& windows, const Kept& kept)
    {
        ExpectAskingToKeepTheDrawing(windows, kept, kept);
    }

    void ExpectTheSameDrawing(Tests::GuildDocuments& windows, Guild::GuildLayer layer, const Guild::GuildViews& shown,
                              const Guild::GuildViews& asked)
    {
        SCOPED_TRACE(static_cast<int>(layer));
        const Render::CanvasTransform on = Tests::CanvasFor(windows.screen, Tests::CanvasOfLayer(layer));
        const auto drawn = [this, &windows, layer, &on]
        {
            windows.documents.list.ClearCommands();
            windows.guild->Draw(layer, on, windows.documents.list);
            return windows.Vertices(*m_art);
        };
        windows.guild->Show(layer, shown, on);
        const std::vector<Tests::DrawnVertex> before = drawn();
        ASSERT_FALSE(before.empty());
        ASSERT_TRUE(windows.guild->Place(layer, asked, on).has_value());
        Tests::ExpectTheSameVertices(drawn(), before);
    }

    // The corner (0x1c2, 0) and the layouts the steps had, on the screen of `windows`.
    void ExpectTheOriginalsPlace(Tests::GuildDocuments& windows, const Kept& kept)
    {
        SCOPED_TRACE(std::format("{}x{}", windows.screen.width, windows.screen.height));
        const Render::CanvasTransform right = Tests::CanvasFor(windows.screen, Render::Canvas::Right);
        const Render::CanvasTransform hud = Tests::CanvasFor(windows.screen, Render::Canvas::Hud);
        ASSERT_TRUE(kept.window.has_value());
        ASSERT_TRUE(kept.create.has_value());
        ASSERT_TRUE(kept.positions.has_value());
        const std::optional<Guild::GuildPlace> window =
            windows.guild->Place(Guild::GuildLayer::Window, Guild::GuildViews{.window = &*kept.window}, right);
        ASSERT_TRUE(window.has_value());
        EXPECT_EQ(window->x, 0x1c2);
        EXPECT_EQ(window->y, 0);
        EXPECT_EQ(window->window, Guild::GuildLayout{});
        const std::optional<Guild::GuildPlace> create =
            windows.guild->Place(Guild::GuildLayer::Create, Guild::GuildViews{.create = &*kept.create}, right);
        ASSERT_TRUE(create.has_value());
        EXPECT_EQ(create->x, 0x1c2);
        EXPECT_EQ(create->y, 0);
        EXPECT_EQ(create->create, Guild::SecondGuildLayout{});
        const std::optional<Guild::GuildPlace> positions =
            windows.guild->Place(Guild::GuildLayer::Positions, Guild::GuildViews{.positions = &*kept.positions}, hud);
        ASSERT_TRUE(positions.has_value());
        EXPECT_EQ(positions->x, kept.positions->x);
        EXPECT_EQ(positions->y, kept.positions->y);
        EXPECT_EQ(positions->positions, Guild::GuildPositionsLayout{});
        Tests::ExpectNoWarning(windows.documents.sink);
    }

    static std::vector<std::string_view> TheNames()
    {
        return {"members-master", "page-question-guild", "positions-assistant"};
    }
};

TEST_F(Season1GuildPlaceTest, TheDocumentsLayoutIsTheOriginals)
{
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        Tests::GuildDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        ExpectTheOriginalsPlace(windows, ViewsOf(screen, TheNames()));
    }
}

TEST_F(Season1GuildPlaceTest, TheLayoutFollowsAResize)
{
    Tests::GuildDocuments windows(Xga);
    ASSERT_TRUE(windows.Opened());
    const Kept kept = ViewsOf(Xga, TheNames());
    ExpectTheOriginalsPlace(windows, kept);

    windows.documents.host->Resize(Hd900);
    windows.screen = Hd900;

    ExpectTheOriginalsPlace(windows, kept);
}

// A skin moves the mark editor's grid and palette but does not resize their cells: another size is warned about once
// and ignored.
TEST_F(Season1GuildPlaceTest, AResizedGridOrPaletteIsWarnedAboutOnceAndKeepsItsCells)
{
    Tests::GuiSkins skins;
    skins.Append("gremio.rcss", "#master-grid-zone { width: 150dp; height: 150dp; left: 60dp; } "
                                "#master-palette-zone { width: 200dp; }");
    Tests::GuildDocuments windows(FullHd, &skins);
    ASSERT_TRUE(windows.Opened());
    const Kept kept = ViewsOf(FullHd, {"page-name-four-colors"});
    ASSERT_TRUE(kept.create.has_value());
    const Render::CanvasTransform right = Tests::CanvasFor(FullHd, Render::Canvas::Right);
    for (int times = 0; times < 2; ++times)
    {
        const std::optional<Guild::GuildPlace> place =
            windows.guild->Place(Guild::GuildLayer::Create, Guild::GuildViews{.create = &*kept.create}, right);
        ASSERT_TRUE(place.has_value());
        const Guild::SecondGuildLayout original;
        // The grid moved right 10, and neither kept the zone's size.
        EXPECT_EQ(place->create.grid,
                  (Kernel::LayoutBox{60, original.grid.top, original.grid.width, original.grid.height}));
        EXPECT_EQ(place->create.palette, original.palette);
    }
    std::size_t gridLines = 0;
    std::size_t paletteLines = 0;
    for (const std::string& line : windows.documents.sink.lines)
    {
        gridLines += line.find("the zone \"grid\"") != std::string::npos ? 1U : 0U;
        paletteLines += line.find("the zone \"palette\"") != std::string::npos ? 1U : 0U;
    }
    EXPECT_EQ(gridLines, 1U);
    EXPECT_EQ(paletteLines, 1U);
}

TEST_F(Season1GuildPlaceTest, TheLayoutFollowsAnInterfaceSize)
{
    Tests::GuildDocuments windows(FullHd);
    ASSERT_TRUE(windows.Opened());
    const Kept kept = ViewsOf(FullHd, TheNames());
    ExpectTheOriginalsPlace(windows, kept);

    const Tests::ScopedInterfaceScale larger(150);
    windows.documents.host->Resize(FullHd);

    ExpectTheOriginalsPlace(windows, kept);
}

// A window asks its place before it has its texts and rows, in every frame: the documents keep the last ones
// meanwhile. Taking them out and writing them again cost most of the frame with the guild window open.
TEST_F(Season1GuildPlaceTest, AskingAPlaceKeepsTheTextsAndTheRows)
{
    Tests::GuildDocuments windows(Xga);
    ASSERT_TRUE(windows.Opened());
    ExpectAskingToKeepTheDrawing(windows, ViewsOf(Xga, TheNames()));
}

// The same when a skin moves the wrappers, so that the place is asked from a corner that is not the game's.
TEST_F(Season1GuildPlaceTest, AskingAMovedWindowsPlaceKeepsTheTextsAndTheRows)
{
    Tests::GuiSkins skins;
    skins.Append("gremio.rcss", "#guild { left: 300dp; } #master { left: 300dp; } #positions { left: 100dp; }");
    Tests::GuildDocuments windows(Xga, &skins);
    ASSERT_TRUE(windows.Opened());
    Kept kept = ViewsOf(Xga, TheNames());
    ASSERT_TRUE(kept.window.has_value());
    ASSERT_TRUE(kept.create.has_value());
    ASSERT_TRUE(kept.positions.has_value());
    const Kept games = kept;
    // Shown at the skin's corners, as the game shows them once it has their places.
    kept.window->x = 300;
    kept.create->x = 300;
    kept.positions->x = 100;
    ExpectAskingToKeepTheDrawing(windows, kept, games);
}

// The union list hangs from the notice list's height (Q-C1293): 100 before tab 0 was ever drawn and 80 after it. The
// documents keep its place where the data says (the layout's top and the height the fill read), and draw the list at
// it.
TEST_F(Season1GuildPlaceTest, TheUnionListStandsWhereTheDataSays)
{
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        Tests::GuildDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        const Kept before = ViewsOf(screen, {"union-before-tab-0"});
        const Kept after = ViewsOf(screen, {"union-after-tab-0"});
        ASSERT_TRUE(before.window.has_value());
        ASSERT_TRUE(after.window.has_value());
        constexpr std::int32_t UnionTop = 0x6e;
        constexpr std::int32_t NoticeBeforeTab0 = 100;
        constexpr std::int32_t NoticeAfterTab0 = 80;
        EXPECT_EQ(before.window->unionsBottom, UnionTop + NoticeBeforeTab0);
        EXPECT_EQ(after.window->unionsBottom, UnionTop + NoticeAfterTab0);
        // The list's frame is the base: its bottom is the base plus its height, and the zone's own top does not move.
        const Render::CanvasTransform right = Tests::CanvasFor(screen, Render::Canvas::Right);
        for (const Kept* kept : {&before, &after})
        {
            const std::optional<Guild::GuildPlace> place =
                windows.guild->Place(Guild::GuildLayer::Window, Guild::GuildViews{.window = &*kept->window}, right);
            ASSERT_TRUE(place.has_value());
            EXPECT_EQ(place->window.unionList.top, UnionTop);
            EXPECT_EQ(kept->window->unionsFrame.frame.top + kept->window->unionsFrame.frame.height,
                      kept->window->unionsBottom);
        }
        Tests::ExpectNoWarning(windows.documents.sink);
    }
}
} // namespace
} // namespace Client::GameGui
