#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Ui/TooltipView.h"
#include "Input/Key.h"
#include "Items/HudItems.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Protocol/Messenger/Letters.h"
#include "Render/CanvasTransform.h"
#include "Render/TextureSlot.h"
#include "Scenes/GameScene.h"
#include "Session/CharacterStepHooks.h"
#include "Tables/ItemCode.h"
#include "Tables/ItemRecord.h"
#include "Tooltips/GameTooltips.h"
#include "Tooltips/ItemHelpLevels.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/HelpScenes.h"
#include "support/InventoryScenes.h"
#include "support/ItemTooltipScenes.h"
#include "support/LinesInPieces.h"
#include "support/TooltipDocuments.h"
#include "support/TooltipScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The help overlays, recorded before they move (tooltips Task 7): each state's drawing, what each frame of the presses
// did, and what the stages around the helps get from the frame.
namespace
{
namespace Ui = Client::Ui;
namespace Tables = Client::Tables;
namespace Items = Client::Items;
namespace Kernel = Client::Kernel;
namespace Tooltips = Client::Tooltips;
using Client::Core::PixelSize;
using Client::Render::Canvas;
using Client::Tests::BatchHandOff;
using Client::Tests::Gesture;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;
using Client::Tests::TooltipDrawn;
using Client::Tests::TooltipState;

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "tooltips" / name;
}

constexpr std::string_view QuadsHeader =
    "tooltips Task 7, Step 1: the quads of each state of support/HelpScenes.h at 1024 x 768 and 1920 x 1080 (the item\n"
    "help also at 640, 800, 1280 and 2560 wide), as the stage \"overlays\" drew F1's helps and the item help and\n"
    "DrawTheLetterPortrait the portrait with its icon and help, with 0x5af090 (no document), with the batch's "
    "hand-off\n"
    "after each.";

constexpr std::string_view AfterHeader =
    "tooltips Task 7, Step 1: per help state and size, what the piece left besides its quads\n"
    "(support/TooltipScenes.h, AfterLine, with each drawn text's bytes in hex in draw order), then the item help's "
    "item\n"
    "and table (its item and the FNV-1a of its rows) and the set's label byte (support/HelpScenes.h, HelpTableOf).";

constexpr std::string_view PressesHeader =
    "tooltips Task 7, Step 3: each frame of the presses that show and hide the helps (test_help_scenes.cpp) at\n"
    "1920 x 1080, recorded before any help moved: the state after the step, the rand() after the draw with the texts\n"
    "it drew, the packets the GameServer got, and HelpProbe. The letters' lines were recorded again when the chat log\n"
    "began to cut its lines at spaces (chat Task 12): only the log's texts changed.";

constexpr std::string_view HandOffHeader =
    "tooltips Task 7, Step 2: the batch's hand-off around the helps at 1920 x 1080.\n"
    "Overlays: \"overlays-in\" is read from a real frame with a server notice when the notices' document draws, the\n"
    "last thing the stage \"messages\" (right before) does.\n"
    "No later stage has a seam that shows what the helps leave (the set label draws nothing and the cursor sets its\n"
    "own blend and colour before it draws), so \"overlays-out-N\" (the set label's \"in\") is derived by drawing mode\n"
    "N's help from \"overlays-in\" on a new TooltipScene, and \"cursor-in-N\" by running DrawTheSetLabel after it.\n"
    "Portrait: with two letters and both helps on, \"portrait-in\" is read from a real frame when the first letter's\n"
    "window draws its document, right before its portrait, and \"portrait-out\" when the second letter's does (what\n"
    "the first portrait's help left). \"help-in\" (after the icon) is derived: DrawTheLetterPortrait with the help "
    "off, run\n"
    "from \"portrait-in\" on a new TooltipScene, leaves what the icon leaves.";

// The states on the two screens, then the item help's layout states on the others.
struct HelpCase
{
    TooltipState state;
    PixelSize screen;
};

std::vector<HelpCase> Cases()
{
    std::vector<HelpCase> cases;
    for (const TooltipState& state : Client::Tests::HelpStates())
    {
        for (const PixelSize screen : Client::Tests::TooltipScreens)
            cases.push_back({state, screen});
    }
    for (const TooltipState& state : Client::Tests::HelpLayoutStates())
    {
        for (const PixelSize screen : Client::Tests::HelpLayoutScreens)
            cases.push_back({state, screen});
    }
    return cases;
}

// An after line without the texts drawn through the game's text drawer, which the document's do not go through.
std::string WithoutTexts(const std::string& line)
{
    const std::size_t from = line.find(" texts=");
    const std::size_t to = line.find(" item=");
    return from == std::string::npos || to == std::string::npos ? line : line.substr(0, from) + line.substr(to);
}

TooltipDrawn Drawn(const HelpCase& one)
{
    std::string table;
    TooltipDrawn drawn = Client::Tests::DrawnTooltip(one.state, one.screen,
                                                     [&](Client::Tests::TooltipScene& scene)
                                                     {
                                                         one.state.draw(scene);
                                                         table = Client::Tests::HelpTableOf(scene.world);
                                                     });
    drawn.after += " " + table;
    return drawn;
}

TEST(HelpStatesTest, TheRecordedHelpsAreTodays)
{
    std::vector<RecordedCase> quads;
    std::vector<std::string> after;
    for (const HelpCase& one : Cases())
    {
        SCOPED_TRACE(one.state.name);
        const TooltipDrawn drawn = Drawn(one);
        quads.push_back(drawn.quads);
        after.push_back(drawn.after);
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("helps-quads.txt"), quads, QuadsHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("helps-after.txt"), after, AfterHeader))
        ADD_FAILURE() << differ;
}

// Lesson 13: two states draw something different, unless one says it repeats the other (then it draws the same).
TEST(HelpStatesTest, NoTwoStatesAreTwins)
{
    const auto states = Client::Tests::HelpStates();
    std::vector<std::vector<Client::Tests::DrawnVertex>> drawn;
    for (const TooltipState& state : states)
    {
        SCOPED_TRACE(state.name);
        for (const PixelSize screen : Client::Tests::TooltipScreens)
            drawn.push_back(Drawn({state, screen}).quads.vertices);
    }
    const std::size_t sizes = Client::Tests::TooltipScreens.size();
    for (std::size_t one = 0; one < states.size(); ++one)
    {
        for (std::size_t other = one + 1; other < states.size(); ++other)
        {
            bool alike = true;
            for (std::size_t size = 0; size < sizes; ++size)
                alike = alike && drawn[one * sizes + size] == drawn[other * sizes + size];
            EXPECT_EQ(alike, states[other].sameAs == states[one].name)
                << states[one].name << " and " << states[other].name;
        }
    }
}

// Every state draws a box, and between them the item help's states give every column a table of the game has.
TEST(HelpStatesTest, TheStatesCoverTheHelps)
{
    std::set<std::size_t> columns;
    std::set<std::int32_t> modes;
    for (const TooltipState& state : Client::Tests::HelpStates())
    {
        SCOPED_TRACE(state.name);
        Client::Tests::TooltipScene scene({1024, 768});
        state.prepare(scene);
        state.draw(scene);
        EXPECT_EQ(scene.sprites.Vertices().empty(), state.name == "ayuda-alas-sin-ayuda");
        modes.insert(scene.world.Panels().overlayMode);
        if (scene.world.Panels().overlayMode != Ui::ItemHelpMode)
            continue;
        for (std::size_t column = 0; column < Tooltips::ItemHelpColumnCount; ++column)
        {
            if (scene.world.Hud().itemHelp.rows[0][column] > 0)
                columns.insert(column);
        }
    }
    // The portraits' states and the wings' leave the mode at 0.
    EXPECT_EQ(modes, (std::set<std::int32_t>{0, Ui::FirstHelpMode, Ui::SecondHelpMode, Ui::ItemHelpMode}));
    for (const Tooltips::ItemHelpColumn column :
         {Tooltips::ItemHelpUsable, Tooltips::ItemHelpMinDamage, Tooltips::ItemHelpMaxDamage, Tooltips::ItemHelpMagic,
          Tooltips::ItemHelpScepterMagic, Tooltips::ItemHelpDefense, Tooltips::ItemHelpDefenseRate,
          Tooltips::ItemHelpStrength, Tooltips::ItemHelpAgility, Tooltips::ItemHelpEnergy, Tooltips::ItemHelpLeadership,
          Tooltips::ItemHelpVitality, Tooltips::ItemHelpRequiredLevel})
        EXPECT_TRUE(columns.contains(column)) << static_cast<int>(column);
}

// ------------------------------------------------------------------------------------------------------------------
// The views (tooltips Task 8)

// The views that `state` hands to the HUD's port, which takes each one.
std::vector<Ui::TooltipView> ViewsShown(const TooltipState& state, PixelSize screen)
{
    std::vector<Ui::TooltipView> shown;
    const Ui::TooltipPorts ports{.show = [&shown](const Ui::TooltipView& view, const Client::Render::CanvasTransform&)
                                 {
                                     shown.push_back(view);
                                     return true;
                                 }};
    static_cast<void>(Client::Tests::DrawnTooltip(state, screen,
                                                  [&](Client::Tests::TooltipScene& scene)
                                                  {
                                                      scene.context.tooltips = &ports;
                                                      state.draw(scene);
                                                  }));
    return shown;
}

TooltipState HelpStateNamed(std::string_view name)
{
    for (const TooltipState& state : Client::Tests::HelpStates())
    {
        if (state.name == name)
            return state;
    }
    ADD_FAILURE() << name;
    return {};
}

std::vector<std::string> TextsOf(const std::vector<Ui::TooltipLineView>& lines)
{
    std::vector<std::string> texts;
    for (const Ui::TooltipLineView& line : lines)
        texts.push_back(line.text);
    return texts;
}

std::vector<std::string> GameTexts(std::initializer_list<std::size_t> indices)
{
    Client::Tests::TooltipScene scene({1024, 768});
    Client::Tests::TheHelpHero(scene);
    std::vector<std::string> texts;
    for (const std::size_t index : indices)
    {
        const auto text = scene.context.texts->Text(index);
        texts.push_back(text ? Client::Core::DecodeWindows1252(*text) : std::string("?"));
    }
    return texts;
}

void ExpectAHelpOfF1(const Ui::TooltipView& view, std::size_t title, std::size_t last)
{
    EXPECT_EQ(view.source, Ui::TooltipSource::FunctionHelp);
    EXPECT_TRUE(view.framed);
    EXPECT_EQ(view.anchor, (Ui::TooltipAnchor{.x = 1, .top = 1, .bottom = 1}));
    ASSERT_EQ(view.lines.size(), last - title + 1);
    EXPECT_TRUE(view.cells.empty());
    EXPECT_EQ(view.lines.front().text, GameTexts({title}).front());
    EXPECT_EQ(view.lines.front().kind, Ui::TooltipKind::Option);
    EXPECT_TRUE(view.lines.front().bold);
    EXPECT_EQ(view.lines.back().text, GameTexts({last}).front());
    EXPECT_EQ(view.lines.back().kind, Ui::TooltipKind::Normal);
    EXPECT_FALSE(view.lines.back().bold);
}

TEST(HelpViewTest, TheHelpViewHoldsItsLines)
{
    for (const PixelSize screen : Client::Tests::TooltipScreens)
    {
        SCOPED_TRACE(screen.width);
        const auto first = ViewsShown(HelpStateNamed("f1-primera"), screen);
        ASSERT_EQ(first.size(), 1u);
        ExpectAHelpOfF1(first.front(), 120, 139);
        const auto second = ViewsShown(HelpStateNamed("f1-segunda"), screen);
        ASSERT_EQ(second.size(), 1u);
        ExpectAHelpOfF1(second.front(), 140, 156);
        const auto portrait = ViewsShown(HelpStateNamed("retrato-al-medio"), screen);
        ASSERT_EQ(portrait.size(), 1u);
        const Ui::TooltipView& help = portrait.front();
        EXPECT_EQ(help.source, Ui::TooltipSource::Portrait);
        EXPECT_TRUE(help.framed);
        EXPECT_EQ(help.anchor.top, help.top);
        EXPECT_EQ(TextsOf(help.lines), GameTexts({997, 998, 999}));
        for (const Ui::TooltipLineView& line : help.lines)
        {
            // Mode 1: against the left edge.
            EXPECT_EQ(line.firstColumn, 0);
            EXPECT_EQ(line.left, help.left + 1);
            EXPECT_EQ(line.kind, Ui::TooltipKind::Normal);
        }
    }
}

// The item help's columns as one view's cells: each column's title and then its rows, from +0 to +13.
TEST(HelpViewTest, TheItemHelpIsOneView)
{
    const auto shown = ViewsShown(HelpStateNamed("ayuda-espada"), {1024, 768});
    ASSERT_EQ(shown.size(), 1u);
    const Ui::TooltipView& view = shown.front();
    EXPECT_EQ(view.source, Ui::TooltipSource::ItemHelp);
    EXPECT_TRUE(view.framed);
    EXPECT_EQ(view.anchor, (Ui::TooltipAnchor{.x = 1, .top = 1, .bottom = 1}));
    ASSERT_GE(view.lines.size(), 2u);
    EXPECT_EQ(view.lines[0].kind, Ui::TooltipKind::Option);
    EXPECT_TRUE(view.lines[0].bold);
    EXPECT_EQ(view.lines[1].text, "Short Sword");

    // Level, minimum damage, "~", maximum damage, strength and agility, each with its 14 rows: the level's, the
    // damage's, the strength's and the agility's columns have a title.
    constexpr std::size_t Rows = 14;
    std::vector<std::int32_t> lefts;
    std::size_t titles = 0;
    std::size_t rows = 0;
    for (const Ui::TooltipLineView& cell : view.cells)
    {
        if (cell.kind == Ui::TooltipKind::Option)
            ++titles;
        else
        {
            EXPECT_TRUE(cell.kind == Ui::TooltipKind::Normal || cell.kind == Ui::TooltipKind::Missing) << cell.text;
            if (rows++ % Rows == 0)
                lefts.push_back(cell.left);
        }
    }
    EXPECT_EQ(titles, 4u);
    EXPECT_EQ(rows, 6 * Rows);
    ASSERT_EQ(view.cells.size(), titles + rows);
    // The first column: the level's title and its rows, each in the box's left.
    std::vector<std::string> first{"Name, Min Dmg, Max Dmg, Strength, Agility"};
    std::vector<Ui::TooltipKind> firstKinds{Ui::TooltipKind::Option};
    std::vector<std::int32_t> firstLefts{1};
    for (std::size_t level = 0; level < Rows; ++level)
    {
        first.push_back("+" + std::to_string(level));
        firstKinds.push_back(Ui::TooltipKind::Normal);
        firstLefts.push_back(13);
    }
    ASSERT_GT(view.cells.size(), Rows);
    for (std::size_t i = 0; i <= Rows; ++i)
    {
        EXPECT_EQ(view.cells[i].text, first[i]) << i;
        EXPECT_EQ(view.cells[i].kind, firstKinds[i]) << i;
        EXPECT_EQ(view.cells[i].left, firstLefts[i]) << i;
    }
    // Left to right.
    EXPECT_EQ(std::ranges::adjacent_find(lefts, std::greater_equal{}), lefts.end());
    EXPECT_EQ(lefts.size(), 6u);
}

TEST(HelpViewTest, AnArrowsHelpShowsNothing)
{
    const TooltipState arrow = Client::Tests::ItemHelpState("flechas", Client::Tables::Word(Tables::ItemCodes::Arrow));
    for (const PixelSize screen : Client::Tests::TooltipScreens)
        EXPECT_TRUE(ViewsShown(arrow, screen).empty()) << screen.width;
}

// ------------------------------------------------------------------------------------------------------------------
// season1's document (tooltips Task 8)

// A case drawn with season1's document behind the HUD's port: each box's vertices after those of the ported 2D before
// it (a portrait's icon), and what the piece left.
struct DocumentDrawn
{
    std::vector<Client::Tests::DrawnVertex> vertices;
    std::vector<std::string> sprites; // the textures of what the batch kept
    TooltipDrawn drawn;
    std::size_t shows = 0;
};

DocumentDrawn DrawnByTheDocument(Client::Tests::TooltipHost& host, const HelpCase& one)
{
    DocumentDrawn result;
    host.drawn.clear();
    Client::Tests::TooltipScene* under = nullptr;
    std::size_t kept = 0;
    // What the batch drew since the last box.
    const auto takeTheSprites = [&]()
    {
        const auto all =
            Client::Tests::VerticesOf(under->sprites, [under](std::optional<Client::Render::TextureSlot> slot)
                                      { return Client::Tests::InventoryTextureName(under->store, slot); });
        for (; kept < all.size(); ++kept)
        {
            result.vertices.push_back(all[kept]);
            result.sprites.push_back(all[kept].texture);
        }
    };
    const Ui::TooltipPorts ports{.show = [&](const Ui::TooltipView& view, const Client::Render::CanvasTransform& on)
                                 {
                                     takeTheSprites();
                                     host.drawn.clear();
                                     const bool taken = host.ports.show(view, on);
                                     result.vertices.insert(result.vertices.end(), host.drawn.begin(),
                                                            host.drawn.end());
                                     ++result.shows;
                                     return taken;
                                 }};
    std::string table;
    result.drawn = Client::Tests::DrawnTooltip(one.state, one.screen,
                                               [&](Client::Tests::TooltipScene& scene)
                                               {
                                                   under = &scene;
                                                   scene.context.tooltips = &ports;
                                                   one.state.draw(scene);
                                                   takeTheSprites();
                                                   table = Client::Tests::HelpTableOf(scene.world);
                                               });
    result.drawn.after += " " + table;
    return result;
}

// The recorded ported case of each help case, in Cases()'s order.
std::vector<RecordedCase> RecordedHelps()
{
    return Client::Tests::ReadRecordedCases(DataOf("helps-quads.txt"));
}

// Every case on season1's document, a screen at a time: one host a screen (RmlUi has one state per process), and no
// warning on it. `check` gets the case's index in Cases().
template <typename Check> void ForEachCaseOnTheDocument(Check check)
{
    const std::vector<HelpCase> cases = Cases();
    const std::vector<RecordedCase> recorded = RecordedHelps();
    ASSERT_EQ(recorded.size(), cases.size());
    std::vector<PixelSize> screens;
    for (const HelpCase& one : cases)
    {
        if (std::ranges::find(screens, one.screen) == screens.end())
            screens.push_back(one.screen);
    }
    for (const PixelSize screen : screens)
    {
        Client::Tests::TooltipHost host(screen);
        ASSERT_NE(host.windows, nullptr);
        for (std::size_t i = 0; i < cases.size(); ++i)
        {
            if (cases[i].screen != screen)
                continue;
            SCOPED_TRACE(std::format("{} at {}", cases[i].state.name, screen.width));
            ASSERT_EQ(recorded[i].name, cases[i].state.name);
            ASSERT_EQ(recorded[i].screen, screen);
            check(host, cases[i], recorded[i], i);
        }
        Client::Tests::ExpectNoWarning(host.documents.sink);
    }
}

TEST(HelpDocumentTest, TheDocumentDrawsTheRecordedHelps)
{
    ForEachCaseOnTheDocument(
        [](Client::Tests::TooltipHost& host, const HelpCase& one, const RecordedCase& recorded, std::size_t)
        {
            const DocumentDrawn drawn = DrawnByTheDocument(host, one);
            for (const std::string& texture : drawn.sprites)
                EXPECT_FALSE(texture.empty() || texture.starts_with("text ")) << "the ported drawing drew the box";
            Client::Tests::ExpectTheSameVertices(drawn.vertices, recorded.vertices);
        });
}

// What the set label and the next old window get: the batch, the DC, the flags, the table and the rand().
TEST(HelpDocumentTest, TheNextPortedPieceGetsTheSameState)
{
    std::vector<std::string> after = Client::Tests::ReadLines(DataOf("helps-after.txt"));
    std::erase_if(after, [](const std::string& line) { return line.empty() || line.starts_with("#"); });
    ForEachCaseOnTheDocument(
        [&](Client::Tests::TooltipHost& host, const HelpCase& one, const RecordedCase& recorded, std::size_t index)
        {
            const DocumentDrawn drawn = DrawnByTheDocument(host, one);
            EXPECT_EQ(drawn.drawn.quads.handOff, recorded.handOff);
            ASSERT_LT(index, after.size());
            EXPECT_EQ(WithoutTexts(drawn.drawn.after), WithoutTexts(after[index]));
        });
}

TEST(HelpDocumentTest, TwoLettersShowTheirHelps)
{
    for (const PixelSize screen : Client::Tests::TooltipScreens)
    {
        SCOPED_TRACE(screen.width);
        Client::Tests::TooltipHost host(screen);
        ASSERT_NE(host.windows, nullptr);
        const DocumentDrawn drawn = DrawnByTheDocument(host, {HelpStateNamed("dos-retratos"), screen});
        EXPECT_EQ(drawn.shows, 2u);
        const std::vector<RecordedCase> recorded = RecordedHelps();
        const auto ported = std::ranges::find_if(recorded, [&](const RecordedCase& one)
                                                 { return one.name == "dos-retratos" && one.screen == screen; });
        ASSERT_NE(ported, recorded.end());
        Client::Tests::ExpectTheSameVertices(drawn.vertices, ported->vertices);
        Client::Tests::ExpectNoWarning(host.documents.sink);
    }
}

// Both pieces prepared on one scene, `first` drawn and then `second`, as the frame's stages do: the item's tooltips on
// the right canvas and the helps on the HUD's, as each recording has them.
TooltipState BothInAFrame(const TooltipState& item, const TooltipState& help, bool itemFirst)
{
    const auto on = [](Client::Tests::TooltipScene& scene, const TooltipState& state, Canvas canvas)
    {
        const Ui::HudCanvasScope scope(scene.context, canvas);
        state.draw(scene);
    };
    return TooltipState{.name = help.name,
                        .sameAs = {},
                        .prepare =
                            [item, help](Client::Tests::TooltipScene& scene)
                        {
                            // The item's hover is the last thing written.
                            help.prepare(scene);
                            item.prepare(scene);
                        },
                        .draw =
                            [item, help, itemFirst, on](Client::Tests::TooltipScene& scene)
                        {
                            if (itemFirst)
                                on(scene, item, Canvas::Right);
                            on(scene, help, Canvas::Hud);
                            if (!itemFirst)
                                on(scene, item, Canvas::Right);
                        }};
}

// Review focus 2: the item's tooltip and a help show in one frame, each with its own recorded box. The stage "tooltips"
// runs before F1's help and after the letters' portraits.
TEST(HelpDocumentTest, AnItemAndTheHelpShareAFrame)
{
    const auto items = Client::Tests::ItemTooltipStates();
    const auto found = std::ranges::find(items, std::string_view("arma-mas-9"), &TooltipState::name);
    ASSERT_NE(found, items.end());
    const TooltipState item = *found;
    const std::vector<RecordedCase> helps = RecordedHelps();
    const std::vector<RecordedCase> boxes = Client::Tests::ReadRecordedCases(DataOf("items-quads.txt"));
    const auto recorded = [](const std::vector<RecordedCase>& cases, std::string_view name, PixelSize screen)
    {
        const auto one = std::ranges::find_if(cases, [&](const RecordedCase& each)
                                              { return each.name == name && each.screen == screen; });
        EXPECT_NE(one, cases.end()) << name;
        return one != cases.end() ? one->vertices : std::vector<Client::Tests::DrawnVertex>{};
    };
    for (const PixelSize screen : Client::Tests::TooltipScreens)
    {
        Client::Tests::TooltipHost host(screen);
        ASSERT_NE(host.windows, nullptr);
        for (const std::string_view name : {"f1-primera", "retrato-al-medio"})
        {
            SCOPED_TRACE(std::format("{} at {}", name, screen.width));
            const TooltipState help = HelpStateNamed(name);
            const bool itemFirst = name == "f1-primera";
            const TooltipState both = BothInAFrame(item, help, itemFirst);
            const DocumentDrawn drawn = DrawnByTheDocument(host, {both, screen});
            EXPECT_EQ(drawn.shows, 2u);
            std::vector<Client::Tests::DrawnVertex> expected =
                itemFirst ? recorded(boxes, item.name, screen) : recorded(helps, name, screen);
            const std::vector<Client::Tests::DrawnVertex> then =
                itemFirst ? recorded(helps, name, screen) : recorded(boxes, item.name, screen);
            expected.insert(expected.end(), then.begin(), then.end());
            Client::Tests::ExpectTheSameVertices(drawn.vertices, expected);
        }
        Client::Tests::ExpectNoWarning(host.documents.sink);
    }
}

// ------------------------------------------------------------------------------------------------------------------
// The presses

std::byte B(std::uint32_t value)
{
    return static_cast<std::byte>(value & 0xffu);
}

void PutText(std::vector<std::byte>& packet, std::size_t at, std::string_view text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        packet[at + i] = B(static_cast<std::uint8_t>(text[i]));
}

// C1 C6 (0x4dc9e0), a row of the letters' list.
std::vector<std::byte> LetterRowPacket(std::uint16_t index, std::string_view name, std::string_view subject)
{
    std::vector<std::byte> packet(0x4f);
    packet[0] = B(0xc1);
    packet[1] = B(0x4f);
    packet[2] = B(0xc6);
    packet[4] = B(index);
    PutText(packet, 6, name);
    PutText(packet, 0x10, "2026/12/13");
    PutText(packet, 0x1b, "21:30");
    PutText(packet, 0x2e, subject);
    return packet;
}

// C2 C7 (0x4dcb70), a letter's body, with the Dark Knight who wrote it with nothing worn.
std::vector<std::byte> LetterReadPacket(std::uint16_t index, std::string_view body)
{
    std::vector<std::byte> packet(0x1c + body.size() + 1);
    packet[0] = B(0xc2);
    packet[1] = B(static_cast<std::uint32_t>(packet.size() >> 8U));
    packet[2] = B(static_cast<std::uint32_t>(packet.size()));
    packet[3] = B(0xc7);
    packet[4] = B(index);
    packet[6] = B(static_cast<std::uint32_t>(body.size()));
    packet[8] = B(0x20);
    std::fill_n(packet.begin() + 9, Client::Protocol::Messenger::PortraitEquipmentSize, B(0xff));
    packet[9 + 8] = B(0xf8);
    packet[9 + 9] = B(0);
    packet[9 + 10] = B(0);
    packet[9 + 11] = B(0xf0);
    packet[9 + 15] = B(0);
    packet[0x1a] = B(0x0f);
    packet[0x1b] = B(2);
    PutText(packet, 0x1c, body);
    return packet;
}

ScenePress KeyPress(Client::Input::Key key, std::string note)
{
    return {Gesture::Key, Canvas::Hud, {320.0f, 100.0f}, key, std::move(note)};
}

ScenePress Typed(std::string text, std::string note)
{
    ScenePress press{Gesture::Text, Canvas::Hud, {320.0f, 100.0f}, {}, std::move(note)};
    press.text = std::move(text);
    return press;
}

class HelpScenesTest : public Client::Tests::GuiScene
{
protected:
    void TheWorld() override
    {
        // The portrait's step asks for the hooks of a character's step, which the scenes' resources leave out.
        m_resources->characterStepHooks = &m_stepHooks;
        Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        own.life = 100;
        own.maxLife = 100;
        own.mana = 100;
        own.maxMana = 100;
        own.level = 150;
        own.strength = 300;
        own.agility = 200;
        for (auto& keys : own.skillKeys)
            keys.fill(0xff);
    }

    Client::Scenes::GameChatTables ChatTables() override
    {
        return Client::Scenes::GameChatTables{.setOptions = &m_data->itemSets->options,
                                              .itemSetTables = &*m_data->itemSets};
    }

    bool LendsTheWorldEntry() const override
    {
        return true;
    }

    void Server(std::vector<std::byte> packet)
    {
        Receive(std::move(packet), false);
        ASSERT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
    }

    std::vector<std::string> Stretch(const std::vector<ScenePress>& presses)
    {
        std::vector<std::string> lines = PlayTheScript(presses, Client::Tests::HelpProbe);
        m_played.insert(m_played.end(), lines.begin(), lines.end());
        return lines;
    }

    // F1's edge.
    void F1(std::string note)
    {
        Stretch({KeyPress(Client::Input::Key::F1, std::move(note))});
    }

    void Say(const std::string& text, const std::string& note)
    {
        Stretch({KeyPress(Client::Input::Key::Enter, note + "-open"), Typed(text, note + "-text"),
                 KeyPress(Client::Input::Key::Enter, note + "-send")});
    }

    [[nodiscard]] std::string Name(Tables::ItemCode item) const
    {
        const auto record = Tables::ItemRecordAt(m_data->items->table, Tables::Word(item));
        return record ? Items::ItemRecordName(*record) : std::string("?");
    }

    [[nodiscard]] std::int32_t Mode() const
    {
        return m_world->Panels().overlayMode;
    }

    void TheFunctionKey();
    void TheTypedHelps();
    void TheLetters();
    void ExpectHelpButtonToggles(std::int32_t window, std::int32_t shows, const std::string& note);
    void ThePortraitsHandOffs(std::vector<RecordedCase>& handOffs);
    [[nodiscard]] std::int32_t NewestLetterWindow() const;

    Client::Session::CharacterStepHooks m_stepHooks;
    std::vector<std::string> m_played;
};

void HelpScenesTest::TheFunctionKey()
{
    constexpr std::array<std::int32_t, 4> Modes{Ui::FirstHelpMode, Ui::SecondHelpMode, 0, Ui::FirstHelpMode};
    constexpr std::array<const char*, 4> Notes{"f1-first", "f1-second", "f1-off", "f1-first-again"};
    for (std::size_t press = 0; press < Modes.size(); ++press)
    {
        SCOPED_TRACE(Notes[press]);
        F1(Notes[press]);
        EXPECT_EQ(Mode(), Modes[press]);
    }
    F1("f1-to-the-second");
    F1("f1-closed");
    EXPECT_EQ(Mode(), 0);
}

void HelpScenesTest::TheTypedHelps()
{
    const Tables::ItemCode sword{Client::Tests::ShortSword};
    Say("/" + Name(sword), "item");
    EXPECT_EQ(Mode(), Ui::ItemHelpMode);
    EXPECT_EQ(m_world->Panels().helpItem, Client::Tests::ShortSword);
    F1("f1-over-the-item-help");
    EXPECT_EQ(Mode(), 0);
    // The arrows have no help: the frame's own draw closes the mode.
    Say("/" + Name(Tables::ItemCodes::Arrow), "arrow");
    EXPECT_EQ(Mode(), 0);
    EXPECT_EQ(m_world->Panels().helpItem, Tables::Word(Tables::ItemCodes::Arrow));
    Say("/" + Name(sword), "item-again");
    EXPECT_EQ(Mode(), Ui::ItemHelpMode);
    Say("/move", "move-after-the-item");
    EXPECT_EQ(Mode(), Ui::MoveOverlayMode);
    F1("f1-over-move");
    EXPECT_EQ(Mode(), 0);
}

std::int32_t HelpScenesTest::NewestLetterWindow() const
{
    std::int32_t newest = -1;
    for (const auto& [id, window] : m_world->OldWindows().windows)
    {
        if (window.kind == Ui::OldWindowKind::LetterReadWindow)
            newest = std::max(newest, id);
    }
    return newest;
}

// The help button at 0x4979df's edges: (x + 1, y + height − 0x11), 16 by 16. One press shows the help and the next
// hides it.
void HelpScenesTest::ExpectHelpButtonToggles(std::int32_t window, std::int32_t shows, const std::string& note)
{
    const auto found = m_world->OldWindows().windows.find(window);
    ASSERT_NE(found, m_world->OldWindows().windows.end());
    const Ui::OldWindowBase base = found->second.letter.portrait.base;
    Stretch({{Gesture::Left,
              Canvas::Hud,
              {static_cast<float>(base.x) + 9.0f, static_cast<float>(base.y + base.height) - 9.0f},
              {},
              note}});
    EXPECT_EQ(m_world->OldWindows().windows.at(window).letter.portrait.help, shows);
}

void HelpScenesTest::TheLetters()
{
    Server(LetterRowPacket(1, "Tordo", "Saludos"));
    Server(LetterRowPacket(2, "Asado", "Noticias"));
    Server(LetterReadPacket(1, "Hola che"));
    Stretch({{Gesture::Hover, Canvas::Hud, {320.0f, 100.0f}, {}, "first-letter"}});
    const std::int32_t first = NewestLetterWindow();
    ASSERT_GE(first, 0);
    ExpectHelpButtonToggles(first, 1, "one-letter-help-on");
    ExpectHelpButtonToggles(first, 0, "one-letter-help-off");
    ExpectHelpButtonToggles(first, 1, "one-letter-help-kept-on");
    Server(LetterReadPacket(2, "Chau"));
    Stretch({{Gesture::Hover, Canvas::Hud, {320.0f, 100.0f}, {}, "second-letter"}});
    const std::int32_t second = NewestLetterWindow();
    ASSERT_NE(second, first);
    ExpectHelpButtonToggles(second, 1, "two-letters-second-help-on");
    EXPECT_EQ(m_world->OldWindows().windows.at(first).letter.portrait.help, 1);
    ExpectHelpButtonToggles(second, 0, "two-letters-second-help-off");
    ExpectHelpButtonToggles(second, 1, "two-letters-both-on");
}

TEST_F(HelpScenesTest, ThePressesDoWhatTheyDid)
{
    TheFunctionKey();
    TheTypedHelps();
    TheLetters();
    const std::filesystem::path path = DataOf("helps-presses.txt");
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(path, Client::Tests::JoinedAsRecorded(path, m_played), PressesHeader))
        ADD_FAILURE() << differ;
}

// The scene opens the helps' document at Enter: F1's help and a letter's help of a real frame are its texts, in a GUI
// point and not in the text drawer's.
TEST_F(HelpScenesTest, TheSceneDrawsTheHelpsWithItsDocument)
{
    const auto expectOnTheDocument = [this](std::size_t text)
    {
        const std::string title = GameTexts({text}).front();
        const std::size_t before = m_target.Texts().size();
        m_guiPoints.clear();
        Run("drawn");
        for (std::size_t i = before; i < m_target.Texts().size(); ++i)
            EXPECT_NE(Client::Core::DecodeWindows1252(m_target.Texts()[i].text), title);
        EXPECT_TRUE(std::ranges::any_of(m_guiPoints, [&title](const auto& point)
                                        { return std::ranges::count(point.texts, title) == 1; }))
            << title;
    };
    F1("f1");
    ASSERT_EQ(Mode(), Ui::FirstHelpMode);
    expectOnTheDocument(120);
    m_world->Panels().overlayMode = 0;
    Server(LetterRowPacket(1, "Tordo", "Saludos"));
    Server(LetterReadPacket(1, "Hola che"));
    Stretch({{Gesture::Hover, Canvas::Hud, {320.0f, 100.0f}, {}, "letter"}});
    const std::int32_t letter = NewestLetterWindow();
    ASSERT_GE(letter, 0);
    ExpectHelpButtonToggles(letter, 1, "help-on");
    expectOnTheDocument(997);
}

// The same in a real frame: the item under the mouse with F1's help, and with a letter's.
TEST_F(HelpScenesTest, AnItemAndTheHelpShareARealFrame)
{
    const auto shownOnce = [this](const std::string& text)
    {
        return std::ranges::count_if(m_guiPoints,
                                     [&text](const auto& point) { return std::ranges::count(point.texts, text) == 1; });
    };
    Client::Kernel::ItemState sword;
    sword.id = Client::Tests::ShortSword;
    sword.durability = 20;
    Client::Tests::PutInCell(m_world->Inventory().cells, 0, 0, sword);
    m_world->Panels().inventory = 1;
    MoveTo(475.0f, 210.0f, Canvas::Right);
    Run("hovered");
    m_world->Panels().overlayMode = Ui::FirstHelpMode;
    m_guiPoints.clear();
    Run("drawn");
    const std::string name = Name(Tables::ItemCode{Client::Tests::ShortSword});
    EXPECT_EQ(shownOnce(name), 1);
    EXPECT_EQ(shownOnce(GameTexts({120}).front()), 1);

    m_world->Panels().overlayMode = 0;
    Server(LetterRowPacket(1, "Tordo", "Saludos"));
    Server(LetterReadPacket(1, "Hola che"));
    Stretch({{Gesture::Hover, Canvas::Hud, {320.0f, 100.0f}, {}, "letter"}});
    const std::int32_t letter = NewestLetterWindow();
    ASSERT_GE(letter, 0);
    ExpectHelpButtonToggles(letter, 1, "help-on");
    MoveTo(475.0f, 210.0f, Canvas::Right);
    Run("hovered");
    m_guiPoints.clear();
    Run("drawn");
    EXPECT_EQ(shownOnce(name), 1);
    EXPECT_EQ(shownOnce(GameTexts({997}).front()), 1);
}

// The GUI's point of the frame whose document shows `text`.
const BatchHandOff* HandOffWhereShown(const auto& points, std::string_view text)
{
    for (const auto& point : points)
    {
        if (std::ranges::find(point.texts, text) != point.texts.end())
            return &point.handOff;
    }
    return nullptr;
}

void SetTheHandOff(Client::Tests::TooltipScene& scene, const BatchHandOff& handOff)
{
    scene.sprites.SetColor(handOff.color);
    scene.sprites.SetBlend(handOff.blend);
    if (!handOff.alphaTest)
        scene.sprites.SetBlendWithoutAlphaTest();
}

RecordedCase HandOffCase(std::string name, PixelSize screen, const BatchHandOff& handOff)
{
    return {.name = std::move(name), .screen = screen, .handOff = handOff};
}

void HelpScenesTest::ThePortraitsHandOffs(std::vector<RecordedCase>& handOffs)
{
    m_world->Panels().overlayMode = 0;
    TheLetters();
    m_guiPoints.clear();
    Run("drawn");
    // The first letter's window is drawn first, then its portrait, then the second letter's window.
    const BatchHandOff* in = HandOffWhereShown(m_guiPoints, "Hola che");
    const BatchHandOff* out = HandOffWhereShown(m_guiPoints, "Chau");
    ASSERT_NE(in, nullptr);
    ASSERT_NE(out, nullptr);
    const auto drawnFrom = [this, in](std::int32_t help)
    {
        Client::Tests::TooltipScene scene(Screen());
        Client::Tests::TheHelpHero(scene);
        SetTheHandOff(scene, *in);
        Client::Tests::PortraitStage stage(scene);
        stage.Add(262, 170, help);
        const Ui::HudCanvasScope hud(scene.context, Canvas::Hud);
        stage.Draw();
        return Client::Tests::HandOffOf(scene.sprites);
    };
    handOffs.push_back(HandOffCase("portrait-in", Screen(), *in));
    handOffs.push_back(HandOffCase("help-in", Screen(), drawnFrom(0)));
    handOffs.push_back(HandOffCase("portrait-out", Screen(), *out));
    // The state's own drawing leaves what the real frame's does.
    EXPECT_EQ(drawnFrom(1), *out);
}

// C1 0D with the type 0: a notice in the middle of the screen, its text from the 14th byte on.
std::vector<std::byte> NoticePacket(std::string_view text)
{
    constexpr std::size_t TextAt = 13;
    std::vector<std::byte> packet(TextAt + text.size() + 1);
    packet[0] = B(0xc1);
    packet[1] = B(static_cast<std::uint32_t>(packet.size()));
    packet[2] = B(0x0d);
    PutText(packet, TextAt, text);
    return packet;
}

TEST_F(HelpScenesTest, TheHelpsStartAndEndAsInARealFrame)
{
    constexpr std::string_view Notice = "Aviso del servidor";
    Server(NoticePacket(Notice));
    m_world->Panels().overlayMode = Ui::FirstHelpMode;
    m_guiPoints.clear();
    Run("drawn");
    const BatchHandOff* shown = HandOffWhereShown(m_guiPoints, Notice);
    ASSERT_NE(shown, nullptr);
    const BatchHandOff in = *shown;
    std::vector<RecordedCase> handOffs{HandOffCase("overlays-in", Screen(), in)};
    for (const std::int32_t mode : {Ui::FirstHelpMode, Ui::SecondHelpMode, Ui::ItemHelpMode})
    {
        Client::Tests::TooltipScene scene(Screen());
        Client::Tests::TheHelpHero(scene);
        SetTheHandOff(scene, in);
        const std::string number = std::to_string(mode);
        const Ui::HudCanvasScope hud(scene.context, Canvas::Hud);
        scene.world.Panels().overlayMode = mode;
        scene.world.Panels().helpItem = Client::Tests::ShortSword;
        Client::Tests::DrawTheHelps(scene);
        handOffs.push_back(HandOffCase("overlays-out-" + number, Screen(), Client::Tests::HandOffOf(scene.sprites)));
        const auto label = Tooltips::DrawTheSetLabel(scene.context);
        ASSERT_TRUE(label.HasValue()) << label.Error();
        handOffs.push_back(HandOffCase("cursor-in-" + number, Screen(), Client::Tests::HandOffOf(scene.sprites)));
    }
    ThePortraitsHandOffs(handOffs);
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("helps-handoff.txt"), handOffs, HandOffHeader))
        ADD_FAILURE() << differ;
}
} // namespace
